# STM32F4 Firmware — Sensor & Actuator Node

Handles real-time hardware interfacing for the **KY-021**, **KY-012**, and **KY-016** modules and communicates state/commands with the ESP32-S3 over UART.

## Team Owners
* **Developer 1:** `@github-username-1`
* **Developer 2:** `@github-username-2`

## Responsibilities
* **KY-021 (Magnetic Reed Switch):** Read digital state (interrupt or polling) to detect magnet presence.
* **KY-012 (Active Buzzer):** Trigger audible alerts based on sensor events or remote commands from the ESP32-S3.
* **KY-016 (RGB LED):** Drive 3 PWM channels (`R`, `G`, `B`) for status indication and color control.
* **UART Bridge:** Send formatted sensor telemetry to the ESP32-S3 and parse incoming control commands.

## Build & Flash Instructions
1. Open the `.ioc` / project file in **STM32CubeIDE** (or your configured toolchain).
2. Build the project (`Ctrl + B` / `Cmd + B`).
3. Connect the ST-Link programmer and click **Run / Debug** to flash the STM32F4.

## Verify UART and the alarm

Connect a 3.3 V USB-to-UART adapter to USART1 using the
[wiring and protocol guide](../docs/wiring-pinout.md), then use 115200 8N1
with a newline after each command. ST-Link Virtual COM on USART2 also shows
telemetry. Commands are received on USART1.

1. With the magnet away (closed), send `{"rgb":[0,255,0]}` and check for green.
2. Bring the magnet near the reed switch (open). Check for red, buzzer on, and `"alarm":1`.
3. Send `{"rgb":[0,0,0]}` during the alarm and verify that the LED stays red.
4. Close the door and verify that the alarm stays active. Open again and send
   `{"ack":1}` while the door is still open. Check that the buzzer turns off,
   the LED returns to green, and the alarm stays cleared.
5. Close and reopen the door to trigger a new alarm.
