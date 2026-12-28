/*
 * SpeedMatch -- WHEELS IN THE AIR.
 * 1) Full-speed test: both motors at 255 (no control), measures each wheel's top speed.
 * 2) Matched full speed: encoder speed control holds BOTH wheels at the slower wheel's top speed (x0.95).
 * 3) Matched half speed: same, at half that.
 * Starts 4 s after power-up; press BOOTSEL to run it again. Serial 115200.
 *   GP21/20 -> IN1/IN2 (left)   GP19/18 -> IN3/IN4 (right)
 *   Encoders: left C1/C2 GP10/GP11, right C1/C2 GP15/GP14
 */
#include "Wheel.h"
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;
const uint8_t L_A = 10, L_B = 11, R_A = 15, R_B = 14;
const int L_SIGN = +1, R_SIGN = -1;          // right raw count goes down going forward

volatile long leftRaw = 0, rightRaw = 0;
volatile uint8_t ls = 0, rs = 0;
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge()  { uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B); leftRaw  += QDEC[ls][s]; ls = s; }
void rightEdge() { uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B); rightRaw += QDEC[rs][s]; rs = s; }
long leftCount()  { noInterrupts(); long v = leftRaw;  interrupts(); return v * L_SIGN; }
long rightCount() { noInterrupts(); long v = rightRaw; interrupts(); return v * R_SIGN; }

void driveOne(uint8_t a, uint8_t b, int speed, bool rev) {
  speed = constrain(speed, -255, 255);
  if (rev) speed = -speed;
  if (speed >= 0) { analogWrite(a, speed); analogWrite(b, 0); }
  else            { analogWrite(a, 0);     analogWrite(b, -speed); }
}
void setMotors(int l, int r) {
  driveOne(LEFT_INA_PIN, LEFT_INB_PIN, l, LEFT_REVERSED);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, r, RIGHT_REVERSED);
}

// ---------- speed controller (counts per second) ----------
const float KP = 0.10;       // PWM per (count/s) of error
const float KI = 0.80;       // PWM per count of accumulated error
const int DT_MS = 20;
float maxL = 1, maxR = 1;    // top speeds from the full-speed test (counts/s)

Wheel wl, wr;

int wheelPwm(Wheel &w, float target, float topSpeed) {
  float err = target - w.speed;
  float ff = 255.0 * target / topSpeed;                 // feed-forward guess
  float out = ff + KP * err + KI * w.integ;
  if (!((out >= 255 && err > 0) || (out <= 0 && err < 0)))  // anti-windup
    w.integ += err * DT_MS / 1000.0;
  return constrain((int)(ff + KP * err + KI * w.integ), 0, 255);
}

void measure(Wheel &w, long now, float alpha) {
  float s = (now - w.last) * 1000.0 / DT_MS;
  w.speed += alpha * (s - w.speed);
  w.last = now;
}

void runMatched(const char *label, float target, unsigned long ms) {
  Serial.print("\n== "); Serial.print(label); Serial.print(": both wheels held at ");
  Serial.print(target, 0); Serial.println(" counts/s ==");
  wl.integ = wr.integ = 0;
  wl.last = leftCount(); wr.last = rightCount();
  unsigned long start = millis(), lastPrint = 0, next = millis();
  long l0 = 0, r0 = 0; bool sampled = false; unsigned long t0 = 0;
  int pl = 0, pr = 0; long sumPl = 0, sumPr = 0, nP = 0;
  while (millis() - start < ms) {
    next += DT_MS;
    while ((long)(millis() - next) < 0) {}
    measure(wl, leftCount(), 0.4); measure(wr, rightCount(), 0.4);
    pl = wheelPwm(wl, target, maxL); pr = wheelPwm(wr, target, maxR);
    setMotors(pl, pr);
    unsigned long t = millis() - start;
    if (t > ms / 2) {                                   // settled: average the 2nd half
      if (!sampled) { sampled = true; l0 = leftCount(); r0 = rightCount(); t0 = millis(); }
      sumPl += pl; sumPr += pr; nP++;
    }
    if (millis() - lastPrint >= 250) {
      lastPrint = millis();
      Serial.print("  left "); Serial.print(wl.speed, 0); Serial.print(" c/s (pwm "); Serial.print(pl);
      Serial.print(")   right "); Serial.print(wr.speed, 0); Serial.print(" c/s (pwm "); Serial.print(pr);
      Serial.println(")");
    }
  }
  float secs = (millis() - t0) / 1000.0;
  float lAvg = (leftCount() - l0) / secs, rAvg = (rightCount() - r0) / secs;
  Serial.print("RESULT "); Serial.print(label); Serial.print(": left "); Serial.print(lAvg, 0);
  Serial.print(" c/s, right "); Serial.print(rAvg, 0); Serial.print(" c/s, difference ");
  Serial.print(100.0 * (lAvg - rAvg) / target, 1); Serial.print("%   avg pwm left ");
  Serial.print(sumPl / max(nP, 1L)); Serial.print(" right "); Serial.println(sumPr / max(nP, 1L));
}

void runTest() {
  digitalWrite(LED_BUILTIN, HIGH);
  // 1) full speed, open loop
  Serial.println("\n== FULL SPEED TEST: both at 255, no control ==");
  setMotors(255, 255);
  delay(1500);                                          // spin up
  long l0 = leftCount(), r0 = rightCount(); unsigned long t0 = millis();
  for (int i = 0; i < 8; i++) {
    delay(250);
    float s = (millis() - t0) / 1000.0;
    Serial.print("  left "); Serial.print((leftCount() - l0) / s, 0);
    Serial.print(" c/s   right "); Serial.print((rightCount() - r0) / s, 0); Serial.println(" c/s");
  }
  float secs = (millis() - t0) / 1000.0;
  maxL = (leftCount() - l0) / secs; maxR = (rightCount() - r0) / secs;
  Serial.print("RESULT full speed: left "); Serial.print(maxL, 0); Serial.print(" c/s ("); Serial.print(maxL / 1327.0 * 60, 0);
  Serial.print(" rpm), right "); Serial.print(maxR, 0); Serial.print(" c/s ("); Serial.print(maxR / 1327.0 * 60, 0);
  Serial.print(" rpm); left is "); Serial.print(100.0 * (maxL - maxR) / maxR, 1); Serial.println("% vs right");
  if (maxL < 50 || maxR < 50) { Serial.println("A wheel is not turning / not counting -- stopping."); setMotors(0, 0); return; }
  wl.speed = maxL; wr.speed = maxR;

  // 2) matched near full speed, 3) matched half speed
  float top = 0.95 * min(maxL, maxR);
  runMatched("MATCHED FULL", top, 5000);
  runMatched("MATCHED HALF", top / 2, 4000);
  setMotors(0, 0);
  digitalWrite(LED_BUILTIN, LOW);
  Serial.println("\nDone. Press BOOTSEL to run again.");
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT);
  pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500);
  analogWriteRange(255);
  setMotors(0, 0);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP);
  pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  ls = (digitalRead(L_A) << 1) | digitalRead(L_B);
  rs = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(L_B), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
  delay(4000);
  runTest();
}

void loop() {
  if (BOOTSEL) { while (BOOTSEL) {} delay(1500); runTest(); }
}
