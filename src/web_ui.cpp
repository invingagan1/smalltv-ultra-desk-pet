#include "web_ui.h"
#include "config.h"
#include "settings.h"
#include "display.h"
#include "modes.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>

static ESP8266WebServer server(80);
static ESP8266HTTPUpdateServer httpUpdater;

static void setMood(const String& mood, const String& text, bool updateText) {
  String m = mood;
  m.toLowerCase();
  if (m.length() > 0) {
    currentMood = m;
    lookOffsetX = 0;
    if (m == "clock") { dialDrawn = false; lastSec = -1; }
    else if (m == "weather") { fetchWeather(); needsRedraw = true; }
    else { needsRedraw = true; }
    saveSettings();
  }
  if (updateText) {
    currentText = text;
    if (currentMood != "clock") needsRedraw = true;
  }
}

static String moodJson() {
  String ip = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String safeText = currentText;
  safeText.replace("\\", "\\\\");
  safeText.replace("\"", "\\\"");
  String safeLabel = pomoLabel;
  safeLabel.replace("\\", "\\\\");
  safeLabel.replace("\"", "\\\"");
  String wt = isnan(weatherTemp) ? "null" : String(weatherTemp, 1);
  String ww = isnan(weatherWind) ? "null" : String(weatherWind, 0);
  return "{\"mood\":\"" + currentMood + "\",\"text\":\"" + safeText + "\",\"ip\":\"" + ip +
         "\",\"theme\":\"" + String(cfg.theme) + "\",\"brightness\":" + String(cfg.brightness) +
         ",\"autoDim\":" + String(cfg.autoDim) + ",\"autoIdle\":" + String(cfg.autoIdle) +
         ",\"pomoRunning\":" + String(pomoRunning ? "true" : "false") +
         ",\"pomoRemain\":" + String(pomoRemainSecs) +
         ",\"pomoTotal\":" + String(pomoTotalSecs) +
         ",\"pomoLabel\":\"" + safeLabel + "\"" +
         ",\"weatherTemp\":" + wt + ",\"weatherWind\":" + ww + ",\"weatherCode\":" + String(weatherCode) +
         ",\"weatherLabel\":\"" + String(weatherLabel(weatherCode)) + "\"" +
         ",\"cpu\":" + String(statCpu) + ",\"ram\":" + String(statRam) + ",\"temp\":" + String(statTemp) +
         ",\"bat\":" + String(statBatPct) + ",\"batHealth\":" + String(statBatHealth) + ",\"batLimit\":" + String(statBatLimit) + "}";
}

void setupWebServer() {
  httpUpdater.setup(&server, "/update");

  server.on("/api/moods", HTTP_GET, []() {
    String json = F("{\"moods\":[\"happy\",\"love\",\"normal\",\"wink\",\"thinking\",\"surprised\",\"sleepy\",\"sad\",\"angry\",\"clock\",\"digital\",\"pomodoro\",\"weather\",\"stats\"],"
                    "\"themes\":[\"cyan\",\"green\",\"amber\",\"pink\",\"white\"],"
                    "\"current\":\"");
    json += currentMood;
    json += F("\",\"endpoints\":[\"/api/mood?set=<mood>&text=<msg>\",\"/api/settings?theme=<t>&brightness=10-255&autoDim=0|1&autoIdle=0|1\",\"/api/timer?action=start|pause|reset&mins=25&label=FOCUS\",\"/api/stats?cpu=42&ram=60&temp=55\",\"/api/notify?text=Hello&secs=10\"]}");
    server.send(200, "application/json", json);
  });

  server.on("/api/mood", HTTP_ANY, []() {
    if (server.hasArg("set") || server.hasArg("mood") || server.hasArg("text")) {
      String m = server.hasArg("set") ? server.arg("set") : server.arg("mood");
      setMood(m, server.arg("text"), server.hasArg("text"));
    }
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/settings", HTTP_ANY, []() {
    if (server.hasArg("theme")) applyTheme(server.arg("theme"));
    if (server.hasArg("brightness")) cfg.brightness = constrain(server.arg("brightness").toInt(), 10, 255);
    if (server.hasArg("autoDim")) cfg.autoDim = server.arg("autoDim").toInt() ? 1 : 0;
    if (server.hasArg("autoIdle")) cfg.autoIdle = server.arg("autoIdle").toInt() ? 1 : 0;
    applyBrightness();
    saveSettings();
    needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/timer", HTTP_ANY, []() {
    if (server.hasArg("mins")) {
      pomoTotalSecs = constrain(server.arg("mins").toInt(), 1, 180) * 60;
      pomoRemainSecs = pomoTotalSecs;
    }
    if (server.hasArg("label")) {
      pomoLabel = server.arg("label");
      pomoLabel.trim();
      if (pomoLabel.length() == 0) pomoLabel = "FOCUS";
    }
    String act = server.arg("action");
    if (act == "start") { pomoRunning = true; pomoLastTickMs = millis(); currentMood = "pomodoro"; }
    else if (act == "pause") { pomoRunning = false; }
    else if (act == "reset") { pomoRunning = false; pomoRemainSecs = pomoTotalSecs; }
    needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/stats", HTTP_ANY, []() {
    if (server.hasArg("cpu"))       statCpu       = constrain(server.arg("cpu").toInt(), 0, 100);
    if (server.hasArg("ram"))       statRam       = constrain(server.arg("ram").toInt(), 0, 100);
    if (server.hasArg("temp"))      statTemp      = constrain(server.arg("temp").toInt(), 0, 120);
    if (server.hasArg("bat"))       statBatPct    = constrain(server.arg("bat").toInt(), -1, 100);
    if (server.hasArg("batHealth")) statBatHealth = constrain(server.arg("batHealth").toInt(), -1, 100);
    if (server.hasArg("batLimit"))  statBatLimit  = constrain(server.arg("batLimit").toInt(), -1, 100);
    if (currentMood == "stats") needsRedraw = true;
    server.send(200, "application/json", moodJson());
  });

  server.on("/api/notify", HTTP_ANY, []() {
    String t = server.arg("text");
    int secs = server.hasArg("secs") ? constrain(server.arg("secs").toInt(), 2, 60) : 10;
    if (t.length() > 0) {
      if (!notifyActive) prevMood = currentMood;
      notifyText = t;
      notifyUntilMs = millis() + (unsigned long)secs * 1000UL;
      notifyActive = true;
      drawNotificationBanner();
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/", HTTP_GET, []() {
    String ip = (WiFi.getMode() == WIFI_AP) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    String html = F(
      "<!DOCTYPE html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>SmallTV Desk Pet</title>"
      "<style>"
      "body{font-family:system-ui,sans-serif;background:#0f1115;color:#eee;padding:16px;max-width:480px;margin:auto;}"
      "h1{margin:0 0 4px;font-size:21px;}"
      ".card{background:#191d24;padding:13px;border-radius:12px;margin-top:12px;}"
      ".grid{display:grid;grid-template-columns:repeat(2,1fr);gap:7px;margin-top:8px;}"
      ".row{display:flex;gap:7px;flex-wrap:wrap;margin-top:8px;align-items:center;}"
      "button{padding:10px;border:0;border-radius:8px;background:#262c36;color:#fff;font-size:14px;cursor:pointer;}"
      "button:hover{background:#00bcd4;color:#000;}"
      "button.primary{background:#00acc1;color:#000;font-weight:600;width:100%;margin-top:7px;}"
      ".dot{width:28px;height:28px;border-radius:50%;padding:0;border:2px solid #fff3;}"
      "a.btn{display:block;text-align:center;padding:10px;background:#d32f2f;color:#fff;text-decoration:none;border-radius:8px;margin-top:12px;}"
      "input[type=text],input[type=password],input:not([type]){width:100%;padding:8px;margin:4px 0;box-sizing:border-box;border-radius:6px;border:1px solid #333;background:#0f1115;color:#fff;}"
      "small{color:#9aa4b2;}"
      ".prevwrap{display:flex;justify-content:center;margin:8px 0 2px;}"
      "canvas{background:#000;border:2px solid #2c3340;border-radius:14px;box-shadow:0 6px 24px rgba(0,0,0,.5);}"
      "</style></head><body>"
      "<h1>SmallTV Desk Pet</h1>"
      "<small>v1.1.0 &bull; http://smalltv.local/ &bull; IP: "
    );
    html += ip;
    html += F(
      "</small>"
      "<div class='card'><b>Live Preview</b>"
      "<div class='prevwrap'><canvas id='prev' width='240' height='240'></canvas></div>"
      "<div id='st' style='text-align:center;font-size:12px;color:#4dd0e1;margin-top:4px;'></div></div>"
      "<div class='card'><b>Emotions &amp; Modes</b><div class='grid'>"
      "<button onclick=\"setMood('happy')\">&#x1F604; Happy</button>"
      "<button onclick=\"setMood('love')\">&#x1F60D; Love</button>"
      "<button onclick=\"setMood('normal')\">&#x1F642; Normal</button>"
      "<button onclick=\"setMood('wink')\">&#x1F609; Wink</button>"
      "<button onclick=\"setMood('thinking')\">&#x1F914; Thinking</button>"
      "<button onclick=\"setMood('surprised')\">&#x1F632; Surprised</button>"
      "<button onclick=\"setMood('sleepy')\">&#x1F634; Sleepy</button>"
      "<button onclick=\"setMood('sad')\">&#x1F622; Sad</button>"
      "<button onclick=\"setMood('angry')\">&#x1F620; Angry</button>"
      "<button onclick=\"setMood('clock')\">&#x1F552; Analog Clock</button>"
      "<button onclick=\"setMood('digital')\">&#x1F522; Digital Clock</button>"
      "<button onclick=\"setMood('pomodoro')\">&#x23F1; Pomodoro</button>"
      "<button onclick=\"setMood('weather')\">&#x26C5; Weather</button>"
      "<button onclick=\"setMood('stats')\">&#x1F4BB; PC Stats</button>"
      "</div>"
      "<input id='msg' placeholder='Caption (e.g. Done!)'>"
      "<button class='primary' onclick=\"sendMsg()\">Update Caption</button></div>"
      "<div class='card'><b>Pomodoro Timer</b>"
      "<div class='row'><input id='pm' type='number' min='1' max='180' value='25' placeholder='Mins' style='width:80px;flex:none'>"
      "<input id='pl' placeholder='Label (e.g. Deep Work)' style='flex:1'></div>"
      "<button class='primary' onclick=\"customTimer()\">&#x25B6; Start Custom</button>"
      "<div class='grid' style='margin-top:7px'>"
      "<button onclick=\"timer('pause')\">&#x23F8; Pause</button>"
      "<button onclick=\"timer('reset')\">&#x21BA; Reset</button>"
      "<button onclick=\"fetch('/api/timer?action=start&mins=25&label=FOCUS').then(sync)\">Focus 25m</button>"
      "<button onclick=\"fetch('/api/timer?action=start&mins=5&label=BREAK').then(sync)\">&#x2615; Break 5m</button>"
      "</div></div>"
      "<div class='card'><b>Notification Banner</b>"
      "<input id='ntf' placeholder='e.g. Meeting in 5m!'>"
      "<button class='primary' onclick=\"sendNtf()\">Flash Notice (10s)</button></div>"
      "<div class='card'><b>Display Settings</b>"
      "<div class='row'><small>Eye Color:</small>"
      "<button class='dot' style='background:#0ff' onclick=\"cfgSet('theme=cyan')\"></button>"
      "<button class='dot' style='background:#0f0' onclick=\"cfgSet('theme=green')\"></button>"
      "<button class='dot' style='background:#fa0' onclick=\"cfgSet('theme=amber')\"></button>"
      "<button class='dot' style='background:#f0f' onclick=\"cfgSet('theme=pink')\"></button>"
      "<button class='dot' style='background:#fff' onclick=\"cfgSet('theme=white')\"></button></div>"
      "<div class='row'><small>Brightness:</small><input id='br' type='range' min='15' max='255' value='220' style='flex:1' onchange=\"cfgSet('brightness='+this.value)\"></div>"
      "<div class='row'>"
      "<label><input id='ad' type='checkbox' onchange=\"cfgSet('autoDim='+(this.checked?1:0))\"> Night Auto-Dim</label>"
      "<label><input id='ai' type='checkbox' onchange=\"cfgSet('autoIdle='+(this.checked?1:0))\"> Auto-Idle</label>"
      "</div></div>"
      "<div class='card'><b>Wi-Fi Setup</b>"
      "<form method='POST' action='/wifi'>"
      "<input name='ssid' placeholder='Wi-Fi SSID' required>"
      "<input name='pass' type='password' placeholder='Password'>"
      "<button class='primary' type='submit'>Save &amp; Reboot</button>"
      "</form></div>"
      "<a class='btn' href='/update'>OTA Firmware Update (/update)</a>"
      "<script>"
      "const TM={cyan:'#00ffff',green:'#00ff00',amber:'#ffaa00',pink:'#ff00ff',white:'#ffffff'};"
      "let S={mood:'happy',text:'',theme:'cyan',pomoRemain:1500,pomoTotal:1500,pomoLabel:'FOCUS',cpu:0,ram:0,temp:0},ph=0;"
      "const ctx=document.getElementById('prev').getContext('2d');"
      "function heart(x,y,r,c){ctx.fillStyle=c;ctx.beginPath();ctx.arc(x-r/2,y-r/3,r/2+1,0,6.28);ctx.arc(x+r/2,y-r/3,r/2+1,0,6.28);ctx.fill();ctx.beginPath();ctx.moveTo(x-r-1,y-r/6);ctx.lineTo(x+r+1,y-r/6);ctx.lineTo(x,y+r);ctx.closePath();ctx.fill();}"
      "function rr(x,y,w,h,r,c){ctx.fillStyle=c;ctx.beginPath();ctx.roundRect(x,y,w,h,r);ctx.fill();}"
      "function aU(cx,cy,w,h,c){ctx.strokeStyle=c;ctx.lineWidth=6;ctx.lineCap='round';ctx.beginPath();ctx.moveTo(cx-w,cy);ctx.quadraticCurveTo(cx,cy-h*1.8,cx+w,cy);ctx.stroke();}"
      "function aD(cx,cy,w,h,c){ctx.strokeStyle=c;ctx.lineWidth=5;ctx.lineCap='round';ctx.beginPath();ctx.moveTo(cx-w,cy);ctx.quadraticCurveTo(cx,cy+h*1.6,cx+w,cy);ctx.stroke();}"
      "function draw(){"
      "ctx.fillStyle='#000';ctx.fillRect(0,0,240,240);"
      "const now=new Date(),ec=TM[S.theme]||'#0ff',p2=n=>String(n).padStart(2,'0');"
      "if(S.mood==='clock'){ctx.strokeStyle='#777';ctx.lineWidth=2;ctx.beginPath();ctx.arc(120,120,112,0,6.28);ctx.stroke();"
      "const s=now.getSeconds(),m=now.getMinutes()+s/60,h=(now.getHours()%12)+m/60;"
      "const hd=(d,l,w,c)=>{const a=(d-90)*Math.PI/180;ctx.strokeStyle=c;ctx.lineWidth=w;ctx.beginPath();ctx.moveTo(120,120);ctx.lineTo(120+Math.cos(a)*l,120+Math.sin(a)*l);ctx.stroke();};"
      "hd(h*30,52,5,'#fff');hd(m*6,78,3,'#e0f2fe');hd(s*6,90,2,'#ff3b30');return;}"
      "if(S.mood==='digital'){ctx.fillStyle=ec;ctx.font='bold 56px monospace';ctx.textAlign='center';ctx.fillText(p2(now.getHours())+':'+p2(now.getMinutes()),120,118);ctx.fillStyle='#9aa4b2';ctx.font='22px monospace';ctx.fillText(':'+p2(now.getSeconds()),175,152);return;}"
      "if(S.mood==='pomodoro'){const tot=S.pomoTotal||1500;ctx.strokeStyle='#222';ctx.lineWidth=6;ctx.beginPath();ctx.arc(120,120,96,0,6.28);ctx.stroke();ctx.strokeStyle=ec;ctx.beginPath();ctx.arc(120,120,96,-1.57,-1.57+(S.pomoRemain/tot)*6.28);ctx.stroke();ctx.fillStyle='#fff';ctx.font='bold 38px monospace';ctx.textAlign='center';ctx.fillText(p2(Math.floor(S.pomoRemain/60))+':'+p2(S.pomoRemain%60),120,122);ctx.fillStyle=S.pomoRunning?'#0f0':'#fa0';ctx.font='bold 16px monospace';ctx.fillText((S.pomoLabel||'FOCUS').slice(0,12),120,154);return;}"
      "if(S.mood==='stats'){ctx.fillStyle=ec;ctx.font='bold 16px monospace';ctx.textAlign='center';ctx.fillText('PC MONITOR',120,22);ctx.fillStyle='#fff';ctx.textAlign='left';ctx.font='14px monospace';ctx.fillText('CPU '+S.cpu+'%',16,48);rr(16,54,208,12,4,'#222');rr(16,54,S.cpu*2.08,12,4,ec);ctx.fillText('RAM '+S.ram+'%',16,90);rr(16,96,208,12,4,'#222');rr(16,96,S.ram*2.08,12,4,'#0f0');ctx.fillText('TEMP '+S.temp+'C',16,132);rr(16,138,208,12,4,'#222');rr(16,138,Math.min(100,S.temp)*2.08,12,4,'#fa0');const bp=S.bat>=0?S.bat:0;ctx.fillText('BAT '+(S.bat>=0?S.bat+'%':'--'),16,174);rr(16,180,208,10,4,'#222');if(bp>0)rr(16,180,bp*2.08,10,4,bp<=20?'#f30':'#0f0');ctx.fillStyle='#9aa4b2';ctx.textAlign='center';ctx.font='12px monospace';ctx.fillText('Health: '+(S.batHealth>=0?S.batHealth+'%':'--')+'  Limit: '+(S.batLimit>=0?S.batLimit+'%':'--'),120,210);return;}"
      "if(S.mood==='weather'){if(S.weatherCode===0){ctx.fillStyle='#fa0';ctx.beginPath();ctx.arc(120,68,22,0,6.28);ctx.fill();}else{ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(104,72,16,0,6.28);ctx.arc(126,66,20,0,6.28);ctx.arc(144,74,14,0,6.28);ctx.fill();ctx.fillRect(102,74,44,14);}ctx.fillStyle=ec;ctx.font='bold 38px monospace';ctx.textAlign='center';ctx.fillText(S.weatherTemp!=null?S.weatherTemp.toFixed(1)+'C':'--.-C',120,144);ctx.fillStyle='#fff';ctx.font='bold 18px monospace';ctx.fillText(S.weatherLabel||'Unknown',120,176);if(S.weatherWind!=null){ctx.fillStyle='#9aa4b2';ctx.font='13px monospace';ctx.fillText('Wind: '+S.weatherWind+' km/h',120,198);}return;}"
      "const lx=74,rx=166,ey=104;"
      "if(S.mood==='happy'){aU(lx,ey+8,24,18,ec);aU(rx,ey+8,24,18,ec);ctx.fillStyle='#f7a';ctx.beginPath();ctx.arc(42,136,12,0,6.28);ctx.arc(198,136,12,0,6.28);ctx.fill();aD(120,140,18,10,ec);}"
      "else if(S.mood==='love'){const p=ph%2?23:19;heart(lx,ey,p,'#f0f');heart(rx,ey,p,'#f0f');aD(120,142,16,8,'#f0f');}"
      "else if(S.mood==='sad'){rr(lx-24,ey-14,48,34,14,ec);rr(rx-24,ey-14,48,34,14,ec);ctx.fillStyle='#3bf';ctx.beginPath();ctx.arc(rx+18,ey+26+(ph%3)*10,5,0,6.28);ctx.fill();aU(120,164,20,10,ec);}"
      "else if(S.mood==='angry'){rr(lx-26,ey-14,52,34,10,'#f30');rr(rx-26,ey-14,52,34,10,'#f30');rr(98,152,44,6,3,'#f30');}"
      "else if(S.mood==='sleepy'){rr(lx-26,ey+2,52,10,5,'#a8f');rr(rx-26,ey+2,52,10,5,'#a8f');ctx.fillStyle='#a8f';ctx.font='bold 22px monospace';ctx.fillText('Z',186,46-(ph%3)*6);}"
      "else if(S.mood==='surprised'){ctx.fillStyle=ec;ctx.beginPath();ctx.arc(lx,ey,28,0,6.28);ctx.arc(rx,ey,28,0,6.28);ctx.fill();ctx.fillStyle='#000';ctx.beginPath();ctx.arc(lx,ey,11,0,6.28);ctx.arc(rx,ey,11,0,6.28);ctx.fill();}"
      "else if(S.mood==='thinking'){rr(lx-22,ey-24,44,48,16,ec);rr(rx-22,ey-24,44,48,16,ec);ctx.fillStyle='#000';ctx.beginPath();ctx.arc(lx+6,ey-6,9,0,6.28);ctx.arc(rx+6,ey-6,9,0,6.28);ctx.fill();}"
      "else if(S.mood==='wink'){rr(lx-24,ey-26,48,54,18,ec);aU(rx,ey+8,24,16,ec);aD(120,144,18,10,ec);}"
      "else{rr(lx-24,ey-28,48,56,18,ec);rr(rx-24,ey-28,48,56,18,ec);ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(lx-7,ey-12,7,0,6.28);ctx.arc(rx-7,ey-12,7,0,6.28);ctx.fill();aD(120,148,14,7,ec);}"
      "if(S.text){ctx.fillStyle='#fff';ctx.font='bold 16px monospace';ctx.textAlign='center';ctx.fillText(S.text.slice(0,18),120,206);}"
      "const D=['Sun','Mon','Tue','Wed','Thu','Fri','Sat'],M=['Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'];"
      "ctx.fillStyle='#9aa4b2';ctx.font='12px monospace';ctx.textAlign='center';ctx.fillText(D[now.getDay()]+' '+p2(now.getDate())+' '+M[now.getMonth()]+'  '+p2(now.getHours())+':'+p2(now.getMinutes())+':'+p2(now.getSeconds()),120,232);}"
      "function sync(){fetch('/api/mood').then(r=>r.json()).then(d=>{S=d;document.getElementById('br').value=d.brightness;document.getElementById('ad').checked=!!d.autoDim;document.getElementById('ai').checked=!!d.autoIdle;document.getElementById('st').innerText='Mode: '+d.mood+' | Color: '+d.theme;draw();});}"
      "function setMood(m){const t=document.getElementById('msg').value;fetch('/api/mood?set='+encodeURIComponent(m)+'&text='+encodeURIComponent(t)).then(()=>sync());}"
      "function sendMsg(){const t=document.getElementById('msg').value;fetch('/api/mood?text='+encodeURIComponent(t)).then(()=>sync());}"
      "function cfgSet(q){fetch('/api/settings?'+q).then(()=>sync());}"
      "function timer(a){fetch('/api/timer?action='+a).then(()=>sync());}"
      "function customTimer(){const m=document.getElementById('pm').value||25,l=document.getElementById('pl').value||'FOCUS';fetch('/api/timer?action=start&mins='+encodeURIComponent(m)+'&label='+encodeURIComponent(l)).then(()=>sync());}"
      "function sendNtf(){const t=document.getElementById('ntf').value;if(t)fetch('/api/notify?text='+encodeURIComponent(t)+'&secs=10');}"
      "sync();setInterval(()=>{ph++;draw();},600);setInterval(sync,2500);"
      "</script></body></html>"
    );
    server.send(200, "text/html", html);
  });

  server.on("/wifi", HTTP_POST, []() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.length() > 0) {
      server.send(200, "text/html", "<html><body style='background:#111;color:#eee;font-family:sans-serif;padding:24px;'>"
                                    "<h2>Saved!</h2><p>Connecting to <b>" + ssid + "</b> and rebooting...</p></body></html>");
      WiFi.persistent(true);
      WiFi.mode(WIFI_STA);
      WiFi.begin(ssid.c_str(), pass.c_str());
      delay(800);
      ESP.restart();
    } else {
      server.send(400, "text/plain", "SSID required");
    }
  });

  server.begin();
}

void handleWebServer() {
  server.handleClient();
}
