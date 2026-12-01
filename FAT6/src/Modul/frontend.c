/*
 * FAT_FT.c
 *
 *  Created on: 03.05.2022
 *      Author: samuel.henker
 *
 * allgemeine Funktionen in FAT und FBF-C-Frontend
 *
 * SH220504 alles allgemeine von FBF_C, FAT_FT hier rein, vorbereitet fuer FBF_FT und SIT
 *
 */
#include "init.h"

#include <stdint.h>


#include "fbf.h"

//device_HW
#include "hardware.h"
#include "display.h"

//shared
#include "syscon.h"
#include "anzeige.h"
#include "moduldata.h"
#include "timer.h"
#include "frontend.h"
#include "BMZ_Interface.h"
#include "watchdog.h"


void InitFBF_C(void)
{
}

//TODO bei FAT&FBF beide pollen!!###
void FT_Polling(void)
{
}


void ProcessFT(void)
{
}

void InitFT_FBF(void)
{
}

void InitFT_FAT(void)
{
}


void OnTimerKey(void)//20ms TasteFT in Receivebuffer COM9 abholen
{
}

void OnTimerLED(void)//100ms LED->FT
{
}

void PollingAlarmAnzeige(void)
{
}

void ProcessFT_LED(void)//LED aus Array -> schalten (FAT, SIT, FBF_C...)
{
}


void ProcessFT_Key(void)//FBF_C, FAT, SIT...
{
}



//LED-Funktionen------------------------------------------------------------------------------------------------------------------
void Betrieb_LED_state(zus_t state)
{
}

void Alarmierung_LED_state(zus_t state)
{
}

// Tasten fuer FAT Funktionen
void TasterUp_LED_state(zus_t state) {
	SetLed(LED_FAT_KeyDown, state);
}

void TasterDown_LED_state(zus_t state) {
	SetLed(LED_FAT_KeyUp, state);
}

void TasterEbene_LED_state(zus_t state) {
	SetLed(LED_FAT_KeyLevel, state);
}

void TasterSummerAb_LED_state(zus_t state)
{
}

void LED_Alarm_LED_state(zus_t state) {
	SetLed(LED_FAT_Alarm, state);
}

void STOERUNG_LED_state(zus_t state) {
	SetLed(LED_FAT_Stoer, state);
}

void Abschaltung_LED_state(zus_t state) {
	SetLed(LED_FAT_Ab, state);
}

// Brandfall LED's
void BrandFall_State(zus_t state)
{
}
void Loeschenanlge_LED_State(zus_t state)
{
}
//#endif

#ifdef deviceFBF_FT
void UE_Ausg_LED_State(uint8_t state)
{
	LedState[LED_UE_Ausg]=state;//sichern
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_UEAusg_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_UEAusg_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_UEAusg_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_UEAusg_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
void BMZ_Rueck_LED_State(uint8_t state)
{
	LedState[LED_BMZ_Rueck]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_BMZRueck_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_BMZRueck_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_BMZRueck_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_BMZRueck_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
void Akustik_LED_State(uint8_t state)
{
	LedState[LED_Akustik]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_AkustikAb_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_AkustikAb_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_AkustikAb_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_AkustikAb_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
void UE_Ab_LED_State(uint8_t state)
{
	LedState[LED_UE_Ab]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_UEAb_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_UEAb_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_UEAb_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_UEAb_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
//LEDs in den Tasten FBF
void FBF_KeyUEAb_LED_State(uint8_t state)
{
	LedState[LED_Key_UE_Ab]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_KeyUEAb_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_KeyUEAb_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_KeyUEAb_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_KeyUEAb_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
void FBF_KeyAkustikAb_LED_State(uint8_t state)
{
	LedState[LED_Key_AK]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_KeyAkustikAb_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_KeyAkustikAb_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_KeyAkustikAb_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_KeyAkustikAb_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
void FBF_KeyBrandfallAb_LED_State(uint8_t state)
{
	LedState[LED_Key_BF]=state;//SH220225
	R_BSP_InterruptsDisable();
	switch(state)
	{
	case tLED_OFF:
		CommTxArr(COM9, FBF_KeyBrandfallAb_LED_OFF, 16);
		break;
	case tLED_ON:
		CommTxArr(COM9, FBF_KeyBrandfallAb_LED_ON, 16);
		break;
	case tLED_1HZ:
		CommTxArr(COM9, FBF_KeyBrandfallAb_LED_1khz, 16);
		break;
	case FLED_2HZ:
		CommTxArr(COM9, FBF_KeyBrandfallAb_LED_2khz, 16);
		break;
	default:
		break;
	}
	R_BSP_InterruptsEnable();
}
#endif


void LedStateRuecksichern(void)
{
}

//#elif defined(deviceFBF_C)
void OnTimerLampentest_FBF_C(void)//FBF-C alle 2sec //SH220303
{
}
//#endif

void LedSateSichern(void)
{
}

void OnTimerLampentest_FBF_FT(void)//FAT, SIT alle 2sec //SH220303
{
}


void Display_Reset_State(uint8_t state)
{
}

void HGB_State(uint8_t state)
{
}
