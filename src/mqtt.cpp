#include "mqtt.h"
#include "pool.h"
#include "heating.h"
#include "energy.h"
#include "blueconnect.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include <ESPmDNS.h>

extern bool    displayLocked;
extern uint8_t displayBrightness;
extern void    applyDisplaySettings();

MqttConfig mqttCfg;

static WiFiClient   _wifiClient;
static PubSubClient _mqtt(_wifiClient);

static bool     _discoverySent   = false;
static bool     _bcDiscoverySent = false;
static void     sendBlueConnectDiscovery();  // forward declaration
static uint32_t _lastReconnect   = 0;
static uint32_t _lastPublish     = 0;
static uint32_t _lastDiagPublish = 0;
static uint32_t _lastStateMs     = 0;   // Rate-Limit für mqttPublishState()
static bool     _mdnsStarted     = false;

// ─── Gecachte Topic-Strings (einmal beim Connect gebaut, danach konstant) ────
// Verhindert wiederholte malloc/free durch String-Konkatenation bei jedem
// mqttPublishState()-Aufruf (wird bis zu 50×/s vom pool-frame-Pfad aufgerufen).
static String _tState;
static String _tDiag;
static String _tAvail;

static void rebuildTopics() {
  const String& b = mqttCfg.baseTopic;
  _tState = b + "/state";
  _tDiag  = b + "/diag";
  _tAvail = b + "/availability";
}

extern void syncFromSpa();

// ─── Config ──────────────────────────────────────────────────────────────────

void loadMqttConfig() {
  Preferences p;
  p.begin("mqtt", true);
  mqttCfg.enabled   = p.getBool("en",    false);
  mqttCfg.host      = p.getString("host", "");
  mqttCfg.port      = p.getInt("port",   1883);
  mqttCfg.user      = p.getString("user", "");
  mqttCfg.password  = p.getString("pwd",  "");
  mqttCfg.clientId  = p.getString("cid",  "m5pool");
  mqttCfg.baseTopic = p.getString("base", "m5pool");
  p.end();
}

void saveMqttConfig() {
  Preferences p;
  p.begin("mqtt", false);
  p.putBool("en",       mqttCfg.enabled);
  p.putString("host",   mqttCfg.host);
  p.putInt("port",      mqttCfg.port);
  p.putString("user",   mqttCfg.user);
  p.putString("pwd",    mqttCfg.password);
  p.putString("cid",    mqttCfg.clientId);
  p.putString("base",   mqttCfg.baseTopic);
  p.end();
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

static String chipId() {
  uint32_t mac = (uint32_t)(ESP.getEfuseMac() & 0xFFFFFF);
  char buf[7];
  snprintf(buf, sizeof(buf), "%06X", mac);
  return String(buf);
}

static String devJson() {
  String mac = WiFi.macAddress();
  return String("{\"ids\":\"m5pool_") + chipId() +
         "\",\"name\":\"Lay-Z-Spa\","
         "\"mf\":\"M5Stack\","
         "\"mdl\":\"Tough Pool Controller\","
         "\"connections\":[[\"mac\",\"" + mac + "\"]],"
         "\"cu\":\"http://" + WiFi.localIP().toString() + "\"}";
}

static void pubConfig(const char* type, const char* eid, const String& payload) {
  String topic = String("homeassistant/") + type +
                 "/m5pool_" + chipId() + "_" + eid + "/config";
  _mqtt.publish(topic.c_str(), payload.c_str(), true);
}

// ─── HA Discovery ────────────────────────────────────────────────────────────

static void sendDiscovery() {
  // gecachte Topics verwenden (_tState, _tDiag, _tAvail bereits in rebuildTopics() gesetzt)
  const String& base = mqttCfg.baseTopic;
  const String& st   = _tState;
  const String& diag = _tDiag;
  const String  avty = "\"avty_t\":\"" + _tAvail + "\","
                       "\"pl_avail\":\"online\",\"pl_not_avail\":\"offline\"";
  const String  dev  = "\"dev\":" + devJson();
  const String  id   = chipId();

  // Climate
  {
    String p =
      "{\"name\":\"Whirlpool\","
      "\"uniq_id\":\"m5pool_" + id + "_climate\","
      "\"modes\":[\"off\",\"fan_only\",\"heat\"],"
      "\"mode_stat_t\":\"" + st + "\","
      "\"mode_stat_tpl\":\"{%if value_json.pump=='ON'%}{%if value_json.heat=='ON'%}heat{%else%}fan_only{%endif%}{%else%}off{%endif%}\","
      "\"mode_cmd_t\":\"" + base + "/climate/set\","
      "\"curr_temp_t\":\"" + st + "\","
      "\"curr_temp_tpl\":\"{{value_json.temp}}\","
      "\"temp_stat_t\":\"" + st + "\","
      "\"temp_stat_tpl\":\"{{value_json.target}}\","
      "\"temp_cmd_t\":\"" + base + "/target/set\","
      "\"min_temp\":20,\"max_temp\":42,\"temp_step\":1,"
      "\"temp_unit\":\"C\","
      "\"act_t\":\"" + st + "\","
      "\"act_tpl\":\"{%if value_json.heat_active=='ON'%}heating{%elif value_json.heat=='ON'%}idle{%elif value_json.pump=='ON'%}fan{%else%}off{%endif%}\","
      + avty + "," + dev + "}";
    pubConfig("climate", "climate", p);
  }

  _mqtt.loop(); delay(10);

  // Pump switch
  {
    String p =
      "{\"name\":\"Pumpe\","
      "\"uniq_id\":\"m5pool_" + id + "_pump\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.pump}}\","
      "\"cmd_t\":\"" + base + "/pump/set\","
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
      "\"stat_on\":\"ON\",\"stat_off\":\"OFF\","
      "\"icon\":\"mdi:water-pump\","
      + avty + "," + dev + "}";
    pubConfig("switch", "pump", p);
  }

  _mqtt.loop(); delay(10);

  // Heat switch
  {
    String p =
      "{\"name\":\"Heizung\","
      "\"uniq_id\":\"m5pool_" + id + "_heat\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.heat}}\","
      "\"cmd_t\":\"" + base + "/heat/set\","
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
      "\"stat_on\":\"ON\",\"stat_off\":\"OFF\","
      "\"icon\":\"mdi:fire\","
      + avty + "," + dev + "}";
    pubConfig("switch", "heat", p);
  }

  _mqtt.loop(); delay(10);

  // Bubbles switch
  {
    String p =
      "{\"name\":\"Bubbles\","
      "\"uniq_id\":\"m5pool_" + id + "_bubbles\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.bubbles}}\","
      "\"cmd_t\":\"" + base + "/bubbles/set\","
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
      "\"stat_on\":\"ON\",\"stat_off\":\"OFF\","
      "\"icon\":\"mdi:chart-bubble\","
      + avty + "," + dev + "}";
    pubConfig("switch", "bubbles", p);
  }

  _mqtt.loop(); delay(10);

  // Temperature sensor
  {
    String p =
      "{\"name\":\"Wassertemperatur\","
      "\"uniq_id\":\"m5pool_" + id + "_temp\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.temp}}\","
      "\"unit_of_meas\":\"\xc2\xb0""C\","
      "\"dev_cla\":\"temperature\","
      "\"stat_cla\":\"measurement\","
      "\"icon\":\"mdi:thermometer-water\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "temp", p);
  }

  _mqtt.loop(); delay(10);

  // Error sensor
  {
    String p =
      "{\"name\":\"Spa Fehler\","
      "\"uniq_id\":\"m5pool_" + id + "_error\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.error}}\","
      "\"icon\":\"mdi:alert-circle\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "error", p);
  }

  _mqtt.loop(); delay(10);

  // ETA sensor (Minuten bis Zieltemperatur)
  {
    String p =
      "{\"name\":\"Fertig in\","
      "\"uniq_id\":\"m5pool_" + id + "_eta\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{%if value_json.eta_min>=0%}{{value_json.eta_min}}{%elif value_json.eta_min==-2%}0{%else%}{{this.state}}{%endif%}\","
      "\"unit_of_meas\":\"min\","
      "\"icon\":\"mdi:clock-end\","
      "\"stat_cla\":\"measurement\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "eta", p);
  }

  _mqtt.loop(); delay(10);

  // Rise rate sensor (°C/h)
  {
    String p =
      "{\"name\":\"Heizrate\","
      "\"uniq_id\":\"m5pool_" + id + "_rise\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.rise_rate|round(2)}}\","
      "\"unit_of_meas\":\"\xc2\xb0""C/h\","
      "\"icon\":\"mdi:thermometer-chevron-up\","
      "\"stat_cla\":\"measurement\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "rise", p);
  }

  _mqtt.loop(); delay(10);

  // Power sensor (W)
  {
    String p =
      "{\"name\":\"Leistung\","
      "\"uniq_id\":\"m5pool_" + id + "_power\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.power_w}}\","
      "\"unit_of_meas\":\"W\","
      "\"dev_cla\":\"power\","
      "\"stat_cla\":\"measurement\","
      "\"icon\":\"mdi:flash\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "power", p);
  }

  _mqtt.loop(); delay(10);

  // Energy sensor (kWh)
  {
    String p =
      "{\"name\":\"Energie\","
      "\"uniq_id\":\"m5pool_" + id + "_energy\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.energy_kwh|round(3)}}\","
      "\"unit_of_meas\":\"kWh\","
      "\"dev_cla\":\"energy\","
      "\"stat_cla\":\"total_increasing\","
      "\"icon\":\"mdi:lightning-bolt\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "energy", p);
  }

  _mqtt.loop(); delay(10);

  // Display lock switch
  {
    String p =
      "{\"name\":\"Display-Sperre\","
      "\"uniq_id\":\"m5pool_" + id + "_disp_lock\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.disp_locked}}\","
      "\"cmd_t\":\"" + base + "/display_lock/set\","
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
      "\"stat_on\":\"ON\",\"stat_off\":\"OFF\","
      "\"icon\":\"mdi:lock\","
      + avty + "," + dev + "}";
    pubConfig("switch", "disp_lock", p);
  }

  _mqtt.loop(); delay(10);

  // Brightness number
  {
    String p =
      "{\"name\":\"Helligkeit\","
      "\"uniq_id\":\"m5pool_" + id + "_brightness\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.brightness}}\","
      "\"cmd_t\":\"" + base + "/brightness/set\","
      "\"min\":10,\"max\":255,\"step\":1,"
      "\"mode\":\"slider\","
      "\"icon\":\"mdi:brightness-6\","
      + avty + "," + dev + "}";
    pubConfig("number", "brightness", p);
  }

  _mqtt.loop(); delay(10);

  // WLAN Signalstärke (RSSI) — liest aus /diag (60s-Takt)
  {
    String p =
      "{\"name\":\"WLAN Signalst\xc3\xa4rke\","
      "\"uniq_id\":\"m5pool_" + id + "_rssi\","
      "\"stat_t\":\"" + diag + "\","
      "\"val_tpl\":\"{{value_json.rssi}}\","
      "\"unit_of_meas\":\"dBm\","
      "\"dev_cla\":\"signal_strength\","
      "\"stat_cla\":\"measurement\","
      "\"ent_cat\":\"diagnostic\","
      "\"icon\":\"mdi:wifi\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "rssi", p);
  }

  _mqtt.loop(); delay(10);

  // IP-Adresse — liest aus /diag (60s-Takt)
  {
    String p =
      "{\"name\":\"IP-Adresse\","
      "\"uniq_id\":\"m5pool_" + id + "_ip\","
      "\"stat_t\":\"" + diag + "\","
      "\"val_tpl\":\"{{value_json.ip}}\","
      "\"ent_cat\":\"diagnostic\","
      "\"icon\":\"mdi:ip-network\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "ip", p);
  }

  _mqtt.loop(); delay(10);

  // Betriebszeit (Uptime) — liest aus /diag (60s-Takt)
  {
    String p =
      "{\"name\":\"Betriebszeit\","
      "\"uniq_id\":\"m5pool_" + id + "_uptime\","
      "\"stat_t\":\"" + diag + "\","
      "\"val_tpl\":\"{{value_json.uptime}}\","
      "\"unit_of_meas\":\"s\","
      "\"dev_cla\":\"duration\","
      "\"stat_cla\":\"total_increasing\","
      "\"ent_cat\":\"diagnostic\","
      "\"icon\":\"mdi:timer-outline\","
      + avty + "," + dev + "}";
    pubConfig("sensor", "uptime", p);
  }

  _mqtt.loop(); delay(10);

  // Pool fertig (Zieltemperatur erreicht)
  {
    String p =
      "{\"name\":\"Pool fertig\","
      "\"uniq_id\":\"m5pool_" + id + "_ready\","
      "\"stat_t\":\"" + st + "\","
      "\"val_tpl\":\"{{value_json.ready}}\","
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
      "\"dev_cla\":\"running\","
      "\"icon\":\"mdi:hot-tub\","
      + avty + "," + dev + "}";
    pubConfig("binary_sensor", "ready", p);
  }

  _mqtt.loop(); delay(10);

  // Neustart-Button
  {
    String p =
      "{\"name\":\"Neustart\","
      "\"uniq_id\":\"m5pool_" + id + "_restart\","
      "\"cmd_t\":\"" + base + "/restart/set\","
      "\"pl_prs\":\"RESTART\","
      "\"ent_cat\":\"config\","
      "\"icon\":\"mdi:restart\","
      + avty + "," + dev + "}";
    pubConfig("button", "restart", p);
  }

  _discoverySent = true;
}

// ─── State ───────────────────────────────────────────────────────────────────

void mqttPublishState(bool force) {
  if (!_mqtt.connected()) return;

  // Rate-Limit: max. alle 2 Sekunden, außer force=true (z.B. nach MQTT-Befehl).
  // Ohne Limit: wird bis zu ~50×/s vom spa.hasNewData()-Pfad aufgerufen →
  // wiederholte String-malloc/free → Heap-Fragmentierung → Crash bei pushSprite().
  uint32_t now = millis();
  if (!force && (now - _lastStateMs < 2000)) return;
  _lastStateMs = now;

  const SpaState& s = spa.state();
  bool ready = s.pump && (s.tempC >= s.targetC);
  // Fehlerbeschreibung (Miami 2021 / S100101 Fehlercodes)
  const char* errDescStr = "";
  switch (s.error) {
    case  1: errDescStr = "E01: Stroemungssensor aktiv ohne Pumpenbetrieb"; break;
    case  2: errDescStr = "E02: Kein Wasserfluss - Verschlusstoepsel, Filter oder Pumpe pruefen"; break;
    case  3: errDescStr = "E03: Wassertemperatur unter 4C - erst ab 6C starten"; break;
    case  4: errDescStr = "E04: Wassertemperatur ueber 50C - abstecken, Reset, erst ab 38C neu starten"; break;
    case  5: errDescStr = "E05: Thermometer-Anschluss fehlerhaft - Kundendienst"; break;
    case  8: errDescStr = "E08: Thermoschutz ausgeloest - abstecken, Reset-Taste, neu starten"; break;
    case  9: errDescStr = "E09: 104C-Sicherung ausgefallen - Kundendienst"; break;
    case 10: errDescStr = "E10: Salzgehalt zu hoch - Wasser erneuern"; break;
    case 11: errDescStr = "E11: Salzgehalt zu niedrig - Salz nachfuellen"; break;
    case 12: errDescStr = "E12: Wasserleckage in der Pumpe - Kundendienst"; break;
    case 13: errDescStr = "E13: Signalleitung Bedienfeld/Platine getrennt - Kundendienst"; break;
    default: if (s.error > 0) errDescStr = "Unbekannter Fehlercode"; break;
  }
  // buf als static: vermeidet Stack-Allokation bei jedem Aufruf
  static char buf[500];
  snprintf(buf, sizeof(buf),
    "{\"temp\":%u,\"target\":%u,"
    "\"pump\":\"%s\",\"heat\":\"%s\",\"heat_active\":\"%s\","
    "\"bubbles\":\"%s\",\"power\":\"%s\",\"locked\":\"%s\","
    "\"error\":%u,\"error_desc\":\"%s\","
    "\"eta_min\":%ld,\"rise_rate\":%.2f,"
    "\"power_w\":%u,\"energy_kwh\":%.3f,"
    "\"disp_locked\":\"%s\",\"brightness\":%u,"
    "\"ready\":\"%s\"}",
    s.tempC, s.targetC,
    s.pump    ? "ON" : "OFF",
    s.heat    ? "ON" : "OFF",
    s.heatRed ? "ON" : "OFF",
    s.bubbles ? "ON" : "OFF",
    s.power   ? "ON" : "OFF",
    s.locked  ? "ON" : "OFF",
    s.error, errDescStr,
    (long)heatingETA.etaMin, heatingETA.riseRate,
    energyData.powerW, energyData.energyKwh,
    displayLocked ? "ON" : "OFF", displayBrightness,
    ready ? "ON" : "OFF");
  // Gecachtes Topic-String verwenden (kein malloc bei jedem Aufruf)
  _mqtt.publish(_tState.c_str(), buf, true);
}

void mqttPublishDiag() {
  if (!_mqtt.connected()) return;
  static char buf[64];
  snprintf(buf, sizeof(buf),
    "{\"rssi\":%d,\"uptime\":%lu,\"ip\":\"%s\"}",
    WiFi.RSSI(), millis() / 1000UL,
    WiFi.localIP().toString().c_str());
  _mqtt.publish(_tDiag.c_str(), buf, true);
}

// ─── Command callback ─────────────────────────────────────────────────────────

static void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String pl((char*)payload, length);
  String tp(topic);
  const String& base = mqttCfg.baseTopic;

  if      (tp == base + "/pump/set")    { spa.setPump(pl == "ON"); }
  else if (tp == base + "/heat/set")    { spa.setHeat(pl == "ON"); }
  else if (tp == base + "/bubbles/set") { spa.setBubbles(pl == "ON"); }
  else if (tp == base + "/target/set")  {
    int t = pl.toInt();
    if (t >= 20 && t <= 42) spa.setTargetTemp((uint8_t)t);
  }
  else if (tp == base + "/climate/set") {
    if (pl == "heat") {
      spa.setPump(true); spa.setHeat(true);
    } else if (pl == "fan_only") {
      spa.setPump(true); spa.setHeat(false);
    } else if (pl == "off") {
      spa.setPump(false); spa.setHeat(false);
    }
  }
  else if (tp == base + "/blueconnect/trigger") {
    triggerBlueConnectRead();
    return;  // kein syncFromSpa/publishState nötig
  }
  else if (tp == base + "/display_lock/set") {
    displayLocked = (pl == "ON");
  }
  else if (tp == base + "/brightness/set") {
    int b = pl.toInt();
    if (b >= 10 && b <= 255) {
      displayBrightness = (uint8_t)b;
      applyDisplaySettings();
    }
  }
  else if (tp == base + "/restart/set") {
    if (pl == "RESTART") {
      _mqtt.publish(_tAvail.c_str(), "offline", true);
      _mqtt.loop();
      delay(200);
      ESP.restart();
    }
    return;
  }
  syncFromSpa();
  mqttPublishState(true);  // force: sofortiges Update nach MQTT-Befehl
}

// ─── Connect ─────────────────────────────────────────────────────────────────

static bool doConnect() {
  // Topics einmalig aufbauen (gecachte Strings für publish/subscribe)
  rebuildTopics();

  const char* lwt = _tAvail.c_str();
  bool ok;
  if (mqttCfg.user.length() > 0) {
    ok = _mqtt.connect(mqttCfg.clientId.c_str(),
                       mqttCfg.user.c_str(), mqttCfg.password.c_str(),
                       lwt, 0, true, "offline");
  } else {
    ok = _mqtt.connect(mqttCfg.clientId.c_str(),
                       nullptr, nullptr,
                       lwt, 0, true, "offline");
  }
  if (ok) {
    _mqtt.publish(lwt, "online", true);
    const String& b = mqttCfg.baseTopic;
    _mqtt.subscribe((b + "/pump/set").c_str());
    _mqtt.subscribe((b + "/heat/set").c_str());
    _mqtt.subscribe((b + "/bubbles/set").c_str());
    _mqtt.subscribe((b + "/target/set").c_str());
    _mqtt.subscribe((b + "/climate/set").c_str());
    _mqtt.subscribe((b + "/display_lock/set").c_str());
    _mqtt.subscribe((b + "/brightness/set").c_str());
    _mqtt.subscribe((b + "/blueconnect/trigger").c_str());
    _mqtt.subscribe((b + "/restart/set").c_str());
    _discoverySent   = false;
    _bcDiscoverySent = false;
    _lastStateMs     = 0;   // Ersten publish sofort erlauben
  }
  return ok;
}

// ─── Public API ──────────────────────────────────────────────────────────────

bool mqttConnected() {
  return _mqtt.connected();
}

String mqttScanBrokers() {
  if (!_mdnsStarted) {
    MDNS.begin(mqttCfg.clientId.c_str());
    _mdnsStarted = true;
  }
  String json = "[";
  int n = MDNS.queryService("mqtt", "tcp");
  for (int i = 0; i < n; i++) {
    if (i > 0) json += ",";
    String host = MDNS.hostname(i);
    String ip   = MDNS.IP(i).toString();
    host.replace("\"", "\\\"");
    json += "{\"host\":\"" + host + "\","
            "\"ip\":\"" + ip + "\","
            "\"port\":" + MDNS.port(i) + "}";
  }
  json += "]";
  return json;
}

void setupMqtt() {
  if (mqttCfg.host.length() == 0) return;
  _mqtt.setServer(mqttCfg.host.c_str(), mqttCfg.port);
  _mqtt.setCallback(mqttCallback);
  // 1536 → 1024: spart 512 Bytes Heap. State (420 B) und Discovery (< 1000 B)
  // passen beide rein. Mit WiFi+MQTT ist interner Heap oft knapp.
  _mqtt.setBufferSize(1024);
  if (_mqtt.connected()) _mqtt.disconnect();
  _discoverySent  = false;
  _lastReconnect  = 0;
}

void loopMqtt() {
  if (!mqttCfg.enabled || mqttCfg.host.length() == 0) return;
  if (WiFi.status() != WL_CONNECTED) return;

  if (!_mqtt.connected()) {
    uint32_t now = millis();
    if (now - _lastReconnect > 5000) {
      _lastReconnect = now;
      doConnect();
    }
    return;
  }

  _mqtt.loop();

  if (!_discoverySent) {
    sendDiscovery();
    mqttPublishState();
    mqttPublishDiag();
    _lastDiagPublish = millis();
    if (bcCfg.enabled && bcCfg.macAddress.length() >= 17 && !_bcDiscoverySent)
      sendBlueConnectDiscovery();
    return;
  }

  if (millis() - _lastPublish > 30000) {
    _lastPublish = millis();
    mqttPublishState();
  }

  if (millis() - _lastDiagPublish > 60000) {
    _lastDiagPublish = millis();
    mqttPublishDiag();
  }
}

// ─── Blue Connect ─────────────────────────────────────────────────────────────

static String bcDevJson() {
  String mac = bcCfg.macAddress;
  mac.replace(":", "");
  mac.toUpperCase();
  String id = mac.length() >= 6 ? mac.substring(mac.length() - 6) : mac;
  return String("{\"ids\":\"blueconnect_") + id +
         "\",\"name\":\"Blue Connect Go\","
         "\"mf\":\"Blue Riiot\","
         "\"mdl\":\"Blue Connect Go\","
         "\"via_device\":\"m5pool_" + chipId() + "\"}";
}

static void sendBlueConnectDiscovery() {
  if (!bcCfg.enabled) return;

  String mac = bcCfg.macAddress;
  mac.replace(":", "");
  mac.toUpperCase();
  String bcId = mac.length() >= 6 ? mac.substring(mac.length() - 6) : "BCGO";

  const String& base = mqttCfg.baseTopic;
  const String  st   = base + "/blueconnect/state";
  const String  avty = "\"avty_t\":\"" + base + "/availability\","
                       "\"pl_avail\":\"online\",\"pl_not_avail\":\"offline\"";
  const String  dev  = "\"dev\":" + bcDevJson();

  auto pub = [&](const char* type, const char* eid, const String& p) {
    String topic = String("homeassistant/") + type +
                   "/blueconnect_" + bcId + "_" + eid + "/config";
    _mqtt.publish(topic.c_str(), p.c_str(), true);
    _mqtt.loop(); delay(10);
  };

  pub("sensor", "temp",
    "{\"name\":\"Wassertemperatur\","
    "\"uniq_id\":\"bc_" + bcId + "_temp\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.temp|round(1)}}\","
    "\"unit_of_meas\":\"\xc2\xb0""C\","
    "\"dev_cla\":\"temperature\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:thermometer-water\","
    + avty + "," + dev + "}");

  pub("sensor", "ph",
    "{\"name\":\"pH\","
    "\"uniq_id\":\"bc_" + bcId + "_ph\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.ph|round(2)}}\","
    "\"unit_of_meas\":\"pH\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:ph\","
    + avty + "," + dev + "}");

  pub("sensor", "orp",
    "{\"name\":\"ORP\","
    "\"uniq_id\":\"bc_" + bcId + "_orp\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.orp|round(0)}}\","
    "\"unit_of_meas\":\"mV\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:flash\","
    + avty + "," + dev + "}");

  pub("sensor", "chlorine",
    "{\"name\":\"Chlor\","
    "\"uniq_id\":\"bc_" + bcId + "_cl\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.chlorine|round(2)}}\","
    "\"unit_of_meas\":\"mg/L\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:beaker-outline\","
    + avty + "," + dev + "}");

  pub("sensor", "cond",
    "{\"name\":\"Leitf\xc3\xa4higkeit\","
    "\"uniq_id\":\"bc_" + bcId + "_cond\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.cond|round(0)}}\","
    "\"unit_of_meas\":\"\xc2\xb5S/cm\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:water-opacity\","
    + avty + "," + dev + "}");

  pub("sensor", "salt",
    "{\"name\":\"Salz\","
    "\"uniq_id\":\"bc_" + bcId + "_salt\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.salt|round(0)}}\","
    "\"unit_of_meas\":\"ppm\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:shaker-outline\","
    + avty + "," + dev + "}");

  pub("sensor", "battery",
    "{\"name\":\"Akku\","
    "\"uniq_id\":\"bc_" + bcId + "_bat\","
    "\"stat_t\":\"" + st + "\","
    "\"val_tpl\":\"{{value_json.battery}}\","
    "\"unit_of_meas\":\"%\","
    "\"dev_cla\":\"battery\","
    "\"stat_cla\":\"measurement\","
    "\"icon\":\"mdi:battery\","
    + avty + "," + dev + "}");

  // Messung-Button
  pub("button", "measure",
    "{\"name\":\"Messung starten\","
    "\"uniq_id\":\"bc_" + bcId + "_measure\","
    "\"cmd_t\":\"" + base + "/blueconnect/trigger\","
    "\"pl_prs\":\"TRIGGER\","
    "\"icon\":\"mdi:refresh\","
    + avty + "," + dev + "}");

  _bcDiscoverySent = true;
}

void mqttPublishBlueConnect() {
  if (!_mqtt.connected() || !bcData.valid) return;

  if (!_bcDiscoverySent) sendBlueConnectDiscovery();

  char buf[192];
  snprintf(buf, sizeof(buf),
    "{\"temp\":%.1f,\"ph\":%.2f,\"orp\":%.0f,"
    "\"chlorine\":%.2f,\"cond\":%.0f,\"salt\":%.0f,\"battery\":%u}",
    bcData.tempC, bcData.pH, bcData.orp,
    bcData.chlorine, bcData.conductivity, bcData.salt, bcData.battery);

  _mqtt.publish((mqttCfg.baseTopic + "/blueconnect/state").c_str(), buf, true);
}
