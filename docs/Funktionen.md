# Funktionen im Detail

[← zurück zur Startseite](../README.md)

## Display

| Seite | Inhalt |
|---|---|
| Startseite | Ist- und Zieltemperatur, Pumpe, Heizung, Bubbles, Fehlercode. Die Punkte oben links zeigen WLAN und MQTT |
| Verlauf | Wassertemperatur der letzten 24 Stunden |
| Einstellungen | WLAN, Töne, Debug, Modell und Version |

Nach 5 Minuten ohne Berührung wird das Display dunkler (Pumpe läuft) oder aus (alles aus). Beim Heizen zeigt es groß die Temperatur und die Restzeit: rot, solange geheizt wird, grün am Ziel. Die erste Berührung weckt nur auf.

Die Touch-Bedienung lässt sich über die Weboberfläche oder Home Assistant sperren.

## Zieltemperatur

Die Pumpe merkt sich ihre Zieltemperatur selbst, meldet sie aber nicht. Die Firmware führt deshalb Buch und speichert deinen Wert.

Nach einem Neustart kennt sie den Stand der Pumpe nicht. Sobald geheizt wird, stellt sie die Temperatur einmal ganz nach unten und dann auf deinen Wert. Das dauert bis zu 15 Sekunden, dabei kann die Heizung kurz ausgehen. Dasselbe passiert, wenn die Pumpe „Ziel erreicht“ meldet, obwohl das Wasser noch kälter ist, höchstens alle 2 Minuten.

## Heizprognose

Während geheizt wird, misst die Firmware den Anstieg in °C pro Stunde und rechnet die Restzeit aus. In den ersten Minuten nutzt sie einen Schätzwert von 1,5 °C pro Stunde.

## Energie

Leistung und Verbrauch sind **geschätzt**, nicht gemessen: Pumpe 250 W, Heizung 1500 W, Bubbles 150 W. Die Werte stehen in `src/energy.h`. Nach einem Neustart beginnt der Zähler bei 0, Home Assistant rechnet damit richtig weiter.

## Blue Connect Go

Der Wassersensor wird alle 15 Minuten über Bluetooth ausgelesen, auf Wunsch auch sofort. Die MAC-Adresse findet „Geräte suchen“ in den Einstellungen.

| Wert | Genauigkeit |
|---|---|
| Temperatur, pH, Redox, Batterie | aus den Rohdaten umgerechnet, ohne Kalibrierung |
| Leitfähigkeit, Salz | umgerechnet, Salz als halbe Leitfähigkeit angenommen |
| Chlor | **grobe Schätzung aus dem Redoxwert, nicht zum Dosieren** |

## Fehlercodes

| Code | Bedeutung |
|---|---|
| E01 | Strömungssensor aktiv, obwohl die Pumpe steht |
| E02 | Kein Wasserfluss: Stöpsel, Filter oder Pumpe prüfen |
| E03 | Wasser unter 4 °C, erst ab 6 °C wieder starten |
| E04 | Wasser über 50 °C: abstecken, Reset, erst ab höchstens 38 °C neu starten |
| E05 | Anschluss des Thermometers fehlerhaft |
| E08 | Thermoschutz ausgelöst: abstecken, Reset-Taste, neu starten |
| E09 | 104-°C-Sicherung ausgefallen |
| E10, E11 | Salzgehalt zu hoch oder zu niedrig |
| E12 | Wasser in der Pumpe |
| E13 | Leitung zwischen Bedienteil und Platine getrennt |

## Bekannte Grenzen

- Kein Passwort für Weboberfläche und Funk-Update.
- Ist die Verbindung zur Pumpe unterbrochen, bleiben die letzten Werte stehen.
- Wassertemperaturen unter 5 °C werden nicht übernommen.
- Timer und Umschaltung auf Fahrenheit gibt es nicht.
- Die Symbole der Weboberfläche kommen von Google Fonts. Ohne Internet am Handy steht dort Text.
- Während der Suche nach WLAN oder Bluetooth reagiert das Gerät einige Sekunden nicht.
