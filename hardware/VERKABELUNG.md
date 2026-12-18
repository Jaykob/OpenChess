# Verkabelungsplan: Plastic-PCB-Build mit Akku

Grundlage ist der [Build Guide von joojoooo](https://joojoooo.github.io/OpenChess) (Plastic PCB, MakerWorld 1953392).
Diese Datei beschreibt die **Lochrasterplatine** (ESP32, Level-Shifter, Schieberegister, PNP-Treiber) und die **Akku-Erweiterung**
(LiPo + IP5306-Lademodul + Schalter + USB-C-Ladebuchse). Die Matrix auf dem Plastic PCB (Sensoren, LED-Streifen) wird genau wie im
Original-Guide gebaut.

## 1. Teile

| Ref | Teil | Anzahl |
|---|---|---|
| ESP32 | ESP32-WROOM-32 DevKit, 30 Pin | 1 |
| U1 | 74AHCT125N (Level-Shifter 3,3 V → 5 V), DIP-14 | 1 |
| U2 | 74HC595N (Schieberegister), DIP-16 | 1 |
| Q1–Q8 | 2N3906 PNP, TO-92 | 8 |
| R1–R8 | 1 kΩ (Basiswiderstand PNP) | 8 |
| R9–R16 | 10 kΩ (Pull-up Reihen → 3,3 V) | 8 |
| R17 | 330 Ω (in der LED-Datenleitung) | 1 |
| C1 | 470–1000 µF / ≥ 6,3 V Elko (liegend einbauen) | 1 |
| C2, C3 | 100 nF Keramik (je einer direkt an U1 und U2) | 2 |
| PWR | MH-CD42 Lademodul (IP5306) | 1 |
| SW | KCD11 Wippschalter 10 × 15 mm | 1 |
| USB | USB-C Einbaubuchse, 2-polig (mit 5,1 kΩ an CC!) | 1 |
| BAT | LiPo 5360105, 1S, mit Schutzschaltung | 1 |
| | Lochraster ca. 7 × 9 cm, JST-XH-Stecker (2- und 3-polig), 22 AWG Silikonlitze, 0,45 mm Lackdraht | |

> **2N3906-Pinbelegung:** flache Seite zu dir, Beine nach unten → **E – B – C** (links nach rechts).
> Achtung: BC557 ist genau umgekehrt (C – B – E).

## 2. Stromlauf (Akku-Erweiterung)

```mermaid
flowchart LR
  USB["USB-C Buchse<br/>(nur Laden)"] -- "VBUS / GND · 22 AWG" --> CD42
  BAT["LiPo 5360105<br/>3,7 V"] <-- "J1 · XH 2-pol · 22 AWG" --> CD42["MH-CD42<br/>IP5306"]
  CD42 -- "VOUT +5 V" --> SW["KCD11<br/>Schalter"]
  SW -- "+5 V · J2 · XH 2-pol" --> PCB["Lochraster<br/>5V-Schiene + C1"]
  CD42 -- "GND (direkt)" --> PCB
  PCB -- "J3 · XH 3-pol<br/>5 V / GND / DIN" --> LED["LED-Streifen<br/>64× WS2812B"]
  PCB --> ESP["ESP32 VIN"]
```

- **Der Schalter liegt nur im Plus-Pfad zwischen CD42-VOUT und Platine.** GND läuft direkt durch.
- **Schalter aus:** Das Brett ist aus. Laden geht trotzdem: Beim Einstecken schaltet der IP5306 zwar seinen Ausgang ein, aber der Schalter trennt das Brett.
- **Schalter an während des Ladens:** Das Brett läuft über das Netzteil weiter, der Akku lädt.
- **KEY-Pad am CD42:** zunächst nicht anschließen, siehe Test 3 in Abschnitt 6.

### Verhalten des MH-CD42 (IP5306)

Quelle: [IP5306-Datenblatt V1.10](https://done.land/assets/files/ip5306_datasheet.pdf) (Injoinic) und [done.land zum MH-CD42](https://done.land/components/power/powersupplies/battery/chargers/charge-discharge/ip5306/mh-cd42).

| Situation | Was passiert |
|---|---|
| Last wird angeschlossen (Schalter an) | Die Lasterkennung („plug-in detector“) schaltet den 5-V-Ausgang **automatisch ein**. Kein Tastendruck nötig, sofern die Last genug Strom zieht. |
| Last < 45 mA für 32 s | Der Ausgang geht automatisch aus (Standby, ca. 50–100 µA aus dem Akku). |
| Schalter aus | Keine Last → nach 32 s Standby. Der Akku hält so monatelang (dann eher Selbstentladung). |
| Ladegerät eingesteckt | Laden mit bis zu 2 A, Ausgang **immer an** (Durchreichen vom Netzteil). |
| Ladegerät ein-/ausgesteckt | **Kurze Unterbrechung am Ausgang möglich** → der ESP32 kann neu starten. C1 groß wählen (1000 µF). Eine laufende Partie wird nach dem Neustart automatisch fortgesetzt, wenn die Figuren noch stehen. |
| Akku < ca. 2,8–2,9 V | Tiefentladeschutz schaltet ab. |
| KEY kurz (30 ms–2 s) | Ausgang und Ladestands-LEDs an. |
| KEY lang (> 2 s) | Ausgang und LEDs aus. Ein Doppeldruck schaltet laut Datenblatt die Taschenlampen-LED; bei manchen Klonen schaltet er stattdessen aus. |
| Last > ca. 4 A | Notabschaltung. |

**LED-Anzeige (4 LEDs)**
- Beim Laden blinkt die LED der aktuellen Stufe mit 1,5 Hz, die darunter leuchten.
- Voll geladen: alle 4 leuchten dauerhaft.
- Im Betrieb zeigen 1–4 LEDs den Ladestand in 25-%-Schritten. Unter 3 % blinkt LED 1.
- Die LEDs gehen bei Akkubetrieb nach einiger Zeit aus. Dann zeigt nur ein kurzer KEY-Druck den Stand wieder.

Unser Brett zieht dauerhaft deutlich mehr als 45 mA: ESP32 ca. 40–120 mA, eine aktive Sensorspalte ca. 35 mA, 64 WS2812B im Leerlauf ca. 30–60 mA. Die automatische Abschaltung greift also im Betrieb nicht. Den KEY-Taster braucht man nur, falls das automatische Einschalten nicht klappt oder du den Ladestand ohne Ladegerät sehen willst.
- **Die USB-Buchse ist nur zum Laden da.** Neue Firmware kommt per OTA. Bei geöffnetem Deckel geht es auch über den USB-Port des ESP32.

## 3. Lochrasterplatine: Verbindungen

Es gibt drei Versorgungsschienen:
- **5V** (von J2)
- **GND**
- **3V3** (vom 3V3-Pin des ESP32, nur für die Pull-ups)

**ESP32**

| ESP32-Pin | Verbindung |
|---|---|
| VIN | 5V-Schiene |
| GND (beide) | GND-Schiene |
| 3V3 | 3V3-Schiene → R9–R16 |
| GPIO 32 | U1 Pin 2 (1A) → LED-Daten |
| GPIO 33 | U1 Pin 5 (2A) → SER |
| GPIO 14 | U1 Pin 9 (3A) → SRCLK |
| GPIO 26 | U1 Pin 12 (4A) → RCLK |
| GPIO 4, 16, 17, 18, 19, 21, 22, 23 | je eine **Reihe** der Matrix + je 10 kΩ nach 3V3 |

Praktisch: Auf dem 30-Pin-DevKit liegen alle Reihen-GPIOs auf **einer** Seite (3V3, GND, D4…D23). Alle vier Signale zum
Level-Shifter liegen auf der **anderen** Seite (VIN, GND, D14, D26, D33, D32). Die Beschriftung auf deinem Board trotzdem prüfen.

**U1: 74AHCT125 (DIP-14)**

| Pin | Funktion | Verbindung |
|---|---|---|
| 1, 4, 10, 13 | /OE (alle vier Puffer immer aktiv) | GND |
| 7 | GND | GND |
| 14 | VCC | 5V + C2 (100 nF nach GND) |
| 2 → 3 | 1A → 1Y | GPIO 32 → **R17 330 Ω** → J3 DIN (LED) |
| 5 → 6 | 2A → 2Y | GPIO 33 → U2 Pin 14 (SER) |
| 9 → 8 | 3A → 3Y | GPIO 14 → U2 Pin 11 (SRCLK) |
| 12 → 11 | 4A → 4Y | GPIO 26 → U2 Pin 12 (RCLK) |

**U2: 74HC595 (DIP-16)**

| Pin | Funktion | Verbindung |
|---|---|---|
| 16 | VCC | 5V + C3 (100 nF nach GND) |
| 8 | GND | GND |
| 10 | /SRCLR | 5V |
| 13 | /OE | GND |
| 14 / 11 / 12 | SER / SRCLK / RCLK | von U1 (s. o.) |
| 9 | QH' | frei |
| 15, 1, 2, 3, 4, 5, 6, 7 | QA … QH | je über **1 kΩ** (R1–R8) an die Basis von Q1–Q8 |

**Q1–Q8: 2N3906 (je ein Transistor pro Spalte)**

| Anschluss | Verbindung |
|---|---|
| Emitter | 5V-Schiene |
| Basis | 1 kΩ → Ausgang QA…QH von U2 |
| Kollektor | **Spaltendraht** (VCC aller 8 Sensoren dieser Spalte) |

> **Reihenfolge egal:** Welche Reihe an welchem GPIO hängt und welche Spalte an welchem Transistor, ordnet die Kalibrierung der
> Firmware selbst zu. Gleiches gilt für die LED-Reihenfolge. Das erspart Fehlerquellen beim Löten.

**Sensor-GND und LED-GND** des Plastic PCB kommen auf die GND-Schiene, wie im Original-Guide.

## 4. Steckverbinder (JST-XH 2,54 mm)

| Stecker | Pole | Wo | Warum |
|---|---|---|---|
| **J1 BAT** | 2 | zwischen LiPo und CD42 | Akku **abziehen, bevor gelötet wird**. Das wichtigste Sicherheitsfeature. |
| **J2 PWR** | 2 | Schalter → Lochraster | Lochraster lässt sich ohne Löten ausbauen |
| **J3 LED** | 3 | Lochraster → LED-Streifen (5V, GND, DIN) | dito; XH verträgt 3 A |
| Reihen / Spalten | 16 | **direkt anlöten** (empfohlen) | weniger Höhe, 16 Fehlerstellen weniger; der ESP32 wird per OTA aktualisiert, die Platine muss selten raus |

- **Polarität vor dem ersten Einstecken mit dem Multimeter prüfen.** Bei fertig gecrimpten XH-Kabeln und bei Akkus ist Rot/Schwarz nicht immer gleich belegt.
- **Lackdraht nie direkt crimpen.** Erst abisolieren und verzinnen, dann an ein kurzes Litzenstück löten und mit Schrumpfschlauch isolieren.
- **Falls die Reihen und Spalten doch gesteckt werden sollen:** abgewinkelte (liegende) Stiftleisten verwenden. Gerade XH sind mit gestecktem Kabel zu hoch, siehe Abschnitt 5.
- Die USB-C-Buchse hat ein **PH2.0-Kabel** (2 mm, kleiner als XH). Am einfachsten den Stecker abschneiden und die Litzen direkt an VIN/GND des CD42 löten.

## 5. Platz und Bauhöhe

- **Bauhöhe:** Zwischen Plastic PCB und Bodendeckel sind **max. 12 mm** frei, mit den optionalen LED-Spacern nur 8 mm. Die Lochraster-Platine inklusive aller Bauteile und der Lötstellen auf der Rückseite muss darunter bleiben.
  - **ESP32** ohne Buchsenleisten flach auflöten. Die Kunststoffleiste der Stiftleiste dient als Abstandshalter, überstehende Pins bündig abknipsen. Ergibt ca. 9–10 mm.
  - **DIP-Sockel** heben die ICs um ca. 3 mm an. Mit Sockel kommt man auf ca. 10–11 mm, das passt nur **ohne** LED-Spacer.
  - **Transistoren** tief einsetzen oder flach umlegen, den **Elko C1** liegend einbauen.
- **Anordnung auf 7 × 9 cm:**
  - ESP32 links, mit der Reihen-Seite zum Rand. Die Pull-ups R9–R16 liegen an dieser Kante, die Reihendrähte kommen von dort.
  - U1 und U2 rechts neben dem ESP32, R1–R8 und Q1–Q8 daneben, die Spaltendrähte gehen an der rechten Kante ab.
  - J2, J3 und C1 an eine Ecke, möglichst kurz zur 5V-/GND-Schiene.
  - Der USB-Port des ESP32 zeigt zu einer Kante, damit er bei offenem Deckel erreichbar ist.
- **Lage im Gehäuse:**
  - **Lochraster** mittig, wie im Original.
  - **CD42, Schalter und USB-C-Buchse** an die vorhandene USB-Aussparung im Rand. Das Lade-LED-Fenster des CD42 liegt dort im Rand.
  - **LiPo** in einem gedruckten Rahmen auf dem Bodendeckel. Abseits der Mitte (ESP32) und mindestens 7 mm vom Rand (Deckel-Clips).
- **LiPo-Schutz:**
  - Auf der Rückseite des Plastic PCB liegen **blanke Drähte und spitze Lötstellen**. Den Akku nach oben abdecken (Kapton plus gedruckter Deckel oder Schaumstoff), sodass er nicht gedrückt oder durchstochen werden kann.
  - Mit Schaumklebeband befestigen, **nicht** mit Sekundenkleber oder Heißkleber direkt auf der Zelle.

**Kabelquerschnitte**

| Leitung | Material |
|---|---|
| USB-C → CD42, LiPo ↔ CD42, CD42 → Schalter → J2, J3 5V/GND zum Streifen | 22 AWG Silikonlitze |
| Reihen, Spalten, LED-Daten, Matrix auf dem Plastic PCB | 0,45 mm Lackdraht bzw. wie im Original-Guide |

## 6. Inbetriebnahme (in dieser Reihenfolge)

1. **Lochraster ohne ICs, Akku abgezogen:** 5 V über den USB-Port des ESP32 anlegen. Messen: 5V-Schiene ≈ 4,7–5 V, 3V3-Schiene ≈ 3,3 V, keine Brücke zwischen den Schienen.
2. **Ladetest:** USB-C → USB-C-Kabel an ein USB-C-Netzteil. Die CD42-LEDs müssen Laden anzeigen.
   - Lädt es nur mit USB-A → USB-C, fehlen in der Buchse die 5,1-kΩ-Widerstände an CC.
   - Abhilfe: 4-Pin-Variante und je 5,1 kΩ von CC1/CC2 nach GND.
3. **Einschalttest:** Akku an J1, Schalter an. Am Ausgang müssen ≈ 5 V anliegen.
   - Laut Datenblatt sollte die Lasterkennung den Ausgang automatisch einschalten. Tut sie das nicht, einen kleinen Taster von **KEY nach GND** ergänzen (kurz drücken = an). Ein Loch für den Taster lässt sich im Rand neben dem Schalter vorsehen.
   - Ladegerät bei laufendem Brett ein- und ausstecken: Startet der ESP32 neu, C1 vergrößern (z. B. 2× 1000 µF).
4. **ICs einsetzen.** Die Kerbe muss richtig herum sitzen.
5. **Firmware flashen** über den [Web Flasher](https://jaykob.github.io/OpenChess/flash.html) per ESP32-USB. Dabei den **Akkuschalter aus** lassen.
6. **Im Webinterface** unter Hardware den Haken **„Invert Shift Register outputs for PNP“** setzen. **Wichtig: Ohne diesen Haken erkennt das Brett keine Figuren.**
7. **Kalibrierung** im Webinterface durchführen (Reihen, Spalten und LEDs werden zugeordnet).
8. **Helligkeit:** 64 LEDs voll weiß ziehen über 3 A, das CD42 liefert max. 2,4 A.
   - Startet das Brett bei Animationen über das ganze Brett neu oder flackert es, die Helligkeit im Webinterface auf ca. 60–70 % senken.
