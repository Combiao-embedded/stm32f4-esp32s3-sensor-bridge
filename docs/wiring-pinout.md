# Hardware Wiring & UART Bridge Specification

> **Voltage Warning:** Both the **STM32F4** and **ESP32-S3** operate at **3.3V logic**. Do not feed 5V signals into any GPIO pin on either board.

---

## 1. STM32F4 Pinout (Sensors & Actuators)

| Module | Module Pin | STM32F4 Pin | Mode / Peripheral | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **KY-021** (Reed Switch) | `S` (Signal) | `PC0` | `GPIO_Input` (or `EXTI`) | Digital read (`0` or `1`) |
| | `+` (Middle) | `3V3` | Power | 3.3V supply |
| | `-` | `GND` | Ground | Common GND |
| **KY-012** (Active Buzzer) | `S` (Signal) | `PC1` | `GPIO_Output` | `HIGH` = ON, `LOW` = OFF |
| | `-` | `GND` | Ground | Common GND |
| **KY-016** (RGB LED) | `R` | `PA6` | `TIM3_CH1` (PWM) | Red channel (0–255) |
| | `G` | `PA7` | `TIM3_CH2` (PWM) | Green channel (0–255) |
| | `B` | `PB0` | `TIM3_CH3` (PWM) | Blue channel (0–255) |
| | `-` | `GND` | Ground | Common cathode GND |

---

## 2. STM32F4 ↔ ESP32-S3 UART Connection

* **Baud Rate:** `115200` bps (`8N1` — 8 data bits, no parity, 1 stop bit)
* **Crossover Rule:** `TX` connects to `RX`, and `RX` connects to `TX`.

| STM32F4 Pin | ESP32-S3 Pin | Signal Direction | Notes |
| :--- | :--- | :--- | :--- |
| `PA9 (USART1_TX)` | `GPIO18 (RX)` | STM32 → ESP32 | Telemetry data |
| `PA10 (USART1_RX)` | `GPIO17 (TX)` | ESP32 → STM32 | Control commands |
| `GND` | `GND` | Shared Reference | **Must be connected together** |

---

## 3. UART Data Packet Format

All messages are newline-terminated (`\n`) JSON strings so both teams can easily debug over a serial monitor.

### Alarm behaviour

The reed input is pulled high with no magnet, which reports a closed door.
A magnet closes the contact and pulls the input low, which reports an open door. When the door opens, the
STM32 saves the buzzer and RGB settings, turns on the buzzer, and sets RGB to
red. Closing the door leaves the alarm active. While it is active, the STM32
ignores manual actuator commands. Acknowledge clears the alarm and restores the
saved settings. If the door is still open, it must close and open again before
another alarm can trigger. A door already open at startup triggers after debounce.

### STM32F4 telemetry

The STM32 sends telemetry every 500 ms and after debounced door transitions and
accepted control commands.

```json
{"reed":1,"alarm":1,"buzzer":1,"rgb":[255,0,0]}
```

| Key | Values | Meaning |
| :--- | :--- | :--- |
| `reed` | `0` / `1` | `1` = door open (magnet present) |
| `alarm` | `0` / `1` | `1` = alarm latched, waiting for acknowledge |
| `buzzer` | `0` / `1` | Buzzer off/on |
| `rgb` | `[r,g,b]` (0-255) | `[0,0,0]` = light off |

## 4. NETPIE and Dashboard

The ESP32 publishes the latest received telemetry to `@shadow/data/update`
as `{"data":{...}}`, at most once every 500 ms. The `seq` counter advances on
each successful publish of received telemetry. When UART updates stop, the
counter stops changing so the dashboard can detect that the board is offline.

The dashboard sends JSON to the NETPIE message topic `@msg/cmd`. The ESP32
validates each command and sends it as one JSON line over UART. Use one field
per message:

```json
{"buzzer":0}
{"rgb":[0,0,255]}
{"ack":1}
```
