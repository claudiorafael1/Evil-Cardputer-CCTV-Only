#include <M5Cardputer.h>
#include <M5GFX.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <SD.h>
#include <SPIFFS.h>
#include <SPI.h>
#include <Preferences.h>
#include <stdarg.h>
#include <vector>
#include <algorithm>
#include <lwip/etharp.h>
#include <lwip/netif.h>
struct StreamItem {
  String name;
  String base;
};
struct UrlParts {
  String host, path;
  uint16_t port = 80;
  bool https = false;
};
#include <ArduinoJson.h>
bool isOperationInProgress = false;
void keyRelease() { delay(120); for (int i = 0; i < 30; i++) { M5Cardputer.update(); if (!M5Cardputer.Keyboard.isPressed()) break; delay(10); } }
void backDebounce() { keyRelease(); }
bool arpRequest(IPAddress ip) {
  struct netif* n = netif_default; if (!n) return false;
  ip4_addr_t t; IP4_ADDR(&t, ip[0], ip[1], ip[2], ip[3]); etharp_request(n, &t); delay(15);
  struct eth_addr* eth = nullptr; const ip4_addr_t* ipr = nullptr;
  return (etharp_find_addr(n, &t, &eth, &ipr) >= 0 && eth != nullptr);
}
void logScanResult(const String& msg) {
  Serial.println(msg);
  if (!SD.exists("/evil/CCTV")) SD.mkdir("/evil/CCTV");
  File f = SD.open("/evil/CCTV/CCTV_scan.txt", FILE_APPEND); if (!f) f = SD.open("/evil/CCTV/CCTV_scan.txt", FILE_WRITE);
  if (f) { f.println(msg); f.close(); }
}
bool connectWithTimeout(WiFiClient& c, IPAddress ip, uint16_t port, uint32_t ms = 1000) { return c.connect(ip, port, ms); }
bool connectWithTimeout(WiFiClient& c, const char* host, uint16_t port, uint32_t ms = 1000) { return c.connect(host, port, ms); }
bool confirmPopup(const String& title, const String& msg = "") {
  M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextSize(1);
  M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK); M5.Display.setCursor(6, 24); M5.Display.println(title);
  if (msg.length() > 0) { M5.Display.setTextColor(TFT_WHITE, TFT_BLACK); M5.Display.setCursor(6, 44); M5.Display.println(msg); }
  M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(6, 105); M5.Display.println("[ENTER] Sim   [DEL/`] Nao");
  keyRelease();
  while (true) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto st = M5Cardputer.Keyboard.keysState();
      if (st.enter) return true;
      if (st.del || M5Cardputer.Keyboard.isKeyPressed('`')) return false;
    }
    delay(15);
  }
}


struct UrlParts;
struct StreamItem;

#define KEY_ENTER 0x28
#define KEY_BACKSPACE 0x2A

bool wificonnected = false, inMenu = true;
int menuBackgroundColor = TFT_BLACK, menuSelectedBackgroundColor = TFT_NAVY;
int menuTextFocusedColor = TFT_GREEN, menuTextUnFocusedColor = TFT_WHITE;
Preferences wifiPrefs;
const char* WIFI_FILE = "/evil/wifi_saved.txt";
const char* LIVE_FILE = "/evil/CCTV/CCTV_live.txt";

 

void drawMenu() { inMenu = true; }
void cardUpdate() { M5Cardputer.update(); }
void enterDebounce() {
  delay(200);
  for (int i = 0; i < 30; i++) { M5Cardputer.update(); if (!M5Cardputer.Keyboard.isPressed()) break; delay(15); }
}
bool kp(int k) {
  auto st = M5Cardputer.Keyboard.keysState();
  if (k == KEY_ENTER || k == '\n' || k == '\r') return st.enter;
  if (k == KEY_BACKSPACE || k == '\b' || k == 127) return st.del;
  if (k > 0 && k < 128) return M5Cardputer.Keyboard.isKeyPressed((char)k);
  return false;
}

template <typename T>
bool drawJpgFS(T& target, fs::FS& fs, const char* path, int32_t x = 0, int32_t y = 0, int32_t maxW = 0, int32_t maxH = 0, int32_t offX = 0, int32_t offY = 0, float sx = 0, float sy = 0) {
  File f = fs.open(path, FILE_READ); if (!f) return false;
  size_t sz = f.size(); if (sz == 0 || sz > 350000) { f.close(); return false; }
  std::vector<uint8_t> buf(sz); size_t rd = f.read(buf.data(), sz); f.close();
  return (rd == sz) ? target.drawJpg(buf.data(), sz, x, y, maxW, maxH, offX, offY, sx, sy) : false;
}

void send_arp(IPAddress b, std::vector<IPAddress>& h) {
  struct netif* n = netif_default; if (!n) return;
  for (int i = 1; i < 255; i++) { ip4_addr_t t; IP4_ADDR(&t, b[0], b[1], b[2], i); etharp_request(n, &t); if (i % 16 == 0) delay(5); }
  delay(150);
}
void read_arp_table(IPAddress b, int s, int e, std::vector<IPAddress>& h) {
  struct netif* n = netif_default; if (!n) return;
  for (int i = s; i <= e && i < 255; i++) {
    ip4_addr_t t; IP4_ADDR(&t, b[0], b[1], b[2], i); struct eth_addr* eth = nullptr; const ip4_addr_t* ipr = nullptr;
    if (etharp_find_addr(n, &t, &eth, &ipr) >= 0 && eth) {
      IPAddress f(b[0], b[1], b[2], i); if (std::find(h.begin(), h.end(), f) == h.end()) h.push_back(f);
    }
  }
}

String promptText(const String& title, const String& init = "", bool mask = false) {
  String in = init; bool dirty = true; enterDebounce();
  while (true) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto st = M5Cardputer.Keyboard.keysState();
      if (st.enter) return in;
      if (st.del && in.length() > 0) { in.remove(in.length() - 1); dirty = true; }
      for (auto c : st.word) { if (c == '`') return "__CANCEL__"; if (isprint((unsigned char)c)) { in += c; dirty = true; } }
    }
    if (dirty) {
      M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextSize(1);
      M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(4, 6); M5.Display.println(title);
      M5.Display.drawLine(0, 18, 240, 18, TFT_DARKGREEN);
      M5.Display.setTextColor(TFT_WHITE, TFT_BLACK); M5.Display.setCursor(4, 30);
      M5.Display.println((mask ? String(in.length(), '*') : in) + "_");
      M5.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK); M5.Display.setCursor(4, 118); M5.Display.print("[ENTER] OK  [Fn+`] Cancelar");
      dirty = false;
    }
    delay(10);
  }
}
String getUserInput() { String r = promptText("Entrada:"); return r == "__CANCEL__" ? "" : r; }
String getUserInput(String p) { String r = promptText(p); return r == "__CANCEL__" ? "" : r; }
String getUserInput(String p, bool m) { String r = promptText(p, "", m); return r == "__CANCEL__" ? "" : r; }

void waitAndReturnToMenu(const String& msg) {
  M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextSize(1);
  M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(6, 48); M5.Display.println(msg);
  M5.Display.setTextColor(TFT_WHITE, TFT_BLACK); M5.Display.setCursor(6, 72); M5.Display.println("Pressione uma tecla...");
  enterDebounce();
  while (true) { M5Cardputer.update(); if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break; delay(15); }
  inMenu = true;
}
void ensureDirs() { if (!SD.exists("/evil")) SD.mkdir("/evil"); if (!SD.exists("/evil/CCTV")) SD.mkdir("/evil/CCTV"); if (!SD.exists("/evil/tmp")) SD.mkdir("/evil/tmp"); }

/*
============================================================================================================================
CCTV TOOLKIT
============================================================================================================================
*/

std::vector<IPAddress> hostslistCCTV;   // globale (ne pas masquer)


// ====== Constantes ======

// Ports HTTPS additionnels
const uint16_t httpsPorts[] PROGMEM = { 443, 8443, 8444 };

// User-Agent et Accept (headers globaux pour HTTPClient)
static const char UA_STR[] PROGMEM =
  "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
  "(KHTML, like Gecko) Chrome/118.0.0.0 Safari/537.36";
static const char ACCEPT_STR[] PROGMEM =
  "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8";

inline bool isHttpsPort(uint16_t p) {
  for (size_t i = 0; i < sizeof(httpsPorts)/sizeof(httpsPorts[0]); ++i) {
    if (p == pgm_read_word(&httpsPorts[i])) return true;
  }
  return false;
}

/* Détermine le protocole depuis le port (étendu) */
const char* protoFromPort(uint16_t p) {
  return isHttpsPort(p) ? "https" : "http";
}

// ==== utilitaire interne : begin HTTP/HTTPS avec follow redirects, TLS insecure si besoin ====
void httpBeginAuto(HTTPClient& http, WiFiClient& cli, WiFiClientSecure& tls, const String& fullUrl) {
  if (fullUrl.startsWith("https://")) {
    tls.setInsecure();
    http.begin(tls, fullUrl);
  } else {
    http.begin(cli, fullUrl);
  }
  http.setTimeout(500); // TIMEOUT étendu
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  // Headers par défaut
  char uaBuf[128]; strncpy(uaBuf, UA_STR, sizeof(uaBuf));
  char acBuf[128]; strncpy(acBuf, ACCEPT_STR, sizeof(acBuf));
  http.addHeader("User-Agent", uaBuf, true, true);
  http.addHeader("Accept", acBuf, true, true);
}

/**** Ports à balayer (liste étendue) ****/
const uint16_t cameraPorts[] PROGMEM = {
  // Web
  80, 81, 82, 83, 84, 85, 86, 87, 88, 89,
  
  443, 8080, 8443, 8000,

  8001, 8002, 8003, 8004, 8005, 8006, 8007, 8008, 8009, 8010,
  8081, 8082, 8083, 8084, 8085, 8086, 8087, 8088, 8089,
  8090, 8091, 8092, 8093, 8094, 8095, 8096, 8097, 8098, 8099,
  8100, 8101, 8102, 8103, 8104,

  // others web
  7001, 8999, 9000, 9001, 9002, 10000,
  8181, 5001, 50000, 8880, 8889, 3001,

  // RTSP
  554, 8554, 10554, 1554, 2554, 3554, 4554, 5554, 6554, 7554, 9554,

  // RTMP
  1935, 1936, 1937, 1938, 1939,

  // ONVIF / découverte
  3702,

  // Divers
  37777, 5000
};

const size_t NB_CAMERA_PORTS = sizeof(cameraPorts) / sizeof(cameraPorts[0]);

/**** Paths HTTP/HTTPS courants (liste étendue) ****/
const char * const cameraPaths[] PROGMEM = {
  "/", "/1", "/admin", "/login", "/viewer", "/webadmin", "/video", "/stream", "/live",
  "/snapshot", "/onvif-http/snapshot", "/system.ini", "/config", "/setup", "/cgi-bin/",
  "/api/", "/camera", "/img/main.cgi", "/index.html", "/onvif/device_service", "/onvif/streaming",
  "/axis-cgi/mjpg/video.cgi", "/axis-cgi/com/ptz.cgi", "/axis-cgi/param.cgi",
  "/cgi-bin/snapshot.cgi", "/cgi-bin/hi3510/snap.cgi", "/videostream.cgi", "/mjpg/video.mjpg"
};

const char * const mjpegPaths[] PROGMEM = {
  // Axis
  "/axis-cgi/mjpg/video.cgi",

  // Foscam / D-Link / EasyN
  "/mjpeg.cgi",
  "/video/mjpg.cgi",
  "/videostream.cgi",

  // Edimax / Intellinet / TP-Link / Trendnet / Vivotek
  "/mjpg/video.mjpg",
  "/jpg/image.jpg",
  "/snapshot.cgi",
  "/image.jpg",
  "/cgi-bin/video.jpg",
  "/cgi-bin/viewer/video.jpg",

  // Panasonic
  "/SnapshotJPEG",
  "/cgi-bin/nphMotionJpeg",

  // Mobotix
  "/faststream.jpg",
  "/control/faststream.jpg",

  // Génériques
  "/stream.jpg",
  "/video.jpg",
  "/liveimg.cgi",
  "/now.jpg",
  "/image",
  "/oneshotimage.jpg"
};
const size_t NB_MJPEG_PATHS = sizeof(mjpegPaths) / sizeof(mjpegPaths[0]);

const size_t NB_CAMERA_PATHS = sizeof(cameraPaths) / sizeof(cameraPaths[0]);

/**** Content-Types indicateurs caméra ****/
const char * const camContentTypes[] PROGMEM = {
  // Snapshots / MJPEG
  "image/jpeg",
  "image/jpg",                  // parfois utilisé
  "image/pjpeg",                // progressive JPEG
  "image/png",                  // snapshots parfois PNG
  "image/gif",                  // rarement (old firmwares)
  "multipart/x-mixed-replace",  // MJPEG stream

  // Vidéos
  "video/mpeg",
  "video/mp4",
  "video/h264",
  "video/h265",                 // caméras récentes
  "video/hevc",
  "video/3gpp",
  "video/webm",
  "video/ogg",
  "application/mp4",            // variation
  "application/sdp",            // RTSP proxifié en HTTP
  "application/vnd.apple.mpegurl", // HLS (m3u8)
  "application/x-mpegURL",      // HLS alt spelling
  "application/octet-stream",   // souvent MJPEG ou TS raw
  "video/MP2T",                 // MPEG-TS
  "application/x-rtsp",         // certains proxys

  // Divers (API/JSON/XML qui renvoient parfois des URLs stream)
  "text/html",
  "application/json",
  "application/xml",
  "text/xml"
};

const size_t NB_CT = sizeof(camContentTypes)/sizeof(camContentTypes[0]);


struct CVEEntry { const char *brand; const char *cve; };
const CVEEntry cveDB[] PROGMEM = {
  // Hikvision
  {"hikvision","CVE-2021-36260"}, {"hikvision","CVE-2017-7921"},
  {"hikvision","CVE-2021-31955"}, {"hikvision","CVE-2021-31956"},
  {"hikvision","CVE-2021-31957"}, {"hikvision","CVE-2021-31958"},
  {"hikvision","CVE-2021-31959"}, {"hikvision","CVE-2021-31960"},
  {"hikvision","CVE-2021-31961"}, {"hikvision","CVE-2021-31962"},
  {"hikvision","CVE-2021-31963"}, {"hikvision","CVE-2021-31964"},
  {"hikvision","CVE-2024-29947"}, {"hikvision","CVE-2024-29948"},
  {"hikvision","CVE-2024-29949"}, {"hikvision","CVE-2024-47485"},
  {"hikvision","CVE-2024-47486"}, {"hikvision","CVE-2024-47487"},

  // Dahua
  {"dahua","CVE-2021-33044"}, {"dahua","CVE-2022-30563"},
  {"dahua","CVE-2021-33045"}, {"dahua","CVE-2021-33046"},
  {"dahua","CVE-2021-33047"}, {"dahua","CVE-2021-33048"},
  {"dahua","CVE-2021-33049"}, {"dahua","CVE-2021-33050"},
  {"dahua","CVE-2021-33051"}, {"dahua","CVE-2021-33052"},
  {"dahua","CVE-2021-33053"}, {"dahua","CVE-2021-33054"},
  {"dahua","CVE-2025-31700"}, {"dahua","CVE-2024-13130"},

  // Axis
  {"axis","CVE-2018-10660"}, {"axis","CVE-2020-29550"}, {"axis","CVE-2020-29551"},
  {"axis","CVE-2020-29552"}, {"axis","CVE-2020-29553"}, {"axis","CVE-2020-29554"},
  {"axis","CVE-2020-29555"}, {"axis","CVE-2020-29556"}, {"axis","CVE-2020-29557"},
  {"axis","CVE-2020-29558"}, {"axis","CVE-2020-29559"}, {"axis","CVE-2020-29560"},
  {"axis","CVE-2024-7696"}, {"axis","CVE-2024-6749"},
  {"axis","CVE-2024-6831"}, {"axis","CVE-2023-21406"},
  {"axis","CVE-2023-5800"},

  // Bosch
  {"bosch","CVE-2023-39509"}, {"bosch","CVE-2024-33618"},
  {"bosch","CVE-2019-6957"}, {"bosch","CVE-2019-6958"},
  {"bosch","CVE-2018-20299"},

  // Samsung / Hanwha Vision
  {"samsung","CVE-2023-5747"}, {"samsung","CVE-2023-5037"},
  {"samsung","CVE-2023-5038"}, {"samsung","CVE-2024-41882"},
  {"samsung","CVE-2024-41883"}, {"samsung","CVE-2024-41884"},
  {"samsung","CVE-2024-41885"}, {"samsung","CVE-2024-41886"},
  {"samsung","CVE-2024-41887"}, {"samsung","CVE-2023-6095"},
  {"samsung","CVE-2023-6096"},

  // Panasonic
  {"panasonic","CVE-2020-29193"}, {"panasonic","CVE-2020-29194"},
  {"panasonic","CVE-2022-4621"},

  // Vivotek
  {"vivotek","CVE-2024-26548"}, {"vivotek","CVE-2019-10256"},
  {"vivotek","CVE-2019-14457"}, {"vivotek","CVE-2019-14458"},

  // Sony
  {"sony","CVE-2018-3937"}, {"sony","CVE-2018-3938"},

  // CP Plus
  {"cp plus","CVE-2023-3704"}, {"cp plus","CVE-2023-3705"},
  {"cp plus","CVE-2024-3434"}
};

const size_t NB_CVE = sizeof(cveDB) / sizeof(cveDB[0]);

/**** Mots-clés serveurs / marques pour fingerprint rapide ****/
const char * const brandKeys_hikvision[] PROGMEM = {"hikvision","dvr","nvr"};
const char * const brandKeys_dahua[]     PROGMEM = {"dahua","dvr","nvr"};
const char * const brandKeys_axis[]      PROGMEM = {"axis","axis communications"};
const char * const brandKeys_sony[]      PROGMEM = {"sony","ipela"};
const char * const brandKeys_bosch[]     PROGMEM = {"bosch","security systems"};
const char * const brandKeys_samsung[]   PROGMEM = {"samsung","samsung techwin"};
const char * const brandKeys_panasonic[] PROGMEM = {"panasonic","network camera"};
const char * const brandKeys_vivotek[]   PROGMEM = {"vivotek","network camera"};
const char * const brandKeys_generic[]   PROGMEM = {"camera","webcam","surveillance","ip camera","network camera","dvr","nvr","recorder"};


// Trim util
void trimStringCCTV(String &s) {
  s.trim();
  // retire éventuel BOM UTF-8
  if (s.length() >= 3 && (uint8_t)s[0]==0xEF && (uint8_t)s[1]==0xBB && (uint8_t)s[2]==0xBF) {
    s.remove(0,3);
  }
}


/* ---------- Compact UI (240x135, text size 1.5) + SD summary ---------- */

struct UiCtx {
  IPAddress ip;
  String phase;
  std::vector<String> lines;   // last N lines on screen
  String report;               // full per-host summary (saved to SD)
} _ui;

static const int UI_W = 240, UI_H = 135;
static const int UI_TEXTSIZE = 15; // ~ line height with setTextSize(1.5)
static const int UI_HEADER_H = 3 * UI_TEXTSIZE;     // title + target + phase
static const int UI_CONTENT_Y = UI_HEADER_H + 2;    // content area start
static const int UI_CONTENT_H = UI_H - UI_HEADER_H;

int uiMaxLines() { return max(1, UI_CONTENT_H / UI_TEXTSIZE); }
bool g_scanFromSD = false;
void uiPrintAt(int16_t x, int16_t y, const String& s, uint16_t color) {
  M5.Display.setTextColor(color, TFT_BLACK);
  M5.Display.setCursor(x, y);
  M5.Display.print(s);
}

void uiDrawHeader() {
  M5.Display.fillRect(0, 0, UI_W, UI_HEADER_H, TFT_BLACK);
  M5.Display.setTextSize(1.5);
  uiPrintAt(0, 0, "CCTV ToolKit", menuTextFocusedColor);
  uiPrintAt(0, UI_TEXTSIZE, "Target: " + _ui.ip.toString(), menuTextUnFocusedColor);
  uiPrintAt(0, UI_TEXTSIZE * 2, "Phase: " + _ui.phase, menuTextFocusedColor);
}

void uiDrawContent() {
  M5.Display.fillRect(0, UI_CONTENT_Y, UI_W, UI_CONTENT_H, TFT_BLACK);
  M5.Display.setTextSize(1);
  int linesToShow = min((int)_ui.lines.size(), uiMaxLines());
  int start = (int)_ui.lines.size() - linesToShow;
  for (int i = 0; i < linesToShow; ++i) {
    uiPrintAt(0, UI_CONTENT_Y + i * UI_TEXTSIZE, _ui.lines[start + i], menuTextUnFocusedColor);
  }
}

void uiRefresh(int pct = -1, const String& label = "") {
  uiDrawHeader();
  uiDrawContent();
  M5.Display.display();
}
std::vector<String> loginCandidates;
void uiBeginHost(const IPAddress& ip) {
  _ui.ip = ip;
  _ui.phase = "Starting…";
  _ui.lines.clear();
  _ui.report = "";
  loginCandidates.clear(); // NEW
}

void uiPhase(const String& phase) {
  _ui.phase = phase;
  uiRefresh();
}

void uiReportOnly(const String& line) {
  _ui.report += line + "\n";
}

void uiAppend(const String& line, bool alsoInReport = true) {
  if ((int)_ui.lines.size() >= uiMaxLines()) _ui.lines.erase(_ui.lines.begin());
  _ui.lines.push_back(line);
  if (alsoInReport) _ui.report += line + "\n";
  uiDrawContent();
  M5.Display.display();
}

void uiEndHostAndSave() {
  bool saved = false;
  #ifdef SD_FAT_VERSION   // SdFat or standard SD both define SD
  #endif
  File f = SD.open("/evil/CCTV/CCTV_scan.txt", FILE_APPEND);
  if (!f) f = SD.open("/evil/CCTV/CCTV_scan.txt", FILE_WRITE);
  if (f) {
    f.println("----------------------------------------------------------------");
    f.printf("Target: %s\n", _ui.ip.toString().c_str());
    f.print(_ui.report);
    f.println();
    f.close();
    saved = true;
  }
  uiRefresh(100, "Done");
}

int countCVEsForBrand(const String& brand) {
  int n = 0;
  for (size_t i = 0; i < NB_CVE; ++i) {
    CVEEntry e; memcpy_P(&e, cveDB + i, sizeof(CVEEntry));
    if (brand.equalsIgnoreCase(e.brand)) ++n;
  }
  return n;
}

/* ---------- Helpers UI & IP ---------- */

int chooseScanModeMenu() {
  // 0 = Local (LAN), 1 = Single IP (WAN), 2 = From file (SD),
  // 3 = MJPEG Live Viewer, -1 = Cancel
  int index = 0;
  const int itemCount = 5 ;// ← augmenté
const char* items[itemCount] = {
    "Scan Local (LAN)",
    "Scan IP unique (WAN)",
    "Scan from file (SD)",
    "MJPEG Live Viewer (SD)",
    "Spycam Detector (WiFi)"
  };

  enterDebounce();
  bool need = true;

  while (true) {
    M5.update();
    cardUpdate();

    if (need) {
      M5.Display.clear();
      M5.Display.setTextSize(1.5);
      M5.Display.setCursor(5, 5);
      M5.Display.setTextColor(menuTextFocusedColor, menuBackgroundColor);
      M5.Display.println("CCTV ToolKit - Mode");
      M5.Display.println("--------------------------");
      for (int i = 0; i < itemCount; ++i) {
        if (i == index) {
          M5.Display.setTextColor(menuTextFocusedColor);
          M5.Display.fillRect(0, 30 + i*16, M5.Display.width(), 16, menuSelectedBackgroundColor);
        } else {
          M5.Display.setTextColor(menuTextUnFocusedColor, TFT_BLACK);
        }
        M5.Display.setCursor(6, 30 + i*16);
        M5.Display.println(items[i]);
      }
      M5.Display.setTextColor(menuTextUnFocusedColor, TFT_BLACK);
      M5.Display.setCursor(5, M5.Display.height()-10);
      M5.Display.println(" ^/ v / ENTER / BACKSPACE");
      M5.Display.display();
      need = false;
    }

    if (kp(';')) { index = (index - 1 + itemCount) % itemCount; need = true; delay(150); } // haut
    if (kp('.')) { index = (index + 1) % itemCount;           need = true; delay(150); } // bas

    if (kp(KEY_ENTER))      { return index; }
    if (kp(KEY_BACKSPACE))  { return -1; }
    delay(10);
  }
}



bool promptIPv4(IPAddress& out) {
  M5.Display.clear();
  M5.Display.setTextColor(menuTextUnFocusedColor, TFT_BLACK);
  M5.Display.setTextSize(1.5);
  M5.Display.setCursor(5, 10);
  M5.Display.println("Entrer IP (ex: 8.8.8.8)");
  M5.Display.display();

  String s = getUserInput();
  if (!out.fromString(s)) {
    M5.Display.clear();
    M5.Display.setCursor(5, 10);
    M5.Display.println("IP Adress invalid.");
    M5.Display.display();
    delay(1200);
    return false;
  }
  return true;
}

bool headerContainsAny(const String& hdr, const char * const * keys, size_t n) {
  String h = hdr; h.toLowerCase();
  for (size_t i = 0; i < n; ++i) {
    const char* kw = reinterpret_cast<const char*>(pgm_read_ptr(&keys[i]));
    if (h.indexOf(kw) >= 0) return true;
  }
  return false;
}

/* Requêtes GET avec headers + lecture corps limitée à 512 B */
bool httpRequest(IPAddress ip, uint16_t port, const char* path, String& respHdr, String& first512) {
  HTTPClient http;
  WiFiClient cli;
  WiFiClientSecure tls;
  
  String fullUrl = String(protoFromPort(port)) + "://" + ip.toString() + ":" + port + path;
  httpBeginAuto(http, cli, tls, fullUrl);

  // HTTPClient only retains headers registered before the request: without this,
  // http.header("Server") is always empty and isCamera()'s brand fingerprint by
  // Server header is dead code.
  const char* hdrKeys[] = {"Server"};
  http.collectHeaders(hdrKeys, 1);

  int code = http.GET();
  if (code < 0) { http.end(); return false; }

  respHdr  = http.header("Server");

  first512 = "";
  Stream* s = http.getStreamPtr();
  uint32_t t0 = millis();
  while (s->available() == 0 && millis() - t0 < 300) delay(10);
  while (s->available() && first512.length() < 512) {
    char c = (char)s->read();
    first512 += c;
  }

  http.end();
  return true;
}

void local_scan_CCTV() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    waitAndReturnToMenu("Not connected...");
    return;
  }

  enterDebounce();
  hostslistCCTV.clear();

  M5.Display.setTextColor(menuTextUnFocusedColor, TFT_BLACK);
  M5.Display.setTextSize(1.5);

  IPAddress subnetMask = WiFi.subnetMask();
  IPAddress network = WiFi.localIP(); network[3] = 0;

  M5.Display.clear();
  int numHosts = 254 - subnetMask[3];
  M5.Display.setCursor(5, M5.Display.height() / 2);
  M5.Display.println("Probing " + String(numHosts) + " hosts with ARP");
  M5.Display.println("       please wait...");

  char base_ip[16];
  sprintf(base_ip, "%d.%d.%d.", network[0], network[1], network[2]);

  send_arp(base_ip, hostslistCCTV);
  read_arp_table(base_ip, 1, numHosts, hostslistCCTV);

  bool foundHosts = !hostslistCCTV.empty();

  for (int i = 1; i <= numHosts; i++) {
    cardUpdate();
    if (kp(KEY_ENTER)) break;
    IPAddress currentIP = network; currentIP[3] = i;
    if (arpRequest(currentIP)) {
      hostslistCCTV.push_back(currentIP);
      foundHosts = true;
      logScanResult("Host : " + currentIP.toString());
    }
  }

  if (!foundHosts) {
    M5.Display.println("No hosts found.");
    delay(1500);
    waitAndReturnToMenu("No hosts found.");
    return;
  }
}

/* Test rapide d’un port */
bool isPortOpen(IPAddress ip, uint16_t port, uint32_t tout = 1000) {
  WiFiClient client;
  bool ok = connectWithTimeout(client, ip, port, tout);
  if (ok) client.stop();
  return ok;
}

std::vector<uint16_t> scanCameraPorts(IPAddress ip) {
  uiPhase("Port scan");
  Serial.printf("-- Starting Port Scan --\n");
  std::vector<uint16_t> open;
  String openList = "";

  for (size_t i = 0; i < NB_CAMERA_PORTS; ++i) {
    uint16_t p = pgm_read_word(&cameraPorts[i]);

    Serial.printf("[TEST] %s:%u\n", ip.toString().c_str(), p);
    if (isPortOpen(ip, p, 750)) {
      open.push_back(p);
      if (openList.length()) openList += ",";
      openList += String(p);

      Serial.printf("-[OPEN] %s:%u\n", ip.toString().c_str(), p);
      logScanResult(ip.toString() + ":" + String(p));
      uiAppend("Open port: " + String(p), false);
    }

    cardUpdate();
    if (kp(KEY_ENTER) || kp(KEY_BACKSPACE)) break;
    delay(6);
  }

  if (open.empty()) {
      uiAppend("Open ports: none");
      Serial.println("Open ports: none");
  } else {
      uiAppend("Ports: " + openList);
      Serial.println("[PORT] Ports: " + openList);
  }
  return open;
}

static const char* const LIVE_LIST_PATH = "/evil/CCTV/CCTV_live.txt";

void appendMjpegToLiveList(const IPAddress& ip, uint16_t port, const char* path) {
  ensureCCTVDir();
  String url  = "http://" + ip.toString() + ":" + String(port) + path;

  // éviter doublons
  if (fileContainsToken(LIVE_LIST_PATH, url)) return;

  File f = SD.open(LIVE_LIST_PATH, FILE_APPEND);
  if (!f) f = SD.open(LIVE_LIST_PATH, FILE_WRITE);
  if (f) {
    String line = ip.toString() + " | " + url;
    f.println(line);
    f.close();
    uiAppend("[+] CCTV_live: " + line, false);
    Serial.printf("[CCTV_LIVE] %s\n", line.c_str());
  } else {
    uiAppend("[x] Cannot write CCTV_live.txt", false);
  }
}

int httpOk = 0;
void findLoginPages(IPAddress ip, const std::vector<uint16_t>& ports) {
  uiPhase("Finding login pages");
    Serial.printf("-- Starting Login Pages Finder --\n");
  int found = 0;

  for (uint16_t p : ports) {
    if (!isHttpLikePort(p)) continue;

    for (size_t k = 0; k < NB_CAMERA_PATHS; ++k) {
      const char* path = reinterpret_cast<const char*>(pgm_read_ptr(&cameraPaths[k]));
      HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
      String fullUrl = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + path;

      Serial.printf("[TEST] %s\n", fullUrl.c_str());
      httpBeginAuto(http, cli, tls, fullUrl);
      http.setTimeout(2000);

      int code = http.sendRequest("HEAD");
      http.end();

      if (code == 200) {
        Serial.printf("[LOGIN] %s (HTTP %d)\n", fullUrl.c_str(), code);
        logScanResult("[LOGIN] " + fullUrl);
        uiAppend(fullUrl + " (HTTP:" + code + ")", true);
        ++found;

        String pth(path);
        bool dup = false;
        for (auto &s : loginCandidates) { if (s == pth) { dup = true; break; } }
        if (!dup) loginCandidates.push_back(pth);
      }

      cardUpdate();
      if (kp(KEY_ENTER) ||
          kp(KEY_BACKSPACE)) {
        uiAppend("Login pages: " + String(found));
        return;
      }
    }
  }
  uiAppend("Login pages: " + String(found));
}





void lookupCVEs(const String& brand) {
  for (size_t i = 0; i < NB_CVE; ++i) {
    CVEEntry e;
    memcpy_P(&e, cveDB + i, sizeof(CVEEntry));
    if (brand.equalsIgnoreCase(e.brand)) {
      Serial.printf("   → %s\n", e.cve);
      logScanResult("CVE " + String(e.cve));
    }
  }
}

void printCveLinks(const String& brand) {
  Serial.printf("[🛡] Known CVEs for %s:\n", brand.c_str());
  for (size_t i = 0; i < NB_CVE; ++i) {
    CVEEntry e; memcpy_P(&e, cveDB + i, sizeof(CVEEntry));
    if (brand.equalsIgnoreCase(e.brand)) {
      Serial.printf("   https://nvd.nist.gov/vuln/detail/%s\n", e.cve);
    }
  }
}

#define MAX_USER_LEN 15
#define MAX_PASS_LEN 32

// fichier des identifiants (SD)
static const char* CREDS_FILE = "/evil/CCTV/CCTV_credentials.txt";

struct Credential {
  char user[MAX_USER_LEN];
  char pass[MAX_PASS_LEN];
};

void testDefaultCreds(IPAddress ip, const std::vector<uint16_t>& ports) {
  uiPhase("Default passwords");
    Serial.printf("-- Starting Default Password check --\n");

  if (!SD.exists(CREDS_FILE)) {
    Serial.println("[×] credentials.txt missing.");
    uiAppend("[x] credentials.txt missing.");
    return;
  }

  File f = SD.open(CREDS_FILE, FILE_READ);
  if (!f) { uiAppend("[x] Cannot open credentials.txt"); return; }

  // --- NEW: fallback si rien n’a été détecté avant
  static const char* DEFAULT_ENDPOINTS[] = { "/", "/login", "/admin", "/cgi-bin/login", "/index.html" };
  std::vector<String> fallbackEP;
  if (loginCandidates.empty()) {
    for (size_t i = 0; i < sizeof(DEFAULT_ENDPOINTS)/sizeof(DEFAULT_ENDPOINTS[0]); ++i) {
      fallbackEP.emplace_back(DEFAULT_ENDPOINTS[i]);
    }
  }
  const std::vector<String>& paths = loginCandidates.empty() ? fallbackEP : loginCandidates;
  const size_t N_ENDPOINTS = paths.size();

  // --- NEW: tableau de skip dynamique [ports.size()][paths.size()]
  std::vector<std::vector<bool>> skipPath(ports.size(), std::vector<bool>(N_ENDPOINTS, false));

  auto portIndex = [&](uint16_t port) -> int {
    for (size_t i = 0; i < ports.size(); ++i) if (ports[i] == port) return (int)i;
    return -1;
  };

  char line[160];
  bool success = false;
  Serial.println("[INFO] Starting credentials test...");

  // --- Phase 1 : préflight des chemins (un seul passage)
  for (uint16_t port : ports) {
    int pIdx = portIndex(port);
    if (pIdx < 0 || !isHttpLikePort(port)) continue;

    for (size_t i = 0; i < N_ENDPOINTS; ++i) {
      String url = String(protoFromPort(port)) + "://" + ip.toString() + ":" + String(port) + paths[i];

      HTTPClient http0; WiFiClient cli0; WiFiClientSecure tls0;
      const char* hdrKeys[] = {"WWW-Authenticate"};
      http0.collectHeaders(hdrKeys, 1);
      httpBeginAuto(http0, cli0, tls0, url);
      int code0 = http0.GET();
      String www = http0.header("WWW-Authenticate");
      http0.end();

      bool needsAuth = (code0 == 401 || code0 == 403 || www.length() > 0);
      if (!needsAuth) {
        skipPath[pIdx][i] = true;
        Serial.printf("[SKIP] No auth needed at %s\n", url.c_str());
      }
    }
  }

  // --- Phase 2 : test des credentials uniquement sur les paths protégés
  while (f.available()) {
    size_t len = f.readBytesUntil('\n', line, sizeof(line) - 1);
    line[len] = '\0';

    char* p = strchr(line, '\r'); if (p) *p = '\0';
    p = strchr(line, '#');        if (p) *p = '\0';

    char* u = line; while (*u && isspace((uint8_t)*u)) u++;
    char* e = u + strlen(u); while (e > u && isspace((uint8_t)e[-1])) e--;
    *e = '\0';
    if (!*u) continue;

    char* sep = strpbrk(u, ":;,\t ");
    if (!sep) continue;
    *sep = '\0';
    char* pw = sep + 1; while (*pw && isspace((uint8_t)*pw)) pw++;

    Credential c;
    strncpy(c.user, u, MAX_USER_LEN - 1); c.user[MAX_USER_LEN - 1] = '\0';
    strncpy(c.pass, pw, MAX_PASS_LEN - 1); c.pass[MAX_PASS_LEN - 1] = '\0';

    for (uint16_t port : ports) {
      int pIdx = portIndex(port);
      if (pIdx < 0 || !isHttpLikePort(port)) continue;

      for (size_t i = 0; i < N_ENDPOINTS; ++i) {
        if (skipPath[pIdx][i]) continue;

        String url = String(protoFromPort(port)) + "://" + ip.toString() + ":" + String(port) + paths[i];
        Serial.printf("[TEST] Trying %s with %s:%s\n", url.c_str(), c.user, c.pass);

        HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
        httpBeginAuto(http, cli, tls, url);
        http.setAuthorization(c.user, c.pass);
        int code = http.GET();
        http.end();

        if (code == 200) {
          Serial.printf("[🔥] %s -> %s:%s OK!\n", url.c_str(), c.user, c.pass);
          logScanResult("[PASS] " + url + " " + String(c.user) + ":" + String(c.pass));
          uiAppend("Default creds: FOUND");
          uiReportOnly(url + "  " + String(c.user) + ":" + String(c.pass));
          success = true;
          f.close();
          return;
        }

        cardUpdate();
        if (kp(KEY_ENTER) || kp(KEY_BACKSPACE)) {
          uiAppend("Default creds: aborted");
          f.close();
          return;
        }
      }
    }
  }

  f.close();
  if (!success) {
    Serial.println("[×] No password found...");
    uiAppend("[x] No password found...");
  }
}






/* Fingerprint par marque */
bool fingerprintHikvision(IPAddress ip, uint16_t p) {
  HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
  String proto = protoFromPort(p);
  String url1 = proto + "://" + ip.toString() + ":" + String(p) + "/System/configurationFile";
  String url2 = proto + "://" + ip.toString() + ":" + String(p) + "/ISAPI/System/deviceInfo";

  // Tentative 1: deviceInfo
  httpBeginAuto(http, cli, tls, url2);
  int code = http.GET();
  if (code == 200) {
    String xml = http.getString();
    int pos = xml.indexOf("<model>"); if (pos >= 0) {
      String model = xml.substring(pos + 7, xml.indexOf("</model>", pos));
      Serial.printf("   Model: %s\n", model.c_str());
      logScanResult("Model " + model);
    }
    http.end();
    printCveLinks("hikvision");
    return true;
  }
  http.end();

  // Tentative 2: configurationFile (peut nécessiter auth)
  httpBeginAuto(http, cli, tls, url1);
  code = http.GET();
  if (code == 200) {
    Serial.printf("   OK: %s\n", url1.c_str());
    http.end();
    printCveLinks("hikvision");
    return true;
  }
  http.end();
  return false;
}

bool fingerprintDahua(IPAddress ip, uint16_t p) {
  HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
  String url = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + "/cgi-bin/magicBox.cgi?action=getSystemInfo";
  httpBeginAuto(http, cli, tls, url);
  int code = http.GET();
  if (code == 200) {
    Serial.printf("   OK: %s\n%s\n", url.c_str(), http.getString().c_str());
    http.end(); printCveLinks("dahua"); return true;
  }
  http.end(); return false;
}

bool fingerprintAxis(IPAddress ip, uint16_t p) {
  HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
  String url = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + "/axis-cgi/admin/param.cgi?action=list";
  httpBeginAuto(http, cli, tls, url);
  int code = http.GET();
  if (code == 200) {
    String txt = http.getString();
    Serial.printf("   OK: %s\n", url.c_str());

    // Parcours manuel des lignes (String n’a pas split)
    int start = 0;
    while (start <= (int)txt.length()) {
      int nl = txt.indexOf('\n', start);
      String line = (nl < 0) ? txt.substring(start) : txt.substring(start, nl);
      // Trim léger
      while (line.endsWith("\r")) line.remove(line.length()-1);

      if (line.indexOf("root.Brand")     >= 0 ||
          line.indexOf("root.Model")     >= 0 ||
          line.indexOf("root.Firmware")  >= 0) {
        Serial.printf("   %s\n", line.c_str());
      }

      if (nl < 0) break;
      start = nl + 1;
      cardUpdate();
      if (kp(KEY_BACKSPACE)) { http.end(); return true; }
    }

    http.end();
    printCveLinks("axis");
    return true;
  }
  http.end();
  return false;
}

bool fingerprintCPPlus(IPAddress ip, uint16_t p) {
  const char* eps[] = { "/", "/index.html", "/login", "/admin", "/cgi-bin", "/api", "/config" };
  for (const char* ep : eps) {
    HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
    String url = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + ep;
    httpBeginAuto(http, cli, tls, url);
    int code = http.GET();
    if (code == 200) {
      String content = http.getString(); String low = content; low.toLowerCase();
      Serial.printf("   OK: %s\n", url.c_str());
      if (low.indexOf("uvr-0401e1")>=0 || low.indexOf("uvr0401e1")>=0) Serial.println("   Model: CP-UVR-0401E1-IC2");
      if (low.indexOf("cp plus")>=0 || low.indexOf("cpplus")>=0) Serial.println("   Brand: CP Plus");
      if (low.indexOf("dvr")>=0) Serial.println("   Device: DVR");
      http.end(); printCveLinks("cp plus"); return true;
    }
    http.end();
    cardUpdate(); if (kp(KEY_BACKSPACE)) return false;
  }
  return false;
}

/* Fingerprint générique (essaie plusieurs endpoints usuels) */
bool fingerprintGeneric(IPAddress ip, uint16_t p) {
  const char* eps[] = {
    "/System/configurationFile", "/ISAPI/System/deviceInfo",
    "/cgi-bin/magicBox.cgi?action=getSystemInfo", "/axis-cgi/admin/param.cgi?action=list",
    "/", "/index.html", "/login", "/admin", "/cgi-bin", "/api", "/config"
  };
  for (const char* ep : eps) {
    HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
    String url = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + ep;

    // (Optionnel) collecter quelques entêtes
    // const char* hdrKeys[] = {"Server","Content-Type","WWW-Authenticate"};
    // http.collectHeaders(hdrKeys, 3);

    httpBeginAuto(http, cli, tls, url);
    int code = http.GET();
    if (code == 200) {
      String txt = http.getString();
      Serial.printf("   OK: %s\n", url.c_str());

      String t = txt;
      // t += " "; t += http.header("Server");
      // t += " "; t += http.header("Content-Type");
      // t += " "; t += http.header("WWW-Authenticate");
      t.toLowerCase();

      if (t.indexOf("hikvision")>=0) { http.end(); printCveLinks("hikvision"); return true; }
      if (t.indexOf("dahua")>=0)     { http.end(); printCveLinks("dahua");     return true; }
      if (t.indexOf("axis")>=0)      { http.end(); printCveLinks("axis");      return true; }
      if (t.indexOf("cp plus")>=0 || t.indexOf("cp-plus")>=0 || t.indexOf("cpplus")>=0 || t.indexOf("cp_plus")>=0) {
        http.end(); printCveLinks("cp plus"); return true;
      }
      http.end();
      return true; // endpoint répond quand même, utile pour logs
    }
    http.end();
    cardUpdate(); if (kp(KEY_BACKSPACE)) return false;
  }
  return false;
}

/* Fingerprint principal (appelle par marque) */
void fingerprintCamera(IPAddress ip, const std::vector<uint16_t>& ports, const String& brand) {
  uiPhase("Fingerprint & CVEs");
  Serial.printf("-- Fingerprint & CVEs --\n");
  if (brand.length()) uiAppend("Brand: " + brand);
  int cves = countCVEsForBrand(brand);
  if (cves > 0) uiAppend("Known CVEs: " + String(cves), false);

  Serial.printf("[FP] %s (%s)\n", ip.toString().c_str(), brand.c_str());
  lookupCVEs(brand);

  for (uint16_t p : ports) {
    bool done = false;
    if (brand == "Hikvision")      done = fingerprintHikvision(ip, p);
    else if (brand == "Dahua")     done = fingerprintDahua(ip, p);
    else if (brand == "Axis")      done = fingerprintAxis(ip, p);
    else if (brand == "CP Plus")   done = fingerprintCPPlus(ip, p);
    else                           done = fingerprintGeneric(ip, p);
    if (done) break;
    cardUpdate(); if (kp(KEY_BACKSPACE)) break;
  }
}

/* ---------- RTSP helpers robustes ---------- */

bool readLineWithTimeout(WiFiClient& c, String& line, uint32_t timeout_ms = 1500) {
  uint32_t t0 = millis();
  while (!c.available() && (millis() - t0) < timeout_ms) { delay(10); }
  if (!c.available()) return false;
  line = c.readStringUntil('\n');
  line.trim();
  return true;
}

String readBodyWithTimeout(WiFiClient& c, size_t max_bytes = 2048, uint32_t timeout_ms = 300) {
  String out;
  uint32_t t0 = millis();
  while ((millis() - t0) < timeout_ms && out.length() < (int)max_bytes) {
    while (c.available() && out.length() < (int)max_bytes) {
      out += (char)c.read();
    }
    delay(4);
  }
  return out;
}

/* Détecte la présence d'un service RTSP via OPTIONS * (RFC 2326) */
bool rtspServicePresent(IPAddress ip, uint16_t port, String* publicHeaderOut = nullptr) {
  WiFiClient client;
  if (!client.connect(ip, port, 1000)) return false;

  client.printf(
    "OPTIONS * RTSP/1.0\r\n"
    "CSeq: 1\r\n"
    "User-Agent: Evil-Cardputer\r\n"
    "\r\n"
  );

  String status;
  if (!readLineWithTimeout(client, status)) { client.stop(); return false; }
  bool ok = status.startsWith("RTSP/1.0 200");

  String line, publicLine;
  while (readLineWithTimeout(client, line)) {
    if (line.length() == 0) break;
    if (line.startsWith("Public:")) publicLine = line;
  }
  client.stop();

  if (ok && publicHeaderOut) *publicHeaderOut = publicLine;
  return ok;
}

/* DESCRIBE + vraie validation SDP (header + corps) */
bool rtspDescribe(IPAddress ip, uint16_t port, const char* path, int& codeOut, bool& sdpOut) {
  sdpOut = false; codeOut = -1;

  WiFiClient client;
  if (!client.connect(ip, port, 1000)) return false;

  String url = "rtsp://" + ip.toString() + ":" + String(port) + String(path);
  client.printf(
    "DESCRIBE %s RTSP/1.0\r\n"
    "CSeq: 2\r\n"
    "User-Agent: Evil-Cardputer\r\n"
    "Accept: application/sdp\r\n"
    "\r\n", url.c_str()
  );

  String status;
  if (!readLineWithTimeout(client, status)) { client.stop(); return false; }

  if (status.startsWith("RTSP/1.0 ")) {
    int sp = status.indexOf(' ');
    int sp2 = status.indexOf(' ', sp + 1);
    if (sp >= 0 && sp2 > sp) codeOut = status.substring(sp + 1, sp2).toInt();
  }

  // Lire headers
  String line, ct; int cl = -1;
  while (readLineWithTimeout(client, line)) {
    if (line.length() == 0) break;
    String low = line; low.toLowerCase();
    if (low.startsWith("content-type:")) ct = low;
    if (low.startsWith("content-length:")) cl = line.substring(line.indexOf(':')+1).toInt();
  }

  // Lire un bout du corps et valider grammaire SDP
  String body = readBodyWithTimeout(client, 2048, 600);
  client.stop();

  bool headerSdp = (ct.indexOf("application/sdp") >= 0 || ct.endsWith("/sdp"));
  bool looksSdp  = (body.indexOf("v=0") >= 0) && (body.indexOf("m=video") >= 0);
  if (headerSdp && looksSdp) sdpOut = true;

  return (codeOut > 0);
}

// Renvoie un nom de marque "propre" à partir du header RTSP "Server:"
String normalizeRtspBrandFromServer(const String& srvRaw) {
  String s = srvRaw; s.trim();
  String low = s; low.toLowerCase();

  if (low.indexOf("hipcam")        >= 0) return "Hipcam";
  if (low.indexOf("tvt")           >= 0) return "TVT";
  if (low.indexOf("ubnt")          >= 0 || low.indexOf("ubiquiti") >= 0) return "Ubiquiti";
  if (low.indexOf("gstreamer")     >= 0) return "GStreamer";
  if (low.indexOf("h264dvr")       >= 0) return "H264DVR";
  if (low.indexOf("rtprtspflyer")  >= 0) return "RtpRtspFlyer";
  if (low.indexOf("rtsp server")   >= 0 || low.indexOf("rtsp") >= 0) return "RTSP";

  // fallback: renvoie tel quel si on ne connaît pas
  return s.length() ? s : "RTSP";
}

bool isCamera(IPAddress ip, const std::vector<uint16_t>& ports, String& brandOut) {
  uiPhase("Detecting camera");
    Serial.printf("-- Starting Camera Detection --\n");

  // Liste des serveurs RTSP connus
  const char* rtspServerNames[] = {
    "H264DVR",
    "Hipcam RealServer",
    "TVT RTSP Server",
    "GStreamer RTSP server",
    "UBNT Streaming Server",
    "RtpRtspFlyer",
    "RTSP Server"
  };

  // Liste des commandes RTSP suffisantes pour considérer que c'est une caméra
  const char* rtspCommands[] = {
    "OPTIONS", "DESCRIBE", "PLAY", "PAUSE",
    "SETUP", "TEARDOWN", "SET_PARAMETER", "GET_PARAMETER"
  };

  // 1) Détection via HTTP
  for (uint16_t p : ports) {
    String server, body;
    // Skip the HTTP probe on non-HTTP ports (RTSP/RTMP/37777): a GET there just
    // burns the full timeout before falling through to the RTSP branch below.
    if (isHttpLikePort(p) && httpRequest(ip, p, "/", server, body)) {
      String lowServer = server; lowServer.toLowerCase();
      String lowBody   = body;   lowBody.toLowerCase();

      if (server.length()) {
        Serial.printf("[FP] HTTP Server header from %s:%u → %s\n", ip.toString().c_str(), p, server.c_str());
        logScanResult("[SERVER] HTTP " + ip.toString() + ":" + String(p) + " " + server);
      }

      if (headerContainsAny(lowServer, brandKeys_hikvision, sizeof(brandKeys_hikvision)/sizeof(brandKeys_hikvision[0]))) { brandOut = "Hikvision"; return true; }
      if (headerContainsAny(lowServer, brandKeys_dahua,     sizeof(brandKeys_dahua)/sizeof(brandKeys_dahua[0])))         { brandOut = "Dahua";     return true; }
      if (headerContainsAny(lowServer, brandKeys_axis,      sizeof(brandKeys_axis)/sizeof(brandKeys_axis[0])))          { brandOut = "Axis";      return true; }
      if (headerContainsAny(lowServer, brandKeys_sony,      sizeof(brandKeys_sony)/sizeof(brandKeys_sony[0])))          { brandOut = "Sony";      return true; }
      if (headerContainsAny(lowServer, brandKeys_bosch,     sizeof(brandKeys_bosch)/sizeof(brandKeys_bosch[0])))        { brandOut = "Bosch";     return true; }
      if (headerContainsAny(lowServer, brandKeys_samsung,   sizeof(brandKeys_samsung)/sizeof(brandKeys_samsung[0])))    { brandOut = "Samsung";   return true; }
      if (headerContainsAny(lowServer, brandKeys_panasonic, sizeof(brandKeys_panasonic)/sizeof(brandKeys_panasonic[0]))) { brandOut = "Panasonic"; return true; }
      if (headerContainsAny(lowServer, brandKeys_vivotek,   sizeof(brandKeys_vivotek)/sizeof(brandKeys_vivotek[0])))    { brandOut = "Vivotek";   return true; }

      if (lowBody.indexOf("cp plus")>=0 || lowBody.indexOf("cp-plus")>=0 || lowBody.indexOf("cpplus")>=0) {
        brandOut = "CP Plus"; return true;
      }

      if (headerContainsAny(lowServer, brandKeys_generic, sizeof(brandKeys_generic)/sizeof(brandKeys_generic[0])) ||
          lowBody.indexOf("camera")>=0 || lowBody.indexOf("webcam")>=0 ||
          lowBody.indexOf("surveillance")>=0 || lowBody.indexOf("stream")>=0 || lowBody.indexOf("video")>=0) {
        brandOut = "Unknown cam"; return true;
      }
    }

    // 2) Détection via RTSP
    if (p == 554 || p == 8554 || p == 10554 || p == 1554 || p == 2554 ||
        p == 3554 || p == 4554 || p == 5554 || p == 6554 || p == 7554 || p == 9554) {

      WiFiClient rtspCli;
      if (rtspCli.connect(ip, p)) {
        rtspCli.printf("OPTIONS rtsp://%s:%u/ RTSP/1.0\r\nCSeq: 1\r\n\r\n", ip.toString().c_str(), p);
        unsigned long start = millis();
        while (rtspCli.connected() && millis() - start < 500) {
          while (rtspCli.available()) {
            String line = rtspCli.readStringUntil('\n');
            line.trim();

            // Détection Server:
            if (line.startsWith("Server:") || line.startsWith("server:")) {
              String srv = line.substring(line.indexOf(':') + 1);
              srv.trim();

              // Log la valeur brute du header Server:
              Serial.printf("[FP] RTSP Server header from %s:%u → %s\n", ip.toString().c_str(), p, srv.c_str());
              logScanResult("[SERVER] RTSP " + ip.toString() + ":" + String(p) + " " + srv);

              // Vérification des patterns connus
              String srvLow = srv; srvLow.toLowerCase();
              bool matched = false;
              const char* matchedPattern = nullptr;

              for (size_t i = 0; i < sizeof(rtspServerNames)/sizeof(rtspServerNames[0]); ++i) {
                String ref = rtspServerNames[i]; ref.toLowerCase();
                if (srvLow.indexOf(ref) >= 0) {
                  matched = true;
                  matchedPattern = rtspServerNames[i];
                  break;
                }
              }
              if (!matched && srvLow.indexOf("rtsp") >= 0) {
                matched = true;
                matchedPattern = "*rtsp*";
              }

              if (matched) {
                String norm = normalizeRtspBrandFromServer(srv);
                brandOut = norm;                       // <<—— donne “Hipcam”, “TVT”, “Ubiquiti”, etc.
                uiAppend("Type: " + srv);             // affichage cohérent
                Serial.printf("[BRAND] RTSP brand → %s\n", norm.c_str());
                logScanResult("[BRAND] " + norm);
                rtspCli.stop();
                return true;
              }

            }

            // Détection Public:
            if (line.startsWith("Public:") || line.startsWith("public:")) {
              String pub = line.substring(line.indexOf(':') + 1);
              pub.trim();
              Serial.printf("[FP] RTSP Public from %s:%u → %s\n", ip.toString().c_str(), p, pub.c_str());

              String pubLow = pub; pubLow.toLowerCase();
              for (size_t i = 0; i < sizeof(rtspCommands)/sizeof(rtspCommands[0]); ++i) {
                String cmd = rtspCommands[i]; cmd.toLowerCase();
                if (pubLow.indexOf(cmd) >= 0) {
                  Serial.printf("[MATCH] RTSP Public contains '%s' at %s:%u\n", rtspCommands[i], ip.toString().c_str(), p);
                  logScanResult("[RTSP-PUBLIC] " + ip.toString() + ":" + String(p) +
                                " contains " + rtspCommands[i]);
                  uiAppend("Type: Camera (RTSP Public: " + String(rtspCommands[i]) + ")");
                  brandOut = "RTSP Camera";
                  rtspCli.stop();
                  return true;
                }
              }
            }
          }
        }
        rtspCli.stop();
      }
    }

    cardUpdate();
    if (kp(KEY_BACKSPACE)) return false;
  }

  return false;
}


// Fonction pour identifier si le port est susceptible de servir un site web
bool isHttpLikePort(uint16_t p) {
  // ports explicitement NON-HTTP
  switch (p) {
    // RTSP
    case 554: case 8554: case 10554: case 1554: case 2554:
    case 3554: case 4554: case 5554: case 6554: case 7554: case 9554:
      return false;

    // RTMP
    case 1935: case 1936: case 1937: case 1938: case 1939:
      return false;

    // ONVIF discovery (UDP) + DVR propriétaires
    case 3702: case 37777:
      return false;
  }

  // tous les autres (web/http-like) → on garde
  return true;
}

/* ---------- RTSP helpers: path aléatoire pour anti faux-positifs ---------- */
String makeRandomInvalidRtspPath() {
  // génère un chemin invalide style "/A1B2C3D4"
  uint32_t r = (uint32_t)(millis() ^ random(0x7fffffff));
  char buf[16];
  snprintf(buf, sizeof(buf), "/%08lx", (unsigned long)r);
  return String(buf);
}

bool fileContainsToken(const char* path, const String& token) {
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  bool found = false;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.indexOf(token) >= 0) { found = true; break; }
  }
  f.close();
  return found;
}

void ensureCCTVDir() {
  if (!SD.exists("/evil/CCTV")) SD.mkdir("/evil/CCTV");
  if (!SD.exists(LIVE_LIST_PATH)) {
    File f = SD.open(LIVE_LIST_PATH, FILE_WRITE);
    if (f) { f.println("# name | url"); f.close(); }
  }
}


void uiText(int x, int y, const char* s, uint32_t fg = TFT_WHITE, uint32_t bg = TFT_BLACK) {
  M5.Display.setTextColor(fg, bg);
  M5.Display.setCursor(x, y);
  M5.Display.print(s);
}

void detectStreams(IPAddress ip, const std::vector<uint16_t>& ports) {
  uiPhase("Checking streams");
  Serial.printf("-- Starting Check Streams --\n");

  // Chemins RTSP plausibles (réduits pour limiter le bruit)
  static const char* rtspPaths[] = {
    "/live", "/live.sdp", "/h264", "/h264.sdp", "/mpeg4",
    "/stream1", "/stream2", "/main", "/sub",
    "/1", "/ch0_0.264",
    "/Streaming/Channels/1", "/Streaming/Channels/101",
    "/onvif/streaming/channels/1",
    "/axis-media/media.amp",
    "/cam/realmonitor?channel=1&subtype=0"
  };

  // Chemins HTTP indicatifs (mjpeg/snapshot/etc.)
  static const char* httpStreamPaths[] = {
    // Axis
    "/axis-cgi/mjpg/video.cgi",
  
    // Foscam / D-Link / EasyN
    "/mjpeg.cgi",
    "/video/mjpg.cgi",
    "/videostream.cgi",
  
    // Edimax / Intellinet / TP-Link / Trendnet / Vivotek
    "/mjpg/video.mjpg",
    "/jpg/image.jpg",
    "/snapshot.cgi",
    "/image.jpg",
    "/cgi-bin/video.jpg",
    "/cgi-bin/viewer/video.jpg",
  
    // Panasonic
    "/SnapshotJPEG",
    "/cgi-bin/nphMotionJpeg",
  
    // Mobotix
    "/faststream.jpg",
    "/control/faststream.jpg",
  
    // Génériques
    "/video",
    "/stream",
    "/stream.jpg",
    "/video.jpg",
    "/liveimg.cgi",
    "/now.jpg",
    "/image",
    "/oneshotimage.jpg",
  
    // ONVIF (services, non MJPEG mais utile)
    "/onvif/device_service",
    "/onvif/streaming"
  };


  int rtmpOk = 0;
  std::vector<String> rtspFound;      // pour sauvegarde SD
  std::vector<String> rtspProtected;  // 401 → utile à l’audit

  // 1) RTSP : OPTIONS * puis DESCRIBE (avec anti faux-positifs)
  for (uint16_t p : ports) {
    bool isRtspPort = (p == 554 || p == 8554 || p == 10554 || p == 1554 || p == 2554 ||
                       p == 3554 || p == 4554 || p == 5554 || p == 6554 || p == 7554 || p == 9554);
    if (!isRtspPort) continue;

    String publicHdr;
    if (rtspServicePresent(ip, p, &publicHdr)) {
      
      // Serial existant
      Serial.printf("[RTSP] service present at %s:%u  %s\n", ip.toString().c_str(), p, publicHdr.length() ? publicHdr.c_str() : "");
      logScanResult("[RTSP] service " + ip.toString() + ":" + String(p));
      
      // Écran (même style)
      uiAppend(String("[RTSP] service: ") + ip.toString() + ":" + String(p));
      uiAppend(publicHdr.length() ? (publicHdr) : "");
      uiAppend(" ");
      
      // Anti faux-positifs : tester un chemin aléatoire incohérent
      String garbage = makeRandomInvalidRtspPath();
      int garbageCode = -1; bool garbageSdp = false;
      if (rtspDescribe(ip, p, garbage.c_str(), garbageCode, garbageSdp) && garbageCode == 200 && garbageSdp) {
        
        // Random path renvoie 200 (SDP) → faux positif probable
        Serial.printf("[?] RTSP %s:%u%s -> 200 (SDP) on random path → check root / false positive likely\n", ip.toString().c_str(), p, garbage.c_str());
        uiAppend("rtsp://" + String(ip.toString() + ":" + String(p) + garbage + " (200)"));
        String genericRtsp = "rtsp://" + ip.toString() + ":" + String(p) + "/";
        bool already = false;
        for (const auto& u : rtspFound) { if (u == genericRtsp) { already = true; break; } }
        if (!already) {
          rtspFound.push_back(genericRtsp);
          logScanResult("[RTSP] " + ip.toString() + ":" + String(p) + "/ 200/SDP");
          uiAppend("rtsp://" + ip.toString() + ":" + String(p) + "/ -> 200 !");
          rtspFound.push_back("rtsp://" + ip.toString() + ":" + String(p) + "/");
        }
        if (g_scanFromSD) {
          Serial.println("[RTSP] SD mode → auto-skip known paths (no popup).");
          logScanResult("[RTSP] rtsp://" + ip.toString() + ":" + String(p) + "/");
          goto AFTER_RTSP_PORT_SCAN;
        } else {
          // Interactif : proposer de continuer le crawl ou pas
          bool go = confirmPopup("Random path returned 200\nFalse positive likely\nContinue crawling?");
          if (!go) {
            uiRefresh();
            Serial.println("[RTSP] Known-paths scan canceled by user (anti false-positive).");
            logScanResult("[RTSP] rtsp://" + ip.toString() + ":" + String(p) + "/");
            goto AFTER_RTSP_PORT_SCAN;
          }
        }
      }

      // Tenter des DESCRIBE sur plusieurs chemins connus
      for (const char* path : rtspPaths) {
        int code = -1; bool sdp = false;
        if (!rtspDescribe(ip, p, path, code, sdp)) continue;
        Serial.printf("[TEST] rtsp://%s:%u%s\n",ip.toString().c_str(), p, path);

        if (code == 200 && sdp) {
          // Serial + log
          Serial.printf("[🎥] RTSP %s:%u%s -> 200 (SDP)\n",
                        ip.toString().c_str(), p, path);
          logScanResult("[RTSP] " + ip.toString() + ":" + String(p) + path + " 200/SDP");
          // Écran + SD (liste)
          uiAppend("rtsp://" + ip.toString() + ":" + String(p) + path + " -> 200");
          rtspFound.push_back("rtsp://" + ip.toString() + ":" + String(p) + String(path));
        } else if (code == 401) {
          Serial.printf("[🔐] RTSP %s:%u%s -> 401 (auth required)\n",
                        ip.toString().c_str(), p, path);
          logScanResult("[RTSP] " + ip.toString() + ":" + String(p) + path + " 401");
          uiAppend(ip.toString() + ":" + String(p) + path + " -> 401 (auth required)");
          rtspProtected.push_back("rtsp://" + ip.toString() + ":" + String(p) + String(path) + "  [401]");
        } else if (code > 0) {
          Serial.printf("[ℹ] RTSP %s:%u%s -> %d\n", ip.toString().c_str(), p, path, code);
        }

        cardUpdate();
        if (kp(KEY_ENTER) || kp(KEY_BACKSPACE)) return;
      }
    }
AFTER_RTSP_PORT_SCAN:
    cardUpdate();
    if (kp(KEY_ENTER) || kp(KEY_BACKSPACE)) return;
  }

  for (uint16_t p : ports) {
    for (const char* path : httpStreamPaths) {
      HTTPClient http; WiFiClient cli; WiFiClientSecure tls;
  
      String url = String(protoFromPort(p)) + "://" + ip.toString() + ":" + String(p) + path;
      httpBeginAuto(http, cli, tls, url);
  
      // 👉 IMPORTANT: collecter les headers que tu veux pouvoir lire ensuite
      static const char* wantedHdrs[] = {
        "Content-Type", "Content-Length", "Transfer-Encoding",
        "WWW-Authenticate", "Server", "Cache-Control", "Pragma", "Expires", "Connection"
      };
      http.collectHeaders(wantedHdrs, sizeof(wantedHdrs)/sizeof(wantedHdrs[0]));
  
      // Optionnel: améliorer la négo côté firmware Axis
      http.addHeader("Accept", "multipart/x-mixed-replace,image/jpeg,*/*");
  
      int code = http.sendRequest("GET");
      Serial.printf("[TEST] %s (HTTP %d)\n", url.c_str(), code);
  
      if (code == 200) {
        String ct = http.header("Content-Type");
        if (ct.length() == 0) {
          // --\n-- Fallback: lire l’entête brut depuis le flux TCP
          WiFiClient* s = http.getStreamPtr();
          s->setTimeout(1000);
          String raw;
          Serial.println(F("===== RAW HTTP HEADERS ====="));
          while (s->connected()) {
            String line = s->readStringUntil('\n');
            if (line == "\r" || line.length() == 0) break; // fin des headers
            raw += line; raw += '\n';
            Serial.print(line);
          }
          Serial.println(F("===== END HEADERS ====="));
          // extraire Content-Type à la main (très simple, case-insensitive)
          int pos = raw.indexOf("Content-Type:");
          if (pos < 0) pos = raw.indexOf("content-type:");
          if (pos >= 0) {
            int eol = raw.indexOf('\n', pos);
            ct = raw.substring(pos + 13, eol);
            ct.trim();
          }
        }
  
        String lct = ct; lct.toLowerCase();
  
        bool looksVideo = false;
        for (size_t i = 0; i < NB_CT; i++) {
          const char* sig = reinterpret_cast<const char*>(pgm_read_ptr(&camContentTypes[i]));
          if (lct.indexOf(sig) >= 0) {
            Serial.print(F("[MATCH] signature: ")); Serial.println(sig);
            looksVideo = true;
            break;
          } else {
            Serial.print(F("[NO MATCH] ")); Serial.println(sig);
          }
        }
  
        // Plan B: si Content-Type absent/incorrect, détecter la boundary dans le corps
        if (!looksVideo) {
          WiFiClient* s = http.getStreamPtr();
          unsigned long t0 = millis();
          String firstKB;
          while (s->available() == 0 && (millis() - t0) < 1000) delay(10);
          while (s->available() && firstKB.length() < 2048) {
            firstKB += char(s->read());
          }
          if (firstKB.startsWith("--") && firstKB.indexOf("Content-Type:") > 0) {
            looksVideo = true;
            if (ct.length() == 0) ct = F("multipart/x-mixed-replace (inferred)");
          }
        }
  
        // --- LOG + comptage
        Serial.print(F("Content-Type: ")); Serial.println(ct);
        Serial.print(F("Video signature detected: "));
        Serial.println(looksVideo ? F("YES") : F("NO"));
  
        if (looksVideo) {
          appendMjpegToLiveList(ip, p, path);
          Serial.printf("[🎥] %s  (%s)\n", url.c_str(), ct.c_str());
          logScanResult("[STREAM] " + url + " (" + ct + ")");
          httpOk++;
        }
      } else if (code == 400) {
        Serial.printf("[x] %s  (400 Bad Request)\n", url.c_str());
        logScanResult("[400] " + url);
        http.end();
        M5.Display.fillRect(0, 0, M5.Display.height(), 10, TFT_BLACK);
        uiText(2, 0, "400 Bad Request", TFT_RED);
        delay(1000);
        return;
      }
  
      http.end();
      cardUpdate();
      if (kp(KEY_ENTER) ||
          kp(KEY_BACKSPACE)) return;
    }
  }



  // 3) RTMP : indicatif (ouvert/fermé)
  for (uint16_t p : ports) {
    if (p == 1935 || p == 1936 || p == 1937 || p == 1938 || p == 1939) {
      if (isPortOpen(ip, p, 250)) {
        Serial.printf("[📡] RTMP TCP open at %s:%u (manual test recommended)\n", ip.toString().c_str(), p);
        logScanResult("[RTMP] " + ip.toString() + ":" + String(p));
        rtmpOk++;
      }
    }
  }

  // —— Résumé UI concis
  uiAppend("Streams: RTSP " + String(rtspFound.size()) +
           "  HTTP " + String(httpOk) +
           "  RTMP " + String(rtmpOk));
           
  Serial.printf("Streams: RTSP %u  HTTP %u  RTMP %u\n",
          (unsigned)rtspFound.size(),
          (unsigned)httpOk,
          (unsigned)rtmpOk);

  // —— Sauvegarde dans le rapport (fichier SD via uiEndHostAndSave)
  if (!rtspFound.empty()) {
    uiReportOnly("RTSP accessible paths:");
    for (const String& u : rtspFound) uiReportOnly("  - " + u);
  } else {
    uiReportOnly("RTSP accessible paths: none");
  }

  if (!rtspProtected.empty()) {
    uiReportOnly("RTSP protected (auth required):");
    for (const String& u : rtspProtected) uiReportOnly("  - " + u);
  }
  httpOk == 0;
  delay(2000);
}



void showIpInfo(const String& publicIp) {
  if (publicIp.startsWith("10.") || publicIp.startsWith("192.168.")) return; // privé
  WiFiClientSecure tls;
  tls.setInsecure();
  HTTPClient http;
  http.setTimeout(3000);
  http.begin(tls, "https://ipinfo.io/" + publicIp + "/json");
  int code = http.GET();
  if (code == 200) {
    DynamicJsonDocument doc(768);
    deserializeJson(doc, http.getString());
    const char* city    = doc["city"]    | "?";
    const char* country = doc["country"] | "?";
    Serial.printf("[🌍] City: %s  Country: %s\n", city, country);
    if (doc["loc"]) {
      String loc = doc["loc"].as<String>(); // lat,lon
      Serial.printf("     Maps: https://www.google.com/maps?q=%s\n", loc.c_str());
      uiAppend("Geo: " + String(city) + ", " + String(country));
    } else {
      uiAppend("Geo: " + String(city) + ", " + String(country));
    }
  }
  http.end();
}



void processCCTVHost(const IPAddress& ip) {
  uiBeginHost(ip);
  Serial.printf("-------------------------------------------------\n[NEW] Testing %s\n---\n", ip.toString().c_str());

  // Geo (only for public IPs)
  uiPhase("OSINT / GeoIP");
  Serial.printf("-- OSINT / GeoIP --\n");
  showIpInfo(ip.toString());

  // 1) Ports
  auto openPorts = scanCameraPorts(ip);
  if (openPorts.empty()) {
    Serial.printf("[INFO] No camera ports open on %s\n", ip.toString().c_str());
    uiAppend("No camera ports open");
    uiEndHostAndSave();
    return;
  }

  // 2) Brand
  String brand;
  if (!isCamera(ip, openPorts, brand)) {
    Serial.printf("[INFO] %s : not seem to be a camera (heuristics)\n", ip.toString().c_str());
    uiAppend("Heuristics: not a camera?", false);
  }

  // Header line on TFT (small, concise)
  M5.Display.setTextSize(1);
  uiAppend("Targeting " + ip.toString() + " -> " + (brand.length()?brand:"(unknown)"), false);

  // 3) Fingerprint + CVE
  fingerprintCamera(ip, openPorts, brand);

  // 4) Login pages
  findLoginPages(ip, openPorts);

  // 5) Default creds
  testDefaultCreds(ip, openPorts);

  // 6) Streams
  detectStreams(ip, openPorts);

  // Save summary to SD
  uiEndHostAndSave();
}


/* ---------- Mode: scan local (LAN) ---------- */
void scanCCTVCamerasLocal() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    waitAndReturnToMenu("Not connected...");
    return; // retour au menu principal
  }
  local_scan_CCTV();   // Remplit hostslistCCTV par ARP
  std::vector<IPAddress> hosts = hostslistCCTV;

  if (hosts.empty()) {
    waitAndReturnToMenu("No hosts to scan");
    return;
  }

  for (const IPAddress& ip : hosts) {
    processCCTVHost(ip);
    cardUpdate();
    if (kp(KEY_BACKSPACE)) break; // retour menu
  }
  waitAndReturnToMenu("CCTV scan done");
}

/* ---------- Mode: IP unique (WAN) ---------- */
void scanCCTVCamerasSingleIP() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    waitAndReturnToMenu("Not connected...");
    return;
  }

  IPAddress target;
  if (!promptIPv4(target)) {
    waitAndReturnToMenu("Operation canceled");
    return;
  }

  // Exécuter le même pipeline que pour un hôte LAN
  processCCTVHost(target);
  waitAndReturnToMenu("CCTV scan (single IP) done");
}


constexpr const char* CCTV_FILE = "/evil/CCTV/CCTV_IP.txt";

bool loadIPsFromSD(const char* path, std::vector<IPAddress>& out) {
  out.clear();
  File f = SD.open(path, FILE_READ);
  if (!f) {
    Serial.printf("[!] File not found: %s\n", path);
    return false;
  }
  int total = 0, ok = 0, bad = 0;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();                 // supprime \r, espaces
    if (line.length() == 0) { ++total; continue; }
    IPAddress ip;
    if (ip.fromString(line)) {
      out.push_back(ip);
      ++ok;
    } else {
      ++bad;
      Serial.printf("[WARN] Ignoring invalid IP in file: %s\n", line.c_str());
    }
    ++total;
    cardUpdate();
    if (kp(KEY_BACKSPACE)) break;
  }
  f.close();
  Serial.printf("[INFO] Loaded %d IP(s) from %s (%d invalid)\n", ok, path, bad);
  return !out.empty();
}

void scanCCTVCamerasFromFile() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    waitAndReturnToMenu("Not connected...");
    return;
  }

  M5.Display.clear();
  M5.Display.setTextSize(1.5);
  M5.Display.setCursor(5, 5);
  M5.Display.println("Loading IPs from SD…");
  M5.Display.println(CCTV_FILE);
  M5.Display.display();

  std::vector<IPAddress> list;
  if (!loadIPsFromSD(CCTV_FILE, list)) {
    waitAndReturnToMenu("No IPs / file missing");
    return;
  }

  // --- NEW: activer mode SD (batch) ---
  g_scanFromSD = true;

  Serial.printf("[INFO] Scanning %u target(s) from file\n", (unsigned)list.size());
  int idx = 0;
  for (const IPAddress& ip : list) {
    ++idx;
    uiBeginHost(ip);
    uiPhase("From file (" + String(idx) + "/" + String((int)list.size()) + ")");
    processCCTVHost(ip);

    cardUpdate();
    if (kp(KEY_BACKSPACE)) break;
  }

  // --- NEW: désactiver mode SD avant de quitter ---
  g_scanFromSD = false;

  waitAndReturnToMenu("CCTV scan (file) done");
}




// chemin du fichier liste
static const char* CCTV_LIST_PATH = "/evil/CCTV/CCTV_live.txt";

// résolutions proposées
static const char* RES_LIST[] = { "160x120", "320x240"};
static const int   RES_COUNT  = 2;

// limites compression
static const int   COMP_MIN = 0;
static const int   COMP_MAX = 90;

// timeouts réseau / io
static const uint32_t CONNECT_TO_MS             = 8000; // TCP connect
static const uint32_t RW_TIMEOUT_MS             = 8000; // socket timeout par défaut
static const uint32_t READ_CHUNK_DEADLINE_MS    = 4000; // deadline par chunk
static const uint32_t STREAM_READY_TIMEOUT_MS   = 5000; // 5s: aucune réponse/handshake
static const uint32_t STREAM_NO_DATA_TIMEOUT_MS = 5000; // 5s: plus de data en lecture

static const size_t   IO_CHUNK = 3840;
static const size_t   MJPEG_MAX_FRAME      = 512 * 1024; // sanity cap: a bogus/huge Content-Length won't be read forever
static const uint32_t MJPEG_FRAME_DEADLINE_MS = 8000;    // total time budget for one frame (else drop + reconnect)

// fichiers temporaires
static const char* SD_TMP_DIR      = "/evil/tmp";
static const char* SD_FILE_A       = "/evil/tmp/mjpeg_a.jpg";
static const char* SD_FILE_B       = "/evil/tmp/mjpeg_b.jpg";
static const char* SPIFFS_FILE_A   = "/a.jpg";
static const char* SPIFFS_FILE_B   = "/b.jpg";

// écran Cardputer
static const int SCREEN_W = 240;
static const int SCREEN_H = 135;
static const int TOPBAR_H = 12;
//================================================

// -------- état global sélection menu ----------
static int  g_sel_stream  = 0;
static int  g_sel_res_idx = 1; // 0:160x120, 1:320x240
static int  g_sel_comp    = 70;

// ---- sprite pour décoder puis étirer ----
static LGFX_Sprite g_spr(&M5.Display);
static bool   g_spr_ready = false;
static int    g_spr_w = 0, g_spr_h = 0;

// ---- logging ----
#define MJLOG(...) do { Serial.printf("[MJPEG] " __VA_ARGS__); } while(0)

void uiPrintf(int x, int y, uint32_t fg, const char* fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  uiText(x, y, buf, fg);
}

// --------- NET UTILS ----------
int readLineCCTV(WiFiClient& c, char* buf, size_t maxlen) {
  int n = c.readBytesUntil('\n', buf, maxlen - 1);
  if (n <= 0) {
    buf[0] = 0;
    return 0;
  }
  while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) n--;
  buf[n] = 0;
  return n;
}
size_t readN(WiFiClient& c, uint8_t* dst, size_t n, uint32_t deadline_ms) {
  size_t got = 0; uint32_t last_progress = millis();
  while (got < n) {
    int r = c.read(dst + got, n - got);
    if (r > 0) {
      got += r;
      last_progress = millis();
    }
    else {
      if (millis() - last_progress > deadline_ms) break;
      delay(1);
    }
  }
  return got;
}

// ---------- URL ----------


bool parseUrl(const String& url, UrlParts& o) {
  o = UrlParts{};
  String u = url;
  if (u.startsWith("https://")) {
    o.https = true;
    o.port = 443;
    u.remove(0, 8);
  }
  else if (u.startsWith("http://")) {
    u.remove(0, 7);
  }
  int slash = u.indexOf('/');
  String hostport = (slash >= 0) ? u.substring(0, slash) : u;
  o.path = (slash >= 0) ? u.substring(slash) : "/";
  int colon = hostport.indexOf(':');
  if (colon >= 0) {
    o.host = hostport.substring(0, colon);
    o.port = hostport.substring(colon + 1).toInt();
  }
  else o.host = hostport;
  return o.host.length() > 0;
}
String extractBoundaryCI(const String& contentTypeRaw) {
  String low = contentTypeRaw; low.toLowerCase();
  int p = low.indexOf("boundary=");
  if (p < 0) return "";
  String val = contentTypeRaw.substring(p + 9);
  int sc = val.indexOf(';'); if (sc >= 0) val = val.substring(0, sc);
  val.trim();
  if (val.startsWith("\"") && val.endsWith("\"") && val.length() >= 2) val = val.substring(1, val.length() - 1);
  if (!val.startsWith("--")) val = "--" + val;
  return val;
}
bool sniffBoundary(WiFiClient& client, String& boundary_out, char* lineBuf, size_t lineBufLen, int maxLines = 12) {
  for (int i = 0; i < maxLines; ++i) {
    int n = readLineCCTV(client, lineBuf, lineBufLen);
    if (n <= 0) return false;
    if (lineBuf[0] == '-' && lineBuf[1] == '-') {
      boundary_out = String(lineBuf);
      boundary_out.trim();
      return true;
    }
  }
  return false;
}

// -------- JPEG size parser (SOF) --------
bool getJpegSize(fs::FS& fs, const char* path, int& outW, int& outH) {
  File f = fs.open(path, FILE_READ); if (!f) return false;
  auto read16 = [&](uint16_t &v)->bool { int a = f.read(), b = f.read(); if (a < 0 || b < 0) return false; v = ((uint16_t)a << 8) | b; return true; };
uint16_t soi; if (!read16(soi) || soi != 0xFFD8) {
    f.close();
    return false;
  }
  while (true) {
    int c; do {
      c = f.read();
      if (c < 0) {
        f.close();
        return false;
      }
    } while (c != 0xFF);
    do {
      c = f.read();
      if (c < 0) {
        f.close();
        return false;
      }
    } while (c == 0xFF);
    uint8_t marker = (uint8_t)c; if (marker == 0xD9 || marker == 0xDA) {
      f.close();
      return false;
    }
    uint16_t seglen; if (!read16(seglen) || seglen < 2) {
      f.close();
      return false;
    }
    if ((marker >= 0xC0 && marker <= 0xC3) || (marker >= 0xC5 && marker <= 0xC7) || (marker >= 0xC9 && marker <= 0xCB) || (marker >= 0xCD && marker <= 0xCF)) {
      int p = f.read(); uint16_t h, w; if (p < 0 || !read16(h) || !read16(w)) {
        f.close();
        return false;
      }
      outW = (int)w; outH = (int)h; f.close(); return true;
    } else {
      f.seek(f.position() + ((uint32_t)seglen - 2));
    }
  }
}

// ---------- Sprite / affichage ----------
void ensureSpriteSize(int w, int h) {
  if (!g_spr_ready || w != g_spr_w || h != g_spr_h) {
    if (g_spr_ready) g_spr.deleteSprite();
    g_spr.setColorDepth(16);
    g_spr.createSprite(w, h);
    g_spr_ready = true; g_spr_w = w; g_spr_h = h;
  }
}
void drawTopBar(const String& left, float fps) {
  M5.Display.fillRect(0, 0, SCREEN_W, TOPBAR_H, TFT_BLACK);
  M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
  M5.Display.setCursor(5, 1);
  M5.Display.print(left);
  char f[20]; snprintf(f, sizeof(f), "%.1f FPS", fps);
  int tw = M5.Display.textWidth(f);
  M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
  M5.Display.setCursor(SCREEN_W - tw - 2, 1);
  M5.Display.print(f);
}


void drawScaledJpg(fs::FS& fs, const char* filepath) {
  // Fenêtre utile
  const int viewX = 0;
  const int viewY = TOPBAR_H;
  const int viewW = SCREEN_W;
  const int viewH = SCREEN_H - TOPBAR_H;

  int jw = 0, jh = 0;
  if (!getJpegSize(fs, filepath, jw, jh)) return;   // ex: 320x240 ou 160x120

  // --- cible de décodage unifiée : 160x120 ---
  jpeg_div_t div = JPEG_DIV_NONE;
  int cw = 160, ch = 120;   // TAILLE CONTENU EXACTE voulue après décodage

  // Si la source est >= 320x240, on force une division par 2 -> 160x120 exact.
  // Sinon (160x120), on garde DIV_NONE pour ne pas réduire.
  if (jw >= 320 && jh >= 240) {
    div = JPEG_DIV_2;  // impose 1/2 au décodeur -> 160x120 pour 320x240
  } else {
    div = JPEG_DIV_NONE; // 160x120 natif
  }

  // --- sprite 16bpp à la TAILLE CONTENU ---
  g_spr.deleteSprite();
  g_spr.setColorDepth(16);
  if (!g_spr.createSprite(cw, ch)) return;

  // --- décodage à la taille EXACTE 160x120 (pas juste "bornes") ---
  g_spr.fillScreen(TFT_BLACK);
  drawJpgFS(g_spr, fs, filepath, 0, 0, cw, ch, 0, 0, div);

  // --- pivot au centre du contenu ---
  g_spr.setPivot(cw * 0.5f, ch * 0.5f);

  // --- étirement anisotrope vers 240x123 ---
  const float zx = (float)viewW / (float)cw;   // 240 / 160 = 1.5
  const float zy = (float)viewH / (float)ch;   // 123 / 120 ≈ 1.025
  const int   cx = viewX + viewW / 2;
  const int   cy = viewY + viewH / 2;

  M5.Display.setClipRect(viewX, viewY, viewW, viewH);
  g_spr.pushRotateZoom(&M5.Display, cx, cy, 0.0f, zx, zy);
  M5.Display.clearClipRect();

  g_spr.deleteSprite();
}

// ---------- Streams dynamiques depuis SD ----------

static std::vector<StreamItem> g_streams;

String trimBoth(const String& s) {
  String t = s; t.trim(); return t;
}
bool isCommentOrEmpty(const String& s) {
  if (s.length() == 0) return true;
  if (s[0] == '#') return true;
  if (s.startsWith("//")) return true;
  return false;
}
String guessNameFromUrl(const String& url) {
  UrlParts up;
  if (parseUrl(url, up)) return up.host;
  return url;
}
int streamCount() {
  return (int)g_streams.size();
}

bool loadStreamsFromFile(fs::FS& fs, const char* path) {
  g_streams.clear();
  File f = fs.open(path, FILE_READ);
  if (!f) {
    MJLOG("Cannot open list: %s\n", path);
    return false;
  }
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (isCommentOrEmpty(line)) continue;

    // split "name | url"  (séparateurs acceptés: '|', '\t')
    int sep = line.indexOf('|');
    if (sep < 0) sep = line.indexOf('\t');

    String name, url;
    if (sep >= 0) {
      name = trimBoth(line.substring(0, sep));
      url  = trimBoth(line.substring(sep + 1));
    } else {
      url  = trimBoth(line);
      name = guessNameFromUrl(url);
    }
    if (!url.startsWith("http://") && !url.startsWith("https://")) {
      MJLOG("Skip bad url: %s\n", url.c_str());
      continue;
    }
    g_streams.push_back({ name, url });
  }
  f.close();
  MJLOG("Loaded %d stream(s) from %s\n", streamCount(), path);
  return streamCount() > 0;
}

// Fallback compilé (au cas où le fichier manque/vide)
const StreamItem k_fallback_streams[] = {
  { "Golf Atlantide",    "http://camera.golfatlantide.com:8081/mjpg/video.mjpg" },
  { "Algonquin",         "http://webcam.thealgonquin.com:8080/mjpg/video.mjpg" },
  { "WSEiP",             "http://kamera.wseip.edu.pl/mjpg/video.mjpg" },
  { "Montain view",      "http://77.222.181.11:8080/mjpg/video.mjpg" },
  { "ZV Noordwijk",      "http://webcam.zvnoordwijk.nl:82/mjpg/video.mjpg" },
  { "Hotel",             "http://85.196.146.82:3337/mjpg/video.mjpg" },
  { "Larimer County",    "http://htadmcam01.larimer.org/mjpg/video.mjpg" },
  { "Brandts Mine",      "http://brandts.mine.nu:84/mjpg/video.mjpg" },
  { "Mynetname",         "http://e1480d3b88f7.sn.mynetname.net:90/mjpg/video.mjpg" },
  { "Caban",             "http://77.110.219.78/mjpg/video.mjpg" },
  { "Fowilh",            "http://fowilh.dynalias.com:1258/mjpg/video.mjpg" },
  { "Sebewaing Skycam",  "http://skycam.sebewainggigvillage.com/mjpg/video.mjpg" }
};
void loadFallbackStreams() {
  g_streams.clear();
  for (auto &s : k_fallback_streams) g_streams.push_back(s);
  MJLOG("Using fallback list (%d streams)\n", streamCount());
}

// ---------- Helpers UI ----------
String buildUrl(const StreamItem& s, const char* res, int comp) {
  String u = s.base;
  if (u.indexOf('?') < 0) {
    u += "?resolution=";
    u += res;
    u += "&compression=";
    u += comp;
  }
  else {
    u += "&resolution=";
    u += res;
    u += "&compression=";
    u += comp;
  }
  return u;
}

// ====== MENU (rendu sur changement uniquement) ======
void menuDrawStatic() {
  M5.Display.fillScreen(TFT_BLACK);
  uiText(2, 2, "MJPEG Viewer - MENU", TFT_CYAN);
  uiText(2, 58, "ENTER: Launch   LEFT/RIGHT: Stream", TFT_YELLOW);
  uiText(2, 70, "R: Res  UP/DOWN: Comp  BACKSPACE: Retour", TFT_YELLOW);
}
void menuDrawFields(int streamIdx, int resIdx, int comp) {
  M5.Display.fillRect(0, 18, SCREEN_W, 36, TFT_BLACK);
  uiPrintf(2, 18, TFT_WHITE, "Stream:  [%d/%d] %s", streamIdx + 1, streamCount(), g_streams[streamIdx].name.c_str());
  uiPrintf(2, 30, TFT_WHITE, "Res.:  %s  (R key)", RES_LIST[resIdx]);
  uiPrintf(2, 42, TFT_WHITE, "Comp.: %d  (UP/DOWN)", comp);
}

// true  => ENTER : lancer le viewer
// false => BACKSPACE / ` : remonter au menu parent (scanCCTVCameras)
bool runMenu() {
  menuDrawStatic();
  int last_stream = -1, last_res = -1, last_comp = -999;
  bool needFields = true;

  // Aucun flux -> attendre BACKSPACE pour remonter
  if (streamCount() == 0) {
    M5.Display.fillScreen(TFT_BLACK);
    uiText(2, 2, "MJPEG Viewer - MENU", TFT_CYAN);
    uiText(2, 18, "No stream. Check SD:/evil/CCTV/CCTV_live.txt", TFT_RED);
    uiText(2, 30, "BACKSPACE: Retour / ` : Quit", TFT_YELLOW);
    while (true) {
      M5.update(); cardUpdate();
      if (kp(KEY_BACKSPACE)) return false;
      if (kp('`')) { keyRelease(); return false; }
      delay(20);
    }
  }

  if (g_sel_stream >= streamCount()) g_sel_stream = 0;

  while (true) {
    M5.update(); cardUpdate();

    // navigation flux (',' et '/')
    bool left  = kp(',');
    bool right = kp('/');

    if (left)  {
      g_sel_stream = (g_sel_stream - 1 + streamCount()) % streamCount();
      needFields = true;
      delay(140); // anti-rebond
    }
    if (right) {
      g_sel_stream = (g_sel_stream + 1) % streamCount();
      needFields = true;
      delay(140); // anti-rebond
    }

    if (kp('r')) {
      g_sel_res_idx = (g_sel_res_idx + 1) % RES_COUNT;
      needFields = true;
      delay(140);
    }
    if (kp(';')) {
      g_sel_comp = min(COMP_MAX, g_sel_comp + 1);
      needFields = true;
      delay(60);
    }
    if (kp('.')) {
      g_sel_comp = max(COMP_MIN, g_sel_comp - 1);
      needFields = true;
      delay(60);
    }

    if (needFields || g_sel_stream != last_stream || g_sel_res_idx != last_res || g_sel_comp != last_comp) {
      menuDrawFields(g_sel_stream, g_sel_res_idx, g_sel_comp);
      last_stream = g_sel_stream; last_res = g_sel_res_idx; last_comp = g_sel_comp;
      needFields = false;
    }

    // sorties
    if (kp(KEY_ENTER))     return true;   // lancer viewer
    if (kp(KEY_BACKSPACE)) return false;  // retour parent
    if (kp('`'))           { keyRelease(); return false; }  // retour parent

    delay(8);
  }
}



// ---------- MJPEG VIEWER (timeouts 5s, sans goto) ----------
// Explicit forward decl: suppresses the arduino-cli auto-prototyper, which would
// otherwise emit an illegal `static extern "C"` prototype for this static function.
static bool mjpegViewerFS_impl(const char* url, fs::FS& fs, const char* pathA, const char* pathB, char* line, uint8_t* buf);
// Impl receives the two scratch buffers from the wrapper below, which owns their
// heap lifetime. They were permanent statics (4.6 KB in .bss); now heap-allocated
// only while a stream is being viewed, and off the 8 KB loop-task stack as before.
static bool mjpegViewerFS_impl(const char* url, fs::FS& fs, const char* pathA, const char* pathB, char* line, uint8_t* buf) {
  // true -> revenir au menu ; false -> changer de flux (switch interne)
  UrlParts up;
  if (!parseUrl(String(url), up) || up.https) return true;

  bool exitToMenu = false; // BACKSPACE
  int  switchDelta = 0;    // -1 / +1 pour changer de flux

  while (!exitToMenu && switchDelta == 0) {
    M5.update(); cardUpdate();

    WiFiClient client;
    client.setTimeout(1);

    // statut discret sous la barre
    M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
    uiText(2, TOPBAR_H, "Stream connect...", TFT_WHITE);

    // ---- TCP connect ----
    uint32_t ready_deadline = millis() + STREAM_READY_TIMEOUT_MS;
    if (!client.connect(up.host.c_str(), up.port, CONNECT_TO_MS)) {
      delay(200);
      continue;
    }

    // ---- HTTP GET ----
    String req;
    req += "GET " + up.path + " HTTP/1.1\r\n";
    req += "Host: " + up.host + ":" + String(up.port) + "\r\n";
    req += "User-Agent: M5Cardputer-MJPEG\r\n";
    req += "Accept: multipart/x-mixed-replace, image/jpeg\r\n";
    req += "Connection: keep-alive\r\n\r\n";
    client.print(req);

    bool reconnect = false;

    // ---- Status line (deadline 5s) ----
    bool haveStatus = false;
    while (!haveStatus) {
      if (readLineCCTV(client, line, 768) > 0) {
        haveStatus = true;
        break;
      }
      if (millis() > ready_deadline) {
        uiText(2, TOPBAR_H, "Timeout 5s (status)", TFT_RED);
        reconnect = true;
        break;
      }
      // clavier pendant attente
      M5.update(); cardUpdate();
      if (kp(KEY_BACKSPACE)) {
        client.stop();
        return true;
      }
      if (kp(',')) {
        switchDelta = -1;
        client.stop();
        break;
      }
      if (kp('/')) {
        switchDelta = +1;
        client.stop();
        break;
      }
      delay(5);
    }
    if (!reconnect) {
      if (!strncmp(line, "HTTP/1.1 200", 12) || !strncmp(line, "HTTP/1.0 200", 12)) {
        // OK
      } else {
        // Erreur HTTP => retour menu direct
        client.stop();
        String statusLine = String(line);
        statusLine.trim();
        M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
        uiText(2, TOPBAR_H, (statusLine + " -> retour menu").c_str(), TFT_RED);
        delay(1200);
        return true;
      }
    }
    if (reconnect) {
      client.stop();
      M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
      uiText(2, TOPBAR_H, "Reconnexion...", TFT_YELLOW);
      delay(250);
      continue;
    }

    // ---- Headers (deadline 5s) ----
    String boundary, contentTypeSeen;
    while (true) {
      int n = readLineCCTV(client, line, 768);
      if (n > 0) {
        String hLow = String(line); hLow.toLowerCase();
        if (hLow.startsWith("content-type:")) {
          contentTypeSeen = String(line);
          String low = contentTypeSeen; low.toLowerCase();
          int p = low.indexOf("boundary=");
          if (p >= 0) {
            String val = contentTypeSeen.substring(p + 9);
            int sc = val.indexOf(';'); if (sc >= 0) val = val.substring(0, sc);
            val.trim();
            if (val.startsWith("\"") && val.endsWith("\"") && val.length() >= 2) val = val.substring(1, val.length() - 1);
            if (!val.startsWith("--")) val = "--" + val;
            boundary = val;
          }
        }
      } else {
        if (client.available() == 0) {
          if (millis() > ready_deadline) {
            uiText(2, TOPBAR_H, "Timeout 5s (headers)", TFT_RED);
            reconnect = true;
          } else {
            // clavier pendant attente
            M5.update(); cardUpdate();
            if (kp(KEY_BACKSPACE)) {
              client.stop();
              return true;
            }
            if (kp(',')) {
              switchDelta = -1;
              client.stop();
              break;
            }
            if (kp('/')) {
              switchDelta = +1;
              client.stop();
              break;
            }
            delay(5);
            continue;
          }
        }
        break; // data dispo -> fin headers
      }
      if (!line[0]) break; // blank line -> fin headers
    }
    if (reconnect) {
      client.stop();
      M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
      uiText(2, TOPBAR_H, "Reconnexion...", TFT_YELLOW);
      delay(250);
      continue;
    }

    // ---- Sniff boundary si manquant (deadline 5s) ----
    bool alreadySyncedFirstPart = false;
    if (!boundary.length()) {
      while (true) {
        int n = readLineCCTV(client, line, 768);
        if (n > 0) {
          if (line[0] == '-' && line[1] == '-') {
            boundary = String(line);
            boundary.trim();
            alreadySyncedFirstPart = true;
            break;
          }
        } else {
          if (millis() > ready_deadline) {
            uiText(2, TOPBAR_H, "Timeout 5s (boundary)", TFT_RED);
            reconnect = true;
            break;
          }
          // clavier pendant attente
          M5.update(); cardUpdate();
          if (kp(KEY_BACKSPACE)) {
            client.stop();
            return true;
          }
          if (kp(',')) {
            switchDelta = -1;
            client.stop();
            break;
          }
          if (kp('/')) {
            switchDelta = +1;
            client.stop();
            break;
          }
          delay(5);
        }
      }
    }
    if (reconnect) {
      client.stop();
      M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
      uiText(2, TOPBAR_H, "Reconnexion...", TFT_YELLOW);
      delay(250);
      continue;
    }

    // Nettoie la zone "statut"
    M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);

    // FPS state & topbar
    uint32_t fpsT0 = millis();
    uint32_t fpsFrames = 0;
    float    lastFPS = 0.0f;
    String left = g_streams[g_sel_stream].name + "  " + RES_LIST[g_sel_res_idx] + "  c=" + String(g_sel_comp);
    drawTopBar(left, lastFPS);

    bool useA = true;
    uint32_t lastDataMs = millis();

    // === boucle frames ===
    while (!exitToMenu && switchDelta == 0) {
      M5.update(); cardUpdate();

      bool leftKey  = kp(',');
      bool rightKey = kp('/');

      if (kp(KEY_BACKSPACE)) {
        exitToMenu = true;
        break;
      }
      if (leftKey)  {
        switchDelta = -1;
        break;
      }
      if (rightKey) {
        switchDelta = +1;
        break;
      }

      // No-data watchdog
      if (millis() - lastDataMs > STREAM_NO_DATA_TIMEOUT_MS) {
        uiText(2, TOPBAR_H, "No data 5s -> reconnect", TFT_YELLOW);
        reconnect = true;
        break;
      }

      // sync boundary
      bool synced = alreadySyncedFirstPart; alreadySyncedFirstPart = false;
      if (!synced) {
        while (true) {
          int n = readLineCCTV(client, line, 768);
          if (n <= 0) {
            if (client.available() == 0) break;
            else {
              synced = true;
              lastDataMs = millis();
              break;
            }
          }
          if (String(line).startsWith(boundary)) {
            synced = true;
            lastDataMs = millis();
            break;
          }
        }
        if (!synced) {
          reconnect = true;
          break;
        }
      }

      // headers part
      size_t contentLen = 0; bool haveLen = false; bool headerEnd = false;
      while (true) {
        int n = readLineCCTV(client, line, 768);
        if (n <= 0) {
          if (client.available() > 0) headerEnd = true;
          break;
        }
        lastDataMs = millis();
        if (String(line).startsWith(boundary)) continue;
        if (!line[0]) {
          headerEnd = true;
          break;
        }
        String hl = String(line); hl.toLowerCase();
        if (hl.startsWith("content-length:")) {
          contentLen = hl.substring(15).toInt();
          haveLen = contentLen > 0;
        }
      }
      if (!headerEnd) {
        reconnect = true;
        break;
      }

      // fichier cible
      const char* filepath = useA ? pathA : pathB; useA = !useA;
      File f = fs.open(filepath, FILE_WRITE); if (!f) {
        reconnect = true;
        break;
      }

      bool ok = true; size_t totalWritten = 0;   // 'buf' (IO_CHUNK) is the wrapper-owned heap buffer

      if (haveLen && contentLen > 0) {
        if (contentLen > MJPEG_MAX_FRAME) {                 // bogus/oversized Content-Length -> drop, don't hang
          MJLOG("[MJPEG-DBG] Oversized frame %u -> reconnect\n", (unsigned)contentLen);
          f.close(); reconnect = true; break;
        }
        MJLOG("[MJPEG-DBG] Expecting %u bytes for frame\n", (unsigned)contentLen);
        size_t remain = contentLen; uint32_t frameStart = millis();
        while (remain > 0) {
          M5.update(); cardUpdate();                        // keep the UI alive + let the user escape
          if (kp(KEY_BACKSPACE)) { keyRelease(); exitToMenu = true; ok = false; break; }
          if (kp('`')) { keyRelease(); switchDelta = -1; ok = false; break; }
          if (millis() - frameStart > MJPEG_FRAME_DEADLINE_MS) {   // whole-frame budget blown
            MJLOG("[MJPEG-DBG] Frame deadline, remain=%u\n", (unsigned)remain);
            ok = false; break;
          }
          size_t toRead = (remain > IO_CHUNK) ? IO_CHUNK : remain;
          size_t got = readN(client, buf, toRead, READ_CHUNK_DEADLINE_MS);
          if (got == 0) {
            MJLOG("[MJPEG-DBG] Timeout/chunk read fail, remain=%u\n", (unsigned)remain);
            ok = false;
            break;
          }
          lastDataMs = millis();
          if (f.write(buf, got) != got) {
            ok = false;
            break;
          }
          remain -= got; totalWritten += got;
        }
      } else {
        bool lastFF = false; uint32_t waitStart = millis(); uint32_t frameStart = millis();
        while (true) {
          M5.update(); cardUpdate();                        // UI alive + escape during the frame read
          if (kp(KEY_BACKSPACE)) { keyRelease(); exitToMenu = true; ok = false; break; }
          if (kp('`')) { keyRelease(); switchDelta = -1; ok = false; break; }
          if (totalWritten > MJPEG_MAX_FRAME || millis() - frameStart > MJPEG_FRAME_DEADLINE_MS) { ok = false; break; }
          int avail = client.available();
          int want  = (avail > 0) ? min(avail, (int)IO_CHUNK) : 1;
          int r = client.read(buf, want);
          if (r <= 0) {
            if (millis() - waitStart > READ_CHUNK_DEADLINE_MS) {
              MJLOG("[MJPEG-DBG] Timeout before EOI, bytes=%u\n", (unsigned)totalWritten);
              ok = false;
              break;
            }
            delay(1); continue;
          }
          waitStart = millis(); lastDataMs = millis();
          for (int i = 0; i < r; ++i) {
            uint8_t b = buf[i];
            if (f.write(&b, 1) != 1) {
              MJLOG("[MJPEG-DBG] Write fail mid-frame\n");
              ok = false;
              break;
            }
            totalWritten++;
            if (lastFF && b == 0xD9) {
              i = r;  // EOI
              break;
            }
            lastFF = (b == 0xFF);
          }
          if (!ok) break;
        }
      }
      f.close();
      if (!ok || totalWritten < 32) {
        reconnect = true;
        break;
      }

      // affichage (ne touche pas la barre)
      drawScaledJpg(fs, filepath);

      // FPS stable (maj 1x/s)
      fpsFrames++;
      uint32_t now = millis();
      if (now - fpsT0 >= 1000) {
        lastFPS = fpsFrames * 1000.0f / (float)(now - fpsT0);
        fpsFrames = 0; fpsT0 = now;
        drawTopBar(left, lastFPS);
      }
    } // frames

    client.stop();

    if (reconnect && !exitToMenu && switchDelta == 0) {
      // BACKSPACE pendant reconnexion
      M5.update(); cardUpdate();
      if (kp(KEY_BACKSPACE) || 
          kp('`')) {
        return true;
      }
      M5.Display.fillRect(0, TOPBAR_H, SCREEN_W, 10, TFT_BLACK);
      uiText(2, TOPBAR_H, "Reconnexion...", TFT_YELLOW);

      for (uint16_t t = 0; t < 250; t += 20) {
        delay(20);
        M5.update(); cardUpdate();
        if (kp(KEY_BACKSPACE) || 
            kp('`')) {
          return true;
        }
      }
      continue;
    }

  } // while session

  if (switchDelta != 0) {
    if (streamCount() > 0)
      g_sel_stream = (g_sel_stream + switchDelta + streamCount()) % streamCount();
    return false; // relancer viewer direct (sans repasser par menu)
  }
  return true; // retour menu
}

// Public entry (unchanged signature for all callers): allocates the two scratch
// buffers on the heap for the viewing session and frees them on return, so they
// no longer sit permanently in .bss. Called once per stream (impl loops inside).
bool mjpegViewerFS(const char* url, fs::FS& fs, const char* pathA, const char* pathB) {
  char*    line = (char*)malloc(768);
  uint8_t* buf  = (uint8_t*)malloc(IO_CHUNK);
  if (!line || !buf) { free(line); free(buf); return true; }   // OOM: behave like a bad URL
  bool r = mjpegViewerFS_impl(url, fs, pathA, pathB, line, buf);
  free(line); free(buf);
  return r;
}



// Contrôle série du viewer MJPEG CCTV (portage AtomS3R : mjpeg_list / mjpeg <i>).
void mjpegSerialList() {
  if (streamCount() == 0) loadStreamsFromFile(SD, CCTV_LIST_PATH);
  if (streamCount() == 0) { Serial.println(F("No streams (run 'cctv_scan' or check CCTV list)")); return; }
  Serial.println(F("=== MJPEG streams ==="));
  for (int i = 0; i < streamCount(); i++)
    Serial.printf("%d: %s [%s]\n", i, g_streams[i].name.c_str(), g_streams[i].base.c_str());
}
void mjpegSerialView(int idx) {
  if (streamCount() == 0) loadStreamsFromFile(SD, CCTV_LIST_PATH);
  if (idx < 0 || idx >= streamCount()) { Serial.println(F("Bad stream index (see 'mjpeg_list')")); return; }
  g_sel_stream = idx;
  String url = buildUrl(g_streams[idx], RES_LIST[g_sel_res_idx], g_sel_comp);
  Serial.printf("[MJPEG] Viewing #%d: %s (send 'back' to exit)\n", idx, url.c_str());
  if (!SD.exists("/evil/tmp")) SD.mkdir("/evil/tmp");
  inMenu = false; isOperationInProgress = true;
  mjpegViewerFS(url.c_str(), SD, "/evil/tmp/mjpeg_a.jpg", "/evil/tmp/mjpeg_b.jpg");
  isOperationInProgress = false; inMenu = true;
  Serial.println(F("[MJPEG] Viewer exited"));
}


void saveWifi(const String& s, const String& p) {
  wifiPrefs.begin("cctv_wifi", false); wifiPrefs.putString("ssid", s); wifiPrefs.putString("pass", p); wifiPrefs.end(); ensureDirs();
  std::vector<String> list;
  if (SD.exists(WIFI_FILE)) {
    File f = SD.open(WIFI_FILE, FILE_READ);
    while (f && f.available()) { String l = f.readStringUntil('\n'); l.trim(); if (l.length() > 0 && !l.startsWith(s + "\t")) list.push_back(l); }
    if (f) f.close();
  }
  list.push_back(s + "\t" + p);
  File out = SD.open(WIFI_FILE, FILE_WRITE); if (out) { for (auto& l : list) out.println(l); out.close(); }
}
void connectWifi(const String& s, const String& p, bool save = true) {
  M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextSize(1); M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
  M5.Display.setCursor(6, 20); M5.Display.println("Conectando Wi-Fi:"); M5.Display.setTextColor(TFT_WHITE, TFT_BLACK); M5.Display.setCursor(6, 36); M5.Display.println(s);
  WiFi.disconnect(true); delay(150); WiFi.mode(WIFI_STA); WiFi.begin(s.c_str(), p.c_str());
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) { delay(350); M5.Display.print("."); M5Cardputer.update(); if (M5Cardputer.Keyboard.isKeyPressed('`')) break; }
  wificonnected = (WiFi.status() == WL_CONNECTED);
  if (wificonnected) { if (save) saveWifi(s, p); waitAndReturnToMenu("Conectado! IP: " + WiFi.localIP().toString()); }
  else waitAndReturnToMenu("Falha ao conectar: " + s);
}
void uiScanWifi() {
  M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(6, 55); M5.Display.println("Buscando redes...");
  WiFi.mode(WIFI_STA); WiFi.disconnect(); delay(100); int n = WiFi.scanNetworks();
  if (n <= 0) { waitAndReturnToMenu("Nenhuma rede encontrada."); return; }
  int sel = 0, off = 0; bool dirty = true;
  while (true) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto st = M5Cardputer.Keyboard.keysState();
      for (auto c : st.word) { if (c == ';') { sel = (sel - 1 + n) % n; dirty = true; } else if (c == '.') { sel = (sel + 1) % n; dirty = true; } else if (c == '`') { WiFi.scanDelete(); return; } }
      if (st.enter) { String s = WiFi.SSID(sel); bool open = (WiFi.encryptionType(sel) == WIFI_AUTH_OPEN); WiFi.scanDelete(); String p = open ? "" : promptText("Senha: " + s, "", true); if (p != "__CANCEL__") connectWifi(s, p, true); return; }
    }
    if (dirty) {
      if (sel < off) off = sel; if (sel >= off + 6) off = sel - 5;
      M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(4, 4); M5.Display.printf("Redes (%d) [;/./Enter]:", n);
      for (int i = 0; i < 6 && (off + i) < n; i++) {
        int idx = off + i, y = 20 + i * 17;
        M5.Display.fillRect(0, y - 2, 240, 15, idx == sel ? TFT_NAVY : TFT_BLACK);
        M5.Display.setTextColor(idx == sel ? TFT_GREEN : TFT_WHITE, idx == sel ? TFT_NAVY : TFT_BLACK);
        M5.Display.setCursor(4, y); M5.Display.printf("%s (%ddBm)", WiFi.SSID(idx).substring(0, 20).c_str(), WiFi.RSSI(idx));
      }
      dirty = false;
    }
    delay(10);
  }
}
void uiSwitchWifi() {
  ensureDirs(); if (!SD.exists(WIFI_FILE)) { waitAndReturnToMenu("Nenhuma rede salva."); return; }
  std::vector<String> ss, ps; File f = SD.open(WIFI_FILE, FILE_READ);
  while (f && f.available()) { String l = f.readStringUntil('\n'); l.trim(); int t = l.indexOf('\t'); if (t > 0) { ss.push_back(l.substring(0, t)); ps.push_back(l.substring(t + 1)); } }
  if (f) f.close(); if (ss.empty()) { waitAndReturnToMenu("Lista vazia."); return; }
  int sel = 0; bool dirty = true;
  while (true) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto st = M5Cardputer.Keyboard.keysState();
      for (auto c : st.word) { if (c == ';') { sel = (sel - 1 + ss.size()) % ss.size(); dirty = true; } else if (c == '.') { sel = (sel + 1) % ss.size(); dirty = true; } else if (c == '`') return; }
      if (st.enter) { connectWifi(ss[sel], ps[sel], false); return; }
    }
    if (dirty) {
      M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(4, 4); M5.Display.println("Trocar Rede Salva:");
      for (size_t i = 0; i < ss.size() && i < 6; i++) {
        int y = 20 + i * 17; M5.Display.fillRect(0, y - 2, 240, 15, (int)i == sel ? TFT_NAVY : TFT_BLACK);
        M5.Display.setTextColor((int)i == sel ? TFT_GREEN : TFT_WHITE, (int)i == sel ? TFT_NAVY : TFT_BLACK); M5.Display.setCursor(6, y); M5.Display.println(ss[i]);
      }
      dirty = false;
    }
    delay(10);
  }
}
void uiConfigCCTV() {
  ensureDirs(); int sel = 0; bool dirty = true;
  const char* opts[] = {"1. Adicionar URL ao SD", "2. Abrir URL Direta", "3. Limpar Lista SD", "4. Voltar"};
  while (true) {
    M5Cardputer.update();
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      auto st = M5Cardputer.Keyboard.keysState();
      for (auto c : st.word) { if (c == ';') { sel = (sel + 3) % 4; dirty = true; } else if (c == '.') { sel = (sel + 1) % 4; dirty = true; } else if (c == '`') return; }
      if (st.enter) {
        if (sel == 0) {
          String u = promptText("URL MJPEG/HTTP:", "http://");
          if (u != "__CANCEL__" && u.length() > 7) { File f = SD.open(LIVE_FILE, FILE_APPEND); if (!f) f = SD.open(LIVE_FILE, FILE_WRITE); if (f) { f.println(u); f.close(); waitAndReturnToMenu("URL salva!"); } else waitAndReturnToMenu("Erro no SD!"); }
          dirty = true;
        } else if (sel == 1) {
          String u = promptText("URL Direta:", "http://");
          if (u != "__CANCEL__" && u.length() > 7) mjpegViewerFS(u.c_str(), SD, "/evil/tmp/mjpeg_a.jpg", "/evil/tmp/mjpeg_b.jpg");
          dirty = true;
        } else if (sel == 2) { SD.remove(LIVE_FILE); waitAndReturnToMenu("Lista removida."); dirty = true; }
        else return;
      }
    }
    if (dirty) {
      M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_GREEN, TFT_BLACK); M5.Display.setCursor(4, 4); M5.Display.println("Configuracoes CCTV Live:");
      for (int i = 0; i < 4; i++) {
        int y = 24 + i * 20; M5.Display.fillRect(0, y - 2, 240, 16, i == sel ? TFT_NAVY : TFT_BLACK);
        M5.Display.setTextColor(i == sel ? TFT_GREEN : TFT_WHITE, i == sel ? TFT_NAVY : TFT_BLACK); M5.Display.setCursor(6, y); M5.Display.println(opts[i]);
      }
      dirty = false;
    }
    delay(10);
  }
}

void runCCTV_MJPEGViewer() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    waitAndReturnToMenu("Not connected...");
    return; // retour au menu principal
  }
  enterDebounce();
  M5.Display.setTextSize(1);

  bool spiffs_ok = false;
  bool sd_ok = true;
  if (!sd_ok) spiffs_ok = SPIFFS.begin(true);
  if (!sd_ok && !spiffs_ok) {
    uiText(2, 2, "No SD/SPIFFS. Aborting.", TFT_RED);
    while (1) delay(1000);
  }
  if (sd_ok && !SD.exists(SD_TMP_DIR)) SD.mkdir(SD_TMP_DIR);

  // Charger la liste depuis SD; sinon fallback compilé
  if (!sd_ok || !loadStreamsFromFile(SD, CCTV_LIST_PATH)) {
    loadFallbackStreams();
  }

  fs::FS* pfs = sd_ok ? (fs::FS*)&SD : (fs::FS*)&SPIFFS;
  const char* fileA = sd_ok ? SD_FILE_A : SPIFFS_FILE_A;
  const char* fileB = sd_ok ? SD_FILE_B : SPIFFS_FILE_B;

  // Boucle globale : on reste ici tant que l'utilisateur ne remonte pas au menu parent
  while (!kp('`')) {
    // --- Menu de sélection des flux ---
    bool launch = runMenu();   // true = ENTER (lancer), false = BACKSPACE/` (retour parent)
    if (!launch) return;       // <- retour à scanCCTVCameras (menu parent)

    if (streamCount() == 0) return;

        // --- Boucle viewer : permettre switch +/- sans repasser par le menu de sélection ---
    while (true) {
      String url = buildUrl(g_streams[g_sel_stream], RES_LIST[g_sel_res_idx], g_sel_comp);
      bool backToMenu = mjpegViewerFS(url.c_str(), *pfs, fileA, fileB);
      if (backToMenu) {
        backDebounce();
        break; // on sort uniquement si BACKSPACE (menu)
      }
      // sinon mjpegViewerFS a changé g_sel_stream -> on relance direct sans break
    }
  }
}

void scanCCTV_SpyDectection() { waitAndReturnToMenu("Use CCTV Live Viewer."); }

void scanCCTVCameras() {
  if (WiFi.localIP().toString() == "0.0.0.0") {
    M5.Display.fillScreen(menuBackgroundColor);
    M5.Display.setTextSize(1.5);
    M5.Display.setCursor(5, M5.Display.height()/2);
    M5.Display.println("Not connected...");
    M5.Display.println("Only SpyCam detector");
    M5.Display.display();
    delay(1000);
  }

  // --- Ensure /evil/CCTV directory exists ---
  if (SD.exists("/evil/CCTV")) {
    File d = SD.open("/evil/CCTV");
    bool isDir = d && d.isDirectory();
    if (d) d.close();
    if (!isDir) {
      waitAndReturnToMenu("SD error: /evil/CCTV exists but is not a directory");
      return;
    }
  } else {
    if (!SD.mkdir("/evil/CCTV")) {
      waitAndReturnToMenu("SD error: cannot create /evil/CCTV");
      return;
    }
  }

  // --- Ensure /evil/CCTV/CCTV_IP.txt exists ---
  if (!SD.exists(CCTV_FILE)) {
    File f = SD.open(CCTV_FILE, FILE_WRITE);
    if (!f) {
      waitAndReturnToMenu("SD error: cannot create CCTV_IP.txt");
      return;
    }
    f.println("# List of CCTV IP addresses");
    f.println("# one IP per line, e.g.:");
    f.println("# 192.0.2.10");
    f.close();
  }

  // --- Ensure /evil/CCTV/credentials.txt exists ---
  if (!SD.exists(CREDS_FILE)) {
    File cf = SD.open(CREDS_FILE, FILE_WRITE);
    if (!cf) {
      waitAndReturnToMenu("SD error: cannot create credentials.txt");
      return;
    }
    cf.println("# one per line: user:pass");
    cf.println("admin:admin");
    cf.println("user:user");
    cf.println("root:root");
    cf.close();
  }

  // ========= Menu parent en boucle =========
  for (;;) {
    // 0 = local, 1 = ip unique, 2 = from file, 3 = viewer, -1 = cancel/back (retour menu principal)
    int sel = chooseScanModeMenu();

    if (sel < 0) {
      // BACKSPACE / Cancel dans le menu scan => retour au menu principal
      waitAndReturnToMenu("Back To Main Menu");
      return;
    }

    // Dispatch : chaque sous-fonction revient ici quand elle se termine
    if      (sel == 0) scanCCTVCamerasLocal();
    else if (sel == 1) scanCCTVCamerasSingleIP();
    else if (sel == 2) scanCCTVCamerasFromFile();
    else if (sel == 3) runCCTV_MJPEGViewer();
    else if (sel == 4) scanCCTV_SpyDectection();backDebounce();
  }
}

int mainSel = 0; bool mainDirty = true;
const char* ITEMS[] = {"CCTV Live Viewer (Assistir)", "CCTV Scanner (Buscar Cameras)", "CCTV Configuracoes (URLs / SD)", "Wi-Fi: Buscar e Conectar", "Wi-Fi: Trocar Rede Salva", "Wi-Fi: Config Manual (SSID)"};
void drawMain() {
  M5.Display.fillScreen(TFT_BLACK); M5.Display.fillRect(0, 0, 240, 18, TFT_DARKGREEN); M5.Display.setTextSize(1); M5.Display.setTextColor(TFT_WHITE, TFT_DARKGREEN); M5.Display.setCursor(4, 5);
  if (WiFi.status() == WL_CONNECTED) M5.Display.printf("WiFi: %s (%s)", WiFi.SSID().substring(0, 11).c_str(), WiFi.localIP().toString().c_str()); else M5.Display.print("WiFi: Desconectado");
  for (int i = 0; i < 6; i++) {
    int y = 23 + i * 17; M5.Display.fillRect(0, y - 2, 240, 15, i == mainSel ? TFT_NAVY : TFT_BLACK);
    M5.Display.setTextColor(i == mainSel ? TFT_GREEN : TFT_WHITE, i == mainSel ? TFT_NAVY : TFT_BLACK); M5.Display.setCursor(8, y); M5.Display.println(ITEMS[i]);
  }
  M5.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK); M5.Display.setCursor(4, 126); M5.Display.print("[;/ .] Navegar  [ENTER] Selecionar");
}
void setup() {
  auto cfg = M5.config(); M5Cardputer.begin(cfg, true); if (M5.Display.width() < M5.Display.height()) { M5.Display.setRotation(0); } M5.Display.setBrightness(180);
  SPI.begin(40, 39, 14, 12); SD.begin(12, SPI, 25000000); ensureDirs();
  wifiPrefs.begin("cctv_wifi", true); String s = wifiPrefs.getString("ssid", ""), p = wifiPrefs.getString("pass", ""); wifiPrefs.end();
  if (s.length() > 0) { WiFi.mode(WIFI_STA); WiFi.begin(s.c_str(), p.c_str()); for (int i = 0; i < 15 && WiFi.status() != WL_CONNECTED; i++) delay(250); wificonnected = (WiFi.status() == WL_CONNECTED); }
}
void loop() {
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto st = M5Cardputer.Keyboard.keysState();
    for (auto c : st.word) { if (c == ';') { mainSel = (mainSel + 5) % 6; mainDirty = true; } else if (c == '.') { mainSel = (mainSel + 1) % 6; mainDirty = true; } }
    if (st.enter) {
      if (mainSel == 0) runCCTV_MJPEGViewer(); else if (mainSel == 1) scanCCTVCameras(); else if (mainSel == 2) uiConfigCCTV();
      else if (mainSel == 3) uiScanWifi(); else if (mainSel == 4) uiSwitchWifi();
      else if (mainSel == 5) { String s = promptText("SSID manual:"); if (s != "__CANCEL__" && s.length() > 0) { String p = promptText("Senha (vazio=aberta):", "", true); if (p != "__CANCEL__") connectWifi(s, p, true); } }
      mainDirty = true;
    }
  }
  if (mainDirty) { drawMain(); mainDirty = false; }
  delay(15);
}
