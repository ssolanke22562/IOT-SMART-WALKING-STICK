/*
 * ============================================================================
 *  IoT Assignment 6: Assignment Based on RFID / NFC
 * ============================================================================
 *  Board   : DOIT ESP32 DEVKIT V1 (3.3V Logic)
 *  Reader  : MFRC522 13.56 MHz RFID / NFC Module (SPI Interface)
 *  Actuator: 2-Pin Active Buzzer + Onboard Status LED
 *
 *  Hardware Connections (ESP32 VSPI Default Bus):
 *    - MFRC522 3.3V  -> ESP32 3V3   (IMPORTANT: Do NOT connect to 5V)
 *    - MFRC522 GND   -> ESP32 GND
 *    - MFRC522 RST   -> ESP32 GPIO 22 (D22)
 *    - MFRC522 SDA   -> ESP32 GPIO 5  (D5 / VSPI SS)
 *    - MFRC522 SCK   -> ESP32 GPIO 18 (D18 / VSPI SCK)
 *    - MFRC522 MOSI  -> ESP32 GPIO 23 (D23 / VSPI MOSI)
 *    - MFRC522 MISO  -> ESP32 GPIO 19 (D19 / VSPI MISO)
 *    - MFRC522 IRQ   -> Not Connected (NC)
 *    - Buzzer (+)    -> ESP32 GPIO 25 (D25)
 *    - Buzzer (-)    -> ESP32 GND
 *    - Status LED    -> ESP32 GPIO 2  (Built-in LED)
 *
 *  Library Required:
 *    - MFRC522 (by GithubCommunity / Miguel Balboa) via Arduino Library Manager
 * ============================================================================
 */

#include <SPI.h>
#include <MFRC522.h>

// ------------------------- Pin Definitions ---------------------------
#define SS_PIN      5     // MFRC522 SDA / SS
#define RST_PIN     22    // MFRC522 RST
#define BUZZER_PIN  25    // 2-Pin Active Buzzer (+)
#define LED_PIN     2     // ESP32 Onboard Status LED

// ------------------------- Authorized Tag UIDs -----------------------
// Replace or add your scanned RFID/NFC card UID(s) in uppercase hex
const char* AUTHORIZED_UIDS[] = {
  "A3 7F 19 2C",
  "04 8B 42 D1"
};
const size_t NUM_AUTHORIZED = sizeof(AUTHORIZED_UIDS) / sizeof(AUTHORIZED_UIDS[0]);

MFRC522 rfid(SS_PIN, RST_PIN);

// ------------------------- Feedback Helpers --------------------------
void signalGranted() {
  digitalWrite(LED_PIN, HIGH);
  digitalWrite(BUZZER_PIN, HIGH);
  delay(180);
  digitalWrite(BUZZER_PIN, LOW);
  delay(500);
  digitalWrite(LED_PIN, LOW);
}

void signalDenied() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_PIN, HIGH);
    digitalWrite(BUZZER_PIN, HIGH);
    delay(90);
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_PIN, LOW);
    delay(90);
  }
}

String formatUidHex(const MFRC522::Uid& uid) {
  String out = "";
  for (byte i = 0; i < uid.size; i++) {
    if (uid.uidByte[i] < 0x10) {
      out += "0";
    }
    out += String(uid.uidByte[i], HEX);
    if (i < uid.size - 1) {
      out += " ";
    }
  }
  out.toUpperCase();
  return out;
}

bool isAuthorizedUid(const String& uidStr) {
  for (size_t i = 0; i < NUM_AUTHORIZED; i++) {
    if (uidStr.equalsIgnoreCase(AUTHORIZED_UIDS[i])) {
      return true;
    }
  }
  return false;
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN, LOW);

  // Initialize ESP32 VSPI bus and MFRC522 reader
  SPI.begin(18, 19, 23, SS_PIN); // SCK=18, MISO=19, MOSI=23, SS=5
  rfid.PCD_Init();
  delay(50);

  Serial.println(F("========================================"));
  Serial.println(F(" ESP32 RFID/NFC Reader Initialized"));
  Serial.println(F(" Tap an RFID Card or NFC Tag..."));
  Serial.println(F("========================================"));
}

// =====================================================================
//  MAIN LOOP
// =====================================================================
void loop() {
  // Check for a new 13.56 MHz RFID/NFC tag
  if (!rfid.PICC_IsNewCardPresent()) {
    return;
  }
  if (!rfid.PICC_ReadCardSerial()) {
    return;
  }

  String uidStr = formatUidHex(rfid.uid);
  MFRC522::PICC_Type piccType = rfid.PICC_GetType(rfid.uid.sak);

  Serial.print(F("Tag Detected | Type: "));
  Serial.print(rfid.PICC_GetTypeName(piccType));
  Serial.print(F(" | UID: "));
  Serial.print(uidStr);

  if (isAuthorizedUid(uidStr)) {
    Serial.println(F(" | STATUS: ACCESS GRANTED"));
    signalGranted();
  } else {
    Serial.println(F(" | STATUS: ACCESS DENIED"));
    signalDenied();
  }

  // Halt PICC and stop encryption on PCD so the same card can be re-read cleanly
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  delay(400);
}
