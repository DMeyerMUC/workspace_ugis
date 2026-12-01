/*
 * climate.h
 * Liest Temperatur, Feuchtigkeit, Druck
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 */

#ifndef DEVICE_HW_MEASUREMENTS_CLIMATE_H_
#define DEVICE_HW_MEASUREMENTS_CLIMATE_H_

#include "value_handler.h"

bool setupClimateMeasuring();

measurement_err_t *readTempPressure(double *temp, double *pressure);
measurement_err_t *readHumidity(value_t *humidity);

double getMeanPressure();
double getMeanTemp();
value_t getMeanHumidity();



#endif /* DEVICE_HW_MEASUREMENTS_CLIMATE_H_ */
