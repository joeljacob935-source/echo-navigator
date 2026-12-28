/*
 * SlowRun -- both motors forward slowly, forever. For checking power/wiring:
 * the moment the supply is good, the wheels turn. Prints encoder counts and
 * re-kicks the motors every 3 s in case they were stalled.
 *   GP21/20 -> IN1/IN2 (left)   GP19/18 -> IN3/IN4 (right)
 *   Encoders: left GP10/11 (C1/C2), right GP15/GP14 (C1/C2)
 */
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;
const int SLOW = 140;          // out of 255
const uint8_t L_A = 10, L_B = 11;
const uint8_t R_A = 15, R_B = 14;   // right C1 -> j20 (GP15), C2 -> GP14 (new cable)

volatile long leftRaw = 0, rightRaw = 0;
volatile uint8_t ls = 0, rs = 0;
volatile long rA = 0, rB = 0;   // raw edges on R_A (C1) and R_B (C2)
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge()  { uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B); leftRaw  += QDEC[ls][s]; ls = s; }
void rightEdge() { uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B); if ((s ^ rs) & 2) rA++; if ((s ^ rs) & 1) rB++; rightRaw += QDEC[rs][s]; rs = s; }

void driveOne(uint8_t a, uint8_t b, int speed, bool rev) {
  if (rev) speed = -speed;
  if (speed >= 0) { analogWrite(a, speed); analogWrite(b, 0); }
  else            { analogWrite(a, 0);     analogWrite(b, -speed); }
}
void setMotors(int l, int r) {
  driveOne(LEFT_INA_PIN, LEFT_INB_PIN, l, LEFT_REVERSED);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, r, RIGHT_REVERSED);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT);
  pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500);
  analogWriteRange(255);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP);
  pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  ls = (digitalRead(L_A) << 1) | digitalRead(L_B);
  rs = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(L_B), leftEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
  digitalWrite(LED_BUILTIN, HIGH);
}

void loop() {
  setMotors(255, 255);      // kick past the stall
  delay(60);
  setMotors(SLOW, SLOW);
  for (int i = 0; i < 6; i++) {
    noInterrupts(); long l = leftRaw, r = -rightRaw; interrupts();
    Serial.print("running at "); Serial.print(SLOW);
    Serial.print("   left "); Serial.print(l);
    Serial.print("   right "); Serial.print(r);
    Serial.print("   [GP15 C1 pulses "); Serial.print(rA);
    Serial.print("  GP14 C2 pulses "); Serial.print(rB); Serial.println("]");
    delay(500);
  }
}
