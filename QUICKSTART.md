# SuperProbe ESP8266 - Quick Start (5 Minutes)

## What You Need

1. **Heltec WiFi Kit 8** (~$20) - [AliExpress](https://www.aliexpress.com/) or [Amazon](https://amazon.com/)
2. **USB Cable** (USB-C, comes with board)
3. **2 Push Buttons** (6×6×7mm)
4. **Resistors**: 100k, 10k, 470Ω
5. **Capacitors**: 100nF (4×), 10µF (2×)

## Step 1: Install Arduino IDE (2 minutes)

1. Download: https://www.arduino.cc/en/software
2. Install it
3. Launch Arduino IDE

## Step 2: Add ESP8266 Support (3 minutes)

In Arduino IDE:
1. File → Preferences
2. Paste this into "Additional Board Manager URLs":
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. Click OK
4. Tools → Board Manager
5. Search **"ESP8266"** → Click **Install**
6. Wait ~2 minutes for download

## Step 3: Install U8g2 Library (1 minute)

1. Sketch → Include Library → Manage Libraries
2. Search **"U8g2"**
3. Click **Install** (by Oliver Krüger)

## Step 4: Download This Project

Option A - Git clone:
```bash
git clone https://github.com/yourname/SuperProbe-ESP8266.git
cd SuperProbe-ESP8266
```

Option B - Download ZIP:
1. Click green "Code" button on GitHub
2. "Download ZIP"
3. Extract to a folder

## Step 5: Open SuperProbe.ino

1. Open Arduino IDE
2. File → Open
3. Navigate to SuperProbe-ESP8266 folder
4. Click **SuperProbe.ino**

## Step 6: Configure Board

In Arduino IDE, under Tools menu:
- **Board**: Generic ESP8266 Module
- **CPU Frequency**: 160 MHz ⭐ (IMPORTANT!)
- **Upload Speed**: 460800
- **Port**: COM3 (or your port number)

```
Tools
├── Board → Generic ESP8266 Module
├── CPU Frequency → 160 MHz ✓
├── Flash Size → 4MB
├── Upload Speed → 460800
└── Port → COM3 (or your COM port)
```

## Step 7: Connect Hardware

Connect Heltec board via USB cable to your computer.

Wait for driver installation (Windows will install CH340 USB driver automatically).

## Step 8: Upload!

1. Click **Upload** button (→ arrow icon)
2. Wait 30 seconds for compilation
3. Wait 10 seconds for upload
4. Serial Monitor should show:
   ```
   SuperProbe ESP8266 Starting...
   Setup complete.
   ```

**Success! 🎉**

---

## First Run

When upload completes:

1. **OLED shows splash** (2 seconds)
   ```
   SuperProbe
   ESP8266 v1.0
   ```

2. **Menu appears**
   ```
   Mode: PROB
   Press to select
   Hold for options
   ```

3. **Test buttons:**
   - Press one button → Mode changes
   - Press the other → Mode changes other direction
   - Hold both → Enter Logic Probe mode

4. **In Logic Probe mode:**
   - Touch probe tip to a voltage source
   - Display shows: HIGH, LOW, or FLOAT
   - Any button exits back to menu

---

## What's Working Now

✅ **7 Modes Implemented:**
- Logic Probe (HIGH/LOW/FLOAT + pulse counting)
- Voltmeter (0-3.3V)
- Frequency Counter (1Hz-1MHz)
- Event Counter
- Capacitor Meter
- Signal Generator (500Hz)
- Menu system

🟡 **14 Modes Not Yet Done** (but all code stubs are there)

---

## Next: Wire the Probe Hardware

Once firmware is uploaded, you can add the external probe network.

See **SCHEMATIC.md** for complete wiring details.

### Minimum Probe Network (10 minutes)
```
Probe Tip ──┬─── 100kΩ ──→ D7 (GPIO13)
            ├─── 10kΩ  ──→ D0 (GPIO16)
            ├─── 470Ω  ──→ D8 (GPIO15)
            ├──────────────→ D6 (GPIO12) [direct]
            ├──────────────→ A0 [voltage divider]
            └──────────────→ GND
```

### Buttons (5 minutes)
```
Button 1 → D3 (GPIO0) ──→ GND  [+ 100nF cap]
Button 2 → D4 (GPIO2) ──→ GND  [+ 100nF cap]
```

---

## Troubleshooting

### OLED Doesn't Show
- Check USB cable is plugged in
- Check U8g2 library installed
- Try different USB port
- Open Serial Monitor (115200 baud) - should see debug messages

### Buttons Don't Respond
- Check they're wired to GND (not 3.3V)
- Add 100nF debounce capacitors
- Verify GPIO0 (D3) and GPIO2 (D4)

### Upload Fails
- Try lower upload speed (115200 instead of 460800)
- Unplug other devices, use direct USB connection
- Restart Arduino IDE

### Need Help?
See **COMPILATION_GUIDE.md** or **SCHEMATIC.md** for full troubleshooting.

---

## What's Next?

Once basic modes work, you can:

1. **Add more resistors and test other modes**
   - 4.7kΩ + 1kΩ voltage divider for 0-5V mode
   - 24kΩ + 1kΩ voltage divider for 0-25V mode

2. **Implement remaining modes** (14 stubs waiting in modes.cpp)
   - See **IMPLEMENTATION_STATUS.md** for roadmap
   - Each mode is ~50-100 lines of code

3. **Add external hardware** (servo, MIDI, etc.)
   - Servo: Need 3.3V servo with signal on GPIO14
   - MIDI: Need MIDI connector on TX (GPIO1)
   - Serial: Need serial device on TX/RX

---

## File Guide

| File | Purpose | Read If... |
|---|---|---|
| **QUICKSTART.md** | This file | You want to get running in 5 minutes |
| **PROJECT_SUMMARY.md** | Big picture overview | You want to understand the full project |
| **README.md** | Features & hardware requirements | You want detailed feature list |
| **COMPILATION_GUIDE.md** | Detailed Arduino IDE setup | Compilation fails or takes forever |
| **SCHEMATIC.md** | Complete wiring diagrams | You're building the probe hardware |
| **IMPLEMENTATION_STATUS.md** | Roadmap, architecture, challenges | You want to add new modes |
| **config.h** | Hardware configuration (GPIO, etc.) | You need different pin assignments |
| **SuperProbe.ino** | Main sketch code | You want to understand the architecture |
| **modes.cpp** | All 21 mode implementations | You're adding a new measurement mode |

---

## Success Checklist

- [ ] Arduino IDE installed
- [ ] ESP8266 board manager installed
- [ ] U8g2 library installed
- [ ] Heltec board connected via USB
- [ ] Compilation successful (press Verify first)
- [ ] Upload successful (progress bar reaches 100%)
- [ ] OLED shows splash screen
- [ ] Menu displays mode names
- [ ] Buttons navigate through modes
- [ ] Logic Probe mode responds to voltage input
- [ ] Serial Monitor shows debug messages

If all checkboxes are ✓, congratulations! **Your SuperProbe is ready to go!** 🚀

---

## Common Questions

**Q: Do I need WiFi?**
A: No. WiFi is disabled by default. This is a standalone device.

**Q: Can I add WiFi later?**
A: Yes! Heltec board has WiFi capability. Future versions might have it.

**Q: Which USB cable?**
A: USB-C (like many modern devices). Comes with Heltec board.

**Q: Can I use different pins?**
A: Yes. Edit config.h #defines to change GPIO assignments.

**Q: Will this work with ESP32?**
A: Not directly - ESP32 has different pin assignments. But very similar architecture.

**Q: How many modes work right now?**
A: 7 out of 21. The others are code stubs ready to implement.

**Q: Is there a schematic?**
A: Yes! See SCHEMATIC.md for complete wiring diagrams.

---

## Next 30 Minutes

1. ✓ Install Arduino IDE (done above)
2. ✓ Upload firmware to Heltec (done above)  
3. → **Assemble probe hardware** (see SCHEMATIC.md)
4. → **Test Logic Probe with known voltages**
5. → **Test Voltmeter against multimeter**

Enjoy your SuperProbe! 🎉

---

**Having issues?** Check COMPILATION_GUIDE.md or open an issue on GitHub.

**Want to contribute?** See IMPLEMENTATION_STATUS.md for the roadmap.

**Questions?** Read PROJECT_SUMMARY.md for full project details.

