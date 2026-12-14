# STM32F401CCU6 — ADC + UART Study

Read a potentiometer on **PA0** with **ADC1**, print the digital value on **USART1 TX (PA9)**.

## Wiring

| Signal        | Pin  | Connection                                      |
|---------------|------|-------------------------------------------------|
| Pot wiper     | PA0  | Middle pin of potentiometer                     |
| Pot end A     | —    | **3.3 V** (same rail as MCU VDD)                |
| Pot end B     | —    | **GND**                                         |
| UART TX       | PA9  | → USB-UART **RX**                               |
| UART RX       | PA10 | ← USB-UART **TX** (optional for this demo)      |
| Common GND    | GND  | MCU GND ↔ USB-UART GND                          |

Use any pot (e.g. 10 kΩ). **Never** put more than 3.3 V on PA0.

```
  3V3 ----[ pot ]---- GND
              |
             PA0
```

## What you should see

Serial monitor at **115200 8N1**, about 10 lines/s:

```
ADC ready: PA0 (IN0), 12-bit, Vref=3300 mV
ADC=   0     0 mV
ADC=2048  1650 mV
ADC=4095  3300 mV
```

| Field   | Meaning                                      |
|---------|----------------------------------------------|
| `ADC=`  | Raw 12-bit result (**0…4095**)               |
| `mV`    | Estimate: `raw * 3300 / 4095` (assumes 3.3 V Vref) |

Turn the pot → value should sweep from near 0 to near 4095.

## How it works (short)

1. **PA0** set to analog mode → **ADC1 channel 0**.
2. Each loop: software-start one conversion, poll until done, read `DR`.
3. Format the number and send it with **USART1** on **PA9**.

## Build & flash (PlatformIO)

```bash
cd adc
pio run -t upload
pio device monitor
```

Needs ST-Link (or change `upload_protocol` to `dfu`). Adjust `monitor_port` in `platformio.ini` if needed.

## Project layout

```
platformio.ini
src/main.c      ← ADC + UART
README.md
```
