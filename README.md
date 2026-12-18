# Emotion Hardware

An ESP-IDF firmware project that displays animated facial expressions on a 128x64 I2C OLED display. Pressing a button cycles through seven expressions with a blinking transition effect.

## Expressions

- Neutral
- Happy
- Sad
- Angry
- Surprised
- Sleepy
- Winking

The display also performs an occasional idle blink and includes a gentle animation for the sleepy expression.

## Hardware

- ESP32-family development board supported by ESP-IDF
- 128x64 OLED display with an SSD1306-compatible controller
- Momentary push button
- Breadboard and jumper wires

## Pin Configuration

| Component | ESP32 pin |
| --- | ---: |
| OLED SDA | GPIO 8 |
| OLED SCL | GPIO 9 |
| OLED VCC | 3.3V |
| OLED GND | GND |
| Button | GPIO 4 |
| Button | GND |

The OLED and button use the ESP32 I2C and GPIO peripherals. Internal pull-ups are enabled for I2C and for the button input.

## Supported OLED Addresses

The firmware checks both common SSD1306 I2C addresses:

- `0x3C`
- `0x3D`

## Build and Flash

Install and configure an ESP-IDF environment, then run:

```sh
idf.py set-target esp32
idf.py build
idf.py -p <SERIAL_PORT> flash monitor
```

Replace `<SERIAL_PORT>` with the serial device for your board, such as `/dev/ttyUSB0` or `/dev/tty.usbserial-*` on macOS.

## Usage

1. Wire the OLED and button according to the pin table.
2. Build and flash the firmware.
3. Open the serial monitor.
4. Press the button to cycle through the expressions.

If the OLED is not detected, the firmware logs a connection warning and retries every second. Check the display address, power, ground, SDA, and SCL connections.
