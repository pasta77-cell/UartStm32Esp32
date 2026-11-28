// ESP32 DevKit V1: Wi-Fi + STM32 bridge + Gemini test
// Library needed: ArduinoJson 7.x (Tools -> Manage Libraries)
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "secrets.h"

#define STM_RX 16   // ESP32 RX2 <- STM32 PA9
#define STM_TX 17   // ESP32 TX2 -> STM32 PA10

// "-latest" alias avoids breakage when Google retires a specific version.
// If you get HTTP 404, check the current model name in AI Studio.
#define MODEL "gemini-flash-lite-latest"

wl_status_t lastStatus = WL_NO_SHIELD;
unsigned long lastChange = 0;

void startWifi() {
  Serial.print("Connecting to ");
  Serial.println(WIFI_SSID);
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastChange = millis();
}

void checkWifi() {
  wl_status_t st = WiFi.status();
  if (st != lastStatus) {
    lastStatus = st;
    lastChange = millis();
    if (st == WL_CONNECTED) {
      Serial.print("Wi-Fi connected. IP: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.println("Wi-Fi not connected.");
    }
  }
  if (st != WL_CONNECTED && millis() - lastChange > 15000) {
    Serial.println("Retrying Wi-Fi...");
    startWifi();
  }
}

// Sends one question to Gemini, returns the text reply or "ERROR: ..."
String askLLM(const String &question) {
  if (WiFi.status() != WL_CONNECTED) return "ERROR: no Wi-Fi";

  WiFiClientSecure client;
  client.setInsecure();   // TEMPORARY: no certificate check (fix in Step 8)

  HTTPClient http;
  http.setTimeout(20000);
  String url = String("https://generativelanguage.googleapis.com/v1beta/models/")
               + MODEL + ":generateContent";
  if (!http.begin(client, url)) return "ERROR: http.begin failed";
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-goog-api-key", API_KEY);

  JsonDocument req;
  req["contents"][0]["parts"][0]["text"] = question;
  String body;
  serializeJson(req, body);

  int code = http.POST(body);
  if (code <= 0) {
    String err = "ERROR: " + http.errorToString(code);
    http.end();
    return err;
  }
  String resp = http.getString();
  http.end();

  if (code != 200) return "ERROR: HTTP " + String(code) + " " + resp;

  JsonDocument doc;
  if (deserializeJson(doc, resp)) return "ERROR: bad JSON";
  const char *text = doc["candidates"][0]["content"]["parts"][0]["text"];
  return text ? String(text) : String("ERROR: no text in reply");
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, STM_RX, STM_TX);
  Serial.println("Ready. Commands: IP | ASK <question> | LED ... (to STM32)");
  startWifi();
}

void loop() {
  checkWifi();

  // PC -> local commands or STM32
  if (Serial.available()) {
    String s = Serial.readStringUntil('\n');
    s.trim();
    if (s == "IP") {
      if (WiFi.status() == WL_CONNECTED) {
        Serial.print("IP: ");
        Serial.print(WiFi.localIP());
        Serial.print("  RSSI: ");
        Serial.println(WiFi.RSSI());
      } else {
        Serial.println("Not connected.");
      }
    } else if (s.startsWith("ASK ")) {
      Serial.println("Asking...");
      String reply = askLLM(s.substring(4));
      Serial.println("LLM: " + reply);
    } else if (s.length() > 0) {
      Serial2.print(s);
      Serial2.print("\r\n");
      Serial.println("Sent: " + s);
    }
  }

  // STM32 -> PC
  while (Serial2.available()) {
    Serial.write(Serial2.read());
  }
}