#include <Arduino.h>
#include "AS5048B_test.h"
#include "AS5048B.h"

unsigned long StartTime;
unsigned long CurrentTime;
unsigned long ElapsedTime;

// initialize with I2C address (optional, standard 0x40)
//AMS_AS5048B mysensor(0x40);
AMS_AS5048B mysensor;

void AS5048B_test_init() {
    Serial.println("AS5048B Test gestartet...");
    Serial.println();
    Serial.println("Bitte warten, bis der Sensor initialisiert ist...");
    Serial.println();

    //init AMS_AS5048B object
    mysensor.begin();

    //consider the current position as zero
    mysensor.setZeroReg();

    Serial.println("Sensor initialisiert.");
    Serial.println();
}

void AS5048B_test_main() {
 
    //print to serial the raw angle and degree angle every 2 seconds
    StartTime = micros();

    double angle = mysensor.angleR(U_DEG, true);

    CurrentTime = micros();
    ElapsedTime = CurrentTime - StartTime;

    Serial.println(angle, DEC);
    Serial.printf("I2C Read Time: %i us\n", ElapsedTime);

}