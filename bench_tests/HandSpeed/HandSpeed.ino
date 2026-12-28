/*
 * Hand-speed control -- Pico H + 4N25 optos + L298N + HC-SR04
 *
 * The closer your hand is to the HC-SR04, the faster the motor spins.
 *   > FAR_CM          motor stopped
 *   FAR_CM..NEAR_CM   speed ramps from MIN_DUTY up to full
 *   < NEAR_CM         full speed
 *
 * One direction only, controlled from IN1 alone:
 *   GP14 LOW  -> opto 2 off -> IN2 pulled HIGH (works even if opto 2 is faulty)
 *   GP15 HIGH -> opto 1 on  -> IN1 LOW -> IN1 LOW + IN2 HIGH = motor turns
 *   GP15 LOW  -> IN1 HIGH   -> IN1 HIGH + IN2 HIGH = brake
 * So the PWM duty on GP15 is the motor speed.
 *
 * Serial 115200 prints "distance_cm  speed".
 */

const uint8_t IN1_PIN  = 15;   // GP15 -> opto 1 -> L298N IN1
const uint8_t IN2_PIN  = 14;   // GP14 -> opto 2 -> L298N IN2 (kept off)
const uint8_t TRIG_PIN = 2;    // GP2  -> HC-SR04 TRIG
const uint8_t ECHO_PIN = 3;    // GP3  <- divided ECHO

const float FAR_CM  = 40.0;    // start reacting inside this distance
const float NEAR_CM = 5.0;     // full speed at or inside this distance
const int MIN_DUTY  = 70;      // lowest duty that still turns the motor
const int PWM_MAX   = 255;
const uint32_t PWM_FREQ = 1000;              // optos switch slowly
const unsigned long ECHO_TIMEOUT_US = 25000; // ~4 m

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

// Median of three pings, so one bad echo doesn't make the motor jump.
float medianDistance() {
  float a = readDistanceCm(); delay(10);
  float b = readDistanceCm(); delay(10);
  float c = readDistanceCm();
  if (a > b) { float t = a; a = b; b = t; }
  if (b > c) { float t = b; b = c; c = t; }
  if (a > b) { float t = a; a = b; b = t; }
  return b;
}

int speedFor(float d) {
  if (d < 0 || d > FAR_CM) return 0;          // nothing close
  if (d <= NEAR_CM) return PWM_MAX;
  float t = (FAR_CM - d) / (FAR_CM - NEAR_CM); // 0 at FAR, 1 at NEAR
  return MIN_DUTY + (int)(t * (PWM_MAX - MIN_DUTY));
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
  digitalWrite(IN2_PIN, LOW);   // IN2 HIGH
  analogWrite(IN1_PIN, 0);      // IN1 HIGH -> brake
}

int speed = 0;

void loop() {
  float d = medianDistance();
  int target = speedFor(d);
  // ease toward the target so the motor doesn't jerk
  speed += (target - speed) / 3;
  if (target == 0 && speed < MIN_DUTY) speed = 0;
  analogWrite(IN1_PIN, speed);
  digitalWrite(LED_BUILTIN, speed > 0);

  Serial.print(d, 1);
  Serial.print(" cm  speed ");
  Serial.println(speed);
  delay(30);
}
