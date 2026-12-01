/*
 * climate.c
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 */

#include "climate.h"
#include "ms8607.h"

bool setupTempPressureMeasuring();
bool setupHumidityMeasuring();


measurement_err_t climate_err;

measured_values_t temp_measures;
measured_values_t humidity_measures;
measured_values_t pressure_measures;


bool setupClimateMeasuring() {
	bool ret1 = setupTempPressureMeasuring();
	bool ret2 = setupHumidityMeasuring();
	return (ret1 && ret2);
}

bool setupTempPressureMeasuring() {
	bool is_temp_setup = setupValues(&temp_measures, entity_temp);
	bool is_pressure_setup = setupValues(&pressure_measures, entity_pressure);

	return is_temp_setup && is_pressure_setup;
}

bool setupHumidityMeasuring() {
	return setupValues(&humidity_measures, entity_humidity);
}


// Vor dem Druck muss die Temperatur gemessen werden
measurement_err_t *readTempPressure(double *temp, double *pressure) {
	value_t read_value;
	
	climate_err.climate_err = ReadTemperature(&read_value);
	if (climate_err.climate_err)
		return &climate_err;

	// die Werte in temp_measures sind 1°C * 100 (100 -> 1°C)
	climate_err.value_err = addValue(&temp_measures, entity_temp, read_value);
	if (climate_err.value_err)
		return &climate_err;
	*temp = (double)read_value / 100;


	climate_err.climate_err = ReadPressure(&read_value);
	if (climate_err.climate_err)
		return &climate_err;

	climate_err.value_err = addValue(&pressure_measures, entity_pressure, read_value);
	if (climate_err.value_err)
		return &climate_err;
	*pressure = (double)read_value / 100;

	return &climate_err;
}

// humidity = relative Luftfeuchtigkeit in Promille
measurement_err_t *readHumidity(value_t *humidity) {
	int16_t read_value;

	climate_err.climate_err = MS8607ReadHumidity(&read_value);
	if (climate_err.climate_err)
		return &climate_err;

	climate_err.value_err = addValue(&humidity_measures, entity_humidity, read_value);
	if (climate_err.value_err)
		return &climate_err;
	*humidity = (value_t)(read_value / 10);

	return &climate_err;
}

double getMeanPressure() {
	value_t p = readMean(&pressure_measures);
	if (p == NOT_ENOUGH_VALUES)
		return 0;
	return (double)p / 100;
}

double getMeanTemp() {
	value_t t = readMean(&temp_measures);
	if (t == NOT_ENOUGH_VALUES)
		return 0;
	return (double)t / 100;

}

// returns: relative Luftfeuchtigkeit in Promille
value_t getMeanHumidity() {
	value_t h = readMean(&humidity_measures);
	if (h == NOT_ENOUGH_VALUES)
		return 0;
	return h / 10;
}


