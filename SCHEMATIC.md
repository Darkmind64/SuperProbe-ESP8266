# SuperProbe ESP8266 — Schéma électronique

**Fichier KiCad :** `SuperProbe_schematic.kicad_sch` (format KiCad 6 S-expression)  
**Mise à jour :** 2026-05-17  
**Révision :** 1.2 — pointe unique, sans commutateur, compatible 3.3V et 5V

---

## Contraintes de conception

- **Une seule pointe de touche** (J1) + référence GND (J2)
- **Aucun switch externe** — la plage de mesure est sélectionnée par le firmware
- **Compatible 3.3V et 5V** — les signaux 5V TTL sont protégés sur l'entrée
- Tous les GPIOs "source" (GPIO14, GPIO15) sont en haute impédance par défaut ;
  le firmware les configure en OUTPUT uniquement pendant leur mode propre

---

## Vue d'ensemble

```
                  ┌───────────────────────────────────────────┐
  J1 (pointe) ───►│ Réseau sonde                              │
  J2 (GND)   ───►│ (R1..R5, D1..D3, C1..C2)                 │
                  │                                           │
                  │    ┌────────────────────────────────┐     │
                  │    │    Heltec WiFi Kit 8 (U1)      │     │
                  │    │  ESP8266 @ 160 MHz             │     │
                  │    │  OLED SSD1306 128×32 (intégré) │     │
                  │    └────────────────────────────────┘     │
                  │                                           │
  SW1 ──────────►│ GPIO0  (Button 1)                         │
  SW2 ──────────►│ GPIO2  (Button 2)                         │
  J3 (DIN-5) ───►│ GPIO3  (MIDI RX)                          │
                  └───────────────────────────────────────────┘
```

---

## Schéma détaillé

### 1. Entrée sonde — protection et conditionnement

```
J1 (4mm Banane rouge — PROBE_TIP)
   │
   ├── R1 (10 kΩ) ──────────────────────────────── GPIO12 (PROBE_INPUT)
   │                │                          │
   │              D1 (BAT54)                D2 (BAT54)
   │         anode→3V3, cathode→nœud   anode→nœud, cathode→GND
   │         [clamp haut : max 3.6V]   [clamp bas : min -0.3V]
   │
   ├── R2 (100 kΩ) ─────────────────────────────── GPIO13 (CAP_100K / SCL I²C)
   │                                              [OUTPUT LOW par défaut = 100kΩ pull-down
   │                                               → charge acceptable sur sources normales]
   │
   ├── D3 (BAT54, anode→GPIO15) ── R3 (470 Ω) ─── GPIO15 (LED_CTRL)
   │   [D3 bloque le courant probe→GPIO15 au boot ; permet GPIO15→probe en test diode/LED]
   │
   ├── R4 (330 Ω) ─────────────────────────────── GPIO14 (PROBE_OUTPUT)
   │   [INPUT (haute-Z) par défaut ; OUTPUT seulement en mode génération signal]
   │   [330Ω : protection court-circuit GPIO14 à 10mA max]
   │
   └── R5 (330 kΩ) ── [nœud ADC] ── A0
                           │
                          R6 (100 kΩ)
                           │
                          GND

J2 (4mm Banane noir) ─── GND
```

**Protection GPIO12 pour signaux 5V :**
- Signal 5V + R1=10kΩ + D1 (clamp 3V3) → I_D1 = (5−3.3−0.3)/10kΩ = 0.14mA ✓
- V_GPIO12 = 3.3+0.3 = 3.6V = limite absolue ESP8266 ✓
- Bande passante : f(-3dB) ≈ 1/(2π×10kΩ×100pF) ≈ 160kHz (câble 100pF)

**Diviseur ADC fixe (sans commutateur) :**
- Ratio = (R5+R6)/R6 = (330+100)/100 = 4,3  →  V_probe = V_A0 × 4,3
- 3,3V  → 0,77V sur A0 ✓
- 5,0V  → 1,16V sur A0 ✓
- 14,2V → 3,30V sur A0 ✓ (pleine échelle, limite Heltec A0 ≈ 3,3V)
- Le firmware applique le facteur ×4,3 pour tous les modes voltmètre (`ADC_DIV_RATIO = 4.3`)

### 2. Sortie sonde (génération de signal)

```
GPIO14 (PROBE_OUTPUT) → R4 (330 Ω) → J1 (PROBE_TIP)

État par défaut : GPIO14 = INPUT (haute impédance) — aucune charge sur la pointe
État actif     : GPIO14 = OUTPUT uniquement pendant les modes de génération
                 (Logic Pulser, Signal Gen., Square Wave, PWM, IR 38kHz, Servo Out, Noise)
```

Court-circuit vers GND : I_max = 3.3V / 330Ω = 10mA ✓ (limite GPIO14 = 12mA)

### 3. Test diode / LED

```
GPIO15 → D3 (BAT54, anode→GPIO15) → R3 (470 Ω) → PROBE_TIP

État par défaut : GPIO15 = INPUT (haute impédance) — aucune charge sur la pointe
État actif     : GPIO15 = OUTPUT HIGH uniquement en modes Diode Tester et LED Tester
```

Courant de test : (3.3 − Vf_D3(≈0.3V) − Vf_DUT) / 470Ω
- Diode Si (Vf=0.7V) : (3.3−0.3−0.7)/470 = 4.9mA ✓
- LED rouge (Vf=2.0V) : (3.3−0.3−2.0)/470 = 2.1mA ✓ (suffisant pour mesure)
- LED bleue (Vf=3.0V) : (3.3−0.3−3.0)/470 = 0mA → saturation (affichera >3V)

> Note : la chute de D3 (~0.3V) n'affecte pas la mesure de Vf car le voltmètre mesure
> la tension directement sur la pointe (= Vf du DUT), pas la tension au cathode de D3.

**Protection boot GPIO15 :**
- Au démarrage, même avec la pointe à 5V sur le circuit : D3 est en polarisation inverse
- GPIO15 reste tiré vers GND par le pull-down interne ESP8266 (12kΩ) ✓
- Boot SPI flash normal garanti ✓

### 4. Mode condensateur (GPIO13)

```
GPIO13 (OUTPUT HIGH) → R2 (100 kΩ) → PROBE_TIP → condensateur sous test → GND
GPIO12 surveille la tension sur PROBE_TIP (seuil ~2.6V)

Charge parasite : R5+R6 = 780 kΩ en parallèle avec le condensateur
→ Tension finale ≈ 3.3V × 780/(100+780) = 3.0V (au lieu de 3.3V)
→ Seuil de détection 2.6V toujours atteignable ✓
→ Constante de calibration CAP_100K_CALIB ajustée en conséquence
```

**Sortie du mode condensateur :**
GPIO13 revient en `INPUT` (haute impédance) à la sortie du mode.

### 5. Mode I²C Sniffer (GPIO12 + GPIO13)

```
GPIO12 = SDA (PROBE_INPUT en haute-Z via GPEC)
GPIO13 = SCL (haute-Z via GPEC — reconfigurée temporairement depuis OUTPUT)

À la sortie du mode : GPIO13 restaurée en INPUT (ou OUTPUT LOW selon firmware)
Ne pas connecter un bus I²C à tension > 3.3V
```

### 6. Boutons

```
GPIO0 ─── SW1 ─── GND   [pull-up interne INPUT_PULLUP]
GPIO2 ─── SW2 ─── GND   [pull-up interne INPUT_PULLUP]

⚠ GPIO0 et GPIO2 = pins de boot ESP8266
  Ne pas maintenir LOW à la mise sous tension (appui accidentel sur SW1/SW2)
  Appui APRÈS le boot : sans risque
```

### 7. MIDI — Connecteur DIN-5 (J3)

```
J3 DIN-5 femelle (vue câblage) :
  Broche 4 ─── R7 (220 Ω) ─── GPIO3 (RX)
  Broche 5 ─── GND

Optionnel : optocoupleur 6N138 entre DIN-5 et GPIO3 (isolation galvanique)
```

### 8. Pull-up 1-Wire (R8 — **ne pas souder**)

```
⚠ R8 (4.7 kΩ) entre 3V3 et PROBE_TIP : NE PAS SOUDER (DNP)

Raison : R8 câblé en permanence = pull-up 4.7kΩ sur la pointe
→ Fausse les mesures de tension (source de courant parasite vers 3V3)
→ Perturbe la mesure de fréquence (pull-up actif = flancs déformés)

Alternative correcte : utiliser un pull-up 4.7kΩ directement sur le bus
1-Wire côté dispositif, pas sur la pointe.
```

### 9. Découplage alimentation

```
3V3 ─── C1 (100 nF, X7R 0805) ─── GND   [découplage HF, proche de U1]
3V3 ─── C2 (10 µF, 16V 0805) ──── GND   [découplage BF]
```

---

## Comportement des GPIO selon le mode actif

| GPIO | R série | Défaut firmware | Actif dans |
|------|---------|-----------------|------------|
| GPIO12 (PROBE_INPUT)  | R1 10kΩ  | `INPUT`      | Tous modes mesure (lecture) |
| GPIO13 (CAP_100K/SCL) | R2 100kΩ | `OUTPUT LOW` | Mode 10 Capacitance (OUTPUT HIGH) ; Mode 15 I²C SCL (INPUT) |
| GPIO14 (PROBE_OUTPUT) | R4 330Ω  | **`INPUT`**  | Modes 9, 23–30, 33–35, 42, 44 (OUTPUT) |
| GPIO15 (LED_CTRL)     | R3 470Ω  | **`INPUT`**  | Modes 31, 32 Diode/LED (OUTPUT HIGH) |

> ⚠ **Point clé firmware** : GPIO14 et GPIO15 sont initialisés en `INPUT` dans `setup()`.
> Ils passent en `OUTPUT` uniquement pendant leur mode propre, puis reviennent en `INPUT`.

---

## Liste de composants (BOM) — Révision 1.1

| Réf   | Valeur           | Description |
|-------|------------------|-------------|
| U1    | Heltec WiFi Kit 8 | Module ESP8266 + OLED 128×32 |
| R1    | 10 kΩ, 1/4W      | Protection série entrée sonde (GPIO12) |
| R2    | 100 kΩ, 1/4W     | Charge condensateur (GPIO13) |
| R3    | 470 Ω, 1/4W      | Courant test diode/LED (GPIO15) |
| R4    | **330 Ω**, 1/4W  | Protection sortie sonde (GPIO14) — ⚠ pas 100Ω |
| R5    | 330 kΩ, 1/4W     | Diviseur ADC haut (plage 15V, ratio 4,3) |
| R6    | 100 kΩ, 1/4W     | Diviseur ADC bas |
| R7    | 220 Ω, 1/4W      | Série MIDI RX |
| R8    | 4.7 kΩ (DNP)     | Pull-up 1-Wire — **ne pas souder** |
| D1    | BAT54 (anode→3V3, cathode→nœud R1) | Clamp haut GPIO12 |
| D2    | BAT54 (anode→nœud R1, cathode→GND) | Clamp bas GPIO12 |
| D3    | BAT54 (anode→GPIO15, cathode→R3)   | Blocage probe→GPIO15 au boot |
| C1    | 100 nF, X7R, 0805 | Découplage HF |
| C2    | 10 µF, 16V, 0805  | Découplage BF |
| SW1   | Tactile 6×6×7mm   | Button 1 (GPIO0) |
| SW2   | Tactile 6×6×7mm   | Button 2 (GPIO2) |
| J1    | Banane 4mm rouge  | Pointe de touche unique |
| J2    | Banane 4mm noir   | Référence GND |
| J3    | DIN-5 femelle 180°| Entrée MIDI (optionnel) |

> Les D1, D2, D3 peuvent être des BAT54S (package double SOT-23) pour économiser
> de l'espace : une BAT54S pour D1+D2 (anode commune vers nœud R1), une seule BAT54
> pour D3.

---

## Modifications par rapport à la révision 1.0

| Élément       | Révision 1.0     | Révision 1.1      | Révision 1.2 |
|---------------|------------------|-------------------|--------------|
| JP1 (jumper)  | Présent          | **Supprimé**      | — |
| J1 + J_output | 2 connecteurs    | **1 connecteur**  | — |
| R4            | 100 Ω            | **330 Ω**         | — |
| D3 (BAT54)    | Absent           | **Ajoutée**       | — |
| R8            | DNP documenté    | DNP confirmé      | — |
| R5            | 680 kΩ (plage 25V) | —               | **330 kΩ** — plage 0–14,2V (≈15V) |

---

## Budget de courant

| Composant           | Courant typ. |
|---------------------|-------------|
| OLED SSD1306        | 5 mA        |
| ESP8266 @ 160MHz    | 80 mA       |
| GPIO14 sortie max   | 10 mA       |
| Test diode/LED      | 2–5 mA      |
| **Total (WiFi off)**| **~100 mA** |
| **Total (WiFi on)** | **~180 mA** |

Alimentation : USB 5V → régulateur 3.3V Heltec (500 mA max)  
Batterie LiPo SH1.25-2 : autonomie ~10–12 h en usage courant

---

**SuperProbe ESP8266 v3.0 — Schéma révision 1.2**
