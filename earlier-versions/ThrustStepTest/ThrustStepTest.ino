#include <HX711.h>
#include <SD.h>
#include <SPI.h>
#include <Servo.h>

// ------------------------------
// Calibration (paste your values here)
// ------------------------------
const long ZERO_OFFSET = 256116;   // replace with your calibration
const float CAL_FACTOR = -190.607864;  // replace with your calibration

// ------------------------------
// Pins
// ------------------------------
const int LOADCELL_DOUT_PIN = 2;
const int LOADCELL_SCK_PIN  = 3;
const int SD_CS_PIN         = 10;
const int ESC_SIGNAL_PIN    = 9;

// ------------------------------
// Throttle/ESC parameters
// ------------------------------
Servo esc;
const int ESC_MIN_US = 1000;   // throttle at zero
const int ESC_MAX_US = 2000;   // throttle at full
const int STEP_PERCENT_START = 25;  // start at 25%
const int STEP_PERCENT_END   = 100; // end at 100%
const int STEP_PERCENT_INC   = 5;   // 5% increments
const int SETTLE_TIME_MS     = 3000; // 3 sec settle time
const int LOG_INTERVAL_MS    = 50;   // sample every 50 ms

// ------------------------------
// Globals
// ------------------------------
HX711 scale;
File dataFile;

// ------------------------------
// Setup
// ------------------------------
void setup() {
  Serial.begin(115200);
  while (!Serial); // wait for Serial

  Serial.println("\n=== Thrust Stand Step Test ===");

  // Init SD card
  Serial.print("Initializing SD...");
  if (!SD.begin(SD_CS_PIN)) {
    Serial.println("SD init failed. Halt.");
    while (1);
  }
  Serial.println("OK.");

  // Init load cell
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
  Serial.println("HX711 ready.");

  // Init ESC
  esc.attach(ESC_SIGNAL_PIN);
  esc.writeMicroseconds(ESC_MIN_US); // start at idle
  delay(3000); // allow ESC to arm

  askCalibrateESC();
}

// ------------------------------
// Main Loop
// ------------------------------
void loop() {
  Serial.println("\nEnter a pre-start delay in seconds (>= 10):");
  while (!Serial.available());
  int delaySec = Serial.parseInt();
  Serial.read();

  if (delaySec < 10) {
    Serial.println("Must be >= 10 sec.");
    return;
  }

  Serial.print("Waiting ");
  Serial.print(delaySec);
  Serial.println(" seconds before running step test...");
  delay(delaySec * 1000UL);

  runStepTest();

  Serial.println("\n>>> Step test complete! <<<");
  Serial.println("Run another test? (just wait and enter a new delay):");
}

// ------------------------------
// Ask if user wants to calibrate ESC
// ------------------------------
void askCalibrateESC() {
  Serial.println("\nDo you want to calibrate the ESC? (y/n)");
  while (true) {
    if (Serial.available()) {
      String ans = Serial.readStringUntil('\n');
      ans.trim();
      if (ans == "y" || ans == "Y") {
        calibrateESC();
        break;
      } else if (ans == "n" || ans == "N") {
        Serial.println("Skipping ESC calibration.");
        break;
      } else {
        Serial.println("Enter 'y' or 'n':");
      }
    }
  }
}

// ------------------------------
// ESC Calibration Routine
// ------------------------------
void calibrateESC() {
  Serial.println("\n=== ESC Calibration Procedure ===");
  Serial.println("Make sure battery is NOT plugged in yet.");
  Serial.println("Press ENTER after ESC battery is disconnected.");
  while (!Serial.available());
  Serial.read();

  Serial.println("Sending MAX throttle...");
  esc.writeMicroseconds(ESC_MAX_US);
  delay(3000);

  Serial.println("Plug battery into ESC, press ENTER...");
  while (!Serial.available());
  Serial.read();

  delay(3000);
  esc.writeMicroseconds(ESC_MIN_US);
  delay(3000);

  Serial.println("ESC calibration done! Return to idle.");
  esc.writeMicroseconds(ESC_MIN_US);
}

// ------------------------------
// Run the step test
// ------------------------------
void runStepTest() {
  String filename = nextFilename();
  dataFile = SD.open(filename, FILE_WRITE);

  if (!dataFile) {
    Serial.println("Failed to open file.");
    return;
  }

  Serial.print("Logging to ");
  Serial.println(filename);
  dataFile.println("time_s,throttle_us,force_N");

  unsigned long testStart = millis();

  // Step from START% to END% in STEP% increments
  for (int pct = STEP_PERCENT_START; pct <= STEP_PERCENT_END; pct += STEP_PERCENT_INC) {
    int pwm = map(pct, 0, 100, ESC_MIN_US, ESC_MAX_US);
    Serial.print("Throttle ");
    Serial.print(pct);
    Serial.println("%");

    unsigned long holdStart = millis();
    while (millis() - holdStart < SETTLE_TIME_MS) {
      float t = (millis() - testStart) / 1000.0;

      esc.writeMicroseconds(pwm);

      long raw = scale.read();
      float grams = (raw - ZERO_OFFSET) / CAL_FACTOR;
      float newtons = grams * 0.00980665;

      dataFile.print(t, 3);
      dataFile.print(",");
      dataFile.print(pwm);
      dataFile.print(",");
      dataFile.println(newtons, 4);

      delay(LOG_INTERVAL_MS);
    }
  }

  // Return to idle
  esc.writeMicroseconds(ESC_MIN_US);
  dataFile.close();
}

// ------------------------------
// Generate Unique Filename
// ------------------------------
String nextFilename() {
  int index = 4;
  String name;
  do {
    name = "STEP" + String(index) + ".CSV";
    index++;
  } while (SD.exists(name));
  return name;
}
