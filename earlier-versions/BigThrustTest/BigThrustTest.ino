#include <HX711.h>
#include <SD.h>
#include <SPI.h>
#include <Servo.h>

// ------------------------------
// Calibration values (set later)
// ------------------------------
long ZERO_OFFSET = 279356;
float CAL_FACTOR = -201.544998;

// ------------------------------
// Pins
// ------------------------------
const int LOADCELL_DOUT_PIN = 2;
const int LOADCELL_SCK_PIN  = 3;
const int SD_CS_PIN         = 4;
const int ESC_SIGNAL_PIN    = 9;

// ------------------------------
// Throttle and ESC
// ------------------------------
Servo esc;
const int ESC_MIN_US    = 1000;
const int ESC_MAX_US    = 2000;
const int ESC_STEP_US   = 5;
const int RAMP_DELAY_MS = 100;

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
  while (!Serial) ; // wait for serial

  Serial.println("\n==== Integrated Thrust Test System ====");

  // Initialize SD
  Serial.print("Init SD...");
  if (!SD.begin(SD_CS_PIN)) {
    Serial.println("FAILED -- stop.");
    while (1);
  }
  Serial.println("OK.");

  // Initialize HX711
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
  Serial.println("HX711 ready.");

  // Initialize ESC
  esc.attach(ESC_SIGNAL_PIN);
  esc.writeMicroseconds(ESC_MIN_US);
  delay(3000);

  // Start calibration
  calibrateESC();
}

// ------------------------------
// Main Loop
// ------------------------------
void loop() {

  Serial.println("\nEnter a delay until test start (s, >=10):");
  while (!Serial.available()) ;
  int delaySec = Serial.parseInt();
  Serial.read();

  if (delaySec < 10) {
    Serial.println("Please enter a value >= 10 seconds");
    return;
  }

  Serial.print("Waiting ");
  Serial.print(delaySec);
  Serial.println(" seconds before test...");
  delay(delaySec * 1000UL);

  // Run the test
  runThrustTest();

  Serial.println("\n=== Test complete! Run another? ===");
}

// ------------------------------
// Calibrate ESC
// ------------------------------
void calibrateESC() {
  Serial.println("\n** ESC Calibration Mode **");
  Serial.println("Ensure battery is *not* plugged in yet.");
  Serial.println("Press ENTER after ESC battery is connected...");

  while (!Serial.available()) ;
  Serial.read();

  Serial.println("Sending full throttle...");
  esc.writeMicroseconds(ESC_MAX_US);
  delay(3000);

  Serial.println("Sending zero throttle...");
  esc.writeMicroseconds(ESC_MIN_US);
  delay(3000);

  Serial.println("ESC should be calibrated (beeps).");
  esc.writeMicroseconds(ESC_MIN_US);
  delay(1000);
}

// ------------------------------
// Run a thrust test
// ------------------------------
void runThrustTest() {
  String fname = nextFilename();
  dataFile = SD.open(fname, FILE_WRITE);
  if (!dataFile) {
    Serial.println("ERROR creating file!");
    return;
  }

  dataFile.println("time_s,throttle_us,force_N");
  Serial.print("Logging to ");
  Serial.println(fname);

  unsigned long startTime = millis();

  // Ramp up
  for (int pwm = ESC_MIN_US; pwm <= ESC_MAX_US; pwm += ESC_STEP_US) {
    esc.writeMicroseconds(pwm);
    logForce(pwm, startTime);
    delay(RAMP_DELAY_MS);
  }

  // Hold full
  while (millis() - startTime < 1000) {
    logForce(ESC_MAX_US, startTime);
  }

  // Ramp down
  for (int pwm = ESC_MAX_US; pwm >= ESC_MIN_US; pwm -= ESC_STEP_US) {
    esc.writeMicroseconds(pwm);
    logForce(pwm, startTime);
    delay(RAMP_DELAY_MS);
  }

  esc.writeMicroseconds(ESC_MIN_US);
  dataFile.close();
}

// ------------------------------
// Log a force sample
// ------------------------------
void logForce(int throttle_us, unsigned long startTime) {
  long raw = scale.read();
  float grams = (raw - ZERO_OFFSET) / CAL_FACTOR;
  float newtons = grams * 0.00980665;

  float t = (millis() - startTime) / 1000.0;
  dataFile.print(t, 4);
  dataFile.print(",");
  dataFile.print(throttle_us);
  dataFile.print(",");
  dataFile.println(newtons, 4);
}

// ------------------------------
// Create unique filename
// ------------------------------
String nextFilename() {
  int idx = 1;
  String name;
  do {
    name = "TEST" + String(idx) + ".CSV";
    idx++;
  } while (SD.exists(name));
  return name;
}
