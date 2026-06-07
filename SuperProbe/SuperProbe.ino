/*
  ============================================================================
  SuperProbe ESP8266 - Multi-Function Electronic Test Probe
  Consolidated Single-File Version (Arduino IDE Compatible)
  ============================================================================

  Based on the classic PIC16F870 Super Probe, adapted for:
  - Heltec WiFi Kit 8 (ESP8266 with integrated 128x32 OLED)
  - 33 measurement and signal generation modes
  - OLED instead of 7-segment display
  - Arduino IDE compatible (single .ino file - no external .cpp needed)

  Features:
  - Logic Probe (high/low/float detection)
  - Voltmeter (0-3.3V)
  - Frequency Counter (Hz to MHz)
  - Event Counter
  - Signal/Chirp Generators
  + 28 more modes (logic, PWM, protocols, testers, generators)

  Hardware:
  - Two push buttons (GPIO0 D3, GPIO2 D4) - external connections
  - ADC input (A0) - 0-3.3V
  - Probe output (GPIO14 D5) - signal generation
  - Probe input (GPIO12 D6) - measurement
  - 100kΩ control (GPIO13 D7) - I2C SCL / leakage detector (D7★/D8★ Schottky clamps)
  - 10kΩ control (GPIO16 D0) - logic probe
  - 470Ω control (GPIO15 D8) - LED/diode test
  - MIDI: GPIO12 (probe tip) - direct TTL input, 31250 baud (no opto-coupler, R9=1kΩ series)

  ============================================================================
*/

#include <Arduino.h>
#include <Wire.h>
#include <Ticker.h>
#include <U8g2lib.h>
#include <cmath>               // For sqrt() in RMS voltage mode
#include <user_interface.h>   // For system_update_cpu_freq()
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ArduinoOTA.h>        // OTA via Arduino IDE
#include <ESP8266mDNS.h>       // mDNS for device discovery
#include <EEPROM.h>            // Persistent settings storage
#include "adc_fast.h"          // Acquisition ADC rapide (~200 kHz) via NONOS SDK

// ============================================================================
// CONFIGURATION - All Hardware Pin Definitions
// ============================================================================

// OLED Display (I2C, built-in on Heltec WiFi Kit 8)
// Standard ESP8266 / Heltec WiFi Kit 8 I2C pins:
//   GPIO4 = D2 = SDA
//   GPIO5 = D1 = SCL
//   GPIO16 = D0 = RST  ← OLED reset, must NOT be used for anything else!
#define OLED_SDA  4     // GPIO4 (D2) - SDA
#define OLED_SCL  5     // GPIO5 (D1) - SCL
#define OLED_RST  16    // GPIO16 (D0) - OLED hardware reset
#define OLED_ADDR 0x3C  // I2C address for SSD1306
#define OLED_WIDTH 128
#define OLED_HEIGHT 32

// Probe Network GPIO Pins (External Connections)
#define PROBE_INPUT 12   // GPIO12 (D6) - Frequency/Logic input
#define PROBE_OUTPUT 14  // GPIO14 (D5) - Signal generation output
#define PROBE_POWER_100K 13    // GPIO13 (D7) - 100k resistor control
// GPIO16 (D0) is OLED_RST - cannot be used for probe network
// PROBE_POWER_10K removed - use external pull-up/down resistor on probe tip instead
#define PROBE_POWER_470 15     // GPIO15 (D8) - 470Ω resistor control

// Button Inputs (External Buttons, Active-Low with internal pull-ups)
#define BUTTON1_PIN  0   // GPIO0 (D3)  - LEFT  : mode precedent
#define BUTTON_OK    1   // GPIO1 (D11) - OK    : lancer mode / appui long = veille
#define BUTTON2_PIN  2   // GPIO2 (D4)  - RIGHT : mode suivant

// ADC Input
#define ADC_PIN A0       // 0-3.3V analog input
#define SERIAL_BAUD_DEBUG 115200

// ============================================================================
// MODE DEFINITIONS
// ============================================================================

// --- Groupe 0 : Mesure passive (0-11) ---
#define MODE_LOGIC_PROBE        0   // HIGH/LOW/FLOAT detection
#define MODE_VOLTMETER_15V      1   // 0-15V meter (diviseur R5=330k/R6=100k, ratio 4.3)
#define MODE_FREQUENCY          2   // Frequency counter
#define MODE_EVENT_COUNT        3   // Event counter
#define MODE_DUTY_CYCLE         4   // Duty cycle meter (PWM analyzer)
#define MODE_PULSE_WIDTH        5   // Pulse width meter (min/max/avg µs)
#define MODE_OSCILLOSCOPE       6   // Oscilloscope
#define MODE_FFT                7   // FFT analyzer (0-5kHz, 32 bins)
#define MODE_BARGRAPH           8   // Bar graph with auto-calibration
#define MODE_OHMMETER           9   // Ohmmeter ~10Ω–13kΩ (GPIO14+R4+A0)
#define MODE_CAPACITANCE        10  // Capacitance meter (GPIO14+R4, time to threshold)
#define MODE_PEAK_DETECTOR      11  // Peak voltage detector (MAX/MIN scanner)
#define MODE_RMS_VOLTAGE        12  // RMS voltage meter (AC signal analysis)
// --- Groupe 1 : Analyse protocoles (13-22) ---
#define MODE_RS232              13  // RS232 decoder with auto-baud detection
#define MODE_RS485              14  // RS485 decoder with auto-baud detection
#define MODE_I2C_SNIFF          15  // I²C passive sniffer (GPIO12=SDA, GPIO13=SCL)
#define MODE_1WIRE              16  // 1-Wire bus decoder (DS18B20 / ROM scan)
#define MODE_DMX512             17  // DMX512 receiver (250kbaud UART)
#define MODE_MIDI_GEN           18  // MIDI decoder (31250 baud)
#define MODE_NEC_IR             19  // NEC IR decoder (TSOP38xxx on GPIO12)
#define MODE_AUTODETECT         20  // Automatic protocol / signal detection
#define MODE_MANCHESTER         21  // Manchester decoder (data protocol)
#define MODE_DTMF               22  // DTMF/Tone decoder (phone tones)
// --- Groupe 2 : Génération signaux (23-30) ---
#define MODE_LOGIC_PULSER       23  // Pulse generator
#define MODE_SIGNAL_GEN         24  // Signal generator
#define MODE_SQUARE_WAVE        25  // Square wave generator
#define MODE_PWM                26  // PWM generator
#define MODE_NOISE              27  // Noise generator
#define MODE_CHIRP              28  // Chirp generator (frequency sweep)
#define MODE_DUTY_SWEEP         29  // Duty sweep generator (PWM sweep)
#define MODE_AM_MOD             30  // AM modulation generator (radio test)
// --- Groupe 3 : Test composants (31-41) ---
#define MODE_DIODE              31  // Diode tester
#define MODE_LED                32  // LED tester
#define MODE_CONTINUITY         33  // Continuity tester (short-circuit detector)
#define MODE_OPEN_DRAIN         35  // Open drain / pull-up detector (bus diagnostic)
#define MODE_DEBOUNCE           36  // Button debounce tester
#define MODE_SQUARE_WAVE_DETECT 37  // Square wave detector/analyzer
#define MODE_POTENTIOMETER      38  // Potentiometer linearity tester
#define MODE_DEBOUNCE_ANALYZER  39  // Debounce analyzer (detailed timing)
#define MODE_LOGIC_ANALYZER     40  // Logic analyzer with recording
#define MODE_SIGNAL_INTEGRITY   41  // Signal integrity tester (rise/fall time)
// --- Groupe 4 : Sortie / contrôle (42-44) ---
#define MODE_SERVO_OUT          42  // Servo output
#define MODE_SERVO_IN           43  // Servo input
#define MODE_SERIAL_GEN         44  // Serial data generator
// --- Groupe 5 : Settings (45) ---
#define MODE_SETTINGS           45  // WiFi / WebServer enable/disable
// --- Groupe 6 : Nouveaux outils (46-47) ---
#define MODE_I2C_SCANNER        46  // I²C Scanner actif (scan 0x01-0x77)
#define MODE_LOGIC_LEVEL        47  // Logic Level Identifier (3.3V/5V/1.8V/Float)
#define NUM_MODES 48   // Modes valides : 0-47

// ============================================================================
// EEPROM ADDRESSES FOR PERSISTENT SETTINGS
// ============================================================================
#define EEPROM_SIZE 512
#define EEPROM_ADDR_MAGIC             0   // 1 byte : magic (0xAB = initialisé)
#define EEPROM_ADDR_WIFI_ENABLED      1   // 1 byte : WiFi activé
#define EEPROM_ADDR_WEBSERVER_ENABLED 2   // 1 byte : WebServer activé
#define EEPROM_ADDR_LAST_MODE         3   // 1 byte : dernier mode sélectionné
#define EEPROM_ADDR_LAST_GROUP        4   // 1 byte : dernier groupe
#define EEPROM_ADDR_FAVORITES         5   // 8 bytes: numéros de modes favoris (0xFF=vide)
#define EEPROM_MAGIC 0xAB
#define MAX_FAVORITES 8

// ============================================================================
// GROUPES DE MODES
// ============================================================================
struct ModeGroup { const char* name; uint8_t first; uint8_t last; };

const ModeGroup GROUPS[] = {
  { "Mesure",      0,  12 },   // 0
  { "Protocoles", 13,  22 },   // 1
  { "Generation", 23,  30 },   // 2
  { "Test",       31,  41 },   // 3
  { "Controle",   42,  44 },   // 4
  { "Reglages",   45,  45 },   // 5
  { "Outils",     46,  47 },   // 6
  { "Favoris",     0,   0 },   // 7 — dynamique
};
#define NUM_GROUPS      8
#define GROUP_FAVORITES 7

// ============================================================================
// TIMING AND CONTROL CONSTANTS
// ============================================================================

#define BUTTON_DEBOUNCE_MS 80   // Debounce time - increased for finicky buttons
#define LONG_PRESS_MS     800  // Durée minimum pour un appui long (ms)
#define DISPLAY_REFRESH_MS 100
#define MODE_TIMEOUT_SEC 30

// ADC and Voltage Scaling
#define ADC_MAX 1023
#define VREF 3.3
#define ADC_SCALE        (VREF / ADC_MAX)
#define ADC_DIV_RATIO    4.3f      // (R5+R6)/R6 = (330k+100k)/100k  [ancien: 7.8 avec R5=680k]
#define ADC_FULLSCALE_MV 14190UL   // 3300 × 4.3 mV pleine échelle    [ancien: 25740/25000]

// Frequency Counter
#define FREQ_GATE_MS 1000

// ============================================================================
// GLOBAL VARIABLES
// ============================================================================

// Display object — HW_I2C : utilise le périphérique I²C matériel de l'ESP8266
// GPIO4 (SDA) et GPIO5 (SCL) sont les broches HW I²C natives de l'ESP8266 ;
// ils correspondent exactement à OLED_SDA et OLED_SCL sur le Heltec WiFi Kit 8.
// Avantage vs SW_I2C : le timing I²C est géré par le hardware → les interruptions
// WiFi restent actives pendant le transfert → plus de perturbations TCP.
// OLED_RST (GPIO16) est toujours géré par U8G2.
U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C u8g2(U8G2_R0, OLED_RST);

// Envoi du framebuffer vers l'OLED.
// HW I²C : pas besoin de noInterrupts() — le périphérique matériel gère le timing.
inline void displaySend() {
  u8g2.sendBuffer();
}

// State machine
volatile uint8_t  currentMode  = MODE_LOGIC_PROBE;
volatile uint8_t  currentGroup = 0;          // Groupe actif (0 = Mesure)
volatile uint8_t  isMenuMode   = 1;          // 1 = menu, 0 = mode en cours
volatile uint32_t menuIdleTimer = 0;

// Favoris (persistés en EEPROM)
uint8_t favModes[MAX_FAVORITES];             // numéros de modes favoris
uint8_t favCount = 0;                        // nombre de favoris actifs

// Button states
volatile uint8_t  button1Pressed     = 0;
volatile uint8_t  button2Pressed     = 0;
volatile uint8_t  buttonOkPressed    = 0;    // OK court : lancer / confirmer
volatile uint8_t  buttonOkLongPressed = 0;   // OK long  : toggle favori (menu)
volatile uint8_t  button1LongPressed = 0;
volatile uint8_t  button2LongPressed = 0;
volatile uint8_t  button1State       = 1;
volatile uint8_t  button2State       = 1;
volatile uint8_t  buttonOkState      = 1;
volatile uint32_t button1PressTime   = 0;
volatile uint32_t button2PressTime   = 0;
volatile uint32_t buttonOkPressTime  = 0;

// Measurement variables
volatile uint32_t pulseCount = 0;      // Rising edge counter
volatile uint32_t frequencyValue = 0;  // Last frequency reading
volatile uint32_t countValue = 0;      // Event count

// Timing
Ticker displayTicker;
volatile uint32_t freqGateStart = 0;
volatile bool freqGateActive = false;

// ============================================================================
// WIFI & WEB SERVER
// ============================================================================

// Réseau WiFi existant (mode station)
const char* WIFI_SSID = "AAMI";
const char* WIFI_PASS = "eradicata%-curavere2";

ESP8266WebServer webServer(80);

// Données partagées avec la page web — mises à jour par showValue()
char webTitle[32] = "SuperProbe";
char webValue[32] = "---";
char webGraphType[8] = "";   // "" = texte, "osc" = oscilloscope, "bar" = bargraph, "lp" = logic probe

// Mode demandé depuis le web (-1 = aucune demande en attente)
volatile int pendingWebMode = -1;

// Settings - WiFi and WebServer control
bool wifiEnabled = true;           // Enable/disable WiFi
bool webServerEnabled = true;      // Enable/disable Web Server

// OTA Update state
volatile bool otaUpdateInProgress = false;
volatile uint8_t otaUpdateProgress = 0;

// Données sonde logique — buffer circulaire partagé OLED + web
uint8_t  probeSamples[128];     // 0=LOW, 1=HIGH, échantillons par ordre d'âge (probeHead = suivant à écrire)
uint8_t  probeHead    = 0;
char     webProbeState[8] = "---";   // "HIGH" / "LOW" / "FLOAT"
uint32_t webPulseCount    = 0;

// Données bargraph pour le canvas web
// Note : webWaveBuf / webFftBars supprimés — osc et FFT n'envoient plus de canvas
//        (trop lourd pour l'ESP8266 en parallèle de la capture). Texte seul.
uint16_t webBarCurMV = 0;
uint16_t webBarMaxMV = 0;
uint8_t  webBarPct   = 0;

// ── Page HTML stockée en PROGMEM (économise la SRAM) ──────────────────────
// Découpée en deux parties autour du tableau JSON des modes généré dynamiquement.

static const char HTML_HEAD[] PROGMEM =
  "<!DOCTYPE html><html lang='fr'>"
  "<head><meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>SuperProbe ESP8266</title>"
  "<style>"
  "body{margin:0;background:#0f172a;color:#f1f5f9;font-family:monospace;text-align:center;padding:8px}"
  "h1{color:#38bdf8;margin:8px 0 4px;font-size:1.4em;letter-spacing:.1em}"
  ".info{display:flex;flex-direction:column;align-items:center;margin:8px auto;max-width:600px}"
  "#tit{color:#94a3b8;font-size:.9em;margin:2px;min-height:1em}"
  "#val{font-size:2.2em;font-weight:700;color:#fff;margin:4px 0 4px;min-height:1.3em}"
  "#age{color:#475569;font-size:.75em;min-height:.9em;margin-bottom:6px}"
  "#cnv{display:none;border:1px solid #334155;border-radius:6px;margin:6px auto;width:480px;max-width:95%}"
  ".modes-container{max-width:900px;margin:0 auto}"
  ".mode-group{margin-bottom:12px;text-align:left}"
  ".group-title{background:#1e293b;border-left:4px solid #38bdf8;padding:6px 10px;margin:8px 0 6px;font-weight:700;font-size:.9em;color:#e0f2fe}"
  ".group0{border-left-color:#3b82f6}"
  ".group1{border-left-color:#10b981}"
  ".group2{border-left-color:#f59e0b}"
  ".group3{border-left-color:#ef4444}"
  ".group4{border-left-color:#8b5cf6}"
  ".g{display:flex;flex-wrap:wrap;justify-content:flex-start;gap:3px;padding:0 4px}"
  ".b{padding:2px 4px;height:1.6em;line-height:1.2em;background:#1e293b;border:1px solid #334155;color:#94a3b8;border-radius:2px;cursor:pointer;font:inherit;font-size:.7em;flex:0 0 calc(16.666% - 3px);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}"
  ".b:hover{border-color:#38bdf8;background:#0c4a6e;color:#e0f2fe}"
  ".b.on{background:#0c4a6e;border-color:#38bdf8;color:#e0f2fe;font-weight:700}"
  "@media(max-width:1200px){.b{flex:0 0 calc(20% - 3px)}}"
  "@media(max-width:768px){.b{flex:0 0 calc(25% - 3px)}}"
  "@media(max-width:480px){.b{flex:0 0 calc(33.33% - 3px)}}"
  "</style></head>"
  "<body><h1>&#9889; SuperProbe v3.2</h1>"
  "<div class='info'><div id='tit'>---</div><div id='val'>---</div><div id='age'></div></div>"
  "<canvas id='cnv' width='480' height='120'></canvas>"
  "<div class='modes-container' id='g'></div>"
  "<script>var M=";   // tableau JSON des modes inséré ici

static const char HTML_TAIL[] PROGMEM =
  ";"
  // ── Groupes de modes (48 modes, 7 groupes affichés — Favoris ignoré) ─────
  "var groups=["
    "{t:'Mesure Passive',r:13,c:'group0'},"   // 0-12
    "{t:'Analyse Protocoles',r:10,c:'group1'}," // 13-22
    "{t:'Génération Signaux',r:8,c:'group2'}," // 23-30
    "{t:'Test Composants',r:11,c:'group3'},"  // 31-41
    "{t:'Contrôle',r:3,c:'group4'},"    // 42-44
    "{t:'Réglages',r:1,c:'group4'},"    // 45
    "{t:'Outils',r:2,c:'group4'}];"          // 46-47
  "var idx=0;"
  "groups.forEach(function(g){"
    "var div=document.createElement('div');div.className='mode-group';"
    "var ttl=document.createElement('div');ttl.className='group-title '+g.c;ttl.textContent=g.t;div.appendChild(ttl);"
    "var btns=document.createElement('div');btns.className='g';"
    "for(var j=0;j<g.r;j++){(function(mode_idx){"
      "var b=document.createElement('button');b.className='b';b.id='b'+mode_idx;b.textContent=M[mode_idx];"
      "b.onclick=function(){fetch('/set?m='+mode_idx).catch(function(){});};"
      "btns.appendChild(b);})(idx);idx++;}"
    "div.appendChild(btns);document.getElementById('g').appendChild(div);});"

  // ── Dessin bargraph sur canvas ────────────────────────────────────────────
  // Note : drawWave() et drawFFT() supprimés — osc et FFT affichent texte seul.
  "function drawBar(b){"
    "var c=document.getElementById('cnv'),"
        "x=c.getContext('2d'),W=c.width,H=c.height;"
    "x.fillStyle='#0f172a';x.fillRect(0,0,W,H);"
    // fond de la barre
    "x.fillStyle='#1e293b';x.fillRect(8,H*.25,W-16,H*.35);"
    // portion remplie
    "x.fillStyle='#38bdf8';x.fillRect(8,H*.25,(W-16)*b.pct/100,H*.35);"
    // texte valeur
    "x.fillStyle='#f1f5f9';x.font='bold 15px monospace';"
    "x.textAlign='center';"
    "x.fillText(b.cur+' / '+b.max+' mV  ('+b.pct+'%)',W/2,H*.78);"
    "x.textAlign='left';}"

  // ── Dessin sonde logique sur canvas ──────────────────────────────────────
  "function drawProbe(p){"
    "var c=document.getElementById('cnv'),"
        "x=c.getContext('2d'),W=c.width,H=c.height;"
    "x.fillStyle='#0f172a';x.fillRect(0,0,W,H);"
    // Zone gauche : état (grand) + compteur — 36% de la largeur
    "var LW=Math.floor(W*0.36);"
    "var col=p.state==='HIGH'?'#4ade80':p.state==='LOW'?'#f87171':'#fbbf24';"
    "x.font='bold 36px monospace';"
    "x.fillStyle=col;"
    "x.textAlign='center';"
    "x.fillText(p.state,LW/2,H*0.48);"
    "x.font='bold 16px monospace';"
    "x.fillStyle='#94a3b8';"
    "x.fillText(p.cnt+' p',LW/2,H*0.48+26);"
    "x.textAlign='left';"
    // Séparateur vertical
    "x.strokeStyle='#334155';x.lineWidth=1;x.beginPath();"
    "x.moveTo(LW+2,4);x.lineTo(LW+2,H-4);x.stroke();"
    // Zone droite : diagramme temporel
    "var RX=LW+8,RW=W-RX-4;"
    "var YH=H*0.18,YL=H*0.82,n=p.d.length,sw=RW/n;"
    // Lignes de référence H / L
    "x.strokeStyle='#1e3a4a';x.lineWidth=1;"
    "x.setLineDash([4,4]);"
    "x.beginPath();x.moveTo(RX,YH);x.lineTo(W-2,YH);x.stroke();"
    "x.beginPath();x.moveTo(RX,YL);x.lineTo(W-2,YL);x.stroke();"
    "x.setLineDash([]);"
    // Labels H / L
    "x.font='11px monospace';x.fillStyle='#475569';"
    "x.fillText('H',RX,YH-3);"
    "x.fillText('L',RX,YL+12);"
    // Signal
    "x.strokeStyle='#38bdf8';x.lineWidth=2;x.beginPath();"
    "var py=p.d[0]?YH:YL;x.moveTo(RX,py);"
    "for(var i=1;i<n;i++){"
      "var ny=p.d[i]?YH:YL;"
      "if(ny!==py){x.lineTo(RX+i*sw,py);x.lineTo(RX+i*sw,ny);}"
      "else{x.lineTo(RX+i*sw,ny);}"
      "py=ny;}"
    "x.lineTo(W-2,py);x.stroke();}"

  // ── Boucle de rafraîchissement adaptative ────────────────────────────────
  // Toutes les données canvas arrivent INLINE dans /data — pas de 2ème fetch.
  // _lastOk : timestamp de la dernière réponse réussie (pour indicateur fraîcheur).
  "var _tid=null,_li=-1,_lastOk=0;"
  "function schedUpd(ms){clearTimeout(_tid);_tid=setTimeout(upd,ms||1000);}"
  "function upd(){"
    // Indicateur de fraîcheur : affiche 'il y a Xs' si aucune réponse depuis >2s
    "if(_lastOk>0){"
      "var _s=Math.round((Date.now()-_lastOk)/1000);"
      "document.getElementById('age').textContent=_s>=2?'il y a '+_s+' s':'';"
    "}"
    "fetch('/data').then(function(r){return r.json();})"
    ".then(function(d){"
      "_lastOk=Date.now();"
      "document.getElementById('age').textContent='';"
      "document.getElementById('tit').textContent=d.t;"
      "var g=d.g&&d.g.length;"
      "document.getElementById('val').style.display=g?'none':'';"
      "document.getElementById('cnv').style.display=g?'block':'none';"
      "if(d.g==='bar'){"
        "drawBar({cur:d.cur,max:d.max,pct:d.pct});"
        "schedUpd(700);"
      "}else if(d.g==='lp'&&d.d){"
        "drawProbe({state:d.state,cnt:d.cnt,d:d.d});"
        "schedUpd(500);"
      "}else{"
        "document.getElementById('val').textContent=d.v;"
        "schedUpd(1000);"
      "}"
      // Mise à jour des boutons uniquement si le mode a changé
      "if(d.i!==_li){"
        "_li=d.i;"
        "M.forEach(function(_,i){"
          "var e=document.getElementById('b'+i);"
          "if(e)e.className='b'+(i==d.i?' on':'');});}"
    "}).catch(function(){schedUpd(2000);});}"
  "upd();"
  "</script></body></html>";

// ============================================================================
// MODE NAMES (for display) — stored in PROGMEM (flash), not RAM
// Access via getModeNameP(idx, buf, sizeof(buf))
// Saves ~700 B RAM vs a RAM pointer array + RODATA strings.
// ============================================================================

// Groupe 0: Mesure passive
static const char mn00[] PROGMEM = "Logic Probe";
static const char mn01[] PROGMEM = "Voltmeter 15V";
static const char mn02[] PROGMEM = "Freq. Counter";
static const char mn03[] PROGMEM = "Event Counter";
static const char mn04[] PROGMEM = "Duty Cycle Meter";
static const char mn05[] PROGMEM = "Pulse Width";
static const char mn06[] PROGMEM = "Oscilloscope";
static const char mn07[] PROGMEM = "FFT Analyzer";
static const char mn08[] PROGMEM = "Bar Graph";
static const char mn09[] PROGMEM = "Ohmmeter";
static const char mn10[] PROGMEM = "Capacitance Meter";
static const char mn11[] PROGMEM = "Peak Detector";
static const char mn12[] PROGMEM = "RMS Voltage";
// Groupe 1: Analyse protocoles
static const char mn13[] PROGMEM = "RS-232 Decoder";
static const char mn14[] PROGMEM = "RS-485 Decoder";
static const char mn15[] PROGMEM = "I2C Sniffer";
static const char mn16[] PROGMEM = "1-Wire Decoder";
static const char mn17[] PROGMEM = "DMX512 Receiver";
static const char mn18[] PROGMEM = "MIDI Decoder";
static const char mn19[] PROGMEM = "NEC IR Decoder";
static const char mn20[] PROGMEM = "Auto Detect";
static const char mn21[] PROGMEM = "Manchester Decoder";
static const char mn22[] PROGMEM = "DTMF Decoder";
// Groupe 2: Génération signaux
static const char mn23[] PROGMEM = "Logic Pulser";
static const char mn24[] PROGMEM = "Signal Gen.";
static const char mn25[] PROGMEM = "Square Wave";
static const char mn26[] PROGMEM = "PWM Generator";
static const char mn27[] PROGMEM = "Noise Gen.";
static const char mn28[] PROGMEM = "Chirp Generator";
static const char mn29[] PROGMEM = "Duty Sweep Gen.";
static const char mn30[] PROGMEM = "AM Modulator";
// Groupe 3: Test composants
static const char mn31[] PROGMEM = "Diode Tester";
static const char mn32[] PROGMEM = "LED Tester";
static const char mn33[] PROGMEM = "Continuity Test";
static const char mn34[] PROGMEM = "---";            // 34: réservé (leakage supprimé)
static const char mn35[] PROGMEM = "Open Drain Det.";
static const char mn36[] PROGMEM = "Debounce Tester";
static const char mn37[] PROGMEM = "Square Wave Det.";
static const char mn38[] PROGMEM = "Potentiometer Test";
static const char mn39[] PROGMEM = "Debounce Analyzer";
static const char mn40[] PROGMEM = "Logic Analyzer";
static const char mn41[] PROGMEM = "Signal Integrity";
// Groupe 4: Sortie/Contrôle
static const char mn42[] PROGMEM = "Servo Output";
static const char mn43[] PROGMEM = "Servo Input";
static const char mn44[] PROGMEM = "Serial Gen.";
static const char mn45[] PROGMEM = "Settings";
// Groupe 6: Outils
static const char mn46[] PROGMEM = "I2C Scanner";
static const char mn47[] PROGMEM = "Logic Level";

// Table de pointeurs — aussi en PROGMEM (économise les 192 B de pointeurs RAM)
static const char* const modeNames[48] PROGMEM = {
  mn00, mn01, mn02, mn03, mn04, mn05, mn06, mn07,
  mn08, mn09, mn10, mn11, mn12, mn13, mn14, mn15,
  mn16, mn17, mn18, mn19, mn20, mn21, mn22, mn23,
  mn24, mn25, mn26, mn27, mn28, mn29, mn30, mn31,
  mn32, mn33, mn34, mn35, mn36, mn37, mn38, mn39,
  mn40, mn41, mn42, mn43, mn44, mn45, mn46, mn47
};

// Copie le nom du mode idx dans buf (max bufLen-1 chars + NUL)
static void getModeNameP(uint8_t idx, char* buf, uint8_t bufLen) {
  if (idx >= NUM_MODES || bufLen == 0) { if (bufLen) buf[0] = '\0'; return; }
  strncpy_P(buf, (PGM_P)pgm_read_ptr(&modeNames[idx]), bufLen - 1);
  buf[bufLen - 1] = '\0';
}

// ============================================================================
// WEB SERVER HANDLERS
// ============================================================================

// ── Helper : envoie une chaîne PROGMEM par morceaux ≤ 900 octets ─────────────
// Le buffer TX lwIP ne fait que ~2920 B (2×MSS). sendContent_P() d'un bloc de
// 3.5 KB bloque le thread jusqu'aux ACK TCP du client. En découpant en morceaux
// de 900 B avec yield() entre chaque, on donne la main au stack WiFi à chaque
// itération → plus de blocage, chargement fluide.
static void sendProgmemChunked(const char* pstr) {
  char chunk[128];  // stack au lieu de BSS — 900→128 octets, envoi en petits morceaux
  while (true) {
    uint16_t n = 0;
    while (n < sizeof(chunk)) {
      char c = pgm_read_byte(pstr + n);
      if (!c) break;
      chunk[n++] = c;
    }
    if (n == 0) break;
    webServer.sendContent(chunk, n);
    pstr += n;
    yield();
  }
}

// GET /  → page HTML principale (modes JSON injecté entre HEAD et TAIL)
void handleWebRoot() {
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "text/html", "");

  // HTML_HEAD (~1.5 KB) — envoyé en morceaux de 900 B
  sendProgmemChunked(HTML_HEAD);

  // Tableau des noms de modes en un seul buffer RAM (remplace 192+ sendContent)
  // Pire cas : 48 modes × max 22 chars + guillemets/virgules + [] ≈ 1100 octets
  static char modeBuf[1200];  // static (stack trop petit sur ESP8266)
  int mpos = 0;
  modeBuf[mpos++] = '[';
  for (int i = 0; i < NUM_MODES && mpos < (int)sizeof(modeBuf) - 5; i++) {
    if (i) modeBuf[mpos++] = ',';
    modeBuf[mpos++] = '"';
    PGM_P n = (PGM_P)pgm_read_ptr(&modeNames[i]);
    char c;
    while ((c = pgm_read_byte(n++)) && mpos < (int)sizeof(modeBuf) - 3) modeBuf[mpos++] = c;
    modeBuf[mpos++] = '"';
  }
  modeBuf[mpos++] = ']';
  modeBuf[mpos] = '\0';
  webServer.sendContent(modeBuf, mpos);
  yield();

  // HTML_TAIL (~3.5 KB) — envoyé en morceaux de 900 B avec yield() entre chaque
  sendProgmemChunked(HTML_TAIL);

  webServer.sendContent("", 0);  // chunk terminateur HTTP : "0\r\n\r\n"
}

// ── Helper : envoi JSON chunked, 2 chunks seulement ──────────────────────────
// Problèmes évités :
//   • send(code, type, charptr) → conversion String implicite → heap fragmentation
//   • setContentLength(N) + send("") + sendContent(buf,N) → Content-Length parfois
//     ignoré selon la version de la lib, navigateur attend indéfiniment
// Solution : chunked CONTENT_LENGTH_UNKNOWN + 1 gros chunk + chunk terminateur.
// Compatible avec toutes les versions d'ESP8266WebServer.
static void sendJson(const char* buf, size_t len) {
  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "application/json", "");
  webServer.sendContent(buf, len);   // un seul gros chunk de données
  webServer.sendContent(buf, 0);     // chunk terminateur HTTP : "0\r\n\r\n"
}

// ── Builder JSON compact dans un buffer statique ─────────────────────────────
// Retourne le nombre d'octets écrits (sans le '\0').
// Tailles max calculées (pire cas) :
//   header commun  : {"t":"<31>","v":"<31>","i":47,"g":"lp"} → 90 octets
//   "lp"  data     : ,"state":"FLOAT","cnt":4294967295,"d":[1,0,...×128] → 278 octets
//   "bar" data     : ,"cur":14190,"max":14190,"pct":100 → 35 octets
//   texte seul     : } → 1 octet
//   Total max "lp" : 90 + 278 + 2 = 370 → buffer 400 octets (marge confortable)
//   Note : "osc" et "fft" supprimés — texte seul, canvas trop lourd pour l'ESP8266
#define JBUF_SZ 400
static size_t buildJsonData(char* buf) {
  size_t pos = 0;

  // En-tête commun — toujours présent
  pos += snprintf(buf + pos, JBUF_SZ - pos,
    "{\"t\":\"%s\",\"v\":\"%s\",\"i\":%u,\"g\":\"%s\"",
    webTitle, webValue, (unsigned)currentMode, webGraphType);

  if (strcmp(webGraphType, "bar") == 0) {
    pos += snprintf(buf + pos, JBUF_SZ - pos,
      ",\"cur\":%u,\"max\":%u,\"pct\":%u",
      webBarCurMV, webBarMaxMV, (unsigned)webBarPct);

  } else if (strcmp(webGraphType, "lp") == 0) {
    pos += snprintf(buf + pos, JBUF_SZ - pos,
      ",\"state\":\"%s\",\"cnt\":%lu,\"d\":[",
      webProbeState, (unsigned long)webPulseCount);
    for (int i = 0; i < 128 && pos + 3 < JBUF_SZ; i++) {
      if (i) buf[pos++] = ',';
      buf[pos++] = probeSamples[(probeHead + i) % 128] ? '1' : '0';
    }
    if (pos + 2 < JBUF_SZ) buf[pos++] = ']';
  }

  if (pos + 1 < JBUF_SZ) buf[pos++] = '}';
  buf[pos] = '\0';
  return pos;
}

// GET /data  → JSON unifié (oscilloscope, FFT, bargraph, sonde, texte)
void handleWebData() {
  static char buf[JBUF_SZ];  // static (stack trop petit sur ESP8266)
  sendJson(buf, buildJsonData(buf));
}

// /wave, /probe, /bar, /fft supprimés — toutes les données sont dans /data
// (économie ~1700 octets BSS sur 80 KB RAM disponible)

// GET /set?m=N  → change le mode en cours
void handleWebSetMode() {
  if (webServer.hasArg("m")) {
    int req = webServer.arg("m").toInt();
    if (req >= 0 && req < NUM_MODES) {
      pendingWebMode = req;
      button1LongPressed = 1;  // Force la sortie du mode en cours
    }
  }
  webServer.send(200, "text/plain", "ok");
}

// ── Initialisation WiFi et serveur ────────────────────────────────────────
void setupWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  // Affichage "connexion en cours"
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0,  8, "WiFi: AAMI");
  u8g2.drawStr(0, 18, "Connexion...");
  displaySend();

  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000UL) {
    delay(300);
    yield();
  }

  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP();

    // Affiche l'IP sur l'OLED pour que l'utilisateur sache où se connecter
    char ipStr[20];
    ip.toString().toCharArray(ipStr, sizeof(ipStr));

    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(0,  8, "WiFi OK!");
    u8g2.drawStr(0, 18, "http://");
    u8g2.drawStr(0, 28, ipStr);
    displaySend();
    delay(3000);
  } else {
    // Échec — la sonde fonctionne quand même, juste sans web
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(0,  8, "WiFi: ECHEC");
    u8g2.drawStr(0, 18, "Mode local seul");
    displaySend();
    delay(2000);
  }
}

void setupWebServer() {
  webServer.on("/",     handleWebRoot);
  webServer.on("/data", handleWebData);
  webServer.on("/set",  handleWebSetMode);
  // /wave, /bar, /fft, /probe supprimés — tout est inline dans /data
  webServer.on("/update", HTTP_GET,  handleOTAPage);
  webServer.on("/update", HTTP_POST, handleOTAUpload, handleOTAUploadData);
  webServer.begin();
}

// ============================================================================
// OTA UPDATE HANDLERS
// ============================================================================

// Web page for firmware upload
void handleOTAPage() {
  if (otaUpdateInProgress) {
    webServer.send(503, "text/plain", "Upload in progress...");
    return;
  }

  String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>SuperProbe OTA Update</title>
  <style>
    body { font-family: Arial; max-width: 500px; margin: 50px auto; background: #f0f0f0; }
    .container { background: white; padding: 20px; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); }
    h1 { color: #333; text-align: center; }
    .form-group { margin: 15px 0; }
    label { display: block; margin-bottom: 5px; font-weight: bold; color: #555; }
    input[type="file"] { padding: 8px; border: 1px solid #ddd; border-radius: 4px; width: 100%; box-sizing: border-box; }
    button { width: 100%; padding: 10px; background: #4CAF50; color: white; border: none; border-radius: 4px; cursor: pointer; font-size: 16px; }
    button:hover { background: #45a049; }
    button:disabled { background: #cccccc; cursor: not-allowed; }
    #progressBar { display: none; width: 100%; height: 30px; background: #f0f0f0; border-radius: 4px; overflow: hidden; margin-top: 10px; }
    #progress { height: 100%; background: #4CAF50; width: 0%; transition: width 0.3s; display: flex; align-items: center; justify-content: center; color: white; font-weight: bold; }
    #status { margin-top: 10px; text-align: center; color: #666; }
    .info { background: #e3f2fd; padding: 10px; border-left: 4px solid #2196F3; margin-bottom: 15px; border-radius: 4px; }
  </style>
</head>
<body>
  <div class="container">
    <h1>SuperProbe OTA Update</h1>
    <div class="info">
      <strong>Instructions:</strong><br>
      1. Click "Choose File" and select a SuperProbe.ino.bin file<br>
      2. Click "Upload Firmware"<br>
      3. Wait for upload to complete (do NOT close this page)<br>
      4. Device will reboot automatically
    </div>
    <div class="form-group">
      <label for="file">Select Firmware File (.bin)</label>
      <input type="file" id="file" accept=".bin" />
    </div>
    <button onclick="uploadFirmware()" id="uploadBtn">Upload Firmware</button>
    <div id="progressBar">
      <div id="progress">0%</div>
    </div>
    <div id="status"></div>
  </div>

  <script>
    function uploadFirmware() {
      const file = document.getElementById('file').files[0];
      if (!file) {
        alert('Please select a file first');
        return;
      }

      if (!file.name.endsWith('.bin')) {
        alert('Please select a .bin file');
        return;
      }

      const btn = document.getElementById('uploadBtn');
      btn.disabled = true;
      btn.textContent = 'Uploading...';

      const xhr = new XMLHttpRequest();
      const formData = new FormData();
      formData.append('firmware', file);

      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) {
          const percent = Math.round((e.loaded / e.total) * 100);
          document.getElementById('progressBar').style.display = 'block';
          document.getElementById('progress').style.width = percent + '%';
          document.getElementById('progress').textContent = percent + '%';
          document.getElementById('status').textContent = 'Uploading: ' + percent + '%';
        }
      };

      xhr.onload = () => {
        if (xhr.status === 200) {
          document.getElementById('status').textContent = 'Upload complete! Device rebooting...';
          document.getElementById('status').style.color = '#4CAF50';
          setTimeout(() => { window.location.reload(); }, 3000);
        } else {
          document.getElementById('status').textContent = 'Upload failed: ' + xhr.responseText;
          document.getElementById('status').style.color = '#f44336';
          btn.disabled = false;
          btn.textContent = 'Upload Firmware';
        }
      };

      xhr.onerror = () => {
        document.getElementById('status').textContent = 'Upload error!';
        document.getElementById('status').style.color = '#f44336';
        btn.disabled = false;
        btn.textContent = 'Upload Firmware';
      };

      xhr.open('POST', '/update');
      xhr.send(formData);
    }
  </script>
</body>
</html>
)rawliteral";

  webServer.send(200, "text/html", html);
}

// Handle firmware upload
void handleOTAUpload() {
  if (Update.hasError()) {
    webServer.send(400, "text/plain", "Update failed");
  } else {
    webServer.client().setNoDelay(true);
    webServer.send(200, "text/plain", "OK");
    delay(100);
    ESP.restart();
  }
}

// Handle upload data chunks
void handleOTAUploadData() {
  if (!otaUpdateInProgress) {
    otaUpdateInProgress = true;
    if (!Update.begin(-1, U_FLASH)) {
      Update.printError(Serial);
      webServer.send(400, "text/plain", "Update begin failed");
      otaUpdateInProgress = false;
      return;
    }
  }

  uint32_t written = 0;
  HTTPUpload& upload = webServer.upload();

  if (upload.status == UPLOAD_FILE_START) {
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
      webServer.send(400, "text/plain", "Update write failed");
      otaUpdateInProgress = false;
      return;
    }
    otaUpdateProgress = (Update.progress() * 100) / Update.size();
  } else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
    } else {
      Update.printError(Serial);
      webServer.send(400, "text/plain", "Update end failed");
      otaUpdateInProgress = false;
    }
  }
}

// Setup ArduinoOTA for IDE uploads
void setupOTA() {
  ArduinoOTA.setHostname("superprobe");
  // Pas de mot de passe — réseau local de confiance

  ArduinoOTA.onStart([]() {
    otaUpdateInProgress = true;
    otaUpdateProgress   = 0;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(14, 9, "OTA Update...");
    u8g2.drawRFrame(1, 13, 126, 14, 3);   // cadre barre de progression
    u8g2.sendBuffer();
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    otaUpdateProgress = (uint8_t)(progress / (total / 100));
    uint8_t pct = otaUpdateProgress;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(14, 9, "OTA Update...");
    // Cadre + remplissage proportionnel (zone intérieure = 122 px)
    u8g2.drawRFrame(1, 13, 126, 14, 3);
    uint8_t filled = (uint8_t)(122UL * pct / 100);
    if (filled) u8g2.drawBox(3, 15, filled, 10);
    // Pourcentage en mode XOR : visible sur fond clair ET foncé
    char pctBuf[5];
    snprintf(pctBuf, sizeof(pctBuf), "%u%%", pct);
    uint8_t tx = (128 - (uint8_t)u8g2.getStrWidth(pctBuf)) / 2;
    u8g2.setDrawColor(2);   // XOR
    u8g2.drawStr(tx, 24, pctBuf);
    u8g2.setDrawColor(1);   // retour normal
    u8g2.sendBuffer();
  });

  ArduinoOTA.onEnd([]() {
    otaUpdateInProgress = false;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(22, 12, "Update OK !");
    u8g2.drawStr(10, 27, "Redemarrage...");
    u8g2.sendBuffer();
    // L'ESP redémarre automatiquement juste après ce callback
  });

  ArduinoOTA.onError([](ota_error_t error) {
    otaUpdateInProgress = false;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(16, 12, "OTA Erreur !");
    char eBuf[16];
    snprintf(eBuf, sizeof(eBuf), "Code: %u", (unsigned)error);
    u8g2.drawStr(4, 27, eBuf);
    u8g2.sendBuffer();
  });

  ArduinoOTA.begin();

  // mDNS après ArduinoOTA.begin() — port 8266 correct pour ESP8266
  if (MDNS.begin("superprobe")) {
    MDNS.addService("http",    "tcp", 80);
    MDNS.addService("arduino", "tcp", 8266);  // 8266 = ESP8266, pas 3232 (ESP32)
  }
}

// Forward declarations
ICACHE_RAM_ATTR void button1ISR();
ICACHE_RAM_ATTR void button2ISR();
ICACHE_RAM_ATTR void buttonOkISR();
// Helpers groupes/favoris (prototypes)
uint8_t modeToGroup(uint8_t mode);
void    jumpToGroupStart();
void    navigateNext();
void    navigatePrev();
uint8_t favPosition(uint8_t mode);
bool    isFavorite(uint8_t mode);
void    toggleFavorite(uint8_t mode);
void    saveFavorites();
void    loadFavorites();

// ============================================================================
// SETUP
// ============================================================================

void setup() {
  // Release GPIO1 (TX) and GPIO3 (RX) from UART hardware
  Serial.end();
  pinMode(BUTTON_OK, INPUT_PULLUP);
  delay(500);


  // CPU à 160 MHz pour précision des mesures de timing
  system_update_cpu_freq(160);

  // OLED HW_I2C (GPIO4=SDA, GPIO5=SCL, GPIO16=RST)
  // Wire.setClock() avant begin() pour que l'init SSD1306 tourne déjà à 400 kHz
  Wire.begin();
  Wire.setClock(400000UL);   // 400 kHz → transfert framebuffer ~12 ms au lieu de ~46 ms
  u8g2.begin();
  delay(50);
  u8g2.setPowerSave(0);
  u8g2.setContrast(255);
  u8g2.setDrawColor(1);

  // Splash screen
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x12_tf);
  u8g2.setCursor(20, 12);
  u8g2.print("SuperProbe");
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.setCursor(25, 24);
  u8g2.print("ESP8266 v1.0");
  displaySend();
  delay(1500);

  // GPIO probe network — tous en haute-Z par défaut, chaque mode configure ce dont il a besoin
  // GPIO14 (R4=330Ω) et GPIO15 (R3=470Ω) : OUTPUT chargerait la pointe unique → INPUT
  // GPIO13 (R2=100kΩ) : plus utilisé comme capacimètre ; SCL I²C sniffer (reconfigurée en mode)
  pinMode(PROBE_INPUT, INPUT);
  pinMode(PROBE_OUTPUT, INPUT);      // haute-Z : pas de charge via R4=330Ω
  pinMode(PROBE_POWER_100K, INPUT);  // haute-Z : capacimètre supprimé, R2 sans effet
  pinMode(PROBE_POWER_470, INPUT);   // haute-Z : pas de charge via R3=470Ω

  // Boutons (actif-bas, pull-up interne)
  pinMode(BUTTON1_PIN, INPUT_PULLUP);
  pinMode(BUTTON_OK,   INPUT_PULLUP);
  pinMode(BUTTON2_PIN, INPUT_PULLUP);
  pinMode(ADC_PIN, INPUT);

  // Interruptions boutons
  // Note : pulseCounterISR sur GPIO12 est attaché/détaché uniquement dans
  // les modes fréquence/compteur pour éviter les fausses impulsions.
  attachInterrupt(digitalPinToInterrupt(BUTTON1_PIN), button1ISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(BUTTON_OK),   buttonOkISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(BUTTON2_PIN), button2ISR, CHANGE);

  menuIdleTimer = millis();

  // Initialize EEPROM and load persistent settings
  EEPROM.begin(EEPROM_SIZE);
  delay(100);  // Allow EEPROM to initialize

  // Check if EEPROM has been initialized (magic number)
  uint8_t magic = EEPROM.read(EEPROM_ADDR_MAGIC);

  if (magic == EEPROM_MAGIC) {
    // EEPROM initialisé — charger les valeurs sauvegardées
    wifiEnabled      = (EEPROM.read(EEPROM_ADDR_WIFI_ENABLED) != 0);
    webServerEnabled = (EEPROM.read(EEPROM_ADDR_WEBSERVER_ENABLED) != 0);
    // Restaurer dernier mode et groupe
    uint8_t savedMode  = EEPROM.read(EEPROM_ADDR_LAST_MODE);
    uint8_t savedGroup = EEPROM.read(EEPROM_ADDR_LAST_GROUP);
    if (savedMode < NUM_MODES)   currentMode  = savedMode;
    if (savedGroup < NUM_GROUPS) currentGroup = savedGroup;
    // Charger les favoris
    loadFavorites();
  } else {
    // EEPROM non initialisé — valeurs par défaut
    wifiEnabled = true;
    webServerEnabled = true;
    EEPROM.write(EEPROM_ADDR_MAGIC,             EEPROM_MAGIC);
    EEPROM.write(EEPROM_ADDR_WIFI_ENABLED,      1);
    EEPROM.write(EEPROM_ADDR_WEBSERVER_ENABLED, 1);
    EEPROM.write(EEPROM_ADDR_LAST_MODE,         0);
    EEPROM.write(EEPROM_ADDR_LAST_GROUP,        0);
    for (uint8_t i = 0; i < MAX_FAVORITES; i++)
      EEPROM.write(EEPROM_ADDR_FAVORITES + i, 0xFF);
    EEPROM.commit();
  }

  // WiFi AP + serveur web (conditional based on settings)
  if (wifiEnabled) {
    setupWifi();
    setupOTA();  // OTA toujours actif si WiFi connecté
    if (webServerEnabled) {
      setupWebServer();
    }
  }

}

// ============================================================================
// INTERRUPT SERVICE ROUTINES
// ============================================================================

ICACHE_RAM_ATTR void pulseCounterISR() {
  // Rising edge counter for frequency and event modes
  pulseCount++;
}

// PRBS generator for mode_noise() — Ticker callback (IRAM)
static volatile uint16_t s_noiseLFSR = 0xACE1;
ICACHE_RAM_ATTR void noiseTickISR() {
  // LFSR 16 bits, polynôme x^16+x^15+x^13+x^4+1 → séquence maximale 65535 bits
  uint16_t bit = ((s_noiseLFSR >> 0) ^ (s_noiseLFSR >> 2) ^
                  (s_noiseLFSR >> 3) ^ (s_noiseLFSR >> 5)) & 1U;
  s_noiseLFSR = (s_noiseLFSR >> 1) | (uint16_t)(bit << 15);
  digitalWrite(PROBE_OUTPUT, bit);
}

// ============================================================================
// 1-WIRE BUS PRIMITIVES  (GPIO12 = PROBE_INPUT, pulled up externally 4.7kΩ→3V3)
// ============================================================================
// OW_LOW   : drive GPIO12 low  (output LOW)
// OW_FLOAT : release GPIO12    (input / hi-Z, pull-up holds it HIGH)
// OW_READ  : sample GPIO12 (1 = HIGH, 0 = LOW)
// All access via GPIO registers for deterministic sub-µs timing.
#define OW_LOW()   do { GPES = (1 << 12); GPOC = (1 << 12); } while (0)
#define OW_FLOAT() do { GPEC = (1 << 12); } while (0)
#define OW_READ()  ((GPI >> 12) & 1)

// Reset pulse → returns 1 if at least one device answered with a presence pulse.
static uint8_t ow_reset() {
  OW_LOW();
  delayMicroseconds(480);     // Reset pulse ≥ 480 µs
  OW_FLOAT();
  delayMicroseconds(70);      // Wait for presence pulse window
  uint8_t presence = (OW_READ() == 0) ? 1 : 0;
  delayMicroseconds(410);     // Rest of 480 µs slot
  return presence;
}

// Write one bit (drive LOW then release at bit time)
static void ow_write_bit(uint8_t bit) {
  OW_LOW();
  if (bit) {
    delayMicroseconds(6);     // Slot start, then release → '1'
    OW_FLOAT();
    delayMicroseconds(64);
  } else {
    delayMicroseconds(60);    // Hold low for '0'
    OW_FLOAT();
    delayMicroseconds(10);
  }
}

// Read one bit
static uint8_t ow_read_bit() {
  OW_LOW();
  delayMicroseconds(6);
  OW_FLOAT();
  delayMicroseconds(9);
  uint8_t bit = OW_READ();
  delayMicroseconds(55);
  return bit;
}

// Write byte LSB-first
static void ow_write_byte(uint8_t b) {
  for (uint8_t i = 0; i < 8; i++) {
    ow_write_bit(b & 1);
    b >>= 1;
  }
}

// Read byte LSB-first
static uint8_t ow_read_byte() {
  uint8_t b = 0;
  for (uint8_t i = 0; i < 8; i++) {
    b |= (uint8_t)(ow_read_bit() << i);
  }
  return b;
}

// ============================================================================
// MAIN LOOP
// ============================================================================

void loop() {
  // handleClient() appelé en tête de CHAQUE itération — y compris entre deux
  // cadres des modes "single-frame" (ex. oscilloscope) qui retournent sans
  // avoir positionné isMenuMode=1. C'est le "scheduler" naturel de l'ESP8266.
  if (webServerEnabled) webServer.handleClient();
  ArduinoOTA.handle();

  if (isMenuMode) {
    handleMenu();
    delay(5);   // petit yield menu — sans ça la boucle spin à 100% en mode idle
  } else {
    executeMode(currentMode);

    if (pendingWebMode >= 0) {
      // Changement de mode demandé depuis le web
      currentMode    = (uint8_t)pendingWebMode;
      pendingWebMode = -1;
      isMenuMode     = 0;
      menuIdleTimer  = millis();
      button1Pressed = 0; button2Pressed = 0;
      button1LongPressed = 0; button2LongPressed = 0;
    } else if (isMenuMode) {
      // Mode a positionné isMenuMode=1 → retour menu normal
      menuIdleTimer = millis();
      button1Pressed = 0; button2Pressed = 0;
      button1LongPressed = 0; button2LongPressed = 0;
    }
    // isMenuMode==0 && pendingWebMode<0 : mode "single-frame" encore en cours
    // → loop() reviendra au top, appellera handleClient(), puis re-exécutera le mode
  }
}

// ============================================================================
// MENU SYSTEM
// ============================================================================
//
//  Navigation dans le menu :
//    B1 court  → mode précédent dans le groupe courant
//    B2 court  → mode suivant dans le groupe courant
//    B1 long   → groupe précédent (saute au premier mode du groupe)
//    B2 long   → groupe suivant  (saute au premier mode du groupe)
//    OK court  → lancer le mode affiché
//    OK long   → ajouter / retirer des favoris (★)
//
//  Navigation dans un mode :
//    B1 / B2   → action propre au mode (±valeur, etc.)
//    OK        → quitter vers menu (court ou long)
// ============================================================================

void handleMenu() {
  static unsigned long lastDisplayUpdate = 0;
  unsigned long now = millis();

  // ── Changement de mode depuis l'interface web ──────────────────────────────
  if (pendingWebMode >= 0) {
    currentMode    = (uint8_t)pendingWebMode;
    currentGroup   = modeToGroup(currentMode);
    pendingWebMode = -1;
    isMenuMode     = 0;
    menuIdleTimer  = millis();
    lastDisplayUpdate = 0;
    return;
  }

  // ── Affichage (100 ms) ───────────────────────────────────────────────────
  if (now - lastDisplayUpdate >= 100) {
    lastDisplayUpdate = now;
    u8g2.clearBuffer();

    // Ligne 1 : [Groupe] pos/total  *
    u8g2.setFont(u8g2_font_5x8_tf);
    char hdr[24];
    if (currentGroup == GROUP_FAVORITES) {
      if (favCount == 0)
        snprintf(hdr, sizeof(hdr), "[Favoris] vide");
      else {
        uint8_t fi = favPosition(currentMode);
        snprintf(hdr, sizeof(hdr), "[Favoris] %u/%u", (unsigned)(fi+1), (unsigned)favCount);
      }
    } else {
      const ModeGroup* g = &GROUPS[currentGroup];
      uint8_t posInGrp  = currentMode - g->first + 1;
      uint8_t grpSize   = g->last - g->first + 1;
      snprintf(hdr, sizeof(hdr), "[%s] %u/%u%s",
               g->name, (unsigned)posInGrp, (unsigned)grpSize,
               isFavorite(currentMode) ? " *" : "");
    }
    u8g2.drawStr(0, 8, hdr);

    // Séparateur
    u8g2.drawHLine(0, 10, 128);

    // Zone mode : nom centré (grand) ou message si favoris vide
    if (currentGroup == GROUP_FAVORITES && favCount == 0) {
      u8g2.setFont(u8g2_font_5x7_tf);
      u8g2.drawStr(4, 22, "Aucun favori");
      u8g2.setFont(u8g2_font_4x6_tf);
      u8g2.drawStr(4, 31, "OK long = ajouter");
    } else {
      char fname[24];
      getModeNameP(currentMode, fname, sizeof(fname));
      u8g2.setFont(u8g2_font_9x15B_tf);
      uint16_t sw = u8g2.getStrWidth(fname);
      uint8_t  yPos = 28;
      if (sw > 126) {
        u8g2.setFont(u8g2_font_6x12_tf);
        sw   = u8g2.getStrWidth(fname);
        yPos = 27;
      }
      int16_t xPos = ((int16_t)128 - (int16_t)sw) / 2;
      if (xPos < 0) xPos = 0;
      u8g2.drawStr((uint8_t)xPos, yPos, fname);
    }
    displaySend();
  }

  // ── OK court : lancer le mode ─────────────────────────────────────────────
  if (buttonOkPressed) {
    buttonOkPressed = 0;
    if (currentGroup == GROUP_FAVORITES && favCount == 0) return;  // rien à lancer
    // Sauvegarder position
    EEPROM.write(EEPROM_ADDR_LAST_MODE,  currentMode);
    EEPROM.write(EEPROM_ADDR_LAST_GROUP, currentGroup);
    EEPROM.commit();
    isMenuMode = 0;
    menuIdleTimer = millis();
    lastDisplayUpdate = 0;
    return;
  }

  // ── OK long : toggle favori ───────────────────────────────────────────────
  if (buttonOkLongPressed) {
    buttonOkLongPressed = 0;
    if (currentGroup != GROUP_FAVORITES || favCount > 0)
      toggleFavorite(currentMode);
    lastDisplayUpdate = 0;
    return;
  }

  // ── B1 long : groupe précédent ────────────────────────────────────────────
  if (button1LongPressed) {
    button1LongPressed = 0;
    if (currentGroup == 0) currentGroup = NUM_GROUPS - 1;
    else currentGroup--;
    jumpToGroupStart();
    lastDisplayUpdate = 0;
    return;
  }

  // ── B2 long : groupe suivant ──────────────────────────────────────────────
  if (button2LongPressed) {
    button2LongPressed = 0;
    currentGroup++;
    if (currentGroup >= NUM_GROUPS) currentGroup = 0;
    jumpToGroupStart();
    lastDisplayUpdate = 0;
    return;
  }

  // ── B1 court : mode précédent dans le groupe ─────────────────────────────
  if (button1Pressed) {
    button1Pressed = 0;
    navigatePrev();
    lastDisplayUpdate = 0;
  }

  // ── B2 court : mode suivant dans le groupe ────────────────────────────────
  if (button2Pressed) {
    button2Pressed = 0;
    navigateNext();
    lastDisplayUpdate = 0;
  }
}

// ============================================================================
// HELPERS — Groupes et Favoris
// ============================================================================

uint8_t modeToGroup(uint8_t mode) {
  for (uint8_t g = 0; g < NUM_GROUPS - 1; g++) {   // exclure groupe Favoris
    if (mode >= GROUPS[g].first && mode <= GROUPS[g].last) return g;
  }
  return 0;
}

void jumpToGroupStart() {
  if (currentGroup == GROUP_FAVORITES) {
    if (favCount > 0) currentMode = favModes[0];
    // sinon : garder currentMode (message "vide" affiché)
  } else {
    currentMode = GROUPS[currentGroup].first;
  }
}

void navigateNext() {
  if (currentGroup == GROUP_FAVORITES) {
    if (favCount == 0) return;
    uint8_t fi = (favPosition(currentMode) + 1) % favCount;
    currentMode = favModes[fi];
  } else {
    const ModeGroup* g = &GROUPS[currentGroup];
    currentMode = (currentMode >= g->last) ? g->first : currentMode + 1;
  }
}

void navigatePrev() {
  if (currentGroup == GROUP_FAVORITES) {
    if (favCount == 0) return;
    uint8_t fi = favPosition(currentMode);
    currentMode = favModes[(fi == 0) ? favCount - 1 : fi - 1];
  } else {
    const ModeGroup* g = &GROUPS[currentGroup];
    currentMode = (currentMode <= g->first) ? g->last : currentMode - 1;
  }
}

uint8_t favPosition(uint8_t mode) {
  for (uint8_t i = 0; i < favCount; i++) if (favModes[i] == mode) return i;
  return 0;
}

bool isFavorite(uint8_t mode) {
  for (uint8_t i = 0; i < favCount; i++) if (favModes[i] == mode) return true;
  return false;
}

void toggleFavorite(uint8_t mode) {
  for (uint8_t i = 0; i < favCount; i++) {
    if (favModes[i] == mode) {
      // Supprimer : décaler le tableau
      for (uint8_t j = i; j < favCount - 1; j++) favModes[j] = favModes[j+1];
      favCount--;
      saveFavorites();
      return;
    }
  }
  // Ajouter si place disponible
  if (favCount < MAX_FAVORITES) {
    favModes[favCount++] = mode;
    saveFavorites();
  }
}

void saveFavorites() {
  for (uint8_t i = 0; i < MAX_FAVORITES; i++)
    EEPROM.write(EEPROM_ADDR_FAVORITES + i, (i < favCount) ? favModes[i] : 0xFF);
  EEPROM.commit();
}

void loadFavorites() {
  favCount = 0;
  for (uint8_t i = 0; i < MAX_FAVORITES; i++) {
    uint8_t m = EEPROM.read(EEPROM_ADDR_FAVORITES + i);
    if (m < NUM_MODES) favModes[favCount++] = m;
  }
}

// ============================================================================
// FORWARD DECLARATIONS (requis car executeMode() est défini avant ces fonctions)
// ICACHE_FLASH_ATTR omis ici : c'est le comportement par défaut sur ESP8266 Arduino.
// L'attribut sur la définition (plus bas dans le fichier) suffit.
// ============================================================================
void mode_manchester();
void mode_dtmf();
void mode_chirp();
void mode_dutySweep();
void mode_squareWaveDetect();
void mode_potentiometer();
void mode_debounceAnalyzer();
void mode_logicAnalyzer();
void mode_signalIntegrity();

// ============================================================================
// MODE EXECUTION DISPATCHER
// ============================================================================

void executeMode(uint8_t mode) {
  switch(mode) {
    // Groupe 0: Mesure passive
    case MODE_LOGIC_PROBE:   mode_logicProbe();       break;
    case MODE_VOLTMETER_15V: mode_voltmeter(ADC_FULLSCALE_MV); break;
    case MODE_FREQUENCY:     mode_frequency();        break;
    case MODE_EVENT_COUNT:   mode_eventCount();       break;
    case MODE_DUTY_CYCLE:    mode_dutyCycle();        break;
    case MODE_PULSE_WIDTH:   mode_pulseWidth();       break;
    case MODE_OSCILLOSCOPE:  mode_oscilloscope();     break;
    case MODE_FFT:           mode_fft();              break;
    case MODE_BARGRAPH:      mode_bargraph();         break;
    case MODE_OHMMETER:      mode_ohmmeter();         break;
    case MODE_CAPACITANCE:   mode_capacitance();      break;  // NEW
    case MODE_PEAK_DETECTOR: mode_peakDetector();     break;  // NEW
    case MODE_RMS_VOLTAGE:   mode_rmsVoltage();       break;  // NEW
    // Groupe 1: Analyse protocoles
    case MODE_RS232:         mode_rs232decoder();     break;
    case MODE_RS485:         mode_rs485decoder();     break;
    case MODE_I2C_SNIFF:     mode_i2cSniffer();       break;
    case MODE_1WIRE:         mode_1wire();            break;
    case MODE_DMX512:        mode_dmx512();           break;
    case MODE_MIDI_GEN:      mode_midiGen();          break;
    case MODE_NEC_IR:        mode_necIR();            break;
    case MODE_AUTODETECT:    mode_autodetect();       break;
    case MODE_MANCHESTER:    mode_manchester();       break;  // NEW
    case MODE_DTMF:          mode_dtmf();             break;  // NEW
    // Groupe 2: Génération signaux
    case MODE_LOGIC_PULSER:  mode_logicPulser();      break;
    case MODE_SIGNAL_GEN:    mode_signalGen();        break;
    case MODE_SQUARE_WAVE:   mode_squareWave();       break;
    case MODE_PWM:           mode_pwm();              break;
    case MODE_NOISE:         mode_noise();            break;
    case MODE_CHIRP:         mode_chirp();            break;
    case MODE_DUTY_SWEEP:    mode_dutySweep();        break;
    case MODE_AM_MOD:        mode_amMod();            break;
    // Groupe 3: Test composants
    case MODE_DIODE:         mode_diode();            break;
    case MODE_LED:           mode_led();              break;
    case MODE_CONTINUITY:    mode_continuity();       break;
    case MODE_OPEN_DRAIN:    mode_openDrain();        break;
    case MODE_DEBOUNCE:      mode_debounce();         break;
    case MODE_SQUARE_WAVE_DETECT: mode_squareWaveDetect();  break;  // NEW
    case MODE_POTENTIOMETER: mode_potentiometer();    break;  // NEW
    case MODE_DEBOUNCE_ANALYZER: mode_debounceAnalyzer(); break;  // NEW
    case MODE_LOGIC_ANALYZER:    mode_logicAnalyzer();  break;  // NEW
    case MODE_SIGNAL_INTEGRITY:  mode_signalIntegrity(); break;  // NEW
    // Groupe 4: Servo/Contrôle
    case MODE_SERVO_OUT:     mode_servoOut();         break;
    case MODE_SERVO_IN:      mode_servoIn();          break;
    case MODE_SERIAL_GEN:    mode_serialGen();        break;
    case MODE_SETTINGS:      mode_settings();         break;
    // Groupe 6: Nouveaux outils
    case MODE_I2C_SCANNER:   mode_i2cScanner();       break;
    case MODE_LOGIC_LEVEL:   mode_logicLevel();       break;
    default:                 isMenuMode = 1;
  }
  // Restore all probe pins to high-impedance after mode execution
  // to prevent loading the probe tip between modes.
  pinMode(PROBE_OUTPUT, INPUT);        // GPIO14 (R4=330Ω) → high-Z
  pinMode(PROBE_POWER_100K, INPUT);    // GPIO13 (R2=100kΩ) → high-Z
  pinMode(PROBE_POWER_470, INPUT);     // GPIO15 (R3=470Ω) → high-Z
}

// ============================================================================
// MODE IMPLEMENTATIONS
// Layout: small title at y=9, large value at y=28 (font 9x15B = 15px tall)
// ============================================================================

// Met à jour uniquement les données web (sans toucher à l'OLED).
// À appeler dans les modes qui dessinent leur propre affichage graphique.
void updateWebData(const char* title, const char* value) {
  strncpy(webTitle, title, sizeof(webTitle) - 1);
  webTitle[sizeof(webTitle) - 1] = '\0';
  strncpy(webValue, value, sizeof(webValue) - 1);
  webValue[sizeof(webValue) - 1] = '\0';
  webGraphType[0] = '\0';   // Affichage texte par défaut (pas de canvas)
}

// Helper: draw title (small) + main value (large) sur OLED
//         et met à jour les données partagées avec la page web
void showValue(const char* title, const char* value) {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0, 9, title);
  u8g2.setFont(u8g2_font_9x15B_tf);
  u8g2.drawStr(0, 28, value);
  displaySend();
  updateWebData(title, value);
}

// 1. LOGIC PROBE - HIGH/LOW/FLOAT + diagramme temporel (OLED et web)
//
// Mise en page OLED (128×32) :
//   Gauche  0..43 px  : état en grand (font 7x13B) + compteur en petit
//   x=44              : séparateur vertical
//   Droite 46..127 px : diagramme temporel (82 px larges, y=4..27)
//
// Échantillonnage : ADC (A0) toutes les 5 ms → même signal que la sonde.
// digitalRead(GPIO12) NE PAS utiliser — GPIO12 n'est pas forcément connecté.
void mode_logicProbe() {
  pulseCount = 0;
  memset(probeSamples, 0, sizeof(probeSamples));
  probeHead = 0;

  // Pas d'interruption sur GPIO12 (non connecté à la sonde) :
  // les fronts montants sont détectés directement sur les échantillons ADC.
  uint8_t prevSample = 0;   // état précédent pour détection front montant

  unsigned long lastRefresh = 0;
  unsigned long lastSample  = 0;

  while (isMenuMode == 0) {
    unsigned long now = millis();

    // ── Échantillonnage via ADC (5 ms) ──────────────────────────────────────
    // Seuil : 144 counts ≈ 2.0V probe × (100/(330+100)) = 465mV sur A0 (diviseur R5/R6)
    if (now - lastSample >= 5UL) {
      lastSample = now;
      uint8_t curSample = ((uint16_t)analogRead(ADC_PIN) > 144) ? 1 : 0;
      // Détection front montant LOW→HIGH = une impulsion
      if (curSample == 1 && prevSample == 0) {
        pulseCount++;
      }
      prevSample = curSample;
      probeSamples[probeHead] = curSample;
      probeHead = (probeHead + 1) % 128;
    }

    // ── Affichage OLED (100 ms) ──────────────────────────────────────────────
    if (now - lastRefresh >= DISPLAY_REFRESH_MS) {
      lastRefresh = now;

      uint16_t adcVal = (uint16_t)analogRead(ADC_PIN);
      // Multiplier par 4.3 pour corriger le diviseur R5=330k/R6=100k
      float    voltage = adcVal * ADC_SCALE * ADC_DIV_RATIO;
      const char* state;
      if      (voltage > 2.0f) state = "HIGH";
      else if (voltage < 0.8f) state = "LOW";
      else                     state = "FLOAT";

      u8g2.clearBuffer();

      // ── Zone gauche : état en grand + compteur ───────────────────────────
      u8g2.setFont(u8g2_font_7x13B_tf);       // 13 px de haut — lisible
      u8g2.drawStr(0, 14, state);

      u8g2.setFont(u8g2_font_5x8_tf);
      char cntBuf[10];
      snprintf(cntBuf, sizeof(cntBuf), "%lu p", pulseCount);
      u8g2.drawStr(0, 29, cntBuf);

      // ── Séparateur vertical ──────────────────────────────────────────────
      u8g2.drawVLine(44, 0, 32);

      // ── Diagramme temporel (zone droite 46..127, y=4..27) ───────────────
      const int X0  = 46;
      const int XW  = 82;    // 127 - 46 + 1
      const int Y_H = 4;
      const int Y_L = 27;

      for (int i = 0; i < XW; i++) {
        // Remappe les 128 échantillons sur les 82 pixels disponibles
        int idx  = (probeHead + i * 128 / XW)       % 128;
        int nIdx = (probeHead + (i + 1) * 128 / XW) % 128;
        int y    = probeSamples[idx] ? Y_H : Y_L;
        u8g2.drawPixel(X0 + i, y);
        if (i < XW - 1 && probeSamples[idx] != probeSamples[nIdx]) {
          u8g2.drawVLine(X0 + i + 1, Y_H, Y_L - Y_H + 1);
        }
      }

      displaySend();

      // ── Mise à jour données web ──────────────────────────────────────────
      strncpy(webProbeState, state, sizeof(webProbeState) - 1);
      webProbeState[sizeof(webProbeState) - 1] = '\0';
      webPulseCount = pulseCount;
      strncpy(webTitle, "Logic Probe", sizeof(webTitle) - 1);
      snprintf(webValue, sizeof(webValue), "%s  %lu p", state, pulseCount);
      strcpy(webGraphType, "lp");
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(3);
  }

  webGraphType[0] = '\0';
}

// 2. LOGIC PULSER - Adjustable frequency pulse generator
void mode_logicPulser() {
  uint32_t freq = 1000;  // Start at 1kHz
  unsigned long lastUpdate = 0;

  analogWriteFreq(freq);
  analogWrite(PROBE_OUTPUT, 128);  // 50% duty cycle

  while (isMenuMode == 0) {
    if (millis() - lastUpdate >= 100) {
      lastUpdate = millis();

      // Appui long B1 ou B2 = sortie forcée
      if (button1LongPressed || button2LongPressed) {
        button1LongPressed = 0; button2LongPressed = 0;
        isMenuMode = 1; break;
      }

      // Appui court B1 = diminuer fréquence
      if (button1Pressed) {
        button1Pressed = 0;
        if (freq > 100) {
          if (freq >= 1000) freq -= 100;
          else freq -= 10;
        }
        analogWriteFreq(freq);
      }

      // Appui court B2 = augmenter fréquence
      if (button2Pressed) {
        button2Pressed = 0;
        if (freq < 100000) {
          if (freq >= 1000) freq += 100;
          else freq += 10;
        }
        analogWriteFreq(freq);
      }

      char buf[16];
      snprintf(buf, sizeof(buf), "%lu Hz", freq);
      showValue("Gen. Pulses", buf);
    }

    // Check exit button (long press OK)
    if (checkExit()) { isMenuMode = 1; break; }

    // Timeout auto-exit
    if (millis() - menuIdleTimer > MODE_TIMEOUT_SEC * 1000UL) {
      isMenuMode = 1;
      break;
    }

    yield();  // Feed watchdog
    delay(10);
  }

  analogWrite(PROBE_OUTPUT, 0);
  digitalWrite(PROBE_OUTPUT, LOW);
}

// 3. VOLTMETER - Integer-only arithmetic to avoid float snprintf crash on ESP8266
// maxMV: full-scale voltage in millivolts (14190 = 15V range avec R5=330k/R6=100k)
void mode_voltmeter(uint32_t maxMV) {
  unsigned long lastRefresh = 0;

  while (isMenuMode == 0) {
    if (millis() - lastRefresh >= DISPLAY_REFRESH_MS) {
      lastRefresh = millis();

      // Average 8 samples for stability
      uint32_t sum = 0;
      for (int i = 0; i < 8; i++) { sum += (uint32_t)analogRead(ADC_PIN); delay(1); }

      // voltage_mv = sum * maxMV / (8 * 1023)  — integer only, no float
      uint32_t voltage_mv = sum * maxMV / (8UL * 1023UL);

      // Format: "X.XXX V"  (3 decimal places)
      uint32_t v_whole = voltage_mv / 1000UL;
      uint32_t v_frac  = voltage_mv % 1000UL;
      char buf[14];
      snprintf(buf, sizeof(buf), "%lu.%03lu V", v_whole, v_frac);

      // Title: "Voltmetre (0-14V)" — calculé dynamiquement depuis maxMV
      char title[22];
      snprintf(title, sizeof(title), "Voltmetre (0-%luV)", maxMV / 1000UL);
      showValue(title, buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(10);
  }
}

// 4. DIODE TESTER - Forward voltage measurement with 470Ω current source
void mode_diode() {
  unsigned long lastRefresh = 0;

  // GPIO15 en sortie seulement pendant ce mode (haute-Z par défaut dans setup)
  pinMode(PROBE_POWER_470, OUTPUT);
  // Turn on constant current source via PROBE_POWER_470 (GPIO15)
  digitalWrite(PROBE_POWER_470, HIGH);
  delay(50);  // Let voltage stabilize

  while (isMenuMode == 0) {
    if (millis() - lastRefresh >= 200) {
      lastRefresh = millis();

      // Average 8 ADC samples for stability
      long sum = 0;
      for (int i = 0; i < 8; i++) {
        sum += analogRead(ADC_PIN);
        delay(1);
      }

      // Convert to millivolts, correction diviseur R5/R6 (×ADC_DIV_RATIO)
      uint16_t vf_mv = (uint16_t)((sum * ADC_FULLSCALE_MV) / (8UL * 1023UL));

      char buf[14];
      snprintf(buf, sizeof(buf), "%u mV", vf_mv);
      showValue("Test Diode", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(10);
  }

  // Retour haute-Z : ne pas laisser R3=470Ω chargé sur la pointe
  pinMode(PROBE_POWER_470, INPUT);
}

// 5. LED TESTER - Forward voltage measurement (similar to diode, ~20mA test current)
void mode_led() {
  unsigned long lastRefresh = 0;

  // GPIO15 en sortie seulement pendant ce mode (haute-Z par défaut dans setup)
  pinMode(PROBE_POWER_470, OUTPUT);
  // Turn on constant current source via PROBE_POWER_470 (GPIO15)
  digitalWrite(PROBE_POWER_470, HIGH);
  delay(50);  // Let voltage stabilize

  while (isMenuMode == 0) {
    if (millis() - lastRefresh >= 200) {
      lastRefresh = millis();

      // Average 8 ADC samples for stability
      long sum = 0;
      for (int i = 0; i < 8; i++) {
        sum += analogRead(ADC_PIN);
        delay(1);
      }

      // Convert to millivolts, correction diviseur R5/R6 (×ADC_DIV_RATIO)
      uint16_t vf_mv = (uint16_t)((sum * ADC_FULLSCALE_MV) / (8UL * 1023UL));

      char buf[14];
      snprintf(buf, sizeof(buf), "%u mV", vf_mv);
      showValue("Test LED", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(10);
  }

  // Retour haute-Z : ne pas laisser R3=470Ω chargé sur la pointe
  pinMode(PROBE_POWER_470, INPUT);
}

// 6. FREQUENCY COUNTER - 1-second gate
void mode_frequency() {
  // Mesure par comptage d'interruptions sur une fenêtre glissante.
  // Non bloquant : checkExit() est appelé à chaque itération → entrée/sortie <10 ms.
  // Fenêtre adaptative : longue pour les basses fréquences, courte pour les hautes.
  //   < 20 Hz  → fenêtre 2000 ms  (résolution 0,5 Hz)
  //   20-200 Hz → fenêtre 500 ms   (résolution 2 Hz)
  //   > 200 Hz  → fenêtre 250 ms   (résolution 4 Hz)
  // Précision haute fréquence limitée par la latence ISR (~1 MHz max sur ESP8266).

  pinMode(PROBE_INPUT, INPUT);

  noInterrupts();
  pulseCount = 0;
  interrupts();
  attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), pulseCounterISR, RISING);

  uint32_t measuredFreq = 0;
  uint32_t lastCount    = 0;
  uint32_t gateMs       = 500;
  unsigned long gateStart  = millis();
  unsigned long lastRefresh = 0;

  while (!isMenuMode) {
    unsigned long now = millis();

    // ── Calcul fréquence à chaque fin de fenêtre ────────────────────────────
    if (now - gateStart >= gateMs) {
      noInterrupts();
      uint32_t cnt = pulseCount;
      interrupts();
      uint32_t edges = cnt - lastCount;
      lastCount = cnt;
      gateStart = now;

      if (edges == 0) {
        measuredFreq = 0;
      } else {
        measuredFreq = (edges * 1000UL) / gateMs;
        // Adapter la fenêtre pour la prochaine mesure
        if      (measuredFreq < 20)  gateMs = 2000;
        else if (measuredFreq < 200) gateMs = 500;
        else                         gateMs = 250;
      }
    }

    // ── Affichage ────────────────────────────────────────────────────────────
    if (now - lastRefresh >= DISPLAY_REFRESH_MS) {
      lastRefresh = now;
      char buf[20];
      if (measuredFreq == 0) {
        snprintf(buf, sizeof(buf), "No signal");
      } else if (measuredFreq >= 1000000UL) {
        snprintf(buf, sizeof(buf), "%lu.%03lu MHz",
                 measuredFreq / 1000000UL, (measuredFreq % 1000000UL) / 1000UL);
      } else if (measuredFreq >= 1000) {
        snprintf(buf, sizeof(buf), "%lu.%02lu kHz",
                 measuredFreq / 1000UL, (measuredFreq % 1000UL) / 10UL);
      } else {
        snprintf(buf, sizeof(buf), "%lu Hz", measuredFreq);
      }
      showValue("Frequence", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    if (webServerEnabled) webServer.handleClient();
    yield();
  }

  detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
}

// 7. EVENT COUNTER - Btn1=exit  Btn2=reset
void mode_eventCount() {
  pulseCount = 0;
  attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), pulseCounterISR, RISING);
  unsigned long lastRefresh = 0;

  while (isMenuMode == 0) {
    if (millis() - lastRefresh >= DISPLAY_REFRESH_MS) {
      lastRefresh = millis();

      char buf[12];
      snprintf(buf, sizeof(buf), "%lu", pulseCount);
      showValue("Compteur  [B2=raz]", buf);
    }

    if (button2Pressed)    { button2Pressed = 0; pulseCount = 0; }   // RIGHT = reset compteur
    if (buttonOkPressed)   { buttonOkPressed = 0; isMenuMode = 1; break; }  // OK = quitter
    delay(10);
  }

  detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
}

// 7. SIGNAL GENERATOR — 500Hz square wave via hardware PWM
void mode_signalGen() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  analogWriteFreq(500);
  analogWrite(PROBE_OUTPUT, 128);  // 50% duty cycle

  showValue("Generateur", "500 Hz");

  while (isMenuMode == 0) {
    if (checkExit()) { isMenuMode = 1; break; }
    delay(50);
  }

  analogWrite(PROBE_OUTPUT, 0);
  digitalWrite(PROBE_OUTPUT, LOW);
}

// 11. BAR GRAPH - Auto-calibrating voltage display with bargraph
void mode_bargraph() {
  uint16_t maxValue = 0;           // All-time maximum
  unsigned long lastRefresh = 0;
  unsigned long maxLastUpdateTime = 0;

  // Peak detection: keep maximum seen in each 100ms window
  uint16_t peakIn100ms = 0;        // Maximum in current 100ms window

  while (isMenuMode == 0) {
    // Read ADC continuously
    uint16_t adc = analogRead(ADC_PIN);

    // Track peak in current 100ms window
    if (adc > peakIn100ms) {
      peakIn100ms = adc;
    }

    // Update display every 100ms
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();
      uint16_t currentValue = peakIn100ms;  // Display peak from this window

      // Update all-time maximum
      if (currentValue > maxValue) {
        maxValue = currentValue;
        maxLastUpdateTime = millis();
      }

      // Reset window for next 100ms
      peakIn100ms = 0;

      // Note: Removed automatic reset after timeout to prevent "wandering"
      // in bargraph with stable signals. Use button2 to manually reset.

      // Prevent division by zero
      if (maxValue == 0) maxValue = 1;

      // Calculate percentage (0-100%)
      uint16_t percentage = (uint16_t)((currentValue * 100UL) / maxValue);
      if (percentage > 100) percentage = 100;

      // Draw display
      u8g2.clearBuffer();

      // Title
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "BarGraph [B2=Raz]");

      // Bar graph: 120 pixels wide, 8 pixels tall, centered
      int barWidth = (percentage * 120) / 100;
      u8g2.drawFrame(4, 14, 120, 8);    // Outline
      if (barWidth > 0) {
        u8g2.drawBox(4, 14, barWidth, 8);  // Filled portion
      }

      // Numeric display: current / max (in mV) — correction diviseur R5/R6 (×ADC_DIV_RATIO)
      uint16_t currentMV = (uint16_t)((currentValue * ADC_FULLSCALE_MV) / 1023UL);
      uint16_t maxMV     = (uint16_t)((maxValue     * ADC_FULLSCALE_MV) / 1023UL);

      u8g2.setFont(u8g2_font_5x8_tf);
      char numBuf[32];
      snprintf(numBuf, sizeof(numBuf), "%u mV / %u mV (%u%%)",
               currentMV, maxMV, percentage);
      u8g2.drawStr(0, 28, numBuf);

      displaySend();

      // Mise à jour données web bargraph
      webBarCurMV = currentMV;
      webBarMaxMV = maxMV;
      webBarPct   = (uint8_t)percentage;
      strncpy(webTitle, "BarGraph", sizeof(webTitle) - 1);
      strncpy(webValue, numBuf,     sizeof(webValue) - 1);
      strcpy(webGraphType, "bar");
    }

    // Button2 resets the maximum (like event counter)
    if (button2Pressed) {
      button2Pressed = 0;
      maxValue = 0;
      maxLastUpdateTime = millis();
      lastRefresh = 0;  // Force immediate update
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
    // No delay here! We need fast ADC sampling for AC signals
  }
}

// 12-22. STUB FUNCTIONS FOR UNIMPLEMENTED MODES

// 12. SERIAL GENERATOR — Envoie des trames UART de test sur GPIO1 (TX0 hardware)
// B1 = baud ↓   B2 = baud ↑   Appui long = quitter
// Connecter GPIO1 (TX0) à l'entrée RX du circuit à tester.
// Helper: Send one RS232 byte via bit-banging on GPIO14
void sendRS232Byte(uint8_t byte, uint32_t bitTimeUs) {
  // RS232: START bit (LOW), 8 DATA bits (LSB first), STOP bit (HIGH)

  // START bit (LOW for ~bitTime)
  digitalWrite(PROBE_OUTPUT, LOW);
  delayMicroseconds(bitTimeUs);

  // 8 data bits (LSB first)
  for (uint8_t i = 0; i < 8; i++) {
    uint8_t bit = (byte >> i) & 1;
    digitalWrite(PROBE_OUTPUT, bit ? HIGH : LOW);
    delayMicroseconds(bitTimeUs);
  }

  // STOP bit (HIGH for 2x bit time for stability)
  digitalWrite(PROBE_OUTPUT, HIGH);
  delayMicroseconds(bitTimeUs * 2);
}

void mode_serialGen() {
  static const uint32_t bauds[]    = {300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200};
  static const uint8_t  pat[]      = {0x55, 0xAA, 0xFF, 0x00, 0x0F, 0xF0};
  const uint8_t numBauds = 9;

  uint8_t  bidx        = 4;   // 9600 par défaut
  uint8_t  patIdx      = 0;
  uint32_t lastSend    = 0;
  uint32_t lastDisplay = 0;

  pinMode(PROBE_OUTPUT, OUTPUT);
  digitalWrite(PROBE_OUTPUT, HIGH);  // Idle state = HIGH

  while (isMenuMode == 0) {
    if (button1Pressed) {
      button1Pressed = 0;
      if (bidx > 0) {
        bidx--;
      }
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if (bidx < numBauds - 1) {
        bidx++;
      }
    }

    uint32_t now = millis();
    // Send one byte every 100 ms (gives time for full byte transmission)
    if (now - lastSend >= 100UL) {
      lastSend = now;
      // Calculate bit time in microseconds: 1 second / baud rate
      uint32_t bitTimeUs = 1000000UL / bauds[bidx];
      sendRS232Byte(pat[patIdx], bitTimeUs);
      patIdx = (uint8_t)((patIdx + 1) % 6);
    }

    if (now - lastDisplay >= 100UL) {
      lastDisplay = now;
      char buf[20];
      snprintf(buf, sizeof(buf), "%lu baud", bauds[bidx]);
      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "Serial Gen [B1 B2]");
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(0, 21, buf);
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 30, "GPIO14 (probe)");
      displaySend();
      updateWebData("Serial Gen", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  // Return to idle state
  digitalWrite(PROBE_OUTPUT, HIGH);
}

// 45. SETTINGS - WiFi and WebServer control
void mode_settings() {
  uint8_t selection = 0;  // 0 = WiFi, 1 = WebServer
  unsigned long lastDisplay = 0;

  while (isMenuMode == 0) {
    // Navigation avec boutons B1/B2
    if (button1Pressed) {
      button1Pressed = 0;
      selection = (selection == 0) ? 1 : 0;  // Toggle between WiFi and WebServer
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if (selection == 0) {
        wifiEnabled = !wifiEnabled;  // Toggle WiFi
        EEPROM.write(EEPROM_ADDR_MAGIC, EEPROM_MAGIC);
        EEPROM.write(EEPROM_ADDR_WIFI_ENABLED, wifiEnabled ? 1 : 0);
        EEPROM.commit();  // Save to flash
      } else {
        webServerEnabled = !webServerEnabled;  // Toggle WebServer
        EEPROM.write(EEPROM_ADDR_MAGIC, EEPROM_MAGIC);
        EEPROM.write(EEPROM_ADDR_WEBSERVER_ENABLED, webServerEnabled ? 1 : 0);
        EEPROM.commit();  // Save to flash
      }
    }

    // Affichage (100ms)
    if (millis() - lastDisplay >= 100) {
      lastDisplay = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "SETTINGS");
      u8g2.drawHLine(0, 10, 128);

      // WiFi line
      char wifiBuf[24];
      snprintf(wifiBuf, sizeof(wifiBuf), "%s WiFi: %s",
               (selection == 0) ? ">" : " ",
               wifiEnabled ? "ON" : "OFF");
      u8g2.drawStr(0, 20, wifiBuf);

      // WebServer line
      char webBuf[24];
      snprintf(webBuf, sizeof(webBuf), "%s Web:  %s",
               (selection == 1) ? ">" : " ",
               webServerEnabled ? "ON" : "OFF");
      u8g2.drawStr(0, 30, webBuf);

      displaySend();

      // Update web data
      char statusBuf[32];
      snprintf(statusBuf, sizeof(statusBuf), "WiFi:%s Web:%s",
               wifiEnabled ? "ON" : "OFF",
               webServerEnabled ? "ON" : "OFF");
      updateWebData("Settings", statusBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// ── Nom de note MIDI (0=C, 1=C#, …, 11=B) ────────────────────────────────────
static const char* midiNoteName(uint8_t note) {
  static const char* names[12] = {
    "C","C#","D","D#","E","F","F#","G","G#","A","A#","B"
  };
  return names[note % 12];
}

// ── Nom abrégé des CC courants ────────────────────────────────────────────────
static const char* midiCcName(uint8_t cc) {
  switch (cc) {
    case 0:   return "BankSel";
    case 1:   return "Modwheel";
    case 7:   return "Volume";
    case 10:  return "Pan";
    case 11:  return "Express.";
    case 64:  return "Sustain";
    case 121: return "ResetAll";
    case 123: return "AllNOff";
    default:  return "";
  }
}

// 13. MIDI DECODER - Décode les messages MIDI reçus à 31250 baud (fixe)
//
// BROCHAGE MATÉRIEL :
//   GPIO12 (PROBE_INPUT) ← Signal TTL 31250 baud (direct, sans opto-coupler)
//   R9 = 1kΩ série (entre source MIDI et probe tip) — limite courants/boucles de masse
//   D1, D2 = Schottky clamps (protection surtension)
//   Signal HIGH au repos (idle), LOW pour START bit
//
// PROTOCOLE MIDI (8N1, 31250 baud) :
//   • 1 START bit (LOW)
//   • 8 data bits (LSB first)
//   • 1 STOP bit (HIGH)
//   • Pas de bit de parité
//   • Durée du bit ≈ 31.92 µs à 31250 baud
//
// BIT-BANGING sur GPIO12 (lecture directe) :
//   • Détecte transitions LOW (START bit)
//   • Mesure timings pour capturer les 8 bits de données
//   • Moins fiable que l'UART matériel (sensible aux interruptions WiFi)
//   • À UTILISER UNIQUEMENT avec signal TTL direct, PAS d'opto-coupler
//   • LIMITATION: Perte d'isolation optique → risque de boucles de masse avec sources isolées

// Helper: Lire un octet MIDI via bit-banging sur GPIO12 (31250 baud, 8N1)
// Timeout: 100 ms (si pas d'octet, retourne -1)
// Note: moins fiable que UART matériel, mais fonctionne pour décodage passif
int readMidiByte() {
  const uint32_t BIT_TIME_US = 32;  // 31250 baud ≈ 31.92 µs/bit, arrondi à 32 µs
  const uint32_t TIMEOUT_MS = 100;

  unsigned long deadline = millis() + TIMEOUT_MS;

  // Attendre START bit (transition HIGH → LOW)
  while (digitalRead(PROBE_INPUT) == HIGH) {
    if (millis() > deadline) return -1;
    delayMicroseconds(10);
  }

  unsigned long startTime = micros();

  // Lire 8 bits de données (LSB first)
  uint8_t byte = 0;
  for (int i = 0; i < 8; i++) {
    // Attendre le milieu du bit
    while (micros() - startTime < (BIT_TIME_US * (i + 1) + BIT_TIME_US / 2)) {
      if (millis() > deadline) return -1;
      delayMicroseconds(5);
    }

    // Lire le bit
    uint8_t bit = digitalRead(PROBE_INPUT) ? 1 : 0;
    byte |= (bit << i);  // LSB first
  }

  // Attendre STOP bit (doit être HIGH, durée ≥ BIT_TIME_US)
  // Pas de vérification stricte pour robustesse
  delayMicroseconds(BIT_TIME_US);

  return (int)byte;
}

void mode_midiGen() {
  // Passer l'UART matériel en 31250 baud (mode MIDI)
  // Le débogage série est suspendu pendant ce mode.

  // État machine MIDI
  uint8_t statusByte = 0;
  uint8_t dataBuf[2] = {0, 0};
  uint8_t dataIdx    = 0;
  uint8_t dataNeeded = 0;

  // Lignes d'affichage
  char line1[22] = "MIDI Decoder";
  char line2[16] = "31250 baud";
  char line3[22] = "Waiting...";

  bool     hasMsg      = false;
  uint32_t lastMsgTime = 0;
  uint32_t lastDisplay = 0;

  // Affichage initial
  // Configurer GPIO12 en INPUT (lecture bit-banging)
  pinMode(PROBE_INPUT, INPUT);

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0, 8,  "MIDI Decoder");
  u8g2.setFont(u8g2_font_7x13B_tf);
  u8g2.drawStr(0, 21, "31250 baud");
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0, 30, "GPIO12 (Probe)");
  displaySend();
  updateWebData("MIDI", "31250 baud [IDLE]");

  while (isMenuMode == 0) {
    // ── Lecture d'un octet MIDI via bit-banging sur GPIO12 ─────────────────
    int raw = readMidiByte();  // Timeout 100 ms, retourne -1 si aucun octet

    if (raw >= 0) {
      uint8_t b = (uint8_t)raw;
      uint32_t rxTime = millis();

      if (b & 0x80) {
        // ── Octet de statut ─────────────────────────────────────────────
        statusByte = b;
        dataIdx    = 0;
        uint8_t type = b & 0xF0;
        uint8_t ch   = (b & 0x0F) + 1;

        if (b >= 0xF0) {
          // Messages système
          dataNeeded = 0;
          switch (b) {
            case 0xF8:  // Timing Clock (très fréquent — pas d'affichage)
              break;
            case 0xFA:
              snprintf(line1, sizeof(line1), "MIDI System");
              snprintf(line2, sizeof(line2), "Start >");
              line3[0] = '\0';
              hasMsg = true; lastMsgTime = rxTime; break;
            case 0xFB:
              snprintf(line1, sizeof(line1), "MIDI System");
              snprintf(line2, sizeof(line2), "Cont. |>");
              line3[0] = '\0';
              hasMsg = true; lastMsgTime = rxTime; break;
            case 0xFC:
              snprintf(line1, sizeof(line1), "MIDI System");
              snprintf(line2, sizeof(line2), "Stop []");
              line3[0] = '\0';
              hasMsg = true; lastMsgTime = rxTime; break;
            case 0xF0:
              snprintf(line1, sizeof(line1), "SysEx");
              snprintf(line2, sizeof(line2), "...");
              line3[0] = '\0';
              hasMsg = true; lastMsgTime = rxTime; break;
            case 0xFF:
              snprintf(line1, sizeof(line1), "Sys Reset");
              snprintf(line2, sizeof(line2), "Reset!");
              line3[0] = '\0';
              hasMsg = true; lastMsgTime = rxTime; break;
            case 0xF2: dataNeeded = 2; break;
            case 0xF1: case 0xF3: dataNeeded = 1; break;
            default: break;
          }
        } else {
          // Messages de canal
          switch (type) {
            case 0x80: case 0x90: case 0xA0: case 0xB0: case 0xE0:
              dataNeeded = 2; break;
            case 0xC0: case 0xD0:
              dataNeeded = 1; break;
            default:
              dataNeeded = 0; break;
          }
        }

      } else {
        // ── Octet de données ────────────────────────────────────────────
        if (dataIdx < 2) dataBuf[dataIdx++] = b;

        if (statusByte && dataIdx >= dataNeeded && dataNeeded > 0) {
          uint8_t type = statusByte & 0xF0;
          uint8_t ch   = (statusByte & 0x0F) + 1;

          if (statusByte < 0xF0) {
            switch (type) {
              case 0x90: {  // Note On (vel=0 → Note Off)
                uint8_t note = dataBuf[0];
                uint8_t vel  = dataBuf[1];
                int oct = (int)(note / 12) - 1;
                if (vel > 0) {
                  snprintf(line1, sizeof(line1), "NoteOn  Ch:%u", ch);
                  snprintf(line2, sizeof(line2), "%s%d", midiNoteName(note), oct);
                  snprintf(line3, sizeof(line3), "vel:%u", vel);
                } else {
                  snprintf(line1, sizeof(line1), "NoteOff Ch:%u", ch);
                  snprintf(line2, sizeof(line2), "%s%d", midiNoteName(note), oct);
                  line3[0] = '\0';
                }
                break;
              }
              case 0x80: {  // Note Off
                uint8_t note = dataBuf[0];
                int oct = (int)(note / 12) - 1;
                snprintf(line1, sizeof(line1), "NoteOff Ch:%u", ch);
                snprintf(line2, sizeof(line2), "%s%d", midiNoteName(note), oct);
                line3[0] = '\0';
                break;
              }
              case 0xB0: {  // Control Change
                uint8_t cc  = dataBuf[0];
                uint8_t val = dataBuf[1];
                const char* ccn = midiCcName(cc);
                snprintf(line1, sizeof(line1), "CC      Ch:%u", ch);
                if (ccn[0]) snprintf(line2, sizeof(line2), "%s", ccn);
                else        snprintf(line2, sizeof(line2), "CC#%u", cc);
                snprintf(line3, sizeof(line3), "val:%u", val);
                break;
              }
              case 0xC0:  // Program Change
                snprintf(line1, sizeof(line1), "ProgChg Ch:%u", ch);
                snprintf(line2, sizeof(line2), "Prog:%u", dataBuf[0] + 1);
                line3[0] = '\0';
                break;
              case 0xD0:  // Channel Pressure
                snprintf(line1, sizeof(line1), "ChanAT  Ch:%u", ch);
                snprintf(line2, sizeof(line2), "Press:%u", dataBuf[0]);
                line3[0] = '\0';
                break;
              case 0xE0: {  // Pitch Bend
                int16_t bend = (int16_t)(((uint16_t)dataBuf[1] << 7) | dataBuf[0]) - 8192;
                snprintf(line1, sizeof(line1), "PitchBnd Ch:%u", ch);
                snprintf(line2, sizeof(line2), "%d", bend);
                line3[0] = '\0';
                break;
              }
              case 0xA0: {  // Poly Aftertouch
                uint8_t note = dataBuf[0];
                int oct = (int)(note / 12) - 1;
                snprintf(line1, sizeof(line1), "PolyAT  Ch:%u", ch);
                snprintf(line2, sizeof(line2), "%s%d", midiNoteName(note), oct);
                snprintf(line3, sizeof(line3), "prs:%u", dataBuf[1]);
                break;
              }
            }
          }

          hasMsg      = true;
          lastMsgTime = rxTime;
          dataIdx     = 0;  // Prêt pour running status
        }
      }
    }  // end if (raw >= 0)

    // ── Affichage OLED + web (100 ms) ─────────────────────────────────────
    {
      uint32_t now = millis();
      if (now - lastDisplay >= 100UL) {
        lastDisplay = now;
        bool idle = !hasMsg || (now - lastMsgTime > 3000UL);

        u8g2.clearBuffer();
        u8g2.setFont(u8g2_font_5x8_tf);
        u8g2.drawStr(0, 8,  idle ? "MIDI Decoder" : line1);
        u8g2.setFont(u8g2_font_7x13B_tf);
        u8g2.drawStr(0, 21, idle ? "31250 baud"   : line2);
        u8g2.setFont(u8g2_font_5x8_tf);
        u8g2.drawStr(0, 30, idle ? "Waiting..."   : line3);
        displaySend();

        // Web
        char webMsg[32];
        if (idle) {
          snprintf(webMsg, sizeof(webMsg), "31250 baud [IDLE]");
        } else {
          snprintf(webMsg, sizeof(webMsg), "%s %s", line2, line3);
        }
        updateWebData("MIDI", webMsg);
      }
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  // ── Restaurer l'UART en mode débogage ─────────────────────────────────
}

// 14. SERVO OUTPUT — Signal PWM servo RC 50 Hz (1000–2000 µs)
// GPIO14 (PROBE_OUTPUT) → servomoteur (via alimentation externe 5 V)
// B1 = position ↓   B2 = position ↑   Appui long = quitter
void mode_servoOut() {
  const uint16_t PW_MIN  = 1000;
  const uint16_t PW_MAX  = 2000;
  const uint16_t PW_CTR  = 1500;
  const uint16_t PW_STEP = 10;
  const uint32_t PERIOD_US = 20000;  // 50 Hz = 20 ms

  uint16_t pw = PW_CTR;
  uint32_t lastDisplay = 0;
  uint32_t lastPulseTime = 0;

  pinMode(PROBE_OUTPUT, OUTPUT);
  digitalWrite(PROBE_OUTPUT, LOW);

  while (isMenuMode == 0) {
    if (button1Pressed) {
      button1Pressed = 0;
      if (pw > PW_MIN) pw -= PW_STEP;
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if (pw < PW_MAX) pw += PW_STEP;
    }

    // Generate servo pulse using digitalWrite + delayMicroseconds
    // Every 20ms, send a pulse with width pw microseconds
    uint32_t now = micros();
    if (now - lastPulseTime >= PERIOD_US) {
      lastPulseTime = now;

      // Send pulse: HIGH for pw microseconds, then LOW
      digitalWrite(PROBE_OUTPUT, HIGH);
      delayMicroseconds(pw);
      digitalWrite(PROBE_OUTPUT, LOW);
    }

    uint32_t nowMs = millis();
    if (nowMs - lastDisplay >= 100UL) {
      lastDisplay = nowMs;
      int16_t deg = (int16_t)((int32_t)((int16_t)pw - PW_CTR) * 90L / 500L);
      char degBuf[12], pwBuf[12];
      if (deg >= 0) snprintf(degBuf, sizeof(degBuf), "+%d deg", (int)deg);
      else          snprintf(degBuf, sizeof(degBuf), "%d deg",  (int)deg);
      snprintf(pwBuf, sizeof(pwBuf), "%u us", pw);

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "Servo Out [B1 B2]");
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(0, 21, degBuf);
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 30, pwBuf);
      displaySend();
      updateWebData("Servo Out", pwBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  digitalWrite(PROBE_OUTPUT, LOW);
}

// 15. SERVO INPUT — Mesure la largeur d'impulsion d'un signal servo RC
// GPIO12 (PROBE_INPUT) ← signal servo 3.3 V TTL (50 Hz, 1–2 ms)
void mode_servoIn() {
  const uint16_t PW_CTR = 1500;
  uint16_t lastPW = 0;
  uint32_t lastDisplay = 0;

  pinMode(PROBE_INPUT, INPUT);

  while (isMenuMode == 0) {
    uint32_t pw = pulseIn(PROBE_INPUT, HIGH, 30000UL);  // timeout 30 ms

    if (pw >= 500UL && pw <= 2500UL) lastPW = (uint16_t)pw;

    uint32_t now = millis();
    if (now - lastDisplay >= 100UL) {
      lastDisplay = now;
      char buf[24];
      if (lastPW == 0) {
        snprintf(buf, sizeof(buf), "No signal");
      } else {
        int16_t deg = (int16_t)((int32_t)((int16_t)lastPW - PW_CTR) * 90L / 500L);
        char degBuf[10];
        if (deg >= 0) snprintf(degBuf, sizeof(degBuf), "+%d", (int)deg);
        else          snprintf(degBuf, sizeof(degBuf), "%d",  (int)deg);
        snprintf(buf, sizeof(buf), "%sdeg / %u us", degBuf, lastPW);
      }
      showValue("Servo In", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 13. SQUARE WAVE GENERATOR — Onde carrée 50%, fréquence réglable 1 Hz–200 kHz
// GPIO14 (PROBE_OUTPUT)   B1 = freq ↓   B2 = freq ↑   Appui long = quitter
void mode_squareWave() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  uint32_t freq = 1000;   // Hz, défaut 1 kHz
  uint32_t lastDisplay = 0;

  analogWriteFreq(freq);
  analogWrite(PROBE_OUTPUT, 128);   // 50 % (range 0-255 on ESP8266)

  while (isMenuMode == 0) {
    if (button1Pressed) {
      button1Pressed = 0;
      if      (freq > 10000UL) freq -= 1000UL;
      else if (freq >  1000UL) freq -= 100UL;
      else if (freq >   100UL) freq -= 100UL;
      else if (freq >    10UL) freq -= 10UL;
      else if (freq >     1UL) freq -= 1UL;
      if (freq < 1UL) freq = 1UL;
      analogWriteFreq(freq);
      analogWrite(PROBE_OUTPUT, 128);  // 50% (range 0-255)
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if      (freq <   100UL) freq +=   10UL;
      else if (freq <  1000UL) freq +=  100UL;
      else if (freq < 10000UL) freq +=  100UL;
      else                     freq += 1000UL;
      if (freq > 200000UL) freq = 200000UL;
      analogWriteFreq(freq);
      analogWrite(PROBE_OUTPUT, 128);  // 50% (range 0-255)
    }

    uint32_t now = millis();
    if (now - lastDisplay >= 100UL) {
      lastDisplay = now;
      char buf[16];
      if (freq >= 1000UL) {
        uint32_t kw = freq / 1000UL, kf = (freq % 1000UL) / 10UL;
        snprintf(buf, sizeof(buf), "%lu.%02lu kHz", kw, kf);
      } else {
        snprintf(buf, sizeof(buf), "%lu Hz", freq);
      }
      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "Square Wave 50%");
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(0, 21, buf);
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 30, "B1/B2=freq LP=quit");
      displaySend();
      updateWebData("Square Wave", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(20);
  }

  analogWrite(PROBE_OUTPUT, 0);
  analogWriteFreq(1000);
}

// 14. NOISE GENERATOR — PRBS 16 bits (LFSR) sur GPIO14, vitesse réglable
// B1 = vitesse ↓   B2 = vitesse ↑   Appui long = quitter
void mode_noise() {
  // 10 Hz / 100 Hz / 1 kHz (Ticker.attach prend des secondes)
  static const float    rates[]     = { 0.1f, 0.01f, 0.001f };
  static const char*    rateNames[] = { "10 Hz", "100 Hz", "1 kHz" };
  const uint8_t numRates = 3;

  uint8_t  ridx = 1;    // 100 Hz par défaut
  uint32_t lastDisplay = 0;

  s_noiseLFSR = 0xACE1;
  pinMode(PROBE_OUTPUT, OUTPUT);
  digitalWrite(PROBE_OUTPUT, LOW);

  Ticker noiseTicker;
  noiseTicker.attach(rates[ridx], noiseTickISR);

  while (isMenuMode == 0) {
    if (button1Pressed) {
      button1Pressed = 0;
      if (ridx > 0) {
        noiseTicker.detach(); ridx--;
        noiseTicker.attach(rates[ridx], noiseTickISR);
      }
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if (ridx < numRates - 1) {
        noiseTicker.detach(); ridx++;
        noiseTicker.attach(rates[ridx], noiseTickISR);
      }
    }

    uint32_t now = millis();
    if (now - lastDisplay >= 200UL) {
      lastDisplay = now;
      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "Bruit PRBS (LFSR)");
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(0, 21, rateNames[ridx]);
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 30, "B1/B2=vitesse");
      displaySend();
      updateWebData("PRBS Noise", rateNames[ridx]);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(20);
  }

  noiseTicker.detach();
  digitalWrite(PROBE_OUTPUT, LOW);
}

// 15. PWM GENERATOR — Rapport cyclique réglable à 1 kHz fixe
// GPIO14 (PROBE_OUTPUT) → signal PWM
// B1 = duty ↓   B2 = duty ↑   Appui long = quitter
void mode_pwm() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  const uint32_t PWM_FREQ = 1000;
  uint8_t  duty = 50;           // % (1–99)
  uint32_t lastDisplay = 0;

  analogWriteFreq(PWM_FREQ);
  analogWrite(PROBE_OUTPUT, (uint32_t)duty * 255UL / 100UL);  // ESP8266: range 0-255

  while (isMenuMode == 0) {
    if (button1Pressed) {
      button1Pressed = 0;
      if (duty > 1) { duty--; analogWrite(PROBE_OUTPUT, (uint32_t)duty * 255UL / 100UL); }
    }
    if (button2Pressed) {
      button2Pressed = 0;
      if (duty < 99) { duty++; analogWrite(PROBE_OUTPUT, (uint32_t)duty * 255UL / 100UL); }
    }

    uint32_t now = millis();
    if (now - lastDisplay >= 100UL) {
      lastDisplay = now;
      char buf[8];
      snprintf(buf, sizeof(buf), "%u%%", duty);

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "PWM 1kHz [B1 B2]");
      u8g2.setFont(u8g2_font_7x13B_tf);
      u8g2.drawStr(0, 21, buf);
      // Mini barre proportionnelle au rapport cyclique
      uint8_t barW = (uint8_t)((uint16_t)duty * 120UL / 100UL);
      u8g2.drawBox(0, 25, barW, 7);
      displaySend();
      updateWebData("PWM 1kHz", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(10);
  }

  analogWrite(PROBE_OUTPUT, 0);
  analogWriteFreq(1000);
}

// ============================================================================
// OSCILLOSCOPE 5V - Auto-sync, auto-timebase
// Hardware: diviseur de tension requis sur A0 pour signaux > 3.3V
//   Ex. 5V → A0 : R1=100kΩ (haut) + R2=200kΩ (bas) → gain 0.667 → 5V→3.33V
//   La constante OSC_V_RANGE doit correspondre à la pleine échelle réelle.
// ============================================================================

// ── Oscilloscope : mode "single-frame" ──────────────────────────────────────
// Cette fonction exécute UN SEUL cadre puis retourne à loop().
// loop() appelle handleClient() en tête d'itération → le serveur web est servi
// entre chaque cadre sans aucun handleClient() à l'intérieur du cadre.
// Exception : timebases lentes (sampleUs > 5 ms) qui nécessitent des yields
// pour le WDT et pour éviter de bloquer plusieurs secondes.
void mode_oscilloscope() {
  const int    W = 128;
  const int    H = 24;
  const uint16_t V_FULLSCALE_MV = (uint16_t)ADC_FULLSCALE_MV;

  static uint16_t buf[W];
  static uint32_t sampleUs = 300;

  // ── COMPTEUR DE FRÉQUENCE PAR INTERRUPTION ───────────────────────────────
  // Utilise le même ISR que mode_frequency() : mesure exacte indépendante
  // du timing ADC. Mis à jour toutes les oscGateDur ms (adaptatif 200–2000 ms).
  static bool     oscIntrOn  = false;
  static uint32_t oscGateMs  = 0;
  static uint32_t oscLastCnt = 0;
  static uint32_t oscFreqHz  = 0;
  static uint32_t oscGateDur = 200;   // ms, adaptatif comme mode_frequency()

  if (!oscIntrOn) {
    noInterrupts(); pulseCount = 0; interrupts();
    oscLastCnt = 0;
    oscGateMs  = millis();
    oscFreqHz  = 0;
    oscGateDur = 200;
    attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), pulseCounterISR, RISING);
    oscIntrOn  = true;
  }

  // ── PRÉ-SCAN ~5 ms ─────────────────────────────────────────────────────────
  // system_adc_read() ≈ 5 µs → ~1000 échantillons en 5 ms.
  // Couvre au moins 1 cycle complet jusqu'à ~200 Hz → min/max fiable.
  uint16_t preMin = 1023, preMax = 0;
  unsigned long preScanEnd = millis() + 5UL;
  while (millis() < preScanEnd) {
    uint16_t v = system_adc_read();
    if (v < preMin) preMin = v;
    if (v > preMax) preMax = v;
  }
  bool hasAC = (preMax - preMin) > 40;

  // ── AUTO-SYNC front montant ──────────────────────────────────────────────────
  // Timeout : 2 périodes estimées, min 5 ms, max 80 ms.
  // Pas de yield() pour sampleUs < 1000 µs (signaux rapides) :
  //   yield() ≈ 1 ms → jitter de phase de ±10 cycles à 10 kHz → signal défile.
  // yield() conservé pour les signaux lents (sans impact sur la phase).
  if (hasAC) {
    uint16_t trig = (preMin + preMax) / 2;
    uint32_t syncMs = (sampleUs * 102UL) / 1000UL;  // ~2 périodes en ms
    if (syncMs < 5)  syncMs = 5;
    if (syncMs > 80) syncMs = 80;
    unsigned long deadline = millis() + syncMs;
    bool armed = false;
    bool fastSync = (sampleUs < 1000UL);
    while (millis() < deadline) {
      uint16_t v = system_adc_read();
      if (!armed && v < trig)  { armed = true; }
      if ( armed && v >= trig) { break; }
      if (!fastSync) yield();
    }
  }

  // ── PLAFOND TIMEBASE WEB ────────────────────────────────────────────────────
  // Quand le serveur web est actif, limiter sampleUs à 3000 µs :
  //   frame max = 128 × 3 ms = 384 ms < poll JS 500 ms → pas de blocage.
  // Sans WiFi : plage complète jusqu'à 30 000 µs (auto-timebase).
  if (webServerEnabled && sampleUs > 3000UL) sampleUs = 3000UL;

  // ── CAPTURE ─────────────────────────────────────────────────────────────────
  // Timing réel mesuré par micros() : system_adc_read() prend ~80 µs (et non 5 µs).
  // Le busy-wait garantit un espacement ≥ sampleUs entre échantillons.
  // actualSampleUs = durée totale / W → utilisé partout pour les conversions
  // fréquence/timebase (évite toute erreur systématique de ×16 ou ×2.5).
  uint32_t capStart = micros();
  for (int i = 0; i < W; i++) {
    buf[i] = system_adc_read();
    while (micros() - capStart < (uint32_t)(i + 1) * sampleUs);  // busy-wait précis
    if (sampleUs > 5000UL && (i & 15) == 15) {
      if (webServerEnabled) webServer.handleClient();
      yield();
    }
  }
  uint32_t capTotal      = micros() - capStart;
  uint32_t actualSampleUs = (capTotal >= (uint32_t)W) ? (capTotal / W) : sampleUs;

    // ── MIN / MAX ────────────────────────────────────────────────────────────
    uint16_t vMin = 1023, vMax = 0;
    for (int i = 0; i < W; i++) {
      if (buf[i] < vMin) vMin = buf[i];
      if (buf[i] > vMax) vMax = buf[i];
    }
    uint16_t range = vMax - vMin;

    // ── AUTO-TIMEBASE ────────────────────────────────────────────────────────
    // actualSampleUs = pas réel mesuré pendant la capture (≥ sampleUs nominal).
    // Toutes les conversions fréquence/timebase utilisent actualSampleUs.
    uint32_t maxUs = webServerEnabled ? 3000UL : 30000UL;

    if (!hasAC || range <= 40) {
      // Signal DC ou plat → ramener sampleUs vers 30 µs (prêt pour signaux rapides)
      if (sampleUs > 30) sampleUs = (sampleUs * 3 + 30) / 4;
    } else {
      // Signal AC : compter les fronts montants sur le buffer capturé
      uint16_t mid = vMin + range / 2;
      int firstX = -1, lastX = -1, crossings = 0;
      bool wasLow = (buf[0] < mid);
      for (int i = 1; i < W; i++) {
        bool isLow = (buf[i] < mid);
        if (wasLow && !isLow) {
          if (firstX < 0) firstX = i;
          lastX = i;
          crossings++;
        }
        wasLow = isLow;
      }

      if (crossings == 0) {
        // Aucun croisement : signal trop lent → doubler la timebase
        // (converge en ~7 cadres depuis 300 µs jusqu'à 30 ms)
        sampleUs *= 2;
        if (sampleUs > maxUs) sampleUs = maxUs;
      } else if (crossings < 3) {
        // Peu de croisements : légèrement trop lent → +33 %
        sampleUs = sampleUs * 4 / 3;
        if (sampleUs > maxUs) sampleUs = maxUs;
      } else {
        // Bonne détection : cibler ~2,5 cycles (51 samples/cycle)
        uint32_t periodSamples = (uint32_t)(lastX - firstX) / (uint32_t)(crossings - 1);
        if (periodSamples > 0) {
          uint32_t newUs = actualSampleUs * periodSamples / 51UL;
          if (newUs < 5UL) newUs = 5UL;    // minimum 5 µs (system_adc_read)
          sampleUs = (sampleUs + newUs) / 2;   // convergence douce ±50 %
          if (sampleUs > maxUs) sampleUs = maxUs;
        }
      }
    }

    // ── MISE À JOUR FRÉQUENCE PAR INTERRUPTION ───────────────────────────────
    // Même principe que mode_frequency() : gate adaptatif 200–2000 ms.
    // La fréquence est mise à jour toutes les oscGateDur ms, pas à chaque cadre.
    {
      uint32_t nowMs2  = millis();
      uint32_t elapsed2 = nowMs2 - oscGateMs;
      if (elapsed2 >= oscGateDur) {
        noInterrupts(); uint32_t cnt2 = pulseCount; interrupts();
        uint32_t edges2 = cnt2 - oscLastCnt;
        oscLastCnt = cnt2;
        oscGateMs  = nowMs2;
        oscFreqHz  = (elapsed2 > 0) ? (edges2 * 1000UL / elapsed2) : 0;
        if      (oscFreqHz == 0)   oscGateDur = 500;
        else if (oscFreqHz < 20)   oscGateDur = 2000;
        else if (oscFreqHz < 200)  oscGateDur = 500;
        else                        oscGateDur = 200;
      }
    }

    // ── DESSIN ───────────────────────────────────────────────────────────────
    u8g2.clearBuffer();

    // Ligne pointillée centrale
    for (int x = 0; x < W; x += 4) u8g2.drawPixel(x, H / 2);

    // Trace (lignes verticales entre points consécutifs)
    uint16_t dr = (range < 20) ? 20 : range;
    for (int x = 0; x < W; x++) {
      int y = (H - 1) - (int)((int32_t)(buf[x] - vMin) * (H - 1) / dr);
      if (y < 0) y = 0; if (y >= H) y = H - 1;
      if (x > 0) {
        int yp = (H - 1) - (int)((int32_t)(buf[x-1] - vMin) * (H - 1) / dr);
        if (yp < 0) yp = 0; if (yp >= H) yp = H - 1;
        int y0 = (y < yp) ? y : yp;
        int h2 = (y > yp) ? (y - yp + 1) : (yp - y + 1);
        u8g2.drawVLine(x, y0, h2);
      } else {
        u8g2.drawPixel(0, y);
      }
    }

    // Barre d'info : tension + fréquence (compteur ISR exact), sinon durée écran
    uint16_t vMinMV = (uint16_t)((uint32_t)vMin * V_FULLSCALE_MV / 1023UL);
    uint16_t vMaxMV = (uint16_t)((uint32_t)vMax * V_FULLSCALE_MV / 1023UL);
    uint32_t screenMs = (uint32_t)actualSampleUs * W / 1000UL;
    char info[24];
    if (oscFreqHz >= 10000UL) {
      uint32_t fk = oscFreqHz / 1000UL;
      uint32_t fr = (oscFreqHz % 1000UL) / 100UL;
      snprintf(info, sizeof(info), "%u-%umV %lu.%lukHz",
               (unsigned)vMinMV, (unsigned)vMaxMV, fk, fr);
    } else if (oscFreqHz > 0) {
      snprintf(info, sizeof(info), "%u-%umV %luHz",
               (unsigned)vMinMV, (unsigned)vMaxMV, oscFreqHz);
    } else {
      snprintf(info, sizeof(info), "%u-%umV %lums",
               (unsigned)vMinMV, (unsigned)vMaxMV, (unsigned long)screenMs);
    }
    u8g2.setFont(u8g2_font_4x6_tf);
    u8g2.drawStr(0, 31, info);

    // Mise à jour données web — texte seul (pas de canvas) :
    // le canvas nécessite 64 points JSON + rendu JS = trop lourd pour l'ESP8266
    // en parallèle de la capture ADC. L'OLED assure l'affichage visuel.
    strncpy(webTitle, "Oscilloscope", sizeof(webTitle) - 1);
    strncpy(webValue, info,           sizeof(webValue) - 1);
    webGraphType[0] = '\0';

  displaySend();
  yield();

  // checkExit() appelle aussi handleClient() — doublon OK, coût négligeable.
  if (checkExit()) {
    if (oscIntrOn) {
      detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
      oscIntrOn = false;
    }
    isMenuMode = 1;
    webGraphType[0] = '\0';
  }
  // Retour à loop() → handleClient() → cadre suivant si isMenuMode==0
}

// ============================================================================
// FFT ANALYZER - Cooley-Tukey FFT, 1024 points @ ~12.5 kHz → 0-6.25 kHz
// Hardware: A0 (ADC_PIN) — system_adc_read() ~80 µs/échantillon
// Résolution : ~12 Hz/bin (N=1024, FS≈12 500 Hz)
// Limite physique : Nyquist ≈ 6 250 Hz — l'ADC intégré ESP8266 ne permet pas plus.
// ============================================================================

// In-place Cooley-Tukey FFT (decimation-in-time, power-of-2 size)
static void fft_compute(float* real, float* imag, int n) {
  // Bit-reversal permutation
  int j = 0;
  for (int i = 1; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t;
      t = real[i]; real[i] = real[j]; real[j] = t;
      t = imag[i]; imag[i] = imag[j]; imag[j] = t;
    }
  }
  // Butterfly stages
  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * (float)M_PI / len;
    float wRe = cosf(ang), wIm = sinf(ang);
    for (int i = 0; i < n; i += len) {
      float re = 1.0f, im = 0.0f;
      for (int k = 0; k < len / 2; k++) {
        float uRe = real[i+k],          uIm = imag[i+k];
        float vRe = real[i+k+len/2]*re - imag[i+k+len/2]*im;
        float vIm = real[i+k+len/2]*im + imag[i+k+len/2]*re;
        real[i+k]         = uRe + vRe;  imag[i+k]         = uIm + vIm;
        real[i+k+len/2]   = uRe - vRe;  imag[i+k+len/2]   = uIm - vIm;
        float newRe = re*wRe - im*wIm;
        im = re*wIm + im*wRe;
        re = newRe;
      }
    }
    yield();  // Feed WDT between FFT stages
  }
}

void mode_fft() {
  const int N         = 1024;  // Taille FFT — 1024 pts (économie 10 Ko BSS vs 2048)
  const int DISP_BINS = 128;   // 128 colonnes d'affichage (1 px chacune)

  static float    fftRe[N];           // static → BSS (1024×4 = 4 Ko)
  static float    fftIm[N];           // static → BSS (1024×4 = 4 Ko)
  static uint16_t adcBuf[N];          // buffer ADC complet (1024×2 = 2 Ko) — appel unique
  static uint32_t bars[DISP_BINS];    // valeurs lissées (EMA)
  static uint32_t raw[DISP_BINS];     // magnitudes brutes de la trame courante

  memset(bars, 0, sizeof(bars));

  while (isMenuMode == 0) {

    // ── ACQUIRE 2048 SAMPLES en un seul appel — pas de discontinuité de phase ─
    // FS calibrée empiriquement (clk_div=8) : 248 600 Hz.
    // Résolution : 248 600 / 2048 ≈ 121 Hz/bin.
    static const float actualFS = 248600.0f;
    adc_sample_fast(adcBuf, N);

    float dcSum = 0.0f;
    for (int i = 0; i < N; i++) {
      fftRe[i] = (float)(adcBuf[i] & 0x3FFu);
      dcSum   += fftRe[i];
      fftIm[i] = 0.0f;
    }
    // Paramètres log dépendent de actualFS — calculés ici pour cohérence totale.
    // Propriété : x = (DISP_BINS-1)×logf(k)/logf(N/2) est indépendant de FS.
    // → les POSITIONS d'affichage sont stables ; seules les ÉTIQUETTES changent.
    // Affichage 0–15 kHz sur 128 pixels en log.
    // kMax = bin correspondant à 15 kHz (ou Nyquist si < 15 kHz).
    // logR = logf(kMax) → x = (DISP_BINS-1) × logf(k) / logR
    //   k=1 → x=0, k=kMax → x=127 : 128 px couvrent exactement 0–15 kHz.
    float fMax = (actualFS * 0.5f < 15000.0f) ? actualFS * 0.5f : 15000.0f;
    int   kMax = (int)(fMax * (float)N / actualFS + 0.5f);
    if (kMax < 2)   kMax = 2;
    if (kMax > N/2) kMax = N/2;
    float logR = logf((float)kMax);   // ≈ logf(77) ≈ 4,34 à 200 kHz

    // Remove true DC offset then apply Hamming window
    float dcMean = dcSum / N;
    for (int i = 0; i < N; i++) {
      fftRe[i] -= dcMean;
      fftRe[i] *= 0.54f - 0.46f * cosf(2.0f * (float)M_PI * i / (N - 1));
    }

    // ── FFT ──────────────────────────────────────────────────────────────────
    fft_compute(fftRe, fftIm, N);

    // ── MAGNITUDES → placement log exact, 1 barre fine par bin FFT ─────────────
    // Pour chaque bin FFT k (1..128) : calcul de sa position log exacte en pixels.
    // Si plusieurs bins tombent sur le même pixel (hautes fréq) → max.
    // Les pixels sans bin (basses fréq, espaces entre barres) restent à 0 → vides.
    // → Résultat : analyseur de spectre log classique, barres fines et précises.

    memset(raw, 0, sizeof(raw));

    // maxK : bin FFT réel avec magnitude maximale dans cette frame.
    // Utilisé pour le calcul de fréquence exact (k × FS/N), indépendant
    // du pixel d'affichage et du lissage EMA.
    uint32_t maxRaw = 0;
    int      maxK   = 1;

    for (int k = 1; k <= kMax; k++) {
      // Bord gauche de la barre (position log du bin k)
      int x0 = (int)((DISP_BINS - 1) * logf((float)k) / logR + 0.5f);
      if (x0 < 0) x0 = 0;
      if (x0 >= DISP_BINS) { if ((k & 15) == 15) yield(); continue; }

      // Bord droit : pixel juste avant le bin suivant (1 px de séparation),
      // ou dernier pixel pour le bin final. Comble les grands vides aux basses fréq.
      int x1;
      if (k < kMax) {
        x1 = (int)((DISP_BINS - 1) * logf((float)(k + 1)) / logR + 0.5f) - 1;
        if (x1 < x0) x1 = x0;
      } else {
        x1 = DISP_BINS - 1;
      }
      if (x1 >= DISP_BINS) x1 = DISP_BINS - 1;

      float re = fftRe[k], im = fftIm[k];
      uint32_t m = (uint32_t)sqrtf(re * re + im * im);
      for (int px = x0; px <= x1; px++)
        if (m > raw[px]) raw[px] = m;

      if (m > maxRaw) { maxRaw = m; maxK = k; }
      if ((k & 15) == 15) yield();
    }

    // Lissage EMA (affichage uniquement — la fréquence vient de maxK, pas de maxBin)
    for (int x = 0; x < DISP_BINS; x++) {
      bars[x] = (bars[x] * 3 + raw[x]) / 4;
    }

    // ── AFFICHAGE ─────────────────────────────────────────────────────────────
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    // En-tête : "FFT 0-16kHz" ou plage Nyquist réelle si < 16 kHz
    char hdr[20];
    uint32_t dispMaxHz = (uint32_t)(fMax + 0.5f);
    if (dispMaxHz >= 1000) snprintf(hdr, sizeof(hdr), "FFT 0-%lu.%lukHz", dispMaxHz/1000, (dispMaxHz%1000)/100);
    else                   snprintf(hdr, sizeof(hdr), "FFT 0-%luHz", dispMaxHz);
    u8g2.drawStr(0, 8, hdr);

    // Auto-échelle : les barres remplissent 1-19 px en hauteur
    uint32_t peak = 10;
    for (int b = 0; b < DISP_BINS; b++) if (bars[b] > peak) peak = bars[b];

    for (int b = 0; b < DISP_BINS; b++) {
      int h = (int)((uint32_t)bars[b] * 19 / peak);
      // h=0 → pixel vide (espace entre barres aux basses fréq) — intentionnel
      if (h > 0) u8g2.drawVLine(b, 28 - h, h);
    }

    // ── FRÉQUENCE FONDAMENTALE : interpolation parabolique sur le bin maxK ───
    // Résolution brute ≈ actualFS/N (~98 Hz/bin à 200 kHz).
    // L'interpolation parabolique affine à ±quelques Hz selon le SNR.
    // Formule : δ = 0.5 × (M[k-1] - M[k+1]) / (M[k-1] - 2×M[k] + M[k+1])
    // fréquence réelle = (maxK + δ) × actualFS / N
    float interp = 0.0f;
    if (maxK > 1 && maxK < N / 2) {
      float mL = sqrtf(fftRe[maxK-1]*fftRe[maxK-1] + fftIm[maxK-1]*fftIm[maxK-1]);
      float mC = sqrtf(fftRe[maxK  ]*fftRe[maxK  ] + fftIm[maxK  ]*fftIm[maxK  ]);
      float mR = sqrtf(fftRe[maxK+1]*fftRe[maxK+1] + fftIm[maxK+1]*fftIm[maxK+1]);
      float denom = mL - 2.0f * mC + mR;
      if (denom < -0.5f) interp = 0.5f * (mL - mR) / denom;
    }
    uint32_t fundHz = (uint32_t)(((float)maxK + interp) * actualFS / (float)N + 0.5f);

    char buf[24];
    if (fundHz >= 1000)
      snprintf(buf, sizeof(buf), "%lu.%02lu kHz", fundHz/1000, (fundHz%1000)/10);
    else
      snprintf(buf, sizeof(buf), "Fund: %lu Hz", fundHz);
    u8g2.setFont(u8g2_font_4x6_tf);
    u8g2.drawStr(0, 31, buf);

    displaySend();

    // ── Mise à jour données web FFT — texte seul ─────────────────────────────
    // Canvas FFT (32 barres) trop lourd en parallèle du calcul DFT sur ESP8266.
    // Le web affiche la fréquence fondamentale ; l'OLED gère le spectre visuel.
    strncpy(webTitle, "FFT Analyzer", sizeof(webTitle) - 1);
    strncpy(webValue, buf, sizeof(webValue) - 1);   // "Fund: N Hz" ou "N.N kHz"
    webGraphType[0] = '\0';

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
  webGraphType[0] = '\0';
}

// ============================================================================
// RS232 DECODER - Auto-baud detection + data reception
// Hardware: GPIO12 (PROBE_INPUT) = RX signal (inverted by MAX232 or similar)
// ============================================================================

// Helper: Detect RS232 baud rate by measuring first bit duration
uint32_t detectRS232Baud() {
  const uint32_t baudRates[] = {300, 600, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200};
  const int numRates = 10;

  // Attendre le START bit avec timeout de 10 secondes
  unsigned long deadline = millis() + 10000;
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0, 8, "RS232: Waiting...");
  u8g2.drawStr(0, 20, "Signal on GPIO12");
  displaySend();

  while (digitalRead(PROBE_INPUT) == HIGH) {
    if (millis() >= deadline) {
      return 0;  // Timeout - no signal
    }
    yield();
  }

  // START bit détecté, mesurer la durée du bit
  unsigned long startTime = micros();
  while (digitalRead(PROBE_INPUT) == LOW && micros() - startTime < 100000UL) {
    yield();
  }
  unsigned long bitDurationUs = micros() - startTime;

  // Éviter division par zéro
  if (bitDurationUs == 0) bitDurationUs = 1;

  uint32_t calculatedBaud = 1000000 / bitDurationUs;

  // Trouver la vitesse standard la plus proche
  uint32_t closestBaud = baudRates[0];
  uint32_t minDiff = (baudRates[0] > calculatedBaud) ?
                     (baudRates[0] - calculatedBaud) :
                     (calculatedBaud - baudRates[0]);

  for (int i = 1; i < numRates; i++) {
    uint32_t diff = (baudRates[i] > calculatedBaud) ?
                    (baudRates[i] - calculatedBaud) :
                    (calculatedBaud - baudRates[i]);
    if (diff < minDiff) {
      minDiff = diff;
      closestBaud = baudRates[i];
    }
  }

  return closestBaud;
}

// Helper: Read one RS232 byte with auto-baud
uint8_t readRS232Byte(uint32_t baudRate, unsigned long timeoutMs) {
  uint32_t bitDurationUs = 1000000 / baudRate;
  unsigned long deadline = millis() + timeoutMs;

  // Attendre le START bit (HIGH → LOW transition)
  while (digitalRead(PROBE_INPUT) == HIGH) {
    if (millis() >= deadline) return 0xFF;  // Timeout
    yield();
  }

  // START bit détecté, attendre le centre du premier bit de données
  delayMicroseconds(bitDurationUs + bitDurationUs / 2);

  // Lire 8 bits de données (LSB first)
  uint8_t byte = 0;
  for (int i = 0; i < 8; i++) {
    if (digitalRead(PROBE_INPUT) == HIGH) {
      byte |= (1 << i);
    }
    delayMicroseconds(bitDurationUs);
  }

  // STOP bit est HIGH (on le vérifie pas, juste on attend)
  // delayMicroseconds(bitDurationUs);

  return byte;
}

// 17. RS232 DECODER - Receive and display serial data with auto-baud
void mode_rs232decoder() {
  // Détection de vitesse
  uint32_t detectedBaud = detectRS232Baud();

  if (detectedBaud == 0) {
    showValue("RS232", "No signal!");
    while (isMenuMode == 0) {
      if (checkExit()) { isMenuMode = 1; break; }
      delay(100);
    }
    return;
  }

  // Buffer pour les données reçues (static = mémoire statique, pas stack)
  static char displayBuffer[256];
  memset(displayBuffer, 0, sizeof(displayBuffer));
  int bufferPos = 0;

  unsigned long lastRefresh = 0;
  unsigned long lastByteTime = 0;
  const unsigned long IDLE_TIMEOUT_MS = 2000;  // Considérer comme "idle" après 2s sans octet

  while (isMenuMode == 0) {
    // Essayer de lire un octet (timeout court pour ne pas bloquer l'affichage)
    uint8_t byte = readRS232Byte(detectedBaud, 10);

    if (byte != 0xFF) {
      // Octet reçu avec succès
      lastByteTime = millis();

      // Ajouter au buffer
      if (bufferPos < 255) {
        displayBuffer[bufferPos++] = byte;
        displayBuffer[bufferPos] = '\0';
      } else {
        // Buffer plein - supprimer 64 premiers caractères et décaler
        memmove(displayBuffer, displayBuffer + 64, 192);
        bufferPos = 192;
        displayBuffer[bufferPos++] = byte;
        displayBuffer[bufferPos] = '\0';
      }
    }

    // Afficher régulièrement
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);

      // Titre avec baud rate
      char header[32];
      if (millis() - lastByteTime < IDLE_TIMEOUT_MS) {
        snprintf(header, sizeof(header), "RS232 %lu baud RX", detectedBaud);
      } else {
        snprintf(header, sizeof(header), "RS232 %lu [IDLE]", detectedBaud);
      }
      u8g2.drawStr(0, 8, header);

      // Ligne de séparation
      u8g2.drawHLine(0, 10, 128);

      // Afficher les données (dernière ligne du buffer)
      // Calculer le starting point pour afficher les derniers caractères
      int startIdx = 0;
      if (bufferPos > 18) {
        startIdx = bufferPos - 18;  // Montrer ~18 derniers chars
      }

      u8g2.drawStr(0, 28, &displayBuffer[startIdx]);

      displaySend();
    }

    // Button2 = clear buffer
    if (button2Pressed) {
      button2Pressed = 0;
      memset(displayBuffer, 0, sizeof(displayBuffer));
      bufferPos = 0;
      lastRefresh = 0;  // Force update
    }

    if (checkExit()) { isMenuMode = 1; break; }

    yield();  // Feed watchdog
    delay(5);
  }
}

// 18. RS485 DECODER - Receive and display differential serial data with auto-baud
// RS485 uses same UART format as RS232 but with differential signaling (A/B pair)
// Requires MAX485/MAX487 level converter to convert differential A/B to TTL RX signal
void mode_rs485decoder() {
  // Détection de vitesse (identique à RS232)
  uint32_t detectedBaud = detectRS232Baud();  // Réutilise la même fonction

  if (detectedBaud == 0) {
    showValue("RS485", "No signal!");
    while (isMenuMode == 0) {
      if (checkExit()) { isMenuMode = 1; break; }
      delay(100);
    }
    return;
  }

  // Buffer pour les données reçues (static = mémoire statique, pas stack)
  static char displayBuffer[256];
  memset(displayBuffer, 0, sizeof(displayBuffer));
  int bufferPos = 0;

  unsigned long lastRefresh = 0;
  unsigned long lastByteTime = 0;
  const unsigned long IDLE_TIMEOUT_MS = 2000;  // Considérer comme "idle" après 2s sans octet

  while (isMenuMode == 0) {
    // Essayer de lire un octet (timeout court pour ne pas bloquer l'affichage)
    uint8_t byte = readRS232Byte(detectedBaud, 10);  // Réutilise la même fonction

    if (byte != 0xFF) {
      // Octet reçu avec succès
      lastByteTime = millis();

      // Ajouter au buffer
      if (bufferPos < 255) {
        displayBuffer[bufferPos++] = byte;
        displayBuffer[bufferPos] = '\0';
      } else {
        // Buffer plein - supprimer 64 premiers caractères et décaler
        memmove(displayBuffer, displayBuffer + 64, 192);
        bufferPos = 192;
        displayBuffer[bufferPos++] = byte;
        displayBuffer[bufferPos] = '\0';
      }
    }

    // Afficher régulièrement
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);

      // Titre avec baud rate (RS485 au lieu de RS232)
      char header[32];
      if (millis() - lastByteTime < IDLE_TIMEOUT_MS) {
        snprintf(header, sizeof(header), "RS485 %lu baud RX", detectedBaud);
      } else {
        snprintf(header, sizeof(header), "RS485 %lu [IDLE]", detectedBaud);
      }
      u8g2.drawStr(0, 8, header);

      // Ligne de séparation
      u8g2.drawHLine(0, 10, 128);

      // Afficher les données (dernière ligne du buffer)
      // Calculer le starting point pour afficher les derniers caractères
      int startIdx = 0;
      if (bufferPos > 18) {
        startIdx = bufferPos - 18;  // Montrer ~18 derniers chars
      }

      u8g2.drawStr(0, 28, &displayBuffer[startIdx]);

      displaySend();
    }

    // Button2 = clear buffer
    if (button2Pressed) {
      button2Pressed = 0;
      memset(displayBuffer, 0, sizeof(displayBuffer));
      bufferPos = 0;
      lastRefresh = 0;  // Force update
    }

    if (checkExit()) { isMenuMode = 1; break; }

    yield();  // Feed watchdog
    delay(5);
  }
}

// ============================================================================
// MODE 23 : 1-WIRE BUS DECODER
// GPIO12 = data bus (needs 4.7kΩ pull-up to 3V3, external)
// Scans for devices, reads DS18B20 temperature.
// B2 = re-scan / re-read.
// ============================================================================
void mode_1wire() {
  // GPIO12 starts as input (OW_FLOAT = GPEC)
  OW_FLOAT();

  static char line1[32], line2[32];
  uint8_t romCode[8];
  unsigned long lastScan = 0;

  auto doScan = [&]() {
    memset(romCode, 0, 8);

    // Reset
    if (!ow_reset()) {
      snprintf(line1, sizeof(line1), "1-WIRE");
      snprintf(line2, sizeof(line2), "No device");
      return;
    }
    // Read ROM (works only if exactly 1 device on bus)
    ow_write_byte(0x33);  // READ ROM command
    for (uint8_t i = 0; i < 8; i++) romCode[i] = ow_read_byte();

    // Family code 0x28 = DS18B20
    if (romCode[0] == 0x28) {
      // Start temperature conversion
      if (!ow_reset()) return;
      ow_write_byte(0xCC);  // SKIP ROM
      ow_write_byte(0x44);  // CONVERT T
      OW_FLOAT();
      delay(750);           // 12-bit conversion time

      // Read scratchpad
      if (!ow_reset()) return;
      ow_write_byte(0xCC);  // SKIP ROM
      ow_write_byte(0xBE);  // READ SCRATCHPAD
      uint8_t sp[9];
      for (uint8_t i = 0; i < 9; i++) sp[i] = ow_read_byte();

      int16_t rawTemp = (int16_t)((sp[1] << 8) | sp[0]);

      // Display: temp in °C × 16 → format as xxx.x
      int16_t whole = rawTemp / 16;
      int16_t frac  = (rawTemp < 0)
                        ? -((-rawTemp) & 0x0F) * 10 / 16
                        :  (rawTemp & 0x0F) * 10 / 16;
      if (rawTemp < 0 && frac > 0) { whole--; frac = 10 - frac; }
      snprintf(line1, sizeof(line1), "DS18B20");
      char sign = (rawTemp < 0 && whole == 0) ? '-' : ' ';
      snprintf(line2, sizeof(line2), "%c%d.%d C  28:%02X%02X",
               sign, whole, (frac < 0 ? -frac : frac),
               romCode[6], romCode[7]);
    } else {
      snprintf(line1, sizeof(line1), "1-WIRE fam:%02X", romCode[0]);
      snprintf(line2, sizeof(line2), "%02X%02X%02X%02X%02X%02X",
               romCode[1], romCode[2], romCode[3],
               romCode[4], romCode[5], romCode[6]);
    }
  };

  doScan();   // Initial read

  while (isMenuMode == 0) {
    // Periodic refresh (every 2s) or on B2 press
    if (button2Pressed || (millis() - lastScan >= 2000)) {
      button2Pressed = 0;
      lastScan = millis();
      doScan();
    }

    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(0, 8, line1);
    u8g2.drawHLine(0, 10, 128);
    u8g2.drawStr(0, 28, line2);
    displaySend();

    updateWebData(line1, line2);

    if (checkExit()) { isMenuMode = 1; break; }
    delay(50);
  }

  OW_FLOAT();   // Leave as input on exit
}

// ============================================================================
// MODE 24 : DMX512 RECEIVER
// Uses hardware UART (GPIO3 = RX0) at 250000 baud, 8N2.
// Displays first 16 channels in pages (B2 = next page).
// ============================================================================
void mode_dmx512() {

  static uint8_t  dmxBuf[513];   // slot 0 = start code, 1-512 = channels
  memset(dmxBuf, 0, sizeof(dmxBuf));

  uint8_t  slotIdx    = 0;
  uint8_t  inFrame    = 0;
  uint32_t lastBreak  = 0;
  uint8_t  page       = 0;        // 0 = ch1-16, 1 = ch17-32, …
  unsigned long lastRefresh = 0;

  while (isMenuMode == 0) {

    // --- DMX frame sync: detect BREAK (>88µs silence) via micros() gap ---
    if (Serial.available()) {
      uint32_t now = micros();
      if (inFrame && (now - lastBreak > 88)) {
        // Gap between bytes > 88µs → treat as a new frame BREAK
        slotIdx = 0;
        inFrame = 0;
      }
      lastBreak = now;

      uint8_t b = (uint8_t)Serial.read();
      if (!inFrame) {
        // First byte after break = start code (0x00 for DMX lighting)
        dmxBuf[0] = b;
        slotIdx   = 1;
        inFrame   = 1;
      } else {
        if (slotIdx <= 512) dmxBuf[slotIdx++] = b;
      }
    }

    // Button2 = next page
    if (button2Pressed) {
      button2Pressed = 0;
      page = (page + 1) % 32;   // 32 pages × 16 channels = 512
    }

    // Display refresh every 100ms
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      uint16_t base = page * 16 + 1;   // First channel on this page (1-based)

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_4x6_tf);

      char hdr[32];
      snprintf(hdr, sizeof(hdr), "DMX  ch%u-%u  [SC:%02X]",
               base, base + 15, dmxBuf[0]);
      u8g2.drawStr(0, 6, hdr);
      u8g2.drawHLine(0, 8, 128);

      // Two rows of 8 channels each (4 chars each = "nnn ")
      for (uint8_t row = 0; row < 2; row++) {
        char rowBuf[40] = "";
        for (uint8_t col = 0; col < 8; col++) {
          uint16_t ch = base + row * 8 + col;
          char tmp[6];
          if (ch <= 512) snprintf(tmp, sizeof(tmp), "%3u ", dmxBuf[ch]);
          else           snprintf(tmp, sizeof(tmp), "--- ");
          strncat(rowBuf, tmp, sizeof(rowBuf) - strlen(rowBuf) - 1);
        }
        u8g2.drawStr(0, 19 + row * 11, rowBuf);
      }

      displaySend();

      // Web summary: first 8 channels
      char webVal[64] = "";
      for (uint8_t i = 1; i <= 8 && i <= slotIdx; i++) {
        char tmp[8];
        snprintf(tmp, sizeof(tmp), "%u ", dmxBuf[i]);
        strncat(webVal, tmp, sizeof(webVal) - strlen(webVal) - 1);
      }
      updateWebData("DMX512", webVal);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

}

// ============================================================================
// MODE 25 : I²C PASSIVE SNIFFER
// GPIO12 = SDA (input),  GPIO13 = SCL (input — normally PROBE_OUTPUT)
// Polls GPI registers at ~1MHz to reconstruct byte stream + ACK/NAK.
// B2 = clear buffer.
// On exit: GPIO13 restored to OUTPUT LOW (as PROBE_OUTPUT expects).
// ============================================================================
void mode_i2cSniffer() {
  // Both pins as inputs (hi-Z)
  GPEC = (1 << 12) | (1 << 13);

  static char i2cBuf[256];
  memset(i2cBuf, 0, sizeof(i2cBuf));
  int  bufPos     = 0;
  unsigned long lastRefresh = 0;

  // Sniffer state machine
  uint8_t prevSCL = 1, prevSDA = 1;
  uint8_t bits    = 0, bitCnt = 0;
  uint8_t inByte  = 0, byteNum = 0;
  // byteNum: 0 = address byte, odd = even reg/data, even = data continuation

  auto appendChar = [&](char c) {
    if (bufPos < 254) {
      i2cBuf[bufPos++] = c;
      i2cBuf[bufPos]   = '\0';
    } else {
      // Scroll: drop first 64 chars
      memmove(i2cBuf, i2cBuf + 64, 192);
      bufPos = 192;
      i2cBuf[bufPos++] = c;
      i2cBuf[bufPos]   = '\0';
    }
  };

  auto appendHex = [&](uint8_t v) {
    const char hex[] = "0123456789ABCDEF";
    appendChar(hex[v >> 4]);
    appendChar(hex[v & 0xF]);
  };

  while (isMenuMode == 0) {
    // ---- Fast polling of GPIO registers ----
    uint8_t scl = (GPI >> 13) & 1;
    uint8_t sda = (GPI >> 12) & 1;

    // START condition: SDA falls while SCL high
    if (prevSCL && scl && prevSDA && !sda) {
      appendChar('S');
      bits = 0; bitCnt = 0; inByte = 1; byteNum = 0;
    }
    // STOP condition: SDA rises while SCL high
    else if (prevSCL && scl && !prevSDA && sda) {
      appendChar('P');
      appendChar(' ');
      inByte = 0;
    }
    // Rising SCL edge → sample SDA
    else if (!prevSCL && scl && inByte) {
      if (bitCnt < 8) {
        bits = (bits << 1) | sda;
        bitCnt++;
        if (bitCnt == 8) {
          appendHex(bits);
          if (byteNum == 0) {
            // Address byte: mark R/W
            appendChar((bits & 1) ? 'r' : 'w');
          }
        }
      } else {
        // 9th clock = ACK/NAK
        appendChar(sda ? '-' : '+');  // '+' = ACK, '-' = NAK
        bits = 0; bitCnt = 0; byteNum++;
      }
    }

    prevSCL = scl;
    prevSDA = sda;

    // Button2 = clear
    if (button2Pressed) {
      button2Pressed = 0;
      memset(i2cBuf, 0, sizeof(i2cBuf));
      bufPos = 0;
    }

    // Display refresh every 100ms
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "I2C SNIFF  SDA:12 SCL:13");
      u8g2.drawHLine(0, 10, 128);

      // Show last 21 chars on line 2
      int start = (bufPos > 21) ? bufPos - 21 : 0;
      u8g2.drawStr(0, 28, &i2cBuf[start]);
      displaySend();

      updateWebData("I2C", (bufPos > 0) ? &i2cBuf[(bufPos > 32 ? bufPos - 32 : 0)] : "--");
    }

    if (checkExit()) { isMenuMode = 1; break; }
    // No delay — tight poll for best temporal resolution
    yield();
  }

  // Restore GPIO13 as output LOW (PROBE_OUTPUT)
  GPES = (1 << 13);   // Enable output
  GPOC = (1 << 13);   // Set LOW
  // GPIO12 stays as input (matches PROBE_INPUT default)
  GPEC = (1 << 12);
}

// ============================================================================
// MODE 26 : NEC IR DECODER
// GPIO12 = TSOP38xxx output (active LOW when carrier detected).
// Decodes standard NEC: 9ms lead LOW, 4.5ms space, 32 bits LSB-first.
// Displays address (8 bit) + command (8 bit) in hex and decimal.
// B2 = clear last code.
// ============================================================================
void mode_necIR() {
  // GPIO12 as input (TSOP output is open-collector, pulled high)
  GPEC = (1 << 12);

  static char codeLine[32] = "Waiting...";
  static char addrLine[32] = "";
  unsigned long lastRefresh = 0;

  while (isMenuMode == 0) {

    // ---- Detect NEC lead burst: ~9ms LOW on GPIO12 ----
    // TSOP output is inverted: carrier → LOW, silence → HIGH
    // Wait for falling edge (TSOP goes LOW = IR burst starts)
    uint32_t leadLow = pulseIn(PROBE_INPUT, LOW, 15000);   // Wait up to 15ms

    if (leadLow >= 8000 && leadLow <= 10000) {
      // Possible NEC lead burst. Now measure 4.5ms HIGH space.
      uint32_t leadHigh = pulseIn(PROBE_INPUT, HIGH, 6000);

      if (leadHigh >= 3500 && leadHigh <= 5500) {
        // Decode 32 bits LSB-first
        uint32_t code = 0;
        uint8_t  ok   = 1;

        for (uint8_t i = 0; i < 32 && ok; i++) {
          uint32_t low  = pulseIn(PROBE_INPUT, LOW,  2000);
          uint32_t high = pulseIn(PROBE_INPUT, HIGH, 2500);

          if (low < 400 || low > 700) { ok = 0; break; }

          // '0' bit: ~560µs HIGH;  '1' bit: ~1690µs HIGH
          uint8_t bit = (high > 1000) ? 1 : 0;
          code |= ((uint32_t)bit << i);
        }

        if (ok) {
          uint8_t addr     =  code        & 0xFF;
          uint8_t addrInv  = (code >>  8) & 0xFF;
          uint8_t cmd      = (code >> 16) & 0xFF;
          uint8_t cmdInv   = (code >> 24) & 0xFF;

          // Verify integrity
          if ((addr ^ addrInv) == 0xFF && (cmd ^ cmdInv) == 0xFF) {
            snprintf(codeLine, sizeof(codeLine), "A:%02X C:%02X  OK", addr, cmd);
            snprintf(addrLine, sizeof(addrLine), "a=%u c=%u", addr, cmd);
          } else {
            // Extended NEC (16-bit address) — no integrity check on addr bytes
            snprintf(codeLine, sizeof(codeLine), "EXT %08lX", (unsigned long)code);
            snprintf(addrLine, sizeof(addrLine), "raw");
          }
        }
      } else if (leadHigh >= 2000 && leadHigh <= 2500) {
        // NEC repeat code (9ms + 2.25ms)
        snprintf(codeLine, sizeof(codeLine), "REPEAT");
      }
    }

    // Button2 = clear display
    if (button2Pressed) {
      button2Pressed = 0;
      snprintf(codeLine, sizeof(codeLine), "Waiting...");
      snprintf(addrLine, sizeof(addrLine), "");
    }

    // Display refresh every 100ms
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 8, "NEC IR (TSOP→GPIO12)");
      u8g2.drawHLine(0, 10, 128);
      u8g2.drawStr(0, 20, codeLine);
      u8g2.drawStr(0, 30, addrLine);
      displaySend();

      updateWebData("NEC-IR", codeLine);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  // GPIO12 stays as input on exit (PROBE_INPUT default)
  GPEC = (1 << 12);
}

// ============================================================================
// MODE 27 : AUTO PROTOCOL DETECTOR
// 4-phase analysis on GPIO12:
//   1. Edge count 200ms  → DC if 0
//   2. ISR freq gate 500ms
//   3. 20× pulseIn LOW+HIGH → min/max pulse widths
//   4. Priority-ordered protocol match
// B2 = re-analyse immediately.
// ============================================================================

// Match a measured bit-time (µs) to the nearest standard baud rate.
// Returns the baud rate, or 0 if no standard rate is within ±20%.
static uint32_t matchBaudRate(uint32_t bitUs) {
  static const uint32_t bauds[]    = {
    300, 600, 1200, 2400, 4800, 9600, 14400, 19200,
    28800, 31250, 38400, 57600, 115200, 125000, 250000, 500000, 1000000
  };
  static const uint32_t bitTimes[] = {
    3333, 1667, 833, 417, 208, 104, 69, 52,
    35, 32, 26, 17, 9, 8, 4, 2, 1
  };
  const uint8_t N = sizeof(bauds) / sizeof(bauds[0]);

  uint32_t bestBaud = 0;
  uint32_t bestDiff = 0xFFFFFFFFUL;
  for (uint8_t i = 0; i < N; i++) {
    uint32_t diff = (bitUs > bitTimes[i])
                    ? bitUs - bitTimes[i]
                    : bitTimes[i] - bitUs;
    if (diff < bestDiff) { bestDiff = diff; bestBaud = bauds[i]; }
  }
  // Accept only if within ±20% of nominal bit time
  uint32_t nominal = 1000000UL / bestBaud;
  if (nominal > 0 && (bestDiff * 100UL / nominal) < 20) return bestBaud;
  return 0;
}

void mode_autodetect() {
  static char protoName[20]   = "Analysing...";
  static char protoDetail[32] = "";
  static char protoExtra[32]  = "";

  // ── Detection routine ────────────────────────────────────────────────────
  auto runDetection = [&]() {
    snprintf(protoName,   sizeof(protoName),   "Measuring...");
    snprintf(protoDetail, sizeof(protoDetail), "");
    snprintf(protoExtra,  sizeof(protoExtra),  "");

    // Immediate screen update so user sees "Measuring..."
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x12_tf);
    u8g2.drawStr(0, 12, protoName);
    displaySend();

    // ── Phase 1 : Edge detection (200ms) ─────────────────────────────────
    uint32_t edgeCount = 0;
    uint32_t t0 = millis();
    uint8_t  prevBit = (GPI >> 12) & 1;
    while (millis() - t0 < 200) {
      uint8_t cur = (GPI >> 12) & 1;
      if (cur != prevBit) { edgeCount++; prevBit = cur; }
      delayMicroseconds(5);   // ~100kHz max resolution for this phase
    }

    if (edgeCount == 0) {
      // No transitions → static DC level
      uint16_t adc = analogRead(ADC_PIN);
      uint32_t mv  = (uint32_t)adc * ADC_FULLSCALE_MV / 1023UL;  // V_probe en mV
      if (adc > 200) {  // > ~2.5V probe (238 counts = 3.3V avec R5=330k)
        snprintf(protoName,   sizeof(protoName),   "DC  HIGH");
        snprintf(protoDetail, sizeof(protoDetail), "VCC / Logic 1");
      } else if (adc < 20) {  // < ~0.3V probe
        snprintf(protoName,   sizeof(protoName),   "DC  LOW");
        snprintf(protoDetail, sizeof(protoDetail), "GND / Logic 0");
      } else {
        snprintf(protoName,   sizeof(protoName),   "DC");
        snprintf(protoDetail, sizeof(protoDetail), "%lu.%lu V", mv / 1000, (mv % 1000) / 100);
      }
      return;
    }

    // ── Phase 2 : Frequency measurement via ISR (500ms gate) ─────────────
    pulseCount = 0;
    attachInterrupt(digitalPinToInterrupt(PROBE_INPUT), pulseCounterISR, RISING);
    delay(500);
    detachInterrupt(digitalPinToInterrupt(PROBE_INPUT));
    uint32_t freq = pulseCount * 2UL;   // edges/500ms × 2 → Hz

    // ── Phase 3 : Pulse width sampling (20 LOW + 20 HIGH pulses) ─────────
    uint32_t minLow  = 0xFFFFFFFFUL, maxLow  = 0;
    uint32_t minHigh = 0xFFFFFFFFUL, maxHigh = 0;
    uint32_t sumLow  = 0,            sumHigh = 0;
    uint8_t  cntL    = 0,            cntH    = 0;

    for (uint8_t i = 0; i < 20; i++) {
      uint32_t pw = pulseIn(PROBE_INPUT, LOW,  100000UL);
      if (pw > 0 && pw < 100000UL) {
        if (pw < minLow)  minLow  = pw;
        if (pw > maxLow)  maxLow  = pw;
        sumLow += pw; cntL++;
      }
      pw = pulseIn(PROBE_INPUT, HIGH, 100000UL);
      if (pw > 0 && pw < 100000UL) {
        if (pw < minHigh) minHigh = pw;
        if (pw > maxHigh) maxHigh = pw;
        sumHigh += pw; cntH++;
      }
    }
    if (minLow  == 0xFFFFFFFFUL) minLow  = 0;
    if (minHigh == 0xFFFFFFFFUL) minHigh = 0;
    uint32_t avgLow  = (cntL  > 0) ? sumLow  / cntL  : 0;
    uint32_t avgHigh = (cntH  > 0) ? sumHigh / cntH  : 0;

    // ── Phase 4 : Protocol matching (priority order) ──────────────────────

    // Frequency estimate from pulse timing — more accurate than ISR for
    // high-speed signals where the ISR cannot keep up (> ~200kHz).
    // Only use when both min pulses are short (< 200µs → high-freq signal).
    uint32_t pulseFreq = freq;
    if (minLow >= 1 && minLow <= 200 && minHigh >= 1 && minHigh <= 200) {
      uint32_t period_us = minLow + minHigh;
      if (period_us > 0) pulseFreq = 1000000UL / period_us;
    }
    uint32_t bestFreq = (pulseFreq > freq) ? pulseFreq : freq;

    // ① NEC IR : TSOP output → active-LOW burst ~9ms lead pulse
    if (maxLow >= 7500 && maxLow <= 11000) {
      snprintf(protoName,   sizeof(protoName),   "NEC IR");
      snprintf(protoDetail, sizeof(protoDetail), "38kHz carrier (TSOP)");
      snprintf(protoExtra,  sizeof(protoExtra),  "Lead burst: %lums", maxLow / 1000UL);
      return;
    }

    // ① IR 56 kHz : Alternative IR carrier (older TV standards, some remotes)
    //    Freq ~56kHz, burst mode similar to NEC but with different carrier
    if (bestFreq >= 50000 && bestFreq <= 62000 && maxLow >= 400 && maxLow <= 15000) {
      snprintf(protoName,   sizeof(protoName),   "IR 56kHz");
      snprintf(protoDetail, sizeof(protoDetail), "Alternative carrier freq");
      snprintf(protoExtra,  sizeof(protoExtra),  "Lead: %luus (older TV)", maxLow);
      return;
    }

    // ② Sony SIRC IR : start burst ~2.4ms, bit-0 ~0.6ms, bit-1 ~1.2ms
    //    minHigh is the gap between pulses (~600µs)
    if (maxLow >= 1800 && maxLow <= 3000 &&
        minLow  >= 400  && minLow  <= 800  &&
        minHigh >= 400  && minHigh <= 800) {
      snprintf(protoName,   sizeof(protoName),   "Sony SIRC");
      snprintf(protoDetail, sizeof(protoDetail), "IR / 40kHz TSOP");
      snprintf(protoExtra,  sizeof(protoExtra),  "Start:%luus bit:%luus", maxLow, minLow);
      return;
    }

    // ③ RC5 / RC6 IR (Philips) : Manchester 36kHz, after TSOP demodulation
    //    Half-bit T = 889µs → minLow ≈ minHigh ≈ 889µs, maxLow ≈ maxHigh ≈ 1778µs
    //    Both LOW and HIGH have exactly two widths (T and 2T), ratio ~2
    if (minLow >= 700 && minLow <= 1100 &&
        maxLow >= 1400 && maxLow <= 2300 &&
        minHigh >= 700 && minHigh <= 1100 &&
        maxHigh >= 1400 && maxHigh <= 2300) {
      uint32_t halfBit = (minLow + minHigh) / 2;
      uint32_t ratioL10 = (minLow > 0) ? maxLow * 10UL / minLow : 0;
      if (ratioL10 >= 15 && ratioL10 <= 25) {   // ratio LOW ≈ 2.0
        snprintf(protoName,   sizeof(protoName),   "RC5/RC6 IR");
        snprintf(protoDetail, sizeof(protoDetail), "Manchester / 36kHz TSOP");
        snprintf(protoExtra,  sizeof(protoExtra),  "half-bit: %luus  T=%luus", halfBit, minLow);
        return;
      }
    }

    // ④ WS2812B / SK6812 / NeoPixel :
    //    Bit pulses ~0.4-0.9µs → minLow/minHigh ≤ 3µs on ESP8266
    //    Reset pulse > 50µs LOW between frames
    if (maxLow >= 50 && minLow <= 3 && avgLow <= 6) {
      // Estimate data rate from shortest complete cycle
      uint32_t dataKHz = (minLow + minHigh > 0)
                         ? 1000UL / (minLow + minHigh)   // period in µs → kHz
                         : 800;
      snprintf(protoName,   sizeof(protoName),   "WS2812B");
      snprintf(protoDetail, sizeof(protoDetail), "NeoPixel/SK6812  ~%lukHz", dataKHz);
      snprintf(protoExtra,  sizeof(protoExtra),  "Reset: %luus", maxLow);
      return;
    }

    // ④ Servo PWM : ~50Hz, single HIGH pulse 700–2400µs, no sync gap > 2.5ms LOW
    if (freq >= 35 && freq <= 75 &&
        minHigh >= 700 && maxHigh <= 2400 && maxLow < 2500) {
      uint32_t pw_us   = (minHigh + maxHigh) / 2;
      int32_t  degrees = ((int32_t)pw_us - 1500L) * 90L / 500L;
      snprintf(protoName,   sizeof(protoName),   "Servo PWM");
      snprintf(protoDetail, sizeof(protoDetail), "%luHz  pw=%luus", freq, pw_us);
      snprintf(protoExtra,  sizeof(protoExtra),  "~%ld deg", degrees);
      return;
    }

    // ⑤ RC PPM (multi-channel) : ~50Hz frame with sync gap > 2.5ms LOW
    //    Channel pulses 700–2200µs HIGH separated by ~300µs LOW gaps
    if (freq >= 35 && freq <= 70 &&
        maxLow >= 2500 && minHigh >= 700 && maxHigh <= 2200) {
      // Rough channel count: frame ~20ms − sync / avg pulse (~1.5ms + 0.3ms)
      uint8_t chEst = (uint8_t)((20000UL - maxLow) / ((avgHigh > 0 ? avgHigh : 1500) + 300));
      if (chEst < 1) chEst = 1;
      if (chEst > 12) chEst = 12;
      snprintf(protoName,   sizeof(protoName),   "RC PPM");
      snprintf(protoDetail, sizeof(protoDetail), "%luHz  ~%u ch", freq, chEst);
      snprintf(protoExtra,  sizeof(protoExtra),  "Sync gap: %lums", maxLow / 1000UL);
      return;
    }

    // ⑥ 1-Wire : two very distinct LOW widths — bit-slot ~6-60µs + reset ~480µs
    //    Reset is in [350, 650]µs AND ratio maxLow/minLow ≥ 4
    if (maxLow >= 350 && maxLow <= 650 &&
        minLow > 0 && (maxLow / minLow) >= 4) {
      snprintf(protoName,   sizeof(protoName),   "1-Wire");
      snprintf(protoDetail, sizeof(protoDetail), "Reset:%luus Slot:%luus", maxLow, minLow);
      snprintf(protoExtra,  sizeof(protoExtra),  "DS18B20 / DS2431...");
      return;
    }

    // ⑦ DHT11 / DHT22 : minLow ~50µs (bit start), maxLow ~80µs (response)
    //    minHigh ~26µs (bit-0), maxHigh ~70µs (bit-1)
    //    LOW spread is narrow (< 2×), HIGH spread is wide (> 2×)
    if (minLow >= 40 && minLow <= 90 && maxLow >= 60 && maxLow <= 130 &&
        minHigh >= 18 && minHigh <= 55 && maxHigh >= 55 && maxHigh <= 95) {
      // DHT11 bit-0 HIGH ≈ 26µs; DHT22 bit-0 HIGH ≈ 26-28µs (same)
      // Differentiate by maxHigh: DHT11 ~70µs, DHT22 ~70µs (identical… use minLow)
      const char* model = (avgLow < 65) ? "DHT11" : "DHT22";
      snprintf(protoName,   sizeof(protoName),   "%s", model);
      snprintf(protoDetail, sizeof(protoDetail), "Temp/Humidity sensor");
      snprintf(protoExtra,  sizeof(protoExtra),  "b0=%luus b1=%luus", minHigh, maxHigh);
      return;
    }

    // ⑧ DALI (Digital Addressable Lighting Interface) : Manchester 1200 baud
    //    Half-bit T = 833µs/2 = 416µs → minLow ≈ minHigh ≈ 416µs, maxLow ≈ 833µs
    //    Ratio ~2, symmetric LOW/HIGH, absolute range [300–550µs]
    if (minLow >= 300 && minLow <= 550 &&
        maxLow >= 600 && maxLow <= 1100 &&
        minHigh >= 300 && minHigh <= 550) {
      uint32_t ratioL10 = (minLow > 0) ? maxLow * 10UL / minLow : 0;
      if (ratioL10 >= 15 && ratioL10 <= 25) {
        snprintf(protoName,   sizeof(protoName),   "DALI");
        snprintf(protoDetail, sizeof(protoDetail), "1200 baud Manchester");
        snprintf(protoExtra,  sizeof(protoExtra),  "half-bit: %luus (IEC 62386)", minLow);
        return;
      }
    }

    // ⑨ LIN bus : break field ≥ 13 bit times LOW, baud ≤ 20kbaud
    //    Break = 13 × bit_time → maxLow > 12 × minLow
    if (minLow > 0 && minLow < 1000 &&
        maxLow > (minLow * 12UL) && maxLow > 500) {
      uint32_t baud = matchBaudRate(minLow);
      if (baud > 0 && baud <= 20000) {
        snprintf(protoName,   sizeof(protoName),   "LIN Bus");
        snprintf(protoDetail, sizeof(protoDetail), "%lu baud", baud);
        snprintf(protoExtra,  sizeof(protoExtra),  "Break: %luus (%lu bt)",
                 maxLow, maxLow / minLow);
        return;
      }
    }

    // ⑨ I²C SCL : standard clock speeds 100 / 400 / 1000 kHz ± 15%
    //    SCL is roughly symmetric (duty ~50%) unlike irregular data lines
    {
      const char* i2cSpeed = nullptr;
      if      (bestFreq >=  85000 && bestFreq <=  115000) i2cSpeed = "100kHz";
      else if (bestFreq >= 340000 && bestFreq <=  460000) i2cSpeed = "400kHz";
      else if (bestFreq >= 850000 && bestFreq <= 1150000) i2cSpeed = "1MHz";

      if (i2cSpeed && avgLow > 0 && avgHigh > 0) {
        uint32_t ratio = (avgLow > avgHigh)
                         ? (avgLow * 10UL / avgHigh)
                         : (avgHigh * 10UL / avgLow);
        if (ratio <= 35) {    // within 3.5:1 (allows clock-stretching)
          snprintf(protoName,   sizeof(protoName),   "I2C SCL");
          snprintf(protoDetail, sizeof(protoDetail), "%s clock", i2cSpeed);
          snprintf(protoExtra,  sizeof(protoExtra),  "SDA on adjacent pin");
          return;
        }
      }
    }

    // ⑩ CAN Bus low-speed : ~125 kbaud = ~125 kHz freq, duty cycle ~50%
    //    CAN differential signal decoded to single GPIO shows duty ~45-55%
    if (bestFreq >= 90000 && bestFreq <= 150000 && avgLow > 0 && avgHigh > 0) {
      uint32_t dutyCAN = (avgLow + avgHigh > 0)
                         ? (avgLow * 100UL / (avgLow + avgHigh))
                         : 50;
      if (dutyCAN >= 40 && dutyCAN <= 60) {   // CAN has ~50% duty cycle (symmetric)
        snprintf(protoName,   sizeof(protoName),   "CAN Bus");
        snprintf(protoDetail, sizeof(protoDetail), "Low-speed  125kbaud");
        snprintf(protoExtra,  sizeof(protoExtra),  "duty %lu%%  %lukHz", dutyCAN, bestFreq / 1000UL);
        return;
      }
    }

    // ⑪ PS/2 CLK : 10–17kHz, symmetric duty (~30–70%), bit-banged keyboard/mouse
    //    minLow and minHigh both in [20, 60µs], freq 10–17kHz
    if (bestFreq >= 9000 && bestFreq <= 18000 &&
        minLow >= 18 && minLow <= 65 && minHigh >= 18 && minHigh <= 65) {
      uint32_t ratio10 = (minLow > minHigh)
                         ? minLow * 10UL / minHigh
                         : minHigh * 10UL / minLow;
      if (ratio10 <= 30) {    // within 3:1
        snprintf(protoName,   sizeof(protoName),   "PS/2 CLK");
        snprintf(protoDetail, sizeof(protoDetail), "%lukHz keyboard/mouse",
                 bestFreq / 1000UL);
        snprintf(protoExtra,  sizeof(protoExtra),  "DATA on adjacent pin");
        return;
      }
    }

    // ⑫ Generic Manchester encoding (bi-phase) : any protocol not yet matched
    //    Signature: minLow ≈ minHigh ≈ T,  maxLow ≈ maxHigh ≈ 2T
    //    Both ratios maxLow/minLow and maxHigh/minHigh ≈ 2.0 ± 25%
    //    AND minLow ≈ minHigh within ± 30%
    if (minLow > 0 && minHigh > 0 && maxLow > 0 && maxHigh > 0) {
      uint32_t ratioL10  = maxLow  * 10UL / minLow;
      uint32_t ratioH10  = maxHigh * 10UL / minHigh;
      uint32_t ratioLH10 = (minLow > minHigh)
                           ? minLow  * 10UL / minHigh
                           : minHigh * 10UL / minLow;
      if (ratioL10  >= 15 && ratioL10  <= 25 &&   // LOW  ratio ~2 ± 25%
          ratioH10  >= 15 && ratioH10  <= 25 &&   // HIGH ratio ~2 ± 25%
          ratioLH10 <= 13) {                        // minLow ≈ minHigh ± 30%
        // Bit rate = 1 / (2 × half-bit period)
        uint32_t baud = (minLow > 0) ? 500000UL / minLow : 0;
        char brStr[20];
        if (baud >= 1000) snprintf(brStr, sizeof(brStr), "%luk baud", baud / 1000UL);
        else               snprintf(brStr, sizeof(brStr), "%lu baud", baud);
        snprintf(protoName,   sizeof(protoName),   "Manchester");
        snprintf(protoDetail, sizeof(protoDetail), "%s  T=%luus", brStr, minLow);
        snprintf(protoExtra,  sizeof(protoExtra),  "bi-phase (RC5/DALI/...)");
        return;
      }
    }

    // ⑬ Serial protocol : minimum LOW pulse = 1 bit time → baud rate
    if (minLow >= 3 && minLow < 3500) {
      uint32_t baud = matchBaudRate(minLow);
      if (baud > 0) {
        const char* pName = "UART";
        if (baud == 31250)  pName = "MIDI";
        if (baud == 250000) pName = "DMX512";
        if (baud == 125000 || baud == 500000 || baud == 1000000) pName = "CAN?";

        snprintf(protoName, sizeof(protoName), "%s", pName);
        if (baud >= 1000)
          snprintf(protoDetail, sizeof(protoDetail), "%luk baud", baud / 1000UL);
        else
          snprintf(protoDetail, sizeof(protoDetail), "%lu baud", baud);
        snprintf(protoExtra, sizeof(protoExtra), "bit=%luus meas=%luus",
                 1000000UL / baud, minLow);
        return;
      }
    }

    // ⑮ Generic periodic signal : square wave or PWM / clock
    if (bestFreq > 0 && avgLow > 0 && avgHigh > 0) {
      uint32_t period  = avgLow + avgHigh;
      uint32_t dutyPct = (period > 0) ? (avgHigh * 100UL / period) : 50;

      char freqStr[20];
      if      (bestFreq >= 1000000UL) snprintf(freqStr, sizeof(freqStr), "%lu MHz", bestFreq / 1000000UL);
      else if (bestFreq >=    1000UL) snprintf(freqStr, sizeof(freqStr), "%lu kHz", bestFreq / 1000UL);
      else                            snprintf(freqStr, sizeof(freqStr), "%lu Hz",  bestFreq);

      if (dutyPct >= 45 && dutyPct <= 55) {
        snprintf(protoName,   sizeof(protoName),   "Square Wave");
        snprintf(protoDetail, sizeof(protoDetail), "%s  50%%", freqStr);
      } else {
        snprintf(protoName,   sizeof(protoName),   "PWM / Clock");
        snprintf(protoDetail, sizeof(protoDetail), "%s", freqStr);
        snprintf(protoExtra,  sizeof(protoExtra),  "duty %lu%%  pw=%luus", dutyPct, avgHigh);
      }
      return;
    }

    // ⑯ Fallback
    snprintf(protoName,   sizeof(protoName),   "Unknown");
    snprintf(protoDetail, sizeof(protoDetail), "No pattern matched");
    snprintf(protoExtra,  sizeof(protoExtra),  "edges=%lu f=%luHz", edgeCount, freq);
  };

  // ── Initial analysis ─────────────────────────────────────────────────────
  runDetection();

  unsigned long lastAuto = millis();

  while (isMenuMode == 0) {

    // Re-analyse on B2 or every 4 seconds automatically
    if (button2Pressed || (millis() - lastAuto >= 4000)) {
      button2Pressed = 0;
      lastAuto = millis();
      runDetection();
    }

    // ── OLED display ──────────────────────────────────────────────────────
    u8g2.clearBuffer();

    // Protocol name — larger font
    u8g2.setFont(u8g2_font_6x12_tf);
    u8g2.drawStr(0, 12, protoName);

    u8g2.drawHLine(0, 14, 128);

    // Detail lines — small font
    u8g2.setFont(u8g2_font_5x8_tf);
    u8g2.drawStr(0, 23, protoDetail);
    u8g2.drawStr(0, 31, protoExtra);

    displaySend();

    // Web update
    char webVal[64];
    snprintf(webVal, sizeof(webVal), "%s %s", protoDetail, protoExtra);
    updateWebData(protoName, webVal);

    if (checkExit()) { isMenuMode = 1; break; }
    delay(100);
  }
}

// ============================================================================
// DISPLAY FUNCTIONS
// ============================================================================

void showMode(const char* mode, const char* message) {
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    if (millis() - startTime < 10000) {  // Show for 10 seconds
      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.setCursor(0, 8);
      u8g2.print("Mode: ");
      u8g2.print(mode);

      u8g2.setCursor(0, 18);
      u8g2.print(message);

      u8g2.setCursor(0, 28);
      u8g2.print("Any button to exit");

      displaySend();
    } else {
      break;
    }

    // Check for exit
    if (checkExit()) {
      isMenuMode = 1;
      break;
    }

    delay(100);
  }
}

// checkExit() : retourne 1 si on doit quitter le mode en cours
//   - Appui court B1           → sortie normale (B2 court = action propre au mode)
//   - Appui long  B1 ou B2     → sortie forcée
//   - pendingWebMode >= 0      → changement de mode demandé depuis le web
// Sert aussi les requêtes web à chaque appel (tous les ~10ms dans les modes).
// ============================================================================
// I2C SCANNER — Scan actif : adresses 0x01–0x77, SDA=GPIO12, SCL=GPIO13
// B2 = relancer le scan
// ============================================================================
void mode_i2cScanner() {
  uint8_t found[16];
  uint8_t nFound   = 0;
  bool    needScan = true;

  while (isMenuMode == 0) {

    // ── Lancer le scan ───────────────────────────────────────────────────────
    if (needScan) {
      needScan = false;
      nFound   = 0;

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_6x10_tf);
      u8g2.drawStr(16, 13, "I2C Scanner");
      u8g2.setFont(u8g2_font_4x6_tf);
      u8g2.drawStr(30, 27, "scanning...");
      displaySend();

      Wire.begin(PROBE_INPUT, PROBE_POWER_100K);  // SDA=GPIO12, SCL=GPIO13
      Wire.setClock(100000UL);

      for (uint8_t addr = 1; addr < 120; addr++) {
        Wire.beginTransmission(addr);
        uint8_t err = Wire.endTransmission();
        if (err == 0 && nFound < 16) found[nFound++] = addr;
        if ((addr & 0x0F) == 0) yield();           // WDT toutes les 16 adresses
      }

      // Wire.end() absent sur ESP8266 — remise en haute-Z manuelle
      pinMode(PROBE_INPUT,      INPUT);
      pinMode(PROBE_POWER_100K, INPUT);
    }

    // ── Affichage résultats ──────────────────────────────────────────────────
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_5x7_tf);
    char title[22];
    snprintf(title, sizeof(title), "I2C: %u device%s",
             (unsigned)nFound, (nFound == 1 ? "" : "s"));
    u8g2.drawStr(0, 7, title);

    if (nFound == 0) {
      u8g2.drawStr(4, 19, "No device found");
      u8g2.setFont(u8g2_font_4x6_tf);
      u8g2.drawStr(22, 31, "B2 = rescan");
    } else {
      // Adresses hex sur 2 lignes (5 par ligne max)
      char line1[22] = "";
      char line2[22] = "";
      for (uint8_t i = 0; i < nFound && i < 10; i++) {
        char hex[5];
        snprintf(hex, sizeof(hex), "%02X ", (unsigned)found[i]);
        if (i < 5) strncat(line1, hex, sizeof(line1) - strlen(line1) - 1);
        else        strncat(line2, hex, sizeof(line2) - strlen(line2) - 1);
      }
      u8g2.drawStr(0, 18, line1);
      if (line2[0]) u8g2.drawStr(0, 27, line2);
      else {
        u8g2.setFont(u8g2_font_4x6_tf);
        u8g2.drawStr(0, 31, "B2=rescan");
      }
    }
    displaySend();
    updateWebData("I2C Scanner", nFound > 0 ? "See OLED" : "No device");

    // ── Attente : B2 = rescan, OK = quitter ─────────────────────────────────
    uint32_t t0 = millis();
    while (millis() - t0 < 300UL && isMenuMode == 0) {
      if (button2Pressed) { button2Pressed = 0; needScan = true; break; }
      if (checkExit())    { isMenuMode = 1; break; }
      delay(10);
    }
  }

  // Restaurer Wire sur les pins OLED (GPIO4=SDA, GPIO5=SCL à 400 kHz)
  // Le scanner a réinitialisé Wire sur GPIO12/13 → l'OLED HW I²C en a besoin
  Wire.begin();
  Wire.setClock(400000UL);
  pinMode(PROBE_INPUT,      INPUT);
  pinMode(PROBE_POWER_100K, INPUT);
}

// ============================================================================
// LOGIC LEVEL IDENTIFIER — Identification famille logique (3.3V/5V/1.8V/Float)
// Méthode : mesure V via A0 (diviseur R5/R6), test impédance pull-down 100kΩ
// GPIO12 → sonde (via R1 10kΩ), GPIO13 → pull-down test (100kΩ), A0 → mesure
// ============================================================================
void mode_logicLevel() {
  while (isMenuMode == 0) {

    // ── 1. Mesure de base (haute impédance) ──────────────────────────────────
    uint32_t sumBase = 0;
    for (uint8_t i = 0; i < 16; i++) {
      sumBase += (uint32_t)analogRead(ADC_PIN);
      delayMicroseconds(500);
    }
    uint32_t vBase = (sumBase / 16) * ADC_FULLSCALE_MV / 1023UL;  // mV

    // ── 2. Test pull-down 100kΩ (GPIO13 → GND) ───────────────────────────────
    pinMode(PROBE_POWER_100K, OUTPUT);
    digitalWrite(PROBE_POWER_100K, LOW);
    delayMicroseconds(3000);                     // Stabilisation 3 ms
    uint32_t sumPD = 0;
    for (uint8_t i = 0; i < 8; i++) {
      sumPD += (uint32_t)analogRead(ADC_PIN);
      delayMicroseconds(500);
    }
    uint32_t vPD = (sumPD / 8) * ADC_FULLSCALE_MV / 1023UL;       // mV
    pinMode(PROBE_POWER_100K, INPUT);

    // ── 3. Classification ─────────────────────────────────────────────────────
    int32_t delta   = (int32_t)vBase - (int32_t)vPD;  // chute avec pull-down
    bool    isFloat = (delta > 800);     // > 800mV de chute → signal flottant

    const char* family = "";
    const char* detail = "";

    if (isFloat) {
      if (vBase > 2500) { family = "Open-Drain?"; detail = "pulled-high, no driver"; }
      else              { family = "FLOAT";        detail = "high-Z / no signal";    }
    } else if (vBase > 4500) {
      family = "5V";     detail = "CMOS HIGH";
    } else if (vBase > 3500) {
      family = "5V";     detail = "TTL HIGH";
    } else if (vBase > 2700) {
      family = "3.3V";   detail = "CMOS HIGH";
    } else if (vBase > 1500) {
      family = "1.8V";   detail = "HIGH";
    } else if (vBase > 400) {
      family = "MID";    detail = "invalid level";
    } else {
      family = "LOW";    detail = "0V / GND";
    }

    // ── 4. Affichage ──────────────────────────────────────────────────────────
    u8g2.clearBuffer();

    // Titre
    u8g2.setFont(u8g2_font_5x7_tf);
    u8g2.drawStr(0, 7, "Logic Level");

    // Résultat centré — police large
    u8g2.setFont(u8g2_font_7x13B_tf);
    uint8_t fw = (uint8_t)u8g2.getStrWidth(family);
    u8g2.drawStr((uint8_t)((128 - fw) / 2), 22, family);

    // Détail + tension
    u8g2.setFont(u8g2_font_4x6_tf);
    uint32_t vWhole = vBase / 1000UL;
    uint32_t vFrac  = (vBase % 1000UL) / 10UL;   // 2 décimales
    char bot[30];
    snprintf(bot, sizeof(bot), "%s  %lu.%02luV", detail, vWhole, vFrac);
    u8g2.drawStr(0, 31, bot);

    displaySend();

    // Web update
    char wv[32];
    snprintf(wv, sizeof(wv), "%s  %lu.%02luV", family, vWhole, vFrac);
    updateWebData("Logic Level", wv);

    yield();
    if (checkExit()) { isMenuMode = 1; break; }
  }

  pinMode(PROBE_POWER_100K, INPUT);
}

uint8_t checkExit() {
  webServer.handleClient();

  if (pendingWebMode >= 0) {
    return 1;
  }

  // OK court ou long = quitter le mode et revenir au menu
  if (buttonOkPressed || buttonOkLongPressed) {
    buttonOkPressed     = 0;
    buttonOkLongPressed = 0;
    button1Pressed      = 0;
    button2Pressed      = 0;
    button1LongPressed  = 0;
    button2LongPressed  = 0;
    return 1;
  }

  // Consommer les appuis longs LEFT/RIGHT sans quitter
  // (évite que maintenir un bouton > 800ms sorte du mode)
  button1LongPressed = 0;
  button2LongPressed = 0;

  return 0;
}

// ============================================================================
// MODE 25 : CONTINUITY TESTER
// Detects short circuits and connectivity on the probe.
// Uses GPIO14 (PROBE_OUTPUT) to drive HIGH, measures if signal reaches GND.
// Resistance < 50Ω = CONNECTED, else OPEN.
// ============================================================================
void mode_continuity() {
  // GPIO12 (PROBE_INPUT) is the probe tip — use internal pull-up (~50 kΩ).
  // Probe shorted to GND → LOW = CONNECTED; floating → HIGH = OPEN.
  // The R5/R6 network to GND (~430 kΩ) is high-impedance enough that the
  // pull-up wins and keeps the line HIGH when nothing is connected.
  pinMode(PROBE_INPUT, INPUT_PULLUP);

  uint8_t connected = 0;
  unsigned long lastRefresh = 0;

  while (isMenuMode == 0) {
    connected = (digitalRead(PROBE_INPUT) == LOW) ? 1 : 0;

    if (millis() - lastRefresh >= 50) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "CONTINUITY TEST");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_9x15B_tf);
      u8g2.drawStr(connected ? 20 : 35, 28, connected ? "CONNECTED" : "OPEN");

      displaySend();
      updateWebData("Continuity", connected ? "CONNECTED" : "OPEN");
    }

    if (checkExit()) { isMenuMode = 1; break; }
    delay(10);
  }

  pinMode(PROBE_INPUT, INPUT);
}

// ============================================================================
// MODE 26 : DUTY CYCLE METER
// Measures the duty cycle (%) of a PWM signal on GPIO12.
// Complements Frequency Counter — shows both Hz and %.
// Uses pulseIn() with short timeouts to avoid watchdog reset.
// ============================================================================
void mode_dutyCycle() {
  GPEC = (1 << 12);  // GPIO12 as input

  uint32_t measuredFreq = 0;
  uint8_t  measuredDuty = 50;
  unsigned long lastRefresh = 0;
  unsigned long lastMeasure = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // ─── Measure duty cycle every 1 second ────────────────────────────────
    // Use shorter timeout (100ms) to avoid watchdog, measure fewer pulses
    if (millis() - lastMeasure >= 1000) {
      lastMeasure = millis();

      // Sample only 5 HIGH and 5 LOW pulses (reduced from 30 to avoid watchdog timeout)
      uint32_t sumHigh = 0, sumLow = 0;
      uint8_t  cntH = 0, cntL = 0;

      for (uint8_t i = 0; i < 5; i++) {
        // Measure HIGH then LOW atomically (no yield between them)
        uint32_t pwH = pulseIn(PROBE_INPUT, HIGH, 100000UL);
        uint32_t pwL = pulseIn(PROBE_INPUT, LOW,  100000UL);
        if (pwH > 0 && pwH < 100000UL) { sumHigh += pwH; cntH++; }
        if (pwL > 0 && pwL < 100000UL) { sumLow  += pwL; cntL++; }
        yield();  // Yield only between full cycles
      }

      // Calculate duty cycle only if we got valid measurements
      if (cntH > 0 && cntL > 0) {
        uint32_t avgHigh = sumHigh / cntH;
        uint32_t avgLow  = sumLow / cntL;
        uint32_t period = avgHigh + avgLow;

        if (period > 0) {
          measuredDuty = (uint8_t)((avgHigh * 100UL) / period);
          measuredFreq = 1000000UL / period;
        }
      } else {
        // No valid signal detected
        measuredFreq = 0;
        measuredDuty = 0;
      }
    }

    // ─── Display refresh ──────────────────────────────────────────────────
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "DUTY CYCLE METER");
      u8g2.drawHLine(0, 11, 128);

      char buf[32];
      if (measuredFreq == 0) {
        snprintf(buf, sizeof(buf), "No signal");
      } else if (measuredFreq > 1000000) {
        snprintf(buf, sizeof(buf), "%lu MHz", measuredFreq / 1000000UL);
      } else if (measuredFreq > 1000) {
        snprintf(buf, sizeof(buf), "%lu kHz", measuredFreq / 1000UL);
      } else {
        snprintf(buf, sizeof(buf), "%lu Hz", measuredFreq);
      }
      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 24, buf);

      snprintf(buf, sizeof(buf), "Duty: %u%%", measuredDuty);
      u8g2.drawStr(0, 31, buf);
      displaySend();

      if (measuredFreq > 0) {
        snprintf(buf, sizeof(buf), "%lu Hz  %u%%", measuredFreq, measuredDuty);
      } else {
        snprintf(buf, sizeof(buf), "No signal");
      }
      updateWebData("Duty Cycle", buf);
    }

    // ─── Timeout / Exit ───────────────────────────────────────────────────
    if (checkExit()) { isMenuMode = 1; break; }

    yield();
  }

  // Return to safe state
  GPEC = (1 << 12);
}

// ============================================================================
// MODE 27 : PULSE WIDTH METER
// Measures min/max/average pulse widths in microseconds.
// Complements Frequency Counter: shows Hz, while this shows pulse timing detail.
// ============================================================================
void mode_pulseWidth() {
  GPEC = (1 << 12);  // GPIO12 as input

  uint32_t minHigh = 0xFFFFFFFFUL, maxHigh = 0, sumHigh = 0, cntHigh = 0;
  uint32_t minLow  = 0xFFFFFFFFUL, maxLow  = 0, sumLow  = 0, cntLow  = 0;
  unsigned long lastRefresh = 0;
  unsigned long lastMeasure = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // ─── Measure pulse widths every 500ms ─────────────────────────────────
    if (millis() - lastMeasure >= 500) {
      lastMeasure = millis();

      // Sample 10 HIGH and 10 LOW pulses (short timeout to avoid watchdog)
      for (uint8_t i = 0; i < 10; i++) {
        // Measure HIGH and LOW atomically (no yield between them)
        uint32_t pwH = pulseIn(PROBE_INPUT, HIGH, 100000UL);
        uint32_t pwL = pulseIn(PROBE_INPUT, LOW,  100000UL);
        if (pwH > 0 && pwH < 100000UL) {
          if (pwH < minHigh) minHigh = pwH;
          if (pwH > maxHigh) maxHigh = pwH;
          sumHigh += pwH; cntHigh++;
        }
        if (pwL > 0 && pwL < 100000UL) {
          if (pwL < minLow) minLow = pwL;
          if (pwL > maxLow) maxLow = pwL;
          sumLow += pwL; cntLow++;
        }
        yield();  // Yield only between full cycles
      }
    }

    // Button 2 = reset min/max
    if (button2Pressed) {
      button2Pressed = 0;
      minHigh = 0xFFFFFFFFUL;
      maxHigh = 0;
      sumHigh = 0;
      cntHigh = 0;
      minLow  = 0xFFFFFFFFUL;
      maxLow  = 0;
      sumLow  = 0;
      cntLow  = 0;
    }

    // ─── Display refresh ──────────────────────────────────────────────────
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "PULSE WIDTH METER");
      u8g2.drawHLine(0, 11, 128);

      char buf[32];
      if (cntHigh > 0) {
        uint32_t avgH = sumHigh / cntHigh;
        snprintf(buf, sizeof(buf), "H: %lu-%lu us", minHigh, maxHigh);
        u8g2.drawStr(0, 20, buf);
        snprintf(buf, sizeof(buf), "avg %lu us", avgH);
        u8g2.drawStr(0, 27, buf);
      } else {
        u8g2.drawStr(0, 23, "No HIGH pulse detected");
      }
      displaySend();

      if (cntHigh > 0) {
        uint32_t avgH = sumHigh / cntHigh;
        snprintf(buf, sizeof(buf), "H:%lu-%lu avg:%lu us", minHigh, maxHigh, avgH);
      } else {
        snprintf(buf, sizeof(buf), "No signal");
      }
      updateWebData("Pulse Width", buf);
    }

    // ─── Timeout / Exit ───────────────────────────────────────────────────
    if (checkExit()) { isMenuMode = 1; break; }

    yield();
  }

  GPEC = (1 << 12);
}

// ============================================================================
// MODE 28 : OPEN DRAIN / PULL-UP DETECTOR
// Detects if a bus line has pull-up or pull-down resistors (I2C, CAN, etc).
// Drives GPIO14 LOW, then releases and measures settling time on ADC.
// ============================================================================
void mode_openDrain() {
  unsigned long lastRefresh = 0;
  unsigned long lastMeasure = 0;
  unsigned long startTime = millis();

  static const char* detectResult = "Measuring...";

  while (isMenuMode == 0) {
    // ─── Measure pull-up settling time every 1 second ──────────────────────
    if (millis() - lastMeasure >= 1000) {
      lastMeasure = millis();

      // ── Phase 1: Drive GPIO14 LOW via R4 (330Ω) ──────────────────────────
      pinMode(PROBE_OUTPUT, OUTPUT);
      digitalWrite(PROBE_OUTPUT, LOW);
      delay(50);
      uint16_t adc_low = analogRead(ADC_PIN);

      // ── Phase 2: Release GPIO14 to input (high-Z) ─────────────────────────
      pinMode(PROBE_OUTPUT, INPUT);

      // ── Phase 3: Measure settling time (how fast voltage rises to 3.3V) ────
      uint32_t settleTime = 0;
      uint32_t startMicros = micros();

      // Wait for voltage to reach ~2.5V (75% of 3.3V)
      uint16_t target = 179;  // 2.5V probe → ADC = 2.5/4.3 × 1023/3.3 ≈ 179 (R5=330k)
      while (analogRead(ADC_PIN) < target && micros() - startMicros < 10000UL) {
        settleTime++;
      }

      uint16_t adc_high = analogRead(ADC_PIN);
      uint32_t settleUs = micros() - startMicros;

      // ── Analysis ──────────────────────────────────────────────────────────
      if (adc_high > 200 && settleUs < 1000) {
        // Fast rise time = weak or no pull-up
        detectResult = "Open Drain OK";
      } else if (adc_high > 200 && settleUs >= 1000 && settleUs < 5000) {
        // Moderate rise time = pull-up present
        detectResult = "Pull-up detected";
      } else if (adc_high > 200 && settleUs >= 5000) {
        // Slow rise time = strong pull-up (4.7k or higher)
        detectResult = "Strong pull-up";
      } else if (adc_high < 50) {
        // Stays LOW = short circuit or short pull-down
        detectResult = "SHORT or Pull-DOWN";
      } else {
        detectResult = "Unknown state";
      }
    }

    // ─── Display refresh ──────────────────────────────────────────────────
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "OPEN DRAIN DETECT");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 28, detectResult);
      displaySend();

      updateWebData("Open Drain", detectResult);
    }

    // ─── Timeout / Exit ───────────────────────────────────────────────────
    if (checkExit()) { isMenuMode = 1; break; }

    yield();
  }

  // Return to safe state
  pinMode(PROBE_OUTPUT, INPUT);
}

// ============================================================================
// MODE 29 : BUTTON DEBOUNCE TESTER
// Analyzes switch bounce characteristics.
// Counts state transitions and measures duration on GPIO12.
// Button 2 = reset counter.
// ============================================================================
void mode_debounce() {
  GPEC = (1 << 12);  // GPIO12 as input

  uint32_t bounceCount = 0;
  uint32_t settleTime = 0;
  uint8_t  prevBit = (GPI >> 12) & 1;
  unsigned long lastTransition = millis();
  unsigned long lastRefresh = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // ─── Fast polling for transitions ─────────────────────────────────────
    uint8_t curBit = (GPI >> 12) & 1;
    if (curBit != prevBit) {
      bounceCount++;
      lastTransition = millis();
      prevBit = curBit;
    } else {
      // No transition for 50ms = settled
      if (millis() - lastTransition > 50) {
        settleTime = millis() - lastTransition;
      }
    }

    // Button 2 = reset counter
    if (button2Pressed) {
      button2Pressed = 0;
      bounceCount = 0;
      lastTransition = millis();
      settleTime = 0;
    }

    // ─── Display refresh ──────────────────────────────────────────────────
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "DEBOUNCE TESTER");
      u8g2.drawHLine(0, 11, 128);

      char buf[32];
      snprintf(buf, sizeof(buf), "Bounces: %lu", bounceCount);
      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 24, buf);

      if (settleTime > 0) {
        snprintf(buf, sizeof(buf), "Settle: %lums", settleTime);
      } else {
        snprintf(buf, sizeof(buf), "Settling...");
      }
      u8g2.drawStr(0, 31, buf);
      displaySend();

      snprintf(buf, sizeof(buf), "bounces=%lu settle=%lums", bounceCount, settleTime);
      updateWebData("Debounce", buf);
    }

    // ─── Timeout / Exit ───────────────────────────────────────────────────
    if (checkExit()) { isMenuMode = 1; break; }

    delayMicroseconds(100);  // 100µs polling interval for good temporal resolution
    yield();
  }

  GPEC = (1 << 12);
}

// 29. CHIRP GENERATOR - Frequency sweep 100 Hz → 20 kHz over ~10 seconds
// GPIO14 (PROBE_OUTPUT) → probe tip
void ICACHE_FLASH_ATTR mode_chirp() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  const uint32_t FREQ_START = 100;     // 100 Hz
  const uint32_t FREQ_END   = 20000;   // 20 kHz
  const uint32_t SWEEP_TIME = 10000;   // 10 seconds in milliseconds

  unsigned long startTime = millis();
  unsigned long lastDisplay = 0;

  analogWrite(PROBE_OUTPUT, 128);  // 50% duty cycle (range 0-255)

  while (isMenuMode == 0) {
    unsigned long elapsed = millis() - startTime;

    // Linear frequency ramp
    uint32_t freq;
    if (elapsed >= SWEEP_TIME) {
      freq = FREQ_END;
    } else {
      freq = FREQ_START + (FREQ_END - FREQ_START) * elapsed / SWEEP_TIME;
    }

    analogWriteFreq(freq);

    // Display refresh (100 ms)
    if (millis() - lastDisplay >= 100UL) {
      lastDisplay = millis();

      // Calculate progress and speed
      uint32_t progressPct = (elapsed * 100UL) / SWEEP_TIME;
      if (progressPct > 100) progressPct = 100;

      // Format frequency display
      char freqBuf[16];
      if (freq >= 1000) {
        snprintf(freqBuf, sizeof(freqBuf), "%lu kHz", freq / 1000UL);
      } else {
        snprintf(freqBuf, sizeof(freqBuf), "%lu Hz", freq);
      }

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "CHIRP GENERATOR");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 24, freqBuf);

      // Draw progress bar
      uint16_t barWidth = (progressPct * 120) / 100;
      u8g2.drawFrame(4, 28, 120, 3);
      if (barWidth > 0) {
        u8g2.drawBox(4, 28, barWidth, 3);
      }

      displaySend();

      snprintf(freqBuf, sizeof(freqBuf), "Chirp: %lu Hz", freq);
      updateWebData("Chirp", freqBuf);
    }

    // Auto-exit after sweep completes
    if (elapsed > SWEEP_TIME) {
      break;
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
    delay(10);
  }

  analogWrite(PROBE_OUTPUT, 0);
  digitalWrite(PROBE_OUTPUT, LOW);
}

// 30. DUTY SWEEP GENERATOR - PWM duty cycle sweep 0% → 100% at fixed frequency
// GPIO14 (PROBE_OUTPUT) → probe tip
void ICACHE_FLASH_ATTR mode_dutySweep() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  const uint32_t FREQ_PWM  = 5000;     // 5 kHz fixed frequency
  const uint32_t SWEEP_TIME = 10000;   // 10 seconds in milliseconds

  unsigned long startTime = millis();
  unsigned long lastDisplay = 0;

  analogWriteFreq(FREQ_PWM);
  analogWrite(PROBE_OUTPUT, 128);  // Initialize at 50% so PWM is immediately visible (range 0-255)

  while (isMenuMode == 0) {
    unsigned long elapsed = millis() - startTime;

    // Linear duty cycle ramp 0% → 100%
    uint32_t dutyCycle;  // 0-255 for ESP8266 analogWrite
    if (elapsed >= SWEEP_TIME) {
      dutyCycle = 255;  // 100%
    } else {
      dutyCycle = (255UL * elapsed) / SWEEP_TIME;
    }

    analogWrite(PROBE_OUTPUT, (uint16_t)dutyCycle);

    // Display refresh (100 ms)
    if (millis() - lastDisplay >= 100UL) {
      lastDisplay = millis();

      // Calculate progress
      uint32_t progressPct = (elapsed * 100UL) / SWEEP_TIME;
      if (progressPct > 100) progressPct = 100;

      uint32_t dutyPct = (dutyCycle * 100UL) / 1023UL;

      char buf[16];
      snprintf(buf, sizeof(buf), "%lu%%  @ %lu kHz", dutyPct, FREQ_PWM / 1000UL);

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "DUTY SWEEP");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 24, buf);

      // Draw progress bar
      uint16_t barWidth = (progressPct * 120) / 100;
      u8g2.drawFrame(4, 28, 120, 3);
      if (barWidth > 0) {
        u8g2.drawBox(4, 28, barWidth, 3);
      }

      displaySend();
      updateWebData("Duty Sweep", buf);
    }

    // Auto-exit after sweep completes
    if (elapsed > SWEEP_TIME) {
      break;
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
    delay(10);
  }

  analogWrite(PROBE_OUTPUT, 0);
  digitalWrite(PROBE_OUTPUT, LOW);
}

// 32. AM MODULATION GENERATOR - Amplitude modulation for radio circuit testing
// GPIO14 (PROBE_OUTPUT) → probe tip
// Generates: Carrier modulated by audio signal
// Uses: Carrier 5 kHz, modulation 100-1000 Hz, variable depth
void mode_amMod() {
  pinMode(PROBE_OUTPUT, OUTPUT);  // Configure GPIO14 as output
  const uint32_t CARRIER_FREQ = 5000;   // 5 kHz carrier
  const uint32_t MOD_FREQ_MIN = 100;    // 100 Hz min modulation
  const uint32_t MOD_FREQ_MAX = 1000;   // 1 kHz max modulation

  uint32_t modFreq = 200;               // Start at 200 Hz modulation
  uint8_t modDepth = 80;                // 80% modulation depth (0-100)

  unsigned long startTime = millis();
  unsigned long lastDisplay = 0;
  unsigned long lastModUpdate = 0;

  analogWriteFreq(CARRIER_FREQ);
  analogWrite(PROBE_OUTPUT, 128);  // Initialize PWM at 50% before loop

  while (isMenuMode == 0) {
    unsigned long now = millis();

    // Generate modulation signal (sine-like envelope via low-freq PWM dithering)
    // Phase accumulator for smooth sine generation
    uint32_t modPhase = (now * modFreq / 1000) % 1000;  // 0-1000 range, correct timing

    // Approximate sine: use triangular wave for simplicity
    // 0-250: rising, 250-500: falling, 500-750: falling, 750-1000: rising
    uint32_t modEnvelope;
    if (modPhase < 250) {
      modEnvelope = modPhase * 4;  // 0 → 1000
    } else if (modPhase < 500) {
      modEnvelope = 1000 - (modPhase - 250) * 4;  // 1000 → 0
    } else if (modPhase < 750) {
      modEnvelope = (750 - modPhase) * 4;  // 1000 → 0
    } else {
      modEnvelope = (modPhase - 750) * 4;  // 0 → 1000
    }

    // Apply modulation depth: base 50% ± depth%
    // base = 128 (50% of 255 for ESP8266, was 512 for 1023)
    // swing scales with duty cycle range: max swing = 127 (128-1 to 128+127)
    // So: swing = min(127, 128 * modDepth / 100)
    uint32_t swing = (127UL * modDepth) / 100UL;  // Max 127 to stay within 0-255
    uint32_t dutyCycle = 128 + (((int32_t)modEnvelope - 500) * swing) / 500;

    // Clamp to valid PWM range (0-255 for ESP8266)
    if (dutyCycle > 255) dutyCycle = 255;
    if ((int32_t)dutyCycle < 0) dutyCycle = 0;

    analogWrite(PROBE_OUTPUT, (uint16_t)dutyCycle);

    // Button control: B1 = decrease modulation freq, B2 = increase
    if (button1Pressed && millis() - lastModUpdate > 100) {
      button1Pressed = 0;
      if (modFreq > MOD_FREQ_MIN) modFreq -= 50;
      lastModUpdate = millis();
    }
    if (button2Pressed && millis() - lastModUpdate > 100) {
      button2Pressed = 0;
      if (modFreq < MOD_FREQ_MAX) modFreq += 50;
      lastModUpdate = millis();
    }

    // Display refresh (200 ms)
    if (now - lastDisplay >= 200UL) {
      lastDisplay = now;

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "AM MODULATOR");
      u8g2.drawHLine(0, 11, 128);

      char buf[24];
      snprintf(buf, sizeof(buf), "Carrier: %lu kHz", CARRIER_FREQ / 1000UL);
      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 24, buf);

      u8g2.setFont(u8g2_font_5x8_tf);
      snprintf(buf, sizeof(buf), "Mod: %lu Hz @ %u%%", modFreq, modDepth);
      u8g2.drawStr(0, 31, buf);

      displaySend();

      snprintf(buf, sizeof(buf), "%lu Hz, %u%%", modFreq, modDepth);
      updateWebData("AM Mod", buf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
    delay(2);
  }

  analogWrite(PROBE_OUTPUT, 0);
  digitalWrite(PROBE_OUTPUT, LOW);
}

// ============================================================================
// MODE OHMMETER
// ─────────────────────────────────────────────────────────────────────────────
// Circuit : GPIO14 (HIGH) → R4(330Ω) → pointe → R_inconnu → GND
//   - A0 lit V_pointe via le diviseur R5(330k)/R6(100k), ratio = (330k+100k)/100k = 4.3
//   - V_p  = adc_moy × ADC_SCALE × 4.3
//   - I_gpio = (3.3 - V_p) / 330      courant fourni par GPIO14
//   - I_div  = V_p / 430 000          courant absorbé par le diviseur (correction, RDIV = R5+R6)
//   - R = V_p / (I_gpio − I_div)
// Plage utile : ~10 Ω à ~10.8 kΩ  (Vp ≥ 3.2V → OL, limite théorique ~13kΩ mais lecture < 1 LSB ADC)
// ============================================================================
// Calibration interpolation : 4 points mesurés (optimisé pour IRAM)
static float ohm_calibrate(float measured) {
  static const float CALIB_TRUE[] = {1000.0f, 2200.0f, 4700.0f, 10000.0f};
  static const float CALIB_MEAS[] = {915.0f, 2200.0f, 5500.0f, 32000.0f};

  if (measured <= CALIB_MEAS[0])
    return measured * CALIB_TRUE[0] / CALIB_MEAS[0];
  if (measured >= CALIB_MEAS[3])
    return CALIB_TRUE[3];
  if (measured <= CALIB_MEAS[1]) {
    float frac = (measured - CALIB_MEAS[0]) / (CALIB_MEAS[1] - CALIB_MEAS[0]);
    return CALIB_TRUE[0] + frac * (CALIB_TRUE[1] - CALIB_TRUE[0]);
  }
  if (measured <= CALIB_MEAS[2]) {
    float frac = (measured - CALIB_MEAS[1]) / (CALIB_MEAS[2] - CALIB_MEAS[1]);
    return CALIB_TRUE[1] + frac * (CALIB_TRUE[2] - CALIB_TRUE[1]);
  }
  float frac = (measured - CALIB_MEAS[2]) / (CALIB_MEAS[3] - CALIB_MEAS[2]);
  return CALIB_TRUE[2] + frac * (CALIB_TRUE[3] - CALIB_TRUE[2]);
}

void mode_ohmmeter() {
  const float R4   = 330.0f;
  const float RDIV = 430000.0f;   // R5(330k) + R6(100k)
  const float VCC  = 3.3f;
  const float R_PARA = 1680.0f;   // Charge parasite (Ω)

  unsigned long lastRefresh = 0;

  // GPIO14 = OUTPUT HIGH — source de courant via R4
  pinMode(PROBE_OUTPUT, OUTPUT);
  digitalWrite(PROBE_OUTPUT, HIGH);
  delay(10);  // stabilisation initiale

  while (isMenuMode == 0) {

    // ─── Acquisition : moyenne 16 échantillons ────────────────────────────
    uint32_t sumADC = 0;
    for (uint8_t i = 0; i < 16; i++) {
      sumADC += analogRead(ADC_PIN);
      delayMicroseconds(300);
    }
    float adc = sumADC / 16.0f;

    // ─── Tension réelle à la pointe (V) ──────────────────────────────────
    float Vp = adc * ADC_SCALE * ADC_DIV_RATIO;

    // ─── Calcul de R_inconnu ─────────────────────────────────────────────
    float I_gpio = (VCC - Vp) / R4;
    float I_div  = Vp / RDIV;
    float I_r    = I_gpio - I_div;

    float  R_ohm  = 0.0f;
    uint8_t isOpen  = 0;
    uint8_t isShort = 0;

    if (Vp >= 3.2f || I_r <= 0.0f) {
      isOpen = 1;           // tension quasi-VCC ou courant nul → circuit ouvert
    } else {
      float R_raw = Vp / I_r;

      // 1. Compensation parasite
      if (R_raw >= R_PARA) {
        isOpen = 1;
      } else {
        float denom = R_PARA - R_raw;
        if (denom > 5.0f) {
          R_ohm = R_raw * R_PARA / denom;  // compensation parasite

          // 2. Calibration empirique (interpolation entre 4 points)
          R_ohm = ohm_calibrate(R_ohm);

          // 3. Détection court-circuit et ouverture
          if (R_ohm < 20.0f) {
            isShort = 1;    // fils ≈ 13 Ω → SHORT
          }
        } else {
          isOpen = 1;
        }
      }
    }

    // ─── Rafraîchissement affichage (150 ms) ─────────────────────────────
    if (millis() - lastRefresh >= 150) {
      lastRefresh = millis();

      char valBuf[22];
      char webBuf[22];

      if (isOpen) {
        strcpy(valBuf, "OL  >13kOhm");
        strcpy(webBuf, "OL (>13 kOhm)");
      } else if (isShort) {
        strcpy(valBuf, "< 8 Ohm");
        strcpy(webBuf, "SHORT (<8 Ohm)");
      } else if (R_ohm < 100.0f) {
        dtostrf(R_ohm, 5, 1, valBuf);
        strcat(valBuf, " Ohm");
        strcpy(webBuf, valBuf);
      } else if (R_ohm < 1000.0f) {
        dtostrf(R_ohm, 4, 0, valBuf);
        strcat(valBuf, " Ohm");
        strcpy(webBuf, valBuf);
      } else {
        float kv = R_ohm / 1000.0f;
        dtostrf(kv < 10.0f ? kv : kv, kv < 10.0f ? 4 : 4,
                kv < 10.0f ? 2 : 1, valBuf);
        strcat(valBuf, " kOhm");
        strcpy(webBuf, valBuf);
      }

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "OHMMETER");
      u8g2.drawHLine(0, 11, 128);
      u8g2.setFont(u8g2_font_9x15B_tf);
      // Centrage horizontal approximatif
      int16_t xpos = (128 - (int16_t)strlen(valBuf) * 9) / 2;
      if (xpos < 0) xpos = 0;
      u8g2.drawStr((uint8_t)xpos, 30, valBuf);
      displaySend();

      updateWebData("Ohmmeter", webBuf);
    }

    // ─── Sortie ───────────────────────────────────────────────────────────
    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  // Remettre GPIO14 en haute impédance
  pinMode(PROBE_OUTPUT, INPUT);
}

// ============================================================================
// NEW MODE IMPLEMENTATIONS (Groupe 0, 1, 3)
// ============================================================================

// 9. CAPACITANCE METER - Mesure capacité via RC time constant
//    Formule: C = τ / R, où τ = temps à atteindre 63.2% de VCC
//    Seuil ADC: ~206 counts ≈ 2.08V ≈ 63.2% × 3.3V
//    Résultat en µF: C = t_settle_ms / 0.33
void mode_capacitance() {
  const float R4_OHM = 330.0f;
  const float CALIBRATION = 0.33f;  // Convert ms to µF (τ/R where R=330Ω)
  const uint16_t THRESHOLD_ADC = 206;  // 63.2% of VCC ≈ 2.08V
  const uint32_t MAX_CHARGE_MS = 5000;  // Safety timeout: 5 seconds

  unsigned long lastRefresh = 0;
  unsigned long startTime = millis();

  // GPIO14 en OUTPUT HIGH - source courant via R4
  pinMode(PROBE_OUTPUT, OUTPUT);
  digitalWrite(PROBE_OUTPUT, HIGH);
  delay(10);

  while (isMenuMode == 0) {
    // Décharge complète + mesure du temps de charge
    static unsigned long lastMeasure = 0;

    if (millis() - lastMeasure >= 1000) {  // Mesure toutes les 1 seconde
      lastMeasure = millis();

      // Phase 1: Décharge (GPIO14=LOW pendant 50ms)
      digitalWrite(PROBE_OUTPUT, LOW);
      delay(50);

      // Phase 2: Charge (GPIO14=HIGH, mesurer le temps à atteindre seuil)
      digitalWrite(PROBE_OUTPUT, HIGH);
      uint32_t chargeStart = millis();
      uint32_t settleTime = 0;
      uint16_t finalADC = 0;
      unsigned long lastWebCheck = millis();

      while (millis() - chargeStart < MAX_CHARGE_MS) {
        uint16_t adc = analogRead(ADC_PIN);
        finalADC = adc;

        if (adc > THRESHOLD_ADC) {
          settleTime = millis() - chargeStart;
          break;
        }

        // Check for web mode change request every 50ms
        unsigned long now = millis();
        if (now - lastWebCheck >= 50) {
          lastWebCheck = now;
          webServer.handleClient();
          if (pendingWebMode >= 0) {
            isMenuMode = 1;
            return;
          }
        }

        delayMicroseconds(100);
        yield();
      }

      // Si n'a pas atteint le seuil = très grande capacité ou circuit ouvert
      if (settleTime == 0) {
        settleTime = MAX_CHARGE_MS;
      }

      // Calcul de la capacité (en µF)
      float capacitance_uF = (float)settleTime / CALIBRATION;

      // Affichage formaté
      char valBuf[24];
      char webBuf[24];

      if (settleTime >= MAX_CHARGE_MS) {
        strcpy(valBuf, "> 15 µF");
        strcpy(webBuf, "LARGE (>15 µF)");
      } else if (capacitance_uF < 0.001f) {
        strcpy(valBuf, "< 1 nF");
        strcpy(webBuf, "< 1 nF");
      } else if (capacitance_uF < 1.0f) {
        float nf = capacitance_uF * 1000.0f;
        dtostrf(nf, 5, 1, valBuf);
        strcat(valBuf, " nF");
        strcpy(webBuf, valBuf);
      } else if (capacitance_uF < 1000.0f) {
        dtostrf(capacitance_uF, 5, 2, valBuf);
        strcat(valBuf, " µF");
        strcpy(webBuf, valBuf);
      } else {
        float mf = capacitance_uF / 1000.0f;
        dtostrf(mf, 5, 1, valBuf);
        strcat(valBuf, " mF");
        strcpy(webBuf, valBuf);
      }

      // Affichage OLED (compact pour tenir dans 32px)
      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "CAPACITANCE METER");
      u8g2.drawHLine(0, 11, 128);

      // Ligne 2: Settle time (petit texte)
      char timeBuf[16];
      snprintf(timeBuf, sizeof(timeBuf), "t:%lums", (unsigned long)settleTime);
      u8g2.drawStr(0, 20, timeBuf);

      // Ligne 3: Valeur (police moyenne)
      u8g2.setFont(u8g2_font_6x12_tf);
      int16_t xpos = (128 - (int16_t)strlen(valBuf) * 6) / 2;
      if (xpos < 0) xpos = 0;
      u8g2.drawStr((uint8_t)xpos, 30, valBuf);
      displaySend();

      updateWebData("Capacitance", webBuf);
    }

    // Check for web mode change more frequently (every 100ms)
    if (millis() - lastMeasure >= 100) {
      webServer.handleClient();
      if (pendingWebMode >= 0) {
        isMenuMode = 1;
        break;
      }
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }

  // Remettre GPIO14 en haute impédance
  pinMode(PROBE_OUTPUT, INPUT);
}

// 10. PEAK VOLTAGE DETECTOR - Détecte MIN/MAX en temps réel
void mode_peakDetector() {
  uint16_t peakMin = 1023;
  uint16_t peakMax = 0;
  uint32_t peakMinMV = 0;
  uint32_t peakMaxMV = 0;
  unsigned long lastRefresh = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // Scan ADC en continu
    uint16_t adc = analogRead(ADC_PIN);
    if (adc < peakMin) peakMin = adc;
    if (adc > peakMax) peakMax = adc;

    peakMinMV = (uint32_t)peakMin * ADC_FULLSCALE_MV / 1023UL;
    peakMaxMV = (uint32_t)peakMax * ADC_FULLSCALE_MV / 1023UL;

    // Affichage (100ms)
    if (millis() - lastRefresh >= 100) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "PEAK DETECTOR");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_6x12_tf);
      char minBuf[16], maxBuf[16];
      snprintf(minBuf, sizeof(minBuf), "MIN: %lu mV", peakMinMV);
      snprintf(maxBuf, sizeof(maxBuf), "MAX: %lu mV", peakMaxMV);
      u8g2.drawStr(0, 24, minBuf);
      u8g2.drawStr(0, 32, maxBuf);
      displaySend();

      char webMsg[32];
      snprintf(webMsg, sizeof(webMsg), "MIN:%lu MAX:%lu mV", peakMinMV, peakMaxMV);
      updateWebData("Peak Detector", webMsg);
    }

    // BTN2 pour reset
    if (button2Pressed) {
      button2Pressed = 0;
      peakMin = 1023;
      peakMax = 0;
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 11. RMS VOLTAGE - Mesure tension RMS de signaux AC
void mode_rmsVoltage() {
  const uint32_t SAMPLE_COUNT = 256;
  const uint32_t SAMPLE_INTERVAL_US = 100;  // ~10 kHz sampling

  unsigned long lastRefresh = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // Acquérir N échantillons
    uint64_t sumSquares = 0;
    uint32_t sumRaw = 0;

    for (uint32_t i = 0; i < SAMPLE_COUNT; i++) {
      uint16_t adc = analogRead(ADC_PIN);
      sumRaw += adc;
      sumSquares += (uint64_t)adc * adc;
      delayMicroseconds(SAMPLE_INTERVAL_US);
    }

    uint32_t avgRaw = sumRaw / SAMPLE_COUNT;
    uint32_t rmsRaw = (uint32_t)sqrt((double)sumSquares / SAMPLE_COUNT);

    // Convertir en mV
    uint32_t avgMV = (uint32_t)avgRaw * ADC_FULLSCALE_MV / 1023UL;
    uint32_t rmsMV = (uint32_t)rmsRaw * ADC_FULLSCALE_MV / 1023UL;

    // Affichage
    if (millis() - lastRefresh >= 500) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "RMS VOLTAGE");
      u8g2.drawHLine(0, 11, 128);

      u8g2.setFont(u8g2_font_6x12_tf);
      char avgBuf[16], rmsBuf[16];
      snprintf(avgBuf, sizeof(avgBuf), "AVG: %lu mV", avgMV);
      snprintf(rmsBuf, sizeof(rmsBuf), "RMS: %lu mV", rmsMV);
      u8g2.drawStr(0, 24, avgBuf);
      u8g2.drawStr(0, 32, rmsBuf);
      displaySend();

      char webMsg[32];
      snprintf(webMsg, sizeof(webMsg), "AVG:%lu RMS:%lu mV", avgMV, rmsMV);
      updateWebData("RMS Voltage", webMsg);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 20. MANCHESTER DECODER - Décodeur protocol Manchester
//     Décode signal Manchester sur GPIO12
//     Manchester: chaque bit = 1 transition au milieu du bit time
//     HIGH→LOW = 1, LOW→HIGH = 0
void ICACHE_FLASH_ATTR mode_manchester() {
  const uint32_t ANALYSIS_TIME_MS = 300;
  const uint32_t MAX_BIT_TIME_US = 10000;

  // Phase 1: Détecter bit time via analyse des transitions
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x8_tf);
  u8g2.drawStr(0, 9, "MANCHESTER DECODER");
  u8g2.drawHLine(0, 11, 128);
  u8g2.drawStr(0, 20, "Detecting bit time...");
  displaySend();

  uint32_t t0 = millis();
  uint32_t bitTime = 0;
  uint8_t prevBit = (GPI >> 12) & 1;
  uint32_t lastEdge = micros();
  uint32_t edgeCount = 0;
  uint32_t edgeTimeSum = 0;

  // Mesurer edges pendant ANALYSIS_TIME_MS
  while (millis() - t0 < ANALYSIS_TIME_MS) {
    uint8_t curBit = (GPI >> 12) & 1;
    if (curBit != prevBit) {
      uint32_t now = micros();
      uint32_t edgeTime = now - lastEdge;
      if (edgeTime > 5 && edgeTime < MAX_BIT_TIME_US) {
        edgeTimeSum += edgeTime;
        edgeCount++;
        lastEdge = now;
      }
      prevBit = curBit;
    }
    delayMicroseconds(10);
  }

  if (edgeCount > 0) {
    bitTime = edgeTimeSum / edgeCount;  // Average edge spacing
  } else {
    bitTime = 100;  // Default 100µs
  }

  // Phase 2: Décoder bytes Manchester
  char byteBuffer[32];
  uint8_t byteIdx = 0;
  memset(byteBuffer, 0, sizeof(byteBuffer));
  unsigned long lastRefresh = 0;
  unsigned long startTime = millis();

  while (isMenuMode == 0) {
    // Attendre transition START
    prevBit = (GPI >> 12) & 1;
    uint32_t deadline = millis() + 500;  // 500ms timeout
    unsigned long lastWebCheck = millis();

    while (((GPI >> 12) & 1) == prevBit && millis() < deadline) {
      // Check for web mode change every 50ms during wait
      unsigned long now = millis();
      if (now - lastWebCheck >= 50) {
        lastWebCheck = now;
        webServer.handleClient();
        if (pendingWebMode >= 0) {
          isMenuMode = 1;
          return;
        }
      }
      delayMicroseconds(5);
    }

    if (millis() >= deadline) {
      // Timeout - pas de signal
      if (millis() - lastRefresh >= 300) {
        lastRefresh = millis();
        u8g2.clearBuffer();
        u8g2.setFont(u8g2_font_5x8_tf);
        u8g2.drawStr(0, 9, "MANCHESTER DECODER");
        u8g2.drawHLine(0, 11, 128);
        u8g2.drawStr(0, 20, "Waiting for signal...");
        char buf[24];
        snprintf(buf, sizeof(buf), "BitTime: %luµs", bitTime);
        u8g2.drawStr(0, 30, buf);
        displaySend();
      }

      if (checkExit()) { isMenuMode = 1; break; }
      delay(10);
      continue;
    }

    // Décoder 8 bits
    uint8_t byte = 0;
    uint32_t bitStart = micros();

    for (int i = 0; i < 8; i++) {
      // Attendre le centre du bit
      uint32_t targetTime = bitStart + (bitTime * (i + 1)) - (bitTime / 2);
      while (micros() < targetTime) { delayMicroseconds(2); }

      // Lire le bit
      uint8_t bit = (GPI >> 12) & 1;
      byte |= (bit << i);  // LSB first
    }

    // Stocker byte
    if (byteIdx < 31) {
      byteBuffer[byteIdx++] = byte;
    } else {
      // Shift buffer
      for (int j = 0; j < 30; j++) {
        byteBuffer[j] = byteBuffer[j + 1];
      }
      byteBuffer[30] = byte;
    }

    // Affichage (300ms)
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "MANCHESTER DECODER");
      u8g2.drawHLine(0, 11, 128);

      // Afficher bytes en HEX
      char hexBuf[40];
      strcpy(hexBuf, "Bytes: ");
      int displayCount = (byteIdx > 6) ? 6 : byteIdx;
      for (int j = byteIdx - displayCount; j < byteIdx; j++) {
        char b[4];
        snprintf(b, sizeof(b), "%02X ", byteBuffer[j]);
        strcat(hexBuf, b);
      }

      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 23, hexBuf);
      u8g2.setFont(u8g2_font_5x8_tf);
      snprintf(hexBuf, sizeof(hexBuf), "BitTime: %luµs | Count: %d", bitTime, byteIdx);
      u8g2.drawStr(0, 32, hexBuf);

      displaySend();

      char webMsg[32];
      snprintf(webMsg, sizeof(webMsg), "%d bytes @ %luµs", byteIdx, bitTime);
      updateWebData("Manchester", webMsg);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 21. DTMF DECODER - Détecteur de tonalités DTMF
void ICACHE_FLASH_ATTR mode_dtmf() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();
  unsigned long signalTimeout = 0;

  char detectedTones[16] = {0};
  int toneIdx = 0;

  // DTMF fréquences (Hz)
  // Lignes: 697, 770, 852, 941
  // Colonnes: 1209, 1336, 1477, 1633
  const int DTMF_ROWS[] = {697, 770, 852, 941};
  const int DTMF_COLS[] = {1209, 1336, 1477, 1633};
  const char DTMF_TABLE[4][4] = {
    {'1', '2', '3', 'A'},
    {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'},
    {'*', '0', '#', 'D'}
  };

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    // Acquisition 256 samples @ 100µs
    uint16_t samples[256];
    for (int i = 0; i < 256; i++) {
      samples[i] = analogRead(ADC_PIN);
      delayMicroseconds(100);
    }

    // Analyse de fréquence par zéro-crossings
    // Compter transitions ADC pour estimer fréquence dominante
    uint16_t midPoint = 512;
    int rowScore[4] = {0};
    int colScore[4] = {0};

    // Score simplifié: énergie dans certaines bandes
    // Détection par seuil de variance locale
    for (int i = 1; i < 255; i++) {
      int delta = samples[i] - samples[i-1];

      // Heuristique: grande variation = fréquence plus élevée
      if (delta > 30) {
        // Fréquence élevée (colonnes)
        if (delta > 60) colScore[3]++;  // ~1633 Hz
        else if (delta > 50) colScore[2]++; // ~1477 Hz
        else if (delta > 40) colScore[1]++; // ~1336 Hz
        else colScore[0]++; // ~1209 Hz
      } else if (delta < -30) {
        // Idem pour transitions négatives
        if (delta < -60) colScore[3]++;
        else if (delta < -50) colScore[2]++;
        else if (delta < -40) colScore[1]++;
        else colScore[0]++;
      }
    }

    // Score lignes (plus stables, plus basses fréquences)
    int variance = 0;
    for (int i = 0; i < 256; i++) {
      variance += (samples[i] - 512) * (samples[i] - 512);
    }
    variance /= 256;

    if (variance > 15000) {
      // Signal fort détecté
      if (variance > 25000) {
        rowScore[3] = 5;  // 941 Hz (fort signal)
        rowScore[2] = 4;  // 852 Hz
      } else {
        rowScore[1] = 5;  // 770 Hz
        rowScore[0] = 4;  // 697 Hz
      }
    }

    // Déterminer la meilleure combinaison row/col
    int bestRow = 0, bestCol = 0;
    int maxRowScore = 0, maxColScore = 0;

    for (int i = 0; i < 4; i++) {
      if (rowScore[i] > maxRowScore) {
        maxRowScore = rowScore[i];
        bestRow = i;
      }
      if (colScore[i] > maxColScore) {
        maxColScore = colScore[i];
        bestCol = i;
      }
    }

    // Valider détection (score minimum)
    if (maxRowScore > 0 && maxColScore > 0) {
      char tone = DTMF_TABLE[bestRow][bestCol];
      if (toneIdx > 0 && detectedTones[toneIdx-1] != tone) {
        // Nouvelle tonalité détectée
        if (toneIdx < 15) {
          detectedTones[toneIdx++] = tone;
        }
      } else if (toneIdx == 0) {
        detectedTones[toneIdx++] = tone;
      }
      signalTimeout = millis();
    }

    // Affichage (300ms)
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "DTMF DECODER");
      u8g2.drawHLine(0, 11, 128);

      char msgBuf[40];
      if (millis() - signalTimeout < 500) {
        // Signal actif
        strcpy(msgBuf, "Detected: ");
        for (int i = 0; i < toneIdx && i < 10; i++) {
          char ch[2];
          snprintf(ch, sizeof(ch), "%c", detectedTones[i]);
          strcat(msgBuf, ch);
        }
      } else {
        strcpy(msgBuf, "Waiting for tone...");
      }

      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 23, msgBuf);

      u8g2.setFont(u8g2_font_5x8_tf);
      snprintf(msgBuf, sizeof(msgBuf), "Count: %d", toneIdx);
      u8g2.drawStr(0, 32, msgBuf);

      displaySend();

      char webMsg[32];
      snprintf(webMsg, sizeof(webMsg), "%d tones detected", toneIdx);
      updateWebData("DTMF", webMsg);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 36. SQUARE WAVE DETECTOR - Analyseur de carré
void ICACHE_FLASH_ATTR mode_squareWaveDetect() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();

  // Stockage des mesures
  uint32_t highTimes[8] = {0};
  uint32_t lowTimes[8] = {0};
  int measureIdx = 0;
  uint32_t frequency = 0;
  float dutyCycle = 0.0f;
  uint32_t period = 0;

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    // Check for web mode change (can't interrupt pulseIn, but check between measurements)
    if (pendingWebMode >= 0) {
      isMenuMode = 1;
      break;
    }

    // Mesurer 8 cycles pour moyenne
    if (measureIdx < 8) {
      // Timeout: 1 seconde par mesure
      uint32_t highPulse = pulseIn(ADC_PIN, HIGH, 1000000UL);  // Timeout 1s en µs
      if (highPulse > 0) {
        highTimes[measureIdx] = highPulse;

        // Check for web mode change between pulses
        if (pendingWebMode >= 0) {
          isMenuMode = 1;
          break;
        }

        uint32_t lowPulse = pulseIn(ADC_PIN, LOW, 1000000UL);
        if (lowPulse > 0) {
          lowTimes[measureIdx] = lowPulse;
          measureIdx++;
        }
      }
    } else {
      // Calculer statistiques
      uint32_t avgHigh = 0, avgLow = 0;
      for (int i = 0; i < 8; i++) {
        avgHigh += highTimes[i];
        avgLow += lowTimes[i];
      }
      avgHigh /= 8;
      avgLow /= 8;
      period = avgHigh + avgLow;

      if (period > 0) {
        frequency = 1000000UL / period;  // Conversion µs → Hz
        dutyCycle = 100.0f * avgHigh / period;
      }
    }

    // Affichage (300ms)
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "SQUARE WAVE DETECT");
      u8g2.drawHLine(0, 11, 128);

      char msgBuf[40];
      if (measureIdx < 8) {
        snprintf(msgBuf, sizeof(msgBuf), "Measuring... %d/8", measureIdx);
        u8g2.setFont(u8g2_font_6x12_tf);
        u8g2.drawStr(0, 25, msgBuf);
      } else {
        // Afficher fréquence
        if (frequency > 1000) {
          snprintf(msgBuf, sizeof(msgBuf), "F: %lu.%lu kHz", frequency/1000, frequency%1000);
        } else {
          snprintf(msgBuf, sizeof(msgBuf), "F: %lu Hz", frequency);
        }
        u8g2.setFont(u8g2_font_6x12_tf);
        u8g2.drawStr(0, 23, msgBuf);

        // Afficher duty cycle et qualité sur même ligne
        snprintf(msgBuf, sizeof(msgBuf), "D:%.0f%%", dutyCycle);
        u8g2.setFont(u8g2_font_5x8_tf);
        u8g2.drawStr(0, 32, msgBuf);

        // Qualité du carré
        const char* quality;
        if (dutyCycle > 45.0f && dutyCycle < 55.0f) {
          quality = "OK";
        } else if (dutyCycle > 40.0f && dutyCycle < 60.0f) {
          quality = "~OK";
        } else {
          quality = "BAD";
        }
        u8g2.drawStr(45, 32, quality);
      }

      displaySend();

      // Web interface
      char webMsg[40];
      if (measureIdx < 8) {
        snprintf(webMsg, sizeof(webMsg), "Measuring %d/8", measureIdx);
      } else {
        snprintf(webMsg, sizeof(webMsg), "%lu Hz @ %.0f%%", frequency, dutyCycle);
      }
      updateWebData("Square Wave", webMsg);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 37. POTENTIOMETER LINEARITY TESTER
void ICACHE_FLASH_ATTR mode_potentiometer() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();

  uint16_t minVal = 1023, maxVal = 0;
  uint16_t currentVal = 0;
  bool collecting = true;

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    // Lire ADC en continu
    currentVal = analogRead(ADC_PIN);

    if (currentVal < minVal) minVal = currentVal;
    if (currentVal > maxVal) maxVal = currentVal;

    // Affichage (200ms)
    if (millis() - lastRefresh >= 200) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "POTENTIOMETER TEST");
      u8g2.drawHLine(0, 11, 128);

      // Afficher valeur courante
      char msgBuf[40];
      snprintf(msgBuf, sizeof(msgBuf), "Value: %d", currentVal);
      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 23, msgBuf);

      // Afficher plage
      u8g2.setFont(u8g2_font_5x8_tf);
      snprintf(msgBuf, sizeof(msgBuf), "Min: %d  Max: %d", minVal, maxVal);
      u8g2.drawStr(0, 32, msgBuf);

      displaySend();

      // Web interface
      snprintf(msgBuf, sizeof(msgBuf), "%d (%d-%d)", currentVal, minVal, maxVal);
      updateWebData("Potentiometer", msgBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 38. DEBOUNCE ANALYZER - Analyseur détaillé de debounce
void ICACHE_FLASH_ATTR mode_debounceAnalyzer() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();

  // Enregistrer transitions avec timestamps
  struct Transition {
    uint32_t time;
    int state;
  } transitions[64];
  int transIdx = 0;
  int lastState = analogRead(ADC_PIN) > 512 ? 1 : 0;

  uint32_t bounceTime = 0;
  int bounceCount = 0;
  unsigned long lastTransition = 0;

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    // Lire état signal
    int currentState = analogRead(ADC_PIN) > 512 ? 1 : 0;

    // Détecter transition
    if (currentState != lastState) {
      unsigned long now = millis();
      uint32_t timeSinceLastTrans = now - lastTransition;

      // Enregistrer si transition significative
      if (timeSinceLastTrans > 2) {  // Ignore les glitches < 2ms
        if (transIdx < 64) {
          transitions[transIdx].time = now - startTime;
          transitions[transIdx].state = currentState;
          transIdx++;

          // Déterminer si c'est un bounce
          if (transIdx > 1 && timeSinceLastTrans < 30) {
            bounceCount++;
            bounceTime = timeSinceLastTrans;
          }
        }
        lastTransition = now;
      }
      lastState = currentState;
    }

    // Affichage (300ms)
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "DEBOUNCE ANALYZER");
      u8g2.drawHLine(0, 11, 128);

      char msgBuf[40];
      if (transIdx > 0) {
        // Afficher nombre de transitions
        snprintf(msgBuf, sizeof(msgBuf), "Trans: %d", transIdx);
        u8g2.setFont(u8g2_font_6x12_tf);
        u8g2.drawStr(0, 23, msgBuf);

        // Afficher bounces détectés
        u8g2.setFont(u8g2_font_5x8_tf);
        snprintf(msgBuf, sizeof(msgBuf), "Bounces: %d", bounceCount);
        u8g2.drawStr(0, 32, msgBuf);

        if (bounceCount > 0) {
          snprintf(msgBuf, sizeof(msgBuf), "Max: %lu ms", bounceTime);
          u8g2.drawStr(65, 32, msgBuf);
        }
      } else {
        u8g2.setFont(u8g2_font_6x12_tf);
        u8g2.drawStr(0, 25, "Waiting...");
      }

      displaySend();

      // Web interface
      snprintf(msgBuf, sizeof(msgBuf), "%d trans, %d bounces", transIdx, bounceCount);
      updateWebData("Debounce", msgBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 39. LOGIC ANALYZER - Enregistreur logique
void ICACHE_FLASH_ATTR mode_logicAnalyzer() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();

  // Enregistrer transitions avec timing relatif
  struct LogicEdge {
    uint32_t relTime;  // Temps relatif depuis démarrage (ms)
    int state;         // 0 ou 1
  } edges[128];
  int edgeIdx = 0;

  int lastState = -1;  // Force première détection
  unsigned long lastEdgeTime = startTime;
  unsigned long recordingStart = startTime;

  // Premier échantillon
  lastState = analogRead(ADC_PIN) > 512 ? 1 : 0;
  if (edgeIdx < 128) {
    edges[edgeIdx].relTime = 0;
    edges[edgeIdx].state = lastState;
    edgeIdx++;
  }

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    // Lire état signal
    int currentState = analogRead(ADC_PIN) > 512 ? 1 : 0;

    // Détecter transition (avec anti-glitch 1ms)
    if (currentState != lastState) {
      unsigned long now = millis();
      if (now - lastEdgeTime > 1) {  // 1ms minimum entre transitions
        if (edgeIdx < 128) {
          edges[edgeIdx].relTime = now - recordingStart;
          edges[edgeIdx].state = currentState;
          edgeIdx++;
        }
        lastEdgeTime = now;
        lastState = currentState;
      }
    }

    // Affichage (300ms)
    if (millis() - lastRefresh >= 300) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "LOGIC ANALYZER");
      u8g2.drawHLine(0, 11, 128);

      char msgBuf[40];

      // Afficher nombre d'edges
      snprintf(msgBuf, sizeof(msgBuf), "Edges: %d", edgeIdx);
      u8g2.setFont(u8g2_font_6x12_tf);
      u8g2.drawStr(0, 23, msgBuf);

      // Afficher temps et dernière edge sur 2e ligne
      u8g2.setFont(u8g2_font_5x8_tf);
      if (edgeIdx > 0) {
        snprintf(msgBuf, sizeof(msgBuf), "T:%lums E:%d %d",
          millis() - recordingStart, edgeIdx, edges[edgeIdx-1].state);
      } else {
        snprintf(msgBuf, sizeof(msgBuf), "T:%lums", millis() - recordingStart);
      }
      u8g2.drawStr(0, 32, msgBuf);

      displaySend();

      // Web interface
      snprintf(msgBuf, sizeof(msgBuf), "%d edges @ %lums", edgeIdx, millis() - recordingStart);
      updateWebData("Logic Analyzer", msgBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// 40. SIGNAL INTEGRITY TESTER - Mesure rise/fall time
void ICACHE_FLASH_ATTR mode_signalIntegrity() {
  unsigned long startTime = millis();
  unsigned long lastRefresh = millis();

  uint32_t riseTime = 0, fallTime = 0;
  uint16_t overshoot = 0, undershoot = 0;
  int edgeCount = 0;
  int lastState = -1;

  // Paliers (10% et 90%)
  const uint16_t LOW_10 = 102;   // 10% de 1023
  const uint16_t HIGH_90 = 921;  // 90% de 1023
  const uint16_t MID = 512;      // Milieu

  while (isMenuMode == 0 && millis() - startTime < 30000UL) {
    int currentState = analogRead(ADC_PIN) > MID ? 1 : 0;

    // Détecter transition montante (0→1)
    if (currentState == 1 && lastState == 0) {
      // Mesurer temps pour passer de 10% à 90%
      uint32_t edgeStart = micros();
      uint16_t val = analogRead(ADC_PIN);
      unsigned long lastWebCheck = millis();

      // Attendre 10%
      while (val < LOW_10 && micros() - edgeStart < 1000000UL) {
        val = analogRead(ADC_PIN);

        // Check for web mode change every 50ms
        unsigned long now = millis();
        if (now - lastWebCheck >= 50) {
          lastWebCheck = now;
          if (pendingWebMode >= 0) {
            isMenuMode = 1;
            return;
          }
        }

        delayMicroseconds(10);
      }
      uint32_t t10 = micros() - edgeStart;

      // Attendre 90%
      while (val < HIGH_90 && micros() - edgeStart < 1000000UL) {
        val = analogRead(ADC_PIN);
        delayMicroseconds(10);
      }
      riseTime = micros() - edgeStart - t10;

      // Vérifier overshoot (signal dépasse 100%)
      uint16_t peak = val;
      for (int i = 0; i < 100; i++) {
        val = analogRead(ADC_PIN);
        if (val > peak) peak = val;
        delayMicroseconds(5);
      }
      if (peak > 1023) overshoot = peak - 1023;

      edgeCount++;
    }

    // Détecter transition descendante (1→0)
    if (currentState == 0 && lastState == 1) {
      // Mesurer temps pour descendre de 90% à 10%
      uint32_t edgeStart = micros();
      uint16_t val = analogRead(ADC_PIN);
      unsigned long lastWebCheck = millis();

      // Attendre 90%
      while (val > HIGH_90 && micros() - edgeStart < 1000000UL) {
        val = analogRead(ADC_PIN);

        // Check for web mode change every 50ms
        unsigned long now = millis();
        if (now - lastWebCheck >= 50) {
          lastWebCheck = now;
          if (pendingWebMode >= 0) {
            isMenuMode = 1;
            return;
          }
        }

        delayMicroseconds(10);
      }
      uint32_t t90 = micros() - edgeStart;

      // Attendre 10%
      while (val > LOW_10 && micros() - edgeStart < 1000000UL) {
        val = analogRead(ADC_PIN);

        // Check for web mode change every 50ms
        unsigned long now = millis();
        if (now - lastWebCheck >= 50) {
          lastWebCheck = now;
          if (pendingWebMode >= 0) {
            isMenuMode = 1;
            return;
          }
        }

        delayMicroseconds(10);
      }
      fallTime = micros() - edgeStart - t90;

      // Vérifier undershoot
      uint16_t valley = val;
      for (int i = 0; i < 100; i++) {
        val = analogRead(ADC_PIN);
        if (val < valley) valley = val;
        delayMicroseconds(5);
      }
      if (valley < 0) undershoot = 0 - valley;

      edgeCount++;
    }

    lastState = currentState;

    // Affichage (500ms)
    if (millis() - lastRefresh >= 500) {
      lastRefresh = millis();

      u8g2.clearBuffer();
      u8g2.setFont(u8g2_font_5x8_tf);
      u8g2.drawStr(0, 9, "SIGNAL INTEGRITY");
      u8g2.drawHLine(0, 11, 128);

      char msgBuf[40];
      if (edgeCount > 0) {
        // Afficher rise time
        snprintf(msgBuf, sizeof(msgBuf), "R:%luµs F:%luµs", riseTime, fallTime);
        u8g2.setFont(u8g2_font_5x8_tf);
        u8g2.drawStr(0, 23, msgBuf);

        // Qualité sur 2e ligne
        const char* edgeQuality = "Clean";
        if ((riseTime > 10000 || fallTime > 10000) || (overshoot > 100 || undershoot > 100)) {
          edgeQuality = "Slow/Noisy";
        }
        if (overshoot > 0 || undershoot > 0) {
          edgeQuality = "Overshoot!";
        }
        u8g2.drawStr(0, 32, edgeQuality);
      } else {
        u8g2.setFont(u8g2_font_6x12_tf);
        u8g2.drawStr(0, 25, "Waiting...");
      }

      displaySend();

      // Web interface
      snprintf(msgBuf, sizeof(msgBuf), "R:%luµs F:%luµs", riseTime, fallTime);
      updateWebData("Signal Integrity", msgBuf);
    }

    if (checkExit()) { isMenuMode = 1; break; }
    yield();
  }
}

// ============================================================================
// BUTTON INTERRUPT SERVICE ROUTINES
// ============================================================================

// ──────────────────────────────────────────────────────────────────────────────
// ISR boutons : détection appui court / appui long
//   - Falling edge (appui)   → mémorise l'heure de début
//   - Rising  edge (relâche) → calcule la durée
//       durée < LONG_PRESS_MS → buttonXPressed     = 1  (court)
//       durée ≥ LONG_PRESS_MS → buttonXLongPressed = 1  (long)
// ──────────────────────────────────────────────────────────────────────────────

ICACHE_RAM_ATTR void button1ISR() {
  static uint32_t lastTime = 0;
  static uint8_t lastState = 1;
  uint32_t now = millis();

  if (now - lastTime > BUTTON_DEBOUNCE_MS) {
    uint8_t currentState = digitalRead(BUTTON1_PIN);

    // Only process if state actually changed (not just noise)
    if (currentState != lastState) {
      lastTime = now;
      lastState = currentState;

      if (currentState == 0) {          // Falling edge : début d'appui
        button1PressTime = now;
        button1State = 0;
      } else {                          // Rising edge : relâchement
        button1State = 1;
        uint32_t held = now - button1PressTime;
        if (held >= LONG_PRESS_MS)
          button1LongPressed = 1;       // Appui long
        else if (held >= 20)            // Min press time to avoid noise
          button1Pressed = 1;           // Appui court
      }
    }
  }
}

ICACHE_RAM_ATTR void button2ISR() {
  static uint32_t lastTime = 0;
  static uint8_t lastState = 1;
  uint32_t now = millis();

  if (now - lastTime > BUTTON_DEBOUNCE_MS) {
    uint8_t currentState = digitalRead(BUTTON2_PIN);

    // Only process if state actually changed (not just noise)
    if (currentState != lastState) {
      lastTime = now;
      lastState = currentState;

      if (currentState == 0) {          // Falling edge : début d'appui
        button2PressTime = now;
        button2State = 0;
      } else {                          // Rising edge : relâchement
        button2State = 1;
        uint32_t held = now - button2PressTime;
        if (held >= LONG_PRESS_MS)
          button2LongPressed = 1;       // Appui long
        else if (held >= 20)            // Min press time to avoid noise
          button2Pressed = 1;           // Appui court
      }
    }
  }
}

ICACHE_RAM_ATTR void buttonOkISR() {
  static uint32_t lastTime = 0;
  static uint8_t lastState = 1;
  uint32_t now = millis();

  if (now - lastTime > BUTTON_DEBOUNCE_MS) {
    uint8_t currentState = digitalRead(BUTTON_OK);

    // Only process if state actually changed (not just noise)
    if (currentState != lastState) {
      lastTime = now;
      lastState = currentState;

      if (currentState == 1) {          // Rising edge : relachement
        uint32_t held = now - buttonOkPressTime;
        if (held >= LONG_PRESS_MS)      buttonOkLongPressed = 1;  // Appui long
        else if (held >= 20)            buttonOkPressed     = 1;  // Appui court
      } else {                          // Falling edge : début d'appui
        buttonOkPressTime = now;
      }
      buttonOkState = currentState;
    }
  }
}
