#include "web_config.h"
#include "config.h"
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

namespace {
Preferences prefs;
WebServer server(80);
AtsConfig* activeCfg = nullptr;

const char kHtmlPage[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="fr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ATS-50 Mini — Config Open705</title>
<style>
  body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:20px}
  .card{max-width:420px;margin:auto;background:#1e1e1e;padding:20px;border-radius:10px}
  h2{margin-top:0;color:#4ade80}
  label{display:block;margin-top:12px;font-size:14px;color:#ccc}
  input{width:100%;padding:8px;margin-top:4px;border-radius:6px;border:1px solid #444;background:#2a2a2a;color:#fff;box-sizing:border-box}
  button{margin-top:18px;width:100%;padding:10px;border:none;border-radius:6px;background:#22c55e;color:#000;font-weight:700;cursor:pointer}
</style>
</head>
<body>
<div class="card">
  <h2>ATS-50 Mini &rarr; Open705</h2>
  <form method="POST" action="/save">
    <label>SSID WiFi (Box ou IC-705 AP)</label>
    <div style="display:flex;gap:6px">
      <input id="ssidInput" name="ssid" value="%SSID%" required>
      <button type="button" onclick="scanWifi()" style="width:auto;margin-top:4px;padding:8px 12px;background:#3b82f6;color:#fff">Scanner</button>
    </div>
    <select id="wifiList" style="display:none;width:100%;margin-top:6px;padding:8px;border-radius:6px;background:#2a2a2a;color:#fff;border:1px solid #444" onchange="document.getElementById('ssidInput').value=this.value"></select>
    <label>Mot de passe WiFi (copier-coller autorisé)</label>
    <input name="pass" type="text" autocomplete="off" value="%PASS%">
    <label>Adresse IP de l'IC-705 (Open705)</label>
    <input name="ip" value="%IP%" required>
    <label>Port TCI WebSocket</label>
    <input name="port" type="number" value="%PORT%" required>
    <button type="submit">Enregistrer et redémarrer</button>
  </form>
</div>
<script>
async function scanWifi(){
  const sel=document.getElementById('wifiList');
  sel.style.display='block';
  sel.innerHTML='<option>Recherche en cours...</option>';
  try{
    const r=await fetch('/scan');
    const list=await r.json();
    sel.innerHTML='<option value="">-- Choisir un réseau --</option>';
    list.forEach(w=>{const o=document.createElement('option');o.value=w.ssid;o.textContent=w.ssid+' ('+w.rssi+' dBm)';sel.appendChild(o);});
  }catch(e){sel.innerHTML='<option>Erreur scan</option>';}
}
</script>
</body>
</html>
)HTML";

void handleRoot() {
    String html = FPSTR(kHtmlPage);
    html.replace("%SSID%", activeCfg->wifiSsid);
    html.replace("%PASS%", activeCfg->wifiPass);
    html.replace("%IP%", activeCfg->open705Ip);
    html.replace("%PORT%", String(activeCfg->tciPort));
    server.send(200, "text/html", html);
}

void handleSave() {
    if (server.hasArg("ssid")) activeCfg->wifiSsid = server.arg("ssid");
    if (server.hasArg("pass")) activeCfg->wifiPass = server.arg("pass");
    if (server.hasArg("ip"))   activeCfg->open705Ip = server.arg("ip");
    if (server.hasArg("port")) activeCfg->tciPort = server.arg("port").toInt();
    saveAtsConfig(*activeCfg);
    server.send(200, "text/html", "<h3>Configuration enregistrée. Redémarrage...</h3>");
    delay(800);
    ESP.restart();
}
} // namespace

void loadAtsConfig(AtsConfig& cfg) {
    prefs.begin("ats705", true);
    cfg.wifiSsid  = prefs.getString("ssid", WIFI_SSID);
    cfg.wifiPass  = prefs.getString("pass", WIFI_PASS);
    cfg.open705Ip = prefs.getString("ip", IC705_IP);
    cfg.tciPort   = prefs.getUShort("port", 40001);
    prefs.end();
}

void saveAtsConfig(const AtsConfig& cfg) {
    prefs.begin("ats705", false);
    prefs.putString("ssid", cfg.wifiSsid);
    prefs.putString("pass", cfg.wifiPass);
    prefs.putString("ip", cfg.open705Ip);
    prefs.putUShort("port", cfg.tciPort);
    prefs.end();
}

void handleScan() {
    int n = WiFi.scanNetworks();
    String json = "[";
    for (int i = 0; i < n; ++i) {
        if (i > 0) json += ",";
        json += "{\"ssid\":\"" + WiFi.SSID(i) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
    }
    json += "]";
    WiFi.scanDelete();
    server.send(200, "application/json", json);
}

void startConfigPortal(AtsConfig& cfg) {
    activeCfg = &cfg;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("ATS50-MINI-CONFIG");
    server.on("/", HTTP_GET, handleRoot);
    server.on("/scan", HTTP_GET, handleScan);
    server.on("/save", HTTP_POST, handleSave);
    server.begin();
    Serial.printf("Portail config: http://%s/\n", WiFi.softAPIP().toString().c_str());
}

void handleConfigPortal() {
    server.handleClient();
}
