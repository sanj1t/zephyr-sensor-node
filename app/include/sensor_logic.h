#ifndef SENSOR_LOGIC_H
#define SENSOR_LOGIC_H

#include <stdint.h>
#include <stdbool.h>
#include "app_types.h"

#define SENSOR_NORMAL_MIN 20
#define SENSOR_NORMAL_MAX 30
#define SENSOR_FAULT_RANGE_VALUE 999
#define SENSOR_DRIFT_STEP 1

/*
 * fault_age is the number of sample periods since the active fault was
 * enabled. Only the drift fault uses it; other types ignore it.
 */
int32_t sensor_logic_generate(fault_type_t type, uint32_t seq,
                              uint32_t fault_age, int32_t *normal_value);
bool sensor_logic_should_produce(fault_type_t type);

#endif
