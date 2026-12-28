/*
 * Direction test -- holds one motor state until told otherwise, so IN1/IN2
 * can be measured with a multimeter (black probe on L298N GND screw).
 * Starts in STOP. Serial 115200, send one letter:
 *
 *   s  STOP           expect IN1 ~0 V, IN2 ~0 V   (both optos ON)
 *   c  CLOCKWISE      expect IN1 ~5 V, IN2 ~0 V
 *   a  ANTICLOCKWISE  expect IN1 ~0 V, IN2 ~5 V
 *
 * Same pins and opto inversion as MotorControl.ino.
 */

const uint8_t IN1_PIN = 15;   // GP15 -> opto 1 -> IN1
const uint8_t IN2_PIN = 14;   // GP14 -> opto 2 -> IN2

// Full on/off only (no PWM). Opto inverts: GPIO HIGH -> INx LOW.
void setInputs(bool in1High, bool in2High) {
  digitalWrite(IN1_PIN, in1High ? LOW : HIGH);
  digitalWrite(IN2_PIN, in2High ? LOW : HIGH);
  digitalWrite(LED_BUILTIN, in1High || in2High);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);
  setInputs(false, false);
}

void loop() {
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 's': setInputs(false, false); Serial.println("STOP          expect IN1 ~0V, IN2 ~0V"); break;
    case 'c': setInputs(true,  false); Serial.println("CLOCKWISE     expect IN1 ~5V, IN2 ~0V"); break;
    case 'a': setInputs(false, true);  Serial.println("ANTICLOCKWISE expect IN1 ~0V, IN2 ~5V"); break;
  }
}
