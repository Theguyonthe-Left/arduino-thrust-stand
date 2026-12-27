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

/* ---- Matek HCS-150A analog outputs ----
   CURR_PIN = current signal output from Matek
   VOLT_PIN = voltage signal output from Matek
*/
const int CURR_PIN = A0;
const int VOLT_PIN = A1;

/* =========================================================
   ESC PARAMETERS
   ========================================================= */
const int ESC_MIN_US = 1000;
const int ESC_MAX_US = 2000;

/* =========================================================
   STEP TEST PARAMETERS
   ========================================================= */
const int STEP_PERCENT_START = 20;
const int STEP_PERCENT_END   = 75;
const int STEP_PERCENT_INC   = 5;
const unsigned long SETTLE_TIME_MS = 5000;
const unsigned long LOG_INTERVAL_MS = 50;

/* =========================================================
   POWER ANALYSIS TEST PARAMETERS
   ========================================================= */
const int POWER_TEST_LEVELS[] = {30, 50, 60, 70};
const int NUM_POWER_LEVELS =
  sizeof(POWER_TEST_LEVELS) / sizeof(int);

const unsigned long POWER_HOLD_TIME_MS = 20000;   // hold time per level
const unsigned long POWER_LEVEL_PAUSE_MS = 0;  // pause between levels

/* =========================================================
   MATEK HCS-150A / ADC CONSTANTS
   ========================================================= */
/*
  Default analog reference on common 5V Arduino boards is 5.0V.
  If you move this to a different board or use a different analog
  reference, update ADC_REF_VOLTAGE to match.

  Matek HCS-150A:
  - Curr sensitivity = 20 mV/A = 0.020 V/A
  - Volt output = Vbat / 21
*/
const float ADC_REF_VOLTAGE = 5.0f;
const int   ADC_MAX_COUNT   = 1023;

const float CURRENT_SENSITIVITY_V_PER_A = 0.020f;
const float VOLTAGE_DIVIDER_RATIO       = 21.0f;

/*
  Endurance calculation uses a usable battery fraction so you do not
  pretend the full labeled capacity is available in flight/testing.
  Change this if you want a different reserve assumption.
*/
const float USABLE_BATTERY_FRACTION = 0.90f;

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
float scaleCalFactor = 1.0f;

/* Matek current zero offset voltage */
float currentZeroOffsetVolts = 0.0f;

/* =========================================================
   MOTOR INFO STRUCT
   ========================================================= */
struct MotorInfo {
  char name[20];
  char size[10];
  float kv;
  char prop[10];
  int cells;
  int capacity_mAh;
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
   STRICT INPUT VALIDATION
   ========================================================= */
bool isStrictPositiveIntegerString(const char* s) {
  if (s[0] == '\0') return false;

  for (size_t i = 0; s[i] != '\0'; i++) {
    if (s[i] < '0' || s[i] > '9') {
      return false;
    }
  }

  return true;
}

int readBatteryCapacity() {
  char buffer[20];

  while (true) {
    Serial.print(F("Battery capacity (mAh, integer only, 100-20000): "));
    readLine(buffer, sizeof(buffer));

    if (!isStrictPositiveIntegerString(buffer)) {
      Serial.println(F("Invalid input. Enter whole-number digits only."));
      continue;
    }

    long value = atol(buffer);

    if (value < 100 || value > 20000) {
      Serial.println(F("Invalid input. Capacity must be between 100 and 20000 mAh."));
      continue;
    }

    return (int)value;
  }
}

/* =========================================================
   ADC / MATEK HELPER FUNCTIONS
   ========================================================= */
float readAnalogVoltageAveraged(int pin, int samples) {
  long sum = 0;

  for (int i = 0; i < samples; i++) {
    sum += analogRead(pin);
    delay(1);
  }

  float avgCounts = (float)sum / (float)samples;
  return avgCounts * ADC_REF_VOLTAGE / (float)ADC_MAX_COUNT;
}

void calibrateCurrentZeroOffset() {
  Serial.println(F("\n--- Current Sensor Zero Calibration ---"));
  Serial.println(F("Make sure the Matek sensor is powered and the motor is OFF."));
  Serial.println(F("No propulsion current should be flowing."));
  Serial.println(F("Press ENTER to calibrate current zero offset."));
  waitForEnter();

  currentZeroOffsetVolts = readAnalogVoltageAveraged(CURR_PIN, 200);

  Serial.print(F("Current zero offset = "));
  Serial.print(currentZeroOffsetVolts, 4);
  Serial.println(F(" V"));
}

float readBatteryVoltage() {
  float sensorVolt = readAnalogVoltageAveraged(VOLT_PIN, 8);
  return sensorVolt * VOLTAGE_DIVIDER_RATIO;
}

float readCurrentAmps() {
  float currSignalVolts = readAnalogVoltageAveraged(CURR_PIN, 8);
  float current = (currSignalVolts - currentZeroOffsetVolts) / CURRENT_SENSITIVITY_V_PER_A;

  /* Clamp tiny negative drift near zero */
  if (current < 0.0f && current > -1.0f) {
    current = 0.0f;
  }

  return current;
}

float readElectricalPowerWatts(float volts, float amps) {
  return volts * amps;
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

  float weight = 0.0f;

  while (weight < 10.0f) {
    weight = readFloat();
    if (weight < 10.0f) {
      Serial.println(F("Weight too small, try again:"));
    }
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

  motor.capacity_mAh = readBatteryCapacity();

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
  Serial.print(motor.capacity_mAh);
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
   COMMON THRUST READING
   ========================================================= */
float readForceNewtons() {
  long raw = scale.read();
  float grams = (raw - scaleZeroOffset) / scaleCalFactor;
  float newtons = grams * 0.00980665f;
  return newtons;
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

  /* Metadata */
  dataFile.print(F("# Motor: ")); dataFile.println(motor.name);
  dataFile.print(F("# Size: ")); dataFile.println(motor.size);
  dataFile.print(F("# KV: ")); dataFile.println(motor.kv);
  dataFile.print(F("# Prop: ")); dataFile.println(motor.prop);
  dataFile.print(F("# Battery: "));
  dataFile.print(motor.cells);
  dataFile.print(F("S "));
  dataFile.print(motor.capacity_mAh);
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
      float t = (now - testStart) / 1000.0f;

      float newtons = readForceNewtons();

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

/* =========================================================
   PRE-TEST COUNTDOWN
   ========================================================= */
void preTestCountdown(int delaySec) {
  Serial.print(F("Pre-test delay set to "));
  Serial.print(delaySec);
  Serial.println(F(" seconds."));
  Serial.println(F("Waiting..."));

  unsigned long start = millis();

  if (delaySec > 11) {
    while ((millis() - start) < (unsigned long)(delaySec - 11) * 1000UL) {
      delay(50);
    }
  }

  Serial.println(F("\nTest starts in:"));

  for (int i = 10; i > 0; i--) {
    Serial.print(i);
    Serial.println(F("..."));
    delay(1000);
  }
}

/* =========================================================
   POWER ANALYSIS CSV HELPERS
   ========================================================= */
void writePowerAnalysisMetadata(File &file, const char* filename) {
  file.print(F("# File: ")); file.println(filename);
  file.print(F("# Motor: ")); file.println(motor.name);
  file.print(F("# Size: ")); file.println(motor.size);
  file.print(F("# KV: ")); file.println(motor.kv);
  file.print(F("# Prop: ")); file.println(motor.prop);
  file.print(F("# Battery: "));
  file.print(motor.cells);
  file.print(F("S "));
  file.print(motor.capacity_mAh);
  file.println(F("mAh"));

  file.print(F("# ZeroOffset: "));
  file.println(scaleZeroOffset);

  file.print(F("# CalFactor: "));
  file.println(scaleCalFactor, 6);

  file.print(F("# CurrentZeroOffset_V: "));
  file.println(currentZeroOffsetVolts, 6);

  file.print(F("# ADC_REF_VOLTAGE: "));
  file.println(ADC_REF_VOLTAGE, 3);

  file.print(F("# CURRENT_SENSITIVITY_V_PER_A: "));
  file.println(CURRENT_SENSITIVITY_V_PER_A, 6);

  file.print(F("# VOLTAGE_DIVIDER_RATIO: "));
  file.println(VOLTAGE_DIVIDER_RATIO, 3);

  file.print(F("# USABLE_BATTERY_FRACTION: "));
  file.println(USABLE_BATTERY_FRACTION, 3);

  file.println(F("time_s,throttle_percent,throttle_us,force_N,voltage_V,current_A,power_W,cumulative_mAh,cumulative_Wh,block_mAh,block_Wh,endurance_min,row_type"));
}

void writePowerDataRow(
  File &file,
  float time_s,
  int throttlePercent,
  int throttleUs,
  float force_N,
  float voltage_V,
  float current_A,
  float power_W,
  float cumulative_mAh,
  float cumulative_Wh
) {
  file.print(time_s, 3);
  file.print(',');
  file.print(throttlePercent);
  file.print(',');
  file.print(throttleUs);
  file.print(',');
  file.print(force_N, 4);
  file.print(',');
  file.print(voltage_V, 3);
  file.print(',');
  file.print(current_A, 3);
  file.print(',');
  file.print(power_W, 3);
  file.print(',');
  file.print(cumulative_mAh, 3);
  file.print(',');
  file.print(cumulative_Wh, 4);
  file.print(',');
  file.print(',');
  file.print(',');
  file.print(',');
  file.println(F("DATA"));
}

void writePowerSummaryRow(
  File &file,
  float time_s,
  int throttlePercent,
  int throttleUs,
  float avgForce_N,
  float avgVoltage_V,
  float avgCurrent_A,
  float avgPower_W,
  float cumulative_mAh,
  float cumulative_Wh,
  float block_mAh,
  float block_Wh,
  float endurance_min
) {
  file.print(time_s, 3);
  file.print(',');
  file.print(throttlePercent);
  file.print(',');
  file.print(throttleUs);
  file.print(',');
  file.print(avgForce_N, 4);
  file.print(',');
  file.print(avgVoltage_V, 3);
  file.print(',');
  file.print(avgCurrent_A, 3);
  file.print(',');
  file.print(avgPower_W, 3);
  file.print(',');
  file.print(cumulative_mAh, 3);
  file.print(',');
  file.print(cumulative_Wh, 4);
  file.print(',');
  file.print(block_mAh, 3);
  file.print(',');
  file.print(block_Wh, 4);
  file.print(',');
  file.print(endurance_min, 2);
  file.print(',');
  file.println(F("SUMMARY"));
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

  writePowerAnalysisMetadata(dataFile, filename);

  float cumulative_mAh = 0.0f;
  float cumulative_Wh  = 0.0f;

  unsigned long testStart = millis();

  for (int i = 0; i < NUM_POWER_LEVELS; i++) {
    int pct = POWER_TEST_LEVELS[i];
    int pwm = map(pct, 0, 100, ESC_MIN_US, ESC_MAX_US);

    esc.writeMicroseconds(pwm);

    /* Per-block accumulators */
    float sumForce_N   = 0.0f;
    float sumVoltage_V = 0.0f;
    float sumCurrent_A = 0.0f;
    float sumPower_W   = 0.0f;
    unsigned long sampleCount = 0;

    float block_mAh = 0.0f;
    float block_Wh  = 0.0f;

    unsigned long holdStart = millis();
    unsigned long lastSampleTime = millis();

    while (millis() - holdStart < POWER_HOLD_TIME_MS) {
      unsigned long now = millis();
      unsigned long dt_ms = now - lastSampleTime;
      lastSampleTime = now;

      float dt_hr = (float)dt_ms / 3600000.0f;
      float t = (now - testStart) / 1000.0f;

      float force_N   = readForceNewtons();
      float voltage_V = readBatteryVoltage();
      float current_A = readCurrentAmps();
      float power_W   = readElectricalPowerWatts(voltage_V, current_A);

      /* Integrate energy/capacity */
      float d_mAh = current_A * 1000.0f * dt_hr;
      float d_Wh  = power_W * dt_hr;

      block_mAh += d_mAh;
      block_Wh  += d_Wh;

      cumulative_mAh += d_mAh;
      cumulative_Wh  += d_Wh;

      /* Accumulate for averages */
      sumForce_N   += force_N;
      sumVoltage_V += voltage_V;
      sumCurrent_A += current_A;
      sumPower_W   += power_W;
      sampleCount++;

      writePowerDataRow(
        dataFile,
        t,
        pct,
        pwm,
        force_N,
        voltage_V,
        current_A,
        power_W,
        cumulative_mAh,
        cumulative_Wh
      );

      delay(LOG_INTERVAL_MS);
    }

    /* Compute averages */
    float avgForce_N   = 0.0f;
    float avgVoltage_V = 0.0f;
    float avgCurrent_A = 0.0f;
    float avgPower_W   = 0.0f;

    if (sampleCount > 0) {
      avgForce_N   = sumForce_N   / (float)sampleCount;
      avgVoltage_V = sumVoltage_V / (float)sampleCount;
      avgCurrent_A = sumCurrent_A / (float)sampleCount;
      avgPower_W   = sumPower_W   / (float)sampleCount;
    }

    /* Endurance estimate from entered battery capacity */
    float endurance_min = 0.0f;

    if (avgCurrent_A > 0.01f) {
      float usableCapacity_mAh = (float)motor.capacity_mAh * USABLE_BATTERY_FRACTION;
      float avgCurrent_mA = avgCurrent_A * 1000.0f;
      endurance_min = 60.0f * usableCapacity_mAh / avgCurrent_mA;
    }

    /* Write summary row right after this throttle block */
    unsigned long summaryNow = millis();
    float summaryTime_s = (summaryNow - testStart) / 1000.0f;

    writePowerSummaryRow(
      dataFile,
      summaryTime_s,
      pct,
      pwm,
      avgForce_N,
      avgVoltage_V,
      avgCurrent_A,
      avgPower_W,
      cumulative_mAh,
      cumulative_Wh,
      block_mAh,
      block_Wh,
      endurance_min
    );

    /* Blank line between sections for readability */
    dataFile.println();

    /* Pause between levels except after the last level */
    if (i < NUM_POWER_LEVELS - 1) {
      esc.writeMicroseconds(ESC_MIN_US);
      delay(POWER_LEVEL_PAUSE_MS);
    }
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

  pinMode(CURR_PIN, INPUT);
  pinMode(VOLT_PIN, INPUT);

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
    case 1:
      calibrateLoadCell();
      break;

    case 2:
      calibrateESC();
      break;

    case 3: {
      if (!motorInfoValid) {
        collectMotorInfo();
      }

      Serial.println(F("Enter pre-test delay (seconds, >=10):"));
      int delaySec;
      do {
        delaySec = readInt();
      } while (delaySec < 10);

      preTestCountdown(delaySec);
      runStepTest();
      break;
    }

    case 4:
      printMotorInfo();
      break;

    case 5:
      resetMotorInfo();
      break;

    case 6: {
      if (!motorInfoValid) {
        collectMotorInfo();
      }

      calibrateCurrentZeroOffset();

      Serial.println(F("Enter pre-test delay (seconds, >=10):"));
      int delaySecPA;
      do {
        delaySecPA = readInt();
      } while (delaySecPA < 10);

      preTestCountdown(delaySecPA);
      runPowerAnalysisTest();
      break;
    }

    default:
      Serial.println(F("Invalid selection."));
      break;
  }
}