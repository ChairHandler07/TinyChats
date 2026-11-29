# TinyChats — ESP32 Touchscreen AI Chatbot

TinyChats is an ESP32-based touchscreen chatbot prototype. It uses an LVGL graphical interface on a 320 × 480 display and connects to the internet over Wi-Fi to send a user's message to the Groq Chat Completions API. The reply is then displayed in the chat interface.

The home screen also displays the local time and date (synchronized using NTP) and current weather information retrieved from Open-Meteo.

## Features

- Touchscreen-based chat interface with an on-screen keyboard
- AI-generated replies through the Groq API
- Wi-Fi connectivity on the ESP32
- Chat bubbles for user prompts and assistant replies
- Home screen with clock, date, and weather information
- LVGL animations and an interactive character

## Prototype gallery

**System architecture**

![TinyChats system architecture](./TinyChats5.png)

**Touchscreen interface**

![TinyChats interface 1](./TinyChats1.jpg)

![TinyChats interface 2](./TinyChats2.jpg)

![TinyChats interface 3](./TinyChats3.jpg)

![TinyChats interface 4](./TinyChats4.jpg)

## Hardware and software

### Hardware identified in the sketch

- ESP32 Dev Module / ESP32-WROOM-class board (confirm the exact board variant)
- 320 × 480 TFT touchscreen display
- GT911 touch controller

### Libraries and platform

- Arduino IDE with the ESP32 Arduino board package
- LVGL 8.x
- TFT_eSPI
- TAMC_GT911
- ArduinoJson
- ESP32 core libraries: WiFi, HTTPClient, WiFiClientSecure, Wire, and time

The TFT_eSPI display driver, pin configuration, and panel settings must match the actual display module. The touchscreen wiring and pin definitions are set in the sketch and may need adjustment for another board.

## Configure credentials

1. Copy `secrets.example.h` and rename the copy to `secrets.h`.
2. Open `secrets.h` and enter your own Wi-Fi SSID, Wi-Fi password, and Groq API key.
3. Keep `secrets.h` private. It is listed in `.gitignore` and must never be committed.
4. Open `TinyChats.ino` in Arduino IDE.
5. Select the correct ESP32 board and port, confirm the TFT_eSPI setup for your display, then compile and upload.

**Never put real credentials in the `.ino` file or commit `secrets.h`.** The example header contains placeholders only.

## API and network services

- **Groq:** The sketch sends messages to `https://api.groq.com/openai/v1/chat/completions` using the `llama-3.3-70b-versatile` model configured in the source. You need your own Groq API key and must follow the provider's current model and usage availability.
- **Open-Meteo:** The home screen requests current weather values for the coordinates configured in `weather_url`. Change the coordinates if you want a different location.
- **NTP:** The clock is synchronized using `pool.ntp.org` and a UTC+8 offset.

## Security notes

- The ESP32 connects directly to Groq. A key stored in device firmware can potentially be extracted from the device; this approach is suitable for a personal prototype, not for distributing devices with a shared private key. A backend proxy is safer for a deployed product.
- The current sketch calls `WiFiClientSecure::setInsecure()`, which disables TLS certificate verification. This should be replaced with certificate validation before using the project in a security-sensitive deployment.
- Do not publish Wi-Fi credentials, API keys, or other private configuration.

## Project structure

```text
TinyChats/
├── TinyChats.ino
├── README.md
├── secrets.example.h
├── .gitignore
├── TinyChats1.jpg
├── TinyChats2.jpg
├── TinyChats3.jpg
├── TinyChats4.jpg
└── TinyChats5.png
```

## Notes

This repository documents an embedded prototype. Exact display model, board variant, wiring diagram, and tested library versions should be added once confirmed against the physical build.
