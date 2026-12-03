/*
 * ============================================================================
 *  IoT Assignment 5: Assignment Based on GSM Module
 *  (Assignment 4 Circuit + SIM800L / SIM900A GSM SMS Alert Integration)
 * ============================================================================
 *  Hardware Connections:
 *    - Microcontroller   : DOIT ESP32 DEVKIT V1
 *    - HC-SR04 Ultrasonic:
 *        VCC  -> 5V (VIN)   |  GND -> GND
 *        Trig -> GPIO 13    |  Echo -> GPIO 12
 *    - Active Buzzer     :
 *        Plus (+) -> GPIO 14 (D14)  |  GND (-) -> GND
 *    - NEO-6M GPS Module (ESP32 Hardware UART2):
 *        VCC -> 3.3V        |  GND -> GND
 *        TXD -> GPIO 16 (RX2) | RXD -> GPIO 17 (TX2)
 *    - SIM800L / SIM900A GSM Module (ESP32 Hardware UART1):
 *        VCC -> External 4.0V–4.2V (2A) Supply (or 5V regulated module rail)
 *        GND -> Common GND with ESP32
 *        TXD -> GPIO 26 (RX1)
 *        RXD -> GPIO 27 (TX1)
 *
 *  Blynk Cloud Virtual Pins:
 *    - V0 : Real-Time Distance (cm)
 *    - V1 : GPS Latitude
 *    - V2 : GPS Longitude
 *    - V3 : Buzzer Status ("Active" / "Standby")
 *    - V4 : Event Log / SMS Alert Status
 *
 *  Libraries Required:
 *    - Blynk (<BlynkSimpleEsp32.h>)
 *    - TinyGPSPlus (<TinyGPS++.h>)
 *    - Built-in <WiFi.h> and <HardwareSerial.h>
 * ============================================================================
 */

#define BLYNK_TEMPLATE_ID   "TMPLxxxxxx"
#define BLYNK_TEMPLATE_NAME "Object Detection GSM Cloud"
#define BLYNK_AUTH_TOKEN    "YOUR_BLYNK_AUTH_TOKEN"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

// ------------------------- Wi-Fi & GSM Config ------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* ALERT_PHONE   = "+91XXXXXXXXXX";  // Emergency recipient number

// ------------------------- Pin Definitions ---------------------------
#define TRIG_PIN     13
#define ECHO_PIN     12
#define BUZZER_PIN   14
#define GPS_RX_PIN   16   // Connected to NEO-6M TXD
#define GPS_TX_PIN   17   // Connected to NEO-6M RXD
#define GSM_RX_PIN   26   // Connected to SIM800L/SIM900A TXD
#define GSM_TX_PIN   27   // Connected to SIM800L/SIM900A RXD

// ------------------------- Thresholds & Timers -----------------------
const float         DISTANCE_THRESHOLD_CM = 30.0f;
const unsigned long SMS_COOLDOWN_MS       = 30000UL; // Prevent SMS flooding

// ------------------------- Global Objects ----------------------------
HardwareSerial gsmSerial(1);  // ESP32 UART1 -> GSM Module
HardwareSerial gpsSerial(2);  // ESP32 UART2 -> NEO-6M GPS
TinyGPSPlus gps;
BlynkTimer timer;

unsigned long lastSmsSentMs = 0;

// =====================================================================
//  HELPER: Measure Distance via HC-SR04 (in cm)
// =====================================================================
float measureDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (duration == 0) {
    return -1.0f;
  }
  return (duration * 0.034f) / 2.0f;
}

// =====================================================================
//  HELPER: Initialize GSM Module via AT Commands
// =====================================================================
void initGsmModule() {
  Serial.println(F("[GSM] Initializing SIM800L/SIM900A..."));
  gsmSerial.println("AT");
  delay(500);
  gsmSerial.println("AT+CMGF=1"); // Set SMS Text Mode
  delay(500);
  gsmSerial.println("AT+CNMI=2,2,0,0,0");
  delay(300);
  Serial.println(F("[GSM] Text Mode Ready."));
}

// =====================================================================
//  HELPER: Send Emergency SMS Alert with Google Maps GPS Link
// =====================================================================
bool sendSmsAlert(float distanceCm, bool hasGpsFix, double lat, double lng) {
  unsigned long now = millis();
  if (lastSmsSentMs != 0 && (now - lastSmsSentMs < SMS_COOLDOWN_MS)) {
    return false; // Cooldown active
  }

  lastSmsSentMs = now;
  String msg = "ALERT! Obstacle detected at " + String(distanceCm, 1) + " cm.\n";
  if (hasGpsFix) {
    msg += "Location: https://maps.google.com/?q=" + String(lat, 6) + "," + String(lng, 6);
  } else {
    msg += "GPS Status: Searching for fix...";
  }

  Serial.println(F("[GSM] Sending SMS Alert..."));
  gsmSerial.println("AT+CMGF=1");
  delay(300);
  gsmSerial.print("AT+CMGS=\"");
  gsmSerial.print(ALERT_PHONE);
  gsmSerial.println("\"");
  delay(400);
  gsmSerial.print(msg);
  delay(200);
  gsmSerial.write(26); // Ctrl+Z ASCII 26 to transmit SMS
  delay(1000);

  Serial.println("[GSM] SMS Dispatched -> " + msg);
  return true;
}

// =====================================================================
//  PERIODIC TELEMETRY, BUZZER, BLYNK & GSM ALERT (Every 1000 ms)
// =====================================================================
void runTelemetryAndAlerts() {
  float distance = measureDistanceCm();
  bool objectDetected = (distance > 0.0f && distance <= DISTANCE_THRESHOLD_CM);

  // 1. Local Buzzer Feedback
  digitalWrite(BUZZER_PIN, objectDetected ? HIGH : LOW);

  // 2. GPS Coordinates
  bool hasFix = gps.location.isValid();
  double lat = hasFix ? gps.location.lat() : 0.0;
  double lng = hasFix ? gps.location.lng() : 0.0;
  String locText = hasFix ? (String(lat, 6) + ", " + String(lng, 6)) : "Searching...";

  // 3. Trigger GSM SMS if obstacle detected and cooldown elapsed
  bool smsSentNow = false;
  if (objectDetected) {
    smsSentNow = sendSmsAlert(distance, hasFix, lat, lng);
  }

  // 4. Push Telemetry to Blynk Cloud
  if (distance > 0.0f) {
    Blynk.virtualWrite(V0, distance);
  }
  if (hasFix) {
    Blynk.virtualWrite(V1, lat);
    Blynk.virtualWrite(V2, lng);
  }
  Blynk.virtualWrite(V3, objectDetected ? "Active" : "Standby");

  String eventMsg = objectDetected
      ? ("ALERT: " + String(distance, 1) + " cm | GPS: " + locText + (smsSentNow ? " | SMS SENT" : ""))
      : ("Clear (" + (distance > 0 ? String(distance, 1) + " cm" : "OOR") + ") | GPS: " + locText);
  Blynk.virtualWrite(V4, eventMsg);

  Serial.println(eventMsg);
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  gsmSerial.begin(9600, SERIAL_8N1, GSM_RX_PIN, GSM_TX_PIN);
  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  initGsmModule();

  Serial.println(F("Connecting to Wi-Fi & Blynk Cloud..."));
  Blynk.begin(BLYNK_AUTH_TOKEN, WIFI_SSID, WIFI_PASSWORD);

  timer.setInterval(1000L, runTelemetryAndAlerts);
}

// =====================================================================
//  MAIN LOOP
// =====================================================================
void loop() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  Blynk.run();
  timer.run();
}
