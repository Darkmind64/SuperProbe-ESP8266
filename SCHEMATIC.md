# SuperProbe ESP8266 - Hardware Schematic

## Block Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                    HELTEC WiFi Kit 8                            │
│                   (ESP8266 + SSD1306 OLED)                      │
│                                                                 │
│  ┌──────────────────────────────────────────────────────────┐  │
│  │ ESP8266 Core (160 MHz Tensilica L06)                    │  │
│  │ - 4MB Flash SPI                                         │  │
│  │ - 520KB SRAM                                            │  │
│  └──────────────────────────────────────────────────────────┘  │
│           │           │              │                         │
│    I2C    │     GPIO  │    ADC      │    UART                │
│    (D1/D2)│    (D0-D8)│    (A0)     │    (TX/RX)             │
│           │           │              │                         │
│  ┌────────┴────┐   ┌──┴───────┐  ┌──┴──┐  ┌────────┐        │
│  │ SSD1306     │   │GPIO Logic│  │ADC  │  │UART TX│        │
│  │ 128×32 OLED │   │Probe Pin │  │(A0) │  │(GPIO1)│        │
│  │(0x3C Addr)  │   │          │  │     │  │       │        │
│  └─────────────┘   └──────────┘  └─────┘  └───┬───┘        │
│         │               │            │         │              │
└─────────┼───────────────┼────────────┼─────────┼──────────────┘
          │               │            │         │
     [Display]      [Probe Network]  [ADC]   [MIDI/Serial]
```

---

## Detailed Pin Connections

### 1. OLED Display (Already Integrated)
```
Heltec WiFi Kit 8 Pin Header:
┌────┬────┬────┬────┐
│ D1 │ D2 │ TX │ RX │  (Top header)
├────┼────┼────┼────┤
│SCL │SDA │ 1  │ 3  │  (GPIO numbers)
└────┴────┴────┴────┘

D1 (GPIO5)  = SCL (I2C Clock)    ──→ SSD1306 SCL
D2 (GPIO4)  = SDA (I2C Data)     ──→ SSD1306 SDA
GND                              ──→ SSD1306 GND
3.3V                             ──→ SSD1306 VDD

I2C Address: 0x3C (verify with I2C scanner if needed)
Voltage: 3.3V only (no 5V on OLED!)
```

### 2. Push Buttons (External, Add These)
```
Button 1 (Menu Up/Previous Mode):
  Heltec D3 (GPIO0) ──┬──── GND
                      │
                   [100nF]
                      │
                     GND

Button 2 (Menu Down/Next Mode):
  Heltec D4 (GPIO2) ──┬──── GND
                      │
                   [100nF]
                      │
                     GND

⚠️  WARNING: GPIO0 and GPIO2 are boot pins!
    Never hold LOW during power-on.
    The 100nF capacitors help with debouncing.
```

### 3. Test Probe Network

```
                  ┌─────────────────────────────────────┐
                  │      EXTERNAL PROBE NETWORK         │
                  └─────────────────────────────────────┘

Probe Tip ──┬────────────────────────────────────────────┐
            │                                             │
            ├─ [100kΩ] ──→ D7 (GPIO13)  [PROBE_POWER_100K]
            │
            ├─ [10kΩ] ───→ D0 (GPIO16)  [PROBE_POWER_10K]
            │
            ├─ [470Ω] ───→ D8 (GPIO15)  [PROBE_POWER_470]
            │
            ├──────────────→ D6 (GPIO12) [PROBE_INPUT] (digital/frequency)
            │
            ├──────────────→ A0          [ADC_PIN] (analog measurement)
            │               │
            │           ┌───┴──────┬──────┐
            │           │          │      │
            │        [R1-div]  [R2-div]  [C-bypass]
            │           │          │      │
            │           GND        │     GND
            │                      │
            └──────────────────────┴──────────────────── GND
                                  
[100kΩ, 10kΩ, 470Ω resistors go from Probe Tip to GPIO outputs]
[When GPIO is LOW, resistor is "engaged" (connected to 3.3V internally)]
[When GPIO is HIGH, resistor is "disabled" (floating)]

R1-div, R2-div: Voltage dividers (see below)
C-bypass: 10µF capacitor for ADC noise filtering
```

### 4. Voltage Measurement Dividers (On Probe Input)

#### For 0-5V Range:
```
Probe Tip ──┬─── R1 (4.7kΩ) ───┬──→ A0 (0-1V) ──→ [10µF cap] ─→ GND
            │                  │
            └──── R2 (1kΩ) ────┘
                  │
                 GND

Voltage conversion: V_actual = V_measured × (5V / 1V)
                           = ADC_value × (5.0 / 1023.0)
```

#### For 0-25V Range:
```
Probe Tip ──┬─── R1 (24kΩ) ───┬──→ A0 (0-1.3V) ──→ [10µF cap] ─→ GND
            │                 │
            └──── R2 (1kΩ) ────┘
                  │
                 GND

Voltage conversion: V_actual = V_measured × (25V / 1.3V)
                           = ADC_value × (25.0 / 1023.0)
```

#### Switch Selection:
```
3-position slide switch:
  Position 1: Probe Tip → [100kΩ network only] (logic probe)
  Position 2: Probe Tip → [R1/R2 divider ÷5] (0-5V voltmeter)
  Position 3: Probe Tip → [R1/R2 divider ÷25] (0-25V voltmeter)

Each position routes to different GPIO and ADC path.
```

### 5. Output Probe (Signal Generation)

```
D5 (GPIO14) ────→ 470Ω Series Resistor ───→ Probe Output Tip
                          │
                         GND (when low)
                         
Max output current: 12mA @ 3.3V
Can drive:
  - 38kHz IR LED (with 470Ω)
  - RC servo control signal
  - Square wave logic analyzer
  - Audio signal (with filter)
```

### 6. Complete Pin Summary

| Heltec Header | GPIO | ESP8266 Pin | Function | Direction | Notes |
|---|---|---|---|---|---|
| D0 | 16 | GPIO16 | PROBE_POWER_10K | OUT | Pull-up for logic probe |
| D1 | 5 | GPIO5 | OLED_SCL | I2C | Already wired to OLED |
| D2 | 4 | GPIO4 | OLED_SDA | I2C | Already wired to OLED |
| D3 | 0 | GPIO0 | BUTTON1 | IN | Active-low, boot pin ⚠️ |
| D4 | 2 | GPIO2 | BUTTON2 | IN | Active-low, boot pin ⚠️ |
| D5 | 14 | GPIO14 | PROBE_OUTPUT | OUT | Signal generation |
| D6 | 12 | GPIO12 | PROBE_INPUT | IN | Frequency, logic, cap |
| D7 | 13 | GPIO13 | PROBE_POWER_100K | OUT | Capacitor charge |
| D8 | 15 | GPIO15 | PROBE_POWER_470 | OUT | LED/diode test |
| TX | 1 | GPIO1 | SERIAL_TX | OUT | Serial/MIDI output |
| RX | 3 | GPIO3 | SERIAL_RX | IN | Serial input |
| A0 | - | GPIO17 | ADC_PIN | IN | 0-1V analog input |
| GND | - | - | Ground | - | Common return |
| 3V3 | - | - | Power | IN | 3.3V supply |

---

## Physical Layout Recommendations

### Probe Assembly
```
    ┌─────────────────────┐
    │  Probe Tip          │  (Sharp point or BNC connector)
    │  (Signal wire)      │
    └────────┬────────────┘
             │
      ┌──────┴──────┐
      │  100kΩ ──→ D7
      │   10kΩ ──→ D0
      │  470Ω  ──→ D8
      │           
      │  to A0 (via divider)
      │  to D6 (digital)
      │  to GND
      │
    ┌─┴──────────────┐
    │ 4-turn shielded│  (Twisted pair SH Ø6mm)
    │ probe cable    │  (Red: signal, Black: GND)
    └─┬──────────────┘
      │
      └──→ [Heltec WiFi Kit 8 Pin Headers]
```

### PCB / Breadboard Assembly
```
Optional: Design a small breakout board with:
  - 10x connectors for GPIO (D0-D8, TX, RX)
  - 4x connectors for resistor network
  - 2x connectors for buttons
  - 3x connectors for voltage divider selectors
  - Terminal block for probe cables

Fritzing diagram recommended for clarity.
```

---

## Power Supply

### Heltec WiFi Kit 8 Built-in Features:
- USB power input with protection
- 3.7V LiPo battery connector (SH1.25-2)
- Integrated charge management (TP4054)
- Overcharge protection
- USB/Battery auto-selection

### Probe Network Power:
- All resistors draw current from **GPIO pins** (not directly from 3.3V rail)
- Typical GPIO output current: 12mA max (safe for 3.3V → 100kΩ → probe)
- For **0-25V input range**: Voltage divider resistors drop most voltage
  - R1 (24kΩ) limits current from probe to ~140µA max (safe)
  - R2 (1kΩ) provides voltage reference to ADC (~3.3mA)

### Current Budget:
| Component | Current | Notes |
|---|---|---|
| OLED display | ~5mA | I2C, continuous |
| ESP8266 core | ~80mA | WiFi off (GPIO doesn't power it) |
| GPIO14 output | ~12mA | Signal generation max |
| GPIO logic | ~5mA | Pull-ups, all 4 at once |
| **Total (typical)** | **~102mA** | With WiFi off |
| **Total (WiFi on)** | **~150-200mA** | WiFi transmission peaks |

LiPo battery: 3000mAh @ 3.7V
- Continuous: ~30 hours
- Intermittent: ~50+ hours

---

## Troubleshooting Checklist

### OLED Not Displaying
```
☐ Is D1 (GPIO5) connected to OLED SCL?
☐ Is D2 (GPIO4) connected to OLED SDA?
☐ Is GND connected?
☐ Is 3.3V supplied (no 5V!)?
☐ Is I2C address 0x3C? (try 0x3D if not)
☐ U8g2 library installed?
☐ Try I2C scanner: https://bit.ly/i2c-scanner
```

### Buttons Not Responding
```
☐ Are 100nF debounce caps installed?
☐ GPIO0 and GPIO2 not held LOW during boot?
☐ Buttons wired to GND when pressed?
☐ Using INPUT_PULLUP mode?
☐ Serial monitor shows button ISR firing?
```

### ADC Readings Unstable
```
☐ Is 10µF bypass capacitor on A0-GND present?
☐ Probe cable shielded and twisted?
☐ Is probe cable <1m long?
☐ Any noise sources nearby (motors, RF)?
☐ Ground connected properly at probe end?
```

### Frequency Counter Not Counting
```
☐ Input signal >50mV amplitude?
☐ Is GPIO12 configured as INPUT?
☐ Interrupt attached to GPIO12?
☐ Signal frequency <1MHz (or use prescaler)?
☐ Gate time exactly 1 second?
```

---

## Alternative Configurations

### Wireless Feature (Optional)
Heltec WiFi Kit 8 has WiFi capability disabled by default in this sketch.
To enable remote control:
```cpp
#include <WiFi.h>
#include <WebServer.h>

// Create web interface for mode selection
// Send measurement data via HTTP/WebSocket
```

### Battery Monitoring
```cpp
// Read battery voltage via built-in ADC
// Heltec has battery divider: battery_voltage = (ADC * 2) + 0.1
float battery_voltage = analogRead(A0) * 2.0 / 1023.0 + 0.1;
```

### EEPROM Storage
```cpp
// Save last mode, baud rate, MIDI channel
#include <EEPROM.h>
// Or use LittleFS for file storage
```

---

## Component List

### Essentials:
- 1× Heltec WiFi Kit 8 (ESP8266 + OLED)
- 2× Tactile push buttons (6×6×7mm)
- 4× 100nF ceramic capacitors (debounce + bypass)
- 2× 10µF electrolytic capacitors (ADC filtering)
- 1× 100kΩ resistor (capacitor charge)
- 1× 10kΩ resistor (logic probe)
- 1× 470Ω resistor (LED/diode test)
- 4× 2.54mm male header pins (buttons, diagnostics)

### Optional:
- 1× 4.7kΩ resistor (0-5V divider)
- 1× 24kΩ resistor (0-25V divider)
- 1× 1kΩ resistor (voltage divider common)
- 1× 3-position slide switch (range selection)
- 1× BNC connector (probe tip, if not using wire)
- Shielded twisted pair cable (4-conductor, ~2m)
- Shrink tubing and heat-shrink boots
- 0.1" Perforated PCB or breadboard

---

**Generated for SuperProbe ESP8266 v1.0**
**Last Updated: 2026-05-10**
