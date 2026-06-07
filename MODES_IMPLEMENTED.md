# SuperProbe ESP8266 — Référence des modes

**Version 3.2 — 2026-06-07 — 47 modes actifs (0–47, index 34 réservé)**

---

## Tableau complet

| #  | Nom affiché         | GPIO principaux              | Button 1         | Button 2          | Affichage OLED |
|----|---------------------|------------------------------|------------------|-------------------|----------------|
|  0 | Logic Probe         | GPIO12, GPIO16               | —                | —                 | HIGH / LOW / FLOAT |
|  1 | Voltmeter 15V       | A0 (div. R5/R6)              | —                | —                 | Tension en V (3 déc.) |
|  2 | Freq. Counter       | GPIO12                       | —                | —                 | Hz / kHz |
|  3 | Event Counter       | GPIO12                       | —                | Reset compteur    | Nombre de fronts |
|  4 | Duty Cycle Meter    | GPIO12                       | —                | —                 | Hz + duty % |
|  5 | Pulse Width         | GPIO12                       | —                | Reset min/max     | min / max / avg µs |
|  6 | Oscilloscope        | A0                           | —                | —                 | Trace 128 pts + V |
|  7 | FFT Analyzer        | A0                           | —                | —                 | 1024 pts @ 248 kHz, 64 barres log 0–15 kHz, interpolation parabolique |
|  8 | Bar Graph           | A0                           | —                | Reset max         | Bargraphe + mV |
|  9 | Ohmmeter            | GPIO14 + A0                  | —                | —                 | 20 Ω–13 kΩ, compensation parasite + calibration 4 points, précision ±3% |
| 10 | Capacitance Meter   | GPIO13 + A0                  | —                | —                 | Capacité en nF / µF |
| 11 | Peak Detector       | A0                           | —                | Reset min/max     | MIN / MAX en mV |
| 12 | RMS Voltage         | A0                           | —                | —                 | Moy. + RMS en mV |
| 13 | RS-232 Decoder      | GPIO12                       | —                | Effacer buffer    | Hex + ASCII défilant |
| 14 | RS-485 Decoder      | GPIO12                       | —                | Effacer buffer    | Hex + ASCII défilant |
| 15 | I2C Sniffer         | GPIO12 (SDA) + GPIO13 (SCL)  | —                | Effacer buffer    | S/P/Addr/Data/ACK |
| 16 | 1-Wire Decoder      | GPIO12                       | —                | Re-scan ROM       | Temp. DS18B20 / ROM |
| 17 | DMX512 Receiver     | GPIO3 (RX)                   | —                | Page suivante     | 16 canaux / page |
| 18 | MIDI Decoder        | GPIO3 (RX)                   | —                | —                 | Canal, note, vélocité |
| 19 | NEC IR Decoder      | GPIO12                       | —                | —                 | Addr + Cmd + repeat |
| 20 | Auto Detect         | GPIO12                       | —                | Re-détecter       | Protocole détecté |
| 21 | Manchester Decoder  | GPIO12                       | —                | —                 | Données décodées |
| 22 | DTMF Decoder        | A0                           | —                | —                 | Chiffre / symbole |
| 23 | Logic Pulser        | GPIO14                       | ↓ fréquence      | ↑ fréquence       | Fréquence en Hz |
| 24 | Signal Gen.         | GPIO14                       | —                | —                 | "1 kHz square" |
| 25 | Square Wave         | GPIO14                       | ↓ fréquence      | ↑ fréquence       | Hz |
| 26 | PWM Generator       | GPIO14                       | ↓ duty           | ↑ duty            | 1 kHz + duty % |
| 27 | Noise Gen.          | GPIO14                       | ↓ vitesse        | ↑ vitesse         | 10 / 100 / 1000 Hz |
| 28 | Chirp Generator     | GPIO14                       | —                | —                 | Sweep 100 Hz→20 kHz |
| 29 | Duty Sweep Gen.     | GPIO14                       | —                | —                 | Duty 0→100% @5 kHz |
| 30 | AM Modulator        | GPIO14                       | ↓ fréq. mod.     | ↑ fréq. mod.      | Porteuse 5 kHz + Hz mod |
| 31 | Diode Tester        | GPIO15 + A0                  | —                | —                 | Vf en mV |
| 32 | LED Tester          | GPIO15 + A0                  | —                | —                 | Vf en mV |
| 33 | Continuity Test     | GPIO12 (INPUT_PULLUP)        | —                | —                 | CONNECTED / OPEN |
| 34 | *(réservé)*         | —                            | —                | —                 | *(mode supprimé)* |
| 35 | Open Drain Det.     | GPIO14 + A0                  | —                | —                 | Pull-up / Open drain / Short |
| 36 | Debounce Tester     | GPIO12                       | —                | Reset             | Rebonds + settle ms |
| 37 | Square Wave Detect  | GPIO12                       | —                | —                 | Hz + duty + rise/fall µs |
| 38 | Potentiometer Test  | A0                           | —                | —                 | Linéarité + % |
| 39 | Debounce Analyzer   | GPIO12                       | —                | Reset             | Analyse détaillée rebonds |
| 40 | Logic Analyzer      | A0                           | —                | —                 | 128 transitions |
| 41 | Signal Integrity    | GPIO12                       | —                | —                 | Rise / fall time en µs |
| 42 | Servo Output        | GPIO14                       | ↓ position       | ↑ position        | Largeur en µs (1000–2000) |
| 43 | Servo Input         | GPIO12                       | —                | —                 | Largeur mesurée en µs |
| 44 | Serial Gen.         | GPIO14                       | ↓ débit          | ↑ débit           | Baud rate actuel |
| 45 | Settings            | —                            | —                | Basculer WiFi     | État WiFi + IP |
| 46 | I2C Scanner         | GPIO12 (SDA) + GPIO13 (SCL)  | —                | Rescan            | Adresses hex trouvées |
| 47 | Logic Level         | GPIO12 + GPIO13 + A0         | —                | —                 | 5V / 3.3V / 1.8V / Float |

---

## Détail par groupe

---

### Groupe 0 — Mesure passive (modes 0–12)

#### Mode 0 — Logic Probe
- **Entrée** : GPIO12 (via R1 10kΩ + clamp BAT54)
- **Pull-up 10kΩ** : GPIO16 actif pour détecter FLOAT
- **Seuils** : HIGH > 2,0 V · LOW < 0,8 V · FLOAT entre les deux
- **Affichage** : `HIGH`, `LOW`, `FLOAT` + compteur d'impulsions

#### Mode 1 — Voltmeter 15V
- **Entrée** : A0 via diviseur R5 (330kΩ) + R6 (100kΩ), ratio 4,3
- **Plage** : 0–14,19 V (résolution ~14 mV)
- **Formule** : `V = adc_mv × 4.3`
- **Affichage** : tension avec 3 décimales

#### Mode 2 — Freq. Counter
- **Entrée** : GPIO12
- **Méthode** : 20 cycles `pulseIn(HIGH)` + `pulseIn(LOW)` consécutifs (sans `yield()` entre eux), moyenne sur les cycles valides
- **Plage** : 1 Hz – >100 kHz
- **Affichage** : Hz ou kHz

#### Mode 3 — Event Counter
- **Entrée** : GPIO12 (front montant)
- **B2** : remise à zéro du compteur
- **Affichage** : nombre de fronts accumulés

#### Mode 4 — Duty Cycle Meter
- **Entrée** : GPIO12
- **Méthode** : `pulseIn(HIGH)` + `pulseIn(LOW)` atomiques (comme le fréquencemètre)
- **Affichage** : fréquence en Hz + rapport cyclique en %

#### Mode 5 — Pulse Width
- **Entrée** : GPIO12
- **Méthode** : `pulseIn(HIGH)` — mesure de la largeur de l'impulsion HIGH
- **Affichage** : min / max / moyenne en µs · B2 = reset min/max

#### Mode 6 — Oscilloscope
- **Entrée** : A0 (`analogRead()`)
- **Résolution** : 128 colonnes × 32 lignes
- **Déclenchement** : front montant automatique
- **Base de temps** : automatique selon la fréquence détectée
- **Affichage** : trace + Vmin / Vmax en mV

#### Mode 7 — FFT Analyzer *(nouveau v3.0)*
- **Entrée** : A0 via `system_adc_read()` (~5 µs/échantillon)
- **Algorithme** : Cooley-Tukey FFT (512 points, O(N log N))
- **Fréquence d'échantillonnage** : 30 kHz (période 33 µs, busy-wait)
- **Résolution spectrale** : 30000/512 ≈ 58,6 Hz/bin
- **Affichage** :
  - 64 barres sur axe logarithmique 0–15 kHz
  - Hauteur max auto-calibrée (pic hors DC)
  - Fréquence fondamentale affichée
  - `FFT log 15kHz` + `Fund: XXXX Hz`
- **Précautions** :
  - Suppression DC : soustraction de la moyenne réelle des 512 échantillons
  - Fenêtre de Hamming appliquée avant FFT
  - Barre DC (bin 0) toujours mise à zéro
  - `yield()` entre chaque étage papillon (WDT)

#### Mode 8 — Bar Graph
- **Entrée** : A0
- **Auto-calibration** : pleine échelle = max observé
- **B2** : reset de l'échelle maximale
- **Affichage** : bargraphe 120 px + valeur en mV

#### Mode 9 — Ohmmeter
- **Méthode** : pont résistif GPIO14 (R4 = 330 Ω) → sonde → A0
- **Formule** : `R_DUT = R4 × V_A0 / (V_GPIO14 − V_A0)`
- **Plage** : ~10 Ω – 430 kΩ
- **Affichage** : Ω ou kΩ

#### Mode 10 — Capacitance Meter
- **Méthode** : charge RC — GPIO13 OUTPUT HIGH via R2 (100kΩ), GPIO12 surveille le seuil ~2,6 V
- **Formule** : `C = τ / R2` avec `τ = temps pour atteindre le seuil`
- **Plage** : 1 nF – 15 µF
- **Affichage** : nF ou µF

#### Mode 11 — Peak Detector
- **Entrée** : A0
- **B2** : reset min/max
- **Affichage** : MIN / MAX en mV

#### Mode 12 — RMS Voltage
- **Entrée** : A0 (256 échantillons)
- **Calcul** : moyenne et RMS vrais
- **Affichage** : Moy. + RMS en mV

---

### Groupe 1 — Analyse protocoles (modes 13–22)

#### Mode 13 — RS-232 Decoder
- **Entrée** : GPIO12 (via R1 10kΩ)
- **Auto-baud** : 300 / 600 / 1200 / 2400 / 4800 / 9600 / 19200 / 38400 / 57600 / 115200
- **Décodage** : bit-banging software, affichage hex + ASCII
- **B2** : effacer le buffer

#### Mode 14 — RS-485 Decoder
- **Identique au mode 13** — destiné à un MAX485 externe
- **Entrée** : GPIO12

#### Mode 15 — I2C Sniffer
- **Entrée** : GPIO12 (SDA) + GPIO13 (SCL) — passif, haute impédance
- **Décodage** : START · STOP · adresse 7 bits · données · ACK/NAK
- **B2** : effacer le buffer

#### Mode 16 — 1-Wire Decoder
- **Entrée** : GPIO12
- **Fonctions** : scan ROM, lecture température DS18B20
- **B2** : relancer le scan ROM

#### Mode 17 — DMX512 Receiver
- **Entrée** : GPIO3 (RX hardware UART — 250 kbaud)
- **Affichage** : 16 canaux par page, valeur 0–255
- **B2** : page suivante

#### Mode 18 — MIDI Decoder
- **Entrée** : GPIO3 (RX hardware UART — 31250 baud)
- **Décodage** : Note On / Note Off / Control Change / Program Change
- **Affichage** : canal, note, vélocité

#### Mode 19 — NEC IR Decoder
- **Entrée** : GPIO12 (TSOP4838 ou équivalent)
- **Décodage** : adresse + commande NEC, détection repeat
- **Affichage** : `A:XX C:XX` + `OK` / `REPEAT`

#### Mode 20 — Auto Detect
- **Entrée** : GPIO12
- **Détection** : 16 protocoles (UART, I²C, 1-Wire, SPI, CAN, PWM, RS-232…)
- **B2** : relancer la détection

#### Mode 21 — Manchester Decoder
- **Entrée** : GPIO12
- **Auto-détection** : bit time
- **Décodage** : Manchester (IEEE 802.3 ou Thomas)

#### Mode 22 — DTMF Decoder
- **Entrée** : A0 (signal audio)
- **Algorithme** : détection Goertzel sur les 8 fréquences DTMF
- **Affichage** : chiffre ou symbole détecté (0–9, *, #, A–D)

---

### Groupe 2 — Génération signaux (modes 23–30)

#### Mode 23 — Logic Pulser
- **Sortie** : GPIO14 (via R4 330 Ω)
- **Fréquence** : 100 Hz – 100 kHz (B1/B2)
- **Génération** : `analogWrite()` (plage 0–255 sur ESP8266, 50% duty)

#### Mode 24 — Signal Gen.
- **Sortie** : GPIO14
- **Signal fixe** : onde carrée 1 kHz

#### Mode 25 — Square Wave
- **Sortie** : GPIO14
- **Fréquence** : ajustable B1/B2 (pas × 1 Hz ou × 100 Hz selon plage)

#### Mode 26 — PWM Generator
- **Sortie** : GPIO14
- **Fréquence fixe** : 1 kHz
- **Rapport cyclique** : 1–100 % (B1/B2, pas 1%)
- **Note** : `analogWrite()` plage 0–255 sur ESP8266

#### Mode 27 — Noise Gen.
- **Sortie** : GPIO14
- **Algorithme** : PRBS (LFSR 16 bits)
- **Vitesse** : 10 / 100 / 1000 Hz (B1/B2)

#### Mode 28 — Chirp Generator
- **Sortie** : GPIO14
- **Sweep** : 100 Hz → 20 kHz en 10 s (linéaire), puis repart

#### Mode 29 — Duty Sweep Gen.
- **Sortie** : GPIO14
- **Signal** : 5 kHz, duty 0% → 100% en 10 s, puis repart

#### Mode 30 — AM Modulator
- **Sortie** : GPIO14
- **Porteuse** : 5 kHz (onde carrée)
- **Modulation** : 100–1000 Hz (B1/B2)
- **Formule timing** : `modPhase = (now * modFreq / 1000) % 1000`

---

### Groupe 3 — Test composants (modes 31–41)

#### Mode 31 — Diode Tester
- **Circuit** : GPIO15 → D3 (BAT54) → R3 (470 Ω) → sonde → DUT → GND
- **Mesure** : tension sur A0 = Vf du DUT
- **Affichage** : Vf en mV

#### Mode 32 — LED Tester
- **Identique au mode 31** — courant de test ~20 mA via 470 Ω
- **Note** : LEDs bleues / blanches (Vf > 3 V) saturation possible

#### Mode 33 — Continuity Test
- **Circuit** : GPIO14 → R4 (330 Ω) → sonde → DUT → GND, lecture A0
- **Seuil** : < 50 Ω → CONNECTED (buzzer logiciel optionnel)
- **Affichage** : CONNECTED / OPEN

#### Mode 34 — Leakage Detector
- **Circuit** : GPIO14 + GPIO13 + A0
- **Mesure** : courant de fuite en µA via pont de haute impédance

#### Mode 35 — Open Drain Det.
- **Circuit** : GPIO14 → R4 (330 Ω) → sonde → A0
- **Détection** : Pull-up actif / Open drain / Court-circuit
- **Affichage** : état + tension en mV

#### Mode 36 — Debounce Tester
- **Entrée** : GPIO12 (polling rapide)
- **Mesure** : nombre de rebonds + settle time en ms
- **B2** : remise à zéro

#### Mode 37 — Square Wave Detect
- **Entrée** : GPIO12
- **Mesure** : fréquence + duty cycle + temps de montée / descente en µs

#### Mode 38 — Potentiometer Test
- **Entrée** : A0
- **Affichage** : pourcentage + indication de linéarité

#### Mode 39 — Debounce Analyzer
- **Entrée** : GPIO12
- **Analyse détaillée** : durée de chaque rebond, histogramme
- **B2** : remise à zéro

#### Mode 40 — Logic Analyzer
- **Entrée** : A0 (seuil numérique)
- **Enregistrement** : 128 transitions avec horodatage

#### Mode 41 — Signal Integrity
- **Entrée** : GPIO12
- **Mesure** : temps de montée / descente en µs (seuils 10–90%)

---

### Groupe 4 — Sortie / Contrôle (modes 42–44)

#### Mode 42 — Servo Output
- **Sortie** : GPIO14 (via R4 330 Ω)
- **Méthode** : `digitalWrite()` + `delayMicroseconds()` (**pas** `analogWrite()`)
- **Période** : 20 ms (50 Hz)
- **Largeur d'impulsion** : 1000–2000 µs (B1/B2, pas 10 µs)
- **Centre** : 1500 µs au démarrage
- **Note** : alimentation servo 5V séparée obligatoire

#### Mode 43 — Servo Input
- **Entrée** : GPIO12
- **Méthode** : `pulseIn(HIGH, 25000)` — mesure la largeur de l'impulsion
- **Affichage** : largeur en µs + position estimée en degrés

#### Mode 44 — Serial Gen.
- **Sortie** : GPIO14 (via R4 330 Ω) — **pas** GPIO1/TX
- **Méthode** : bit-banging RS-232 software
- **Débits** : 300 / 600 / 1200 / 2400 / 4800 / 9600 / 19200 / 38400 / 57600 / 115200 baud (B1/B2)
- **Trame** : 8N1, IDLE = HIGH (logique TTL positive)
- **Contenu** : séquence ASCII répétée (`Hello SuperProbe 0x55 0xAA…`)

---

### Groupe 5 — Paramètres (mode 45)

#### Mode 45 — Settings
- **Fonction** : activation / désactivation du WiFi et du serveur web
- **B2** : basculer WiFi on/off
- **Affichage** : état WiFi + adresse IP si connecté

---

## Notes d'implémentation importantes

| Sujet | Détail |
|-------|--------|
| `analogWrite()` ESP8266 | Plage **0–255** (pas 0–1023) |
| Servo (mode 42) | `digitalWrite()` + `delayMicroseconds()` — `analogWrite()` @ 50 Hz non fonctionnel |
| RS-232 bit-banging (mode 44) | Sortie sur **GPIO14** (pointe de sortie), pas GPIO1 (bouton OK / UART TX) |
| FFT (mode 7) | `system_adc_read()` pour atteindre 30 kHz ; `analogRead()` trop lent (~100 µs) |
| Fréquencemètre (modes 2, 4, 5) | Paires `pulseIn(HIGH)` + `pulseIn(LOW)` **atomiques** — pas de `yield()` entre les deux |
| AM Modulator (mode 30) | Formule corrigée : `(now * modFreq / 1000) % 1000` |
| WDT FFT | `yield()` entre chaque étage papillon pour ne pas déclencher le watchdog |
| GPIO14 / GPIO15 par défaut | `INPUT` (haute impédance) — configurés en `OUTPUT` uniquement dans leur mode propre |
| Boot pins | GPIO0 (B1) et GPIO2 (B2) — ne jamais maintenir LOW à la mise sous tension |

---

---

### Groupe 6 — Outils supplémentaires (modes 46–47)

#### Mode 46 — I2C Scanner
- **Entrées** : GPIO12 (SDA) + GPIO13 (SCL) — bus I²C actif via bibliothèque Wire
- **Méthode** : `Wire.begin(12, 13)` puis scan séquentiel 0x01–0x77 par `beginTransmission` + `endTransmission`
- **Détection** : adresse présente si `endTransmission()` retourne 0 (ACK)
- **Fréquence bus** : 100 kHz standard
- **Affichage** : nombre de dispositifs + adresses en hexadécimal sur 2 lignes (5 max par ligne)
- **B2** : relancer un scan complet
- **Cleanup** : `Wire.end()` + GPIO12/13 remis en `INPUT` à la sortie du mode

#### Mode 47 — Logic Level Identifier
- **Entrées** : A0 (tension via diviseur R5/R6 × 4,3) + GPIO13 (pull-down test 100kΩ)
- **Méthode** :
  1. Mesure V_base (16 échantillons, toutes sondes en haute-Z)
  2. Applique pull-down 100kΩ (GPIO13 = OUTPUT LOW, 3 ms de stabilisation)
  3. Mesure V_pd (8 échantillons)
  4. Calcule `delta = V_base - V_pd` — grande chute = signal flottant
- **Classification** :

  | Condition | Résultat affiché |
  |-----------|-----------------|
  | `delta > 800 mV` + V_base > 2500 mV | `Open-Drain?` |
  | `delta > 800 mV` | `FLOAT` |
  | V_base > 4500 mV | `5V CMOS HIGH` |
  | V_base > 3500 mV | `5V TTL HIGH` |
  | V_base > 2700 mV | `3.3V CMOS HIGH` |
  | V_base > 1500 mV | `1.8V HIGH` |
  | V_base > 400 mV | `MID invalid level` |
  | V_base ≤ 400 mV | `LOW 0V / GND` |

- **Affichage** : titre + résultat centré (police 7×13B) + détail + tension en V

---

**SuperProbe ESP8266 v3.1 — 48 modes — Documentation de référence**
