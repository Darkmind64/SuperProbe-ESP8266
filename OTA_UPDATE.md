# SuperProbe — Mise à jour OTA (Over-The-Air)

**Version 3.2 — OTA via Arduino IDE, sans câble USB, sans mot de passe**

---

## Principe

Le firmware inclut **ArduinoOTA** sur l'ESP8266.  
Dès que le SuperProbe est connecté au WiFi, il écoute les mises à jour sur le port UDP **8266** et s'annonce sur le réseau sous le nom **`superprobe`** via mDNS.

Pendant la mise à jour, l'OLED affiche :
- La barre de progression (se remplit de gauche à droite)
- Le pourcentage en temps réel (affiché en XOR — visible quel que soit le fond)
- "Update OK ! Redemarrage..." à la fin

---

## Prérequis

1. SuperProbe **connecté au même réseau WiFi** que votre PC
2. SSID et mot de passe configurés dans le firmware (`WIFI_SSID` / `WIFI_PASS`)
3. WiFi activé (Mode 45 → Settings → WiFi ON)
4. **Windows** : Bonjour installé (inclus avec iTunes, ou [Bonjour Print Services](https://support.apple.com/kb/DL999))  
   **Linux** : `sudo apt install avahi-daemon`  
   **Mac** : aucune installation requise

---

## Procédure (Arduino IDE 2.x)

### 1. Premier flash (USB)

La première fois, flasher via USB comme d'habitude :

1. Brancher le Heltec via USB
2. `Outils → Carte` : **Generic ESP8266 Module**
3. `Outils → Fréquence CPU` : **160 MHz**
4. `Outils → Flash size` : **4MB (FS: 2MB OTA: 1MB)**
5. Configurer `WIFI_SSID` et `WIFI_PASS` dans le code
6. `Upload` (Ctrl+U)
7. L'OLED affiche l'IP au démarrage — noter cette IP

### 2. Mises à jour suivantes (OTA)

1. S'assurer que le SuperProbe est **allumé et connecté au WiFi**
2. Ouvrir/modifier le firmware dans Arduino IDE
3. `Outils → Port` → sélectionner **`superprobe at superprobe.local (esp8266)`**  
   *(si le port n'apparaît pas, voir Dépannage ci-dessous)*
4. Cliquer **Upload** (Ctrl+U) — **aucun mot de passe demandé**
5. Suivre la progression dans la console Arduino ET sur l'OLED du SuperProbe

```
Connecting to superprobe.local...
Uploading...
Hash of data verified.
Done in 8.3s
```

---

## Ce que voit l'OLED pendant l'OTA

```
┌──────────────────────────────────┐
│  OTA Update...                   │   ← dès le début
│ ╔══════════════════════════════╗ │
│ ║████████████████░░░░░░░░░░░░║ │   ← barre de progression
│ ║              62%             ║ │   ← pourcentage (mode XOR)
│ ╚══════════════════════════════╝ │
└──────────────────────────────────┘

  Update OK !       ← si succès
  Redemarrage...    ← l'ESP redémarre automatiquement

  OTA Erreur !      ← si échec
  Code: 4           ← code d'erreur numérique
```

---

## Dépannage

### Le port `superprobe.local` n'apparaît pas dans Arduino IDE

| Cause probable | Solution |
|----------------|----------|
| WiFi non connecté | Vérifier Mode 45 → WiFi ON ; vérifier SSID/PASS dans le code |
| mDNS non résolu | Installer Bonjour (Windows) ; attendre 10–15 s après le démarrage |
| Même réseau ? | PC et SuperProbe doivent être sur le même sous-réseau |
| Arduino IDE non rafraîchi | Fermer/rouvrir le menu `Outils → Port` |

### Solution de repli : IP directe

Si `superprobe.local` ne fonctionne pas, utiliser l'IP directement :

1. Trouver l'IP affichée sur l'OLED au démarrage (ou dans la liste des appareils du routeur)
2. Dans Arduino IDE (menu `Outils → Port`), l'IP doit apparaître si mDNS est résolu
3. Sinon, utiliser **espota.py** en ligne de commande :

```bash
# Chemin typique Windows :
python "%APPDATA%\Local\Arduino15\packages\esp8266\hardware\esp8266\3.1.2\tools\espota.py" \
  -i 192.168.1.xxx -p 8266 -f SuperProbe.ino.bin
```

### Récupération après un flash raté

Si le SuperProbe refuse l'OTA après une mise à jour corrompue :

1. Brancher via USB
2. Flasher une version stable avec `Upload` normal
3. Reprendre la procédure OTA

---

## Paramètres OTA dans le firmware

| Paramètre | Valeur | Fichier |
|-----------|--------|---------|
| Hostname mDNS | `superprobe` | `setupOTA()` |
| Port UDP | 8266 | par défaut ESP8266 |
| Mot de passe | aucun | — |
| Service mDNS HTTP | `superprobe.local:80` | `setupOTA()` |
| Service mDNS OTA | `superprobe.local:8266` | `setupOTA()` |

> **Sécurité** : l'OTA sans mot de passe convient à un réseau domestique de confiance.  
> Pour un réseau partagé, ajouter `ArduinoOTA.setPassword("votre_mot_de_passe")` dans `setupOTA()`.

---

## Historique

| Version | Date       | Changements |
|---------|------------|-------------|
| 3.2     | 2026-06-07 | OLED actif pendant OTA (barre + %) ; suppression mot de passe ; correction port mDNS 8266 |
| 3.1     | 2026-06-01 | Première implémentation OTA fonctionnelle |
