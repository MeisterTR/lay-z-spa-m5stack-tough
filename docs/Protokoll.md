# Protokoll und Technik

[← zurück zur Startseite](../README.md)

Die Elektronik in der Pumpe heißt hier **CIO**, das Bedienteil **DSP**. Der M5Stack übernimmt die Rolle des DSP. Das Protokoll ist „TYPE1“ aus dem Projekt von [visualapproach](https://github.com/visualapproach/WiFi-remote-for-Bestway-Lay-Z-SPA), auf dem [src/pool.cpp](../src/pool.cpp) beruht.

## Ablauf

- Die CIO ist Master und erzeugt CLK und CS. Daten laufen mit dem niedrigsten Bit zuerst.
- Status: vier CS-Rahmen mit `0x05` (oder `0x01`), `0x40`, 11 Datenbytes und einem Byte für die Helligkeit.
- Tastenabfrage: Schickt die CIO `0x42`, schaltet der M5Stack DATA auf Ausgang und sendet 16 Bit Tastencode, zuerst das obere Byte.
- Gelesen wird auf der steigenden, geschrieben auf der fallenden Flanke von CLK.

## Statuspaket

| Byte | Inhalt |
|---|---|
| 1, 3, 5 | drei Stellen der Anzeige als 7-Segment-Code |
| 7, Bit 3 | Tastensperre |
| 7, Bit 5 | Heizung heizt (rot) |
| 7, Bit 6 | Heizung an, Ziel erreicht (grün) |
| 7, Bit 7 | Bubbles |
| 9, Bit 1 | Pumpe |
| 9, Bit 4 | Power |

Ziffern 0 bis 9: `7F 0D B7 9F CD DB FB 0F FF DF`. Steht an der ersten Stelle `F3` („E“), folgt ein Fehlercode.

## Tastencodes

| Taste | Code | | Taste | Code |
|---|---|---|---|---|
| keine | `1B1B` | | Temperatur + | `0200` |
| Power | `0000` | | Temperatur − | `1312` |
| Sperre | `0100` | | Pumpe | `1112` |
| Timer | `0300` | | Heizung | `1012` |
| °C/°F | `0809` | | Bubbles | `1212` |

Das sind die Codes der Baureihe, die im Referenzprojekt `CIO_PRE2021` heißt. Andere Baureihen (dort `CIO_2021` und `CIO_2021_HJT`) belegen **dieselben Codes mit anderen Tasten**. Wer so ein Modell hat, muss die Tabelle am Anfang von `src/pool.cpp` anpassen.

## Tasten senden

Jeder Befehl durchläuft eine Warteschlange: Power (nur falls aus), Sperre (nur falls gesperrt), dann die eigentliche Taste. Es wird immer nur eine Taste geschickt und danach der neue Zustand abgewartet. Das ist wichtig, weil die Pumpe beim Ausschalten die Heizung mit abschaltet.

Antwortet die CIO 45 Sekunden nicht, wird die Warteschlange geleert.

## Aufbau der Software

| Datei | Aufgabe |
|---|---|
| `main.cpp` | Display, Touch, WLAN, Funk-Update, Verlauf |
| `pool.cpp` | Protokoll zur Pumpe |
| `mqtt.cpp` | MQTT und Home Assistant |
| `webui.cpp` | Weboberfläche und HTTP |
| `heating.cpp`, `energy.cpp` | Heizprognose, Energieschätzung |
| `blueconnect.cpp` | Blue Connect Go über Bluetooth, in eigenem Task |
| `config.cpp` | Einstellungen im Flash |

Alles außer Bluetooth läuft nacheinander in `loop()`. Die Tastenlogik lässt sich ohne Hardware testen, siehe [test](../test/README.md).

## Stolperfallen

- Interrupt-Routinen brauchen `IRAM_ATTR`, sonst stürzt der ESP32 ab, wenn gleichzeitig das Display schreibt.
- DATA nur bei CS HIGH auf Eingang schalten. Bei CS LOW gehen durch Störungen mitten im Senden Bits verloren.
- Nach Temperatur +/− zeigt die Pumpe rund 3 Sekunden das Ziel statt der Wassertemperatur, und das leicht verzögert.
- GPIO 15 steuert beim Tough das Display, GPIO 21 und 22 den internen I2C-Bus. Alle drei nicht verwenden.
- Zustände per MQTT höchstens alle 2 Sekunden senden, sonst zerstückelt der Speicher.
