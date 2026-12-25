// M5Stack Tough — Lay-Z-Spa Miami 2021 Pool-Controller
// Firmware: FW_VERSION (siehe version.h / CHANGELOG.md)
#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <esp_system.h>     // esp_reset_reason()
#include <freertos/task.h>  // uxTaskGetStackHighWaterMark()
#include "version.h"
#include "config.h"
#include "pool.h"
#include "webui.h"
#include "mqtt.h"
#include "heating.h"
#include "energy.h"
#include "blueconnect.h"

void checkWifiStatus();
void setupOTA();

M5Canvas canvas(&M5.Display);

// --- Pool-Display-Cache (wird aus spa.state() befüllt) ---
float currentTemp = 0.0;
float targetTemp  = 38.0;
bool  isPumpOn    = false;
bool  isHeaterOn  = false;
bool  isBubblesOn = false;

void syncFromSpa() {
  const SpaState& s = spa.state();
  currentTemp = s.tempC;
  targetTemp  = s.targetC;
  isPumpOn    = s.pump;
  isHeaterOn  = s.heat;
  isBubblesOn = s.bubbles;
}

// Config State
int     pumpModel         = 1;    // 1 = Miami 2021, 0 = Legacy
bool    configured        = false; // false = leere NVS, Setup-Assistent zeigen
bool    displayLocked     = false;
uint8_t displayBrightness = 128;
String wifiStatus = "Getrennt";
String scannedSSIDs[20];
int numSSIDs = 0;
int wifiScanOffset = 0;
int settingsOffset = 0;
bool wifiScanLoaded = false;
String targetSSID = "";
String wifiPwd = "";
String deviceHostname = "m5pool";
bool   ssEnabled      = true;

// --- Screensaver ---
static constexpr uint32_t SS_TIMEOUT_MS = 5UL * 60UL * 1000UL;
static constexpr uint8_t  SS_DIM_BR     = 10;
#define SS_BG_HOT   0xD165   // Material Red 700   #D32F2F
#define SS_BG_DONE  0x3C67   // Material Green 700 #388E3C
enum SSMode { SS_OFF, SS_DIM, SS_BLANK, SS_HEAT };
static SSMode   _ssMode         = SS_OFF;
static uint32_t _lastActivityMs = 0;
int  kbdLayer = 0;   // 0 = klein, 1 = groß, 2 = Sonderzeichen
int soundLevel = 0; // 0 = Vibration only, 1 = Leise, 2 = Mittel, 3 = Laut

// --- Temperaturverlauf 24h (5-Minuten-Raster → 288 Samples) ---
// Kein static: webui.cpp greift per extern darauf zu (/api/temphistory)
uint8_t  tempHistory[288] = {};
uint16_t tempHistoryIdx   = 0;
uint16_t tempHistoryCount = 0;
static uint32_t lastTempSampleMs = 0;

// App Routing
enum Page { MAIN, SETTINGS, WIZARD_1, WIFI_SCAN, WIFI_KBD, SOUND_SETTINGS, DEBUG_CONSOLE, GRAPH };
Page currentPage = MAIN;

// Exakte RGB565 Konvertierungen für das Home Assistant Design
#define HA_BG       0x1082  // #101114
#define HA_CARD     0x18E3  // #1C1C1E
#define HA_BORDER   0x2965  // #2C2C2E
#define HA_BLUE     0x055E  // #03A9F4
#define HA_ORANGE   0xFC00  // #FF9800
#define HA_TEXT     0xFFFF  // #FFFFFF
#define HA_GREY     0x7B6D  // #757575
#define HA_GREEN    0x07E0  // #00FF00
#define HA_RED      0xF800  // #FF0000

// Scrollbar-Layout (~5mm breit)
#define SB_W  38
#define SB_X  (320 - SB_W)   // 282
#define LIST_Y 42             // Listbereich beginnt unter dem Header

// Footer-Layout (3 gleich breite Tasten, feste 1/3-Aufteilung)
#define FOOTER_Y  207
#define FOOTER_H   30
#define FB_W      100   // Breite jeder Footer-Taste
#define FB_X1      10   // linke Taste
#define FB_X2     110   // mittlere Taste
#define FB_X3     210   // rechte Taste (immer Zurück = "<<--")

void drawFooterBtn(int x, const char* lbl, uint32_t border, bool filled) {
  uint32_t bg = filled ? border : HA_CARD;
  uint32_t fg = filled ? HA_TEXT : border;
  canvas.fillRoundRect(x, FOOTER_Y, FB_W, FOOTER_H, 6, bg);
  canvas.drawRoundRect(x, FOOTER_Y, FB_W, FOOTER_H, 6, border);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(fg);
  canvas.setTextDatum(middle_center);
  canvas.drawString(lbl, x + FB_W / 2, FOOTER_Y + FOOTER_H / 2);
}

void drawHeader(const char* title, bool isMain) {
  canvas.fillRect(0, 0, 320, 34, HA_CARD);
  canvas.drawFastHLine(0, 34, 320, HA_BORDER);
  
  if (isMain) {
    // WiFi Status Dot (first)
    uint16_t wifiColor = HA_RED;
    if (WiFi.status() == WL_CONNECTED) wifiColor = HA_GREEN;
    else if (wifiStatus == "Verbinden...") wifiColor = HA_ORANGE;
    canvas.fillCircle(12, 17, 4, wifiColor);
    
    // MQTT-/HA-Status (second)
    canvas.fillCircle(24, 17, 4, mqttConnected() ? HA_GREEN : HA_RED);
    
    // Verlauf-Icon (3 aufsteigende Balken) — öffnet GRAPH-Seite
    canvas.fillRect(259, 22, 4, 8,  HA_GREY);
    canvas.fillRect(265, 17, 4, 13, HA_GREY);
    canvas.fillRect(271, 12, 4, 18, HA_GREY);

    // Settings Icon Simulation (Zahnrad)
    canvas.drawCircle(300, 17, 8, HA_GREY);
    canvas.drawCircle(300, 17, 7, HA_GREY);
    canvas.drawCircle(300, 17, 4, HA_GREY);
  }
  
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(HA_TEXT);
  canvas.setTextDatum(middle_center);
  canvas.drawString(title, 160, 17);
}

void drawHACard(int x, int y, int w, int h, bool active, uint32_t activeColor) {
  canvas.fillRoundRect(x, y, w, h, 8, HA_CARD);
  if (active) {
    canvas.drawRoundRect(x, y, w, h, 8, activeColor);
    canvas.fillRect(x, y + 8, 4, h - 16, activeColor); // Linker Farb-Balken
  } else {
    canvas.drawRoundRect(x, y, w, h, 8, HA_BORDER);
  }
}

void drawSimpleButton(int x, int y, int w, int h, const char* label, uint32_t bgColor, uint32_t textColor) {
  canvas.fillRoundRect(x, y, w, h, 6, bgColor);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(textColor);
  canvas.setTextDatum(middle_center);
  canvas.drawString(label, x + w/2, y + h/2);
}

void drawIconPump(int x, int y, uint32_t color) {
  // Wassertropfen (Material "water_drop") — 18×19 px, Mittelpunkt bei x+9
  canvas.fillTriangle(x + 2, y + 12, x + 16, y + 12, x + 9, y + 0, color);
  canvas.fillCircle(x + 9, y + 13, 6, color);
}

void drawIconHeat(int x, int y, uint32_t color) {
  // Flamme (Material "local_fire_department") — Körper + rechter Lappen + dunkler Kern
  canvas.fillCircle(x + 9,  y + 14, 5, color);                              // Basis
  canvas.fillTriangle(x + 3, y + 15, x + 15, y + 15, x + 9, y + 2, color); // Körper
  canvas.fillCircle(x + 13, y + 9,  4, color);                              // rechter Lappen
  canvas.fillCircle(x + 9,  y + 13, 3, HA_CARD);                            // innerer Kern
  canvas.fillTriangle(x + 6, y + 13, x + 12, y + 13, x + 9, y + 8, HA_CARD);
}

void drawIconBubbles(int x, int y, uint32_t color) {
  // Blasen (Material "bubble_chart") — 3 Kreise unterschiedlicher Größe
  canvas.fillCircle(x + 5,  y + 13, 5, color);
  canvas.fillCircle(x + 14, y + 11, 6, color);
  canvas.fillCircle(x + 9,  y + 3,  4, color);
}

// Ebenen der Bildschirmtastatur: klein, groß, Sonderzeichen. Zusammen alle druckbaren
// ASCII-Zeichen, damit jedes WLAN-Passwort eingegeben werden kann.
// Steuercodes: \x01 = Umschalten, \x02 = Sonderzeichen, \x03 = leere Taste, \x81/\x82 = ö/Ö
const char* const KEYS[3][4] = {
  { "1234567890", "qwertzuiop", "asdfghjkl\x81", "\x01yxcvbnm\x02 " },
  { "1234567890", "QWERTZUIOP", "ASDFGHJKL\x82", "\x01YXCVBNM\x02 " },
  { "!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "\x01}~\x03\x03\x03\x03\x03\x02 " },
};

void drawScrollbar(int trackY, int trackH, int totalItems, int visibleCount, int offset) {
  canvas.fillRoundRect(SB_X, trackY, SB_W, trackH, SB_W / 2, HA_CARD);
  canvas.drawRoundRect(SB_X, trackY, SB_W, trackH, SB_W / 2, HA_BORDER);
  if (totalItems > visibleCount) {
    int thumbH = max(SB_W, trackH * visibleCount / totalItems);
    int thumbY = trackY + (trackH - thumbH) * offset / (totalItems - visibleCount);
    canvas.fillRoundRect(SB_X + 4, thumbY + 4, SB_W - 8, thumbH - 8, (SB_W - 8) / 2, HA_BLUE);
  }
}

void renderWifiScan() {
  const int VISIBLE  = 4;
  const int ITEM_H   = 38;
  const int SLOT_H   = 40;
  const int AREA_H   = VISIBLE * SLOT_H - 2;  // 158
  const int ITEM_X   = 10;
  const int ITEM_W   = SB_X - ITEM_X - 2;     // 270

  canvas.fillScreen(HA_BG);
  drawHeader("WIFI-Suche", false);

  drawScrollbar(LIST_Y, AREA_H, 0, VISIBLE, 0);  // leerer Track während Scan

  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextColor(HA_TEXT);
  canvas.setTextDatum(middle_center);
  canvas.drawString("Netzwerke werden gesucht", ITEM_X + ITEM_W / 2, LIST_Y + AREA_H / 2);
  canvas.pushSprite(0, 0);
  M5.update();

if (!wifiScanLoaded) {
    // 1. Sicherstellen, dass das Modul im Station-Mode ist
    WiFi.mode(WIFI_STA);

    // 2. Verbindung trennen – sonst blockiert der Scan.
    //    Vorher SSID/Passwort sichern, damit wir danach wiederverbinden.
    bool wasConnected = (WiFi.status() == WL_CONNECTED);
    WiFi.disconnect();

    // 3. ESP32 kurz Zeit geben, das Radio umzuschalten
    delay(100);

    // 4. Blockierender Scan (~2-5 s). WiFi.scanNetworks() nutzt intern
    //    FreeRTOS-Delays (kein WDT-Problem), aber spa.loop() wird nicht
    //    aufgerufen – Pool-Protokoll läuft weiterhin via ISR.
    int n = WiFi.scanNetworks();

    // n kann -1 sein (Fehler).
    if (n < 0) {
      numSSIDs = 0;
    } else {
      numSSIDs = (n > 20) ? 20 : n;
      for (int i = 0; i < numSSIDs; i++) {
        scannedSSIDs[i] = WiFi.SSID(i);
      }
    }
    wifiScanLoaded = true;

    // 5. WiFi nach Scan wiederherstellen (disconnect() oben hat Autoconnect
    //    abgeschaltet). Ohne Reconnect verliert das Gerät dauerhaft MQTT/OTA.
    if (wasConnected || targetSSID.length() > 0) {
      WiFi.setHostname(deviceHostname.c_str());
      WiFi.begin(targetSSID.c_str(), wifiPwd.c_str());
      wifiStatus = "Verbinden...";
    }
  }

  canvas.fillRect(ITEM_X, LIST_Y, ITEM_W, AREA_H, HA_BG);
  drawScrollbar(LIST_Y, AREA_H, numSSIDs, VISIBLE, wifiScanOffset);

  canvas.setFont(&fonts::FreeSans9pt7b);
  if (numSSIDs == 0) {
    canvas.setTextColor(HA_GREY);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Keine Netzwerke gefunden", ITEM_X + ITEM_W / 2, LIST_Y + AREA_H / 2);
    drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
    canvas.pushSprite(0, 0);
    return;
  }

  int displayCount = min(numSSIDs - wifiScanOffset, VISIBLE);
  for (int i = 0; i < displayCount; i++) {
    int yPos = LIST_Y + i * SLOT_H;
    canvas.fillRoundRect(ITEM_X, yPos, ITEM_W, ITEM_H, 6, HA_CARD);
    canvas.drawRoundRect(ITEM_X, yPos, ITEM_W, ITEM_H, 6, HA_BORDER);
    canvas.setTextColor(HA_TEXT);
    canvas.setTextDatum(middle_left);
    String name = scannedSSIDs[wifiScanOffset + i];
    if (name.length() > 23) name = name.substring(0, 20) + "...";
    canvas.drawString(name, ITEM_X + 8, yPos + ITEM_H / 2);
  }
  drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

void renderKeyboard() {
  canvas.fillScreen(HA_BG);
  drawHeader(targetSSID.c_str(), false);

  canvas.fillRoundRect(10, 42, 300, 36, 6, HA_CARD);
  canvas.drawRoundRect(10, 42, 300, 36, 6, HA_BORDER);
  canvas.setTextDatum(middle_left);
  if (wifiPwd.length() == 0) {
    canvas.setTextColor(HA_GREY);
    canvas.drawString("Passwort eingeben", 18, 60);
  } else {
    canvas.setTextColor(HA_TEXT);
    String shown = wifiPwd;   // lange Passwörter: das Ende zeigen
    while (canvas.textWidth(shown) > 280) shown.remove(0, 1);
    canvas.drawString(shown, 18, 60);
  }

  // Pitch 29px, Höhe 26px → Zeile 3 endet bei y=90+3*29+26=203, Footer ab 207
  const int KBD_PITCH = 29;
  const int KBD_H     = 26;
  int startY = 90;
  for (int row = 0; row < 4; row++) {
    for (int col = 0; col < 10; col++) {
      int x = 8 + col * 30;
      int y = startY + row * KBD_PITCH;
      char key = KEYS[kbdLayer][row][col];
      canvas.fillRoundRect(x, y, 28, KBD_H, 4, HA_CARD);
      canvas.drawRoundRect(x, y, 28, KBD_H, 4, HA_BORDER);
      canvas.setTextColor(HA_TEXT);
      canvas.setTextDatum(middle_center);
      if      (key == '\x01') canvas.drawString("SH", x + 14, y + KBD_H / 2);
      else if (key == '\x02') canvas.drawString(kbdLayer == 2 ? "ab" : "#+", x + 14, y + KBD_H / 2);
      else if (key == '\x03') { /* leer – kein Inhalt */ }
      else if (key == ' ')    canvas.drawFastHLine(x + 6, y + KBD_H - 8, 16, HA_TEXT);  // Leertaste
      else if (key == '\x81') canvas.drawString("\xc3\xb6", x + 14, y + KBD_H / 2);
      else if (key == '\x82') canvas.drawString("\xc3\x96", x + 14, y + KBD_H / 2);
      else { char tmp[2] = {key, 0}; canvas.drawString(tmp, x + 14, y + KBD_H / 2); }
    }
  }
  drawFooterBtn(FB_X1, "<-",   HA_BLUE, false);
  drawFooterBtn(FB_X2, "OK",   HA_BLUE, true);
  drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

void renderHeatScreensaver() {
  bool done = (currentTemp >= targetTemp) || (heatingETA.etaMin == -2);
  uint16_t bg = done ? SS_BG_DONE : SS_BG_HOT;

  canvas.fillScreen(bg);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(0xFFFF);

  // Große Ist-Temperatur (2× skaliert)
  canvas.setTextSize(2);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.drawString(String(currentTemp, 1) + "°C", 160, 88);
  canvas.setTextSize(1);

  if (done) {
    canvas.drawString("Ziel erreicht!", 160, 168);
  } else {
    // ETA
    canvas.drawString(etaToString(), 160, 158);
    // Labels
    canvas.setFont(&fonts::FreeSans9pt7b);
    canvas.setTextColor(0xDEDB);
    canvas.drawString("bis Zieltemperatur", 160, 195);
    canvas.drawString("Ziel: " + String((int)targetTemp) + "°C", 160, 218);
  }

  canvas.pushSprite(0, 0);
}

// Zeichnet Temperaturverlauf in beliebigem Bereich — für Display-GRAPH-Seite
void renderTempGraph(int gx, int gy, int gw, int gh) {
  canvas.fillRoundRect(gx, gy, gw, gh, 6, HA_CARD);
  canvas.drawRoundRect(gx, gy, gw, gh, 6, HA_BORDER);

  const int px = gx + 8, py = gy + 8;
  const int pw = gw - 16, ph = gh - 16;

  if (tempHistoryCount < 2) {
    canvas.setFont(&fonts::FreeSans9pt7b);
    canvas.setTextColor(HA_GREY);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Daten werden gesammelt ...", gx + gw / 2, gy + gh / 2);
    return;
  }

  // Dynamische Y-Skalierung
  int tMin = 200, tMax = 0;
  for (int i = 0; i < (int)tempHistoryCount; i++) {
    int idx = ((int)tempHistoryIdx - (int)tempHistoryCount + i + 288) % 288;
    int t = tempHistory[idx];
    if (t < tMin) tMin = t;
    if (t > tMax) tMax = t;
  }
  if (tMax - tMin < 2) { tMin = max(0, tMin - 1); tMax = min(60, tMax + 1); }
  int tRange = tMax - tMin;

  // Subtile horizontale Rasterlinien (3 Linien)
  for (int r = 1; r <= 3; r++) {
    int yr = py + ph * r / 4;
    for (int x = px; x < px + pw; x += 6) canvas.drawPixel(x, yr, HA_BORDER);
  }

  // Zieltemperatur (HA_ORANGE, gepunktet)
  int tgt = (int)targetTemp;
  if (tgt >= tMin && tgt <= tMax) {
    int yt = py + ph - (tgt - tMin) * ph / tRange;
    for (int x = px; x < px + pw; x += 5) {
      canvas.drawPixel(x,     yt, HA_ORANGE);
      canvas.drawPixel(x + 1, yt, HA_ORANGE);
    }
  }

  // Temperaturlinie (HA_BLUE, 2 px breit)
  int prevX = -1, prevY = -1;
  for (int i = 0; i < (int)tempHistoryCount; i++) {
    int idx = ((int)tempHistoryIdx - (int)tempHistoryCount + i + 288) % 288;
    int t   = tempHistory[idx];
    int cx  = px + (i * pw) / max(1, (int)tempHistoryCount - 1);
    int cy  = py + ph - ((t - tMin) * ph) / tRange;
    if (prevX >= 0) {
      canvas.drawLine(prevX, prevY,     cx, cy, HA_BLUE);
      canvas.drawLine(prevX, prevY + 1, cx, cy + 1, HA_BLUE);  // 2px Breite
    }
    prevX = cx; prevY = cy;
  }
  // Endpunkt hervorheben
  if (prevX >= 0) canvas.fillCircle(prevX, prevY, 3, HA_TEXT);

  // Min/Max Beschriftung (klein, HA_GREY)
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextColor(HA_GREY);
  canvas.setTextDatum(top_right);
  canvas.drawString(String(tMax) + "\xb0", gx + gw - 4, gy + 4);
  canvas.setTextDatum(bottom_right);
  canvas.drawString(String(tMin) + "\xb0", gx + gw - 4, gy + gh - 4);
}

// Vollbild-Graphseite (erreichbar über Chart-Icon in der Hauptseite)
void renderGraph() {
  canvas.fillScreen(HA_BG);
  drawHeader("VERLAUF 24h", false);
  // Großer Graph: volle Höhe zwischen Header und Footer
  renderTempGraph(8, 42, 304, FOOTER_Y - 46);
  drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

void renderMain() {
  canvas.fillScreen(HA_BG);
  drawHeader(pumpModel == 1 ? "MIAMI 2021" : "LEGACY", true);

  // --- Thermostat Card (oben) ---
  drawHACard(10, 42, 300, 95, isHeaterOn, HA_ORANGE);

  canvas.setTextColor(HA_GREY);
  canvas.setTextDatum(top_left);
  canvas.drawString("WASSER", 22, 50);

  canvas.setTextColor(HA_TEXT);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.drawString(String(currentTemp, 1) + " C", 22, 75);

  canvas.setFont(&fonts::FreeSans9pt7b);
  {
    uint8_t errCode = spa.state().error;
    if (errCode > 0) {
      char errBuf[12];
      snprintf(errBuf, sizeof(errBuf), "FEHLER E%02u", errCode);
      canvas.setTextColor(HA_RED);
      canvas.drawString(errBuf, 22, 110);
    } else {
      canvas.setTextColor(isHeaterOn ? HA_ORANGE : HA_GREEN);
      canvas.drawString(isHeaterOn ? "Heizt auf" : "Bereit", 22, 110);
    }
  }

  canvas.setTextColor(HA_GREY);
  canvas.setTextDatum(top_right);
  canvas.drawString("Ziel: " + String(targetTemp, 1), 295, 50);

  // -/+ Buttons: 15 px nach links gerückt (270+20=295, 15 px Abstand zum Kartenrand)
  canvas.fillCircle(225, 95, 20, HA_BORDER);
  canvas.fillCircle(275, 95, 20, HA_BORDER);
  canvas.setTextColor(HA_TEXT);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextDatum(middle_center);
  canvas.drawString("-", 225, 95);
  canvas.drawString("+", 275, 95);

  // --- Action Buttons (unten) ---
  int y = 145, w = 94, h = 85;
  drawHACard(10,  y, w, h, isPumpOn, HA_BLUE);
  drawHACard(113, y, w, h, isHeaterOn, HA_ORANGE);
  drawHACard(216, y, w, h, isBubblesOn, HA_BLUE);

  int iconX = 10  + w / 2 - 9;
  int iconY = y + 18;
  drawIconPump(iconX, iconY, HA_TEXT);
  iconX = 113 + w / 2 - 9;
  drawIconHeat(iconX, iconY, HA_TEXT);
  iconX = 216 + w / 2 - 9;
  drawIconBubbles(iconX, iconY, HA_TEXT);

  canvas.setTextColor(HA_GREY);
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextDatum(middle_center);
  canvas.drawString("PUMPE", 10 + w/2, y + 65);
  canvas.drawString("HEAT", 113 + w/2, y + 65);
  canvas.drawString("BUBBLES", 216 + w/2, y + 65);

  canvas.setTextColor(HA_TEXT);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.drawString(isPumpOn ? "AN" : "AUS", 10 + w/2, y + 52);
  canvas.drawString(isHeaterOn ? "AN" : "AUS", 113 + w/2, y + 52);
  canvas.drawString(isBubblesOn ? "AN" : "AUS", 216 + w/2, y + 52);
  canvas.pushSprite(0, 0);
}

void renderDebugConsole() {
  canvas.fillScreen(HA_BG);
  drawHeader("DEBUG POOL", false);

  const SpaState& s = spa.state();
  uint8_t raw[11];
  spa.dbgRaw(raw);

  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextColor(HA_TEXT);
  canvas.setTextDatum(top_left);

  char buf[48];
  int y = LIST_Y + 2;
  const int LH = 18;  // Zeilenhöhe

  snprintf(buf, sizeof(buf), "CS:%lu  PKT:%lu  OUT:%lu",
           spa.dbgCsCount(), spa.dbgPktCount(), spa.dbgDataOutCount());
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "CODE:%04X  ST:%u  LCK:%d",
           spa.dbgDspCode(), spa.dbgLastByteCnt(), s.locked);
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "RAW: %02X %02X %02X %02X %02X %02X",
           raw[0], raw[1], raw[2], raw[3], raw[4], raw[5]);
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "     %02X %02X %02X %02X %02X",
           raw[6], raw[7], raw[8], raw[9], raw[10]);
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "Temp:%u  Ziel:%u  Err:%u",
           s.tempC, s.targetC, s.error);
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "Pump:%d Heat:%d Red:%d Bub:%d",
           s.pump, s.heat, s.heatRed, s.bubbles);
  canvas.drawString(buf, 8, y); y += LH;

  snprintf(buf, sizeof(buf), "Pwr:%d Lock:%d  Mdl:%d",
           s.power, s.locked, pumpModel);
  canvas.drawString(buf, 8, y); y += LH;

  // Heap / Stack-Diagnose (Absturz-Analyse)
  snprintf(buf, sizeof(buf), "Heap:%lu  minH:%lu",
           (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getMinFreeHeap());
  canvas.drawString(buf, 8, y); y += LH;

  UBaseType_t stackLeft = uxTaskGetStackHighWaterMark(NULL);
  uint8_t resetReason   = (uint8_t)esp_reset_reason();
  snprintf(buf, sizeof(buf), "Stk:%u  Rst:%u  BtnQ:%d",
           (unsigned)stackLeft, resetReason, spa.dbgBtnQLen());
  canvas.drawString(buf, 8, y);

  drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

static const int SETTINGS_COUNT = 5;   // WIFI, MODELL, TÖNE, DEBUG, VERSION

void renderSettings() {
  const int VISIBLE = 4;
  const int ITEM_H  = 38;
  const int SLOT_H  = 40;
  const int ITEM_X  = 10;
  const int ITEM_W  = SB_X - ITEM_X - 2;   // 270 px (Platz für Scrollbalken)
  const int AREA_H  = VISIBLE * SLOT_H - 2; // 158 px

  const char* labels[]     = { "WIFI", "MODELL", "T\xc3\x96NE", "DEBUG", "VERSION" };
  const char* soundNames[] = { "Lautlos", "Klick", "Leise", "Laut" };
  String values[] = {
    wifiStatus,
    pumpModel == 1 ? "MIAMI 2021+" : "LEGACY",
    soundNames[soundLevel],
    String(spa.dbgPktCount()),
    String(FW_VERSION)
  };
  const int TOTAL = SETTINGS_COUNT;

  canvas.fillScreen(HA_BG);
  drawHeader("EINSTELLUNGEN", false);
  drawScrollbar(LIST_Y, AREA_H, TOTAL, VISIBLE, settingsOffset);

  int displayCount = min(TOTAL - settingsOffset, VISIBLE);
  for (int i = 0; i < displayCount; i++) {
    int idx  = settingsOffset + i;
    int yPos = LIST_Y + i * SLOT_H;
    drawHACard(ITEM_X, yPos, ITEM_W, ITEM_H, false, HA_BLUE);
    canvas.setTextColor(HA_TEXT);
    canvas.setTextDatum(middle_left);
    canvas.drawString(labels[idx], ITEM_X + 12, yPos + ITEM_H / 2);
    canvas.setTextColor(idx == 0 ? HA_GREY : HA_BLUE);
    canvas.setTextDatum(middle_right);
    canvas.drawString(values[idx], ITEM_X + ITEM_W - 8, yPos + ITEM_H / 2);
  }

  drawFooterBtn(FB_X1, "SETUP", HA_RED,  false);
  drawFooterBtn(FB_X3, "<<--",  HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

void renderSoundSettings() {
  canvas.fillScreen(HA_BG);
  drawHeader("Toneinstellungen", false);

  canvas.setTextColor(HA_TEXT);
  canvas.setTextDatum(middle_left);

  const char* soundLabels[] = {"Lautlos", "Klick", "Leiser Ton", "Lauter Ton"};
  int cardHeight = 38;

  for (int i = 0; i < 4; i++) {
    int yPos = 48 + i * (cardHeight + 3);
    drawHACard(10, yPos, 300, cardHeight, (soundLevel == i), HA_BLUE);
    canvas.setTextColor(HA_TEXT);
    canvas.drawString(soundLabels[i], 25, yPos + 19);
  }

  drawFooterBtn(FB_X3, "<<--", HA_BLUE, false);
  canvas.pushSprite(0, 0);
}

void playTone() {
  if (soundLevel == 0) {
    // Lautlos - absolut kein Ton
    return;
  } else if (soundLevel == 1) {
    // "Klick" - Ein extrem kurzer, tiefer Ton als Haptik-Ersatz
    M5.Speaker.tone(600, 15);
  } else if (soundLevel == 2) {
    // Leise
    M5.Speaker.tone(1200, 25);
  } else if (soundLevel == 3) {
    // Laut
    M5.Speaker.tone(2000, 40);
  }
}

void applyDisplaySettings() {
  M5.Display.setBrightness(displayBrightness);
}

void checkWifiStatus() {
  uint8_t s = WiFi.status();
  if (s == WL_CONNECTED) {
    wifiStatus = WiFi.localIP().toString();
  } else if (s == WL_CONNECT_FAILED || s == WL_NO_SSID_AVAIL || s == WL_CONNECTION_LOST) {
    wifiStatus = "Getrennt";
  } else if (wifiStatus != "Verbinden...") {
    wifiStatus = "Getrennt";
  }
}

void updateWifiStatus() {
  static bool otaStarted = false;
  String prevStatus = wifiStatus;
  checkWifiStatus();
  if (WiFi.status() == WL_CONNECTED && !otaStarted) {
    setupOTA();
    setupWebServer();
    otaStarted = true;
  }
  if (prevStatus != wifiStatus) {
    if (currentPage == MAIN) renderMain();
    else if (currentPage == SETTINGS) renderSettings();
  }
}

void renderWizard() {
  canvas.fillScreen(HA_BG);
  
  drawHeader("SETUP: MODELL", false);
  drawHACard(10, 50, 300, 60, pumpModel == 1, HA_BLUE);
  drawHACard(10, 120, 300, 60, pumpModel == 0, HA_BLUE);
  canvas.setTextColor(HA_TEXT);
  canvas.setTextDatum(middle_center);
  canvas.drawString("MIAMI 2021+ (6-DRAHT)", 160, 80);
  canvas.drawString("LEGACY (4-DRAHT)", 160, 150);
  drawFooterBtn(FB_X1, "<<--",   HA_BLUE, false);
  drawFooterBtn(FB_X3, "FERTIG", HA_BLUE, true);
  canvas.pushSprite(0, 0);
}

void handleTouch() {
  if (displayLocked) return;
  if (M5.Touch.getCount()) {
    auto t = M5.Touch.getDetail();
    if (t.wasPressed()) {

      _lastActivityMs = millis();

      // Screensaver aufwecken – Touch-Aktion ignorieren
      if (_ssMode != SS_OFF) {
        _ssMode = SS_OFF;
        M5.Display.setBrightness(displayBrightness);
        if      (currentPage == MAIN)          renderMain();
        else if (currentPage == SETTINGS)      renderSettings();
        else if (currentPage == DEBUG_CONSOLE) renderDebugConsole();
        return;
      }

      playTone();

      // --- MAIN PAGE ---
      if (currentPage == MAIN) {
        if (t.y < 34) {
          if (t.x >= 283)              { currentPage = SETTINGS; renderSettings(); return; }
          if (t.x >= 248 && t.x < 283) { currentPage = GRAPH;    renderGraph();    return; }
        }
        
        // -/+ Buttons im Thermostat-Card (Kreise x=225/275, y=95, r=20)
        if (t.y >= 75 && t.y <= 115) {
          if (t.x >= 203 && t.x < 250) {
            uint8_t t2 = spa.state().targetC > 20 ? spa.state().targetC - 1 : 20;
            spa.setTargetTemp(t2);
            syncFromSpa(); renderMain();
          }
          if (t.x >= 250 && t.x <= 297) {
            uint8_t t2 = spa.state().targetC < 42 ? spa.state().targetC + 1 : 42;
            spa.setTargetTemp(t2);
            syncFromSpa(); renderMain();
          }
        }
        // Action Buttons: 3 Karten bei y=145, h=85 → y=145..230
        // x: Pumpe=10..104, Heizung=113..207, Bubbles=216..310
        if (t.y >= 145 && t.y <= 230) {
          if (t.x < 113) {
            isPumpOn = !spa.state().pump;
            spa.setPump(isPumpOn);
          } else if (t.x < 216) {
            isHeaterOn = !spa.state().heat;
            spa.setHeat(isHeaterOn);
          } else {
            isBubblesOn = !spa.state().bubbles;
            spa.setBubbles(isBubblesOn);
          }
          renderMain();
        }
      }
      // --- SETTINGS PAGE ---
      else if (currentPage == SETTINGS) {
        const int VISIBLE = 4;
        const int SLOT_H  = 40;
        const int AREA_H  = VISIBLE * SLOT_H - 2;
        const int TOTAL   = SETTINGS_COUNT;

        if (t.y >= FOOTER_Y && t.y < FOOTER_Y + FOOTER_H) {
          if (t.x >= FB_X1 && t.x < FB_X1 + FB_W) { currentPage = WIZARD_1; renderWizard(); }
          else if (t.x >= FB_X3)                    { currentPage = MAIN; renderMain(); }
          return;
        }
        // Scrollbalken
        if (t.x >= SB_X && t.y >= LIST_Y && t.y < LIST_Y + AREA_H) {
          if (t.y < LIST_Y + AREA_H / 2) settingsOffset = max(0, settingsOffset - 1);
          else                            settingsOffset = min(TOTAL - VISIBLE, settingsOffset + 1);
          renderSettings();
          return;
        }
        // Listeneinträge
        if (t.y >= LIST_Y && t.y < LIST_Y + AREA_H && t.x >= 10 && t.x < SB_X) {
          int idx = settingsOffset + (t.y - LIST_Y) / SLOT_H;
          if      (idx == 0) { wifiScanOffset = 0; wifiScanLoaded = false; currentPage = WIFI_SCAN; renderWifiScan(); }
          else if (idx == 2) { currentPage = SOUND_SETTINGS; renderSoundSettings(); }
          else if (idx == 3) { currentPage = DEBUG_CONSOLE;  renderDebugConsole();  }
          return;
        }
      }
      // --- SOUND SETTINGS PAGE ---
      else if (currentPage == SOUND_SETTINGS) {
        if (t.y >= FOOTER_Y && t.x >= FB_X3) { currentPage = SETTINGS; renderSettings(); return; }
        int cardHeight = 38;
        for (int i = 0; i < 4; i++) {
          int yPos = 48 + i * (cardHeight + 3);
          if (t.y > yPos && t.y < yPos + cardHeight) {
            soundLevel = i;
            saveConfig();
            renderSoundSettings();
            return;
          }
        }
      }
      // --- WIFI SCAN PAGE ---
      else if (currentPage == WIFI_SCAN) {
        if (t.y >= FOOTER_Y && t.x >= FB_X3) { currentPage = SETTINGS; renderSettings(); return; }

        const int VISIBLE = 4;
        const int ITEM_H  = 38;
        const int SLOT_H  = 40;
        const int AREA_H  = VISIBLE * SLOT_H - 2;
        const int ITEM_X  = 10;
        const int ITEM_W  = SB_X - ITEM_X - 2;

        // Scrollleiste: obere Hälfte = rauf, untere Hälfte = runter
        if (t.x >= SB_X && t.y >= LIST_Y && t.y < LIST_Y + AREA_H) {
          if (t.y < LIST_Y + AREA_H / 2 && wifiScanOffset > 0) {
            wifiScanOffset = max(0, wifiScanOffset - VISIBLE);
            renderWifiScan();
          } else if (t.y >= LIST_Y + AREA_H / 2 && wifiScanOffset + VISIBLE < numSSIDs) {
            wifiScanOffset = min(numSSIDs - VISIBLE, wifiScanOffset + VISIBLE);
            renderWifiScan();
          }
          return;
        }

        // Listeneintrag antippen → Passwort-Eingabe
        int displayCount = min(numSSIDs - wifiScanOffset, VISIBLE);
        for (int i = 0; i < displayCount; i++) {
          int yPos = LIST_Y + i * SLOT_H;
          if (t.y >= yPos && t.y < yPos + ITEM_H && t.x >= ITEM_X && t.x < ITEM_X + ITEM_W) {
            targetSSID = scannedSSIDs[wifiScanOffset + i];
            wifiPwd = ""; kbdLayer = 0;
            currentPage = WIFI_KBD; renderKeyboard();
            return;
          }
        }
      }
      // --- WIFI PASSWORD PAGE ---
      else if (currentPage == WIFI_KBD) {
        if (t.y >= FOOTER_Y && t.y < FOOTER_Y + FOOTER_H) {
          if (t.x >= FB_X1 && t.x < FB_X1 + FB_W) {
            // Löschen (Backspace)
            int len = wifiPwd.length();
            if (len > 0) {
              if ((uint8_t)wifiPwd[len-1] >= 0x80) wifiPwd.remove(len - 2);
              else wifiPwd.remove(len - 1);
            }
            renderKeyboard();
          } else if (t.x >= FB_X2 && t.x < FB_X2 + FB_W) {
            // OK → verbinden
            WiFi.setHostname(deviceHostname.c_str());
            WiFi.begin(targetSSID.c_str(), wifiPwd.c_str());
            wifiStatus = "Verbinden...";
            saveConfig();
            currentPage = SETTINGS;
            renderSettings();
          } else if (t.x >= FB_X3) {
            // Zurück
            currentPage = WIFI_SCAN;
            renderWifiScan();
          }
          return;
        }
        if (t.y >= 90 && t.y < FOOTER_Y) {
          int row = (t.y - 90) / 29;
          int col = (t.x - 8) / 30;
          if (row >= 0 && row < 4 && col >= 0 && col < 10) {
            char key = KEYS[kbdLayer][row][col];
            if      (key == '\x01') kbdLayer = (kbdLayer == 1) ? 0 : 1;
            else if (key == '\x02') kbdLayer = (kbdLayer == 2) ? 0 : 2;
            else if (key != '\x03' && wifiPwd.length() < 63) {   // WPA2: max. 63 Zeichen
              if      (key == '\x81') wifiPwd += "\xc3\xb6";
              else if (key == '\x82') wifiPwd += "\xc3\x96";
              else                    wifiPwd += key;
            }
            renderKeyboard();
          }
        }
      }
      // --- DEBUG CONSOLE ---
      else if (currentPage == DEBUG_CONSOLE) {
        if (t.y >= FOOTER_Y && t.x >= FB_X3) { currentPage = SETTINGS; renderSettings(); return; }
        // Tap anywhere else → refresh
        renderDebugConsole();
      }
      // --- GRAPH PAGE ---
      else if (currentPage == GRAPH) {
        if (t.y >= FOOTER_Y && t.x >= FB_X3) { currentPage = MAIN; renderMain(); return; }
        renderGraph();  // Antippen = aktualisieren
      }
      // --- WIZARD 1 (Modell) ---
      else if (currentPage == WIZARD_1) {
        if (t.y >= FOOTER_Y) {
          if (t.x >= FB_X3) {
            configured = true;
            saveConfig();
            spa.begin(pumpModel, (uint8_t)targetTemp);
            // Ohne WLAN gleich weiter zur Netzwerksuche
            if (targetSSID.length() == 0) { wifiScanOffset = 0; wifiScanLoaded = false; currentPage = WIFI_SCAN; renderWifiScan(); }
            else                          { currentPage = MAIN; renderMain(); }
          }
          else if (t.x >= FB_X1 && t.x < FB_X1 + FB_W) { currentPage = SETTINGS; renderSettings(); }
        } else {
          if (t.y > 50 && t.y < 110)  { pumpModel = 1; renderWizard(); }
          if (t.y > 120 && t.y < 180) { pumpModel = 0; renderWizard(); }
        }
      }
    }
  }
}

// ===========================================================================
// OTA Update
// ===========================================================================
bool otaActive = false;

void renderOTA(int pct) {
  canvas.fillScreen(HA_BG);
  drawHeader("OTA UPDATE", false);
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextColor(HA_GREY);
  canvas.setTextDatum(middle_center);
  canvas.drawString("Bitte nicht trennen...", 160, 80);
  // Fortschrittsbalken
  const int BX = 20, BY = 110, BW = 280, BH = 22;
  canvas.drawRoundRect(BX, BY, BW, BH, 4, HA_BORDER);
  if (pct > 0)
    canvas.fillRoundRect(BX + 2, BY + 2, (BW - 4) * pct / 100, BH - 4, 3, HA_BLUE);
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextColor(HA_TEXT);
  canvas.drawString(buf, 160, 160);
  canvas.pushSprite(0, 0);
}

void setupOTA() {
  ArduinoOTA.setHostname(deviceHostname.c_str());
  ArduinoOTA.onStart([]() {
    otaActive = true;
    renderOTA(0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    renderOTA(100 * done / total);
  });
  ArduinoOTA.onEnd([]() {
    renderOTA(100);
  });
  ArduinoOTA.onError([](ota_error_t) {
    otaActive = false;
    renderMain();
  });
  ArduinoOTA.begin();
}


// ---------------------------------------------------------------------------
// I2C-Bus-Recovery (9 Dummy-Clocks): Befreit einen durch Absturz stuck SDA.
// CHSC6540 (Touch) und AXP192 hängen beide am selben I2C-Bus (SDA=21, SCL=22).
// Nach einem Crash hält der Touch-Controller SDA low → nächster Boatversuch
// hängt in M5.begin() → Reboot-Loop → nur power cycle hilft.
// Hier wird der Bus vor M5.begin() manuell befreit.
// ---------------------------------------------------------------------------
static void i2cBusRecovery() {
  const int SDA = 21, SCL = 22;
  pinMode(SDA, INPUT_PULLUP);
  pinMode(SCL, OUTPUT);
  digitalWrite(SCL, HIGH);
  for (int i = 0; i < 9; i++) {
    if (digitalRead(SDA)) break;          // SDA frei → fertig
    digitalWrite(SCL, LOW);  delayMicroseconds(10);
    digitalWrite(SCL, HIGH); delayMicroseconds(10);
  }
  // STOP-Bedingung erzeugen
  pinMode(SDA, OUTPUT);
  digitalWrite(SDA, LOW);  delayMicroseconds(10);
  digitalWrite(SCL, HIGH); delayMicroseconds(10);
  digitalWrite(SDA, HIGH); delayMicroseconds(10);
  // Pins wieder freigeben (M5.begin() konfiguriert sie neu)
  pinMode(SDA, INPUT);
  pinMode(SCL, INPUT);
}

void setup() {
  // I2C-Bus befreien, BEVOR M5.begin() Touch/AXP192 initialisiert.
  // Verhindert Reboot-Loop nach Absturz (stuck SDA durch unterbrochene Transaktion).
  i2cBusRecovery();

  auto cfg = M5.config();
  M5.begin(cfg);
  
  M5.Display.setRotation(1);
  canvas.createSprite(320, 240);
  canvas.setFont(&fonts::FreeSansBold9pt7b);  // Standard-UI-Font global setzen
  M5.Speaker.setVolume(128);

  //WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  
  loadConfig();
  applyDisplaySettings();
  loadMqttConfig();
  setupMqtt();
  setupBlueConnect();
  updateWifiStatus(); // Syncronisiere WiFi-Status beim Start
  if (targetSSID.length() > 0) {
    WiFi.setHostname(deviceHostname.c_str());
    WiFi.begin(targetSSID.c_str(), wifiPwd.c_str());
    wifiStatus = "Verbinden...";
  }

  // Pool-Protokoll starten (pumpModel=1 → 6W Miami, 0 → 4W Legacy)
  spa.begin(pumpModel, (uint8_t)targetTemp);
  syncFromSpa();

  // Temperaturverlauf aus NVS laden — bleibt über Neustarts erhalten.
  // Beim allerersten Start (leere NVS) bleibt count=0 → Graph zeigt "Daten werden gesammelt".
  loadTempHistory();

  _lastActivityMs = millis();
  if (configured) renderMain();
  else            { currentPage = WIZARD_1; renderWizard(); }
}

// Zieltemperatur sichern, egal ob sie per Touch, Web oder MQTT kam. 3 s nach der letzten
// Änderung, damit mehrere Tastendrücke nur einen Flash-Schreibvorgang auslösen.
void persistTarget() {
  static uint8_t  saved = spa.state().targetC;
  static uint8_t  seen  = saved;
  static uint32_t changedMs = 0;
  uint8_t cur = spa.state().targetC;
  if (cur != seen) { seen = cur; changedMs = millis(); }
  if (seen != saved && millis() - changedMs >= 3000) {
    targetTemp = seen;
    saveTargetTemp();
    saved = seen;
  }
}

void checkScreensaver() {
  // Screensaver deaktiviert → ggf. sofort aufwecken
  if (!ssEnabled) {
    if (_ssMode != SS_OFF) {
      _ssMode = SS_OFF;
      M5.Display.setBrightness(displayBrightness);
    }
    return;
  }

  uint32_t inactMs = millis() - _lastActivityMs;

  if (_ssMode != SS_OFF) {
    // Modus ggf. anpassen wenn sich Pool-Zustand ändert
    SSMode want = isHeaterOn ? SS_HEAT : (spa.state().pump ? SS_DIM : SS_BLANK);
    if (want != _ssMode) {
      _ssMode = want;
      if (want == SS_DIM)   M5.Display.setBrightness(SS_DIM_BR);
      if (want == SS_BLANK) M5.Display.setBrightness(0);
      if (want == SS_HEAT)  { M5.Display.setBrightness(displayBrightness); renderHeatScreensaver(); }
    }
    return;
  }

  if (inactMs < SS_TIMEOUT_MS) return;

  // Screensaver aktivieren
  if (isHeaterOn) {
    _ssMode = SS_HEAT;
    M5.Display.setBrightness(displayBrightness);
    renderHeatScreensaver();
  } else if (spa.state().pump) {
    _ssMode = SS_DIM;
    M5.Display.setBrightness(SS_DIM_BR);
  } else {
    _ssMode = SS_BLANK;
    M5.Display.setBrightness(0);
  }
}

void loop() {
  ArduinoOTA.handle();
  httpServer.handleClient();
  loopMqtt();
  loopBlueConnect();
  if (otaActive) return;   // Während OTA nichts anderes tun

  M5.update();
  handleTouch();
  spa.loop();
  persistTarget();
  checkScreensaver();

  if (spa.hasNewData()) {
    syncFromSpa();
    const SpaState& _s = spa.state();
    updateHeatingETA(_s.tempC, _s.targetC, _s.heat, _s.heatRed, _s.pump);
    updateEnergy(_s.pump, _s.heatRed, _s.bubbles);
    mqttPublishState();
    if (_ssMode == SS_HEAT) {
      renderHeatScreensaver();   // Screensaver aktualisieren (Temp + ETA)
    } else if (_ssMode == SS_OFF) {
      if      (currentPage == MAIN)          renderMain();
      else if (currentPage == DEBUG_CONSOLE) renderDebugConsole();
    }
  }

  // Temperatur-Sample für 24h-Graph (alle 5 Minuten, erster Sample sobald Temp vorliegt)
  if (currentTemp > 0) {
    uint32_t nowMs = millis();
    if (lastTempSampleMs == 0 || nowMs - lastTempSampleMs >= 5UL * 60000UL) {
      lastTempSampleMs = nowMs | 1UL;  // |1 verhindert versehentliche 0 (Sentinel)
      tempHistory[tempHistoryIdx] = (uint8_t)constrain((int)currentTemp, 0, 100);
      tempHistoryIdx = (tempHistoryIdx + 1) % 288;
      if (tempHistoryCount < 288) tempHistoryCount++;
      saveTempHistory();  // NVS-Persistenz: Verlauf überlebt Neustart
    }
  }

  static unsigned long lastWifiCheck = 0;
  if (millis() - lastWifiCheck > 500) {
    updateWifiStatus();
    lastWifiCheck = millis();
  }
}