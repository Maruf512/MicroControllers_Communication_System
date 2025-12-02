#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <SoftwareSerial.h>
#include <map>

#define EEPROM_SIZE 256
SoftwareSerial picoSerial(D5, D6); // RX, TX for Pico

ESP8266WebServer server(80);
WebSocketsServer webSocket(81);

String wifi_ssid, wifi_pass;
std::map<String, unsigned long> lastSeen;
int stmCount=0, picoCount=0;

// ---------- EEPROM Helpers ----------
void EEPROM_writeString(int addr, const String &str) {
  int len = str.length();
  if(len > 128) len = 128;
  EEPROM.write(addr, len); // store length
  for (int i = 0; i < len; i++) {
    EEPROM.write(addr + 1 + i, str[i]);
  }
  EEPROM.commit();
}

String EEPROM_readString(int addr) {
  int len = EEPROM.read(addr);
  if(len > 128) len = 128;
  char buf[129];
  for (int i = 0; i < len; i++) {
    buf[i] = EEPROM.read(addr + 1 + i);
  }
  buf[len] = 0;
  return String(buf);
}

// ---------- JSON / WebSocket Helpers ----------
void pushWS(String src, String msg, String color, int prio) {
  StaticJsonDocument<256> d;
  d["src"]=src; d["msg"]=msg; d["color"]=color; d["prio"]=prio; d["ts"]=millis()/1000;
  String out; serializeJson(d,out);
  webSocket.broadcastTXT(out);
}

void parseJSON(Stream &s, String name, String color) {
  while (s.available()) {
    String line = s.readStringUntil('\n');
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc,line)) return;
    if (doc["proto"] != "v1") return;
    int prio = doc["priority"] | 1;
    String msg = doc["msg"];
    lastSeen[name] = millis();
    if(name=="STM32") stmCount++;
    if(name=="PICO") picoCount++;
    pushWS(name,msg,color,prio);
  }
}

// ---------- WiFi Setup Page ----------
void wifiSetupPage() {
  String page = R"====(
  <html><body>
  <h3>WiFi Setup</h3>
  <form action="/savewifi">
    SSID:<br><input name="s"><br>
    Password:<br><input name="p" type="password"><br><br>
    <input type="submit" value="Save">
  </form>
  </body></html>
  )====";
  server.send(200,"text/html",page);
}

void saveWifi() {
  String s = server.arg("s");
  String p = server.arg("p");
  EEPROM_writeString(0, s);
  EEPROM_writeString(64, p);
  server.send(200,"text/html","Saved. Rebooting...");
  delay(1000);
  ESP.restart();
}

// ---------- Web Pages ----------
void pageRoot() {
String pg = R"====(
<!doctype html><html>
<head>
<style>
:root {--bg:#000;--fg:#ccc;}
.light {--bg:white;--fg:black;}
body{background:var(--bg);color:var(--fg);font-family:monospace}
#term{height:70vh;overflow:auto;border:1px solid #555;padding:6px}
.badge{padding:2px 6px;margin-left:5px;border-radius:4px;font-size:11px}
.p1{background:#4caf50}.p2{background:#8bc34a}.p3{background:#ffeb3b;color:black}
.p4{background:#ff9800}.p5{background:#f44336}
</style>
</head>
<body>
<h3>Live Terminal</h3>
<button onclick="toggleTheme()">Toggle Theme</button>
<button onclick="location.href='/graph'">Graph</button>
<div id="status"></div>
<div id="term"></div>

<script>
let root=document.documentElement, dark=true;
function toggleTheme(){dark=!dark; root.className=dark?"":"light";}
let ws;
function connectWS(){
 ws = new WebSocket("ws://" + location.hostname + ":81/");
 ws.onmessage = e=>{
  let d=JSON.parse(e.data);
  let div=document.createElement("div");
  let t=new Date(d.ts*1000).toLocaleTimeString();
  div.innerHTML = "["+t+"] ["+d.src+"] "+
    d.msg + "<span class='badge p"+d.prio+"'>P"+d.prio+"</span>";
  term.appendChild(div);
  term.scrollTop=1e6;
 };
 ws.onclose=()=>setTimeout(connectWS,2000);
}
connectWS();

setInterval(()=>{
 fetch('/status').then(r=>r.json()).then(j=>{
  status.textContent =
   "STM32 " + (j.STM32?"✅":"❌") +
   "   PICO " + (j.PICO?"✅":"❌");
 });
},2000);
</script>
</body></html>
)====";
server.send(200,"text/html",pg);
}

void pageGraph() {
String pg = R"====(
<html><body>
<h3>Message Count</h3>
<canvas id="c"></canvas>
<script>
function load(){
 fetch('/count').then(r=>r.json()).then(d=>{
  let c=document.getElementById("c"); c.width=400; c.height=200;
  let g=c.getContext("2d"); g.clearRect(0,0,400,200);
  let max=Math.max(d.STM32,d.PICO,1);
  g.fillText("STM32",60,180); g.fillRect(50,160-(d.STM32/max)*140,40,(d.STM32/max)*140);
  g.fillText("PICO",160,180); g.fillRect(150,160-(d.PICO/max)*140,40,(d.PICO/max)*140);
 });
}
setInterval(load,2000); load();
</script>
</body></html>
)====";
server.send(200,"text/html",pg);
}

// ---------- API ----------
void handleStatus() {
  StaticJsonDocument<64> d;
  d["STM32"] = millis()-lastSeen["STM32"] < 15000;
  d["PICO"]  = millis()-lastSeen["PICO"]  < 15000;
  String out; serializeJson(d,out);
  server.send(200,"application/json",out);
}

void handleCount(){
  StaticJsonDocument<64> d;
  d["STM32"]=stmCount;
  d["PICO"]=picoCount;
  String o; serializeJson(d,o);
  server.send(200,"application/json",o);
}

// ---------- SETUP ----------
void setup() {
  Serial.begin(9600);
  picoSerial.begin(9600);
  EEPROM.begin(128);

  wifi_ssid = EEPROM_readString(0);
  wifi_pass = EEPROM_readString(64);

  // If no SSID stored, start AP for setup
  if (wifi_ssid.length() < 2) {
    WiFi.softAP("ESP-SETUP","12345678");
    server.on("/setup", wifiSetupPage);
    server.on("/savewifi", saveWifi);
    server.begin();
    Serial.println("Connect to WiFi ESP-SETUP to configure network");
    return; // stop here until setup done
  }

  // Connect to saved WiFi
  WiFi.begin(wifi_ssid.c_str(), wifi_pass.c_str());
  while(WiFi.status()!=WL_CONNECTED) delay(500);
  Serial.print("Connected, IP: "); Serial.println(WiFi.localIP());

  // Register main pages
  server.on("/", pageRoot);
  server.on("/status", handleStatus);
  server.on("/count", handleCount);
  server.on("/graph", pageGraph);
  server.begin();
  webSocket.begin();
}

// ---------- LOOP ----------
void loop() {
  server.handleClient();
  webSocket.loop();
  parseJSON(Serial,"STM32","lime");
  parseJSON(picoSerial,"PICO","cyan");
}
