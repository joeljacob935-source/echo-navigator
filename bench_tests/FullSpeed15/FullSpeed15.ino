// FullSpeed15 -- WHEELS IN THE AIR. Press BOOTSEL: both motors at 255 for 15 s, speed printed every second.
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;
const uint8_t L_A = 10, L_B = 11, R_A = 15, R_B = 14;
const int L_SIGN = +1, R_SIGN = -1;
volatile long leftRaw = 0, rightRaw = 0; volatile uint8_t ls = 0, rs = 0;
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge()  { uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B); leftRaw  += QDEC[ls][s]; ls = s; }
void rightEdge() { uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B); rightRaw += QDEC[rs][s]; rs = s; }
long lc() { noInterrupts(); long v = leftRaw;  interrupts(); return v * L_SIGN; }
long rc() { noInterrupts(); long v = rightRaw; interrupts(); return v * R_SIGN; }
void driveOne(uint8_t a, uint8_t b, int sp, bool rev) {
  if (rev) sp = -sp;
  if (sp >= 0) { analogWrite(a, sp); analogWrite(b, 0); } else { analogWrite(a, 0); analogWrite(b, -sp); }
}
void setMotors(int l, int r) { driveOne(LEFT_INA_PIN, LEFT_INB_PIN, l, LEFT_REVERSED); driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, r, RIGHT_REVERSED); }
void run() {
  Serial.println("\n== FULL SPEED 15 s ==");
  digitalWrite(LED_BUILTIN, HIGH);
  long l0 = lc(), r0 = rc(), lp = l0, rp = r0;
  setMotors(255, 255);
  float minL = 1e9, maxL = 0, minR = 1e9, maxR = 0;
  for (int s = 1; s <= 15; s++) {
    delay(1000);
    long l = lc(), r = rc();
    float vl = l - lp, vr = r - rp; lp = l; rp = r;
    if (s > 1) { minL = min(minL, vl); maxL = max(maxL, vl); minR = min(minR, vr); maxR = max(maxR, vr); }
    Serial.print("  t="); Serial.print(s); Serial.print("s  left "); Serial.print(vl, 0); Serial.print(" c/s  right ");
    Serial.print(vr, 0); Serial.print(" c/s  (left "); Serial.print(100.0 * (vl - vr) / vr, 1); Serial.println("%)");
  }
  setMotors(0, 0);
  digitalWrite(LED_BUILTIN, LOW);
  float al = (lc() - l0) / 15.0, ar = (rc() - r0) / 15.0;
  float cmL = al / 65.0, cmR = ar / 65.0;
  Serial.print("RESULT avg: left "); Serial.print(al, 0); Serial.print(" c/s ("); Serial.print(al / 1327.0 * 60, 0);
  Serial.print(" rpm, "); Serial.print(cmL, 1); Serial.print(" cm/s)  right "); Serial.print(ar, 0); Serial.print(" c/s (");
  Serial.print(ar / 1327.0 * 60, 0); Serial.print(" rpm, "); Serial.print(cmR, 1); Serial.print(" cm/s)  left ");
  Serial.print(100.0 * (al - ar) / ar, 1); Serial.println("% vs right");
  Serial.print("  steadiness (t=2..15): left "); Serial.print(minL, 0); Serial.print("-"); Serial.print(maxL, 0);
  Serial.print("  right "); Serial.print(minR, 0); Serial.print("-"); Serial.println(maxR, 0);
  Serial.println("Press BOOTSEL to run again.");
}
void setup() {
  Serial.begin(115200); pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT); pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500); analogWriteRange(255); setMotors(0, 0);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP); pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  ls = (digitalRead(L_A) << 1) | digitalRead(L_B); rs = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(L_B), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
}
void loop() {
  digitalWrite(LED_BUILTIN, (millis() / 1000) % 2);   // slow blink = waiting for BOOTSEL
  if (BOOTSEL) { while (BOOTSEL) {} delay(1000); run(); }
}
