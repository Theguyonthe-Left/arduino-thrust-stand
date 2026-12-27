#include <Servo.h>

Servo esc;

const int ESC_PIN = 9;       // ESC signal pin (to Arduino pin 9)

// Standard PWM us values
const int ESC_MIN = 1000;    // Safe minimum throttle
const int ESC_PULSE = 1500;  // Moderate throttle for test pulses (change if desired)
const int ESC_OFF = 1000;    // Back to idle

bool motorRunning = false;

void setup() {
  Serial.begin(115200);

  // Attach ESC
  esc.attach(ESC_PIN);

  // Always start at minimum throttle
  esc.writeMicroseconds(ESC_MIN);
  delay(3000); // give ESC a moment to arm

  Serial.println("=== ESC/Motor Pulse Test ===");
  Serial.println("Type 'start' to begin pulsing motor.");
  Serial.println("Then type 'stop' to end pulsing.");
  Serial.println();
}

void loop() {
  // Check if user typed something
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim(); // remove whitespace

    if (cmd == "start" && !motorRunning) {
      Serial.println("Starting motor pulsing...");
      motorRunning = true;
    }
    else if (cmd == "stop" && motorRunning) {
      Serial.println("Stopping motor...");
      motorRunning = false;
      // Ensure safe idle
      esc.writeMicroseconds(ESC_MIN);
    }
    else {
      Serial.println("Unknown command. Type 'start' or 'stop'.");
    }
  }

  // Motor pulsing loop
  if (motorRunning) {
    // Activate motor at moderate throttle
    Serial.println("Starting motor in 15 seconds...");
    delay(15000);
    Serial.println("MOTOR ON (pulse)...");
    esc.writeMicroseconds(ESC_PULSE);
    delay(10000); // pulse on for 1.5 seconds

    // Back to idle
    Serial.println("MOTOR OFF (idle)...");
    esc.writeMicroseconds(ESC_OFF);
    delay(1500); // off for 1.5 seconds
    motorRunning = false;
    // If user wants to stop, Serial will catch next loop iteration
  }
}
