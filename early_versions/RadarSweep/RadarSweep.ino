/*
 * Radar sweep -- Raspberry Pi Pico H + 4N25 optos + L298N + HC-SR04
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 * Wiring: hardware/wiring_pages/radar_breadboard_wiring.html
 *   GP15 -> opto 1 -> L298N IN1      GP14 -> opto 2 -> L298N IN2
 *   GP2  -> HC-SR04 TRIG              GP3  <- 1k/2k divider <- HC-SR04 ECHO
 *
 * No slip ring, so the head never spins continuously: it turns one turn
 * clockwise, stops, then turns one turn anticlockwise back to where it
 * started. The motor has no encoder, so "one turn" is a time (turnMs) at
 * a fixed speed -- calibrate it from the Serial Monitor (115200 baud):
 *
 *   +  / -   turn time +25 ms / -25 ms   (sweep too short / too long)
 *   ]  / [   anticlockwise trim +10 ms / -10 ms (head drifts over cycles)
 *   >  / <   speed +10 / -10 (PWM out of 255)
 *   s        stop / resume
 *
 * Each ping prints "angle,distance_cm" (distance -1 = nothing in range),
 * so a Processing radar screen can plot it later.
 *
 * If clockwise/anticlockwise come out the wrong way round, swap the two
 * motor leads on OUT1/OUT2.
 */

const uint8_t IN1_PIN  = 15;   // GP15 -> opto 1 -> L298N IN1
const uint8_t IN2_PIN  = 14;   // GP14 -> opto 2 -> L298N IN2
const uint8_t TRIG_PIN = 2;    // GP2  -> HC-SR04 TRIG
const uint8_t ECHO_PIN = 3;    // GP3  <- divided ECHO

const uint32_t PWM_FREQ = 1000;   // optos switch slowly, keep ~1 kHz
const int PWM_MAX = 255;

// Starting guesses -- tune live with the serial commands above.
int speed = 110;                  // PWM out of 255; lowest that still turns reliably
unsigned long turnMs = 900;       // time for one full turn at `speed`
long ccwTrimMs = 0;               // extra time on the anticlockwise leg
const unsigned long PAUSE_MS = 400;           // rest at each end
const unsigned long PING_INTERVAL_MS = 40;    // HC-SR04 needs ~30+ ms between pings
const unsigned long ECHO_TIMEOUT_US = 25000;  // ~4 m

enum Phase { CW, PAUSE_AFTER_CW, CCW, PAUSE_AFTER_CCW };
Phase phase = PAUSE_AFTER_CCW;
unsigned long phaseStart = 0;
unsigned long lastPing = 0;
bool running = true;

// ---------- motor (same inversion as MotorControl.ino) ----------
void writeInput(uint8_t pin, int level) {
  level = constrain(level, 0, PWM_MAX);
  analogWrite(pin, PWM_MAX - level);   // opto inverts
}

void setMotor(int s) {                 // + = clockwise, - = anticlockwise
  if (s > 0)      { writeInput(IN1_PIN, s);  writeInput(IN2_PIN, 0); }
  else if (s < 0) { writeInput(IN1_PIN, 0);  writeInput(IN2_PIN, -s); }
  else            { writeInput(IN1_PIN, 0);  writeInput(IN2_PIN, 0); }
}

// ---------- ultrasonic ----------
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

// ---------- sweep state machine ----------
void startPhase(Phase p) {
  phase = p;
  phaseStart = millis();
  switch (p) {
    case CW:  setMotor(speed);  Serial.println("# clockwise");     break;
    case CCW: setMotor(-speed); Serial.println("# anticlockwise"); break;
    default:  setMotor(0); break;
  }
}

unsigned long phaseLength(Phase p) {
  if (p == CW)  return turnMs;
  if (p == CCW) return (unsigned long)max(0L, (long)turnMs + ccwTrimMs);
  return PAUSE_MS;
}

// Estimated heading in degrees, 0 = start position, increasing clockwise.
float currentAngle(unsigned long now) {
  unsigned long t = now - phaseStart;
  switch (phase) {
    case CW:  return min(1.0f, (float)t / turnMs) * 360.0f;
    case CCW: return 360.0f - min(1.0f, (float)t / phaseLength(CCW)) * 360.0f;
    case PAUSE_AFTER_CW: return 360.0f;
    default:  return 0.0f;
  }
}

void printSettings() {
  Serial.print("# speed=");   Serial.print(speed);
  Serial.print(" turnMs=");   Serial.print(turnMs);
  Serial.print(" ccwTrimMs=");Serial.println(ccwTrimMs);
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case '+': turnMs += 25; break;
      case '-': if (turnMs > 100) turnMs -= 25; break;
      case ']': ccwTrimMs += 10; break;
      case '[': ccwTrimMs -= 10; break;
      case '>': speed = min(PWM_MAX, speed + 10); break;
      case '<': speed = max(40, speed - 10); break;
      case 's':
        running = !running;
        if (!running) { setMotor(0); Serial.println("# stopped"); }
        else          { Serial.println("# resumed"); startPhase(PAUSE_AFTER_CCW); }
        break;
      default: continue;   // ignore newlines etc.
    }
    printSettings();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
  setMotor(0);
  delay(3000);   // time to step back before the head starts moving
  Serial.println("# radar sweep starting");
  printSettings();
  startPhase(PAUSE_AFTER_CCW);
}

void loop() {
  handleSerial();
  if (!running) return;

  unsigned long now = millis();
  if (now - phaseStart >= phaseLength(phase)) {
    startPhase((Phase)((phase + 1) % 4));
    now = millis();
  }
  digitalWrite(LED_BUILTIN, phase == CW || phase == CCW);

  if (now - lastPing >= PING_INTERVAL_MS) {
    lastPing = now;
    float angle = currentAngle(now);
    float d = readDistanceCm();
    Serial.print(angle, 0);
    Serial.print(',');
    Serial.println(d, 1);
  }
}
