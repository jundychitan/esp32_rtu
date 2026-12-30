/**
 * web_ui.cpp
 * ------------------------------------------------------------------
 * Web server, HTML pages and form handlers.
 */
#include "web_ui.h"
#include "config.h"
#include "sensor_aht25.h"
#include "wifi_manager.h"
#include "mqtt_manager.h"
#include "telemetry.h"
#include "logo.h"
#include "history.h"
#include "auth.h"
#include "time_sync.h"
#include "record_timer.h"
#include "system_stats.h"

#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <functional>

namespace {

WebServer server(80);

bool     restartPending  = false;
uint32_t restartAtMs     = 0;
bool     settingsChanged = false;

// ================================================================
// Shared page parts
// ================================================================

const char PAGE_CSS[] = R"css(
*{box-sizing:border-box}
body{font-family:Arial,Helvetica,sans-serif;margin:0;background:#eef1f5;color:#222}
header{background:#fff;border-bottom:4px solid #1f4e79;padding:10px 18px;display:flex;align-items:center;gap:16px;box-shadow:0 1px 3px rgba(0,0,0,.15)}
header img{height:64px;width:auto;flex:none}
header h1{margin:0;font-size:1.3em;color:#1f4e79}
header small{color:#666}
main{max-width:760px;margin:auto;padding:12px}
.card{background:#fff;border-radius:8px;padding:16px;margin:12px 0;box-shadow:0 1px 3px rgba(0,0,0,.15)}
.card h2{margin-top:0;font-size:1.1em;color:#1f4e79}
.grid{display:flex;gap:12px;flex-wrap:wrap}
.metric{flex:1 1 200px;text-align:center}
.value{font-size:2.6em;font-weight:bold;margin:6px 0}
.badge{display:inline-block;padding:3px 10px;border-radius:12px;font-size:.85em;font-weight:bold;color:#fff;background:#888}
.OK{background:#2e8b57}.LOW{background:#1e6fd9}.HIGH{background:#d9381e}.SENSOR_ERROR{background:#888}
table{width:100%;border-collapse:collapse}
td{padding:6px 4px;border-bottom:1px solid #eee}
td:first-child{color:#666;width:45%}
label{display:block;margin:10px 0 4px;font-weight:bold;font-size:.9em}
input,select{width:100%;padding:8px;border:1px solid #bbb;border-radius:4px;font-size:1em}
input[type=checkbox],input[type=radio]{width:auto;margin-right:6px}
.row{display:flex;gap:10px}.row>div{flex:1}
.btn{display:inline-block;padding:10px 18px;margin:6px 6px 0 0;border:none;border-radius:4px;background:#1f4e79;color:#fff;font-size:1em;text-decoration:none;cursor:pointer}
.btn.grey{background:#6c757d}.btn.red{background:#c0392b}
.msg{padding:10px;border-radius:4px;background:#d4edda;color:#155724;margin:12px 0}
.msg.err{background:#f8d7da;color:#721c24}
.hint{color:#666;font-size:.85em}
.sim{padding:10px;border-radius:4px;background:#fff3cd;color:#856404;margin:12px 0;display:none}
#nets div{padding:6px;border-bottom:1px solid #eee;cursor:pointer}
.trend{position:relative}
.ctitle{font-weight:bold;font-size:.9em;color:#333;margin:10px 0 2px}
.chart svg{width:100%;display:block;touch-action:pan-y}
.chart text{font-size:11px;fill:#666}
.tip{position:absolute;pointer-events:none;background:#fff;border:1px solid #ccc;border-radius:4px;padding:6px 8px;font-size:.85em;color:#222;box-shadow:0 2px 6px rgba(0,0,0,.15);display:none;white-space:nowrap;z-index:2}
.sw{display:inline-block;width:10px;height:10px;border-radius:2px;margin-right:6px;vertical-align:middle}
details{margin-top:10px}summary{cursor:pointer;color:#1f4e79}
#tbl td{text-align:right}#tbl td:first-child{text-align:left;width:auto}
#nets div:hover{background:#eef4fb}
)css";

/** Escape text so it can be safely placed inside HTML. */
String htmlEscape(const String& in) {
  String out;
  out.reserve(in.length() + 8);
  for (size_t i = 0; i < in.length(); i++) {
    const char c = in[i];
    switch (c) {
      case '&':  out += F("&amp;");  break;
      case '<':  out += F("&lt;");   break;
      case '>':  out += F("&gt;");   break;
      case '"':  out += F("&quot;"); break;
      case '\'': out += F("&#39;");  break;
      default:   out += c;
    }
  }
  return out;
}

/** Common page header (HTML head, CSS, title bar). */
String pageStart(const String& title) {
  String h;
  h.reserve(4096);
  h += F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'>"
         // Favicon = the DEC logo (same as the Modbus relay controller)
         "<link rel='icon' type='image/png' href='/logo.png'>"
         "<link rel='apple-touch-icon' href='/logo.png'>"
         "<title>");
  if (!config.sensorName.isEmpty()) {     // browser tab: "Freezer 1 - Monitor"
    h += htmlEscape(config.sensorName);
    h += F(" - ");
  }
  h += htmlEscape(title);
  h += F("</title><style>");
  h += PAGE_CSS;
  h += F("</style></head><body><header>"
         "<a href='/'><img src='/logo.png' alt='DEC logo' width='80' height='64'></a>"
         "<div><h1>ESP32 RTU &ndash; ");
  h += htmlEscape(title);
  h += F("</h1><small>");
  // Sensor identity: name, location, MAC
  if (!config.sensorName.isEmpty()) {
    h += F("<b>");
    h += htmlEscape(config.sensorName);
    h += F("</b> &middot; ");
  }
  if (!config.location.isEmpty()) {
    h += htmlEscape(config.location);
    h += F(" &middot; ");
  }
  h += F("MAC ");
  h += ConfigStore::macAddress();
  h += F("</small></div></header><main>");
  return h;
}

String pageEnd() { return F("</main></body></html>"); }

/** Shows a success / error banner for the ?msg= code of a redirect. */
String messageBanner() {
  if (!server.hasArg("msg")) return "";
  const String code = server.arg("msg");

  // Fixed messages only: user input is never echoed back
  struct { const char* code; const char* text; bool error; } const MESSAGES[] = {
    {"ap_saved",       "AP password changed. The device is restarting - reconnect to the AP with the new password.", false},
    {"ap_settings_saved", "Access Point settings saved.", false},
    {"ip_saved",       "IP settings saved. The device is restarting - open it at its new address or .local name.", false},
    {"err_ip_addr",    "Static IP: the IP address is not valid (e.g. 192.168.1.50).", true},
    {"err_ip_mask",    "Static IP: the subnet mask is not valid (e.g. 255.255.255.0).", true},
    {"err_ip_gw",      "Static IP: the gateway is not valid (e.g. 192.168.1.1).", true},
    {"err_ip_dns",     "Static IP: DNS 1 or DNS 2 is not valid.", true},
    {"err_ip_subnet",  "Static IP: the gateway is not in the same subnet as the IP address.", true},
    {"err_ip_netbc",   "Static IP: the IP address is the network or broadcast address of the subnet.", true},
    {"err_gw_netbc",   "Static IP: the gateway is the network or broadcast address of the subnet.", true},
    {"err_ip_same",    "Static IP: the IP address and the gateway must be different.", true},
    {"err_ip_unusable","Static IP: the IP address is not usable.", true},
    {"id_saved",       "Device ID saved. The device is restarting - open it at its new .local address.", false},
    {"wifi_saved",     "Wi-Fi settings saved. Connecting... (clients on the AP may briefly disconnect)", false},
    {"wifi_forgotten", "Saved Wi-Fi network removed.", false},
    {"mqtt_saved",     "MQTT settings saved. Reconnecting to the broker...", false},
    {"settings_saved", "Settings saved and applied.", false},
    {"restarting",     "The device is restarting...", false},
    {"err_ap_pass",    "AP password must be 8 to 63 characters (WPA2 requirement).", true},
    {"err_sta_ssid",   "Please select or type a Wi-Fi network name (max 32 characters).", true},
    {"err_mqtt_port",  "MQTT port must be between 1 and 65535.", true},
    {"err_mqtt_topic", "MQTT topic must not be empty and must not contain '+' or '#'.", true},
    {"err_number",     "All fields must contain valid numbers.", true},
    {"err_temp",       "Temperature lower limit must be below the upper limit.", true},
    {"err_hum",        "Humidity limits must be within 0-100 % and lower < upper.", true},
    {"err_interval",   "Read interval must be between 1 and 86400 seconds.", true},
    {"err_record",     "Record interval must be between 1 and 1440 minutes.", true},
    {"err_location",   "Location must be at most 64 characters.", true},
    {"err_name",       "Sensor name must be at most 32 characters.", true},
    {"i2c_saved",      "Sensor wiring saved. The device is restarting to use the new pins.", false},
    {"pw_saved",       "Admin password changed. Other logged-in browsers were logged out.", false},
    {"err_pw_current", "Current password is wrong.", true},
    {"err_pw_len",     "New password must be 6 to 32 characters.", true},
    {"err_pw_match",   "New password and confirmation do not match.", true},
  };

  for (const auto& m : MESSAGES) {
    if (code == m.code) {
      return String(m.error ? F("<div class='msg err'>") : F("<div class='msg'>")) +
             m.text + F("</div>");
    }
  }
  return "";
}

/** Redirect (HTTP 303) to `path`, optionally with a ?msg= code. */
void redirect(const String& path, const char* msg = nullptr) {
  String location = path;
  if (msg) location += String("?msg=") + msg;
  server.sendHeader("Location", location);
  server.send(303, "text/plain", "");
}

// ================================================================
// Login sessions (see auth.h)
// ================================================================

const char* SESSION_COOKIE = "rtu_session";

/** The session token sent by the browser in its Cookie header ("" if none). */
String sessionTokenFromRequest() {
  const String cookies = server.header("Cookie");
  const String key     = String(SESSION_COOKIE) + "=";
  int start = 0;
  while (start < (int)cookies.length()) {
    int end = cookies.indexOf(';', start);
    if (end < 0) end = cookies.length();
    String part = cookies.substring(start, end);
    part.trim();
    if (part.startsWith(key)) return part.substring(key.length());
    start = end + 1;
  }
  return "";
}

bool isLoggedIn() { return Auth::isValidSession(sessionTokenFromRequest()); }

/** Only these pages may be returned to after logging in (no open redirects). */
String safeNextPage(const String& next) {
  return (next == "/device" || next == "/settings") ? next : String("/");
}

/**
 * Wrap a page handler so it only runs for logged-in users. Others are sent
 * to the login page, which brings them back to the page they wanted.
 */
std::function<void()> protectPage(void (*handler)(), const char* returnTo) {
  return [handler, returnTo]() {
    if (isLoggedIn()) return handler();
    server.sendHeader("Location", String("/login?next=") + returnTo);
    server.send(303, "text/plain", "");
  };
}

/** Same as protectPage() for JSON endpoints: answers 401 instead of redirecting. */
std::function<void()> protectApi(void (*handler)()) {
  return [handler]() {
    if (isLoggedIn()) return handler();
    server.send(401, "application/json", "{\"error\":\"login required\"}");
  };
}

/** Small "Log out" button shown on the protected pages. */
String logoutButton() {
  return F("<form method='POST' action='/logout' style='display:inline'>"
           "<button class='btn grey' type='submit'>Log out</button></form>");
}

/** Schedule a restart so the current HTTP response can still be delivered. */
void scheduleRestart() {
  restartPending = true;
  restartAtMs    = millis() + 1500;
}

/** Parse a decimal number from a form field. Returns false if invalid. */
bool parseFloatArg(const char* name, float& out) {
  String s = server.arg(name);
  s.trim();
  if (s.isEmpty()) return false;
  char* end = nullptr;
  out = strtof(s.c_str(), &end);
  return end && *end == '\0' && !isnan(out) && !isinf(out);
}

/** Parse an unsigned integer from a form field. Returns false if invalid. */
bool parseUIntArg(const char* name, uint32_t& out) {
  String s = server.arg(name);
  s.trim();
  if (s.isEmpty()) return false;
  char* end = nullptr;
  const unsigned long v = strtoul(s.c_str(), &end, 10);
  if (!end || *end != '\0' || s[0] == '-') return false;
  out = (uint32_t)v;
  return true;
}

// ================================================================
// Logo (embedded PNG, see logo.h)
// ================================================================

void handleLogo() {
  // The logo never changes, so let the browser cache it for a day
  server.sendHeader("Cache-Control", "public, max-age=86400");
  server.send_P(200, "image/png", (const char*)LOGO_PNG, LOGO_PNG_LEN);
}

// ================================================================
// Page: Home (live readings)
// ================================================================

void handleRoot() {
  String h = pageStart("Monitor");
  h += F(R"html(
<div id='sim' class='sim'><b>Simulation mode:</b> readings are generated by software, not measured.
 Set <i>SIMULATE_SENSOR</i> to 0 in config.h once the AHT25 is connected.</div>
<div class='card'><h2>Current Readings</h2>
 <p>Sensor name: <b id='name'>--</b><br>Location: <b id='loc'>--</b><br>Device time: <b id='dtime'>--</b></p>
 <div class='grid'>
  <div class='metric'>Temperature<div class='value'><span id='t'>--</span> &deg;C</div>
   <span id='ts' class='badge'>--</span>
   <div class='hint'>Limits: <span id='tl'></span></div></div>
  <div class='metric'>Humidity<div class='value'><span id='h'>--</span> %</div>
   <span id='hs' class='badge'>--</span>
   <div class='hint'>Limits: <span id='hl'></span></div></div>
 </div>
 <p class='hint' style='text-align:center'>Read every <span id='iv'></span> s &middot; last reading <span id='age'>--</span> s ago<br>
  Recorded to database every <span id='ri'></span> min &middot; next record <span id='nr'>--</span></p>
</div>
<div class='card trend' id='trend'><h2>Trends</h2>
 <p class='hint' id='tnote'>Collecting readings...</p>
 <div class='chart'><div class='ctitle'>Temperature (&deg;C)</div><svg id='ct' height='170' role='img' aria-label='Temperature trend'></svg></div>
 <div class='chart'><div class='ctitle'>Humidity (%)</div><svg id='ch' height='170' role='img' aria-label='Humidity trend'></svg></div>
 <div id='tip' class='tip'></div>
 <details><summary>Show data table (latest 20 readings)</summary>
  <table id='tbl'><thead><tr><td>Time</td><td>Temperature (&deg;C)</td><td>Humidity (%)</td></tr></thead><tbody></tbody></table>
 </details>
</div>
<div class='card'><h2>Status</h2><table>
 <tr><td>MAC address (sensor ID)</td><td id='mac'>--</td></tr>
 <tr><td>Sensor</td><td id='sens'>--</td></tr>
 <tr><td>Wi-Fi network</td><td id='wifi'>--</td></tr>
 <tr><td>Station IP</td><td id='ip'>--</td></tr>
 <tr><td>Network name</td><td><a id='mdns' href='#'>--</a></td></tr>
 <tr><td>Signal (RSSI)</td><td id='rssi'>--</td></tr>
 <tr><td>Access Point</td><td id='ap'>--</td></tr>
 <tr><td>MQTT</td><td id='mqtt'>--</td></tr>
 <tr><td>Time sync</td><td id='tsync'>--</td></tr>
 <tr><td>Uptime</td><td id='up'>--</td></tr>
 <tr><td>CPU load</td><td id='cpu'>--</td></tr>
 <tr><td>Memory (RAM)</td><td id='ram'>--</td></tr>
 <tr><td>Program storage</td><td id='flash'>--</td></tr>
</table></div>
<a class='btn' href='/device'>Device Configuration</a>
<a class='btn' href='/settings'>Program Settings</a>
<script>
function $(id){return document.getElementById(id);}
function badge(el,s){el.textContent=s.replace('_',' ');el.className='badge '+s;}
function fmtUp(s){var d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);
 return (d?d+'d ':'')+h+'h '+m+'m '+(s%60)+'s';}
function refresh(){
 fetch('/api/data').then(function(r){return r.json();}).then(function(d){
  $('sim').style.display=d.simulated?'block':'none';
  $('name').textContent=d.name||'Not set';
  $('loc').textContent=d.location||'Not set';
  showClock(d.clock);
  $('mac').textContent=d.mac;
  $('t').textContent=d.temperature===null?'--':d.temperature.toFixed(1);
  $('h').textContent=d.humidity===null?'--':d.humidity.toFixed(1);
  badge($('ts'),d.temperature_status); badge($('hs'),d.humidity_status);
  $('tl').textContent=d.limits.temperature.low+' .. '+d.limits.temperature.high+' °C';
  $('hl').textContent=d.limits.humidity.low+' .. '+d.limits.humidity.high+' %';
  $('iv').textContent=d.interval_s;
  $('ri').textContent=d.record_interval_min;
  $('nr').textContent=d.next_record_s>0?'in '+fmtAgo(d.next_record_s):'with the next reading';
  $('age').textContent=d.reading_age_s===null?'--':d.reading_age_s;
  $('wifi').textContent=d.wifi.connected?d.wifi.ssid:(d.wifi.ssid?'Connecting to '+d.wifi.ssid+'...':'Not configured');
  $('ip').textContent=d.wifi.ip?d.wifi.ip+' ('+d.wifi.ip_mode+')':'--';
  $('mdns').textContent=d.wifi.mdns;$('mdns').href=d.wifi.mdns;
  $('rssi').textContent=d.wifi.connected?d.rssi+' dBm':'--';
  $('ap').textContent=d.wifi.ap_active?'On \u00B7 '+d.wifi.ap_ssid+' ('+d.wifi.ap_ip+')':'Off (auto-off, Wi-Fi connected)';
  $('mqtt').textContent=d.mqtt;
  $('up').textContent=fmtUp(d.uptime_s);
  showSystem(d.system);
  if(d.sensor)$('sens').textContent=(d.simulated?'Simulated':(d.sensor.present?'AHT25 detected':'AHT25 NOT found'))+
   ' \u00B7 SDA GPIO'+d.sensor.sda+', SCL GPIO'+d.sensor.scl;
  H.lim=d.limits; H.sim=!!d.simulated;
  if(d.reading_ts!==H.ts){H.ts=d.reading_ts;loadHistory();}
 }).catch(function(){});
}

/* ---------------- CPU and memory ---------------- */
function kb(b){return Math.round(b/1024)+' KB';}
function pct(a,b){return b?Math.round(100*a/b)+'%':'--';}
function showSystem(s){
 if(!s)return;
 $('cpu').textContent=s.cpu_load.toFixed(1)+'% (main program) \u00B7 '+s.chip+', '+s.cpu_cores+' cores @ '+s.cpu_mhz+' MHz';
 var used=s.heap_total-s.heap_free;
 $('ram').textContent=kb(used)+' used of '+kb(s.heap_total)+' ('+pct(used,s.heap_total)+') \u00B7 '+
  kb(s.heap_free)+' free, lowest '+kb(s.heap_min_free)+' since start';
 $('flash').textContent=kb(s.sketch_size)+' of '+kb(s.sketch_space)+' ('+pct(s.sketch_size,s.sketch_space)+')';
}

/* ---------------- Trend charts ----------------
 * Two single-series line charts sharing one time axis (never two y-scales
 * on one chart). Dashed lines mark the configured limits. Hovering either
 * chart shows a crosshair on both with a tooltip listing both values.
 */
var H={pts:[],now:0,at:0,lim:null,ts:-1,sim:false};
var SERIES=[
 {id:'ct',idx:1,name:'Temperature',unit:' \u00B0C',color:'#f47230',lim:'temperature'},
 {id:'ch',idx:2,name:'Humidity',unit:' %',color:'#257de0',lim:'humidity'}];
var NS='http://www.w3.org/2000/svg', G={};

function el(n,a,p){var e=document.createElementNS(NS,n);for(var k in a)e.setAttribute(k,a[k]);if(p)p.appendChild(e);return e;}
function txt(s,a,p){var e=el('text',a,p);e.textContent=s;return e;}
/* Device uptime (s) -> epoch ms, from the device clock when it is synced */
function wall(ts){return (H.nowMs!==undefined?H.nowMs:H.at)-(H.now-ts)*1000;}
/* Epoch ms -> "HH:MM" or "HH:MM:SS" in the device time zone (PHT) */
function clock(ms,sec){var d=new Date(ms+TZ.off*60000);
 return pad(d.getUTCHours())+':'+pad(d.getUTCMinutes())+(sec?':'+pad(d.getUTCSeconds()):'');}
function niceTicks(lo,hi,n){
 var span=hi-lo||1,step=Math.pow(10,Math.floor(Math.log10(span/n))),r=span/n/step;
 if(r>=7.5)step*=10;else if(r>=3.5)step*=5;else if(r>=1.5)step*=2;
 var t=[];for(var v=Math.ceil(lo/step)*step;v<=hi+1e-9;v+=step)t.push(+v.toFixed(6));return t;}

function loadHistory(){
 fetch('/api/history').then(function(r){return r.json();}).then(function(d){
  H.pts=d.points;H.now=d.now;H.nowMs=d.now_ms;H.at=Date.now();drawAll();
 }).catch(function(){});
}

function drawAll(){
 if(!H.lim)return;
 var n=H.pts.length;
 $('tnote').textContent=n<2?'Collecting readings... the chart appears after two readings.':
  (H.sim?'SIMULATED DATA \u00B7 ':'')+'Last '+n+' readings ('+
  Math.round((H.pts[n-1][0]-H.pts[0][0])/60)+' min). History is kept in device memory and cleared on restart.';
 SERIES.forEach(drawChart);
 fillTable();
}

function drawChart(s){
 var svg=$(s.id);while(svg.firstChild)svg.removeChild(svg.firstChild);
 var W=svg.clientWidth||600,Hh=170,m={l:36,r:58,t:10,b:22},pw=W-m.l-m.r,ph=Hh-m.t-m.b;
 svg.setAttribute('viewBox','0 0 '+W+' '+Hh);
 var pts=H.pts,lim=H.lim[s.lim];
 if(pts.length<2)return;

 // Y domain: the data plus both limits, padded
 var lo=lim.low,hi=lim.high;
 pts.forEach(function(p){var v=p[s.idx];if(v!==null){lo=Math.min(lo,v);hi=Math.max(hi,v);}});
 var pad=(hi-lo)*0.08||1;lo-=pad;hi+=pad;
 var t0=pts[0][0],t1=pts[pts.length-1][0];
 var X=function(t){return m.l+(t-t0)/(t1-t0||1)*pw;}, Y=function(v){return m.t+(hi-v)/(hi-lo)*ph;};

 // Recessive grid and y labels
 niceTicks(lo,hi,4).forEach(function(v){
  el('line',{x1:m.l,x2:m.l+pw,y1:Y(v),y2:Y(v),stroke:'#e6e6e6','stroke-width':1},svg);
  txt(v,{x:m.l-6,y:Y(v)+4,'text-anchor':'end'},svg);
 });
 // Time labels (local clock time of the browser)
 var showSec=(t1-t0)<300;
 for(var i=0;i<=3;i++){
  var t=t0+(t1-t0)*i/3;
  txt(clock(wall(t),showSec),{x:X(t),y:Hh-6,'text-anchor':i==0?'start':(i==3?'end':'middle')},svg);
 }
 // Limit reference lines
 [['High',lim.high],['Low',lim.low]].forEach(function(l){
  el('line',{x1:m.l,x2:m.l+pw,y1:Y(l[1]),y2:Y(l[1]),stroke:'#8c8c8c','stroke-width':1,'stroke-dasharray':'4 3'},svg);
  txt(l[0]+' '+l[1],{x:m.l+pw+6,y:Y(l[1])+4},svg);
 });
 // Data line, broken at failed readings
 var d='',pen=false;
 pts.forEach(function(p){var v=p[s.idx];
  if(v===null){pen=false;return;}
  d+=(pen?'L':'M')+X(p[0]).toFixed(1)+','+Y(v).toFixed(1);pen=true;});
 el('path',{d:d,fill:'none',stroke:s.color,'stroke-width':2,'stroke-linejoin':'round','stroke-linecap':'round'},svg);
 // Latest point
 var last=pts[pts.length-1];
 if(last[s.idx]!==null)el('circle',{cx:X(last[0]),cy:Y(last[s.idx]),r:4,fill:s.color,stroke:'#fff','stroke-width':2},svg);

 // Hover layer: crosshair + dot, hidden until the pointer is over a chart
 var cross=el('line',{y1:m.t,y2:m.t+ph,stroke:'#555','stroke-width':1,visibility:'hidden'},svg);
 var dot=el('circle',{r:4,fill:s.color,stroke:'#fff','stroke-width':2,visibility:'hidden'},svg);
 var hit=el('rect',{x:m.l,y:0,width:pw,height:Hh,fill:'transparent'},svg);
 hit.addEventListener('pointermove',function(e){hover(e,s.id);});
 hit.addEventListener('pointerdown',function(e){hover(e,s.id);});   // tap on phones
 hit.addEventListener('pointerleave',unhover);
 G[s.id]={X:X,Y:Y,t0:t0,t1:t1,m:m,pw:pw,cross:cross,dot:dot};
}

function hover(e,id){
 var g=G[id],r=$(id).getBoundingClientRect(),pts=H.pts;
 var t=g.t0+(e.clientX-r.left-g.m.l)/g.pw*(g.t1-g.t0);
 // Nearest reading to the pointer
 var best=0;for(var i=1;i<pts.length;i++)if(Math.abs(pts[i][0]-t)<Math.abs(pts[best][0]-t))best=i;
 var p=pts[best],html='<b>'+clock(wall(p[0]),true)+'</b>';
 SERIES.forEach(function(s){
  var c=G[s.id];if(!c)return;var x=c.X(p[0]),v=p[s.idx];
  c.cross.setAttribute('x1',x);c.cross.setAttribute('x2',x);c.cross.setAttribute('visibility','visible');
  if(v!==null){c.dot.setAttribute('cx',x);c.dot.setAttribute('cy',c.Y(v));c.dot.setAttribute('visibility','visible');}
  else c.dot.setAttribute('visibility','hidden');
  html+='<br><span class="sw" style="background:'+s.color+'"></span>'+s.name+': '+(v===null?'no reading':v.toFixed(2)+s.unit);
 });
 var tip=$('tip'),box=$('trend').getBoundingClientRect();
 tip.innerHTML=html;tip.style.display='block';
 var left=e.clientX-box.left+14;
 if(left+tip.offsetWidth>box.width-8)left=e.clientX-box.left-tip.offsetWidth-14;
 tip.style.left=left+'px';tip.style.top=Math.max(0,e.clientY-box.top-tip.offsetHeight-10)+'px';
}
function unhover(){
 $('tip').style.display='none';
 for(var k in G){G[k].cross.setAttribute('visibility','hidden');G[k].dot.setAttribute('visibility','hidden');}
}

function fillTable(){
 var b=$('tbl').tBodies[0],rows='',pts=H.pts;
 for(var i=pts.length-1;i>=Math.max(0,pts.length-20);i--){var p=pts[i];
  rows+='<tr><td>'+clock(wall(p[0]),true)+'</td><td>'+(p[1]===null?'--':p[1].toFixed(2))+
        '</td><td>'+(p[2]===null?'--':p[2].toFixed(2))+'</td></tr>';}
 b.innerHTML=rows;
}

window.addEventListener('resize',drawAll);
/* ---------------- Device clock ----------------
 * The device sends its time (UTC ms) with every refresh; between refreshes
 * the page advances it locally so the seconds tick smoothly. It is shown in
 * the device time zone (TZ).
 */
var CLK={ok:false,base:0,at:0};
function pad(n){return (n<10?'0':'')+n;}
/* Device time zone (sent by the device; Philippine Standard Time by default).
 * All times on this page use it, whatever time zone the browser is in. */
var TZ={off:480,name:'PHT'};
function fmtDateTime(ms){
 var d=new Date(ms+TZ.off*60000);
 return d.getUTCFullYear()+'-'+pad(d.getUTCMonth()+1)+'-'+pad(d.getUTCDate())+' '+
  pad(d.getUTCHours())+':'+pad(d.getUTCMinutes())+':'+pad(d.getUTCSeconds())+' '+TZ.name;
}
function fmtAgo(s){return s<60?s+' s':(s<3600?Math.floor(s/60)+' min':fmtUp(s));}
function tickClock(){
 $('dtime').textContent=CLK.ok?fmtDateTime(CLK.base+(Date.now()-CLK.at)):'Not synced yet';
}
function showClock(c){
 if(c.tz_offset!==undefined)TZ={off:c.tz_offset,name:c.tz_name};
 CLK.ok=!!c.synced;
 if(CLK.ok){CLK.base=c.now_ms;CLK.at=Date.now();}
 tickClock();
 $('tsync').textContent=(c.last_msg_s===undefined)?
  'Waiting for server time on server_data/timeSync':
  'Last server time '+fmtAgo(c.last_msg_s)+' ago (difference '+(c.diff_ms/1000).toFixed(1)+' s'+
  (Math.abs(c.diff_ms)>5000?', clock corrected)':', within 5 s)');
}
setInterval(tickClock,1000);

refresh(); setInterval(refresh,2000);
</script>
)html");
  h += pageEnd();
  server.send(200, "text/html", h);
}

/** JSON for the home page: telemetry + connection status. */
void handleApiData() {
  JsonDocument doc;
  Telemetry::fill(doc);

  const SensorReading& r = Sensor::latest();
  doc["reading_ts"]    = r.timestampMs / 1000;
  doc["next_record_s"] = RecordTimer::secondsUntilNext();   // changes when a new reading arrives
  if (r.valid) doc["reading_age_s"] = (millis() - r.timestampMs) / 1000;
  else         doc["reading_age_s"] = nullptr;

  // Device clock for the Monitor page
  JsonObject clk = doc["clock"].to<JsonObject>();
  clk["synced"]     = TimeSync::isSynced();
  clk["tz_name"]    = LOCAL_TZ_NAME;          // the page shows times in this zone
  clk["tz_offset"]  = LOCAL_UTC_OFFSET_MIN;   // minutes east of UTC
  if (TimeSync::isSynced()) clk["now_ms"] = TimeSync::nowMs();   // ms since 1970 UTC
  const int32_t sinceMsg = TimeSync::secondsSinceLastMessage();
  if (sinceMsg >= 0) {
    clk["last_msg_s"] = sinceMsg;                       // age of last server time
    clk["diff_ms"]    = TimeSync::lastDifferenceMs();   // server minus device
  }

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssid"]      = config.staSsid;
  wifi["connected"] = WifiMgr::staConnected();
  wifi["ip"]        = WifiMgr::staIp();
  wifi["ap_ssid"]   = config.apSsid;
  wifi["ap_ip"]     = WifiMgr::apIp();
  wifi["ap_active"] = WifiMgr::apIsActive();
  wifi["mdns"]      = WifiMgr::mdnsUrl();
  wifi["ip_mode"]   = config.staticIp ? "static" : "DHCP";
  doc["mqtt"]       = MqttMgr::stateText();

  // Sensor wiring for the Status table
  JsonObject sensor = doc["sensor"].to<JsonObject>();
  sensor["present"] = Sensor::isPresent();
  sensor["sda"]     = ConfigStore::i2cSdaPin();
  sensor["scl"]     = ConfigStore::i2cSclPin();

  // CPU and memory usage for the Status table
  SystemStats::fill(doc["system"].to<JsonObject>());

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// ================================================================
// Page: Device configuration
// ================================================================

void handleDevicePage() {
  String h = pageStart("Device Configuration");
  h += messageBanner();
  if (config.adminPassword == DEFAULT_ADMIN_PASSWORD) {
    h += F("<div class='msg err'>You are still using the default admin password. "
           "Please change it under <a href='#adminpw'>Admin Password</a> below.</div>");
  }

  // ---- Device ID (mDNS name) ----
  h += F("<div class='card'><h2>Network Name (mDNS)</h2><p>Open this device at: <b><a href='");
  h += WifiMgr::mdnsUrl();
  h += F("'>");
  h += WifiMgr::mdnsUrl();
  h += F("</a></b></p><form method='POST' action='/save/id'>"
         "<label>Device ID</label><input name='device_id' maxlength='32' value='");
  h += htmlEscape(config.deviceId);
  h += F("'><p class='hint'>Lowercase letters a-z, digits and '-' (spaces and '_' become '-'). "
         "Used as http://<i>device-id</i>.local and as the host name on your router. "
         "Leave empty for the default (<i>");
  h += ConfigStore::defaultDeviceId();
  h += F("</i>). Works on Windows 10+, macOS, iOS and Linux; some Android phones do not "
         "support .local names. The device restarts after saving.</p>"
         "<button class='btn' type='submit'>Save Device ID</button></form></div>");

  // ---- Access Point ----
  h += F("<div class='card'><h2>Access Point</h2><p>Status: <b>");
  if (WifiMgr::apIsActive()) h += "On (" + WifiMgr::apIp() + ")";
  else                       h += F("Off (auto-off: Wi-Fi network connected)");
  h += F("</b></p><form method='POST' action='/save/ap'>"
         "<label>AP name (SSID)</label><input value='");
  h += htmlEscape(config.apSsid);
  h += F("' disabled><p class='hint'>Always the device MAC address.</p>"
         "<label>AP password</label>"
         "<input name='ap_pass' type='password' maxlength='63' placeholder='Leave blank to keep current'>"
         "<p class='hint'>8-63 characters. The device restarts if the password is changed.</p>"
         "<label>Disable AP 5 min after boot (only when the Wi-Fi network is connected)</label>"
         "<select name='ap_auto_off'><option value='1'");
  if (config.apAutoOff) h += F(" selected");
  h += F(">Yes</option><option value='0'");
  if (!config.apAutoOff) h += F(" selected");
  h += F(">No, keep AP + Wi-Fi</option></select>"
         "<p class='hint'>The AP comes back by itself if the Wi-Fi connection is down for 60 s.</p>"
         "<button class='btn' type='submit'>Save AP</button></form></div>");

  // ---- Station Wi-Fi ----
  h += F("<div class='card'><h2>Wi-Fi Network (Station)</h2><p>Status: <b>");
  if (config.staSsid.isEmpty())        h += F("Not configured");
  else if (WifiMgr::staConnected())    h += "Connected to " + htmlEscape(config.staSsid) + " (" + WifiMgr::staIp() + ")";
  else                                 h += "Not connected (" + htmlEscape(config.staSsid) + ")";
  h += F("</b></p><button class='btn grey' type='button' onclick='scan()'>Scan for networks</button>"
         "<div id='nets' class='hint'></div>"
         "<form method='POST' action='/save/wifi'>"
         "<label>Network name (SSID)</label><input id='sta_ssid' name='sta_ssid' maxlength='32' required value='");
  h += htmlEscape(config.staSsid);
  h += F("'><label>Password</label>"
         "<input id='sta_pass' name='sta_pass' type='password' maxlength='63' placeholder='Leave blank to keep current (same network)'>"
         "<button class='btn' type='submit'>Save &amp; Connect</button></form>"
         "<form method='POST' action='/save/wifi' onsubmit=\"return confirm('Forget the saved Wi-Fi network?')\">"
         "<input type='hidden' name='forget' value='1'>"
         "<button class='btn red' type='submit'>Forget network</button></form></div>");

  // ---- IP address (station) ----
  {
    JsonDocument cur;
    WifiMgr::fillIpInfo(cur.to<JsonObject>());
    String curJson;
    serializeJson(cur, curJson);

    h += F("<div class='card'><h2>IP Address (Wi-Fi network)</h2><p>Current: <b>");
    if (cur["ip"].as<String>().isEmpty()) {
      h += F("not connected");
    } else {
      h += String(config.staticIp ? "Static" : "DHCP") + " &middot; IP " + cur["ip"].as<String>() +
           " &middot; mask " + cur["mask"].as<String>() + " &middot; gateway " + cur["gw"].as<String>() +
           " &middot; DNS " + cur["dns1"].as<String>();
    }
    h += F("</b></p><form method='POST' action='/save/ip' onsubmit='return ipSubmit(this)'>"
           "<label>IP addressing</label><select name='ip_mode' id='ip_mode' onchange='ipShow()'>"
           "<option value='dhcp'");
    if (!config.staticIp) h += F(" selected");
    h += F(">DHCP (automatic)</option><option value='static'");
    if (config.staticIp) h += F(" selected");
    h += F(">Static</option></select><div id='ip_static'>"
           "<button type='button' class='btn grey' id='ip_copy' onclick='ipCopy()'>Copy current settings</button>"
           "<div class='row'><div><label>IP address</label><input name='ip_addr' placeholder='192.168.1.50' inputmode='decimal' value='");
    h += htmlEscape(config.ipAddr);
    h += F("'></div><div><label>Subnet mask</label><input name='ip_mask' placeholder='255.255.255.0' inputmode='decimal' value='");
    h += htmlEscape(config.ipMask);
    h += F("'></div></div><div class='row'><div><label>Gateway</label><input name='ip_gw' placeholder='192.168.1.1' inputmode='decimal' value='");
    h += htmlEscape(config.ipGateway);
    h += F("'></div><div></div></div><div class='row'><div><label>DNS 1 (blank = gateway)</label><input name='ip_dns1' placeholder='192.168.1.1' inputmode='decimal' value='");
    h += htmlEscape(config.ipDns1);
    h += F("'></div><div><label>DNS 2 (optional)</label><input name='ip_dns2' placeholder='8.8.8.8' inputmode='decimal' value='");
    h += htmlEscape(config.ipDns2);
    h += F("'></div></div><p class='hint'>Pick an address outside your router's DHCP range "
           "(or reserve it in the router). <i>Copy current settings</i> fills in what DHCP assigned, "
           "so you usually only change the IP. If the device can't be reached afterwards, "
           "connect to its own Wi-Fi (SSID = MAC) at http://192.168.4.1 within 5 minutes of "
           "power-up and switch back to DHCP.</p></div>"
           "<p id='ip_err' class='msg err' style='display:none'></p>"
           "<p class='hint'>The device restarts after saving.</p>"
           "<button class='btn' type='submit'>Save IP Settings</button></form></div>");

    // Page script: show/hide the static fields, copy, and the same checks
    // the device makes (so mistakes show before the restart)
    h += F("<script>var IPCUR=");
    h += curJson;
    h += F(R"html(;
function ipShow(){var st=document.getElementById('ip_mode').value==='static';
 document.getElementById('ip_static').style.display=st?'':'none';
 document.getElementById('ip_copy').style.display=st&&IPCUR.ip?'':'none';}
function ipCopy(){var f=document.getElementById('ip_mode').form;
 f.ip_addr.value=IPCUR.ip||'';f.ip_mask.value=IPCUR.mask||'';f.ip_gw.value=IPCUR.gw||'';
 f.ip_dns1.value=IPCUR.dns1||'';f.ip_dns2.value=IPCUR.dns2||'';}
function ipNum(v){var m=String(v).trim().match(/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/);
 if(!m||m.slice(1).some(function(x){return +x>255;}))return null;
 return ((+m[1]<<24)>>>0)+(+m[2]<<16)+(+m[3]<<8)+(+m[4]);}
function ipCheck(f){
 if(f.ip_mode.value!=='static')return '';
 var i=ipNum(f.ip_addr.value),m=ipNum(f.ip_mask.value),g=ipNum(f.ip_gw.value);
 if(i===null)return 'The IP address is not valid (e.g. 192.168.1.50).';
 if(m===null)return 'The subnet mask is not valid (e.g. 255.255.255.0).';
 if(g===null)return 'The gateway is not valid (e.g. 192.168.1.1).';
 if(f.ip_dns1.value.trim()&&ipNum(f.ip_dns1.value)===null)return 'DNS 1 is not valid.';
 if(f.ip_dns2.value.trim()&&ipNum(f.ip_dns2.value)===null)return 'DNS 2 is not valid.';
 var inv=(~m)>>>0;
 if(!m||((inv&(inv+1))>>>0)!==0||inv<3)return 'The subnet mask is not valid (e.g. 255.255.255.0).';
 if(((i&m)>>>0)!==((g&m)>>>0))return 'The gateway is not in the same subnet as the IP address.';
 if(((i&inv)>>>0)===0||((i&inv)>>>0)===inv)return 'The IP address is the network or broadcast address of the subnet.';
 if(((g&inv)>>>0)===0||((g&inv)>>>0)===inv)return 'The gateway is the network or broadcast address of the subnet.';
 if(i===g)return 'The IP address and the gateway must be different.';
 var a=i>>>24;if(a===0||a===127||a>=224)return 'The IP address is not usable.';
 return '';}
function ipSubmit(f){var e=ipCheck(f),b=document.getElementById('ip_err');
 b.textContent=e?'Static IP: '+e:'';b.style.display=e?'block':'none';return !e;}
ipShow();
</script>)html");
  }

  // ---- MQTT ----
  h += F("<div class='card'><h2>MQTT Server</h2><p>Status: <b>");
  h += MqttMgr::stateText();
  h += F("</b></p><form method='POST' action='/save/mqtt'>"
         "<div class='row'><div><label>Server address</label><input name='mq_host' maxlength='127' placeholder='e.g. 192.168.1.10 or broker.example.com' value='");
  h += htmlEscape(config.mqttHost);
  h += F("'></div><div style='flex:0 0 110px'><label>Port</label><input name='mq_port' type='number' min='1' max='65535' value='");
  h += String(config.mqttPort);
  h += F("'></div></div><label>Username</label><input name='mq_user' maxlength='63' value='");
  h += htmlEscape(config.mqttUser);
  h += F("'><label>Password</label><input name='mq_pass' type='password' maxlength='63' placeholder='Leave blank to keep current'>"
         "<label><input type='checkbox' name='mq_clear' value='1'> Clear stored password</label>"
         "<label>Base topic</label><input name='mq_topic' maxlength='100' required value='");
  h += htmlEscape(config.mqttTopic);
  h += F("'><p class='hint'>Readings are published to <i>&lt;base topic&gt;/data</i>, online/offline "
         "to <i>&lt;base topic&gt;/status</i>. Leave the server empty to disable MQTT.</p>"
         "<button class='btn' type='submit'>Save MQTT</button></form></div>");

  // ---- Sensor wiring (I2C pins) ----
  h += F("<div class='card'><h2>Sensor Wiring (I2C pins)</h2>"
         "<p>Currently: <b>SDA = GPIO");
  h += String(ConfigStore::i2cSdaPin());
  h += F(", SCL = GPIO");
  h += String(ConfigStore::i2cSclPin());
  h += F("</b></p><form method='POST' action='/save/i2c'>"
         "<label><input type='radio' name='i2c' value='std'");
  if (!config.i2cAltPins) h += F(" checked");
  // The standard pins depend on the chip (see config.h)
  h += "> Standard: SDA = GPIO" + String(I2C_SDA_PIN) + ", SCL = GPIO" + String(I2C_SCL_PIN);
  h += ALT_PINS_HAVE_CAVEATS ? F(" (recommended)</label>") : F("</label>");
  h += F("<label><input type='radio' name='i2c' value='alt'");
  if (config.i2cAltPins) h += F(" checked");
  h += F("> Alternative: SDA = GPIO1, SCL = GPIO2</label>");
#if ALT_PINS_HAVE_CAVEATS
  h += F("<p class='hint'><b>Alternative wiring notes (ESP32):</b> GPIO1 is the Serial TX pin, so the "
         "Serial Monitor goes silent once the sensor starts. GPIO2 is a boot pin: if uploading "
         "fails, unplug the sensor wire from GPIO2 while uploading. On boards with an LED on "
         "GPIO2, the LED may glow and readings may be unreliable.</p>");
#else
  h += F("<p class='hint'>On the " CHIP_FAMILY ", both wirings use ordinary pins; choose the "
         "one that suits your board.</p>");
#endif
  h += F("<p class='hint'>Chip: " CHIP_FAMILY ". The device restarts after saving.</p>"
         "<button class='btn' type='submit'>Save Wiring</button></form></div>");

  // ---- Admin password ----
  h += F("<div class='card' id='adminpw'><h2>Admin Password</h2>"
         "<p class='hint'>Protects the Device Configuration and Program Settings pages. "
         "The Monitor page stays open to everyone.</p>"
         "<form method='POST' action='/save/password'>"
         "<label>Current password</label><input name='pw_cur' type='password' required autocomplete='current-password'>"
         "<div class='row'><div><label>New password</label>"
         "<input name='pw_new' type='password' minlength='6' maxlength='32' required autocomplete='new-password'></div>"
         "<div><label>Confirm new password</label>"
         "<input name='pw_new2' type='password' minlength='6' maxlength='32' required autocomplete='new-password'></div></div>"
         "<p class='hint'>6 to 32 characters.</p>"
         "<button class='btn' type='submit'>Change Password</button></form></div>");

  // ---- System ----
  h += F("<div class='card'><h2>System</h2>"
         "<form method='POST' action='/restart' style='display:inline'>"
         "<button class='btn grey' type='submit'>Restart</button></form>"
         "<form method='POST' action='/factory-reset' style='display:inline' "
         "onsubmit=\"return confirm('Erase ALL settings and restart?')\">"
         "<button class='btn red' type='submit'>Factory reset</button></form>"
         "<p class='hint'>Factory reset erases all settings, including the admin password "
         "(back to the default). It is also possible by holding the BOOT button for 5 seconds.</p></div>"
         "<a class='btn' href='/'>&larr; Back to Monitor</a>");
  h += logoutButton();

  // ---- Scan script ----
  h += F(R"html(
<script>
function esc(s){var d=document.createElement('div');d.textContent=s;return d.innerHTML;}
function pick(ssid){document.getElementById('sta_ssid').value=ssid;document.getElementById('sta_pass').focus();}
function poll(){
 fetch('/api/scan').then(function(r){
  if(r.status==401){location='/login?next=/device';throw 0;}   // session expired
  return r.json();}).then(function(d){
  var box=document.getElementById('nets');
  if(d.status==='scanning'){setTimeout(poll,1000);return;}
  if(d.status!=='done'||!d.networks.length){box.textContent='No networks found.';return;}
  box.innerHTML='';
  d.networks.forEach(function(n){
   var el=document.createElement('div');
   el.innerHTML=esc(n.ssid)+' &nbsp; <small>'+n.rssi+' dBm'+(n.secure?' &#128274;':'')+'</small>';
   el.onclick=function(){pick(n.ssid);};
   box.appendChild(el);
  });
 }).catch(function(){setTimeout(poll,1500);});
}
function scan(){
 document.getElementById('nets').textContent='Scanning...';
 fetch('/api/scan?start=1').then(function(){setTimeout(poll,1500);});
}
</script>
)html");
  h += pageEnd();
  server.send(200, "text/html", h);
}

void handleApiScan() {
  if (server.hasArg("start")) WifiMgr::startScan();
  server.send(200, "application/json", WifiMgr::scanResultsJson());
}

void handleSaveIp() {
  const bool staticIp = server.arg("ip_mode") == "static";
  String ip = server.arg("ip_addr"), mask = server.arg("ip_mask"), gw = server.arg("ip_gw"),
         d1 = server.arg("ip_dns1"),  d2 = server.arg("ip_dns2");
  ip.trim(); mask.trim(); gw.trim(); d1.trim(); d2.trim();

  if (staticIp) {
    const char* err = WifiMgr::checkStaticIp(ip, mask, gw, d1, d2);
    if (err) return redirect("/device", err);
    config.ipAddr = ip; config.ipMask = mask; config.ipGateway = gw;
    config.ipDns1 = d1; config.ipDns2 = d2;
  }
  // Switching to DHCP keeps the last static values, ready for next time
  config.staticIp = staticIp;
  ConfigStore::save();

  Serial.printf("[WEB] IP settings changed (%s) - restarting\n", staticIp ? "static" : "DHCP");
  redirect("/device", "ip_saved");
  scheduleRestart();   // the new addressing is applied when Wi-Fi starts
}

void handleSaveId() {
  const String id = ConfigStore::sanitizeDeviceId(server.arg("device_id"));
  if (id == config.deviceId) return redirect("/device");   // nothing changed

  config.deviceId = id;
  ConfigStore::save();
  Serial.printf("[WEB] Device ID changed to '%s' - restarting\n", id.c_str());
  redirect("/device", "id_saved");
  scheduleRestart();   // the DHCP host name is set at start-up
}

void handleSaveAp() {
  const String pass = server.arg("ap_pass");
  if (!pass.isEmpty() && (pass.length() < 8 || pass.length() > 63))
    return redirect("/device", "err_ap_pass");

  // The AP window logic in WifiMgr::loop() applies this immediately
  config.apAutoOff = server.arg("ap_auto_off") == "1";

  const bool passChanged = !pass.isEmpty() && pass != config.apPassword;
  if (passChanged) config.apPassword = pass;   // blank = keep current
  ConfigStore::save();

  if (passChanged) {
    redirect("/device", "ap_saved");
    scheduleRestart();                         // the AP restarts with the new password
  } else {
    redirect("/device", "ap_settings_saved");
  }
}

void handleSaveWifi() {
  // "Forget network" button
  if (server.hasArg("forget")) {
    config.staSsid     = "";
    config.staPassword = "";
    ConfigStore::save();
    WifiMgr::requestStaReconnect();
    return redirect("/device", "wifi_forgotten");
  }

  String ssid = server.arg("sta_ssid");
  ssid.trim();
  const String pass = server.arg("sta_pass");

  if (ssid.isEmpty() || ssid.length() > 32) return redirect("/device", "err_sta_ssid");

  // Blank password keeps the stored one only when the network is unchanged;
  // for a different network a blank password means "open network".
  if (ssid != config.staSsid || !pass.isEmpty()) config.staPassword = pass;
  config.staSsid = ssid;
  ConfigStore::save();

  WifiMgr::requestStaReconnect();
  redirect("/device", "wifi_saved");
}

void handleSaveMqtt() {
  String host = server.arg("mq_host");
  host.trim();
  String topic = server.arg("mq_topic");
  topic.trim();
  while (topic.endsWith("/")) topic.remove(topic.length() - 1);

  uint32_t port = 0;
  if (!parseUIntArg("mq_port", port) || port < 1 || port > 65535)
    return redirect("/device", "err_mqtt_port");
  if (topic.isEmpty() || topic.indexOf('+') >= 0 || topic.indexOf('#') >= 0)
    return redirect("/device", "err_mqtt_topic");

  config.mqttHost  = host;
  config.mqttPort  = (uint16_t)port;
  config.mqttUser  = server.arg("mq_user");
  config.mqttTopic = topic;
  if (server.hasArg("mq_clear"))           config.mqttPassword = "";
  else if (!server.arg("mq_pass").isEmpty()) config.mqttPassword = server.arg("mq_pass");
  ConfigStore::save();

  MqttMgr::reconfigure();
  redirect("/device", "mqtt_saved");
}

void handleRestart() {
  redirect("/device", "restarting");
  scheduleRestart();
}

void handleFactoryReset() {
  ConfigStore::factoryReset();
  server.send(200, "text/html",
              pageStart("Factory Reset") +
              F("<div class='msg'>All settings erased. The device is restarting with "
                "default settings; reconnect to its default Access Point.</div>") +
              pageEnd());
  scheduleRestart();
}

// ================================================================
// Login / logout / password change
// ================================================================

void handleLoginPage() {
  if (isLoggedIn()) return redirect(safeNextPage(server.arg("next")));

  String h = pageStart("Login");
  const String err = server.arg("err");
  const uint32_t lockSec = Auth::lockoutRemainingSec();
  if (lockSec > 0) {
    h += "<div class='msg err'>Too many wrong passwords. Try again in " + String(lockSec) + " seconds.</div>";
  } else if (err == "wrong") {
    h += F("<div class='msg err'>Wrong password.</div>");
  } else if (err == "" && server.hasArg("out")) {
    h += F("<div class='msg'>You have been logged out.</div>");
  }

  h += F("<div class='card'><h2>Login required</h2>"
         "<p>Enter the admin password to open the configuration pages.</p>"
         "<form method='POST' action='/login'>"
         "<input type='hidden' name='next' value='");
  h += htmlEscape(safeNextPage(server.arg("next")));
  h += F("'><label>Password</label>"
         "<input name='password' type='password' required autofocus autocomplete='current-password'>"
         "<button class='btn' type='submit'>Log in</button></form></div>"
         "<a class='btn grey' href='/'>&larr; Back to Monitor</a>");
  h += pageEnd();
  server.send(200, "text/html", h);
}

void handleLogin() {
  const String next = safeNextPage(server.arg("next"));
  String token;

  switch (Auth::login(server.arg("password"), token)) {
    case Auth::LoginResult::Ok:
      // HttpOnly: scripts cannot read the cookie.
      // SameSite=Strict: other web sites cannot submit forms with it.
      server.sendHeader("Set-Cookie", String(SESSION_COOKIE) + "=" + token +
                        "; Path=/; HttpOnly; SameSite=Strict");
      return redirect(next);
    case Auth::LoginResult::LockedOut:
      server.sendHeader("Location", "/login?err=locked&next=" + next);
      break;
    default:
      server.sendHeader("Location", "/login?err=wrong&next=" + next);
      break;
  }
  server.send(303, "text/plain", "");
}

void handleLogout() {
  Auth::logout(sessionTokenFromRequest());
  server.sendHeader("Set-Cookie", String(SESSION_COOKIE) + "=; Path=/; Max-Age=0");
  server.sendHeader("Location", "/login?out=1");
  server.send(303, "text/plain", "");
}

void handleSaveI2c() {
  const String choice = server.arg("i2c");
  if (choice != "std" && choice != "alt") return redirect("/device");

  const bool alt = (choice == "alt");
  if (alt == config.i2cAltPins) return redirect("/device");   // nothing changed

  config.i2cAltPins = alt;
  ConfigStore::save();
  Serial.printf("[WEB] I2C wiring changed to SDA=GPIO%d, SCL=GPIO%d - restarting\n",
                ConfigStore::i2cSdaPin(), ConfigStore::i2cSclPin());
  redirect("/device", "i2c_saved");
  scheduleRestart();   // the I2C bus is set up once at start-up
}

void handleSavePassword() {
  const String current = server.arg("pw_cur");
  const String newPw   = server.arg("pw_new");
  const String confirm = server.arg("pw_new2");

  if (!Auth::checkPassword(current))   return redirect("/device", "err_pw_current");
  if (newPw.length() < MIN_ADMIN_PASSWORD_LEN || newPw.length() > MAX_ADMIN_PASSWORD_LEN)
                                       return redirect("/device", "err_pw_len");
  if (newPw != confirm)                return redirect("/device", "err_pw_match");

  config.adminPassword = newPw;
  ConfigStore::save();

  // Anyone else logged in with the old password has to log in again
  Auth::logoutOthers(sessionTokenFromRequest());
  Serial.println("[AUTH] Admin password changed");
  redirect("/device", "pw_saved");
}

// ================================================================
// Page: Program settings
// ================================================================

void handleSettingsPage() {
  String h = pageStart("Program Settings");
  h += messageBanner();
  h += F("<div class='card'><h2>Sensor &amp; Limits</h2><form method='POST' action='/save/settings'>"
         "<label>Sensor name</label>"
         "<input name='name' maxlength='32' placeholder='e.g. Freezer 1, Warehouse Sensor A' value='");
  h += htmlEscape(config.sensorName);
  h += F("'><p class='hint'>A friendly name to identify this sensor. Shown on every page and "
         "included in the MQTT data as <i>name</i>.</p>"
         "<label>Sensor location</label>"
         "<input name='location' maxlength='64' placeholder='e.g. Server room 2, Rack A' value='");
  h += htmlEscape(config.location);
  h += F("'><p class='hint'>Shown on every page and included in the MQTT data as <i>location</i>.</p>"
         "<div class='row'><div><label>Temperature lower limit (&deg;C)</label>"
         "<input name='t_low' type='number' step='0.1' required value='");
  h += String(config.tempLow, 1);
  h += F("'></div><div><label>Temperature upper limit (&deg;C)</label>"
         "<input name='t_high' type='number' step='0.1' required value='");
  h += String(config.tempHigh, 1);
  h += F("'></div></div><div class='row'><div><label>Humidity lower limit (%)</label>"
         "<input name='h_low' type='number' step='0.1' min='0' max='100' required value='");
  h += String(config.humLow, 1);
  h += F("'></div><div><label>Humidity upper limit (%)</label>"
         "<input name='h_high' type='number' step='0.1' min='0' max='100' required value='");
  h += String(config.humHigh, 1);
  h += F("'></div></div><label>Read interval (seconds)</label>"
         "<input name='interval' type='number' min='1' max='86400' required value='");
  h += String(config.readIntervalSec);
  h += F("'><p class='hint'>How often the sensor is read and the reading is sent to the "
         "server for display.</p>"
         "<label>Record interval (minutes)</label>"
         "<input name='rec_interval' type='number' min='1' max='1440' required value='");
  h += String(config.recordIntervalMin);
  h += F("'><p class='hint'>Once per record interval, a reading is marked <i>record: true</i> "
         "so the server saves it to the database. Other readings are only displayed. "
         "When the clock is set, records are taken exactly on the minute, counted from "
         "midnight (every 5 minutes: 16:00:00, 16:05:00, 16:10:00 ...). When the clock "
         "is not set, a record is sent every interval counted from power-up.</p>");
  h += F("<p class='hint'>Readings outside the limits are flagged as LOW / HIGH on the "
         "web page and in the MQTT payload.</p>"
         "<button class='btn' type='submit'>Save Settings</button></form></div>"
         "<a class='btn' href='/'>&larr; Back to Monitor</a>");
  h += logoutButton();
  h += pageEnd();
  server.send(200, "text/html", h);
}

void handleSaveSettings() {
  float tLow, tHigh, hLow, hHigh;
  uint32_t interval, recInterval;

  if (!parseFloatArg("t_low", tLow) || !parseFloatArg("t_high", tHigh) ||
      !parseFloatArg("h_low", hLow) || !parseFloatArg("h_high", hHigh) ||
      !parseUIntArg("interval", interval) || !parseUIntArg("rec_interval", recInterval)) {
    return redirect("/settings", "err_number");
  }
  String location = server.arg("location");
  location.trim();
  if (location.length() > MAX_LOCATION_LEN)            return redirect("/settings", "err_location");
  String name = server.arg("name");
  name.trim();
  if (name.length() > MAX_SENSOR_NAME_LEN)             return redirect("/settings", "err_name");
  if (tLow >= tHigh)                                    return redirect("/settings", "err_temp");
  if (hLow < 0 || hHigh > 100 || hLow >= hHigh)         return redirect("/settings", "err_hum");
  if (interval < MIN_READ_INTERVAL_S || interval > MAX_READ_INTERVAL_S)
                                                        return redirect("/settings", "err_interval");
  if (recInterval < MIN_RECORD_INTERVAL_MIN || recInterval > MAX_RECORD_INTERVAL_MIN)
                                                        return redirect("/settings", "err_record");

  config.sensorName      = name;
  config.location        = location;
  config.tempLow         = tLow;
  config.tempHigh        = tHigh;
  config.humLow          = hLow;
  config.humHigh         = hHigh;
  config.readIntervalSec   = interval;
  config.recordIntervalMin = recInterval;
  ConfigStore::save();

  WifiMgr::refreshMdns();  // name / location are announced in mDNS
  settingsChanged = true;  // the main loop restarts its read timer
  redirect("/settings", "settings_saved");
}

}  // namespace

// ================================================================
// Public interface
// ================================================================
namespace WebUi {

void begin() {
  server.on("/",              HTTP_GET,  handleRoot);
  server.on("/logo.png",      HTTP_GET,  handleLogo);
  server.on("/favicon.ico",   HTTP_GET,  handleLogo);   // browsers that ask directly
  server.on("/api/data",      HTTP_GET,  handleApiData);
  server.on("/api/scan",      HTTP_GET,  protectApi(handleApiScan));
  server.on("/api/history",   HTTP_GET,  []() {
    server.send(200, "application/json", History::toJson());
  });

  // Login / logout (open to everyone)
  server.on("/login",         HTTP_GET,  handleLoginPage);
  server.on("/login",         HTTP_POST, handleLogin);
  server.on("/logout",        HTTP_POST, handleLogout);

  // Password-protected: Device Configuration
  server.on("/device",        HTTP_GET,  protectPage(handleDevicePage,   "/device"));
  server.on("/save/ap",       HTTP_POST, protectPage(handleSaveAp,       "/device"));
  server.on("/save/wifi",     HTTP_POST, protectPage(handleSaveWifi,     "/device"));
  server.on("/save/mqtt",     HTTP_POST, protectPage(handleSaveMqtt,     "/device"));
  server.on("/save/password", HTTP_POST, protectPage(handleSavePassword, "/device"));
  server.on("/save/i2c",      HTTP_POST, protectPage(handleSaveI2c,      "/device"));
  server.on("/save/id",       HTTP_POST, protectPage(handleSaveId,       "/device"));
  server.on("/save/ip",       HTTP_POST, protectPage(handleSaveIp,       "/device"));
  server.on("/restart",       HTTP_POST, protectPage(handleRestart,      "/device"));
  server.on("/factory-reset", HTTP_POST, protectPage(handleFactoryReset, "/device"));

  // Password-protected: Program Settings
  server.on("/settings",      HTTP_GET,  protectPage(handleSettingsPage, "/settings"));
  server.on("/save/settings", HTTP_POST, protectPage(handleSaveSettings, "/settings"));

  // Anything else goes to the home page
  server.onNotFound([]() { redirect("/"); });

  // The server only keeps request headers it was told about: we need the
  // Cookie header for the login session
  const char* headerKeys[] = {"Cookie"};
  server.collectHeaders(headerKeys, 1);

  server.begin();
  Serial.println("[WEB] Server started on port 80");
}

void loop() {
  server.handleClient();

  if (restartPending && (int32_t)(millis() - restartAtMs) >= 0) {
    Serial.println("[SYSTEM] Restarting...");
    delay(100);
    ESP.restart();
  }
}

bool takeSettingsChanged() {
  const bool changed = settingsChanged;
  settingsChanged = false;
  return changed;
}

}  // namespace WebUi
