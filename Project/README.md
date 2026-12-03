# VisionStick AI

An IoT smart walking stick for visually impaired users combining ultrasonic obstacle alerts, graded haptic vibration feedback, audible buzzer warnings, and GPS tracking.

## Mechanical Construction
- **Stick & Handle:** Rigid white PVC pipes with PVC elbow and T-joint connectors; ergonomic grip handle with mounted SOS push button and haptic vibration motor.
- **Hardware Enclosure:** Transparent acrylic/polycarbonate box mounted on the upper PVC shaft, keeping the Arduino Uno, NEO-6M GPS module, driver circuit, status LEDs, and battery pack visible and protected.
- **Front-Mounted Sensor:** HC-SR04 ultrasonic sensor aligned forward along the PVC shaft.

## Project Files
- `VisionStick_AI.ino` — Standalone Arduino Uno firmware (ultrasonic obstacle detection, PWM haptic motor control, buzzer, SOS button, built-in NMEA GPS parser, and Serial telemetry).
- `circuit_diagram.png` — Complete labeled hardware wiring diagram.
- `prototype.png` — Physical prototype visual showing the PVC pipe stick, handle, and transparent enclosure box.

## Pin Mapping (Arduino Uno)
| Component | Pin / Connection | Arduino Uno Pin | Notes |
|---|---|---|---|
| **SOS Push Button** | Signal | `D2` | Configured as `INPUT_PULLUP` (connect other leg to `GND`) |
| **NEO-6M GPS Module** | `RX` | `D3` (via `1kΩ / 2kΩ` divider) | SoftwareSerial TX (drops 5V to ~3.3V) |
| **NEO-6M GPS Module** | `TX` | `D4` | SoftwareSerial RX |
| **Active Piezo Buzzer** | `+` / `-` | `D5` / `GND` | Audible warning for critical/near obstacles & SOS |
| **5V Vibration Motor** | Driver Base | `D6` (PWM via `1kΩ`) | Driven via `2N2222` NPN transistor + `1N4007` flyback diode |
| **Green Status LED** | Anode | `D7` (via `220Ω`) | Steady = GPS fix acquired; blinking = searching |
| **Red Alert LED** | Anode | `D8` (via `220Ω`) | Lights on obstacle detection or SOS |
| **HC-SR04 Ultrasonic** | `TRIG` / `ECHO` | `D9` / `D10` | Powered from `5V` and `GND` |
| **Battery Pack** | `+` / `-` | `VIN` / `GND` | Standalone 7.4V Li-Ion (or 5V USB power bank) |
