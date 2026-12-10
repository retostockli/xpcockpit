# MT6835 standalone Arduino library

This library reads the MT6835's 21-bit absolute angle over SPI and provides a
software zero offset.

## Teensy 4.1 wiring

| MT6835 | Teensy 4.1 |
| --- | --- |
| MOSI | 11 |
| MISO | 12 |
| SCK | 13 |
| CSN | 10 |

The driver uses the default SPI bus, SPI mode 3, MSB first, and a 1 MHz clock.

## Example

```cpp
#include <MT6835.h>

MT6835Sensor sensor(10);

void setup() {
    Serial.begin(115200);
    sensor.begin();

    if (!sensor.setZeroHere()) {
        Serial.println("MT6835 read/CRC error while setting zero.");
    }
}

void loop() {
    float absoluteDegrees;
    float zeroedDegrees;
    uint8_t status;

    if (sensor.readAngles(absoluteDegrees, zeroedDegrees, &status)) {
        Serial.printf("Absolute: %.3f deg, zeroed: %.3f deg, status: 0x%02X\n",
                      absoluteDegrees, zeroedDegrees, status);
    } else {
        Serial.println("MT6835 read/CRC error.");
    }

    delay(100);
}
```

`readAbsoluteDegrees()` returns the sensor's 0–360 degree reading.
`setZeroHere()` captures the current angle as a zero reference in MCU RAM;
`readDegrees()` returns the angle relative to that reference, wrapped to
0–360 degrees. `readAngles()` reads the sensor once and returns both readings
from the same sample.

The software zero is lost when the MCU restarts. It does not write the MT6835
registers or EEPROM. A successful read verifies the sensor's CRC; the optional
status byte reports overspeed (`STATUS_OVERSPEED`), weak magnetic field
(`STATUS_WEAK_MAGNETIC_FIELD`), and undervoltage (`STATUS_UNDERVOLTAGE`) flags.
