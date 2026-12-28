/*
 * DriveMeter -- drive exactly 1 m straight using the encoders, then stop.
 * Used to calibrate counts per cm (measure the real distance with a tape).
 *
 * Wiring (two-breadboard robot):
 *   GP21/GP20 -> opto -> IN1/IN2 (left motor)   GP19/GP18 -> opto -> IN3/IN4 (right motor)
 *   Left encoder C1/C2 -> GP10/GP11             Right encoder C1/C2 -> GP15/GP14
 *
 * Press BOOTSEL to start: LED blinks 3 times, then it drives.
 * Results print on the Serial Monitor (115200) every second after it stops.
 */

// ---- motors (same as LineFollower) ----
const uint8_t LEFT_INA_PIN  = 21, LEFT_INB_PIN  = 20;
const uint8_t RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED  = false;
const bool RIGHT_REVERSED = true;
const uint32_t PWM_FREQ = 500;
const int PWM_MAX = 255;

// ---- encoders ----
const uint8_t L_A = 10, L_B = 11, R_A = 15, R_B = 14;   // right C1 GP15, C2 GP14
const int L_SIGN = 1, R_SIGN = -1;       // right raw count goes down going forward

// ---- calibration (fix COUNTS_PER_CM after measuring) ----
const float COUNTS_PER_REV = 1327.0;     // measured by hand, 5 turns
const float WHEEL_DIAMETER_CM = 6.5;     // nominal
const float COUNTS_PER_CM = COUNTS_PER_REV / (3.14159 * WHEEL_DIAMETER_CM);   // ~65
const float TARGET_CM = 100.0;

// ---- driving ----
const int CRUISE = 170;          // PWM on the straight
const int SLOW = 125;            // PWM for the last SLOW_CM
const float SLOW_CM = 12.0;
const int RAMP_MS = 400;         // 0 -> cruise over this time (no wheel slip)
const float KP_STRAIGHT = 0.4;   // PWM per count of left/right difference
const int KICK_MS = 40;
const float LEFT_TRIM = 1.12;   // left motor is weaker: needs ~12% more PWM for the same speed (SpeedMatch, 27 Nov)

volatile long leftRaw = 0, rightRaw = 0;
volatile uint8_t leftState = 0, rightState = 0;
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};

void leftEdge()  { uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B); leftRaw  += QDEC[leftState][s];  leftState = s; }
void rightEdge() { uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B); rightRaw += QDEC[rightState][s]; rightState = s; }

long leftCount()  { noInterrupts(); long v = leftRaw;  interrupts(); return v * L_SIGN; }
long rightCount() { noInterrupts(); long v = rightRaw; interrupts(); return v * R_SIGN; }

void driveOne(uint8_t inA, uint8_t inB, int speed, bool reversed) {
  if (reversed) speed = -speed;
  speed = constrain(speed, -PWM_MAX, PWM_MAX);
  if (speed >= 0) { analogWrite(inA, speed); analogWrite(inB, 0); }
  else            { analogWrite(inA, 0);     analogWrite(inB, -speed); }
}

void setMotors(int left, int right) {
  driveOne(LEFT_INA_PIN,  LEFT_INB_PIN,  left,  LEFT_REVERSED);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, right, RIGHT_REVERSED);
}

void brake(int ms) {
  analogWrite(LEFT_INA_PIN, PWM_MAX);  analogWrite(LEFT_INB_PIN, PWM_MAX);
  analogWrite(RIGHT_INA_PIN, PWM_MAX); analogWrite(RIGHT_INB_PIN, PWM_MAX);
  delay(ms);
  setMotors(0, 0);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT);
  pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
  setMotors(0, 0);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP);
  pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  leftState  = (digitalRead(L_A) << 1) | digitalRead(L_B);
  rightState = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(L_B), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
}

bool firstRun = true;
void waitForBootsel() {
  if (firstRun) {                                       // first run starts by itself after 5 s
    firstRun = false;
    for (int i = 0; i < 10; i++) { digitalWrite(LED_BUILTIN, i % 2); delay(500); }
    return;
  }
  Serial.println("Press BOOTSEL to drive 1 m");
  while (!BOOTSEL) {
    digitalWrite(LED_BUILTIN, (millis() / 1000) % 2);   // slow blink = waiting
    delay(10);
  }
  while (BOOTSEL) delay(10);
  for (int i = 0; i < 3; i++) {                          // 3 fast blinks = hands off
    digitalWrite(LED_BUILTIN, HIGH); delay(300);
    digitalWrite(LED_BUILTIN, LOW);  delay(300);
  }
}

void driveTarget() {
  noInterrupts(); leftRaw = rightRaw = 0; interrupts();
  long target = (long)(TARGET_CM * COUNTS_PER_CM);
  long slowAt = (long)((TARGET_CM - SLOW_CM) * COUNTS_PER_CM);
  unsigned long t0 = millis();

  setMotors(PWM_MAX, PWM_MAX);                           // kick-start
  delay(KICK_MS);

  digitalWrite(LED_BUILTIN, HIGH);
  while (true) {
    long l = leftCount(), r = rightCount();
    long avg = (l + r) / 2;
    if (avg >= target) break;
    if (millis() - t0 > 10000) break;                    // safety: never run more than 10 s

    int base = avg >= slowAt ? SLOW : CRUISE;
    unsigned long el = millis() - t0;
    if (el < (unsigned long)RAMP_MS) base = SLOW + (base - SLOW) * (int)el / RAMP_MS;

    int corr = (int)(KP_STRAIGHT * (l - r));             // left ahead -> slow left, speed right
    setMotors((int)(base * LEFT_TRIM) - corr, base + corr);
    delay(5);
  }
  brake(150);
  digitalWrite(LED_BUILTIN, LOW);
}

void loop() {
  waitForBootsel();
  driveTarget();
  delay(400);                                            // let it settle, then report
  long l = leftCount(), r = rightCount();
  for (int i = 0; i < 20; i++) {
    Serial.print("DONE  left "); Serial.print(l);
    Serial.print("  right "); Serial.print(r);
    Serial.print("  avg "); Serial.print((l + r) / 2);
    Serial.print("  = "); Serial.print((l + r) / 2.0 / COUNTS_PER_CM, 1);
    Serial.println(" cm by the encoders");
    delay(1000);
    if (BOOTSEL) break;
  }
}
