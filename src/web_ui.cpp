#include "web_ui.h"
#include "web_page.h"
#include "web_upload.h"
#include "sd_extras.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WiFiManager.h>
#include <EEPROM.h>
#include <TimeLib.h>
#include <DS1307RTC.h>
#include <SdFat.h>

extern SdFat sd;
extern SdFile myFile;
extern boolean framePowered, menuActive, clockShown, clockAnimationActive, clockSet, breakout;
extern byte playMode, displayMode, brightness, cycleTimeSetting;
extern int16_t folderIndex;
extern int chainIndex, numFolders;
extern char chainRootFolder[9];
extern char nextFolder[21];
extern bool isGifActive;
extern int numGifs;
extern int totalItemCursor;

extern void initGameFrame();
extern void framePowerDown();
extern void stripSetBrightness();
extern void setCycleTime();
extern void saveSettingsToEEPROM();
extern void initClock();
extern void nextImage();
extern void drawFrame();
extern void closeMyFile();
extern bool startGifByIndex(int target);
extern bool isGifFilename(const char *name);

bool forceExactFolder = false;

static WebServer webServer(80);
static portMUX_TYPE webMux = portMUX_INITIALIZER_UNLOCKED;

static String catalogJson = "[]";
static String currentItemName = "logo";

static volatile bool webCmdNext = false;
static volatile bool webCmdPowerToggle = false;
static volatile int webSetBrightness = -1;
static volatile int webSetPlayMode = -1;
static volatile int webSetCycleSetting = -1;
static volatile int webSetDisplayMode = -1;
static volatile int webSetClockSched = -1;
static volatile int webSelectIndex = -1;
static volatile bool webResetWifi = false;
static volatile bool webToggleSkipFlag = false;
static char skipTargetName[64] = {0};

static byte clockSchedule = 0;
static bool periodicClockActive = false;
static unsigned long periodicClockEndTime = 0;
static int lastTriggeredMinute = -1;
static String savedItemBeforeClock = "";

void setWebCurrentItem(const char *name) {
  portENTER_CRITICAL(&webMux);
  currentItemName = String(name);
  portEXIT_CRITICAL(&webMux);
}

void buildWebCatalog() {
  String json = "[";
  bool firstEntry = true;
  int bmpCount = 0;

  SdFile rootDir, entry;
  if (rootDir.open("/", O_READ)) {
    while (entry.openNext(&rootDir, O_READ)) {
      if (entry.isDir()) {
        char dName[32];
        entry.getName(dName, sizeof(dName));
        if (strcasecmp(dName, "GIFs") != 0 && strncasecmp(dName, "System Vol", 10) != 0) {
          if (strcasecmp(dName, "00system") != 0) {
            if (!firstEntry) json += ",";
            json += "{\"id\":" + String(bmpCount) +
                    ",\"name\":\"" + String(dName) +
                    "\",\"type\":\"bmp\",\"skip\":" +
                    (isItemSkipped(dName) ? "true" : "false") + "}";
            firstEntry = false;
          }
          bmpCount++;
        }
      }
      entry.close();
    }
    rootDir.close();
  }

  SdFile gDir, gEntry;
  if (gDir.open("/GIFs", O_READ)) {
    int gIdx = 0;
    while (gEntry.openNext(&gDir, O_READ)) {
      char gName[64];
      gEntry.getName(gName, sizeof(gName));
      if (!gEntry.isDir() && isGifFilename(gName)) {
        if (!firstEntry) json += ",";
        json += "{\"id\":" + String(numFolders + gIdx) +
                ",\"name\":\"" + String(gName) +
                "\",\"type\":\"gif\",\"skip\":" +
                (isItemSkipped(gName) ? "true" : "false") + "}";
        firstEntry = false;
        gIdx++;
      }
      gEntry.close();
    }
    gDir.close();
  }
  json += "]";

  portENTER_CRITICAL(&webMux);
  catalogJson = json;
  portEXIT_CRITICAL(&webMux);
}



static void handleRoot() { webServer.send_P(200, "text/html", INDEX_HTML); }

static void handleStatus() {
  portENTER_CRITICAL(&webMux);
  String cur = currentItemName;
  portEXIT_CRITICAL(&webMux);

  String json = "{\"powered\":" + String(framePowered ? "true" : "false") +
                ",\"brightness\":" + String(brightness) +
                ",\"playMode\":" + String(playMode) +
                ",\"displayMode\":" + String(displayMode) +
                ",\"cycleSetting\":" + String(cycleTimeSetting) +
                ",\"clockSched\":" + String(clockSchedule) +
                ",\"current\":\"" + cur + "\"}";
  webServer.send(200, "application/json", json);
}

static void handleCatalog() {
  portENTER_CRITICAL(&webMux);
  String json = catalogJson;
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", json);
}

static void handleCmd() {
  String act = webServer.arg("action");
  String nm = webServer.arg("name");
  portENTER_CRITICAL(&webMux);
  if (act == "next") webCmdNext = true;
  else if (act == "power") webCmdPowerToggle = true;
  else if (act == "resetwifi") webResetWifi = true;
  else if (act == "skip" && nm.length() > 0) {
    strncpy(skipTargetName, nm.c_str(), sizeof(skipTargetName) - 1);
    skipTargetName[sizeof(skipTargetName) - 1] = '\0';
    webToggleSkipFlag = true;
  }
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleSet() {
  portENTER_CRITICAL(&webMux);
  if (webServer.hasArg("brightness")) webSetBrightness = webServer.arg("brightness").toInt();
  if (webServer.hasArg("playMode")) webSetPlayMode = webServer.arg("playMode").toInt();
  if (webServer.hasArg("cycle")) webSetCycleSetting = webServer.arg("cycle").toInt();
  if (webServer.hasArg("displayMode")) webSetDisplayMode = webServer.arg("displayMode").toInt();
  if (webServer.hasArg("clockSched")) webSetClockSched = webServer.arg("clockSched").toInt();
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleSelect() {
  if (webServer.hasArg("id")) {
    int id = webServer.arg("id").toInt();
    portENTER_CRITICAL(&webMux);
    webSelectIndex = id;
    portEXIT_CRITICAL(&webMux);
  }
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void syncNtpClock() {
  configTzTime("AEST-10AEDT,M10.1.0,M4.1.0/3", "au.pool.ntp.org", "pool.ntp.org");
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 5000)) {
    tmElements_t ntpTm;
    ntpTm.Year = CalendarYrToTm(timeinfo.tm_year + 1900);
    ntpTm.Month = timeinfo.tm_mon + 1;
    ntpTm.Day = timeinfo.tm_mday;
    ntpTm.Hour = timeinfo.tm_hour;
    ntpTm.Minute = timeinfo.tm_min;
    ntpTm.Second = timeinfo.tm_sec;
    time_t t = makeTime(ntpTm);
    RTC.set(t);
    setTime(t);
    clockSet = true;
    EEPROM.write(4, 1);
    EEPROM.commit();
  }
}

static void webServerTask(void *pvParameters) {
  for (;;) {
    webServer.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void startWebInterface() {
  byte savedSched = EEPROM.read(5);
  if (savedSched <= 4) clockSchedule = savedSched;

  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);

  if (wm.autoConnect("GameFrame-Setup")) {
    Serial.print("Wi-Fi connected! Open http://");
    Serial.print(WiFi.localIP());
    Serial.println(" or http://gameframe.local");
    if (MDNS.begin("gameframe")) MDNS.addService("http", "tcp", 80);
    syncNtpClock();
  }

  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/api/status", HTTP_GET, handleStatus);
  webServer.on("/api/catalog", HTTP_GET, handleCatalog);
  webServer.on("/api/cmd", HTTP_GET, handleCmd);
  webServer.on("/api/set", HTTP_GET, handleSet);
  webServer.on("/api/select", HTTP_GET, handleSelect);
  registerUploadRoutes(webServer);

  webServer.begin();
  xTaskCreatePinnedToCore(webServerTask, "WebServerTask", 8192, NULL, 1, NULL, 0);
}

static void checkPeriodicClock() {
  if (!framePowered || menuActive || breakout || displayMode != 0) {
    periodicClockActive = false;
    return;
  }

  if (periodicClockActive) {
    if (millis() >= periodicClockEndTime) {
      periodicClockActive = false;
      clockShown = false;
      clockAnimationActive = false;
      nextFolder[0] = '\0';
      sd.chdir("/");

      if (numGifs > 0 && totalItemCursor >= numFolders) {
        startGifByIndex(totalItemCursor - numFolders);
      } else {
        nextImage();
        if (!isGifActive) drawFrame();
      }
    }
    return;
  }

  if (clockSchedule == 0) return;

  int m = minute();
  int s = second();
  if (s == 2 && m != lastTriggeredMinute) {
    bool due = (clockSchedule == 1) ||
               (clockSchedule == 2 && (m % 15 == 0)) ||
               (clockSchedule == 3 && (m % 30 == 0)) ||
               (clockSchedule == 4 && (m == 0));
    if (due) {
      lastTriggeredMinute = m;
      isGifActive = false;
      periodicClockActive = true;
      periodicClockEndTime = millis() + 8000UL;
      initClock();
    }
  }
}



void processWebCommands() {
  handleUploadCore1Tasks();

  char skipBuf[64] = {0};
  portENTER_CRITICAL(&webMux);
  bool doNext = webCmdNext; webCmdNext = false;
  bool doPower = webCmdPowerToggle; webCmdPowerToggle = false;
  bool doResetWifi = webResetWifi; webResetWifi = false;
  bool doSkip = webToggleSkipFlag; webToggleSkipFlag = false;
  if (doSkip) strncpy(skipBuf, skipTargetName, sizeof(skipBuf) - 1);
  int newBright = webSetBrightness; webSetBrightness = -1;
  int newPlay = webSetPlayMode; webSetPlayMode = -1;
  int newCycle = webSetCycleSetting; webSetCycleSetting = -1;
  int newDisp = webSetDisplayMode; webSetDisplayMode = -1;
  int newSched = webSetClockSched; webSetClockSched = -1;
  int selIdx = webSelectIndex; webSelectIndex = -1;
  portEXIT_CRITICAL(&webMux);

  if (doSkip && skipBuf[0]) {
    toggleItemSkip(skipBuf);
    buildWebCatalog();
    portENTER_CRITICAL(&webMux);
    bool skippedActive = currentItemName.equalsIgnoreCase(skipBuf);
    portEXIT_CRITICAL(&webMux);
    if (skippedActive && isItemSkipped(skipBuf)) {
      doNext = true;
    }
  }


  if (doResetWifi) {
    WiFiManager wm;
    wm.resetSettings();
    delay(300);
    ESP.restart();
  }

  if (doPower) {
    periodicClockActive = false;
    if (brightness == 0) {
      brightness = 1;
      stripSetBrightness();
      if (displayMode == 0) drawFrame();
      else initClock();
    } else {
      framePowered = !framePowered;
      if (!framePowered) framePowerDown();
      else initGameFrame();
    }
  }
  bool settingsChanged = false;
  if (newBright >= 1 && newBright <= 7) {
    brightness = newBright;
    stripSetBrightness();
    settingsChanged = true;
  }
  if (newPlay >= 0 && newPlay <= 2) {
    playMode = newPlay;
    settingsChanged = true;
  }
  if (newCycle >= 1 && newCycle <= 8) {
    cycleTimeSetting = newCycle;
    setCycleTime();
    settingsChanged = true;
  }
  if (newSched >= 0 && newSched <= 4) {
    clockSchedule = newSched;
    EEPROM.write(5, clockSchedule);
    settingsChanged = true;
  }

  if (newDisp >= 0 && newDisp <= 1 && newDisp != displayMode) {
    periodicClockActive = false;
    displayMode = newDisp;
    settingsChanged = true;
    if (framePowered) {
      if (displayMode == 1) {
        initClock();
      } else {
        clockShown = false;
        clockAnimationActive = false;
        nextImage();
        if (!isGifActive) drawFrame();
      }
    }
  }
  if (settingsChanged) saveSettingsToEEPROM();

  if (doNext && framePowered) {
    periodicClockActive = false;
    menuActive = false;
    chainIndex = -1;
    memset(chainRootFolder, 0, sizeof(chainRootFolder));
    sd.chdir("/");
    if (displayMode == 1) {
      displayMode = 0;
      clockShown = false;
      clockAnimationActive = false;
    }
    nextImage();
    if (!isGifActive) drawFrame();
  }

  if (selIdx >= 0 && framePowered) {
    periodicClockActive = false;
    menuActive = false;
    chainIndex = -1;
    memset(chainRootFolder, 0, sizeof(chainRootFolder));
    displayMode = 0;
    clockShown = false;
    clockAnimationActive = false;
    totalItemCursor = selIdx;

    if (selIdx >= numFolders) {
      forceExactFolder = true;
      startGifByIndex(selIdx - numFolders);
      forceExactFolder = false;
    } else {
      isGifActive = false;
      sd.chdir("/");
      folderIndex = selIdx;
      forceExactFolder = true;
      nextImage();
      drawFrame();
    }
  }

  checkPeriodicClock();
}

  