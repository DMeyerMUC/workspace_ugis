/*
 * frontend.h
 *
 *  Created on: 03.05.2022
 *      Author: samuel.henker
 */

#ifndef MODUL_FRONTEND_H_
#define MODUL_FRONTEND_H_

//device_hw
#include "hardware.h"

//shared
#include "moduldata.h"


#define FT_DISPLAY_OFF 	0
#define FT_DISPLAY_ON  	1

//Variablen
extern volatile unsigned char	m_Timer_Lampentest;

//Prototypen
void ProcessFT(void);
void InitFT_FBF(void);
void InitFT_FAT(void);

void Display_Reset_State(uint8_t state);
void HGB_State(uint8_t state);
void LedSateSichern(void);
void FT_Polling(void);
void ProcessFT_LED(void);//gemeinsam weil jede LED nur einmal
void ProcessFT_Key(void);
void ProcessFAT_FT_Key(void);//Process_..._Key einzeln weil bei FAT/FBF gibts 2
void PollingAlarmAnzeige(void);
void OnTimerKey(void);
void OnTimerLED(void);
extern uint8_t TastenLangerDruck[TastenLangerDruckAnz];//Arr mit (noch) gedrückten Tasten
extern uint8_t m_Timer_Taste5s;

void OnTimerLampentest_FBF_FT(void);

//#ifdef deviceFBF_C
void OnTimerLampentest_FBF_C(void);
void Alarmierung_LED_state(zus_t state);
void TasterEbene_LED_state(zus_t state);
void TasterSummerAb_LED_state(zus_t state);
void TasterUp_LED_state(zus_t state);
void TasterDown_LED_state(zus_t state);

//#endif


// FAT  LED-Funktionen
	void Betrieb_LED_state(zus_t state);
	void LED_Alarm_LED_state(zus_t state);
	void STOERUNG_LED_state(zus_t state);
	void Abschaltung_LED_state(zus_t state);

// Brandfall LED's
	void BrandFall_State(zus_t state);
	void Loeschenanlge_LED_State(zus_t state);

#endif

