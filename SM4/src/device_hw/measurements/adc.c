/*
 *  FILE        : adc.c
 *	DATE        : 02.06.2022
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: Herlitz
 *
*/


/* includes -----------------------------------------------------------------*/

#include "adc.h"

#include <stdbool.h>
#include "utils.h"
#include "output_current.h"
#include "init.h"




/* private variables --------------------------------------------------------*/
bool AdcIsOpen = false;




bool printIfAdcError(adc_err_t err) {
	// schnell zurueck, wenn kein Fehler
	if (err == ADC_SUCCESS)
		return false;
	switch (err) {
		case ADC_ERR_AD_LOCKED:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_AD_LOCKED");
			break;
		case ADC_ERR_AD_NOT_CLOSED:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_AD_NOT_CLOSED");
			break;
		case ADC_ERR_MISSING_PTR:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_MISSING_PTR");
			break;
		case ADC_ERR_INVALID_ARG:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_INVALID_ARG");
			break;
		case ADC_ERR_ILLEGAL_ARG:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_ILLEGAL_ARG");
			break;
		case ADC_ERR_SCAN_NOT_DONE:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_SCAN_NOT_DONE");
			break;
		case ADC_ERR_TRIG_ENABLED:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_TRIG_ENABLED");
			break;
		case ADC_ERR_CONDITION_NOT_MET:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_CONDITION_NOT_MET");
			break;
		case ADC_ERR_UNKNOWN:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_UNKNOWN");
			break;
		case ADC_ERR_NOT_OPEN:
			printDbgLevel(DebugAlways, "ERROR", "ADC_ERR_NOT_OPEN");
			break;
		default:
			return false;
	}
	return true;
}




//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
void AdcInit(void)
{
	// Diagnostik an
	R_GPIO_PinWrite(OUTPUT_DEN, GPIO_LEVEL_HIGH);
	//R_GPIO_PinWrite(OUTPUT_DSEL, GPIO_LEVEL_LOW);
  adc_cfg_t adc_cfg;
  adc_ch_cfg_t ch_cfg;


  if (AdcIsOpen)
  {
    R_ADC_Close(0);
    AdcIsOpen = false;
  }

#ifdef UBoutAsOutput//SH240806
  /* Open ADC for software trigger, single scan of one channel, and polling */
   adc_cfg.add_cnt    = ADC_ADD_FOUR_SAMPLES; //ADC_ADD_OFF;
   adc_cfg.alignment  = ADC_ALIGN_RIGHT;
   adc_cfg.clearing   = ADC_CLEAR_AFTER_READ_OFF;
   adc_cfg.conv_speed = ADC_CONVERT_SPEED_PCLK_DIV8;
   adc_cfg.trigger    = ADC_TRIG_SOFTWARE;
   adc_cfg.priority   = 0;                        // polling



   if (R_ADC_Open(0, ADC_MODE_SS_MULTI_CH, &adc_cfg, NULL) == ADC_SUCCESS)
   {
     AdcIsOpen = true;
     /* Specify and enable channel */
     ch_cfg.chan_mask = ADC_MASK_CH0 | ADC_MASK_CH12 | ADC_MASK_CH13;
     ch_cfg.add_mask = 0;
     if (R_ADC_Control(0, ADC_CMD_ENABLE_CHANS, &ch_cfg) != ADC_SUCCESS)
     {
 			return;
       //ADC_DBG_OUT_ERROR("ERROR(%X): R_ADC_Control(ADC_CMD_ENABLE_CHANS)\n");
     }
   }
   else
   {
 		return;
     //ADC_DBG_OUT_ERROR("ERROR(%X): R_ADC_Open()\n");
   }

   R_BSP_SoftwareDelay(5, BSP_DELAY_MILLISECS);    // Wait 5ms
#else
  adc_err_t Error;
  /* Open ADC for software trigger, continuous scan of multiple channels, and interrupts */
  adc_cfg.add_cnt    = ADC_ADD_OFF;										// immer nur ein Messwert
  adc_cfg.alignment  = ADC_ALIGN_RIGHT;
  adc_cfg.clearing   = ADC_CLEAR_AFTER_READ_ON;
  adc_cfg.conv_speed = ADC_CONVERT_SPEED_PCLK_DIV8;
  adc_cfg.trigger    = ADC_TRIG_SOFTWARE;
  adc_cfg.priority   = 15;                        // high priority

  // Nur Ausgangsstrom kontinuierlich messen
  if ((Error = R_ADC_Open(0, ADC_MODE_CONT_MULTI_CH, &adc_cfg, &adc_current_callback)) != ADC_SUCCESS)
  {
  	if (printIfAdcError(Error))
  		return;
  }

 AdcIsOpen = true;
	/* Specify and enable channel */
	ch_cfg.chan_mask = ADC_MASK_CH0 | ADC_MASK_CH12 | ADC_MASK_CH13;
	ch_cfg.add_mask = 0;//ADC_MASK_CH0;

	// Kanal setzen und Interrupt aktivieren
	if ((Error = R_ADC_Control(0, ADC_CMD_ENABLE_CHANS, &ch_cfg)) != ADC_SUCCESS) {
		if (printIfAdcError(Error))
			return;
	}

	// laengere Abtastzeit
	adc_time_t num_samples;
	num_samples.num_states = 80;
	num_samples.reg_id = ADC_SST_CH0_TO_20;			// alle Kanaele (zwischen 0 und 20)
	if ((Error = R_ADC_Control(0, ADC_CMD_SET_SAMPLE_STATE_CNT, &num_samples)) != ADC_SUCCESS) {
		if (printIfAdcError(Error))
			return;
	}

	// Messungen starten
	if ((Error = R_ADC_Control(0, ADC_CMD_SCAN_NOW, NULL)) != ADC_SUCCESS) {
		if (printIfAdcError(Error))
			return;
	}

	printDbgLevel(DebugAlways, "DBG1607 ADC            ", "initialisiert");

#endif


}

//****************************************************************************
/* @brief : ADC-Wert aus Channel lesen
 * @param : none
 * @retval: none
******************************************************************************/
adc_err_t AdcRead(adc_reg_t AdcChannel, uint16_t *AdcValue)
{
  adc_err_t Error;

  if (AdcIsOpen == false)
  {
		Error = ADC_ERR_NOT_OPEN;
		return Error;
  }

  *AdcValue = 0;

  // is scan done ?
  Error = R_ADC_Control(0, ADC_CMD_CHECK_SCAN_DONE, NULL);
  if (Error != ADC_ERR_SCAN_NOT_DONE)
  {
    /* read result */
    Error = R_ADC_Read(0, AdcChannel, AdcValue);
    if (Error != ADC_SUCCESS)
			return Error;
    else  // if success start next conversion
    {
      /* cause software trigger */
      Error = R_ADC_Control(0, ADC_CMD_SCAN_NOW, NULL);
      if (Error != ADC_SUCCESS)
				return Error;
    }
    // delay is necessary
    R_BSP_SoftwareDelay(40, BSP_DELAY_MICROSECS);    // Wait 40us

  }

  return(Error);
}

