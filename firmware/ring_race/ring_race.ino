/*
 * ring_race -- speed competition: laps of the ring between the inner and outer wall (BOOTSEL once = go)
 *
 * Two-breadboard robot -- Raspberry Pi Pico H + 4 x 4N25 + L298N (HW-095) + 4 x HC-SR04
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 * Wiring: hardware/README.md
 *
 *   GP21 -> opto 1 -> IN1 \  OUT1/OUT2 -> LEFT motor
 *   GP20 -> opto 2 -> IN2 /
 *   GP19 -> opto 3 -> IN3 \  OUT3/OUT4 -> RIGHT motor
 *   GP18 -> opto 4 -> IN4 /
 *   ENA, ENB and 5V-EN jumper caps ON. Speed = PWM on the IN pins.
 *   Pico GND and battery GND are separate (the optos isolate them).
 *
 *   Four HC-SR04s, each ECHO through 1k with 2k to GND (keeps it under 3.3 V):
 *     LEFT  side : TRIG <- GP17, ECHO -> GP16
 *     FRONT      : TRIG <- GP28, ECHO -> GP22
 *     FRONT 2    : TRIG <- GP3,  ECHO -> GP4   (10 cm to the left of FRONT)
 *     RIGHT side : TRIG <- GP27, ECHO -> GP26
 *   Left IR OUT -> GP6     Right IR OUT -> GP2
 *
 * The optos are emitter followers, so they do NOT invert: GP HIGH -> IN HIGH.
 *
 * BOOTSEL button = mode switch (taps within 1 s are counted together):
 *   power-up -> LED blinks, then waits for a tap (or a command over USB)
 *   1 tap  -> localise + T1 (also: pressing BOOTSEL during the T1 run aborts and restarts it)
 *   6 taps -> line following
 *   2 taps -> wall following        3 taps -> 1 m straight
 *   4 taps -> turn 360 deg          5 taps -> turn 90 deg (both clockwise)
 *   tapping while it runs stops it first, then switches. LED blinks the tap count back.
 * Encoders: left C1/C2 GP10/GP11, right C1/C2 GP15/GP14. Serial Monitor 115200.
 */

#include <LittleFS.h>
#include <Servo.h>
// ---- drop servo: signal GP7 (j10), red -> top + rail (cell pack), brown -> Pico GND ----
const uint8_t DROP_SERVO_PIN = 7;
int DROP_CLOSED_DEG = 0;             // holding the item (find with 'a<angle>' over USB, then set here)
int DROP_OPEN_DEG = 180;            // releasing it
Servo dropServo;
void dropItem() {
  dropServo.write(DROP_OPEN_DEG);
  delay(1000);                       // open for 1 s: let it fall
  dropServo.write(DROP_CLOSED_DEG);
}
// ---- run log in flash (survives power-off): every T1 run appends a summary to /runs.txt.
// Over USB: send 'd' = dump all runs, 'x' = erase.
String runBuf;
bool startT1 = false;                // set by the 'g' serial command
bool startLine = false;              // set by the 'l' serial command
bool startFollow = false;            // set by the 'f' serial command
extern unsigned long runStartMs;
void note(const String &line) {
  String t = runStartMs ? "[" + String((millis() - runStartMs) / 1000.0, 1) + "s] " : "";
  runBuf += t + line; runBuf += '\n'; Serial.print("  > "); Serial.println(t + line);
}
void saveRun() {
  File f = LittleFS.open("/runs.txt", "a");
  if (!f) return;
  if (f.size() > 50000) { f.close(); LittleFS.remove("/runs.txt"); f = LittleFS.open("/runs.txt", "a"); }
  f.print(runBuf); f.close();
  runBuf = "";
}
extern bool moveFault;
float squareWithPair();
bool readFrontPair(float &L, float &R);
void serialCommands() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == 'd') {
    File f = LittleFS.open("/runs.txt", "r");
    Serial.println("===== SAVED RUNS =====");
    if (f) { while (f.available()) Serial.write(f.read()); f.close(); }
    Serial.println("===== END =====");
  } else if (c == 'x') { LittleFS.remove("/runs.txt"); Serial.println("saved runs erased"); }
  else if (c == 'g') { Serial.println("T1 run requested over USB"); startT1 = true; }
  else if (c == 'i') {
    for (int k = 0; k < 20; k++) { Serial.print("IR left "); Serial.print(digitalRead(6) ? "BLACK" : "white");
      Serial.print("   right "); Serial.println(digitalRead(2) ? "BLACK" : "white"); delay(200); }
  }
  else if (c == 'l') { Serial.println("line test from T1 (facing up)"); startLine = true; }
  else if (c == 'f') { Serial.println("follow test: robot ON the line"); startFollow = true; }
  else if (c == 'o') { dropServo.write(DROP_OPEN_DEG); Serial.print("servo OPEN "); Serial.println(DROP_OPEN_DEG); }
  else if (c == 'c') { dropServo.write(DROP_CLOSED_DEG); Serial.print("servo CLOSED "); Serial.println(DROP_CLOSED_DEG); }
  else if (c == 'a') { int a = Serial.parseInt(); a = constrain(a, 0, 180); dropServo.write(a);
                       Serial.print("servo at "); Serial.println(a); }
  else if (c == 'q') { Serial.println("square-up test"); moveFault = false; float f = squareWithPair();
                       Serial.print("square-up result: "); Serial.println(f, 1); }
  else if (c == 'p') {                       // front pair readout (calibration)
    for (int k = 0; k < 10; k++) {
      float L, R; bool ok = readFrontPair(L, R);
      Serial.print("pair L "); Serial.print(L, 1); Serial.print("  R "); Serial.print(R, 1);
      if (ok) { Serial.print("  L-R "); Serial.print(L - R, 2); }
      Serial.println();
    }
  }
}

const int MODE_MOTOR_TEST = 0;   // each wheel forward and reverse -- wheels in the air!
const int MODE_SENSORS    = 1;   // motors off, prints IR sensors and all three distances
const int MODE_FOLLOW     = 2;   // follow the black tape
const int MODE_WALL       = 3;   // keep a set distance from a wall on one side
const int MODE_STRAIGHT   = 4;   // drive 1 m straight with the encoders, then wait
const int MODE_IDLE       = 5;   // motors off, waiting for taps
const int MODE_TURN360    = 6;   // spin 360 deg clockwise on the spot, then wait
const int MODE_TURN90     = 7;   // spin 90 deg clockwise on the spot, then wait
const int MODE_SQUARE     = 8;   // 4 x 90 deg clockwise with pauses (should end facing the start)
const int MODE_T1         = 9;   // localise in the start pocket, then drive to T1
const int MODE_SQUARE_CCW = 10;  // 4 x 90 deg COUNTER-clockwise with pauses
const int MODE_BOTH_SQUARES = 11; // 4 x 90 clockwise, pause, 4 x 90 counter-clockwise
const int MODE_CCW360     = 12;  // 4 x 90 counter-clockwise, pause, then one 360 counter-clockwise (check)
int runMode = MODE_IDLE;         // power-up: wait (press BOOTSEL once, or send 'g' over USB)

const uint8_t LEFT_INA_PIN  = 21;  // IN1  -> OUT1/OUT2 (left motor)
const uint8_t LEFT_INB_PIN  = 20;  // IN2
const uint8_t RIGHT_INA_PIN = 19;  // IN3  -> OUT3/OUT4 (right motor)
const uint8_t RIGHT_INB_PIN = 18;  // IN4
const uint8_t LEFT_TRIG_PIN  = 17;  // left-side HC-SR04
const uint8_t LEFT_ECHO_PIN  = 16;
const uint8_t FRONT_TRIG_PIN = 28;  // front HC-SR04
const uint8_t FRONT_ECHO_PIN = 22;
const uint8_t FRONT2_TRIG_PIN = 3;  // 2nd front HC-SR04 (LEFT of the original front one, 10 cm apart)
const uint8_t FRONT2_ECHO_PIN = 4;
const uint8_t RIGHT_TRIG_PIN = 27;  // right-side HC-SR04
const uint8_t RIGHT_ECHO_PIN = 26;
const uint8_t LEFT_IR_PIN   = 6;   // GP6
const uint8_t RIGHT_IR_PIN  = 2;   // GP2

// ---------------- encoders ----------------
const uint8_t L_ENC_A = 10, L_ENC_B = 11;   // left C1 / C2
const uint8_t R_ENC_A = 15, R_ENC_B = 14;   // right C1 / C2
const int L_SIGN = +1, R_SIGN = -1;         // both count up going forward
// Counts per wheel turn, measured by hand (10 turns each, 27 Nov). The right motor has a
// different gearbox: it gives ~0.6x the counts per turn of the left.
const float L_COUNTS_PER_REV = 1339.1;
// right: hand test gave 800.9; 1 m run curved 15 cm RIGHT (right wheel short ~4.8% with 16 cm track) -> 841
const float R_COUNTS_PER_REV = 841.3;
// Effective wheel diameter from the 1 m run (27 Nov): encoders said 100.3 cm, tape said 109 cm -> 6.5 x 109/100.3
const float WHEEL_DIAMETER_CM = 7.06;
const float COUNTS_PER_CM = L_COUNTS_PER_REV / (3.14159 * WHEEL_DIAMETER_CM);   // left-wheel counts per cm (~60.4)

// ---------------- 1 m straight (encoder speed control) ----------------
// CALIBRATION -- change these two after measuring with a tape:
//   COUNTS_PER_CM: encoders' "100 cm" vs the real distance.   new = old x (encoder cm / real cm)
//   WHEEL_RATIO:   corrects a curve caused by slightly different wheel sizes (1.000 = equal).
const float STRAIGHT_CM = 100.0;
const float WHEEL_RATIO = L_COUNTS_PER_REV / R_COUNTS_PER_REV;   // 1.672: right counts -> left-equivalent counts
const float STRAIGHT_CRUISE_CMS = 28.0;   // cruise speed, cm/s (1 m calibration was done at 20)
const float STRAIGHT_MIN_CMS = 5.0;       // speed at the very start and at the stop
const float STRAIGHT_ACCEL = 35.0;        // cm/s per second, up and down
const float STOP_EARLY_CM = 0.3;          // the robot rolls this far after braking
// wheel speed control (counts/s)
const int CTRL_MS = 20;
const float MAX_CPS_L = 3490, MAX_CPS_R = 3640;   // full-speed test, new battery, 27 Nov
const int PWM_START = 30;            // PWM below this barely turns the wheels
const float SPD_KP = 0.10, SPD_KI = 0.80;
// heading: keeps left and (ratio-corrected) right counts equal
const float HEAD_KP = 3.0;           // counts/s of speed difference per count of error
const float HEAD_KI = 2.0;
// ---------------- turns on the spot ----------------
// CALIBRATE with the 360 deg test: if it turns too far, make this smaller (new = old x 360 / real deg).
const float WHEEL_TRACK_CM = 20.2;   // effective (incl. scrub): 20.6 -> ~375, 19.8 -> ~350, 20.1 -> ~356 deg for 360 (27 Nov)
const float TURN_CRUISE_CMS = 10.0;  // wheel speed during a turn (turn calibration was done at this)
float turnCruise = TURN_CRUISE_CMS;  // raised only for the rough localisation scan
// Every turn loses about this much (slip at start/stop, gearbox play), whatever its size:
// 360 -> encoders 362 / real ~356; 90 -> encoders 91.6 / real ~85.5 (27 Nov). Added to each turn.
const float TURN_EXTRA_DEG = 3.0;   // 0 -> 4-5 deg short, 6 -> 4-5 deg over (90 deg turns, 27 Nov)
const float TURN_EXTRA_CCW_DEG = -4.5;  // counter-clockwise: +3 overshot 7-8 deg per 90 (27 Nov)
// Counter-clockwise turns: encoder target for a real turn R (deg). Fixed so that 90 stays EXACTLY
// as tested (85.5 = 90 - 4.5, "perfect"), and 360 comes 7.5 deg less (it overshot 7.5).
const float CCW_TARGET_90 = 85.5;
const float CCW_SLOPE = 0.9663;          // (346.4 - 85.5) / (360 - 90): 360 overshot 7.5, then +2 (27 Nov)
float lastMoveCm = 0;
const float TURN_LOSS_DEG = 5.0;     // real rotation ~ encoder rotation - this (bookkeeping after scans)

// ---------------- field + localisation (start pocket, measured 27 Nov) ----------------
// Origin = bottom-left inner corner. x to the right, y up the field. Heading: 0 = up the field,
// clockwise positive (90 = facing +x).
const float FIELD_W = 119.3;         // between the two side walls
const float SIDE_WALL_LEN = 52.5;    // side walls run from y = 0 to here
const float T1_X = 61.0, T1_Y = 100.0;
// Robot geometry: CENTRE = midway between the two wheels. MEASURE these:
const float FRONT_SENSOR_CM = 18.0;  // centre (wheel line) -> front HC-SR04 face (measured 27 Nov)
const float SIDE_SENSOR_CM = 9.5;   // centre -> left / right HC-SR04 face (measured 27 Nov)
const float DROP_FWD_CM = 15.5;      // drop point (front-right corner): ahead of the centre
const float DROP_RIGHT_CM = 8.0;     //   ... and to the right of the centre
const float FAR_CM = 140.0;          // centre distance beyond this (or no echo) = open side of the pocket
const float SCAN_CRUISE_CMS = 9.0;   // wheel speed while scanning (slow = more samples)
// Front PAIR: left = front2 (GP3/GP4), right = original front. 10 cm apart, both 18 cm ahead.
// left - right = -10 x tan(theta), theta = clockwise turn away from square.
const float FRONT_PAIR_SPACING = 10.0;
float FRONT_PAIR_OFFSET = 1.47;      // (left - right) when square: calibrated against a wall at 30 cm (28 Nov)
const float SQUARE_TOL_DEG = 1.0;
// Room to spin: the front sweeps ~20 cm around the centre. Below these readings, move away first.
const float FRONT_MIN_CM = 20.0;     // front sensor reading (its face is 17.5 cm ahead of the centre)
const float SIDE_MIN_CM = 25.0;      // side sensor reading (faces are 9.5 cm from the centre)

// Both motors are mounted mirrored on this chassis, so both are flipped.
// If a wheel turns backwards when it should go forward, flip its flag.
const bool LEFT_REVERSED  = false;
const bool RIGHT_REVERSED = true;

// Most TCRT5000 modules output HIGH over black.
const int BLACK = HIGH;

// The 4N25 switches slowly, so keep PWM slow.
const uint32_t PWM_FREQ = 500;
const int PWM_MAX = 255;

// ---------------- wall following ----------------
// Which side the HC-SR04 faces. +1 = wall on the RIGHT, -1 = wall on the LEFT.
const int WALL_SIDE = -1;
const float WALL_TARGET_CM = 30.0;   // distance to keep from the wall
const float WALL_KP = 3.0;           // steering per cm away from the target
const float WALL_KD = 1.9;           // steering per cm/s the distance is changing (stops the snaking)
const float WALL_DEADBAND_CM = 1.0;  // ignore errors this small
const float WALL_SMOOTH = 0.5;       // 0..1, how much of each new reading to trust (lower = smoother)
const int WALL_STEER_MAX = 41;       // most the two wheel speeds may differ from base
const int WALL_BASE = 135;           // both wheels when exactly on target (25% slower than 180)
const int WALL_MIN_WHEEL = 100;      // never drive a wheel slower than this (it would stall)
const float WALL_LOST_CM = 90.0;     // further than this = no wall (gap or outside corner)
const int WALL_SEARCH_OUTER = 125;   // no wall: slow, wide curve toward the wall side
const int WALL_SEARCH_INNER = 103;
const float FRONT_TURN_CM = 30.0;    // wall this close ahead -> pivot away from the side wall
const int FRONT_PIVOT = 150;         // wheel speed for that pivot

// ---------------- line following ----------------
// Speed modes, switched with the BOOTSEL button (slow -> medium -> fast -> slow).
//   base  = both wheels on a straight
//   turn  = outer wheel in a turn
//   pivot = how fast the inner wheel reverses in a turn
//   brake = ms of hard braking when a turn starts after a straight
struct SpeedMode { const char *name; int base, turn, pivot, brake; };
const SpeedMode SPEED_MODES[] = {
  { "slow",   160, 200, 190, 0  },
  { "medium", 185, 200, 190, 30 },
  { "fast",   215, 200, 190, 50 },
};
const int SPEED_MODE_COUNT = 3;
int speedMode = 0;            // starts in slow on every power-up

int BASE_SPEED, TURN_SPEED, PIVOT_BACK, BRAKE_MS;

void applySpeedMode() {
  const SpeedMode &m = SPEED_MODES[speedMode];
  BASE_SPEED = m.base;
  TURN_SPEED = m.turn;
  PIVOT_BACK = m.pivot;
  BRAKE_MS = m.brake;
}

// A stalled gear motor needs more push to start than to keep turning, so each
// time a wheel starts from rest or changes direction it gets full power briefly.
const int KICK_MS = 40;
int lastLeft = 0;
int lastRight = 0;

// Which way the robot last turned. When both sensors land on black (a sharp
// corner), it keeps turning that way. The track is a loop, so it never stops.
int lastTurn = 0;                 // -1 = left, 1 = right, 0 = none yet
bool onStraight = true;           // true while both sensors see white

// speed: -255 (full reverse) .. 0 (stop) .. 255 (full forward)
// EN is capped on, so speed is PWM on one IN pin while the other is LOW.
void driveOne(uint8_t inA, uint8_t inB, int speed, bool reversed) {
  if (reversed) speed = -speed;
  speed = constrain(speed, -PWM_MAX, PWM_MAX);
  if (speed >= 0) {
    analogWrite(inA, speed);
    analogWrite(inB, 0);
  } else {
    analogWrite(inA, 0);
    analogWrite(inB, -speed);
  }
}

bool needsKick(int last, int next) {
  return next != 0 && (last == 0 || (last > 0) != (next > 0));
}

void setMotors(int left, int right) {
  bool kickL = needsKick(lastLeft, left);
  bool kickR = needsKick(lastRight, right);
  if (kickL || kickR) {
    driveOne(LEFT_INA_PIN,  LEFT_INB_PIN,
             kickL ? (left > 0 ? PWM_MAX : -PWM_MAX) : left, LEFT_REVERSED);
    driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN,
             kickR ? (right > 0 ? PWM_MAX : -PWM_MAX) : right, RIGHT_REVERSED);
    delay(KICK_MS);
  }
  driveOne(LEFT_INA_PIN,  LEFT_INB_PIN,  left,  LEFT_REVERSED);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, right, RIGHT_REVERSED);
  lastLeft = left;
  lastRight = right;
}

void stopMotors() {
  setMotors(0, 0);   // all IN pins LOW -> both motors coast
}

// Active brake: both IN pins of a motor HIGH (EN capped on) shorts the motor.
void brakeMotors(int ms) {
  analogWrite(LEFT_INA_PIN, PWM_MAX);
  analogWrite(LEFT_INB_PIN, PWM_MAX);
  analogWrite(RIGHT_INA_PIN, PWM_MAX);
  analogWrite(RIGHT_INB_PIN, PWM_MAX);
  delay(ms);
  lastLeft = 0;      // wheels are stopped, so the next move gets its kick
  lastRight = 0;
}

bool leftOnBlack()  { return digitalRead(LEFT_IR_PIN)  == BLACK; }
bool rightOnBlack() { return digitalRead(RIGHT_IR_PIN) == BLACK; }

volatile long leftRaw = 0, rightRaw = 0;
volatile uint8_t leftEncState = 0, rightEncState = 0;
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge()  { uint8_t s = (digitalRead(L_ENC_A) << 1) | digitalRead(L_ENC_B); leftRaw  += QDEC[leftEncState][s];  leftEncState = s; }
void rightEdge() { uint8_t s = (digitalRead(R_ENC_A) << 1) | digitalRead(R_ENC_B); rightRaw += QDEC[rightEncState][s]; rightEncState = s; }
long leftCount()  { noInterrupts(); long v = leftRaw;  interrupts(); return v * L_SIGN; }
long rightCount() { noInterrupts(); long v = rightRaw; interrupts(); return v * R_SIGN; }

// Wheel speed control: feed-forward guess + PI on the measured speed (counts/s).
float wSpeed[2], wInteg[2];
long wLast[2];
int speedPwm(int i, float target) {
  if (target <= 0) { wInteg[i] = 0; return 0; }
  float maxc = i == 0 ? MAX_CPS_L : MAX_CPS_R;
  float err = target - wSpeed[i];
  float ff = PWM_START + (255.0 - PWM_START) * target / maxc;
  float out = ff + SPD_KP * err + SPD_KI * wInteg[i];
  if (!((out >= 255 && err > 0) || (out <= 0 && err < 0)))   // anti-windup
    wInteg[i] += err * CTRL_MS / 1000.0;
  return constrain((int)(ff + SPD_KP * err + SPD_KI * wInteg[i]), 0, 255);
}

// Sonar sampling while a move runs (used by the localisation scans).
const int SCAN_OFF = 0, SCAN_ALL = 1, SCAN_FRONT = 2, SCAN_PAIR = 3;   // which: 0 L, 1 F, 2 R, 3 front2
int scanMode = SCAN_OFF;
const int SCAN_MAX = 700;
float scanAng[SCAN_MAX], scanDist[SCAN_MAX];
uint8_t scanWhich[SCAN_MAX];         // 0 = left sensor, 1 = front, 2 = right
int nScan = 0;
float readDistanceCm(uint8_t trig, uint8_t echo);
float readDistanceFast(uint8_t trig, uint8_t echo);   // 12 ms timeout (~2 m), for scans
bool moveFault = false;              // set when a move stops on an encoder/motor fault
// live "stop when square" during a PAIR sweep: running line fit of (L - R - offset) vs angle
bool stopOnLine = false, lineFound = false;   // driveMove stops when either IR sees black
bool pairStop = false, pairHit = false;
float pairMaxStart = 150;            // squareWithPair refuses a wall further than this (set by squareHere)
float pairC = 0; bool pairCValid = false;
bool restartRequested = false;       // BOOTSEL pressed during a run
// ---- safety ----
const float FRONT_STOP_CM = 8.0;     // forward drives brake if the front sonar reads below this (twice)
bool wallStopped = false;            // last move was stopped by the front sonar
bool touchMode = false;              // drive INTO the wall: no sonar brake, "blocked" = touched (not a fault)
bool touched = false;
unsigned long runStartMs = 0;        // T1 run start (0 = no run): everything stops at RUN_LIMIT_MS
const unsigned long RUN_LIMIT_MS = 4000000000UL;   // OFF for testing (rules: must shut down at 90 s -> set 88000 before the competition)

// Move both wheels moveCm each (ls/rs = +1 forward, -1 backward): smooth speed ramp up and
// down, both wheels speed-controlled, their progress kept equal. Straight = (+1,+1);
// spin on the spot clockwise = (+1,-1). Tapping BOOTSEL aborts.
void driveMove(const char *label, float moveCm, int ls, int rs, float cruiseCms) {
  Serial.print("Moving: "); Serial.println(label);
  noInterrupts(); leftRaw = rightRaw = 0; interrupts();
  for (int i = 0; i < 2; i++) { wSpeed[i] = 0; wInteg[i] = 0; wLast[i] = 0; }
  float headInteg = 0;
  // log: every 10 cm, plus every time an IR sensor changes (tape check)
  struct LogRow { float cm; long l, r, d; int pl, pr; uint8_t irL, irR; bool irEvent; };
  static LogRow logv[80];
  int nLog = 0, nextLogCm = 10;
  uint8_t lastIrL = leftOnBlack(), lastIrR = rightOnBlack();
  int pl = 0, pr = 0;
  const float target = moveCm * COUNTS_PER_CM;
  const float stopAt = target - STOP_EARLY_CM * COUNTS_PER_CM;
  unsigned long t0 = millis(), next = millis(), lastT = millis();
  // wheel speed = counts moved over the last ~100 ms (5 x 20 ms): smooth even at low speed
  const int WIN = 5;
  long histC[2][WIN]; unsigned long histT[WIN];
  for (int k = 0; k < WIN; k++) { histC[0][k] = 0; histC[1][k] = 0; histT[k] = t0; }
  int histI = 0;
  int scanTurn = 0;
  unsigned long lastPing = 0;
  wallStopped = false;
  double pS = 0, pX = 0, pY = 0, pXX = 0, pXY = 0;   // running sums for the live pair fit
  float lastL = -1, lastLA = 0, lastR = -1, lastRA = 0, pMinA = 1e9, pMaxA = -1e9;
  pairHit = false; pairCValid = false;
  unsigned long lastFrontPing = 0, progT = millis();
  int closeCount = 0;
  float progDone = 0;
  bool forward = ls > 0 && rs > 0;
  digitalWrite(LED_BUILTIN, HIGH);
  while (true) {
    next += CTRL_MS;
    if ((long)(millis() - next) > CTRL_MS) next = millis();   // fell behind (sonar ping): don't race
    while ((long)(millis() - next) < 0) {}
    unsigned long nowT = millis();
    float dtMs = nowT > lastT ? (float)(nowT - lastT) : 1.0;
    lastT = nowT;
    long l = leftCount(), r = rightCount();
    long cnt[2] = { ls * l, rs * r };          // progress in each wheel's own direction
    {
      unsigned long tOld = histT[histI];
      float span = nowT > tOld ? (float)(nowT - tOld) : dtMs;
      for (int i = 0; i < 2; i++) {
        float s = (cnt[i] - histC[i][histI]) * 1000.0 / span;
        wSpeed[i] += 0.6 * (s - wSpeed[i]);
        histC[i][histI] = cnt[i];
        wLast[i] = cnt[i];
      }
      histT[histI] = nowT;
      histI = (histI + 1) % WIN;
    }
    float lP = ls * l;
    float rAdj = rs * r * WHEEL_RATIO;
    float done = (lP + rAdj) / 2.0;
    uint8_t irL = leftOnBlack(), irR = rightOnBlack();
    bool irChanged = irL != lastIrL || irR != lastIrR;
    if ((irChanged || done / COUNTS_PER_CM >= nextLogCm) && nLog < 80) {
      logv[nLog++] = { done / COUNTS_PER_CM, l, r, (long)(lP - rAdj), pl, pr, irL, irR, irChanged };
      if (!irChanged) nextLogCm += 10;
      lastIrL = irL; lastIrR = irR;
    }
    if (BOOTSEL) { moveFault = true; restartRequested = true; break; }   // press = abort, restart run
    if (stopOnLine && (leftOnBlack() || rightOnBlack())) { lineFound = true; break; }
    if (done >= stopAt || millis() - t0 > 15000) break;
    // 88 s run limit
    if (runStartMs && millis() - runStartMs > RUN_LIMIT_MS) {
      brakeMotors(120); stopMotors(); note("TIME LIMIT in " + String(label)); moveFault = true; return;
    }
    // front wall stop (forward drives only)
    if (forward && !touchMode && scanMode == SCAN_OFF && millis() - lastFrontPing >= 50) {
      lastFrontPing = millis();
      float fd = readDistanceFast(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
      closeCount = (fd >= 2 && fd < FRONT_STOP_CM) ? closeCount + 1 : 0;
      if (closeCount >= 2) {
        brakeMotors(150); stopMotors();
        Serial.print("WALL STOP: front reads "); Serial.print(fd, 1); Serial.print(" cm in "); Serial.println(label);
        note("WALL STOP in " + String(label) + " at " + String(fd, 1) + " cm");
        wallStopped = true;
        break;
      }
    }
    // touch by sonar: either front sensor under 4 cm, or silent right after being under 10 cm (too close to read)
    if (touchMode && millis() - lastFrontPing >= 40) {
      lastFrontPing = millis();
      static float lastNear = 999;
      float a = readDistanceFast(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
      float b = readDistanceFast(FRONT2_TRIG_PIN, FRONT2_ECHO_PIN);
      float m = (a > 0 && b > 0) ? min(a, b) : (a > 0 ? a : b);
      bool close = (m > 0 && m < 4.0f) || (m < 0 && lastNear < 10.0f);
      if (m > 0) lastNear = m;
      if (close) {
        brakeMotors(120); stopMotors(); lastNear = 999;
        touched = true; note("touching the wall (front reads " + String(m, 1) + ")"); return;
      }
    }
    // touch (final drive into the wall): wheels moved < 2 mm in 0.3 s = touching -> stop now
    if (touchMode && millis() - t0 > 600) {
      static float tDone = 0; static unsigned long tT = 0;
      if (tT == 0 || millis() - tT > 2000) { tT = millis(); tDone = done; }      // (re)start the window
      if (millis() - tT >= 300) {
        if (done - tDone < 0.2f * COUNTS_PER_CM) {
          brakeMotors(120); stopMotors(); tT = 0;
          touched = true; note("touching the wall"); return;
        }
        tT = millis(); tDone = done;
      }
    }
    // blocked: almost no progress for 1 s mid-move
    if (millis() - progT >= 1000) {
      if (millis() - t0 > 1500 && done - progDone < 0.4f * COUNTS_PER_CM && stopAt - done > 2 * COUNTS_PER_CM) {
        brakeMotors(120); stopMotors();
        if (touchMode) { touched = true; note("touching the wall"); return; }
        Serial.print("BLOCKED in "); Serial.println(label);
        note("BLOCKED in " + String(label) + " (pushing on something / wheel stuck)");
        moveFault = true;
        return;
      }
      progT = millis(); progDone = done;
    }
    if (millis() - t0 > 2500 && done < 0.15 * target && labs(l) < 200 && labs(r) < 200) {
      brakeMotors(120); stopMotors();
      Serial.println("STALL: both wheels barely moved in 2.5 s (battery off? motor wires?)");
      note("STALL in " + String(label) + " (battery off?)");
      moveFault = true;
      return;
    }
    // safety: one wheel turning, the other's encoder silent -> stop instead of spinning
    if ((labs(l) > 600 && labs(r) < 30) || (labs(r) > 600 && labs(l) < 30)) {
      brakeMotors(120); stopMotors();
      Serial.print("ENCODER FAULT: left "); Serial.print(l); Serial.print("  right "); Serial.print(r);
      Serial.println(labs(r) < 30 ? "  -> RIGHT wheel not turning or its encoder not counting (OUT3/OUT4, plug, C1 C2)"
                                  : "  -> LEFT wheel not turning or its encoder not counting (OUT1/OUT2, plug, C1 C2)");
      note("FAULT in " + String(label) + ": left " + String(l) + " right " + String(r));
      moveFault = true;
      return;
    }

    // speed profile: ramp up from MIN, cruise, ramp down so it arrives at MIN speed
    float t = (millis() - t0) / 1000.0;
    float remainCm = (stopAt - done) / COUNTS_PER_CM;
    float v = STRAIGHT_MIN_CMS + STRAIGHT_ACCEL * t;
    v = min(v, cruiseCms);
    v = min(v, STRAIGHT_MIN_CMS + sqrtf(2.0 * STRAIGHT_ACCEL * remainCm));
    float base = v * COUNTS_PER_CM;

    // heading: left ahead (e > 0) -> slow left, speed up right
    float e = lP - rAdj;
    headInteg += e * CTRL_MS / 1000.0;
    float dv = HEAD_KP * e + HEAD_KI * headInteg;
    pl = speedPwm(0, base - dv);
    pr = speedPwm(1, (base + dv) / WHEEL_RATIO);
    driveOne(LEFT_INA_PIN, LEFT_INB_PIN, ls * pl, LEFT_REVERSED);
    driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, rs * pr, RIGHT_REVERSED);

    // localisation scans: one sonar ping per loop, sensors in turn
    if (scanMode != SCAN_OFF && nScan < SCAN_MAX && millis() - lastPing >= 35) {   // 35 ms gap: no ghost echoes
      lastPing = millis();
      float ang = done / COUNTS_PER_CM * 360.0 / (3.14159 * WHEEL_TRACK_CM) * ls;   // clockwise +
      int which = scanMode == SCAN_FRONT ? 1 : scanMode == SCAN_PAIR ? ((scanTurn++ % 2) ? 1 : 3) : (scanTurn++ % 3);
      float d = which == 3 ? readDistanceFast(FRONT2_TRIG_PIN, FRONT2_ECHO_PIN)
              : which == 0 ? readDistanceFast(LEFT_TRIG_PIN, LEFT_ECHO_PIN)
              : which == 1 ? readDistanceFast(FRONT_TRIG_PIN, FRONT_ECHO_PIN)
                           : readDistanceFast(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN);
      scanAng[nScan] = ang; scanDist[nScan] = d; scanWhich[nScan] = which; nScan++;
      if (pairStop && d >= 5 && d <= 150) {
        bool newPair = false;
        if (which == 3) { lastL = d; lastLA = ang; newPair = lastR > 0; }
        else if (which == 1) { lastR = d; lastRA = ang; newPair = lastL > 0; }
        if (newPair) {
          float dd = (lastL - lastR) - FRONT_PAIR_OFFSET, a = (lastLA + lastRA) / 2;
          bool keep = fabs(dd) < 10;
          if (keep && pS >= 8) {                          // gate outliers against the current line
            double den = pS * pXX - pX * pX;
            if (fabs(den) > 1e-6) {
              double B = (pS * pXY - pX * pY) / den, A = (pY - B * pX) / pS;
              if (fabs(dd - (A + B * a)) > 2.0) keep = false;
            }
          }
          if (keep) { pS++; pX += a; pY += dd; pXX += a * a; pXY += a * dd; pMinA = min(pMinA, a); pMaxA = max(pMaxA, a); }
          if (pS >= 8 && pMaxA - pMinA >= 8) {
            double den = pS * pXX - pX * pX;
            if (fabs(den) > 1e-6) {
              double B = (pS * pXY - pX * pY) / den, A = (pY - B * pX) / pS;
              if (B < -0.06 && B > -0.45) {               // believable slope
                pairC = -A / B; pairCValid = true;
                if (ang <= pairC + 0.8f) { pairHit = true; break; }   // reached square (0.8 deg braking lead)
              }
            }
          }
        }
      }
    }
  }
  brakeMotors(120);
  stopMotors();
  digitalWrite(LED_BUILTIN, LOW);
  delay(150);
  long l = leftCount(), r = rightCount();
  float lP = ls * l, rAdj = rs * r * WHEEL_RATIO;
  Serial.print(label); Serial.print(" DONE  left "); Serial.print(l); Serial.print("  right "); Serial.print(r);
  Serial.print("  diff "); Serial.print(lP - rAdj, 0);
  Serial.print("  each wheel "); Serial.print((lP + rAdj) / 2.0 / COUNTS_PER_CM, 1);
  Serial.print(" cm by the encoders  ("); Serial.print((millis() - t0) / 1000.0, 1); Serial.println(" s)");
  lastMoveCm = (lP + rAdj) / 2.0 / COUNTS_PER_CM;
  Serial.println("LOG   cm   leftCnt rightCnt  diff  pwmL pwmR  IR-L IR-R");
  for (int i = 0; i < nLog; i++) {
    const LogRow &g = logv[i];
    char buf[120];
    snprintf(buf, sizeof buf, "%s %5.1f  %7ld %7ld  %4ld  %4d %4d  %s %s",
             g.irEvent ? "IR!  " : "     ", g.cm, g.l, g.r, g.d, g.pl, g.pr,
             g.irL ? "BLACK" : "white", g.irR ? "BLACK" : "white");
    Serial.println(buf);
  }
  Serial.println("IR! rows = a sensor changed: RIGHT sensor on tape -> robot has drifted LEFT, and vice versa.");
}

void driveStraight() { driveMove("1 m STRAIGHT", STRAIGHT_CM, +1, +1, STRAIGHT_CRUISE_CMS); }

// Spin on the spot. deg > 0 = clockwise (right turn), deg < 0 = counter-clockwise.
// Each wheel travels the arc  pi x track x deg / 360.
void turnDegrees(float deg) {
  float extra = deg > 0 ? TURN_EXTRA_DEG : TURN_EXTRA_CCW_DEG;
  float targetDeg = deg > 0 ? fabs(deg) + TURN_EXTRA_DEG
                            : CCW_TARGET_90 + CCW_SLOPE * (fabs(deg) - 90.0);
  extra = targetDeg - fabs(deg);
  float arc = 3.14159 * WHEEL_TRACK_CM * max(0.0f, targetDeg) / 360.0;
  int ls = deg > 0 ? +1 : -1;
  char label[32];
  snprintf(label, sizeof label, "TURN %+.0f deg", deg);
  driveMove(label, arc, ls, -ls, turnCruise);
  float encDeg = lastMoveCm * 360.0 / (3.14159 * WHEEL_TRACK_CM);
  Serial.print("  = "); Serial.print(encDeg * (deg > 0 ? 1 : -1), 1);
  Serial.print(" deg by the encoders, about "); Serial.print((encDeg - extra) * (deg > 0 ? 1 : -1), 1);
  Serial.println(" deg real");
}

float wrap360(float a) { while (a < 0) a += 360; while (a >= 360) a -= 360; return a; }
float wrap180(float a) { a = wrap360(a); return a > 180 ? a - 360 : a; }

// Navigation turns only go COUNTER-clockwise (calibrated best). +90 becomes -270.
// Returns the turn actually asked for (deg, negative).
float turnCCW(float deg) {
  float t = wrap180(deg);
  if (t > 0.5) t -= 360;
  float total = t;
  // big turns as separate 90s (the tested, exact turn), then the leftover
  while (t <= -89.5f) {
    turnDegrees(-90);
    if (moveFault) return total;
    delay(100);
    t += 90;
  }
  if (t < -0.5) turnDegrees(t);
  return total;
}

// Median of 5 readings of one sensor, -1 if fewer than 3 echoes.
float sonarMedian(uint8_t trig, uint8_t echo) {
  float v[5]; int n = 0;
  for (int k = 0; k < 3; k++) { float d = readDistanceCm(trig, echo); if (d >= 5) v[n++] = d; delay(30); }
  if (n < 2) return -1;
  for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (v[j] < v[i]) { float t = v[i]; v[i] = v[j]; v[j] = t; }
  return v[n / 2];
}

// Spin `deg` slowly COUNTER-clockwise while sampling sonars; returns the signed encoder rotation
// (negative = counter-clockwise). Sample angles are signed the same way.
float scanSpin(const char *label, float deg, int mode) {
  scanMode = mode; nScan = 0;
  driveMove(label, 3.14159 * WHEEL_TRACK_CM * deg / 360.0, -1, +1, SCAN_CRUISE_CMS);
  scanMode = SCAN_OFF;
  return -lastMoveCm * 360.0 / (3.14159 * WHEEL_TRACK_CM);
}

float poseX = 0, poseY = 0, poseH = 0;   // robot centre (cm) and heading (deg), field frame

// ---- pocket model: what a sensor should read from a given pose ----
// Ray from (px,py) along heading a (deg, clockwise from +y) to the 3 pocket walls; -1 = none.
float rayToWalls(float px, float py, float a) {
  float dx = sinf(a * 0.0174533f), dy = cosf(a * 0.0174533f), best = -1;
  if (dy < -1e-4f) { float t = -py / dy, xh = px + t * dx; if (t > 0 && xh >= 0 && xh <= FIELD_W) best = t; }
  if (dx < -1e-4f) { float t = -px / dx, yh = py + t * dy; if (t > 0 && yh >= 0 && yh <= SIDE_WALL_LEN && (best < 0 || t < best)) best = t; }
  if (dx >  1e-4f) { float t = (FIELD_W - px) / dx, yh = py + t * dy; if (t > 0 && yh >= 0 && yh <= SIDE_WALL_LEN && (best < 0 || t < best)) best = t; }
  return best;
}
// Predicted reading of sensor `which` (0 L, 1 F, 2 R) with the robot centre at (x,y), heading h.
// The beam is ~25 deg wide: nearest wall over 5 rays across it. 150 = nothing in range.
float predictReading(int which, float x, float y, float h) {
  float fx = sinf(h * 0.0174533f), fy = cosf(h * 0.0174533f);   // forward
  float rx = fy, ry = -fx;                                       // right
  float px, py, dir;
  if (which == 1) { px = x + FRONT_SENSOR_CM * fx; py = y + FRONT_SENSOR_CM * fy; dir = h; }
  else if (which == 2) { px = x + SIDE_SENSOR_CM * rx; py = y + SIDE_SENSOR_CM * ry; dir = h + 90; }
  else { px = x - SIDE_SENSOR_CM * rx; py = y - SIDE_SENSOR_CM * ry; dir = h - 90; }
  float best = 150;
  for (int k = -2; k <= 2; k++) { float t = rayToWalls(px, py, dir + k * 6.0f); if (t > 0 && t < best) best = t; }
  return best;
}

// Before spinning: if a wall is too close, back away / turn away and drive clear.
void makeRoom() {
  bool backedForNoEcho = false;
  for (int k = 0; k < 4; k++) {
    if (restartRequested) return;
    // front = the nearer of the two front sonars. "No echo" can mean open space OR the nose is
    // closer than ~3 cm to a wall, so if both are silent, back up a little once and look again.
    float f1 = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
    float f2 = sonarMedian(FRONT2_TRIG_PIN, FRONT2_ECHO_PIN);
    float l = sonarMedian(LEFT_TRIG_PIN, LEFT_ECHO_PIN);
    float r = sonarMedian(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN);
    float f = (f1 > 0 && f2 > 0) ? min(f1, f2) : (f1 > 0 ? f1 : (f2 > 0 ? f2 : -1));
    if (l < 0) l = 999; if (r < 0) r = 999;
    Serial.print("room check: front "); Serial.print(f1, 1); Serial.print(" / "); Serial.print(f2, 1);
    Serial.print("  left "); Serial.print(l, 1); Serial.print("  right "); Serial.println(r, 1);
    note("room check " + String(k) + ": front " + String(f1, 1) + " / " + String(f2, 1) + "  left " + String(l, 1) +
         "  right " + String(r, 1));
    int moveDir = 0;                                   // +1 forward / -1 backward (for unsticking)
    if (f < 0 && !backedForNoEcho) {
      note("  no front echo: maybe nose on a wall -> back up 6 cm and look again");
      backedForNoEcho = true; moveDir = -1;
      driveMove("BACK UP (no echo)", 6, -1, -1, 10.0);
    } else if (f >= 0 && f < FRONT_MIN_CM) {
      float back = FRONT_MIN_CM - f + 12;
      note("  wall ahead -> back up " + String(back, 0) + " cm");
      moveDir = -1;
      driveMove("BACK UP", back, -1, -1, 10.0);
    } else if (l < SIDE_MIN_CM || r < SIDE_MIN_CM) {
      if (f < 0) f = 999;
      bool leftClose = l < r;
      float gap = leftClose ? l : r;
      float fwd = SIDE_MIN_CM - gap + 15;               // get well clear (corners: away from both walls)
      note(String(leftClose ? "  wall LEFT" : "  wall RIGHT") + " (" + String(gap, 1) + "): turn -90, move " + String(fwd, 0) + " cm");
      turnDegrees(-90);                                // counter-clockwise only
      if (!moveFault) {
        delay(150);
        if (leftClose) { moveDir = -1; driveMove("CLEAR WALL (back)", fwd, -1, -1, 10.0); }   // facing it: back off
        else {                                                                                // it's behind: go forward
          float g = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
          if (g > 0 && g < fwd + FRONT_MIN_CM) fwd = max(0.0f, g - FRONT_MIN_CM);
          moveDir = +1;
          if (fwd > 1) driveMove("CLEAR WALL", fwd, +1, +1, 10.0);
        }
      }
    } else {
      if (f < 0) f = 999;
      if (k == 0 && f > 40) {                          // no rear sensor: move off any wall behind first
        note("  room to spin: OK -> nudge forward 8 cm (rear clearance)");
        driveMove("REAR CLEARANCE", 8, +1, +1, 10.0);
        if (moveFault && !restartRequested) { moveFault = false; note("  nudge blocked -- carrying on"); }
      } else note("  room to spin: OK");
      return;
    }
    // a BLOCKED move while making room is not the end: move the other way a bit and look again
    if (moveFault) {
      if (restartRequested) return;
      moveFault = false;
      note("  blocked while making room -> unstick 6 cm the other way and look again");
      if (moveDir >= 0) driveMove("UNSTICK", 6, -1, -1, 10.0); else driveMove("UNSTICK", 6, +1, +1, 10.0);
      if (moveFault && !restartRequested) moveFault = false;
    }
    delay(150);
  }
  note("  still tight after 4 tries -- scanning anyway");
}

// Find the pose in the start pocket. Ends facing the bottom wall, squared up.
bool localise() {
  Serial.println("\n===== LOCALISE =====");
  moveFault = false;
  makeRoom();
  if (moveFault) return false;
  // 1) full scan: per 10 deg direction (start frame), the nearest echo seen by any sensor
  // 360 scan as 4 x 90 counter-clockwise turns (the calibrated, exact turn), sampling all the way.
  // Sample angles are rescaled so each turn counts as exactly 90.
  scanMode = SCAN_OFF; nScan = 0;
  turnCruise = 15.0;                                   // scan only needs a rough heading
  for (int k = 0; k < 4; k++) {
    int first = nScan;
    scanMode = SCAN_ALL;
    turnDegrees(-90);
    scanMode = SCAN_OFF;
    if (moveFault) { turnCruise = TURN_CRUISE_CMS; Serial.println("LOCALISE ABORTED (fault during scan)"); return false; }
    float encK = lastMoveCm * 360.0 / (3.14159 * WHEEL_TRACK_CM);   // encoder deg of this turn
    for (int i = first; i < nScan; i++)
      scanAng[i] = -90.0 * k + scanAng[i] * (90.0 / max(encK, 1.0f));
  }
  turnCruise = TURN_CRUISE_CMS;
  note("scan done");
  float enc = -360;                                    // back facing the start direction
  float binMin[36];
  for (int b = 0; b < 36; b++) binMin[b] = 999;
  for (int i = 0; i < nScan; i++) {
    if (scanDist[i] < 5) continue;                       // no echo / too close to trust
    float dir = wrap360(scanAng[i] + (scanWhich[i] - 1) * 90.0);
    int b = ((int)(dir / 10)) % 36;
    float fromCentre = scanDist[i] + (scanWhich[i] == 1 ? FRONT_SENSOR_CM : SIDE_SENSOR_CM);
    if (fromCentre < binMin[b]) binMin[b] = fromCentre;
  }
  Serial.print("samples "); Serial.println(nScan);
  Serial.println("RAW sensor angle dist (L/F/R, encoder deg, cm; -1 = no echo)");
  for (int i = 0; i < nScan; i++) {
    Serial.print("RAW "); Serial.print("LFR"[scanWhich[i]]); Serial.print(" ");
    Serial.print(scanAng[i], 0); Serial.print(" "); Serial.println(scanDist[i], 1);
  }
  Serial.println("dir  nearest wall from the robot CENTRE (start frame, clockwise from where it started facing)");
  for (int b = 0; b < 36; b++) {
    Serial.print(b * 10); Serial.print("\t");
    if (binMin[b] >= 999) Serial.println("none"); else Serial.println(binMin[b], 1);
  }
  // 2) open side = longest circular run of far bins; up the field = its middle
  int bestStart = -1, bestLen = 0;
  for (int st = 0; st < 36; st++) {
    if (binMin[st] <= FAR_CM || binMin[(st + 35) % 36] > FAR_CM) continue;   // run must start here
    int len = 0;
    while (len < 36 && binMin[(st + len) % 36] > FAR_CM) len++;
    if (len > bestLen) { bestLen = len; bestStart = st; }
  }
  if (bestLen == 36) { bestStart = 0; }
  float upDir;
  if (bestLen >= 3) {
    upDir = wrap360(bestStart * 10 + bestLen * 10 / 2.0);
  } else {
    // nothing clearly far (room walls / furniture beyond the pocket): take the 90 deg window
    // with the largest total distance (no echo counts as 300)
    float bestSum = -1; int bestW = 0;
    for (int st = 0; st < 36; st++) {
      float sum = 0;
      for (int k = 0; k < 9; k++) { float d = binMin[(st + k) % 36]; sum += d >= 999 ? 300 : d; }
      if (sum > bestSum) { bestSum = sum; bestW = st; }
    }
    upDir = wrap360(bestW * 10 + 45);
    bestLen = 9;
    Serial.print("no clearly open side; using the farthest 90 deg window, avg ");
    Serial.print(bestSum / 9, 0); Serial.println(" cm");
  }
  float bottomDir = wrap360(upDir + 180);
  float nowDir = wrap360(enc);                         // where we face now (same encoder frame as the samples)
  note("open side " + String(bestLen * 10) + " deg wide at " + String(upDir, 0) + " -> bottom wall at " + String(bottomDir, 0) + " (start frame)");
  Serial.print("open side: "); Serial.print(bestLen * 10); Serial.print(" deg wide, centre at ");
  Serial.print(upDir, 0); Serial.print("  -> bottom wall at "); Serial.println(bottomDir, 0);

  // 3) aim 40 deg clockwise of the bottom wall, then sweep 80 deg counter-clockwise across it,
  //    recording all three sensors. Each sensor's LOWEST reading in the sweep = its
  //    perpendicular distance (front -> bottom wall, right -> left wall, left -> right wall).
  turnCCW((bottomDir + 40) - nowDir);
  if (moveFault) return false;
  delay(150);
  float swept = scanSpin("SQUARE SWEEP", 80, SCAN_ALL);
  if (moveFault) { Serial.println("LOCALISE ABORTED (fault during sweep)"); return false; }
  float minS[3] = { 999, 999, 999 };
  for (int i = 0; i < nScan; i++)
    if (scanDist[i] >= 5 && scanDist[i] < minS[scanWhich[i]]) minS[scanWhich[i]] = scanDist[i];
  float m = minS[1];
  if (m >= 999) { Serial.println("LOCALISE FAILED: front sensor saw nothing in the sweep"); return false; }
  float lo = 999, hi = -999;
  for (int i = 0; i < nScan; i++)
    if (scanWhich[i] == 1 && scanDist[i] >= 5 && scanDist[i] <= m + 1.5) { lo = min(lo, scanAng[i]); hi = max(hi, scanAng[i]); }
  float plateauCentre = (lo + hi) / 2;

  // Model fit: for each candidate "square" angle c, take x,y from the readings near c, predict
  // every sweep reading from the pocket layout, and keep the c that matches best.
  float bestC = plateauCentre, bestErr = 1e12, bestX = 0, bestY = 0;
  for (float c = swept + 2; c <= -2; c += 1.0f) {
    float fS = 0, rS = 0, lS = 0; int fN = 0, rN = 0, lN = 0;
    for (int i = 0; i < nScan; i++) {
      if (fabs(scanAng[i] - c) > 3 || scanDist[i] < 5) continue;
      if (scanWhich[i] == 1) { fS += scanDist[i]; fN++; } else if (scanWhich[i] == 2) { rS += scanDist[i]; rN++; } else { lS += scanDist[i]; lN++; }
    }
    if (fN == 0 || (rN == 0 && lN == 0)) continue;
    float cy = fS / fN + FRONT_SENSOR_CM;
    float xr = rN ? rS / rN + SIDE_SENSOR_CM : -1;
    float xl = lN ? FIELD_W - (lS / lN + SIDE_SENSOR_CM) : -1;
    float cx = (xr > 0 && xl > 0) ? (fabs(xr - xl) < 8 ? (xr + xl) / 2 : (rS / rN < lS / lN ? xr : xl)) : (xr > 0 ? xr : xl);
    if (cy > SIDE_WALL_LEN + 30 || cx < 5 || cx > FIELD_W - 5) continue;   // not inside the pocket
    float err = 0; int n = 0;
    for (int i = 0; i < nScan; i++) {
      if (scanDist[i] < 5) continue;                     // no echo: skip (angled walls often give none)
      float pred = predictReading(scanWhich[i], cx, cy, 180 + (scanAng[i] - c));
      float e = min(fabs(min(scanDist[i], 150.0f) - pred), 25.0f);
      err += e * e; n++;
    }
    if (n < 10) continue;
    err /= n;
    if (err < bestErr) { bestErr = err; bestC = c; bestX = cx; bestY = cy; }
  }
  float centre = bestC;                                  // sweep angle where it was square to the wall
  note("fit: square " + String(bestC, 0) + " (plateau " + String(plateauCentre, 0) + ") rms " + String(sqrtf(bestErr), 1) +
       "  sweep mins L " + String(minS[0], 1) + " F " + String(minS[1], 1) + " R " + String(minS[2], 1));
  Serial.print("fit: square at "); Serial.print(bestC, 0); Serial.print(" (plateau said "); Serial.print(plateauCentre, 0);
  Serial.print("), rms error "); Serial.print(sqrtf(bestErr), 1); Serial.print(" cm, x "); Serial.print(bestX, 1);
  Serial.print(" y "); Serial.println(bestY, 1);
  Serial.print("sweep: front lowest "); Serial.print(m, 1); Serial.print(" cm between "); Serial.print(lo, 0);
  Serial.print(" and "); Serial.print(hi, 0); Serial.print(" deg -> square at "); Serial.print(centre, 0);
  Serial.print("   sides lowest: left "); Serial.print(minS[0], 1); Serial.print("  right "); Serial.println(minS[2], 1);

  // 4) pose. Square = heading 180 (facing the bottom wall); right sensor then faces the LEFT wall.
  if (bestErr < 1e11) {
    poseX = bestX; poseY = bestY;
    poseH = wrap360(180 + (swept - centre));
    note("POSE x " + String(poseX, 1) + "  y " + String(poseY, 1) + "  heading " + String(poseH, 0));
    Serial.print("POSE (fit): x "); Serial.print(poseX, 1); Serial.print(" cm   y "); Serial.print(poseY, 1);
    Serial.print(" cm   heading "); Serial.print(poseH, 0); Serial.println(" (180 = facing the bottom wall)");
    return true;
  }
  Serial.println("fit found nothing -- falling back to the lowest readings");
  float f = m, r = minS[2] < 999 ? minS[2] : -1, l = minS[0] < 999 ? minS[0] : -1;
  poseY = f + FRONT_SENSOR_CM;
  float xFromLeftWall  = r > 0 ? r + SIDE_SENSOR_CM : -1;
  float xFromRightWall = l > 0 ? FIELD_W - (l + SIDE_SENSOR_CM) : -1;
  if (xFromLeftWall > 0 && xFromRightWall > 0) {
    Serial.print("x check: "); Serial.print(xFromLeftWall, 1); Serial.print(" vs "); Serial.print(xFromRightWall, 1);
    Serial.println(fabs(xFromLeftWall - xFromRightWall) < 8 ? "  (agree)" : "  (DISAGREE - using the nearer wall)");
    if (fabs(xFromLeftWall - xFromRightWall) < 8) poseX = (xFromLeftWall + xFromRightWall) / 2;
    else poseX = r < l ? xFromLeftWall : xFromRightWall;
  } else if (xFromLeftWall > 0) poseX = xFromLeftWall;
  else if (xFromRightWall > 0) poseX = xFromRightWall;
  else { Serial.println("LOCALISE FAILED: no side echoes"); return false; }
  poseH = wrap360(180 + (swept - centre));                // ended (centre - swept) deg counter-clockwise past square
  Serial.print("POSE: x "); Serial.print(poseX, 1); Serial.print(" cm   y "); Serial.print(poseY, 1);
  Serial.print(" cm   heading "); Serial.print(poseH, 0); Serial.println(" (180 = facing the bottom wall)");
  return true;
}

// Drive straight so the DROP POINT (front-right corner) ends on (tx, ty).
// For heading h (clockwise from +y): forward = (sin h, cos h), right = (cos h, -sin h).
// The centre must stop at  target - fwd*forward - right*right; the heading is the direction from
// here to that stop point. Solve by repeating (settles in a few rounds).
void goTo(float tx, float ty) {
  float h = atan2f(tx - poseX, ty - poseY);              // first guess (radians)
  float cx = tx, cy = ty;
  for (int k = 0; k < 8; k++) {
    cx = tx - DROP_FWD_CM * sinf(h) - DROP_RIGHT_CM * cosf(h);
    cy = ty - DROP_FWD_CM * cosf(h) + DROP_RIGHT_CM * sinf(h);
    h = atan2f(cx - poseX, cy - poseY);
  }
  float bearing = h * 180.0 / 3.14159;
  float dist = sqrtf((cx - poseX) * (cx - poseX) + (cy - poseY) * (cy - poseY));
  note("go to: centre -> (" + String(cx, 1) + ", " + String(cy, 1) + ")  turn " + String(wrap180(bearing - poseH), 0) +
       "  drive " + String(dist, 1));
  Serial.print("GO TO ("); Serial.print(tx, 0); Serial.print(", "); Serial.print(ty, 0);
  Serial.print(") with the drop corner: centre stops at ("); Serial.print(cx, 1); Serial.print(", ");
  Serial.print(cy, 1); Serial.print("), turn "); Serial.print(wrap180(bearing - poseH), 0);
  Serial.print(" deg, drive "); Serial.print(dist, 1); Serial.println(" cm");
  turnCCW(bearing - poseH);
  poseH = bearing;
  delay(150);
  if (moveFault) { Serial.println("GO TO ABORTED (fault while turning)"); return; }
  if (dist > 1) driveMove("DRIVE TO TARGET", dist, +1, +1, STRAIGHT_CRUISE_CMS);
  if (moveFault) { Serial.println("GO TO ABORTED (fault while driving)"); return; }
  poseX = cx; poseY = cy;
  Serial.println("ARRIVED (by odometry): drop corner should be on the target");
}

// ---------------- square up to the wall in front ----------------
// Turn 25 deg clockwise, sweep 50 deg counter-clockwise with the front sonar, turn to the middle of
// the lowest zone (= perpendicular). Checks the result; if the lowest point was at the edge of the
// sweep (started at a steep angle), sweeps again from there. Returns the square front reading, -1 = failed.
float squareToFrontWall() {
  float preTurn = 25;                                       // first sweep is centred on the current heading
  for (int attempt = 1; attempt <= 4; attempt++) {
    if (preTurn > 0.5) { turnDegrees(preTurn); if (moveFault) return -1; delay(250); }
    float swept = scanSpin("ALIGN SWEEP", 50, SCAN_FRONT);   // ends ~ -50 (counter-clockwise)
    if (moveFault) return -1;
    float m = 999;
    for (int i = 0; i < nScan; i++) if (scanDist[i] >= 5 && scanDist[i] < m) m = scanDist[i];
    if (m >= 999) { note("align: no wall ahead in the sweep"); return -1; }
    float lo = 999, hi = -999;
    for (int i = 0; i < nScan; i++)
      if (scanDist[i] >= 5 && scanDist[i] <= m + 1.0) { lo = min(lo, scanAng[i]); hi = max(hi, scanAng[i]); }
    float c = (lo + hi) / 2;
    bool atEnd = lo < swept + 4, atStart = hi > -4;
    String msg = "align " + String(attempt) + ": lowest " + String(m, 1) + " at " + String(c, 0);
    Serial.print(msg);
    if (atEnd && !atStart) {                                // perpendicular is further counter-clockwise:
      note(msg + " (end) -> keep sweeping"); Serial.println(" (end of sweep) -> keep going");
      preTurn = 0;                                          // sweep on from here
      continue;
    }
    if (atStart && !atEnd) {                                // perpendicular is clockwise of where we began
      note(msg + " (start) -> go back"); Serial.println(" (start of sweep) -> go back clockwise");
      preTurn = 90;                                         // = back 50 to the start, plus 40 further
      continue;
    }
    turnDegrees(c - swept);                                 // small turn back (clockwise) to the middle
    if (moveFault) return -1;
    delay(150);
    float f = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
    note(msg + " -> square, now reads " + String(f, 1));
    Serial.print(" -> square, now reads "); Serial.println(f, 1);
    if (f > 0 && f <= m + 2.5) return f;                    // checked
    preTurn = 25;                                           // didn't check out: one more centred sweep
  }
  return sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
}

// Small exact turn (no big-turn correction), for squaring nudges. deg > 0 = clockwise.
void turnSmall(float deg) {
  if (fabs(deg) < 0.3) return;
  int ls = deg > 0 ? +1 : -1;
  driveMove("NUDGE", 3.14159 * WHEEL_TRACK_CM * fabs(deg) / 360.0, ls, -ls, 6.0);
}

// Both front sonars (medians). Returns false if either is missing.
bool readFrontPair(float &L, float &R) {
  L = sonarMedian(FRONT2_TRIG_PIN, FRONT2_ECHO_PIN);
  delay(40);
  R = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
  return L > 0 && R > 0;
}

// Careful at-rest pair reading: 5 alternating pings each, medians.
bool readFrontPairCareful(float &L, float &R) {
  float a[5], b[5]; int na = 0, nb = 0;
  for (int k = 0; k < 5; k++) {
    float x = readDistanceCm(FRONT2_TRIG_PIN, FRONT2_ECHO_PIN); if (x >= 5) a[na++] = x; delay(35);
    float y = readDistanceCm(FRONT_TRIG_PIN, FRONT_ECHO_PIN);   if (y >= 5) b[nb++] = y; delay(35);
  }
  if (na < 3 || nb < 3) { L = na ? a[0] : -1; R = nb ? b[0] : -1; return false; }
  for (int i = 1; i < na; i++) { float v = a[i]; int k = i - 1; while (k >= 0 && a[k] > v) { a[k + 1] = a[k]; k--; } a[k + 1] = v; }
  for (int i = 1; i < nb; i++) { float v = b[i]; int k = i - 1; while (k >= 0 && b[k] > v) { b[k + 1] = b[k]; k--; } b[k + 1] = v; }
  L = a[na / 2]; R = b[nb / 2];
  return true;
}

// Square up to the wall in front using the two front sonars -- STOP ON SQUARE, no turn back.
// Start 15 deg clockwise of square, turn slowly counter-clockwise; a live line fit of (L - R)
// against the angle predicts where it is square and the robot brakes right there (it is moving
// through that point, so there is no separate small turn to slip). Then check at rest.
// Returns the square front reading (average of the pair), or -1 if it can't be done.
float squareWithPair() {
  float L, R;
  if (!readFrontPairCareful(L, R) || L > 150 || R > 150 || fabs(L - R) > 15) {
    note("pair: no single flat wall ahead (L " + String(L, 1) + " R " + String(R, 1) + ")");
    return -1;
  }
  float th = atanf(-((L - R) - FRONT_PAIR_OFFSET) / FRONT_PAIR_SPACING) * 57.2958f;   // clockwise error
  note("pair start: L " + String(L, 1) + " R " + String(R, 1) + " = " + String(th, 1) + " deg off");
  if (min(L, R) > pairMaxStart) { note("pair: wall too far (" + String(min(L, R), 1) + " cm) -> skip"); return -1; }
  if (fabs(th) <= 1.0f) return (L + R) / 2;                          // already square
  if (fabs(th) > 12) { turnSmall(-0.8f * th); if (moveFault) return -1; delay(150); }   // coarse
  float pre = 15;                                                    // start this far clockwise of here
  for (int attempt = 1; attempt <= 2; attempt++) {
    turnSmall(pre);
    if (moveFault) return -1;
    delay(150);
    scanMode = SCAN_PAIR; nScan = 0; pairStop = true;
    driveMove("PAIR SWEEP", 3.14159 * WHEEL_TRACK_CM * 35 / 360.0, -1, +1, 2.5);   // up to 35 deg ccw
    pairStop = false; scanMode = SCAN_OFF;
    if (moveFault) return -1;
    float swept = -lastMoveCm * 360.0 / (3.14159 * WHEEL_TRACK_CM);
    delay(250);
    if (!pairHit) {
      // didn't reach square. The fit (if any) says where square is, relative to here: (pairC - swept).
      // Next sweep starts 15 deg clockwise of that point.
      if (pairCValid) {
        pre = constrain((pairC - swept) + 15, -60.0f, 60.0f);
        note("pair sweep " + String(attempt) + ": square at " + String(pairC, 1) + " (outside the sweep) -> next start " + String(pre, 1));
      } else {
        pre = constrain(-swept / 2 + 15, -60.0f, 60.0f);              // no fit: retry around the middle
        note("pair sweep " + String(attempt) + ": no usable fit -> retry");
      }
      continue;
    }
    float Lf, Rf;
    bool ok = readFrontPairCareful(Lf, Rf);
    float left = ok ? atanf(-((Lf - Rf) - FRONT_PAIR_OFFSET) / FRONT_PAIR_SPACING) * 57.2958f : 99;
    note("pair stop " + String(attempt) + ": square predicted at " + String(pairC, 1) + ", stopped at " +
         String(swept, 1) + " -> L " + String(Lf, 1) + " R " + String(Rf, 1) + " = " + String(left, 1) + " deg off");
    // The live fit (10-20 pairs) is far more precise than one standstill pair (+-5 deg at 70 cm with
    // 0.9 cm sensor steps), so a stop at the predicted angle is accepted; the standstill reading only
    // catches gross errors.
    float gross = (Lf + Rf) / 2 > 50 ? 14.0f : 8.0f;                  // standstill reading is jumpier far away
    if (ok && fabs(left) <= gross && fabs(swept - pairC) <= 2.5f) return (Lf + Rf) / 2;
    // left = clockwise error here, so square is (-left) away: start 15 clockwise of it
    pre = 15 - (ok ? max(-20.0f, min(20.0f, left)) : 0);
  }
  note("pair: not square after 2 tries -> not accepted");
  return -1;
}

// Square to the wall ahead: the pair first, the old sweep if the pair can't.
float squareToWall() {
  float f = squareWithPair();
  if (f > 0 || moveFault) return f;
  note("falling back to the sweep");
  return squareToFrontWall();
}

// Square to the side wall we face using ONLY the front pair. If it can't lock on, look around:
// +20, then -20 (via -40), then turn to the OTHER side wall and do the same. `facing` (90 / 270)
// is updated if we switch walls. Returns the square front reading, or -1 if nothing locked on.
float squareToSideWall(float &facing) {
  for (int wall = 0; wall < 2; wall++) {
    const float tries[3] = { 0, 20, -40 };            // relative turns before each try
    for (int t = 0; t < 3; t++) {
      if (tries[t] != 0) { turnSmall(tries[t]); if (moveFault) return -1; delay(150); }
      float f = squareWithPair();
      if (moveFault) return -1;
      if (f > 0) { note("side wall square: wall " + String(facing, 0) + ", try " + String(t + 1)); return f; }
    }
    if (wall == 0) {                                   // back to the middle, then turn to the other side wall
      note("pair could not lock on facing " + String(facing, 0) + " -> other side wall");
      turnSmall(20);
      if (moveFault) return -1;
      turnDegrees(-180);
      if (moveFault) return -1;
      facing = facing == 90 ? 270 : 90;
      poseH = facing;
      delay(150);
    }
  }
  note("pair could not lock on to either side wall");
  return -1;
}

// ---------------- localise by squaring up first ----------------
// Square to a wall, then read all sonars at 4 x 90 stops. The opposite pair that adds up to the
// pocket width = the side walls; of the other pair, far = up the field, near = bottom wall.
bool localiseSquare() {
  Serial.println("\n===== LOCALISE (square up first) =====");
  moveFault = false;
  makeRoom();
  if (moveFault) return false;
  // 1) face a wall
  for (int k = 0; k < 4; k++) {
    float f = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
    if (f > 0 && f < 120) break;
    turnDegrees(-90);
    if (moveFault) return false;
    delay(250);
  }
  // 2) square up to it
  if (squareToFrontWall() < 0) { note("could not square up"); return false; }
  // 3) read all three sonars at 4 stops; direction index i = 90*i deg clockwise from the squared heading
  float sum[4] = {0, 0, 0, 0}; int cnt[4] = {0, 0, 0, 0};
  float vals[4][3]; 
  for (int k = 0; k < 4; k++) {
    if (k > 0) { turnDegrees(-90); if (moveFault) return false; delay(150); }
    float f = sonarMedian(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
    float l = sonarMedian(LEFT_TRIG_PIN, LEFT_ECHO_PIN);
    float r = sonarMedian(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN);
    int fi = (4 - k) % 4, li = (fi + 3) % 4, ri = (fi + 1) % 4;
    if (f >= 5) vals[fi][cnt[fi]++] = f + FRONT_SENSOR_CM;
    if (l >= 5) vals[li][cnt[li]++] = l + SIDE_SENSOR_CM;
    if (r >= 5) vals[ri][cnt[ri]++] = r + SIDE_SENSOR_CM;
    note("stop " + String(k) + ": F " + String(f, 1) + "  L " + String(l, 1) + "  R " + String(r, 1));
  }
  turnDegrees(-90);                                        // 4th turn: back to the squared heading
  if (moveFault) return false;
  delay(150);
  float D[4];
  for (int i = 0; i < 4; i++) {
    if (cnt[i] == 0) { D[i] = 999; continue; }
    // median of up to 3 centre distances
    float a[3]; for (int j = 0; j < cnt[i]; j++) a[j] = vals[i][j];
    for (int x = 0; x < cnt[i]; x++) for (int y = x + 1; y < cnt[i]; y++) if (a[y] < a[x]) { float t = a[x]; a[x] = a[y]; a[y] = t; }
    D[i] = a[cnt[i] / 2];
    (void)sum;
  }
  note("centre distances: ahead " + String(D[0], 1) + "  right " + String(D[1], 1) + "  behind " + String(D[2], 1) +
       "  left " + String(D[3], 1));
  Serial.print("distances from centre: ahead "); Serial.print(D[0], 1); Serial.print("  right "); Serial.print(D[1], 1);
  Serial.print("  behind "); Serial.print(D[2], 1); Serial.print("  left "); Serial.println(D[3], 1);
  // 4) which pair are the side walls?
  float errA = (D[0] < 999 && D[2] < 999) ? fabs(D[0] + D[2] - FIELD_W) : 1e9;
  float errB = (D[1] < 999 && D[3] < 999) ? fabs(D[1] + D[3] - FIELD_W) : 1e9;
  if (errA >= 1e9 && errB >= 1e9) { note("FAILED: no pair of opposite walls"); return false; }
  int s1, s2, o1, o2;
  if (errA < errB) { s1 = 0; s2 = 2; o1 = 1; o2 = 3; } else { s1 = 1; s2 = 3; o1 = 0; o2 = 2; }
  int up = D[o1] > D[o2] ? o1 : o2, bottom = up == o1 ? o2 : o1;
  poseH = wrap360(-90.0 * up);                             // up the field is at 90*up clockwise from facing
  // field directions: left wall = 270, right wall = 90. Relative index = (field dir - heading) / 90
  int iLeftWall = ((int)lroundf(wrap360(270 - poseH) / 90)) % 4;
  int iRightWall = ((int)lroundf(wrap360(90 - poseH) / 90)) % 4;
  float xa = D[iLeftWall] < 999 ? D[iLeftWall] : -1;
  float xb = D[iRightWall] < 999 ? FIELD_W - D[iRightWall] : -1;
  if (xa > 0 && xb > 0) poseX = fabs(xa - xb) < 8 ? (xa + xb) / 2 : (D[iLeftWall] < D[iRightWall] ? xa : xb);
  else poseX = xa > 0 ? xa : xb;
  poseY = D[bottom];
  note("sides pair err " + String(min(errA, errB), 1) + "  up=" + String(up) + "  POSE x " + String(poseX, 1) +
       "  y " + String(poseY, 1) + "  heading " + String(poseH, 0));
  Serial.print("POSE: x "); Serial.print(poseX, 1); Serial.print("  y "); Serial.print(poseY, 1);
  Serial.print("  heading "); Serial.print(poseH, 0); Serial.print("   (side walls add up to within ");
  Serial.print(min(errA, errB), 1); Serial.println(" cm of 119.3)");
  if (poseY >= 999 || poseX < 0) { note("FAILED: missing wall readings"); return false; }
  return true;
}

// ======== line following (encoder speed control, cm/s) ========
const float IR_AHEAD_CM = 16.0;      // IR sensors ahead of the wheel axle (measured 28 Nov)
const float LINE_CMS = 12.0;         // straight
const float LINE_FAST = 12.0;        // outer wheel in a turn
const float LINE_PIVOT = 8.0;        // inner wheel backwards when the line is lost (sharp corner)
const float LINE_GENTLE = 0.3;       // inner wheel speed (fraction) when only one sensor sees the line (original)
const unsigned long LINE_LOST_MS = 1500;   // lost this long (first part) = give up
const float LINE_END_PART_CM = 165;  // past this distance along the line, a lost line = turn LEFT (end corner at ~182 cm)
const float LINE_FAST_STRAIGHT = 20.0;   // cm/s on straights (both sensors on the line for a while)
const unsigned long LINE_STRAIGHT_MS = 400;
const unsigned long LINE_LEFT_SEARCH_MS = 4000;          // ... for up to this long
const float LINE_WALL_STOP_CM = 12.0;

// PWM for a wheel to run at v cm/s (signed), given its measured speed (cm/s).
int linePwm(int wheel, float v, float meas) {
  if (fabs(v) < 0.1) return 0;
  float cpc = wheel == 0 ? COUNTS_PER_CM : COUNTS_PER_CM / WHEEL_RATIO;      // raw counts per cm
  float maxc = wheel == 0 ? MAX_CPS_L : MAX_CPS_R;
  float ff = PWM_START + (255.0 - PWM_START) * fabs(v) * cpc / maxc;
  float out = ff + 4.0 * (fabs(v) - fabs(meas));
  out = constrain(out, 0, 255);
  return v > 0 ? (int)out : -(int)out;
}

bool endLeftDone = false;            // the end-part left search found the line again
bool followLineEnc(unsigned long maxMs) {
  endLeftDone = false;
  bool endSearching = false, lastLeg = false;    // lastLeg: after the end left turn, follow to the end of the line
  unsigned long endSearchStart = 0; int blackStreak = 0;
  note("line follow start");
  long lastL = leftCount(), lastR = rightCount();
  unsigned long t0 = millis(), last = millis(), lastBlack = millis(), lastPing = 0;
  float sL = 0, sR = 0; int lastTurn = 0; bool ok = true;
  float lineCm = 0;                                   // distance driven along the line (forward progress)
  bool onStraight = false; unsigned long straightSince = 0;
  while (millis() - t0 < maxMs) {
    if (BOOTSEL) { restartRequested = true; moveFault = true; ok = false; break; }
    if (runStartMs && millis() - runStartMs > RUN_LIMIT_MS) { note("TIME LIMIT in line follow"); ok = false; break; }
    delay(15);
    long l = leftCount(), r = rightCount(); unsigned long now = millis();
    float dt = max(1UL, now - last) / 1000.0f; last = now;
    float vlm = (l - lastL) / dt / COUNTS_PER_CM, vrm = (r - lastR) / dt / COUNTS_PER_CM * WHEEL_RATIO;
    lastL = l; lastR = r;
    sL += 0.5f * (vlm - sL); sR += 0.5f * (vrm - sR);
    { float fwd = (vlm + vrm) / 2 * dt; if (fwd > 0) lineCm += fwd; }
    bool lb = leftOnBlack(), rb = rightOnBlack();
    if (!(lb && rb)) onStraight = false;
    float vl, vr;
    // sensors side by side, BOTH ON the line:
    // works for wide AND thin lines: one sensor on black = gentle steer (thin line sits under one
    // sensor), both off = pivot towards where it was last seen (sharp corner)
    if (lb && rb) {                                                           // on the line: straight,
      if (!onStraight) { onStraight = true; straightSince = now; }            // faster once it has been straight a while
      float v = (now - straightSince > LINE_STRAIGHT_MS) ? LINE_FAST_STRAIGHT : LINE_CMS;
      vl = vr = v;
    }
    else if (lb && !rb) { vl = LINE_GENTLE * LINE_CMS; vr = LINE_CMS; lastTurn = -1; }   // line under the left: ease left
    else if (rb && !lb) { vl = LINE_CMS; vr = LINE_GENTLE * LINE_CMS; lastTurn = 1; }    // under the right: ease right
    else if (lastLeg) {                                                       // last leg: line ran out = end of the line
      if (now - lastBlack > 250) { note("end of the line at " + String(lineCm, 0) + " cm"); endLeftDone = true; break; }
      vl = vr = LINE_CMS;                                                     // (brief gaps: keep going straight)
    }
    else if (lineCm > LINE_END_PART_CM) {                                     // end part: line lost = the end
      note("end: lost the line at " + String(lineCm, 0) + " cm (" + String((now - t0) / 1000.0, 1) + " s) -> finish");
      endLeftDone = true; break;
    }
    else {                                                                    // earlier: pivot back to where it was last seen
      if (lastTurn < 0) { vl = -LINE_PIVOT; vr = LINE_FAST; }
      else if (lastTurn > 0) { vl = LINE_FAST; vr = -LINE_PIVOT; }
      else { vl = vr = LINE_CMS; }
    }
    static bool wasLost = false;
    if (!lb && !rb && !wasLost) { wasLost = true; Serial.print("  lost at "); Serial.print(lineCm, 0); Serial.print(" cm, "); Serial.print((now - t0) / 1000.0, 1); Serial.println(" s"); }
    if (lb || rb) {
      wasLost = false;
      lastBlack = now;
      if (endSearching && !lastLeg) {
        // commit to the left turn: ignore the first ~20 deg (edge flicker), then need black twice in a row
        if (now - endSearchStart > 350) blackStreak++;
        if (blackStreak >= 2) { note("end: left turn found the line at " + String(lineCm, 0) + " cm -> follow it to its end"); lastLeg = true; }
        else { vl = -LINE_PIVOT; vr = LINE_FAST; }                            // keep turning left meanwhile
      }
    }
    unsigned long lostLimit = (lineCm > LINE_END_PART_CM) ? LINE_LEFT_SEARCH_MS : LINE_LOST_MS;
    if (now - lastBlack > lostLimit) { note("line lost (" + String(lostLimit / 1000.0, 1) + " s) -> stop"); break; }
    if (lineCm < LINE_END_PART_CM && now - lastPing > 60) {     // end part: walls are close on purpose -> no wall stop
      lastPing = now;
      float fd = readDistanceFast(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
      if (fd >= 2 && fd < LINE_WALL_STOP_CM) { note("wall ahead " + String(fd, 1) + " cm -> stop"); break; }
    }
    driveOne(LEFT_INA_PIN, LEFT_INB_PIN, linePwm(0, vl, sL), LEFT_REVERSED);
    driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, linePwm(1, vr, sR), RIGHT_REVERSED);
  }
  brakeMotors(120); stopMotors();
  note("line follow end after " + String((millis() - t0) / 1000.0, 1) + " s, " + String(lineCm, 0) + " cm along the line");
  return ok;
}

// From T1 (facing up): turn right, drive until an IR sees the line, put the axle on it,
// turn left until the line is under a sensor again, then follow it.
bool lineFromT1() {
  note("to the line: turn right");
  turnDegrees(90);                                     // clockwise: face +x (towards the right wall)
  if (moveFault) return false;
  delay(150);
  lineFound = false; stopOnLine = true;
  driveMove("FIND LINE", 80, +1, +1, 10.0);
  stopOnLine = false;
  if (moveFault) return false;
  if (!lineFound) { note("no line found within 80 cm"); return false; }
  note("line found after " + String(lastMoveCm, 1) + " cm");
  driveMove("AXLE ONTO LINE", IR_AHEAD_CM, +1, +1, 8.0);
  if (moveFault) return false;
  delay(150);
  // the sensors are now 12 cm past the line: turn left (counter-clockwise) until it comes under one
  lineFound = false; stopOnLine = true;
  driveMove("TURN ONTO LINE", 3.14159 * WHEEL_TRACK_CM * 150 / 360.0, -1, +1, 6.0);
  stopOnLine = false;
  if (moveFault) return false;
  if (!lineFound) { note("line not found while turning left"); return false; }
  note("on the line -> follow");
  return followAndFinish();
}

// Follow the line; at its end (lost past LINE_END_PART_CM) turn 100 left and drive until touching the wall.
bool followAndFinish() {
  bool ok = followLineEnc(60000);
  if (!ok || moveFault) return false;
  if (endLeftDone) {
    // finish: 45 deg right, then straight until the front sees the wall (forward drives brake at < 8 cm)
    brakeMotors(100); stopMotors(); delay(150);
    note("finish: turn 100 left, drive to the wall");
    turnDegrees(-100);
    if (moveFault) return false;
    delay(150);
    touchMode = true; touched = false;
    driveMove("TO THE WALL", 120, +1, +1, 8.0);          // slow: drives until it is pressing on the wall
    touchMode = false;
    if (touched) { note("wall reached (touching)"); return true; }
    note("no wall within 120 cm");
    return !moveFault;
  }
  return true;
}

// ======== CIRCLES (Competition II): ring between a 66 cm inner circle and a ~205 cm outer wall ========
// Drive counter-clockwise with the OUTER wall on the RIGHT, centre on a ~68 cm radius path.
// Built-in curve (feed-forward) + PD on the right sonar reading. Wheel speeds in cm/s.
const float RING_OUTER_R = 102.5;     // outer wall radius (200-210 cm diameter)
const float RING_INNER_R = 33.0;      // inner circle radius (66 cm)
const float RING_PATH_R = 58.0;       // robot centre path radius: close-ish to the inner wall = shorter lap (3.46 m)
const float RING_WALL_TARGET = RING_OUTER_R - RING_PATH_R - SIDE_SENSOR_CM;   // right sonar -> outer wall (~25 cm)
const float RING_INNER_TARGET = RING_PATH_R - RING_INNER_R - SIDE_SENSOR_CM;  // left sonar -> inner wall (~25.5 cm)
const float RING_SPEED = 40.0;        // cm/s along the path (raise to 45 if it runs smooth)
const float RING_RAMP_S = 1.0;        // 0 -> full speed over this (no wheel slip at the start)
const float RING_TIME_S = 1e9;        // no time stop: runs until BOOTSEL
const float RING_TRACK = 17.0;        // wheel spacing for the curve (rolling, not the spin-calibrated 20.2)
const float RING_KP = 1.2;            // cm/s of wheel-speed difference per cm of distance error
const float RING_KD = 0.6;            // ... per cm/s of distance change
const float RING_MAX_DV = 10.0;       // cap on the correction (cm/s) at 25 cm/s -- scaled with speed
const float RING_OUTER_MIN = 20.0;    // safety net: outer wall closer than this -> full steer away
const float RING_INNER_MIN = 8.0;     // safety net: inner wall closer than this -> full steer out
const float RING_FRONT_SLOW_CM = 15.0;

bool circleRun() {
  note("CIRCLES: path radius " + String(RING_PATH_R, 0) + " cm, hold right wall at " + String(RING_WALL_TARGET, 1) + " cm, " +
       String(RING_SPEED, 0) + " cm/s");
  long lastL = leftCount(), lastR = rightCount();
  unsigned long t0 = millis(), last = millis(), lastPing = 0, lastPrint = 0, lapStart = millis();
  float sL = 0, sR = 0, dist = -1, distF = -1, distRate = 0, heading = 0;   // heading from the wheels (deg, ccw +)
  float inF = -1, offF = 0, offPrev = 0; bool haveOff = false;    // inner-wall reading, combined offset
  int laps = 0; int pingTurn = 0; float frontNear = 999;
  float dvApplied = 0;                                          // steering actually used: ramps smoothly
  while (true) {
    if (BOOTSEL) { restartRequested = true; moveFault = true; break; }
    delay(15);
    long l = leftCount(), r = rightCount(); unsigned long now = millis();
    float dt = max(1UL, now - last) / 1000.0f; last = now;
    float vlm = (l - lastL) / dt / COUNTS_PER_CM, vrm = (r - lastR) / dt / COUNTS_PER_CM * WHEEL_RATIO;
    lastL = l; lastR = r;
    sL += 0.5f * (vlm - sL); sR += 0.5f * (vrm - sR);
    heading += (vrm - vlm) * dt / RING_TRACK * 57.2958f;          // ccw positive
    if (heading >= 360) {
      laps++; heading -= 360;
      note("lap " + String(laps) + ": " + String((now - lapStart) / 1000.0, 2) + " s");
      lapStart = now;
    }
    // sonars in turn: right (outer wall), left (inner wall), front
    if (now - lastPing > 35) {
      lastPing = now;
      int which = pingTurn++ % 3;
      if (which == 0) {
        float d = readDistanceFast(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN);
        if (d > 2 && d < 150) { distF = distF < 0 ? d : distF + 0.5f * (d - distF); dist = d; }
      } else if (which == 1) {
        float d = readDistanceFast(LEFT_TRIG_PIN, LEFT_ECHO_PIN);
        if (d > 2 && d < 150) inF = inF < 0 ? d : inF + 0.5f * (d - inF);
      } else {
        float a = readDistanceFast(FRONT_TRIG_PIN, FRONT_ECHO_PIN);
        frontNear = a > 2 ? a : 999;
      }
      // offset from the middle of the path: + = too far from the OUTER wall (i.e. too close to the inner one)
      float eo = distF > 0 ? distF - RING_WALL_TARGET : 0, ei = inF > 0 ? RING_INNER_TARGET - inF : 0;
      float off = (distF > 0 && inF > 0) ? 0.7f * eo + 0.3f * ei : (distF > 0 ? eo : (inF > 0 ? ei : 0));
      if (distF > 0 || inF > 0) {
        if (!haveOff) { offF = off; offPrev = off; haveOff = true; }
        offPrev = offF;
        offF += 0.5f * (off - offF);
        distRate = 0.7f * distRate + 0.3f * ((offF - offPrev) / 0.035f);
      }
    }
    // feed-forward curve (left turn) + correction from the outer wall
    float tRun = (now - t0) / 1000.0f;
    if (tRun >= RING_TIME_S) break;                              // (disabled)
    static int lastSec = -1;
    if ((int)tRun != lastSec && (int)tRun % 10 == 0 && (int)tRun > 0) {   // laps at 10/20/30 s...
      lastSec = (int)tRun;
      note("at " + String((int)tRun) + " s: " + String(laps + heading / 360.0, 2) + " laps");
    }
    float v = RING_SPEED * min(1.0f, 0.25f + tRun / RING_RAMP_S);
    if (frontNear < RING_FRONT_SLOW_CM) v *= 0.5f;
    float vl = v * (RING_PATH_R - RING_TRACK / 2) / RING_PATH_R;
    float vr = v * (RING_PATH_R + RING_TRACK / 2) / RING_PATH_R;
    float dv = 0;
    float gain = v / 25.0f;                                      // same turning effect at any speed
    float cap = RING_MAX_DV * gain;
    if (haveOff) {                                               // + = too far from the outer wall -> steer right
      dv = constrain((RING_KP * offF + RING_KD * distRate) * gain, -cap, cap);
    }
    // smooth: the steering changes gradually (max ~60 cm/s per second), no jerks from one jumpy reading
    float step = 60.0f * dt;
    dvApplied += constrain(dv - dvApplied, -step, step);
    dv = dvApplied;
    // safety nets: never into a wall, whatever the steering says -- these act immediately
    if (distF > 0 && distF < RING_OUTER_MIN) { dv = -cap; dvApplied = dv; }   // too close to the OUTER wall -> steer in
    if (inF > 0 && inF < RING_INNER_MIN)     { dv = cap;  dvApplied = dv; }   // too close to the INNER wall -> steer out
    if (frontNear < RING_FRONT_SLOW_CM) dv -= 6;                 // something ahead: ease left (away from the wall)
    vl += dv; vr -= dv;
    driveOne(LEFT_INA_PIN, LEFT_INB_PIN, linePwm(0, vl, sL), LEFT_REVERSED);
    driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, linePwm(1, vr, sR), RIGHT_REVERSED);
    if (now - lastPrint > 300) {
      lastPrint = now;
      Serial.print("outer "); Serial.print(distF, 1); Serial.print("  inner "); Serial.print(inF, 1);
      Serial.print("  offset "); Serial.print(offF, 1);
      Serial.print("  dv "); Serial.print(dv, 1); Serial.print("  front "); Serial.print(frontNear, 0);
      Serial.print("  lap "); Serial.print(laps); Serial.print(" + "); Serial.print(heading, 0); Serial.println(" deg");
    }
  }
  brakeMotors(120); stopMotors();
  note("CIRCLES stopped after " + String((millis() - t0) / 1000.0, 1) + " s: " + String(laps) + " laps + " +
       String(heading, 0) + " deg = " + String(laps + heading / 360.0, 2) + " laps");
  return true;
}

// ======== T1 run, square-ups only ========
// Once square to a wall, the side sonars say which wall it is:
//   bottom wall: left -> right wall, right -> left wall (L + R + 2*9.5 = pocket width)
//   left wall:   left sonar -> bottom wall (near), right sonar -> open field (far / none)
//   right wall:  right sonar -> bottom wall (near), left sonar -> open field
// Returns the wall faced (180 bottom, 270 left, 90 right) and sets the pose, or -1 if unclear.
float identifySquareWall(float fsq) {
  float l = sonarMedian(LEFT_TRIG_PIN, LEFT_ECHO_PIN), r = sonarMedian(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN);
  float lc = l > 0 ? l + SIDE_SENSOR_CM : 999, rc = r > 0 ? r + SIDE_SENSOR_CM : 999;
  float fc = fsq + FRONT_SENSOR_CM;
  note("square: front " + String(fsq, 1) + "  left " + String(l, 1) + "  right " + String(r, 1));
  if (lc < 900 && rc < 900 && fabs(lc + rc - FIELD_W) < 12 && fc < 70) {
    poseH = 180; poseY = fc; poseX = rc + (FIELD_W - lc - rc) / 2;   // split any width error evenly
    note("-> facing the BOTTOM wall: x " + String(poseX, 1) + "  y " + String(poseY, 1));
    return 180;
  }
  bool lNear = lc < 65, rNear = rc < 65, lFar = lc > 80, rFar = rc > 80;
  if (lNear && rFar && fc < FIELD_W) {
    poseH = 270; poseX = fc; poseY = lc;
    note("-> facing the LEFT wall: x " + String(poseX, 1) + "  y " + String(poseY, 1));
    return 270;
  }
  if (rNear && lFar && fc < FIELD_W) {
    poseH = 90; poseX = FIELD_W - fc; poseY = rc;
    note("-> facing the RIGHT wall: x " + String(poseX, 1) + "  y " + String(poseY, 1));
    return 90;
  }
  note("-> can't tell which wall this is");
  return -1;
}

// Square up with the pair where we face; if it won't lock on, look +20 / -20.
float squareHere() {
  pairMaxStart = 60;                                   // far walls give patchy readings: try the next wall instead
  float f = squareWithPair();                          // if this wall doesn't work, the caller tries the next one
  pairMaxStart = 150;
  if (moveFault) return -1;
  return f;
}

bool t1SquareRun() {
  const float tx = T1_X - DROP_RIGHT_CM, ty = T1_Y - DROP_FWD_CM;
  Serial.println("\n===== T1: square-ups only =====");
  moveFault = false;
  makeRoom();
  if (moveFault) return false;
  // 1) LOOK AND TURN (no scan): read the front pair; square up only to ONE flat wall at a good
  //    distance (15-45 cm: where square-ups succeed). Otherwise turn 45 ccw and look again.
  //    Second lap accepts 12-60 cm. Position comes only from the readings once squared.
  float wall = -1, fsq = -1;
  const float bandLo[2] = { 15, 12 }, bandHi[2] = { 45, 60 }, maxDiff[2] = { 7, 12 };
  float bestScore = 1e9; int bestLook = -1;                 // fallback: the best wall seen on lap 2
  for (int lap = 0; lap < 2 && wall < 0; lap++) {
    for (int look = 0; look < 8 && wall < 0; look++) {
      if (look > 0 || lap > 0) { turnDegrees(-45); if (moveFault) return false; delay(100); }
      float L, R;
      bool ok = readFrontPair(L, R);
      if (lap == 1 && ok && min(L, R) >= 12 && max(L, R) <= 60 && fabs(L - R) < bestScore) { bestScore = fabs(L - R); bestLook = look; }
      bool good = ok && fabs(L - R) < maxDiff[lap] && min(L, R) >= bandLo[lap] && max(L, R) <= bandHi[lap];
      note("look " + String(lap * 8 + look) + ": L " + String(L, 1) + " R " + String(R, 1) + (good ? " -> square up" : ""));
      if (!good) continue;
      fsq = squareHere();
      if (moveFault) return false;
      if (fsq > 0) wall = identifySquareWall(fsq);
    }
  }
  if (wall < 0 && bestLook >= 0) {
    // nothing passed the checks: go back to the best-looking wall of lap 2 and square up to it anyway
    note("no wall passed the checks -> best one was look " + String(8 + bestLook) + " (diff " + String(bestScore, 1) + ")");
    turnDegrees(-45);                                        // back to lap-2 look 0 ...
    if (moveFault) return false;
    for (int k = 0; k < bestLook; k++) { turnDegrees(-45); if (moveFault) return false; delay(80); }   // ... then to the best look
    delay(150);
    pairMaxStart = 150;
    float f = squareWithPair();
    if (moveFault) return false;
    if (f > 0) { fsq = f; wall = identifySquareWall(fsq); }
  }
  if (wall < 0) { note("no wall could be squared AND identified"); return false; }
  // 3) facing the bottom wall: one calibrated 90 to a side wall (ccw -> right wall, unless too close)
  if (wall == 180) {
    float toRight = FIELD_W - poseX - FRONT_SENSOR_CM;   // pair reading if we face the right wall
    float target = toRight >= 20 ? 90 : 270;
    turnCCW(target - 180);
    if (moveFault) return false;
    delay(150);
    poseH = target; wall = target;
    float L = -1, R = -1;
    bool seen = false;
    for (int k = 0; k < 3 && !seen; k++) {               // a single missed echo must not end the run
      if (readFrontPair(L, R) && fabs(L - R) < 15) seen = true; else delay(100);
    }
    if (seen) {
      float th = atanf(-((L - R) - FRONT_PAIR_OFFSET) / FRONT_PAIR_SPACING) * 57.2958f;
      // the 90 turn from a squared bottom wall is exact; only square again if the side wall is close
      if (fabs(th) > 2.5f && min(L, R) <= 60) { float f = squareWithPair(); if (moveFault) return false; if (f > 0) { L = R = f; } }
      fsq = (L + R) / 2;
    } else {
      // we already know x exactly from the bottom wall and the 90 turn is exact: line up by distance
      note("side wall not seen after the turn -> line up by wheel distance from x " + String(poseX, 1));
      fsq = -1;
    }
    note("turned to the " + String(wall == 90 ? "RIGHT" : "LEFT") + " wall, front " + String(fsq, 1));
  }
  // 4) line up on T1's x by the front-pair distance to this side wall
  float wallDist = wall == 90 ? FIELD_W - tx - FRONT_SENSOR_CM : tx - FRONT_SENSOR_CM;
  float move = fsq > 0 ? fsq - wallDist
                       : (wall == 90 ? tx - poseX : poseX - tx);        // no reading: by distance (facing +x / -x)
  note("line up: front " + String(fsq, 1) + " -> drive " + String(move, 1) + " (target reading " + String(wallDist, 1) + ")");
  if (fabs(move) > 75) { note("SAFETY: line-up drive implausible"); moveFault = true; return false; }
  poseH = wall;
  driveSigned("LINE UP X", move);
  if (moveFault) return false;
  poseX = tx;
  delay(150);
  float b = wall == 90 ? sonarMedian(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN) : sonarMedian(LEFT_TRIG_PIN, LEFT_ECHO_PIN);
  if (b > 0 && b + SIDE_SENSOR_CM > 5 && b + SIDE_SENSOR_CM < 70) poseY = b + SIDE_SENSOR_CM;
  note("y from the bottom wall: " + String(poseY, 1));
  // 5) face straight up, drive to T1
  turnCCW(0 - poseH);
  poseH = 0;
  if (moveFault) return false;
  delay(150);
  float up = ty - poseY;
  note("straight up " + String(up, 1) + " cm");
  if (up < 15 || up > 100) { note("SAFETY: final drive implausible"); moveFault = true; return false; }
  driveSigned("STRAIGHT TO T1", up);
  return !moveFault;
}

// Drive straight `cm` (negative = backwards) and update the pose by odometry.
void driveSigned(const char *label, float cm) {
  if (fabs(cm) < 0.8) return;
  int d = cm > 0 ? +1 : -1;
  driveMove(label, fabs(cm), d, d, STRAIGHT_CRUISE_CMS);
  float moved = d * lastMoveCm;                          // what the encoders actually did
  poseX += moved * sinf(poseH * 0.0174533f);
  poseY += moved * cosf(poseH * 0.0174533f);
  if (wallStopped) { note("  stopped by the front wall check -- run stopped for safety"); moveFault = true; }
}

// "Line up, then go straight" (the method other teams use):
//  1) face the side wall in the direction of T1's line and drive until the FRONT sonar reads the
//     distance that puts the centre on x = T1_X - DROP_RIGHT (live wall measurement, so a rough
//     first fix doesn't matter), 2) read y off the bottom wall with the side sonar that now faces it,
//  3) turn to face straight up the field, 4) drive straight so the drop corner lands on T1.
void goToT1Aligned() {
  const float tx = T1_X - DROP_RIGHT_CM;          // centre x when facing up (drop corner 8 cm right)
  const float ty = T1_Y - DROP_FWD_CM;            // centre y (drop corner 15.5 cm ahead)
  Serial.println("== SQUARE TO A SIDE WALL -> LINE UP X -> TURN UP -> STRAIGHT TO T1 ==");
  {                                               // always square to a side wall (exact heading)
    // face the NEARER side wall (short, precise readings) -- unless it is so close the sonar would be
    // under ~20 cm (unreliable), then face the far one
    bool leftNearer = poseX < FIELD_W / 2;
    float nearRead = (leftNearer ? poseX : FIELD_W - poseX) - FRONT_SENSOR_CM;
    float facing = (leftNearer == (nearRead >= 20)) ? 270 : 90;
    turnCCW(facing - poseH);
    poseH = facing;
    if (moveFault) return;
    delay(150);
    float fsq = squareToSideWall(facing);         // square with the pair only (may switch walls)
    if (moveFault) return;
    if (fsq <= 0) { moveFault = true; return; }   // never drive on an unsquared reading
    poseH = facing;
    float wallDist = facing == 90 ? FIELD_W - tx - FRONT_SENSOR_CM : tx - FRONT_SENSOR_CM;
    float expectF = facing == 90 ? FIELD_W - poseX - FRONT_SENSOR_CM : poseX - FRONT_SENSOR_CM;
    float f = fsq;
    // a successful square-up means the pair saw one flat wall: trust its reading over the rough fit
    bool trustF = f > 0 && (fsq > 0 || fabs(f - expectF) < 25);
    float move = trustF ? f - wallDist
               : (facing == 90 ? tx - poseX : poseX - tx);   // fallback: odometry (negative = backwards)
    note("line up: facing " + String(facing, 0) + ", front " + String(f, 1) + " (expected " + String(expectF, 1) +
         ") -> drive " + String(move, 1));
    if (fabs(move) > 70) { note("SAFETY: line-up drive " + String(move, 1) + " cm is implausible -- stopping"); moveFault = true; return; }
    driveSigned("LINE UP X", move);
    if (moveFault) return;
    delay(150);
    poseX = tx;
    // facing a side wall: one side sonar now points straight at the bottom wall
    bool rightFacesBottom = facing == 90;
    float b = rightFacesBottom ? sonarMedian(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN) : sonarMedian(LEFT_TRIG_PIN, LEFT_ECHO_PIN);
    if (b > 0 && b + SIDE_SENSOR_CM > 5 && b + SIDE_SENSOR_CM < 60) {   // a real reading inside the pocket wins
      note("  y from the bottom wall: " + String(b + SIDE_SENSOR_CM, 1) + " (was " + String(poseY, 1) + ")");
      poseY = b + SIDE_SENSOR_CM;
    }
  }
  turnCCW(0 - poseH);                             // face straight up the field
  poseH = 0;
  if (moveFault) return;
  delay(150);
  note("straight up: " + String(ty - poseY, 1) + " cm from y " + String(poseY, 1));
  if (ty - poseY < 15 || ty - poseY > 95) { note("SAFETY: final drive implausible -- stopping"); moveFault = true; return; }
  driveSigned("STRAIGHT TO T1", ty - poseY);
  if (moveFault) return;
  Serial.println("ARRIVED: drop corner should be on T1");
}

// Distance in cm from one HC-SR04, or -1 if there was no echo (nothing in range).
// The sensors are only ever pinged one at a time, so they never hear each other.
// Echo timed with micros() polling (pulseIn on this core steps in ~50 us = 0.9 cm).
float echoCm(uint8_t trig, uint8_t echo, unsigned long timeoutUs) {
  digitalWrite(trig, LOW);
  delayMicroseconds(2);
  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);
  unsigned long t0 = micros();
  while (!digitalRead(echo)) if (micros() - t0 > 3000) return -1;      // echo pulse never started
  unsigned long rise = micros();
  while (digitalRead(echo)) if (micros() - rise > timeoutUs) return -1; // no echo in range
  return (micros() - rise) / 58.0;
}

float readDistanceCm(uint8_t trig, uint8_t echo) { return echoCm(trig, echo, 25000); }   // ~4 m

float readDistanceFast(uint8_t trig, uint8_t echo) { return echoCm(trig, echo, 12000); }   // ~2 m

float leftCm()  { return readDistanceCm(LEFT_TRIG_PIN,  LEFT_ECHO_PIN); }
float frontCm() { return readDistanceCm(FRONT_TRIG_PIN, FRONT_ECHO_PIN); }
float rightCm() { return readDistanceCm(RIGHT_TRIG_PIN, RIGHT_ECHO_PIN); }

// Median of three readings of the wall-side sensor throws away the odd bad echo. 999 = no echo.
float sideCm() { return WALL_SIDE > 0 ? rightCm() : leftCm(); }
float wallDistanceCm() {
  float a = sideCm(); delay(10);
  float b = sideCm(); delay(10);
  float c = sideCm();
  if (a < 0) a = 999;
  if (b < 0) b = 999;
  if (c < 0) c = 999;
  return max(min(a, b), min(max(a, b), c));
}

void runFor(const char *label, int left, int right, int ms) {
  Serial.println(label);
  setMotors(left, right);
  delay(ms);
  stopMotors();
  delay(800);
}

void motorTest() {
  runFor("Left forward",  200, 0, 2000);
  runFor("Left reverse", -200, 0, 2000);
  runFor("Right forward",  0, 200, 2000);
  runFor("Right reverse",  0, -200, 2000);
  runFor("Both forward", 200, 200, 2000);
  runFor("Spin left",   -180, 180, 1500);
  runFor("Spin right",   180, -180, 1500);
}

void printSensors() {
  Serial.print("left: ");
  Serial.print(leftOnBlack() ? "BLACK" : "white");
  Serial.print("   right: ");
  Serial.print(rightOnBlack() ? "BLACK" : "white");
  const char *names[3] = {"   left sonar: ", "   front: ", "   right: "};
  float d[3];
  d[0] = leftCm();  delay(30);
  d[1] = frontCm(); delay(30);
  d[2] = rightCm();
  for (int i = 0; i < 3; i++) {
    Serial.print(names[i]);
    if (d[i] < 0) Serial.print("no echo");
    else { Serial.print(d[i], 1); Serial.print(" cm"); }
  }
  Serial.println();
  delay(150);
}

void followLine() {
  bool l = leftOnBlack();
  bool r = rightOnBlack();
  digitalWrite(LED_BUILTIN, l || r);       // LED on = a sensor sees the tape

  if (l && r) {
    // Both on black: mid-corner. Keep pivoting the way we were turning.
    if (lastTurn < 0)      setMotors(-PIVOT_BACK, TURN_SPEED);
    else if (lastTurn > 0) setMotors(TURN_SPEED, -PIVOT_BACK);
    else                   setMotors(BASE_SPEED, BASE_SPEED);
    return;
  }

  if ((l || r) && onStraight && BRAKE_MS > 0) {
    brakeMotors(BRAKE_MS);                 // corner coming in fast: shed speed first
  }
  onStraight = !(l || r);

  if (l) {
    setMotors(-PIVOT_BACK, TURN_SPEED);    // tape drifted left -> pivot left
    lastTurn = -1;
  } else if (r) {
    setMotors(TURN_SPEED, -PIVOT_BACK);    // tape drifted right -> pivot right
    lastTurn = 1;
  } else {
    setMotors(BASE_SPEED, BASE_SPEED);     // tape is between the sensors
  }
}

// Keep WALL_TARGET_CM from the wall: too far -> steer toward it, too close -> away.
// Steering = KP x (how far off) + KD x (how fast it is getting further off).
// The KD part eases off before it reaches the target, so it doesn't overshoot.
float wallFiltered = -1;          // smoothed distance; -1 = no wall seen yet
unsigned long wallLastMs = 0;

void followWall() {
  float d = wallDistanceCm();
  delay(10);
  float ahead = frontCm();                 // -1 = nothing ahead
  int left, right;
  if (ahead > 0 && ahead < FRONT_TURN_CM) {
    // Wall ahead (inside corner): pivot on the spot away from the side wall.
    left  = WALL_SIDE > 0 ? -FRONT_PIVOT : FRONT_PIVOT;
    right = -left;
    wallFiltered = -1;
    digitalWrite(LED_BUILTIN, HIGH);
  } else if (d > WALL_LOST_CM) {
    // No wall in range (gap or outside corner): slow, wide curve toward the wall side.
    left  = WALL_SIDE > 0 ? WALL_SEARCH_OUTER : WALL_SEARCH_INNER;
    right = WALL_SIDE > 0 ? WALL_SEARCH_INNER : WALL_SEARCH_OUTER;
    wallFiltered = -1;                     // start fresh when the wall comes back
    digitalWrite(LED_BUILTIN, HIGH);       // LED on = no wall
  } else {
    unsigned long now = millis();
    float rate = 0;                        // cm/s, + = moving away from the wall
    if (wallFiltered < 0) {
      wallFiltered = d;
    } else {
      float prev = wallFiltered;
      wallFiltered += WALL_SMOOTH * (d - wallFiltered);
      float dt = (now - wallLastMs) / 1000.0f;
      if (dt > 0) rate = (wallFiltered - prev) / dt;
    }
    wallLastMs = now;

    float error = wallFiltered - WALL_TARGET_CM;   // + = too far from the wall
    if (fabs(error) < WALL_DEADBAND_CM) error = 0;
    float u = WALL_KP * error + WALL_KD * rate;
    int steer = constrain((int)u, -WALL_STEER_MAX, WALL_STEER_MAX) * WALL_SIDE;
    left  = max(WALL_BASE + steer, WALL_MIN_WHEEL);   // steer > 0 turns right
    right = max(WALL_BASE - steer, WALL_MIN_WHEEL);
    digitalWrite(LED_BUILTIN, LOW);
  }
  setMotors(left, right);

  // Live readout for the Serial Monitor (USB + battery together is safe with the optos).
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 250) {
    lastPrint = millis();
    Serial.print("wall ");
    if (d >= 999) Serial.print("no echo"); else { Serial.print(d, 1); Serial.print(" cm"); }
    Serial.print("   front ");
    if (ahead < 0) Serial.print("no echo"); else { Serial.print(ahead, 1); Serial.print(" cm"); }
    Serial.print("   left ");
    Serial.print(left);
    Serial.print("   right ");
    Serial.println(right);
  }
}

// Blink the LED n times (1 = slow, 2 = medium, 3 = fast).
void blinkMode(int n) {
  for (int i = 0; i < n; i++) {
    digitalWrite(LED_BUILTIN, HIGH);
    delay(150);
    digitalWrite(LED_BUILTIN, LOW);
    delay(150);
  }
}

// BOOTSEL taps: count presses that come within 1 s of each other.
int countTaps() {
  int n = 0;
  while (true) {
    while (BOOTSEL) delay(5);                   // wait for release
    n++;
    unsigned long t = millis();
    while (!BOOTSEL && millis() - t < 1000) delay(5);
    if (!BOOTSEL) return n;                     // no further tap within 1 s
  }
}

const char *modeName(int m) {
  return m == MODE_FOLLOW ? "LINE FOLLOWING" : m == MODE_WALL ? "WALL FOLLOWING" :
         m == MODE_STRAIGHT ? "1 m STRAIGHT" : m == MODE_TURN360 ? "TURN 360" : m == MODE_TURN90 ? "TURN 90" : m == MODE_T1 ? "LOCALISE + T1" :
         m == MODE_SENSORS ? "SENSORS" : "IDLE";
}

void checkTaps() {
  if (!BOOTSEL) return;
  brakeMotors(100);
  stopMotors();
  int n = countTaps();
  int next = n == 1 ? MODE_T1 : n == 2 ? MODE_WALL : n == 3 ? MODE_STRAIGHT : n == 4 ? MODE_TURN360 :
             n == 5 ? MODE_TURN90 : MODE_FOLLOW;
  Serial.print(n); Serial.print(" tap(s) -> "); Serial.println(modeName(next));
  delay(150);
  blinkMode(n);                                 // blink the count back
  delay(1200);                                  // hands off
  wallFiltered = -1;
  lastTurn = 0; onStraight = true;
  runMode = next;
}

void setup() {
  Serial.begin(115200);
  LittleFS.begin();
  dropServo.attach(DROP_SERVO_PIN, 500, 2500);   // SG90 full range (default 1000-2000 us is only ~90 deg)
  dropServo.write(DROP_CLOSED_DEG);  // hold the item
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT);
  pinMode(LEFT_INB_PIN, OUTPUT);
  pinMode(RIGHT_INA_PIN, OUTPUT);
  pinMode(RIGHT_INB_PIN, OUTPUT);
  pinMode(LEFT_TRIG_PIN, OUTPUT);
  pinMode(LEFT_ECHO_PIN, INPUT);
  pinMode(FRONT_TRIG_PIN, OUTPUT);
  pinMode(FRONT_ECHO_PIN, INPUT);
  pinMode(FRONT2_TRIG_PIN, OUTPUT);
  pinMode(FRONT2_ECHO_PIN, INPUT);
  pinMode(RIGHT_TRIG_PIN, OUTPUT);
  pinMode(RIGHT_ECHO_PIN, INPUT);
  pinMode(LEFT_IR_PIN, INPUT);
  pinMode(RIGHT_IR_PIN, INPUT);
  pinMode(L_ENC_A, INPUT_PULLUP); pinMode(L_ENC_B, INPUT_PULLUP);
  pinMode(R_ENC_A, INPUT_PULLUP); pinMode(R_ENC_B, INPUT_PULLUP);
  leftEncState  = (digitalRead(L_ENC_A) << 1) | digitalRead(L_ENC_B);
  rightEncState = (digitalRead(R_ENC_A) << 1) | digitalRead(R_ENC_B);
  attachInterrupt(digitalPinToInterrupt(L_ENC_A), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(L_ENC_B), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_ENC_A), rightEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_ENC_B), rightEdge, CHANGE);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
  applySpeedMode();
  stopMotors();

  // Time to put the robot down: 5 s of blinking, then the 1 m straight drive.
  for (int i = 0; i < 5; i++) {
    digitalWrite(LED_BUILTIN, HIGH);
    delay(150);
    digitalWrite(LED_BUILTIN, LOW);
    delay(150);
  }
  Serial.println("Robot ready. Taps: 1 = line, 2 = wall, 3 = 1 m straight, 4 = turn 360, 5 = turn 90");
}

void loop() {
  serialCommands();
  if (startT1) { startT1 = false; runMode = MODE_T1; }
  if (startFollow) {
    startFollow = false; moveFault = false; restartRequested = false;
    runBuf = ""; runStartMs = millis(); note("---- follow test (on the line) ----");
    followAndFinish(); stopMotors(); runStartMs = 0; saveRun();
  }
  if (startLine) {
    startLine = false; moveFault = false; restartRequested = false;
    runBuf = ""; runStartMs = millis(); note("---- line test ----");
    lineFromT1(); stopMotors(); runStartMs = 0; saveRun();
  }
  checkTaps();
  if (runMode == MODE_T1) {
    unsigned long t0 = millis();
    restartRequested = false;
    static int runNo = 0;
    runNo++;
    runBuf = "";
    note("---- run " + String(runNo) + " since power-up (" + String(millis() / 1000) + " s) ----");
    runStartMs = millis();
    bool ok = circleRun();                      // THIS SKETCH: circles instead of the T1 course (no drop, no line)
    stopMotors();
    note(moveFault ? (restartRequested ? "ABORTED by BOOTSEL" : "ABORTED: fault") : (ok ? "finished" : "localise FAILED"));
    note("took " + String((millis() - t0) / 1000.0, 1) + " s");
    runStartMs = 0;
    saveRun();
    Serial.print("T1 run took "); Serial.print((millis() - t0) / 1000.0, 1); Serial.println(" s");
    runMode = MODE_IDLE;
    if (restartRequested) {                     // BOOTSEL pressed mid-run: restart it
      while (BOOTSEL) delay(5);
      Serial.println("RESTART requested");
      blinkMode(1);
      delay(1500);
      runMode = MODE_T1;
      return;
    }
    Serial.println("Waiting. Taps: 1 = localise + T1, 2 = wall, 3 = 1 m straight, 4 = turn 360, 5 = turn 90, 6 = line");
  } else if (runMode == MODE_CCW360) {
    for (int k = 1; k <= 3 && !BOOTSEL; k++) {
      Serial.print("-- full 360 COUNTER-clockwise "); Serial.print(k); Serial.println(" of 3 --");
      turnDegrees(-360);
      delay(2500);                              // pause: check it against the tape
    }
    runMode = MODE_IDLE;
  } else if (runMode == MODE_BOTH_SQUARES) {
    for (int pass = 0; pass < 2 && !BOOTSEL; pass++) {
      int dir = pass == 0 ? 1 : -1;
      for (int k = 1; k <= 4 && !BOOTSEL; k++) {
        Serial.print("-- 90 deg turn "); Serial.print(k); Serial.print(" of 4 ");
        Serial.println(dir > 0 ? "(clockwise) --" : "(COUNTER-clockwise) --");
        turnDegrees(90 * dir);
        delay(1500);
      }
      if (pass == 0) { Serial.println("== pause, then counter-clockwise =="); delay(3000); }
    }
    runMode = MODE_IDLE;
  } else if (runMode == MODE_SQUARE || runMode == MODE_SQUARE_CCW) {
    int dir = runMode == MODE_SQUARE ? 1 : -1;
    for (int k = 1; k <= 4 && !BOOTSEL; k++) {
      Serial.print("-- 90 deg turn "); Serial.print(k); Serial.print(" of 4 ");
      Serial.println(dir > 0 ? "(clockwise) --" : "(COUNTER-clockwise) --");
      turnDegrees(90 * dir);
      delay(1500);                              // pause: look at it after each quarter
    }
    runMode = MODE_IDLE;
    Serial.println("Waiting. Taps: 1 = line, 2 = wall, 3 = 1 m straight, 4 = turn 360, 5 = turn 90");
  } else if (runMode == MODE_STRAIGHT || runMode == MODE_TURN360 || runMode == MODE_TURN90) {
    if (runMode == MODE_STRAIGHT) driveStraight();
    else turnDegrees(runMode == MODE_TURN360 ? 360 : 90);
    runMode = MODE_IDLE;
    Serial.println("Waiting. Taps: 1 = line, 2 = wall, 3 = 1 m straight, 4 = turn 360, 5 = turn 90");
  } else if (runMode == MODE_FOLLOW) {
    followLine();
  } else if (runMode == MODE_WALL) {
    followWall();
  } else if (runMode == MODE_SENSORS) {
    printSensors();
  } else if (runMode == MODE_MOTOR_TEST) {
    motorTest();
  } else {
    stopMotors();
    digitalWrite(LED_BUILTIN, (millis() / 1000) % 2);   // slow blink = waiting
    delay(10);
  }
}
