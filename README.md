# SpeedReader
A touch controlled speed reader built on the Waveshare ESP32-S3 1.47" Touch LCD board. Load .txt files from an SD card, browse your library from a file menu, and read at a controlled WPM using RSVP (Rapid Serial Visual Presentation) one word at a time, straight to the screen.


# ESP32-S3 Speed Reader

A touch-controlled speed reader built on the [Waveshare ESP32-S3 1.47" Touch LCD](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.47) board. Load `.txt` files from an SD card, browse your library from a file menu, and read at a controlled WPM using RSVP (Rapid Serial Visual Presentation) — one word at a time, straight to the screen.

![Demo placeholder — add a short GIF here](docs/demo.gif)

---

## Features

- **File browser**  browse and select `.txt` books/files directly from the SD card menu
- **RSVP display**  one word at a time, auto-scaled to fit the screen
- **Touch controls**  tap to pause/resume, swipe to adjust WPM, long-press to return to library
- **Pause screen**  shows progress %, time remaining, and current WPM
- **SD card support**  SDMMC 4-bit interface; FAT32 format, `.txt` files in root

---

## Hardware

| Component | Details |
|-----------|---------|
| Board | Waveshare ESP32-S3 1.47" Touch LCD |
| Chip | ESP32-S3, 16MB Flash, 8MB PSRAM |
| Display | ST7789 / JD9853 SPI, 172×320 |
| Touch | CST816S I2C (addr 0x15) |
| Storage | MicroSD via SDMMC 4-bit |

### Pin Reference

**Display (SPI)**

| Signal | GPIO |
|--------|------|
| SCK | 38 |
| MOSI | 39 |
| CS | 21 |
| DC | 45 |
| RST | 40 |
| BL | 46 |

**Touch (CST816S I2C)**

| Signal | GPIO |
|--------|------|
| SDA | 42 |
| SCL | 41 |
| RST | 47 |
| INT | 48 |

**SD Card (SDMMC 4-bit)**

| Signal | GPIO |
|--------|------|
| CLK | 16 |
| CMD | 15 |
| D0 | 17 |
| D1 | 18 |
| D2 | 14 |
| D3 | 13 |

---

## Requirements

### Arduino IDE Setup

1. Install [Arduino IDE 2.x](https://www.arduino.cc/en/software)
2. Add the Espressif ESP32 board package:
   - Go to **File → Preferences**
   - Add this URL to *Additional boards manager URLs*:
     ```
     https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
     ```
   - Go to **Tools → Board → Boards Manager**, search for `esp32` and install **esp32 by Espressif Systems**

3. Select the board: **Tools → Board → ESP32 Arduino → ESP32S3 Dev Module**

4. Set these options under **Tools**:

| Setting | Value |
|---------|-------|
| PSRAM | OPI PSRAM |
| Flash Size | 16MB |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB Mode | Hardware CDC and JTAG |

### Libraries

Install via **Tools → Manage Libraries**:

| Library | Author | Purpose |
|---------|--------|---------|
| Arduino_GFX_Library | Moon On Our Nation | Display driver (ST7789 / JD9853) |
| CST816S | kostasl | Capacitive touch controller |

`SD_MMC` and `Wire` are included with the ESP32 Arduino core — no separate install needed.

---

## Build & Flash

1. Clone or download this repo and open `SpeedReader.ino` in Arduino IDE
2. Select the board and options listed above
3. Connect the board via USB-C
4. Select the correct port under **Tools → Port**
5. Click **Upload**

Open **Tools → Serial Monitor** at 115200 baud to see boot logs and word count output.

---

## Usage

1. Format a MicroSD card as FAT32 and copy `.txt` files to the root directory
2. Insert the card and power on the board
3. The library screen lists all `.txt` files found on the card

**Controls:**

| Gesture | Reading | Paused | Library |
|---------|---------|--------|---------|
| Tap | Pause | Resume | Open book |
| Swipe right | WPM +25 | WPM +25 | Next book |
| Swipe left | WPM −25 | WPM −25 | Previous book |
| Long press | Go to library | Go to library | — |

WPM range: 100 – 1000 (default 300)

---

## Known Quirks

- The display uses a JD9853 controller with a custom init sequence — the standard ST7789 init alone is not sufficient for this board
- Touch IC is CST816S at I2C address `0x15`. If touch is unresponsive, run an I2C scanner sketch to confirm the address on your specific board
- SD card pins must be set explicitly via `SD_MMC.setPins()` before calling `SD_MMC.begin()` — the ESP32-S3 default pins conflict with on-board flash

---

## License

MIT — see [LICENSE](LICENSE)
