# Hardware und Einbau

[← zurück zur Startseite](../README.md)

## Teile

| Teil | Hinweis |
|---|---|
| M5Stack Tough | ESP32 mit 2-Zoll-Touchdisplay, IP65 |
| Bidirektionaler Pegelwandler | mindestens 3 Kanäle, zum Beispiel mit BSS138 |
| JST-SM-Stecker, 6-polig | Gegenstück zum Stecker des alten Bedienteils |

Der Pegelwandler ist klein genug, um mit ins Gehäuse des Tough zu passen. Zusätzliche Widerstände sind nicht nötig.

> [!WARNING]
> Vor jeder Arbeit den **Netzstecker ziehen**. In der Pumpeneinheit liegen 230 V an. Der Pegelwandler ist Pflicht: 5 V an einem Pin zerstören den ESP32.

## Verdrahtung

Die Pumpe gibt den Takt vor, der M5Stack antwortet. Das alte Bedienteil wird abgesteckt und nicht mehr gebraucht.

| Pin an der Pumpe | Signal | Pegelwandler | M5Stack Tough |
|---|---|---|---|
| 1 | 5 V | HV (Versorgung der 5-V-Seite) | DC-Eingang (M12), siehe [Stromversorgung](#stromversorgung) |
| 2 | GND | GND, beide Seiten | GND |
| 3 | CLK | HV1 ↔ LV1 | GPIO 13 (Port C) |
| 4 | DATA, in beide Richtungen | HV2 ↔ LV2 | GPIO 14 (Port C) |
| 5 | CS / LATCH | HV3 ↔ LV3 | GPIO 26 (Port B) |
| 6 | nicht benutzt | – | – |

LV am Pegelwandler bekommt 3,3 V vom M5Stack.

> [!CAUTION]
> Die Belegung gilt für das Miami 2021 (S100101). Bei anderen Modellen **vorher mit dem Multimeter nachmessen**, wo 5 V und GND liegen.

Port A ist nicht nutzbar: Seine Pins liegen außerhalb des Bereichs, den die schnellen Leseroutinen der Firmware abfragen.

### Stromversorgung

Der M5Stack läuft an den **5 V der Pumpe** (Pin 1 und 2), ein eigenes Netzteil ist nicht nötig. So war das Testgerät einen Sommer lang in Betrieb.

> [!NOTE]
> Der Hersteller gibt für den DC-Eingang 6 bis 24 V an, 5 V liegen also unter der Vorgabe. Startet das Gerät nicht oder immer wieder neu, zuerst die Spannung am M5Stack messen.

Zum Flashen per USB den M5Stack von der Pumpe trennen, damit nicht zwei Quellen gleichzeitig einspeisen.

## Erster Test

1. Den M5Stack zuerst am Tisch flashen und einrichten.
2. Netzstecker der Pumpe ziehen, Bedienteil abstecken, M5Stack über den Pegelwandler anschließen.
3. Netzstecker einstecken. Nach wenigen Sekunden steht die Wassertemperatur im Display.
4. Pumpe einschalten, dann Bubbles, erst zuletzt die Heizung.

## Fehlersuche

Unter **Einstellungen → DEBUG** zeigt das Display die Zähler der Verbindung.

| Beobachtung | Mögliche Ursache |
|---|---|
| `CS` bleibt bei 0 | CS-Leitung (GPIO 26) oder Pegelwandler nicht angeschlossen |
| `CS` zählt, `PKT` bleibt bei 0 | CLK und DATA vertauscht oder unterbrochen |
| `PKT` zählt, `OUT` bleibt bei 0 | andere Elektronik, die Tasten werden anders abgefragt |
| Alles zählt, Tasten wirken falsch oder nicht | andere Tastencodes, siehe [Protokoll](Protokoll.md#tastencodes) |
| Temperatur springt | Wackelkontakt oder zu lange Leitung ohne gemeinsame Masse |
