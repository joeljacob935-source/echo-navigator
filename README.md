# Echo Navigator

![Board](https://img.shields.io/badge/board-Raspberry%20Pi%20Pico-c51a4a) ![Language](https://img.shields.io/badge/firmware-Arduino%20C%2B%2B-257de0) ![Sensors](https://img.shields.io/badge/ranging-4%20%C3%97%20HC--SR04-008a80) ![Best run](https://img.shields.io/badge/fastest%20full%20run-56.1%20s-191919)

A small two-wheeled robot that is put down anywhere in a walled start area, facing any direction. It works out where it is using only ultrasonic sensors, drives to a target it cannot see, drops an item there, then follows a taped line through bends to the far wall.

It has no camera, gyroscope or outside positioning. **In testing it went from a random start to the final wall five times, in 56.1 to 89.4 seconds**, against a 90 second limit.

<p align="center"><a href="videos/competition.mp4"><img src="images/competition.gif" width="760" alt="The robot turning on the spot in the start area, then driving to the target"></a><br><sub>At the competition: it turns to find its position, then drives into the loop where the target is. Part of one run, at 4× speed. <a href="videos/competition.mp4">Real-time video</a></sub></p>

<table>
<tr>
<td width="50%"><img src="images/robot_front_early.jpg" alt="Front of the robot: wooden chassis, castor wheel and two infrared sensors"><br><sub>The robot from the front, early November. The sonars and the drop servo came later.</sub></td>
<td width="50%"><img src="images/scan_on_field.png" alt="Sonar echoes plotted over a map of the start area"><br><sub>One real 360° scan drawn over the measured field. The robot's answer is about 2 cm from where the tape measure put it.</sub></td>
</tr>
<tr>
<td><img src="images/full_runs.png" alt="Bar chart of six full runs split into stages"><br><sub>The six test runs that reached the end of the line, split into stages. Finding the position is what varies.</sub></td>
<td><img src="images/square_up.png" alt="Scatter plot of predicted and actual stopping angles"><br><sub>36 square-ups against a wall. In 28 of them the robot stopped within 2.5° of the angle it predicted.</sub></td>
</tr>
</table>

## Contents

1. [The task](#the-task)
2. [Hardware](#hardware)
3. [Circuit diagrams](#circuit-diagrams)
4. [Moving accurately](#moving-accurately)
5. [Finding its position](#finding-its-position)
6. [Following the line](#following-the-line)
7. [Test runs](#test-runs)
8. [What went wrong and what fixed it](#what-went-wrong-and-what-fixed-it)
9. [The ring race](#the-ring-race)
10. [Limits](#limits)
11. [Run it yourself](#run-it-yourself)
12. [What is in this repository](#what-is-in-this-repository)

## The task

We built this robot as a team, for a robotics competition with two events.

**Navigation.** The field is a board 119.3 cm wide and 242.5 cm long. One end is a pocket with walls on three sides. The robot starts at a random place and angle inside the pocket, then has to:

1. Work out where it is.
2. Drive to a point called T1, 61 cm across and 100 cm up. Nothing marks it for the robot.
3. Drop an item on T1. Closer scores better.
4. Find the black line near T1 and follow it.
5. Finish near a second point, T2, close to a wall.
6. Do all of it within 90 seconds.

**Speed.** Laps of a circular track with a wall on the outside. See [the ring race](#the-ring-race).

<p align="center"><img src="images/field_measurements.jpg" width="420" alt="Our measurements of the field in centimetres"><br><sub>Our own tape measurements of the field, in cm. Every position in the code uses these numbers.</sub></p>

```mermaid
flowchart LR
    A[Random start] --> B[Spin and scan<br>with sonar]
    B --> C[Turn to the<br>nearest wall]
    C --> D[Square up<br>to it]
    D --> E[Work out which<br>wall it is]
    E --> F[Drive to T1<br>and drop]
    F --> G[Find the line<br>and follow it]
    G --> H[Turn left, drive<br>to the wall]
```

## Hardware

| Part | What it does |
|---|---|
| Raspberry Pi Pico H | Runs everything |
| 2 × JGB37-520 geared motors with encoders | Drive wheels. The encoders count how far each one turns |
| L298N driver board (HW-095) | Powers the motors from the 12 V battery |
| 4 × 4N25 optocouplers | Pass the motor signals across as light, so motor noise cannot reach the Pico |
| 4 × HC-SR04 ultrasonic sensors | Two at the front, one on each side |
| 2 × infrared line sensors | See the black tape |
| SG90 servo | Drops the item |
| 12 V battery and 3 × 1.5 V cells | Motors and electronics have separate supplies |
| Wooden chassis, castor, two breadboards | Holds it together |

<p align="center"><img src="images/robot_wiring.jpg" width="520" alt="The wired robot from above: cells, motor driver, Pico, optocouplers and sonars"><br><sub>The wired robot. Cells and the red motor driver on the left, the green Pico at the top, the optocouplers in the middle and a pair of sonar eyes at the bottom right.</sub></p>

<p align="center"><img src="images/robot_layout.svg" width="760" alt="Top view of the robot with sensor positions"></p>

## Circuit diagrams

The circuit is in two halves that share no wire, not even a ground. Full wiring tables are in [hardware/README.md](hardware/README.md).

### Motor side

![Motor drive circuit](images/circuit_motor_drive.svg)

Each Pico pin lights an LED inside a 4N25. A light-sensitive transistor on the other side switches 5 V onto the L298N input. The 10 kΩ resistor pulls the input back to zero when the LED is off, so the motors stay off unless the Pico asks for them.

The transistor is wired as an emitter follower, so the signal is not inverted: Pico high means motor input high. Speed is set by switching the IN pins at 500 Hz.

### Sensor side

![Sensor circuit](images/circuit_sensors.svg)

The sonars run from the cell pack, about 4.5 V, but a Pico pin should not go above 3.3 V. Each ECHO line goes through a 1 kΩ and 2 kΩ divider, which brings it down to two thirds: about 3 V.

## Moving accurately

The robot drives most of the course by counting wheel turns, so the counts have to mean real centimetres.

### Reading the wheels

Each encoder has two outputs. An interrupt runs on every change of either one, and a small table turns the old and new state into +1, −1 or 0:

```cpp
const int8_t QDEC[4][4] = {{0,+1,-1,0},{-1,0,0,+1},{+1,0,0,-1},{0,-1,+1,0}};
void leftEdge() {
  uint8_t s = (digitalRead(L_ENC_A) << 1) | digitalRead(L_ENC_B);
  leftRaw += QDEC[leftEncState][s];
  leftEncState = s;
}
```

### Holding a speed

Every 20 ms, each wheel compares its measured speed with its target. The motor power is a first guess plus a correction (a feed-forward term with a PI controller):

```cpp
float ff  = PWM_START + (255.0 - PWM_START) * target / maxc;   // first guess
float out = ff + SPD_KP * err + SPD_KI * wInteg[i];            // plus correction
```

A second controller compares how far the two wheels have gone and nudges their targets, which keeps the robot straight.

<table>
<tr>
<td width="42%"><img src="images/wheel_speed.png" alt="Both wheels settling to the target speed"><br><sub>Both wheels reach the target and hold it. Test done with the wheels off the ground.</sub></td>
<td width="58%"><img src="images/straight_1m.png" alt="Wheel difference and motor power over a 1 metre drive"><br><sub>Two 1 m drives. The motors need very different power to keep the wheels level.</sub></td>
</tr>
</table>

### Calibration

On the first 1 m test the robot curved off and ended 90 cm to the left. We had assumed the two motors were the same. Turning each wheel ten times by hand showed they were not: **1339 counts per turn on the left, about 801 on the right**. The gearboxes are different.

| Test | What we measured | What we changed |
|---|---|---|
| 1 m straight | 90 cm left and 36 cm short | Counted both wheels by hand |
| 1 m straight | 15 cm to the right | Right wheel set to 841.3 counts per turn |
| 1 m straight | Straight, but 9 cm too far | Wheel diameter set to 7.06 cm |
| 1 m straight | About 1 cm to the left | Kept it |
| 360° turn | Little more than 270° | Wheel spacing set to 20.6 cm |
| 360° turn | About 375°, then 350° | Settled on 20.2 cm |
| 90° clockwise turns | 4 to 5° short | Added 3° to each turn |
| 360° counter-clockwise | 7.5° too far, then 2° | Separate correction for this direction |

The numbers are also in [data/calibration.csv](data/calibration.csv).

## Finding its position

This was the hardest part, and the method changed several times. The start is random, so the robot knows nothing except the size of the pocket.

<p align="center"><a href="videos/localisation_test.mp4"><img src="images/localisation_test.gif" width="340" alt="The robot turning on the spot on the practice field"></a><br><sub>A test of finding the position. 5× speed. <a href="videos/localisation_test.mp4">Real-time video</a></sub></p>

### How the final version works

**1. Scan.** The robot turns a full circle while pinging three sonars in turn, one every 35 ms. It keeps the nearest echo in each 10° slice. The gap matters: pinging faster picked up echoes from the previous ping.

**2. Face the nearest wall.** It turns to the closest direction that is at least 25 cm away. This only has to be roughly right.

**3. Square up.** The two front sonars sit 10 cm apart. If they read the same distance, once a fixed 1.47 cm offset between them is taken off, the robot is square to the wall. One pair of readings is too coarse, because the readings jump in steps of up to 0.9 cm, or about 5°. So the robot starts 15° to one side and sweeps slowly across. As it moves, it fits a straight line to the difference between the two sonars and predicts the angle where that difference reaches zero. It brakes there:

```cpp
double B = (pS * pXY - pX * pY) / den, A = (pY - B * pX) / pS;   // line fit: difference = A + B * angle
if (B < -0.06 && B > -0.45) {                                    // believable slope
  pairC = -A / B;                                                // the angle where the robot is square
  if (ang <= pairC + 0.8f) { pairHit = true; break; }            // brake, 0.8° early
}
```

The fit needs at least 8 pairs spread over 8°, and ignores a reading more than 2 cm off the line.

**4. Work out which wall it is.** The side sonars answer this. The pocket is 119.3 cm wide, so facing the bottom wall, the left and right distances add up to that:

| Left | Right | The robot is facing |
|---|---|---|
| Near | Near, and both add up to the width | Bottom wall |
| Near | Far or nothing | Left wall |
| Far or nothing | Near | Right wall |

**5. Drive to T1.** Facing a side wall, it moves until the wall is exactly the right distance away. That fixes x. A side sonar reads the distance to the bottom wall, which gives y. Then it turns to face up the field and drives the remaining distance.

The servo is 15.5 cm ahead of the wheels and 8 cm to the right, so the robot aims its own centre at (53, 84.5) to put the item on (61, 100).

### How we got there

| Version | Idea | What happened |
|---|---|---|
| T1 v1 | Scan, take the open side as "up", then sweep for the shortest reading | In one early run the drop point was 8 cm short and 5 cm to the left |
| T1 v3 | Compare the readings with a simulated beam at every possible position and keep the best match | Much better, but not on every start |
| T1 v4 | Drive to the middle of the pocket and measure again | Worse, so we dropped it |
| T1 v5 and v6 | Square up first and line up against walls | Better idea, still limited by one front sonar |
| T1 v8 to v10 | **Added a second front sonar** | Two runs in a row landed on the target, in 59.2 and 70.9 s |
| T1 v24 | Brake on the predicted square angle, with no turning back | Kept in the final version |

The main lesson was that better hardware placement beat cleverer maths. A single sonar has a beam about 25° wide, so its reading barely changes near square. Two sonars turn a small angle into a clear difference.

### The simulated beam

The T1 v3 method is still in the code as `localise()`, though the final run does not use it. It predicts what each sonar should read from any position, by checking the nearest wall along five rays across the beam:

```cpp
float best = 150;
for (int k = -2; k <= 2; k++) {
  float t = rayToWalls(px, py, dir + k * 6.0f);
  if (t > 0 && t < best) best = t;
}
return best;
```

### A second strategy: look and turn

[`navigation_look`](firmware/navigation_look) skips the scan. It turns 45° at a time and squares up as soon as both front sonars see one flat wall 15 to 45 cm away. In five logged runs it reached T1 in 23.6 to 36.3 s, more evenly than scanning (11.7 to 61.2 s), but it failed to find its position once in six tries.

## Following the line

<p align="center"><a href="videos/line_following.mp4"><img src="images/line_following.gif" width="620" alt="The robot following a taped loop with sharp bends"></a><br><sub>Most of a lap of a practice loop, seen from above. 5× speed. <a href="videos/line_following.mp4">Real-time video</a></sub></p>

The two infrared sensors sit side by side, about 1.5 cm apart, so both are over the tape when the robot is centred.

| Left | Right | Action |
|---|---|---|
| Black | Black | Go straight, 12 cm/s, rising to 20 cm/s after 0.4 s |
| Black | White | Ease left: slow the inner wheel to 30% |
| White | Black | Ease right |
| White | White | Pivot towards the side that last saw the line |

If the line is still missing after 1.5 s, the robot stops. Past 165 cm, a lost line means the end of the course, so it turns 100° left and drives until it touches the wall.

![Where the line was lost](images/line_lost.png)

The sensors slip off the tape at the bends, and the pivot brings them back. The clusters above are the same bends in both tests.

<table>
<tr>
<td width="50%"><img src="images/track_wide.jpg" alt="Practice track in wide black tape"></td>
<td width="50%"><img src="images/track_thin.jpg" alt="Practice track in thin black tape"></td>
</tr>
<tr><td colspan="2"><sub>Two practice tracks from early November, one in wide tape and one in thin tape.</sub></td></tr>
</table>

## Test runs

All times come from the robot's own log. It saves each run to flash memory, so runs without a USB cable are recorded too.

### Runs that reached the end of the line

| Run | Reached T1 | On the line | End of line | Line length | Total | Result |
|---|---|---|---|---|---|---|
| 1 | 35.6 s | 44.1 s | 65.4 s | 189 cm | 71.3 s | Touched the final wall |
| 2 | 52.6 s | 61.2 s | 78.5 s | 182 cm | 84.4 s | Touched the final wall |
| 3 | 38.5 s | 46.3 s | 60.4 s | 177 cm | 67.1 s | Touched the final wall |
| 4 | 24.3 s | 33.2 s | 53.2 s | 184 cm | 70.8 s | Did not detect the final wall |
| 5 | 11.7 s | 21.8 s | 39.4 s | 166 cm | **56.1 s** | Touched the final wall |
| 6 | 61.2 s | 70.0 s | 86.8 s | 181 cm | 89.4 s | Touched the final wall |

Runs 1 to 3 were before the drop was part of the full run, so they passed T1 without dropping anything. Run 5 was quickest because the robot started facing a wall and skipped the scan.

### Runs that did not

| Problem | Logged | Notes |
|---|---|---|
| Lost the line at 68 to 78 cm | 3 | All with `navigation_look`. We suspected the bright light |
| Could not find its position | 2 | One with each strategy |
| Wheels stopped turning | 4 | We put it down to the motor battery or a loose wire. The robot stopped itself |
| Log ends while still on the line | 2 | We do not know how they finished |

So no complete run with `navigation_look` was logged. Every row is in [data/full_runs.csv](data/full_runs.csv), and the original logs are in [data/logs](data/logs).

## What went wrong and what fixed it

| Problem | Cause | Fix |
|---|---|---|
| Curved badly on "straight" | The motors have different gearboxes | Separate counts per turn for each wheel |
| Turns were short or long, and different each way | Tyres scrub sideways when turning on the spot | Measured corrections for each direction |
| Walls that were not there | Echoes left over from the last ping | 35 ms between pings |
| Position off by several cm | One wide sonar beam cannot see small angles | Second front sonar, 10 cm away |
| Lost accuracy after squaring up | A tiny correction turn slips | Brake while passing through square |
| Pushed against walls | Started too close to turn | Checks for room and backs away first |

The robot also stops itself if the front sonar reads under 8 cm twice, if it makes no progress for a second, or if an encoder stops counting.

## The ring race

[`ring_race`](firmware/ring_race) drives laps between the inner and outer walls of a ring. It works out the wheel speeds for a circle of 58 cm radius, then corrects them with the side sonars, trusting the outer wall 70% and the inner wall 30%. The target speed is 40 cm/s.

We have no logged laps for it, so there are no results to show here. The clip below is a separate test of following a wall in a corridor.

<p align="center"><a href="videos/wall_following.mp4"><img src="images/wall_following.gif" width="300" alt="The robot driving along a corridor wall"></a><br><sub>Following a corridor wall. 3× speed. <a href="videos/wall_following.mp4">Real-time video</a></sub></p>

## Limits

- **The 90 second cut-off is switched off** in these files, because we were testing. Set `RUN_LIMIT_MS` to about 89500 to turn it on.
- T1 accuracy was mostly judged by eye. We did not tape-measure the drop on every run.
- The field size and the position of T1 are fixed in the code. Another field needs new numbers.
- Ultrasonic sensors struggle with walls at an angle, and infrared sensors with changing light. We think the light caused some of the lost lines.
- With only encoders, any wheel slip after squaring up goes unnoticed.
- There is no fold-out pointer for T2. The robot stops against the nearby wall.

## Run it yourself

1. Wire it from [hardware/README.md](hardware/README.md). Test with the wheels off the ground first.
2. Install the [arduino-pico](https://github.com/earlephilhower/arduino-pico) core in the Arduino IDE and choose **Raspberry Pi Pico**. Pick a flash layout with a 64 KB filesystem, which holds the run log.
3. Open `firmware/navigation_scan/navigation_scan.ino` and upload.
4. Unplug USB, then switch on the cell pack and connect the battery.
5. Press the BOOTSEL button once. Take your hands away while the LED blinks.

Or from a terminal:

```bash
arduino-cli compile --upload -p <port> --fqbn rp2040:rp2040:rpipico:flash=2097152_65536 firmware/navigation_scan
```

| BOOTSEL presses | Mode | | USB command | Does |
|---|---|---|---|---|
| 1 | Full run | | `g` | Start a full run |
| 2 | Follow a wall | | `l` | Test the line, starting from T1 |
| 3 | 1 m straight | | `q` | Square up to the wall ahead |
| 4 | 360° turn | | `p` | Print the front sonar pair |
| 5 | 90° turn | | `d` | Print all saved runs |
| 6 | Follow a line | | `x` | Erase saved runs |

Rebuild the graphs and diagrams (needs Python and matplotlib):

```bash
python3 analysis/make_figures.py && python3 analysis/make_diagrams.py
```

## What is in this repository

```
firmware/
  navigation_scan/     full run, version 1: scan, square up, drop, follow
  navigation_look/     full run, version 2: look and turn, no scan
  ring_race/           laps of the ring
bench_tests/           18 small sketches for testing one thing at a time
early_versions/        6 earlier sketches, from the first sonar test onwards
history/               63 saved versions from the two days on the field
hardware/              wiring tables, parts and the breadboard pages we built from
data/                  measurements as CSV, plus the robot's logs
analysis/              scripts that draw every graph and diagram here
images/                photos, graphs and circuit diagrams
videos/                four clips of the robot in real time, without sound
```
