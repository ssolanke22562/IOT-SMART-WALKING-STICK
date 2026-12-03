/*
 * ============================================================================
 *  IoT Assignment 4: ESP32 Object Detection & Location System with Cloud Integration
 * ============================================================================
 *  Hardware Connections (matching Assignment 4 Interfacing & Schematic Diagram):
 *    - Microcontroller   : DOIT ESP32 DEVKIT V1
 *    - Ultrasonic Sensor : HC-SR04
 *        VCC  -> 5V (VIN)
 *        GND  -> GND
 *        Trig -> GPIO 13 (D13)
 *        Echo -> GPIO 12 (D12)
 *    - Active Buzzer     :
 *        Plus (+) -> GPIO 14 (D14)
 *        GND  (-) -> GND
 *    - NEO-6M GPS Module (ESP32 Hardware UART2):
 *        VCC -> 3.3V
 *        GND -> GND
 *        TXD -> GPIO 16 (RX2)
 *        RXD -> GPIO 17 (TX2)
 *
 *  Blynk IoT Cloud Virtual Pins (Blynk Web Console):
 *    - V0 : Real-Time Ultrasonic Distance (cm) [Gauge & Historical Chart]
 *    - V1 : GPS Latitude (float, 6 decimals)
 *    - V2 : GPS Longitude (float, 6 decimals)
 *    - V3 : Buzzer Status ("Active" / "Standby")
 *    - V4 : Event Log / Alert Message
 *
 *  Required Libraries (Arduino Library Manager):
 *    - Blynk (by Volodymyr Shymanskyy) -> <BlynkSimpleEsp32.h>
 *    - TinyGPSPlus (by Mikal Hart)     -> <TinyGPS++.h>
 * ============================================================================
 */

// Replace with your Blynk Template ID, Template Name, and Auth Token
#define BLYNK_TEMPLATE_ID   "TMPLxxxxxx"
#define BLYNK_TEMPLATE_NAME "Object Detection Cloud"
#define BLYNK_AUTH_TOKEN    "YOUR_BLYNK_AUTH_TOKEN"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

// ------------------------- Wi-Fi Credentials -------------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// ------------------------- Pin Definitions ---------------------------
#define TRIG_PIN    13
#define ECHO_PIN    12
#define BUZZER_PIN  14
#define GPS_RX_PIN  16    // Connected to NEO-6M TXD
#define GPS_TX_PIN  17    // Connected to NEO-6M RXD

// ------------------------- Detection Threshold -----------------------
const float DISTANCE_THRESHOLD_CM = 30.0f;

// ------------------------- Global Objects ----------------------------
HardwareSerial gpsSerial(2);  // ESP32 UART2
TinyGPSPlus gps;
BlynkTimer timer;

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
//  PERIODIC SENSOR READ & BLYNK CLOUD TELEMETRY (Every 1000 ms)
// =====================================================================
void sendCloudTelemetry() {
  float distance = measureDistanceCm();
  bool objectDetected = (distance > 0.0f && distance <= DISTANCE_THRESHOLD_CM);

  // Control local buzzer actuator
  digitalWrite(BUZZER_PIN, objectDetected ? HIGH : LOW);

  // Push distance to Blynk Gauge / Chart (V0)
  if (distance > 0.0f) {
    Blynk.virtualWrite(V0, distance);
  }

  // Push GPS coordinates if valid fix is available (V1, V2)
  String locText = "Searching...";
  if (gps.location.isValid()) {
    double lat = gps.location.lat();
    double lng = gps.location.lng();
    Blynk.virtualWrite(V1, lat);
    Blynk.virtualWrite(V2, lng);
    locText = String(lat, 6) + ", " + String(lng, 6);
  }

  // Push Buzzer Status (V3) & Event Log message (V4)
  String buzzerStatus = objectDetected ? "Active" : "Standby";
  Blynk.virtualWrite(V3, buzzerStatus);

  String eventMsg = objectDetected
      ? ("ALERT: Object at " + String(distance, 1) + " cm | GPS: " + locText)
      : ("Clear (" + (distance > 0 ? String(distance, 1) + " cm" : "OOR") + ") | GPS: " + locText);
  Blynk.virtualWrite(V4, eventMsg);

  // Log to USB Serial Monitor
  Serial.println(eventMsg);
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  Serial.println(F("Connecting to Wi-Fi & Blynk Cloud..."));
  Blynk.begin(BLYNK_AUTH_TOKEN, WIFI_SSID, WIFI_PASSWORD);

  // Run telemetry + cloud upload once every second (Blynk rate-limit safe)
  timer.setInterval(1000L, sendCloudTelemetry);
}

// =====================================================================
//  MAIN LOOP
// =====================================================================
void loop() {
  // Continuously feed TinyGPS++ from NEO-6M UART2
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  Blynk.run();
  timer.run();
}
