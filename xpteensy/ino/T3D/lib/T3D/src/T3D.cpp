#include "T3D.h"

bool motorEnabled = false;
bool faultLatched = false;

namespace {
constexpr uint32_t TORQUE_WRITE_FAULT_COOLDOWN_MS = 1000;
bool torqueWriteFaultRecoveryPending = false;
uint32_t torqueWriteFaultTime = 0;
}

uint16_t modbusCRC(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;

    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];

        for (int j = 0; j < 8; j++) {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xA001;
            else
                crc >>= 1;
        }
    }

    return crc;
}

double getSingleTurnAngle(uint32_t counts) {

    return double(counts) * 360.0 / ENCODER_CPR;
}

int64_t getTotalCounts(uint32_t singleTurn,
                       int16_t multiTurn) {

    return int64_t(multiTurn) * ENCODER_CPR
           + singleTurn;
}

double getTotalAngle(uint32_t singleTurn,
                     int16_t multiTurn) {

    return double(getTotalCounts(singleTurn, multiTurn))
           * 360.0 / ENCODER_CPR;
}

bool readEncoder(uint32_t *singleTurn,
                 int16_t *multiTurn) {

    uint8_t request[8] = {
        0x01,       // Slave ID
        0x04,       // Read Input Registers
        0x00,
        0x14,       // Startadresse
        0x00,
        0x03,       // Drei Register
        0x00,
        0x00
    };

    uint16_t crc = modbusCRC(request, 6);

    request[6] = crc & 0xFF;
    request[7] = crc >> 8;

    //delay(3);

    while (Serial1.available()) {
        Serial1.read();
    }

    Serial1.write(request, sizeof(request));
    Serial1.flush();

    uint8_t response[11];

    size_t received = Serial1.readBytes(
        response, sizeof(response)
    );

    if (received != sizeof(response)) {
        return false;
    }

    if (response[0] != 0x01 ||
        response[1] != 0x04 ||
        response[2] != 0x06) {

        return false;
    }

    uint16_t receivedCRC =
        uint16_t(response[9]) |
        (uint16_t(response[10]) << 8);

    if (modbusCRC(response, 9) != receivedCRC) {
        return false;
    }

    uint16_t low =
        (uint16_t(response[3]) << 8) |
        response[4];

    uint16_t high =
        (uint16_t(response[5]) << 8) |
        response[6];

    *multiTurn = int16_t(
        (uint16_t(response[7]) << 8) |
        response[8]
    );

    *singleTurn =
        (uint32_t(high) << 16) | low;

    return true;
}

bool writeParameter(uint16_t address, int16_t value) {

    uint16_t raw = uint16_t(value);

    uint8_t request[8] = {
        0x01,
        0x06,
        uint8_t(address >> 8),
        uint8_t(address & 0xFF),
        uint8_t(raw >> 8),
        uint8_t(raw & 0xFF),
        0x00,
        0x00
    };

    uint16_t crc = modbusCRC(request, 6);

    request[6] = crc & 0xFF;
    request[7] = crc >> 8;

    while (Serial1.available()) {
        Serial1.read();
    }

    Serial1.write(request, sizeof(request));
    Serial1.flush();

    uint8_t response[8];

    size_t count = Serial1.readBytes(response, 8);

    //Serial.print("Write Response: ");

    //for (size_t i = 0; i < count; i++) {
    //    Serial.printf("%02X ", response[i]);
    //}

    //Serial.println();

    //delay(10);

    if (count != 8) {
        return false;
    }

    // Modbus 0x06 muss die Anfrage
    // unverändert zurücksenden.
    return memcmp(request, response, 8) == 0;
}

bool readParameter(uint16_t address, int16_t *value) {

    uint8_t request[8] = {
        0x01,
        0x03,
        uint8_t(address >> 8),
        uint8_t(address & 0xFF),
        0x00,
        0x01,
        0x00,
        0x00
    };

    uint16_t crc = modbusCRC(request, 6);
    request[6] = crc & 0xFF;
    request[7] = crc >> 8;

    while (Serial1.available()) {
        Serial1.read();
    }

    Serial1.write(request, sizeof(request));
    Serial1.flush();

    uint8_t response[7];
    size_t count = Serial1.readBytes(response, 7);

    if (count != 7) {
        return false;
    }

    uint16_t receivedCRC =
        response[5] | (uint16_t(response[6]) << 8);

    if (modbusCRC(response, 5) != receivedCRC) {
        return false;
    }

    if (response[0] != 1 ||
        response[1] != 3 ||
        response[2] != 2) {
        return false;
    }

    *value = int16_t(
        (uint16_t(response[3]) << 8) | response[4]
    );

    return true;
}

void printParameter(uint16_t address) {

    int16_t value;

    if (readParameter(address, &value)) {
        Serial.printf("P-%03u = %d\n", 
                      address, value);
    } else {
        Serial.printf("P-%03u = Read Error\n", 
                      address);
    }

    delay(10);
}

// Write and Check if written
bool writeChecked(uint16_t address, int16_t value) {

    if (!writeParameter(address, value)) {
        return false;
    }

    delay(10);

    int16_t actual;

    if (!readParameter(address, &actual)) {
        return false;
    }

    return actual == value;
}

void serviceTorqueWriteFaultRecovery() {
    if (!torqueWriteFaultRecoveryPending ||
        millis() - torqueWriteFaultTime < TORQUE_WRITE_FAULT_COOLDOWN_MS) {
        return;
    }

    torqueWriteFaultRecoveryPending = false;
    if (motorEnabled) {
        Serial.println(
            "Torque-write fault remains latched; motor shutdown is unconfirmed."
        );
        return;
    }

    faultLatched = false;
    Serial.println(
        "Torque-write fault cleared; toggle motor enable to restart."
    );
}


// Motor deaktivieren
bool disableMotor() {

    // Try both commands even if one fails
    bool disabled = writeChecked(98, 0);

    delay(10);

    bool zero = writeChecked(145, 0);

    if (disabled && zero) {

        motorEnabled = false;
        Serial.println("Motor deaktiviert.");
        return true;
    }

    torqueWriteFaultRecoveryPending = false;
    faultLatched = true;

    Serial.println("WARNUNG: Abschaltung nicht bestaetigt!");
    Serial.println("Unabhaengige Abschaltung verwenden!");

    return false;
}

// Enable Motor
void enableMotor() {

    if (faultLatched || motorEnabled) {
        Serial.println("Freigabe nicht moeglich.");
        return;
    }

    if (!checkConfiguration()) {
        Serial.println("Freigabe abgebrochen.");
        return;
    }

    if (!writeChecked(98, 1)) {

        Serial.println("Freigabefehler!");
        torqueWriteFaultRecoveryPending = false;
        faultLatched = true;
        disableMotor();
        return;
    }

    motorEnabled = true;

    Serial.println("Motorfreigabe geschrieben.");
}

// Konfiguration kontrollieren
bool checkConfiguration() {

    const int16_t expected[][2] = {
        {4,    2},
        {26,   1},
        {64,   0},
        {65,  10},
        {66, -10},
        {77,   0},
        {78, 100},
        {79, 100},
        {98,   0},
        {145,  0},
        {146,  0},
        {147,  0},
        {148,  0}
    };

    for (const auto &entry : expected) {

        int16_t actual;

        if (!readParameter(entry[0], &actual)) {
            Serial.printf(
                "Konfigurationslesefehler P-%03d\n",
                entry[0]
            );

            return false;
        }

        if (actual != entry[1]) {
            Serial.printf(
                "Konfigurationsfehler P-%03d: erwartet %d, gelesen %d\n",
                entry[0],
                entry[1],
                actual
            );

            return false;
        }

        delay(10);
    }

    return true;
}

// Drehmoment einstellen
void setTorquePercent(int percent) {

    if (!motorEnabled || faultLatched) {
        Serial.println("Motor nicht freigegeben!");
        return;
    }

    if (percent < -MAX_TEST_TORQUE ||
        percent >  MAX_TEST_TORQUE) {

        Serial.println("Drehmoment ausserhalb Testgrenze!");
        return;
    }

    if (!writeParameter(145, percent)) {

        Serial.println("Drehmoment-Schreibfehler!");
        faultLatched = true;
        torqueWriteFaultRecoveryPending = false;
        if (disableMotor()) {
            torqueWriteFaultTime = millis();
            torqueWriteFaultRecoveryPending = true;
        }
        return;
    }
    
}

