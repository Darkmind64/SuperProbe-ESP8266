# SuperProbe ESP8266 — Démarrage rapide (5 minutes)

## Ce qu'il vous faut

1. **Heltec WiFi Kit 8** (~20 €) — ESP8266 + OLED 128×32 intégré
2. **Câble USB-C** (fourni avec la carte)
3. **2 boutons poussoir** 6×6×7 mm
4. **Résistances** : 10 kΩ, 100 kΩ, 470 Ω, 330 Ω
5. **Condensateurs** : 100 nF, 10 µF
6. **3 diodes BAT54** (protection clamp entrée + protection GPIO15)

---

## Étape 1 — Installer Arduino IDE (2 min)

1. Télécharger : https://www.arduino.cc/en/software
2. Installer et lancer Arduino IDE

## Étape 2 — Ajouter le support ESP8266 (3 min)

1. Fichier → Préférences
2. Coller dans "URL de gestionnaire de cartes supplémentaires" :
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. OK
4. Outils → Gestionnaire de cartes
5. Rechercher **"ESP8266"** → Installer

## Étape 3 — Installer la bibliothèque U8g2 (1 min)

1. Croquis → Inclure une bibliothèque → Gérer les bibliothèques
2. Rechercher **"U8g2"** → Installer (par Oliver Krüger)

> Aucune autre bibliothèque externe requise — la FFT est implémentée directement dans le firmware.

## Étape 4 — Ouvrir et configurer

1. Ouvrir `SuperProbe/SuperProbe.ino`
2. Outils → Carte : **Generic ESP8266 Module**
3. Outils → Fréquence CPU : **160 MHz** ⭐ (obligatoire pour le timing !)
4. Outils → Flash size : **4MB (FS: 2MB OTA: 1MB)**
5. Outils → Vitesse d'upload : **460800**
6. Outils → Port : votre port COM

## Étape 5 — Compiler et uploader

1. Connecter le Heltec via USB
2. Cliquer **Upload** (ou Ctrl+U)
3. Attendre ~60 s (compilation) + ~10 s (upload)

**Succès !** L'OLED affiche le splash puis le menu.

---

## Premier démarrage

```
Ligne 1 : SuperProbe
Ligne 2 : ESP8266 v3.2
```
→ Puis le menu avec le nom du mode centré :

```
─────────────────
   Logic Probe
```

**Navigation dans le menu :**
- **B1 / B2 court** : mode précédent / suivant dans le groupe
- **B1 / B2 long (≥ 800 ms)** : groupe précédent / suivant
- **OK court** : lancer le mode affiché
- **OK long** : ajouter / retirer le mode des favoris (★)

**Dans un mode :**
- **OK (court ou long)** : quitter → retour menu
- **Timeout 30 s** : retour automatique au menu

---

## Câblage minimum de la sonde

### Réseau entrée
```
Pointe sonde
  ├─ R1 (10 kΩ)   → D6 / GPIO12    ← entrée logique / fréquence / décodage
  ├─ R2 (100 kΩ)  → D7 / GPIO13    ← charge condensateur / SCL I²C sniffer
  ├─ R3 (470 Ω)   → D8 / GPIO15    ← test diode / LED (via D3 BAT54)
  ├─ R5 (330 kΩ)                    ┐
  └─ R6 (100 kΩ)  → A0             ┘  voltmètre 14 V
                                       (court-circuiter R5 → plage 3,3 V)
```

### Sortie sonde
```
D5 / GPIO14 → R4 (330 Ω) → pointe de sortie
```

### Boutons
```
D3 / GPIO0 → SW1 → GND   (Button 1 — mode précédent)
D4 / GPIO2 → SW2 → GND   (Button 2 — mode suivant)
```

> ⚠ GPIO0 et GPIO2 sont des pins de boot. Ne jamais les maintenir à LOW au démarrage.

---

## Checklist de mise en service

- [ ] Arduino IDE installé
- [ ] Support ESP8266 installé (Gestionnaire de cartes)
- [ ] Bibliothèque U8g2 installée
- [ ] Carte Heltec connectée via USB
- [ ] CPU réglé à 160 MHz
- [ ] Compilation réussie (Vérifier d'abord avec Ctrl+R)
- [ ] Upload réussi (barre de progression à 100%)
- [ ] OLED affiche le splash SuperProbe v3.2
- [ ] Boutons naviguent dans les 47 modes
- [ ] Logic Probe répond à une tension connue

---

## Vue d'ensemble des 47 modes

```
Groupe 0 — Mesure passive (0–12)
  Logic Probe, Voltmeter 15V, Freq. Counter, Event Counter,
  Duty Cycle Meter, Pulse Width, Oscilloscope, FFT Analyzer,
  Bar Graph, Ohmmeter, Capacitance Meter, Peak Detector, RMS Voltage

Groupe 1 — Analyse protocoles (13–22)
  RS-232, RS-485, I2C Sniffer, 1-Wire, DMX512, MIDI,
  NEC IR, Auto Detect, Manchester Decoder, DTMF Decoder

Groupe 2 — Génération signaux (23–30)
  Logic Pulser, Signal Gen., Square Wave, PWM Generator,
  Noise Gen., Chirp Generator, Duty Sweep Gen., AM Modulator

Groupe 3 — Test composants (31–41)
  Diode Tester, LED Tester, Continuity Test,
  Open Drain Det., Debounce Tester, Square Wave Detect,
  Potentiometer Test, Debounce Analyzer, Logic Analyzer, Signal Integrity

Groupe 4 — Sortie / Contrôle (42–44)
  Servo Output, Servo Input, Serial Gen.

Groupe 5 — Paramètres (45)
  Settings (WiFi / Serveur web on/off)

Groupe 6 — Outils (46–47)
  I2C Scanner, Logic Level Identifier
```

---

## Dépannage rapide

| Problème | Solution |
|----------|----------|
| OLED muet | Vérifier bibliothèque U8g2, adresse I²C 0x3C, câblage GPIO4/5/16 |
| Boutons inactifs | Câbler vers GND, ne pas maintenir LOW au démarrage |
| Upload échoue | Réduire vitesse à 115200, redémarrer IDE, vérifier port COM |
| Fréquence erratique | Signal > 50 mV crête-crête, câble < 1 m |
| ADC instable | 10 µF entre A0 et GND, câble blindé, GND commun |
| FFT barre DC haute | Normal si signal continu — la barre 0 Hz est masquée |
| Servo ne bouge pas | Signal TTL 3,3 V requis — alimentation servo 5V séparée |
| Compilation échoue | Vérifier support ESP8266 + bibliothèque U8g2 uniquement |

---

## Guide des fichiers

| Fichier | Contenu |
|---------|---------|
| `SuperProbe/SuperProbe.ino` | Firmware complet (fichier unique) |
| `README.md` | Vue d'ensemble — matériel, broches, modes, installation |
| `MODES_IMPLEMENTED.md` | Référence détaillée de chaque mode |
| `SCHEMATIC.md` | Schéma, calculs, BOM |
| `OTA_UPDATE.md` | Mise à jour firmware via WiFi |

---

**SuperProbe ESP8266 v3.2 — 47 modes — Bonne mesure !**
