/*
 * HoldOn -- diagnostic: GP21 (IN1) and GP19 (IN3) held HIGH all the time,
 * GP20 (IN2) and GP18 (IN4) held LOW. If the wiring is right, both wheels spin.
 * Easy to measure: GP21 pin and board-1 j21 should both read ~3.3 V vs Pico GND.
 */
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(21, OUTPUT); pinMode(20, OUTPUT); pinMode(19, OUTPUT); pinMode(18, OUTPUT);
  digitalWrite(21, HIGH);
  digitalWrite(20, LOW);
  digitalWrite(19, HIGH);
  digitalWrite(18, LOW);
  digitalWrite(LED_BUILTIN, HIGH);
}
void loop() {
  Serial.println("GP21 HIGH, GP20 LOW, GP19 HIGH, GP18 LOW");
  delay(1000);
}
