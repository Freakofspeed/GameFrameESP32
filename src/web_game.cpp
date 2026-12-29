#include "web_game.h"
#include "web_ui.h"
#include <FastLED.h>
#include <SdFat.h>

extern SdFat sd;
extern CRGB leds[256];
extern boolean framePowered, menuActive, breakout, ballMoving, gameInitialized, buttonEnabled, clockShown, clockAnimationActive;
extern byte displayMode, paddleIndex, ballX, ballY, ballIndex;
extern int fileIndex;
extern unsigned long buttonTime, holdTime;
extern bool isGifActive;

extern void bmpDraw(const char *filename, uint8_t x, uint8_t y);
extern void saveSettingsToEEPROM();
extern void stopGifPlayback();
extern void nextImage();
extern void drawFrame();
extern void initClock();

static volatile int pendingGameAction = 0; // 1 = start/restart, 2 = exit

const char GAME_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
  <meta name="apple-mobile-web-app-capable" content="yes">
  <meta name="mobile-web-app-capable" content="yes">
  <title>Game Frame - Arcade</title>
  <style>
    :root{--bg:#0f1117;--card:#1a1d27;--accent:#4f8ef7;--warn:#d97706;--danger:#e05252;--text:#f0f2f8;--muted:#8a92a6}
    *{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;user-select:none;-webkit-user-select:none}
    body{margin:0;padding:16px;background:var(--bg);color:var(--text);max-width:460px;margin-inline:auto;display:flex;flex-direction:column;min-height:100vh}
    header{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px}
    h1{font-size:1.3rem;margin:0}
    .top-btns{display:flex;gap:8px}
    button{background:#262b3b;color:var(--text);border:none;border-radius:12px;padding:12px 16px;font-size:.95rem;font-weight:700;cursor:pointer;touch-action:manipulation}
    button:active{transform:scale(.96)}
    button.warn{background:var(--warn);color:#fff}
    button.danger{background:var(--danger);color:#fff}
    .dpad-card{background:var(--card);border-radius:18px;padding:24px;flex:1;display:flex;align-items:center;justify-content:center}
    .dpad{display:grid;grid-template-columns:repeat(3,88px);grid-template-rows:repeat(3,88px);gap:12px}
    .dpad button{font-size:1.6rem;border-radius:16px;background:#262b3b;display:flex;align-items:center;justify-content:center;box-shadow:0 4px 12px rgba(0,0,0,.3)}
    .dpad button:active{background:var(--accent);color:#fff}
  </style>
</head>
<body>
  <header>
    <h1>Arcade Pad</h1>
    <div class="top-btns">
      <button class="warn" onclick="gameCmd('restart')">Restart</button>
      <button class="danger" onclick="exitGame()">Exit</button>
    </div>
  </header>
  <div class="dpad-card">
    <div class="dpad">
      <div></div>
      <button onpointerdown="startPad('ir_u')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9650;</button>
      <div></div>
      <button onpointerdown="startPad('ir_n')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9664;</button>
      <div></div>
      <button onpointerdown="startPad('ir_m')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9654;</button>
      <div></div>
      <button onpointerdown="startPad('ir_d')" onpointerup="stopPad()" onpointerleave="stopPad()" onpointercancel="stopPad()">&#9660;</button>
      <div></div>
    </div>
  </div>
<script>
  let padTimer = null;
  const sendPad = a => fetch('/api/cmd?action=' + a);
  const gameCmd = c => fetch('/api/game?cmd=' + c);

  function startPad(a) {
    stopPad();
    sendPad(a);
    padTimer = setInterval(() => sendPad(a), 130);
  }
  function stopPad() {
    if (padTimer) { clearInterval(padTimer); padTimer = null; }
  }
  async function exitGame() {
    stopPad();
    await gameCmd('exit');
    location.href = '/';
  }

  document.addEventListener('keydown', e => {
    if (e.repeat) return;
    if (e.key === 'ArrowLeft') startPad('ir_n');
    else if (e.key === 'ArrowRight') startPad('ir_m');
    else if (e.key === 'ArrowUp') startPad('ir_u');
    else if (e.key === 'ArrowDown') startPad('ir_d');
  });
  document.addEventListener('keyup', stopPad);
</script>
</body>
</html>
)rawliteral";

static void launchBreakout() {
  if (!framePowered) return;
  stopGifPlayback();
  sd.chdir("/");
  menuActive = false;
  clockShown = false;
  clockAnimationActive = false;
  saveSettingsToEEPROM();

  buttonTime = millis();
  breakout = true;
  ballMoving = false;
  gameInitialized = false;
  buttonEnabled = false;

  char tmp[23];
  strcpy_P(tmp, PSTR("/00system/breakout.bmp"));
  bmpDraw(tmp, 0, 0);

  paddleIndex = 230;
  ballX = 112;
  ballY = 208;
  ballIndex = 216;
  holdTime = 0;
  fileIndex = 0;
  leds[ballIndex] = CRGB(175, 255, 15);
  leds[paddleIndex] = CRGB(200, 200, 200);
  leds[paddleIndex + 1] = CRGB(200, 200, 200);
  leds[paddleIndex + 2] = CRGB(200, 200, 200);
  FastLED.show();
  setWebCurrentItem("Breakout");
}

static void exitBreakout() {
  if (!breakout) return;
  breakout = false;
  ballMoving = false;
  sd.chdir("/");
  if (displayMode == 0) {
    nextImage();
    if (!isGifActive) drawFrame();
  } else {
    initClock();
  }
}

void registerGameRoutes(WebServer &server) {
  server.on("/game", HTTP_GET, [&server]() {
    server.send_P(200, "text/html", GAME_HTML);
  });

  server.on("/api/game", HTTP_GET, [&server]() {
    String cmd = server.arg("cmd");
    if (cmd == "start" || cmd == "restart") pendingGameAction = 1;
    else if (cmd == "exit") pendingGameAction = 2;
    server.send(200, "application/json", "{\"ok\":true}");
  });
}

void handleGameCore1Tasks() {
  int act = pendingGameAction;
  if (act == 0) return;
  pendingGameAction = 0;

  if (act == 1) launchBreakout();
  else if (act == 2) exitBreakout();
}
