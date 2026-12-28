// BothForward -- 5 s after power-up, both motors "forward" at 180 for 2 s, then stop. BOOTSEL repeats.
const uint8_t LEFT_INA_PIN = 21, LEFT_INB_PIN = 20, RIGHT_INA_PIN = 19, RIGHT_INB_PIN = 18;
const bool LEFT_REVERSED = false, RIGHT_REVERSED = true;
void driveOne(uint8_t a, uint8_t b, int sp, bool rev) {
  if (rev) sp = -sp;
  if (sp >= 0) { analogWrite(a, sp); analogWrite(b, 0); } else { analogWrite(a, 0); analogWrite(b, -sp); }
}
void run() {
  digitalWrite(LED_BUILTIN, HIGH);
  driveOne(LEFT_INA_PIN, LEFT_INB_PIN, 180, LEFT_REVERSED);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, 180, RIGHT_REVERSED);
  delay(2000);
  driveOne(LEFT_INA_PIN, LEFT_INB_PIN, 0, false);
  driveOne(RIGHT_INA_PIN, RIGHT_INB_PIN, 0, false);
  digitalWrite(LED_BUILTIN, LOW);
  Serial.println("both forward done");
}
void setup() {
  Serial.begin(115200); pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEFT_INA_PIN, OUTPUT); pinMode(LEFT_INB_PIN, OUTPUT); pinMode(RIGHT_INA_PIN, OUTPUT); pinMode(RIGHT_INB_PIN, OUTPUT);
  analogWriteFreq(500); analogWriteRange(255);
  for (int i = 0; i < 10; i++) { digitalWrite(LED_BUILTIN, i % 2); delay(500); }
  run();
}
void loop() { if (BOOTSEL) { while (BOOTSEL) {} delay(1000); run(); } }
