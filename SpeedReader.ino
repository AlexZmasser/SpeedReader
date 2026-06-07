/*
 * SpeedReader — Waveshare ESP32-S3 1.47" Touch Display
 *
 * Libraries required (install via Arduino Library Manager):
 *   - Arduino_GFX_Library by Moon On Our Nation
 *   - CST816S by kostasl
 *
 * Board settings in Arduino IDE:
 *   Board:     ESP32S3 Dev Module
 *   PSRAM:     OPI PSRAM
 *   Flash:     16MB
 *   Partition: 16M Flash (3MB APP/9.9MB FATFS)
 *   USB Mode:  Hardware CDC and JTAG
 *
 * SD card: FAT32 format, .txt files in root directory
 */

// ═══════════════════════════════════════════════════════
// INCLUDES
// ═══════════════════════════════════════════════════════

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "FS.h"
#include "SD_MMC.h"
#include "CST816S.h"

// ═══════════════════════════════════════════════════════
// PIN DEFINITIONS (confirmed from board schematic)
// ═══════════════════════════════════════════════════════

#define LCD_RST     40
#define LCD_BL      46
#define LCD_DC      45
#define LCD_CS      21
#define LCD_SCK     38
#define LCD_MOSI    39
#define TOUCH_SDA   42
#define TOUCH_SCL   41
#define TOUCH_RST   47
#define TOUCH_INT   48

// SD card pins — confirmed from official ESP32-S3 example
#define SD_CLK      16
#define SD_CMD      15
#define SD_D0       17
#define SD_D1       18
#define SD_D2       13
#define SD_D3       14

// ═══════════════════════════════════════════════════════
// COLOURS (RGB565)
// ═══════════════════════════════════════════════════════

#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_ACCENT    0x253F
#define COLOR_DIM       0x7BEF
#define COLOR_DARK      0x2104
#define COLOR_HIGHLIGHT 0x0820

// ═══════════════════════════════════════════════════════
// SPEED READER SETTINGS
// ═══════════════════════════════════════════════════════

#define WPM_DEFAULT       300
#define WPM_MIN           100
#define WPM_MAX           1000
#define WPM_STEP          25
#define SWIPE_THRESHOLD   40
#define LONG_PRESS_MS     800
#define MAX_BOOKS         32

// ═══════════════════════════════════════════════════════
// TYPES
// ═══════════════════════════════════════════════════════

typedef enum {
  STATE_SPLASH,
  STATE_LIBRARY,
  STATE_READING,
  STATE_PAUSED,
} AppState;

typedef enum {
  GESTURE_NONE,
  GESTURE_TAP,
  GESTURE_SWIPE_LEFT,
  GESTURE_SWIPE_RIGHT,
  GESTURE_LONG_PRESS,
} Gesture;

struct BookEntry {
  char name[64];
  char path[128];
};

// ═══════════════════════════════════════════════════════
// FORWARD DECLARATIONS
// ═══════════════════════════════════════════════════════

void lcd_reg_init(void);
void handle_gesture(Gesture g);
void screen_splash(void);
void screen_word(const char *word);
void screen_paused(void);
void screen_library(void);
void load_book(int index);
int  sd_scan(void);
bool sd_begin(void);
String get_word(int index);
int  count_words(void);
void draw_centred(const char *text, int y, uint16_t colour, uint8_t size);
void draw_progress(int x, int y, int w, int h, float pct, uint16_t fg, uint16_t bg);

// ═══════════════════════════════════════════════════════
// GLOBALS
// ═══════════════════════════════════════════════════════

// Display — confirmed working from official Waveshare example
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI);
Arduino_GFX *gfx = new Arduino_ST7789(
  bus, TOUCH_RST, 0, false, 172, 320, 34, 0, 34, 0);

// Touch
CST816S touch(TOUCH_SDA, TOUCH_SCL, TOUCH_RST, TOUCH_INT);

// App state
AppState  s_state        = STATE_SPLASH;
BookEntry s_books[MAX_BOOKS];
int       s_book_count   = 0;
int       s_book_sel     = 0;

// Current book
String    s_title        = "";
String    s_text         = "";
int       s_word_index   = 0;
int       s_word_count   = 0;
uint32_t  s_wpm          = WPM_DEFAULT;
uint32_t  s_last_word_ms = 0;

// Touch tracking
int      s_touch_start_x  = 0;
int      s_touch_start_y  = 0;
int      s_touch_last_x   = 0;
int      s_touch_last_y   = 0;
uint32_t s_touch_start_ms = 0;
bool     s_touching       = false;

// ═══════════════════════════════════════════════════════
// JD9853 INIT SEQUENCE (official Waveshare example)
// ═══════════════════════════════════════════════════════

void lcd_reg_init(void)
{
  static const uint8_t init_operations[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x11,
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_C8_D16, 0xDF, 0x98, 0x53,
    WRITE_C8_D8,  0xB2, 0x23,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 4,
    0x00, 0x47, 0x00, 0x6F,

    WRITE_COMMAND_8, 0xBB,
    WRITE_BYTES, 6,
    0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,

    WRITE_C8_D16, 0xC0, 0x44, 0xA4,
    WRITE_C8_D8,  0xC1, 0x16,

    WRITE_COMMAND_8, 0xC3,
    WRITE_BYTES, 8,
    0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,

    WRITE_COMMAND_8, 0xC4,
    WRITE_BYTES, 12,
    0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16,
    0x79, 0x0B, 0x0A, 0x16, 0x82,

    WRITE_COMMAND_8, 0xC8,
    WRITE_BYTES, 32,
    0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28,
    0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,
    0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28,
    0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,

    WRITE_COMMAND_8, 0xD0,
    WRITE_BYTES, 5,
    0x04, 0x06, 0x6B, 0x0F, 0x00,

    WRITE_C8_D16, 0xD7, 0x00, 0x30,
    WRITE_C8_D8,  0xE6, 0x14,
    WRITE_C8_D8,  0xDE, 0x01,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 5,
    0x03, 0x13, 0xEF, 0x35, 0x35,

    WRITE_COMMAND_8, 0xC1,
    WRITE_BYTES, 3,
    0x14, 0x15, 0xC0,

    WRITE_C8_D16, 0xC2, 0x06, 0x3A,
    WRITE_C8_D16, 0xC4, 0x72, 0x12,
    WRITE_C8_D8,  0xBE, 0x00,
    WRITE_C8_D8,  0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x01, 0x02, 0x00,

    WRITE_C8_D8,  0xDE, 0x00,
    WRITE_C8_D8,  0x35, 0x00,
    WRITE_C8_D8,  0x3A, 0x05,

    WRITE_COMMAND_8, 0x2A,
    WRITE_BYTES, 4,
    0x00, 0x22, 0x00, 0xCD,

    WRITE_COMMAND_8, 0x2B,
    WRITE_BYTES, 4,
    0x00, 0x00, 0x01, 0x3F,

    WRITE_C8_D8,  0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_C8_D8,  0xDE, 0x00,
    WRITE_C8_D8,  0x36, 0x00,
    WRITE_COMMAND_8, 0x21,
    END_WRITE,

    DELAY, 10,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x29,
    END_WRITE
  };
  bus->batchOperation(init_operations, sizeof(init_operations));
}

// ═══════════════════════════════════════════════════════
// DISPLAY HELPERS
// ═══════════════════════════════════════════════════════

void draw_centred(const char *text, int y, uint16_t colour, uint8_t size)
{
  gfx->setTextSize(size);
  gfx->setTextColor(colour);
  int16_t x1, y1;
  uint16_t w, h;
  gfx->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  gfx->setCursor((gfx->width() - w) / 2, y);
  gfx->print(text);
}

void draw_progress(int x, int y, int w, int h, float pct,
                   uint16_t fg, uint16_t bg)
{
  gfx->fillRect(x, y, w, h, bg);
  int filled = (int)(w * pct);
  if (filled > 0) gfx->fillRect(x, y, filled, h, fg);
}

// ═══════════════════════════════════════════════════════
// SCREENS
// ═══════════════════════════════════════════════════════

void screen_splash(void)
{
  gfx->fillScreen(COLOR_BLACK);
  draw_centred("SpeedReader", 70, COLOR_WHITE, 2);
  draw_centred("Insert SD card", 100, COLOR_DIM, 1);
  draw_centred("to begin", 115, COLOR_DIM, 1);
}

void screen_word(const char *word)
{
  gfx->fillScreen(COLOR_BLACK);
  if (!word || !word[0]) return;

  // Pick largest text size that fits the screen width
  uint8_t size = 4;
  gfx->setTextSize(size);
  int16_t x1, y1;
  uint16_t w, h;
  gfx->getTextBounds(word, 0, 0, &x1, &y1, &w, &h);

  while (size > 1 && w > gfx->width() - 10) {
    size--;
    gfx->setTextSize(size);
    gfx->getTextBounds(word, 0, 0, &x1, &y1, &w, &h);
  }

  gfx->setCursor((gfx->width() - w) / 2, (gfx->height() - h) / 2);
  gfx->setTextColor(COLOR_WHITE);
  gfx->print(word);
}

void screen_paused(void)
{
  gfx->fillScreen(COLOR_BLACK);

  // Title
  draw_centred(s_title.c_str(), 8, COLOR_WHITE, 1);

  // PAUSED badge
  gfx->fillRect(gfx->width()/2 - 28, 24, 56, 14, 0x0010);
  draw_centred("PAUSED", 26, COLOR_ACCENT, 1);

  // Progress bar
  float pct = s_word_count > 0 ? (float)s_word_index / s_word_count : 0;
  draw_progress(10, 46, gfx->width()-20, 4, pct, COLOR_ACCENT, COLOR_DARK);

  // Progress % and time remaining
  int words_left = s_word_count - s_word_index;
  int mins_left  = s_wpm > 0 ? (words_left + s_wpm - 1) / s_wpm : 0;
  char tmp[48];
  snprintf(tmp, sizeof(tmp), "%d%%  ~%d min left", (int)(pct * 100), mins_left);
  draw_centred(tmp, 56, COLOR_DIM, 1);

  // WPM row with swipe hints
  snprintf(tmp, sizeof(tmp), "%lu WPM", s_wpm);
  gfx->setTextSize(1);
  gfx->setTextColor(COLOR_DIM);
  gfx->setCursor(8, 74);
  gfx->print("< slower");
  draw_centred(tmp, 74, COLOR_WHITE, 1);
  gfx->setTextColor(COLOR_DIM);
  gfx->setCursor(gfx->width() - 56, 74);
  gfx->print("faster >");

  // Tap hint
  draw_centred("tap to resume", 95, COLOR_ACCENT, 1);
}

void screen_library(void)
{
  gfx->fillScreen(COLOR_BLACK);
  draw_centred("Library", 4, COLOR_WHITE, 1);
  gfx->fillRect(0, 15, gfx->width(), 1, COLOR_DARK);

  if (s_book_count == 0) {
    draw_centred("No .txt files found", 80, COLOR_DIM, 1);
    draw_centred("Add .txt to SD card", 95, COLOR_DIM, 1);
    return;
  }

  int y = 22;
  for (int i = 0; i < s_book_count && y < gfx->height() - 14; i++) {
    bool sel = (i == s_book_sel);
    if (sel) gfx->fillRect(0, y-1, gfx->width(), 13, COLOR_HIGHLIGHT);
    gfx->setTextSize(1);
    gfx->setTextColor(sel ? COLOR_ACCENT : COLOR_WHITE);
    gfx->setCursor(8, y);
    gfx->print(s_books[i].name);
    y += 15;
  }

  draw_centred("tap=open  swipe=scroll", gfx->height()-12, COLOR_DIM, 1);
}

void screen_finished(void)
{
  gfx->fillScreen(COLOR_BLACK);
  draw_centred("Finished!", 60, COLOR_ACCENT, 2);
  draw_centred(s_title.c_str(), 95, COLOR_WHITE, 1);
  draw_centred("Returning to library...", 115, COLOR_DIM, 1);
}

// ═══════════════════════════════════════════════════════
// SD CARD
// ═══════════════════════════════════════════════════════

bool sd_begin(void)
{
  if (!SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0, SD_D1, SD_D2, SD_D3)) {
    Serial.println("SD pin setup failed!");
    return false;
  }
  if (!SD_MMC.begin()) {
    Serial.println("SD card mount failed");
    return false;
  }

  uint8_t cardType = SD_MMC.cardType();
  if (cardType == CARD_NONE) {
    Serial.println("No SD card attached");
    return false;
  }

  Serial.printf("SD card mounted — %.0fMB\n",
    (float)SD_MMC.cardSize() / (1024 * 1024));
  return true;
}

int sd_scan(void)
{
  s_book_count = 0;
  File root = SD_MMC.open("/");
  if (!root) {
    Serial.println("Failed to open SD root");
    return 0;
  }

  File f = root.openNextFile();
  while (f && s_book_count < MAX_BOOKS) {
    if (!f.isDirectory()) {
      String fname = String(f.name());
      if (fname.endsWith(".txt") || fname.endsWith(".TXT")) {
        String name = fname;
        name.replace(".txt", "");
        name.replace(".TXT", "");
        strncpy(s_books[s_book_count].name, name.c_str(), 63);
        s_books[s_book_count].name[63] = '\0';
        snprintf(s_books[s_book_count].path, 127, "/%s", fname.c_str());
        Serial.printf("Found: %s\n", s_books[s_book_count].name);
        s_book_count++;
      }
    }
    f = root.openNextFile();
  }

  Serial.printf("Total books found: %d\n", s_book_count);
  return s_book_count;
}

// ═══════════════════════════════════════════════════════
// WORD TOKENISER
// ═══════════════════════════════════════════════════════

int count_words(void)
{
  int count = 0;
  bool in_word = false;
  for (int i = 0; i < (int)s_text.length(); i++) {
    char c = s_text[i];
    bool space = (c == ' ' || c == '\n' || c == '\r' || c == '\t');
    if (!space && !in_word) { count++; in_word = true; }
    else if (space)           in_word = false;
  }
  return count;
}

String get_word(int index)
{
  int count = 0;
  int start = 0;
  bool in_word = false;

  for (int i = 0; i <= (int)s_text.length(); i++) {
    char c = (i < (int)s_text.length()) ? s_text[i] : ' ';
    bool space = (c == ' ' || c == '\n' || c == '\r' || c == '\t');

    if (!space && !in_word) {
      start   = i;
      in_word = true;
    } else if (space && in_word) {
      if (count == index) {
        String word = s_text.substring(start, i);
        // Strip leading punctuation (keep apostrophes and hyphens)
        while (word.length() > 0 &&
               ispunct((unsigned char)word[0]) &&
               word[0] != '\'' && word[0] != '-')
          word.remove(0, 1);
        // Strip trailing punctuation
        while (word.length() > 0 &&
               ispunct((unsigned char)word[word.length()-1]))
          word.remove(word.length()-1);
        return word;
      }
      count++;
      in_word = false;
    }
  }
  return "";
}

// ═══════════════════════════════════════════════════════
// BOOK LOADING
// ═══════════════════════════════════════════════════════

void load_book(int index)
{
  if (index < 0 || index >= s_book_count) return;

  Serial.printf("Loading '%s'...\n", s_books[index].name);

  File f = SD_MMC.open(s_books[index].path);
  if (!f) {
    Serial.printf("Cannot open %s\n", s_books[index].path);
    return;
  }

  s_text = "";
  while (f.available()) s_text += (char)f.read();
  f.close();

  s_title      = String(s_books[index].name);
  s_word_index = 0;
  s_wpm        = WPM_DEFAULT;
  s_word_count = count_words();

  Serial.printf("Loaded: %d words\n", s_word_count);

  s_state        = STATE_READING;
  s_last_word_ms = millis();
}

// ═══════════════════════════════════════════════════════
// GESTURE HANDLER
// ═══════════════════════════════════════════════════════

void handle_gesture(Gesture g)
{
  switch (s_state) {

    case STATE_READING:
      if (g == GESTURE_TAP) {
        s_state = STATE_PAUSED;
        screen_paused();
      }
      else if (g == GESTURE_SWIPE_RIGHT) {
        s_wpm = min((uint32_t)WPM_MAX, s_wpm + WPM_STEP);
        Serial.printf("WPM: %lu\n", s_wpm);
      }
      else if (g == GESTURE_SWIPE_LEFT) {
        s_wpm = max((uint32_t)WPM_MIN, s_wpm - WPM_STEP);
        Serial.printf("WPM: %lu\n", s_wpm);
      }
      else if (g == GESTURE_LONG_PRESS) {
        s_state = STATE_LIBRARY;
        screen_library();
      }
      break;

    case STATE_PAUSED:
      if (g == GESTURE_TAP) {
        s_state        = STATE_READING;
        s_last_word_ms = millis();
      }
      else if (g == GESTURE_SWIPE_RIGHT) {
        s_wpm = min((uint32_t)WPM_MAX, s_wpm + WPM_STEP);
        screen_paused();
      }
      else if (g == GESTURE_SWIPE_LEFT) {
        s_wpm = max((uint32_t)WPM_MIN, s_wpm - WPM_STEP);
        screen_paused();
      }
      else if (g == GESTURE_LONG_PRESS) {
        s_state = STATE_LIBRARY;
        screen_library();
      }
      break;

    case STATE_LIBRARY:
      if (g == GESTURE_TAP) {
        load_book(s_book_sel);
        if (s_state == STATE_READING) {
          String w = get_word(s_word_index);
          screen_word(w.c_str());
        }
      }
      else if (g == GESTURE_SWIPE_RIGHT) {
        if (s_book_sel < s_book_count - 1) s_book_sel++;
        screen_library();
      }
      else if (g == GESTURE_SWIPE_LEFT) {
        if (s_book_sel > 0) s_book_sel--;
        screen_library();
      }
      break;

    default: break;
  }
}

// ═══════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════

void setup()
{
  Serial.begin(115200);
  Serial.println("SpeedReader booting...");

  // Hardware reset display
  pinMode(LCD_RST, OUTPUT);
  digitalWrite(LCD_RST, LOW);
  delay(10);
  digitalWrite(LCD_RST, HIGH);

  // Init display
  gfx->begin();
  lcd_reg_init();
  gfx->setRotation(1);    // Landscape orientation
  gfx->fillScreen(COLOR_BLACK);

  // Backlight on
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);

  // Show splash screen
  screen_splash();

  // Init touch
  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  touch.begin();
  Serial.println("Touch ready");

  // Init SD card
  if (sd_begin()) {
    sd_scan();
    if (s_book_count > 0) {
      s_state = STATE_LIBRARY;
      screen_library();
    }
  } else {
    Serial.println("SD not found — check card and pins");
  }

  Serial.printf("Ready — %d book(s) found\n", s_book_count);
}

// ═══════════════════════════════════════════════════════
// LOOP
// ═══════════════════════════════════════════════════════

void loop()
{
  // ── Touch handling ─────────────────────────────────
  if (touch.available()) {
    int tx = touch.data.x;
    int ty = touch.data.y;

    if (!s_touching) {
      // Fresh touch down
      s_touching       = true;
      s_touch_start_x  = tx;
      s_touch_start_y  = ty;
      s_touch_last_x   = tx;
      s_touch_last_y   = ty;
      s_touch_start_ms = millis();
    } else {
      // Finger still down — update last position
      s_touch_last_x = tx;
      s_touch_last_y = ty;

      // Detect swipe while still touching (more responsive)
      int dx  = s_touch_last_x - s_touch_start_x;
      int adx = abs(dx);
      int dy  = s_touch_last_y - s_touch_start_y;
      int ady = abs(dy);

      if (adx > SWIPE_THRESHOLD && adx > ady) {
        // Swipe detected mid-touch — fire immediately
        Gesture g = (dx > 0) ? GESTURE_SWIPE_RIGHT : GESTURE_SWIPE_LEFT;
        handle_gesture(g);
        // Reset start to prevent repeated firing
        s_touch_start_x = tx;
        s_touch_start_y = ty;
      }
    }
  } else if (s_touching) {
    // Finger lifted
    s_touching = false;
    uint32_t held = millis() - s_touch_start_ms;

    int dx  = s_touch_last_x - s_touch_start_x;
    int dy  = s_touch_last_y - s_touch_start_y;
    int adx = abs(dx);
    int ady = abs(dy);

    Gesture g = GESTURE_NONE;

    if (held >= LONG_PRESS_MS) {
      g = GESTURE_LONG_PRESS;
    } else if (adx < SWIPE_THRESHOLD && ady < SWIPE_THRESHOLD) {
      g = GESTURE_TAP;
    }
    // Swipes already handled above while touching

    if (g != GESTURE_NONE) handle_gesture(g);
  }

  // ── Word display timer ─────────────────────────────
  if (s_state == STATE_READING) {
    uint32_t ms_per_word = 60000UL / s_wpm;
    if (millis() - s_last_word_ms >= ms_per_word) {
      s_last_word_ms = millis();

      if (s_word_index >= s_word_count) {
        // End of book — show finished screen then return to library
        screen_finished();
        delay(3000);
        s_state    = STATE_LIBRARY;
        s_book_sel = 0;
        sd_scan();
        screen_library();
      } else {
        String w = get_word(s_word_index);
        s_word_index++;
        if (w.length() > 0) screen_word(w.c_str());
      }
    }
  }
}
