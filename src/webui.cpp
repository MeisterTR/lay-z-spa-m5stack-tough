#include "webui.h"
#include "pool.h"
#include "config.h"
#include "mqtt.h"
#include "version.h"
#include "heating.h"
#include "energy.h"
#include "blueconnect.h"
#include <WiFi.h>
#include <esp_system.h>
#include <freertos/task.h>

extern String  wifiStatus;
extern String  targetSSID;
extern String  wifiPwd;
extern int     pumpModel;
extern bool    displayLocked;
extern uint8_t displayBrightness;
extern String  deviceHostname;
extern bool    ssEnabled;
extern void    syncFromSpa();
extern void    saveConfig();
extern void    applyDisplaySettings();
extern float    targetTemp;
extern uint8_t  tempHistory[];
extern uint16_t tempHistoryIdx;
extern uint16_t tempHistoryCount;

WebServer httpServer(80);

static const char INDEX_HTML_P1[] PROGMEM = R"POOL(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Pool Controller</title>
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link href="https://fonts.googleapis.com/icon?family=Material+Icons" rel="stylesheet">
<style>
*{box-sizing:border-box;margin:0;padding:0}
:root{
  --bg:#101114;--card:#1c1c1e;--brd:#2c2c2e;
  --bl:#03a9f4;--or:#ff9800;--tx:#fff;
  --gr:#757575;--gn:#00c853;--rd:#f44336
}
body{background:var(--bg);color:var(--tx);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;min-height:100vh}
.hdr{background:var(--card);border-bottom:1px solid var(--brd);padding:14px 16px;display:flex;align-items:center;justify-content:space-between}
.hdr h1{font-size:17px;font-weight:600;letter-spacing:.02em}
.ws{display:flex;align-items:center;gap:6px;font-size:12px;color:var(--gr)}
.dot{width:8px;height:8px;border-radius:50%;background:var(--rd);flex-shrink:0}
.dot.ok{background:var(--gn)}.dot.try{background:var(--or)}
.tabs{display:flex;background:var(--card);border-bottom:1px solid var(--brd)}
.tab{flex:1;padding:11px 4px;text-align:center;color:var(--gr);cursor:pointer;font-size:13px;font-weight:500;border-bottom:2px solid transparent;transition:.15s}
.tab.on{color:var(--bl);border-bottom-color:var(--bl)}
.pg{display:none;padding:14px}
.pg.on{display:block}
.card{background:var(--card);border:1px solid var(--brd);border-radius:12px;padding:16px;margin-bottom:12px}
.tc{text-align:center;padding:20px 0 8px}
.tlbl{font-size:11px;color:var(--gr);letter-spacing:.1em;text-transform:uppercase;margin-bottom:6px}
.tv{font-size:68px;font-weight:200;line-height:1.1}
.tu{font-size:22px;color:var(--gr)}
.trow{display:flex;align-items:center;justify-content:center;gap:20px;margin-top:14px}
.tbtn{width:46px;height:46px;border-radius:50%;border:2px solid var(--bl);background:0;color:var(--bl);font-size:22px;cursor:pointer;line-height:46px;transition:.15s}
.tbtn:active{background:var(--bl);color:#000}
.tval{text-align:center}.tnum{font-size:26px;font-weight:600}.tsub{font-size:11px;color:var(--gr);letter-spacing:.08em;margin-top:2px}
.grid{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
.tgc{background:var(--card);border:1px solid var(--brd);border-radius:12px;padding:14px 6px;text-align:center;cursor:pointer;transition:.15s;user-select:none}
.tgc.on{border-color:var(--bl);background:rgba(3,169,244,.08)}
.tgc.on.ht{border-color:var(--or);background:rgba(255,152,0,.08)}
.ticon{font-size:30px;color:var(--brd);margin-bottom:8px;display:block;transition:.15s}
.tgc.on .ticon{color:var(--bl)}.tgc.on.ht .ticon{color:var(--or)}
.tgn{font-size:11px;color:var(--gr);text-transform:uppercase;font-weight:500;letter-spacing:.05em}
.tgs{font-size:13px;font-weight:600;margin-top:4px}
.row{display:flex;align-items:center;justify-content:space-between;padding:9px 0;border-bottom:1px solid var(--brd)}
.row:last-child{border-bottom:none}.rl{font-size:13px}.rv{font-size:13px;color:var(--bl);text-align:right;max-width:65%;word-break:break-all}
.sec{font-size:10px;color:var(--gr);letter-spacing:.1em;text-transform:uppercase;font-weight:600;margin-bottom:8px}
.btn{padding:9px 16px;border-radius:8px;border:none;cursor:pointer;font-size:13px;font-weight:600;transition:.15s}
.btn:active{opacity:.7}
.b-pri{background:var(--bl);color:#000}
.b-out{background:0;border:1px solid var(--bl);color:var(--bl)}
.full{width:100%}
.wl{margin-top:8px}
.wi{padding:10px 12px;background:var(--bg);border:1px solid var(--brd);border-radius:8px;margin-bottom:6px;cursor:pointer;display:flex;align-items:center;justify-content:space-between;font-size:13px}
.wi:active{background:rgba(3,169,244,.08);border-color:var(--bl)}
input{width:100%;padding:9px 12px;background:#0d0d0f;border:1px solid var(--brd);border-radius:8px;color:var(--tx);font-size:13px;margin:6px 0}
input:focus{outline:none;border-color:var(--bl)}
.mo{display:none;position:fixed;inset:0;background:rgba(0,0,0,.75);z-index:100;align-items:center;justify-content:center}
.mo.open{display:flex}
.mb{background:var(--card);border:1px solid var(--brd);border-radius:16px;padding:22px;width:90%;max-width:360px}
.mt{font-size:15px;font-weight:600;margin-bottom:12px;word-break:break-all}
.mbtns{display:flex;gap:8px;justify-content:flex-end;margin-top:12px}
pre.dbg{font-family:monospace;font-size:11px;color:var(--gr);white-space:pre-wrap;word-break:break-all;margin-top:4px}
.badge{font-size:11px;padding:2px 8px;border-radius:10px}
.b-on{background:rgba(3,169,244,.15);color:var(--bl)}.b-off{background:var(--brd);color:var(--gr)}
.drow{display:flex;gap:6px;align-items:center}
.drow input{flex:1;margin:0}
@keyframes spin{to{transform:rotate(360deg)}}
.sp{display:inline-block;animation:spin 1s linear infinite}
.sec-hdr{display:flex;justify-content:space-between;align-items:center;cursor:pointer;user-select:none;margin-bottom:4px}
.chip{display:inline-flex;align-items:center;gap:4px;padding:4px 10px;border-radius:20px;font-size:12px;font-weight:500;background:rgba(3,169,244,.12);border:1px solid rgba(3,169,244,.3);color:var(--tx)}
.sec-hdr .sec{margin-bottom:0}
input[type=range]{accent-color:var(--bl)}
</style>
</head>
<body>
<div class="hdr">
  <div style="display:flex;align-items:center;gap:10px">
    <svg width="28" height="28" viewBox="0 0 84.137511 83.343757" xmlns="http://www.w3.org/2000/svg">
      <g transform="translate(-62.424217,-105.72041)">
        <path fill="#03a9f4" d="m 76.915777,174.58149 -14.49156,-14.48268 v -27.1892 -27.1892 h 34.86066 34.860663 l 7.20809,7.21168 7.20809,7.21167 v 19.45062 19.45061 l -2.37927,2.36826 -2.37928,2.36826 -0.35413,-0.3894 c -0.19476,-0.21417 -0.99932,-1.1633 -1.78791,-2.10919 -0.78858,-0.94588 -1.49351,-1.77932 -1.56652,-1.85208 -0.073,-0.0728 -0.51949,-0.58292 -0.99219,-1.13369 l -0.85945,-1.00139 v -16.14389 -16.1439 l -1.50923,-1.37554 c -0.83008,-0.75656 -2.88391,-2.65482 -4.56407,-4.21837 l -3.05482,-2.84283 -17.13045,-0.001 -17.130453,-10e-4 -0.0675,25.42656 -0.0675,25.42657 -5.09323,-4.95225 -5.09323,-4.95225 v -20.47432 -20.47431 h -4.89479 -4.89479 l 0.0102,19.7776 0.0103,19.77761 11.08102,11.17864 11.08103,11.17865 h 9.085363 9.08537 l 6.01711,-6.02138 c 3.30941,-3.31177 6.01711,-6.10144 6.01711,-6.19929 0,-0.0978 -1.22039,-1.65335 -2.71198,-3.45666 -1.49158,-1.80332 -4.43838,-5.38021 -6.54843,-7.94864 l -3.83646,-4.66989 -1.52136,-0.007 -1.52135,-0.007 v 11.1125 11.1125 h -5.02708 -5.027093 v -24.6077 -24.60625 h 12.603163 12.60316 l 1.04141,0.31201 1.04141,0.31202 0.86486,0.81246 c 0.47568,0.44686 1.39008,1.51729 2.032,2.37874 l 1.16713,1.56627 0.0824,7.56185 c 0.0453,4.15902 0.0145,7.91905 -0.0686,8.35561 l -0.151,0.79375 -1.75531,2.08045 -1.7553,2.08045 -0.99996,0.4477 -0.99997,0.44769 0.83949,0.91356 c 0.46171,0.50246 1.30501,1.44839 1.874,2.10206 1.04908,1.20523 3.6428,4.14475 5.59064,6.33601 0.5879,0.66137 1.71759,1.9764 2.51041,2.92229 0.79283,0.94588 1.62151,1.90097 1.84151,2.12242 0.22,0.22145 0.69276,0.73185 1.05057,1.13421 l 0.65057,0.73157 -11.23274,11.23506 -11.23271,11.23507 H 103.97054 91.407277 Z m 43.482653,-34.36965 0.35984,-0.43358 0.0985,-1.94988 c 0.0541,-1.07244 0.0212,-2.36178 -0.0733,-2.86521 l -0.17172,-0.91532 -0.40538,-0.40538 -0.40538,-0.40538 h -5.40506 -5.40506 v 3.70416 3.70417 h 5.52385 5.52386 z"/>
      </g>
    </svg>
    <h1>Pool Controller</h1>
  </div>
  <div class="ws"><div class="dot" id="wDot"></div><span id="wLbl"></span></div>
</div>
<div class="tabs">
  <div class="tab on" onclick="goTab('home',this)">Startseite</div>
  <div class="tab" onclick="goTab('settings',this)">Einstellungen</div>
  <div class="tab" onclick="goTab('debug',this)">Debug</div>
</div>

<div id="pg-home" class="pg on">
  <div id="errBanner" style="display:none;background:rgba(244,67,54,.12);border:1px solid var(--rd);border-radius:12px;padding:14px;margin-bottom:12px">
    <div style="display:flex;align-items:center;gap:10px">
      <span class="material-icons" style="color:var(--rd);font-size:28px">error</span>
      <div>
        <div style="font-size:15px;font-weight:700;color:var(--rd)" id="errCode">--</div>
        <div style="font-size:12px;color:var(--tx);margin-top:3px" id="errDescTx">--</div>
      </div>
    </div>
  </div>
  <div id="bcChips" style="display:none;margin-bottom:10px;text-align:center">
    <div style="font-size:10px;color:var(--gr);letter-spacing:.08em;text-transform:uppercase;margin-bottom:6px">Blue Connect Go</div>
    <div style="display:flex;flex-wrap:wrap;gap:6px;justify-content:center" id="bcChipRow"></div>
  </div>
  <div class="card">
    <div class="tc">
      <div class="tlbl">Wassertemperatur</div>
      <div><span class="tv" id="tVal">--</span><span class="tu"> &deg;C</span></div>
    </div>
    <div class="trow">
      <button class="tbtn" onclick="adjT(-1)">&#8722;</button>
      <div class="tval">
        <div class="tnum" id="tTgt">--</div>
        <div class="tsub">ZIEL &deg;C</div>
      </div>
      <button class="tbtn" onclick="adjT(1)">+</button>
    </div>
    <div id="etaWrap" style="display:none;margin-top:14px;padding-top:12px;border-top:1px solid var(--brd);text-align:center">
      <div style="font-size:10px;color:var(--gr);letter-spacing:.1em;text-transform:uppercase">Fertig in</div>
      <div style="font-size:22px;font-weight:600;color:var(--or);margin:4px 0" id="etaVal">--:--</div>
      <div style="font-size:11px;color:var(--gr)" id="etaRate">Heizrate wird gemessen...</div>
    </div>
  </div>
  <div class="grid">
    <div class="tgc" id="cPump" onclick="tog('pump')">
      <span class="material-icons ticon">water</span>
      <div class="tgn">Pumpe</div>
      <div class="tgs" id="sPump">--</div>
    </div>
    <div class="tgc ht" id="cHeat" onclick="tog('heat')">
      <span class="material-icons ticon">local_fire_department</span>
      <div class="tgn">Heizung</div>
      <div class="tgs" id="sHeat">--</div>
    </div>
    <div class="tgc" id="cBub" onclick="tog('bubbles')">
      <span class="material-icons ticon">bubble_chart</span>
      <div class="tgn">Bubbles</div>
      <div class="tgs" id="sBub">--</div>
    </div>
  </div>
  <div class="card" style="padding:12px 10px 10px;margin-top:14px">
    <div class="sec" style="margin-bottom:8px">Verlauf 24h</div>
    <canvas id="tChart" style="width:100%;height:150px;max-height:200px;display:block;border-radius:4px"></canvas>
  </div>
</div>

<div id="pg-settings" class="pg">
  <div class="card">
    <div class="sec-hdr" onclick="toggleSec('wlanBody','wlanArr')">
      <span class="sec">WLAN</span>
      <span class="material-icons" id="wlanArr" style="font-size:18px;color:var(--gr)">expand_more</span>
    </div>
    <div class="row"><span class="rl">Status</span><span class="rv" id="sWifi">--</span></div>
    <div id="wlanBody" style="display:none">
      <div class="row"><span class="rl">Verbunden mit</span><span class="rv" id="sCurSSID">--</span></div>
      <div class="row"><span class="rl">Signalst&auml;rke</span><span class="rv" id="sRssi">--</span></div>
      <div class="row"><span class="rl">IP-Adresse</span><span class="rv" id="sIp">--</span></div>
      <button class="btn b-out full" style="margin-top:10px" onclick="wifiScan()">Netzwerke suchen</button>
      <div class="wl" id="wList"></div>
      <div style="margin-top:10px">
        <div class="sec" style="margin-bottom:4px">HOSTNAME</div>
        <div class="drow">
          <input type="text" id="hostnameInput" placeholder="m5pool" maxlength="32">
          <button class="btn b-pri" onclick="hostnameSave()">OK</button>
        </div>
      </div>
    </div>
  </div>
  <div class="card">
    <div class="sec-hdr" onclick="toggleSec('hwBody','hwArr')">
      <span class="sec">HARDWARE</span>
      <span class="material-icons" id="hwArr" style="font-size:18px;color:var(--gr)">expand_more</span>
    </div>
    <div class="row"><span class="rl">Modell</span><span class="rv" id="sModel">--</span></div>
    <div id="hwBody" style="display:none">
)POOL";

static const char INDEX_HTML_P2[] PROGMEM = R"POOL(
      <div class="row"><span class="rl">MAC</span><span class="rv" id="sMac">--</span></div>
      <button class="btn b-out full" style="margin-top:8px;border-color:var(--rd);color:var(--rd)" onclick="deviceRestart()">Neustart</button>
    </div>
  </div>
  <div class="card">
    <div class="sec-hdr" onclick="toggleSec('mqttBody','mqttArr')">
      <span class="sec">MQTT</span>
      <span class="material-icons" id="mqttArr" style="font-size:18px;color:var(--gr)">expand_more</span>
    </div>
    <div class="row">
      <span id="mqttStat" style="font-size:13px;color:var(--gr)">--</span>
      <button class="btn b-out" id="mqttEnBtn" data-en="0" onclick="mqttToggleEn()" style="padding:5px 14px">Deaktiviert</button>
    </div>
    <div id="mqttBody" style="display:none">
      <input type="text" id="mqttHost" placeholder="Broker IP / Hostname">
      <input type="number" id="mqttPort" placeholder="Port (1883)" min="1" max="65535">
      <input type="text" id="mqttUser" placeholder="Benutzername (optional)">
      <input type="password" id="mqttPwd2" placeholder="Passwort (optional)">
      <input type="text" id="mqttTopic" placeholder="Basis-Topic (m5pool)">
      <input type="text" id="mqttCid" placeholder="Client-ID (m5pool)">
      <div style="display:flex;gap:8px;margin-top:6px">
        <button class="btn b-out" style="flex:1" onclick="mqttScan()">Broker suchen</button>
        <button class="btn b-pri" style="flex:1" onclick="mqttSave()">Speichern</button>
      </div>
      <div id="mqttList"></div>
    </div>
  </div>
  <div class="card">
    <div class="sec-hdr" onclick="toggleSec('dispBody','dispArr')">
      <span class="sec">DISPLAY</span>
      <span class="material-icons" id="dispArr" style="font-size:18px;color:var(--gr)">expand_more</span>
    </div>
    <div class="row">
      <span class="rl">Touch-Sperre</span>
      <button class="btn b-out" id="dispLockBtn" data-locked="0" onclick="dispToggleLock()" style="padding:5px 14px">Entsperrt</button>
    </div>
    <div id="dispBody" style="display:none">
      <div class="row"><span class="rl">Helligkeit</span><span class="rv" id="dispBrVal">--</span></div>
      <input type="range" id="dispBr" min="10" max="255" value="128" oninput="document.getElementById('dispBrVal').textContent=this.value" style="width:100%;margin:8px 0">
      <div class="row">
        <span class="rl">Bildschirmschoner</span>
        <button class="btn b-pri" id="ssEnBtn" data-en="1" onclick="ssToggleEn()" style="padding:5px 14px">Aktiviert</button>
      </div>
      <div style="display:flex;gap:8px;margin-top:8px">
        <button class="btn b-out" style="flex:1" onclick="dispSave()">Helligkeit setzen</button>
        <button class="btn b-out" style="flex:1;border-color:var(--rd);color:var(--rd)" onclick="energyReset()">Energie-Reset</button>
      </div>
    </div>
  </div>
  <div class="card">
    <div class="sec-hdr" onclick="toggleSec('bcBody','bcArr')">
      <span class="sec">BLUE CONNECT GO</span>
      <span class="material-icons" id="bcArr" style="font-size:18px;color:var(--gr)">expand_more</span>
    </div>
    <div class="row">
      <span id="bcStat" style="font-size:13px;color:var(--gr)">--</span>
      <button class="btn b-out" id="bcEnBtn" data-en="0" onclick="bcToggleEn()" style="padding:5px 14px">Deaktiviert</button>
    </div>
    <div id="bcBody" style="display:none">
      <button class="btn b-out full" style="margin-top:8px" onclick="bcRead()">Jetzt messen</button>
      <input type="text" id="bcMac" placeholder="MAC-Adresse (AA:BB:CC:DD:EE:FF)" maxlength="17" style="margin-top:6px">
      <button class="btn b-out full" style="margin-top:6px" onclick="bcScan()">Ger&auml;te suchen (~5s)</button>
      <div id="bcList" class="wl"></div>
      <button class="btn b-pri full" style="margin-top:6px" onclick="bcSave()">Speichern</button>
    </div>
  </div>
</div>

<div id="pg-debug" class="pg">
  <div class="card">
    <div class="sec">Protokoll</div>
    <div class="row"><span class="rl">CS-Rahmen</span><span class="rv" id="dCs">--</span></div>
    <div class="row"><span class="rl">Frames</span><span class="rv" id="dPkt">--</span></div>
    <div class="row"><span class="rl">Output-Modus</span><span class="rv" id="dOut">--</span></div>
    <div class="row"><span class="rl">DSP-Code</span><span class="rv" id="dCode">--</span></div>
    <div class="row"><span class="rl">Button-Queue</span><span class="rv" id="dQ">--</span></div>
  </div>
  <div class="card">
    <div class="sec">Roh-Bytes</div>
    <pre class="dbg" id="dRaw">--</pre>
  </div>
  <div class="card">
    <div class="sec">Status</div>
    <div class="row"><span class="rl">Fehlercode</span><span class="rv" id="dErr">--</span></div>
    <div class="row"><span class="rl">Power</span><span id="dPwr">--</span></div>
    <div class="row"><span class="rl">Gesperrt</span><span id="dLock">--</span></div>
  </div>
  <div class="card">
    <div class="sec">Energie</div>
    <div class="row"><span class="rl">Leistung</span><span class="rv" id="dPow">--</span></div>
    <div class="row"><span class="rl">Energie</span><span class="rv" id="dEnergy">--</span></div>
  </div>
  <div class="card">
    <div class="sec">Direktsteuerung</div>
    <div class="drow">
      <input type="text" id="bCode" placeholder="Code hex (z.B. 1112)">
      <input type="text" id="bMs" placeholder="ms" style="max-width:70px">
      <button class="btn b-out" onclick="pressBtn()">Senden</button>
    </div>
  </div>
</div>

<div class="mo" id="mo">
  <div class="mb">
    <div class="mt" id="moTitle">--</div>
    <input type="password" id="moPwd" placeholder="WLAN-Passwort">
    <div class="mbtns">
      <button class="btn b-out" onclick="closeMo()">Abbrechen</button>
      <button class="btn b-pri" onclick="connectW()">Verbinden</button>
    </div>
  </div>
</div>

<script>
var st={},selSSID='',dbgTmr=null,_chartTick=0;

// Namen aus WLAN und Bluetooth kommen von fremden Geräten: nie ungefiltert ins HTML
function escH(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;');}

function errDesc(code){
  var m={
    1:'E01: Str\xf6mungssensor aktiv ohne Pumpenbetrieb (Sensor klemmt oder defekt)',
    2:'E02: Kein Wasserfluss: Verschlussst\xf6psel entfernen, Filterkartusche reinigen oder Pumpe pr\xfcfen',
    3:'E03: Wassertemperatur unter 4\xb0C: Betrieb nicht m\xf6glich, erst ab 6\xb0C starten',
    4:'E04: Wassertemperatur \xfcber 50\xb0C: abstecken, Reset dr\xfccken, erst wieder starten bei h\xf6chstens 38\xb0C',
    5:'E05: Thermometer-Anschluss fehlerhaft, Kundendienst kontaktieren',
    8:'E08: Thermoschutz ausgel\xf6st: abstecken, Reset-Taste dr\xfccken, neu starten',
    9:'E09: 104\xb0C-Sicherung ausgefallen, Kundendienst kontaktieren',
   10:'E10: Salzgehalt zu hoch, Wasser teilweise erneuern',
   11:'E11: Salzgehalt zu niedrig, Salz nachf\xfcllen',
   12:'E12: Wasserleckage in der Pumpe, Kundendienst kontaktieren',
   13:'E13: Signalleitung Bedienfeld/Platine getrennt, Kundendienst kontaktieren'
  };
  return m[code]||'Unbekannter Fehlercode E'+String(code).padStart(2,'0');
}

function goTab(name,el){
  document.querySelectorAll('.tab').forEach(function(t){t.classList.remove('on');});
  el.classList.add('on');
  document.querySelectorAll('.pg').forEach(function(p){p.classList.remove('on');});
  document.getElementById('pg-'+name).classList.add('on');
  if(name==='debug'){poll();dbgTmr=setInterval(poll,2000);}
  else{clearInterval(dbgTmr);dbgTmr=null;}
  if(name==='settings'){loadMqttForm();loadDisplayForm();loadBcForm();loadHostnameForm();}
  if(name==='home')drawTempChart();
}

function poll(){
  fetch('/api/state').then(function(r){return r.json();}).then(function(d){
    st=d;
    document.getElementById('tVal').textContent=d.temp;
    document.getElementById('tTgt').textContent=d.target;
    setCard('cPump','sPump',d.pump);
    setCard('cHeat','sHeat',d.heat);
    setCard('cBub','sBub',d.bubbles);
    var ew=document.getElementById('etaWrap');
    if(d.heat){
      ew.style.display='block';
      if(d.eta_min===-2){
        document.getElementById('etaVal').textContent='Fertig!';
        document.getElementById('etaRate').textContent='';
      }else if(d.eta_min>=0){
        document.getElementById('etaVal').textContent=etaFmt(d.eta_min);
        var rr=d.rise_rate>0
          ?d.rise_rate.toFixed(2)+' \xb0C/Std (gemessen)'
          :'~1,5 \xb0C/Std (Sch\xe4tzung)';
        document.getElementById('etaRate').textContent=rr;
      }else{
        document.getElementById('etaVal').textContent='--:--';
        document.getElementById('etaRate').textContent='Wird gemessen...';
      }
    }else{ew.style.display='none';}
    _chartTick++;if(_chartTick>=20){_chartTick=0;drawTempChart();}
    var eb=document.getElementById('errBanner');
    if(d.err){
      eb.style.display='block';
      document.getElementById('errCode').textContent='Fehler E'+String(d.err).padStart(2,'0');
      document.getElementById('errDescTx').textContent=errDesc(d.err);
    }else{eb.style.display='none';}
    var ok=d.wifi.indexOf('.')>0;
    var dot=document.getElementById('wDot');
    dot.className='dot'+(ok?' ok':d.wifi==='Verbinden...'?' try':'');
    var lbl=d.wifi;if(lbl.length>18)lbl=lbl.substring(0,16)+'..';
    document.getElementById('wLbl').textContent=lbl;
    document.getElementById('sWifi').textContent=d.wifi;
    document.getElementById('sCurSSID').textContent=d.ssid||'--';
    if(document.getElementById('sRssi'))document.getElementById('sRssi').textContent=d.rssi!==undefined?d.rssi+' dBm':'--';
    if(document.getElementById('sIp'))document.getElementById('sIp').textContent=d.ip||'--';
    if(document.getElementById('sMac'))document.getElementById('sMac').textContent=d.mac||'--';
    document.getElementById('sModel').textContent=d.model===1?'Miami 2021':'Legacy';
    document.getElementById('dCs').textContent=d.cs;
    document.getElementById('dPkt').textContent=d.pkt;
    document.getElementById('dOut').textContent=d.out;
    document.getElementById('dCode').textContent=d.code;
    document.getElementById('dQ').textContent=d.qlen;
    document.getElementById('dRaw').textContent=d.raw;
    document.getElementById('dErr').textContent=d.err?'E'+String(d.err).padStart(2,'0')+' — '+errDesc(d.err):'Kein';
    document.getElementById('dPwr').innerHTML=badge(d.power);
    document.getElementById('dLock').innerHTML=badge(d.locked);
    if(document.getElementById('dPow'))document.getElementById('dPow').textContent=(d.power_w||0)+' W';
    if(document.getElementById('dEnergy'))document.getElementById('dEnergy').textContent=(d.energy_kwh||0).toFixed(3)+' kWh';
    var bc=document.getElementById('bcChips');
    if(bc){
      if(d.bc_enabled && d.bc_configured){
        bc.style.display='block';
        if(d.bc_valid){
          var agoChip=d.bc_ago>0?'<span class="chip" style="color:var(--gr)">vor '+d.bc_ago+' min</span>':'';
          document.getElementById('bcChipRow').innerHTML=
            '<span class="chip">&#127777; '+d.bc_temp.toFixed(1)+'&deg;C</span>'+
            '<span class="chip">pH '+d.bc_ph.toFixed(1)+'</span>'+
            '<span class="chip">Cl '+d.bc_chlorine.toFixed(2)+' mg/L</span>'+
            '<span class="chip">&#128267; '+d.bc_battery+'%</span>'+
            agoChip;
        } else {
          document.getElementById('bcChipRow').innerHTML='<span style="font-size:12px;color:var(--gr)">Noch keine Messung</span>';
        }
      } else {
        bc.style.display='none';
      }
    }
  }).catch(function(){});
}

function setCard(cid,sid,on){
  document.getElementById(cid).classList.toggle('on',!!on);
  document.getElementById(sid).textContent=on?'AN':'AUS';
}

function tog(what){
  var v=what==='pump'?st.pump:what==='heat'?st.heat:st.bubbles;
  fetch('/'+what+'?on='+(v?'0':'1')).then(function(){setTimeout(poll,400);});
}

function adjT(d){
  var cur=parseInt(document.getElementById('tTgt').textContent)||38;
  var nxt=Math.max(20,Math.min(42,cur+d));
  document.getElementById('tTgt').textContent=nxt;
  fetch('/temp?target='+nxt).then(function(){setTimeout(poll,600);});
}

function wifiScan(){
  var list=document.getElementById('wList');
  list.innerHTML='<div style="text-align:center;padding:14px;color:var(--gr)"><span class="sp">&#8635;</span> Suche...</div>';
  fetch('/api/wifi/scan').then(function(r){return r.json();}).then(function(ns){
    if(!ns.length){
      list.innerHTML='<div style="padding:12px;color:var(--gr);text-align:center">Keine Netzwerke gefunden</div>';
      return;
    }
    list.innerHTML=ns.map(function(n){
      var esc=escH(n);
      return '<div class="wi" data-ssid="'+esc+'" onclick="openMo(this)"><span>'+esc+'</span><span style="color:var(--gr)">&#8250;</span></div>';
    }).join('');
  }).catch(function(){
    list.innerHTML='<div style="color:var(--rd);padding:8px">Scan fehlgeschlagen</div>';
  });
}

function openMo(el){
  selSSID=el.getAttribute('data-ssid');
  document.getElementById('moTitle').textContent=selSSID;
  document.getElementById('moPwd').value='';
  document.getElementById('mo').classList.add('open');
}
function closeMo(){document.getElementById('mo').classList.remove('open');}
function connectW(){
  var pwd=document.getElementById('moPwd').value;
  fetch('/api/wifi/connect?ssid='+encodeURIComponent(selSSID)+'&pwd='+encodeURIComponent(pwd))
    .then(function(){closeMo();setTimeout(poll,2000);});
}

function etaFmt(min){
  if(min===-2)return 'Fertig!';
  if(min<0)return '--:--';
  var h=Math.floor(min/60);var m=min%60;
  return h+':'+(m<10?'0':'')+m+' Std';
}

function badge(v){
  return v?'<span class="badge b-on">JA</span>':'<span class="badge b-off">NEIN</span>';
}

function pressBtn(){
  var c=document.getElementById('bCode').value.trim();
  var m=document.getElementById('bMs').value.trim()||'500';
  if(!c)return;
  fetch('/press?code='+c+'&ms='+m).then(function(r){return r.text();}).then(function(t){alert(t);});
}

function mqttToggleEn(){
  var btn=document.getElementById('mqttEnBtn');
  var en=btn.dataset.en==='1';
  btn.dataset.en=en?'0':'1';
  btn.textContent=en?'Deaktiviert':'Aktiviert';
  btn.className='btn '+(en?'b-out':'b-pri');
}

function mqttScan(){
  var list=document.getElementById('mqttList');
  list.innerHTML='<div style="text-align:center;padding:12px;color:var(--gr)"><span class="sp">&#8635;</span> Suche...</div>';
  fetch('/api/mqtt/scan').then(function(r){return r.json();}).then(function(bs){
    if(!bs.length){list.innerHTML='<div style="padding:10px;color:var(--gr);text-align:center">Kein Broker gefunden</div>';return;}
    list.innerHTML=bs.map(function(b){
      var disp=(b.host||b.ip).replace(/\.local\.?$/,'');
      var esc=b.ip.replace(/&/g,'&amp;');
      return '<div class="wi" onclick="mqttSelect(\''+esc+'\','+b.port+')">'
        +'<div><div style="font-weight:600">'+disp+'</div>'
        +'<div style="font-size:11px;color:var(--gr)">'+esc+':'+b.port+'</div></div>'
        +'<span style="color:var(--gr)">&#8250;</span></div>';
    }).join('');
  }).catch(function(){list.innerHTML='<div style="color:var(--rd);padding:8px">Scan fehlgeschlagen</div>';});
}

function mqttSelect(ip,port){
  document.getElementById('mqttHost').value=ip;
  document.getElementById('mqttPort').value=port;
}

function mqttSave(){
  var en=document.getElementById('mqttEnBtn').dataset.en==='1'?1:0;
  var params='enabled='+en
    +'&host='+encodeURIComponent(document.getElementById('mqttHost').value)
    +'&port='+(document.getElementById('mqttPort').value||'1883')
    +'&user='+encodeURIComponent(document.getElementById('mqttUser').value)
    +'&pwd='+encodeURIComponent(document.getElementById('mqttPwd2').value)
    +'&topic='+encodeURIComponent(document.getElementById('mqttTopic').value||'m5pool')
    +'&cid='+encodeURIComponent(document.getElementById('mqttCid').value||'m5pool');
  fetch('/api/mqtt/save?'+params).then(function(r){return r.json();}).then(function(d){
    if(d.status==='ok')loadMqttForm();
  });
}

function loadMqttForm(){
  fetch('/api/mqtt').then(function(r){return r.json();}).then(function(d){
    document.getElementById('mqttHost').value=d.host||'';
    document.getElementById('mqttPort').value=d.port||1883;
    document.getElementById('mqttUser').value=d.user||'';
    document.getElementById('mqttTopic').value=d.topic||'m5pool';
    document.getElementById('mqttCid').value=d.cid||'m5pool';
    var btn=document.getElementById('mqttEnBtn');
    btn.dataset.en=d.enabled?'1':'0';
    btn.textContent=d.enabled?'Aktiviert':'Deaktiviert';
    btn.className='btn '+(d.enabled?'b-pri':'b-out');
    var st=document.getElementById('mqttStat');
    if(d.connected){st.textContent='Verbunden';st.style.color='var(--gn)';}
    else if(d.enabled){st.textContent='Getrennt';st.style.color='var(--rd)';}
    else{st.textContent='Deaktiviert';st.style.color='var(--gr)';}
  });
}

function toggleSec(bid,aid){
  var b=document.getElementById(bid);
  var a=document.getElementById(aid);
  var vis=b.style.display!=='none';
  b.style.display=vis?'none':'';
  a.textContent=vis?'expand_more':'expand_less';
}

function loadDisplayForm(){
  fetch('/api/display').then(function(r){return r.json();}).then(function(d){
    var btn=document.getElementById('dispLockBtn');
    btn.dataset.locked=d.locked?'1':'0';
    btn.textContent=d.locked?'Gesperrt':'Entsperrt';
    btn.className='btn '+(d.locked?'b-pri':'b-out');
    document.getElementById('dispBr').value=d.brightness;
    document.getElementById('dispBrVal').textContent=d.brightness;
    var ss=document.getElementById('ssEnBtn');
    ss.dataset.en=d.ss_enabled?'1':'0';
    ss.textContent=d.ss_enabled?'Aktiviert':'Deaktiviert';
    ss.className='btn '+(d.ss_enabled?'b-pri':'b-out');
  });
}
function ssToggleEn(){
  var btn=document.getElementById('ssEnBtn');
  var en=btn.dataset.en==='1';
  fetch('/api/display/screensaver?on='+(en?'0':'1')).then(function(r){return r.json();}).then(function(d){
    btn.dataset.en=d.ss_enabled?'1':'0';
    btn.textContent=d.ss_enabled?'Aktiviert':'Deaktiviert';
    btn.className='btn '+(d.ss_enabled?'b-pri':'b-out');
  });
}

function dispToggleLock(){
  var btn=document.getElementById('dispLockBtn');
  var locked=btn.dataset.locked==='1';
  fetch('/api/display/lock?on='+(locked?'0':'1')).then(function(r){return r.json();}).then(function(d){
    btn.dataset.locked=d.locked?'1':'0';
    btn.textContent=d.locked?'Gesperrt':'Entsperrt';
    btn.className='btn '+(d.locked?'b-pri':'b-out');
  });
}

function dispSave(){
  var v=document.getElementById('dispBr').value;
  fetch('/api/display/brightness?val='+v);
}

function energyReset(){
  if(confirm('Energiez\xe4hler zur\xfccksetzen?'))fetch('/api/energy/reset');
}

function deviceRestart(){
  if(!confirm('Ger\xe4t wirklich neu starten?'))return;
  fetch('/api/restart').then(function(){
    alert('Ger\xe4t wird neu gestartet...');
  }).catch(function(){
    alert('Ger\xe4t wird neu gestartet...');
  });
}

function loadBcForm(){
  fetch('/api/blueconnect').then(function(r){return r.json();}).then(function(d){
    var btn=document.getElementById('bcEnBtn');
    btn.dataset.en=d.enabled?'1':'0';
    btn.textContent=d.enabled?'Aktiviert':'Deaktiviert';
    btn.className='btn '+(d.enabled?'b-pri':'b-out');
    document.getElementById('bcMac').value=d.mac||'';
    var stat=document.getElementById('bcStat');
    if(d.valid){
      stat.textContent=d.ago>0?'vor '+d.ago+' min':'Aktiv';
      stat.style.color='var(--gn)';
    } else {
      stat.textContent=d.enabled?'Keine Messung':'--';
      stat.style.color=d.enabled?'var(--or)':'var(--gr)';
    }
  });
}
function bcToggleEn(){
  var btn=document.getElementById('bcEnBtn');
  var en=btn.dataset.en==='1';
  btn.dataset.en=en?'0':'1';
  btn.textContent=en?'Deaktiviert':'Aktiviert';
  btn.className='btn '+(en?'b-out':'b-pri');
}
function bcSave(){
  var en=document.getElementById('bcEnBtn').dataset.en==='1'?1:0;
  var mac=encodeURIComponent(document.getElementById('bcMac').value.trim().toUpperCase());
  fetch('/api/blueconnect/save?enabled='+en+'&mac='+mac).then(function(r){return r.json();}).then(function(d){
    if(d.status==='ok')loadBcForm();
  });
}
function bcScan(){
  var list=document.getElementById('bcList');
  list.innerHTML='<div style="text-align:center;padding:12px;color:var(--gr)"><span class="sp">&#8635;</span> Suche L&auml;uft (5s)...</div>';
  fetch('/api/blueconnect/scan').then(function(r){return r.json();}).then(function(devs){
    if(!devs.length){list.innerHTML='<div style="padding:10px;color:var(--gr);text-align:center">Keine Ger&auml;te gefunden</div>';return;}
    list.innerHTML=devs.map(function(d){
      var esc=d.mac.replace(/&/g,'&amp;');
      return '<div class="wi" onclick="bcSelect(\''+esc+'\')">'
        +'<div><div style="font-weight:600">'+escH(d.name)+'</div>'
        +'<div style="font-size:11px;color:var(--gr)">'+esc+' &bull; '+d.rssi+' dBm</div></div>'
        +'<span style="color:var(--gr)">&#8250;</span></div>';
    }).join('');
  }).catch(function(){list.innerHTML='<div style="color:var(--rd);padding:8px">Scan fehlgeschlagen</div>';});
}
function bcSelect(mac){
  document.getElementById('bcMac').value=mac;
  document.getElementById('bcList').innerHTML='';
}
function bcRead(){
  var stat=document.getElementById('bcStat');
  stat.textContent='Verbinde...';stat.style.color='var(--or)';
  fetch('/api/blueconnect/read').then(function(){setTimeout(loadBcForm,22000);});
}

function loadHostnameForm(){
  fetch('/api/hostname').then(function(r){return r.json();}).then(function(d){
    document.getElementById('hostnameInput').value=d.hostname||'';
  });
}
function hostnameSave(){
  var h=encodeURIComponent(document.getElementById('hostnameInput').value.trim());
  if(!h)return;
  fetch('/api/hostname/save?hostname='+h).then(function(r){return r.json();}).then(function(d){
    if(d.status==='ok')loadHostnameForm();
  });
}

function drawTempChart(){
  var cv=document.getElementById('tChart');
  if(!cv)return;
  var dpr=window.devicePixelRatio||1;
  var W=cv.offsetWidth||300;
  var H=Math.min(cv.offsetHeight||150,200);  // Höhe auf Desktop begrenzen
  cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);
  var g=cv.getContext('2d');
  g.scale(dpr,dpr);
  g.fillStyle='#1c1c1e';g.fillRect(0,0,W,H);
  fetch('/api/temphistory').then(function(r){return r.json();}).then(function(d){
    var v=d.values||[],n=v.length,tgt=d.target||38;
    if(n<2){
      g.fillStyle='#757575';g.font='12px sans-serif';
      g.textAlign='center';g.textBaseline='middle';
      g.fillText('Daten werden gesammelt...',W/2,H/2);
      return;
    }
    var mn=v[0],mx=v[0];
    for(var i=1;i<n;i++){if(v[i]<mn)mn=v[i];if(v[i]>mx)mx=v[i];}
    if(mx-mn<2){mn=Math.max(0,mn-1);mx=Math.min(60,mx+1);}
    var rng=mx-mn||1;
    var pt=14,pr=32,pb=18,pl=6;
    var pw=W-pl-pr,ph=H-pt-pb;
    var bot=pt+ph;
    function cx(i){return pl+(i*pw)/(n>1?n-1:1);}
    function cy(val){return pt+ph-((val-mn)*ph/rng);}
    // Hilfsfunktion: smooth Bezier-Pfad aufbauen (Midpoint-Methode)
    function buildPath(){
      g.moveTo(cx(0),cy(v[0]));
      if(n===2){g.lineTo(cx(1),cy(v[1]));return;}
      for(var i=1;i<n-1;i++){
        g.quadraticCurveTo(cx(i),cy(v[i]),(cx(i)+cx(i+1))/2,(cy(v[i])+cy(v[i+1]))/2);
      }
      g.quadraticCurveTo(cx(n-2),cy(v[n-2]),cx(n-1),cy(v[n-1]));
    }
    // Horizontale Rasterlinien
    g.lineWidth=1;
    for(var ri=1;ri<=3;ri++){
      var yg=pt+ph*ri/4;
      g.strokeStyle='#2c2c2e';g.beginPath();g.setLineDash([3,4]);
      g.moveTo(pl,yg);g.lineTo(pl+pw,yg);g.stroke();
    }
    g.setLineDash([]);
    // Zieltemperatur-Linie (orange, gepunktet)
    if(tgt>=mn&&tgt<=mx){
      var yt=cy(tgt);
      g.strokeStyle='#ff9800';g.lineWidth=1;
      g.beginPath();g.setLineDash([3,4]);
      g.moveTo(pl,yt);g.lineTo(pl+pw,yt);g.stroke();
      g.setLineDash([]);
    }
    // Zeitachsen-Markierungen (alle 6h)
    var sph=12;
    for(var hr=6;hr<24;hr+=6){
      var si=n-1-hr*sph;
      if(si>=0&&si<n){
        var tx=cx(si);
        g.strokeStyle='#262626';g.lineWidth=1;g.setLineDash([2,4]);
        g.beginPath();g.moveTo(tx,pt);g.lineTo(tx,bot);g.stroke();
        g.setLineDash([]);
        g.fillStyle='#555';g.font='9px sans-serif';
        g.textAlign='center';g.textBaseline='bottom';
        g.fillText('-'+hr+'h',tx,H-1);
      }
    }
    // Füllfläche unter der Linie (blau, opacity 0.3)
    var grad=g.createLinearGradient(0,pt,0,bot);
    grad.addColorStop(0,'rgba(3,169,244,0.3)');
    grad.addColorStop(1,'rgba(3,169,244,0.05)');
    g.beginPath();
    buildPath();
    g.lineTo(cx(n-1),bot);g.lineTo(cx(0),bot);g.closePath();
    g.fillStyle=grad;g.fill();
    // Temperaturlinie (blau, smooth, mit Glow)
    g.strokeStyle='#03a9f4';
    g.lineWidth=2;g.lineCap='round';g.lineJoin='round';
    g.shadowColor='rgba(3,169,244,0.5)';g.shadowBlur=5;
    g.beginPath();buildPath();g.stroke();
    g.shadowBlur=0;
    // Letzter Messpunkt (weißer Punkt)
    g.fillStyle='#fff';g.beginPath();g.arc(cx(n-1),cy(v[n-1]),3,0,Math.PI*2);g.fill();
    // Y-Beschriftung (Min/Max)
    g.fillStyle='#757575';g.font='10px sans-serif';g.textAlign='left';
    g.textBaseline='top';g.fillText(mx+'\xb0',pl+pw+4,pt);
    g.textBaseline='bottom';g.fillText(mn+'\xb0',pl+pw+4,bot);
  }).catch(function(){});
}
setInterval(drawTempChart,300000);
setInterval(poll,3000);
poll();
drawTempChart();
</script>
</body>
</html>
)POOL";

void setupWebServer() {
  httpServer.on("/", HTTP_GET, []() {
    httpServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
    httpServer.send(200, "text/html", "");
    httpServer.sendContent_P(INDEX_HTML_P1);
    httpServer.sendContent(
      "<div class=\"row\"><span class=\"rl\">Firmware</span>"
      "<span class=\"rv\">M5-Pool v" FW_VERSION "</span></div>"
    );
    httpServer.sendContent_P(INDEX_HTML_P2);
    httpServer.sendContent("");  // flush
  });

  httpServer.on("/api/state", HTTP_GET, []() {
    const SpaState& s = spa.state();
    uint8_t raw[11];
    spa.dbgRaw(raw);
    // static: verhindert 1100-Byte Stack-Allokation im HTTP-Handler-Kontext
    // (Arduino-Loop-Task-Stack nur 8 KB; zusammen mit HTTP-Server-Frames zu eng).
    static char buf[1100];
    snprintf(buf, sizeof(buf),
      "{\"cs\":%lu,\"pkt\":%lu,\"out\":%lu,\"code\":\"%04X\",\"qlen\":%d,"
      "\"temp\":%u,\"target\":%u,\"err\":%u,"
      "\"pump\":%d,\"heat\":%d,\"bubbles\":%d,\"power\":%d,\"locked\":%d,"
      "\"raw\":\"%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\","
      "\"wifi\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,\"ip\":\"%s\",\"mac\":\"%s\","
      "\"model\":%d,"
      "\"eta_min\":%ld,\"rise_rate\":%.2f,"
      "\"power_w\":%u,\"energy_kwh\":%.3f,"
      "\"disp_locked\":%d,\"brightness\":%u,"
      "\"bc_enabled\":%d,\"bc_configured\":%d,"
      "\"bc_valid\":%d,\"bc_temp\":%.1f,\"bc_ph\":%.2f,"
      "\"bc_chlorine\":%.2f,\"bc_battery\":%u,\"bc_ago\":%lu}",
      spa.dbgCsCount(), spa.dbgPktCount(), spa.dbgDataOutCount(), spa.dbgDspCode(),
      spa.dbgBtnQLen(),
      s.tempC, s.targetC, s.error,
      s.pump ? 1 : 0, s.heat ? 1 : 0, s.bubbles ? 1 : 0, s.power ? 1 : 0, s.locked ? 1 : 0,
      raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],raw[8],raw[9],raw[10],
      wifiStatus.c_str(), WiFi.SSID().c_str(),
      WiFi.RSSI(), WiFi.localIP().toString().c_str(), WiFi.macAddress().c_str(),
      pumpModel,
      (long)heatingETA.etaMin, heatingETA.riseRate,
      energyData.powerW, energyData.energyKwh,
      displayLocked ? 1 : 0, displayBrightness,
      bcCfg.enabled ? 1 : 0, (bcCfg.enabled && bcCfg.macAddress.length() >= 17) ? 1 : 0,
      bcData.valid ? 1 : 0,
      bcData.tempC, bcData.pH, bcData.chlorine, bcData.battery,
      bcData.valid ? (unsigned long)((millis() - bcData.lastReadMs) / 60000UL) : 0UL);
    httpServer.send(200, "application/json", buf);
  });

  // Legacy alias
  httpServer.on("/debug", HTTP_GET, []() {
    const SpaState& s = spa.state();
    uint8_t raw[11];
    spa.dbgRaw(raw);
    static char buf[800];
    snprintf(buf, sizeof(buf),
      "{\"cs\":%lu,\"pkt\":%lu,\"out\":%lu,\"code\":\"%04X\",\"qlen\":%d,\"pendPump\":%d,"
      "\"temp\":%u,\"target\":%u,\"err\":%u,"
      "\"pump\":%d,\"heat\":%d,\"bubbles\":%d,\"power\":%d,\"locked\":%d,"
      "\"raw\":\"%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X\","
      "\"wifi\":\"%s\",\"model\":%d,"
      "\"heap\":%lu,\"heap_min\":%lu,\"stack\":%u,\"reset_reason\":%u}",
      spa.dbgCsCount(), spa.dbgPktCount(), spa.dbgDataOutCount(), spa.dbgDspCode(),
      spa.dbgBtnQLen(), spa.dbgPendPump() ? 1 : 0,
      s.tempC, s.targetC, s.error,
      s.pump ? 1 : 0, s.heat ? 1 : 0, s.bubbles ? 1 : 0, s.power ? 1 : 0, s.locked ? 1 : 0,
      raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],raw[8],raw[9],raw[10],
      wifiStatus.c_str(), pumpModel,
      (unsigned long)ESP.getFreeHeap(),
      (unsigned long)ESP.getMinFreeHeap(),
      (unsigned)uxTaskGetStackHighWaterMark(NULL),
      (unsigned)esp_reset_reason());
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/pump", HTTP_GET, []() {
    bool on = httpServer.hasArg("on") ? httpServer.arg("on") == "1" : !spa.state().pump;
    spa.setPump(on);
    syncFromSpa();
    httpServer.send(200, "text/plain", on ? "pump:on" : "pump:off");
  });

  httpServer.on("/heat", HTTP_GET, []() {
    bool on = httpServer.hasArg("on") ? httpServer.arg("on") == "1" : !spa.state().heat;
    spa.setHeat(on);
    syncFromSpa();
    httpServer.send(200, "text/plain", on ? "heat:on" : "heat:off");
  });

  httpServer.on("/bubbles", HTTP_GET, []() {
    bool on = httpServer.hasArg("on") ? httpServer.arg("on") == "1" : !spa.state().bubbles;
    spa.setBubbles(on);
    syncFromSpa();
    httpServer.send(200, "text/plain", on ? "bubbles:on" : "bubbles:off");
  });

  httpServer.on("/temp", HTTP_GET, []() {
    if (httpServer.hasArg("target")) {
      int t = httpServer.arg("target").toInt();
      if (t >= 20 && t <= 42) {
        spa.setTargetTemp((uint8_t)t);
        syncFromSpa();
        httpServer.send(200, "text/plain", ("target:" + String(t)).c_str());
        return;
      }
    }
    httpServer.send(400, "text/plain", "use ?target=20..42");
  });

  httpServer.on("/power", HTTP_GET, []() {
    spa.qButtonDirect(0x0000, 600);
    spa.qButtonDirect(0x1B1B, 200);
    httpServer.send(200, "text/plain", "power:pressed");
  });

  httpServer.on("/press", HTTP_GET, []() {
    if (httpServer.hasArg("code")) {
      uint16_t code = (uint16_t)strtol(httpServer.arg("code").c_str(), nullptr, 16);
      uint32_t ms   = httpServer.hasArg("ms") ? (uint32_t)httpServer.arg("ms").toInt() : 500;
      spa.qButtonDirect(code, ms);
      spa.qButtonDirect(0x1B1B, 200);
      char resp[32];
      snprintf(resp, sizeof(resp), "press:%04X for %lums", code, ms);
      httpServer.send(200, "text/plain", resp);
    } else {
      httpServer.send(400, "text/plain", "use ?code=XXXX&ms=500");
    }
  });

  httpServer.on("/api/wifi/scan", HTTP_GET, []() {
    // Kein disconnect(): Der Scan läuft auch verbunden, und die Antwort muss noch raus.
    int n = WiFi.scanNetworks();
    String json = "[";
    int cnt = (n > 0) ? (n > 20 ? 20 : n) : 0;
    for (int i = 0; i < cnt; i++) {
      if (i > 0) json += ",";
      String ssid = WiFi.SSID(i);
      ssid.replace("\\", "\\\\");
      ssid.replace("\"", "\\\"");
      json += "\"" + ssid + "\"";
    }
    json += "]";
    httpServer.send(200, "application/json", json);
  });

  httpServer.on("/api/mqtt", HTTP_GET, []() {
    char buf[300];
    snprintf(buf, sizeof(buf),
      "{\"enabled\":%d,\"host\":\"%s\",\"port\":%d,\"user\":\"%s\","
      "\"topic\":\"%s\",\"cid\":\"%s\",\"connected\":%d}",
      mqttCfg.enabled ? 1 : 0,
      mqttCfg.host.c_str(),
      mqttCfg.port,
      mqttCfg.user.c_str(),
      mqttCfg.baseTopic.c_str(),
      mqttCfg.clientId.c_str(),
      mqttConnected() ? 1 : 0);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/mqtt/save", HTTP_GET, []() {
    if (httpServer.hasArg("host"))    mqttCfg.host      = httpServer.arg("host");
    if (httpServer.hasArg("port"))    mqttCfg.port      = httpServer.arg("port").toInt();
    if (httpServer.hasArg("user"))    mqttCfg.user      = httpServer.arg("user");
    if (httpServer.hasArg("pwd") && httpServer.arg("pwd").length() > 0)
                                      mqttCfg.password  = httpServer.arg("pwd");
    if (httpServer.hasArg("topic"))   mqttCfg.baseTopic = httpServer.arg("topic");
    if (httpServer.hasArg("cid"))     mqttCfg.clientId  = httpServer.arg("cid");
    if (httpServer.hasArg("enabled")) mqttCfg.enabled   = httpServer.arg("enabled") == "1";
    saveMqttConfig();
    setupMqtt();
    httpServer.send(200, "application/json", "{\"status\":\"ok\"}");
  });

  httpServer.on("/api/mqtt/scan", HTTP_GET, []() {
    httpServer.send(200, "application/json", mqttScanBrokers());
  });

  httpServer.on("/api/display", HTTP_GET, []() {
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"locked\":%d,\"brightness\":%u,\"ss_enabled\":%d}",
             displayLocked ? 1 : 0, displayBrightness, ssEnabled ? 1 : 0);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/display/screensaver", HTTP_GET, []() {
    if (httpServer.hasArg("on")) {
      ssEnabled = httpServer.arg("on") == "1";
      saveConfig();
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"ss_enabled\":%d}", ssEnabled ? 1 : 0);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/display/lock", HTTP_GET, []() {
    if (httpServer.hasArg("on")) {
      displayLocked = httpServer.arg("on") == "1";
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"locked\":%d}", displayLocked ? 1 : 0);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/display/brightness", HTTP_GET, []() {
    if (httpServer.hasArg("val")) {
      int v = httpServer.arg("val").toInt();
      if (v >= 10 && v <= 255) {
        displayBrightness = (uint8_t)v;
        applyDisplaySettings();
        saveConfig();
      }
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"brightness\":%u}", displayBrightness);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/energy/reset", HTTP_GET, []() {
    resetEnergy();
    httpServer.send(200, "application/json", "{\"status\":\"ok\"}");
  });

  httpServer.on("/api/restart", HTTP_GET, []() {
    httpServer.send(200, "application/json", "{\"status\":\"restarting\"}");
    delay(300);
    ESP.restart();
  });

  httpServer.on("/api/blueconnect", HTTP_GET, []() {
    uint32_t agoMin = (bcData.valid && bcData.lastReadMs > 0)
                      ? (millis() - bcData.lastReadMs) / 60000UL : 0;
    char buf[256];
    snprintf(buf, sizeof(buf),
      "{\"enabled\":%d,\"mac\":\"%s\",\"valid\":%d,"
      "\"temp\":%.1f,\"ph\":%.2f,\"orp\":%.0f,"
      "\"chlorine\":%.2f,\"cond\":%.0f,\"salt\":%.0f,\"battery\":%u,\"ago\":%u}",
      bcCfg.enabled ? 1 : 0, bcCfg.macAddress.c_str(), bcData.valid ? 1 : 0,
      bcData.tempC, bcData.pH, bcData.orp,
      bcData.chlorine, bcData.conductivity, bcData.salt, bcData.battery, agoMin);
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/blueconnect/save", HTTP_GET, []() {
    if (httpServer.hasArg("enabled")) bcCfg.enabled = httpServer.arg("enabled") == "1";
    if (httpServer.hasArg("mac"))     bcCfg.macAddress = httpServer.arg("mac");
    saveBlueConnectConfig();
    httpServer.send(200, "application/json", "{\"status\":\"ok\"}");
  });

  httpServer.on("/api/blueconnect/scan", HTTP_GET, []() {
    httpServer.send(200, "application/json", scanBlueConnect());
  });

  httpServer.on("/api/blueconnect/read", HTTP_GET, []() {
    triggerBlueConnectRead();
    httpServer.send(200, "application/json", "{\"status\":\"triggered\"}");
  });

  httpServer.on("/api/hostname", HTTP_GET, []() {
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"hostname\":\"%s\"}", deviceHostname.c_str());
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/hostname/save", HTTP_GET, []() {
    if (httpServer.hasArg("hostname")) {
      String h = httpServer.arg("hostname");
      h.trim();
      if (h.length() > 0 && h.length() <= 32) {
        deviceHostname = h;
        saveConfig();
        WiFi.setHostname(deviceHostname.c_str());
      }
    }
    httpServer.send(200, "application/json", "{\"status\":\"ok\"}");
  });

  httpServer.on("/favicon.svg", HTTP_GET, []() {
    // Einfaches Thermometer-Icon auf dunklem Hintergrund (erkennbar ab 16×16 px)
    static const char SVG[] PROGMEM =
      "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
      "<rect width='24' height='24' rx='6' fill='#101114'/>"
      "<path fill='#03a9f4' d='M15 13V5a3 3 0 0 0-6 0v8a5 5 0 1 0 6 0z'/>"
      "</svg>";
    httpServer.send(200, "image/svg+xml", SVG);
  });

  httpServer.on("/api/temphistory", HTTP_GET, []() {
    // Ringspeicher chronologisch (ältester Wert zuerst) als JSON-Array ausgeben.
    // Puffer: 288 × max. 3 Zeichen + Komma = 1152 + ~60 Overhead → 1300 reichen.
    static char buf[1300];
    int pos = 0;
    pos += snprintf(buf + pos, sizeof(buf) - pos,
                    "{\"count\":%u,\"target\":%d,\"values\":[",
                    tempHistoryCount, (int)targetTemp);
    for (uint16_t i = 0; i < tempHistoryCount; i++) {
      int idx = ((int)tempHistoryIdx - (int)tempHistoryCount + (int)i + 288) % 288;
      if (i > 0 && pos < (int)sizeof(buf) - 6) buf[pos++] = ',';
      pos += snprintf(buf + pos, sizeof(buf) - pos, "%u", tempHistory[idx]);
    }
    if (pos < (int)sizeof(buf) - 3) { buf[pos++] = ']'; buf[pos++] = '}'; buf[pos] = '\0'; }
    httpServer.send(200, "application/json", buf);
  });

  httpServer.on("/api/wifi/connect", HTTP_GET, []() {
    if (httpServer.hasArg("ssid")) {
      targetSSID = httpServer.arg("ssid");
      wifiPwd    = httpServer.hasArg("pwd") ? httpServer.arg("pwd") : "";
      WiFi.begin(targetSSID.c_str(), wifiPwd.c_str());
      wifiStatus = "Verbinden...";
      saveConfig();
      httpServer.send(200, "application/json", "{\"status\":\"connecting\"}");
    } else {
      httpServer.send(400, "application/json", "{\"error\":\"missing ssid\"}");
    }
  });

  httpServer.begin();
}
