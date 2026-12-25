# Schnittstellen

[← zurück zur Startseite](../README.md)

## Home Assistant

<img src="home-assistant.png" width="280" align="right" alt="Gerät Lay-Z-Spa in Home Assistant mit Steuerelementen und Sensoren">

| Entität | Typ |
|---|---|
| Whirlpool | Klima: aus, nur Pumpe, heizen, 20 bis 42 °C |
| Pumpe, Heizung, Bubbles, Display-Sperre | Schalter |
| Helligkeit | Zahl |
| Wassertemperatur, Spa Fehler, Fertig in, Heizrate, Leistung, Energie | Sensor |
| WLAN Signalstärke, IP-Adresse, Betriebszeit | Sensor (Diagnose) |
| Pool fertig | Binärsensor: Pumpe läuft und Ziel erreicht |
| Neustart | Taste |

Ein eingerichteter Blue Connect Go erscheint als eigenes Gerät.

<br clear="right">

## MQTT

`<base>` ist das Basis-Topic, ab Werk `m5pool`.

| Topic (senden) | Inhalt |
|---|---|
| `<base>/state` | JSON: `temp`, `target`, `pump`, `heat`, `heat_active`, `bubbles`, `power`, `locked`, `error`, `error_desc`, `eta_min`, `rise_rate`, `power_w`, `energy_kwh`, `disp_locked`, `brightness`, `ready` |
| `<base>/diag` | JSON: `rssi`, `uptime`, `ip` |
| `<base>/availability` | `online` / `offline` |
| `<base>/blueconnect/state` | JSON: `temp`, `ph`, `orp`, `chlorine`, `cond`, `salt`, `battery` |

`eta_min`: Minuten, `-2` = fertig, `-3` = keine Daten.

| Topic (empfangen) | Wert |
|---|---|
| `<base>/pump/set`, `/heat/set`, `/bubbles/set`, `/display_lock/set` | `ON` / `OFF` |
| `<base>/target/set` | `20` bis `42` |
| `<base>/climate/set` | `off` / `fan_only` / `heat` |
| `<base>/brightness/set` | `10` bis `255` |
| `<base>/blueconnect/trigger` | beliebig, startet eine Messung |
| `<base>/restart/set` | `RESTART` |

## HTTP

Alle Aufrufe sind `GET` und **ohne Anmeldung**.

| Adresse | Funktion |
|---|---|
| `/api/state` | kompletter Zustand als JSON |
| `/api/temphistory` | Verlauf der letzten 24 Stunden |
| `/pump`, `/heat`, `/bubbles` | mit `?on=0` oder `?on=1` schalten, ohne Angabe umschalten |
| `/temp?target=38` | Zieltemperatur, 20 bis 42 |
| `/power` | Power-Taste drücken |
| `/press?code=1112&ms=500` | beliebigen Tastencode senden (Fehlersuche) |
| `/debug` | zusätzlich Speicher und Grund des letzten Neustarts |
| `/api/wifi/scan`, `/api/wifi/connect` | WLAN suchen und verbinden |
| `/api/mqtt`, `/api/mqtt/save`, `/api/mqtt/scan` | MQTT lesen, speichern, Broker suchen |
| `/api/display`, `/api/display/screensaver`, `/lock`, `/brightness` | Display |
| `/api/blueconnect`, `/api/blueconnect/save`, `/scan`, `/read` | Blue Connect Go |
| `/api/hostname`, `/api/hostname/save` | Hostname |
| `/api/energy/reset` | Energiezähler auf 0 |
| `/api/restart` | Neustart |
