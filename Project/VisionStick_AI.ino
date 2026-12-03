/*
 * ============================================================================
 *  VisionStick AI - Smart Walking Stick for Visually Impaired Users
 * ============================================================================
 *  Hardware Architecture (PVC Pipe Stick & Transparent Box Enclosure):
 *    - Microcontroller   : Arduino Uno (ATmega328P)
 *    - Obstacle Sensor   : HC-SR04 Ultrasonic Distance Sensor
 *    - Haptic Feedback   : 5V Vibration Motor via 2N2222 NPN + 1N4007 Diode
 *    - Audible Alert     : Active Piezo Buzzer
 *    - GPS Tracking      : NEO-6M GPS Module (NMEA 0183 over SoftwareSerial)
 *    - Emergency Input   : SOS Push Button on PVC handle (Active LOW)
 *    - Status Indicators : Green (System/GPS) & Red (Obstacle/SOS) LEDs
 *    - Power Supply      : 5V / 7.4V Li-Ion Battery Pack (standalone)
 *
 *  Zero external libraries required beyond built-in <SoftwareSerial.h>.
 * ============================================================================
 */

#include <SoftwareSerial.h>

// ------------------------- Pin Definitions -------------------------
const uint8_t PIN_SOS_BTN     = 2;   // Handle SOS button (INPUT_PULLUP, active LOW)
const uint8_t PIN_GPS_TX      = 3;   // Arduino TX -> 1k/2k divider -> NEO-6M RX
const uint8_t PIN_GPS_RX      = 4;   // Arduino RX <- NEO-6M TX
const uint8_t PIN_BUZZER      = 5;   // Active buzzer (+)
const uint8_t PIN_VIB_MOTOR   = 6;   // PWM -> 1k resistor -> 2N2222 base -> Motor
const uint8_t PIN_LED_STATUS  = 7;   // Green LED (via 220 ohm resistor)
const uint8_t PIN_LED_ALERT   = 8;   // Red LED (via 220 ohm resistor)
const uint8_t PIN_US_TRIG     = 9;   // HC-SR04 TRIG
const uint8_t PIN_US_ECHO     = 10;  // HC-SR04 ECHO

// ------------------------- Distance Thresholds (cm) ----------------
const int DIST_CRITICAL_CM    = 40;  // Immediate stop / strong continuous alert
const int DIST_NEAR_CM        = 90;  // Close obstacle / rapid haptic + beep
const int DIST_FAR_CM         = 160; // Early warning / gentle haptic pulse
const int DIST_MAX_VALID_CM   = 400; // HC-SR04 reliable max range

// ------------------------- Timing Intervals (ms) -------------------
const unsigned long SENSOR_INTERVAL_MS     = 80;
const unsigned long TELEMETRY_INTERVAL_MS  = 500;
const unsigned long GPS_REPORT_INTERVAL_MS = 2000;
const unsigned long SOS_DEBOUNCE_MS        = 250;

// ------------------------- Serial & GPS State ----------------------
SoftwareSerial gpsSerial(PIN_GPS_RX, PIN_GPS_TX); // (RX, TX)

struct GpsData {
  bool   hasFix;
  double latitude;
  double longitude;
  int    satellites;
};

GpsData gpsState = {false, 0.0, 0.0, 0};

char nmeaBuffer[110];
uint8_t nmeaIndex = 0;

// ------------------------- Runtime State ---------------------------
unsigned long lastSensorMs     = 0;
unsigned long lastTelemetryMs  = 0;
unsigned long lastGpsReportMs  = 0;
unsigned long lastSosTriggerMs = 0;

int currentDistanceCm = -1;
String currentZone    = "CLEAR";
bool sosActive        = false;

// ------------------------- Helper Prototypes -----------------------
int readUltrasonicFilteredCm();
int readSingleUltrasonicCm();
void updateFeedback(int distCm, unsigned long now);
void processGpsStream();
void parseNmeaSentence(const char* sentence);
double nmeaCoordToDecimal(const char* coordStr, char hemi);
void sendTelemetry(unsigned long now);

// ===================================================================
//  SETUP
// ===================================================================
void setup() {
  Serial.begin(9600);
  gpsSerial.begin(9600);

  pinMode(PIN_SOS_BTN, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_VIB_MOTOR, OUTPUT);
  pinMode(PIN_LED_STATUS, OUTPUT);
  pinMode(PIN_LED_ALERT, OUTPUT);
  pinMode(PIN_US_TRIG, OUTPUT);
  pinMode(PIN_US_ECHO, INPUT);

  digitalWrite(PIN_US_TRIG, LOW);
  digitalWrite(PIN_BUZZER, LOW);
  analogWrite(PIN_VIB_MOTOR, 0);
  digitalWrite(PIN_LED_ALERT, LOW);
  digitalWrite(PIN_LED_STATUS, HIGH);

  // Startup self-test pulse (150 ms) so user feels cane is active
  analogWrite(PIN_VIB_MOTOR, 180);
  digitalWrite(PIN_BUZZER, HIGH);
  delay(150);
  analogWrite(PIN_VIB_MOTOR, 0);
  digitalWrite(PIN_BUZZER, LOW);

  Serial.println(F("VisionStick AI Ready"));
}

// ===================================================================
//  MAIN LOOP
// ===================================================================
void loop() {
  unsigned long now = millis();

  // 1. Continuously read incoming GPS NMEA sentences
  processGpsStream();

  // 2. Check handle SOS Emergency Button (active LOW)
  if (digitalRead(PIN_SOS_BTN) == LOW) {
    if (now - lastSosTriggerMs > SOS_DEBOUNCE_MS) {
      lastSosTriggerMs = now;
      sosActive = !sosActive;
      Serial.print(F("$SOS,"));
      Serial.println(sosActive ? 1 : 0);
      if (sosActive && gpsState.hasFix) {
        Serial.print(F("SOS Location: https://maps.google.com/?q="));
        Serial.print(gpsState.latitude, 6);
        Serial.print(F(","));
        Serial.println(gpsState.longitude, 6);
      }
    }
  }

  // 3. Periodically sample Ultrasonic Sensor
  if (now - lastSensorMs >= SENSOR_INTERVAL_MS) {
    lastSensorMs = now;
    currentDistanceCm = readUltrasonicFilteredCm();

    if (currentDistanceCm > 0 && currentDistanceCm <= DIST_CRITICAL_CM) {
      currentZone = "CRITICAL";
    } else if (currentDistanceCm > 0 && currentDistanceCm <= DIST_NEAR_CM) {
      currentZone = "NEAR";
    } else if (currentDistanceCm > 0 && currentDistanceCm <= DIST_FAR_CM) {
      currentZone = "FAR";
    } else {
      currentZone = "CLEAR";
    }
  }

  // 4. Drive Haptic Motor, Buzzer & LEDs
  updateFeedback(currentDistanceCm, now);

  // 5. Print Telemetry to Serial Monitor
  sendTelemetry(now);
}

// ===================================================================
//  ULTRASONIC DISTANCE MEASUREMENT (Median-of-3 Filter)
// ===================================================================
int readSingleUltrasonicCm() {
  digitalWrite(PIN_US_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_US_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG, LOW);

  // 25 ms timeout (~430 cm max) prevents blocking GPS loop
  unsigned long duration = pulseIn(PIN_US_ECHO, HIGH, 25000UL);
  if (duration == 0) {
    return -1; // Out of range / no echo
  }

  int cm = (int)((duration * 0.0343f) / 2.0f);
  if (cm <= 2 || cm > DIST_MAX_VALID_CM) {
    return -1;
  }
  return cm;
}

int readUltrasonicFilteredCm() {
  int samples[3];
  int validCount = 0;

  for (int i = 0; i < 3; i++) {
    int val = readSingleUltrasonicCm();
    if (val > 0) {
      samples[validCount++] = val;
    }
    delayMicroseconds(500);
  }

  if (validCount == 0) return -1;
  if (validCount == 1) return samples[0];
  if (validCount == 2) return (samples[0] + samples[1]) / 2;

  // Sort 3 values and return median
  if (samples[0] > samples[1]) { int t = samples[0]; samples[0] = samples[1]; samples[1] = t; }
  if (samples[1] > samples[2]) { int t = samples[1]; samples[1] = samples[2]; samples[2] = t; }
  if (samples[0] > samples[1]) { int t = samples[0]; samples[0] = samples[1]; samples[1] = t; }
  return samples[1];
}

// ===================================================================
//  HAPTIC & AUDIBLE FEEDBACK CONTROLLER
// ===================================================================
void updateFeedback(int distCm, unsigned long now) {
  // SOS override pattern (highest priority)
  if (sosActive) {
    bool pulseOn = ((now / 200) % 2) == 0;
    analogWrite(PIN_VIB_MOTOR, pulseOn ? 255 : 0);
    digitalWrite(PIN_BUZZER, pulseOn ? HIGH : LOW);
    digitalWrite(PIN_LED_ALERT, pulseOn ? HIGH : LOW);
    digitalWrite(PIN_LED_STATUS, pulseOn ? LOW : HIGH);
    return;
  }

  // Green Status LED: steady when GPS fix acquired, slow blink while searching
  if (gpsState.hasFix) {
    digitalWrite(PIN_LED_STATUS, HIGH);
  } else {
    digitalWrite(PIN_LED_STATUS, ((now / 700) % 2) == 0 ? HIGH : LOW);
  }

  // Graded obstacle feedback based on ultrasonic distance
  if (distCm > 0 && distCm <= DIST_CRITICAL_CM) {
    // Critical: strong continuous haptic + rapid beep
    analogWrite(PIN_VIB_MOTOR, 255);
    digitalWrite(PIN_BUZZER, ((now / 100) % 2) == 0 ? HIGH : LOW);
    digitalWrite(PIN_LED_ALERT, HIGH);
  } else if (distCm > 0 && distCm <= DIST_NEAR_CM) {
    // Near: pulsed strong haptic + medium beep
    bool on = ((now / 180) % 2) == 0;
    analogWrite(PIN_VIB_MOTOR, on ? 210 : 0);
    digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
    digitalWrite(PIN_LED_ALERT, HIGH);
  } else if (distCm > 0 && distCm <= DIST_FAR_CM) {
    // Far: gentle periodic haptic reminder, buzzer quiet
    bool on = (now % 600) < 150;
    analogWrite(PIN_VIB_MOTOR, on ? 140 : 0);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED_ALERT, on ? HIGH : LOW);
  } else {
    // Clear path
    analogWrite(PIN_VIB_MOTOR, 0);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED_ALERT, LOW);
  }
}

// ===================================================================
//  SERIAL TELEMETRY OUTPUT (FOR DEBUGGING / LOGGING)
// ===================================================================
void sendTelemetry(unsigned long now) {
  if (now - lastTelemetryMs >= TELEMETRY_INTERVAL_MS) {
    lastTelemetryMs = now;
    Serial.print(F("$OBS,"));
    Serial.print(currentDistanceCm);
    Serial.print(F(","));
    Serial.println(currentZone);
  }

  if (now - lastGpsReportMs >= GPS_REPORT_INTERVAL_MS) {
    lastGpsReportMs = now;
    Serial.print(F("$GPS,"));
    Serial.print(gpsState.hasFix ? 1 : 0);
    Serial.print(F(","));
    Serial.print(gpsState.latitude, 6);
    Serial.print(F(","));
    Serial.print(gpsState.longitude, 6);
    Serial.print(F(","));
    Serial.println(gpsState.satellites);
  }
}

// ===================================================================
//  BUILT-IN NMEA GPS PARSER ($GPRMC / $GNRMC & $GPGGA / $GNGGA)
// ===================================================================
void processGpsStream() {
  while (gpsSerial.available() > 0) {
    char c = (char)gpsSerial.read();
    if (c == '$') {
      nmeaIndex = 0;
      nmeaBuffer[nmeaIndex++] = c;
    } else if (c == '\r' || c == '\n') {
      if (nmeaIndex > 6) {
        nmeaBuffer[nmeaIndex] = '\0';
        parseNmeaSentence(nmeaBuffer);
      }
      nmeaIndex = 0;
    } else if (nmeaIndex > 0 && nmeaIndex < sizeof(nmeaBuffer) - 1) {
      nmeaBuffer[nmeaIndex++] = c;
    }
  }
}

void parseNmeaSentence(const char* sentence) {
  char buf[110];
  strncpy(buf, sentence, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = '\0';

  bool isRmc = (strncmp(buf, "$GPRMC", 6) == 0 || strncmp(buf, "$GNRMC", 6) == 0);
  bool isGga = (strncmp(buf, "$GPGGA", 6) == 0 || strncmp(buf, "$GNGGA", 6) == 0);
  if (!isRmc && !isGga) return;

  char* fields[15];
  uint8_t count = 0;
  char* p = buf;
  fields[count++] = p;

  while (*p && count < 15) {
    if (*p == ',' || *p == '*') {
      *p = '\0';
      fields[count++] = p + 1;
    }
    p++;
  }

  if (isRmc && count >= 7) {
    if (fields[2][0] == 'A' && strlen(fields[3]) >= 4 && strlen(fields[5]) >= 5) {
      gpsState.hasFix    = true;
      gpsState.latitude  = nmeaCoordToDecimal(fields[3], fields[4][0]);
      gpsState.longitude = nmeaCoordToDecimal(fields[5], fields[6][0]);
    } else if (fields[2][0] == 'V') {
      gpsState.hasFix = false;
    }
  } else if (isGga && count >= 8) {
    int fixQ = atoi(fields[6]);
    gpsState.satellites = atoi(fields[7]);
    if (fixQ > 0 && strlen(fields[2]) >= 4 && strlen(fields[4]) >= 5) {
      gpsState.hasFix    = true;
      gpsState.latitude  = nmeaCoordToDecimal(fields[2], fields[3][0]);
      gpsState.longitude = nmeaCoordToDecimal(fields[4], fields[5][0]);
    }
  }
}

double nmeaCoordToDecimal(const char* coordStr, char hemi) {
  double raw = atof(coordStr);
  int degrees = (int)(raw / 100.0);
  double minutes = raw - (degrees * 100.0);
  double decimal = degrees + (minutes / 60.0);
  if (hemi == 'S' || hemi == 'W') {
    decimal = -decimal;
  }
  return decimal;
}
