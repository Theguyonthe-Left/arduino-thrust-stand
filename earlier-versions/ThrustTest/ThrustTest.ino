
#include <HX711.h>
#include <SD.h>
#include <SPI.h>

// ------------------------------
// USER-DEFINED CALIBRATION VALUES
// Update these after running the calibration script
// ------------------------------
const long ZERO_OFFSET = 280110;    // Example -- replace!
const float CAL_FACTOR = -201.544998;   // counts per gram -- replace!
// ------------------------------

const int SD_CHIP_SELECT = 4;
const int LOADCELL_DOUT_PIN = 2;
const int LOADCELL_SCK_PIN  = 3;

HX711 scale;
File dataFile;

void setup() {
  Serial.begin(57600);

  Serial.println("Initializing HX711...");
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);

  Serial.println("Initializing SD card...");
  if (!SD.begin(SD_CHIP_SELECT)) {
    Serial.println("SD card initialization failed!");
    while (1);
  }
  Serial.println("SD card ready.");

  Serial.println("\nForce Test Logging Ready.");
  Serial.println("Enter duration in seconds to start a new test:");
}

void loop() {

  // Wait for user input
  if (Serial.available() > 0) {
    int duration = Serial.parseInt();
    if (duration > 0) {
      runTest(duration);
      Serial.println("\nEnter another duration to start a new test:");
    }
  }
}


// ---------------------------------------------------------
// Run a single test and log data to SD + Serial Plotter
// ---------------------------------------------------------
void runTest(int duration_seconds) {

  Serial.print("\nStarting test for ");
  Serial.print(duration_seconds);
  Serial.println(" seconds...");

  // Create sequential filename
  String filename = generateFilename();
  dataFile = SD.open(filename, FILE_WRITE);

  if (!dataFile) {
    Serial.println("Failed to create file!");
    return;
  }

  Serial.print("Logging to: ");
  Serial.println(filename);

  // CSV header
  dataFile.println("time_s,force_N");

  // Serial Plotter header (must be simple)
  Serial.println("time_s,force_N");

  unsigned long startTime = millis();
  unsigned long endTime = startTime + (duration_seconds * 1000UL);

  while (millis() < endTime) {

    long raw = scale.read();
    float grams = (raw - ZERO_OFFSET) / CAL_FACTOR;
    float newtons = grams * 0.00980665;

    float t = (millis() - startTime) / 1000.0;

    // ---- Write to SD card ----
    dataFile.print(t, 4);
    dataFile.print(",");
    dataFile.println(newtons, 4);

    // ---- Print to Serial Plotter ----
    Serial.print(t, 4);
    Serial.print(",");
    Serial.println(newtons, 4);

  }

  dataFile.close();
  Serial.println("Test complete. File saved.");
}


// ---------------------------------------------------------
// Generate filenames: test001.csv, test002.csv, ...
// ---------------------------------------------------------
String generateFilename() {
  int index = 1;
  String fname;
  
  do {
    fname = "test" + String(index) + ".csv";
    index++;
  } while (SD.exists(fname));

  return fname;
}
