#include <Arduino.h> 

#define RATED_TORQUE 1.27324f

#define MAX_TEST_TORQUE 100
#define TEST_DURATION 5000

#define ENCODER_CPR 131072
#define DEG_PER_COUNT 360.0 / ENCODER_CPR
#define RAD_PER_COUNT 2.0 * PI / ENCODER_CPR

extern bool motorEnabled; // Declaration only; define and initialize in one source file.
extern bool torqueActive;
extern bool faultLatched;
extern uint32_t torqueStart;

uint16_t modbusCRC(const uint8_t *data, size_t len);
double getSingleTurnAngle(uint32_t counts);
int64_t getTotalCounts(uint32_t singleTurn, int16_t multiTurn);
double getTotalAngle(uint32_t singleTurn, int16_t multiTurn);   
bool readEncoder(uint32_t *singleTurn, int16_t *multiTurn);
bool writeParameter(uint16_t address, int16_t value);
bool readParameter(uint16_t address, int16_t *value);
void printParameter(uint16_t address);
bool writeChecked(uint16_t address, int16_t value);
bool disableMotor();
void enableMotor();
bool checkConfiguration();
void setTorquePercent(int percent);