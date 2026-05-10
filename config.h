#ifndef CONFIG_H
#define CONFIG_H

// ============================================================================
// SuperProbe ESP8266 - Configuration File
// Heltec WiFi Kit 8 (DK-W8266 OLED)
// ============================================================================

// HARDWARE CONFIGURATION
#define ESP8266_160MHZ          1       // Run at 160MHz for better timing accuracy

// OLED DISPLAY (SSD1306, 128x32, I2C on D1/D2)
#define OLED_ADDR               0x3C    // SSD1306 default address
#define OLED_SDA                4       // GPIO4 = D2
#define OLED_SCL                5       // GPIO5 = D1
#define OLED_WIDTH              128
#define OLED_HEIGHT             32

// PROBE PINS
#define PROBE_INPUT             12      // D6 - Logic input / frequency counter / capacitor discharge
#define PROBE_OUTPUT            14      // D5 - Signal output (generator, pulser, servo, IR)
#define PROBE_POWER_100K        13      // D7 - 100kΩ pull-up (capacitor charge, inductance)
#define PROBE_POWER_10K         16      // D0 - 10kΩ pull-up (logic probe)
#define PROBE_POWER_470         15      // D8 - 470Ω (LED/diode test at ~20mA)

// ANALOG INPUT
#define ADC_PIN                 A0      // Analog input (0-1023 for 0-3.3V)
#define ADC_MAX_VOLTAGE         3.3     // Maximum ADC voltage (3.3V for ESP8266)

// BUTTON PINS (external, active-low with pull-ups)
#define BUTTON1_PIN             0       // D3 - GPIO0 (has internal pull-up)
#define BUTTON2_PIN             2       // D4 - GPIO2 (has internal pull-up)

// SERIAL / UART
#define SERIAL_TX               1       // GPIO1 = TX (for MIDI, serial generator)
#define SERIAL_RX               3       // GPIO3 = RX
#define SERIAL_BAUD_DEBUG       115200  // Debug UART
#define MIDI_BAUD               31250   // MIDI standard baud rate

// TIMING CONSTANTS
#define FREQ_GATE_TIME_US       1000000 // 1 second gate for frequency counter
#define BUTTON_DEBOUNCE_MS      50      // Debounce time
#define DISPLAY_REFRESH_MS      100     // OLED refresh rate
#define MODE_TIMEOUT_SEC        30      // Auto-exit menu after 30 seconds idle

// ADC CALIBRATION
// The ADC is 10-bit (0-1023) for 0-3.3V input
// Voltage calculation: V = (ADC_value / 1023.0) * 3.3
#define ADC_SCALE_5V            (5.0 / 3.3)     // Scaling for 0-5V range (if external divider used)
#define ADC_SCALE_25V           (25.0 / 3.3)    // Scaling for 0-25V range (if external divider used)

// MODE DEFINITIONS
#define MODE_LOGIC_PROBE        0
#define MODE_LOGIC_PULSER       1
#define MODE_VOLTMETER_5V       2
#define MODE_VOLTMETER_25V      3
#define MODE_DIODE              4
#define MODE_LED                5
#define MODE_FREQUENCY          6
#define MODE_EVENT_COUNT        7
#define MODE_CAPACITOR          8
#define MODE_INDUCTANCE         9
#define MODE_SIGNAL_GEN         10
#define MODE_NTSC               11      // Disabled for ESP8266
#define MODE_SERIAL_GEN         12
#define MODE_MIDI_GEN           13
#define MODE_SERVO_OUT          14
#define MODE_SERVO_IN           15
#define MODE_SQUARE_WAVE        16
#define MODE_NOISE              17
#define MODE_IR38               18
#define MODE_PWM                19
#define MODE_STOPWATCH          20

#define NUM_MODES               21      // Total number of operational modes
#define MAX_BAUD_RATES          8       // Serial generator baud rates

// RESISTOR VALUES FOR CAPACITOR/INDUCTANCE MEASUREMENT
#define CAP_CHARGE_RESISTOR     100000  // 100kΩ for capacitor charging (GPIO13)
#define IND_CHARGE_RESISTOR     100     // 100Ω for inductance measurement (GPIO14)

// STORAGE
#define EEPROM_MODE_ADDR        0       // EEPROM address for current mode
#define EEPROM_PMODE_ADDR       1       // Pulse mode
#define EEPROM_MIDIC_ADDR       2       // MIDI channel
#define EEPROM_BAUD_ADDR        3       // Serial baud rate

// DISPLAY FORMAT
#define DISPLAY_LINES           4       // 128x32 = 4 lines of 8px height
#define DISPLAY_FONT_SIZE       1       // 1=8px, 2=16px

#endif // CONFIG_H
