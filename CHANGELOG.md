# Changelog — M5Stack Pool-Controller

Alle nennenswerten Änderungen werden hier dokumentiert.
Format: `## vMAJOR.MINOR.PATCH (YYYY-MM-DD)`

---

## v1.6.0 (2026-12-25)

Noch nicht am Gerät getestet, nur übersetzt und mit simulierter Pumpe geprüft.

### Fixed
- **Zieltemperatur nach Neustart:** Es galt immer 38 °C statt des gespeicherten Werts. Jetzt wird der
  gespeicherte Wert übernommen und beim ersten Heizen einmal mit der Pumpe abgeglichen. Gespeichert
  wird er auch bei Änderungen über Web und MQTT, nicht mehr nur am Display.
- **Zieltemperatur um ein bis zwei Grad daneben:** Die Anzeige der Pumpe hinkt den Tasten hinterher.
  Der Zielwert wird jetzt bis 2 s nach der letzten Taste nachgelesen.
- **Klima-Modus:** Pumpe und Heizung wurden vorab gemeinsam eingereiht, die zweite Taste konnte die erste
  aufheben. Jetzt wird nach jeder Taste der neue Zustand abgewartet.
- **Alle 15 Minuten kurz offline:** Das Auslesen des Blue Connect Go blockierte alles bis zu 25 s. Es
  läuft jetzt in einem eigenen Task.
- **WLAN-Suche in der Weboberfläche** trennte die Verbindung und stellte sie nicht wieder her.
- **Weboberfläche:** Bluetooth-Namen fremder Geräte wurden ungefiltert als HTML eingesetzt. Kaputte
  Umlaute und Fragezeichen in Meldungen und Fehlertexten.
- **Überlauf von `millis()`** nach 49 Tagen konnte die Temperaturanzeige einfrieren.
- MQTT-Punkt auf der Startseite war immer rot. „VERSION“ in den Einstellungen war nicht erreichbar.

### Added
- Der Assistent startet beim ersten Einschalten von selbst und führt weiter zur WLAN-Suche.
- Bildschirmtastatur mit allen Sonderzeichen und Leertaste, Passwörter bis 63 Zeichen.
- Test der Tastenlogik am PC mit simulierter Pumpe (`test/host`).

### Changed
- ESP32-Plattform auf 6.9.0 festgelegt, neuere Versionen übersetzen den Code nicht.
- Dokumentation aufgeteilt nach `docs/`.

### Removed
- Port A: Die Auswahl konnte nie funktionieren und störte den Touch.

---

## v1.5.5 (2026-06-18)

### Changed
- **Vollständige Fehlercodes (E01–E13)** in WebUI und MQTT hinterlegt — basierend auf dem
  offiziellen Bestway-Handbuch (Lay-Z-Spa Miami S100101):
  E01 Strömungssensor, E02 kein Wasserfluss, E03 zu kalt, E04 zu heiß,
  E05 Thermometer-Anschluss, E08 Thermoschutz, E09 Sicherung, E10/E11 Salzgehalt,
  E12 Leckage, E13 Signalleitung getrennt.

---

## v1.5.4 (2026-06-18)

### Added
- **Fehlerbeschreibung in WebUI**: Wenn die CIO einen Fehlercode sendet, erscheint ein roter
  Banner auf der Startseite mit Code (z. B. "Fehler E02") und Klartextbeschreibung
  (`errDesc()`-Mapping: E01 = Durchfluss beim Start, E02 = Fluss unterbrochen, E03 = Wasser
  zu kalt).
- **Fehlerbeschreibung in MQTT**: `mqttPublishState()` enthält jetzt `"error_desc":"..."` —
  Home Assistant zeigt den Klartext-Fehler direkt im State-Objekt.

### Fixed
- **Fehlercode flackert (E02 → kein Fehler → E02)**: CIO zeigt Fehlercodes zyklisch
  abwechselnd mit Temperatur. 10-Sekunden-Latch (`_errorLatchMs`) hält den letzten
  Fehlercode sichtbar bis 10 s nach der letzten Fehlererkennung.

---

## v1.5.3 (2026-05-24)

### Fixed
- **Fehlercodes nie erkannt (`_state.error` immer 0)**:
  `processFrame6W()` hatte keinen Check für den 'e'-Segment-Code (0xF3, CHARCODES[16]
  aus Referenz-Repo `CIO_TYPE1.h`). Bei CIO-Fehleranzeige "E0X" wurde `_state.error`
  nie gesetzt → kein MQTT-Alarm, kein UI-Hinweis.
  Fix: 'e'-Erkennung in `processFrame6W()` nach Referenz-Logik: DGT1-Segment auf 0xF3
  prüfen, Fehlernummer aus DGT2/DGT3 extrahieren, `_state.error` setzen, früh returnen
  (keine Temperaturaktualisierung während Fehlercode angezeigt wird).
  Status-Bits (pump/heat/lock) werden jetzt wie in der Referenz **vor** dem Fehler-Check
  gelesen, damit sie auch während eines Fehlercodes korrekt bleiben.
- **Fehlercode nicht auf Hauptseite angezeigt**: `renderMain()` zeigte immer
  "Heizt auf" / "Bereit". Neu: bei `error > 0` erscheint "FEHLER E0X" in Rot.

---

## v1.5.2 (2026-05-24)

### Fixed
- **CIO heizt nicht (Root-Cause: kumulative Queue-Zeiten + zu kurzer Watchdog)**:
  `qButton6W()` summierte `durationMs` kumulativ auf (`base + durationMs`), sodass
  POWER(5 s) + LOCK(5 s) = 10 s Totzeit entstanden, auch wenn beide Einträge durch
  `BQCOND_POWER_ON`/`BQCOND_LOCK_OFF` sofort übersprungen wurden. Der erste DOWN-Button
  startete damit erst ~10,05 s nach Queue-Befüllung, der Stall-Watchdog feuerte bereits
  nach 12 s → DOWN-Phase lief ~1,9 s (~5 Schritte), UP-Phase gar nicht → CIO-Ziel driftete
  bei jedem Resync-Zyklus weiter nach unten (sichtbar: „20 °C" kurz in IST-Anzeige).
  **Fix A**: `Btn6W.untilMs` → `Btn6W.durationMs` + `_frontStartMs`-Countdown (wie Referenz
  `CIO_6W.cpp`): jedes Element startet seinen Timer frisch sobald es vorn steht.
  POWER/LOCK werden bei erfüllter Bedingung sofort (<1 ms) übersprungen, DOWN startet
  ~55 ms nach Queue-Start, gesamte Resync-Sequenz (22×DOWN + 17×UP) dauert ~14 s.
  **Fix B**: Stall-Watchdog 12 s → **45 s** — deckt die längste Sequenz (Resync mit
  Lock-Budget ~20 s) mit großem Puffer ab.
- **`_confirmedTarget` driftet bei kumulierenden Resyncs**:
  Während aktiver UP/DOWN-Tasten zeigt das CIO-Display den Zielwert → `_confirmedTarget`
  wird jetzt aus dem CIO-Display zurückgelesen (nicht `_state.targetC`, verhindert
  UI-Flackern). Verhindert Drift-Akkumulation über mehrere Neustarts.

---

## v1.5.1 (2026-05-24)

### Fixed
- **CIO-Zieltemperatur driftet nach Neustart (GRNHTR-Standby-Bug)**:
  Nach OTA-Reboot initialisierte sich `_confirmedTarget = 38` (hardcoded),
  obwohl die CIO intern eine andere Zieltemperatur gespeichert hatte.
  diff = 0 → keine Buttons gesendet → CIO heizte nicht (GRNHTR = Standby,
  nur Pumpe ~250 W).
  Fix: Automatische **Drift-Erkennung** in `processFrame6W()` — wenn CIO
  GRNHTR meldet (Ziel erreicht/Standby) aber `_state.tempC < _confirmedTarget`,
  wird `_driftDetected = true`. In `loop6W()` startet dann automatisch die
  vollständige **Resync-Sequenz**: POWER+LOCK-Unlock → 22× DOWN (→ 20 °C) →
  UP bis `_confirmedTarget`. Cooldown 2 Minuten, Mindest-Uptime 30 s.
- **Zieltemperatur nicht in NVS gespeichert**: Touch-Handler rief `saveConfig()`
  nicht auf → nach Neustart war `targetTemp` aus NVS falsch.
  Fix: `saveConfig()` und `targetTemp`-Update nach jedem +/−-Tastendruck.
- **`BTN_Q_LEN` auf 96 erhöht**: Resync-Sequenz (DOWN 22×2 + UP 22×2 + Präfix = 91)
  passte nicht in die alte Queue-Größe von 52.

---

## v1.5.0 (2026-05-24)

### Changed
- **Icons auf der Hauptseite** (PUMPE / HEAT / BUBBLES): Pixelgrafiken durch Material-Design-ähnliche
  Formen ersetzt — Wassertropfen (pump), Flamme mit Lappen (heat), ausgewogene Blasen (bubbles).
- **Zieltemperatur-Buttons −/+** 15 px nach links gerückt (x=225/275 statt 240/290),
  sodass der `+`-Button nicht mehr am Kartenrand klebt. Touch-Zonen entsprechend angepasst.
- **Label FILTER → PUMPE** auf der Hauptseite (war falsch benannt).

---

## v1.4.1 (2026-05-23)

### Fixed
- **Firmware-Version in WebUI hardcoded**: Einstellungsseite zeigte immer „M5-Pool v1".
  `INDEX_HTML` in `webui.cpp` an der Firmware-Zeile in zwei PROGMEM-Teile aufgeteilt;
  Handler sendet chunked mit `FW_VERSION`-Makro aus `version.h` dazwischen.

---

## v1.4.0 (2026-05-23)

### Added
- **Temperaturverlauf überlebt Neustart**: Ring-Puffer (288 × 1 Byte) wird alle 5 Minuten
  in NVS-Namespace `pool-hist` gespeichert und beim Start wiederhergestellt.
  Beim allerersten Boot (leere NVS) zeigt der Graph "Daten werden gesammelt".
  Plausibilitätsprüfung bei Load (idx < 288, count ≤ 288) verhindert korrupte Werte.
  Demo-Verlauf beim Start entfernt (war nur Platzhalterdaten).

---

## v1.3.1 (2026-05-23)

### Fixed
- **Ist-Temperatur springt kurz beim Einstellen der Zieltemperatur**: CIO zeigt nach letztem
  UP/DOWN-Tastendruck ~3 s lang die Zieltemperatur an bevor sie auf Ist zurückspringt.
  `_tempSuppressUntil` war mit `+2000 ms` zu kurz → Suppression lief ab während CIO noch Zielwert
  zeigte → `_state.tempC` wurde kurz mit Zieltemperatur überschrieben.
  Fix: Settling-Fenster zurück auf `+6000 ms` (wie Original), zusätzlich `lockBudget`
  für LOCK-Phase wenn Gerät gesperrt ist.

---

## v1.3.0 (2026-05-23)

### Fixed
- **Temperaturanzeige springt beim Einstellen**: `processFrame6W()` las fälschlicherweise die
  Zieltemperatur als Ist-Temperatur ein (CIO aktualisiert Display verzögert nach UP/DOWN-Start).
  Revertiert auf einfache Suppression mit `_tempSuppressUntil`.
- **Mehrere Grad hintereinander nicht einstellbar**: `setTargetTemp()` aktualisiert
  `_state.targetC` jetzt sofort (optimistisch), sodass der Touch-Handler beim nächsten
  Tastendruck den korrekten Ausgangswert liest.
- **Separater `_confirmedTarget`**: diff-Berechnung in `loop6W()` arbeitet jetzt gegen den
  zuletzt tatsächlich gesendeten Zielwert statt gegen den optimistisch gesetzten — verhindert
  Null-Diffs nach sofortiger Aktualisierung.
- **Dynamische Suppression**: `_tempSuppressUntil` berücksichtigt LOCK-Budget (5 s wenn gesperrt)
  damit auch bei langsamer CIO-Entsperrung keine Zieltemperatur als Ist-Temperatur gelesen wird.
- **BTN_Q_LEN auf 52 erhöht**: unterstützt jetzt vollständige Temperaturspanne (20–42 °C = max
  22 Schritte) in einem einzigen Queue-Durchlauf ohne Abschneiden.

### Added
- `version.h` mit `FW_VERSION` — zentraler Versionsstring
- Versionsanzeige in EINSTELLUNGEN (unterster Listeneintrag)
- Kommentar-Header in `main.cpp` mit Firmware-Versionshinweis

---

## v1.2.0 (2026-05-23)

### Fixed
- **Steuerung komplett ausgefallen (Web, MQTT, Touch)**: `GPIO.enable_w1tc` im CS-LOW-ISR-Handler
  setzte DATA-Pin auf Input zurück, wenn CS durch Leitungsrauschen während Button-Übertragung
  kurz LOW ging → Bits verloren → CIO erkannte Tastencodes nicht.
  Fix: `GPIO.enable_w1tc` aus CS-LOW-Handler entfernt (nach Referenz `CIO_TYPE1.cpp`).
- **Temperatursteuerung bei gesperrter CIO**: UP/DOWN-Befehle ohne vorheriges Entsperren wurden
  von der CIO ignoriert, `_state.targetC` optimistisch falsch gesetzt → State-Drift.
  Fix: POWER+LOCK-Unlock-Sequenz vor UP/DOWN (wie bereits bei Pump/Heat/Bubbles).

### Added
- `GPIO.enable_w1ts` bei jeder fallenden Flanke für zusätzliche ISR-Robustheit.

---

## v1.1.0 (2026-05-22)

### Added
- **WebUI Temperaturverlauf** (`/`): Bezier-Glättung, Gradient-Fill (opacity 0.3→0.05),
  DPR-Skalierung für Retina-Displays, Höhenbegrenzung (max 200 px) für Desktop.
- **Debug-API** (`/debug`): JSON-Endpunkt mit vollständigem Gerätestatus (temp, target, raw,
  heap, stack, reset reason, button queue).
- **Lücke zwischen Karten und Diagramm** vergrößert (`margin-top: 14px`).

### Changed
- **Font-Refaktorierung**: `canvas.setFont(&fonts::FreeSansBold9pt7b)` einmalig in `setup()`
  gesetzt; redundante Aufrufe in allen Render-Funktionen entfernt (~9 Stellen).

---

## v1.0.0 (2026-05-XX)

### Added
- Initiale Implementierung: TYPE1-Protokoll (6W Miami 2021), Display-UI (320×240 HA Dark Theme),
  WLAN/MQTT, OTA-Update, Screensaver, Temperaturverlauf 24h, Wizard-Setup.
