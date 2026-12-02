/*
 *  FILE        : fbf.c
 *	DATE        : Fri, Nov 09, 2018
 *	DESCRIPTION : FBF Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: MZ
 * SH210615 verschoben in shared da nicht nur FAT
 * DM211214 Variablen Zuweisung  ueberarbeitet
 * SH241212 FBF-Raster Funktionen hinzu
 * SH261102 bei 15min-Timer erst LED BMZr aus in StateFbeLed[]
 */
#include "init.h"//define deviceSM4
#include "utils.h"//FBFAktiv
#include "hardware.h"
#include "fbf.h" //MZ210518
#include "meldungen.h" //MsgAnz_AL

#include "seriell.h"
#include "UGISbus.h"
#include "flashprog.h"
#include "syscon.h" //MZ210526
#include "timer.h"
#include "moduldata.h"

#ifndef deviceFAT6
	#include "frontend.h"
#endif

//globale Variablen
uint8_t m_TimerFBF15Min = 0x0;//MS
uint8_t FBF_15Min_aktiv = false;//SH230127
uint8_t isTasterBFSAbPressed=0, isTasterAkustikAbPressed=0, isTasterUEEAbPressed=0, isTasterUepPressed=0;//SH231223 rastende Tasten FAT6 und fromtends siehe fbf_ft.c bzw. hardware.c bei FAT6; SH260112 aus UEP
uint8_t StateUE=0;//SH260707 Status UE: 0=ein; 1=aus von FBF; 2=aus von BMZ  //auch kein UEp wenn von BMZ abgeschaltet SH260707
uint8_t StateFbfLed[LED_MAX+1]={0,0,0,0,0,0,0,0,0,0,0}; //SH260717 alle aktuellen FBF-Leds(moduldata.h!!):in Flash ablegen zur Wiederherstellung und als Update an neu gestartete Slaves(unabh. ob FT angeschlossen)
uint16_t StateFbfLedBits=0; // Bit n entspricht LED n; 1=tLED_ON, 0=tLED_OFF

void StateFbfLedSet(uint8_t led, uint8_t state)
{
	uint16_t mask;
	if (led > LED_MAX) return;
	StateFbfLed[led] = state;
	if (led > LED_FBF_MAX) return;
	mask = (uint16_t)1u << led;
	if(state == tLED_ON) StateFbfLedBits |= mask;
	else StateFbfLedBits &= (uint16_t)~mask;
}
//                      {0,LED_FBF_KeyAkustik, LED_FBF_KeyUEab, LED_FBF_KeyBFSab, ...} //[LedNummer siehe enum FBF_LEDs frontend.h] -> 1=ON
#ifdef deviceFAT6	//Init und Process von Frontens siehe frontend.c	//Brandwarn
	uint8_t m_TimerBF_LedAkustikAb;//nur FAT6 - sonst in frontend.c
#endif


void onTimerFBF15Min(void)//nach 15min aufgerufen oder wenn Taste"BMZ ruecks" am FBF gedrückt
{
	StoppTimer(m_TimerFBF15Min);
	FBF_15Min_aktiv = false;
	if (!FbfIsController())
		return;
	//CommTxString(COM1, "\tonTimerFBF15Min AL:");CommTxChar(COM1, MsgAnz_AL);//CommTxChar(COM1, MsgAnz_ALL);CommTxChar(COM1, &AnfangAlarm);//
	if (MsgAnz_AL==0) //BMZ schon rueckgesetzt
	{
		//CommTxString(COM1, " keine AL->LED aus");//
		printDbgLevel(DebugUGISInfo,"onTimerFBF15min ", " -keine AL mehr: LED-BMZr=OFF an alle FBF");
#ifdef deviceFAT6
		SetLed(LED_FBF_BMZrueck, tLED_OFF);
#else
		FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);
#endif
		FBFLed2Arr(LED_BMZ_Rueck, tLED_RESET_NO_TIMER); //SH231220 fuer andere FBF
		//CommTxString(COM1, "\tonTimerFBF15min() BMZr aus an alle FBF(onTimerFBF15min)");//
		printDbgLevel(DebugFrontendInfo,"onTimerFBF15min ", " -keine AL mehr: LED-BMZr=OFF");
	}
	else printDbgLevel(DebugFrontendInfo,"onTimerFBF15min ", " -noch AL: LED-BMZr bleibt an");//CommTxString(COM1, " noch Alarme!->LED bleibt");//
}

void RestorePressedButtons(void)//nach LtgStoe-BMZ oder ??? gedrueckte Tasten nochmal in Array(->Bus/BMZ senden)
{
	//if device FAT || FBF (weil FAT evtl. auch mit FBF)

	FBFTaste2Arr(Taste_Brandfall, isTasterBFSAbPressed);
	FBFTaste2Arr(Taste_Akustik, isTasterAkustikAbPressed);
	FBFTaste2Arr(Taste_UE_Ab, isTasterUEEAbPressed);
	//isTasterUepPressed = UEP nicht!

	//oder nach: ft.tasten[device...][Taste]... ->Tasten in allen devives gespeichert auch wenn selber kein FT? -> koennte ja Master sein??
	//		ft.tasten[devFBF_FT][KEY_FBF_UEPruefen] = NOT_PRESSED
}
void FbfRasterSichern(uint8_t OutElement, uint8_t OutState)//Raster auach lokal speichern falls NeustartBMZ repeat SH241212
{
	//aufgerufen wenn Taste->Arr(egal ob von FT oder UGIS-Bus)
	if(OutElement==Taste_Akustik)	isTasterAkustikAbPressed=OutState;
	if(OutElement==Taste_UE_Ab)isTasterUEEAbPressed=OutState;
	if(OutElement==Taste_Brandfall)isTasterBFSAbPressed=OutState;
	if(OutElement==Taste_UE_Pruefen)isTasterUepPressed=OutState;
}

void FbfRasterWiederholen(void)//Raster lokal nochmal an BMZ (nach NeustartBMZ / Wiederanlauf Schnittstelle) SH241212
{
	//aufgerufen wenn Taste->Arr(egal ob von FT oder UGIS-Bus)
	//CommTxString(COM1, "\tFbfRasterWiederholen bei Neuanlauf");//
	if(isTasterAkustikAbPressed==T_DOWN)
		FBFKey2Arr(Taste_Akustik, T_DOWN, false);//an BMZ aber nicht in UGIS-Bus
	if(isTasterUEEAbPressed==T_DOWN)
		FBFKey2Arr(Taste_UE_Ab, T_DOWN, false);
	if(isTasterBFSAbPressed==T_DOWN)
		FBFKey2Arr(Taste_Brandfall, T_DOWN, false);
	//isTasterUepPressed = UEP nicht!
}


#ifdef deviceFAT6	//Init und Process von Frontens siehe frontend.c
//***************************************************
//Funktion:	onTimerBF_LedAkustikAb
//			Bei BF(nicht FBF) an Brandwarn ist Taste nur zum stummschalten = leuchtet als Betätigung 2sec nach
//In:
//Out:
//***************************************************
void onTimerBF_LedAkustikAb(void)
{
	StoppTimer(m_TimerBF_LedAkustikAb);//FAT


	FBFTaste2Arr(Taste_Akustik	, T_UP);//SH210615 hinzu Pseudozuschaltung da nur Stummschaltung
	FBFLed2Arr(LED_Key_AK, tLED_OFF);//SH230201 egal ob SM4 mit FT oder FBF6
/*
#ifdef deviceFAT6
	SetLed(LED_FBF_KeyAkustik, tLED_OFF);//Beleuchtung Taste nur 2sec SH221213 LED_FBF_TASTAKA->LED_FBF_KeyAkustik
#else//FAT_FT
	//FBFLed2Arr(LED_Key_AK, tLED_OFF);
	FT_Set_LED(devFBF_FT, LED_FBF_KeyAkustik, tLED_OFF);//LED direkt
#endif
*/
}


//***************************************************
//Funktion:	InitFBF6
//	FBF-Funktionalität initialisieren wenn aktiviert
//In:		Process, Elelment, State
//Out:	ArrFBFData[].FBFIn
//***************************************************
void InitFBF6(void)
{
	uint16_t tmpKey;

	//FBF angeschlossen?
	tmpKey = ReadInputKey();		// Signalisierung durch GPIO_PORT_B_PIN_4
	if(tmpKey & FBF_PRESENT)   	// FBF Erkennung
	{
		printDbgLevel(DebugAlways, "DBG8501 FBF an FAT6 angeschlossen","");
	}

	m_TimerFBF15Min = SetTimer(15 * 60 * 1000, onTimerFBF15Min);//15 * 60 * 1000 = 15min
//#ifdef BMZ_Daitem	//Brandwarn
	m_TimerBF_LedAkustikAb = SetTimer(2000, onTimerBF_LedAkustikAb);									// Brandwarn Tste AkustikAb leuchtet nur 2sec als Bestätigung
	StoppTimer(m_TimerBF_LedAkustikAb);
//#endif

	StoppTimer(m_TimerFBF15Min);
	InitFBFData();

}


void ProcessFBF6(void)//nur FAT6 - andere in frontend.c
{
	uint8_t InElement;
	uint8_t InState;
	//static uint8_t BMZrLED=0;

	//LEDs aus Array
	if (true == NewStat4FBF(&InElement, &InState))
	{
		//CommTxString(COM1, "\tLED in Arr gefunden -> FBF6 schalten:");CommTxChar(COM1, InElement);CommTxChar(COM1, InState);//
		switch (InElement)
		{
		case LED_BMZ_Rueck:  			 	// LED BMZ Rueckstellen akt Zustand in cLFBmzruec
			if (!FbfIsController()) {
				SetLed(LED_FBF_BMZrueck, InState == tLED_RESET_NO_TIMER ? tLED_OFF : (zus_t)InState);
				break;
			}
			if (InState == tLED_ON)  	// LED einschalten
			{
				//CommTxString(COM1, "\tProcessFBF6() Arr soll an: ");//
				SetLed(LED_FBF_BMZrueck, tLED_ON);
				//BMZrLED=true;
				if(FBF_15Min_aktiv == false)		//
				{
					ReStartTimer(m_TimerFBF15Min);
					FBF_15Min_aktiv = true;
					//CommTxString(COM1, "Timer lief noch nicht - gestartet");
				}
				//else CommTxString(COM1, "Timer lief schon");//
			}
			else if (InState == tLED_OFF)//ausschalten nach Timer
			{
				if(FBF_15Min_aktiv == false)
					SetLed(LED_FBF_BMZrueck, tLED_OFF);				// Timer schon abgelaufen
			}
			else if (InState == tLED_RESET_NO_TIMER)//ausschalten sofort SH230108
				SetLed(LED_FBF_BMZrueck, tLED_OFF);
			else SetLed(LED_FBF_BMZrueck, (zus_t)InState);//SH230108 sonstiger status(nicht VdS)
			break;
		case LED_Btr: 					SetLed(LED_FBF_Betrieb, (zus_t)InState); 		break;	// LED Betrieb
		case LED_LoeschAnlage: 	SetLed(LED_FBF_LAausg, (zus_t)InState); 		break;	// LED Loeschanlage ausgeloest
		case LED_Akustik:				SetLed(LED_FBF_AkustikAb, (zus_t)InState); 	break;	// LED Akustik ab
		case LED_UE_Ab: 				SetLed(LED_FBF_UEAb, (zus_t)InState); 			break;	// LED UE ab
		case LED_UE_Ausg: 			SetLed(LED_FBF_UEausg, (zus_t)InState); 		break;	// LED UE ausgeloest
		case LED_Brandfall:			SetLed(LED_FBF_KeyBFSab, (zus_t)InState); 	break;	// LED Brandfall Steuerung
		case LED_Key_AK:				SetLed(LED_FBF_KeyAkustik, (zus_t)InState);	break;	// LED Taste Akustik ab
		case LED_Key_UE_Ab:			SetLed(LED_FBF_KeyUEab,	(zus_t)InState); 		break;	// LED Taste UE ab
		case LED_Key_BF:				SetLed(LED_FBF_BFSab, (zus_t)InState); 			break;	// LED Taste Brandfallsteuerung ab
		default:
			break;
		}//switch
	}

	/* unzuverlässig?
	if( (BMZrLED==true) && (MsgAnz_AL==0) && (FBF_15Min_aktiv == false) )//sollte aus & keine AL & >15min
	{
		//CommTxString(COM1, "\tProcessFBF6 LED aus weil keine AL mehr");//
		SetLed(LED_FBF_BMZrueck, tLED_OFF);	//FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);	//SH230201 weil unzuverlässig
		BMZrLED=0xFF;//nur einmal
	}
	 */

}

#endif
