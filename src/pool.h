#pragma once
#include <Arduino.h>
#include <HardwareSerial.h>

// ---------------------------------------------------------------------------
// SpaProtocol — Lay-Z-Spa / Bestway Pool-Anbindung
//
// 6W (Miami 2021, S100101) = TYPE1-Protokoll:
//   - CLK: CHANGE-ISR (Lesen auf steigend, Schreiben auf fallend)
//   - Daten: LSB-first, 8 Bits → 1 Byte, 11 Bytes = komplettes Statuspaket
//   - DATA: bidirektional (INPUT zum Lesen, OUTPUT zum Button-Senden)
//   - Pins Port C: CLK=G13, DATA=G14, CS=G26 (Port B)
//
// 4W (Legacy) = UART 9600 Baud, 7-Byte-Frame
// ---------------------------------------------------------------------------

struct SpaState {
  uint8_t tempC   = 0;     // Ist-Temperatur °C
  uint8_t targetC = 38;    // Soll-Temperatur °C (lokal verwaltet)
  bool    pump    = false;
  bool    heat    = false;  // Heizung eingeschaltet (grün ODER rot)
  bool    heatRed = false;  // Heizelement heizt aktiv (LED rot)
  bool    bubbles = false;
  uint8_t error   = 0;     // 0 = kein Fehler
  bool    power   = false;
  bool    locked  = false;
};

class SpaProtocol {
public:
  // model:   1 = Miami 2021 (6W), 0 = Legacy (4W)
  // targetC: gespeicherte Zieltemperatur. Die CIO meldet ihr eigenes Ziel nicht, deshalb
  //          wird es nach dem Start einmal abgeglichen (sobald die Heizung an ist).
  void begin(int model, uint8_t targetC);
  void loop();

  const SpaState& state() const { return _state; }
  bool hasNewData() { bool r = _newData; _newData = false; return r; }

  void setPump(bool on);
  void setHeat(bool on);
  void setBubbles(bool on);
  void setTargetTemp(uint8_t degC);

  // Debug-Zugang für Konsole
  uint32_t dbgCsCount()      const { return _dbgCsCount;      }
  uint32_t dbgPktCount()     const { return _dbgPktCount;     }
  uint32_t dbgDataOutCount() const { return _dbgDataOutCount; }
  uint8_t  dbgLastByteCnt()  const { return _cioCmdMatch;     }  // letzter Bytezähler
  uint16_t dbgDspCode()      const { return _dspCode;         }
  int      dbgBtnQLen()      const { return _btnQLen;         }
  bool     dbgPendPump()     const { return _pendPump;        }
  void qButtonDirect(uint16_t code, uint32_t ms) { qButton6W(code, ms, BQCOND_NONE); }
  void     dbgRaw(uint8_t out[11]) const {
    for (int i = 0; i < 11; i++) out[i] = _finalPayload[i];
  }

  // Public für ISR-Wrapper – nicht direkt aufrufen
  // IRAM_ATTR: MUSS in IRAM liegen, da CLK/CS-ISR aus Cache-losen Kontexten
  // aufgerufen werden kann (z.B. während SPI-Display-Transfer). Ohne IRAM_ATTR
  // → "Cache disabled but cached memory region accessed" → Absturz.
  void IRAM_ATTR _isr_clkChange();
  void IRAM_ATTR _isr_csChange();

private:
  // --- 4W ---
  void loop4W();
  bool read4W();
  void generate4WPayload();

  // --- 6W ---
  void loop6W();
  void processFrame6W();
  // Bedingungen für state-basierte Queue-Einträge (wie Referenz-Repo)
  enum BtnQCond : uint8_t {
    BQCOND_NONE = 0,   // rein zeitbasiert
    BQCOND_POWER_ON,   // advance sobald _state.power == true
    BQCOND_LOCK_OFF,   // advance sobald _state.locked == false
  };

  void qButton6W(uint16_t code, uint32_t durationMs, BtnQCond cond = BQCOND_NONE);
  void pressBtn6W(uint16_t code);   // unlock() + Taste
  void queueTargetKeys(int down, int up);   // unlock() + DOWN/UP-Folge

  // ---- Zustand ----
  SpaState      _state;
  volatile bool _newData = false;
  int           _model   = 1;

  // ---- Pins ----
  int _pinClk  = 13;
  int _pinData = 14;
  int _pinCS   = 26;

  // ---- UI-Requests ----
  volatile bool    _pendPump    = false;
  volatile bool    _pendHeat    = false;
  volatile bool    _pendBubbles = false;
  volatile bool    _pendTarget  = false;
  bool    _wantPump    = false;
  bool    _wantHeat    = false;
  bool    _wantBubbles = false;
  uint8_t _wantTarget  = 38;

  // ---- 4W intern ----
  HardwareSerial* _ser4W = nullptr;
  uint8_t  _tx4W[7]   = { 0xFE, 0x01, 0x00, 0x30, 0x00, 0x00, 0xFF };
  bool     _heatRed4W = false;
  uint8_t  _heatMask  = 0;
  uint32_t _heater2Ms = 0;
  uint32_t _prevMs    = 0;

  // ---- 6W ISR-Variablen (volatile) ----
  volatile bool    _pktActive      = false;
  volatile bool    _dataIsOutput   = false;
  volatile uint8_t _rxByte         = 0;
  volatile uint8_t _bitCnt         = 0;
  volatile uint8_t _localByteCnt   = 0;   // Bytes im aktuellen CS-Paket
  volatile uint8_t _lastRxByte     = 0;   // Letztes vollständiges Byte
  volatile uint8_t _cioCmdMatch    = 0;   // STATE: 0=wait 0x01, 1=wait 0x40, 2=data, 3=bright
  volatile uint8_t _payloadIdx     = 0;   // Bytes gesammelt in State 2
  volatile uint8_t _rxPayload[11]    = {};  // CLK-ISR: laufender Rahmen (Fallback)
  volatile uint8_t _accBuf[11]       = {};  // CS-ISR: byteweise Akkumulation
  volatile uint8_t _finalPayload[11] = {};
  volatile bool    _newPktAvail    = false;
  volatile uint16_t _dspCode      = 0x1B1B;
  volatile uint8_t  _sendBit      = 8;    // HIGH byte first (bit 8→15, then 0→7)
  // Debug-Zähler
  volatile uint32_t _dbgCsCount      = 0;
  volatile uint32_t _dbgPktCount     = 0;
  volatile uint32_t _dbgDataOutCount = 0;  // Wie oft 0x42 empfangen → Output-Modus

  // Snapshot des Button-Codes für eine laufende 16-Bit-Übertragung
  // Verhindert, dass loop6W() _dspCode mid-transmission überschreibt (Race Condition)
  volatile uint16_t _txCode = 0x1B1B;

  // Start + Dauer statt Endzeitpunkt: bleibt beim millis()-Überlauf nach 49 Tagen korrekt
  uint32_t _tempSuppressStart = 0;  // ab hier zeigt das CIO-Display das Ziel, nicht die Ist-Temp
  uint32_t _tempSuppressMs    = 0;
  uint32_t _lastTempKeyMs     = 0;  // letzter Zeitpunkt mit aktiver UP/DOWN-Taste
  uint32_t _queueStartMs      = 0;  // Queue-Stall-Watchdog: wann wurde Queue befüllt
  uint32_t _frontStartMs      = 0;  // Countdown: wann wurde vorderstes Queue-Element aktiv
  uint32_t _errorLatchMs      = 0;  // Letzter Zeitpunkt eines erkannten Fehlercodes
  uint8_t  _confirmedTarget   = 38; // Zuletzt tatsächlich an CIO gesendeter Zielwert

  // ---- Drift-Erkennung / Auto-Resync ----
  // CIO meldet GRNHTR (Standby), aber _state.tempC < _confirmedTarget
  // → internes CIO-Ziel ist wahrscheinlich auf oder unter Isttemperatur
  // → vollständige Resync: DOWN bis 20 °C, dann UP bis _confirmedTarget
  bool     _driftDetected   = false;
  uint32_t _lastResyncMs    = 0;     // Cooldown: max 1 Resync pro 2 Minuten
  uint32_t _resyncCooldown  = 0;     // 0 bis zum ersten Resync
  bool     _targetUnsynced  = true;  // CIO-Ziel seit dem Start noch nicht abgeglichen

  // ---- 6W Button-Queue ----
  struct Btn6W { uint16_t code; uint32_t durationMs; BtnQCond cond; };
  // Max-Sequenz: POWER+LOCK+NOBTN(3) + DOWN 22×2(44) + UP 22×2(44) = 91 → 96
  static constexpr int BTN_Q_LEN = 96;
  Btn6W _btnQ[BTN_Q_LEN];
  int   _btnQLen = 0;
};

extern SpaProtocol spa;
