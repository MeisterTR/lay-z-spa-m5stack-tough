#include "blueconnect.h"
#include "mqtt.h"
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <algorithm>
#include <vector>

BlueConnectData   bcData;
BlueConnectConfig bcCfg;

static constexpr uint32_t BC_INTERVAL_MS = 15UL * 60000UL;

static bool     _bleInited      = false;
static bool     _readPending    = false;
static uint32_t _lastReadMs     = 0;

static volatile bool _notifyReceived = false;
static uint8_t       _rxBuf[16];

// Lesen läuft in einem eigenen Task: Verbinden + Messen dauert bis ~25 s. In loop() stünde so
// lange alles still, und der MQTT-Broker meldet das Gerät nach 15 s ohne Keepalive offline.
enum ReadState : uint8_t { RD_IDLE, RD_BUSY, RD_OK, RD_FAILED };
static volatile ReadState _readState = RD_IDLE;
static String             _readMac;   // Kopie, damit die Web-UI bcCfg ändern darf

// Blue Connect Go GATT characteristic UUIDs
static const char* WRITE_UUID = "F3300002-F0A2-9B06-0C59-1BC4763B5C00";
static const char* NOTIF_UUID = "F3300003-F0A2-9B06-0C59-1BC4763B5C00";

// ─── Config ──────────────────────────────────────────────────────────────────

void loadBlueConnectConfig() {
  Preferences p;
  p.begin("blueconn", true);
  bcCfg.enabled    = p.getBool("en",  false);
  bcCfg.macAddress = p.getString("mac", "");
  p.end();
}

void saveBlueConnectConfig() {
  Preferences p;
  p.begin("blueconn", false);
  p.putBool("en",    bcCfg.enabled);
  p.putString("mac", bcCfg.macAddress);
  p.end();
}

// ─── Parsing (11-Byte-Protokoll) ─────────────────────────────────────────────

static void parsePacket(const uint8_t* d) {
  uint16_t rawTemp = (uint16_t)d[1] | ((uint16_t)d[2] << 8);
  uint16_t rawPH   = (uint16_t)d[3] | ((uint16_t)d[4] << 8);
  uint16_t rawORP  = (uint16_t)d[5] | ((uint16_t)d[6] << 8);
  uint16_t rawCond = (uint16_t)d[7] | ((uint16_t)d[8] << 8);
  uint16_t rawBatt = (uint16_t)d[9] | ((uint16_t)d[10] << 8);

  bcData.tempC = rawTemp / 100.0f;
  bcData.pH    = (2048.0f - (float)rawPH) / 232.0f + 7.0f;
  bcData.orp   = rawORP / 4.0f - 5.0f;

  if (rawCond > 0) {
    bcData.conductivity = 1.0f / (rawCond * 0.000001f) * 1.0615f;
    bcData.salt         = bcData.conductivity * 0.5f;
  }

  // Chlor aus ORP
  float cl = (bcData.orp - 650.0f) / 200.0f * 10.0f;
  bcData.chlorine = cl < 0.0f ? 0.0f : cl;

  int battPct = ((int)rawBatt - 3400) * 100 / 240;
  bcData.battery = (uint8_t)(battPct < 0 ? 0 : battPct > 100 ? 100 : battPct);

  bcData.valid      = true;
  bcData.lastReadMs = millis();
}

// ─── BLE Notification Callback ───────────────────────────────────────────────

static void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  if (len >= 11) {
    memcpy(_rxBuf, data, 11);
    _notifyReceived = true;
  }
}

// ─── BLE Read (blockierend, max ~25 s — nur im Task aufrufen) ─────────────────

static bool doRead() {
  NimBLEClient* client = NimBLEDevice::createClient();
  client->setConnectTimeout(10);

  NimBLEAddress addr(_readMac.c_str());
  if (!client->connect(addr)) {
    NimBLEDevice::deleteClient(client);
    return false;
  }

  // Alle Services durchsuchen – robuster als feste Service-UUID
  NimBLERemoteCharacteristic* writeChar = nullptr;
  NimBLERemoteCharacteristic* notifChar = nullptr;

  std::vector<NimBLERemoteService*>* svcs = client->getServices(true);
  for (NimBLERemoteService* svc : *svcs) {
    if (!writeChar) writeChar = svc->getCharacteristic(WRITE_UUID);
    if (!notifChar) notifChar = svc->getCharacteristic(NOTIF_UUID);
    if (writeChar && notifChar) break;
  }

  bool ok = false;
  if (writeChar && notifChar && notifChar->canNotify()) {
    _notifyReceived = false;
    notifChar->subscribe(true, onNotify);
    uint8_t cmd = 0x01;
    writeChar->writeValue(&cmd, 1, true);

    uint32_t t0 = millis();
    while (!_notifyReceived && millis() - t0 < 15000) delay(50);

    ok = _notifyReceived;   // ausgewertet wird in loopBlueConnect()
  }

  client->disconnect();
  NimBLEDevice::deleteClient(client);
  return ok;
}

static void readTask(void*) {
  _readState = doRead() ? RD_OK : RD_FAILED;
  vTaskDelete(NULL);
}

// ─── Public API ──────────────────────────────────────────────────────────────

void setupBlueConnect() {
  loadBlueConnectConfig();
  // Erster BLE-Read 15 min nach dem Start
  _lastReadMs = millis();
}

void triggerBlueConnectRead() {
  _readPending = true;
}

String scanBlueConnect() {
  if (_readState == RD_BUSY) return "[]";   // Funk ist gerade mit der Messung belegt
  if (!_bleInited) {
    NimBLEDevice::init("");
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    _bleInited = true;
    delay(100);
  }

  NimBLEScan* scanner = NimBLEDevice::getScan();
  scanner->setActiveScan(true);
  scanner->setInterval(97);
  scanner->setWindow(37);
  NimBLEScanResults results = scanner->start(5, false);

  String json = "[";
  bool first = true;
  // Alle Geräte sammeln und nach RSSI sortieren (stärkstes Signal zuerst)
  struct BLEEntry { String name; String mac; int rssi; };
  std::vector<BLEEntry> entries;

  for (int i = 0; i < results.getCount(); i++) {
    NimBLEAdvertisedDevice dev = results.getDevice(i);
    String name = String(dev.getName().c_str());
    String mac  = String(dev.getAddress().toString().c_str());
    mac.toUpperCase();
    entries.push_back({name, mac, dev.getRSSI()});
  }

  // Absteigend nach RSSI sortieren
  std::sort(entries.begin(), entries.end(),
    [](const BLEEntry& a, const BLEEntry& b){ return a.rssi > b.rssi; });

  // Maximal 15 Einträge ausgeben
  int limit = entries.size() > 15 ? 15 : entries.size();
  for (int i = 0; i < limit; i++) {
    if (!first) json += ",";
    first = false;
    String name = entries[i].name;
    name.replace("\\", "\\\\");
    name.replace("\"", "\\\"");
    if (!name.length()) name = "(kein Name)";
    json += "{\"name\":\"" + name + "\",\"mac\":\"" + entries[i].mac +
            "\",\"rssi\":" + entries[i].rssi + "}";
  }
  json += "]";
  scanner->clearResults();
  return json;
}

void loopBlueConnect() {
  if (_readState == RD_BUSY) return;
  if (_readState == RD_OK) {
    parsePacket(_rxBuf);
    mqttPublishBlueConnect();
  }
  _readState = RD_IDLE;

  if (!bcCfg.enabled || bcCfg.macAddress.length() < 17) return;

  uint32_t now = millis();
  bool timeElapsed = (_lastReadMs == 0 || now - _lastReadMs >= BC_INTERVAL_MS);
  if (!timeElapsed && !_readPending) return;

  _readPending = false;
  _lastReadMs  = now;

  // NimBLE lazy initialisieren (erst nach WiFi-Connect)
  if (!_bleInited) {
    NimBLEDevice::init("");
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    _bleInited = true;
    delay(100);
  }

  _readMac   = bcCfg.macAddress;
  _readState = RD_BUSY;
  if (xTaskCreatePinnedToCore(readTask, "bcRead", 6144, nullptr, 1, nullptr, 0) != pdPASS)
    _readState = RD_IDLE;   // zu wenig RAM → nächster Versuch beim nächsten Intervall
}
