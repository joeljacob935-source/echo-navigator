/*
 * IN3andIN4 -- diagnostic: GP19 (IN3) and GP18 (IN4) both held HIGH, GP21/20 LOW.
 * The right motor just brakes (both inputs high). Measure IN3 and IN4 at the
 * L298N header against the L298N GND screw: a working channel reads ~4 V.
 */
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(21, OUTPUT); pinMode(20, OUTPUT); pinMode(19, OUTPUT); pinMode(18, OUTPUT);
  digitalWrite(21, LOW);
  digitalWrite(20, LOW);
  digitalWrite(19, HIGH);
  digitalWrite(18, HIGH);
  digitalWrite(LED_BUILTIN, HIGH);
}
void loop() {
  Serial.println("GP19 -> IN3 ON, GP18 -> IN4 ON");
  delay(1000);
}
