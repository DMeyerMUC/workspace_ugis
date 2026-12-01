/*
 * output_current.h
 *
 *  Created on: 16.11.2022
 *      Author: max.schleifer
 */

#ifndef DEVICE_HW_MEASUREMENTS_OUTPUT_CURRENT_H_
#define DEVICE_HW_MEASUREMENTS_OUTPUT_CURRENT_H_

#include <stdbool.h>
#include <stdlib.h>

#include "value_handler.h"

#define READ_CHANNEL_1 GPIO_LEVEL_LOW
#define READ_CHANNEL_2 GPIO_LEVEL_HIGH

extern struct too_high_adc_val {
	uint16_t chan1_value;
	uint16_t chan2_value;
	bool is_chan1;
	bool is_chan2;
} too_high_adc_val;


// nach OVER_CURRENT_TIMEOUT ms zu hohem Ausgangsstrom wird Störung erstellt
#define OVER_CURRENT_TIMEOUT (1000 * 30)
// nach RETRY_CURRENT_OUTPUT_DELAY ms wird der Ausgang wieder eingeschaltet und
// eine weitere Messung versucht, wenn der Ausgangsstrom vorher zu hoch war
#define RETRY_CURRENT_OUTPUT_DELAY (1 * 1000)

bool setupCurrentMeasuring();

// gibt den Durschnschnittswert des Stroms in mA zurueck
value_t getMeanCurrent1();
value_t getMeanCurrent2();

// Ist Ausgang eingeschaltet?
//extern volatile bool is_output1_on;
//extern volatile bool is_output2_on;

// Ausgang 1/2 an/aus
extern void setOutput1(bool is_on);
extern void setOutput2(bool is_on);
extern bool getOutput1();
extern bool getOutput2();


extern void adc_current_callback(void *args);

/** Gibt zurueck ob ein Ueberstrom da sein koennte -> genutzt, um ggf. VdS-Spannungsmessung auszusetzen */
extern bool isOverCurrent();

extern value_t adc2a(uint16_t acd_value);

// Messen und verarbeiten der Ausgangsströme
void checkOutputCurrentsAndResetIfNecessary();


#endif /* DEVICE_HW_MEASUREMENTS_OUTPUT_CURRENT_H_ */
