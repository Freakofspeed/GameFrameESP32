# ESP32 Game Frame V2

An **ESP32 (`ESP-WROOM-32`)** port of Jeremy Williams' open-source
[GameFrameV2](https://github.com) 16×16 pixel art display,
expanded with **animated GIF playback**, a **dual-core mobile web controller**,
**wireless `.gif` / `.zip` uploads**, and **NTP clock sync**.

---

## Features

- **Original Game Frame Engine:** Plays 16×16 24-bit/32-bit `.bmp` image
  sequences with `config.ini` frame timing, panning, auto-brightness (ABC),
  digital clock mode, and the built-in Breakout mini-game.
- **Animated GIF Support:** Plays 16×16 `.gif` files stored in `/GIFs`
  alongside classic BMP animation folders.
- **Dual-Core Web Interface (`http://gameframe.local`):**
  - Runs the HTTP server on **Core 0** while keeping `FastLED` and SD reads
    isolated on **Core 1**.
  - Captive-portal Wi-Fi setup (`GameFrame-Setup` AP) via `WiFiManager`.
  - Live status badge, Power/Next controls, Play Mode, Brightness slider (1–7),
    Cycle Timer, and Scheduled Clock Popup (`1m`, `15m`, `30m`, `1h`).
  - Per-item **Skip** toggles saved to `/00system/skip.txt`.
  - Desktop browser upload for `.gif` files and `.zip` BMP sequence archives.
- **Automatic NTP Time Sync:** Syncs the DS3231 RTC automatically over Wi-Fi.

---

## Hardware Pinout (`ESP-WROOM-32`)

| Component | Module Pin | ESP32 GPIO | Notes |
| :--- | :--- | :--- | :--- |
| **WS2812B 16×16 Matrix** | DIN | **GPIO 13** | 5V power; 3.3V→5V level shifter recommended |
| **Button 001 (Next)** | Signal | **GPIO 25** | Active-HIGH (`INPUT_PULLDOWN`) |
| **Button 002 (Menu)** | Signal | **GPIO 26** | Active-HIGH (`INPUT_PULLDOWN`) |
| **Button 003 (Brightness)** | Signal | **GPIO 27** | Active-HIGH (`INPUT_PULLDOWN`) |
| **MicroSD Adapter (SPI)** | CS | **GPIO 5** | Powered via `5V` (`VIN`) |
| **MicroSD Adapter (SPI)** | SCK | **GPIO 18** | Hardware VSPI |
| **MicroSD Adapter (SPI)** | MOSI | **GPIO 23** | Hardware VSPI |
| **MicroSD Adapter (SPI)** | MISO | **GPIO 19** | Hardware VSPI |
| **DS3231 RTC (I2C)** | SDA | **GPIO 21** | Hardware I2C |
| **DS3231 RTC (I2C)** | SCL | **GPIO 22** | Hardware I2C |

---

## SD Card Structure

Format your microSD card as **FAT32** and copy the `/00system` folder and
animation folders from the original `GameFrameV2/sd/` directory:

```text
/
├── 00system/        # System icons, fonts, and skip.txt
├── GIFs/            # Place 16x16 .gif animations here
├── bird/            # BMP sequence folder (0.bmp, 1.bmp, config.ini)
└── ...
```

---

## Building & Flashing (PlatformIO)

1. Open this folder in **Visual Studio Code** with the **PlatformIO IDE** extension.
2. Ensure `IniFileLite` (from `GameFrameV2/libraries/IniFileLite`) is in `lib/`.
3. Click **Upload (`→`)** on the PlatformIO bottom toolbar.
4. On first boot, connect to the **`GameFrame-Setup`** Wi-Fi hotspot from your
   phone or PC to enter your Wi-Fi credentials, then open
   `http://gameframe.local`.

---

## Credits

- Original **Game Frame V2** firmware and assets by **Jeremy Williams**
  ([LEDSEQ.COM](https://ledseq.com) /
  [Jerware/GameFrameV2](https://github.com)).
