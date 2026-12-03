/*
 * ============================================================================
 *  IoT Assignment 3: Object Detection & GPS Tracking using ESP32
 * ============================================================================
 *  Hardware Connections (matching Assignment 3 Interface & Circuit Diagram):
 *    - Microcontroller   : ESP32 DevKit
 *    - Ultrasonic Sensor : HC-SR04
 *        VCC  -> 5V (VIN)
 *        GND  -> GND
 *        Trig -> GPIO 13 (D13)
 *        Echo -> GPIO 12 (D12)
 *    - 2-Pin Active Buzzer :
 *        Plus (+) -> GPIO 25 (D25)
 *        GND  (-) -> GND
 *    - NEO-6M GPS Module (ESP32 Hardware UART2):
 *        VCC -> 3.3V
 *        GND -> GND
 *        TXD -> GPIO 16 (RX2)
 *        RXD -> GPIO 17 (TX2)
 *
 *  Library Required:
 *    - TinyGPSPlus (by Mikal Hart) via Arduino Library Manager
 *    - Built-in HardwareSerial (Serial2) for ESP32 UART2 on pins 16 & 17
 * ============================================================================
 */

#include <TinyGPS++.h>
#include <HardwareSerial.h>

// ------------------------- Pin Definitions -------------------------
#define TRIG_PIN        13
#define ECHO_PIN        12
#define BUZZER_PIN      25
#define GPS_RX_PIN      16    // Connected to NEO-6M TXD
#define GPS_TX_PIN      17    // Connected to NEO-6M RXD

// ------------------------- Detection Threshold ---------------------
const float ALERT_DISTANCE_CM = 20.0f;

// ------------------------- Global Objects --------------------------
HardwareSerial gpsSerial(2);  // ESP32 UART2
TinyGPSPlus gps;

// ===================================================================
//  HELPER: Measure Distance via HC-SR04 (in cm)
// ===================================================================
float measureDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // 30 ms timeout (~500 cm max) prevents blocking GPS serial reads
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (duration == 0) {
    return -1.0f;
  }
  return (duration * 0.034f) / 2.0f;
}

// ===================================================================
//  HELPER: Drain Incoming GPS NMEA Data
// ===================================================================
void feedGps(unsigned long ms) {
  unsigned long start = millis();
  do {
    while (gpsSerial.available() > 0) {
      gps.encode(gpsSerial.read());
    }
  } while (millis() - start < ms);
}

// ===================================================================
//  SETUP
// ===================================================================
void setup() {
  Serial.begin(115200);
  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  delay(200);
  Serial.println(F("ESP32 Object Detection Started..."));
}

// ===================================================================
//  MAIN LOOP
// ===================================================================
void loop() {
  // Continuously feed TinyGPS++ from NEO-6M UART2
  feedGps(150);

  // Measure ultrasonic obstacle distance
  float distance = measureDistanceCm();
  bool objectDetected = (distance > 0.0f && distance < ALERT_DISTANCE_CM);

  // Drive 2-pin active buzzer
  digitalWrite(BUZZER_PIN, objectDetected ? HIGH : LOW);

  // Print formatted output matching Serial Monitor view
  Serial.print(F("Distance: "));
  if (distance > 0.0f) {
    Serial.print(distance, 1);
    Serial.print(F(" cm"));
  } else {
    Serial.print(F("Out of Range"));
  }

  Serial.print(F(" | STATUS: "));
  Serial.print(objectDetected ? F("Object Detected!") : F("No Object"));

  Serial.print(F(" | GPS: "));
  if (gps.location.isValid()) {
    Serial.print(F("Lat="));
    Serial.print(gps.location.lat(), 6);
    Serial.print(F(", Long="));
    Serial.println(gps.location.lng(), 6);
  } else {
    Serial.println(F("Loc: Searching..."));
  }

  delay(150);
}
