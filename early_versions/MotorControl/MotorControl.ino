/*
 * DC motor control through optocouplers + L298N -- Raspberry Pi Pico H
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 *
 * Wiring (per the whiteboard):
 *   GP15 -> 220R -> opto 1 pin 1 (anode), opto 1 pin 2 -> Pico GND
 *   GP14 -> 220R -> opto 2 pin 1 (anode), opto 2 pin 2 -> Pico GND
 *   Opto pin 5 (collector) -> 10k pull-up to L298N 5V, and -> L298N IN1 / IN2
 *   Opto pin 4 (emitter)   -> battery / L298N GND
 *   Opto pin 6 (base) and pin 3 -> not connected
 *   Battery + -> L298N 12V, battery - -> L298N GND, motor -> OUT1 / OUT2
 *   Keep the ENA jumper and the 5V regulator jumper on the L298N.
 *
 * Keep Pico GND and battery GND separate -- that is the whole point of the
 * optocouplers.
 *
 * The optocoupler INVERTS the signal:
 *   GPIO HIGH -> LED on -> transistor on  -> INx pulled LOW
 *   GPIO LOW  -> LED off -> 10k pulls INx HIGH
 * setMotor() handles the inversion, so pass it the speed you actually want.
 *
 * Open Serial Monitor at 115200 baud.
 */

const uint8_t IN1_PIN = 15;   // GP15 -> opto 1 -> L298N IN1
const uint8_t IN2_PIN = 14;   // GP14 -> opto 2 -> L298N IN2

// Optocouplers like the 4N35 switch slowly, so keep PWM at ~1 kHz.
const uint32_t PWM_FREQ = 1000;
const int PWM_MAX = 255;

// level: 0-255 = how much of the time the L298N input is HIGH.
void writeInput(uint8_t pin, int level) {
  level = constrain(level, 0, PWM_MAX);
  analogWrite(pin, PWM_MAX - level);   // inverted by the opto
}

// speed: -255 (full reverse) .. 0 (stop) .. 255 (full forward)
void setMotor(int speed) {
  if (speed > 0) {
    writeInput(IN1_PIN, speed);
    writeInput(IN2_PIN, 0);
  } else if (speed < 0) {
    writeInput(IN1_PIN, 0);
    writeInput(IN2_PIN, -speed);
  } else {
    writeInput(IN1_PIN, 0);   // IN1 = IN2 = LOW -> motor coasts to a stop
    writeInput(IN2_PIN, 0);
  }
}

void stopMotor() {
  setMotor(0);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);
  analogWriteFreq(PWM_FREQ);
  analogWriteRange(PWM_MAX);
  stopMotor();
  delay(1000);
  Serial.println("Motor test starting");
}

void loop() {
  Serial.println("Forward");
  digitalWrite(LED_BUILTIN, HIGH);
  setMotor(255);
  delay(3000);

  Serial.println("Stop");
  digitalWrite(LED_BUILTIN, LOW);
  stopMotor();
  delay(1000);

  Serial.println("Reverse");
  digitalWrite(LED_BUILTIN, HIGH);
  setMotor(-255);
  delay(3000);

  Serial.println("Stop");
  digitalWrite(LED_BUILTIN, LOW);
  stopMotor();
  delay(1000);

  Serial.println("Ramp up forward");
  digitalWrite(LED_BUILTIN, HIGH);
  for (int s = 0; s <= 255; s += 15) {
    setMotor(s);
    delay(100);
  }
  delay(1000);

  Serial.println("Stop");
  digitalWrite(LED_BUILTIN, LOW);
  stopMotor();
  delay(1000);
}
