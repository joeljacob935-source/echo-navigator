/*
 * Opto check -- holds GP15 and GP14 HIGH so both 4N25 LEDs should be ON.
 * Expected (both optos):
 *   pin 1 (anode) vs Pico GND        ~1.2 V
 *   IN1 / IN2 vs L298N GND           ~0 V   (motor stopped)
 */
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(15, OUTPUT);
  pinMode(14, OUTPUT);
  digitalWrite(15, HIGH);
  digitalWrite(14, HIGH);
  digitalWrite(LED_BUILTIN, HIGH);
}
void loop() {}
