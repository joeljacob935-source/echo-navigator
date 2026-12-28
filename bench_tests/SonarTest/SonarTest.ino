// SonarTest -- prints all three HC-SR04 distances, motors untouched (off).
// LEFT GP17/GP16, FRONT GP28/GP22, RIGHT GP27/GP26, FRONT-2 GP3/GP4 (each ECHO via 1k, 2k to GND).
const int N = 4;
const uint8_t TRIG[N] = {17, 28, 3, 27};
const uint8_t ECHO[N] = {16, 22, 4, 26};
const char *NAME[N] = {"left ", "front ", "front2 ", "right "};

float readCm(int i) {
  digitalWrite(TRIG[i], LOW);  delayMicroseconds(2);
  digitalWrite(TRIG[i], HIGH); delayMicroseconds(10);
  digitalWrite(TRIG[i], LOW);
  unsigned long us = pulseIn(ECHO[i], HIGH, 25000);
  return us == 0 ? -1 : us / 58.0;
}

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < N; i++) { pinMode(TRIG[i], OUTPUT); pinMode(ECHO[i], INPUT); }
  // keep the four motor lines low so nothing moves
  for (uint8_t p = 18; p <= 21; p++) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
}

void loop() {
  float f1 = -1, f2 = -1;
  for (int i = 0; i < N; i++) {
    float d = readCm(i);
    if (i == 1) f1 = d; if (i == 2) f2 = d;
    Serial.print(NAME[i]);
    if (d < 0) Serial.print("no echo"); else { Serial.print(d, 1); Serial.print(" cm"); }
    Serial.print("    ");
    delay(35);
  }
  if (f1 > 0 && f2 > 0) { Serial.print("front diff "); Serial.print(f1 - f2, 1); }
  Serial.println();
  delay(200);
}
