#include <WiFi.h>
#include <WebServer.h>

// ---------- EDIT THESE ----------
const char* WIFI_SSID = "Enter-SSID";
const char* WIFI_PASS = "Enter-Password";
// --------------------------------

// Motor pins
const int ENA = D3, IN1 = D4, IN2 = D5; /*left motor*/
const int ENB = D6, IN3 = D7, IN4 = D8; /*right motor*/
const int SPEED = 200;               // 0-255

const unsigned long WATCHDOG_MS = 400;  // stop if no command within this time

WebServer server(80);
unsigned long lastCmdTime = 0;
bool moving = false;

void scanSetup() {
  // TODO: init servo + VL53L7CX here
}

String performScan() {
  // TODO: replace with real scan. Example return format:
  //   return "[{\"angle\":0,\"mm\":512}, {\"angle\":10,\"mm\":498}]";
  Serial.println("SCAN requested (performScan not implemented yet)");
  return "{\"status\":\"scan requested - not implemented yet\"}";
}

// ---------- Motor control ----------
void setMotors(int leftDir, int rightDir) {   // -1 back, 0 stop, 1 forward
  digitalWrite(IN1, leftDir > 0);
  digitalWrite(IN2, leftDir < 0);
  digitalWrite(IN3, rightDir > 0);
  digitalWrite(IN4, rightDir < 0);
  analogWrite(ENA, leftDir  ? SPEED : 0);
  analogWrite(ENB, rightDir ? SPEED : 0);
  moving = (leftDir != 0 || rightDir != 0);
}

void stopMotors() { setMotors(0, 0); }

// ---------- Web page ----------
const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 Rover</title>
<style>
  body{font-family:sans-serif;text-align:center;background:#111;color:#eee;user-select:none;-webkit-user-select:none}
  .pad{display:grid;grid-template-columns:repeat(3,90px);grid-gap:10px;justify-content:center;margin:20px}
  button{height:90px;font-size:20px;border:0;border-radius:12px;background:#2a6;color:#fff;touch-action:none}
  button:active,button.on{background:#4c8}
  #scan{background:#26a;width:290px;height:60px}
  pre{text-align:left;display:inline-block;max-width:95%;max-height:260px;overflow:auto;white-space:pre-wrap}
</style></head><body>
<h2>ESP32 Rover</h2>
<div class="pad">
  <span></span><button data-c="forward">&#9650;</button><span></span>
  <button data-c="left">&#9664;</button><button data-c="stop" style="background:#a33">STOP</button><button data-c="right">&#9654;</button>
  <span></span><button data-c="back">&#9660;</button><span></span>
</div>
<button id="scan">SCAN</button>
<p id="status">ready</p>
<pre id="out"></pre>
<script>
let timer=null, current=null;
const status=document.getElementById('status');

function send(c){ fetch('/cmd?c='+c).catch(()=>status.textContent='connection lost'); }

function start(c){
  if(current===c) return;
  stopHold(false);
  current=c; send(c); status.textContent=c;
  timer=setInterval(()=>send(c),150);          // heartbeat while held
}
function stopHold(sendStop=true){
  if(timer){clearInterval(timer);timer=null;}
  if(current){ current=null; if(sendStop) send('stop'); status.textContent='stopped'; }
}

document.querySelectorAll('button[data-c]').forEach(b=>{
  const c=b.dataset.c;
  if(c==='stop'){ b.onclick=()=>{stopHold(false);send('stop');}; return; }
  b.addEventListener('pointerdown',e=>{b.setPointerCapture(e.pointerId);b.classList.add('on');start(c);});
  ['pointerup','pointercancel','pointerleave'].forEach(ev=>
    b.addEventListener(ev,()=>{b.classList.remove('on');if(current===c)stopHold();}));
});

// Arrow keys / WASD also work
const keys={ArrowUp:'forward',w:'forward',ArrowDown:'back',s:'back',ArrowLeft:'left',a:'left',ArrowRight:'right',d:'right'};
addEventListener('keydown',e=>{if(keys[e.key]&&!e.repeat)start(keys[e.key]);});
addEventListener('keyup',e=>{if(keys[e.key]&&current===keys[e.key])stopHold();});
addEventListener('blur',()=>stopHold());

document.getElementById('scan').onclick=async()=>{
  stopHold();
  status.textContent='scanning...';
  try{
    const r=await fetch('/scan');
    document.getElementById('out').textContent=await r.text();
    status.textContent='scan done';
  }catch(e){status.textContent='scan failed';}
};
</script></body></html>
)HTML";

// ---------- HTTP handlers ----------
void handleRoot() { server.send_P(200, "text/html", PAGE); }

void handleCmd() {
  String c = server.arg("c");
  lastCmdTime = millis();
  if      (c == "forward") setMotors( 1,  1);
  else if (c == "back")    setMotors(-1, -1);
  else if (c == "left")    setMotors(-1,  1);   // spin left in place
  else if (c == "right")   setMotors( 1, -1);   // spin right in place
  else                     stopMotors();
  server.send(200, "text/plain", "ok");
}

void handleScan() {
  stopMotors();
  String result = performScan();
  server.send(200, "application/json", result);
}

// ---------- Setup / loop ----------
void setup() {
  Serial.begin(115200);

  int motorPins[] = {ENA, IN1, IN2, ENB, IN3, IN4};
  for (int p : motorPins) pinMode(p, OUTPUT);
  stopMotors();

  scanSetup();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Connected! Open http://");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/cmd", handleCmd);
  server.on("/scan", handleScan);
  server.begin();
}

void loop() {
  server.handleClient();

  // Failsafe: stop if the controller goes quiet
  if (moving && millis() - lastCmdTime > WATCHDOG_MS) stopMotors();

  // Reconnect if Wi-Fi drops
  if (WiFi.status() != WL_CONNECTED) {
    stopMotors();
    WiFi.reconnect();
    delay(1000);
  }
}
