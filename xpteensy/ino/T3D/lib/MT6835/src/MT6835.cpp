#include "MT6835.h"

namespace {
constexpr uint32_t MT6835_COUNTS_PER_REVOLUTION = 1UL << 21;
constexpr uint32_t MT6835_ANGLE_MASK = MT6835_COUNTS_PER_REVOLUTION - 1;
constexpr uint8_t MT6835_ANGLE_READ_COMMAND = 0xA0;
constexpr uint8_t MT6835_ANGLE_REGISTER = 0x03;
}

MT6835Sensor::MT6835Sensor(uint8_t chipSelectPin,
                           SPIClass& spiBus,
                           uint32_t spiClockHz)
    : spiBus_(&spiBus),
      spiSettings_(spiClockHz, MSBFIRST, SPI_MODE3),
      chipSelectPin_(chipSelectPin),
      initialized_(false),
      zeroSet_(false),
      zeroAngle_(0) {}

void MT6835Sensor::begin() {
    pinMode(chipSelectPin_, OUTPUT);
    digitalWrite(chipSelectPin_, HIGH);
    spiBus_->begin();
    initialized_ = true;
}

bool MT6835Sensor::readAbsoluteDegrees(float& degrees, uint8_t* status) {
    float zeroedDegrees;
    return readAngles(degrees, zeroedDegrees, status);
}

bool MT6835Sensor::readDegrees(float& degrees, uint8_t* status) {
    float absoluteDegrees;
    return readAngles(absoluteDegrees, degrees, status);
}

bool MT6835Sensor::readAngles(float& absoluteDegrees,
                              float& zeroedDegrees,
                              uint8_t* status) {
    uint32_t rawAngle;
    uint8_t sensorStatus;
    if (!readRawAngle(rawAngle, sensorStatus)) {
        return false;
    }

    const uint32_t zeroedRawAngle = zeroSet_
        ? (rawAngle - zeroAngle_) & MT6835_ANGLE_MASK
        : rawAngle;
    constexpr float DEGREES_PER_COUNT =
        360.0f / static_cast<float>(MT6835_COUNTS_PER_REVOLUTION);

    absoluteDegrees = rawAngle * DEGREES_PER_COUNT;
    zeroedDegrees = zeroedRawAngle * DEGREES_PER_COUNT;
    if (status != nullptr) {
        *status = sensorStatus;
    }
    return true;
}

bool MT6835Sensor::setZeroHere() {
    uint8_t status;
    if (!readRawAngle(zeroAngle_, status)) {
        return false;
    }

    zeroSet_ = true;
    return true;
}

bool MT6835Sensor::readRawAngle(uint32_t& angle, uint8_t& status) {
    if (!initialized_) {
        return false;
    }

    uint8_t data[6] = {
        MT6835_ANGLE_READ_COMMAND,
        MT6835_ANGLE_REGISTER,
        0,
        0,
        0,
        0
    };

    spiBus_->beginTransaction(spiSettings_);
    digitalWrite(chipSelectPin_, LOW);
    spiBus_->transfer(data, sizeof(data));
    digitalWrite(chipSelectPin_, HIGH);
    spiBus_->endTransaction();

    const uint32_t receivedAngle =
        (static_cast<uint32_t>(data[2]) << 13)
        | (static_cast<uint32_t>(data[3]) << 5)
        | (data[4] >> 3);
    const uint8_t receivedStatus = data[4] & 0x07;

    if (calculateCrc(receivedAngle, receivedStatus) != data[5]) {
        return false;
    }

    angle = receivedAngle;
    status = receivedStatus;
    return true;
}

uint8_t MT6835Sensor::calculateCrc(uint32_t angle, uint8_t status) {
    uint8_t crc = 0;
    const uint8_t bytes[] = {
        static_cast<uint8_t>(angle >> 13),
        static_cast<uint8_t>(angle >> 5),
        static_cast<uint8_t>((angle << 3) | (status & 0x07))
    };

    for (uint8_t byte : bytes) {
        crc ^= byte;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) != 0
                ? static_cast<uint8_t>((crc << 1) ^ 0x07)
                : static_cast<uint8_t>(crc << 1);
        }
    }

    return crc;
}
