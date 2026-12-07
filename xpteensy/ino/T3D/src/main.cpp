#include <Arduino.h> 
#include <Wire.h>
#include "T3D_test.h"
#include "AS5048B_test.h"

void setup() {

    Serial.begin(115200);
	while (!Serial) ; //wait until Serial ready

    Serial1.begin(115200, SERIAL_8E1);
	while (!Serial1) ; //wait until Serial1 ready
    Serial1.setTimeout(200);

    delay(1000);

	//Start Wire object. Unneeded here as this is done (optionally) by the AMS_AS5048B object (see lib code - #define USE_WIREBEGIN_ENABLED)
    Wire.begin();
    Wire.setClock(400000); // 100kHz is fine

    AS5048B_test_init();

    T3D_test_init();
 
}

void loop() {

    // T3D test main loop
    T3D_test_main();

    // AS5048B test main loop
    AS5048B_test_main();

	delay(500);

}
