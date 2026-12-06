#include <Arduino.h> 
#include <Wire.h>
#include "T3D.h"
#include "ams_as5048b.h"

#define TEST_COUNT 100

unsigned long StartTime;
unsigned long CurrentTime;
unsigned long ElapsedTime;

// initialize with I2C address (optional, standard 0x40)
//AMS_AS5048B mysensor(0x40);
AMS_AS5048B mysensor;

// Status anzeigen
void printStatus() {

    printParameter(4);
    printParameter(26);
    printParameter(64);
    printParameter(65);
    printParameter(66);
    printParameter(75);
    printParameter(77);
    printParameter(78);
    printParameter(79);
    printParameter(98);
    printParameter(145);
}

// Menue anzeigen
void printMenu() {

    Serial.println();
    Serial.println("=== T3D-L15A Torque Control ===");
    Serial.println("E             Motor freigeben");
    Serial.println("D / X         Motor deaktivieren");
    Serial.println("T2 / T5       Drehmoment positiv");
    Serial.println("T-2 / T-5     Drehmoment negativ");
    Serial.println("T0            Drehmoment 0%");
    Serial.println("B             Benchmark (nur bei deaktiviertem Motor)");
    Serial.println("R             Parameter lesen");
    Serial.println("H             Hilfe");
    Serial.println("T-Befehle benoetigen eine freigegebene Motorsteuerung (E).");
    Serial.println();
}

void printMonitor(const char* name,
                  uint16_t address,
                  float scale,
                  const char* unit) {

    int16_t raw;

    if (readParameter(address, &raw)) {

        Serial.printf(
            "%-22s %10.4f %s  (Raw: %d)\n",
            name,
            raw * scale,
            unit,
            raw
        );

    } else {

        Serial.printf(
            "%-22s Lesefehler\n",
            name
        );
    }

    delay(10);
}

void benchmark(uint8_t mode, const char* name) {

    uint32_t minTime = UINT32_MAX;
    uint32_t maxTime = 0;
    uint64_t totalTime = 0;

    uint32_t success = 0;
    uint32_t errors = 0;

    for (uint32_t i = 0; i < TEST_COUNT; i++) {

        int16_t raw;
        uint32_t singleTurn;
        int16_t multiTurn;

        bool ok = false;

        uint32_t start = micros();

        switch (mode) {

            case 0:
                ok = readParameter(0x101B, &raw);
                break;

            case 1:
                ok = readEncoder(&singleTurn, &multiTurn);
                break;

            case 2:
                ok = writeParameter(145, 0);
                break;

            case 3:
                ok = readEncoder(&singleTurn, &multiTurn);

                if (ok) {
                    delayMicroseconds(1750);
                    ok = writeParameter(145, 0);
                }
                break;
        }

        // Modbus RTU Telegrammpause
        delayMicroseconds(1750);

        uint32_t elapsed = micros() - start;

        if (ok) {

            totalTime += elapsed;

            if (elapsed < minTime) minTime = elapsed;
            if (elapsed > maxTime) maxTime = elapsed;

            success++;

        } else {

            errors++;
        }
    }

    Serial.println();
    Serial.println(name);
    Serial.println("----------------------------");

    Serial.printf("Erfolgreich: %lu\n", success);
    Serial.printf("Fehler:      %lu\n", errors);

    if (success > 0) {

        double average = double(totalTime) / success;

        Serial.printf("Minimum:     %lu us\n", minTime);
        Serial.printf("Maximum:     %lu us\n", maxTime);
        Serial.printf("Mittelwert:  %.1f us\n", average);
        Serial.printf("Frequenz:    %.2f Hz\n",
                      1000000.0 / average);
    }
}

bool torqueCommandPending = false;
int torqueCommandSign = 1;

void startBenchmark() {

    if (motorEnabled || torqueActive) {
        Serial.println("Benchmark abgebrochen: Motor ist aktiv.");
        return;
    }

    int16_t enabled;
    int16_t torque;

    if (!readParameter(98, &enabled) || enabled != 0) {

        Serial.println("ABBRUCH: Motorfreigabe nicht 0!");
        return;
    }

    delay(3);

    if (!readParameter(145, &torque) || torque != 0) {

        Serial.println("ABBRUCH: Drehmomentsollwert nicht 0!");
        return;
    }

    delay(3);

    benchmark(0, "Drehzahl lesen");
    benchmark(1, "Encoder lesen");

    // Schreibtests erst aktivieren, wenn FC06
    // als RAM-Schreibzugriff bestaetigt ist.

    // benchmark(2, "Drehmoment schreiben");
    // benchmark(3, "Encoder lesen + Drehmoment schreiben");

    Serial.println();
    Serial.println("Benchmark abgeschlossen.");
}

void handleSerialByte(uint8_t key) {

    if (torqueCommandPending) {
        if (key == '-') {
            torqueCommandSign = -1;
            return;
        }

        if (key >= '0' && key <= '9') {
            torqueCommandPending = false;
            setTorquePercent(torqueCommandSign * (key - '0')*10);
            torqueCommandSign = 1;
            return;
        }

        torqueCommandPending = false;
        torqueCommandSign = 1;
    }

    switch (key) {
        case 'E':
        case 'e':
            enableMotor();
            break;

        case 'D':
        case 'd':
        case 'X':
        case 'x':
            disableMotor();
            break;

        case 'T':
        case 't':
            torqueCommandPending = true;
            torqueCommandSign = 1;
            break;

        case 'B':
        case 'b':
            startBenchmark();
            break;

        case 'R':
        case 'r':
            printStatus();
            break;

        case 'H':
        case 'h':
            printMenu();
            break;

        case '\r':
        case '\n':
            break;

        default:
            break;
    }
}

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

    //init AMS_AS5048B object
	mysensor.begin();

	//consider the current position as zero
	mysensor.setZeroReg();

    printMenu();
}


void loop() {

    while (Serial.available()) {
        handleSerialByte(uint8_t(Serial.read()));
    }

    if (torqueActive && millis() - torqueStart >= TEST_DURATION) {
        Serial.println("Bewegungszeit abgelaufen; Motor wird deaktiviert.");
        disableMotor();
    }

    //print to serial the raw angle and degree angle every 2 seconds
    StartTime = micros();

    double angle = mysensor.angleR(U_DEG, true);

    CurrentTime = micros();
    ElapsedTime = CurrentTime - StartTime;

    Serial.println(angle, DEC);
    Serial.printf("I2C Read Time: %i us\n", ElapsedTime);

	delay(500);

}
