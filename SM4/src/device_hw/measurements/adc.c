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
#include "timer.h"




/* private variables --------------------------------------------------------*/
volatile bool AdcIsOpen = false;

#ifndef UBoutAsOutput
// Ein Scan alle 5 ms, abwechselnd je Ausgang: nominal 100 Stromwerte/s je Ausgang.
static const uint32_t ADC_SCAN_INTERVAL_MS = 5;
static const uint8_t ADC_SAMPLE_STATE_COUNT = 156;

static timer_t m_TimerAdcScan = INIT_TIMER;

static void adc_scan_callback(void *args) {
	adc_cb_args_t *cb_args = (adc_cb_args_t *)args;
	if (!AdcIsOpen || cb_args->event != ADC_EVT_SCAN_COMPLETE)
		return;

	adc_current_callback(args);
	// Erst nach der Auswertung und dem Kanalwechsel den Abstand neu beginnen.
	ReStartTimer(m_TimerAdcScan);
}

static void onTimerAdcScan(void) {
	// Bis zum Abschlussinterrupt keinen weiteren Scan starten, auch bei Verzug.
	StoppTimer(m_TimerAdcScan);
	if (!AdcIsOpen)
		return;

	prepareCurrentMeasurement();
	if (R_ADC_Control(0, ADC_CMD_SCAN_NOW, NULL) != ADC_SUCCESS)
		ReStartTimer(m_TimerAdcScan);
}
#endif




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
    AdcIsOpen = false;
    R_ADC_Close(0);
  }
#ifndef UBoutAsOutput
  if (m_TimerAdcScan != INIT_TIMER) {
	StoppTimer(m_TimerAdcScan);
	KillTimer(&m_TimerAdcScan);
  }
#endif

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
     ch_cfg.add_mask = ADC_MASK_CH12 | ADC_MASK_CH13;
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
  // Mindestens ein voller Millisekundentakt zum Einschwingen nach Kanalwechsel.
  if (ADC_SCAN_INTERVAL_MS < 2) {
	printDbgLevel(DebugError, "ADC Fehler", "Messintervall < 2 ms");
	return;
  }
  // Zeitgesteuerte Einzeldurchlaeufe mit Abschlussinterrupt.
  adc_cfg.add_cnt    = ADC_ADD_FOUR_SAMPLES;										// Eingangsspannungen vierfach aufaddieren
  adc_cfg.alignment  = ADC_ALIGN_RIGHT;
  // Mehrfaches Lesen zwischen zwei Scans darf keine falschen Nullwerte liefern.
  adc_cfg.clearing   = ADC_CLEAR_AFTER_READ_OFF;
  adc_cfg.conv_speed = ADC_CONVERT_SPEED_PCLK_DIV8;
  adc_cfg.trigger    = ADC_TRIG_SOFTWARE;
  adc_cfg.priority   = 15;                        // high priority

  // Ausgangsstrom und beide Eingangsspannungen gemeinsam erfassen.
  if ((Error = R_ADC_Open(0, ADC_MODE_SS_MULTI_CH, &adc_cfg, &adc_scan_callback)) != ADC_SUCCESS)
  {
	printIfAdcError(Error);
	return;
  }

	/* Specify and enable channel */
	ch_cfg.chan_mask = ADC_MASK_CH0 | ADC_MASK_CH12 | ADC_MASK_CH13;
	ch_cfg.add_mask = ADC_MASK_CH12 | ADC_MASK_CH13;

	// Kanal setzen und Interrupt aktivieren
	if ((Error = R_ADC_Control(0, ADC_CMD_ENABLE_CHANS, &ch_cfg)) != ADC_SUCCESS) {
		printIfAdcError(Error);
		goto adc_init_failed;
	}

	// laengere Abtastzeit
	adc_time_t num_samples;
	num_samples.num_states = ADC_SAMPLE_STATE_COUNT;
	num_samples.reg_id = ADC_SST_CH0_TO_20;			// alle Kanaele (zwischen 0 und 20)
	if ((Error = R_ADC_Control(0, ADC_CMD_SET_SAMPLE_STATE_CNT, &num_samples)) != ADC_SUCCESS) {
		printIfAdcError(Error);
		goto adc_init_failed;
	}

	// SetTimer startet sofort; bis zur fertigen Initialisierung bleibt AdcIsOpen false.
	m_TimerAdcScan = SetTimer(ADC_SCAN_INTERVAL_MS, onTimerAdcScan);
	if (m_TimerAdcScan == INIT_TIMER || m_TimerAdcScan >= TIMER_MAX) {
		m_TimerAdcScan = INIT_TIMER;
		printDbgLevel(DebugError, "ADC Fehler", "Kein freier Messtimer");
		goto adc_init_failed;
	}
	StoppTimer(m_TimerAdcScan);
	AdcIsOpen = true;

	// Anfangsauswahl nur hier setzen; danach wechselt allein der Abschlussinterrupt.
	R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);

	// Ersten Scan sofort starten; der Abschlussinterrupt startet den Messtimer.
	prepareCurrentMeasurement();
	if ((Error = R_ADC_Control(0, ADC_CMD_SCAN_NOW, NULL)) != ADC_SUCCESS) {
		printIfAdcError(Error);
		goto adc_init_failed;
	}

	// Die Eingangsspannungen muessen beim folgenden Hardware-Setup bereits vorliegen.
	// Bei 156 Abtasttakten braucht der erste Scan mehr als 100 us.
	R_BSP_SoftwareDelay(200, BSP_DELAY_MICROSECS);

	printDbgLevel(DebugAlways, "DBG1607 ADC            ", "initialisiert");
	return;

adc_init_failed:
	AdcIsOpen = false;
	R_ADC_Close(0);
	if (m_TimerAdcScan != INIT_TIMER) {
		StoppTimer(m_TimerAdcScan);
		KillTimer(&m_TimerAdcScan);
	}

#endif


}

// Nur nach erfolgreichem ADC-Setup und (bei Stromueberwachung) Timeranlage bereit.
bool AdcIsReady(void) {
	return AdcIsOpen;
}

