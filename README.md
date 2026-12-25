<p align="center">
  <img src="docs/banner.png" width="100%" alt="MeisterTR: Keine Probleme, sondern Lösungen.">
</p>

<p align="center">
  <img src="logo.svg" width="180" alt="Logo: runder Whirlpool mit Dampf und Flamme">
</p>

<h1 align="center">Lay-Z-Spa Controller für M5Stack Tough</h1>

<p align="center">
  <b>Ersatz für das Bedienteil am Whirlpool, mit Touch, Browser und Home Assistant.</b><br>
  Wetterfestes Display, ein kleiner Pegelwandler, keine Cloud.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Hardware-M5Stack_Tough-555555" alt="Hardware: M5Stack Tough">
  <img src="https://img.shields.io/badge/Home_Assistant-MQTT_Discovery-41BDF5" alt="Home Assistant: MQTT-Discovery">
  <img src="https://img.shields.io/badge/getestet_an-einem_Miami_2021-FF7A2F" alt="Getestet an einem Miami 2021">
  <a href="LICENSE"><img src="https://img.shields.io/badge/Lizenz-GPL--3.0-blue" alt="Lizenz: GPL-3.0"></a>
</p>

<p align="center">
  <a href="https://www.paypal.com/paypalme/MeisterTR"><img src="https://img.shields.io/badge/%E2%98%95_Buy_me_a_coffee-PayPal-FFB02E?style=for-the-badge" alt="Buy me a coffee über PayPal"></a>
</p>

<p align="center">
  <img src="docs/geraet.png" width="300" alt="M5Stack Tough in der Hand: Wasser 25 Grad, Ziel 38, Pumpe, Heizung und Bubbles an">
  &nbsp;
  <img src="docs/web-start.png" width="272" alt="Weboberfläche: Wasser 34 Grad, Ziel 38, fertig in 2:28 Stunden, Verlauf über 24 Stunden">
</p>

## Inhalt

**Auf dieser Seite**

- [Was es kann](#was-es-kann)
- [Sicherheit](#sicherheit)
- [Einbau: Bedienteil ab, anschließen, fertig](#einbau-bedienteil-ab-anschließen-fertig)
- [Passt es zu meinem Whirlpool?](#passt-es-zu-meinem-whirlpool)
- [In vier Schritten nachbauen](#in-vier-schritten-nachbauen)
- [So hängt alles zusammen](#so-hängt-alles-zusammen)
- [Kaffee ausgeben](#kaffee-ausgeben)
- [Lizenz](#lizenz)

**Ausführliche Anleitungen**

| Seite | Darum geht es |
|---|---|
| [Hardware und Einbau](docs/Einbau.md) | Teile, Verdrahtung, erster Test, Fehlersuche |
| [Flashen und Einrichten](docs/Einrichtung.md) | Software aufspielen, WLAN, MQTT, Updates |
| [Funktionen im Detail](docs/Funktionen.md) | Display, Heizprognose, Blue Connect, Fehlercodes, Grenzen |
| [Schnittstellen](docs/Schnittstellen.md) | Entitäten in Home Assistant, MQTT, HTTP |
| [Protokoll und Technik](docs/Protokoll.md) | wie Pumpe und Bedienteil miteinander reden, Aufbau der Software |
| [Änderungen](CHANGELOG.md) | was sich in welcher Version geändert hat |

## Was es kann

| | |
|---|---|
| **Bedienteil ersetzen** | Pumpe, Heizung, Bubbles und Zieltemperatur (20 bis 42 °C) direkt am Touch-Display |
| **Weboberfläche** | dieselben Funktionen im Browser, dazu Verlauf und Einstellungen |
| **Home Assistant** | erscheint von selbst, mit Klima-Karte, Schaltern und Sensoren (braucht einen MQTT-Broker) |
| **Heizprognose** | misst, wie schnell das Wasser warm wird, und zeigt die Restzeit |
| **Verlauf** | Wassertemperatur der letzten 24 Stunden, übersteht einen Neustart |
| **Energie** | Leistung und Verbrauch, geschätzt aus den Laufzeiten |
| **Wasserwerte** | pH, Redox, Salz und mehr aus einem Blue Connect Go, direkt über Bluetooth |
| **Fehlercodes** | E01 bis E13 im Klartext statt nur als Nummer |

Die Steuerung läuft auf dem Gerät selbst und funktioniert auch ohne WLAN und ohne Home Assistant. Alle Einzelheiten stehen unter [Funktionen im Detail](docs/Funktionen.md).

## Sicherheit

> [!WARNING]
> **Nachbau auf eigene Gefahr, ohne Gewähr.**
> - In der Pumpeneinheit liegen **230 V** an. Vor jeder Arbeit den Netzstecker ziehen. Angeschlossen wird nur am Niederspannungs-Stecker des Bedienteils.
> - Den Whirlpool nur an einer Steckdose mit FI-Schutzschalter (30 mA) betreiben.
> - Der ESP32 verträgt nur 3,3 V, die Pumpe arbeitet mit 5 V. **Ohne Pegelwandler geht der M5Stack kaputt.**
> - Weboberfläche und Funk-Update haben **kein Passwort**. Jeder in deinem WLAN kann die Heizung schalten und Software aufspielen. Das Gerät gehört in ein vertrauenswürdiges Netz und nie ins Internet.
> - Die Wasserwerte sind Näherungen und kein Ersatz für einen Wassertest. Der Chlorwert ist nur aus dem Redoxwert geschätzt und **nicht zum Dosieren geeignet**.

## Einbau: Bedienteil ab, anschließen, fertig

Der M5Stack kommt an denselben Stecker wie das alte Bedienteil und bekommt von dort auch seinen Strom, ein eigenes Netzteil ist nicht nötig. Ist er am Tisch fertig gebaut und eingerichtet, geht der Einbau schnell:

1. **Netzstecker ziehen** und das alte Bedienteil abstecken.
2. **M5Stack anschließen**, CLK, DATA und CS **über den Pegelwandler**:

   | Signal | Pin am Stecker | M5Stack Tough |
   |---|---|---|
   | 5 V, versorgt M5Stack und 5-V-Seite des Pegelwandlers | 1 | DC-Eingang (M12) |
   | GND | 2 | GND |
   | CLK | 3 | GPIO 13 |
   | DATA | 4 | GPIO 14 |
   | CS | 5 | GPIO 26 |

3. **Netzstecker einstecken.** Nach wenigen Sekunden steht die Wassertemperatur im Display.

An der Pumpe selbst wird nichts umgebaut. Mehr dazu: [Hardware und Einbau](docs/Einbau.md#verdrahtung).

## Passt es zu meinem Whirlpool?

| Modell | Stand |
|---|---|
| **Lay-Z-Spa Miami 2021, S100101, 6 Adern** | lief mit Version 1.5.5 einen Sommer lang im Alltag. Version 1.6.0 ist noch nicht am Gerät getestet |
| Andere Modelle mit 6 Adern | ungetestet. Manche Baureihen nutzen andere Tastencodes, siehe [Protokoll](docs/Protokoll.md#tastencodes) |
| Ältere Modelle mit 4 Adern | im Code enthalten, aber **nie getestet**. Bitte nicht unbeaufsichtigt betreiben |

Die Jahreszahl allein sagt wenig. Entscheidend sind der Stecker und die Elektronik in der Pumpe. Für andere Modelle ist das Projekt von [visualapproach](https://github.com/visualapproach/WiFi-remote-for-Bestway-Lay-Z-SPA) die bessere Wahl, es unterstützt viel mehr davon.

## In vier Schritten nachbauen

**Du brauchst:** M5Stack Tough, einen bidirektionalen Pegelwandler mit mindestens drei Kanälen (zum Beispiel mit BSS138) und den passenden 6-poligen JST-SM-Stecker. Etwas Löten gehört dazu.

1. **Zusammenbauen:** Stecker und Pegelwandler verlöten → [Verdrahtung](docs/Einbau.md#verdrahtung)
2. **Flashen** am Tisch per USB mit [PlatformIO](https://platformio.org/) → [Anleitung](docs/Einrichtung.md#flashen)

   ```powershell
   pio run -e m5stack-core2 -t upload
   ```
3. **Einrichten:** Der Assistent startet von selbst, danach WLAN und MQTT eintragen → [Anleitung](docs/Einrichtung.md#erster-start)
4. **Einbauen und testen** → [Erster Test](docs/Einbau.md#erster-test)

## So hängt alles zusammen

```mermaid
flowchart TD
    CIO["Pumpe mit Elektronik"] <-->|5 V| LS["Pegelwandler"]
    LS <-->|3,3 V| M5["M5Stack Tough"]
    BC["Blue Connect Go"] -.->|Bluetooth| M5
    M5 <-->|WLAN| WEB["Handy, Browser"]
    M5 <-->|WLAN| MQTT["MQTT-Broker"]
    MQTT <--> HA["Home Assistant"]
```

## Kaffee ausgeben

Der Lay-Z-Spa Controller ist kostenlos und bleibt es. Wenn dir das Projekt hilft, freue ich mich über einen Kaffee:

[![Buy me a coffee über PayPal](https://img.shields.io/badge/%E2%98%95_Buy_me_a_coffee-PayPal-FFB02E?style=for-the-badge)](https://www.paypal.com/paypalme/MeisterTR)

## Lizenz

GPL-3.0, siehe [LICENSE](LICENSE). Das Projekt baut auf der Arbeit anderer auf:

- Protokoll zur Pumpe: [WiFi-remote-for-Bestway-Lay-Z-SPA](https://github.com/visualapproach/WiFi-remote-for-Bestway-Lay-Z-SPA) von visualapproach und Mitwirkenden (GPL-3.0)
- Auswertung des Blue Connect Go: [BlueConnect](https://github.com/adamantivm/BlueConnect) von adamantivm und der Fork von [fsedarkalex](https://github.com/fsedarkalex/BlueConnect) ([MIT](docs/LICENSE-BlueConnect.txt))

Mit Bestway, Blue Riiot und M5Stack hat das Projekt nichts zu tun, die Namen gehören ihren Inhabern.

<sub>Das Foto zeigt eine frühere Version vom Mai 2026. Die Weboberfläche ist mit Testdaten aufgenommen.</sub>
