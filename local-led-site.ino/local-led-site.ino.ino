#include <WiFi.h>
#include <WebServer.h>

// ----------- WiFi Access Point Credentials -------------
const char* ssid     = "Khumerens ESP32";
const char* password = "khumeren4040";   // at least 8 chars required
// -------------------------------------------------------

WebServer server(80);
const int LED_PIN = 2;   // Onboard LED (D2 on most ESP32 dev boards)

// ----- LED state machine for "pulse" mode --------------
enum LedMode {
  MODE_OFF,
  MODE_ON,
  MODE_PULSE
};

LedMode currentMode = MODE_OFF;
unsigned long pulseEndAtMs = 0;        // when to auto-turn off pulse
const unsigned long PULSE_DURATION_MS = 250;  // 0.5s pulse

// ---------- HTML interface served to users -------------
const char MAIN_page[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
  <head>
    <meta charset="UTF-8">
    <title>ESP32 Local LED Control</title>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <style>
      body {font-family:sans-serif; text-align:center; background:#111; color:white; margin-top:50px;}
      h2 {color:#0ea5e9;}
      button {
        background:#0ea5e9; border:none; color:white; padding:15px 25px;
        font-size:18px; border-radius:10px; margin:10px; cursor:pointer;
      }
      button.off {background:#ef4444;}
      button.pulse {background:#22c55e;}
      #status {font-weight:bold;}
      .meta {margin-top:20px; font-size:14px; color:#9ca3af;}
    </style>
  </head>
  <body>
    <h2>Khumeren's ESP32 Local LED Control</h2>
    <button onclick="fetch('/on')">LED ON</button>
    <button class="off" onclick="fetch('/off')">LED OFF</button>
    <button class="pulse" onclick="fetch('/pulse')">PULSE</button>

    <p>Status: <span id="status">unknown</span></p>
    <div class="meta">
      <span id="uptime">uptime: --</span> ·
      <span id="heap">heap: --</span>
    </div>

    <script>
      // Periodically fetch LED status + health info
      setInterval(() => {
        fetch('/status')
          .then(r => r.json())
          .then(data => {
            document.getElementById('status').textContent = data.mode;
            document.getElementById('uptime').textContent = 'uptime: ' + data.uptime_ms + ' ms';
            document.getElementById('heap').textContent   = 'heap: ' + data.free_heap + ' bytes';
          })
          .catch(err => console.error('Status fetch error', err));
      }, 1000);
    </script>
  </body>
</html>
)rawliteral";
// -------------------------------------------------------

// ------------- Logging helper functions ----------------
void logLine(const char* tag, const String& msg) {
  Serial.print('[');
  Serial.print(tag);
  Serial.print("] ");
  Serial.println(msg);
}

String ipToString(const IPAddress& ip) {
  return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
}

// ------------- HTTP Handlers ---------------------------
void handleRoot() {
  logLine("HTTP", "GET / from " + ipToString(server.client().remoteIP()));
  server.send(200, "text/html", MAIN_page);
}

void handleOn() {
  logLine("HTTP", "GET /on from " + ipToString(server.client().remoteIP()));

  digitalWrite(LED_PIN, HIGH);
  currentMode = MODE_ON;

  server.send(200, "text/plain", "LED ON");
}

void handleOff() {
  logLine("HTTP", "GET /off from " + ipToString(server.client().remoteIP()));

  digitalWrite(LED_PIN, LOW);
  currentMode = MODE_OFF;

  server.send(200, "text/plain", "LED OFF");
}

void handlePulse() {
  logLine("HTTP", "GET /pulse from " + ipToString(server.client().remoteIP()));

  // Start a pulse: turn on LED now, will auto-turn off in loop()
  digitalWrite(LED_PIN, HIGH);
  currentMode = MODE_PULSE;
  pulseEndAtMs = millis() + PULSE_DURATION_MS;

  server.send(200, "text/plain", "LED PULSE STARTED");
}

void handleStatus() {
  // Build a tiny JSON payload with status + health info
  String modeStr;
  switch (currentMode) {
    case MODE_OFF:   modeStr = "OFF";   break;
    case MODE_ON:    modeStr = "ON";    break;
    case MODE_PULSE: modeStr = "PULSE"; break;
  }

  unsigned long up = millis();
  size_t freeHeap = ESP.getFreeHeap();   // ESP32 memory info

  String json = "{";
  json += "\"mode\":\"" + modeStr + "\",";
  json += "\"uptime_ms\":" + String(up) + ",";
  json += "\"free_heap\":" + String(freeHeap);
  json += "}";

  server.send(200, "application/json", json);
}

// ----------------- Setup & Loop ------------------------
unsigned long lastHeartbeatMs = 0;
const unsigned long HEARTBEAT_INTERVAL_MS = 5000;

void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Serial.begin(115200);
  delay(500);
  logLine("BOOT", "ESP32 starting...");

  WiFi.mode(WIFI_AP);
  bool apOk = WiFi.softAP(ssid, password);

  if (!apOk) {
    logLine("WIFI", "Failed to start Access Point!");
  } else {
    logLine("WIFI", "Access Point started.");
  }

  IPAddress ip = WiFi.softAPIP();
  logLine("WIFI", "SSID: " + String(ssid));
  logLine("WIFI", "AP IP: " + ipToString(ip));

  // HTTP routes
  server.on("/", handleRoot);
  server.on("/on", handleOn);
  server.on("/off", handleOff);
  server.on("/pulse", handlePulse);
  server.on("/status", handleStatus);

  server.onNotFound([]() {
    String path = server.uri();
    logLine("HTTP", "404 for path: " + path + " from " + ipToString(server.client().remoteIP()));
    server.send(404, "text/plain", "404: Not Found");
  });

  server.begin();
  logLine("HTTP", "Web server started on port 80.");
}

void loop() {
  // Handle incoming HTTP clients
  server.handleClient();

  // Handle LED pulse mode (non-blocking)
  if (currentMode == MODE_PULSE && millis() >= pulseEndAtMs) {
    digitalWrite(LED_PIN, LOW);
    currentMode = MODE_OFF;
    logLine("LED", "Pulse ended, LED turned OFF");
  }

  // Periodic heartbeat logs over Serial
  unsigned long now = millis();
  if (now - lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
    lastHeartbeatMs = now;
    size_t freeHeap = ESP.getFreeHeap();
    logLine("HEARTBEAT", "Uptime: " + String(now) + " ms, Free heap: " + String(freeHeap) + " bytes");
  }
}
