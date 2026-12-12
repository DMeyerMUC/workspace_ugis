/***********************************************************************/
/*                                                                     */
/*  FILE        : utils.c            	                               	 */
/*  DATE        : 18.02.2008                                           */
/*  DESCRIPTION : Verschiedene Hilfsroutinen                           */
/*  CPU TYPE    : H8/3048BF, H8/5250BF, H8S/2368                       */
/*  Created			: D.Meyer                                              */
/*  Rev.        : 1.0                                            	     */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*  DM080308  trim, trimr, triml  Eingefuegt(entfernen von blanks)     */
/*  DM090930 Bei Steuergruppen wird Melder 64 durch 0 im Text1 ersetzt */
/*  DM100721 Alte Syscon Versionen schreiben hier die Bezeichnung hin  */
/*	DM221229 Zeilenumbruch bei Leerzeichen(Austria pflicht)						 */
/*  DM230413 generieren Checksumme nach IBM-CRC-16									   */
/*  DM230423 sprintf fuer die Umwandlung benutzen											 */
/*  SH+MS240205 u_GetMelder und Format5_2 bearbeitet             	     */
/*  SH240705 u_GetMelder + Format5_2 bearbeitet(falls szTxtFormat leer */
/*  DM240920 Die Liene ist entweder 5 oder 11 Stellig, deshalb macht	 */
/*           die Fehlerdebug Ausgabe ueberhaupt keinen Sinn            */
/* DM260409 UgisDeviceContent Enthaelt welche Geräte im UgisBus vorhanden*/
/* DM260511 HEX String Ausgabe																				 */
/***********************************************************************/ 

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "init.h"			//DM230907  wegen DEBUG_DISPLAY in der init.h

#ifndef deviceFAT6
#include "frontend.h"
#else
bool isLampentestOngoing = false;
#endif

//device_hw
#include "hardware.h"
#include "seriell.h"
#include "watchdog.h"
#include "control.h"//STOERUNG
//interface

//shared
#include "utils.h"
#include "meldungen.h"
#include "if_mobileF.h"
#include "if_espa.h"
#include "syscon.h"
#include "UGISbus.h"
#include "checksum.h"

const char *szInterfaceStatus[] = {"IfNo","IfYes","IfRunning","IsConfError","IfError"};		// Erweiterte Ausgabe beim Debug Start

const char * const s_devices[] = {
	[devSM4] 			= "SM4",
	[devFAT_FT] 	= "FAT",
	[devFBF_FT] 	= "FBF",
	[devFBT_FT]		= "FBT",
	[devFBF_C] 		= "FBF-C",
	[devSIT_FT] 	= "SIT",
	[devWA_FT] 		= "SIT (WA)",
	[devFBA_FT]  	= "FBA",
	[devFAT6] 		= "FAT6",
	[dev_BMZ] 		= "BMZ",
	[devUnknown] 	= "Unb.",
	[devNo] 			= "Kein Geraet",
};

uint8_t UgisDeviceContent;   // DM260409 Enthaelt welche Geraete im UgisBus vorhanden sind. einmalig 10sec nach UGISStart gesetzt bzw. bei Modulstart
														 // 1 ==> FAT, 2 ==> FBF, 3 ==> FBT
MELDUNG_T meldung_kein_ft1;//vordefinierte Msg "keine Verb. zu meinem FT" frontend.c
MELDUNG_T meldung_kein_ft2;


const char *const s_GET_SET_RESET[] = {
		[GET_STATUS] = "GET",
		[SET_STATUS] = "SET",
		[RESET_STATUS] = "RESET",
};


// Kann ausserhalb vom Interrupt-Kontext fuer Debug-Nachrichten verwendet werden. Dann muss nicht jedesmal eine neue Variable angelegt werden
char dbg_msg[200] = {0};

struct dbg Debug = { .on = false, .level = NoDebug };

//uint8_t debugActive = false;
//uint8_t debugLevel = 0;
//uint8_t traceActive = false;
uint8_t traceLevel = 0;

Tdevice myDevice = devNo;

uint32_t BmzIfStatus		= 0;      // Jedes geraet kann ein BMZ Interface haben  Fuer BMZ Stoerung ein BIT pro Geraet
uint32_t BmzIfStatusOld = 0;

unsigned char RelErrStatus = 0; // Status des Relais  0 ==> Keine Stoerung vorhanden
unsigned char Unit_Error;

//unsigned char NoAlOnOff = 0;	// wenn <> 0  dann keine Alarme bei Abschaltungen   SH261015 raus in letzten SysconPro entfallen
//unsigned char NoStOnOff = 0;	// wenn <> 0  dann keine Stoerungen bei Abschaltungen SH261015 raus in letzten SysconPro entfallen
//unsigned char ShowBmzNr = false; SH261029 raus: nie gesetzt

//unsigned char FPA_Mode = 1;   // Markierung fuer FBF Befehle speziell die Sierene Steuerung nur Bosch

int8_t optSysconPro485 = false;	  // DM240212 Optionale SysconPro Schnittstelle auf COM2  (zweite BMZ Schnittstelle)
int8_t optBmzActive = false;		  // BMZ Schnittstelle active
int8_t optUGISBusActive = false;		// UGISBus Active
int8_t PlugPlayActiv = 1;					// Plug and Play is aktiv
int8_t cShowMsg = 0;
int8_t RedBoxOn	= 0;
TInterface EspaInterface    = t_IfNo;   // ESPA Interface vorhanden
TInterface mobileFInterface = t_IfNo;   // mobileF Interface vorhanden
TdevOperatingMode devOperatingMode = opOnlySlave;

uint32_t mainLoopCount = 0;


int8_t SummerOff = 0;

int myTestAlStart = 1000;
int myTestAl = 1000;

bool isDebugWarningLevel(t_DebugLevel level);
bool isDebugInfoLevel(t_DebugLevel level);
bool isDebugDebugLevel(t_DebugLevel level);

bool isDebugWarningLevel(t_DebugLevel level) {
	if (DebugExternIfWarning == level || DebugBmzIfWarning == level || DebugFrontendWarning == level
			|| DebugSensorWarning == level || DebugUGISWarning == level || DebugAnzeigeWarning == level
			|| DebugInternalWarning == level)
			return true;
		else
			return false;
}
bool isDebugInfoLevel(t_DebugLevel level) {
	if (DebugExternIfInfo == level || DebugBmzIfInfo == level || DebugFrontendInfo == level
			|| DebugSensorInfo == level || DebugUGISInfo == level || DebugAnzeigeInfo == level
			|| DebugInternalInfo == level)
			return true;
		else
			return false;
}

bool isDebugDebugLevel(t_DebugLevel level) {
	if (DebugExternIfDebug == level || DebugBmzIfDebug == level || DebugFrontendDebug == level
			|| DebugSensorDebug == level || DebugUGISDebug == level || DebugAnzeigeDebug == level
			|| DebugInternalDebug == level)
			return true;
		else
			return false;
}


/**
 * \brief Prueft ob das gegebene \ref t_DebugLevel im Debug ausgegeben werden soll
 * \details Prueft ob Debug an ist (\ref Debug) und ob das uebergebene Level angezeigt werden soll.
 * \param level Zu pruefendes Debug-Level.
 * \return true, wenn das Level ausgegeben werden soll, sonst false.
 */
bool isDebugLevel(t_DebugLevel level) {
	if (DebugAlways == level)
		return Debug.on;

	if (Debug.level & level)	//DM250626 Pruefen bevor level aus irgendwelchen Gruenden veraendert wird
		return Debug.on;

#ifdef DEBUG_DISPLAY
	if (DebugDisplay == level)
		return Debug.on;
#endif

#ifdef DEBUG_ANZEIGE
	if (DebugAnzeigeInfo == level || DebugAnzeigeWarning == level || DebugAnzeigeDebug == level)
		return Debug.on;
#endif


	// Fehler immer ausgeben
	if (DebugError == level)
		return Debug.on;

	if (isDebugWarningLevel(level)) {
	}

	if (isDebugDebugLevel(level)) {
	}

	if (level == DebugFrontendDebug)
		level = DebugInternalDebug;
	else if (level == DebugFrontendInfo)
		level = DebugInternalInfo;
	else if (level == DebugFrontendWarning)
		level = DebugInternalWarning;

	if ((Debug.level & DebugUGIS) && (level == DebugUGISDebug || level == DebugUGISInfo || level == DebugUGISWarning))
		return Debug.on;

	if ((Debug.level & DebugBmzIf) && (level == DebugBmzIfDebug || level == DebugBmzIfInfo || level == DebugBmzIfWarning))
		return Debug.on;

	if ((Debug.level & DebugFtIf) && (level == DebugFrontendDebug || level == DebugFrontendInfo || level == DebugFrontendWarning))
		return Debug.on;

	if ((Debug.level & DebugExternIf) && (level == DebugExternIfDebug || level == DebugExternIfInfo || level == DebugExternIfWarning))
		return Debug.on;

	return Debug.on && (Debug.level & level);
}


void setDebugLevel(t_DebugLevel set) {
	Debug.level |= set;
}
void unsetDebugLevel(t_DebugLevel unset) {
	Debug.level &= ~unset;
}

#ifdef DEBUG_LEVEL_CHECK
void checkDebugLevel() {
	printDbgLevel(DebugMsg, 						"Level DebugMsg             ", "aktiv");
	printDbgLevel(DebugMsg2Mem, 				"Level DebugMsg2Mem         ", "aktiv");
	printDbgLevel(DebugMsg2UGIS, 				"Level DebugMsg2UGIS        ", "aktiv");
	printDbgLevel(DebugUGIS, 						"Level DebugUGIS            ", "aktiv");
	printDbgLevel(DebugBmzIf, 					"Level DebugBmzIf           ", "aktiv");
	printDbgLevel(DebugError, 					"Level DebugError           ", "aktiv");
	printDbgLevel(DebugFtIf, 						"Level DebugFtIf            ", "aktiv");
	printDbgLevel(DebugExternIf, 				"Level DebugExternIf        ", "aktiv");

	printDbgLevel(DebugExternIfWarning, "Level DebugExternIfWarning ", "aktiv");
	printDbgLevel(DebugExternIfDebug, 	"Level DebugExternIfDebug   ", "aktiv");
	printDbgLevel(DebugExternIfInfo, 		"Level DebugExternIfInfo    ", "aktiv");

	printDbgLevel(DebugBmzIfWarning, 		"Level DebugBmzIfWarning    ", "aktiv");
	printDbgLevel(DebugBmzIfDebug, 			"Level DebugBmzIfDebug      ", "aktiv");
	printDbgLevel(DebugBmzIfInfo, 			"Level DebugBmzIfInfo       ", "aktiv");

	printDbgLevel(DebugFrontendWarning, "Level DebugFrontendWarning ", "aktiv");
	printDbgLevel(DebugFrontendDebug, 	"Level DebugFrontendDebug   ", "aktiv");
	printDbgLevel(DebugFrontendInfo, 		"Level DebugFrontendInfo    ", "aktiv");

	printDbgLevel(DebugSensorWarning, 	"Level DebugSensorWarning   ", "aktiv");
	printDbgLevel(DebugSensorDebug, 		"Level DebugSensorDebug     ", "aktiv");
	printDbgLevel(DebugSensorInfo, 			"Level DebugSensorInfo      ", "aktiv");

	printDbgLevel(DebugUGISWarning, 		"Level DebugUGISWarning     ", "aktiv");
	printDbgLevel(DebugUGISDebug, 			"Level DebugUGISDebug       ", "aktiv");
	printDbgLevel(DebugUGISInfo, 				"Level DebugUGISInfo        ", "aktiv");

	printDbgLevel(DebugAnzeigeWarning, 	"Level DebugAnzeigeWarning  ", "aktiv");
	printDbgLevel(DebugAnzeigeDebug, 		"Level DebugAnzeigeDebug    ", "aktiv");
	printDbgLevel(DebugAnzeigeInfo, 		"Level DebugAnzeigeInfo     ", "aktiv");

	printDbgLevel(DebugInternalWarning, "Level DebugInternalWarning ", "aktiv");
	printDbgLevel(DebugInternalDebug, 	"Level DebugInternalDebug   ", "aktiv");
	printDbgLevel(DebugInternalInfo, 		"Level DebugInternalInfo    ", "aktiv");

	printDbgLevel(DebugDisplay, 				"Level DebugDisplay         ", "aktiv");

	printDbgLevel(DebugAlways, 					"Level DebugAlways          ", "aktiv");
}
#endif

void SysEvent2FlashFormat(const char *fmt, ...) {//Formatiert -> Ereignisspeicher
    char buffer[SYSTEMMELDUNG_MAX_TEXT_LEN + 1]; // +1 für Nullterminator
    va_list args;

    va_start(args, fmt);

    // snprintf schreibt höchstens sizeof(buffer)-1 Zeichen + Nullterminator
    vsnprintf(buffer, sizeof(buffer), fmt, args);

    va_end(args);

    // Nur zur Sicherheit: garantieren, dass es nullterminiert ist
    buffer[SYSTEMMELDUNG_MAX_TEXT_LEN] = '\0';

    SysEvent2Flash(buffer);
}

TIFStatus GetSetResetIFStatus(enum GET_SET_RESET direction, TIFStatus in_status) {
	static TIFStatus akt_status = NO_ERR;
	static TIFStatus old_status = NO_ERR;
	//TIFStatus rel_err_status=NO_ERR;

	// Bei welchen Stoerungen Stoer-Relais an?
	const TIFStatus REL_ERR_STATI = (TIFStatus)(ERR_BMZ | ERR_UGIS | ERR_FATSTOERUNG | ERR_LIZENZ | ERR_FT_FAT | ERR_FT_FBF | ERR_FT_FBFC | ERR_FT_SIT | ERR_FT_FBA);

	if (direction == GET_STATUS)
		return akt_status;

	// Nur bei Aenderung Info ausgeben
	if ((direction == SET_STATUS && !(akt_status & in_status))
			|| (direction == RESET_STATUS && (akt_status & in_status)))
	{
		memset(dbg_msg, 0, sizeof(dbg_msg));
		sprintf(dbg_msg, "IFStatus: %s ", s_GET_SET_RESET[direction]);
		switch (in_status) {
			case ERR_BMZ:
				strcat(dbg_msg, "ERR_BMZ");
				break;
			case ERR_ESPA:
				strcat(dbg_msg, "ERR_ESPA");
				break;
			case ERR_MOBF:
				strcat(dbg_msg, "ERR_MOBF");
				break;
			case ERR_UGIS:
				strcat(dbg_msg, "ERR_UGIS");
				break;
			case ERR_ADR_FAIL:
				strcat(dbg_msg, "ERR_ADR_FAIL");
				break;
			case ERR_ADR_DBL:
				strcat(dbg_msg, "ERR_ADR_DBL");
				break;
			case ERR_CS_Config:
				strcat(dbg_msg, "ERR_CS_Config");
				break;
			case ERR_BMZext:
				strcat(dbg_msg, "ERR_BMZext");
				break;
			case ERR_FT_FBFC:
				strcat(dbg_msg, "ERR_FT_FBFC");
				break;
			case ERR_FT_SIT:
				strcat(dbg_msg, "ERR_FT_SIT");
				break;
			case ERR_FATSTOERUNG:
				strcat(dbg_msg, "ERR_FATSTOERUNG");
				break;
			case ERR_FT_FAT:
				strcat(dbg_msg, "ERR_FT_FAT");
				break;
			case ERR_FT_FBF:
				strcat(dbg_msg, "ERR_FT_FBF");
				break;
			case FT_Wartungsmodus:
				strcat(dbg_msg, "FT_Wartungsmodus");
				break;
			case YX_Revision:
				strcat(dbg_msg, "YX_Revision");
				break;
			default:
				sprintf(&dbg_msg[strlen(dbg_msg)], "Unbekannter IFStatus 0x%x", in_status);
		}
		printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
	}

	//SH260204 neu
	if (direction == SET_STATUS) 				akt_status |= in_status;
	else if (direction == RESET_STATUS)	akt_status &= ~in_status;

	bool update_relay = direction == SET_STATUS && in_status == NO_ERR;		// Bei NO_ERR Relay updaten

	if (old_status != akt_status) {
		if ((akt_status & ERR_FT_FAT) && !(old_status & ERR_FT_FAT)) {
			MsgAdd(meldung_kein_ft1, sSrcDevice);//vordefinierte Msg "keine Verb. zu meinem FT"
		} else if (!(akt_status & ERR_FT_FAT) && (old_status & ERR_FT_FAT)) {
			MsgDelete(meldung_kein_ft1, sSrcDevice);
		}

		if ((akt_status & ERR_FT_FBF) && !(old_status & ERR_FT_FBF)) {
			if (get_display() == devFAT_FT) {
				MsgAdd(meldung_kein_ft2, sSrcDevice);
			} else {
				MsgAdd(meldung_kein_ft1, sSrcDevice);
			}
		} else if (!(akt_status & ERR_FT_FBF) && (old_status & ERR_FT_FBF)) {
			if (get_display() == devFAT_FT) {
				MsgDelete(meldung_kein_ft2, sSrcDevice);
			} else {
				MsgDelete(meldung_kein_ft1, sSrcDevice);
			}
		}

		if ((akt_status & ERR_FT_SIT) && !(old_status & ERR_FT_SIT)) {
			MsgAdd(meldung_kein_ft1, sSrcDevice);
		} else if (!(akt_status & ERR_FT_SIT) && (old_status & ERR_FT_SIT)) {
			MsgDelete(meldung_kein_ft1, sSrcDevice);
		}

		if ((akt_status & ERR_FT_FBFC) && !(old_status & ERR_FT_FBFC)) {
			MsgAdd(meldung_kein_ft1, sSrcDevice);
		} else if (!(akt_status & ERR_FT_FBFC) && (old_status & ERR_FT_FBFC)) {
			MsgDelete(meldung_kein_ft1, sSrcDevice);
		}

		if ((akt_status & ERR_FT_FBA) && !(old_status & ERR_FT_FBA)) {
			MsgAdd(meldung_kein_ft1, sSrcDevice);
		} else if (!(akt_status & ERR_FT_FBA) && (old_status & ERR_FT_FBA)) {
			MsgDelete(meldung_kein_ft1, sSrcDevice);
		}
	}

	if (old_status != akt_status || update_relay) {  //DM260220 Ansonsten wird jede Sekunde das REL_STOER gesetzt und das fuehrt zu Fehlern im UGIS-Bus und SysconPro Firmwareprogrammierung
		if((akt_status & REL_ERR_STATI)==0) {
			//CommTxString(COM1, "\rRelais: OFF weil akt&REL_ERR=0");//CommTxShort(COM1, old_status);CommTxString(COM1, "->");CommTxShort(COM1, akt_status);//
				SetLed(REL_STOER, tLED_OFF);
		}
		else//nun oder noch REL_ERR_STATI
		{
			//CommTxString(COM1, "\rRelais: (noch)ON weil Ifstatus:");CommTxChar(COM1, (old_status>>16));CommTxShort(COM1, old_status);CommTxString(COM1, "->");CommTxChar(COM1, (akt_status>>16));CommTxShort(COM1, akt_status);//
	 		SetLed(REL_STOER, tLED_ON);
		}
		old_status = akt_status;
	}

	return IFSTAT_DUMMY;
}

void fillblank(char *szText, int laenge) 
{
	int i = 0;
	for(i=strlen(szText); i<laenge; i++)
		szText[i] = ' ';
	//szText[i] = '\0';
	szText[laenge] = '\0';//SH250321 auch falls schon laengerer Text drin
}

void fb20(char *szText)
{
	fillblank(szText, 20);
}

void fb9(char *szText)
{
	fillblank(szText, 9);
}

void itoa_0(unsigned int wert, char* szText, int laenge) // Integer To Alpha  mit fuerenden Nullen
{
	snprintf(szText, laenge + 1, "%0*ud", laenge, wert);
	/*
	int i;
	for(i  =0; i < laenge; i++) {
		szText[laenge-i-1] = (wert % 10) + 48;
		wert = wert / 10;
	}
	szText[laenge]='\0';
	return i;
	*/
}

/**
 * \brief Fuegt Trennzeichen und Meldernummer in den szText1 der uebergebenen Meldung ein
 *
 * \param MeldungB Die zu bearbeitende Meldung
 * \param len Die Laenge der Meldernummer (z.B. 1 bei Meldernummer 3, 2 bei Meldernummer 12). MUSS(!) zwischen 0 und 3 sein.
 * \param TPos Der Index in szText1, an dem das Trennzeichen liegen soll.
 *
 * \return immer 1
 *
 * Aendert ausschliesslich MeldungB->szText1[TPos:TPos+3].
 *
 * Nutzt die Formatierung von Gruppe und Melder, die in SysconPro eingestellt ist. \n
 * deviceConfig->szTextFormat-Optionen:
 * - <tt>"     /# "</tt>: Melder linksbuendig
 * - <tt>"     /  "</tt>: Melder rechtsbuendig mit fuehrendem Leerzeichen
 * - <tt>"     /0 "</tt>: Melder rechtsbuendig mit fuehrender 0
 *
 * Die Optionen unter szTextFormat spielen nur eine Rolle, wenn die Meldernummer einstellig ist. \n
 * Wenn die Meldernummer zwei- oder dreistellig ist (len 2 oder 3), folgt sie direkt auf das Trennzeichen. \n
 * Im Falle einer dreistelligen Meldernummer (len 3) verschwindet das Leerzeichen zwischen Meldernummer und Text. \n
 * Wenn kein Melder gegeben ist (len 0, also nur Gruppe) wird das Trennzeichen entfernt und bis zum Text mit
 * Leerzeichen aufgefuellt.
 *
 */
int u_GetMelder(struct MELDUNG *MeldungB, unsigned char len, unsigned char TPos)//MS240208
{
	char szFormat[9] = " 0000/# ";//SH240705 Standard
	if(strlen(deviceConfig->szTxtFormat))//SH240705 war bei 2Kunden leer???! -> nur wenn nicht leer!
			strncpy(szFormat, deviceConfig->szTxtFormat, 8);

	MeldungB->szText1[TPos] = szFormat[5];		// Trennzeichen hinzu
	// keine Meldernummer -> nur Leerzeichen
	if (len == 0) {
		MeldungB->szText1[TPos]     = ' ';
		MeldungB->szText1[TPos + 1] = ' ';
		MeldungB->szText1[TPos + 2] = ' ';
		MeldungB->szText1[TPos + 3] = ' ';
	// einstellige Meldernummer und rechtsbuendig mit fuehrender 0
	} else if (len == 1 && szFormat[6] == '0') {	//SH240705 nur && Arbeitskopie[6]
		MeldungB->szText1[TPos + 1] = '0';
		MeldungB->szText1[TPos + 2] = MeldungB->szMelder[2];
		MeldungB->szText1[TPos + 3] = ' ';
	// einstellige Meldernummer und rechtsbuendig mit fuehredem Leerzeichen
	} else if (len == 1 && szFormat[6] == ' ') {	//SH240705 nur && Arbeitskopie[6]
		MeldungB->szText1[TPos + 1] = ' ';
		MeldungB->szText1[TPos + 2] = MeldungB->szMelder[2];
		MeldungB->szText1[TPos + 3] = ' ';
	// einstellige Meldernummer und linksbuendig
	} else if (len == 1) {
		MeldungB->szText1[TPos + 1] = MeldungB->szMelder[2];
		MeldungB->szText1[TPos + 2] = ' ';
		MeldungB->szText1[TPos + 3] = ' ';
	// zweistellige Meldernummer
	} else if (len == 2) {
		MeldungB->szText1[TPos + 1] = MeldungB->szMelder[1];
		MeldungB->szText1[TPos + 2] = MeldungB->szMelder[2];
		MeldungB->szText1[TPos + 3] = ' ';
	// dreistellige Meldernummer
	} else if (len == 3) {
		MeldungB->szText1[TPos + 1] = MeldungB->szMelder[0];
		MeldungB->szText1[TPos + 2] = MeldungB->szMelder[1];
		MeldungB->szText1[TPos + 3] = MeldungB->szMelder[2];
	}
	//CommTxString(COM1, "\tGetMelder Text1:");for(i=0;i<20;i++)CommTxChar(COM1, MeldungB->szText1[i]);//
	//CommTxString(COM1, "\tGetMel szFormat:");for(i=0;i<9;i++)CommTxChar(COM1, szFormat[i]);//
	return 1;
/*
//Variante SH240208:
		int i;
	int Melder=1;//SH240116 returnwert war nicht initialisiert = irgendwas
	int slen;
	char szTemp[9] = "";
	char szFormat[9] = " 0000/# ";

	strncpy(szFormat, deviceConfig->szTxtFormat, 8);
//	printDbg("DBG2611 szFormat", szFormat);

	memset(szTemp,0,sizeof(szTemp));
	i = 0;
	while (MeldungB->szMelder[i] == '0')
		i++;
	//"001\0" -> i=2
	//"148\0" -> i=0

	strncpy(szTemp,&MeldungB->szMelder[i],3-i);
	slen = strlen(szTemp);
	if (slen == 0)// Melder ist leer
		strncpy(&szFormat[5],"   ",3);					// Kein Trennzeichen und Melder
	else//Meldernummer vorhanden
	{
			if (szFormat[6] == '#')// Melder linksbuendig zum Trennzeichen
				strncpy(&szFormat[6],szTemp,slen);
			else
				strncpy(&szFormat[8-slen],szTemp,slen);	// Melder rechtsbuendig zum Trennzeichen !!wenn 3stellig Trennzeichen weg!!
			//CommTxString(COM1, "\tu_GetMelder1:");CommTxChar(COM1, slen);CommTxString(COM1, szFormat);//
	}

	//strncpy(&MeldungB->szText1[TPos], &szFormat[5] , 3);//soll: Trennzeichen+Melder(2stellig)
	strncpy(&MeldungB->szText1[TPos], &szFormat[5] , len);//soll: Trennzeichen+Melder(?stellig) -> 3stellig = kein Leeerzeichen - aber kein Stringede'\0' anfuegen

	//CommTxString(COM1, "\tGetMelder Text1:");for(i=0;i<20;i++)CommTxChar(COM1, MeldungB->szText1[i]);//
	//CommTxString(COM1, "\tGetMel szFormat:");for(i=0;i<9;i++)CommTxChar(COM1, szFormat[i]);//
	if(szFormat[5+len]!=0) MeldungB->szText1[TPos+len]=szFormat[5+len];//SH240208 aber kein Stringende anfuegen
	//CommTxString(COM1, "\tGetMelder Text9:");for(i=0;i<20;i++)CommTxChar(COM1, MeldungB->szText1[i]);//

	i=len;
	while(3-i){MeldungB->szText1[TPos+i+1]=' ';i++;}//SH240116 mit Leerzeichen auffüllen
	//CommTxString(COM1, "\tu_GetMelder2:");CommTxString(COM1, MeldungB->szText1);//
	//printDbg("DBG2615b szText1", MeldungB->szText1);
	return(Melder);
*/

}

int Format5_2(struct MELDUNG *MeldungB)
{
	//SH Wenn Melder 3Stellig und rechtsbuendig: "/" wird mit ueberschrieben!!! 12345/789->"12345789 ..." (Fehler in u_GetMelder()
	//SH241022 Achtung: Wenn angewendet auf Systemmeldung(NSC) mit Buchstaben in MGr -> cModus=0!!!
	int i;
	int slen;
	//	unsigned char SPos;
	//	char bNull, bSystem;
	char szTemp[9] = "";
	char szFormat[9] = " 0000/# ";

	//Gruppennummer->szTemp
	memset(szTemp,0,sizeof(szTemp));
	i = 0;
	while (MeldungB->szGruppe[i] == '0') // Fuehrende Nullen entfernen
		i++;
	strncpy(szTemp,&MeldungB->szGruppe[i],11-i);
	if (isalpha(szTemp[0]))								// An Systemmeldungen beginnen nicht Numerisch	
	{
		strcpy(MeldungB->szText1,"        ");//8Leerzeichen
		MeldungB->szText1[8]=' ';//SH240208 Stringende weg falls Text1 schon belegt war																																					 
		return(1);//SH241022 fliegt bei Systemmeldung hier raus aber cModus=0?!
	}

	//szTemp(GrNr)->szFormat links/rechtsbuendig
	if(strlen(deviceConfig->szTxtFormat))//SH240705 war bei 2Kunden leer???! -> nur wenn nicht leer!
		strncpy(szFormat, deviceConfig->szTxtFormat, 8);

	//	printDbg("DBG2600 szFormat", szFormat);
	slen = strlen(szTemp);//Gruppennummer
	if (szFormat[0] == '#')						// Gruppennummer linksbuendig
		strncpy(szFormat,szTemp,slen);
	else
		strncpy(&szFormat[5-slen],szTemp,slen); 

	//CommTxString(COM1, "\t szFormat Grp1:");CommTxString(COM1, szFormat);//

	//if (ShowBmzNr)	szFormat[0] = myDeviceDataRec->devAddress + 0x30; SH261029 raus: wurde nie gesetzt (vorgesehen fuer CZ/A?? aber da in Anpassung geloest)

	//szFormat->Text1
	//printDbg("DBG2601 szFormat", szFormat);
	strncpy(&MeldungB->szText1[0],szFormat,strlen(szFormat));

	int num_leading_zeroes = 0;
	char *ptr = MeldungB->szMelder;
	while (*ptr == '0') {
		ptr++;
		num_leading_zeroes++;
	}
	//Meldernummer in Text1
	u_GetMelder(MeldungB, 3 - num_leading_zeroes, 5);		// Einfuegen Trennzeichen und Melder in Text1 SH240116 len2->3stellig
	//wenn Melder >2stellig alles 1nach links?? -> nicht VdS!
	//CommTxString(COM1, "\t Format5_2:");CommTxString(COM1, MeldungB->szText1);//

	//printDbg("DBG2605 szText1", &MeldungB->szText1[0]);
	return(3);
}

int u_GetLinie(struct MELDUNG *MeldungB, unsigned char len)//MGr ??stellig in Text1 (Formatierung: links-/rechtsbuendig, führende Nullen) nicht beachtet!
{
// DM240920 Die Liene ist entweder 5 oder 11 Stellig, deshalb macht die Fehlerdebug Ausgabe ueberhaupt keinen Sinn
//	if (len > 3)
//printDbgLevelInt(DebugError, "ERROR: u_GetLinie sollte mit 0 <= len <= 3 aufgerufen werden. Ist ", len, 3);
	int i;
	unsigned char SPos;
	char bNull, bSystem;
	char bLeading0 = 1;

	SPos = 11 - len;
	bSystem = 0;
	for(i=0; i<len; i++)
	{
		bNull = (MeldungB->szGruppe[i+SPos] == '0');

		if((bNull && bLeading0) || bSystem)
			MeldungB->szText1[i] = ' ';
		else
		{
			if(isalpha(MeldungB->szGruppe[i+SPos]))    // systemMeldung
			{
				bSystem = 1;
				MeldungB->szText1[i]=' ';
			}
			else
			{
				MeldungB->szText1[i] = MeldungB->szGruppe[i+SPos];
				bLeading0 = 0;
			}
		}
	}
	return(3);
}

int GetLinie5(struct MELDUNG *MeldungA)		// Linie 5 stellig in Text1
{
	//	return u_GetLinie(MeldungA,5);
	return Format5_2(MeldungA);
}

int GetLinie11(struct MELDUNG *MeldungA)	// Linie 11 stellig in Text1
{
	return u_GetLinie(MeldungA,11);
}

int GetMelder5_2(struct MELDUNG *MeldungA)		// Standard Melder Format 5/2
{
	//	return (1);
	return (u_GetMelder(MeldungA,2,5)); // 2
}


int GetMelder11_3(struct MELDUNG *MeldungA)		// User Format Melder Format 11/3
{
	return (u_GetMelder(MeldungA,3,11));
}

//-------------------------------------------------------------------- // #CHK getauscht
//long atoibf(unsigned char* szText, const unsigned char nBase)
long atoibf(char* szText, int nBase)
{
	char *endptr;
	long result = strtol(szText, &endptr, nBase);
	if (*endptr != '\0') {
		printDbgLevelFormat(DebugInternalWarning, "ERR4711 Fehler bei Umwandlung von %s in Zahl mit Basis %d", szText, nBase);
		return 0;
	}
	return result;
	/*
	long nErgebnis = 0, nMulti = 1;
	unsigned char nStart = strlen(szText), nStop = 0, nWert = 0;
	unsigned char bNegative = 0;

	// nur bis Basis 16 und keine Basis <= 1
	if( (nBase > 16) || (nBase <= 1) )
		return 0;

	// negativer Wert ?  (nur bei Basis 10)
	if( (szText[0] == '-') && (nBase == 10) )
	{
		bNegative = 1;
		nStop ++;
	}
	while(nStart>nStop)
	{
		// Zeichen, Buchstabe ?
		if( (szText[nStart-1] >= '0') && (szText[nStart-1] <= '9') )
			nWert = szText[nStart-1] - '0';
		if( (szText[nStart-1] >= 'a') && (szText[nStart-1] <= 'f') )
			nWert = szText[nStart-1] - 'a' + 10;
		if( (szText[nStart-1] >= 'A') && (szText[nStart-1] <= 'F') )
			nWert = szText[nStart-1] - 'A' + 10;
		nErgebnis += nMulti * nWert;
		nMulti *= nBase;
		nStart --;
	}
	// Vorzeichen berücksichtigen
	if(bNegative)
		nErgebnis *= -1;

	return nErgebnis;
	*/
}
//------------------------------------------------------------------


/**
 * \brief Fuellt gegebenen String rechtsbuendig mit Zeichen auf.
 *
 * \details
 * Aufgefuellt wird bis zur Stringlaenge nCount. Wenn der String
 * kuerzer ist als nCount, wird er rechtsbuendig gemacht und links
 * aufgefuellt.
 *
 * \param szText String, der aufgefuellt werden soll
 * \param nCount Laenge, die der String haben soll
 * \param cFill Zeichen, mit dem aufgefuellt wird
 *
 * \return Anzahl der eingefuegten Zeichen, wenn der String kuerzer
 * als nCount ist, sonst die Ueberlaenge des Strings als negative Zahl.
 */
int FillStringWith(char* szText, const int nCount, const char cFill)
{
	int nStrLen = strlen(szText); // Länge des ursprünglichen Textes
  int nInsert = nCount - nStrLen; // Anzahl der einzufügenden Zeichen

  if (nInsert > 0) {
  	// Text nach hinten verschieben
    memmove(szText + nInsert, szText, nStrLen + 1); // +1, um das Nullterminierungszeichen zu verschieben

    // Einfügen des Füllzeichens
    memset(szText, cFill, nInsert);
  }

   return nInsert;
}

void trimr(char *szText) 
{
	int i;
	for (i = (strlen(szText)-1) ; i >= 0 ; i--)
		if (' ' == szText[i])
			szText[i] = '\0';
		else
			return;
}

void triml(char *szText) 
{
	int i = 0;
	while (szText[i] == ' ')
		i++;

	memcpy(&szText[0],&szText[i],strlen(szText));
}


void trim(char *szText) 
{
	triml(szText);
	trimr(szText);
}

//------------------------- Funktion byte in HEX Umwandeln



void SplittByte(char* sp, char b)
{
	sp[0] = 0x30 + ((b & 0xF0) >> 4);
	sp[1] = 0x30 + (b & 0x0F);
	sp[2] = '\0';
}

char BuildByte(char* sp)
{
	return (((sp[0] & 0x0F) << 4) + (sp[1] & 0x0F));
}

unsigned char FlipByte(unsigned char zahl)//0x34->0x43
{
	return ( ((zahl & 0x0F) << 4) + ((zahl & 0xF0)>>4) );
}

void Set_BCC(unsigned char bcc_Arr[], int len) // Block Check Summe berechnen
{
	int bcc = 0;
	int i = 0;
	for(i=1; i<=len; i++)		// Ohne STX
	{
		bcc = bcc ^ bcc_Arr[i];
	}
	bcc_Arr[i] = bcc;
}

int pos(char* szSource, char* SearchStr)
{
	char* p;
	int j;

//	printDbg("DBG7080D ******* szSource  ",szSource);
//	printDbg("DBG7080D ******* SearchStr ",SearchStr);

	p = strstr(szSource,SearchStr);
	if (NULL == p)
		j = -1;
	else
		j = p - szSource;
	return j;	
}

int strIn(char* szSource, char* SearchStr)
{
	return (pos(szSource,SearchStr) != -1);
}


void strdel(char* szSource, int Start, int Anz)
{
	int len;
	len = strlen(szSource);
	if ((Start+Anz) > len)
		Anz = len - Start;
	memcpy(&szSource[Start],&szSource[Start+Anz], len-Anz+1);
}


void Leding0(char* szValue, int Anz)						// String mit fuehrenden Nullen fuellen
{
	char dummy[12] = "00000000000";
	int k;
	if (Anz > 11)
		Anz = 11;

	k = strlen(szValue);
	if (k == Anz)						// Variable hat schon richtige Laenge
		return;
	strcpy(&dummy[Anz-k],szValue);
	strcpy(szValue,dummy);

}

int itoa(const unsigned long nWert, char* szText, const int nBase)
{
	// nWertIntern als Zwischenspeicher, um den Übergebenen Wert nicht zu verändern
	long nErgebnis = 0, nWertIntern = nWert, nRest = 0;
	int i = 0, j = 0;
	char szTextIntern[33];

	// nur bis Basis 16 und keine Basis <= 1  (div(0) -> verboten, div(1) -> Endlosschleife)
	if( (nBase > 16) || (nBase <= 1) )
		return 0;

	do
	{
		nRest = nWertIntern % nBase;          // der Rest ist das interessante
		// Umwandlung nach ASCII
		if( (nBase > 10) && (nRest >= 10) )   // Buchstaben für Werte >= 10
		{
			nRest -= 10;
			szTextIntern[i] = (char) nRest + 'A';
		}
		else
			szTextIntern[i] = (char) nRest + '0';
		i++;                                  // Zähler für Textfeld erhöhen
		nErgebnis   = nWertIntern / nBase;    // was ergibt die Division ?
		nWertIntern = nErgebnis;              // letztes Ergebnis umspeichern
	}
	while(nErgebnis);     // solange noch was da ist Ergebnis in szText umspeichern

	do
	{
		i--;
		szText[j] = szTextIntern[i];
		j++;
	}
	while(i > 0);

	szText[j] = '\0';  // Text mit '\0' abschliessen
	return j;          // Anzahl Zeichen zurückgeben
}



void SetByte(unsigned char *cByte, unsigned char cBit, t_state state)
{
	if (state == OFF)
		*cByte &= ~cBit;			// Entsprechendes Bit wird auf 0 gesetzt
	else if (state == ON)
		*cByte |= cBit;			// Entsprechendes Bit wird auf 1 gesetzt
}

void Bit2Long(uint32_t *cByte, unsigned char cBitNr, t_state state)
{
	if (state == ON)
		*cByte = *cByte | (1 << (cBitNr - 1));
	else if (state == OFF)
		*cByte = *cByte & ~(1 << (cBitNr - 1));
}

void itoa_5(unsigned long iZahl, char *spZahl)
{
/* TODO: Noch einfachere Loesung nutzen!
 * sprintf(spZahl, "%05d", iZahl % 100000);  // Nur die letzten 5 Stellen von iZahl werden verwendet
 *
 */


/* TODO: Einfachere Loesung nutzen?
    unsigned long divisors[] = {10000, 1000, 100, 10, 1};
    int i;
    for (i = 0; i < 5; i++) {
        spZahl[i] = (iZahl / divisors[i]) + '0';
        iZahl %= divisors[i];
    }
    spZahl[5] = '\0'
 */

	int i=0;
	for(i=0;i<5;i++)
	{
		if(i==0)
		{
			spZahl[0]=(unsigned char )(iZahl / 10000) + 0x30;
			if(spZahl[0] != 0)
				iZahl=iZahl- (10000 * (unsigned char )(spZahl[0]-0x30));
		}
		if(i==1)
		{
			spZahl[1]=(unsigned char )(iZahl / 1000) + 0x30;
			if(spZahl[1] != 0)
				iZahl=iZahl-(1000 * (unsigned char )(spZahl[1]-0x30));
		}
		if(i==2)
		{
			spZahl[2]=(unsigned char )(iZahl / 100) + 0x30;
			if(spZahl[2] != 0)
				iZahl=iZahl-(100 * (unsigned char )(spZahl[2]-0x30));
		}
		if(i==3)
		{
			spZahl[3]=(unsigned char )(iZahl / 10) + 0x30;
			if(spZahl[3] != 0)
				iZahl=iZahl-(10 * (unsigned char )(spZahl[3]-0x30));
		}
		if(i==4)
		{
			spZahl[4]=(unsigned char )(iZahl / 1) + 0x30;
			if(spZahl[4] != 0)
				iZahl=iZahl-(1 * (unsigned char )(spZahl[4]-0x30));
		}
	}
	spZahl[5]='\0';
}

void itoa_3(unsigned int iZahl, char *spZahl)
{
	/* TODO: Noch einfachere Loesung nutzen!
	 * sprintf(spZahl, "%03d", iZahl % 1000);  // Nur die letzten 5 Stellen von iZahl werden verwendet
	 *
	 */

	/* TODO: Einfachere Loesung nutzen?
	unsigned int divisors[] = {100, 10, 1};
	int i;
	for (i = 0; i < 3; i++) {
		spZahl[i] = (iZahl / divisors[i]) + '0';
		iZahl %= divisors[i];
	}
	spZahl[3] = '\0';
*/
	int i=0;
	for(i=0;i<3;i++)
	{
		if(i==0)
		{
			spZahl[0]=(iZahl / 100) + 0x30;
			if(spZahl[0] != 0)
				iZahl=iZahl-(100 * (spZahl[0]-0x30));
		}
		if(i==1)
		{
			spZahl[1]=(iZahl / 10) + 0x30;
			if(spZahl[1] != 0)
				iZahl=iZahl-(10 * (spZahl[1]-0x30));
		}
		if(i==2)
		{
			spZahl[2]=(iZahl / 1) + 0x30;
			if(spZahl[2] != 0)
				iZahl=iZahl-(1 * (spZahl[2]-0x30));
		}
	}
	spZahl[i] = '\0';
}
//--------------------------------------------------------------
void itoa_2(unsigned int iZahl, char *spZahl)
{
	unsigned int i2_zahl = iZahl % 100;			// alles bis auf die letzten 2 Dezimalstellen weg
	spZahl[0] = (i2_zahl / 10) + '0';
	spZahl[1] = (i2_zahl % 10) + '0';
	spZahl[2] = '\0';
}

// TODO: Einfach hexasc2byte verwenden? Sonst redundante Funktionalitaet
unsigned int b_daten_2(char *s)// {0x34, 0x38} -> 48=0x30
{
	unsigned int n=0;
	n=(*(s+1)-0x30) +
			(*(s+0)-0x30) * 0x10;
	return(n);
}
//--------------------------------------------------------------
// TODO: Einfach hexasc2word verwenden? Sonst redundante Funktionalitaet
unsigned int b_daten_4(char *s)// {0x34, 0x38, 37, 36} -> 4876=0x130C ??
{
	unsigned int n=0;
	n=(*(s+3)-0x30) +
			(*(s+2)-0x30) * 0x10 +
			(*(s+1)-0x30) * 0x10 * 0x10 +
			(*(s+0)-0x30) * 0x10 * 0x10 * 0x10;
	return(n);
}

void getszText(char *msgText, char *szText) {
	uint8_t idx;
	uint8_t len;

	if (strlen(msgText) < 21) {
		memset(szText,0,20);
		return;
	}

	idx = 20;
	while ((msgText[idx] != 0x20) && (idx > 1)) {
		idx--;
	}
	if (idx < 2) {
		idx = 20;
	}
	strncpy(szText, msgText, idx);
	len = strlen(msgText)-idx;
//	printDbg("DBG4600 A msgText ",msgText);

	strncpy(msgText, &msgText[idx], len);
	msgText[len] = '\0';
	triml(msgText);
}

void str2szText(struct MELDUNG *myMeldung, char *msgText)	//DM221229 Zeilenumbruch bei Leerzeichen(Austria pflicht)
{
	getszText(msgText,myMeldung->szText1);
	if (strlen(msgText) > 20) {
		getszText(msgText,myMeldung->szText2);
		strncpy(&myMeldung->szText3[0], msgText, strlen(msgText));
	} else {
		strncpy(&myMeldung->szText2[0], msgText, strlen(msgText));
	}
}

void setTestAlarm(int myLi)
{
	char szZahl[6];
	struct MELDUNG tstMsg;
	InitMsg(&tstMsg);
	tstMsg.cModus = SET_ALARM;
	if (myLi > (myTestAlStart + 4))
		tstMsg.cModus = SET_STOERUNG;
	itoa_0(myLi,szZahl,5);
	strncpy(tstMsg.szGruppe,szZahl,5);
	strncpy(tstMsg.szMelder,"2",1);
	//	strncpy(tstMsg.szText1,szZahl,5);
	strncpy(tstMsg.szText1 ,"",20);
	strcat(tstMsg.szText1,tstMsg.szGruppe);
	strcat(tstMsg.szText1,"/");
	strcat(tstMsg.szText1,tstMsg.szMelder);
	strcat(tstMsg.szText1," DKM");
	strncpy(tstMsg.szText2 ,"Text Zeile zwei     ",20);
	strncpy(tstMsg.szText3 ,"Zeile AAÄÖÜäöüßBB   ",20);
	printDbgLevel(DebugError, "CmdAdd01 ",tstMsg.szGruppe);
	MsgAdd(tstMsg, sSrcBmz);
}

void delTestAlarm(int myLi)
{
	char szZahl[6];
	struct MELDUNG tstMsg;
	InitMsg(&tstMsg);
	tstMsg.cModus = RESET_ALARM;
	if (myLi > (myTestAlStart + 4))
		tstMsg.cModus = RESET_STOERUNG;
	itoa_0(myLi,szZahl,5);
	strncpy(tstMsg.szGruppe,szZahl,5);
	strncpy(tstMsg.szMelder,"2",1);
	strncpy(tstMsg.szText1 ,"",20);
	strcat(tstMsg.szText1,tstMsg.szGruppe);
	strcat(tstMsg.szText1,"/");
	strcat(tstMsg.szText1,tstMsg.szMelder);
	strcat(tstMsg.szText1," DKM");
	strncpy(tstMsg.szText2 ,"Text Zeile zwei     ",20);
	strcat(tstMsg.szText3," Zeile 3");
	printDbgLevel(DebugError, "DBG1020 Delete",tstMsg.szGruppe);
	MsgDelete(tstMsg, sSrcBmz);
}

char myCharString[] = "!%&-1234567890=?,.;:abcdefghijklmnopqrstuvwxyz_ABCDEFGHIJKLMNOPQRSTUVWXYZ";
char szKeyString[]  = "ErfolgIstEinProzentInspirationUndNeunundneunzigProzentTranspiration";
int8_t frameId = 70;


void incFrameId() {
	if (frameId < strlen(myCharString) -1 )
		frameId++;
	else
		frameId = 0;
#ifdef UNIT_mobileF //MZ210419
	printDbgLevel(DebugAlways, "MobileF: DBG4302 FrameId",frameId,3);
#endif
}

char* replaceHtmlSymbol(char *szText, char *szReturn) {
	unsigned char c;
	int i;
	int len = strlen(szText);
	int j = 0;
	memset(szReturn,0,sizeof(szReturn));

	for (i=0; i<len; i++) {
		c = szText[i];
		switch(c)											//SH160311 Liste überarbeitet
		{
		case 0x25 : strcat(szReturn,"*1;"); j = j + 3; break;  	// % Maskieren
		case 0x26 : strcat(szReturn,"*0;"); j = j + 3; break;  	// & Maskieren
		default : //normale Buchstaben und nicht darstellbare Zeichen
			szReturn[j] = szText[i]; j++;
			break;
		}//switch

	}//for
	//	printDbgInt("DBG4304 Str length ",j,3);
	return szReturn;
}

void encryptVigenere(char* szCryptText, char* szInText, char* szKey) {
	//char* szCryptText;
	uint16_t counter;
	uint16_t offset;
	uint8_t i;
	uint16_t k;
	uint16_t lenInText;
	uint16_t lenSzKey;
	uint8_t curLetterPos; // Aktueller Buchstabe dezimaler Wert
	uint8_t curKeyPos;		// Aktueller Schlüssel Buchstabe dezimaler Wert
	uint8_t myCharAnz;		// Anzahl gueltiger Zeichen
	char szCryptTemp[320];
	char szChar[2] = " ";
	char myChar[2] = " ";
	char myCsStr[3] = "  ";
	uint8_t myCs;

	//	strcat(szCryptText, "CSx");  // Init with 3 dummy char
	memset(szCryptTemp, 0, sizeof(szCryptTemp));
	k = (rand() % (strlen(myCharString)));
	szInText[0] = myCharString[k];
	szInText[1] = myCharString[frameId];
	incFrameId();
	counter = 0;
	offset = 0;
	lenSzKey = strlen(szKey);
	lenInText = strlen(szInText);
	myCharAnz  = strlen(myCharString);
	//  printDbgInt("DBG4001 Input lenSzKey",lenSzKey,3);
	//  printDbgInt("DBG4002 Input lenInText",lenInText,3);
	//  printDbgInt("DBG4003 Input myCharAnz",myCharAnz,3);

	for(i=0; i<lenInText; i++) {
		szChar[0] = szInText[i];

		if (pos(myCharString, szChar) >= 0) {
			myChar[0] = szKey[(counter % lenSzKey)];
			curKeyPos =  pos(myCharString, myChar);
			curLetterPos = pos(myCharString, szChar);

			k = ((curLetterPos + curKeyPos + offset) % myCharAnz);
			if (k > myCharAnz) {
				printDbgLevelInt(DebugError, "ERR4001 Falsche Position ##42",k,3);
				k = 1;
			}
			//     	printDbgInt("##59",k,3);
			szCryptTemp[i] =  myCharString[k];
			//printDbg("##60",szCryptText);
			if (i == 0) {
				offset = curLetterPos;
			}
			counter++;
		} else {
			szCryptTemp[i] = szInText[i]; // nicht verschlüsseln, wenn kein Buchstabe
		}
	}
	myCs = get_XOR_Checksum((unsigned char *)szCryptTemp);
	byte2hexasc(myCs, myCsStr);
	//  memcpy(&szCryptText[0], &myCsStr[0], 2);
	strcat(szCryptTemp,myCsStr);
#ifdef UNIT_mobileF //MZ210419
	DbgMobileF(DebugAlways, "DBG0061",szInText);
	DbgMobileF(DebugAlways, "DBG0062",szCryptTemp);
#endif
	replaceHtmlSymbol(szCryptTemp, szCryptText);
#ifdef UNIT_mobileF //MZ210419
	DbgMobileF(DebugAlways, "DBG0063",szCryptText);
#endif
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				ReplaceUmlautCP1252
//						(bisher replaceUmlaut() und replaceBlank())
//						Umlaute ->CP1252; Nicht darstellbare =blanc
//Return:
//Version:				V1.0 S.H. 13.01.2022
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ReplaceUmlautCP1252(char* MsgText)//SH220113
{
	// MS240607: Raus, da alle Zeichen in unserem Display darstellbar, bzw. mindestens wirkungslos sind.
	// Z.B. '[' (0x5B) wurde fehlerhaft zu 'Ä'. Deshalb lieber raus
	return;

	//->Zeichensatz: CP1252 = ISO8859-1 = Latin1
	int i;
	unsigned char* pTausch;
	/*Umlaute TycoRBus = CP850
		ä=0x84
		Ä=0x8e
		ö=0x94
		Ö=0x99
		ü=0x81
		Ü=0x9a
		ß=0xe1
		effeff = GSM 03.38*/

		pTausch=(unsigned char *)MsgText;
//		for(i=0;i<60;i++)
		for(i=0;i<strlen(MsgText);i++)
			{
				switch(*pTausch)
					{

						case 0xC4	:							//  Ä
						//case 0xE1:						//altes Display 4x20
						//case 0xE4 :
						//case 0x84 :
						//case 0x58 :						// MS240118: X nicht zum Ä machen (aufgefallen bei Siemens), deshalb auskommentiert
						case 0x5B	:							// GSM 03.38
						case 0x8e :							// CP850
							*pTausch=0xC4;
							break;

						case 0xD6 :							//  Ö
						//case 0xEF:						//altes Display 4x20
						case 0x5C :							// GSM 03.38
						case 0x99 :							// CP850
							*pTausch=0xD6;
							break;

						case 0xDC	:							//  Ü
						//case 0x5F :
						//case 0xF5 :						//altes Display 4x20
						case 0x5D :							//
						case 0x5E	:							// GSM 03.38
						case 0x9a :							// CP850
							*pTausch=0xDC;
							break;

						//case 'ä'
						case 0x7B	:							// GSM 03.38
						case 0x84 :							// CP850
							*pTausch=0xE4;
							break;

						//case 'ö'
						case 0x7C	:							// GSM 03.38
						case 0x94 :							// CP850
							*pTausch=0xF6;
							break;

						//case 'ü'
						case 0x7D	:							// ü
						case 0x7E	:							// GSM 03.38
						case 0x81 :							// CP850
							*pTausch=0xFC;
							break;

						case 'ß'	:							// ß
						//case 0xE2 :						//altes Display 4x20
						//case 0xE0 :
						//case 0x7E	:						//
						case 0x1e	:							// GSM 03.38
						case 0xe1 :							// CP850
							*pTausch=0xDF;
							break;
/*
//--------------------------------- France
						case 0x82	:							// e
						case 0x8a :
							*pTausch=0x65;
						break;
						case 0x85	:							// a
						case 0x83 :
							*pTausch=0x61;
						break;
//---------------------------------
 */
						default :
							if(*pTausch < 0x20)  // Steuerzeichen(??)
							*pTausch=0x20;//
							break;
					}

				pTausch++;
			}//for

}

void deviceId2Str() {
	uint8_t i;
	char Hilf[2];
	memset(Hilf,0,sizeof(Hilf));
	memset(szDeviceId,0,sizeof(szDeviceId));
	for (i = 1; i < 7; i++) {
		itoa(DEVICE_ID[i], Hilf, 16);
		if ((strlen(Hilf) % 2) != 0) {
			strcat(szDeviceId,"0");
		}
		strcat(szDeviceId,Hilf);
	}
	if(!memcmp(szDeviceId,"000000000000",12)) {  // DM230120 leere Seriennummer
		memset(szDeviceId,0,sizeof(szDeviceId));
		strcat(szDeviceId,"00");                   // 00 ==> Keine Seriennummer vorhanden
	}
}

void Melder2Meldung(MELDUNG_T *meldung, unsigned int melder) {
	sprintf(meldung->szMelder, "%03d", melder % 1000);
}



void NextWord(char* szSource, char* nexWord, uint8_t delimeter) {  //DM230421 Naechstes Wort holen
	int i;
	while ((strlen(szSource) > 0) && (szSource[0] == delimeter)) {
		strdel(szSource,0,1);
	}

	i = 0;
	while ((strlen(szSource) > 0) && (szSource[0] != delimeter)) {
		if (i > 19) {
			printDbgLevelInt(DebugError, "ERROR LNG_B ",i,1);
			nexWord[i] = '\0';
			return;
		}
		nexWord[i] = szSource[0];
		strdel(szSource,0,1);
//		printDbg("******* szSource ",szSource);
		i++;
	}
	nexWord[i] = '\0';
}

void getUpper(char* myStr) {			//DM230421 String in Grosschreibung wandeln
	while (*myStr) {
		*myStr = toupper((unsigned char) *myStr);
	  myStr++;
	}
}

char *UTF8toLatin1(char *str)
{
    unsigned char *src = (unsigned char *)str;
    unsigned char *dst = (unsigned char *)str;

    if (str == NULL)
        return NULL;

    while (*src)
    {
        if ((*src == 0xC2 || *src == 0xC3) &&
            (src[1] & 0xC0) == 0x80)
        {
            // UTF-8 nach Latin-1 konvertieren
            *dst++ = ((src[0] & 0x1F) << 6) |
                      (src[1] & 0x3F);

            src += 2;
        }
        else
        {
            // Alle anderen Bytes unverändert übernehmen
            *dst++ = *src++;
        }
    }

    *dst = '\0';

    return str;
}

/*
char *UTF8toLatin1(char *str)
{
    unsigned char *src = (unsigned char *)str;
    unsigned char *dst = (unsigned char *)str;

    if (str == NULL)
        return NULL;

    while (*src)
    {
        if (*src < 0x80)
        {
            // ASCII
            *dst++ = *src++;
        }
        else if ((*src == 0xC2 || *src == 0xC3) &&
                 (src[1] & 0xC0) == 0x80)
        {
            // UTF-8 nach Latin-1
            *dst++ = ((src[0] & 0x1F) << 6) |
                      (src[1] & 0x3F);

            src += 2;
        }
        else
        {
            // Nicht darstellbare Zeichen ersetzen
            *dst++ = '?';
            src++;

            while ((*src & 0xC0) == 0x80)
                src++;
        }
    }

    *dst = '\0';

    return str;
}
*/

void CommTxStringUTF8toLatin1(com_t myCom, const char *str) {
    const unsigned char *p = (const unsigned char *)str;

    while (*p)
    {
        if (*p < 0x80)
        {
            CommTxChar(myCom, *p++);
        }
        else if ((*p == 0xC2 || *p == 0xC3) &&
                 (p[1] >= 0x80 && p[1] <= 0xBF))
        {
            CommTxChar(myCom,
                ((p[0] & 0x1F) << 6) | (p[1] & 0x3F));

            p += 2;
        }
        else
        {
            CommTxChar(myCom, '?');
            p++;
            while ((*p & 0xC0) == 0x80)
                p++;
        }
    }
}

//-----------------------------------------------------------------------------
void printDbgCom(com_t myCom, char *VName, char *Value) {
	if ((flashAction != actNothing) && (myCom == COM_DBG)) {
		return;
	}
	if ((Com7_DbgActive == false) &&  (myCom == COM7)) {
		return;
	}

//	CommTxString(myCom,VName);
	CommTxStringUTF8toLatin1(myCom,VName);
	if (strlen(Value) > 0)
	{
		CommTxChar(myCom,'>');
//		CommTxString(myCom,Value);
		CommTxStringUTF8toLatin1(myCom,Value);
		CommTxChar(myCom,'<');
	}
	CommTxChar(myCom,0x0D);
	CommTxChar(myCom,0x0A);
}

void printDbgIntCom(com_t myCom, char *VName, int Value, int laenge) {
	if ((flashAction != actNothing) && (myCom == COM_DBG)) {
		return;
	}
	if ((Com7_DbgActive == false) &&  (myCom == COM7)) {
		return;
	}

	char szFormat[5] = "%01d";					// 4 Byte Integer
	char szVal[20];
	if ((laenge > 1) && (laenge < 10))
		szFormat[2] = 0x30 + laenge;

	sprintf(szVal,szFormat,Value);			// DM230423 sprintf fuer die Umwandlung benutzen
	CommTxString(myCom,VName);
	CommTxChar(myCom,'>');
	CommTxString(myCom,szVal);
	CommTxChar(myCom,'<');
	CommTxChar(myCom,0x0D);
	CommTxChar(myCom,0x0A);
}

void printDbgHexCom(com_t myCom, char *VName, int Value) {
	if ((flashAction != actNothing) && (myCom == COM_DBG)) {
		return;
	}
	if ((Com7_DbgActive == false) &&  (myCom == COM7)) {
		return;
	}

	char szFormat[5] = "%02X";
	char szVal[20];
	sprintf(szVal,szFormat,Value);			// DM240216 sprintf fuer die Umwandlung benutzen
																			// Kann auch 0xFFE00000 ausgeben
	CommTxString(myCom,VName);
	CommTxChar(myCom,'>');
	CommTxString(myCom,szVal);
	CommTxChar(myCom,'H');
	CommTxChar(myCom,'<');
	CommTxChar(myCom,0x0D);
	CommTxChar(myCom,0x0A);
/**  Kuerzer aber nicht besser zu lesen
	char szFormat[20] = ">%02XH<\t\n";	// Beispiel >1BH<
	char szVal[20];
	sprintf(szVal,szFormat,Value);			// DM240216 sprintf fuer die Umwandlung benutzen
																			// Kann auch 0xFFE00000 ausgeben
	CommTxString(myCom,VName);
	CommTxString(myCom,szVal);
*/
}

void printDbgStrHexCom(com_t myCom, char *VName, const uint8_t *Arr, uint16_t Len) {  //DM260511 HEX String Ausgabe
	const char hex[] = "0123456789ABCDEF";
	if ((flashAction != actNothing) && (myCom == COM_DBG)) { //DM260915 Angepasst an die anderen Debug Ausgaben
		return;
	}
	if ((Com7_DbgActive == false) &&  (myCom == COM7)) {
		return;
	}

  CommTxString(myCom, VName);
  CommTxChar(myCom, '>');
  for(uint16_t i = 0; i < Len; i++) {
      uint8_t b = Arr[i];
      CommTxChar(myCom, hex[b >> 4]);
      CommTxChar(myCom, hex[b & 0x0F]);
      CommTxChar(myCom, ' ');
  }
  CommTxChar(myCom, '<');
  CommTxChar(myCom, '\r');
  CommTxChar(myCom, '\n');
}


void printDbgLevel(t_DebugLevel level, char *name, char *desc) {
	if (isDebugLevel(level))
		printDbg(name, desc);			//DM260317 Problem das debug Ausgaben immer erfolgten
//	printDbgCom(COM_DBG, name, desc);
}

void printDbgLevelFormat(t_DebugLevel level, const char *format, ...) {
	if (!Debug.on) { return;	}		//DM260317 Problem das debug Ausgaben immer erfolgten
																//         wenn dies im Interrupt passiert gehen auf anderen Schnittstellen Daten verloren
	if (!isDebugLevel(level))
		return;

	char buffer[256];
	va_list args;
	va_start(args, format);
	vsnprintf(buffer, sizeof(buffer), format, args);
	va_end(args);
	CommTxString(COM_DBG, buffer);
}

void printDbgLevelInt(t_DebugLevel level, char *name, int value, int laenge) {
	if (isDebugLevel(level))
		printDbgInt(name, value, laenge);
}

void printDbgLevelHex(t_DebugLevel level, char *name, int hex) {
	if (isDebugLevel(level))
		printDbgHex(name, hex);
}

void printDbg(char *VName, char *Value) {
	if (!Debug.on) { return;	}
	printDbgCom(COM_DBG, VName, Value);
}

void printDbgFormat(const char *format, ...) {
	if (!Debug.on) { return;	}

	char buffer[256];
	va_list args;
	va_start(args, format);
	vsnprintf(buffer, sizeof(buffer), format, args);
	va_end(args);
	CommTxString(COM_DBG, buffer);
}


void printDbgInt(char *VName, int Value, int laenge) {
	if (!Debug.on) { return;	}
	printDbgIntCom(COM_DBG, VName, Value, laenge);
}

void printDbgHex(char *VName, int Value) {
	if (!Debug.on) { return;	}
	printDbgHexCom(COM_DBG, VName, Value);
}


// Aufruf
// printDbgStrHex("DBG7850 HexString ", (uint8_t *) myData, myLen);

void printDbgStrHex(char *VName, const uint8_t *Arr, uint16_t Len) {
	if (!Debug.on) { return;	}
    printDbgStrHexCom(COM_DBG, VName, Arr, Len);
}

void DbgMeldung(char *Msg, char *Text) {
	printDbgLevel(DebugMsg2Mem, Msg, Text);
}
void DbgMeldungInt(char* Msg, int Value, int laenge) {
	printDbgLevelInt(DebugMsg2Mem, Msg, Value, laenge);
}

void delay_ms(unsigned int ms)//SH231214 aus display.c verschoben
{
	for (int i = 0; i < ms; i++)
	{
		for (int j = 0; j < 12000; j++)
		{
			nop();
		}
		if(i%100) ResetWatchdog(); //SH220114
	}
}

void delay_us(unsigned int us)//SH231214 aus display.c verschoben
{
	for (int i = 0; i < us; i++)
	{
		for (int j = 0; j < 12; j++)
		{
			nop();
		}
		if(i%100) ResetWatchdog(); //SH220114
	}
}

/**
 * \brief Gibt Absolutwert des uebergebene double zurueck
 *
 * \param d_signed Vorzeichenbehafteter double-Wert
 *
 * \return Betrag von \see d_signed
 *
 */
double dabs(double d_signed) {
	double d_unsigned;
	if (d_signed < 0)
		d_unsigned = -d_signed;
	else
		d_unsigned = d_signed;
	return d_unsigned;
}

/**
 * \brief Gibt den groesseren der beiden doubles zurueck.
 *
 * \param d1 erster Wert
 * \param d2 zweiter Wert
 *
 * \return groesseren Wert von \see d1 und \see d2
 *
 * Es wird nicht nach Betrag gerechnet. Das Ergebnis von dmax(-1000.0, 1.0) ist also 1.0.
 *
 */
double dmax(double d1, double d2) {
	if (d1 >= d2)
		return d1;
	else
		return d2;
}

/**
 *	\brief Bin ich Geraet x?
 *
 *	\param device devFAT_FT, devFBF_FT, devFBF_C, devSIT_FT, devWA_FT oder devFAT6 oder devFBT_FT
 *	\return true, wenn ich das Geraet bin, sonst false
 */
bool is_device(Tdevice device) {
	return device == myDevice;
}

/// SysconPro-Konfiguration ausgeben
bool is_sysconpro_betriebsartmuenchenstadt() 								{ return deviceConfig->cAppExt1 		& 0x02; }
bool is_sysconpro_sondertextuestoerungmuenchen() 						{ return deviceConfig->cAppExt1 		& 0x04; }
bool is_sysconpro_Melder0WirdMelder1()					 						{ return deviceConfig->cAppExt1 		& 0x08; }//SH2511226
bool is_sysconpro_espaauftextwarten() 											{ return deviceConfig->cOptIf1 			& 0x01; }
bool is_sysconpro_punktstatttrennstrich() 									{ return deviceConfig->cOptIf1 			& 0x02; }
//bool is_sysconpro_textenurinzeile2() 												{ return deviceConfig->cOptIf1 			& 0x04; }
bool is_sysconpro_meldertypintext1() 												{ return deviceConfig->cOptIf1 			& 0x08; }
bool is_sysconpro_gruppealsbmzringanstattzone() 						{ return deviceConfig->cOptIf1 			& 0x10; }
bool is_sysconpro_strommeldungenanzeigen() 									{ return deviceConfig->cOptIf1 			& 0x20; }
bool is_sysconpro_AlarmierungSenden()			 									{ return deviceConfig->cOptIf1 			& 0x40; }//SH251128
bool is_sysconpro_AKabAlsTaster()   			 									{ return deviceConfig->cFbfPara1		& 0x02; }//SH260108
bool is_sysconpro_drahtbruchcheckaktiv() 										{ return deviceConfig->cDevSys 			& 0x01; }
bool is_sysconpro_ruhetextanzeigen() 												{ return deviceConfig->cViewRText 	& 0x01; }
bool is_sysconpro_uhrzeitanzeigen() 												{ return deviceConfig->cViewCursor 	& t_ShowDT; }
bool is_sysconpro_cursoranzeigen() 													{ return deviceConfig->cViewCursor 	& t_ShowCursor; }
bool is_sysconpro_summerpermanentaus() 											{ return deviceConfig->cAppSummer 	& 0x04; }
bool is_sysconpro_summerleitungsstoerungrepeat() 						{ return deviceConfig->cAppSummer 	& 0x02; }
bool is_sysconpro_summerabzurbmzsenden() 										{ return deviceConfig->cAppSummer 	& 0x01; }
bool is_sysconpro_summerstoerungpulsierend() 								{ return deviceConfig->cAppSummer 	& 0x10; }
bool is_sysconpro_summerstoerungein() 											{ return deviceConfig->cAppSummer 	& 0x20; }
bool is_sysconpro_summerabschaltungpulsierend() 						{ return deviceConfig->cAppSummer 	& 0x40; }
bool is_sysconpro_summerabschaltungein() 										{ return deviceConfig->cAppSummer 	& 0x80; }
bool is_sysconpro_technischealarmealsalarme() 							{ return deviceConfig->cAppSys2 		& 0x08; }
bool is_sysconpro_bereichsanzeige() 												{ return deviceConfig->cAppSys2 		& 0x02; }
//bool is_sysconpro_text1abundstwieal() 											{ return deviceConfig->cAppSys2 		& 0x04; }  SH261015 raus in letzten SysconPro entfallen
bool is_sysconpro_alarmeanzeigen() 													{ return deviceConfig->cAppMsg1 		& 0x01; }
bool is_sysconpro_stoerungenanzeigen() 											{ return deviceConfig->cAppMsg1 		& 0x02; }
bool is_sysconpro_abschaltungenanzeigen() 									{ return deviceConfig->cAppMsg1 		& 0x04; }
bool is_sysconpro_voralarmeanzeigen() 											{ return deviceConfig->cAppMsg1 		& 0x08; }
bool is_sysconpro_systemstoerungenanzeigen() 								{ return deviceConfig->cAppMsg1 		& 0x10; }
bool is_sysconpro_systemabschaltungenanzeigen() 						{ return deviceConfig->cAppMsg1 		& 0x20; }
bool is_sysconpro_technischealarmeanzeigen() 								{ return deviceConfig->cAppMsg1 		& 0x40; }
bool is_sysconpro_revisionsalarmeanzeigen() 								{ return deviceConfig->cAppMsg1 		& 0x80; }
bool is_sysconpro_ledebeneblinktbeistoerungundabschaltung() { return deviceConfig->cAppLED 			& 0x01; }
bool is_sysconpro_automatischerebenenwechsel() 							{ return deviceConfig->cAppLED 			& 0x02; }
bool is_sysconpro_textformatstandard() 											{ return fatTextConfig->cFatTextFormat 	== 0x05; }
bool is_sysconpro_textformat2x20zeichen() 									{ return fatTextConfig->cFatTextFormat 	== 0x02; }
bool is_sysconpro_textformat3zeilenstandard() 							{ return fatTextConfig->cFatTextFormat 	== 0x06; }
bool is_sysconpro_textformat3x20zeichen() 									{ return fatTextConfig->cFatTextFormat 	== 0x04; }
bool is_sysconpro_bmzschnittstelleterminierungaktiv() 			{ return deviceConfig->cBmzArg2 		& 0x01; }
bool is_sysconpro_bmzschnittstelleaktiv() 									{ return deviceConfig->cDevIf 			& 0x01; }
bool is_sysconpro_ugisbusaktiv()
{
/*SH260529 nun RedBus ueber UGIS-Klemmen
#ifdef BMZ_AlterRedBus
	return 0l;//RedBusAnpassung gibt keinen UGISBus: Erklär-Chaos SH260407
#else */
	return deviceConfig->cDevIf 			& 0x02;
//#endif
}
// Bei FBF-C immer true zurueckgeben, da FBF-C immer Steuerfunktionen
bool is_sysconpro_bluetoothaktiv()													{ return deviceConfig->cSpecialOption & 0x80; }
bool is_sysconpro_externesprotokollnein() 									{ return deviceConfig->cExtDevice 	== 0x00; }
bool is_sysconpro_externesprotokollespa() 									{ return deviceConfig->cExtDevice 	& 0x01; }
bool is_sysconpro_externesprotokollsms() 										{ return deviceConfig->cExtDevice 	& 0x02; }
bool is_sysconpro_externesprotokollwebaccessor() 						{ return deviceConfig->cExtDevice 	& 0x04; }
bool is_sysconpro_externesprotokollforwardbmz() 						{ return deviceConfig->cExtDevice 	& 0x08; }
bool is_sysconpro_ugissendennurueberkanal1() 								{ return deviceConfig->cRedDef1 		& 0x01; }
bool is_sysconpro_bmzschnittstellers232() 									{ return deviceConfig->cBmzIfDef 		== 0x01; }
bool is_sysconpro_bmzschnittstellers485hd() 								{ return deviceConfig->cBmzIfDef 		== 0x02; }
bool is_sysconpro_bmzschnittstellers485vd() 								{ return deviceConfig->cBmzIfDef 		== 0x03; }
bool is_sysconpro_schnittstellecan() 												{ return deviceConfig->cBmzIfDef 		== 0x04; }
bool is_sysconpro_bmzzeituebernehmen() 											{ return deviceConfig->cBmzArg1 		& 0x01; }
bool is_sysconpro_nurdatenverkehrmitbmzabhoeren()						{ return deviceConfig->cBmzArg1 		& 0x02; }
bool is_sysconpro_sitwaakustikstumm()												{ return deviceConfig->cSpecialOption & 0x01; }
bool is_sysconpro_sitwabmzrueckstellen()										{ return deviceConfig->cSpecialOption & 0x02; }
bool is_sysconpro_alsalternativesgeraetausgeben()						{ return deviceConfig->cDevOptA & 0x01; }
bool is_sysconpro_alternativesprotokoll()					        	{ return deviceConfig->cDevOptA & 0x02; }
//bool is_sysconpro_abschaltungsteuertalarme()								{ return deviceConfig->cAppSys1 & 0x01; } SH261015 raus in letzten SysconPro entfallen
//bool is_sysconpro_abschaltungsteuertstoerungen()						{ return deviceConfig->cAppSys1 & 0x02; } SH261015 raus in letzten SysconPro entfallen
bool is_sysconpro_geraetestoermeldungen() 									{ return deviceConfig->cAppMsg2 & 0x01; }
struct sysconpro_config sysconpro_config = {
		.BetriebsartMuenchenStadt 								= is_sysconpro_betriebsartmuenchenstadt,
		.SonderTextUEStoerungMuenchen 						= is_sysconpro_sondertextuestoerungmuenchen,
		.Melder0WirdMelder1												= is_sysconpro_Melder0WirdMelder1,
		.ESPAAufTextWarten 												= is_sysconpro_espaauftextwarten,
		.PunktStattTrennstrich 										= is_sysconpro_punktstatttrennstrich,
		//.TexteNurInZeile2 												= is_sysconpro_textenurinzeile2, SH261029 raus: obsolete nach "Neuer Standard"
		.MeldertypInText1 												= is_sysconpro_meldertypintext1,
		.GruppeAlsBMZRingAnstattZone 							= is_sysconpro_gruppealsbmzringanstattzone,
		.StromMeldungenAnzeigen 									= is_sysconpro_strommeldungenanzeigen,
		.AlarmierungSenden												= is_sysconpro_AlarmierungSenden, //SH251128
		.AKabAlsTaster														= is_sysconpro_AKabAlsTaster,//SH260108
		.DrahtbruchcheckAktiv 										= is_sysconpro_drahtbruchcheckaktiv,
		.RuhetextAnzeigen 												= is_sysconpro_ruhetextanzeigen,
		.UhrzeitAnzeigen 													= is_sysconpro_uhrzeitanzeigen,
		.CursorAnzeigen 													= is_sysconpro_cursoranzeigen,
		.SummerPermanentAus 											= is_sysconpro_summerpermanentaus,
		.SummerLeitungsstoerungRepeat 						= is_sysconpro_summerleitungsstoerungrepeat,
		.SummerAbZurBMZSenden 										= is_sysconpro_summerabzurbmzsenden,
		.SummerStoerungPulsierend 								= is_sysconpro_summerstoerungpulsierend,
		.SummerStoerungEin 												= is_sysconpro_summerstoerungein,
		.SummerAbschaltungPulsierend 							= is_sysconpro_summerabschaltungpulsierend,
		.SummerAbschaltungEin 										= is_sysconpro_summerabschaltungein,
		.TechnischeAlarmeAlsAlarme 								= is_sysconpro_technischealarmealsalarme,
		//.Text1ABUndSTWieAL 												= is_sysconpro_text1abundstwieal,  SH261015 raus in letzten SysconPro entfallen
		.Bereichsanzeige													= is_sysconpro_bereichsanzeige,
		.AlarmeAnzeigen 													= is_sysconpro_alarmeanzeigen,
		.StoerungenAnzeigen	 											= is_sysconpro_stoerungenanzeigen,
		.AbschaltungenAnzeigen 										= is_sysconpro_abschaltungenanzeigen,
		.VoralarmeAnzeigen 												= is_sysconpro_voralarmeanzeigen,
		.SystemstoerungenAnzeigen 								= is_sysconpro_systemstoerungenanzeigen,
		.SystemabschaltungenAnzeigen 							= is_sysconpro_systemabschaltungenanzeigen,
		.TechnischeAlarmeAnzeigen 								= is_sysconpro_technischealarmeanzeigen,
		.RevisionsalarmeAnzeigen 									= is_sysconpro_revisionsalarmeanzeigen,
		.LEDEbeneBlinktBeiStoerungUndAbschaltung 	= is_sysconpro_ledebeneblinktbeistoerungundabschaltung,
		.AutomatischerEbenenWechsel 							= is_sysconpro_automatischerebenenwechsel,
		.TextformatStandard 											= is_sysconpro_textformatstandard,
		.Textformat2x20Zeichen 										= is_sysconpro_textformat2x20zeichen,
		.Textformat3ZeilenStandard 	              = is_sysconpro_textformat3zeilenstandard,
		.Textformat3x20Zeichen 	                  = is_sysconpro_textformat3x20zeichen,
		.BMZSchnittstelleTerminierungAktiv   	   	= is_sysconpro_bmzschnittstelleterminierungaktiv,
		.BMZSchnittstelleAktiv 										= is_sysconpro_bmzschnittstelleaktiv,
		.UGISBusAktiv 	                          = is_sysconpro_ugisbusaktiv,
		.BluetoothAktiv														= is_sysconpro_bluetoothaktiv,
		.ExternesProtokollNein										= is_sysconpro_externesprotokollnein,
		.ExternesProtokollESPA										= is_sysconpro_externesprotokollespa,
		.ExternesProtokollSMS											= is_sysconpro_externesprotokollsms,
		.ExternesProtokollWebAccessor							= is_sysconpro_externesprotokollwebaccessor,
		.ExternesProtokollForwardBMZ							= is_sysconpro_externesprotokollforwardbmz,
		.UGISSendenNurUeberKanal1                 = is_sysconpro_ugissendennurueberkanal1,
		.BMZSchnittstelleRS232 										= is_sysconpro_bmzschnittstellers232,
		.BMZSchnittstelleRS485HD 									= is_sysconpro_bmzschnittstellers485hd,
		.BMZSchnittstelleRS485VD 									= is_sysconpro_bmzschnittstellers485vd,
		.BMZSchnittstelleCAN 											= is_sysconpro_schnittstellecan,
		.BMZZeitUebernehmen 											= is_sysconpro_bmzzeituebernehmen,
		.NurDatenverkehrMitBMZAbhoeren 						= is_sysconpro_nurdatenverkehrmitbmzabhoeren,
		.SITWAAkustikStumm												= is_sysconpro_sitwaakustikstumm,
		.SITWABMZRueckstellen											= is_sysconpro_sitwabmzrueckstellen,
		.AlsAlternativesGeraetAusgeben            = is_sysconpro_alsalternativesgeraetausgeben,
		.AlternativesProtokoll                    = is_sysconpro_alternativesprotokoll,
		//.AbschaltungSteuertAlarme									= is_sysconpro_abschaltungsteuertalarme, SH261015 raus in letzten SysconPro entfallen
		//.AbschaltungSteuertStoerungen							= is_sysconpro_abschaltungsteuertstoerungen, SH261015 raus in letzten SysconPro entfallen
		.GeraeteStoermeldungen 										= is_sysconpro_geraetestoermeldungen,
};

/**
 * \brief ASCII-Zeichen zwischen '0' und 'F'/'f' als Hex interpretieren und in Zahl zwischen 0x00 und 0x0F umwandeln.
 *
 * \param c ASCII-Zeichen
 * \return eine Zahl zwischen 0x00 und 0x0F. Bei ungültigem Zeichen wird 0 zurückgegeben.
 *
 * \details
 * Z.B.
 * - hexchar2nibble('0') gibt 0 zurück.
 * - hexchar2nibble('9') gibt 9 zurück.
 * - hexchar2nibble('A') gibt 10 == 0x0A zurück.
 * - hexchar2nibble('f') gibt 15 == 0x0F zurück.
 *
 */
uint8_t hexchar2nibble(unsigned char c) {
   if (!isxdigit(c))
  	 return 0;
   if (isdigit(c))
  	 return c - '0';
   return
  		toupper(c) - 'A' + 10;
}

/**
 * \brief zwei ASCII-Zeichen als Hex interpretieren und in ein Byte zwischen 0x00 (Eingabe "00") und 0xFF (Eingabe "FF") umwandeln.
 *
 * \param s Zeiger auf die beiden ASCII-Zeichen
 * \return Den String hexadezimal interpretiert als Byte.
 *
 * \details
 * Z.B.
 * - hexasc2word("FF") gibt 0xFF zurück.
 * - hexasc2word("0F") gibt 0x0F zurück.
 * - hexasc2word("12") gibt 0x12 zurück.
 * - hexasc2word("00") gibt 0x00 zurück.
 */
uint8_t hexasc2byte(unsigned char *s) {//ASCII in hex (1byte)
	return (hexchar2nibble(s[0]) << 4) + hexchar2nibble(s[1]);
}

/**
 * \brief Vier ASCII-Zeichen als Hex interpretieren und in ein Wort zwischen 0x0000 (Eingabe "0000") und 0xFFFF (Eingabe "FFFF") umwandeln.
 *
 * \param s Zeiger auf die vier ASCII-Zeichen
 * \return Den String hexadezimal interpretiert als Wort.
 *
 * \details
 * Z.B.
 * - hexasc2word("FFFF") gibt 0xFFFF zurück.
 * - hexasc2word("0F12") gibt 0x0F12 zurück.
 * - hexasc2word("1200") gibt 0x1200 zurück.
 */
uint16_t hexasc2word(unsigned char *s) {//ASCII in hex (2byte)
	return (hexasc2byte(&s[0]) << 8) + hexasc2byte(&s[2]);
}


/**
 * \brief Ein Byte als Hex interpretieren und als ASCII ausgeben. Der String wird nullterminiert.
 *
 * \param b Byte
 * \param wort1 Zeiger auf den String, in den das Ergebnis geschrieben wird. 3 Characters werden geschrieben, der letzte davon ist '\0'
 *
 * \details
 * Z.B.
 * - byte2hexasc(0x0a, wort1) schreibt "0A\0" in wort1.
 * - byte2hexasc(0xFF, wort1) schreibt "FF\0" in wort1.
 * - byte2hexasc(0x00, wort1) schreibt "00\0" in wort1.
 */
void byte2hexasc(uint8_t b, char *wort1)
{
	// ACHTUNG: Hier unbedingt nur Grossbuchstaben verwenden.
	// Dank einem Fehler in den Frontends geht dort die Checksummenberechnung sonst schief.
	char HexW[20] = "0123456789ABCDEF";
	wort1[0] = HexW[b / 16];
	wort1[1] = HexW[b % 16];
	wort1[2] = '\0';
}

Tdevice get_display() {
	switch (myDevice) {
		case devFAT_FT:
			return devFAT_FT;
		case devFBF_FT:
			return devNo;
		case devFBT_FT:
			return devFAT_FT;
		case devFBF_C:
			return devFBF_C;
		case devWA_FT:
			return devWA_FT;
		case devSIT_FT:
			return devSIT_FT;
		case devFBA_FT:
			return devNo;
		default:
			return devNo;
	}
}

Tdevice get_keyboard() {
	switch (myDevice) {
		case devFAT_FT:
			return devNo;
		case devFBF_FT:
			return devFBF_FT;
		case devFBT_FT:
			return devFBF_FT;
		case devFBF_C:
			return devFBF_C;
		case devWA_FT:
			return devSIT_FT;
		case devSIT_FT:
			return devSIT_FT;
		case devFBA_FT:
			return devFBA_FT;
		default:
			return devNo;
	}
}

/**
 * Nur CAN!
 */
void Trace2RX(uint8_t cRecBuffer[], uint8_t len)//cBuffer[CountBuffer] als TRACE2 ausgeben
{
	//direkt in R_CAN_RxRead() r_can_api.c einbauen? Z.1124
	unsigned char i=0;

	 if (traceLevel == TraceBMZ)
	{
		/*am Anfang in Datei "trcVersion2" - nur bei SM3
		if(TRACEold==false )
		{
			CommTxArr(COM1, "trcVersion2",11);//keine \0
			TRACEold=true;
		}*/
		//Daten
		for(i=0;i<len;i++)
		{
			CommTxChar(COM1,BMZ2SM4);
			CommTxChar(COM1,cRecBuffer[i]);
		}
	}
}

/**
 * Nur CAN!
 */
void Trace2TX(unsigned char cSendBuffer[], unsigned char len)//Sendarray als TRACE2 ausgeben
{
	/*direkt in r_can_api.c einbauen?:
	 * R_CAN_TxSetXid()//String in Buffer von CAN kopiern Z.799
	 * R_CAN_Tx()//Senden starten
	 */
	unsigned char i=0;

	if (traceLevel == TraceBMZ)
	{
		/*am Anfang in Datei "trcVersion2" - nur bei SM3
		if(TRACEold==false)
		{
			CommTxArr(COM1, "trcVersion2",11);//keine \0
			TRACEold=true;
		}*/
		//Daten
		for(i=0;i<len;i++)
		{
			CommTxChar(COM1,SM42BMZ);
			CommTxChar(COM1,cSendBuffer[i]);
		}
	}
}

uint8_t ProzentVonWert(int16_t Min, int16_t Wert, int16_t Max)
{
	//Min=round(57.2); kennt round nicht
	return (uint8_t)((((float)Wert-(float)Min)/((float)Max-(float)Min))*100);
}
