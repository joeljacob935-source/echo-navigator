/*
 * HC-SR04 ultrasonic range test -- Raspberry Pi Pico H
 *
 * Board:  Tools > Board > "Raspberry Pi Pico" (arduino-pico core by Earle Philhower)
 *         Install via Boards Manager URL:
 *         https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
 *
 * Wiring: VCC  -> VBUS  (physical pin 40, 5V from USB)
 *         GND  -> GND   (physical pin 38)
 *         TRIG -> GP14
 *         ECHO -> 1k resistor -> GP15, and 2k from GP15 to GND
 *         LED  -> GP13 (through a current-limiting resistor, cathode to GND)
 *
 * The divider is NOT optional. ECHO idles at 5V logic and the Pico's GPIO
 * pins are 3.3V max -- driving one at 5V will eventually kill it.
 *
 * Open Serial Monitor at 115200 baud.
 */

const uint8_t TRIG_PIN = 14;   // GP14
const uint8_t ECHO_PIN = 15;   // GP15 (through divider)
const uint8_t LED_PIN = 13;    // LED, active HIGH

// Speed of sound ~343 m/s at 20 C = 0.0343 cm/us.
// The pulse travels out and back, hence the /2.
const float CM_PER_US = 0.0343f / 2.0f;
const float LED_ON_DISTANCE_CM = 10.0f;

// HC-SR04 is spec'd to 4 m. 25000 us of round trip is ~4.3 m, so anything
// longer is an echo we don't care about (or no echo at all).
const unsigned long ECHO_TIMEOUT_US = 25000UL;

// Datasheet asks for >=60 ms between triggers so the previous burst dies out.
const unsigned long MEASURE_INTERVAL_MS = 100;

// Number of readings to median-filter. Ultrasonic sensors throw the odd wild
// value; a median of 5 kills those without the lag of an average.
const uint8_t SAMPLES = 5;

/*
 * Fire one 10 us trigger burst and time the echo.
 * Returns the round-trip time in microseconds, or 0 if nothing came back.
 */
unsigned long readEchoMicros() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  return pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);  // 0 on timeout
}

/*
 * Take SAMPLES readings and return the median in cm.
 * Returns -1.0 if every reading timed out.
 */
float readDistanceCm() {
  unsigned long samples[SAMPLES];
  uint8_t valid = 0;

  for (uint8_t i = 0; i < SAMPLES; i++) {
    unsigned long us = readEchoMicros();
    if (us > 0) {
      samples[valid++] = us;
    }
    delay(MEASURE_INTERVAL_MS / SAMPLES);
  }

  if (valid == 0) {
    return -1.0f;
  }

  // Insertion sort -- fine for 5 elements.
  for (uint8_t i = 1; i < valid; i++) {
    unsigned long key = samples[i];
    int8_t j = i - 1;
    while (j >= 0 && samples[j] > key) {
      samples[j + 1] = samples[j];
      j--;
    }
    samples[j + 1] = key;
  }

  return samples[valid / 2] * CM_PER_US;
}

void setup() {
  Serial.begin(115200);

  // Wait for the Serial Monitor, but give up after 3 s so the sketch still
  // runs when the Pico is powered from a wall adapter with no PC attached.
  unsigned long start = millis();
  while (!Serial && (millis() - start) < 3000) {
    delay(10);
  }

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(LED_PIN, LOW);

  // Let the sensor settle before the first burst.
  delay(100);

  Serial.println();
  Serial.println("HC-SR04 test -- Raspberry Pi Pico H");
  Serial.println("TRIG=GP14  ECHO=GP15 (via 1k/2k divider), LED=GP13");
  Serial.println("-----------------------------------");
}

void loop() {
  float cm = readDistanceCm();

  // Keep the LED off for missing and unreliable (<2 cm) readings.
  digitalWrite(LED_PIN, (cm >= 2.0f && cm <= LED_ON_DISTANCE_CM) ? HIGH : LOW);

  if (cm < 0.0f) {
    Serial.println("no echo  (out of range, or check wiring)");
  } else if (cm < 2.0f) {
    // Below ~2 cm the sensor cannot separate the echo from its own burst.
    Serial.print("< 2 cm   (too close to measure reliably)  raw=");
    Serial.println(cm, 1);
  } else {
    Serial.print("distance: ");
    Serial.print(cm, 1);
    Serial.print(" cm  (");
    Serial.print(cm / 2.54f, 1);
    Serial.println(" in)");
  }

  delay(MEASURE_INTERVAL_MS);
}
