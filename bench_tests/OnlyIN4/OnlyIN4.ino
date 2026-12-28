/*
 * OnlyIN4 -- diagnostic: GP18 (opto #4 -> IN4) held HIGH, GP21/20/19 LOW.
 * If channel 4 works, the right wheel turns forward continuously.
 */
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(21, OUTPUT); pinMode(20, OUTPUT); pinMode(19, OUTPUT); pinMode(18, OUTPUT);
  digitalWrite(21, LOW);
  digitalWrite(20, LOW);
  digitalWrite(19, LOW);
  digitalWrite(18, HIGH);
  digitalWrite(LED_BUILTIN, HIGH);
}
void loop() {
  Serial.println("ONLY GP18 -> IN4 is ON");
  delay(1000);
}
