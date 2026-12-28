/*
 * EncoderTest -- JGB37-520 Hall encoders on the two-breadboard robot.
 *   Left  encoder: A -> GP10, B -> GP11      Right encoder: A -> GP14, B -> GP15
 *   Encoder VCC -> 3V3, GND -> Pico GND (board 2 bottom rails)
 *
 * Full quadrature decoding (every edge of A and B), so counts go up one way and
 * down the other. Prints both counts 5 times a second.
 * Turn each wheel FORWARD by hand: its count should go UP. If it goes down,
 * flip that wheel's *_SIGN below.
 * Send "r" in the Serial Monitor to reset both counts to 0.
 */

const uint8_t L_A = 10, L_B = 11;
const uint8_t R_A = 15, R_B = 14;   // right C1 -> j20 GP15, C2 -> j19 GP14 
const int L_SIGN = 1;    // flip to -1 if the left count goes down when rolling forward
const int R_SIGN = -1;   // right raw count goes DOWN going forward (checked 27 Nov, after the OUT3/OUT4 swap)

volatile long leftCount = 0, rightCount = 0;
volatile uint8_t leftState = 0, rightState = 0;

// Quadrature table: [old state][new state] -> -1, 0 or +1
const int8_t QDEC[4][4] = {
  { 0, +1, -1,  0},
  {-1,  0,  0, +1},
  {+1,  0,  0, -1},
  { 0, -1, +1,  0},
};

void leftEdge() {
  uint8_t s = (digitalRead(L_A) << 1) | digitalRead(L_B);
  leftCount += QDEC[leftState][s];
  leftState = s;
}

void rightEdge() {
  uint8_t s = (digitalRead(R_A) << 1) | digitalRead(R_B);
  rightCount += QDEC[rightState][s];
  rightState = s;
}

void setup() {
  Serial.begin(115200);
  pinMode(L_A, INPUT_PULLUP); pinMode(L_B, INPUT_PULLUP);
  pinMode(R_A, INPUT_PULLUP); pinMode(R_B, INPUT_PULLUP);
  leftState  = (digitalRead(L_A) << 1) | digitalRead(L_B);
  rightState = (digitalRead(R_A) << 1) | digitalRead(R_B);
  attachInterrupt(digitalPinToInterrupt(L_A), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(L_B), leftEdge,  CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_A), rightEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(R_B), rightEdge, CHANGE);
}

void loop() {
  if (Serial.available()) {
    if (Serial.read() == 'r') { noInterrupts(); leftCount = rightCount = 0; interrupts(); }
  }
  noInterrupts();
  long l = leftCount, r = rightCount;
  interrupts();
  Serial.print("left ");
  Serial.print(l * L_SIGN);
  Serial.print("   right ");
  Serial.println(r * R_SIGN);
  delay(200);
}
