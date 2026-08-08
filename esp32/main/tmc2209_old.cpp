#include <TMCStepper.h> // Library: https://github.com/teemuatlut/TMCStepper

// Pin Definitions
#define EN_PIN           13 // Enable
#define DIR_PIN          14 // Direction
#define STEP_PIN         12 // Step
#define SERIAL_PORT      Serial2 // Using Serial2 (RX2=16, TX2=17)
#define DRIVER_ADDRESS   0b00 // TMC2209 Driver Address
#define R_SENSE          0.11f // R_Sense resistor value

TMC2209Stepper driver(&SERIAL_PORT, R_SENSE, DRIVER_ADDRESS);

void setup() {
  Serial.begin(115200);
  SERIAL_PORT.begin(115200, SERIAL_8N1, 16, 17); // RX2, TX2
  
  pinMode(EN_PIN, OUTPUT);
  pinMode(STEP_PIN, OUTPUT);
  pinMode(DIR_PIN, OUTPUT);
  
  digitalWrite(EN_PIN, LOW); // Enable Driver
  
  driver.begin();
  driver.toff(5);                // Enables driver
  driver.rms_current(600);       // Set motor RMS current (mA)
  driver.microsteps(16);         // Set microstepping
  driver.en_spreadCycle(true);   // Toggle between stealthChop and spreadCycle
  
  Serial.println("TMC2209 Initialized");
}

void loop() {
  // Simple motion example
  digitalWrite(DIR_PIN, HIGH);
  for(int i = 0; i < 3200; i++) {
    digitalWrite(STEP_PIN, HIGH);
    delayMicroseconds(500);
    digitalWrite(STEP_PIN, LOW);
    delayMicroseconds(500);
  }
  delay(1000);
  
  digitalWrite(DIR_PIN, LOW);
  for(int i = 0; i < 3200; i++) {
    digitalWrite(STEP_PIN, HIGH);
    delayMicroseconds(500);
    digitalWrite(STEP_PIN, LOW);
    delayMicroseconds(500);
  }
  delay(1000);
}
