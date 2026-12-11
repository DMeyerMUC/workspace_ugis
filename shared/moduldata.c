/**********************************************************************
*                                                                    	*
*  FILE        :fbfData.c		                                        	*
*  DATE        :									                                    *
*  DESCRIPTION :										                                  *
*  CPU TYPE    :					                                            *
*  Created			:Ch.K.                                                *
*  Rev.        :1.0                                             			*
*  Copyright 2008 SCHRANER GmbH                                      	*
*                                                                    	*
* DM091005 IO Karte nach RedBus                                     	*
* DM091104 Pruefen ob FBFStatus Vorhanden REDBUS (BMZ on SM3)				*
*	DM091104 war falsch da es ein 4fach Array ist												*
*	DM091119 Fuer wiederholung FBF CMD															 		*
*	DM211214 Variablen Zuweisung  ueberarbeitet                       	*
*	SH211220 alte Funktionsnamen aufgefuehrt                          	*
*	SH251103 LED_Alarmierung und Taste_Akustik -> isTasterAkustikAbPressed, StateAlerting*
* SH260112 FbfRasterSichern() nicht nur AkustikAb											*
* SH260707 StateUE hinzu: wenn UE ab kein UEpruef											*
* SH260805 LED in Taste empfangen = Taste gerastet
* SH261102 15min-Timer bei BMZr starten wenn LED in Arr : FBF2LedArr()
* SH261111 wenn keine FBF im UGIS keine FBF-Daten senden: return in NewFBFCmd2BMZ() bzw. NewFBFStat2FBF()
***********************************************************************/
#include "moduldata.h"
#include "fbf.h"//SH241212 isTasterXxxPressed
#include "timer.h"
#include "UGISbus.h"
//device_HW
#include "hardware.h"
#ifndef deviceFAT6
	#include "frontend.h"
#endif

uint8_t SHDebug =1;//SH210621
unsigned char cFBFAlt=0;
unsigned char cFBFNeu=0;
//unsigned char FBFStatus=0;	//??? bei InitRequest() = true; Nur in Anpassung FC20=false => SH260420 raus: Variable FBFStatus nie gesetzt
unsigned char FBFLedMem=0;
unsigned char UEP=0;				//alter Zustand Tatse UeE-pruefen: ist in SiemensFC20 und war in altem UGISBus nur "Umschalt"-befehl = nicht klar wie es aktuell ist

//UEP:
//

uint16_t	UGIS_FBFCMD_Timeout = 0;  //DM260220 Timeout fuer wiederholung
char szLastFbfCmd[8] = "       ";


int8_t FBFActArrNr;		 				  // DM091119 Aktuelles FBF Arr
sFBF_t ArrFBFData[10];					//SH240103 ArrFBFData[6->10] weil auch Leds in Tasten
uint8_t FBFAktiv = false;  			// aus utils.c verschoben
//DM261204 obsolete  sLED_t LedFtStateArr[7][LedStateAnz];		// Array fuer LED in den FT Geraeten (FAT_FT, FBF_FT, FBF_C, FBF_SIT)
//SH240104 StateArr[6->7] da devSM4...devFAT6 = 0...6 siehe utils.h
volatile bool is_FK1SV_on=false;//SH250728
volatile bool is_FK2SV_on=false;//SH250728


extern const char * const s_LED_TYPES[] = {
		[LED_Btr] 						= "Betr",
		[LED_Alarm] 					= "Al",
		[LED_Stoerung] 				= "Stör",
		[LED_Abschaltung] 		= "Ab",
		[LED_LoeschAnlage] 		= "LA",
		[LED_Alarmierung] 		= "Alarmier",
		[LED_Akustik] 				= "Ak",
		[LED_UE_Ab] 					= "ÜE Ab",
		[LED_UE_Ausg] 				= "ÜE Ausg",
		[LED_Brandfall] 			= "BF",
		[LED_BMZ_Rueck] 			= "BMZ Rück",
		[LED_Key_AK] 					= "T Ak",
		[LED_Key_UE_Ab] 			= "T ÜE Ab",
		[LED_Key_BF] 					= "T BF",
		[LED_KeyUp] 					= "T Hoch",
		[LED_KeyDown] 				= "T Runter",
		[LED_KeyEbene] 				= "T Ebene",
		[LED_KeySummerAb] 		= "T Summer Ab",
		[LED_HGB_Generic] 		= "HGB",
		[LED_Brandalarm] 			= "Brandalarm",
		[LED_Fernalarm] 			= "Fernalarm",
		[LED_Zusatz1] 				= "Z1",
		[LED_Zusatz2] 				= "Z2",
		[LED_Zusatz3] 				= "Z3",
		[LED_Zusatz4] 				= "Z4",
		[LED_Key_Alarmierung] = "T Alarmier",
		[LED_Voralarm] 				= "VAlarm",
		[LED_RevAlarm] 				= "RevAlarm",
		[LED_Revision] 				= "Revision",
		[LED_Gateway] 				= "Gateway",
};


//Prototypen lokal
//void FbfRasterSichern(uint8_t OutElement, uint8_t OutState);//extern fbf.c


void InitFBFData()				//Init Mem fuer FBF
{
	uint8_t i;

	for(i=0;i<10;i++)//SH240103 ArrFBFData[6->10]
		memset(&ArrFBFData[i],0,sizeof(sFBF_t));

/*
	//DM261204 obsolete

	for(i=0;i<6;i++) 	{				// Initialisieren aller LED Speicher
		for(j=0;j<LedStateAnz;j++) 	{
			memset(&LedFtStateArr[i][j],0,sizeof(sLED_t));
		}
	}
*/
}

void printDbgFbfArr(t_DebugLevel level, char *VName, int i, uint8_t myElement, uint8_t myState) {
	char dbgStr[128];
	char dbgVal[16];
	memset(dbgStr,0,sizeof(dbgStr));
	memset(dbgVal,0,sizeof(dbgVal));
	strcpy(dbgStr, VName);
	dbgStr[14] = 0x30 + i;  															// Array Nummer im DEBUG String
	switch(myElement)//SH220203
	{
		//case T_EXTING:				strcat(dbgStr,"Loeschanlage"); break;	// 0x00
		case Taste_Brandfall:				strcat(dbgStr,"Brandfall   ");	break;  // 0x01		Taste Brandfall
		case Taste_UE_Ab:						strcat(dbgStr,"UE ab       ");	break;	// 0x02	 	Taste UE ab
		case Taste_UE_Pruefen:			strcat(dbgStr,"UE pruefen  ");	break;	//und UE pruefen
		case Taste_Akustik:					strcat(dbgStr,"Akustik     ");	break;	// 0x03  	Taste Akustik ab
		case Taste_BMZ_Rueck :			strcat(dbgStr,"BMZ rueckst ");	break;	// 0x04		Taste BMZ Rückstellen
		case Taste_Summer_Ab :			strcat(dbgStr,"Summer ab ");		break;	// 0x0e		Taste SummerAb
		case Taste_Alarmierung_Ab :	strcat(dbgStr,"Alarmierr.ab/an "); break;	// 0x0f		Taste Alarmierung
		//OUT1...OUT8 muss noch rein TODO
		default:										strcat(dbgStr,"unbek. Taste ");	break;	//
	}
	switch(myState)
	{
		case T_UP:				strcat(dbgVal,"OFF");		break;  // 0x00
		case T_DOWN:			strcat(dbgVal,"ON");		break;  // 0x01
		//case TR_TEST:		strcat(dbgVal,"TEST");	break;  // 0x02
		//case TR_RESET:	strcat(dbgVal,"RESET");	break;  // 0x03
		default:					strcat(dbgStr,"unbek. Status");	break;	//
	}
	printDbgLevel(level, dbgStr,dbgVal);
}

static bool FbfCentralKey(uint8_t key)
{
	switch (key) {
	case Taste_Akustik:
	case Taste_UE_Ab:
	case Taste_Brandfall:
	case Taste_BMZ_Rueck:
	case Taste_UE_Pruefen:
	case Taste_Alarmierung_Ab:
		return true;
	default:
		return false;
	}
}

#define FBF_RETAINED_MAGIC 0x46424601UL
#define FBF_RETAINED_KEY_COUNT (Taste_Alarmierung_Ab + 1)

#pragma section B BLongReset
static struct {
	uint32_t magic;
	uint32_t ledValid;
	uint8_t leds[LED_MAX + 1];
	uint8_t keys[FBF_RETAINED_KEY_COUNT]; // 0 = unbekannt, 1 = T_UP, 2 = T_DOWN
} fbfRetained;
#pragma section

static const struct {
	uint8_t key;
	uint8_t led;
} fbfLatched[] = {
	{ Taste_Akustik, LED_Key_AK },
	{ Taste_UE_Ab, LED_Key_UE_Ab },
	{ Taste_Brandfall, LED_Key_BF },
};

static bool fbfRetainedReady;
static bool fbfRetainedRestored;
static uint32_t fbfPendingRestoredLeds;

bool FbfRetainedMaster(void)
{
#ifdef BMZ_AlterRedBus
	return false;
#else
	return sysconpro_config.UGISBusAktiv() && deviceConfig->cUGISAdr == 1;
#endif
}

void FBFKey2Arr(uint8_t OutElement, uint8_t OutState, uint8_t toRed)  // Taste in das Array eintragen  toRed = false wenn die Taste ueber UGISBus kommt (sonst LOOP)
{																																			// FBF Taste ==> deviceA ==> UGISBus ==> deviceB ==> BMZ
	int i;
	if (FbfCentralKey(OutElement) && !FbfIsController())
		return;																															// FBF Taste ==> deviceA ==> BMZ

	if(OutElement== Taste_UE_Ab)//SH260707
	{
		if(OutState == T_DOWN) StateUE |= 0x01;
		else StateUE &= ~0x01;
	}

	//CommTxString(COM1, "\tFBFKey2Arr Taste->Arr:");CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//
	// Wenn FBF Befehl schon im Puffer, dann diesen updaten
	for(i=0; i<10; i++)
		if (OutElement != Taste_UE_Pruefen && (true == ArrFBFData[i].FBFOutProcess) && (ArrFBFData[i].FBFOutElement == OutElement) )//&& (ArrFBFData[i].FBFOutState == OutState))
		{
			printDbgLevel(DebugInternalWarning, "Dbg9402 Warning FBFTaste2Arr ","Meldung ist schon/noch im Speicher");//DebugFrontendError->InternalWarning weil auch hier Taste aus UGISBus
			ArrFBFData[i].FBFOutState = OutState;//SH241212 nicht beide Status ablegen nur den überschreiben
			if (sysconpro_config.BMZSchnittstelleAktiv())	SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, ON);	//SH260928
			if ((toRed == true) && !FbfCentralKey(OutElement) && sysconpro_config.UGISBusAktiv()) SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Ugis, ON);	//SH260928
			if (fbfRetainedReady && FbfRetainedMaster() && OutElement < FBF_RETAINED_KEY_COUNT && OutState <= T_DOWN)
				fbfRetained.keys[OutElement] = OutState + 1;
			FbfRasterSichern(OutElement,OutState);
			//CommTxString(COM1, "***schon drin");//
			return;
		}
	// Append at the end of the pending BMZ commands.
	i = 10;
	while (i > 0 && !ArrFBFData[i - 1].FBFOutProcess)
		--i;
	for (; i < 10; ++i)
		if (false == ArrFBFData[i].FBFOutProcess)
		{
			ArrFBFData[i].FBFOutElement = OutElement;
			ArrFBFData[i].FBFOutState 	= OutState;
			ArrFBFData[i].FBFTransmitionCount 	= 2;
//			ArrFBFData[i].FBFOutProcess = true;
//			if (sysconpro_config.BMZSchnittstelleAktiv())			// BMZ an diesem Geraet SH250821 raus: nun immer FBF-Arr abrufen wegen SummerAb
			SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, ON);	  // Taste wird an BMZ an diesem Geraet gesendet: Platz besetzt
			if ((toRed == true) && !FbfCentralKey(OutElement) && sysconpro_config.UGISBusAktiv()) 		// Geraet ist im UGISBus Taste wird weitergereicht
				SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Ugis, ON);	    // Taste wird ueber UGISBus weitergereicht
			if (fbfRetainedReady && FbfRetainedMaster() && OutElement < FBF_RETAINED_KEY_COUNT && OutState <= T_DOWN)
				fbfRetained.keys[OutElement] = OutState + 1;
			FbfRasterSichern(OutElement,OutState);
			//CommTxString(COM1, " an Platz,Process:");CommTxChar(COM1, i);CommTxChar(COM1, ArrFBFData[i].FBFOutProcess);//
			printDbgFbfArr(DebugInternalInfo, "DBG3801 idx =   FBFTaste2Arr   : ", i, OutElement, OutState);
			return;
		}
		//else {CommTxString(COM1, " BESETZT Platz,Process,El,Stat:");CommTxChar(COM1, i);CommTxChar(COM1, ArrFBFData[i].FBFOutProcess);CommTxChar(COM1, ArrFBFData[i].FBFOutElement);CommTxChar(COM1, ArrFBFData[i].FBFOutElement);}//
	//CommTxString(COM1, "***Array voll!");//
	printDbgLevel(DebugError, "ERR9405 ERROR sFBF2RED","Array ist voll");
}


#define FBF_PRESS_EVENT 0x80u
#define FBF_BUS_QUEUE_SIZE 16u
#define FBF_BUS_MAX_ATTEMPTS 3u

static struct {
	uint8_t key;
	uint8_t state;
	uint8_t sequence;
} fbfBusQueue[FBF_BUS_QUEUE_SIZE];
static uint8_t fbfBusRead, fbfBusWrite, fbfBusSequence;
static uint8_t fbfBusAttempts, fbfBusAckSequence;
static bool fbfKeyAckPending;
static uint8_t fbfKeyAckSequence;
static uint8_t fbfLastSequence[33];
static uint8_t fbfSequenceSeen[33];
static uint8_t fbfTestSource;

bool FbfIsController(void)
{
#ifdef BMZ_AlterRedBus
	return true;
#else
	return !sysconpro_config.UGISBusAktiv() || cMyAdr == 1;
#endif
}

static void ProcessFbfKey(uint8_t key, uint8_t state, uint8_t source)
{
	uint8_t led;
	switch (key) {
	case FBF_PRESS_EVENT | Taste_Akustik:
		led = LED_Key_AK;
		state = !isTasterAkustikAbPressed;
		break;
	case FBF_PRESS_EVENT | Taste_UE_Ab:
		led = LED_Key_UE_Ab;
		state = !isTasterUEEAbPressed;
		break;
	case FBF_PRESS_EVENT | Taste_Brandfall:
		led = LED_Key_BF;
		state = !isTasterBFSAbPressed;
		break;
	default:
		if (key & FBF_PRESS_EVENT)
			return;
		if (key == Taste_UE_Pruefen) {
			if (state == T_DOWN && ((StateUE & 0x03) || isTasterUepPressed))
				return;
			if (state == T_UP && (!isTasterUepPressed || fbfTestSource != source))
				return;
			if (ArrFBFData[9].FBFOutProcess)
				return;
			fbfTestSource = state == T_DOWN ? source : 0;
		}
		if (key == Taste_BMZ_Rueck && state == T_DOWN)
			FBFLed2Arr(LED_BMZ_Rueck, tLED_RESET_NO_TIMER);
		FBFKey2Arr(key, state, false);
		return;
	}
	if (ArrFBFData[9].FBFOutProcess)
		return;
	FBFKey2Arr(key & ~FBF_PRESS_EVENT, state, false);
	FBFLed2Arr(led, state == T_DOWN ? tLED_ON : tLED_OFF);
}

void FBFTaste2Arr(uint8_t key, uint8_t state)
{
	uint8_t next;
	if (!FbfCentralKey(key & ~FBF_PRESS_EVENT)) {
		FBFKey2Arr(key, state, true);
		return;
	}
	if (FbfIsController()) {
		ProcessFbfKey(key, state, 1);
		return;
	}
	next = (fbfBusWrite + 1u) % FBF_BUS_QUEUE_SIZE;
	if (next == fbfBusRead) {
		printDbgLevel(DebugError, "ERR8600 FBFTaste2Arr FBF", "Tastenpuffer zum UGIS-Bus voll");
		return;
	}
printDbgFormat("TRC8601 FBFTaste2Arr  Taste  >%d<  Zustand %d \n", key, state);

	fbfBusQueue[fbfBusWrite].key = key;
	fbfBusQueue[fbfBusWrite].state = state;
	fbfBusQueue[fbfBusWrite].sequence = ++fbfBusSequence;
	fbfBusWrite = next;
}

void FbfButtonEvent(uint8_t key, uint8_t pressed)
{
	if (key == Taste_UE_Pruefen)
		FBFTaste2Arr(key, pressed ? T_DOWN : T_UP);
	else if (pressed) {
		if (key == Taste_Akustik || key == Taste_UE_Ab || key == Taste_Brandfall)
			key |= FBF_PRESS_EVENT;			// FBF_PRESS_EVENT  0x80  Markierung das es eine Rastende Taste ist
		FBFTaste2Arr(key, T_DOWN);
	}
}

void ReleaseFbfTestFrom(uint8_t source)
{
	if (source > 1 && source == fbfTestSource)
		ProcessFbfKey(Taste_UE_Pruefen, T_UP, source);
}

void ResetFbfKeySource(uint8_t source)
{
	if (source < sizeof(fbfSequenceSeen))
		fbfSequenceSeen[source] = false;
	ReleaseFbfTestFrom(source);
}

static void AdvanceFbfBusQueue(void)
{
	fbfBusRead = (fbfBusRead + 1u) % FBF_BUS_QUEUE_SIZE;
	fbfBusAttempts = 0;
}

void WriteFbfKeyAck(unsigned char *data)
{
	data[0] = fbfKeyAckPending ? 1u : 0u;
	data[1] = fbfKeyAckPending ? fbfKeyAckSequence : 0u;
	fbfKeyAckPending = false;
}

void ReceiveFbfKeyAck(const unsigned char *data)
{
	if (fbfBusAttempts && data[0] == 1u && data[1] == fbfBusAckSequence)
		AdvanceFbfBusQueue();
}

void ReceiveLegacyFbfKeyAck(const unsigned char *data)
{
	char value[3] = {0, 0, 0};
	if (!fbfBusAttempts)
		return;
	memcpy(value, data, 2);
	if (!BuildByte(value))
		return;
	memcpy(value, data + 2, 2);
	if ((uint8_t)BuildByte(value) == fbfBusQueue[fbfBusRead].sequence)
		AdvanceFbfBusQueue();
}

void ReceiveFbfKey(const unsigned char *data, uint8_t source, uint8_t ackSequence)
{
	uint8_t sequence;
	char value[3] = {0, 0, 0};
	if (!FbfIsController() || data[0] != 'K' || source == 0 ||
	    source >= sizeof(fbfSequenceSeen))
		return;

	memcpy(value, data + 5, 2);
	sequence = BuildByte(value);
	if (!fbfSequenceSeen[source] || fbfLastSequence[source] != sequence) {
		if (ArrFBFData[9].FBFOutProcess)
			return;
		memcpy(value, data + 1, 2);
		uint8_t key = BuildByte(value);
		memcpy(value, data + 3, 2);
		uint8_t state = BuildByte(value);
		if (!FbfCentralKey(key & ~FBF_PRESS_EVENT) || (state != T_DOWN && state != T_UP))
			return;
		ProcessFbfKey(key, state, source);
		fbfSequenceSeen[source] = true;
		fbfLastSequence[source] = sequence;
	}
	fbfKeyAckSequence = ackSequence;
	fbfKeyAckPending = true;
}

//---------------------------------------------------------------------------------------------------------------------
void SetFBFCmd(char* szFBF)   				//  Taste ueber UGISBus erhalten
{
	char sp[3] = "  ";
	uint8_t OutElement;
	uint8_t OutState;

	memcpy(sp,&szFBF[1],2);  
	OutElement = BuildByte(sp);
	memcpy(sp,&szFBF[3],2);  
	OutState = BuildByte(sp);
	//CommTxString(COM1, "\t\treceive Taste szFBF->Arr:");CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//
	if (!FbfCentralKey(OutElement))
		FBFKey2Arr(OutElement, OutState, false);
}

static int NewLegacyBusCmd(char *data) {
	char value[3];
	for (uint8_t i = 0; i < 10; ++i) {
		sFBF_t *entry = &ArrFBFData[i];
		if (!(entry->FBFOutProcess & BMZ_Ugis))
			continue;
		if (FbfCentralKey(entry->FBFOutElement) || UgisDeviceContent == 1) {
			SetByte(&entry->FBFOutProcess, BMZ_Ugis, OFF);
			continue;
		}
		data[0] = '0' + i;
		SplittByte(value, entry->FBFOutElement);
		memcpy(data + 1, value, 2);
		SplittByte(value, entry->FBFOutState);
		memcpy(data + 3, value, 2);
		if (--entry->FBFTransmitionCount == 0)
			SetByte(&entry->FBFOutProcess, BMZ_Ugis, OFF);
		return true;
	}
	return false;
}

int NewFBFCmd2BMZ(char *szFBF, bool heartbeat, uint8_t frame) {
	char value[3];
	if (!heartbeat || FbfIsController() || fbfBusRead == fbfBusWrite)
		return NewLegacyBusCmd(szFBF);

	// Der adressierte Heartbeat wurde bereits auf ein ACK geprueft.
	if (fbfBusAttempts == FBF_BUS_MAX_ATTEMPTS) {
		printDbgLevel(DebugUGISWarning, "FBF", "Taste nach drei Sendeversuchen verworfen");
		AdvanceFbfBusQueue();
		if (fbfBusRead == fbfBusWrite)
			return NewLegacyBusCmd(szFBF);
	}

	if (fbfBusAttempts == 0)
		fbfBusAckSequence = frame;
	++fbfBusAttempts;

	szFBF[0] = 'K';
	SplittByte(value, fbfBusQueue[fbfBusRead].key);
	memcpy(szFBF + 1, value, 2);
	SplittByte(value, fbfBusQueue[fbfBusRead].state);
	memcpy(szFBF + 3, value, 2);
	SplittByte(value, fbfBusQueue[fbfBusRead].sequence);
	memcpy(szFBF + 5, value, 2);
	// Die lokale Folgenummer bleibt fuer die Duplikaterkennung im Telegramm.
	((unsigned char *)szFBF)[FBF_KEY_CMD_LEGACY_SIZE] = fbfBusAckSequence;
	return true;
}

int NewFBF4BMZ(uint8_t* OutElement, uint8_t* OutState)		// Taste aus Arr an BMZ uebermitteln: Interface der jeweiligen Anpassung
{
	int i;

	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFOutProcess & BMZ_Local)
		{
			*OutElement = ArrFBFData[i].FBFOutElement;
			*OutState = ArrFBFData[i].FBFOutState;
			SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, OFF);	// Taste wird an BMZ an diesem Geraet gesendet: Platz wieder frei
#ifdef BMZ_AlterRedBus//SH260624 in RedBus gesendet = wie  in UGIS gesendet
			ArrFBFData[i].FBFOutProcess = false;
			SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Ugis, OFF);
#endif
			if(ArrFBFData[i].FBFOutElement==Taste_Akustik) isTasterAkustikAbPressed=ArrFBFData[i].FBFOutState;//SH251103
			//FbfRasterSichern(ArrFBFData[i].FBFOutElement, ArrFBFData[i].FBFOutState);//SH260112 nicht nur Akustik ab
			//CommTxString(COM1, "\tNewFBF4BMZ() TasteArr->BMZ(Platz,Proz,El,Stat:");CommTxChar(COM1,i );CommTxChar(COM1,ArrFBFData[i].FBFOutProcess);CommTxChar(COM1,ArrFBFData[i].FBFOutElement );CommTxChar(COM1,ArrFBFData[i].FBFOutState );//
			//#ifdef deviceBWA //SH260609 m_TimerBF_LedAkustikAb raus: nur in Anpassung
			printDbgFbfArr(DebugInternalInfo, "DBG3806 idx =   NewFBF4BMZ     : ", i, *OutElement, *OutState);
			return true;  // Neue Daten
		}
	}
	return false;	  // Nichts neues
}

//-------------------------------------------------------------------------------------------------------------------------------------
// Debug Ausgabe fuer FBF Status Informationen (LED Zustaende)
void printDbgLedArr(t_DebugLevel level, char *VName, int i, uint8_t myElement, uint8_t myState) {
	char dbgStr[128];
	char dbgVal[16];
	memset(dbgStr,0,sizeof(dbgStr));
	memset(dbgVal,0,sizeof(dbgVal));
	strcpy(dbgStr, VName);
	dbgStr[14] = 0x30 + i;  															// Array Nummer im DEBUG String

	// TODO: ersetzen durch s_LED_TYPES, wo moeglich (nicht DISPLAY_RESET, HGB. Sonst geht alles?)
	switch(myElement)
	{
		case LED_Btr:						strcat(dbgStr,"LED Betrieb      ");		break;	// 0x00
		case LED_LoeschAnlage:	strcat(dbgStr,"LED Loeschanlage ");		break;  // 0x01
		case LED_Akustik:				strcat(dbgStr,"LED Akustik      ");		break;	// 0x02
		case LED_UE_Ab:					strcat(dbgStr,"LED UE ab        ");		break;	// 0x03
		case LED_UE_Ausg:				strcat(dbgStr,"LED UE ausgel.   ");		break;	// 0x04
		case LED_Brandfall:			strcat(dbgStr,"LED Brandfall    ");		break;	// 0x05
		case LED_BMZ_Rueck:			strcat(dbgStr,"LED BMZ Rueck    ");		break;	// 0x06
		case LED_Key_AK:				strcat(dbgStr,"LED Taste AK     ");		break;	// 0x07
		case LED_Key_UE_Ab:			strcat(dbgStr,"LED Taste UE     ");		break;	// 0x08
		case LED_Key_BF:				strcat(dbgStr,"LED Taste BF     ");		break;	// 0x09
		case LED_Alarm:					strcat(dbgStr,"LED ALARM        ");		break;  // 0x0A
		case LED_Stoerung:			strcat(dbgStr,"LED Stoerung     ");		break;  // 0x0B
		case LED_Abschaltung:		strcat(dbgStr,"LED Abschaltung  ");		break;  // 0x0C
		case DISPLAY_RESET: 		strcat(dbgStr,"DISPLAY_RESET    ");		break;  // 0x0D
		case HGB:								strcat(dbgStr,"HGB              ");		break;  // 0x0E

		case LED_Zusatz1:				strcat(dbgStr,"LED Zusatz1      ");		break;  // 0x0F
		case LED_Zusatz2:				strcat(dbgStr,"LED Zusatz2      ");		break;  // 0x10
		case LED_Zusatz3:				strcat(dbgStr,"LED Zusatz3      ");		break;  // 0x11
		case LED_Zusatz4:				strcat(dbgStr,"LED Zusatz4      ");		break;  // 0x12
		case LED_Key_Alarmierung:	
														strcat(dbgStr,"LED Key Alarmier ");		break;  // 0x13
		case LED_Alarmierung:		strcat(dbgStr,"LED Alarmierung  ");		break;  // 0x14
		case LED_Voralarm:			strcat(dbgStr,"LED Voralarm     ");		break;  // 0x15
		case LED_RevAlarm:			strcat(dbgStr,"LED RevAlarm     ");		break;  // 0x16
		case LED_Revision:			strcat(dbgStr,"LED Revision     ");		break;  // 0x17
		case LED_Gateway:				strcat(dbgStr,"LED Gateway      ");		break;  // 0x18

		case LED_KeyUp:					strcat(dbgStr,"LED Key Up       ");		break;  // 0x19
		case LED_KeyDown:				strcat(dbgStr,"LED Key Down     ");		break;  // 0x1A
		case LED_KeyEbene:			strcat(dbgStr,"LED Key Ebene    ");		break;  // 0x1B
		case LED_KeySummerAb:		strcat(dbgStr,"LED Key Summer ab");		break;  // 0x1C

		case LED_Brandalarm:    strcat(dbgStr,"LED Brandalarm   ");		break;  // 0x1D
		case LED_Fernalarm:			strcat(dbgStr,"LED Fernalarm    ");		break;  // 0x1E
		default:
			printDbgLevelHex(level, "DBG3825 Unbekannte LED Id ", myElement);
			strcat(dbgStr,"LED Undefiniert  ");		
			break;
	}
	switch(myState)
	{
		case tLED_OFF: 	strcat(dbgVal,"Aus"); 	break;  // 0x00
		case tLED_ON:		strcat(dbgVal,"Ein");		break;  // 0x01
		case tLED_1HZ:	strcat(dbgVal,"1Hz");		break;	// 0x02
		case tLED_2HZ:	strcat(dbgVal,"2Hz");		break;	// 0x03
	default:
		itoa(myState,dbgVal,10);	break;		// Bei Fehler Wert ausgeben
	}
	printDbgLevel(level, dbgStr,dbgVal);
}
//   FBFLed2Arr() gibts auch
#define FBF_HEARTBEAT_LED_COUNT (LED_Key_BF + 1)
static uint16_t fbfPendingHeartbeatLeds;
static bool fbfHeartbeatReceived;
static uint8_t fbfHeartbeatLeds[FBF_HEARTBEAT_LED_COUNT];

void FBF2LedArr(uint8_t InElement, uint8_t InState, uint8_t toRed)  // LED->Array  toRed = false wenn die LED ueber UGISBus kommt (sonst LOOP)
{
	int i;
	const bool isFbfLed = InElement < FBF_HEARTBEAT_LED_COUNT;
	if (isFbfLed && !FbfIsController())
		return;
	// Zu Beginn koennen ueber UGISBus FBF-LED-Stati 0xFF kommen. Werden ignoriert.
	if( (InState == 0xFF) || (InElement>LED_MAX) ) {//SH261014 aush LED_FAT_Zusatz am FAT
		printDbgLevelFormat(DebugInternalWarning, "§ FBF2LedArr: Status 0xFF für LED 0x%02X erhalten, wird irgnoriert\n", InElement);
		return;
	}

	if (InElement == LED_BMZ_Rueck) {
		if (InState == tLED_ON && !FBF_15Min_aktiv) {
			ReStartTimer(m_TimerFBF15Min);
			FBF_15Min_aktiv = true;
		} else if (InState == tLED_RESET_NO_TIMER) {
			StoppTimer(m_TimerFBF15Min);
			FBF_15Min_aktiv = false;
		}
		if (InState == tLED_OFF && FBF_15Min_aktiv)
			return;
	}
	StateFbfLedSet(InElement, InState);
	if (isFbfLed || (InElement != DISPLAY_RESET && InElement != HGB)) {
		uint32_t mask = (uint32_t)1u << InElement;
		fbfPendingRestoredLeds &= ~mask;
		if (fbfRetainedReady && FbfRetainedMaster()) {
			fbfRetained.leds[InElement] = (InState == tLED_RESET_NO_TIMER &&
				InElement == LED_BMZ_Rueck) ? tLED_OFF : InState;
			fbfRetained.ledValid |= mask;
			for (i = 0; i < sizeof(fbfLatched) / sizeof(fbfLatched[0]); ++i) {
				if (fbfLatched[i].led == InElement && InState <= tLED_ON)
					fbfRetained.keys[fbfLatched[i].key] = InState + 1;
			}
		}
	}
	//Wenn UEab kein UEpruefen(egal wer abgeschaltet)
	if(InElement== LED_UE_Ab)//SH260707
	{
		if(InState == tLED_ON) StateUE |= 0x02;
		else StateUE &= ~0x02;
	}

	//Wenn LEDs in Taster(aus UGIS empfangen) = auch Taste als gerastet SH260805
	if(InElement==LED_Key_AK)
		FbfRasterSichern(Taste_Akustik,InState);//T_DOWN=1=tLED_ON | T_UP=0=tLED_OFF
	if(InElement==LED_Key_UE_Ab)
		FbfRasterSichern(Taste_UE_Ab,InState);
	if(InElement==LED_Key_BF)
		FbfRasterSichern(Taste_Brandfall,InState);

	if (isFbfLed) {
		fbfHeartbeatLeds[InElement] = InState;
		fbfPendingHeartbeatLeds |= (uint16_t)1u << InElement;
		return;
	}
	// Wenn FBF Befehl schon im Puffer, nur FBFInProcess setzen
	for(i=0; i<10; i++) {
		if ((ArrFBFData[i].FBFInElement == InElement) && (ArrFBFData[i].FBFInState == InState)) {//SH261006 FBFInProcess auf jeden fall neu setzen falls anders
			SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Local, ON);	  // LED wird am BMZ Interface dieses Geraets gesetzt
//DM261204 obsolete					if ((toRed == true) && sysconpro_config.UGISBusAktiv()) 		// Geraet ist im UGISBus LED wird weitergereicht
//DM261204 obsolete						SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Ugis, ON);	    // LED wird ueber UGISBus weitergereicht

			printDbgLevel(DebugFrontendDebug, "DBG9404 FBFLed2Arr ","LED noch zu schalten");
			//CommTxString(COM1, " LED schon zu schalten(i,Process):");CommTxChar(COM1, i);CommTxChar(COM1, ArrFBFData[i].FBFInProcess);//
			return;
		}
	}
	if (!FbfIsController())
		return;

	//FBF-LED neu in Arr
	for(i=0;i<10;i++)
	{
		if(!ArrFBFData[i].FBFInProcess)
		{
			//CommTxString(COM1, "\t LED in Arr eintragen (FBF2LedArr)");CommTxChar(COM1, InElement+0x30);CommTxChar(COM1, InState+0x30);//
			ArrFBFData[i].FBFInElement = InElement; // T_RTFIRE; 		// UE
			ArrFBFData[i].FBFInState = InState;			// T_OFF; 			// Ab
			SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Local, ON);	  // LED wird am BMZ Interface dieses Geraets gesetzt
//DM261204 obsolete					if ((toRed == true) && sysconpro_config.UGISBusAktiv()) 		// Geraet ist im UGISBus LED wird weitergereicht
//DM261204 obsolete						SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Ugis, ON);	    // LED wird ueber UGISBus weitergereicht
			//CommTxString(COM1, " LED neu zu schalten(i):");CommTxChar(COM1, i);//
			printDbgLedArr(DebugFrontendInfo, "DBG3901 idx =   FBFLed2Arr     : ", i, InElement, InState);
			return;
		}
	}
	//CommTxString(COM1, " ERROR Array voll");//
	printDbgLevel(DebugFrontendDebug,"ERR2002 FBF2LedArr() ArrFBFData[] voll ",0);//SH261013
}

bool RestoreFbfMasterState(void)
{
	uint8_t i;

	if (!FbfRetainedMaster())
		return false;
	if (fbfRetainedReady)
		return fbfRetainedRestored;

	if (fbfRetained.magic != FBF_RETAINED_MAGIC) {
		memset(&fbfRetained, 0, sizeof(fbfRetained));
		fbfRetained.leds[LED_Btr] = StateFbfLed[LED_Btr];
		fbfRetained.ledValid = (uint32_t)1u << LED_Btr;
		fbfRetained.magic = FBF_RETAINED_MAGIC;
		fbfRetainedReady = true;
		return false;
	}

	for (i = 0; i <= LED_MAX; ++i) {
		uint32_t mask = (uint32_t)1u << i;
		if (!(fbfRetained.ledValid & mask))
			continue;

		if (i < FBF_HEARTBEAT_LED_COUNT) {
			FBF2LedArr(i, fbfRetained.leds[i], false);
#ifndef deviceFAT6
			if (i == LED_Btr && get_keyboard() == devFBF_FT)
				FT_Set_LED(devFBF_FT, LED_FBF_Betrieb, (zus_t)fbfRetained.leds[i]);
#endif
		} else {
			StateFbfLedSet(i, fbfRetained.leds[i]);
			fbfPendingRestoredLeds |= mask;
		}
	}

	for (i = 0; i < sizeof(fbfLatched) / sizeof(fbfLatched[0]); ++i) {
		uint8_t key = fbfLatched[i].key;
		uint8_t led = fbfLatched[i].led;
		uint8_t savedState = fbfRetained.keys[key];
		if (savedState == 0 && (fbfRetained.ledValid & ((uint32_t)1u << led)))
			savedState = (fbfRetained.leds[led] == tLED_ON ? T_DOWN : T_UP) + 1;
		if (savedState >= T_UP + 1 && savedState <= T_DOWN + 1)
			FBFKey2Arr(key, savedState - 1, false);
	}

	// Momentane Befehle nach einem Neustart freigeben.
	fbfRetained.keys[Taste_Summer_Ab] = T_UP + 1;
	fbfRetained.keys[Taste_Alarmierung_Ab] = T_UP + 1;
	fbfRetainedRestored = true;
	fbfRetainedReady = true;
	FBFKey2Arr(Taste_UE_Pruefen, T_UP, false);
	FBFKey2Arr(Taste_BMZ_Rueck, T_UP, false);
	return true;
}

void FBFLed2Arr(unsigned char InElement, unsigned char InState)  // BMZ sendet FBF LED Zustand via Interface
{
	FBF2LedArr(InElement, InState, true);//LED->Arr und UGIS
}

/*
//DM261204 obsolete

void SetFBFStatus(char* szFBF) // LED aus UGISBus -> ArrFBFData
{
	char sp[3] = "  ";
	uint8_t InElement;
	uint8_t InState;

	memcpy(sp,&szFBF[1],2);//SH211221 Versuch szFBF[2] bei BMZ_UGISBus.c
	InElement = BuildByte(sp);
	memcpy(sp,&szFBF[3],2);//SH211221 Versuch szFBF[4] bei BMZ_UGISBus.c
	InState = BuildByte(sp);
	//CommTxString(COM1, "\t\tUGIS Fbf-led ->Arr:");	CommTxChar(COM1, InElement+0x30);CommTxChar(COM1, InState+0x30);//
	FBF2LedArr(InElement, InState, false);
}
*/

	//-------------------------------------------------------------------------------------------------------------------------------------
//alt: int ReadNewFBFStatus(char* szFBF)   // DM091104 Umbenannt FBF-LED aus InArray->szFBF
/*
//DM261204 obsolete

int NewFBFStat2FBF(char* szFBF)//FBF-Led ArrFBFData -> szFBF fuer UGISBus
{
	int i;
	char sp[3];

	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFInProcess & BMZ_Ugis)
		{
			if(UgisDeviceContent==1)//SH261111 gibt nur FATs = interessiert keinen
			{
				ArrFBFData[i].FBFInProcess = false;
				SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Ugis, OFF);//unnoetig weil bereits=false?
				return false;
			}
			szFBF[0] = 0x30 + i;
			SplittByte(sp,ArrFBFData[i].FBFInElement);
			memcpy(&szFBF[1],sp,2);
			SplittByte(sp,ArrFBFData[i].FBFInState);
			memcpy(&szFBF[3],sp,2);
			SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Ugis, OFF);	// LED wird ueber UGISBus gesendet

			if(ArrFBFData[i].FBFInElement==LED_Alarmierung)	StateAlerting=(zus_t)ArrFBFData[i].FBFInState;//SH251103

			printDbgLedArr(DebugFrontendInfo, "DBG3828 idx =   NewFBFStat2RED : ", i, ArrFBFData[i].FBFInElement, ArrFBFData[i].FBFInState);
			//CommTxString(COM1, "\tUGIS send LED->UGISBus:");CommTxChar(COM1,  ArrFBFData[i].FBFInElement);CommTxChar(COM1, ArrFBFData[i].FBFInState);//
			return true;  // Neue Daten
		}
	}
	return false;	  // Nichts neues
}
*/
//-------------------------------------------------------------------------------------------------------------------------------------
/*
//DM261204 obsolete
void ReceiveUgisLedStatus(unsigned char *data)
{
	char value[3] = {0, 0, 0};
	memcpy(value, data + 11, 2);
	if ((uint8_t)BuildByte(value) >= FBF_HEARTBEAT_LED_COUNT)
		SetFBFData(data, BMZ2FBF);
}
*/

void ReceiveFbfHeartbeatLeds(uint16_t ledBits)
{
	for (uint8_t i = 0; i < FBF_HEARTBEAT_LED_COUNT; ++i) {
		uint16_t mask = (uint16_t)1u << i;
		uint8_t state = (ledBits & mask) ? tLED_ON : tLED_OFF;
		if (!fbfHeartbeatReceived || state != fbfHeartbeatLeds[i]) {
			fbfHeartbeatLeds[i] = state;
			fbfPendingHeartbeatLeds |= mask;
		}
	}
	fbfHeartbeatReceived = true;
}

int NewStat4FBF(uint8_t* InElement, uint8_t* InState)	   // FBF Status (LED) Aus Array lesen zyklisch
{
	int i;
	for (i = 0; fbfPendingHeartbeatLeds && i < FBF_HEARTBEAT_LED_COUNT; ++i) {
		uint16_t mask = (uint16_t)1u << i;
		if (fbfPendingHeartbeatLeds & mask) {
			fbfPendingHeartbeatLeds &= (uint16_t)~mask;
			*InElement = i;
			*InState = fbfHeartbeatLeds[i];
			return true;
		}
	}

	for (i = FBF_HEARTBEAT_LED_COUNT; fbfPendingRestoredLeds && i <= LED_MAX; ++i) {
		uint32_t mask = (uint32_t)1u << i;
		if (fbfPendingRestoredLeds & mask) {
			fbfPendingRestoredLeds &= ~mask;
			*InElement = i;
			*InState = StateFbfLed[i];
			return true;
		}
	}

	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFInProcess & BMZ_Local)//SH250917 Bit zeigt nur dass noch nicht abgearbeitet(=LED geschaltet) siehe FBF2LedArr() immer gesetzt
		{
			//CommTxString(COM1, "\t NewStat4FBF() LED Arr->FT:");CommTxChar(COM1, ArrFBFData[i].FBFInElement+0x30);CommTxChar(COM1, ArrFBFData[i].FBFInState+0x30);//
			*InElement = ArrFBFData[i].FBFInElement;
			*InState = ArrFBFData[i].FBFInState;
			SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Local, OFF);	// LED wird an FBF an diesem Geraet gesendet
			//FBF-LEDs zwischengespeichert in StateFbfLed[]
/*
//DM261204 obsolete
			if(ArrFBFData[i].FBFInElement==LED_Alarmierung){
				StateAlerting=(zus_t)ArrFBFData[i].FBFInState;//SH251103
				printDbgLevelFormat(DebugBmzIfInfo, "\n\n§ NewStat4FBF: Alarmierung empf: %x", StateAlerting);//
			}
*/
			printDbgLedArr(DebugFrontendInfo, "DBG3826 idx =   NewStat4FBF    : ", i, *InElement, *InState);
			return true;  // Neue Daten
		}
	}
	return false;	  // Nichts neues
}

void SetFBFData(unsigned char t_Data[], char direction)
{
	//char i=0;//
	char szFBF[8] = "       ";
	memcpy(szFBF,&t_Data[10],7);   //
	//printDbg("DBG2001 szFBF ",szFBF);
	if (FBF2BMZ == direction)
	{
		//CommTxString(COM1,"\tszFBFTaste UGISBus->-Array:" );for(i=0;i<8;i++)CommTxChar(COM1,szFBF[i]);//
//		printDbg("DBG2001 Command to BMZ  szFBF ",szFBF);

		if (memcmp(szLastFbfCmd, szFBF, 7) == 0) {
//			printDbg("DBG2002 Kommando schon in Arbeit szFBF ",szFBF);
		} else {
			memcpy(szLastFbfCmd, szFBF, 7);   //
			UGIS_FBFCMD_Timeout = 100;				//DM ==> 1 Sekunde gesperrt
			SetFBFCmd(szFBF);									//FBF-Tasten->Arr
		}
	}
	else//BMZ2FBF
	{
		//CommTxString(COM1,"\t szFBFLED UGISBus->Array:" );for(char i=0;i<8;i++)CommTxChar(COM1,szFBF[i]);//
//DM261204 obsolete				SetFBFStatus(szFBF);
	}
}


void ProcessKeyLedBwa(void)//wenn ich==BWA: LEDs/Tasten die es bei BWA nicht gibt: immer aus bevor ausgerwertet SH260427
{
#ifdef deviceBWA
	uint8_t i=0;

	//Array heimlich durchsuchen: wenn LEDs/Tasten die es bei BWA nicht gibt an: ausschalten und als abgearbeitet.SH260618
	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFInState == tLED_ON)
		{
			switch(ArrFBFData[i].FBFInElement)
			{
				case LED_LoeschAnlage:
				case LED_Akustik:
				case LED_UE_Ab:
				case LED_UE_Ausg:
				case LED_Brandfall:
				case LED_Key_UE_Ab:
				case LED_Key_BF:
														//CommTxString(COM1, "\t Hoppla LED:");CommTxChar(COM1,ArrFBFData[i].FBFInElement);//
														printDbgLedArr(DebugFrontendDebug, "DBG3826 BF nicht vohandene LED schalten: ", i, ArrFBFData[i].FBFInElement, ArrFBFData[i].FBFInState);
														ArrFBFData[i].FBFInState = tLED_OFF;//dieses hier SH260609
														FBFLed2Arr(ArrFBFData[i].FBFInElement, tLED_OFF);	//In Array zu senden an alle(wird feststellen dass es schon gibt)
														SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Local, OFF);	// abgearbeitet SH260618
														//printDbgLevel(DebugFrontendDebug,"DBG3826 BF nicht vorhandene LED:", "led-name");
														break;
				//default: diese LEDs gibts: zu verarbeiten...
			}
		}
		if (ArrFBFData[i].FBFOutState == T_DOWN)
		{
			switch(ArrFBFData[i].FBFOutElement)
			{	//Taste gibts nicht:  Led in Taste aus, Taste loesen lokal und fu alle im Arr
				case Taste_Brandfall:
				case Taste_UE_Ab:
				case Taste_UE_Pruefen: printDbgFbfArr(DebugFrontendDebug, "DBG3827 BF nicht vorhandene Taste: ", i, ArrFBFData[i].FBFOutElement, ArrFBFData[i].FBFOutState);//SH260618
															//CommTxString(COM1, "\t Hoppla Taste:");CommTxChar(COM1,ArrFBFData[i].FBFOutElement);//
															FBFLed2Arr(LED_Key_BF, tLED_OFF);FBFLed2Arr(LED_Key_UE_Ab, tLED_OFF);//led in Taste
															ArrFBFData[i].FBFOutState = T_UP;//dieses hier SH260609
															FBFTaste2Arr(ArrFBFData[i].FBFOutElement, T_UP);//fuer alle (noetig? da eigentlich sofort nach erkennen: reicht als abgearbeitet markieren)
															break;
				//default: diese Tasten gibts: zu verarbeiten...
			}
		}
	}
#endif
}
