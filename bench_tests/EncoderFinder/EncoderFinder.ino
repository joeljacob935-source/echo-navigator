/*
 * EncoderFinder -- turn a wheel by hand; every 0.5 s this prints which free GPIOs
 * changed and how many times. Used to find which pins the encoder A/B wires are on.
 * Pins in use by the robot (IR, HC-SR04, motors) are skipped.
 */
const uint8_t PINS[] = {0, 1, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 22, 26, 27, 28};
const int N = sizeof(PINS);
uint32_t edges[N];
uint8_t lastState[N];

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < N; i++) {
    pinMode(PINS[i], INPUT_PULLDOWN);
    lastState[i] = digitalRead(PINS[i]);
    edges[i] = 0;
  }
}

void loop() {
  unsigned long t0 = millis();
  while (millis() - t0 < 500) {
    for (int i = 0; i < N; i++) {
      uint8_t s = digitalRead(PINS[i]);
      if (s != lastState[i]) { edges[i]++; lastState[i] = s; }
    }
  }
  bool any = false;
  for (int i = 0; i < N; i++) {
    if (edges[i] > 0) {
      Serial.print("GP"); Serial.print(PINS[i]); Serial.print("="); Serial.print(edges[i]); Serial.print("  ");
      any = true;
    }
    edges[i] = 0;
  }
  if (!any) Serial.print("(no activity)");
  Serial.println();
}
