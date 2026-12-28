# Data

Everything here was recorded on 27 and 28 November 2026. Times are IST.

| File | What it holds |
|---|---|
| `full_runs.csv` | Every logged run that got as far as looking for its position in the final versions, with stage times |
| `calibration.csv` | What we measured by hand and what we changed |
| `straight_1m.csv` | Encoder counts and motor power every 10 cm over four drives |
| `wheel_speed_control.csv` | Wheel speeds during the speed control test, one sample every 0.25 s |
| `scan_360.csv` | One 360° scan. Raw nearest reading per 10°, clockwise from the starting direction |
| `square_up_stops.csv` | 36 square-ups: predicted angle, stopping angle, and a check at rest |
| `line_lost_positions.csv` | Where the sensors slipped off the line in two tests |
| `logs/` | The robot's own messages for all of the above |

Runs stopped by a stuck wheel are in `logs/stopped_runs.log` and not in `full_runs.csv`.
