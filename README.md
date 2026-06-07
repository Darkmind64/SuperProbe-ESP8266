# SuperProbe ESP8266

Sonde de test électronique multi-fonction — adaptation moderne du Super Probe classique (PIC16F870) pour le **Heltec WiFi Kit 8** (ESP8266 + OLED 128×32 intégré).

**Version 3.2 — 47 modes actifs — navigation par groupes — favoris EEPROM — OTA WiFi**

---

## Matériel requis

### Carte principale
- **Heltec WiFi Kit 8** (ESP8266 @ 160 MHz + OLED SSD1306 128×32 intégré)
  - OLED sur I²C logiciel : GPIO4 (SDA) / GPIO5 (SCL) / GPIO16 (RST)

### Composants externes

#### Boutons (actifs bas, pull-up interne)
```
Button 1 (gauche) : GPIO0 (D3) → GND   mode précédent
Button OK (milieu) : GPIO1 (D11) → GND  lancer / confirmer
Button 2 (droite)  : GPIO2 (D4) → GND   mode suivant
Condensateur 100 nF conseillé en parallèle sur chaque bouton
```

#### Réseau sonde — entrée
```
Pointe de sonde
  ├─ R1 (10 kΩ) ──────────────────── GPIO12 (D6)  PROBE_INPUT
  ├─ Diodes BAT54 clamp 0V / 3,3V
  ├─ R2 (100 kΩ) ─────────────────── GPIO13 (D7)  PROBE_POWER_100K
  ├─ R3 (470 Ω) ──────────────────── GPIO15 (D8)  PROBE_POWER_470
  └─ Diviseur ADC :
       R5 (330 kΩ) + R6 (100 kΩ) → A0   plage 0–14,19 V
       (court-circuiter R5 pour plage 0–3,3 V directe)
```

#### Réseau sonde — sortie
```
GPIO14 (D5) → R4 (330 Ω) → pointe de sortie  PROBE_OUTPUT
GPIO16 (D0) → R (10 kΩ) ─────────────────────  PROBE_POWER_10K (sonde logique)
```

---

## Affectation des broches

| Fonction            | GPIO | Label | Direction | Notes |
|---------------------|------|-------|-----------|-------|
| OLED SDA (I²C SW)   | 4    | D2    | I/O       | Intégré à la carte |
| OLED SCL (I²C SW)   | 5    | D1    | I/O       | Intégré à la carte |
| OLED RST            | 16   | D0    | OUT       | Intégré à la carte |
| **PROBE_INPUT**     | 12   | D6    | IN        | Entrée signal, R1=10kΩ+clamp |
| **PROBE_OUTPUT**    | 14   | D5    | OUT       | Sortie signal, R4=330Ω |
| **PROBE_POWER_100K**| 13   | D7    | OUT/IN    | Charge 100kΩ / SCL I²C sniffer |
| **PROBE_POWER_470** | 15   | D8    | OUT       | 470Ω test diode/LED |
| **PROBE_POWER_10K** | 16   | D0    | OUT       | 10kΩ sonde logique |
| Button 1 (gauche)   | 0    | D3    | IN        | Actif bas — ⚠ pin de boot |
| Button OK (milieu)  | 1    | D11   | IN        | Actif bas |
| Button 2 (droite)   | 2    | D4    | IN        | Actif bas — ⚠ pin de boot |
| ADC                 | —    | A0    | IN        | 0–1 V pleine échelle |
| UART TX             | 1    | TX    | OUT       | Partagé avec Button OK |
| UART RX             | 3    | RX    | IN        | MIDI / RS-232 entrée |

> ⚠ GPIO0 et GPIO2 sont des pins de boot. Ne jamais les maintenir à LOW au démarrage.

---

## Paramètres ADC

| Constante            | Valeur     | Description |
|----------------------|-----------|-------------|
| `ADC_DIV_RATIO`      | 4,3       | R5(330kΩ) + R6(100kΩ) → ratio diviseur |
| `ADC_FULLSCALE_MV`   | 14 190 mV | 3 300 × 4,3 — pleine échelle |
| `R4_OHM`             | 330 Ω     | Résistance série sortie |
| `BUTTON_DEBOUNCE_MS` | 80 ms     | Fenêtre anti-rebond boutons |
| `LONG_PRESS_MS`      | 800 ms    | Durée appui long |

---

## Modes — vue d'ensemble (48 modes, 0–47)

### Groupe 0 — Mesure passive (0–12)
| #  | Nom               | Entrée           | Description |
|----|-------------------|------------------|-------------|
| 0  | Logic Probe       | GPIO12           | Détection HIGH / LOW / FLOAT |
| 1  | Voltmeter 15V     | A0 + diviseur    | 0–14,19 V (résolution ~14 mV) |
| 2  | Freq. Counter     | GPIO12           | 1 Hz – >100 kHz, 20 cycles moyennés |
| 3  | Event Counter     | GPIO12           | Comptage fronts montants, B2 = reset |
| 4  | Duty Cycle Meter  | GPIO12           | Fréquence + rapport cyclique % |
| 5  | Pulse Width       | GPIO12           | min / max / moyenne en µs |
| 6  | Oscilloscope      | A0               | 128 colonnes, déclenchement auto, base de temps auto |
| 7  | FFT Analyzer      | A0               | 1024 pts @ 248 kHz, 64 barres log 0–15 kHz, interpolation parabolique (~10 Hz précision) |
| 8  | Bar Graph         | A0               | Bargraphe auto-calibré en mV |
| 9  | Ohmmeter          | GPIO14 + A0      | ~20 Ω – 13 kΩ, compensation parasite + calibration 4 points |
| 10 | Capacitance Meter | GPIO14 + A0      | Mesure RC τ/R, 1 nF – 15 µF |
| 11 | Peak Detector     | A0               | MIN / MAX en mV, B2 = reset |
| 12 | RMS Voltage       | A0               | Moyenne + RMS sur 256 échantillons |

### Groupe 1 — Analyse protocoles (13–22)
| #  | Nom                | Entrée           | Description |
|----|--------------------|------------------|-------------|
| 13 | RS-232 Decoder     | GPIO12           | Auto-baud 300–115200, affichage hex/ASCII |
| 14 | RS-485 Decoder     | GPIO12           | Idem RS-232, via MAX485 |
| 15 | I2C Sniffer        | GPIO12+13        | Passif START/STOP/ACK/NAK + octets hex |
| 16 | 1-Wire Decoder     | GPIO12           | ROM scan + température DS18B20 |
| 17 | DMX512 Receiver    | GPIO3 (RX)       | 250 kbaud, 16 canaux / page, B2 = page suivante |
| 18 | MIDI Decoder       | GPIO3 (RX)       | 31250 baud, Note On/Off, CC, Program |
| 19 | NEC IR Decoder     | GPIO12           | Adresse + commande + repeat (TSOP4838) |
| 20 | Auto Detect        | GPIO12           | Détection automatique parmi 16 protocoles |
| 21 | Manchester Decoder | GPIO12           | Décodage Manchester, détection bit time auto |
| 22 | DTMF Decoder       | A0               | Détection tonalités 0–9 * # A–D |

### Groupe 2 — Génération signaux (23–30)
| #  | Nom              | Sortie  | Description |
|----|------------------|---------|-------------|
| 23 | Logic Pulser     | GPIO14  | Impulsions réglables 100 Hz – 100 kHz |
| 24 | Signal Gen.      | GPIO14  | Onde carrée fixe 1 kHz |
| 25 | Square Wave      | GPIO14  | Onde carrée B1/B2 : fréquence ajustable |
| 26 | PWM Generator    | GPIO14  | 1 kHz, B1/B2 : rapport cyclique 1–100% |
| 27 | Noise Gen.       | GPIO14  | PRBS pseudo-aléatoire (LFSR), 10 Hz / 100 Hz / 1 kHz |
| 28 | Chirp Generator  | GPIO14  | Sweep 100 Hz → 20 kHz en 10 s |
| 29 | Duty Sweep Gen.  | GPIO14  | 5 kHz, duty 0→100% en 10 s |
| 30 | AM Modulator     | GPIO14  | Porteuse 5 kHz, modulation 100–1000 Hz, B1/B2 = fréq |

### Groupe 3 — Test composants (31–41)
| #  | Nom                 | GPIO           | Description |
|----|---------------------|----------------|-------------|
| 31 | Diode Tester        | GPIO15 + A0    | Tension de seuil Vf en mV |
| 32 | LED Tester          | GPIO15 + A0    | Vf en mV (~20 mA via 470 Ω) |
| 33 | Continuity Test     | GPIO12 (INPUT_PULLUP) | CONNECTED / OPEN (bip visuel) |
| 35 | Open Drain Det.     | GPIO14 + A0    | Pull-up / Open drain / Short |
| 36 | Debounce Tester     | GPIO12         | Rebonds + settle time en ms |
| 37 | Square Wave Detect  | GPIO12         | Fréquence + duty + rise/fall time |
| 38 | Potentiometer Test  | A0             | Linéarité potentiomètre |
| 39 | Debounce Analyzer   | GPIO12         | Analyse détaillée rebonds |
| 40 | Logic Analyzer      | A0             | Enregistrement 128 transitions |
| 41 | Signal Integrity    | GPIO12         | Rise / fall time en µs |

### Groupe 4 — Sortie / Contrôle (42–44)
| #  | Nom          | GPIO    | Description |
|----|--------------|---------|-------------|
| 42 | Servo Output | GPIO14  | Impulsions 1000–2000 µs @ 50 Hz, B1/B2 = position |
| 43 | Servo Input  | GPIO12  | Mesure largeur d'impulsion servo en µs |
| 44 | Serial Gen.  | GPIO14  | RS-232 bit-banging, 300–115200 baud, B1/B2 = débit |

### Groupe 5 — Paramètres (45)
| #  | Nom      | Description |
|----|----------|-------------|
| 45 | Settings | Activer / désactiver WiFi et serveur web |

### Groupe 6 — Outils supplémentaires (46–47)
| #  | Nom              | GPIO             | Description |
|----|------------------|------------------|-------------|
| 46 | I2C Scanner      | GPIO12 (SDA) + GPIO13 (SCL) | Scan actif 0x01–0x77, affiche adresses trouvées, B2 = rescan |
| 47 | Logic Level      | GPIO12 + GPIO13 + A0 | Identifie la famille logique : 5V / 3,3V / 1,8V / Float / Open-Drain |

---

## Navigation

### Dans le menu
| Action              | Effet |
|---------------------|-------|
| B1 court            | Mode précédent **dans le groupe** |
| B2 court            | Mode suivant **dans le groupe** |
| B1 long (≥800 ms)   | Groupe précédent (saute au premier mode) |
| B2 long (≥800 ms)   | Groupe suivant (saute au premier mode) |
| OK court            | Lancer le mode affiché |
| OK long (≥800 ms)   | Ajouter / retirer le mode des **favoris** (★) |

### Dans un mode
| Action              | Effet |
|---------------------|-------|
| B1 / B2             | Action propre au mode (±valeur, reset…) |
| OK court ou long    | Quitter → retour menu |

### Groupes
| # | Nom         | Modes |
|---|-------------|-------|
| 0 | Mesure      | 0–12  |
| 1 | Protocoles  | 13–22 |
| 2 | Generation  | 23–30 |
| 3 | Test        | 31–41 |
| 4 | Controle    | 42–44 |
| 5 | Reglages    | 45    |
| 6 | Outils      | 46–47 |
| 7 | Favoris     | dynamique (max 8) |

> L'état (groupe + mode courant + favoris) est sauvegardé automatiquement en EEPROM à chaque lancement de mode.

---

## Installation

### 1. Arduino IDE — support ESP8266
1. Fichier → Préférences → URL de gestionnaire de cartes :
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
2. Outils → Gestionnaire de cartes → Rechercher **ESP8266** → Installer

### 2. Configuration de la carte
| Paramètre       | Valeur |
|-----------------|--------|
| Carte           | Generic ESP8266 Module |
| Fréquence CPU   | **160 MHz** ⭐ obligatoire pour le timing |
| Flash size      | 4MB (FS: 2MB OTA: 1MB) |
| Vitesse upload  | 460800 |

### 3. Bibliothèques requises
| Bibliothèque   | Source                        | Utilisation |
|----------------|-------------------------------|-------------|
| **U8g2**       | Gestionnaire de bibliothèques | Affichage OLED |
| **ArduinoOTA** | Incluse dans le core ESP8266  | Mise à jour OTA |
| **ESP8266mDNS**| Incluse dans le core ESP8266  | Découverte réseau (`superprobe.local`) |

> Aucune bibliothèque tierce au-delà d'U8g2. La FFT et le RS-232 bit-banging sont implémentés directement dans le firmware.

### 4. Compiler et uploader
```
1. Ouvrir SuperProbe/SuperProbe.ino
2. Vérifier (Ctrl+R) — doit compiler sans erreur
3. Connecter le Heltec via USB
4. Uploader (Ctrl+U)
```

---

## WiFi, interface web et OTA

Le firmware inclut un serveur web et la mise à jour OTA (Over-The-Air).

- **SSID / mot de passe** : à configurer dans le code (lignes `WIFI_SSID` / `WIFI_PASS`)
- **IP** : affichée sur l'OLED au démarrage si connexion réussie
- **Interface web** : `http://<ip>` ou `http://superprobe.local` — affiche le mode actif, permet de changer de mode
- **Activation** : Mode 45 (Settings) → activer/désactiver WiFi et serveur
- **OTA Arduino IDE** : `Outils → Port → superprobe at superprobe.local` puis Upload normal — sans mot de passe, sans câble USB
- **OLED pendant OTA** : barre de progression + pourcentage affichés en temps réel

> WiFi et serveur web peuvent être désactivés (Mode 45) pour économiser de l'énergie.  
> L'OTA reste fonctionnel dès que le WiFi est connecté, même si le serveur web est désactivé.

---

## Dépannage

| Symptôme | Vérification |
|----------|-------------|
| OLED muet | Câblage GPIO4/5/16, bibliothèque U8g2, adresse I²C 0x3C |
| Boutons inactifs | Câbler vers GND, vérifier GPIO0/2 pas à LOW au démarrage |
| Fréquence erratique | Signal >50 mV crête-crête, câble <1 m, 100 nF sur l'entrée |
| ADC instable | 10 µF entre A0 et GND, câble blindé, GND commun |
| Compilation échoue | Vérifier support ESP8266 + bibliothèque U8g2, redémarrer IDE |
| Upload échoue | Réduire vitesse à 115200, vérifier port COM, câble USB data |
| Servo ne bouge pas | Signal TTL 3,3V requis — alimentation servo externe 5V séparée |

---

## Notes techniques importantes

- **analogWrite() sur ESP8266** : plage 0–255 (pas 0–1023)
- **Servo Output** : utilise `digitalWrite()` + `delayMicroseconds()` (analogWrite à 50 Hz non fonctionnel)
- **Serial Gen.** : bit-banging RS-232 sur GPIO14 (pas sur TX/GPIO1 qui est le bouton OK)
- **FFT** : ADC rapide via SDK NONOS (~248 kHz), N=1024 pts, résolution ~242 Hz/bin, interpolation parabolique pour précision sub-bin
- **Ohmmètre** : double correction — compensation parasite R_PARA=1680 Ω + table de calibration 4 points (±3% sur 20 Ω–10 kΩ)
- **Continuity** : `INPUT_PULLUP` sur GPIO12, pull-up interne ~50 kΩ gagne sur le réseau R5/R6 (~430 kΩ) → lecture LOW = conducteur
- **Fréquencemètre** : 20 cycles `pulseIn()` moyennés, HIGH et LOW mesurés sans `yield()` entre eux
- **OTA** : port UDP 8266 (ESP8266), mDNS `superprobe.local`, sans mot de passe, OLED actif pendant la mise à jour
- **RAM** : BSS ~43 KB / 80 KB (53 %) — `modeNames` en PROGMEM, HTML en PROGMEM, buffers web en `static`

---

## Références

- **Super Probe original** : https://www.talkingelectronics.com/projects/SuperProbeMkII/
- **Heltec WiFi Kit 8** : https://heltec.org/project/wifi-kit-8/
- **ESP8266 Arduino Core** : https://github.com/esp8266/Arduino
- **U8g2** : https://github.com/olikraus/u8g2

---

## Fichiers du projet

| Fichier | Description |
|---------|-------------|
| `SuperProbe/SuperProbe.ino` | Firmware principal (fichier unique) |
| `README.md` | Ce fichier — vue d'ensemble et référence |
| `QUICKSTART.md` | Installation et premier démarrage (5 min) |
| `MODES_IMPLEMENTED.md` | Détail technique de chaque mode |
| `SCHEMATIC.md` | Schéma, BOM, connexions |
| `OTA_UPDATE.md` | Mise à jour firmware via WiFi |
| `SuperProbe_schematic_v1.2.svg` | Schéma au format SVG |
