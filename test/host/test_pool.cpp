// PC-Test für die Tastenlogik in pool.cpp gegen eine simulierte Pumpenelektronik (CIO).
// Bauen und starten: siehe test/README.md
#include <cstdio>
#include <Arduino.h>
#include <HardwareSerial.h>
#define private public
#include "pool.h"
#undef private

uint32_t g_ms = 0;
GpioRegs GPIO{};

// Annahmen über die echte CIO: Pumpe aus schaltet die Heizung ab, Heizung an schaltet die
// Pumpe ein, die Zieltemperatur steht nach UP/DOWN mit Verzögerung ~3 s im Display.
struct FakeCio {
  bool power = true, locked = false, pump = false, heat = false, bubbles = false;
  int  temp = 25, target = 40;
  uint16_t last = 0x1B1B;
  uint32_t showFrom = 0, showTo = 0;
  int shown = 0;

  void key(uint16_t c) {
    if (c == 0x0000) { power = !power; return; }
    if (c == 0x0100) { locked = !locked; return; }
    if (locked || !power) return;
    if (c == 0x1112) { pump = !pump; if (!pump) heat = false; }
    if (c == 0x1012) { heat = !heat; if (heat) pump = true; }
    if (c == 0x1212) bubbles = !bubbles;
    if (c == 0x0200 || c == 0x1312) {
      target = constrain(target + (c == 0x0200 ? 1 : -1), 20, 42);
      if (g_ms >= showTo) showFrom = g_ms + 300;
      showTo = g_ms + 3200;
    }
  }
  void tick() {
    if (spa._dspCode != last) { last = spa._dspCode; if (last != 0x1B1B) key(last); }
    static const uint8_t seg[10] = {0x7F,0x0D,0xB7,0x9F,0xCD,0xDB,0xFB,0x0F,0xFF,0xDF};
    static int hist[16]; static int h = 0;             // 16 Rahmen x 20 ms = 320 ms Anzeigeverzug
    int lagged = hist[h]; hist[h] = target; h = (h + 1) % 16;
    int v = (g_ms >= showFrom && g_ms < showTo) ? lagged : temp;
    uint8_t p[11] = {};
    p[1] = 0; p[3] = seg[v / 10]; p[5] = seg[v % 10];
    bool red = heat && temp < target;
    p[7] = (locked << 3) | (red << 5) | ((heat && !red) << 6) | (bubbles << 7);
    p[9] = (pump << 1) | (power << 4);
    for (int i = 0; i < 11; i++) spa._finalPayload[i] = p[i];
    spa._newPktAvail = true;
  }
};

static FakeCio cio;
static int fails = 0;
static void run(uint32_t ms) {
  for (uint32_t i = 0; i < ms / 5; i++) { g_ms += 5; if (i % 4 == 0) cio.tick(); spa.loop(); }
}
static void check(const char* name, bool ok) {
  printf("%s %s  (Ziel CIO %d, Pumpe %d, Heizung %d, Ist %u)\n", ok ? "ok    " : "FEHLER",
         name, cio.target, cio.pump, cio.heat, spa.state().tempC);
  if (!ok) fails++;
}
static void start(int saved) {
  spa.~SpaProtocol(); new (&spa) SpaProtocol();
#ifdef OLD_API
  (void)saved; spa.begin(1, 0);
#else
  spa.begin(1, saved);
#endif
}

int main() {
  // 1. Neustart, gespeichert 30, CIO steht auf 40, Heizung läuft
  cio = FakeCio(); cio.pump = cio.heat = true; g_ms = 0; start(30);
  run(70000);
  check("Neustart: gespeichertes Ziel gilt", cio.target == 30 && spa.state().targetC == 30);

  // 2. Neustart ohne Heizung: keine Taste drücken, nichts einschalten
  cio = FakeCio(); cio.power = false; g_ms = 0; start(30);
  run(70000);
  check("Neustart: Pumpe bleibt aus", !cio.power && cio.target == 40);

  // 3. Zieltemperatur in Folge ändern
  cio = FakeCio(); g_ms = 0; start(30);
  run(5000); spa.setTargetTemp(33); run(40000);
  check("Ziel 33", cio.target == 33);
  spa.setTargetTemp(34); run(300); spa.setTargetTemp(35); run(100); spa.setTargetTemp(36); run(20000);
  check("Ziel 34, 35, 36 schnell hintereinander", cio.target == 36);
  bool okSteps = true;
  for (int t : {35, 36, 37, 36, 30, 31}) { spa.setTargetTemp(t); run(1500); }
  run(20000); okSteps = cio.target == 31;
  check("Viele kleine Schritte", okSteps);
  check("Ist-Temperatur bleibt Ist-Temperatur", spa.state().tempC == 25);

  // 4. Klima-Modus heat / off, wie mqtt.cpp ihn setzt
  spa.setPump(true); spa.setHeat(true); run(15000);
  check("Klima: heizen", cio.pump && cio.heat);
  spa.setPump(false); spa.setHeat(false); run(15000);
  check("Klima: aus", !cio.pump && !cio.heat);
  spa.setHeat(true); run(5000); spa.setPump(true); spa.setHeat(false); run(15000);
  check("Klima: nur Pumpe", cio.pump && !cio.heat);

  // 5. Tastensperre
  cio.locked = true; run(500); spa.setBubbles(true); run(8000);
  check("Gesperrt: wird entsperrt, Bubbles an", cio.bubbles && !cio.locked);

  // 6. millis()-Überlauf während einer Änderung
  g_ms = 0xFFFFFFFFu - 4000; spa.setTargetTemp(28); run(30000); cio.temp = 27; run(2000);
  check("millis()-Ueberlauf", cio.target == 28 && spa.state().tempC == 27);

  printf(fails ? "\n%d Fehler\n" : "\nAlles ok\n", fails);
  return fails != 0;
}
