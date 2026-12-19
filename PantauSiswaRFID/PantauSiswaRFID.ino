#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ArduinoJson.h>
#include <time.h>
#include "config.h"
#include "root_ca.h"

MFRC522 reader(RFID_SS_PIN, RFID_RST_PIN);
Preferences prefs;
String wifiSsid, wifiPass, deviceId, deviceToken;
String previousUid;
unsigned long lastRead = 0;
unsigned long lastConnect = 0;
unsigned long buttonDownAt = 0;

bool clockReady() { return time(nullptr) > 1700000000; }
bool provisioned() { return deviceId.length() == 36 && deviceToken.length() == 64; }

// ---------- Konfigurasi tersimpan ----------
void loadConfig() {
  prefs.begin("pantau", true);
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  deviceId = prefs.getString("did", "");
  deviceToken = prefs.getString("tok", "");
  prefs.end();
}
void saveConfig() {
  prefs.begin("pantau", false);
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("did", deviceId);
  prefs.putString("tok", deviceToken);
  prefs.end();
}

// ---------- Validasi & HTML ----------
String esc(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o += c;
    }
  }
  return o;
}
bool isHexChar(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
bool isHexString(const String &s, size_t len) {
  if (s.length() != len) return false;
  for (size_t i = 0; i < len; i++) if (!isHexChar(s[i])) return false;
  return true;
}
bool isUuid(const String &s) {
  if (s.length() != 36) return false;
  for (size_t i = 0; i < 36; i++) {
    if (i == 8 || i == 13 || i == 18 || i == 23) { if (s[i] != '-') return false; }
    else if (!isHexChar(s[i])) return false;
  }
  return true;
}
String formPage(const String &opts, const String &msg, const String &ssid, const String &did) {
  String h = "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
             "<title>Setup PantauSiswa RFID</title><style>"
             "body{font-family:sans-serif;max-width:420px;margin:0 auto;padding:16px;background:#f5f7fa}"
             "h2{margin:0 0 4px}label{display:block;margin:12px 0 4px;font-size:14px}"
             "input{width:100%;padding:10px;font-size:16px;box-sizing:border-box;border:1px solid #bbb;border-radius:6px}"
             "button{margin-top:18px;width:100%;padding:12px;font-size:16px;background:#1a73e8;color:#fff;border:0;border-radius:6px}"
             "small{color:#555}.e{background:#fde8e8;color:#a00;padding:8px;border-radius:6px;margin-top:10px}"
             "</style></head><body><h2>PantauSiswa RFID</h2><small>Setup perangkat</small>";
  if (msg.length()) h += "<div class='e'>" + esc(msg) + "</div>";
  h += "<form method='POST' action='/save'>"
       "<label>Nama WiFi (2,4 GHz)</label><input name='ssid' list='nets' value='" + esc(ssid) + "' required>"
       "<datalist id='nets'>" + opts + "</datalist><small><a href='/rescan'>Cari ulang WiFi</a></small>"
       "<label>Password WiFi</label><input name='pass' type='password' placeholder='" + String(wifiPass.length() ? "kosongkan = tetap yang tersimpan" : "") + "'>"
       "<label>Device ID (UUID dari portal Admin)</label><input name='did' value='" + esc(did) + "' placeholder='kosongkan = mode baca UID saja'>"
       "<label>Device Token (64 hex)</label><input name='tok' type='password' placeholder='" + String(deviceToken.length() ? "kosongkan = tetap yang tersimpan" : "") + "'>"
       "<button type='submit'>Simpan &amp; restart</button></form></body></html>";
  return h;
}

// ---------- Portal setup ----------
String readUid();
String buildOpts() {
  int n = WiFi.scanNetworks();
  String o;
  for (int i = 0; i < n && i < 20; i++) o += "<option value=\"" + esc(WiFi.SSID(i)) + "\">";
  WiFi.scanDelete();
  return o;
}
// timeoutMs = 0 berarti portal aktif tanpa batas waktu sampai disimpan.
void runPortal(unsigned long timeoutMs) {
  if (WiFi.getMode() != WIFI_OFF) WiFi.disconnect(true, false);
  delay(100);

  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%04X", (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));
  String apName = String("PantauRFID-") + suffix;

  // Nyalakan AP lebih dulu agar SSID segera muncul, baru pindai WiFi sekitar.
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  bool apOk = WiFi.softAP(apName.c_str(), SETUP_AP_PASSWORD);
  if (!apOk) { delay(500); apOk = WiFi.softAP(apName.c_str(), SETUP_AP_PASSWORD); }
  IPAddress ip = WiFi.softAPIP();
  Serial.println(apOk ? "AP setup berhasil dinyalakan." : "GAGAL menyalakan AP setup! Cek pasokan daya/USB.");
  Serial.println("PORTAL SETUP: sambungkan HP ke WiFi " + apName + " (password: " SETUP_AP_PASSWORD "), lalu buka http://" + ip.toString());
  String opts = buildOpts();

  DNSServer dns;
  dns.start(53, "*", ip);
  WebServer server(80);
  bool saved = false;

  server.on("/", HTTP_GET, [&]() {
    server.send(200, "text/html; charset=utf-8", formPage(opts, "", wifiSsid, deviceId));
  });
  server.on("/save", HTTP_POST, [&]() {
    String ssid = server.arg("ssid"); ssid.trim();
    String pass = server.arg("pass");
    String did = server.arg("did"); did.trim();
    String tok = server.arg("tok"); tok.trim();
    String err;
    if (ssid.isEmpty()) err = "Nama WiFi wajib diisi.";
    else if (did.isEmpty()) tok = "";
    else if (!isUuid(did)) err = "Device ID harus UUID 36 karakter.";
    else {
      if (tok.isEmpty()) tok = deviceToken;
      tok.toLowerCase();
      if (!isHexString(tok, 64)) err = "Token harus 64 karakter hex.";
    }
    if (pass.isEmpty() && ssid == wifiSsid) pass = wifiPass;
    if (err.length()) { server.send(400, "text/html; charset=utf-8", formPage(opts, err, ssid, did)); return; }
    wifiSsid = ssid; wifiPass = pass; deviceId = did; deviceToken = tok;
    saveConfig();
    server.send(200, "text/html; charset=utf-8",
                "<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'>"
                "<body style='font-family:sans-serif;padding:24px'><h3>Tersimpan</h3><p>Perangkat restart dan mencoba tersambung ke WiFi.</p></body>");
    saved = true;
  });
  server.on("/rescan", HTTP_GET, [&]() {
    opts = buildOpts();
    server.sendHeader("Location", "http://" + ip.toString() + "/");
    server.send(302, "text/plain", "");
  });
  server.onNotFound([&]() {
    server.sendHeader("Location", "http://" + ip.toString() + "/");
    server.send(302, "text/plain", "");
  });
  server.begin();

  unsigned long start = millis(), blinkAt = 0, noticeAt = 0;
  bool led = false;
  while (!saved && (timeoutMs == 0 || millis() - start < timeoutMs)) {
    dns.processNextRequest();
    server.handleClient();
    if (millis() - blinkAt > 500) { blinkAt = millis(); led = !led; digitalWrite(STATUS_LED_PIN, led); }
    if (millis() - noticeAt > 10000) {
      noticeAt = millis();
      Serial.println("Portal aktif: WiFi " + apName + " | password " SETUP_AP_PASSWORD " | http://" + ip.toString());
    }
    if (reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial()) {
      String uid = readUid();
      reader.PICC_HaltA(); reader.PCD_StopCrypto1();
      if (uid != previousUid || millis() - lastRead > 2500) { previousUid = uid; lastRead = millis(); Serial.println("UID: " + uid); }
    }
    delay(2);
  }
  if (saved) { delay(1500); ESP.restart(); }
  server.stop(); dns.stop();
  WiFi.softAPdisconnect(true);
  digitalWrite(STATUS_LED_PIN, LOW);
  Serial.println("Portal ditutup tanpa perubahan.");
  WiFi.mode(WIFI_STA);
  if (wifiSsid.length()) WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
}

bool connectWifi(unsigned long ms) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  unsigned long s = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - s < ms) delay(250);
  return WiFi.status() == WL_CONNECTED;
}

// ---------- RFID ----------
void blinkStatus(bool ok) {
  unsigned int n = ok ? 1 : 3;
  for (unsigned int i = 0; i < n; i++) {
    digitalWrite(STATUS_LED_PIN, HIGH); delay(ok ? 350 : 100);
    digitalWrite(STATUS_LED_PIN, LOW); delay(100);
  }
}
String readUid() {
  String uid;
  for (byte i = 0; i < reader.uid.size; i++) {
    if (reader.uid.uidByte[i] < 16) uid += "0";
    uid += String(reader.uid.uidByte[i], HEX);
  }
  uid.toUpperCase(); return uid;
}
void sendScan(const String &uid) {
  if (!provisioned()) { Serial.println("Mode baca UID. Daftarkan kartu, lalu isi Device ID/Token lewat portal setup (tahan tombol BOOT 3 detik)."); return; }
  if (WiFi.status() != WL_CONNECTED || !clockReady()) {
    Serial.println("GAGAL: Wi-Fi/NTP belum siap. Absensi belum tercatat; scan ulang setelah koneksi kembali.");
    blinkStatus(false); return;
  }
  WiFiClientSecure client;
  client.setCACert(ROOT_CA); // Selalu verifikasi TLS; jangan pakai setInsecure().
  client.setHandshakeTimeout(12);
  HTTPClient http;
  http.setConnectTimeout(8000); http.setTimeout(10000);
  if (!http.begin(client, String(SUPABASE_URL) + "/rest/v1/rpc/rfid_check")) {
    Serial.println("GAGAL: koneksi HTTPS belum dapat dibuka."); blinkStatus(false); return;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", SUPABASE_PUBLISHABLE_KEY);
  JsonDocument doc;
  doc["p_device"] = deviceId; doc["p_token"] = deviceToken; doc["p_uid"] = uid;
  String body; serializeJson(doc, body);
  int code = http.POST(body);
  bool ok = false;
  if (code >= 200 && code < 300) {
    JsonDocument resp;
    DeserializationError err = deserializeJson(resp, http.getString());
    if (!err) {
      ok = resp["ok"] | false;
      const char *message = resp["message"] | "Respon tidak dikenal";
      Serial.print(ok ? "BERHASIL: " : "DITOLAK: "); Serial.println(message);
    } else Serial.println("GAGAL: respons tidak dapat dibaca. Cek dashboard sebelum scan ulang.");
  } else {
    Serial.printf("GAGAL: HTTPS %d. Cek token/perangkat/jaringan; konfirmasi dashboard sebelum scan ulang.\n", code);
  }
  http.end(); blinkStatus(ok);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("=== PantauSiswa RFID firmware v2 (portal setup) ===");
  pinMode(STATUS_LED_PIN, OUTPUT); digitalWrite(STATUS_LED_PIN, LOW);
  pinMode(SETUP_BUTTON_PIN, INPUT_PULLUP);
  SPI.begin(RFID_SCK_PIN, RFID_MISO_PIN, RFID_MOSI_PIN, RFID_SS_PIN);
  reader.PCD_Init();
  loadConfig();

  if (wifiSsid.isEmpty()) {
    Serial.println("Belum ada konfigurasi WiFi. Membuka portal setup (tanpa batas waktu).");
    runPortal(0);
  } else if (!connectWifi(20000)) {
    Serial.println("Gagal tersambung ke WiFi tersimpan. Membuka portal setup.");
    runPortal(SETUP_TIMEOUT_MS);
  }
  configTime(0, 0, "pool.ntp.org", "time.google.com"); // UTC untuk TLS; waktu absensi ditentukan server.
  Serial.println("PantauSiswa RFID siap. Tap kartu; UID tampil di Serial Monitor.");
  Serial.println("Ubah konfigurasi: tahan tombol BOOT 3 detik.");
}

void loop() {
  // Tahan BOOT 3 detik untuk membuka portal setup.
  if (digitalRead(SETUP_BUTTON_PIN) == LOW) {
    if (!buttonDownAt) buttonDownAt = millis();
    else if (millis() - buttonDownAt > SETUP_HOLD_MS) { buttonDownAt = 0; runPortal(SETUP_TIMEOUT_MS); }
  } else buttonDownAt = 0;

  if (wifiSsid.length() && WiFi.status() != WL_CONNECTED && millis() - lastConnect > 15000) {
    lastConnect = millis(); WiFi.reconnect();
  }
  if (!reader.PICC_IsNewCardPresent() || !reader.PICC_ReadCardSerial()) { delay(30); return; }
  String uid = readUid();
  reader.PICC_HaltA(); reader.PCD_StopCrypto1();
  if (uid == previousUid && millis() - lastRead < 2500) return;
  previousUid = uid; lastRead = millis();
  Serial.println("UID: " + uid); sendScan(uid);
}
