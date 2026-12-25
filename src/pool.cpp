#include "pool.h"
#include <driver/gpio.h>

// ===========================================================================
// 6W TYPE1-Protokoll (Miami 2021, S100101, PRE2021)
// ---------------------------------------------------------------------------
// CLK-ISR: CHANGE (beide Flanken)
//   Steigende Flanke + !_dataIsOutput → DATA-Bit lesen (LSB first)
//   Fallende Flanke + _dataIsOutput   → DATA-Bit senden (LSB first)
//
// Byte-Aufbau: 8 Bits = 1 Byte, 11 Bytes = ein komplettes Statuspaket
// _rxByte = (_rxByte >> 1) | (bit << 7)   ← LSB-first Shift
//
// Statuspaket-Layout (11 Bytes, Indizes 0-10):
//   [1]        DGT1  7-Segment Stelle 1 der Temperatur
//   [3]        DGT2  7-Segment Stelle 2
//   [5]        DGT3  7-Segment Stelle 3
//   [7] Bit 3  LOCK  gesperrt
//   [7] Bit 5  REDHTR  Heizung aktiv (roter LED)
//   [7] Bit 6  GRNHTR  Heizung ein, aber Solltemp erreicht (grüner LED)
//   [7] Bit 7  AIR   Bubbles/Luft
//   [9] Bit 1  FLT   Filter/Pumpe
//   [9] Bit 4  PWR   Power
//
// 7-Segment CHARCODES[0..9] = { 0x7F,0x0D,0xB7,0x9F,0xCD,0xDB,0xFB,0x0F,0xFF,0xDF }
//
// Button-Codes (16-Bit, HIGH-Byte zuerst, je Byte LSB-first, NOBTN = 0x1B1B):
//   PUMP   = 0x1112
//   HEAT   = 0x1012
//   BUBBLES= 0x1212
//   UP     = 0x0200
//   DOWN   = 0x1312
//   LOCK   = 0x0100
//   TIMER  = 0x0300
//   UNIT   = 0x0809
//   POWER  = 0x0000
// ===========================================================================

// --- Button-Codes ---
#define BTN6W_NOBTN    0x1B1B
#define BTN6W_PUMP     0x1112
#define BTN6W_HEAT     0x1012
#define BTN6W_BUBBLES  0x1212
#define BTN6W_TEMPUP   0x0200
#define BTN6W_TEMPDOWN 0x1312
#define BTN6W_LOCK     0x0100
#define BTN6W_UNIT     0x0809
#define BTN6W_TIMER    0x0300
#define BTN6W_POWER    0x0000

// --- 7-Segment Decoder ---
static const uint8_t SEG7[10] = { 0x7F,0x0D,0xB7,0x9F,0xCD,0xDB,0xFB,0x0F,0xFF,0xDF };

static int decodeSegDigit(uint8_t seg) {
  // LSB maskieren: unterster Bit ist Dezimalpunkt – für Ziffernerkennung ignorieren
  for (int i = 0; i < 10; i++) if ((SEG7[i] & 0xFE) == (seg & 0xFE)) return i;
  return -1;
}

// ===========================================================================
// 4W (Legacy) – UART 9600 Baud, 7-Byte-Frame
// Frame: [SOF=0xFE][UNK=0x01][CMD/TEMP][ERR][UNK=0x00][CSUM][EOF=0xFF]
// Bitmasks gelten für viele Bestway Legacy 4W-Modelle (z.B. 54138).
// ===========================================================================
#define MASK4W_POWER   0x80
#define MASK4W_HEAT1   0x30
#define MASK4W_HEAT2   0x40
#define MASK4W_PUMP    0x04
#define MASK4W_BUBBLES 0x02

#define HEATER2_DELAY_MS    10000
#define HEATERCOOL_DELAY_MS  5000

// ===========================================================================
// Singleton + ISR-Wrapper
// ===========================================================================
SpaProtocol spa;
static SpaProtocol* _inst = nullptr;

// CLK: CHANGE (beide Flanken – lesen UND schreiben)
void IRAM_ATTR _spaClkISR() { if (_inst) _inst->_isr_clkChange(); }
void IRAM_ATTR _spaCsISR()  { if (_inst) _inst->_isr_csChange();  }

// ===========================================================================
void SpaProtocol::begin(int model, uint8_t targetC) {
  // -----------------------------------------------------------------------
  // Erst: alte 6W-Interrupts entfernen, BEVOR die Pins neu belegt werden.
  // Ohne detach häufen sich bei mehrfachem begin()-Aufruf (Wizard!) ISRs auf.
  // detachInterrupt() auf nicht-angemeldeten Pins ist ein No-Op (sicher).
  // -----------------------------------------------------------------------
  if (_model == 1) {
    detachInterrupt(digitalPinToInterrupt(_pinClk));
    detachInterrupt(digitalPinToInterrupt(_pinCS));
    // DATA als Input freigeben, falls vorher auf Output geschaltet
    GPIO.enable_w1tc = (1u << _pinData);
    pinMode(_pinData, INPUT);
  }

  _model = model;
  _inst  = this;
  _state.targetC = _wantTarget = _confirmedTarget = constrain(targetC, 20, 42);
  _targetUnsynced = true;
  _driftDetected  = false;
  // _state.power absichtlich NICHT zurücksetzen – CIO meldet Status beim
  // nächsten Frame. Auf true zu setzen würde eine falsche UI zeigen, bis
  // der erste Frame eintrifft.
  _dspCode = BTN6W_NOBTN;
  _btnQLen = 0;
  _pktActive    = false;
  _dataIsOutput = false;
  _bitCnt       = 0;
  _cioCmdMatch  = 0;
  _payloadIdx   = 0;
  _newPktAvail  = false;

  // CLK/DATA an Port C, CS an Port B. Port A fällt aus: G32/G33 liegen außerhalb der
  // GPIO.in/out-Register (nur 0–31), die die ISRs direkt nutzen.
  // GPIO 15 = LCD-DC auf M5Stack Core2/Tough → NIEMALS verwenden!
  _pinClk = 13; _pinData = 14; _pinCS = 26;

  if (model == 1) {
    // ---- 6W Setup ----
    // Kein Pullup – Referenzcode (CIO_TYPE1) nutzt plain INPUT.
    // Pullup kann auf bidirektionalen Leitungen Rauschen/Bouncing verursachen.
    pinMode(_pinClk,  INPUT);
    pinMode(_pinCS,   INPUT);
    pinMode(_pinData, INPUT);

    // CLK: CHANGE (nicht nur RISING!) – Lesen auf steigend, Schreiben auf fallend
    attachInterrupt(digitalPinToInterrupt(_pinClk), _spaClkISR, CHANGE);
    attachInterrupt(digitalPinToInterrupt(_pinCS),  _spaCsISR,  CHANGE);
  } else {
    // ---- 4W Setup ----
    if (!_ser4W) _ser4W = new HardwareSerial(2);
    _ser4W->begin(9600, SERIAL_8N1, 14, 13);  // RX=14 (CIO-TX), TX=13 (CIO-RX)
    _ser4W->setTimeout(20);
    _heatMask = MASK4W_HEAT1;
    _prevMs   = millis();
  }
}

// ===========================================================================
void SpaProtocol::loop() {
  if (_model == 1) loop6W();
  else             loop4W();
}

// ===========================================================================
// Setter
// ===========================================================================
void SpaProtocol::setPump(bool on)         { _wantPump    = on; _pendPump    = true; }
void SpaProtocol::setHeat(bool on)         { _wantHeat    = on; _pendHeat    = true; }
void SpaProtocol::setBubbles(bool on)      { _wantBubbles = on; _pendBubbles = true; }
void SpaProtocol::setTargetTemp(uint8_t d) {
  _state.targetC = d;   // sofort für UI (kein Flackern, ermöglicht Kettenpresses)
  _wantTarget    = d;
  _pendTarget    = true;
}

// ===========================================================================
// 4W – Implementierung
// ===========================================================================
bool SpaProtocol::read4W() {
  if (!_ser4W || !_ser4W->available()) return false;
  uint8_t buf[7];
  if (_ser4W->readBytes(buf, 7) != 7) return false;
  if (buf[5] != (uint8_t)(buf[1] + buf[2] + buf[3] + buf[4])) return false;

  _state.tempC = buf[2];
  _state.error = buf[3];

  if (_state.error) {
    _tx4W[2]       = 0;
    _state.pump    = false;
    _state.heat    = false;
    _state.bubbles = false;
    _state.heatRed = false;
    _heatRed4W     = false;
  }
  _newData = true;
  return true;
}

void SpaProtocol::generate4WPayload() {
  uint8_t cmd = 0;
  if (_state.pump)    cmd |= MASK4W_PUMP;
  if (_state.bubbles) cmd |= MASK4W_BUBBLES;
  if (_heatRed4W)     cmd |= _heatMask;
  if (cmd > 0)        cmd |= MASK4W_POWER;
  _tx4W[2] = cmd;
  _tx4W[5] = _tx4W[1] + _tx4W[2] + _tx4W[3] + _tx4W[4];
}

void SpaProtocol::loop4W() {
  uint32_t now = millis();
  uint32_t dt  = now - _prevMs;
  _prevMs = now;

  if (_pendPump)    { _pendPump    = false; _state.pump    = _wantPump;    }
  if (_pendBubbles) { _pendBubbles = false; _state.bubbles = _wantBubbles; }
  if (_pendTarget)  { _pendTarget  = false; _state.targetC = _wantTarget;  }
  if (_pendHeat)    { _pendHeat    = false; _state.heat    = _wantHeat;
                      if (!_state.heat) _heatRed4W = false; }

  if (_state.heat && _state.pump) {
    if (!_heatRed4W && _state.tempC < _state.targetC) {
      _heatRed4W = true;
      _heatMask  = MASK4W_HEAT1;
      _heater2Ms = HEATER2_DELAY_MS;
    } else if (_heatRed4W && _state.tempC >= (uint8_t)(_state.targetC + 1)) {
      _heatRed4W = false;
    }
  } else {
    _heatRed4W = false;
  }
  _state.heatRed = _heatRed4W;

  if (_heatRed4W && _heater2Ms > 0) {
    _heater2Ms = (_heater2Ms > dt) ? _heater2Ms - dt : 0;
    if (_heater2Ms == 0) _heatMask = MASK4W_HEAT1 | MASK4W_HEAT2;
  }

  if (_state.tempC > 0 && _state.tempC < 8) {
    _state.pump = true; _state.heat = true;
    if (_state.targetC < 10) _state.targetC = 10;
  }
  if (_state.tempC > 41) { _heatRed4W = false; _state.heatRed = false; }

  bool rxOk = read4W();
  generate4WPayload();

  static uint32_t lastSend = 0;
  if (rxOk || (now - lastSend > 2000)) {
    if (_ser4W) _ser4W->write(_tx4W, 7);
    lastSend = now;
  }
}

// ===========================================================================
// 6W – ISR: CLK CHANGE (TYPE1-Protokoll, nach CIO_TYPE1-Referenz)
//
// Steigende Flanke + Lese-Modus  → Bit lesen (LSB first)
//   Nur in State 2 (_cioCmdMatch==2): Bytes in _rxPayload[] akkumulieren
// Fallende Flanke + Sende-Modus  → Button-Bit ausgeben
//   Bit-Reihenfolge: 8→15 (HIGH-Byte), dann 0→7 (LOW-Byte), Wrap >15→0
//
// 0x42 (DSP_CMD2_DATAREAD): DATA → OUTPUT, _sendBit=8, Button-Code folgt.
// ===========================================================================
void IRAM_ATTR SpaProtocol::_isr_clkChange() {  // IRAM_ATTR Pflicht – kein Flash-Zugriff im ISR-Kontext
  if (!_pktActive) return;
  bool clkHigh = (GPIO.in >> _pinClk) & 1u;

  if (clkHigh && !_dataIsOutput) {
    // Steigende Flanke: Bit lesen (LSB first)
    _rxByte = (_rxByte >> 1) | (((GPIO.in >> _pinData) & 1u) << 7);
    if (++_bitCnt == 8) {
      _bitCnt = 0;
      _lastRxByte = _rxByte;
      _rxByte = 0;

      if (_cioCmdMatch == 2) {
        // State 2: Nutzlast-Bytes sammeln (genau 11 Bytes erwartet)
        if (_payloadIdx < 11) _rxPayload[_payloadIdx++] = _lastRxByte;
      } else if (_lastRxByte == 0x42) {
        // CIO fragt Button-Code an → DATA auf Output schalten
        _sendBit      = 8;           // HIGH-Byte zuerst
        _dataIsOutput = true;
        _dbgDataOutCount++;
        _txCode = _dspCode;          // Snapshot: Code für diese Übertragung einfrieren
        // Erstes Bit (Bit 8) korrekt treiben BEVOR Output aktiviert wird (kein Glitch)
        if ((_txCode >> 8) & 1u) {
          GPIO.out_w1ts = (1u << _pinData);
        } else {
          GPIO.out_w1tc = (1u << _pinData);
        }
        GPIO.enable_w1ts = (1u << _pinData);
      }
    }
  }

  if (!clkHigh && _dataIsOutput) {
    // Fallende Flanke: Bit aus dem Snapshot (_txCode) ausgeben — nie aus _dspCode direkt
    if ((_txCode >> _sendBit) & 1u) {
      GPIO.out_w1ts = (1u << _pinData);
    } else {
      GPIO.out_w1tc = (1u << _pinData);
    }
    // GPIO.enable_w1ts bei JEDEM Bit: stellt OUTPUT-Modus sicher, auch wenn CS-Rauschen
    // zwischendurch enable_w1tc ausgelöst hat. (nach Referenz-Repo / Projekt-Memory)
    GPIO.enable_w1ts = (1u << _pinData);
    _sendBit++;
    if (_sendBit > 15) _sendBit = 0;
  }
}

// ===========================================================================
// 6W – ISR: CS CHANGE (nach CIO_TYPE1-Referenz — eopHandler-Logik)
//
// Protokoll-Ablauf pro Zyklus (je ein CS-Rahmen):
//   0x05 (oder 0x01) → 0x40 → 11 Nutzbytes → Helligkeitsbyte → Paket fertig
//
// State-Machine (_cioCmdMatch):
//   0  → warte auf 0x01/0x05
//   1  → warte auf 0x40
//   2  → CLK-ISR sammelt 11 Bytes in _rxPayload[]
//   3  → warte auf Helligkeitsbyte → _newPktAvail setzen
//
// Button-Rahmen (0x42 + 16 CLK für Antwort) läuft im selben CS-Rahmen;
// wasOutput=true verhindert State-Machine-Transition für diesen Rahmen.
// ===========================================================================
void IRAM_ATTR SpaProtocol::_isr_csChange() {
  if ((GPIO.in >> _pinCS) & 1u) {
    // --- CS HIGH = Paket-Ende (eopHandler) ---
    _pktActive = false;
    _dbgCsCount++;

    bool wasOutput = _dataIsOutput;
    _dataIsOutput = false;
    GPIO.enable_w1tc = (1u << _pinData);
    _bitCnt = 0;   // unvollständiges Byte verwerfen

    uint8_t msg = _lastRxByte;

    switch (msg) {
      case 0x01:
      case 0x05:
        _cioCmdMatch = 1;
        break;

      case 0x40:
        _cioCmdMatch = (_cioCmdMatch == 1) ? 2 : 0;
        break;

      default:
        if (!wasOutput) {
          if (_cioCmdMatch == 3) {
            // Helligkeitsbyte → Paket vollständig
            for (int i = 0; i < 11; i++) _finalPayload[i] = _rxPayload[i];
            _newPktAvail = true;
            _dbgPktCount++;
            _cioCmdMatch = 0;
          } else if (_cioCmdMatch == 2) {
            // Ende des 11-Byte-Datenrahmens
            _cioCmdMatch = (_payloadIdx == 11) ? 3 : 0;  // Fehler wenn ≠11 Bytes
          }
        }
        break;
    }

    _payloadIdx = 0;   // Byte-Zähler für nächsten State-2-Rahmen nullen
    _rxByte     = 0;

  } else {
    // --- CS LOW = Paket-Start ---
    // WICHTIG: Kein GPIO.enable_w1tc hier! (nach Referenz CIO_TYPE1.cpp)
    // Falls wir mitten in einer Button-Ausgabe sind und CS durch Rauschen kurz
    // LOW geht, darf die DATA-Richtung NICHT zurückgesetzt werden.
    // DATA → INPUT erfolgt ausschließlich auf CS HIGH (eopHandler).
    _pktActive = true;
    _bitCnt    = 0;
    _rxByte    = 0;
  }
}

// ===========================================================================
// 6W – Statuspaket auswerten (11 Bytes, TYPE1)
// ===========================================================================
void SpaProtocol::processFrame6W() {
  uint8_t p[11];
  for (int i = 0; i < 11; i++) p[i] = _finalPayload[i];

  // Status-LEDs aus Byte 7 und 9 – immer zuerst lesen (wie Referenz CIO_TYPE1.cpp),
  // damit pump/heat/lock auch während eines Fehlercodes aktuell bleiben.
  bool redHtr = (p[7] >> 5) & 1;                 // REDHTR – aktiv heizend
  bool grnHtr = (p[7] >> 6) & 1;                 // GRNHTR – Heizmodus an, Ziel aber erreicht
  _state.heatRed = redHtr;
  _state.heat    = redHtr | grnHtr;
  _state.bubbles = (p[7] >> 7) & 1;              // AIR
  _state.locked  = (p[7] >> 3) & 1;              // LCK
  _state.pump    = (p[9] >> 1) & 1;              // FLT (Filter = Pumpe)
  _state.power   = (p[9] >> 4) & 1;              // PWR

  // ---------------------------------------------------------------------------
  // Fehlererkennung: 7-Segment-Code 0xF3 = 'e' (CHARCODES[16] aus Referenz-Repo)
  // CIO zeigt z. B. "E02" (Überhitzung) → DGT1 = 'e', DGT2 = '0', DGT3 = '2'
  // Wir dekodieren die Fehlernummer aus DGT2/DGT3 und setzen _state.error.
  // Keine Temperatur-Aktualisierung während Fehler angezeigt wird.
  // ---------------------------------------------------------------------------
  static const uint8_t SEG7_E = 0xF3;
  if ((p[1] & 0xFE) == (SEG7_E & 0xFE)) {
    int e2 = decodeSegDigit(p[3]);
    int e3 = decodeSegDigit(p[5]);
    if (e2 >= 0 && e3 >= 0) _state.error = (uint8_t)(e2 * 10 + e3);
    _errorLatchMs = millis();  // Latch-Timer neu starten
    _newData = true;
    return;
  }
  // Fehler-Latch: Fehlerzustand min. 10 s halten, bevor er gelöscht wird.
  // Die CIO zeigt Fehlercodes zyklisch (abwechselnd Fehler und Temperatur),
  // was ohne Latch zu schnellem Flackern im UI führen würde.
  if (millis() - _errorLatchMs >= 10000UL) {
    _state.error = 0;
  }

  // Temperatur aus 7-Segment-Zeichen dekodieren (Indizes 1, 3, 5)
  // d1 kann -1 sein (Leerzeichen = führende Stelle leer bei zweistelliger Temp)
  int d1 = decodeSegDigit(p[1]);
  int d2 = decodeSegDigit(p[3]);
  int d3 = decodeSegDigit(p[5]);
  if (d2 >= 0 && d3 >= 0) {
    int t = (d1 > 0) ? d1 * 100 + d2 * 10 + d3 : d2 * 10 + d3;
    bool tempKey = (_dspCode == BTN6W_TEMPUP || _dspCode == BTN6W_TEMPDOWN);
    if (tempKey) _lastTempKeyMs = millis();
    if (millis() - _tempSuppressStart >= _tempSuppressMs) {
      // Suppression abgelaufen: Display zeigt Ist-Temperatur
      if (t >= 5 && t <= 50) _state.tempC = (uint8_t)t;
    } else if (_lastTempKeyMs != 0 && millis() - _lastTempKeyMs < 2000) {
      // Während und bis 2 s nach UP/DOWN zeigt die CIO die Zieltemperatur (danach noch ~1 s).
      // Das Nachlesen nach dem Loslassen ist nötig, weil die Anzeige der Taste hinterherhinkt.
      // _state.targetC absichtlich NICHT aktualisiert (kein UI-Flackern).
      if (t >= 20 && t <= 42) _confirmedTarget = (uint8_t)t;
    }
  }

  // ---------------------------------------------------------------------------
  // Drift-Erkennung: CIO meldet GRNHTR (Ziel erreicht / Standby), aber
  // unsere Isttemperatur liegt unter _confirmedTarget.
  // → CIO-internes Ziel liegt wahrscheinlich ≤ Isttemp (z. B. nach Neustart).
  // Mindest-Uptime 30 s (System stabilisieren) + Cooldown (max. 1× pro 2 min).
  // ---------------------------------------------------------------------------
  if (grnHtr && !redHtr && _state.heat &&
      _state.power && _state.tempC < _confirmedTarget &&
      millis() > 30000UL && millis() - _lastResyncMs >= _resyncCooldown) {
    _driftDetected = true;
  }
  // Nach einem Neustart ist das CIO-Ziel unbekannt. Sobald geheizt wird, einmal abgleichen,
  // damit die gespeicherte Zieltemperatur gilt und nicht die zuletzt in der CIO stehende.
  if (_targetUnsynced && _state.power && _state.heat && millis() > 30000UL) {
    _driftDetected = true;
  }

  _newData = true;
}

// ===========================================================================
// 6W – Button-Queue
// ===========================================================================
void SpaProtocol::qButton6W(uint16_t code, uint32_t durationMs, BtnQCond cond) {
  if (_btnQLen >= BTN_Q_LEN) return;
  // Countdown-Ansatz (wie Referenz CIO_6W.cpp): durationMs direkt speichern.
  // Kein kumulatives Aufsummieren – jedes Element startet seinen Timer frisch
  // sobald es vorn in der Queue steht (_frontStartMs). Das verhindert die
  // 10-Sekunden-Leerlaufzeit durch POWER+LOCK-Timeouts bei bereits erfüllten
  // Bedingungen.
  _btnQ[_btnQLen++] = { code, durationMs, cond };
}

// unlock() + Taste — identisch zur Referenz-Implementierung (CIO_6W::unlock())
//
// POWER gehalten bis _state.power == true  (max 5 s)  → sofort übersprungen wenn bereits an
// LOCK  gehalten bis _state.locked == false (max 5 s)  → sofort übersprungen wenn entsperrt
// Taste gehalten 500 ms (genug für mind. ein 0x42-Fenster)
void SpaProtocol::pressBtn6W(uint16_t btn) {
  // Schritt 1: Standby aufheben (state-basiert, wie Referenz)
  qButton6W(BTN6W_POWER, 5000, BQCOND_POWER_ON);
  // Schritt 2: Child-Lock aufheben (state-basiert, wie Referenz)
  qButton6W(BTN6W_LOCK,  5000, BQCOND_LOCK_OFF);
  // Schritt 3: eigentliche Taste
  qButton6W(btn,          500, BQCOND_NONE);
  qButton6W(BTN6W_NOBTN,  200, BQCOND_NONE);
}

// Unlock + DOWN-Folge + UP-Folge, dazu die Ist-Temperatur-Anzeige so lange unterdrücken.
void SpaProtocol::queueTargetKeys(int down, int up) {
  qButton6W(BTN6W_POWER, 5000, BQCOND_POWER_ON);
  qButton6W(BTN6W_LOCK,  5000, BQCOND_LOCK_OFF);
  qButton6W(BTN6W_NOBTN, 50);
  for (int i = 0; i < down + up && _btnQLen < BTN_Q_LEN - 4; i++) {
    qButton6W(i < down ? BTN6W_TEMPDOWN : BTN6W_TEMPUP, 200);
    qButton6W(BTN6W_NOBTN, 150);
  }
  // Lock-Budget (falls gesperrt) + Tastenzeit + 6 s, bis die CIO wieder die Ist-Temp zeigt
  uint32_t lockBudget = (_state.locked || !_state.power) ? 5000u : 0u;
  _tempSuppressStart = millis();
  _tempSuppressMs    = lockBudget + 50u + (uint32_t)(down + up) * 350u + 6000u;
}

void SpaProtocol::loop6W() {
  // Neues Statuspaket verarbeiten
  if (_newPktAvail) {
    _newPktAvail = false;
    processFrame6W();
  }

  uint32_t now = millis();

  // Button-Queue abarbeiten (Countdown-Ansatz wie Referenz CIO_6W.cpp)
  if (_btnQLen > 0) {
    // Stall-Watchdog: Queue seit > 45 s aktiv → CIO antwortet nicht → leeren.
    // 45 s reichen für die längste Sequenz: Resync (22×DOWN + 22×UP = ~14 s) +
    // Lock-Budget (~5 s) + Sicherheitspuffer. Vorher 12 s → wurde durch
    // kumulatives Timing-Artefakt (POWER+LOCK: 10 s Totzeit) vorzeitig ausgelöst.
    if (_queueStartMs == 0) _queueStartMs = now;
    if (_frontStartMs  == 0) _frontStartMs  = now;
    if (now - _queueStartMs > 45000) {
      _btnQLen      = 0;
      _queueStartMs = 0;
      _frontStartMs = 0;
      uint8_t w = 0;
      while (_pktActive && ++w < 10) delay(1);
      _dspCode = BTN6W_NOBTN;
      return;
    }

    // Bedingung prüfen: Element vorziehen sobald Zustand erfüllt ODER Countdown abgelaufen
    bool condMet = false;
    switch (_btnQ[0].cond) {
      case BQCOND_POWER_ON:  condMet = _state.power;    break;
      case BQCOND_LOCK_OFF:  condMet = !_state.locked;  break;
      default:               condMet = false;            break;
    }
    bool timeout = (now - _frontStartMs) >= _btnQ[0].durationMs;

    if (condMet || timeout) {
      for (int i = 0; i < _btnQLen - 1; i++) _btnQ[i] = _btnQ[i + 1];
      _btnQLen--;
      _frontStartMs = now;  // Countdown für nächstes Element neu starten
      // Paket-Ende abwarten bevor _dspCode geändert wird (wie Referenz-Repo)
      uint8_t w = 0;
      while (_pktActive && ++w < 10) delay(1);
      _dspCode = (_btnQLen > 0) ? _btnQ[0].code : BTN6W_NOBTN;
    } else {
      _dspCode = _btnQ[0].code;
    }
    return;  // Keine neuen Requests einreihen während Queue läuft
  }
  _queueStartMs = 0;  // Queue leer → Watchdog zurücksetzen
  _frontStartMs = 0;
  // Paket-Ende abwarten bevor auf NOBTN zurückgeschaltet wird
  {
    uint8_t w = 0;
    while (_pktActive && ++w < 10) delay(1);
  }
  _dspCode = BTN6W_NOBTN;

  // UI-Requests in Button-Events umwandeln. Immer nur EINE Taste je Durchlauf, danach zählt
  // wieder der echte Zustand: Pumpe aus schaltet die Heizung mit ab, Heizung an die Pumpe
  // mit ein. Eine vorab eingereihte zweite Taste würde das wieder umkehren.
  // Reihenfolge: erst Heizung aus, dann Pumpe, dann Heizung an.
  if (_pendHeat && !_wantHeat) {
    _pendHeat = false;
    if (_state.heat) { pressBtn6W(BTN6W_HEAT); return; }
  }
  if (_pendPump) {
    _pendPump = false;
    if (_wantPump != _state.pump) { pressBtn6W(BTN6W_PUMP); return; }
  }
  if (_pendHeat) {
    _pendHeat = false;
    if (_wantHeat != _state.heat) { pressBtn6W(BTN6W_HEAT); return; }
  }
  if (_pendBubbles) {
    _pendBubbles = false;
    if (_wantBubbles != _state.bubbles) { pressBtn6W(BTN6W_BUBBLES); return; }
  }
  // -------------------------------------------------------------------------
  // Resync: 22× DOWN (→ Anschlag 20 °C), dann UP bis zum Ziel. Nötig bei Drift und
  // beim ersten Setzen nach dem Start, weil das CIO-Ziel dann unbekannt ist.
  // -------------------------------------------------------------------------
  if (_driftDetected || (_pendTarget && _targetUnsynced)) {
    _driftDetected  = false;
    _pendTarget     = false;
    _targetUnsynced = false;
    _lastResyncMs   = now;
    _resyncCooldown = 120000UL;
    queueTargetKeys(22, max(0, (int)_wantTarget - 20));
    _confirmedTarget = _wantTarget;
    return;
  }

  // Nach einer UP/DOWN-Folge kurz warten, bis die CIO-Anzeige nachgezogen hat
  if (_pendTarget && (_lastTempKeyMs == 0 || now - _lastTempKeyMs >= 1000)) {
    _pendTarget = false;
    // diff gegen _confirmedTarget (nicht _state.targetC, das schon optimistisch gesetzt ist)
    int diff = (int)_wantTarget - (int)_confirmedTarget;
    if (diff != 0) {
      queueTargetKeys(max(0, -diff), max(0, diff));
      _confirmedTarget = _wantTarget;  // gesendet, CIO sollte folgen
    }
  }
}
