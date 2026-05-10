# SuperProbe ESP8266 - Compilation & Upload Guide

## Quick Start (5 minutes)

### 1. Install Arduino IDE
Download from: https://www.arduino.cc/en/software

### 2. Add ESP8266 Board Support
1. File → Preferences
2. Paste in "Additional Board Manager URLs":
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. OK
4. Tools → Board Manager
5. Search "ESP8266" → Click install (v3.1.0 or newer)
6. Wait for installation (~200MB)

### 3. Install Required Libraries
1. Sketch → Include Library → Manage Libraries
2. Search "U8g2" → Install **U8g2** by Oliver Krüger (latest version)
3. Search "Servo" → Install **ESP8266Servo** (or use built-in Servo)
4. Close library manager

### 4. Configure Board Settings
1. Tools → Board → **Generic ESP8266 Module**
2. Tools → CPU Frequency → **160 MHz** (important for timing!)
3. Tools → Flash Size → **4MB (FS:2MB OTA:~1019KB)** (for Heltec)
4. Tools → Upload Speed → **460800** (or 921600 if available)
5. Tools → Port → Select your COM port

### 5. Download & Open Project
```bash
# Clone the repository
git clone https://github.com/yourname/SuperProbe-ESP8266.git
cd SuperProbe-ESP8266

# Or extract ZIP and open SuperProbe.ino in Arduino IDE
```

### 6. Compile & Upload
1. Connect Heltec WiFi Kit 8 via USB
2. Sketch → Upload (or press Ctrl+U)
3. Wait for compilation (~30-60 seconds)
4. Wait for upload (~10 seconds)
5. Serial monitor should show "SuperProbe ESP8266 Starting..."

---

## Detailed Compilation Process

### File Structure
```
SuperProbe-ESP8266/
├── SuperProbe.ino         ← Main sketch (opens in Arduino IDE)
├── config.h               ← Hardware configuration
├── modes.cpp              ← Mode implementations
├── README.md              ← User guide
├── SCHEMATIC.md           ← Hardware details
├── COMPILATION_GUIDE.md   ← This file
└── .gitignore             ← Git ignore list
```

### Compilation Steps (Behind the Scenes)

1. **Preprocessing**
   - Arduino IDE includes all headers
   - Expands #define macros
   - Combines SuperProbe.ino + modes.cpp

2. **Compilation** (Arduino + ESP8266 toolchain)
   - Compiles C++ → machine code
   - Generates object files (.o)
   - Links with ESP8266 libraries and U8g2

3. **Firmware Assembly**
   - Packs code into binary image
   - Adds SPIFFS filesystem (if used)
   - Creates .bin file for upload

4. **Upload** (esptool.py via serial)
   - Puts ESP8266 into bootloader mode
   - Erases flash memory
   - Writes firmware to 0x0000
   - Verifies checksum
   - Resets ESP8266

---

## Troubleshooting Compilation

### Error: "U8g2.h: No such file or directory"
**Solution:**
- Library Manager → Search "U8g2" → Click Install
- Close Arduino IDE completely
- Reopen and try again
- If still failing: delete Arduino15 folder and reinstall

### Error: "Serial Port COM3 already in use"
**Solution:**
- Close other Serial monitors (PuTTY, miniterm, etc.)
- Unplug/replug USB cable
- Try different USB port
- Restart Arduino IDE

### Error: "Failed to write to flash"
**Solution:**
- Download speed too fast: reduce to 115200
- USB cable bad: try different cable
- USB hub issue: connect directly to computer
- ESP8266 in bootloader mode stuck:
  ```
  - Unplug USB
  - Hold GPIO0 button
  - Plug USB (keep holding)
  - Release after 3 seconds
  - Try upload again
  ```

### Error: "espressif package not found"
**Solution:**
- Delete Arduino15 folder:
  - Windows: C:\Users\YourName\AppData\Local\Arduino15
  - Mac: ~/Library/Arduino15
  - Linux: ~/.arduino15
- Restart Arduino IDE
- Let it reinstall packages

### Compilation takes forever
**Solution:**
- First compile is slow (esp8266 toolchain overhead)
- Subsequent compiles should be fast
- If stuck: Sketch → Verify (compile only, no upload)

---

## Advanced: Command-Line Compilation

If Arduino IDE is too slow, use PlatformIO:

```bash
# Install PlatformIO
pip install platformio

# Create project structure
mkdir SuperProbe-PIO
cd SuperProbe-PIO
pio init -b heltec_wifi_kit_8 --project-option="framework=arduino"

# Copy source files into src/ directory
cp ../SuperProbe-ESP8266/*.cpp src/
cp ../SuperProbe-ESP8266/config.h include/

# Compile
pio run

# Upload
pio run --target upload

# Open Serial Monitor
pio device monitor --baud 115200
```

---

## Verification: What You Should See

### Serial Monitor Output (115200 baud):
```
SuperProbe ESP8266 Starting...
GPIO configured
OLED initialized
Setup complete.
```

### OLED Display:
```
Line 1: "SuperProbe v1.0"
Line 2: "ESP8266 v1.0"
Line 3: (splash screen)
Line 4: (version number)
```

After 2 seconds:
```
Line 1: "Mode: PROB"
Line 2: "Press to select"
Line 3: "Hold for options"
Line 4: (blank)
```

### Buttons:
- Press Button1 → Mode changes backward
- Press Button2 → Mode changes forward
- Hold both → Enters selected mode

---

## Post-Compilation Checks

### 1. OLED Display Test
```cpp
// In menu, you should see:
// - Mode names changing (PROB, VOLT, FREQ, etc.)
// - No garbage text
// - Clean, crisp font
// - All 4 lines used effectively
```

### 2. Button Test
```cpp
// In Serial Monitor, add:
void setup() {
  Serial.begin(115200);
  pinMode(BUTTON1_PIN, INPUT_PULLUP);
  pinMode(BUTTON2_PIN, INPUT_PULLUP);
}

void loop() {
  if (digitalRead(BUTTON1_PIN) == 0) Serial.println("Button1");
  if (digitalRead(BUTTON2_PIN) == 0) Serial.println("Button2");
  delay(100);
}
```

### 3. GPIO Output Test
```cpp
// Test probe outputs work
pinMode(PROBE_OUTPUT, OUTPUT);
digitalWrite(PROBE_OUTPUT, HIGH);  // Should read ~3.3V on D5
digitalWrite(PROBE_OUTPUT, LOW);   // Should read ~0V on D5
```

### 4. ADC Input Test
```cpp
void loop() {
  int adcValue = analogRead(ADC_PIN);
  float voltage = (adcValue / 1023.0) * 3.3;
  Serial.print("ADC: ");
  Serial.println(voltage);
  delay(100);
}
```

---

## Optimization Tips

### Reduce Sketch Size
If you hit flash size limits:
1. Remove unused modes (comment out in executeMode())
2. Use PROGMEM for string constants:
   ```cpp
   const char mode_name[] PROGMEM = "FREQ";
   ```
3. Disable WiFi and other ESP8266 features in compile settings

### Improve Timing Accuracy
1. Set CPU frequency to **160 MHz** (Tools menu)
2. Use **hardware interrupts** for frequency/event counting
3. Use `micros()` instead of `millis()` for sub-millisecond timing
4. Disable WiFi and interrupts during critical measurements

### Reduce Power Consumption
1. Disable WiFi:
   ```cpp
   WiFi.mode(WIFI_OFF);
   WiFi.forceSleepBegin();
   ```
2. Run at 80 MHz when not measuring
3. Sleep between measurements (LightSleep mode)

---

## Board Selection Deep Dive

### Why "Generic ESP8266 Module"?
The Heltec WiFi Kit 8 is not a standard Arduino board, so:
- Use "Generic ESP8266 Module"
- Set Flash Size to 4MB
- Most other settings are flexible

### Alternative: Heltec Custom Board Definition
Some users compile a custom board.txt for Heltec. If you want that:
1. Download: https://github.com/HelTecAutomation/WiFi_Kit_8
2. Copy board definitions to Arduino packages folder
3. Select "Heltec WiFi Kit 8" from Tools → Board

But Generic ESP8266 Module should work fine.

---

## Flashing via Command Line (Advanced)

### Prerequisites
```bash
pip install esptool
```

### Get Binary File
1. Sketch → Export Compiled Binary (creates .bin file)
2. Find file in sketch folder

### Erase Flash
```bash
esptool.py --port COM3 --baud 460800 erase_flash
```

### Flash Firmware
```bash
esptool.py --port COM3 --baud 460800 write_flash 0x0000 SuperProbe.ino.bin
```

### Verify
```bash
esptool.py --port COM3 --baud 115200 read_flash 0x0000 0x100 dump.bin
```

---

## Final Checklist Before First Use

- [ ] ESP8266 board support installed
- [ ] U8g2 library installed
- [ ] Serial COM port selected correctly
- [ ] CPU Frequency set to 160 MHz
- [ ] Upload speed 460800
- [ ] Compilation succeeds (no red errors)
- [ ] Upload completes (no errors)
- [ ] OLED shows splash screen
- [ ] Menu displays correctly
- [ ] Buttons respond in menu
- [ ] Serial monitor shows debug messages

---

## Useful Links

- **Arduino IDE Download**: https://www.arduino.cc/en/software
- **ESP8266 Board Manager**: http://arduino.esp8266.com/stable/
- **U8g2 Library GitHub**: https://github.com/olikraus/u8g2
- **ESP8266 Documentation**: https://docs.espressif.com/
- **PlatformIO Home**: https://platformio.org/

---

**Happy compiling!**

For compilation issues, check:
1. Serial Monitor output (Tools → Serial Monitor)
2. Arduino IDE compiler output (expand error messages)
3. Pin configuration in config.h matches your hardware
4. All libraries installed (Sketch → Include Library → Manage Libraries)
