#include <Arduino.h> 
#include <Wire.h>
#include "T3D_test.h"
#include "AS5048B_test.h"
#include "MT6835_test.h"
#include "T3D.h"
#include "FFB_test.h"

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

    //AS5048B_test_init();

    MT6835_test_init();

    //T3D_test_init();

    //FFB_test_init();
 
}

void loop() {
    static bool loopTimingInitialized = false;
    static uint32_t previousLoopStartUs = 0;
    static uint32_t timingWindowStartUs = 0;
    static uint64_t totalLoopPeriodUs = 0;
    static uint32_t loopCount = 0;

    const uint32_t loopStartUs = micros();
    if (!loopTimingInitialized) {
        loopTimingInitialized = true;
        timingWindowStartUs = loopStartUs;
    } else {
        totalLoopPeriodUs += loopStartUs - previousLoopStartUs;
        ++loopCount;
    }
    previousLoopStartUs = loopStartUs;

    serviceTorqueWriteFaultRecovery();

    // T3D test main loop
    //T3D_test_main();

    // AS5048B test main loop
    //AS5048B_test_main();

    MT6835_test_main();

    // FFB test main loop
    //FFB_test_main();

	delay(0);

    const uint32_t nowUs = micros();
    if (nowUs - timingWindowStartUs >= 1000000UL) {
        if (loopCount > 0) {
            const float meanLoopPeriodMs =
                static_cast<float>(totalLoopPeriodUs) / loopCount / 1000.0f;
            Serial.printf("Mean loop period: %.3f ms\n", meanLoopPeriodMs);
        }
        timingWindowStartUs = nowUs;
        totalLoopPeriodUs = 0;
        loopCount = 0;
    }
}
