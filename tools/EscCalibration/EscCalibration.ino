#include <Servo.h>

Servo esc;

const int ESC_PIN = 9;

// These values bracket the full PWM range
const int ESC_MIN = 1000;
const int ESC_MAX = 2000;

void setup() {
  Serial.begin(115200);
  esc.attach(ESC_PIN);

  Serial.println("=== ESC Calibration Mode ===");
  Serial.println("Do NOT connect battery until instructed.");
  Serial.println("Press ENTER to begin calibration.");
}

void loop() {
  if (Serial.available()) {
    Serial.read();

    Serial.println("Connect battery NOW!");
    delay(10000);  // give you time to plug it in

    Serial.println("Sending MAX throttle...");
    esc.writeMicroseconds(ESC_MAX);
    delay(3000);  // hold full

    Serial.println("Sending MIN throttle...");
    esc.writeMicroseconds(ESC_MIN);
    delay(3000);  // hold low

    Serial.println("Calibration done (should beep).");
    while (1);
  }
}
