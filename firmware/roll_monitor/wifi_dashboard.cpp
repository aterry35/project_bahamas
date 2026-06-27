#include "wifi_dashboard.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <string.h>

#include "configuration_manager.h"
#include "version.h"

namespace {

constexpr uint16_t kHttpPort = 80;
constexpr uint16_t kDnsPort = 53;
constexpr uint16_t kDefaultMqttPort = 1883;
constexpr uint32_t kWifiConnectTimeoutMs = 20000;
constexpr uint32_t kWifiRetryIntervalMs = 20000;
constexpr uint32_t kMqttFirstAttemptDelayMs = 15000;
constexpr uint32_t kMqttReconnectMs = 60000;
constexpr uint32_t kMqttLongBackoffMs = 180000;
constexpr uint32_t kMqttPublishMs = 1000;
constexpr uint32_t kOledLabelRefreshMs = 1000;
constexpr char kPrefsNamespace[] = "rollmon_net";

enum class NetState : uint8_t {
    kIdle,
    kProvisioning,
    kWifiConnecting,
    kOnline
};

struct net_config_t {
    bool valid;
    char wifi_ssid[33];
    char wifi_password[65];
    char mqtt_broker[65];
    uint16_t mqtt_port;
    char mqtt_user[33];
    char mqtt_password[33];
};

struct dashboard_snapshot_t {
    attitude_t att;
    period_t per;
    daily_summary_t daily;
    status_t status;
    bool sd_ok;
    uint32_t active_event_id;
    uint32_t updated_ms;
};

DNSServer s_dns;
WebServer s_server(kHttpPort);
WiFiClient s_wifi_client;
PubSubClient s_mqtt(s_wifi_client);
Preferences s_prefs;

dashboard_config_reader_t s_read_config = nullptr;
dashboard_config_writer_t s_write_config = nullptr;
net_config_t s_net = {};
dashboard_snapshot_t s_snap = {};
NetState s_state = NetState::kIdle;
String s_ap_ssid;
String s_client_id;
String s_mqtt_topic;
bool s_server_started = false;
bool s_ap_active = false;
uint32_t s_wifi_started_ms = 0;
uint32_t s_last_wifi_retry_ms = 0;
uint32_t s_last_mqtt_attempt_ms = 0;
uint32_t s_last_mqtt_publish_ms = 0;
uint32_t s_wifi_connected_ms = 0;
uint8_t s_mqtt_failures = 0;
uint32_t s_last_oled_label_ms = 0;
char s_oled_label[18] = "";
char s_json_payload[1024] = "";
char s_mqtt_payload[384] = "";

const char kDashboardPage[] PROGMEM = R"HTML(
<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Roll Monitor Dashboard</title>
<style>
:root{color-scheme:light;--bg:#eef3f8;--panel:#ffffff;--ink:#0f172a;--muted:#64748b;--line:#dbe4ee;--green:#0f7b45;--yellow:#b77905;--red:#b91c1c;--blue:#0f5f8f}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font-family:Arial,Helvetica,sans-serif}
header{background:#102235;color:white;padding:14px 18px;display:flex;gap:16px;align-items:center;justify-content:space-between;flex-wrap:wrap}
h1{font-size:20px;margin:0}.sub{color:#b9c6d6;font-size:13px;margin-top:3px}.nav a{color:white;text-decoration:none;background:#29445f;padding:8px 12px;border-radius:6px}
main{max-width:1180px;margin:0 auto;padding:16px}.grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px}.panel{background:var(--panel);border:1px solid var(--line);border-radius:8px;padding:14px}
.metric .label{font-size:12px;color:var(--muted);text-transform:uppercase;letter-spacing:.04em}.metric .value{font-size:36px;font-weight:700;line-height:1.1;margin-top:6px}.metric .unit{font-size:15px;color:var(--muted)}
.status{font-weight:700}.NORMAL{color:var(--green)}.WARNING{color:var(--yellow)}.DANGER,.SENSOR_ERR{color:var(--red)}
.wide{grid-column:span 2}.full{grid-column:1/-1}.row{display:flex;justify-content:space-between;gap:10px;border-bottom:1px solid var(--line);padding:7px 0}.row:last-child{border-bottom:none}.muted{color:var(--muted)}
canvas{width:100%;height:280px;border:1px solid var(--line);border-radius:8px;background:#f8fbfe}.small{font-size:13px;color:var(--muted)}
@media(max-width:820px){.grid{grid-template-columns:repeat(2,minmax(0,1fr))}.wide{grid-column:1/-1}}@media(max-width:520px){.grid{grid-template-columns:1fr}.metric .value{font-size:32px}}
</style></head><body>
<header><div><h1>Shipboard Roll/Pitch Monitor POC</h1><div class="sub">Passive measure/display/log/report demo only. No ship-control output.</div></div><div class="nav"><a href="/config">Configuration</a></div></header>
<main>
<section class="grid">
<div class="panel metric"><div class="label">Heel / Roll</div><div class="value" id="roll">--</div><div class="unit">degrees, + starboard</div></div>
<div class="panel metric"><div class="label">Trim / Pitch</div><div class="value" id="pitch">--</div><div class="unit">degrees, + bow up</div></div>
<div class="panel metric"><div class="label">Roll Period</div><div class="value" id="rollPeriod">--</div><div class="unit">seconds</div></div>
<div class="panel metric"><div class="label">Pitch Period</div><div class="value" id="pitchPeriod">--</div><div class="unit">seconds</div></div>
<div class="panel wide"><h3>Roll vs Pitch COG Trail</h3><canvas id="cog" width="560" height="280"></canvas><p class="small">X-axis = roll, Y-axis = pitch. This is a proxy tilt-vector visualization, not true vessel COG.</p></div>
<div class="panel wide"><h3>Trend</h3><canvas id="trend" width="560" height="280"></canvas><p class="small">Blue = roll, grey = pitch. Use the SD card CSVs for final plotting/export.</p></div>
<div class="panel"><h3>Status</h3><div class="row"><span>Alarm</span><span class="status" id="status">--</span></div><div class="row"><span>Active event</span><span id="event">--</span></div><div class="row"><span>SD</span><span id="sd">--</span></div><div class="row"><span>Wi-Fi</span><span id="wifi">--</span></div><div class="row"><span>MQTT</span><span id="mqtt">--</span></div></div>
<div class="panel"><h3>Daily Summary</h3><div class="row"><span>Max roll</span><span id="maxRoll">--</span></div><div class="row"><span>Max pitch</span><span id="maxPitch">--</span></div><div class="row"><span>Warnings</span><span id="warns">--</span></div><div class="row"><span>Dangers</span><span id="dangers">--</span></div><div class="row"><span>Runtime</span><span id="runtime">--</span></div></div>
<div class="panel wide"><h3>Thresholds</h3><div class="row"><span>Roll warning / danger</span><span id="rollThr">--</span></div><div class="row"><span>Pitch warning / danger</span><span id="pitchThr">--</span></div><div class="row"><span>Log rate</span><span id="logRate">--</span></div><div class="row"><span>MQTT topic</span><span id="topic">--</span></div></div>
</section></main>
<script>
const trail=[],trend=[];const maxTrail=160,maxTrend=220;
function f(v,d=1){return Number.isFinite(v)?v.toFixed(d):'--'}
function set(id,v){document.getElementById(id).textContent=v}
function drawCog(){const c=document.getElementById('cog'),x=c.getContext('2d'),w=c.width,h=c.height;x.clearRect(0,0,w,h);x.strokeStyle='#d8e2ee';x.lineWidth=1;for(let d=-30;d<=30;d+=10){let px=w/2+d*(w/70),py=h/2-d*(h/50);x.beginPath();x.moveTo(px,0);x.lineTo(px,h);x.stroke();x.beginPath();x.moveTo(0,py);x.lineTo(w,py);x.stroke()}x.strokeStyle='#0f172a';x.beginPath();x.moveTo(w/2,0);x.lineTo(w/2,h);x.moveTo(0,h/2);x.lineTo(w,h/2);x.stroke();if(trail.length>1){x.strokeStyle='#0f5f8f';x.lineWidth=2;x.beginPath();trail.forEach((p,i)=>{let px=w/2+p.r*(w/70),py=h/2-p.p*(h/50);if(i===0)x.moveTo(px,py);else x.lineTo(px,py)});x.stroke()}if(trail.length){let p=trail[trail.length-1],px=w/2+p.r*(w/70),py=h/2-p.p*(h/50);x.fillStyle='#b91c1c';x.beginPath();x.arc(px,py,5,0,Math.PI*2);x.fill()}x.fillStyle='#64748b';x.font='12px Arial';x.fillText('ROLL -30..+30 deg',8,h-8);x.save();x.translate(12,14);x.rotate(-Math.PI/2);x.fillText('PITCH',0,0);x.restore()}
function drawTrend(){const c=document.getElementById('trend'),x=c.getContext('2d'),w=c.width,h=c.height;x.clearRect(0,0,w,h);x.strokeStyle='#d8e2ee';x.lineWidth=1;for(let y=0;y<=h;y+=h/4){x.beginPath();x.moveTo(0,y);x.lineTo(w,y);x.stroke()}function line(key,col){if(trend.length<2)return;x.strokeStyle=col;x.lineWidth=2;x.beginPath();trend.forEach((p,i)=>{let px=i*(w/(maxTrend-1)),py=h/2-p[key]*(h/70);if(i===0)x.moveTo(px,py);else x.lineTo(px,py)});x.stroke()}line('r','#0f5f8f');line('p','#64748b');x.fillStyle='#64748b';x.font='12px Arial';x.fillText('roll',8,16);x.fillText('pitch',44,16)}
async function refresh(){try{const r=await fetch('/api/live',{cache:'no-store'});const s=await r.json();set('roll',f(s.roll_deg));set('pitch',f(s.pitch_deg));set('rollPeriod',s.roll_period_sec>0?f(s.roll_period_sec):'n/a');set('pitchPeriod',s.pitch_period_sec>0?f(s.pitch_period_sec):'n/a');let st=document.getElementById('status');st.textContent=s.status;st.className='status '+s.status;set('event',s.event_id||'none');set('sd',s.sd_ok?'OK':'ERR');set('wifi',s.wifi);set('mqtt',s.mqtt);set('maxRoll',f(s.max_roll_deg)+' deg');set('maxPitch',f(s.max_pitch_deg)+' deg');set('warns',s.warning_events);set('dangers',s.danger_events);set('runtime',s.runtime_min+' min');set('rollThr',`${f(s.roll_warn,0)} / ${f(s.roll_danger,0)} deg`);set('pitchThr',`${f(s.pitch_warn,0)} / ${f(s.pitch_danger,0)} deg`);set('logRate',s.log_rate_hz+' Hz');set('topic',s.mqtt_topic||'not configured');trail.push({r:s.roll_deg,p:s.pitch_deg});trend.push({r:s.roll_deg,p:s.pitch_deg});while(trail.length>maxTrail)trail.shift();while(trend.length>maxTrend)trend.shift();drawCog();drawTrend()}catch(e){set('wifi','dashboard offline')}}
refresh();setInterval(refresh,500);
</script></body></html>
)HTML";

const char kConfigPage[] PROGMEM = R"HTML(
<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Roll Monitor Configuration</title>
<style>
body{margin:0;background:#eef3f8;color:#0f172a;font-family:Arial,Helvetica,sans-serif}header{background:#102235;color:white;padding:14px 18px;display:flex;justify-content:space-between;align-items:center;gap:14px;flex-wrap:wrap}a{color:white;text-decoration:none;background:#29445f;padding:8px 12px;border-radius:6px}
main{max-width:900px;margin:0 auto;padding:16px}.card{background:white;border:1px solid #dbe4ee;border-radius:8px;padding:16px;margin-bottom:14px}h1{font-size:20px;margin:0}h2{font-size:18px;margin:0 0 12px}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}label{display:block;font-weight:700;font-size:13px;margin-bottom:5px}input,select,button{width:100%;border:1px solid #cbd5e1;border-radius:7px;padding:10px;font-size:15px}button{background:#0f5f8f;color:white;border:none;font-weight:700;cursor:pointer}.secondary{background:#e2e8f0;color:#0f172a}.danger{background:#b91c1c}.hint,.msg{font-size:13px;color:#64748b}.msg{margin-top:10px}.row{display:flex;gap:10px}@media(max-width:640px){.grid{grid-template-columns:1fr}.row{flex-direction:column}}
</style></head><body>
<header><h1>Roll Monitor Configuration</h1><a href="/">Dashboard</a></header>
<main>
<div class="card"><h2>Network and MQTT</h2><form id="networkForm"><div class="grid">
<div><label>Nearby Wi-Fi Networks</label><select id="ssid" name="ssid"></select></div><div><label>Manual SSID</label><input name="manual_ssid" maxlength="32" placeholder="Hidden network or override"></div>
<div><label>Wi-Fi Password</label><input name="wifi_password" type="password" maxlength="64" placeholder="Leave blank to keep saved password"></div><div><label>MQTT Broker</label><input name="mqtt_broker" maxlength="64" placeholder="broker.local or 192.168.1.50"></div>
<div><label>MQTT Port</label><input name="mqtt_port" type="number" min="1" max="65535" value="1883"></div><div><label>MQTT Username</label><input name="mqtt_user" maxlength="32" placeholder="optional"></div>
<div><label>MQTT Password</label><input name="mqtt_password" type="password" maxlength="32" placeholder="Leave blank to keep saved password"></div><div><label>Current IP</label><input id="currentIp" disabled></div>
</div><p class="hint">The setup hotspot stays open while the device joins Wi-Fi. Close it after you can reach the dashboard on the station IP.</p><div class="row"><button type="button" class="secondary" onclick="scanWifi()">Scan Wi-Fi</button><button type="submit">Save Network/MQTT</button><button type="button" class="secondary" onclick="finishSetup()">Close Setup Hotspot</button></div><div class="msg" id="networkMsg"></div></form></div>
<div class="card"><h2>Instrument Settings</h2><form id="deviceForm"><div class="grid">
<div><label>Roll warning (deg)</label><input name="roll_warn" type="number" step="0.5"></div><div><label>Roll danger (deg)</label><input name="roll_danger" type="number" step="0.5"></div>
<div><label>Pitch warning (deg)</label><input name="pitch_warn" type="number" step="0.5"></div><div><label>Pitch danger (deg)</label><input name="pitch_danger" type="number" step="0.5"></div>
<div><label>OLED contrast</label><select name="contrast"><option value="40">Low</option><option value="128">Medium</option><option value="255">High</option></select></div><div><label>Buzzer</label><select name="buzzer_on"><option value="1">On</option><option value="0">Off</option></select></div>
<div><label>SD logging</label><select name="logging_on"><option value="1">On</option><option value="0">Off</option></select></div><div><label>Log rate</label><select name="log_rate_hz"><option value="1">1 Hz</option><option value="5">5 Hz</option><option value="10">10 Hz</option></select></div>
<div><label>Complementary filter alpha</label><input name="comp_alpha" type="number" min="0.8" max="0.995" step="0.001"></div>
</div><p class="hint">These are the same POC-level options exposed on the OLED settings menu.</p><button type="submit">Save Instrument Settings</button><div class="msg" id="deviceMsg"></div></form></div>
<div class="card"><h2>Factory Network Reset</h2><p class="hint">Clears only saved Wi-Fi/MQTT settings. It does not erase IMU calibration or instrument thresholds.</p><button class="danger" onclick="resetNetwork()">Clear Network/MQTT Settings</button><div class="msg" id="resetMsg"></div></div>
</main><script>
function formSet(f,n,v){const e=f.elements[n];if(e)e.value=v}
async function loadConfig(){const r=await fetch('/api/config',{cache:'no-store'});const c=await r.json();const d=document.getElementById('deviceForm');formSet(d,'roll_warn',c.roll_warn);formSet(d,'roll_danger',c.roll_danger);formSet(d,'pitch_warn',c.pitch_warn);formSet(d,'pitch_danger',c.pitch_danger);formSet(d,'contrast',c.contrast);formSet(d,'buzzer_on',c.buzzer_on?1:0);formSet(d,'logging_on',c.logging_on?1:0);formSet(d,'log_rate_hz',c.log_rate_hz);formSet(d,'comp_alpha',c.comp_alpha);const n=document.getElementById('networkForm');formSet(n,'mqtt_broker',c.mqtt_broker||'');formSet(n,'mqtt_port',c.mqtt_port||1883);formSet(n,'mqtt_user',c.mqtt_user||'');document.getElementById('currentIp').value=c.ip||'';const opt=document.createElement('option');opt.value=c.wifi_ssid||'';opt.textContent=c.wifi_ssid?`${c.wifi_ssid} (saved)`:'Scan or enter SSID';document.getElementById('ssid').appendChild(opt)}
async function scanWifi(){const s=document.getElementById('ssid'),m=document.getElementById('networkMsg');m.textContent='Scanning...';s.innerHTML='';try{const r=await fetch('/scan',{cache:'no-store'});const a=await r.json();if(!a.length){m.textContent='No networks found. Enter SSID manually.';return}a.forEach(n=>{const o=document.createElement('option');o.value=n.ssid;o.textContent=`${n.ssid} (${n.rssi} dBm${n.secured?', secured':', open'})`;s.appendChild(o)});m.textContent='Select a network or use manual SSID.'}catch(e){m.textContent='Scan failed.'}}
document.getElementById('deviceForm').addEventListener('submit',async e=>{e.preventDefault();const m=document.getElementById('deviceMsg');m.textContent='Saving...';const body=new URLSearchParams(new FormData(e.target));const r=await fetch('/api/config',{method:'POST',body});m.textContent=r.ok?'Saved. Settings apply immediately where safe.':'Save failed.'});
document.getElementById('networkForm').addEventListener('submit',async e=>{e.preventDefault();const m=document.getElementById('networkMsg');m.textContent='Saving and connecting...';const body=new URLSearchParams(new FormData(e.target));const r=await fetch('/api/network',{method:'POST',body});m.textContent=r.ok?'Saved. Watch the OLED header for the IP address.':'Save failed.'});
async function finishSetup(){const r=await fetch('/api/finish',{method:'POST'});document.getElementById('networkMsg').textContent=r.ok?'Setup hotspot close requested.':'Could not close hotspot yet.'}
async function resetNetwork(){const r=await fetch('/api/network/reset',{method:'POST'});document.getElementById('resetMsg').textContent=r.ok?'Network settings cleared. Setup hotspot is active.':'Reset failed.'}
loadConfig();
</script></body></html>
)HTML";

String chip_id_hex() {
    char buf[13];
    uint64_t mac = ESP.getEfuseMac();
    snprintf(buf, sizeof(buf), "%04X%08X",
             (uint16_t)(mac >> 32), (uint32_t)mac);
    return String(buf);
}

const char* status_name(status_t s) {
    switch (s) {
        case ST_WARNING: return "WARNING";
        case ST_DANGER: return "DANGER";
        case ST_SENSOR_ERR: return "SENSOR_ERR";
        default: return "NORMAL";
    }
}

String json_escape(const String& input) {
    String out;
    out.reserve(input.length() + 8);
    for (size_t i = 0; i < input.length(); ++i) {
        char c = input.charAt(i);
        switch (c) {
            case '"': out += F("\\\""); break;
            case '\\': out += F("\\\\"); break;
            case '\n': out += F("\\n"); break;
            case '\r': out += F("\\r"); break;
            case '\t': out += F("\\t"); break;
            default: out += c; break;
        }
    }
    return out;
}

void copy_string(char* dst, size_t dst_len, const String& src) {
    if (dst_len == 0) return;
    strncpy(dst, src.c_str(), dst_len - 1);
    dst[dst_len - 1] = '\0';
}

bool truthy_arg(const String& v) {
    return v == "1" || v == "on" || v == "true" || v == "yes";
}

bool load_net_config() {
    memset(&s_net, 0, sizeof(s_net));
    s_net.mqtt_port = kDefaultMqttPort;

    if (!s_prefs.begin(kPrefsNamespace, true)) {
        return false;
    }
    s_net.valid = s_prefs.getBool("valid", false);
    String ssid = s_prefs.getString("ssid", "");
    String pass = s_prefs.getString("pass", "");
    String broker = s_prefs.getString("broker", "");
    String user = s_prefs.getString("user", "");
    String mpass = s_prefs.getString("mpass", "");
    s_net.mqtt_port = s_prefs.getUShort("port", kDefaultMqttPort);
    s_prefs.end();

    copy_string(s_net.wifi_ssid, sizeof(s_net.wifi_ssid), ssid);
    copy_string(s_net.wifi_password, sizeof(s_net.wifi_password), pass);
    copy_string(s_net.mqtt_broker, sizeof(s_net.mqtt_broker), broker);
    copy_string(s_net.mqtt_user, sizeof(s_net.mqtt_user), user);
    copy_string(s_net.mqtt_password, sizeof(s_net.mqtt_password), mpass);
    s_net.valid = s_net.valid && s_net.wifi_ssid[0] != '\0';
    return s_net.valid;
}

bool save_net_config() {
    if (!s_prefs.begin(kPrefsNamespace, false)) {
        return false;
    }
    bool ok = true;
    ok &= s_prefs.putBool("valid", s_net.valid) > 0;
    ok &= s_prefs.putString("ssid", s_net.wifi_ssid) > 0;
    ok &= s_prefs.putString("pass", s_net.wifi_password) >= 0;
    ok &= s_prefs.putString("broker", s_net.mqtt_broker) >= 0;
    ok &= s_prefs.putUShort("port", s_net.mqtt_port) > 0;
    ok &= s_prefs.putString("user", s_net.mqtt_user) >= 0;
    ok &= s_prefs.putString("mpass", s_net.mqtt_password) >= 0;
    s_prefs.end();
    return ok;
}

bool clear_net_config() {
    memset(&s_net, 0, sizeof(s_net));
    s_net.mqtt_port = kDefaultMqttPort;
    if (!s_prefs.begin(kPrefsNamespace, false)) {
        return false;
    }
    bool ok = s_prefs.clear();
    s_prefs.end();
    return ok;
}

void update_oled_label() {
    uint32_t now = millis();
    if (now - s_last_oled_label_ms < kOledLabelRefreshMs) return;
    s_last_oled_label_ms = now;

    if (WiFi.status() == WL_CONNECTED) {
        snprintf(s_oled_label, sizeof(s_oled_label), "%s",
                 WiFi.localIP().toString().c_str());
    } else if (s_ap_active) {
        snprintf(s_oled_label, sizeof(s_oled_label), "AP %s",
                 WiFi.softAPIP().toString().c_str());
    } else {
        snprintf(s_oled_label, sizeof(s_oled_label), "WiFi --");
    }
}

void start_server_if_needed();

void start_ap(bool with_station) {
    WiFi.mode(with_station ? WIFI_AP_STA : WIFI_AP);
    IPAddress ap_ip(192, 168, 4, 1);
    WiFi.softAPConfig(ap_ip, ap_ip, IPAddress(255, 255, 255, 0));
    WiFi.softAP(s_ap_ssid.c_str());
    s_dns.setErrorReplyCode(DNSReplyCode::NoError);
    s_dns.start(kDnsPort, "*", ap_ip);
    s_ap_active = true;
    if (s_state == NetState::kIdle) s_state = NetState::kProvisioning;
    start_server_if_needed();
    Serial.printf("[wifi] Setup AP active: %s at %s\n",
                  s_ap_ssid.c_str(), WiFi.softAPIP().toString().c_str());
}

void mqtt_disconnect() {
    if (s_mqtt.connected()) s_mqtt.disconnect();
}

void start_station_attempt(bool keep_ap) {
    mqtt_disconnect();
    WiFi.persistent(false);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(keep_ap ? WIFI_AP_STA : WIFI_STA);
    if (keep_ap && !s_ap_active) start_ap(true);

    WiFi.disconnect(false);
    delay(50);
    WiFi.begin(s_net.wifi_ssid, s_net.wifi_password);
    s_wifi_started_ms = millis();
    s_last_wifi_retry_ms = s_wifi_started_ms;
    s_state = NetState::kWifiConnecting;
    start_server_if_needed();
    Serial.printf("[wifi] Connecting to SSID '%s'\n", s_net.wifi_ssid);
}

void close_ap_if_possible() {
    if (!s_ap_active || WiFi.status() != WL_CONNECTED) return;
    s_dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    s_ap_active = false;
    Serial.println("[wifi] Setup AP closed");
}

String wifi_state_label() {
    if (WiFi.status() == WL_CONNECTED) {
        return String("STA ") + WiFi.localIP().toString();
    }
    if (s_ap_active) {
        return String("AP ") + WiFi.softAPIP().toString();
    }
    if (s_state == NetState::kWifiConnecting) return "connecting";
    return "offline";
}

String mqtt_state_label() {
    if (s_net.mqtt_broker[0] == '\0') return "not configured";
    if (s_mqtt.connected()) return "connected";
    if (WiFi.status() != WL_CONNECTED) return "waiting for Wi-Fi";
    return String("connecting (") + String(s_mqtt.state()) + ")";
}

void handle_root() {
    s_server.send_P(200, PSTR("text/html"), kDashboardPage);
}

void handle_config_page() {
    s_server.send_P(200, PSTR("text/html"), kConfigPage);
}

void handle_scan() {
    int count = WiFi.scanNetworks(false, true);
    s_server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    s_server.send(200, F("application/json"), "");
    s_server.sendContent("[");
    for (int i = 0; i < count; ++i) {
        if (i) s_server.sendContent(",");
        String entry = "{\"ssid\":\"";
        entry += json_escape(WiFi.SSID(i));
        entry += "\",\"rssi\":";
        entry += String(WiFi.RSSI(i));
        entry += ",\"secured\":";
        entry += (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "false" : "true";
        entry += "}";
        s_server.sendContent(entry);
    }
    s_server.sendContent("]");
    WiFi.scanDelete();
}

void handle_live() {
    config_t cfg = {};
    if (s_read_config) {
        s_read_config(&cfg);
    } else {
        cfg_defaults(&cfg);
    }

    snprintf(s_json_payload, sizeof(s_json_payload),
             "{\"roll_deg\":%.2f,\"pitch_deg\":%.2f,"
             "\"roll_rate_dps\":%.2f,\"pitch_rate_dps\":%.2f,"
             "\"roll_period_sec\":%.2f,\"pitch_period_sec\":%.2f,"
             "\"status\":\"%s\",\"sd_ok\":%s,\"event_id\":%lu,"
             "\"wifi\":\"%s\",\"mqtt\":\"%s\",\"ip\":\"%s\","
             "\"mqtt_topic\":\"%s\",\"max_roll_deg\":%.2f,"
             "\"max_pitch_deg\":%.2f,\"warning_events\":%u,"
             "\"danger_events\":%u,\"runtime_min\":%lu,"
             "\"roll_warn\":%.2f,\"roll_danger\":%.2f,"
             "\"pitch_warn\":%.2f,\"pitch_danger\":%.2f,"
             "\"log_rate_hz\":%u}",
             s_snap.att.roll_deg, s_snap.att.pitch_deg,
             s_snap.att.roll_rate_dps, s_snap.att.pitch_rate_dps,
             s_snap.per.roll_period_s, s_snap.per.pitch_period_s,
             status_name(s_snap.status), s_snap.sd_ok ? "true" : "false",
             (unsigned long)s_snap.active_event_id,
             json_escape(wifi_state_label()).c_str(),
             json_escape(mqtt_state_label()).c_str(),
             json_escape(WiFi.status() == WL_CONNECTED ?
                         WiFi.localIP().toString() : WiFi.softAPIP().toString()).c_str(),
             json_escape(s_mqtt_topic).c_str(),
             s_snap.daily.max_roll_deg, s_snap.daily.max_pitch_deg,
             s_snap.daily.total_warning_events, s_snap.daily.total_danger_events,
             (unsigned long)s_snap.daily.total_runtime_min,
             cfg.roll_warn, cfg.roll_danger, cfg.pitch_warn, cfg.pitch_danger,
             cfg.log_rate_hz);
    s_server.send(200, F("application/json"), s_json_payload);
}

void handle_config_get() {
    config_t cfg = {};
    if (s_read_config) {
        s_read_config(&cfg);
    } else {
        cfg_defaults(&cfg);
    }

    snprintf(s_json_payload, sizeof(s_json_payload),
             "{\"roll_warn\":%.2f,\"roll_danger\":%.2f,"
             "\"pitch_warn\":%.2f,\"pitch_danger\":%.2f,"
             "\"contrast\":%u,\"buzzer_on\":%s,\"logging_on\":%s,"
             "\"log_rate_hz\":%u,\"comp_alpha\":%.3f,"
             "\"wifi_ssid\":\"%s\",\"mqtt_broker\":\"%s\","
             "\"mqtt_port\":%u,\"mqtt_user\":\"%s\",\"ip\":\"%s\"}",
             cfg.roll_warn, cfg.roll_danger, cfg.pitch_warn, cfg.pitch_danger,
             cfg.contrast, cfg.buzzer_on ? "true" : "false",
             cfg.logging_on ? "true" : "false", cfg.log_rate_hz, cfg.comp_alpha,
             json_escape(s_net.wifi_ssid).c_str(),
             json_escape(s_net.mqtt_broker).c_str(),
             s_net.mqtt_port ? s_net.mqtt_port : kDefaultMqttPort,
             json_escape(s_net.mqtt_user).c_str(),
             json_escape(WiFi.status() == WL_CONNECTED ?
                         WiFi.localIP().toString() : WiFi.softAPIP().toString()).c_str());
    s_server.send(200, F("application/json"), s_json_payload);
}

bool arg_to_float(const char* name, float* out) {
    if (!s_server.hasArg(name)) return false;
    *out = s_server.arg(name).toFloat();
    return true;
}

void handle_config_post() {
    config_t cfg = {};
    if (s_read_config && !s_read_config(&cfg)) {
        s_server.send(500, F("application/json"), F("{\"ok\":false}"));
        return;
    }
    arg_to_float("roll_warn", &cfg.roll_warn);
    arg_to_float("roll_danger", &cfg.roll_danger);
    arg_to_float("pitch_warn", &cfg.pitch_warn);
    arg_to_float("pitch_danger", &cfg.pitch_danger);
    arg_to_float("comp_alpha", &cfg.comp_alpha);
    if (s_server.hasArg("contrast")) cfg.contrast = (uint8_t)s_server.arg("contrast").toInt();
    if (s_server.hasArg("buzzer_on")) cfg.buzzer_on = truthy_arg(s_server.arg("buzzer_on"));
    if (s_server.hasArg("logging_on")) cfg.logging_on = truthy_arg(s_server.arg("logging_on"));
    if (s_server.hasArg("log_rate_hz")) cfg.log_rate_hz = (uint8_t)s_server.arg("log_rate_hz").toInt();
    cfg_validate(&cfg);

    bool ok = s_write_config && s_write_config(&cfg);
    s_server.send(ok ? 200 : 500, F("application/json"),
                  ok ? F("{\"ok\":true}") : F("{\"ok\":false}"));
}

void handle_network_post() {
    String ssid = s_server.arg("manual_ssid");
    ssid.trim();
    if (ssid.isEmpty()) {
        ssid = s_server.arg("ssid");
        ssid.trim();
    }
    if (ssid.isEmpty()) {
        s_server.send(400, F("application/json"), F("{\"ok\":false,\"error\":\"ssid_required\"}"));
        return;
    }

    String wifi_pass = s_server.arg("wifi_password");
    String broker = s_server.arg("mqtt_broker");
    broker.trim();
    String port_str = s_server.arg("mqtt_port");
    port_str.trim();
    String user = s_server.arg("mqtt_user");
    user.trim();
    String mqtt_pass = s_server.arg("mqtt_password");

    copy_string(s_net.wifi_ssid, sizeof(s_net.wifi_ssid), ssid);
    if (!wifi_pass.isEmpty()) {
        copy_string(s_net.wifi_password, sizeof(s_net.wifi_password), wifi_pass);
    }
    copy_string(s_net.mqtt_broker, sizeof(s_net.mqtt_broker), broker);
    unsigned long port = port_str.toInt();
    s_net.mqtt_port = (port > 0 && port <= 65535UL) ? (uint16_t)port : kDefaultMqttPort;
    copy_string(s_net.mqtt_user, sizeof(s_net.mqtt_user), user);
    if (!mqtt_pass.isEmpty()) {
        copy_string(s_net.mqtt_password, sizeof(s_net.mqtt_password), mqtt_pass);
    }
    s_net.valid = true;

    bool ok = save_net_config();
    if (ok) {
        start_station_attempt(true);
    }
    s_server.send(ok ? 200 : 500, F("application/json"),
                  ok ? F("{\"ok\":true}") : F("{\"ok\":false}"));
}

void handle_finish() {
    close_ap_if_possible();
    s_server.send(200, F("application/json"), F("{\"ok\":true}"));
}

void handle_network_reset() {
    bool ok = clear_net_config();
    mqtt_disconnect();
    WiFi.disconnect(true);
    s_state = NetState::kIdle;
    start_ap(false);
    s_server.send(ok ? 200 : 500, F("application/json"),
                  ok ? F("{\"ok\":true}") : F("{\"ok\":false}"));
}

void handle_not_found() {
    if (s_ap_active) {
        s_server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/config", true);
        s_server.send(302, F("text/plain"), F(""));
        return;
    }
    s_server.send(404, F("text/plain"), F("Not found"));
}

void configure_routes() {
    s_server.on("/", HTTP_GET, handle_root);
    s_server.on("/config", HTTP_GET, handle_config_page);
    s_server.on("/scan", HTTP_GET, handle_scan);
    s_server.on("/api/live", HTTP_GET, handle_live);
    s_server.on("/api/config", HTTP_GET, handle_config_get);
    s_server.on("/api/config", HTTP_POST, handle_config_post);
    s_server.on("/api/network", HTTP_POST, handle_network_post);
    s_server.on("/api/finish", HTTP_POST, handle_finish);
    s_server.on("/api/network/reset", HTTP_POST, handle_network_reset);

    s_server.on("/generate_204", HTTP_GET, handle_config_page);
    s_server.on("/hotspot-detect.html", HTTP_GET, handle_config_page);
    s_server.on("/connecttest.txt", HTTP_GET, handle_config_page);
    s_server.on("/ncsi.txt", HTTP_GET, handle_config_page);
    s_server.on("/fwlink", HTTP_GET, handle_config_page);
    s_server.onNotFound(handle_not_found);
}

void start_server_if_needed() {
    if (s_server_started) return;
    configure_routes();
    s_server.begin(kHttpPort);
    s_server_started = true;
    Serial.printf("[wifi] Web dashboard listening on port %u\n", kHttpPort);
}

void service_wifi() {
    uint32_t now = millis();
    if (s_state == NetState::kWifiConnecting) {
        if (WiFi.status() == WL_CONNECTED) {
            s_state = NetState::kOnline;
            s_wifi_connected_ms = now;
            s_last_mqtt_attempt_ms = 0;
            s_mqtt_failures = 0;
            Serial.printf("[wifi] Connected, IP=%s\n", WiFi.localIP().toString().c_str());
            return;
        }
        if (now - s_wifi_started_ms > kWifiConnectTimeoutMs &&
            now - s_last_wifi_retry_ms > kWifiRetryIntervalMs) {
            s_last_wifi_retry_ms = now;
            Serial.println("[wifi] Connect timeout, retrying with setup AP active");
            start_station_attempt(true);
        }
        return;
    }

    if (s_state == NetState::kOnline && WiFi.status() != WL_CONNECTED && s_net.valid) {
        Serial.println("[wifi] Station disconnected, reconnecting");
        start_station_attempt(s_ap_active);
    }
}

void service_mqtt() {
    if (!s_net.valid || s_net.mqtt_broker[0] == '\0' || WiFi.status() != WL_CONNECTED) {
        return;
    }

    if (!s_mqtt.connected()) {
        uint32_t now = millis();
        if (s_wifi_connected_ms != 0 &&
            now - s_wifi_connected_ms < kMqttFirstAttemptDelayMs) {
            return;
        }

        uint32_t backoff_ms = (s_mqtt_failures >= 3) ?
                              kMqttLongBackoffMs : kMqttReconnectMs;
        if (s_last_mqtt_attempt_ms != 0 &&
            now - s_last_mqtt_attempt_ms < backoff_ms) {
            return;
        }

        s_last_mqtt_attempt_ms = now;
        s_mqtt.setServer(s_net.mqtt_broker, s_net.mqtt_port);
        bool ok;
        if (s_net.mqtt_user[0] != '\0') {
            ok = s_mqtt.connect(s_client_id.c_str(), s_net.mqtt_user, s_net.mqtt_password);
        } else {
            ok = s_mqtt.connect(s_client_id.c_str());
        }
        if (ok) {
            s_mqtt_failures = 0;
            String status_topic = "rollmon/" + chip_id_hex() + "/status";
            s_mqtt.publish(status_topic.c_str(), "online", true);
            Serial.printf("[mqtt] Connected to %s:%u\n", s_net.mqtt_broker, s_net.mqtt_port);
        } else {
            if (s_mqtt_failures < 255) s_mqtt_failures++;
            Serial.printf("[mqtt] Connect failed, state=%d failures=%u next_retry=%lus\n",
                          s_mqtt.state(), s_mqtt_failures,
                          (unsigned long)((s_mqtt_failures >= 3 ?
                                           kMqttLongBackoffMs :
                                           kMqttReconnectMs) / 1000));
        }
        return;
    }

    s_mqtt.loop();
    uint32_t now = millis();
    if (now - s_last_mqtt_publish_ms < kMqttPublishMs) return;
    s_last_mqtt_publish_ms = now;

    snprintf(s_mqtt_payload, sizeof(s_mqtt_payload),
             "{\"fw\":\"%s\",\"roll_deg\":%.2f,\"pitch_deg\":%.2f,"
             "\"roll_rate_dps\":%.2f,\"pitch_rate_dps\":%.2f,"
             "\"roll_period_sec\":%.2f,\"pitch_period_sec\":%.2f,"
             "\"status\":\"%s\",\"sd_ok\":%s,\"event_id\":%lu}",
             FW_VERSION,
             s_snap.att.roll_deg, s_snap.att.pitch_deg,
             s_snap.att.roll_rate_dps, s_snap.att.pitch_rate_dps,
             s_snap.per.roll_period_s, s_snap.per.pitch_period_s,
             status_name(s_snap.status), s_snap.sd_ok ? "true" : "false",
             (unsigned long)s_snap.active_event_id);
    s_mqtt.publish(s_mqtt_topic.c_str(), s_mqtt_payload, false);
}

}  // namespace

void wifi_dashboard_begin(dashboard_config_reader_t reader,
                          dashboard_config_writer_t writer) {
    s_read_config = reader;
    s_write_config = writer;
    s_client_id = "rollmon-" + chip_id_hex();
    s_ap_ssid = "ROLL_MONITOR_" + chip_id_hex().substring(8);
    s_mqtt_topic = "rollmon/" + chip_id_hex() + "/telemetry";

    memset(&s_snap, 0, sizeof(s_snap));
    load_net_config();

    WiFi.persistent(false);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    s_wifi_client.setTimeout(500);
    s_mqtt.setKeepAlive(30);
    s_mqtt.setSocketTimeout(1);
    s_mqtt.setBufferSize(512);

    if (s_net.valid) {
        start_station_attempt(false);
    } else {
        start_ap(false);
    }
    update_oled_label();
}

void wifi_dashboard_loop(void) {
    if (s_ap_active) s_dns.processNextRequest();
    if (s_server_started) s_server.handleClient();
    service_wifi();
    service_mqtt();
    update_oled_label();
}

void wifi_dashboard_update(const attitude_t* att, const period_t* per,
                           status_t status, bool sd_ok,
                           uint32_t active_event_id,
                           const daily_summary_t* daily) {
    if (att) s_snap.att = *att;
    if (per) s_snap.per = *per;
    if (daily) s_snap.daily = *daily;
    s_snap.status = status;
    s_snap.sd_ok = sd_ok;
    s_snap.active_event_id = active_event_id;
    s_snap.updated_ms = millis();
}

void wifi_dashboard_oled_label(char* out, size_t out_len) {
    if (!out || out_len == 0) return;
    snprintf(out, out_len, "%s", s_oled_label);
}
