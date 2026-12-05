# ESP32-S3 Firmware — WiFi Bridge

Acts as the wireless gateway between the STM32F4 microcontroller and the cloud/dashboard over WiFi.

## Team Owners
* **Developer 3:** `@github-username-3`
* **Developer 4:** `@github-username-4`

## Responsibilities
* **UART Bridge:** Receive sensor packets from the STM32F4 and forward remote control commands (buzzer/RGB) back to the STM32F4.
* **WiFi Manager:** Maintain stable WiFi connection with automatic reconnect handling.
* **Cloud / API Client:** Publish telemetry and subscribe to control payloads via MQTT / HTTP.

## Build and run locally

1. Install the ESP32 board core, ArduinoJson 7, and PubSubClient in Arduino IDE.
2. Copy `secrets.h.example` to `secrets.h` in this folder. Enter your Wi-Fi
   credentials and the ESP32 device's NETPIE client ID, token, and optional
   secret. Use an empty string if the device has no secret.
3. Build and upload for your ESP32-S3 board. The CI board profile is
   `esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc`.
4. Open the serial monitor at 115200. Valid telemetry from the STM32 appears
   there even when Wi-Fi or MQTT is down.

The UART wiring, commands, and NETPIE topics are in the
[wiring and protocol guide](../docs/wiring-pinout.md).
