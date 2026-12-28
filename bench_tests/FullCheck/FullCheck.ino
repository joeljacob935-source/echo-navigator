// FullCheck -- WHEELS IN THE AIR. Checks sonars, IR, each motor both ways with its encoder, both motors.
// Runs once 3 s after power-up, then keeps printing sensors. Serial 115200.
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;
const uint8_t L_A = 10, L_B = 11, R_A = 15, R_B = 14;
const int L_SIGN = +1, R_SIGN = -1;
const uint8_t TRIG[3] = {17, 28, 27}, ECHO[3] = {16, 22, 26};
const char *SNAME[3] = {"left", "front", "right"};
const uint8_t LEFT_IR = 6, RIGHT_IR = 2;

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

float sonar(int i) {
  digitalWrite(TRIG[i], LOW); delayMicroseconds(2); digitalWrite(TRIG[i], HIGH); delayMicroseconds(10); digitalWrite(TRIG[i], LOW);
  unsigned long us = pulseIn(ECHO[i], HIGH, 25000);
  return us == 0 ? -1 : us / 58.0;
}
int fails = 0;
void verdict(bool ok, const char *what) { Serial.print(ok ? "  PASS  " : "  FAIL  "); Serial.println(what); if (!ok) fails++; }

// run one motor case, return counts of each wheel
void motorCase(const char *label, int l, int r) {
  long l0 = lc(), r0 = rc();
  setMotors(l, r); delay(1500); setMotors(0, 0); delay(600);
  long dl = lc() - l0, dr = rc() - r0;
  Serial.print("  "); Serial.print(label); Serial.print(": left "); Serial.print(dl); Serial.print("  right "); Serial.println(dr);
  bool ok = true;
  // wheel that should move: right sign and > 300 counts; wheel that should stay: < 100
  if (l > 0) ok &= dl > 300; else if (l < 0) ok &= dl < -300; else ok &= labs(dl) < 100;
  if (r > 0) ok &= dr > 300; else if (r < 0) ok &= dr < -300; else ok &= labs(dr) < 100;
  verdict(ok, label);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT); pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500); analogWriteRange(255); setMotors(0, 0);
  for (int i = 0; i < 3; i++) { pinMode(TRIG[i], OUTPUT); pinMode(ECHO[i], INPUT); }
  pinMode(LEFT_IR, INPUT); pinMode(RIGHT_IR, INPUT);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP); pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  ls = (digitalRead(L_A) << 1) | digitalRead(L_B); rs = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(L_B), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE); attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
  delay(3000);
  digitalWrite(LED_BUILTIN, HIGH);

  Serial.println("\n===== FULL CHECK =====");
  Serial.println("-- ultrasonics (5 readings each) --");
  for (int i = 0; i < 3; i++) {
    int good = 0; Serial.print("  "); Serial.print(SNAME[i]); Serial.print(": ");
    for (int k = 0; k < 5; k++) { float d = sonar(i); if (d > 0) good++; Serial.print(d < 0 ? String("none") : String(d, 1)); Serial.print(" "); delay(40); }
    Serial.println(); verdict(good >= 3, SNAME[i]);
  }
  Serial.println("-- IR (HIGH = black / no reflection) --");
  Serial.print("  left IR GP6: "); Serial.print(digitalRead(LEFT_IR)); Serial.print("   right IR GP2: "); Serial.println(digitalRead(RIGHT_IR));
  Serial.println("-- encoders at rest --");
  long a = lc(), b = rc(); delay(500);
  verdict(lc() == a && rc() == b, "encoders quiet with motors off");
  Serial.println("-- motors at 200, 1.5 s each (counts must match direction) --");
  motorCase("left forward",   200,    0);
  motorCase("left backward", -200,    0);
  motorCase("right forward",    0,  200);
  motorCase("right backward",   0, -200);
  motorCase("both forward",   200,  200);
  motorCase("spin (L fwd, R back)", 200, -200);
  Serial.print("\n===== "); Serial.print(fails == 0 ? "ALL PASS" : "FAILURES: "); if (fails) Serial.print(fails); Serial.println(" =====");
  Serial.println("Now printing sensors every 0.5 s: wave at each sonar / put each IR over black.\n");
  digitalWrite(LED_BUILTIN, LOW);
}

void loop() {
  for (int i = 0; i < 3; i++) { float d = sonar(i); Serial.print(SNAME[i]); Serial.print(" "); Serial.print(d < 0 ? String("none") : String(d, 1)); Serial.print("   "); delay(30); }
  Serial.print("IR L "); Serial.print(digitalRead(LEFT_IR)); Serial.print(" R "); Serial.print(digitalRead(RIGHT_IR));
  Serial.print("   enc L "); Serial.print(lc()); Serial.print(" R "); Serial.println(rc());
  delay(400);
}
