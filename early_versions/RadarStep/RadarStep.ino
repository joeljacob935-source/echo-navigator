/*
 * Radar, one-direction step scan -- Pico H + 4N25 optos + L298N + HC-SR04
 *
 * Works with opto #2 (GP14 -> IN2) not switching: IN2 just sits HIGH via
 * its pull-up, so the motor is controlled from IN1 alone:
 *   IN1 LOW  + IN2 HIGH -> motor turns
 *   IN1 HIGH + IN2 HIGH -> motor brakes
 * Opto #1 inverts, so GP15 HIGH -> IN1 LOW -> turn.
 *
 * The head moves in small kicks: kick, brake, settle, ping, repeat, until
 * one full turn (stepsPerRev kicks) is done, then it stops so the wires
 * don't keep winding. Each scan winds them one turn -- untwist by hand
 * between scans.
 *
 * Serial 115200. Output: "angle,distance_cm" (-1 = nothing in range).
 *   r      run another 360° scan
 *   + / -  stepsPerRev +1 / -1 (scan stops short -> +, goes past -> -)
 *   > / <  kick length +5 / -5 ms (bigger / smaller steps)
 *   x      stop now
 */

const uint8_t IN1_PIN  = 15;   // GP15 -> opto 1 -> L298N IN1
const uint8_t IN2_PIN  = 14;   // GP14 -> opto 2 -> IN2 (held LOW -> IN2 HIGH)
const uint8_t TRIG_PIN = 2;    // GP2  -> HC-SR04 TRIG
const uint8_t ECHO_PIN = 3;    // GP3  <- divided ECHO

int stepsPerRev = 36;              // kicks per full turn (~10° each) -- tune
int kickMs = 20;                   // motor-on time per kick -- tune
const int SETTLE_MS = 80;          // let the head stop wobbling before pinging
const unsigned long ECHO_TIMEOUT_US = 25000;   // ~4 m

bool scanning = false;
int step = 0;

void motorOn()    { digitalWrite(IN1_PIN, HIGH); }   // IN1 LOW  -> turn
void motorBrake() { digitalWrite(IN1_PIN, LOW);  }   // IN1 HIGH -> brake

float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long us = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return -1;
  return us * 0.0343f / 2.0f;
}

void printSettings() {
  Serial.print("# stepsPerRev="); Serial.print(stepsPerRev);
  Serial.print(" kickMs=");       Serial.println(kickMs);
}

void startScan() {
  step = 0;
  scanning = true;
  Serial.println("# scan start");
  printSettings();
}

void handleSerial() {
  while (Serial.available()) {
    switch (Serial.read()) {
      case 'r': startScan(); break;
      case 'x': scanning = false; motorBrake(); Serial.println("# stopped"); break;
      case '+': stepsPerRev++; printSettings(); break;
      case '-': if (stepsPerRev > 4) stepsPerRev--; printSettings(); break;
      case '>': kickMs += 5; printSettings(); break;
      case '<': if (kickMs > 5) kickMs -= 5; printSettings(); break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(IN2_PIN, LOW);   // opto 2 off -> IN2 HIGH (matches its stuck state)
  motorBrake();
  delay(3000);                  // time to step back
  startScan();
}

void loop() {
  handleSerial();
  if (!scanning) { digitalWrite(LED_BUILTIN, LOW); return; }
  digitalWrite(LED_BUILTIN, HIGH);

  // ping at the current heading, then kick to the next one
  float angle = step * 360.0f / stepsPerRev;
  float d = readDistanceCm();
  Serial.print(angle, 0);
  Serial.print(',');
  Serial.println(d, 1);

  if (step >= stepsPerRev) {
    scanning = false;
    motorBrake();
    Serial.println("# scan done -- send r to scan again (untwist wires first)");
    return;
  }
  motorOn();
  delay(kickMs);
  motorBrake();
  delay(SETTLE_MS);
  step++;
}
