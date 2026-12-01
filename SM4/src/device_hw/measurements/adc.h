/*
 *  FILE        : adc.h
 *  DATE        : 02.02.2022
 *  DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *  Version     : 1.0
 *  Author      : Herlitz
 *
*/

#ifndef ADC_H_
#define ADC_H_

#include <stdint.h>

#include <r_s12ad_rx_if.h>

#include "sm4_pin_config.h"

/*+++++++++++++++++++++++++ module configuration ++++++++++++++++++++++++++++*/


/*+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++*/

/* public typedefs ----------------------------------------------------------*/

/* public defines -----------------------------------------------------------*/
#define ADC_CHANNEL_POWER_SWITCH                ADC_REG_CH0
#define ADC_CHANNEL_IN24_0                      ADC_REG_CH13
#define ADC_CHANNEL_IN24_1                      ADC_REG_CH12

extern bool printIfAdcError(adc_err_t err);

/* prototypes for public functions ------------------------------------------*/

void AdcInit(void);
adc_err_t AdcRead(adc_reg_t AdcChannel, uint16_t *AdcValue);


#endif /* ADC_H_ */
