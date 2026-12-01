/*
 * value_handler.h
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 */

#ifndef DEVICE_HW_MEASUREMENTS_VALUE_HANDLER_H_
#define DEVICE_HW_MEASUREMENTS_VALUE_HANDLER_H_


#include <stdint.h>
#include <stdbool.h>

#include "adc.h"
#include "ms8607.h"
#include "utils.h"


#define VALUE_T_MIN INT32_MIN
#define VALUE_T_MAX INT32_MAX
typedef int32_t value_t;

typedef enum {
	VALUE_OK = 0,
	VALUE_NO_INPUT,
	VALUE_TOO_HIGH,
	VALUE_TOO_LOW,
	WRONG_ENTITY,
	NOT_ENOUGH_VALUES = VALUE_T_MAX,
} value_err_t;

typedef struct {
	value_err_t value_err;
	adc_err_t adc_err;
	ms8607_err_t climate_err;
} measurement_err_t;

typedef enum {
	entity_input_voltage1,
	entity_input_voltage2,

	entity_output_current1,
	entity_output_current2,

	entity_temp,
	entity_pressure,
	entity_humidity,

	entity_schleichender_drahtbruch1,
	entity_schleichender_drahtbruch2,
} entity_t;

typedef enum {
	NUM_VALUES_INPUT_VOLTAGE1 = 6,
	NUM_VALUES_INPUT_VOLTAGE2 = 6,

	NUM_VALUES_OUTPUT_CURRENT1 = 10,
	NUM_VALUES_OUTPUT_CURRENT2 = 10,

	NUM_VALUES_TEMP = 20,
	NUM_VALUES_PRESSURE = 20,
	NUM_VALUES_HUMIDITY = 20,

	NUM_VALUES_SCHLEICHENDER_DRAHTBRUCH = 4,

} num_values_to_consider_t;


struct input_voltage1_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
}; 

struct input_voltage2_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
};

extern struct output_current1_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
} output_current1_limits;

extern struct output_current2_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
} output_current2_limits;

struct temp_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
};

struct pressure_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
};

struct humidity_limits {
	const value_t LOWER_LIMIT;
	const value_t UPPER_LIMIT;
};


typedef struct {
	uint8_t next_index_to_fill;
	bool is_ready;
	uint8_t num_values;
	value_t *values;
} measured_values_t;


value_err_t addValue(measured_values_t *values, entity_t entity, value_t value);
value_t readMean(measured_values_t *values);
value_t readMin(measured_values_t *values);
value_t readMax(measured_values_t *values);
value_t readLastTwoMean(measured_values_t *values);
value_t readSecondMax(measured_values_t *values);
bool setupValues(measured_values_t *values, entity_t entity);

void printDbgMeasurementError(t_DebugLevel level, char *text, measurement_err_t *err);



#endif /* DEVICE_HW_MEASUREMENTS_VALUE_HANDLER_H_ */
