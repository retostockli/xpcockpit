#include <Arduino.h>
#include <math.h>
#include "T3D.h"
#include "AS5048B.h"
#include "FFB_test.h"

#define MOTOR_ENABLE_PIN 16

constexpr int16_t MAX_MOTOR_SPEED_RPM = 100;
constexpr double GEAR_RATIO = 5.0;
constexpr double TARGET_ANGLE_DEG = 0.0;
constexpr double MAX_RETURN_SPEED_DEG_PER_SEC = 90.0;
constexpr double BRAKING_DISTANCE_DEG = 5.0;
constexpr double TARGET_TOLERANCE_DEG = 0.5;
constexpr double DEAD_BAND_DEG = 2.0;
constexpr int MIN_TORQUE_PERCENT = 2;
constexpr double MAX_TORQUE_ANGLE_DEG = 40.0;
constexpr int MAX_TORQUE_PERCENT = 90;
constexpr int TORQUE_DIRECTION = -1;
constexpr double DAMPING_PERCENT_PER_DEG_PER_SEC = 0.1;
constexpr double SPEED_LIMIT_BLEND_RANGE_DEG_PER_SEC = 5.0;
constexpr double SPEED_LIMIT_BRAKE_KP = 2.0;
constexpr double VELOCITY_FILTER_TIME_CONSTANT_SEC = 0.2;
constexpr uint32_t DIAGNOSTIC_INTERVAL_MS = 500;

bool MOTOR_ENABLED = false;
AMS_AS5048B ffbSensor;
int lastTorqueCommandPercent = 0;
bool torqueCommandInitialized = false;
uint32_t lastTorqueCommandTime = 0;
uint32_t lastDiagnosticTime = 0;
double previousAngleErrorDeg = 0.0;
double filteredAngularVelocityDegPerSec = 0.0;
uint32_t previousAngleTime = 0;
bool previousAngleInitialized = false;

double wrapAngleError(double angleDeg) {
    double errorDeg = fmod(angleDeg + 180.0, 360.0);
    if (errorDeg < 0.0) {
        errorDeg += 360.0;
    }
    return errorDeg - 180.0;
}

double calculateSpeedLimit(double errorDeg) {
    const double distanceToTargetDeg = fabs(errorDeg);
    if (distanceToTargetDeg <= TARGET_TOLERANCE_DEG) {
        return 0.0;
    }

    const double distanceToStopDeg =
        distanceToTargetDeg - TARGET_TOLERANCE_DEG;
    const double effectiveBrakingDistanceDeg =
        BRAKING_DISTANCE_DEG - TARGET_TOLERANCE_DEG;
    const double maximumDeceleration =
        MAX_RETURN_SPEED_DEG_PER_SEC * MAX_RETURN_SPEED_DEG_PER_SEC
        / (2.0 * effectiveBrakingDistanceDeg);
    const double targetSpeed = fmin(
        MAX_RETURN_SPEED_DEG_PER_SEC,
        sqrt(2.0 * maximumDeceleration * distanceToStopDeg)
    );
    return targetSpeed;
}

double calculateSpringTorque(double errorDeg) {
    const double absoluteErrorDeg = fabs(errorDeg);
    if (absoluteErrorDeg < DEAD_BAND_DEG) {
        return 0.0;
    }

    const double magnitude = absoluteErrorDeg >= MAX_TORQUE_ANGLE_DEG
        ? MAX_TORQUE_PERCENT
        : MIN_TORQUE_PERCENT
            + (absoluteErrorDeg - DEAD_BAND_DEG)
                * (MAX_TORQUE_PERCENT - MIN_TORQUE_PERCENT)
                / (MAX_TORQUE_ANGLE_DEG - DEAD_BAND_DEG);
    return errorDeg > 0.0 ? -magnitude : magnitude;
}

int calculateTorquePercent(double errorDeg,
                           double actualSpeedDegPerSec,
                           double speedLimitDegPerSec) {
    const double springTorque = calculateSpringTorque(errorDeg)
        - DAMPING_PERCENT_PER_DEG_PER_SEC * actualSpeedDegPerSec;
    const double directionToTarget = errorDeg > 0.0
        ? -1.0
        : errorDeg < 0.0
            ? 1.0
            : actualSpeedDegPerSec >= 0.0 ? 1.0 : -1.0;
    const double speedTowardTarget =
        directionToTarget * actualSpeedDegPerSec;

    double torquePercent;
    if (speedTowardTarget <=
        speedLimitDegPerSec - SPEED_LIMIT_BLEND_RANGE_DEG_PER_SEC) {
        torquePercent = springTorque;
    } else if (speedTowardTarget < speedLimitDegPerSec) {
        const double springScale =
            (speedLimitDegPerSec - speedTowardTarget)
            / SPEED_LIMIT_BLEND_RANGE_DEG_PER_SEC;
        torquePercent = springTorque * springScale;
    } else {
        const double overspeed =
            speedTowardTarget - speedLimitDegPerSec;
        const double brakingTorque = fmin(
            MAX_TORQUE_PERCENT,
            SPEED_LIMIT_BRAKE_KP * overspeed
        );
        torquePercent = -directionToTarget * brakingTorque;
    }

    if (torquePercent > MAX_TORQUE_PERCENT) {
        torquePercent = MAX_TORQUE_PERCENT;
    } else if (torquePercent < -MAX_TORQUE_PERCENT) {
        torquePercent = -MAX_TORQUE_PERCENT;
    }

    return TORQUE_DIRECTION * static_cast<int>(lround(torquePercent));
}

void FFB_test_init() {
    Serial.println("FFB Test gestartet...");
    Serial.println();
    Serial.println("Bitte warten, bis der FFB initialisiert ist...");
    Serial.println();

    Serial.println("Motor-Konfiguration beim Start pruefen...");
    if (!checkConfiguration()) {
        Serial.println(
            "Konfiguration ungueltig; sie wird vor Motorfreigabe erneut geprueft."
        );
    } else {
        Serial.println("Motor-Konfiguration OK.");
    }

    Serial.printf(
        "Maximale Motordrehzahl auf %d rpm setzen...\n",
        MAX_MOTOR_SPEED_RPM
    );
    if (!writeChecked(78, MAX_MOTOR_SPEED_RPM)) {
        Serial.println("Fehler beim Setzen von P-078; Motorfreigabe gesperrt.");
        faultLatched = true;
    }

    pinMode(MOTOR_ENABLE_PIN, INPUT_PULLUP);
    ffbSensor.begin();

    //consider the current position as zero
    ffbSensor.setZeroReg();

    Serial.println("FFB initialisiert.");
    Serial.println();
}

void FFB_test_main() {
    if (digitalRead(MOTOR_ENABLE_PIN) == LOW) {
        if (!MOTOR_ENABLED) {
            MOTOR_ENABLED = true;
            enableMotor();
            Serial.println(
                motorEnabled
                    ? "Motor ist aktiviert."
                    : "Motorfreigabe fehlgeschlagen."
            );
            previousAngleInitialized = false;
            filteredAngularVelocityDegPerSec = 0.0;
        }
    } else {
        if (MOTOR_ENABLED) {
            MOTOR_ENABLED = false;
            disableMotor();
            Serial.println("Motor ist deaktiviert.");
            torqueCommandInitialized = false;
            previousAngleInitialized = false;
            filteredAngularVelocityDegPerSec = 0.0;
        }
        return;
    }

    if (!motorEnabled || faultLatched) {
        return;
    }

    const uint32_t now = millis();
    const double angleDeg = ffbSensor.angleR(U_DEG, true);
    const double angleErrorDeg = wrapAngleError(angleDeg - TARGET_ANGLE_DEG);
    double elapsedSeconds = 0.0;
    if (previousAngleInitialized) {
        const uint32_t elapsedMs = now - previousAngleTime;
        if (elapsedMs > 0) {
            elapsedSeconds = elapsedMs / 1000.0;
            const double angleDeltaDeg = wrapAngleError(
                angleErrorDeg - previousAngleErrorDeg
            );
            const double angularVelocityDegPerSec =
                angleDeltaDeg / elapsedSeconds;
            const double filterAlpha = elapsedSeconds
                / (VELOCITY_FILTER_TIME_CONSTANT_SEC + elapsedSeconds);
            filteredAngularVelocityDegPerSec += filterAlpha
                * (angularVelocityDegPerSec - filteredAngularVelocityDegPerSec);
        }
    } else {
        previousAngleInitialized = true;
        filteredAngularVelocityDegPerSec = 0.0;
    }
    previousAngleErrorDeg = angleErrorDeg;
    previousAngleTime = now;

    const double speedLimitDegPerSec = calculateSpeedLimit(angleErrorDeg);
    const int torquePercent = calculateTorquePercent(
        angleErrorDeg,
        filteredAngularVelocityDegPerSec,
        speedLimitDegPerSec
    );
    const double idealOutputTorqueNm =
        RATED_TORQUE * torquePercent / 100.0 * GEAR_RATIO;
    const bool refreshTorque = now - lastTorqueCommandTime >= TEST_DURATION / 2;

    if (!torqueCommandInitialized ||
        torquePercent != lastTorqueCommandPercent ||
        refreshTorque) {
        setTorquePercent(torquePercent);
        if (motorEnabled && !faultLatched) {
            lastTorqueCommandPercent = torquePercent;
            lastTorqueCommandTime = now;
            torqueCommandInitialized = true;
        }
    }

    if (now - lastDiagnosticTime >= DIAGNOSTIC_INTERVAL_MS) {
        printf("Angle: %.2f deg, Error: %.2f deg, Speed Limit: %.2f deg/s, "
               "Actual Speed: %.2f deg/s, Torque: %d%%, "
               "Ideal output torque: %.2f Nm\n",
               angleDeg, angleErrorDeg, speedLimitDegPerSec,
               filteredAngularVelocityDegPerSec, torquePercent,
               idealOutputTorqueNm);
        lastDiagnosticTime = now;
    }
}
