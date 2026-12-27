# Arduino Propulsion Test Stand

An automated test stand for brushless motors and propellers. It sends PWM signals to the ESC for throttle commands, records thrust from a load cell, and reads voltage and current from a hall effect sensor. It then saves each test to an SD card as a CSV file.

As propulsion and electronics subsystem lead for the University of Tennessee, Knoxville's 2025-26 AIAA Design/Build/Fly senior design team, I was responsible for designing, testing, and implementing the radio control system and the propulsion system. The stand itself has been in use by the university for years, and was a previous student's senior design project. I modified it for automated testing using Arduino, which increased throughput and data precision. 

![Wooden thrust stand frame with a motor, propeller and speed controller mounted](images/stand-frame.jpg)

## Why I built it

The original stand used a kitchen scale to measure thrust, and a camera was pointed at it to record the thrust data. The ESC would be connected to an R/C receiver, and the user would manually position the throttle and call out the percentages. This was generally inefficient, and previous senior design teams would select the best motor prop combo based off of max thrust. It was also unsafe because the user had to be in the room with the running test stand. During one test performed by my teammates, a motor came loose and flew toward the doorway where my teammates were standing.

I automated the throttle control first, so no one had to be near the stand to run a test. Once this worked reliably, I began automating data collection using spare parts in the UTK Design/Build/Fly lab. 

## Results

- Went from 3-5 tests a day to as many as 30
- Tests only run after a minimum 10 second countdown, giving users time to clear the room
- Tests were able to collect additional, more precise data, which helped us accurately choose the best motor, propeller, and speed controller for the plane that went to competition. 

### Comparing propellers

![Thrust over time for eight propellers on a Scorpion motor at four throttle levels](images/scorpion-thrust-tests.png)

Eight propellers on the same Scorpion motor, held at four throttle levels. The 17x10 made the most thrust at the higher levels, but its readings swung by about 1 lbf at the highest one. The 15x10 reading shifts partway through the second level, so that run is less reliable.

### Endurance

Average of three runs at each throttle level, using a T-Motor AM670 and a 6S 3300 mAh battery (about 70 Wh). Usable endurance assumes 90% of the battery's energy.

| Throttle | Voltage (V) | Current (A) | Power (W) | Usable endurance (min:sec) |
|---|---|---|---|---|
| 30% | 24.53 | 5.17 | 127 | 29:50 |
| 40% | 24.17 | 12.75 | 308 | 12:16 |
| 50% | 23.98 | 16.38 | 393 | 9:37 |
| 60% | 23.12 | 27.33 | 632 | 5:59 |
| 65% | 23.03 | 34.93 | 805 | 4:42 |
| 70% | 21.98 | 39.73 | 874 | 4:20 |

Voltage and current for these runs were read from an inline power analyzer and noted by hand, before the current sensor was added. Each run is in [`data/tmotor-am670-endurance.csv`](data/tmotor-am670-endurance.csv).

### Sample data

[`POW006.CSV`](data/POW006.CSV) and [`POW007.CSV`](data/POW007.CSV) are two runs of the same Scorpion motor and 14x10 propeller. Average scale readings, leaving out the first 3 seconds of each step:

| Throttle | POW006 (N) | POW007 (N) | Difference |
|---|---|---|---|
| 30% | 1.00 | 0.95 | 6% |
| 50% | 3.32 | 3.06 | 8% |
| 70% | 7.42 | 7.22 | 3% |
| 80% | 9.65 | 9.02 | 7% |

The load cell was recalibrated between them. The voltage, current, power, and energy columns are blank because these runs came before the current sensor.

## How it works

The main sketch is [`LongThrustTest2`](LongThrustTest2/LongThrustTest2.ino). It is controlled from a menu in the Arduino Serial Monitor at 115200 baud.

| Test | What it does | What it records |
|---|---|---|
| Thrust test | Steps from 20% to 75% throttle in 5% steps, holding each for 5 seconds | Time, throttle, thrust |
| Power analysis | Holds 30%, 50%, 60% and 70% throttle for 20 seconds each | Thrust, voltage, current, power, energy used, and estimated endurance |

**The CSV files record the force on the scale, which is half the motor's thrust.** The motor is on the vertical arm, which is half as long as the horizontal arm that presses on the scale. Multiply `force_N` by 2 to get thrust. The propeller graph above already includes this.

![Side view of the L-shaped wooden frame, with the hinge under the vertical arm and the long arm resting on the plywood scale](images/stand-side-view.jpg)

The frame pivots on the hinge below the vertical arm. Thrust pushes the end of the long arm down onto the scale, on the left.

![The empty motor mount at the top of the vertical arm, with weights holding down the base](images/stand-motor-mount.jpg)

The motor bolts to the metal mount at the top. Weights and a few C clamps hold the base securely to the table.

There are two main test types, a step test and a ramp test. The ramp test was developed first, but did not give the best data since it did not allow the load cell to settle. We primarily used the step test to get the best data on thrust output across the throttle range, since it actually allowed the load cell to settle. 

Endurance is estimated from the average current at each throttle level, using 90% of the battery's rated capacity:

    endurance (min) = 60 x capacity (mAh) x 0.90 / average current (mA)

## Hardware

- Arduino Mega (the first version used an Uno)
- Load cell with HX711 amplifier
- Matek HCS-150A Hall effect current and voltage sensor, readings not yet reliable
- SD card module
- Electronic speed controller (ESC), motor, and propeller

| Arduino pin | Connects to |
|---|---|
| 2 | HX711 data (DOUT) |
| 3 | HX711 clock (SCK) |
| 9 | ESC signal |
| 10 | SD card chip select |
| A0 | Current sensor output |
| A1 | Voltage sensor output |

The SD card module also uses the SPI pins: 11, 12, and 13 on an Uno, or 50, 51, and 52 on a Mega.

## Running a test

1. Install the [HX711 library](https://github.com/bogde/HX711) by Bogdan Necula. The SD, SPI, and Servo libraries come from Arduino.
2. **Take the propeller off**, then calibrate the ESC (option 2).
3. Calibrate the load cell with a known weight (option 1). This is needed each time the Arduino restarts.
4. Secure the motor and propeller, then choose a test (option 3 or 6).
5. Enter the motor details and a countdown, and leave the room.

**Safety:** this version has no stop command once a test starts. Keep a way to cut battery power from outside the room.

## Repository layout

- `LongThrustTest2/`: the version the team used regularly
- `data/`: endurance results and two sample test files
- `tools/`: separate sketches for calibrating the load cell and ESC, and for checking the motor
- `earlier-versions/`: how the project developed, from logging thrust only, to a throttle ramp, to step tests

The earlier versions are kept for reference and should not be used for testing. `LongThrustTest` uses a 1500-2000 µs throttle range because the Hobbywing EZRun Max8 speed controller we used is made for cars.

## Next steps

- Add a stop command, and cut the throttle automatically if the load cell stops responding
- Leave the first few seconds of each step out of the averages, while the load cell settles
- Calculate thrust per watt on the Arduino, debug issues with the hall effect sensor
- Apply the 2x lever-arm correction in the code
- Find the cause of the thrust swings at high throttle. The motor's speed could be heard changing, and it stopped with the propeller removed, so the swings are not only a measurement error. They continued with several different speed controllers. Possible causes are the propeller pulling in its own wash in a small room, and battery voltage dropping under load
- Replace the scale's plywood plates with a stiffer material, to see if it improves the zero reading

## Credits

Load cell code uses the MIT-licensed HX711 library. I used AI tools to help debug parts of the code.
