/*
 * ============================================================================
 *  IoT Assignment 2: Remote Actuator Control via Web Interface
 * ============================================================================
 *  Board    : ESP32 DevKit V1 (Wi-Fi Web Server equivalent to ESP8266 NodeMCU)
 *  Actuator : 2-Pin Piezo Buzzer
 *  Wiring   :
 *    - Buzzer (+) Longer Pin  -> ESP32 GPIO 25 (D25)
 *    - Buzzer (-) Shorter Pin -> ESP32 GND
 *    - Onboard Status LED     -> ESP32 GPIO 2 (built-in)
 *
 *  Web Endpoints (Port 80):
 *    - GET /        -> Responsive HTML control dashboard
 *    - GET /on      -> Turn buzzer ON (continuous)
 *    - GET /off     -> Turn buzzer OFF
 *    - GET /pulse   -> Turn buzzer ON in periodic beep/pulse mode
 *    - GET /status  -> JSON status {"state":"ON|OFF|PULSE","rssi":-55}
 * ============================================================================
 */

#include <WiFi.h>
#include <WebServer.h>

// ------------------------- Wi-Fi Credentials -------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// ------------------------- Pin Definitions ---------------------------
const uint8_t PIN_BUZZER  = 25;   // 2-Pin Buzzer (+) connected to GPIO 25
const uint8_t PIN_LED     = 2;    // ESP32 built-in status LED

// ------------------------- Actuator State ----------------------------
enum BuzzerMode {
  MODE_OFF = 0,
  MODE_ON,
  MODE_PULSE
};

BuzzerMode currentMode       = MODE_OFF;
bool pulseOutputHigh         = false;
unsigned long lastPulseMs    = 0;
const unsigned long PULSE_MS = 400;

WebServer server(80);

// ------------------------- Embedded Web UI ---------------------------
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP32 Buzzer Web Controller</title>
  <style>
    * { box-sizing: border-box; font-family: "Segoe UI", Arial, sans-serif; }
    body {
      margin: 0; min-height: 100vh; display: flex; align-items: center; justify-content: center;
      background: linear-gradient(135deg, #0f172a, #1e3a8a); color: #f8fafc; padding: 16px;
    }
    .card {
      width: 100%; max-width: 400px; background: #ffffff; color: #0f172a;
      border-radius: 16px; padding: 26px 22px; box-shadow: 0 20px 45px rgba(0,0,0,0.35);
      text-align: center;
    }
    .tag {
      display: inline-block; font-size: 11px; font-weight: 700; letter-spacing: 1px;
      text-transform: uppercase; background: #e0f2fe; color: #0369a1;
      padding: 4px 10px; border-radius: 999px; margin-bottom: 10px;
    }
    h1 { font-size: 21px; margin: 0 0 6px 0; }
    p.sub { font-size: 13px; color: #475569; margin: 0 0 18px 0; }
    .status-box {
      padding: 12px; border-radius: 10px; font-weight: 700; font-size: 15px;
      margin-bottom: 18px; border: 1px solid #cbd5e1; background: #f8fafc;
    }
    .st-on    { background: #dcfce7; color: #166534; border-color: #86efac; }
    .st-pulse { background: #fef3c7; color: #92400e; border-color: #fcd34d; }
    .st-off   { background: #f1f5f9; color: #334155; border-color: #cbd5e1; }
    .btn-row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-bottom: 10px; }
    button {
      border: none; border-radius: 10px; padding: 13px 14px; font-size: 14px;
      font-weight: 700; cursor: pointer; transition: transform 0.08s ease;
    }
    button:active { transform: scale(0.97); }
    .btn-on    { background: #16a34a; color: #ffffff; }
    .btn-off   { background: #dc2626; color: #ffffff; }
    .btn-pulse { background: #d97706; color: #ffffff; width: 100%; }
    .meta { margin-top: 16px; font-size: 12px; color: #64748b; }
  </style>
</head>
<body>
  <div class="card">
    <div class="tag">ESP32 Wi-Fi Actuator Control</div>
    <h1>2-Pin Buzzer Dashboard</h1>
    <p class="sub">Connected to ESP32 GPIO 25 &amp; GND</p>

    <div id="statusBox" class="status-box st-off">Status: LOADING...</div>

    <div class="btn-row">
      <button class="btn-on" onclick="sendCmd('/on')">TURN ON</button>
      <button class="btn-off" onclick="sendCmd('/off')">TURN OFF</button>
    </div>
    <button class="btn-pulse" onclick="sendCmd('/pulse')">BEEP / PULSE MODE</button>

    <div class="meta" id="metaInfo">Signal RSSI: -- dBm</div>
  </div>

  <script>
    function updateUI(data) {
      const box = document.getElementById('statusBox');
      box.className = 'status-box ' + (
        data.state === 'ON' ? 'st-on' : (data.state === 'PULSE' ? 'st-pulse' : 'st-off')
      );
      box.textContent = 'Buzzer Status: ' + data.state;
      document.getElementById('metaInfo').textContent =
        'GPIO 25  |  Wi-Fi RSSI: ' + data.rssi + ' dBm';
    }

    async function sendCmd(path) {
      const res = await fetch(path);
      const data = await res.json();
      updateUI(data);
    }

    async function pollStatus() {
      try {
        const res = await fetch('/status');
        const data = await res.json();
        updateUI(data);
      } catch (e) {}
    }

    pollStatus();
    setInterval(pollStatus, 2000);
  </script>
</body>
</html>
)rawliteral";

// ------------------------- Helper Functions --------------------------
const char* modeToString(BuzzerMode mode) {
  switch (mode) {
    case MODE_ON:    return "ON";
    case MODE_PULSE: return "PULSE";
    default:         return "OFF";
  }
}

void sendJsonStatus() {
  String json = "{\"state\":\"";
  json += modeToString(currentMode);
  json += "\",\"gpio\":25,\"rssi\":";
  json += String(WiFi.RSSI());
  json += "}";
  server.send(200, "application/json", json);
}

void applyBuzzerOutput(unsigned long now) {
  if (currentMode == MODE_ON) {
    digitalWrite(PIN_BUZZER, HIGH);
    digitalWrite(PIN_LED, HIGH);
  } else if (currentMode == MODE_PULSE) {
    if (now - lastPulseMs >= PULSE_MS) {
      lastPulseMs = now;
      pulseOutputHigh = !pulseOutputHigh;
      digitalWrite(PIN_BUZZER, pulseOutputHigh ? HIGH : LOW);
      digitalWrite(PIN_LED, pulseOutputHigh ? HIGH : LOW);
    }
  } else {
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED, LOW);
  }
}

// ------------------------- HTTP Handlers -----------------------------
void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleOn() {
  currentMode = MODE_ON;
  applyBuzzerOutput(millis());
  Serial.println(F("[WEB] Buzzer -> ON"));
  sendJsonStatus();
}

void handleOff() {
  currentMode = MODE_OFF;
  applyBuzzerOutput(millis());
  Serial.println(F("[WEB] Buzzer -> OFF"));
  sendJsonStatus();
}

void handlePulse() {
  currentMode = MODE_PULSE;
  pulseOutputHigh = true;
  lastPulseMs = millis();
  digitalWrite(PIN_BUZZER, HIGH);
  digitalWrite(PIN_LED, HIGH);
  Serial.println(F("[WEB] Buzzer -> PULSE"));
  sendJsonStatus();
}

void handleStatus() {
  sendJsonStatus();
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED, LOW);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print(F("Connecting to Wi-Fi"));

  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }

  Serial.println();
  Serial.print(F("Connected! Open Web Interface at: http://"));
  Serial.println(WiFi.localIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/on", HTTP_GET, handleOn);
  server.on("/off", HTTP_GET, handleOff);
  server.on("/pulse", HTTP_GET, handlePulse);
  server.on("/status", HTTP_GET, handleStatus);
  server.begin();
  Serial.println(F("HTTP Web Server started on port 80."));
}

// =====================================================================
//  MAIN LOOP
// =====================================================================
void loop() {
  server.handleClient();
  applyBuzzerOutput(millis());
}
