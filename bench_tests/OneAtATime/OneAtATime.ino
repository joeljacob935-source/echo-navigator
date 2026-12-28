// OneAtATime -- WHEELS IN THE AIR. Left alone at 255, then right alone, then both together.
// Prints each wheel's speed (counts/s, + = forward). Repeats every time BOOTSEL is pressed.
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;   // right leads swapped on OUT3/OUT4
const uint8_t L_A = 10, L_B = 11, R_A = 15, R_B = 14;
volatile long leftRaw = 0, rightRaw = 0; volatile uint8_t ls = 0, rs = 0;
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge()  { uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B); leftRaw  += QDEC[ls][s]; ls = s; }
void rightEdge() { uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B); rightRaw += QDEC[rs][s]; rs = s; }
long lc() { noInterrupts(); long v = leftRaw;  interrupts(); return v; }
long rc() { noInterrupts(); long v = rightRaw; interrupts(); return -v; }   // right counts down going forward
void driveOne(uint8_t a, uint8_t b, int sp, bool rev) {
  if (rev) sp = -sp;
  if (sp >= 0) { analogWrite(a, sp); analogWrite(b, 0); } else { analogWrite(a, 0); analogWrite(b, -sp); }
}
void setMotors(int l, int r) { driveOne(LEFT_INA_PIN, LEFT_INB_PIN, l, LEFT_REVERSED); driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, r, RIGHT_REVERSED); }

float runOne(const char *name, bool left) {
  Serial.print("\n== "); Serial.print(name); Serial.println(" motor alone at 255 ==");
  setMotors(left ? 255 : 0, left ? 0 : 255);
  delay(1000);
  long c0 = left ? lc() : rc(); unsigned long t0 = millis();
  long other0 = left ? rc() : lc();
  for (int i = 0; i < 6; i++) {
    delay(500);
    float s = (millis() - t0) / 1000.0;
    Serial.print("  "); Serial.print(name); Serial.print(" "); Serial.print(((left ? lc() : rc()) - c0) / s, 0); Serial.println(" c/s");
  }
  float secs = (millis() - t0) / 1000.0;
  float v = ((left ? lc() : rc()) - c0) / secs;
  long otherMoved = (left ? rc() : lc()) - other0;
  setMotors(0, 0);
  Serial.print("RESULT "); Serial.print(name); Serial.print(": "); Serial.print(v, 0); Serial.print(" c/s = ");
  Serial.print(v / 1327.0 * 60, 1); Serial.print(" wheel rpm");
  if (v < 0) Serial.print("   (NEGATIVE = turning backwards)");
  Serial.print("   [other wheel moved "); Serial.print(otherMoved); Serial.println(" counts]");
  delay(1500);
  return v;
}

void runTest() {
  digitalWrite(LED_BUILTIN, HIGH);
  float l = runOne("LEFT", true);
  float r = runOne("RIGHT", false);
  Serial.print("\nSUMMARY: left "); Serial.print(l, 0); Serial.print(" c/s, right "); Serial.print(r, 0);
  Serial.print(" c/s -> left is "); Serial.print(100.0 * (fabs(l) - fabs(r)) / fabs(r), 1); Serial.println("% vs right");
  // both together at 255
  Serial.println("\n== BOTH motors together at 255 ==");
  setMotors(255, 255);
  delay(1000);
  long l0 = lc(), r0 = rc(); unsigned long t0 = millis();
  for (int i = 0; i < 8; i++) {
    delay(500);
    float s = (millis() - t0) / 1000.0;
    Serial.print("  left "); Serial.print((lc() - l0) / s, 0); Serial.print(" c/s   right "); Serial.print((rc() - r0) / s, 0); Serial.println(" c/s");
  }
  float secs = (millis() - t0) / 1000.0;
  float bl = (lc() - l0) / secs, br = (rc() - r0) / secs;
  setMotors(0, 0);
  Serial.print("RESULT BOTH: left "); Serial.print(bl, 0); Serial.print(" c/s ("); Serial.print(bl / 1327.0 * 60, 1);
  Serial.print(" rpm), right "); Serial.print(br, 0); Serial.print(" c/s ("); Serial.print(br / 1327.0 * 60, 1);
  Serial.print(" rpm) -> left is "); Serial.print(100.0 * (fabs(bl) - fabs(br)) / fabs(br), 1); Serial.println("% vs right");
  Serial.println("Press BOOTSEL to run again.");
  digitalWrite(LED_BUILTIN, LOW);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT); pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500); analogWriteRange(255); setMotors(0, 0);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP); pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  ls = (digitalRead(L_A) << 1) | digitalRead(L_B); rs = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(L_B), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
  delay(3000);
  runTest();
}
void loop() { delay(3000); runTest(); }   // repeats forever
