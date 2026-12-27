#include "HX711.h"

// HX711 wiring
const int LOADCELL_DOUT_PIN = 2;
const int LOADCELL_SCK_PIN  = 3;

HX711 scale;

// USER INPUT:
float known_weight = 1094;

void setup() {
  Serial.begin(57600);
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);

  Serial.println("----- Load Cell Calibration -----");
  Serial.println("Remove all weight from the load cell.");
  delay(5000);

  // Capture zero offset (tare baseline)
  long zero = scale.read_average(20);
  Serial.print("Zero offset = ");
  Serial.println(zero);

  Serial.println("Place the known weight on the load cell...");
  delay(5000);

  long raw_with_load = scale.read_average(20);
  Serial.print("Raw reading with weight = ");
  Serial.println(raw_with_load);

  long span = raw_with_load - zero;
  Serial.print("Span = ");
  Serial.println(span);

  float calibration_factor = (float) span / known_weight;

  Serial.print("Calibration factor (counts per gram) = ");
  Serial.println(calibration_factor, 6);

  Serial.println("\nCopy these values into your main script:");
  Serial.print("ZERO_OFFSET = "); Serial.println(zero);
  Serial.print("CAL_FACTOR = "); Serial.println(calibration_factor, 6);
}

void loop() {
  // does nothing — calibration prints once
}
