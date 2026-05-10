# SuperProbe ESP8266

Multi-function electronic test probe, adapted from the classic PIC16F870 Super Probe to run on **Heltec WiFi Kit 8** (ESP8266 with integrated OLED display).

## Features

21 measurement and signal generation modes:

- **Logic Probe** - High/Low/Float detection with pulse counting
- **Voltmeter** - 0-3.3V, 0-5V, or 0-25V (with external voltage dividers)
- **Frequency Counter** - Hz to MHz range with 1-second gate
- **Event Counter** - Rising edge counting
- **Capacitor Meter** - 1nF to 500µF
- **Inductance Meter** - 100nH to 1H (in progress)
- **Signal Generator** - 500Hz square wave output
- **Square Wave Generator** - Adjustable 1-9999 Hz (in progress)
- **PWM Generator** - Variable duty cycle (in progress)
- **Servo Output** - RC servo pulse generation (in progress)
- **Servo Input** - RC pulse width measurement (in progress)
- **Serial Generator** - 1200 to 115200 baud (in progress)
- **MIDI Generator** - 31250 baud note output (in progress)
- **IR 38kHz** - Infrared signal burst (in progress)
- **Digital Noise** - Pseudo-random generator (in progress)
- **Diode Tester** - Junction voltage measurement (in progress)
- **LED Tester** - Forward voltage at ~20mA (in progress)
- **Stopwatch** - Precision timer (in progress)

## Hardware Required

### Main Board
- **Heltec WiFi Kit 8** (ESP8266 with integrated 128×32 OLED SSD1306)
  - CPU: ESP8266 @ 160MHz
  - Flash: 4MB SPI
  - RAM: 520KB SRAM
  - OLED: 0.91" 128×32 on I2C (GPIO4 SDA, GPIO5 SCL)

### External Components

#### Buttons (Active-Low with internal pull-ups)
- Button 1 → GPIO0 (D3) - GND
- Button 2 → GPIO2 (D4) - GND
- Use 100nF debounce capacitors across buttons

#### Test Probe Network
```
Probe Tip
    ├─── GPIO12 (D6) ─────────────── Input/Frequency/Capacitor
    │
    ├─── 100kΩ ─── GPIO13 (D7) ──── Capacitor charge resistor
    │
    ├─── 10kΩ ──── GPIO16 (D0) ──── Logic probe pull-up/down
    │
    ├─── 470Ω ──── GPIO15 (D8) ──── LED/Diode test current limiter
    │
    └─── [Voltage Divider] ──────── A0 (Analog Input)
         
Voltage Dividers (for maximum range):
- 0-5V:   R1=4kΩ, R2=1kΩ (÷5)   → A0 gets 0-1V for 0-5V input
- 0-25V:  R1=24kΩ, R2=1kΩ (÷25) → A0 gets 0-1.3V for 0-25V input

Use a 3-position slide switch to select range and direct probe to correct divider.
```

#### Signal Output
- GPIO14 (D5) → Output probe tip (signal generator, IR, servo, etc.)

#### Power
- USB power for development
- 3.7V LiPo battery connector (built-in on Heltec WiFi Kit 8)
- All signals are 3.3V logic

## Software Setup

### 1. Arduino IDE Configuration

Install **Arduino IDE** and add ESP8266 board support:

1. File → Preferences
2. Additional Board Manager URLs:
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. Tools → Board Manager → Search "ESP8266" → Install **esp8266 by ESP8266 Community**

### 2. Select Board
- Tools → Board → Generic ESP8266 Module
- Tools → Upload Speed → 460800
- Tools → CPU Frequency → 160 MHz (for better timing accuracy)

### 3. Install Required Libraries

Via Arduino IDE Library Manager:
- **U8g2** by Oliver Krüger (for OLED display)
- **Servo** (built-in, but verify it's installed)

## Installation

1. Clone or download this project:
   ```bash
   git clone https://github.com/yourname/SuperProbe-ESP8266.git
   cd SuperProbe-ESP8266
   ```

2. Open `SuperProbe.ino` in Arduino IDE

3. Connect Heltec WiFi Kit 8 via USB

4. Select the correct COM port (Tools → Port)

5. Click **Upload** (or use Sketch → Upload)

6. Once uploaded, open Serial Monitor (115200 baud) to see debug messages

## Usage

### Menu Navigation
1. **Power on** - Display shows current mode
2. **Button 1** (D3) - Previous mode
3. **Button 2** (D4) - Next mode
4. **Hold both buttons** - Execute selected mode
5. **Any button during mode** - Return to menu

### OLED Display (128×32)
```
Line 1: Mode name (PROB, VOLT, FREQ, etc.)
Line 2: Current value or status
Line 3: Unit or additional info
Line 4: Instructions
```

### Example: Logic Probe
1. Navigate to "PROB" mode
2. Hold both buttons to start
3. Touch probe tip to test point
4. Display shows: HIGH, LOW, or FLOAT
5. Pulse counter resets every 2 seconds
6. Press any button to exit and return to menu

### Example: Voltmeter
1. Navigate to "VOLT" mode (0-3.3V)
2. Hold both buttons to start
3. Touch probe to test point
4. Voltage displayed with 3 decimal places
5. Auto-updates every 100ms
6. Press any button to exit

## Pin Assignments

| Function | GPIO | Pin | Notes |
|---|---|---|---|
| OLED SDA | 4 | D2 | I2C to SSD1306 |
| OLED SCL | 5 | D1 | I2C to SSD1306 |
| **Probe Input** | 12 | D6 | Frequency, logic, capacitor |
| **Probe Output** | 14 | D5 | Signal generation, servo, IR |
| **Power 100kΩ** | 13 | D7 | Capacitor charge, inductance |
| **Power 10kΩ** | 16 | D0 | Logic probe pull-up/down |
| **Power 470Ω** | 15 | D8 | LED/Diode test |
| Button 1 | 0 | D3 | Active-low with pull-up |
| Button 2 | 2 | D4 | Active-low with pull-up |
| ADC Input | A0 | A0 | 0-1V (0-3.3V input range) |
| UART TX | 1 | TX | Serial/MIDI output |
| UART RX | 3 | RX | Serial input |

## Schematic Notes

### Pull-up/Pull-down Strategy
- All power control pins are **active-low outputs** (logic LOW = resistor engaged)
- Resistors use **current limiting** at the output (not traditional pull-ups):
  - 100kΩ: Slow charge for capacitor measurement
  - 10kΩ: Logic probe level sensing
  - 470Ω: Safe LED/diode testing at ~20mA

### ADC Characteristics
- **10-bit resolution** (0-1023 for 0-3.3V)
- **Accuracy**: ±2% typical
- **Single channel** on A0
- **Voltage reference**: 3.3V internal

### Timing Limitations
- **Capacitor measurement**: ~1µs resolution, up to 100ms timeout
- **Frequency counter**: 1Hz to ~1MHz (higher frequencies require divider circuit)
- **Servo input**: 10µs to 2.5ms pulse width range

## Differences from Original PIC Version

| Feature | PIC16F870 | ESP8266 |
|---|---|---|
| CPU Speed | 20MHz | 80-160MHz |
| Display | 4× 7-segment LED | 128×32 OLED |
| GPIO Available | 17 (5 used for probe) | 9-11 available |
| ADC | 10-bit, 8 channels | 10-bit, 1 channel |
| Frequency Counter | Hardware TMR0 + prescaler | Software interrupt + timer |
| PWM / Signal Gen | Hardware CCP | Software PWM / tone() |
| UART | Hardware (1×) | Hardware (1×) + bitbang |
| RTC / Storage | Internal EEPROM | SPIFFS or RTC memory |
| NTSC Video | Yes | Disabled (timing too tight) |

## Development Status

✅ **Implemented:**
- Menu system with OLED display
- Logic Probe
- Voltmeter (0-3.3V)
- Frequency Counter
- Event Counter
- Capacitor Meter (basic)
- Signal Generator (500Hz)
- Button interrupt handling

🟡 **In Progress:**
- Inductance Meter
- Servo output / input
- Serial/MIDI generators
- Diode/LED testers
- PWM and noise generators

❌ **Not Planned:**
- NTSC video (timing too critical for ESP8266)

## Troubleshooting

### OLED not displaying
- Check I2C wiring (D1 = SCL, D2 = SDA)
- Verify U8g2 library is installed
- Try address 0x3C or 0x3D with I2C scanner

### Buttons not responding
- Check GPIO0 and GPIO2 are not held LOW during boot
- Verify pull-up capacitors are 100nF
- Ensure buttons are wired to GND when pressed

### Frequency measurement erratic
- Probe input needs stable signal (>50mV amplitude)
- Keep cables short (<1m) to reduce noise
- Add 100nF capacitor to probe input for stability

### ADC readings unstable
- Add 10µF capacitor across A0 and GND
- Keep analog input cable away from digital signals
- Use twisted pair for probe wire

## License

This project adapts and extends the original PIC16F870 Super Probe by Colin Mitchell.
Current ESP8266 adaptation: Open source for educational and hobbyist use.

## References

- **Original Super Probe**: https://www.talkingelectronics.com/projects/SuperProbeMkII/
- **Heltec WiFi Kit 8**: https://heltec.org/project/wifi-kit-8/
- **ESP8266 Documentation**: https://docs.espressif.com/projects/esp-idf/en/latest/esp8266/
- **U8g2 Library**: https://github.com/olikraus/u8g2

## Contact

For questions or improvements, feel free to open an issue or pull request.

---

**Version 1.0** - ESP8266 adaptation
**Compile & Upload**: Arduino IDE 1.8.x or later
