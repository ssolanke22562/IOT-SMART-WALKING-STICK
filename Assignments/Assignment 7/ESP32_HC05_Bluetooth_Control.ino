/*
 * ============================================================================
 *  IoT Assignment 7: Assignment Based on Bluetooth Module
 * ============================================================================
 *  Board    : DOIT ESP32 DEVKIT V1 (3.3V Logic)
 *  Module   : HC-05 Classic Bluetooth SPP Module (UART2 @ 9600 baud)
 *  Actuator : 2-Pin Active Buzzer + Built-in Status LED
 *
 *  Hardware Connections:
 *    - HC-05 VCC -> ESP32 5V (VIN)   (HC-05 breakout has onboard 3.3V reg)
 *    - HC-05 GND -> ESP32 GND
 *    - HC-05 TXD -> ESP32 GPIO 16 (RX2)
 *    - HC-05 RXD -> ESP32 GPIO 17 (TX2) (3.3V TX from ESP32 is safe for HC-05)
 *    - Buzzer (+) -> ESP32 GPIO 25 (D25)
 *    - Buzzer (-) -> ESP32 GND
 *    - Status LED -> ESP32 GPIO 2  (Built-in LED)
 *
 *  Supported Bluetooth Terminal Commands (Smartphone App @ 9600 baud):
 *    - '1' or "ON"     -> Turn Buzzer & LED ON
 *    - '0' or "OFF"    -> Turn Buzzer & LED OFF
 *    - '2' or "PULSE"  -> Beep / Pulse Mode (400 ms toggle)
 *    - '?' or "STATUS" -> Return current actuator state over Bluetooth
 *
 *  No external libraries required beyond built-in <HardwareSerial.h>.
 * ============================================================================
 */

#include <HardwareSerial.h>

// ------------------------- Pin Definitions ---------------------------
#define BT_RX_PIN    16   // Connected to HC-05 TXD
#define BT_TX_PIN    17   // Connected to HC-05 RXD
#define BUZZER_PIN   25   // 2-Pin Active Buzzer (+)
#define LED_PIN      2    // ESP32 Built-in Status LED

// ------------------------- Global Objects & State --------------------
HardwareSerial btSerial(2); // ESP32 Hardware UART2

enum ActuatorMode {
  MODE_OFF = 0,
  MODE_ON,
  MODE_PULSE
};

ActuatorMode currentMode     = MODE_OFF;
bool pulseHigh               = false;
unsigned long lastPulseMs    = 0;
const unsigned long PULSE_MS = 400;

String cmdBuffer = "";

// ------------------------- Helpers -----------------------------------
const char* modeName(ActuatorMode m) {
  switch (m) {
    case MODE_ON:    return "ON";
    case MODE_PULSE: return "PULSE";
    default:         return "OFF";
  }
}

void applyActuator(unsigned long now) {
  if (currentMode == MODE_ON) {
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(LED_PIN, HIGH);
  } else if (currentMode == MODE_PULSE) {
    if (now - lastPulseMs >= PULSE_MS) {
      lastPulseMs = now;
      pulseHigh = !pulseHigh;
      digitalWrite(BUZZER_PIN, pulseHigh ? HIGH : LOW);
      digitalWrite(LED_PIN, pulseHigh ? HIGH : LOW);
    }
  } else {
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_PIN, LOW);
  }
}

void handleBluetoothCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd.length() == 0) return;

  if (cmd == "1" || cmd == "ON") {
    currentMode = MODE_ON;
    applyActuator(millis());
    btSerial.println(F("ACK: Buzzer -> ON"));
    Serial.println(F("[BT] Command ON -> Buzzer ON"));
  } else if (cmd == "0" || cmd == "OFF") {
    currentMode = MODE_OFF;
    applyActuator(millis());
    btSerial.println(F("ACK: Buzzer -> OFF"));
    Serial.println(F("[BT] Command OFF -> Buzzer OFF"));
  } else if (cmd == "2" || cmd == "PULSE") {
    currentMode = MODE_PULSE;
    pulseHigh = true;
    lastPulseMs = millis();
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(LED_PIN, HIGH);
    btSerial.println(F("ACK: Buzzer -> PULSE MODE"));
    Serial.println(F("[BT] Command PULSE -> Beep Mode Active"));
  } else if (cmd == "?" || cmd == "STATUS") {
    btSerial.print(F("STATUS: "));
    btSerial.println(modeName(currentMode));
  } else {
    btSerial.println(F("ERR: Send 1/ON, 0/OFF, 2/PULSE, or STATUS"));
  }
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  btSerial.begin(9600, SERIAL_8N1, BT_RX_PIN, BT_TX_PIN);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN, LOW);

  Serial.println(F("=============================================="));
  Serial.println(F(" ESP32 + HC-05 Bluetooth Control Ready"));
  Serial.println(F(" Pair with 'HC-05' (PIN: 1234 or 0000)"));
  Serial.println(F(" Send: 1/ON, 0/OFF, 2/PULSE, STATUS"));
  Serial.println(F("=============================================="));
}

// =====================================================================
//  MAIN LOOP
// =====================================================================
void loop() {
  // Read incoming Bluetooth characters from HC-05 (UART2)
  while (btSerial.available() > 0) {
    char c = (char)btSerial.read();

    // Support single-character instant commands ('1', '0', '2', '?') or newline-terminated words
    if (c == '\r' || c == '\n') {
      if (cmdBuffer.length() > 0) {
        handleBluetoothCommand(cmdBuffer);
        cmdBuffer = "";
      }
    } else {
      cmdBuffer += c;
      if (cmdBuffer == "1" || cmdBuffer == "0" || cmdBuffer == "2" || cmdBuffer == "?") {
        handleBluetoothCommand(cmdBuffer);
        cmdBuffer = "";
      }
    }
  }

  applyActuator(millis());
}
