#include <Arduino.h>
#include <MT6835.h>
#include "MT6835_test.h"

namespace {
MT6835Sensor sensor(10, SPI, 5000000UL); // Chip select pin 10, SPI bus, 5 MHz clock
bool sensorReady = false;
uint32_t lastPrintTime = 0;
constexpr uint32_t PRINT_INTERVAL_MS = 500;
}

void MT6835_test_init() {
    sensor.begin();

    if (!sensor.setZeroHere()) {
        Serial.println("MT6835 read/CRC error while setting zero.");
        return;
    }

    sensorReady = true;
    Serial.println("MT6835 initialized; current position is zero.");
}

void MT6835_test_main() {
    if (!sensorReady) {
        return;
    }

    const uint32_t now = millis();
    float absoluteDegrees;
    float zeroedDegrees;
    uint8_t status;
    const bool readSucceeded =
        sensor.readAngles(absoluteDegrees, zeroedDegrees, &status);

    if (now - lastPrintTime < PRINT_INTERVAL_MS) {
        return;
    }
    lastPrintTime = now;

    if (!readSucceeded) {
        Serial.println("MT6835 read/CRC error.");
        return;
    }

    Serial.printf(
        "MT6835 absolute: %.3f deg, zeroed: %.3f deg, status: 0x%02X\n",
        absoluteDegrees,
        zeroedDegrees,
        status
    );
}
