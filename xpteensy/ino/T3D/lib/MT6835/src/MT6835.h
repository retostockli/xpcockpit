#pragma once

#include <Arduino.h>
#include <SPI.h>

class MT6835Sensor {
public:
    explicit MT6835Sensor(uint8_t chipSelectPin = 10,
                          SPIClass& spiBus = SPI,
                          uint32_t spiClockHz = 1000000UL);

    void begin();

    bool readAbsoluteDegrees(float& degrees, uint8_t* status = nullptr);
    bool readDegrees(float& degrees, uint8_t* status = nullptr);
    bool readAngles(float& absoluteDegrees,
                    float& zeroedDegrees,
                    uint8_t* status = nullptr);
    bool setZeroHere();

    static constexpr uint8_t STATUS_OVERSPEED = 0x01;
    static constexpr uint8_t STATUS_WEAK_MAGNETIC_FIELD = 0x02;
    static constexpr uint8_t STATUS_UNDERVOLTAGE = 0x04;

private:
    bool readRawAngle(uint32_t& angle, uint8_t& status);
    static uint8_t calculateCrc(uint32_t angle, uint8_t status);

    SPIClass* spiBus_;
    SPISettings spiSettings_;
    uint8_t chipSelectPin_;
    bool initialized_;
    bool zeroSet_;
    uint32_t zeroAngle_;
};
