/*
  ============================================================================
  SuperProbe Modes Implementation
  All 21 measurement and signal generation modes
  ============================================================================
*/

#include <Arduino.h>
#include "config.h"

// Forward declarations
extern U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C u8g2;
extern volatile uint32_t frequencyValue;
extern volatile uint32_t countValue;

// ============================================================================
// LOGIC PROBE
// Detects High (>2.6V), Low (<0.8V), or Floating
// ============================================================================

void mode_logicProbe() {
  pinMode(PROBE_POWER_10K, OUTPUT);
  digitalWrite(PROBE_POWER_10K, LOW);  // Pull to GND for float detection

  pinMode(PROBE_INPUT, INPUT);

  uint32_t pulseCount = 0;
  uint32_t lastPulseTime = millis();
  uint8_t lastState = 0;

  while (true) {
    uint16_t adcValue = analogRead(ADC_PIN);
    float voltage = (adcValue / 1023.0) * 3.3;

    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.setCursor(0, 8);
    u8g2.print("Logic Probe");

    u8g2.setCursor(0, 16);
    if (voltage > 2.6) {
      u8g2.print("State: HIGH");
      if (!lastState) {
        pulseCount++;
        lastState = 1;
      }
    } else if (voltage < 0.8) {
      u8g2.print("State: LOW");
      if (lastState) {
        pulseCount++;
        lastState = 0;
      }
    } else {
      u8g2.print("State: FLOAT");
      lastState = 0;
    }

    u8g2.setCursor(0, 24);
    u8g2.print("V: ");
    u8g2.print(voltage, 2);
    u8g2.print("  Pulses: ");
    u8g2.print(pulseCount);

    u8g2.sendBuffer();

    // Reset pulse counter every 2 seconds
    if (millis() - lastPulseTime > 2000) {
      pulseCount = 0;
      lastPulseTime = millis();
    }

    // Check for exit
    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }

    delay(100);
  }

  digitalWrite(PROBE_POWER_10K, HIGH);  // Release pull
}

// ============================================================================
// VOLTMETER (0-3.3V, 0-5V, or 0-25V with external dividers)
// ============================================================================

void mode_voltmeter(float maxVolt) {
  pinMode(ADC_PIN, INPUT);

  uint32_t sum = 0;
  uint16_t samples = 0;
  uint32_t lastUpdateTime = millis();

  while (true) {
    // Collect samples for averaging
    for (int i = 0; i < 10; i++) {
      sum += analogRead(ADC_PIN);
      samples++;
      delay(10);
    }

    uint16_t avgValue = sum / samples;
    float voltage = (avgValue / 1023.0) * 3.3;

    // Scale voltage based on max range
    voltage = voltage * (maxVolt / 3.3);

    // Display
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.setCursor(0, 8);
    u8g2.print("Voltmeter");

    u8g2.setCursor(0, 16);
    u8g2.print("Range: 0-");
    u8g2.print((int)maxVolt);
    u8g2.print("V");

    u8g2.setCursor(0, 24);
    u8g2.print("Value: ");
    u8g2.print(voltage, 3);
    u8g2.print(" V");

    u8g2.sendBuffer();

    // Check for exit every 500ms
    if (millis() - lastUpdateTime > 500) {
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        delay(50);
        if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
          break;
        }
      }
      lastUpdateTime = millis();
    }

    delay(50);
  }
}

// ============================================================================
// FREQUENCY COUNTER
// Measures frequency using GPIO interrupt with 1-second gate time
// ============================================================================

volatile uint32_t freqCounter = 0;
volatile uint8_t freqCounterActive = 0;

ICACHE_RAM_ATTR void freqCounterISR() {
  if (freqCounterActive) {
    freqCounter++;
  }
}

void mode_frequency() {
  pinMode(PROBE_INPUT, INPUT);
  attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), freqCounterISR, RISING);

  uint32_t lastUpdateTime = millis();

  while (true) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.setCursor(0, 8);
    u8g2.print("Frequency Counter");

    u8g2.setCursor(0, 16);
    u8g2.print("Gate: 1 second");

    u8g2.setCursor(0, 24);
    u8g2.print("Freq: ");
    u8g2.print(freqCounter);
    u8g2.print(" Hz");

    u8g2.sendBuffer();

    // Gate time every 1 second
    if (millis() - lastUpdateTime > 1000) {
      freqCounterActive = 0;
      frequencyValue = freqCounter;
      freqCounter = 0;
      freqCounterActive = 1;
      lastUpdateTime = millis();

      // Check for exit
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        delay(50);
        if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
          break;
        }
      }
    }

    delay(50);
  }

  detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
  freqCounterActive = 0;
}

// ============================================================================
// EVENT COUNTER
// Counts rising edges on probe input
// ============================================================================

volatile uint32_t eventCounter = 0;

ICACHE_RAM_ATTR void eventCounterISR() {
  eventCounter++;
}

void mode_eventCount() {
  pinMode(PROBE_INPUT, INPUT);
  attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), eventCounterISR, RISING);

  eventCounter = 0;
  uint32_t lastUpdateTime = millis();

  while (true) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.setCursor(0, 8);
    u8g2.print("Event Counter");

    u8g2.setCursor(0, 16);
    u8g2.print("Rising edges on probe");

    u8g2.setCursor(0, 24);
    u8g2.print("Count: ");
    u8g2.print(eventCounter);

    u8g2.sendBuffer();

    // Button 2 = reset counter
    if (digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON2_PIN) == 0) {
        eventCounter = 0;
        while (digitalRead(BUTTON2_PIN) == 0) delay(10);
        delay(50);
      }
    }

    // Button 1 = exit
    if (digitalRead(BUTTON1_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0) {
        break;
      }
    }

    delay(50);
  }

  detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
}

// ============================================================================
// CAPACITOR METER
// Charges capacitor through 100kΩ and measures time to reach threshold
// Theory: C = t / (R * ln(2)) where t is time in seconds
// ============================================================================

void mode_capacitor() {
  uint32_t lastMeasureTime = millis();

  while (true) {
    // Discharge capacitor
    pinMode(PROBE_INPUT, OUTPUT);
    digitalWrite(PROBE_INPUT, LOW);
    delay(100);

    // Charge through 100kΩ
    pinMode(PROBE_POWER_100K, OUTPUT);
    digitalWrite(PROBE_POWER_100K, LOW);  // Pull-up to 3.3V

    pinMode(PROBE_INPUT, INPUT);

    // Measure time to reach ~2.6V (approximately 2/3 Vdd, one time constant)
    uint32_t startTime = micros();
    uint32_t timeout = micros() + 100000;  // 100ms timeout

    while (digitalRead(PROBE_INPUT) == 0 && micros() < timeout) {
      // Wait for pin to go high (capacitor charged)
    }

    uint32_t endTime = micros();
    uint32_t chargeTime = endTime - startTime;

    // Calculate capacitance
    // For 100kΩ resistor: C (nF) ≈ chargeTime (µs) / 69
    float capacitance = chargeTime / 69.0;

    // Display with appropriate unit
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.setCursor(0, 8);
    u8g2.print("Capacitance Meter");

    u8g2.setCursor(0, 16);
    u8g2.print("Time: ");
    u8g2.print((int)chargeTime);
    u8g2.print(" us");

    u8g2.setCursor(0, 24);
    if (capacitance < 1000) {
      u8g2.print("C: ");
      u8g2.print((int)capacitance);
      u8g2.print(" nF");
    } else {
      u8g2.print("C: ");
      u8g2.print(capacitance / 1000.0, 2);
      u8g2.print(" uF");
    }

    u8g2.sendBuffer();

    // Release pull-up
    digitalWrite(PROBE_POWER_100K, HIGH);

    // Check for exit
    if (millis() - lastMeasureTime > 500) {
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        delay(50);
        if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
          break;
        }
      }
      lastMeasureTime = millis();
    }

    delay(50);
  }
}

// ============================================================================
// INDUCTANCE METER
// Measures oscillation frequency in LC circuit
// ============================================================================

void mode_inductance() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("Inductance Meter");
  u8g2.setCursor(0, 16);
  u8g2.print("Not yet implemented");
  u8g2.sendBuffer();

  while (true) {
    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }
    delay(50);
  }
}

// ============================================================================
// SIGNAL GENERATOR (500Hz square wave)
// ============================================================================

void mode_signalGen() {
  pinMode(PROBE_OUTPUT, OUTPUT);

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("Signal Generator");
  u8g2.setCursor(0, 16);
  u8g2.print("Output: 500Hz square");
  u8g2.setCursor(0, 24);
  u8g2.print("on GPIO D5");
  u8g2.sendBuffer();

  // Generate 500Hz square wave
  while (true) {
    digitalWrite(PROBE_OUTPUT, HIGH);
    delayMicroseconds(1000);  // 1ms high
    digitalWrite(PROBE_OUTPUT, LOW);
    delayMicroseconds(1000);  // 1ms low = 500Hz

    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }
  }

  digitalWrite(PROBE_OUTPUT, LOW);
}

// ============================================================================
// SERIAL GENERATOR (1200-115200 baud)
// ============================================================================

void mode_serialGen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("Serial Generator");
  u8g2.setCursor(0, 16);
  u8g2.print("Not yet implemented");
  u8g2.sendBuffer();

  while (true) {
    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }
    delay(50);
  }
}

// ============================================================================
// MIDI GENERATOR (31250 baud)
// ============================================================================

void mode_midiGen() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print("MIDI Generator");
  u8g2.setCursor(0, 16);
  u8g2.print("Not yet implemented");
  u8g2.sendBuffer();

  while (true) {
    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }
    delay(50);
  }
}

// ============================================================================
// REMAINING MODES (stubs for now)
// ============================================================================

void mode_diode() {
  showNotImplemented("DIODE");
}

void mode_led() {
  showNotImplemented("LED TEST");
}

void mode_servoOut() {
  showNotImplemented("SERVO OUT");
}

void mode_servoIn() {
  showNotImplemented("SERVO IN");
}

void mode_squareWave() {
  showNotImplemented("SQUARE WAVE");
}

void mode_noise() {
  showNotImplemented("NOISE GEN");
}

void mode_ir38() {
  showNotImplemented("IR 38kHz");
}

void mode_pwm() {
  showNotImplemented("PWM");
}

void mode_stopwatch() {
  showNotImplemented("STOPWATCH");
}

void showNotImplemented(const char* name) {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(0, 8);
  u8g2.print(name);
  u8g2.setCursor(0, 16);
  u8g2.print("Not implemented yet");
  u8g2.sendBuffer();

  while (true) {
    if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
      delay(50);
      if (digitalRead(BUTTON1_PIN) == 0 || digitalRead(BUTTON2_PIN) == 0) {
        break;
      }
    }
    delay(50);
  }
}
