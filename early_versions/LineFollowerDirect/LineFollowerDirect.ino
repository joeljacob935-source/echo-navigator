/*
 * Two-motor line follower -- Raspberry Pi Pico H + L298N (HW-095), no optocouplers
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 * Wiring: hardware/wiring_pages/radar_breadboard_wiring.html
 *   (the old optocoupler version is LineFollowerOpto + line_follower_opto_version.html)
 *
 *   GP21 -> ENA, GP20 -> IN1, GP19 -> IN2  -> OUT1/OUT2 -> LEFT motor
 *   GP18 -> IN3, GP17 -> IN4, GP16 -> ENB  -> OUT3/OUT4 -> RIGHT motor
 *   Pico GND (pin 23) -> L298N GND   (shared ground -- required)
 *   3 x 1.5 V cell pack: + -> Pico VSYS (a2), - -> Pico GND (a3). Switch it off whenever USB is plugged in.
 *   Leave the L298N 5V screw unconnected.
 *   Take the ENA and ENB jumper caps OFF. Keep the 5V-EN cap on.
 *
 *   Left IR  OUT -> GP6     Right IR OUT -> GP2     IR VCC -> Pico 3V3, GND -> GND
 *
 * Pick what the sketch does with MODE, then open Serial Monitor at 115200 baud.
 */

const int MODE_MOTOR_TEST = 0;   // each wheel forward and reverse -- wheels in the air!
const int MODE_SENSORS    = 1;   // motors off, prints what each IR sensor sees
const int MODE_FOLLOW     = 2;   // follow the black tape
const int MODE = MODE_FOLLOW;

const uint8_t LEFT_EN_PIN   = 21;  // ENA  -> OUT1/OUT2
const uint8_t LEFT_INA_PIN  = 20;  // IN1
const uint8_t LEFT_INB_PIN  = 19;  // IN2
const uint8_t RIGHT_INA_PIN = 18;  // IN3  -> OUT3/OUT4
const uint8_t RIGHT_INB_PIN = 17;  // IN4
const uint8_t RIGHT_EN_PIN  = 16;  // ENB
const uint8_t LEFT_IR_PIN   = 6;   // GP6
const uint8_t RIGHT_IR_PIN  = 2;   // GP2

// If a wheel turns backwards when it should go forward, flip its flag here
// instead of swapping the motor wires.
// Both motors are mounted mirrored on this chassis, so both are flipped.
const bool LEFT_REVERSED  = true;
const bool RIGHT_REVERSED = true;

// Most TCRT5000 modules output HIGH over black. If MODE_SENSORS shows the
// opposite for your modules, change this to LOW.
const int BLACK = HIGH;

const uint32_t PWM_FREQ = 2000;
const int PWM_MAX = 255;

// Speed modes, switched with the BOOTSEL button (slow -> medium -> fast -> slow).
// Too slow and the motors just hum (that whine = stalled).
//   base  = both wheels on a straight
//   turn  = outer wheel in a turn
//   pivot = how fast the inner wheel reverses in a turn
//   brake = ms of hard braking when a turn starts after a straight, to kill
//           the extra momentum of the faster modes before pivoting
// Every mode turns like slow mode (200 / 190: nearly a spin on the spot);
// only the straights get faster.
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
// This makes turns a bit choppy, but it is what gets the robot round hairpins.
const int KICK_MS = 40;
int lastLeft = 0;
int lastRight = 0;

// Which way the robot last turned. When both sensors land on black (a sharp
// corner), it keeps turning that way. The track is a loop, so it never stops.
int lastTurn = 0;                 // -1 = left, 1 = right, 0 = none yet
bool onStraight = true;           // true while both sensors see white


// speed: -255 (full reverse) .. 0 (stop) .. 255 (full forward)
void driveOne(uint8_t enPin, uint8_t inA, uint8_t inB, int speed, bool reversed) {
  if (reversed) speed = -speed;
  speed = constrain(speed, -PWM_MAX, PWM_MAX);
  if (speed >= 0) {
    digitalWrite(inA, HIGH);
    digitalWrite(inB, LOW);
  } else {
    digitalWrite(inA, LOW);
    digitalWrite(inB, HIGH);
  }
  analogWrite(enPin, abs(speed));
}

// true if the wheel is going from stopped (or the other direction) to moving
bool needsKick(int last, int next) {
  return next != 0 && (last == 0 || (last > 0) != (next > 0));
}

void setMotors(int left, int right) {
  bool kickL = needsKick(lastLeft, left);
  bool kickR = needsKick(lastRight, right);
  if (kickL || kickR) {
    driveOne(LEFT_EN_PIN,  LEFT_INA_PIN,  LEFT_INB_PIN,
             kickL ? (left > 0 ? PWM_MAX : -PWM_MAX) : left, LEFT_REVERSED);
    driveOne(RIGHT_EN_PIN, RIGHT_INA_PIN, RIGHT_INB_PIN,
             kickR ? (right > 0 ? PWM_MAX : -PWM_MAX) : right, RIGHT_REVERSED);
    delay(KICK_MS);
  }
  driveOne(LEFT_EN_PIN,  LEFT_INA_PIN,  LEFT_INB_PIN,  left,  LEFT_REVERSED);
  driveOne(RIGHT_EN_PIN, RIGHT_INA_PIN, RIGHT_INB_PIN, right, RIGHT_REVERSED);
  lastLeft = left;
  lastRight = right;
}

void stopMotors() {
  setMotors(0, 0);   // EN = 0 -> both motors coast
}

// Active brake: both inputs of each motor at the same level with EN on shorts
// the motor, which stops it much faster than coasting.
void brakeMotors(int ms) {
  digitalWrite(LEFT_INA_PIN, LOW);
  digitalWrite(LEFT_INB_PIN, LOW);
  digitalWrite(RIGHT_INA_PIN, LOW);
  digitalWrite(RIGHT_INB_PIN, LOW);
  analogWrite(LEFT_EN_PIN, PWM_MAX);
  analogWrite(RIGHT_EN_PIN, PWM_MAX);
  delay(ms);
  lastLeft = 0;      // wheels are stopped, so the next move gets its kick
  lastRight = 0;
}

bool leftOnBlack()  { return digitalRead(LEFT_IR_PIN)  == BLACK; }
bool rightOnBlack() { return digitalRead(RIGHT_IR_PIN) == BLACK; }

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

  Serial.println("Ramp up both");
  for (int s = 0; s <= 255; s += 15) {
    Serial.println(s);
    setMotors(s, s);
    delay(300);
  }
  stopMotors();
  delay(2000);
}

void printSensors() {
  Serial.print("left: ");
  Serial.print(leftOnBlack() ? "BLACK" : "white");
  Serial.print("   right: ");
  Serial.println(rightOnBlack() ? "BLACK" : "white");
  delay(200);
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

// Blink the LED n times (1 = slow, 2 = medium, 3 = fast).
void blinkMode(int n) {
  for (int i = 0; i < n; i++) {
    digitalWrite(LED_BUILTIN, HIGH);
    delay(150);
    digitalWrite(LED_BUILTIN, LOW);
    delay(150);
  }
}

// BOOTSEL pressed -> stop, switch to the next speed mode, blink it, carry on.
bool bootselWasDown = false;
unsigned long lastPressMs = 0;

void checkSpeedButton() {
  bool down = BOOTSEL;
  if (down && !bootselWasDown && millis() - lastPressMs > 300) {
    lastPressMs = millis();
    speedMode = (speedMode + 1) % SPEED_MODE_COUNT;
    applySpeedMode();
    stopMotors();
    Serial.print("Speed mode: ");
    Serial.println(SPEED_MODES[speedMode].name);
    delay(300);
    blinkMode(speedMode + 1);
    delay(300);
  }
  bootselWasDown = down;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(RIGHT_EN_PIN, OUTPUT);
  pinMode(RIGHT_INA_PIN, OUTPUT);
  pinMode(RIGHT_INB_PIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT);
  pinMode(LEFT_INB_PIN, OUTPUT);
  pinMode(LEFT_EN_PIN, OUTPUT);
  pinMode(LEFT_IR_PIN, INPUT);
  pinMode(RIGHT_IR_PIN, INPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
  applySpeedMode();
  stopMotors();

  // Time to put the robot down on the line.
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_BUILTIN, HIGH);
    delay(500);
    digitalWrite(LED_BUILTIN, LOW);
    delay(500);
  }
  Serial.print("Line follower, mode ");
  Serial.println(MODE);
  delay(300);
  blinkMode(speedMode + 1);                // show the starting speed mode
}

void loop() {
  if (MODE == MODE_MOTOR_TEST) {
    motorTest();
  } else if (MODE == MODE_SENSORS) {
    printSensors();
  } else {
    checkSpeedButton();
    followLine();
  }
}
