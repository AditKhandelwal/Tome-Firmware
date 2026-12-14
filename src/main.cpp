// Tome firmware entry point.
// For now: prove the project builds. Prints a line over USB serial once a second.

#include <Arduino.h>

void setup() {
  Serial.begin(115200);
}

void loop() {
  Serial.println("Tome: hello");
  delay(1000);
}
