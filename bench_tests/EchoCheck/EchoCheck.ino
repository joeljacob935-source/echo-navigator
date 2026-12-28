// EchoCheck -- wiring check for the 2nd front HC-SR04 (TRIG GP3, ECHO GP4). Motors untouched.
void setup() {
  Serial.begin(115200);
  pinMode(3, OUTPUT); digitalWrite(3, LOW);
  pinMode(4, INPUT);
  for (uint8_t p = 18; p <= 21; p++) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
}
void loop() {
  int idle = digitalRead(4);
  digitalWrite(3, HIGH); delayMicroseconds(10); digitalWrite(3, LOW);
  unsigned long t0 = micros(); bool wentHigh = false; unsigned long hi = 0;
  while (micros() - t0 < 60000) {                 // watch GP4 for 60 ms
    if (digitalRead(4)) { if (!wentHigh) { wentHigh = true; hi = micros(); } }
    else if (wentHigh) break;
  }
  unsigned long width = wentHigh ? micros() - hi : 0;
  Serial.print("GP4 idle "); Serial.print(idle);
  Serial.print("   after trigger: "); Serial.print(wentHigh ? "went HIGH" : "never went high");
  if (wentHigh) { Serial.print(" for "); Serial.print(width); Serial.print(" us = "); Serial.print(width / 58.0, 1); Serial.print(" cm"); }
  Serial.println();
  delay(300);
}
