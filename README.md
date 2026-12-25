<p align="center">
  <img src="docs/banner.png" width="100%" alt="MeisterTR: Keine Probleme, sondern Lösungen.">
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
  <img src="docs/geraet.png" width="300" alt="M5Stack Tough in der Hand: Wasser 25 Grad, Ziel 38, Pumpe, Heizung und Bubbles an">
  &nbsp;
  <img src="docs/web-start.png" width="272" alt="Weboberfläche: Wasser 34 Grad, Ziel 38, fertig in 2:28 Stunden, Verlauf über 24 Stunden">
</p>

> **English:** This firmware turns an M5Stack Tough (ESP32) into a full replacement for the control panel of a Bestway Lay-Z-Spa Miami 2021 (6-wire, S100101). You need the Tough and a bidirectional 5 V / 3.3 V level shifter. Touch UI, web UI and Home Assistant via MQTT discovery. The docs are in German, but the [wiring table](docs/Einbau.md#verdrahtung) needs no translation. Questions in English are welcome.

## Inhalt

**Auf dieser Seite**

- [Was es kann](#was-es-kann)
- [Sicherheit](#sicherheit)
- [Passt es zu meinem Whirlpool?](#passt-es-zu-meinem-whirlpool)
- [In vier Schritten nachbauen](#in-vier-schritten-nachbauen)
- [So hängt alles zusammen](#so-hängt-alles-zusammen)
- [Dank und Lizenz](#dank-und-lizenz)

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

Die Steuerung läuft auf dem Gerät selbst und funktioniert auch ohne WLAN und ohne Home Assistant.

## Sicherheit

> [!WARNING]
> **Nachbau auf eigene Gefahr, ohne Gewähr.**
> - In der Pumpeneinheit liegen **230 V** an. Vor jeder Arbeit den Netzstecker ziehen. Angeschlossen wird nur am Niederspannungs-Stecker des Bedienteils.
> - Den Whirlpool nur an einer Steckdose mit FI-Schutzschalter (30 mA) betreiben.
> - Der ESP32 verträgt nur 3,3 V, die Pumpe arbeitet mit 5 V. **Ohne Pegelwandler geht der M5Stack kaputt.**
> - Weboberfläche und Funk-Update haben **kein Passwort**. Jeder in deinem WLAN kann die Heizung schalten und Software aufspielen. Das Gerät gehört in ein vertrauenswürdiges Netz und nie ins Internet.
> - Die Wasserwerte sind Näherungen und kein Ersatz für einen Wassertest. Der Chlorwert ist nur aus dem Redoxwert geschätzt und **nicht zum Dosieren geeignet**.

## Passt es zu meinem Whirlpool?

| Modell | Stand |
|---|---|
| **Lay-Z-Spa Miami 2021, S100101, 6 Adern** | lief einen Sommer lang im Alltag |
| Andere Modelle mit 6 Adern | ungetestet. Manche Baureihen nutzen andere Tastencodes, siehe [Protokoll](docs/Protokoll.md#tastencodes) |
| Ältere Modelle mit 4 Adern | im Code enthalten, aber **nie getestet**. Bitte nicht unbeaufsichtigt betreiben |

Die Jahreszahl allein sagt wenig. Entscheidend sind der Stecker und die Elektronik in der Pumpe. Für andere Modelle ist das Projekt von [visualapproach](https://github.com/visualapproach/WiFi-remote-for-Bestway-Lay-Z-SPA) die bessere Wahl, es unterstützt viel mehr davon.

## In vier Schritten nachbauen

**Du brauchst:** M5Stack Tough, einen bidirektionalen Pegelwandler mit mindestens drei Kanälen (zum Beispiel mit BSS138) und den passenden 6-poligen JST-SM-Stecker. Etwas Löten gehört dazu.

1. **Flashen** am Tisch per USB mit [PlatformIO](https://platformio.org/) → [Anleitung](docs/Einrichtung.md#flashen)

   ```powershell
   pio run -e m5stack-core2 -t upload
   ```
2. **Einrichten:** Der Assistent startet von selbst, danach WLAN und MQTT eintragen → [Anleitung](docs/Einrichtung.md#erster-start)
3. **Verdrahten** über den Pegelwandler → [Verdrahtung](docs/Einbau.md#verdrahtung)
4. **Anschließen und testen** → [Erster Test](docs/Einbau.md#erster-test)

## So hängt alles zusammen

```mermaid
flowchart LR
    CIO["Pumpe mit Elektronik"] <-->|5 V| LS["Pegelwandler"]
    LS <-->|3,3 V| M5["M5Stack Tough"]
    BC["Blue Connect Go"] -.->|Bluetooth| M5
    M5 <-->|WLAN| WEB["Handy, Browser"]
    M5 <-->|WLAN| MQTT["MQTT-Broker"]
    MQTT <--> HA["Home Assistant"]
```

## Dank und Lizenz

**GPL-3.0**, siehe [LICENSE](LICENSE).

- Das Protokoll zur Pumpe beruht auf [WiFi-remote-for-Bestway-Lay-Z-SPA](https://github.com/visualapproach/WiFi-remote-for-Bestway-Lay-Z-SPA) von visualapproach und Mitwirkenden (GPL-3.0). Ohne deren Arbeit gäbe es dieses Projekt nicht.
- Die Auswertung des Blue Connect Go folgt [BlueConnect](https://github.com/adamantivm/BlueConnect) von adamantivm und dem Fork von [fsedarkalex](https://github.com/fsedarkalex/BlueConnect) ([MIT](docs/LICENSE-BlueConnect.txt)).

Das Projekt hat nichts mit Bestway, Blue Riiot oder M5Stack zu tun. Die Namen gehören ihren Inhabern.

<sub>Das Foto zeigt eine frühere Version vom Mai 2026. Die Weboberfläche ist mit Testdaten aufgenommen.</sub>
