/*
 * value_handler.c
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 */

#include "value_handler.h"

#include <r_s12ad_rx_if.h>

#include "display.h"

#include "string.h"
#include <stdlib.h>


struct input_voltage1_limits input_voltage1_limits = {5000, 40000};
struct input_voltage2_limits input_voltage2_limits = {5000, 40000};

struct output_current1_limits output_current1_limits = {0, 800};
struct output_current2_limits output_current2_limits = {0, 800};

struct humidity_limits humidity_limits = {0, INT32_MAX};
struct pressure_limits pressure_limits = {0, INT32_MAX};
struct temp_limits temp_limits = {-2000, 5000};	// -20 - 50°C


value_err_t addValue(measured_values_t *values, entity_t entity, value_t value) {
	value_err_t ret = VALUE_OK;

	switch (entity) {
		case entity_input_voltage1:
			if (value > input_voltage1_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value == 0)
				ret = VALUE_NO_INPUT;
			else if (value < input_voltage1_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_input_voltage2:
			if (value > input_voltage2_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value == 0)
				ret = VALUE_NO_INPUT;
			else if (value < input_voltage2_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_output_current1:
			if (value > output_current1_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value < output_current1_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_output_current2:
			if (value > output_current2_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value < output_current2_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_temp:
			if (value > temp_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value < temp_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_humidity:
			if (value > humidity_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value < humidity_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_pressure:
			if (value > pressure_limits.UPPER_LIMIT)
				ret = VALUE_TOO_HIGH;
			else if (value < pressure_limits.LOWER_LIMIT)
				ret = VALUE_TOO_LOW;
			else
				ret = VALUE_OK;
			break;

		case entity_schleichender_drahtbruch1:
		case entity_schleichender_drahtbruch2:
			ret = VALUE_OK;
			break;

		default:
			ret = WRONG_ENTITY;
			break;
	}


	// Nur Werte einfuegen, die okay sind, ausser bei Spannung
	if (ret != VALUE_OK && entity != entity_input_voltage1 && entity != entity_input_voltage2)
		return ret;

	// bei Spannung Werte einfuegen, die okay sind oder die 0 sind
	if ((entity == entity_input_voltage1 || entity == entity_input_voltage2) 
			&& (ret == VALUE_TOO_HIGH || ret == VALUE_TOO_LOW))
		return ret;

	// die Struktur ist jetzt voll gefuellt
	if (!values->is_ready && values->next_index_to_fill == values->num_values - 1)
		values->is_ready = true;

	values->values[values->next_index_to_fill] = value;
	values->next_index_to_fill = (values->next_index_to_fill + 1) % values->num_values;

	return ret;
}


value_t readMean(measured_values_t *values) {
	// Datenstruktur noch nicht voll 
	if (!values->is_ready)
		return NOT_ENOUGH_VALUES;

	value_t value_sum = 0;

	for (uint8_t i = 0; i < values->num_values; i++)
		value_sum += values->values[i];

	return (value_t)(value_sum / values->num_values);

}

value_t readMin(measured_values_t *values) {
	// Datenstruktur noch nicht voll
	if (!values->is_ready)
		return NOT_ENOUGH_VALUES;

	value_t value_min = VALUE_T_MAX;

	for (uint8_t i = 0; i < values->num_values; i++) {
		if (values->values[i] < value_min)
			value_min = values->values[i];
	}

	return value_min;
}

value_t readMax(measured_values_t *values) {
	// Datenstruktur noch nicht voll
	if (!values->is_ready)
		return NOT_ENOUGH_VALUES;

	value_t value_max = VALUE_T_MIN;

	for (uint8_t i = 0; i < values->num_values; i++) {
		if (values->values[i] > value_max)
			value_max = values->values[i];
	}

	return value_max;
}

value_t readLastTwoMean(measured_values_t *values) {
	// Noch nicht genug Werte
	if ((!values->is_ready && values->next_index_to_fill < 2) || values->num_values < 2)
		return NOT_ENOUGH_VALUES;

	value_t mean = 0;

	if (values->next_index_to_fill == 0) {
		mean += values->values[values->num_values - 1];
		mean += values->values[values->num_values - 2];
	} else if (values->next_index_to_fill == 1) {
		mean += values->values[0];
		mean += values->values[values->num_values - 1];
	} else {
		mean += values->values[values->next_index_to_fill - 1];
		mean += values->values[values->next_index_to_fill - 2];
	}

	return (value_t)(mean / 2);
}

value_t readSecondMax(measured_values_t *values) {
	// Noch nicht genug Werte
	if (!values->is_ready)
		return NOT_ENOUGH_VALUES;

	value_t value_max = VALUE_T_MIN;
	value_t value_second_max = VALUE_T_MIN;

	for (uint8_t i = 0; i < values->num_values; i++) {
		if (values->values[i] >= value_max) {
			value_second_max = value_max;
			value_max = values->values[i];
		}
	}
	return value_second_max;
}


bool setupValues(measured_values_t *values, entity_t entity) {
	values->next_index_to_fill = 0;
	values->is_ready = false;

	switch (entity) {
		case entity_input_voltage1:
			values->num_values = NUM_VALUES_INPUT_VOLTAGE1;
			break;
		case entity_input_voltage2:
			values->num_values = NUM_VALUES_INPUT_VOLTAGE2;
			break;
		case entity_output_current1:
			values->num_values = NUM_VALUES_OUTPUT_CURRENT1;
			break;
		case entity_output_current2:
			values->num_values = NUM_VALUES_OUTPUT_CURRENT2;
			break;
		case entity_temp:
			values->num_values = NUM_VALUES_TEMP;
			break;
		case entity_pressure:
			values->num_values = NUM_VALUES_PRESSURE;
			break;
		case entity_humidity:
			values->num_values = NUM_VALUES_HUMIDITY;
			break;
		case entity_schleichender_drahtbruch1:
			values->num_values = NUM_VALUES_SCHLEICHENDER_DRAHTBRUCH;
			break;
		case entity_schleichender_drahtbruch2:
			values->num_values = NUM_VALUES_SCHLEICHENDER_DRAHTBRUCH;
			break;
		default:
			return false;
	}


	values->values = (value_t *)malloc(values->num_values * sizeof(value_t));

	if (values->values == NULL)
		return false;

	memset(values->values, 0, values->num_values * sizeof(value_t));

	return true;
}


void printDbgMeasurementError(t_DebugLevel level, char *text, measurement_err_t *err) {
	if (err->adc_err) {
		switch(err->adc_err) {
			case ADC_ERR_NOT_OPEN:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_NOT_OPEN");
			break;
			case ADC_ERR_AD_LOCKED:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_AD_LOCKED");
				break;
			case ADC_ERR_AD_NOT_CLOSED:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_AD_NOT_CLOSED");
				break;
			case ADC_ERR_MISSING_PTR:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_MISSING_PTR");
				break;
			case ADC_ERR_INVALID_ARG:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_INVALID_ARG");
				break;
			case ADC_ERR_ILLEGAL_ARG:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_ILLEGAL_ARG");
				break;
			case ADC_ERR_SCAN_NOT_DONE:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_SCAN_NOT_DONE");
				break;
			case ADC_ERR_TRIG_ENABLED:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_TRIG_ENABLED");
				break;
			case ADC_ERR_CONDITION_NOT_MET:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_CONDITION_NOT_MET");
				break;
			case ADC_ERR_UNKNOWN:
				printDbgLevel(level, text, "ADC-Fehler: ADC_ERR_UNKNOWN");
				break;
			default:
				printDbgLevel(level, text, "ADC-Fehler: Kein gültiger ADC API error code");
				break;
		}
	}

	if (err->value_err) {
		switch (err->value_err) {
			case VALUE_TOO_HIGH:
				printDbgLevel(level, text, "Messergebnis: Wert zu hoch");
				break;
			case VALUE_TOO_LOW:
				printDbgLevel(level, text, "Messergebnis: Wert zu niedrig");
				break;
			case WRONG_ENTITY:
				printDbgLevel(level, text, "Messfehler: Kein gültiges Messsubjekt");
				break;
			case NOT_ENOUGH_VALUES:
				printDbgLevel(level, text, "Noch nicht genügend Messergebnisse für eine Auswertung");
				break;
			case VALUE_NO_INPUT:
				printDbgLevel(level, text, "Eingabe aus (z.B. keine Spannung angelegt)");
				break;
			default:
				printDbgLevel(level, text, "Unbekannter Messfehler");
				break;
		}	
	}
}
