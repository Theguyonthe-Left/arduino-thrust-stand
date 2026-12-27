#include <HX711.h>
#include <SD.h>
#include <SPI.h>
#include <Servo.h>

/* =========================================================
   PIN DEFINITIONS
   ========================================================= */
const int LOADCELL_DOUT_PIN = 2;
const int LOADCELL_SCK_PIN  = 3;
const int SD_CS_PIN         = 10;
const int ESC_SIGNAL_PIN    = 9;

/* =========================================================
   ESC PARAMETERS
   ========================================================= */
const int ESC_MIN_US = 1500;
const int ESC_MAX_US = 2000;

/* =========================================================
   STEP TEST PARAMETERS
   ========================================================= */
const int STEP_PERCENT_START = 20;
const int STEP_PERCENT_END   = 55;
const int STEP_PERCENT_INC   = 5;
const unsigned long SETTLE_TIME_MS = 5000;
const unsigned long LOG_INTERVAL_MS = 50;

/* =========================================================
   POWER ANALYSIS TEST PARAMETERS
   ========================================================= */
const int POWER_TEST_LEVELS[] = {30, 50, 70, 80};
const int NUM_POWER_LEVELS =
  sizeof(POWER_TEST_LEVELS) / sizeof(int);

const unsigned long POWER_HOLD_TIME_MS = 15000; // 15 s per level

/* =========================================================
   GLOBAL OBJECTS
   ========================================================= */
HX711 scale;
Servo esc;
File dataFile;

/* =========================================================
   CALIBRATION VALUES (runtime)
   ========================================================= */
long scaleZeroOffset = 0;
float scaleCalFactor = 1.0;

/* =========================================================
   MOTOR INFO STRUCT
   ========================================================= */
struct MotorInfo {
  char name[20];
  char size[10];
  float kv;
  char prop[10];
  int cells;
  int capacity;
};

MotorInfo motor;
bool motorInfoValid = false;

/* =========================================================
   UTILITY FUNCTIONS
   ========================================================= */
void waitForEnter() {
  while (!Serial.available());
  while (Serial.available()) Serial.read();
}

void readLine(char* buffer, size_t len) {
  size_t i = 0;
  while (i < len - 1) {
    while (!Serial.available());
    char c = Serial.read();
    if (c == '\n' || c == '\r') break;
    buffer[i++] = c;
  }
  buffer[i] = '\0';
  while (Serial.available()) Serial.read();
}

int readInt() {
  while (!Serial.available());
  int v = Serial.parseInt();
  while (Serial.available()) Serial.read();
  return v;
}

float readFloat() {
  while (!Serial.available());
  float v = Serial.parseFloat();
  while (Serial.available()) Serial.read();
  return v;
}

/* =========================================================
   MENU
   ========================================================= */
void showMenu() {
  Serial.println(F("\n=== THRUST STAND MENU ==="));
  Serial.println(F("1) Calibrate Load Cell"));
  Serial.println(F("2) Calibrate ESC"));
  Serial.println(F("3) Run Thrust Test"));
  Serial.println(F("4) Show Motor Info"));
  Serial.println(F("5) Reset Motor Info"));
  Serial.println(F("6) Run Power Analysis Test"));
  Serial.println(F("Select option:"));
}

/* =========================================================
   LOAD CELL CALIBRATION
   ========================================================= */
void calibrateLoadCell() {
  Serial.println(F("\n--- Load Cell Calibration ---"));
  Serial.println(F("Enter known weight in grams (>=10):"));

  float weight = 0;
  while (weight < 10) {
    weight = readFloat();
    if (weight < 10) Serial.println(F("Weight too small, try again:"));
  }

  Serial.println(F("Remove all weight, press ENTER"));
  waitForEnter();
  scaleZeroOffset = scale.read_average(20);

  Serial.println(F("Place known weight, press ENTER"));
  waitForEnter();
  long loaded = scale.read_average(20);

  long span = loaded - scaleZeroOffset;
  scaleCalFactor = (float)span / weight;

  Serial.println(F("Calibration complete:"));
  Serial.print(F("Zero Offset = "));
  Serial.println(scaleZeroOffset);
  Serial.print(F("Cal Factor = "));
  Serial.println(scaleCalFactor, 6);
}

/* =========================================================
   ESC CALIBRATION
   ========================================================= */
void calibrateESC() {
  Serial.println(F("\n--- ESC CALIBRATION ---"));
  Serial.println(F("Disconnect battery, press ENTER"));
  waitForEnter();

  esc.writeMicroseconds(ESC_MAX_US);
  Serial.println(F("Connect battery, wait for tones, press ENTER"));
  waitForEnter();

  esc.writeMicroseconds(ESC_MIN_US);
  Serial.println(F("ESC calibration complete"));
}

/* =========================================================
   MOTOR INFO
   ========================================================= */
void collectMotorInfo() {
  Serial.println(F("\n--- Enter Motor Info ---"));

  Serial.print(F("Motor name: "));
  readLine(motor.name, sizeof(motor.name));

  Serial.print(F("Motor size (e.g. 2207): "));
  readLine(motor.size, sizeof(motor.size));

  Serial.print(F("Motor KV: "));
  motor.kv = readFloat();

  Serial.print(F("Prop size: "));
  readLine(motor.prop, sizeof(motor.prop));

  Serial.print(F("Battery cells (S): "));
  motor.cells = readInt();

  Serial.print(F("Battery capacity (mAh): "));
  motor.capacity = readInt();

  motorInfoValid = true;
}

void printMotorInfo() {
  if (!motorInfoValid) {
    Serial.println(F("No motor info stored."));
    return;
  }

  Serial.println(F("\n--- Current Motor Info ---"));
  Serial.print(F("Name: ")); Serial.println(motor.name);
  Serial.print(F("Size: ")); Serial.println(motor.size);
  Serial.print(F("KV: ")); Serial.println(motor.kv);
  Serial.print(F("Prop: ")); Serial.println(motor.prop);
  Serial.print(F("Battery: "));
  Serial.print(motor.cells);
  Serial.print(F("S "));
  Serial.print(motor.capacity);
  Serial.println(F("mAh"));
}

void resetMotorInfo() {
  motorInfoValid = false;
  Serial.println(F("Motor info cleared."));
}

/* =========================================================
   FILE NAME GENERATION
   ========================================================= */
void makeFilename(char* name, size_t len) {
  int index = 1;
  do {
    snprintf(name, len, "STEP%03d.CSV", index++);
  } while (SD.exists(name));
}

/* =========================================================
   POWER ANALYSIS FILE NAME GENERATION
   ========================================================= */
void makePowerFilename(char* name, size_t len) {
  int index = 1;
  do {
    snprintf(name, len, "POW%03d.CSV", index++);
  } while (SD.exists(name));
}

/* =========================================================
   RUN STEP TEST
   ========================================================= */
void runStepTest() {
  char filename[13];
  makeFilename(filename, sizeof(filename));

  dataFile = SD.open(filename, FILE_WRITE);
  if (!dataFile) {
    Serial.println(F("File open failed."));
    return;
  }

  Serial.print(F("Logging to "));
  Serial.println(filename);

  // Metadata
  dataFile.print(F("# Motor: ")); dataFile.println(motor.name);
  dataFile.print(F("# Size: ")); dataFile.println(motor.size);
  dataFile.print(F("# KV: ")); dataFile.println(motor.kv);
  dataFile.print(F("# Prop: ")); dataFile.println(motor.prop);
  dataFile.print(F("# Battery: "));
  dataFile.print(motor.cells);
  dataFile.print(F("S "));
  dataFile.print(motor.capacity);
  dataFile.println(F("mAh"));
  dataFile.print(F("# ZeroOffset: "));
  dataFile.println(scaleZeroOffset);
  dataFile.print(F("# CalFactor: "));
  dataFile.println(scaleCalFactor, 6);
  dataFile.println(F("time_s,throttle_us,force_N"));

  unsigned long testStart = millis();

  for (int pct = STEP_PERCENT_START; pct <= STEP_PERCENT_END; pct += STEP_PERCENT_INC) {
    int pwm = map(pct, 0, 100, ESC_MIN_US, ESC_MAX_US);
    esc.writeMicroseconds(pwm);

    unsigned long holdStart = millis();
    while (millis() - holdStart < SETTLE_TIME_MS) {
      unsigned long now = millis();
      float t = (now - testStart) / 1000.0;

      long raw = scale.read();
      float grams = (raw - scaleZeroOffset) / scaleCalFactor;
      float newtons = grams * 0.00980665;

      dataFile.print(t, 3);
      dataFile.print(',');
      dataFile.print(pwm);
      dataFile.print(',');
      dataFile.println(newtons, 4);

      delay(LOG_INTERVAL_MS);
    }
  }

  esc.writeMicroseconds(ESC_MIN_US);
  dataFile.close();

  Serial.println(F("Test complete."));
}

void preTestCountdown(int delaySec) {
  Serial.print(F("Pre-test delay set to "));
  Serial.print(delaySec);
  Serial.println(F(" seconds."));
  Serial.println(F("Waiting..."));

  unsigned long start = millis();

  // Wait silently until 11 seconds remain
  while ((millis() - start) < (delaySec - 11) * 1000UL) {
    delay(50);
  }

  Serial.println(F("\nTest starts in:"));

  // Final 10 second countdown
  for (int i = 10; i > 0; i--) {
    Serial.print(i);
    Serial.println(F("..."));
    delay(1000);
  }
}

/* =========================================================
   RUN POWER ANALYSIS TEST
   ========================================================= */
void runPowerAnalysisTest() {
  char filename[13];
  makePowerFilename(filename, sizeof(filename));

  dataFile = SD.open(filename, FILE_WRITE);
  if (!dataFile) {
    Serial.println(F("File open failed."));
    return;
  }

  Serial.print(F("Logging to "));
  Serial.println(filename);

  // Metadata
  dataFile.print(F("# Motor: ")); dataFile.println(motor.name);
  dataFile.print(F("# Size: ")); dataFile.println(motor.size);
  dataFile.print(F("# KV: ")); dataFile.println(motor.kv);
  dataFile.print(F("# Prop: ")); dataFile.println(motor.prop);
  dataFile.print(F("# Battery: "));
  dataFile.print(motor.cells);
  dataFile.print(F("S "));
  dataFile.print(motor.capacity);
  dataFile.println(F("mAh"));
  dataFile.print(F("# ZeroOffset: "));
  dataFile.println(scaleZeroOffset);
  dataFile.print(F("# CalFactor: "));
  dataFile.println(scaleCalFactor, 6);

  // CSV header (UPDATED)
  dataFile.println(
    F("time_s,throttle_percent,throttle_us,force_N,voltage_V,current_A,power_W,energy_mAh")
  );

  unsigned long testStart = millis();

  for (int i = 0; i < NUM_POWER_LEVELS; i++) {
    int pct = POWER_TEST_LEVELS[i];
    int pwm = map(pct, 0, 100, ESC_MIN_US, ESC_MAX_US);

    esc.writeMicroseconds(pwm);

    unsigned long holdStart = millis();
    while (millis() - holdStart < POWER_HOLD_TIME_MS) {
      unsigned long now = millis();
      float t = (now - testStart) / 1000.0;

      long raw = scale.read();
      float grams = (raw - scaleZeroOffset) / scaleCalFactor;
      float newtons = grams * 0.00980665;

      dataFile.print(t, 3);
      dataFile.print(',');
      dataFile.print(pct);
      dataFile.print(',');
      dataFile.print(pwm);
      dataFile.print(',');
      dataFile.print(newtons, 4);
      dataFile.print(',');
      dataFile.print(','); // voltage_V (manual)
      dataFile.print(','); // current_A (manual)
      dataFile.print(','); // power_W (manual)
      dataFile.println();  // energy_mAh (manual)

      delay(LOG_INTERVAL_MS);
    }

    delay(3000);
  }

  esc.writeMicroseconds(ESC_MIN_US);
  dataFile.close();

  Serial.println(F("\nPower analysis test complete."));
}


/* =========================================================
   SETUP
   ========================================================= */
void setup() {
  Serial.begin(115200);
  while (!Serial);

  Serial.println(F("\n=== THRUST STAND CONTROLLER ==="));

  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
  esc.attach(ESC_SIGNAL_PIN);
  esc.writeMicroseconds(ESC_MIN_US);

  if (!SD.begin(SD_CS_PIN)) {
    Serial.println(F("SD init failed."));
    while (1);
  }

  Serial.println(F("System ready."));
}

/* =========================================================
   MAIN LOOP
   ========================================================= */
void loop() {
  showMenu();
  int choice = readInt();

  switch (choice) {
    case 1: calibrateLoadCell(); break;
    case 2: calibrateESC(); break;
    case 3:
      if (!motorInfoValid) collectMotorInfo();
      Serial.println(F("Enter pre-test delay (seconds, >=10):"));
      int delaySec;
      do {
        delaySec = readInt();
      } while (delaySec < 10);
      preTestCountdown(delaySec);
      runStepTest();
      break;
    case 4: printMotorInfo(); break;
    case 5: resetMotorInfo(); break;
    case 6:
      if (!motorInfoValid) collectMotorInfo();

     Serial.println(F("Enter pre-test delay (seconds, >=10):"));
     int delaySecPA;
     do {
       delaySecPA = readInt();
      } while (delaySecPA < 10);

      preTestCountdown(delaySecPA);
      runPowerAnalysisTest();
      break;

    default: Serial.println(F("Invalid selection."));
  }
}
