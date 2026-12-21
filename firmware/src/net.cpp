#include "net.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#include <mbedtls/md.h>
#include "config.h"
#include "imu.h"
#include "settings.h"
#include "touch.h"
#include "updater.h"

namespace Net {

static WebServer server(80);
static DNSServer dns;
static bool portal = false;
static uint32_t portalStart = 0, lastScan = 0;
static bool seen = false;
static String options;   // <option>-Liste der gefundenen Netze

// Mesh / Repeater: mehrere Zugangspunkte mit demselben Namen. Der ESP32 bleibt sonst ewig am
// ersten, mit dem er sich verbunden hat - auch wenn der nahe Knoten nur kurz weg war.
// Darum regelmäßig nachsehen und zu einem deutlich stärkeren Knoten wechseln.
static const int ROAM_BETTER_DB = 8;               // so viel stärker muss der andere sein
static uint32_t lastRoamCheck = 0;
static bool roamScan = false, printScan = false;
static uint8_t bestBssid[6];
static int bestRssi = -127, bestChannel = 0;
static const uint32_t PORTAL_TIMEOUT = 10 * 60 * 1000;

String deviceName() {
  uint64_t mac = ESP.getEfuseMac();
  char buf[24];
  snprintf(buf, sizeof(buf), "Sanduhr-%04X", (uint16_t)(mac >> 32));
  return String(buf);
}

// Netze suchen, ohne die Hauptschleife anzuhalten: ein Scan über alle Kanäle dauert mehrere
// Sekunden, länger als der Loop-Watchdog (5 s) erlaubt. Ergebnis holt pollScan() ab.
static bool scanning = false;

static void startScan() {
  if (scanning) return;
  scanning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
  lastScan = millis();
}

// true, wenn gerade ein Scan fertig geworden ist
static bool pollScan() {
  if (!scanning) return false;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return false;
  scanning = false;
  if (n < 0) return false;   // fehlgeschlagen
  options = "";
  seen = false;
  bestRssi = -127;
  if (printScan) Serial.printf("WLAN: %d Netze sichtbar (* = eigenes, > = verbunden)\n", n);
  String cur = connected() ? WiFi.BSSIDstr() : "";
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    bool own = s == settings.ssid && !s.isEmpty();
    if (printScan)
      Serial.printf("  %c%c %4d dBm  Kanal %2d  %s  %s\n", own ? '*' : ' ', WiFi.BSSIDstr(i) == cur ? '>' : ' ',
                    WiFi.RSSI(i), WiFi.channel(i), WiFi.BSSIDstr(i).c_str(), s.c_str());
    if (own) {
      seen = true;
      if (WiFi.RSSI(i) > bestRssi) {
        bestRssi = WiFi.RSSI(i);
        bestChannel = WiFi.channel(i);
        memcpy(bestBssid, WiFi.BSSID(i), 6);
      }
    }
    if (options.indexOf(">" + s + "<") >= 0 || s.isEmpty()) continue;
    options += "<option>" + s + "</option>";
  }
  WiFi.scanDelete();
  printScan = false;
  return true;
}

void listNetworks() {
  printScan = true;
  startScan();
}

// Nach einem Scan: zu einem deutlich stärkeren Knoten desselben Netzes wechseln
static void maybeRoam() {
  if (!connected() || bestRssi == -127) return;
  int cur = WiFi.RSSI();
  if (memcmp(bestBssid, WiFi.BSSID(), 6) == 0 || bestRssi < cur + ROAM_BETTER_DB) return;
  Serial.printf("WLAN: wechsle zu stärkerem Knoten %02X:%02X:%02X:%02X:%02X:%02X (%d dBm statt %d dBm)\n", bestBssid[0],
                bestBssid[1], bestBssid[2], bestBssid[3], bestBssid[4], bestBssid[5], bestRssi, cur);
  WiFi.begin(settings.ssid.c_str(), settings.pass.c_str(), bestChannel, bestBssid);
}

void begin() {
  WiFi.persistent(false);
  WiFi.setHostname(deviceName().c_str());
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
  // Alle Kanäle absuchen und den stärksten Zugangspunkt nehmen statt des ersten gefundenen
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  if (configured()) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.ssid.c_str(), settings.pass.c_str());
    Serial.printf("WLAN: verbinde mit \"%s\"\n", settings.ssid.c_str());
  } else {
    WiFi.mode(WIFI_OFF);
    Serial.println("WLAN: nicht eingerichtet (A+B 5 s halten)");
  }
}

// ---------- Service page (PIN): check, all settings, sensor mounting, factory reset ----------
static String session;                 // cookie value while logged in, empty = nobody
static uint8_t pinFails = 0;
static uint32_t pinLockMs = 0;         // start of the lock after too many wrong PINs
static const uint8_t PIN_TRIES = 5;
static const uint32_t PIN_LOCK = 60 * 1000;

#ifdef SERVICE_PIN_HASH
static bool pinOk(const String &pin) {
  String msg = "xmax_led|" + pin;
  uint8_t h[32];
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t *)msg.c_str(), msg.length(), h);
  char hex[65];
  for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]);
  return !strcmp(hex, SERVICE_PIN_HASH);
}
#endif

static bool loggedIn() {
  return session.length() && server.header("Cookie").indexOf("sid=" + session) >= 0;
}

static String esc(const String &s) {
  String r;
  for (char c : s) {
    if (c == '&') r += "&amp;";
    else if (c == '<') r += "&lt;";
    else if (c == '>') r += "&gt;";
    else if (c == '"') r += "&quot;";
    else if (c == '\'') r += "&#39;";
    else r += c;
  }
  return r;
}

static String serviceHead() {
  return F("<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>Service</title><style>body{font-family:system-ui,sans-serif;max-width:420px;margin:24px auto;padding:0 16px;"
           "background:#14110d;color:#eee}input,select,button{width:100%;font-size:17px;padding:12px;margin:6px 0 14px;box-sizing:border-box;"
           "border-radius:6px;border:1px solid #555;background:#221d17;color:#eee}button{background:#f0a63a;color:#000;border:0;font-weight:600}"
           "input[type=checkbox]{width:auto;margin-right:8px}small{color:#aaa}h3{margin-top:32px}"
           "button.s{background:#332c24;color:#eee}a{color:#f0a63a}.m{padding:10px;border-radius:6px;background:#1f3a24}.e{background:#4a1f1a}"
           "</style><h2>Service</h2>");
}

static String option(int value, const String &name, bool selected) {
  return "<option value=" + String(value) + (selected ? " selected>" : ">") + name + "</option>";
}

// Form with every stored setting
static String settingsForm() {
  String h = F("<h3>Einstellungen</h3><form method=post action=/settings><label>Helligkeit</label><select name=bright>");
  for (int i = 0; i < N_BRIGHT; i++) h += option(i, "Stufe " + String(i + 1), i == settings.brightIdx);
  h += F("</select><label>Laufzeit der Sanduhr</label><select name=dur>");
  for (int i = 0; i < N_DUR; i++) h += option(i, String(DURATIONS_S[i] / 60) + " min", i == settings.durIdx);
  h += F("</select><label>Matrix</label><select name=height>");
  h += option(16, "16 × 16", settings.height == 16) + option(32, "16 × 32", settings.height == 32);
  h += String("</select><label><input type=checkbox name=swap value=1") + (settings.swapKeys ? " checked" : "") +
       ">Tasten A und B vertauschen</label>";
  h += String("<label><input type=checkbox name=rot value=1") + (settings.rotate180 ? " checked" : "") +
       ">Anzeige um 180° drehen <small>(Prototyp: aus)</small></label>";
  h += F("<label>WLAN-Name <small>(leer = kein WLAN)</small></label><input name=ssid maxlength=32 autocomplete=off value=\"");
  h += esc(settings.ssid) + "\"><label>WLAN-Passwort <small>(" + (settings.pass.length() ? "gesetzt" : "nicht gesetzt");
  h += F("; leer = behalten, bei neuem WLAN-Namen = offenes Netz)</small></label><input name=pass type=password maxlength=63 autocomplete=off>"
         "<label>Update-Kanal</label><select name=channel>");
  h += String("<option value=stabil") + (settings.channel == "test" ? "" : " selected") + ">stabil</option>";
  h += String("<option value=test") + (settings.channel == "test" ? " selected" : "") + ">test (Prototyp)</option>";
  h += "</select><label>Update-Minute <small>(0-" + String(OTA_MINUTES - 1) + " nach " + String(OTA_NIGHT_FROM) +
       ":00 Uhr)</small></label><input name=otamin type=number min=0 max=" + String(OTA_MINUTES - 1) + " value=" + String(settings.otaMinute) + ">";
  h += F("<button>Alles neu schreiben und neu starten</button></form>");
  return h;
}

static void sendService(const String &msg, bool ok = true) {
  String h = serviceHead();
  if (msg.length()) h += String("<p class='m") + (ok ? "" : " e") + "'>" + msg + "</p>";
  if (!loggedIn()) {
    h += F("<form method=post action=/login><label>PIN</label><input name=pin type=password inputmode=numeric autocomplete=off>"
           "<button>Weiter</button></form>");
  } else {
    h += F("<form action=/check><button>Check: Sensor, Tasten, Matrix</button></form>");
    h += settingsForm();
    h += String("<h3>Einbaulage des Sensors</h3><p>Aktuell: ") + (Imu::calibrated() ? "eingemessen" : "Standard") + "</p>";
    h += F("<p>1. Sanduhr hochkant aufrecht auf die schmale Seite stellen. Der Pfeil auf der Matrix muss nach oben zeigen. Stillhalten.</p>"
           "<form method=post action=/cal1><button>Jetzt steht sie aufrecht</button></form>"
           "<p>2. Sanduhr flach auf das Gesicht legen (Matrix nach unten).</p>"
           "<form method=post action=/cal2><button>Jetzt liegt sie auf dem Gesicht</button></form>"
           "<form method=post action=/cal0><button class=s>Auf Standard zurücksetzen</button></form>"
           "<h3>Werkseinstellungen</h3><p>Löscht alles: WLAN, Einbaulage des Sensors und alle Einstellungen. Update-Kanal wird „stabil“.</p>"
           "<form method=post action=/factory><label><input type=checkbox name=sure value=1 required>Ja, alles löschen</label>"
           "<button class=s>Werkseinstellungen</button></form>");
  }
  h += F("<p><a href=/>Zurück</a></p>");
  server.send(200, "text/html", h);
}

// Write all settings from scratch, then restart so that every part starts with them
static void rewriteAndRestart() {
  if (!settings.rewrite()) {
    sendService("Schreiben fehlgeschlagen: Die Kontrolle stimmt nicht. Bitte noch einmal.", false);
    return;
  }
  Serial.println("Einstellungen komplett neu geschrieben und geprüft, Neustart");
  server.send(200, "text/html", serviceHead() + F("<p class=m>Alle Einstellungen neu geschrieben und geprüft. Die Sanduhr startet neu.</p>"));
  delay(1500);
  ESP.restart();
}

static int argInt(const char *name, int lo, int hi, int keep) {
  String v = server.arg(name);
  return v.isEmpty() ? keep : constrain((int)v.toInt(), lo, hi);
}

static void saveSettings() {
  if (!loggedIn()) { sendService("Bitte zuerst die PIN eingeben.", false); return; }
  portalStart = millis();
  String ssid = server.arg("ssid"), pass = server.arg("pass");
  if (pass.length() && pass.length() < 8) { sendService("Das WLAN-Passwort braucht mindestens 8 Zeichen. Nichts gespeichert.", false); return; }
  if (ssid.isEmpty()) settings.pass = "";
  else if (pass.length() || ssid != settings.ssid) settings.pass = pass;
  settings.ssid = ssid;
  settings.channel = server.arg("channel") == "test" ? "test" : "stabil";
  settings.brightIdx = argInt("bright", 0, N_BRIGHT - 1, settings.brightIdx);
  settings.durIdx = argInt("dur", 0, N_DUR - 1, settings.durIdx);
  settings.swapKeys = server.arg("swap") == "1";
  settings.rotate180 = server.arg("rot") == "1";
  settings.height = argInt("height", 16, 32, settings.height) == 16 ? 16 : 32;
  settings.otaMinute = argInt("otamin", 0, OTA_MINUTES - 1, settings.otaMinute);
  rewriteAndRestart();
}

static void factoryReset() {
  if (!loggedIn()) { sendService("Bitte zuerst die PIN eingeben.", false); return; }
  if (server.arg("sure") != "1") { sendService("Bitte erst das Häkchen setzen.", false); return; }
  settings.factoryDefaults();
  rewriteAndRestart();
}

// ---------- Hardware check ----------
static const uint32_t STEP_MS = 2000, PATTERN_MS = 10000;
static uint32_t checkPoll = 0;          // last poll of the open check page, 0 = none
static uint32_t matrixStart = 0;        // 0 = not running
static bool keyOk[2], turned, spun, refSet;
static float refAngle;

bool checkActive() { return portal && checkPoll && millis() - checkPoll < 3000; }

int matrixStep() {
  if (!portal || !matrixStart) return -1;
  uint32_t t = millis() - matrixStart;
  if (t < 4 * STEP_MS) return t / STEP_MS;
  if (t < 4 * STEP_MS + PATTERN_MS) return 4;
  matrixStart = 0;
  return -1;
}

static void trackCheck() {
  if (!checkActive()) return;
  // a button only counts on its own, so a short between both pads does not pass
  for (int i = 0; i < 2; i++)
    if (Touch::isHeld(i) && !Touch::isHeld(1 - i)) keyOk[i ^ settings.swapKeys] = true;   // index = key as it acts
  if (!Imu::ok()) return;
  if (fabsf(Imu::spin()) > 0.5f) spun = true;
  float len = hypotf(Imu::gx(), Imu::gy());
  if (len < 0.6f || len > 1.3f) return;       // lying flat or shaken: no usable angle
  float ang = atan2f(Imu::gx(), Imu::gy());
  if (!refSet) { refAngle = ang; refSet = true; }
  if (fabsf(remainderf(ang - refAngle, 2 * PI)) > 1.05f) turned = true;   // 60°
}

static const char CHECK_PAGE[] PROGMEM = R"html(<style>.c{border-left:8px solid #a33;background:#221d17;border-radius:6px;padding:10px 12px;margin:14px 0}
.c.ok{border-color:#3a4}.c b{float:right}.c p{margin:6px 0}</style>
<p id=all class='m e'>Noch nicht alles geprüft</p>
<div class=c id=imu><b></b>Sensor<p>Aufrecht halten und wie ein Lenkrad eine Vierteldrehung drehen.</p><p><small id=imuv></small></p></div>
<div class=c id=k0><b></b>Taste A<p>Einzeln kurz antippen.</p><p><small id=kv0></small></p></div>
<div class=c id=k1><b></b>Taste B<p>Einzeln kurz antippen.</p><p><small id=kv1></small></p></div>
<div class=c id=mx><b></b>Matrix<p>Zeigt je 2 s ganz Rot, Grün, Blau, Weiß. Danach 10 s die Ecken: oben links rot, oben rechts grün,
unten links blau, unten rechts weiß, gelb die Panelgrenze.</p><p><small id=mxv></small></p>
<button onclick=run()>Matrix starten</button><button class=s onclick=mark(1)>Alles richtig</button><button class=s onclick=mark(0)>Fehler gesehen</button></div>
<p><a href=/check>Neu beginnen</a> · <a href=/service>Zurück zum Service</a></p>
<script>
var g=function(i){return document.getElementById(i)},ok={},steps=['Rot','Grün','Blau','Weiß','Testbild'];
function set(i,v,t){ok[i]=v;g(i).className='c'+(v?' ok':'');g(i).firstChild.textContent=t||(v?'OK':'offen');
var a=ok.imu&&ok.k0&&ok.k1&&ok.mx;g('all').className='m'+(a?'':' e');g('all').textContent=a?'Alles in Ordnung':'Noch nicht alles geprüft'}
function mark(v){set('mx',!!v,v?'OK':'Fehler')}
function run(){mark0();fetch('/matrix',{method:'POST'})}
function mark0(){set('mx',false)}
function poll(){fetch('/check.json').then(function(r){if(!r.ok)throw 0;return r.json()}).then(function(d){
set('imu',d.ok,d.imu?'':'kein Sensor');
g('imuv').textContent=d.imu?'Lage x '+d.g[0].toFixed(2)+', y '+d.g[1].toFixed(2)+', z '+d.g[2].toFixed(2)+' g · Drehung '+d.spin+' °/s · Lage '+(d.turned?'✓':'–')+' · Gyro '+(d.spun?'✓':'–'):'nicht gefunden';
d.keys.forEach(function(k,i){set('k'+i,k.ok);g('kv'+i).textContent='Wert '+k.v+', Grundwert '+k.b+(k.held?' · gedrückt':'')});
g('mxv').textContent=d.step<0?'':'läuft: '+steps[d.step];
setTimeout(poll,300)}).catch(function(){g('all').className='m e';g('all').textContent='Keine Verbindung oder abgemeldet';setTimeout(poll,1500)})}
mark0();poll();
</script>)html";

static void setupCheck() {
  server.on("/check", HTTP_GET, [] {
    if (!loggedIn()) { sendService("Bitte zuerst die PIN eingeben.", false); return; }
    portalStart = millis();
    keyOk[0] = keyOk[1] = turned = spun = refSet = false;
    matrixStart = 0;
    checkPoll = millis() | 1;
    server.send(200, "text/html", serviceHead() + FPSTR(CHECK_PAGE));
  });
  server.on("/check.json", HTTP_GET, [] {
    if (!loggedIn()) { server.send(403, "text/plain", ""); return; }
    checkPoll = millis() | 1;
    char b[320];
    int n = snprintf(b, sizeof(b), "{\"imu\":%d,\"ok\":%s,\"turned\":%d,\"spun\":%d,\"g\":[%.2f,%.2f,%.2f],\"spin\":%d,\"step\":%d,\"keys\":[",
                     Imu::ok(), turned && spun ? "true" : "false", turned, spun, Imu::gx(), Imu::gy(), Imu::gz(),
                     (int)(Imu::spin() * RAD_TO_DEG), matrixStep());
    for (int i = 0; i < 2; i++) {
      int pad = i ^ settings.swapKeys;   // key i as it acts -> touch pad
      n += snprintf(b + n, sizeof(b) - n, "%s{\"v\":%u,\"b\":%u,\"held\":%d,\"ok\":%s}", i ? "," : "", Touch::value(pad),
                    Touch::baseline(pad), Touch::isHeld(pad), keyOk[i] ? "true" : "false");
    }
    snprintf(b + n, sizeof(b) - n, "]}");
    server.send(200, "application/json", b);
  });
  server.on("/matrix", HTTP_POST, [] {
    if (!loggedIn()) { server.send(403, "text/plain", ""); return; }
    portalStart = millis();
    matrixStart = millis() | 1;
    server.send(204, "text/plain", "");
  });
}

static void calibrate(const char *(*fn)(), const char *done) {
  if (!loggedIn()) { sendService("Bitte zuerst die PIN eingeben.", false); return; }
  portalStart = millis();              // keep the portal open while someone works on it
  const char *err = fn();
  sendService(err ? err : done, !err);
}

static void setupService() {
  static const char *headers[] = {"Cookie"};
  server.collectHeaders(headers, 1);
  server.on("/service", HTTP_GET, [] { sendService(""); });
  server.on("/login", HTTP_POST, [] {
#ifdef SERVICE_PIN_HASH
    if (pinFails >= PIN_TRIES) {
      if (millis() - pinLockMs < PIN_LOCK) { sendService("Zu viele Fehlversuche. Bitte 1 Minute warten.", false); return; }
      pinFails = 0;
    }
    if (!pinOk(server.arg("pin"))) {
      if (++pinFails >= PIN_TRIES) pinLockMs = millis();
      sendService("Falsche PIN.", false);
      return;
    }
    pinFails = 0;
    session = String(esp_random(), HEX) + String(esp_random(), HEX);
    portalStart = millis();
    server.sendHeader("Set-Cookie", "sid=" + session + "; HttpOnly; SameSite=Strict; Path=/");
    server.sendHeader("Location", "/service");
    server.send(303, "text/plain", "");
#else
    sendService("In dieser Firmware ist keine Service-PIN hinterlegt.", false);
#endif
  });
  server.on("/settings", HTTP_POST, saveSettings);
  server.on("/factory", HTTP_POST, factoryReset);
  setupCheck();
  server.on("/cal1", HTTP_POST, [] { calibrate(Imu::calibrateUpright, "Aufrechte Lage gemessen. Jetzt auf das Gesicht legen."); });
  server.on("/cal2", HTTP_POST, [] {
    calibrate(Imu::calibrateFaceDown, "Gespeichert. Sanduhr aufrichten und drehen: Der grüne Pfeil muss immer nach oben zeigen.");
  });
  server.on("/cal0", HTTP_POST, [] {
    calibrate([]() -> const char * { Imu::resetMount(); return nullptr; }, "Standard-Einbaulage wiederhergestellt.");
  });
}

static String page() {
  String h = F("<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
               "<title>Sanduhr einrichten</title><style>body{font-family:system-ui,sans-serif;max-width:420px;margin:24px auto;padding:0 16px;"
               "background:#14110d;color:#eee}input,select,button{width:100%;font-size:17px;padding:10px;margin:6px 0 14px;box-sizing:border-box;"
               "border-radius:6px;border:1px solid #555;background:#221d17;color:#eee}button{background:#f0a63a;color:#000;border:0;font-weight:600}"
               "small{color:#aaa}</style><h2>Sanduhr einrichten</h2>"
               "<p>Hier kommt die Sanduhr ins Heimnetz. Das braucht sie nur für Updates, die nachts automatisch kommen.</p>"
               "<form method=post action=/save><label>WLAN</label><select name=s>");
  h += options.isEmpty() ? String(F("<option value=''>Suche läuft - Seite gleich neu laden</option>")) : options;
  h += F("</select><label>oder Name von Hand <small>(versteckte Netze)</small></label><input name=m autocomplete=off>"
         "<label>Passwort</label><input name=p type=password><label>Update-Kanal</label><select name=c>");
  h += String("<option value=stabil") + (settings.channel == "stabil" ? " selected" : "") + ">stabil</option>";
  h += String("<option value=test") + (settings.channel == "test" ? " selected" : "") + ">test (Prototyp)</option>";
  h += F("</select><button>Speichern und neu starten</button></form><p><small>Version " FW_VERSION " · <a href=/service style='color:#aaa'>Service</a></small></p>");
  return h;
}

void startPortal() {
  if (portal) return;
  Serial.println("WLAN: Einrichtung gestartet");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(deviceName().c_str());
  startScan();
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, [] { server.send(200, "text/html", page()); });
  server.on("/save", HTTP_POST, [] {
    String s = server.arg("m");
    if (s.isEmpty()) s = server.arg("s");
    settings.ssid = s;
    settings.pass = server.arg("p");
    settings.channel = server.arg("c") == "test" ? "test" : "stabil";
    settings.save();
    server.send(200, "text/html", F("<meta charset=utf-8><body style='font-family:sans-serif;background:#14110d;color:#eee;padding:24px'>"
                                    "<h2>Gespeichert</h2><p>Die Sanduhr startet neu und verbindet sich mit dem WLAN.</p>"));
    delay(1500);
    ESP.restart();
  });
  setupService();
  // Handys prüfen auf Internet; jede fremde Adresse zur Einrichtungsseite umleiten
  server.onNotFound([] {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();
  portal = true;
  portalStart = millis();
}

void loop() {
  bool scanDone = pollScan();
  if (portal) {
    dns.processNextRequest();
    server.handleClient();
    trackCheck();
    if (millis() - portalStart > PORTAL_TIMEOUT) {
      Serial.println("WLAN: Einrichtung ohne Eingabe beendet");
      ESP.restart();
    }
    return;
  }
  // Ist das Netz überhaupt zu sehen? (für die Gesundheitsprüfung nach Updates)
  if (configured() && !connected() && !scanning && millis() - lastScan > 60000) startScan();
  if (scanDone && configured() && !connected()) WiFi.begin(settings.ssid.c_str(), settings.pass.c_str());

  // Knoten prüfen: 1 min nach dem Start, dann bei schwachem Pegel alle 10 min, sonst stündlich.
  // Nicht während eines Updates oder des Probelaufs (kurzer Verbindungsabbruch beim Wechsel).
  if (scanDone && roamScan) {
    roamScan = false;
    maybeRoam();
  }
  uint32_t every = !lastRoamCheck ? 60000UL : (WiFi.RSSI() < -70 ? 10 * 60000UL : 60 * 60000UL);
  bool busy = Updater::state() == Updater::CHECKING || Updater::state() == Updater::DOWNLOADING || Health::pending();
  if (connected() && !scanning && !busy && millis() - lastRoamCheck > every) {
    lastRoamCheck = millis();
    roamScan = true;
    startScan();
  }
}

bool connected() { return WiFi.status() == WL_CONNECTED; }

String status() {
  if (!configured()) return "nicht eingerichtet";
  if (!connected()) return "getrennt";
  int r = WiFi.RSSI();
  const char *q = r > -67 ? "gut" : r > -75 ? "mittel" : r > -85 ? "schwach" : "sehr schwach";
  return "verbunden, " + String(r) + " dBm (" + q + "), Kanal " + String(WiFi.channel()) + ", Knoten " + WiFi.BSSIDstr();
}
bool configured() { return settings.ssid.length() > 0; }
bool ssidVisible() { return seen; }
bool portalActive() { return portal; }
bool serviceActive() { return portal && session.length(); }
bool timeValid() { return time(nullptr) > 1700000000; }

}  // namespace Net
