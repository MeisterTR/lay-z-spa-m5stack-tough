# Flashen und Einrichten

[← zurück zur Startseite](../README.md)

## Flashen

Du brauchst [PlatformIO](https://platformio.org/), als Erweiterung in VS Code oder auf der Kommandozeile. Bibliotheken lädt es selbst nach.

```powershell
pio run -e m5stack-core2 -t upload
```

Unter Windows aus PowerShell starten. Git Bash unterstützt die ESP32-Werkzeuge nicht.

> [!NOTE]
> Die ESP32-Plattform ist auf Version 6.9.0 festgelegt. Mit neueren Versionen (Arduino-Core 3) lässt sich der Code nicht übersetzen.

## Erster Start

1. **Modell wählen:** Der Assistent startet beim ersten Mal von selbst. „MIAMI 2021+ (6-DRAHT)“ ist richtig für 6 Adern.
2. **WLAN:** Danach sucht das Gerät nach Netzwerken. Netz antippen, Passwort eingeben, OK. `SH` schaltet auf Großbuchstaben um, `#+` auf Sonderzeichen.
3. **Browser öffnen:** Die IP-Adresse steht am Gerät unter Einstellungen → WIFI. Oft geht auch `http://m5pool.local`.

Den Assistenten startest du später mit **SETUP** in den Einstellungen neu.

## MQTT und Home Assistant

In der Weboberfläche unter **Einstellungen → MQTT** Broker, Benutzer und Passwort eintragen, auf „Aktiviert“ stellen und speichern. „Broker suchen“ findet Broker, die sich im Netz melden.

<img src="web-einstellungen.png" width="300" alt="Einstellungen in der Weboberfläche mit MQTT und Blue Connect Go">

Ist in Home Assistant die MQTT-Integration eingerichtet, erscheint das Gerät „Lay-Z-Spa“ von selbst.

## Updates per WLAN

```powershell
pio run -e m5stack-core2-ota -t upload
```

Das Ziel ist `m5pool.local`. Wenn du den Hostnamen geändert hast oder der Name nicht gefunden wird, die Adresse mitgeben:

```powershell
pio run -e m5stack-core2-ota -t upload --upload-port 192.168.1.50
```

Alle Einstellungen bleiben bei einem Update erhalten.
