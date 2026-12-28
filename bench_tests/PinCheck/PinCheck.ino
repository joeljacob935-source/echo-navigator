/*
 * PinCheck -- diagnostic for the two-breadboard robot (4 x 4N25 -> L298N)
 *
 * Turns each opto channel fully ON (no PWM) for 3 s, one at a time, and prints
 * which one. Watch the wheels (lift them off the table) and the L298N LEDs.
 * Also prints the HC-SR04 distance between steps.
 *
 *   GP21 -> IN1, GP20 -> IN2 (left motor)   GP19 -> IN3, GP18 -> IN4 (right motor)
 *   HC-SR04: TRIG GP17, ECHO GP16
 *
 * Serial Monitor 115200. USB can stay plugged in with the battery connected:
 * the optos keep the two grounds apart.
 */

const uint8_t IN_PINS[4] = {21, 20, 19, 18};
const char *IN_NAMES[4] = {"GP21 -> IN1 (left motor, one way)",
                           "GP20 -> IN2 (left motor, other way)",
                           "GP19 -> IN3 (right motor, one way)",
                           "GP18 -> IN4 (right motor, other way)"};
const uint8_t TRIG_PIN = 17;
const uint8_t ECHO_PIN = 16;

float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long us = pulseIn(ECHO_PIN, HIGH, 25000);
  if (us == 0) return -1;
  return us / 58.0;
}

void allOff() {
  for (int i = 0; i < 4; i++) digitalWrite(IN_PINS[i], LOW);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  for (int i = 0; i < 4; i++) pinMode(IN_PINS[i], OUTPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  allOff();
  delay(2000);
}

void loop() {
  for (int i = 0; i < 4; i++) {
    allOff();
    float d = readDistanceCm();
    Serial.print("distance: ");
    if (d < 0) Serial.println("no echo"); else { Serial.print(d, 1); Serial.println(" cm"); }
    delay(700);
    Serial.print("ON  ");
    Serial.println(IN_NAMES[i]);
    digitalWrite(LED_BUILTIN, HIGH);
    digitalWrite(IN_PINS[i], HIGH);
    delay(3000);
    digitalWrite(IN_PINS[i], LOW);
    digitalWrite(LED_BUILTIN, LOW);
    Serial.println("off");
  }
}
