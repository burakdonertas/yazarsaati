#include "web_portal.h"
#include "config_store.h"
#include "hardware_bsp.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include <time.h>

WebPortal g_portal;

static WebServer s_server(80);
static DNSServer s_dns;
static const char *AP_SSID = "YazarSaati-Kurulum";

// Compact, tactile book-paper styled Turkish web UI stored in Flash (PROGMEM)
static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="tr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Yazar Saati</title>
<style>
  :root{--bg:#F5F0E6;--card:#FBF8F2;--ink:#231F1B;--muted:#756C61;--line:#DDD4C6;--acc:#7D1E1E;}
  *{box-sizing:border-box}
  body{margin:0;padding:16px;background:var(--bg);color:var(--ink);font-family:Georgia,"Times New Roman",serif;line-height:1.5}
  .wrap{max-width:560px;margin:0 auto}
  header{display:flex;justify-content:space-between;align-items:baseline;border-bottom:1px solid var(--line);padding-bottom:8px;margin-bottom:16px}
  h1{margin:0;font-size:1.35rem;font-weight:600;letter-spacing:.3px}
  .badge{font-family:system-ui,sans-serif;font-size:.78rem;color:var(--muted)}
  .card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px;margin-bottom:14px}
  .card h2{margin:0 0 10px;font-size:.92rem;font-family:system-ui,sans-serif;text-transform:uppercase;letter-spacing:.8px;color:var(--muted)}
  .quote{font-size:1.15rem;margin:6px 0 12px}
  .quote strong{color:var(--acc);font-weight:700}
  .meta{font-size:.9rem;color:var(--muted);font-style:italic}
  .row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin:8px 0}
  input,select,textarea{font-family:system-ui,sans-serif;font-size:.92rem;padding:8px 10px;border:1px solid var(--line);border-radius:7px;background:#fff;color:var(--ink)}
  input[type="text"],input[type="password"],textarea,select{width:100%}
  textarea{min-height:70px;resize:vertical}
  button{font-family:system-ui,sans-serif;font-size:.86rem;padding:8px 12px;border:1px solid var(--line);border-radius:7px;background:#EAE2D3;color:var(--ink);cursor:pointer}
  button.primary{background:var(--ink);color:#fff;border-color:var(--ink)}
  button:active{transform:scale(.98)}
  label{font-family:system-ui,sans-serif;font-size:.84rem;color:var(--muted);display:block;margin-top:6px}
  .grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
  .msg{font-family:system-ui,sans-serif;font-size:.84rem;color:var(--acc);min-height:1.2em;margin-top:6px}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <h1>Yazar Saati</h1>
    <span class="badge" id="stats">Yükleniyor...</span>
  </header>

  <section class="card">
    <h2>Şu An Ekranda (<span id="curTime">--:--</span>)</h2>
    <div class="quote" id="qText">...</div>
    <div class="meta" id="qMeta"></div>
    <div class="row" style="margin-top:12px">
      <input type="time" id="pickTime" value="21:45">
      <button class="primary" onclick="previewPick()">Ekranda Göster</button>
      <button onclick="previewCmd('random')">Rastgele</button>
      <button onclick="previewCmd('live')">Canlı Saate Dön</button>
    </div>
  </section>

  <section class="card">
    <h2>Görünüm ve Saat Ayarları</h2>
    <div class="grid2">
      <div>
        <label>Tema</label>
        <select id="cfgTheme">
          <option value="0">Kâğıt (E-Ink)</option>
          <option value="1">Sepya</option>
          <option value="2">Gece</option>
        </select>
      </div>
      <div>
        <label>Ekran Yönü</label>
        <select id="cfgRot">
          <option value="4">Otomatik (IMU Sensör)</option>
          <option value="0">Dikey (0°)</option>
          <option value="1">Yatay (90°)</option>
          <option value="2">Dikey Ters (180°)</option>
          <option value="3">Yatay Ters (270°)</option>
        </select>
      </div>
    </div>
    <label>Parlaklık: <span id="bVal">80%</span></label>
    <input type="range" id="cfgBright" min="10" max="100" value="80" style="width:100%" oninput="document.getElementById('bVal').textContent=this.value+'%'">
    <div class="row">
      <label style="display:flex;align-items:center;gap:6px;margin:0"><input type="checkbox" id="cfgDemo"> Demo Modu (dokununca değiştir)</label>
      <label style="display:flex;align-items:center;gap:6px;margin:0"><input type="checkbox" id="cfgDigital"> Dijital saat</label>
      <label style="display:flex;align-items:center;gap:6px;margin:0"><input type="checkbox" id="cfgNight"> Otomatik gece modu (23-07)</label>
    </div>
    <div class="row">
      <button class="primary" onclick="saveCfg()">Ayarları Kaydet</button>
      <button onclick="syncBrowserTime()">Cihaz Saatini Tarayıcıdan Eşitle</button>
    </div>
    <div class="msg" id="cfgMsg"></div>
  </section>

  <section class="card">
    <h2>Kendi Kitap Alıntını Ekle</h2>
    <div class="grid2">
      <div><label>Dakika (SS:DD)</label><input type="time" id="addTime" value="22:15"></div>
      <div><label>Vurgulanacak Saat İfadesi</label><input type="text" id="addPhrase" placeholder="örn: onu çeyrek geçiyordu"></div>
    </div>
    <label>Alıntı Metni (saat ifadesi içinde geçmeli)</label>
    <textarea id="addFull" placeholder="Saat onu çeyrek geçiyordu ve sokakta yalnızca rüzgârın sesi vardı."></textarea>
    <div class="grid2">
      <div><label>Kitap Adı</label><input type="text" id="addBook" placeholder="Saatleri Ayarlama Enstitüsü"></div>
      <div><label>Yazar</label><input type="text" id="addAuthor" placeholder="Ahmet Hamdi Tanpınar"></div>
    </div>
    <div class="row"><button class="primary" onclick="addQuote()">Alıntıyı Kaydet ve Göster</button></div>
    <div class="msg" id="addMsg"></div>
  </section>

  <section class="card">
    <h2>Wi-Fi Bağlantısı</h2>
    <div class="row"><button onclick="scanWifi()">Ağları Tara</button><select id="wifiList" style="flex:1" onchange="if(this.value)document.getElementById('wifiSsid').value=this.value"><option value="">-- Ağ seçin veya aşağıya yazın --</option></select></div>
    <label>Wi-Fi Adı (SSID)</label>
    <input type="text" id="wifiSsid" placeholder="Ev Wi-Fi Adı">
    <label>Wi-Fi Şifresi</label>
    <input type="password" id="wifiPass" placeholder="Şifre">
    <div class="row"><button class="primary" onclick="saveWifi()">Wi-Fi Kaydet ve Bağlan</button></div>
    <div class="msg" id="wifiMsg"></div>
  </section>
</div>
<script>
const $ = id => document.getElementById(id);
function esc(s){return (s||'').replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));}

async function loadState(){
  try{
    const r = await fetch('/api/state'); const d = await r.json();
    $('curTime').textContent = d.hhmm + (d.preview ? ' • Önizleme' : '');
    $('qText').innerHTML = esc(d.before) + '<strong>' + esc(d.timePhrase) + '</strong>' + esc(d.after);
    $('qMeta').textContent = '— ' + d.title + ', ' + d.author;
    $('stats').textContent = d.coveredMins + '/1440 dk • ' + (d.totalQuotes + d.customQuotes) + ' alıntı';
    $('cfgTheme').value = d.theme;
    $('cfgRot').value = d.rotationMode;
    $('cfgBright').value = d.brightness; $('bVal').textContent = d.brightness + '%';
    $('cfgDemo').checked = d.demoMode;
    $('cfgDigital').checked = d.showDigitalClock;
    $('cfgNight').checked = d.autoNight;
    if(d.wifiSsid && !$('wifiSsid').value) $('wifiSsid').value = d.wifiSsid;
  }catch(e){}
}

async function previewPick(){
  const v = $('pickTime').value; if(!v) return;
  await fetch('/api/preview',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({hhmm:v})});
  loadState();
}
async function previewCmd(mode){
  await fetch('/api/preview',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({mode})});
  loadState();
}
async function saveCfg(){
  const body = {
    theme:+$('cfgTheme').value, rotationMode:+$('cfgRot').value,
    brightness:+$('cfgBright').value, demoMode:$('cfgDemo').checked,
    showDigitalClock:$('cfgDigital').checked,
    autoNight:$('cfgNight').checked
  };
  await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  $('cfgMsg').textContent = 'Kaydedildi.';
  setTimeout(()=>$('cfgMsg').textContent='', 2500);
}
async function syncBrowserTime(){
  const now = new Date();
  await fetch('/api/time',{method:'POST',headers:{'Content-Type':'application/json'},
    body:JSON.stringify({hour:now.getHours(),minute:now.getMinutes(),second:now.getSeconds()})});
  $('cfgMsg').textContent = 'Saat tarayıcıdan güncellendi: ' + now.toTimeString().slice(0,5);
  loadState();
}
async function addQuote(){
  const body = {
    hhmm:$('addTime').value, fullText:$('addFull').value,
    timePhrase:$('addPhrase').value, title:$('addBook').value, author:$('addAuthor').value
  };
  const r = await fetch('/api/quote',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  const d = await r.json();
  $('addMsg').textContent = d.ok ? 'Alıntı eklendi ve ekranda gösterildi!' : (d.error || 'Hata');
  if(d.ok){ $('addFull').value=''; $('addPhrase').value=''; loadState(); }
}
async function scanWifi(){
  $('wifiMsg').textContent = 'Ağlar taranıyor...';
  const r = await fetch('/api/scan'); const list = await r.json();
  const sel = $('wifiList'); sel.innerHTML = '<option value="">-- Ağ seçin --</option>';
  list.forEach(n=>{ const o=document.createElement('option'); o.value=n.ssid; o.textContent=n.ssid+' ('+n.rssi+' dBm)'; sel.appendChild(o); });
  $('wifiMsg').textContent = list.length + ' ağ bulundu.';
}
async function saveWifi(){
  const body = {ssid:$('wifiSsid').value.trim(), pass:$('wifiPass').value};
  if(!body.ssid){ $('wifiMsg').textContent='Wi-Fi adı boş olamaz.'; return; }
  await fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  $('wifiMsg').textContent = 'Kaydedildi! Cihaz bu ağa bağlanıyor...';
}
loadState();
setInterval(loadState, 15000);
</script>
</body>
</html>)HTML";

void WebPortal::begin(const PortalHooks &hooks) {
  _hooks = hooks;
  setupRoutes();

  if (g_cfg.wifiSsid.length() > 0) {
    reconnectWifi();
  } else {
    startApPortal();
  }
}

void WebPortal::configureNtp() {
  // POSIX TZ string for fixed offset: e.g. UTC+3 -> "TRT-3" (note POSIX sign is inverted!)
  int offsetMin = g_cfg.tzOffsetMin;
  int absMin = abs(offsetMin);
  int hrs = absMin / 60;
  int mins = absMin % 60;
  char tzBuf[24];
  snprintf(tzBuf, sizeof(tzBuf), "TRT%c%d:%02d", (offsetMin >= 0) ? '-' : '+', hrs, mins);
  configTzTime(tzBuf, "tr.pool.ntp.org", "pool.ntp.org", "time.google.com");
  Serial.printf("[Net] NTP configured (TZ=%s)\n", tzBuf);
}

void WebPortal::reconnectWifi() {
  _apMode = false;
  _ntpSynced = false;
  _mdnsStarted = false;
  s_dns.stop();

  WiFi.mode(WIFI_STA);
  WiFi.setHostname("yazarsaati");
  WiFi.begin(g_cfg.wifiSsid.c_str(), g_cfg.wifiPass.c_str());
  _connecting = true;
  _connectStartMs = millis();
  s_server.begin();
  Serial.printf("[Net] Connecting to Wi-Fi '%s'...\n", g_cfg.wifiSsid.c_str());
}

void WebPortal::startApPortal() {
  _connecting = false;
  _apMode = true;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);
  delay(100);
  IPAddress apIp = WiFi.softAPIP();
  s_dns.start(53, "*", apIp);
  s_server.begin();
  Serial.printf("[Net] Captive Portal AP started: SSID='%s' IP=%s\n",
                AP_SSID, apIp.toString().c_str());
}

void WebPortal::loop() {
  if (_apMode) {
    s_dns.processNextRequest();
  }
  s_server.handleClient();

  if (_connecting) {
    if (WiFi.status() == WL_CONNECTED) {
      _connecting = false;
      _apMode = false;
      Serial.printf("[Net] Wi-Fi connected! IP=%s\n", WiFi.localIP().toString().c_str());
      if (!_mdnsStarted && MDNS.begin("yazarsaati")) {
        MDNS.addService("http", "tcp", 80);
        _mdnsStarted = true;
        Serial.println("[Net] mDNS ready: http://yazarsaati.local");
      }
      configureNtp();
    } else if (millis() - _connectStartMs > 14000) {
      Serial.println("[Net] Wi-Fi connect timeout, starting AP portal fallback");
      startApPortal();
    }
  }

  // Track NTP sync state
  if (isWifiConnected() && !_ntpSynced && millis() - _lastNtpCheckMs > 1000) {
    _lastNtpCheckMs = millis();
    struct tm tmNow;
    if (getLocalTime(&tmNow, 10) && tmNow.tm_year >= (2024 - 1900)) {
      _ntpSynced = true;
      Serial.printf("[Net] NTP synced: %04d-%02d-%02d %02d:%02d:%02d\n",
                    tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday,
                    tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec);
    }
  }
}

bool WebPortal::isWifiConnected() const {
  return WiFi.status() == WL_CONNECTED;
}

String WebPortal::ipString() const {
  if (_apMode) return WiFi.softAPIP().toString();
  if (isWifiConnected()) return WiFi.localIP().toString();
  return "0.0.0.0";
}

// ---------------------------------------------------------------------------
// HTTP Route Setup & Handlers
// ---------------------------------------------------------------------------
void WebPortal::setupRoutes() {
  s_server.on("/", HTTP_GET, [this]() { handleRoot(); });
  s_server.on("/api/state", HTTP_GET, [this]() { handleGetState(); });
  s_server.on("/api/preview", HTTP_POST, [this]() { handlePostPreview(); });
  s_server.on("/api/config", HTTP_POST, [this]() { handlePostConfig(); });
  s_server.on("/api/quote", HTTP_POST, [this]() { handlePostQuote(); });
  s_server.on("/api/scan", HTTP_GET, [this]() { handleGetScan(); });
  s_server.on("/api/wifi", HTTP_POST, [this]() { handlePostWifi(); });
  s_server.on("/api/time", HTTP_POST, [this]() { handlePostTime(); });

  // Captive portal redirect for iOS/Android/macOS probes
  s_server.onNotFound([this]() {
    if (_apMode) {
      s_server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
      s_server.send(302, "text/plain", "");
    } else {
      handleRoot();
    }
  });
}

void WebPortal::handleRoot() {
  s_server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void WebPortal::handleGetState() {
  JsonDocument doc;
  const QuoteEntry &q = _hooks.getCurrentQuote();
  int curMin = _hooks.getCurrentMinute();
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", curMin / 60, curMin % 60);

  QuoteDbStats st = g_quoteDb.stats();
  doc["hhmm"]             = buf;
  doc["preview"]          = _hooks.isPreviewMode();
  doc["before"]           = q.before;
  doc["timePhrase"]       = q.timePhrase;
  doc["after"]            = q.after;
  doc["title"]            = q.title;
  doc["author"]           = q.author;
  doc["coveredMins"]      = st.coveredMins;
  doc["totalQuotes"]      = st.totalQuotes;
  doc["customQuotes"]     = st.customQuotes;
  doc["theme"]            = g_cfg.theme;
  doc["brightness"]       = g_cfg.brightness;
  doc["rotationMode"]     = g_cfg.rotationMode;
  doc["demoMode"]         = g_cfg.demoMode;
  doc["showDigitalClock"] = g_cfg.showDigitalClock;
  doc["autoNight"]        = g_cfg.autoNight;
  doc["wifiSsid"]         = g_cfg.wifiSsid;
  doc["wifiConnected"]    = isWifiConnected();
  doc["apMode"]           = _apMode;
  doc["ntpSynced"]        = _ntpSynced;

  String out;
  serializeJson(doc, out);
  s_server.send(200, "application/json; charset=utf-8", out);
}

void WebPortal::handlePostPreview() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    s_server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  String mode = doc["mode"] | "";
  if (mode == "live") {
    if (_hooks.onLiveMode) _hooks.onLiveMode();
  } else if (mode == "random") {
    if (_hooks.onPreviewRandom) _hooks.onPreviewRandom();
  } else {
    String hhmm = doc["hhmm"] | "";
    if (hhmm.length() >= 5 && hhmm.charAt(2) == ':') {
      int h = hhmm.substring(0, 2).toInt();
      int m = hhmm.substring(3, 5).toInt();
      if (h >= 0 && h < 24 && m >= 0 && m < 60 && _hooks.onPreviewMinute) {
        _hooks.onPreviewMinute(h * 60 + m);
      }
    }
  }
  s_server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handlePostConfig() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    s_server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  if (doc["theme"].is<int>())            g_cfg.theme = constrain(doc["theme"].as<int>(), 0, 2);
  if (doc["brightness"].is<int>())       g_cfg.brightness = constrain(doc["brightness"].as<int>(), 10, 100);
  if (doc["rotationMode"].is<int>())     g_cfg.rotationMode = constrain(doc["rotationMode"].as<int>(), 0, 4);
  if (doc["demoMode"].is<bool>())        g_cfg.demoMode = doc["demoMode"].as<bool>();
  if (doc["showDigitalClock"].is<bool>())g_cfg.showDigitalClock = doc["showDigitalClock"].as<bool>();
  if (doc["autoNight"].is<bool>())       g_cfg.autoNight = doc["autoNight"].as<bool>();

  g_configStore.save(g_cfg);
  if (_hooks.onConfigUpdated) _hooks.onConfigUpdated();
  s_server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handlePostQuote() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    s_server.send(400, "application/json", "{\"ok\":false,\"error\":\"Geçersiz JSON\"}");
    return;
  }
  String hhmm       = doc["hhmm"] | "";
  String fullText   = doc["fullText"] | "";
  String timePhrase = doc["timePhrase"] | "";
  String title      = doc["title"] | "Kişisel Kitaplık";
  String author     = doc["author"] | "Anonim";

  hhmm.trim(); fullText.trim(); timePhrase.trim(); title.trim(); author.trim();
  if (hhmm.length() != 5 || hhmm.charAt(2) != ':' || fullText.length() < 8 || timePhrase.length() == 0) {
    s_server.send(400, "application/json", "{\"ok\":false,\"error\":\"Saat, metin ve saat ifadesi gerekli.\"}");
    return;
  }

  int pos = fullText.indexOf(timePhrase);
  if (pos < 0) {
    s_server.send(400, "application/json", "{\"ok\":false,\"error\":\"Saat ifadesi alıntı metninin içinde birebir geçmeli.\"}");
    return;
  }

  String before = fullText.substring(0, pos);
  String after  = fullText.substring(pos + timePhrase.length());

  if (!g_quoteDb.addCustomQuote(hhmm, before, timePhrase, after, title, author)) {
    s_server.send(500, "application/json", "{\"ok\":false,\"error\":\"Dosyaya yazılamadı.\"}");
    return;
  }

  int h = hhmm.substring(0, 2).toInt();
  int m = hhmm.substring(3, 5).toInt();
  if (_hooks.onPreviewMinute) _hooks.onPreviewMinute(h * 60 + m);
  s_server.send(200, "application/json", "{\"ok\":true}");
}

void WebPortal::handleGetScan() {
  int n = WiFi.scanNetworks(false, false);
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < n && i < 15; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
  String out;
  serializeJson(doc, out);
  s_server.send(200, "application/json; charset=utf-8", out);
}

void WebPortal::handlePostWifi() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    s_server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  String ssid = doc["ssid"] | "";
  String pass = doc["pass"] | "";
  ssid.trim();
  if (ssid.length() == 0) {
    s_server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  g_cfg.wifiSsid = ssid;
  g_cfg.wifiPass = pass;
  g_configStore.saveWifi(ssid, pass);
  s_server.send(200, "application/json", "{\"ok\":true}");
  delay(350);
  reconnectWifi();
}

void WebPortal::handlePostTime() {
  JsonDocument doc;
  if (deserializeJson(doc, s_server.arg("plain"))) {
    s_server.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  int h = constrain(doc["hour"] | 0, 0, 23);
  int m = constrain(doc["minute"] | 0, 0, 59);
  int s = constrain(doc["second"] | 0, 0, 59);
  if (_hooks.onManualTimeSet) _hooks.onManualTimeSet(h, m, s);
  s_server.send(200, "application/json", "{\"ok\":true}");
}
