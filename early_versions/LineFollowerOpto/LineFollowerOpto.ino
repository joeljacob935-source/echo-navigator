/*
 * Two-motor line follower -- Raspberry Pi Pico H + 2x 4N25 + L298N (HW-095)
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 * Wiring: hardware/wiring_pages/line_follower_opto_version.html
 *
 *   GP15 -> 220R -> opto 1 -> L298N ENA -> OUT1/OUT2 -> RIGHT motor
 *   GP14 -> 220R -> opto 2 -> L298N ENB -> OUT3/OUT4 -> LEFT motor
 *   Opto pin 5 (collector) -> L298N 5V, opto pin 4 (emitter) -> ENx and 10k to driver GND
 *   IN1, IN3 -> L298N 5V      IN2, IN4 -> driver GND      (both motors forward only)
 *   Take the ENA and ENB jumper caps OFF. Keep the 5V-EN cap on.
 *
 *   Left IR  OUT -> GP6     Right IR OUT -> GP2     IR VCC -> Pico 3V3, GND -> Pico GND
 *
 * The optos are wired as emitter followers, so they do NOT invert:
 *   GPIO HIGH -> LED on -> transistor on -> ENx HIGH -> motor runs
 * PWM on the GPIO = speed.
 *
 * Pick what the sketch does with MODE, then open Serial Monitor at 115200 baud.
 */

const int MODE_MOTOR_TEST = 0;   // left wheel, right wheel, both, ramp -- wheels in the air!
const int MODE_SENSORS    = 1;   // motors off, prints what each IR sensor sees
const int MODE_FOLLOW     = 2;   // follow the black tape
const int MODE = MODE_MOTOR_TEST;

const uint8_t RIGHT_EN_PIN = 15;  // GP15 -> opto 1 -> ENA
const uint8_t LEFT_EN_PIN  = 14;  // GP14 -> opto 2 -> ENB
const uint8_t LEFT_IR_PIN  = 6;   // GP6
const uint8_t RIGHT_IR_PIN = 2;   // GP2

// Most TCRT5000 modules output HIGH over black. If MODE_SENSORS shows the
// opposite for your modules, change this to LOW.
const int BLACK = HIGH;

// The 4N25 switches slowly, so keep PWM slow too.
const uint32_t PWM_FREQ = 500;
const int PWM_MAX = 255;

// Tune these on the floor. Too slow and the motors just hum.
const int BASE_SPEED = 140;
const int TURN_SPEED = 170;

// speed: 0 (stop) .. 255 (full forward)
void setMotors(int left, int right) {
  analogWrite(LEFT_EN_PIN,  constrain(left,  0, PWM_MAX));
  analogWrite(RIGHT_EN_PIN, constrain(right, 0, PWM_MAX));
}

void stopMotors() {
  setMotors(0, 0);
}

bool leftOnBlack()  { return digitalRead(LEFT_IR_PIN)  == BLACK; }
bool rightOnBlack() { return digitalRead(RIGHT_IR_PIN) == BLACK; }

void motorTest() {
  Serial.println("Left wheel only");
  setMotors(200, 0);
  delay(2000);
  stopMotors();
  delay(1000);

  Serial.println("Right wheel only");
  setMotors(0, 200);
  delay(2000);
  stopMotors();
  delay(1000);

  Serial.println("Both wheels");
  setMotors(200, 200);
  delay(2000);
  stopMotors();
  delay(1000);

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

  if (!l && !r) {
    setMotors(BASE_SPEED, BASE_SPEED);   // tape is between the sensors
  } else if (l && !r) {
    setMotors(0, TURN_SPEED);            // tape drifted left -> turn left
  } else if (!l && r) {
    setMotors(TURN_SPEED, 0);            // tape drifted right -> turn right
  } else {
    stopMotors();                        // both on black: crossing or end of line
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_EN_PIN, OUTPUT);
  pinMode(RIGHT_EN_PIN, OUTPUT);
  pinMode(LEFT_IR_PIN, INPUT);
  pinMode(RIGHT_IR_PIN, INPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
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
}

void loop() {
  if (MODE == MODE_MOTOR_TEST) {
    motorTest();
  } else if (MODE == MODE_SENSORS) {
    printSensors();
  } else {
    followLine();
  }
}
