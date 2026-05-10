/*
  ============================================================================
  SuperProbe ESP8266 - Multi-Function Electronic Test Probe
  ============================================================================

  Based on the classic PIC16F870 Super Probe, adapted for:
  - Heltec WiFi Kit 8 (ESP8266 with integrated 128x32 OLED)
  - 21 measurement and signal generation modes
  - OLED instead of 7-segment display
  - Arduino IDE compatible

  Features:
  - Logic Probe (high/low/float detection)
  - Voltmeter (0-3.3V, 0-5V, 0-25V with dividers)
  - Frequency Counter (Hz to MHz)
  - Event Counter
  - Capacitor Meter (1nF - 500µF)
  - Inductance Meter (100nH - 1H)
  - Signal Generator (square wave, PWM, servo, IR, noise)
  - Serial Generator (1200-115200 baud)
  - MIDI Generator (31250 baud)
  - Stopwatch

  Hardware:
  - Two push buttons (GPIO0 D3, GPIO2 D4) - external connections
  - ADC input (A0) - 0-3.3V
  - Probe output (GPIO14 D5) - signal generation
  - Probe input (GPIO12 D6) - measurement
  - 100kΩ pull-up (GPIO13 D7) - capacitor charge
  - 10kΩ pull-up (GPIO16 D0) - logic probe
  - 470Ω current limit (GPIO15 D8) - LED/diode test

  ============================================================================
*/

#include <Arduino.h>
#include <Wire.h>
#include <Ticker.h>
#include "config.h"

// ============================================================================
// EXTERNAL LIBRARIES (add these via Arduino IDE Library Manager)
// ============================================================================
// - U8g2lib (for OLED display)
// - ESP8266_SSD1306 (alternative to U8g2)
// - Servo (built-in)

#include <U8g2lib.h>          // OLED library

// ============================================================================
// GLOBAL VARIABLES
// ============================================================================

// Display object
U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C u8g2(U8G2_R0, OLED_SCL, OLED_SDA, U8X8_PIN_NONE);

// State machine
volatile uint8_t currentMode = MODE_LOGIC_PROBE;
volatile uint8_t isMenuMode = 1;  // 1 = menu, 0 = executing mode
volatile uint32_t lastButtonTime = 0;
volatile uint32_t menuIdleTimer = 0;

// Display buffer
char displayLine1[21] = "SuperProbe v1.0";
char displayLine2[21] = "";
char displayLine3[21] = "";
char displayLine4[21] = "";

// Button states
volatile uint8_t button1Pressed = 0;
volatile uint8_t button2Pressed = 0;
volatile uint8_t button1State = 1;  // 1 = released, 0 = pressed
volatile uint8_t button2State = 1;

// Measurement variables
volatile uint32_t frequencyValue = 0;
volatile uint32_t countValue = 0;
volatile uint16_t voltageValue = 0;
volatile uint16_t capacitanceValue = 0;
volatile uint16_t inductanceValue = 0;
volatile float displayValue = 0.0;
char displayUnit[5] = "";

// EEPROM storage simulation (ESP8266 uses RTC memory or SPIFFS)
uint8_t savedMode = MODE_LOGIC_PROBE;
uint8_t savedPulseMode = 0;
uint8_t savedMidiChannel = 0;
uint8_t savedBaudRate = 0;

// Timing
Ticker displayTicker;
Ticker buttonTicker;
volatile uint32_t microsCounter = 0;

// ============================================================================
// MODE NAMES (for display)
// ============================================================================

const char* modeNames[NUM_MODES] = {
  "PROB",      // 0
  "PULS",      // 1
  "VOLT",      // 2
  "VOLH",      // 3
  "DIOD",      // 4
  "LEDS",      // 5
  "FREQ",      // 6
  "CNTR",      // 7
  "CAP",       // 8
  "COIL",      // 9
  "SIG",       // 10
  "NTSC",      // 11 - disabled
  "SERL",      // 12
  "MIDI",      // 13
  "RC.O",      // 14
  "RC.I",      // 15
  "SQAR",      // 16
  "NOIS",      // 17
  "IR38",      // 18
  "PWM",       // 19
  "STOP"       // 20
};

// ============================================================================
// SETUP
// ============================================================================

void setup() {
  // Initialize serial for debugging
  Serial.begin(SERIAL_BAUD_DEBUG);
  delay(500);

  Serial.println("\n\nSuperProbe ESP8266 Starting...");

  // Initialize OLED
  u8g2.begin();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setFontRefHeightExtendedText();
  u8g2.setDrawColor(1);

  showSplash();

  // Configure GPIO pins
  pinMode(PROBE_INPUT, INPUT);
  pinMode(PROBE_OUTPUT, OUTPUT);
  pinMode(PROBE_POWER_100K, OUTPUT);
  pinMode(PROBE_POWER_10K, OUTPUT);
  pinMode(PROBE_POWER_470, OUTPUT);

  // All outputs low initially
  digitalWrite(PROBE_OUTPUT, LOW);
  digitalWrite(PROBE_POWER_100K, HIGH);  // Pull-up
  digitalWrite(PROBE_POWER_10K, HIGH);   // Pull-up
  digitalWrite(PROBE_POWER_470, HIGH);   // Pull-up

  // Configure buttons (active-low with internal pull-ups)
  pinMode(BUTTON1_PIN, INPUT_PULLUP);
  pinMode(BUTTON2_PIN, INPUT_PULLUP);

  // Configure ADC
  pinMode(ADC_PIN, INPUT);

  // Attach interrupts for buttons
  attachInterrupt(digitalPinToInterrupt(BUTTON1_PIN), button1ISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(BUTTON2_PIN), button2ISR, CHANGE);

  // Start display refresh ticker
  displayTicker.attach_ms(DISPLAY_REFRESH_MS, updateDisplay);

  // Load saved settings from EEPROM (if implemented)
  loadSettings();

  // CPU speed optimization
  system_update_cpu_freq(160);  // Run at 160MHz for better timing

  Serial.println("Setup complete.");
}

// ============================================================================
// MAIN LOOP
// ============================================================================

void loop() {
  if (isMenuMode) {
    handleMenu();
  } else {
    executeMode(currentMode);
  }

  // Check for menu timeout
  if (millis() - menuIdleTimer > MODE_TIMEOUT_SEC * 1000) {
    isMenuMode = 1;
  }

  delay(10);  // Prevent watchdog issues
}

// ============================================================================
// MENU SYSTEM
// ============================================================================

void handleMenu() {
  // Display current mode
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("Mode: ");
  u8g2.print(modeNames[currentMode]);

  u8g2.setCursor(0, 16);
  u8g2.print("Press to select");

  u8g2.setCursor(0, 24);
  u8g2.print("Hold for options");

  u8g2.sendBuffer();

  // Button handling
  if (button1Pressed) {
    button1Pressed = 0;
    currentMode--;
    if (currentMode > NUM_MODES) currentMode = NUM_MODES - 1;
    menuIdleTimer = millis();
  }

  if (button2Pressed) {
    button2Pressed = 0;
    currentMode++;
    if (currentMode >= NUM_MODES) currentMode = 0;
    menuIdleTimer = millis();
  }

  // Double button press = execute mode
  if (button1State == 0 && button2State == 0) {
    delay(200);
    if (button1State == 0 && button2State == 0) {
      isMenuMode = 0;
      menuIdleTimer = millis();
    }
  }
}

// ============================================================================
// MODE EXECUTION DISPATCHER
// ============================================================================

void executeMode(uint8_t mode) {
  switch(mode) {
    case MODE_LOGIC_PROBE:
      mode_logicProbe();
      break;
    case MODE_LOGIC_PULSER:
      mode_logicPulser();
      break;
    case MODE_VOLTMETER_5V:
      mode_voltmeter(5.0);
      break;
    case MODE_VOLTMETER_25V:
      mode_voltmeter(25.0);
      break;
    case MODE_DIODE:
      mode_diode();
      break;
    case MODE_LED:
      mode_led();
      break;
    case MODE_FREQUENCY:
      mode_frequency();
      break;
    case MODE_EVENT_COUNT:
      mode_eventCount();
      break;
    case MODE_CAPACITOR:
      mode_capacitor();
      break;
    case MODE_INDUCTANCE:
      mode_inductance();
      break;
    case MODE_SIGNAL_GEN:
      mode_signalGen();
      break;
    case MODE_SERIAL_GEN:
      mode_serialGen();
      break;
    case MODE_MIDI_GEN:
      mode_midiGen();
      break;
    case MODE_SERVO_OUT:
      mode_servoOut();
      break;
    case MODE_SERVO_IN:
      mode_servoIn();
      break;
    case MODE_SQUARE_WAVE:
      mode_squareWave();
      break;
    case MODE_NOISE:
      mode_noise();
      break;
    case MODE_IR38:
      mode_ir38();
      break;
    case MODE_PWM:
      mode_pwm();
      break;
    case MODE_STOPWATCH:
      mode_stopwatch();
      break;
    default:
      isMenuMode = 1;
  }
}

// ============================================================================
// PLACEHOLDER MODE FUNCTIONS (stubs - will be implemented)
// ============================================================================

void mode_logicProbe() {
  // TODO: Implement logic probe
  displayValue = 0.0;
  strcpy(displayUnit, "");
  showMode("PROB", "Implement\nlogic probe");
  if (checkExit()) isMenuMode = 1;
}

void mode_logicPulser() {
  showMode("PULS", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_voltmeter(float maxVolt) {
  // TODO: Implement voltmeter with configurable range
  uint16_t adcValue = analogRead(ADC_PIN);
  float voltage = (adcValue / 1023.0) * 3.3;
  voltage *= (maxVolt / 3.3);  // Scale to desired range

  dtostrf(voltage, 5, 2, displayLine2);
  strcpy(displayUnit, "V");
  showMode("VOLT", displayLine2);
  if (checkExit()) isMenuMode = 1;
}

void mode_diode() {
  showMode("DIOD", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_led() {
  showMode("LEDS", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_frequency() {
  showMode("FREQ", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_eventCount() {
  showMode("CNTR", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_capacitor() {
  showMode("CAP", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_inductance() {
  showMode("COIL", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_signalGen() {
  showMode("SIG", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_serialGen() {
  showMode("SERL", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_midiGen() {
  showMode("MIDI", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_servoOut() {
  showMode("RC.O", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_servoIn() {
  showMode("RC.I", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_squareWave() {
  showMode("SQAR", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_noise() {
  showMode("NOIS", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_ir38() {
  showMode("IR38", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_pwm() {
  showMode("PWM", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

void mode_stopwatch() {
  showMode("STOP", "Not implemented");
  if (checkExit()) isMenuMode = 1;
}

// ============================================================================
// DISPLAY FUNCTIONS
// ============================================================================

void showSplash() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.setCursor(20, 10);
  u8g2.print("SuperProbe");
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(25, 22);
  u8g2.print("ESP8266 v1.0");
  u8g2.sendBuffer();
  delay(2000);
}

void showMode(const char* mode, const char* message) {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("Mode: ");
  u8g2.print(mode);

  u8g2.setCursor(0, 16);
  u8g2.print(message);

  u8g2.setCursor(0, 24);
  u8g2.print("Any button to exit");

  u8g2.sendBuffer();
}

void updateDisplay() {
  // Called by ticker every 100ms
}

uint8_t checkExit() {
  return (button1Pressed || button2Pressed);
}

// ============================================================================
// BUTTON INTERRUPTS
// ============================================================================

ICACHE_RAM_ATTR void button1ISR() {
  static uint32_t lastTime = 0;
  uint32_t now = millis();

  if (now - lastTime > BUTTON_DEBOUNCE_MS) {
    button1State = digitalRead(BUTTON1_PIN);
    if (button1State == 0) {  // Pressed
      button1Pressed = 1;
    }
    lastTime = now;
  }
}

ICACHE_RAM_ATTR void button2ISR() {
  static uint32_t lastTime = 0;
  uint32_t now = millis();

  if (now - lastTime > BUTTON_DEBOUNCE_MS) {
    button2State = digitalRead(BUTTON2_PIN);
    if (button2State == 0) {  // Pressed
      button2Pressed = 1;
    }
    lastTime = now;
  }
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

void loadSettings() {
  // TODO: Load from EEPROM or RTC memory
}

void saveSettings() {
  // TODO: Save to EEPROM or RTC memory
}
