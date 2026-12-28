# Wiring

These tables are the reference. If a drawing disagrees, trust the table.

Pin positions vary between boards: wire by the printed label, not by position in a drawing.

## Motor side

![Motor drive circuit](../images/circuit_motor_drive.svg)

| Pico pin | Through | 4N25 | L298N input | Motor |
|---|---|---|---|---|
| GP21 | 220 Ω | #1 | IN1 | Left (OUT1, OUT2) |
| GP20 | 220 Ω | #2 | IN2 | Left |
| GP19 | 220 Ω | #3 | IN3 | Right (OUT3, OUT4) |
| GP18 | 220 Ω | #4 | IN4 | Right |

Every 4N25 is wired the same way:

| 4N25 pin | Goes to |
|---|---|
| 1 (dot) | Pico pin, through 220 Ω |
| 2 | Pico GND |
| 3 and 6 | Nothing |
| 4 | L298N input, and 10 kΩ to battery GND |
| 5 | L298N 5V |

- The ENA, ENB and 5V-EN jumper caps stay on.
- The 12 V battery goes to the L298N 12V and GND screws.
- **Never join Pico GND and battery GND.** The optocouplers are there to keep them apart.

## Sensor side

![Sensor circuit](../images/circuit_sensors.svg)

| Sonar | TRIG | ECHO |
|---|---|---|
| Left | GP17 | GP16 |
| Front (right one of the pair) | GP28 | GP22 |
| Front 2 (left one, 10 cm away) | GP3 | GP4 |
| Right | GP27 | GP26 |

Each ECHO goes through 1 kΩ to its Pico pin, with 2 kΩ from that pin to GND. Sonar VCC comes from the cell pack rail.

| Part | Signal | Power |
|---|---|---|
| Left infrared sensor | GP6 | 3V3 |
| Right infrared sensor | GP2 | 3V3 |
| Left encoder C1, C2 | GP10, GP11 | 3V3 |
| Right encoder C1, C2 | GP15, GP14 | 3V3 |
| Drop servo | GP7 | Cell pack rail |
| 3 × 1.5 V cells | | VSYS and GND |

**Switch the cell pack off whenever USB is plugged in.**

## Resistors

| Value | Count | Use |
|---|---|---|
| 220 Ω | 4 | 4N25 LED current |
| 10 kΩ | 4 | Pull the L298N inputs low |
| 1 kΩ | 4 | Echo divider, top |
| 2 kΩ | 4 | Echo divider, bottom |

## Breadboard pages

[`wiring_pages/`](wiring_pages) has the hole-by-hole pages we built from. Download one and open it in a browser. The newest is `radar_breadboard_wiring.html`. It was drawn before the second front sonar and the servo, so use the tables above for those.
