#pragma once

#include <Arduino.h>

#include "PowerReading.h"
#include "SensorReading.h"

namespace PayloadBuilder {

String buildMeasurement(const SensorReading& reading,
                        const String& timestampIso8601);

String buildStatus(const char* status);

// Payload del tópico meteo/power/<node_id> (producer "power").
String buildPower(const PowerReading& reading, const String& timestampIso8601);

}  // namespace PayloadBuilder
