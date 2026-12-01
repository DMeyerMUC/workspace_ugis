/***********************************************************************
*                                                                     *
*  FILE        :meldungen.c  	                                       *
*  DATE        :Fri, Nov 25, 2002                                     *
*  DESCRIPTION :Meldungsverarbeitung                                  *
*  CPU TYPE    :H8/3048BF                                             *
*  Created			:Ch.K.,B.F.                                            *
*  Rev.        :1.0                                             			 *
*  Copyright 2002 SCHRANER GmbH                                       *
* 																																		 *
* DM210930 SuchMsg	Zustand muss auch gleich sein								  	 *
*	DM211019 Bei RESET ist Zustand egal																 *
*	SH220113 ReplaceUmlautCP1252() hinzu															 *
*	DM220114 Meldergruppen Offset ueberarbeitet iMsgOffset 						 *
* DM220704  wird erledigt durch Prozedur CountMessages();						 *
* DM221007 Bei RESET ist Zustand doch nicht egal										 *
* DM221011 Gruppenabschaltung  Einzelmelder werden geloescht				 *
*	SH221122 Zeilenumbruch() automatisch eingebaut 										 *
* DM221230 Das funktioniert an dieser Stelle nicht									 *
* SH230621 AnzahlTAL hinzu und zaehlen(keine Zeiger Anfang/EndeTAL	 *
*	DM230731 Rekursives Loeschen RESET_MSGALL													 *
* SH240205 OffsetAddieren(), MeldungFertigTCStandard(), MeldungFertigTC() geaendert dass auch Mixbetrieb: SysconTexte und P&P*
* DM240920  Option Syscon, sonst plug and play;  Wenn Text da, keine Anforderung an BMZ mehr noetig, Bsp.: Bosch
* SH241010 void DbgInterface() erweitert
* SH250207 MsgDelete() cModus = RESET_MSGALL = egal welcher Zustand vorher
* DM250424 Ueberarbeitung Plug and Play in Verbindung mit Syscon Texte
* DM250429 Bei 2 Zeilen Syscon Text die dritte Zeile aus PLug and Play Leeren
* DM250625 Reset Meldungen die bei ESPA nicht uebertragen werden loeschen
* DM250929 Gehende Meldung haengt im Meldungsspeicher
* SH260710 StoerungReset() separiert
* SH260807 bei Erstellung Meldung nicht pruefen Meldungsart - nur bei Anzeige
* DM260824 Der Status der Meldung hat sich geaendert, Meldung wird mit den neuen Daten ueberschrieben
* DM260916 Nur Meldungen mit entsprechendem Zustand loeschen
* DM261021 Ruhemeldungen im UGIS-Bus verteilen, nur wenn es Ruhemeldung von eigenem Geraet
*
************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

#include "init.h"

//device_hw
#include "seriell.h"
#include "display.h"
#include "hardware.h"

//shared
#include "flashprog.h"
#include "watchdog.h"
#include "utils.h"
#include "meldungen.h"
#include "if_espa.h"
#include "syscon.h"
#include "UGISbus.h"
#include "anzeige.h"
#include "fbf.h" //MZ210519
#include "timer.h" //MZ210519
#include "history.h"
#include "strings.h"
#include "moduldata.h"//SH241212

MELDUNG_T *FirstMessage;     		// Zeiger auf die erste Meldung
MELDUNG_T *LastMessage;       	// Zeiger auf die letzte Meldung

MELDUNG_T *AnfangAlarm;
MELDUNG_T *AktuellAlarm;
MELDUNG_T *EndeAlarm;

MELDUNG_T *AnfangStoerung;
MELDUNG_T *AktuellStoerung;
MELDUNG_T *EndeStoerung;

MELDUNG_T *AnfangAbschaltung;
MELDUNG_T *AktuellAbschaltung;
MELDUNG_T *EndeAbschaltung;

MELDUNG_T *AnfangBFSteuerung;   // Zeiger auf die erste Brandfallsteuerung
MELDUNG_T *AktuellBFSteuerung;  // Zeiger auf die in der ersten Zeile dargestellten Brandfallsteuerung
MELDUNG_T *EndeBFSteuerung;     // Zeiger auf die letzte Brandfallsteuerung

MELDUNG_T *AnfangVoralarm;	//SH230125 hinzu
MELDUNG_T *AktuellVoralarm;
MELDUNG_T *EndeVoralarm;

MELDUNG_T *AnfangRevision;	//SH230125 hinzu
MELDUNG_T *AktuellRevision;
MELDUNG_T *EndeRevision;

MELDUNG_T *AnfangHistory;
MELDUNG_T *AktuellHistory;
MELDUNG_T *EndeHistory;

MELDUNG_T *AktUGISBusMsg; // Zeiger auf aktuelle Meldung die im REBUS bearbeitet wird
MELDUNG_T *AktDebugMsg;  // Zeiger auf aktuelle Meldung die von Syscon gelesen wird
MELDUNG_T *AktDBMsg; //DM150424  

//TextStandard_t StandardComp; 	// Für den Vergleich einer Standardmeldung
//Text20_t FreierComp;     			// Für den Vergleich einer freien Meldung  //DM240127


deviceRuheText_t DispKundenText;
//char BMZ_Stoerung = false;
char SuAb2BMZ = false;			// Summerab Taste an BMZ Melden

unsigned char m_bDIN = true;
unsigned char CursZu; 
unsigned int lfdMsgNr = 0; 				// Fortlaufende Meldungsnummer

int iMsgOffset = 0;  						  // MeldungsOffset generiert aus szTxtOffset

unsigned int MsgAnz_ALL = 0 ;   // Nur zu Debug Zwecken
unsigned int MsgAnz_AL = 0; 	 	// Anzahl Alarme
//unsigned int MsgAnz_TAL = 0; 	 	// Anzahl TechnAlarme nicht genutzt
unsigned int MsgAnz_ST = 0; 		// Anzahl Stoerungen
unsigned int MsgAnz_AB = 0; 		// Anzahl Abschaltungen

unsigned int MsgAnz_VA = 0; 		// Anzahl Voralarm	//SH230125
unsigned int MsgAnz_REV = 0; 		// Anzahl Revisionsalarm 	//SH230125
unsigned int MsgAnz_SST = 0; 		// Anzahl System Steuerungen
unsigned int MsgAnz_SAB = 0; 		// Anzahl System Abschaltungen
unsigned int MsgAnz_FST = 0; 		// Anzahl FAT Stoerungen

unsigned int MsgAnz_BF = 0; 		// Anzahl Brandfall Steuerungen
unsigned int MsgAnz_LA = 0; 		// Anzahl Loeschanlagen Steuerungen
unsigned int MsgAnz_Hi = 0; 		// Anzahl ESPA Meldungen
unsigned int MsgAnz_ELSE = 0; 	// Anzahl sonstiger Meldungen

unsigned int MsgAnz_RUHE = 0; 	// Anzahl der Ruhemeldungen

unsigned int OldAnz_AL = 0; 	 	// Anzahl Alarme
//unsigned int OldAnz_TAL = 0; 	 	// Anzahl TechnAlarme  nicht genutzt
unsigned int OldAnz_ST = 0; 		// Anzahl Stoerungen
unsigned int OldAnz_AB = 0; 		// Anzahl Abschaltungen
unsigned int OldAnz_VA = 0; 		// Anzahl Voralarm	//SH230125
unsigned int OldAnz_Rev = 0; 		// Anzahl Revisionsalarm 	//SH230125
unsigned int OldAnz_BF = 0; 		// Anzahl Brandfall Steuerungen
unsigned int OldAnz_LA = 0; 		// Anzahl Loeschanlagen Steuerungen
unsigned int OldAnz_Hi = 0; 		// Anzahl Offener ESPA Meldungen
unsigned int OldAnz_ELSE = 0; // Anzahl sonstiger Meldungen


// MS220916: Speichern des letzten Alarms fuer Anzeige am FBF-C
bool isLetzterAlarmInitialised = false;
MELDUNG_T letzterAlarm = {0};

uint32_t BMZ_AL_COUNT = 0;						// DM211124 Gesamtanzahl der Alarme in der BMZ

unsigned char Flag_Sirene = 1;
unsigned char mobileFLanError = false; //DM150428 Wenn keine Verbindung zur DB anders loeschen

unsigned char MSG2RED = 0;
unsigned char MSGForward2Syscon = false;					// Syscon als mobileF Gateway
unsigned char MSG2SysconActive = false;		// Damit OnTimerSysConMobileF nicht ins Senden pfuscht

//Prototypen
void Zeilenumbruch(MELDUNG_T *MyMsg);//SH221004 Zeilenumbruch bei Leerzeichen(Austria pflicht)

void StoreRuhetext(void) {
	strncpy(DispKundenText.line0, (char *)ruheTexte->szRText1, 20);
	strncpy(DispKundenText.line1, (char *)ruheTexte->szRText2, 20);
	strncpy(DispKundenText.line2, (char *)ruheTexte->szRText3, 20);
}

void Add2History(MELDUNG_T *NewMsg) {
	printDbgLevel(DebugError, "Warnung: Leere Funktion Add2History ", "gerufen");
}
/*
void Add2DelMobilef(MELDUNG_T *MyMsg) {
		printDbgHex("DBG3046 MyMsg cModus    ", MyMsg->cModus);
	MyMsg->cModus = RESET_MSGAFTERSEND;
		printDbgHex("DBG3047 MyMsg cModus    ", MyMsg->cModus);
}
*/

uint8_t getSearchMode(uint8_t myMode) {
//	if ((myMode == SET_ALARM) || (myMode == SET_VORALARM) || (myMode == SET_REVISION))
//	return(0x81);
	if ((myMode == SET_STOERUNG) || (myMode == SET_SYSTEMSTOERUNG) || (myMode == SET_TECHALARM))
		return(0x82);
	if ((myMode == SET_ABSCHALTUNG) || (myMode == SET_SYSTEMABSCHALTUNG))
		return(0x84);
	return(0x81);     // SET_ALARM, SET_VORALARM, SET_REVISION
}

uint8_t TextSuchenStandard2Md2(struct MELDUNG *NewMsg) {
	TextStandard2M2_t searchItem;
	TextStandard2M2_t *RomText;								//DM230714
	TextStandard2M2_t *TextItem1 = NULL;
	TextStandard2M2_t *TextItem2 = NULL;
	TextStandard2M2_t *TextItem3 = NULL;
	TextStandard2M2_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;

	DbgMeldung("DBG7601 TextSuchenStandard2Md2 ","");
	RomText = (TextStandard2M2_t *)(START_TEXT);
	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[6], 5);  	//szGruppe ist 11 Stellig fuer den Vergleich nur die letzten 5 Stellen
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 2);

	searchMode = getSearchMode(NewMsg->cModus);

	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung
		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,5)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,2)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("00",RomText->szMelder,2)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8012 Text found  DbgMeldung ",TextItem1->szGruppe);
		strncpy(&NewMsg->szText1[9],TextItem1->szText1,11);
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		if (matchMode == 0) {
			if (searchMode == 0x82)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_stoerung(LEN_12, BMZSTOERUNG));
			if (searchMode == 0x84)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_abschaltung(LEN_12));
		}
		return(1);
	}
	return(0);
}

uint8_t TextSuchenStandard2Md3(struct MELDUNG *NewMsg) {
	TextStandard2M3_t searchItem;
	TextStandard2M3_t *RomText;								//DM230714
	TextStandard2M3_t *TextItem1 = NULL;
	TextStandard2M3_t *TextItem2 = NULL;
	TextStandard2M3_t *TextItem3 = NULL;
	TextStandard2M3_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;

	DbgMeldung("DBG7601 TextSuchenStandard2Md3 ","");

//	DbgMeldung("DBG7601 1 ",NewMsg->szGruppe);
//	DbgMeldung("DBG7601 2 ",NewMsg->szMelder);


	RomText = (TextStandard2M3_t *)(START_TEXT);

	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[6], 5);  	//szGruppe ist 11 Stellig fuer den Vergleich nur die letzten 5 Stellen
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 3);

	searchMode = getSearchMode(NewMsg->cModus);

//	DbgMeldung("DBG7601 ##1 ",searchItem.szGruppe);
//	DbgMeldung("DBG7601 ##2 ",searchItem.szMelder);


	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung

		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,5)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,3)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("000",RomText->szMelder,3)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8012 Text found  DbgMeldung ",TextItem1->szGruppe);
		if (NewMsg->szText1[8] != ' ') {  // Bei dreistelliger Meldernummer wird ein Blank eingefuegt
			NewMsg->szText1[9] = ' ';
			strncpy(&NewMsg->szText1[10],TextItem1->szText1,10);
		} else {
			strncpy(&NewMsg->szText1[9],TextItem1->szText1,11);
		}
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		if (matchMode == 0) {
			if (searchMode == 0x82)
				strncpy(&NewMsg->szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);
			if (searchMode == 0x84)
				strncpy(&NewMsg->szText1[9],get_s_abschaltung(LEN_12),11);
		}
		return(1);
	}
	return(0);
}

uint8_t TextSuchenStandard3Md2(struct MELDUNG *NewMsg) {
	TextStandard3M2_t searchItem;
	TextStandard3M2_t *RomText;								//DM230714
	TextStandard3M2_t *TextItem1 = NULL;
	TextStandard3M2_t *TextItem2 = NULL;
	TextStandard3M2_t *TextItem3 = NULL;
	TextStandard3M2_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;
//	char tmpStr[10] = "";

	DbgMeldung("DBG7601 TextSuchenStandard3Md2","");
	RomText = (TextStandard3M2_t *)(START_TEXT);
	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[6], 5);  	//szGruppe ist 11 Stellig fuer den Vergleich nur die letzten 5 Stellen
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 2);

	searchMode = getSearchMode(NewMsg->cModus);

	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung
//		printDbgLevel(DebugAlways, "DBG8010 ROM Grp ",RomText->szGruppe);
/*
	memset(tmpStr,0,sizeof(tmpStr));
	strncpy(tmpStr, RomText->szGruppe, 5);
	printDbgLevel(DebugAlways, "DBG8007 RomText->szGruppe ",tmpStr);
*/
		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,5)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,2)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("00",RomText->szMelder,2)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8012 Text found  DbgMeldung ",TextItem1->szGruppe);
		if (NewMsg->szText1[8] != ' ') {  // Bei dreistelliger Meldernummer wird ein Blank eingefuegt
			NewMsg->szText1[9] = ' ';
			strncpy(&NewMsg->szText1[10],TextItem1->szText1,10);
		} else {
			strncpy(&NewMsg->szText1[9],TextItem1->szText1,11);
		}
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		strncpy(NewMsg->szText3,TextItem1->szText3,20);
		if (matchMode == 0) {
			if (searchMode == 0x82)
				strncpy(&NewMsg->szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);
			if (searchMode == 0x84)
				strncpy(&NewMsg->szText1[9],get_s_abschaltung(LEN_12),11);
		}
		return(1);
	}
	return(0);
}

uint8_t TextSuchenStandard3Md3(struct MELDUNG *NewMsg) {
	TextStandard3M3_t searchItem;
	TextStandard3M3_t *RomText;								//DM230714
	TextStandard3M3_t *TextItem1 = NULL;
	TextStandard3M3_t *TextItem2 = NULL;
	TextStandard3M3_t *TextItem3 = NULL;
	TextStandard3M3_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;
//	char tmpStr[10] = "";

	DbgMeldung("DBG7601 TextSuchenStandard3Md3","");
	RomText = (TextStandard3M3_t *)(START_TEXT);
	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[6], 5);  	//szGruppe ist 11 Stellig fuer den Vergleich nur die letzten 5 Stellen
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 3);

	searchMode = getSearchMode(NewMsg->cModus);

	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung
//		printDbgLevel(DebugAlways, "DBG8010 ROM Grp ",RomText->szGruppe);
/*
	memset(tmpStr,0,sizeof(tmpStr));
	strncpy(tmpStr, RomText->szGruppe, 5);
	printDbgLevel(DebugAlways, "DBG8007 RomText->szGruppe ",tmpStr);
*/
		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,5)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,3)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("000",RomText->szMelder,3)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8012 Text found  DbgMeldung ",TextItem1->szGruppe);
		strncpy(&NewMsg->szText1[9],TextItem1->szText1,11);
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		strncpy(NewMsg->szText3,TextItem1->szText3,20);
		if (matchMode == 0) {
			if (searchMode == 0x82)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_stoerung(LEN_12, BMZSTOERUNG));
			if (searchMode == 0x84)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_abschaltung(LEN_12));
		}
		return(1);
	}
	return(0);
}

uint8_t TextSuchen2x20(struct MELDUNG *NewMsg) {
	Text2x20_t searchItem;
	Text2x20_t *RomText;								//DM230714
	Text2x20_t *TextItem1 = NULL;
	Text2x20_t *TextItem2 = NULL;
	Text2x20_t *TextItem3 = NULL;
	Text2x20_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;
//	char tmpStr[20] = "";
	//CommTxString(COM1, "tTextSuchen2x20()");//
	DbgMeldung("DBG7603 TextSuchen2x20 ","");
	RomText = (Text2x20_t *)(START_TEXT);
	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[0], 11);
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 3);

	searchMode = getSearchMode(NewMsg->cModus);

	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung
//		printDbgLevel(DebugAlways, "DBG8010 ROM Grp ",RomText->szGruppe);
		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,11)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,3)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("000",RomText->szMelder,3)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8015 Text found Gruppe ",TextItem1->szGruppe);
		strncpy(NewMsg->szText1,TextItem1->szText1,20);
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		//if ((matchMode == 0) && (!sysconpro_config.Text1ABUndSTWieAL())) {  //SH261015 raus in letzten SysconPro entfallen: Text1ABUndSTWieAL = Beruecksichtigung ST und AB wie AL
		if(matchMode == 0){ //SH261015 neu
			if (searchMode == 0x82)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_stoerung(LEN_12, BMZSTOERUNG));
			if (searchMode == 0x84)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_abschaltung(LEN_12));
		}
		return(1);
	}
	return(0);
}

uint8_t TextSuchen3x20(struct MELDUNG *NewMsg) {
	Text3x20_t searchItem;
	Text3x20_t *RomText;								//DM230714
	Text3x20_t *TextItem1 = NULL;
	Text3x20_t *TextItem2 = NULL;
	Text3x20_t *TextItem3 = NULL;
	Text3x20_t *TextItem4 = NULL;
	uint8_t searchMode = 0;
	uint8_t matchMode = 0;
	uint8_t romMode = 0;
//	char tmpStr[20] = "";

	DbgMeldung("DBG7603 TextSuchen3x20 ","");
	RomText = (Text3x20_t *)(START_TEXT);
	strncpy(searchItem.szGruppe, &NewMsg->szGruppe[0], 11);
	strncpy(searchItem.szMelder, &NewMsg->szMelder[0], 3);

	searchMode = getSearchMode(NewMsg->cModus);

	while(RomText->cReserve == 0x00) {
		romMode = RomText->cModus;
		if (romMode == 0x88) romMode = 0x82;  // System Stoerung zu Stoerung
		if (romMode == 0x90) romMode = 0x84;  // System Abschaltung zu Abschaltung
//		printDbgLevel(DebugAlways, "DBG8010 ROM Grp ",RomText->szGruppe);
		if(!strncmp(searchItem.szGruppe,RomText->szGruppe,11)) { 				// Gruppe vorhanden
			if(!strncmp(searchItem.szMelder,RomText->szMelder,3)) {				// Melder vorhanden
				if (searchMode == romMode )  { 														  // gesuchter cModus gefunden
					TextItem1 =  RomText;
					matchMode = 1;
					DbgMeldung("DBG8042 TextItem1 found GRP, MD, cModus ",TextItem1->szGruppe);
				}	else {
					TextItem3 =  RomText;																			// Gruppe und Melder 00 stimmen
					DbgMeldung("DBG8044 TextItem3 found GRP, MD,        ",TextItem3->szGruppe);
				}
			} else if (!strncmp("000",RomText->szMelder,3)) {							// Melder 00 ==> Gruppe
				if (searchMode == romMode) {  														  // gesuchter cModus gefunden
				TextItem2 =  RomText;
				DbgMeldung("DBG8046 TextItem2 found GRP, cModus,     ",TextItem2->szGruppe);
				matchMode = 1;
				}
				else {														// Gruppe und Melder 00 stimmen aber cModus nicht
					TextItem4 =  RomText;
					DbgMeldung("DBG8048 TextItem4 found GRP, cModus,     ",TextItem4->szGruppe);
				}
			}
		}
		RomText++;
	}
	if (TextItem1 == NULL) TextItem1 = TextItem2;   // MelderGruppe und Status stimmen, Melder 00
	if (TextItem1 == NULL) TextItem1 = TextItem3;   // MelderGruppe und Melder stimmen, Status nicht
	if (TextItem1 == NULL) TextItem1 = TextItem4;   // MelderGruppe            stimmet, Melder 00 und Status nicht

	if (TextItem1 == NULL) {
		return(0);									// Kein Text gefunden
	} else {
		DbgMeldung("DBG8014 Text found Gruppe ",TextItem1->szGruppe);
		strncpy(NewMsg->szText1,TextItem1->szText1,20);
		strncpy(NewMsg->szText2,TextItem1->szText2,20);
		strncpy(NewMsg->szText3,TextItem1->szText3,20);
		if (matchMode == 0) {
			if (searchMode == 0x82)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_stoerung(LEN_12, BMZSTOERUNG));
			if (searchMode == 0x84)
				snprintf(&NewMsg->szText1[8], 12, " %s", get_s_abschaltung(LEN_12));
		}
		return(1);
	}
	return(0);
}



int SystemStAktiv()
{
	volatile MELDUNG_T *Hilf;

	if (AnfangStoerung == NULL) 
		return 0;

	Hilf = FirstMessage;
	do
	{
		if ((Hilf->cModus == SET_FATSTOERUNG) && (Hilf->msgSource == cMyAdr)) //DM231020 nur meine Systemstoerung Rueckmelden
			return 1;
		Hilf=Hilf->next;
	}	while (Hilf != NULL);  
	return 0;	
}

uint8_t Msg2ExtDevice(MELDUNG_T *MyMsg) {
	if ((EspaInterface != t_IfRunning) && (mobileFInterface != t_IfRunning)) {
		return 0;
	}

	if (sysconpro_config.ESPAAufTextWarten() && (MyMsg->cDStatus & bMsgIncomplete) && (EspaInterface == t_IfRunning))  //Boschmeldung ohne Update Text ==> return
		return 0;

	if ((mobileFInterface != t_IfRunning) && (mobileFLanError))
	{
		DbgMeldung("§ LAN001 Message delete because of LanError ", MyMsg->szGruppe);
		return 0;
	}

	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)//SH250917 loeschen/erstellen aber nicht ESPA/mobileF im Wartungsmodus
	{
		printDbgLevel(DebugExternIfInfo, "EXT0043 Msg2ExtDevice Msg not send cause Wartungsmode for Group ", MyMsg->szGruppe);
		return 0;
	}

	printDbgLevel(DebugExternIfInfo, "EXT0040 Msg2ExtDevice extMsgMark2Send ON for Group ", MyMsg->szGruppe);
	SetByte(&MyMsg->extStatus, extMsgMark2Send, ON);
	return 1;
}

void InitMsg(MELDUNG_T *MyMsg)
{
	memset(MyMsg,0,sizeof(MELDUNG_T));
}

void SetMsgOffset() {
	long nOffset;
	char *ErrPtr = NULL;

//	printDbg("INF4040 ***** Offset Erstellung ", deviceConfig->szTxtOffset);

	nOffset = strtol(deviceConfig->szTxtOffset, &ErrPtr, 10);
	if (*ErrPtr != 0x00) {		// Fehler bei Umwandlung
		printDbgLevel(DebugExternIfInfo, "ERR4040 ERROR Offset Erstellung ", deviceConfig->szTxtOffset);
		return;
	}
	iMsgOffset = nOffset;
	//printDbgLevelInt(DebugAlways, "DBG4040 Gruppen Offset ", iMsgOffset, 5);
}

void InitMsgSpeicher() {
	if (devOperatingMode >= opSlave)  // Device arbeitet als Master BMZ und UGIS Bus
		MSG2RED = true;
	InitListe();
	SetMsgOffset();
}

unsigned char ShowOnlyWhenSysconText(MELDUNG_T *MyMsg)															//DM250428 Nur Syscon Texte
{  
//printDbgHex("EXT0120 ***** ",MyMsg->cModus);
	if ((PlugPlayActiv == dTxtSysconOnly) && (MyMsg->cModus != SET_FATSTOERUNG)) 	//DM250626 Systemstoerungen werden immer angezeigt
		return(1);
	else
		return(0);
}

MELDUNG_T *SuchEspaMsg(MELDUNG_T *Liste) {
	if(Liste==NULL)
		return(NULL);

	do {
		if (extMsgMark2Send & Liste->extStatus) 		{
//			printDbg("EXT0010",Liste->szGruppe);
			SetByte(&Liste->extStatus, extMsgMark2Send, OFF);
			SetByte(&Liste->extStatus, extMsgIsInProcess, ON);
			return(Liste);
		}
		Liste=Liste->next;
	}	while (Liste != NULL);
//	printDbg("EXT0120 ***** ",Liste->szGruppe);
	return(NULL);	  
}

MELDUNG_T *SuchEspaMsg2Delete(MELDUNG_T *Liste) {  //DM250625 Reset Meldungen die bei ESPA nicht uebertragen werden loeschen
	if(Liste==NULL)
		return(NULL);

	do {
		if (Liste->cModus >= RESET_VORALARM)	{
			return(Liste);
		}
		Liste=Liste->next;
	}	while (Liste != NULL);
//	printDbg("EXT0120 ***** ",Liste->szGruppe);
	return(NULL);
}

MELDUNG_T *SuchMsg(MELDUNG_T MyMsg, MELDUNG_T *Liste)//sucht nach genau der Gr/Mel! Offset wird nicht addiert, Stellenanzahl muss gleich!
{
	if(Liste==NULL)
	{
		//CommTxString(COM1, "\tSuchMsg: Liste=NULL");//
		return(NULL);
	}

	//CommTxString(COM1, "\tSuchMsg2:");CommTxString(COM1, MySzGruppe);CommTxChar(COM1, '/');CommTxString(COM1, MyMsg.szMelder);//
	do
	{
		//CommTxString(COM1, "\t SeeMsg :");CommTxString(COM1, Liste->szGruppe);//
		if(!memcmp(MyMsg.szGruppe,Liste->szGruppe,11))
		{
			//CommTxString(COM1, "\t Gruppe gefunden Mel:");CommTxString(COM1, MyMsg.szMelder);CommTxChar(COM1, '_');CommTxString(COM1, Liste->szMelder);//
			if  ((!memcmp(MyMsg.szMelder,Liste->szMelder,3)) ||   // Melder stimmt ueberein
					 (!strcmp("000",MyMsg.szMelder)))                 // Melder 0 ==> Gruppen Ereignis
			{																											// DM210930 SuchMsg	Zustand muss auch gleich sein
				//CommTxString(COM1, " Melder auch gefunden:");CommTxChar(COM1, MyMsg.cModus);CommTxChar(COM1, Liste->cModus);//
//DM250212 Wenn Gruppe und Melder stimmen, dann ist die Meldung schon im Speicher.
//				 Der cModus spielt keine Rolle mehr,
//				if ((MyMsg.cModus == Liste->cModus) || (MyMsg.cModus -0x20 == Liste->cModus) || (MyMsg.cModus == RESET_MSGALL) 		// DM230731 Alles zuruecksetzen
//						|| (MyMsg.cModus +0x20 == Liste->cModus) )//SH250210 auch wenn SET_ vorhanden und RESET_ gesucht
					return(Liste);
				//else=nicht gefunden:
			}
		}
		Liste=Liste->next;
	}	while (Liste != NULL);

	//CommTxString(COM1, " -Msg nicht gefunden!");//
	return(NULL);	  
}   

// **FirstMsg Zeiger auf Speicher wo Adresse *FirstMsg gespeichert ist und diese Adresse wird neu gesetzt
//void DeleteFromList(MELDUNG_T *ItemDel, MELDUNG_T *FirstMsg, MELDUNG_T *LastMsg)  //Falsch
void DeleteFromList(MELDUNG_T *ItemDel, MELDUNG_T **FirstMsg, MELDUNG_T **LastMsg)  //Richtig
{
	MELDUNG_T *Hilf;	

	if (AktDBMsg == ItemDel)					
		AktDBMsg = NULL;

	if (AktUGISBusMsg == ItemDel)
		AktUGISBusMsg = NULL;

	if (AktDebugMsg == ItemDel)
		AktDebugMsg = NULL;

	if(*FirstMsg == ItemDel)					// Erste Meldung wird geloescht  Startzeiger auf naechste Msg
		*FirstMsg = ItemDel->next;

	if(*LastMsg == ItemDel)						// Letzte Meldung wird geloescht  Endezeiger auf vorherige Msg
		*LastMsg = ItemDel->prev;

	if (ItemDel->prev != NULL)
	{
		Hilf = ItemDel->prev;
		Hilf->next = ItemDel->next;
	}

	if (ItemDel->next != NULL)
	{
		Hilf = ItemDel->next;
		Hilf->prev = ItemDel->prev;
	}	  

	MsgAnz_ALL--;
	free(ItemDel);
}

uint32_t tstcnt = 0;

void Free_Msg(MELDUNG_T *ItemList) {
	MELDUNG_T *SuchItem;	
	MELDUNG_T *Hilf;	
	uint8_t delUgis;
	uint8_t delExt;
	uint8_t delMsg = false;
	uint8_t MsgGoing;
	uint8_t MsgExtErr;
	uint8_t MsgRedErr;
//	uint8_t MsgOutErr;


	tstcnt++;
//	if ((tstcnt % 40000 == 0))
//		printDbg("DBG5075 *******","");

	SuchItem = ItemList;
	while (SuchItem != NULL) {
		Hilf = SuchItem->next;

//		if ((tstcnt % 40000 == 0))
//			printDbgFormat("DBG5076 ***A-- Free_Msg Gruppe %s  cModus 0x%02X,  RedStatus  0x%02X  extMsgReady2Delete  0x%02X\n", SuchItem->szGruppe,  SuchItem->cModus, SuchItem->RedStatus, SuchItem->extStatus);

		delUgis = ((MSG2RED == true) && (SuchItem->RedStatus & bMsgFree));              //UGIS gesendet - darf geloescht werden
		delExt = ((mobileFInterface == t_IfRunning) || (EspaInterface == t_IfRunning)); //DM2506625  ESPA oder mobileF aktiv
		delExt = ((delExt == true) && (SuchItem->extStatus & extMsgReady2Delete));	    //Extern gesendet  - darf geloescht werden

		if (delUgis && (mobileFInterface != t_IfRunning))				// UGIS BUS aktiv und kein Externes Geraet
			delMsg = true;																				// UGIS BUS gesendet 															==> Meldung loeschen

		if (delExt && (MSG2RED != true) )												// Externes Geraet Aktiv und UGIS-Bus Stoerung
			delMsg = true;																				// Extern gesendet  															==> Meldung loeschen

		if (delUgis && delExt)	//Normal Fall wenn alles OK 					// UGIS Bus aktiv und Externes Geraet Aktiv
			delMsg = true;																				// UGIS Bus gesendet und Externes Geraet gesendet ==> Meldung loeschen


//		if ((SuchItem->RedStatus & bMsgFree) && (SuchItem->extStatus & extMsgReady2Delete)) { //DM250212
		if (delMsg) {
//			printDbgFormat("DBG5076 ****-- Free_Msg Gruppe %s  cModus 0x%02X,  RedStatus  0x%02X  extMsgReady2Delete  0x%02X\n", SuchItem->szGruppe,  SuchItem->cModus, SuchItem->RedStatus, SuchItem->extStatus);
			DbgMeldung("DBG6471 Free_Msg Gruppe ",SuchItem->szGruppe);
			DeleteFromList(SuchItem,&FirstMessage,&LastMessage);
			delMsg = false;//SH250623 sonst alle folgenden Msg geloescht
		}
																													//DM250929 Gehende Meldung haengt im Meldungsspeicher
		MsgGoing = (SuchItem->cModus >= RESET_VORALARM);
		MsgExtErr = ((SuchItem->extStatus == 0)  && (mobileFInterface == t_IfRunning));
		MsgRedErr = (SuchItem->RedStatus == 0);
//		MsgOutErr = ((SuchItem->extStatus == 0) && (SuchItem->RedStatus == 0));   // Meldung ist markiert als UGIS und Extern gesendet ==> Gibt es eigentlich nicht
		if (MsgGoing == true) {
			if ((MsgRedErr == true) && (MsgExtErr == false)) {
				SuchItem->AdrArray = TargetAddresses;
				SetByte(&SuchItem->RedStatus, bMsg2Delete, ON);					// Nochmal im Bus senden
			}
			if ((MsgRedErr == false) && (MsgExtErr == true)) {
				SetByte(&SuchItem->extStatus, extMsgMark2Send, ON);			// Nochmal extern senden
			}
			if ((MsgRedErr == true) && (MsgExtErr == true)) {					// Nochmal im Bus und extern senden
				SuchItem->AdrArray = TargetAddresses;
				SetByte(&SuchItem->RedStatus, bMsg2Delete, ON);
				SetByte(&SuchItem->extStatus, extMsgMark2Send, ON);
			}
		}

		SuchItem = Hilf;
	}	
	ItemList = SuchItem;
	return;										//	##DM090125
}	

unsigned char Delete_Msg(MELDUNG_T MyMsg, MELDUNG_T *ItemList, 
		MELDUNG_T **FirstMsg, MELDUNG_T **LastMsg, char Add2His)
{
	MELDUNG_T *Hilf;	
	MELDUNG_T *SuchItem;
//	char newStatus = false;
	//	char hilf[2] = " ";
	DbgMeldung("DBG4280 Delete_Msg szGruppe ", MyMsg.szGruppe);

	SuchItem = SuchMsg(MyMsg, ItemList);
	if (SuchItem == NULL)
		return(0);

	while (SuchItem != NULL)
	{
		Hilf = SuchItem->next;

//			newStatus = (SuchItem->cModus != MyMsg.cModus); // DM150429 Verhindern von LOOP wenn Msg noch nicht gesendet
//			printDbgLevelHex(DebugAlways, "DBG3043 SuchItem ",SuchItem->cModus);

			if (SuchItem->cModus < RESET_VORALARM)				 	// Setzen der RESET Meldung
				SuchItem->cModus = SuchItem->cModus + 0x20;  	// cModus auf entsprechende RESET Msg setzen
//			printDbgInt("DBG4202 Delete_Msg Zustand", SuchItem->cModus,2);//101=0x65=systemstoerung

			if (true == Msg2ExtDevice(SuchItem)) {			// Loeschmeldung muss noch an externes Geraet gesendet werden
				printDbg("EXT0041 Delete_Msg ", "Return");
				return(0);																// deshalb hier kein loeschen
			}

			DbgMeldung("§ DBG4101 Delete_Msg","bMsgDelete");
			if ((MSG2RED) && (SuchItem->msgSource == cMyAdr)) {	// Wenn UGISBus dann nicht direkt loeschen sondern nur markierung setzen
				DbgMeldung("§ DBG1113 MSG2RED","*****");
				SuchItem->AdrArray = TargetAddresses; //DM100722 Ziel hier setzen
				SetByte(&SuchItem->RedStatus, bMsg2Delete, ON);
				DbgMeldung("§ DMX1020 RedStatus","bMsg2Delete");
				return(0);
			} else 	{
				printDbgLevelFormat(DebugMsg2Mem, "DBG1115 Delete_Msg Gruppe %s  cModus 0x%02X,  RedStatus  0x%02X\n", SuchItem->szGruppe,  SuchItem->cModus, SuchItem->RedStatus);
			}		
		if (!(EspaInterface == t_IfRunning) && !(mobileFInterface == t_IfRunning)) {	// Weder RED Bus noch WEB accessor
				DbgMeldung("§ DBG1116 DeleteFromList",SuchItem->szGruppe);
				DeleteFromList(SuchItem, FirstMsg, LastMsg);
			}	
		SuchItem = SuchMsg(MyMsg,Hilf);
	}	
	return(1);	
}

void UpDateAl()
{
	if(AnfangAlarm==NULL)
		EndeAlarm=NULL;
}	

void UpDateSt()
{
	if(AnfangStoerung==NULL)
		EndeStoerung=NULL;
}	

void UpDateAb()
{
	if(AnfangAbschaltung==NULL)
		EndeAbschaltung=NULL;
}

void UpDateBF()
{
	if(AnfangBFSteuerung==NULL)
		EndeBFSteuerung=NULL;
}

//-------------------------------------------------------------------------------------------------------------
unsigned char DeleteFromMsgList(MELDUNG_T MyMsg, MELDUNG_T *ItemList)
{
	//	printDbg("DBG4126 DeleteFromMsgList", "aaaa");
	if (!Delete_Msg(MyMsg, ItemList, &FirstMessage, &LastMessage, true))
		return(false);

	return(true);
}

unsigned char DeleteAlarm(struct MELDUNG MyMsg, struct MELDUNG *ItemList)
{
//	if (!Delete_Msg(MyMsg, ItemList, &AnfangAlarm, &EndeAlarm, true, Add2His))
//	if (!Delete_Msg(MyMsg, ItemList, &AnfangAlarm, &EndeAlarm, true))
	MyMsg.cModus = SET_ALARM;
	if (!DeleteFromMsgList(MyMsg, FirstMessage)) // Normales Löschen
		return(false);

	UpDateAl();
	return(true);
}
//-------------------------------------------------------------------------------------------------------------
unsigned char DeleteStoerung(struct MELDUNG MyMsg, struct MELDUNG *ItemList)
{
//	if (!Delete_Msg(MyMsg, ItemList, &AnfangStoerung, &EndeStoerung, true))
	MyMsg.cModus = SET_STOERUNG;
	if (!DeleteFromMsgList(MyMsg, FirstMessage)) // Normales Löschen
		return(false);

	UpDateSt();
	return(true);
}

unsigned char DeleteAbschaltung(struct MELDUNG MyMsg, struct MELDUNG *ItemList)
{
//	if (!Delete_Msg(MyMsg, ItemList, &AnfangStoerung, &EndeStoerung, true))
	MyMsg.cModus = SET_ABSCHALTUNG;
	if (!DeleteFromMsgList(MyMsg, FirstMessage)) // Normales Löschen
		return(false);

	UpDateAb();
	return(true);
}

void FreeMessages()	{			//  IM UGISBus Betrieb werden hier die Meldungen geloescht
		Free_Msg(FirstMessage);
}

void InitListe(void)
{
	FirstMessage = NULL;
	LastMessage = NULL;

	AnfangAlarm=NULL;
	AktuellAlarm=NULL;
	EndeAlarm=NULL;    

	AnfangStoerung=NULL;
	AktuellStoerung=NULL;
	EndeStoerung=NULL;

	AnfangAbschaltung=NULL;
	AktuellAbschaltung=NULL;
	EndeAbschaltung=NULL;

	AnfangVoralarm=NULL;//SH230203 hinzu
	AktuellVoralarm=NULL;
	EndeVoralarm=NULL;

	AnfangRevision=NULL;//SH230203 hinzu
	AktuellRevision=NULL;
	EndeRevision=NULL;

	AnfangBFSteuerung=NULL;
	AktuellBFSteuerung=NULL;
	EndeBFSteuerung=NULL;    		    

	AnfangHistory = NULL;
	AktuellHistory = NULL;
	EndeHistory = NULL;
}

void Kopieren(MELDUNG_T *NewMsg, MELDUNG_T *Liste)//(*von, *nach)
{
	strcpy(Liste->szGruppe,NewMsg->szGruppe);
	strcpy(Liste->szMelder,NewMsg->szMelder);
	Liste->cModus = NewMsg->cModus;
	Liste->cDStatus = NewMsg->cDStatus;
	memcpy(Liste->arUSE,NewMsg->arUSE,sizeof(NewMsg->arUSE));		
	strcpy(Liste->szText1,NewMsg->szText1);
	strcpy(Liste->szText2,NewMsg->szText2);              
	strcpy(Liste->szText3,NewMsg->szText3);              
	Liste->TimeStamp = NewMsg->TimeStamp;
	Liste->extStatus = NewMsg->extStatus;
	Liste->msgSource  = NewMsg->msgSource;
	Liste->RedStatus  = NewMsg->RedStatus;
	Liste->AdrArray   = NewMsg->AdrArray;
}

void UpDateMsg(MELDUNG_T *NewMsg, MELDUNG_T *AktMsg)//nur Texte update(nicht cModus, ...)
{
	AktMsg->RedStatus = NewMsg->RedStatus;
	AktMsg->cDStatus  = NewMsg->cDStatus; 	//CR120305 abgearbeitete nicht wiederholen
	//was mit areUSE[]? -> freie Bits in Anpassung behandelt
	AktMsg->AdrArray = 0;
	if (AktMsg->msgSource  == cMyAdr) {			// Nur eigene Meldungen ueber den UGISBus schicken
		AktMsg->AdrArray = TargetAddresses;  	//DM100722  Ziel hier setzen
	}
	//printDbgInt("DMxx9 ",AktMsg->FATStatus,3);
	//	AktMsg->FATStatus=NewMsg->AdrArray;
//	Zeilenumbruch(NewMsg);//DM221229 Das funktioniert so nicht  SH221122 TODO Syscon konfigurierbar

	if (strlen(NewMsg->szText1))
		strcpy(AktMsg->szText1,NewMsg->szText1);
	if (strlen(NewMsg->szText2))
		strcpy(AktMsg->szText2,NewMsg->szText2);              
	if (strlen(NewMsg->szText3))
		strcpy(AktMsg->szText3,NewMsg->szText3);

//printDbgLevel(DebugExternIfInfo, "EXT0080 UpDateMsg *********** Group ", AktMsg->szGruppe);
	Msg2ExtDevice(AktMsg);
}

uint8_t DeleteOneRuheMsg(uint16_t myAnz) {			//DM250929 Wenn zu sendene Ruhemeldung, dann diese loeschen
	MELDUNG_T *tmpItem;
	MELDUNG_T *Hilf;
	if (myAnz == 0) {
		return (false);
	}
	tmpItem = FirstMessage;
	while (tmpItem != NULL) {
		Hilf = tmpItem->next;
		if (tmpItem->cModus >= RESET_VORALARM) {
//					printDbg("DBG8402 Delete Gruppe ",tmpItem->szGruppe);
				printDbgLevelFormat(DebugError, "DBG8402 Speicherüberlauf Ruhe Meldung %s geloescht Anzahl Meldungen  %d \n", tmpItem->szGruppe, MsgAnz_ALL);
				MELDUNG_T *toDelete = tmpItem;
         DeleteFromList(toDelete, &FirstMessage, &LastMessage);
				return (true);
			}
			tmpItem = Hilf;
		}
	return (false);
}

uint8_t DeleteOneMsg(uint16_t myAnz, uint8_t myModus) {			//DM250904 Wenn Speicher voll eine Meldung loeschen
	MELDUNG_T *tmpItem;
	MELDUNG_T *Hilf;
	if (myAnz > 2) {
		uint8_t l = 0;
		tmpItem = FirstMessage;
		while (tmpItem != NULL) {
			Hilf = tmpItem->next;
			if (tmpItem->cModus == myModus) {
				l++;
				if (l == 2) {
//					printDbg("DBG8402 Delete Gruppe ",tmpItem->szGruppe);
					printDbgLevelInt(DebugError, "DBG8402 Speicherüberlauf Eine Meldung geloescht Anzahl Meldungen  ",MsgAnz_ALL,4);
					MELDUNG_T *toDelete = tmpItem;
          DeleteFromList(toDelete, &FirstMessage, &LastMessage);
					return (true);
				}
			}
			tmpItem = Hilf;
		}
	}
	return (false);
}

//MELDUNG_T *ErzeugeMeldung(MELDUNG_T *NewMsg, MELDUNG_T *AnfangListe, MELDUNG_T *EndeListe) 

/*
	Mindestens eine Meldung der Kapegorie bleibt erhalten
	Beim loeschen wird immer die erste Meldung geloescht
	Beim Ueberschreiben wird immer die letzte Meldung ueberschrieben

	Alarme 		:  Für neue Alarme werden History, Stoerungen und Abschaltungen geloescht wenn moeglich
							 ansonsten werden die Meldungen überschrieben
	Störungen :  Sind zwei oder mehr Stoerungen vorhanden werden Sie ueberschrieben
							 ansonsten wird versucht Speicher aus History oder Abschaltung zu bekommen
	Abschaltung  Sind zwei oder mehr Abschaltungen vorhanden werden Sie ueberschrieben
							 ansonsten wird versucht Speicher aus History oder Stoerung zu bekommen
	History 		 Gehende Meldungen an ESPA wird nur gespeichert, wenn Speicher vorhanden		

	DM101121 Meldungsverarbeitung erneuert Min 3 Alarme pro Kategorie						 

 */
MELDUNG_T *ErzeugeMeldung(MELDUNG_T *NewMsg) {
	uint8_t b;
	MELDUNG_T *neu;

	neu = (MELDUNG_T *) malloc(sizeof(MELDUNG_T));
	if (neu == NULL) {
//		printDbgFormat("DBG8400 FreeMessage MsgAnz_AL   >%d<  MsgAnz_ST >%d<  MsgAnz_AB >%d<  \n", MsgAnz_AL, MsgAnz_ST, MsgAnz_AB);
		b = false;
		if (b == false) { b =	DeleteOneRuheMsg(MsgAnz_RUHE); }					 			//DM250929 Wenn es im Speicher eine Ruhemeldung gibt, diese zuerst loeschen
		if (b == false) { b =	DeleteOneMsg(MsgAnz_AB, SET_ABSCHALTUNG); 	}		//DM250905 Speicher freigeben, wenn voll
		if (b == false) { b =	DeleteOneMsg(MsgAnz_BF, SET_BFSTEUERUNG); 	}
		if (b == false) { b =	DeleteOneMsg(MsgAnz_ST, SET_STOERUNG); 	  	}
		if (b == false) { b =	DeleteOneMsg(MsgAnz_VA, SET_VORALARM); 	  	}
		if (b == false) { b =	DeleteOneMsg(MsgAnz_REV, SET_REVISION); 	  }
		if (b == false) { b =	DeleteOneMsg(MsgAnz_AL, SET_ALARM); 	  		}
		neu = (MELDUNG_T *) malloc(sizeof(MELDUNG_T));
	}

	if(neu != NULL)
	{
		MsgAnz_ALL++;
		InitMsg(neu);
		Kopieren(NewMsg, neu);
		//printDbg("CmdAdd04 ",neu->szGruppe);
		if(LastMessage == NULL)
		{
			FirstMessage=neu;
			LastMessage = neu;
			neu->next = NULL;
			neu->prev = NULL;
			//printDbg("CmdAdd05 ",FirstMessage->szGruppe);
			return(LastMessage);
		}
		else
		{
			neu->prev = LastMessage;
			LastMessage->next = neu;
			LastMessage = neu;
			neu->next = NULL;
			//printDbg("CmdAdd06 ",LastMessage->szGruppe);
			return(LastMessage);
		}
	}  	// ACHTUNG Heap Speicher in r_bsp_config.h
	else  // wenn kein Speicher vorhanden
	{   // die letzte Meldung wird überschrieben
		if (LastMessage != NULL)
			Kopieren(NewMsg, LastMessage);
		printDbgLevelInt(DebugError, "DBG8404 Speicherüberlauf Letzte Meldung wird überschrieben. Anzahl Meldungen  ",MsgAnz_ALL,4);
//		printDbgFormat("DBG8400 NoMemory MsgAnz_AL   >%d<  MsgAnz_ST >%d<  MsgAnz_AB >%d<  \n", MsgAnz_AL, MsgAnz_ST, MsgAnz_AB);
		return(LastMessage);
	}
}

int isShowMsg(MELDUNG_T Meldung) 					// Pruefen der cAppMsg1
{																											
	//SH220927 überarbeitet

	/* meldungen.h
		#define SET_KUNDENTEXT      			0x3E	// >
		#define NOTHING             			0x3F	// ?
		#define SET_VORALARM     		 			0x40	// @
		#define SET_ALARM        		 			0x41	// A
		#define SET_STOERUNG      				0x42	// B
		#define SET_BFSTEUERUNG						0x43	// C
		#define SET_ABSCHALTUNG   				0x44  // D
		#define SET_SYSTEMSTOERUNG      	0x45  // E
		#define SET_SYSTEMABSCHALTUNG   	0x46	// F
		#define SET_FATSTOERUNG      			0x47	// G	Device Stoerung
		#define SET_REVISION							0x49	// I
		#define SET_TECHALARM							0x4a	// J
		#define SET_DEVSTOERUNG      			0x4B	// K   Device Stoerung nicht ueber REBBUS weiterleiten

		flashprog.c
		Bedeutung von cAppMsg1  Auswerten von
			Bit0	01H Alarme
			Bit1	02H Störungen
			Bit2	04H Abschaltungen
			Bit3	08H Technische Alarme / Voralarme
			Bit4	10H Systemstoerungen
			Bit5	20H Systemabschaltungen
			Bit6	40H Steuergruppen  "BFSTEUERUNG"
			Bit7	80H Revisions Alarme
			1F=0001 1111
*/
	//CommTxString(COM1, "\t\t Msg cModus,cAppMsg:");CommTxChar(COM1, Meldung.cModus);CommTxChar(COM1, deviceConfig->cAppMsg1);//

	//Alarme
	if ((Meldung.cModus==SET_ALARM) && (!sysconpro_config.AlarmeAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Alarme anzeigen");
		return false;
	}
	//Störungen
	if ((Meldung.cModus==SET_STOERUNG) && (!sysconpro_config.StoerungenAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Störungen anzeigen");
		return false;
	}
	//Abschaltungen
	if ((Meldung.cModus==SET_ABSCHALTUNG) && (!sysconpro_config.AbschaltungenAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Abschaltungen anzeigen");
		return false;    			
	}

	//Systemstörungen
	if (Meldung.cModus==SET_SYSTEMSTOERUNG && (!sysconpro_config.SystemstoerungenAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Systemstörungen anzeigen");
		return false;    			
	}

	//Systemabschaltungen
	if ((Meldung.cModus==SET_SYSTEMABSCHALTUNG) && (!sysconpro_config.SystemabschaltungenAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Systemabschaltungen anzeigen");
		return false;    			
	}

	//TAL techn. Alarme SH230621 separat
	if ( (Meldung.cModus==SET_TECHALARM) && (!sysconpro_config.TechnischeAlarmeAnzeigen()))
	{
		DbgMeldung("MSG001 ","Keine Technische Alarme anzeigen");
		return false;
	}
	// Voralarm SH230621 separat
		if (  (Meldung.cModus==SET_VORALARM) 	&& (!sysconpro_config.VoralarmeAnzeigen()))
		{
			DbgMeldung("MSG001 ","Keine Voralarme anzeigen");
			return false;
		}
/* nur Oesterreich hier raus SH230621
	//Steuergruppen / Brandfallsteuerungen
	if ( ((Meldung.cModus==SET_BFSTEUERUNG) || (Meldung.cModus==SET_BRANDFALL))
			&& (!(deviceConfig->cAppMsg1 & 0x40)))  // DM091019 Voralarme und Technische Alarme
	{
		DbgMeldung("MSG001 ","Keine Steuergruppen/Brandfallsteuerungen anzeigen");
		return false;
	}
*/
	//Revisionsalarm
	if ((Meldung.cModus==SET_REVISION) && (!sysconpro_config.RevisionsalarmeAnzeigen()))  // DM091019 Voralarme und Technische Alarme
	{
		DbgMeldung("MSG001 ","Keine Revisionsalarme anzeigen");
		return false;
	}


	return true;		// Meldungen sollen angezeigt werden
}

//-------------------- Speichern der Meldung

void MeldungSave(MELDUNG_T *NewMsg) {
	MELDUNG_T *SuchItem;

	Msg2ExtDevice(NewMsg);    //DM130126  Erst BITs setzen, dann speichern

	SuchItem = SuchMsg(*NewMsg, FirstMessage);			//DM250212 TODO
	if (SuchItem != NULL) {
		if (SuchItem->cModus != NewMsg->cModus) {    // Den cModus setzen
			DbgMeldung("MSG1002 Meldung schon im Speicher mit anderem cModus ",SuchItem->szGruppe);
			Kopieren(NewMsg, SuchItem);								//DM260824 Der Status der Meldung hat sich geaendert, Meldung wird mit den neuen Daten ueberschrieben
		} else {
			DbgMeldung("MSG1002 Meldung schon im Speicher ",SuchItem->szGruppe);
		}
		return;
	}


#if defined(deviceFAT_FT) || defined(deviceSIT_FT) || defined(deviceFAT6) || defined(deviceSIT_WA) || defined(deviceFBT_FT) || defined(deviceBWBT_FT)//SH230313
	if( (NewMsg->cModus==SET_ALARM)/* || (NewMsg->cModus==SET_VORALARM)*/ )//SH240209 nur Alarme in History!
		Alarm2His(NewMsg);
#endif

	ErzeugeMeldung(NewMsg);
}      

void Zeilenumbruch(MELDUNG_T *MyMsg)//SH221122 Zeilenumbruch bei Leerzeichen(Austria pflicht)
{
	//siehe utils.c void str2szText(struct MELDUNG *myMeldung, char *msgText)	//DM221229


/* DM221230 Das funktioniert an dieser Stelle nicht
 * Man kann nicht wissen ob die letzten Buchstaben in der Zeile zu den ersten Buchstaben
 * in der nächsten Zeile gehören. Es können auch zwei einzelne Wörter sein.
 * Die einzige sinnvolle Moeglichkeit ist es, dies beim erstellen der szTexte zu tun.
	uint8_t T1cnt=0, T2cnt=0;//Stelle eletztes Leerzeichen
	uint8_t MTcnt=0;//Zähler MyText
	uint8_t UmbruchZeile=0;// in welcher Zeile harter Umbruch erkannt
	char MyText[71];

	//Test:
	//strcpy(MyMsg->szText1, "   18/1 Zeile1 volle");//
	//strcpy(MyMsg->szText2, "Zeile2 der lange Tex");//
	//strcpy(MyMsg->szText3, "t geht noch weiter..");//
	//CommTxString(COM1, "\t\tOrginalmeldung:\t");//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText1[i]);CommTxChar(COM1, '\t');//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText2[i]);CommTxChar(COM1, '\t');//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText3[i]);//


	if(deviceConfig->cAppPlugPlay & 0x05)//oder separater Haken TODO
	{
		//CommTxString(COM1, "\tZeilenumbruch: Textmodus - Zeilenumbruch @user");//
		return;//Textmodus
	}


	//Init MyText
	memset(MyText,0,sizeof(MyText));MyText[70]=0;
printDbg("DBG43200 ****** ",MyMsg->szText1);
	//Text1->2 harter Zeilenumbruch?
	if((MyMsg->szText1[19] != ' ') && (MyMsg->szText2[0] != ' '))
	{
		//CommTxString(COM1, "\t  Zeile1-2 harter Umbruch erkannt");//
		UmbruchZeile |= 0x01;//ende Z2 Umbruch
		for(T1cnt=19;T1cnt>0;T1cnt--)	if(MyMsg->szText1[T1cnt]==' ')	break;//letztes Leerzeichen
		MyMsg->szText1[T1cnt]=0;//neues Ende
	}

	//T2-3 harter Zeilenumbruch
	if( (UmbruchZeile & 0x01)==0)//Zeile1 war OK - wenn erste schon nio ->alles neu afteilen
	if((MyMsg->szText2[19] != ' ') && (MyMsg->szText3[0] != ' '))
	{
		//CommTxString(COM1, "\t  Zeile2-3 harter Umbruch erkannt");//
		UmbruchZeile |= 0x02;//ende Z2 Umbruch
		for(T2cnt=19;T2cnt>0;T2cnt--)	if(MyMsg->szText2[T2cnt]==' ')	break;//letztes Leerzeichen
		MyMsg->szText2[T2cnt]=0;//neues Ende
	}

	//Gesamttext ab Problem in MyText
	if(UmbruchZeile & 0x01)//schon Zeile1-2
	{
		strcat(MyText, &MyMsg->szText1[T1cnt+1]);//Rest Text1 keine ' ' da harte umbrüche
		strcat(MyText, MyMsg->szText2);//komplett Text2
		strcat(MyText, MyMsg->szText3);//komplett Text3
	}
	if(UmbruchZeile & 0x02)//nur in Zeile2-3
	{
		strcat(MyText, &MyMsg->szText2[T2cnt+1]);//Rest Text2
		strcat(MyText, MyMsg->szText3);//komplett Text3
	}
	//CommTxString(COM1, "\t  MyText:");for(i=0;i<50;i++)CommTxChar(COM1, MyText[i]);//

	//neu in Text1+2+3
	if(UmbruchZeile & 0x01)//in Zeile1-2
	{
		strncpy(MyMsg->szText2, MyText,20);//Text2 komplett
		T2cnt=19;
		if((MyMsg->szText2[19] != ' ') && (MyText[20] != ' '))
			for(MTcnt=19;MTcnt>0;MTcnt--)	if(MyText[MTcnt]==' ')
			{
				MyMsg->szText2[MTcnt++]=0;//net Zeichen in T2=Ende
				break;//letztes Leerzeichen
			}
		strncpy(MyMsg->szText3, &MyText[MTcnt],20);//ab letzten Leerzeichen in T3
	}
	if(UmbruchZeile & 0x02)//in Zeile2-3
	{
		strncpy(MyMsg->szText3, MyText,20);//eben nur 20 Zeichen
	}
	//CommTxString(COM1, "\tZeilenumbruch() fertig:\t");//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText1[i]);CommTxChar(COM1, '\t');//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText2[i]);CommTxChar(COM1, '\t');//
	//for(i=0;i<20;i++)CommTxChar(COM1, MyMsg->szText3[i]);CommTxChar(COM1, '\t');//
 */
}

void OffsetAddieren(MELDUNG_T *MyMsg)			// Offset wird auf die szGruppe addiert
{
	long nGruppe;
	char *ErrPtr = NULL;
	long nErgebnis;

	if(sysconpro_config.Melder0WirdMelder1() && (MyMsg->cModus==SET_ALARM || MyMsg->cModus==SET_VORALARM || MyMsg->cModus==SET_TECHALARM) )//SH251126
	{
		//nur bei Alarm, VA, TAL -> ST, AB, Rev koennte auch ganze Gruppe gemeint
		if(!strcmp(MyMsg->szMelder, "000")) strcpy(MyMsg->szMelder, "001");
		Format5_2(MyMsg);
	}

	if (0 == iMsgOffset)				// Kein Offset zurueck
		return;

	printDbgLevel(DebugInternalInfo, "TRC1016 szGruppe",MyMsg->szGruppe);
	nGruppe = strtol(MyMsg->szGruppe, &ErrPtr, 10);
	if (*ErrPtr != 0x00)		// Fehler bei Umwandlung
		return;
	nErgebnis = nGruppe + iMsgOffset;
	printDbgLevelInt(DebugInternalInfo, "TRC1017 Group",nErgebnis,6);

	itoa_5(nErgebnis,MyMsg->szGruppe);//###szGruppe immer nur 5stellig!
	//oder: sprintf(MyMsg->szGruppe, "%011d", nErgebnis % 1000000000); ging nicht?!
	/*geht:
	char sGruppe[12]="00000000000";
	strncpy(&sGruppe[6], TempMsg.szGruppe, 5);
	strncpy(TempMsg.szGruppe, sGruppe,12);
	*/

	//auch in szText1 SH240207
	Format5_2(MyMsg);//SH240207

	printDbgLevel(DebugInternalInfo, "TRC1018 szGruppe",MyMsg->szGruppe);

} 

//SH230721 umgebaut dass auch RESET_ALARM nicht auf SET_VORALARM...
//SH260710 einzelne Stoerungen separiert
void ResetMsg(uint8_t msgType, uint8_t devIdx) {
	MELDUNG_T *Hilf;
	MELDUNG_T *Hilf2;

	Hilf2 = FirstMessage;
	while (Hilf2 != NULL)
	{
		Hilf = Hilf2;
//	printDbgHex("DBG5020 ******1 ResetMsg cModus",Hilf->cModus);
//	printDbg("DBG5021 ******1 ResetMsg cModus",Hilf->szGruppe);
		Hilf2 = Hilf2->next;
		switch(Hilf->cModus)
		{
		case SET_ALARM :
		//case SET_VORALARM :
		//case SET_REVISION :
		//case SET_TECHALARM :
			//  			printDbgInt("DBG2501 device ", devIdx, 2);
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_ALARM))
			{
				Hilf->cModus = RESET_ALARM;
				printDbgLevelHex(DebugInternalInfo, "DBG2002 ResetMsg msgType ", msgType);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_VORALARM ://SH230623 einzeln
			//  			printDbgInt("DBG2501 device ", devIdx, 2);
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_VORALARM))
			{
				Hilf->cModus = RESET_VORALARM;
				printDbgLevelHex(DebugInternalInfo, "DBG2003 ResetMsg msgType ", msgType);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_REVISION ://SH230623 einzeln
			//  			printDbgInt("DBG2501 device ", devIdx, 2);
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_REVISION))
			{
				Hilf->cModus = RESET_REVISION;
				printDbgLevelHex(DebugInternalInfo, "DBG2004 ResetMsg msgType ", msgType);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_TECHALARM ://SH230623 einzeln
			//  			printDbgInt("DBG2501 device ", devIdx, 2);
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_TECHALARM) )
			{
				Hilf->cModus = RESET_TECHALARM;
				printDbgLevelHex(DebugInternalInfo, "DBG2005 ResetMsg msgType ", msgType);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;

		case SET_STOERUNG ://SH260710 separiert
			if ((Hilf->msgSource == devIdx) && msgType == RESET_STOERUNG)
			{
				Hilf->cModus = RESET_STOERUNG;
				printDbgLevelHex(DebugInternalInfo, "DBG2104 ResetMsg cModus ",FirstMessage->cModus);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_SYSTEMSTOERUNG ://SH260710 separiert
			if ((Hilf->msgSource == devIdx) && msgType == RESET_SYSTEMSTOERUNG)
			{
				Hilf->cModus = RESET_SYSTEMSTOERUNG;
				printDbgLevelHex(DebugInternalInfo, "DBG2105 ResetMsg cModus ",FirstMessage->cModus);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_FATSTOERUNG://SH260710 separiert										// DM080603 GSM und ESPA Stoerungen
			if ((Hilf->msgSource == devIdx) && msgType == RESET_FATSTOERUNG)
			{
				Hilf->cModus = RESET_FATSTOERUNG;
				printDbgLevelHex(DebugInternalInfo, "DBG2106 ResetMsg cModus ",FirstMessage->cModus);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_DEVSTOERUNG:
			if ((Hilf->msgSource == devIdx) && msgType == RESET_DEVSTOERUNG)
			{
				Hilf->cModus = RESET_DEVSTOERUNG;
				printDbgLevelHex(DebugInternalInfo, "DBG2107 ResetMsg cModus ",FirstMessage->cModus);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_ABSCHALTUNG :
		case SET_SYSTEMABSCHALTUNG :
			if ((Hilf->msgSource == devIdx) && ((msgType == RESET_ABSCHALTUNG)||(msgType == RESET_SYSTEMABSCHALTUNG) ) )
			{
				Hilf->cModus = RESET_ABSCHALTUNG;
				printDbgLevelInt(DebugInternalInfo, "DBG2042 Abschaltung devIdx ", devIdx, 2);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_BFSTEUERUNG :
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_BFSTEUERUNG))
			{	//SH220323 hinzu
				Hilf->cModus = RESET_BFSTEUERUNG;
				printDbgLevel(DebugInternalInfo, "DBG2043  ","SET_BFSTEUERUNG");//
				MsgDelete(*Hilf, sSrcSelf);
			}

			break;
		case RESET_MSGALL :
			//DM230731 Keine Aktion notwendig
			break;
		default:
//			printDbgLevelHex(DebugAlways, "DBG2044 Unbekannte Meldung  cModus ",Hilf->cModus); 			//DM230911 deaktiviert
			break;

		}
		Hilf = Hilf->next;
	}
	/* SH230623 bisher: RESET_ALARM loescht auch Voralarm/Revision...
	while (Hilf2 != NULL)
	{
		Hilf = Hilf2;
		//printDbgHex("DBG5020 ******1 ResetMsg cModus",Hilf->cModus);
		Hilf2 = Hilf2->next;
		switch(Hilf->cModus)
		{
		case SET_ALARM :
		case SET_VORALARM :
		case SET_REVISION :
		case SET_TECHALARM :
			//  			printDbgInt("DBG2501 device ", devIdx, 2);
			if ((Hilf->msgSource == devIdx) && ( (msgType == RESET_ALARM)||(msgType == RESET_VORALARM)||(msgType == RESET_REVISION)||(msgType == RESET_TECHALARM) ))
			{
				Hilf->cModus = RESET_ALARM;
				printDbgLevelInt(DebugAlways, "DBG2002 Alarm device ", msgType, 2);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_STOERUNG :
		case SET_SYSTEMSTOERUNG :
		case SET_FATSTOERUNG:										// DM080603 GSM und ESPA Stoerungen
		case SET_DEVSTOERUNG:
			if ((Hilf->msgSource == devIdx) && ( (msgType == RESET_STOERUNG)||(msgType == RESET_SYSTEMSTOERUNG)||(msgType == RESET_FATSTOERUNG)||(msgType == RESET_DEVSTOERUNG) ))
			{
				Hilf->cModus = RESET_STOERUNG;
				printDbgLevelHex(DebugAlways, "DBG5020 ******2 ResetMsg cModus",FirstMessage->cModus);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_ABSCHALTUNG :
		case SET_SYSTEMABSCHALTUNG :
			if ((Hilf->msgSource == devIdx) && ((msgType == RESET_ABSCHALTUNG)||(msgType == RESET_SYSTEMABSCHALTUNG) ) )
			{
				Hilf->cModus = RESET_ABSCHALTUNG;
				printDbgLevelInt(DebugAlways, "DBG2042 Abschaltung devIdx ", devIdx, 2);
				MsgDelete(*Hilf, sSrcSelf);
			}
			break;
		case SET_BFSTEUERUNG :
			if ((Hilf->msgSource == devIdx) && (msgType == RESET_BFSTEUERUNG))
			{	//SH220323 hinzu
				Hilf->cModus = RESET_BFSTEUERUNG;
				printDbgLevel(DebugAlways, "DBG2043  ","SET_BFSTEUERUNG");//
				MsgDelete(*Hilf, sSrcSelf);
			}

			break;
		default:
			printDbgLevelHex(DebugAlways, "DBG2044 Unbekannte Meldung  cModus ",Hilf->cModus); 			break;
		}
		Hilf = Hilf->next;
	}
	 */
}

void AlarmReset(uint8_t devIdx)
{
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_ALARM, devIdx);
} 

void VoralarmReset(uint8_t devIdx)  //SH230203 hinzu
{
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_VORALARM, devIdx);
}

void RevisionReset(uint8_t devIdx)  //SH230203 hinzu
{
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_REVISION, devIdx);
}

void TalReset(uint8_t devIdx)//SH230721
{
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_TECHALARM, devIdx);
}

void StoerungReset(uint8_t devIdx, StoerungResetMode_t mode)
{         
	if (NULL == FirstMessage)
		return;
	if (mode & stoerReset)
		ResetMsg(RESET_STOERUNG, devIdx);
	if (mode & fatstoerReset)							//SH260710 separiert
		ResetMsg(RESET_FATSTOERUNG, devIdx);
	if (mode & devstoerReset)							//SH260710 separiert
		ResetMsg(RESET_DEVSTOERUNG, devIdx);
	if (mode & systemstoerReset) 					//SH260710 separiert
		ResetMsg(RESET_SYSTEMSTOERUNG, devIdx);
}

void AbschaltungReset(uint8_t devIdx)
{         
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_ABSCHALTUNG, devIdx);
}

void BrandfallReset(uint8_t devIdx)
{         
	if (NULL == FirstMessage)
		return;
	ResetMsg(RESET_BFSTEUERUNG, devIdx);
}

void HistoryReset(void)
{         
	MELDUNG_T *Hilf;

	if (NULL == AnfangHistory)
		return;

	while (AnfangHistory != NULL)
	{
		Hilf=AnfangHistory;
		AnfangHistory=AnfangHistory->next;
		free(Hilf);
	}
	EndeHistory=AnfangHistory;
}

void ZentralenReset(void)
{         
	printDbgLevelInt(DebugBmzIfInfo, "DBG5022 ZentralenReset",cMyAdr,3);
//	printDbgInt("DBG5022 ZentralenReset",cMyAdr,3);
	AlarmReset(cMyAdr);
	StoerungReset(cMyAdr, bmzstoerReset);//SH260710 Soerung und Systemstoerung - keine FATSTOERUNG und DEVSTOERUNG
	AbschaltungReset(cMyAdr);
	BrandfallReset(cMyAdr)	;
	VoralarmReset(cMyAdr);//SH230203 hinzu
	RevisionReset(cMyAdr);//SH230203 hinzu
	TalReset(cMyAdr);//SH230721 hinzu
	FbfRasterWiederholen();//Raster lokal nochmal an BMZ (nach NeustartBMZ / Wiederanlauf Schnittstelle) SH241212
}

void ZentralenResetRed(uint8_t devAdr)
{
	printDbgLevelInt(DebugBmzIfInfo, "DBG5020 ZentralenResetRed",devAdr,3);
//	printDbgInt("DBG5020 ZentralenResetRed",devAdr,3);
	AlarmReset(devAdr);
	StoerungReset(devAdr, allstoerReset);//SH260710
	AbschaltungReset(devAdr);
	BrandfallReset(devAdr)	;
	VoralarmReset(devAdr);//SH230203 hinzu
	RevisionReset(devAdr);//SH230203 hinzu
	TalReset(cMyAdr);//SH230721 hinzu																
}

void NoTextFound(MELDUNG_T *MyMsg, char mbDIN) //"STÖRUNG" in erste Zeile
{
	//CommTxString(COM1, "\tNoTextFound()");//
	DbgMeldung("DBG3610 NoTextFound fuer Gruppe ",MyMsg->szGruppe);
	if (mbDIN)  // ##DM090923  Aenderung wegen gleicher Text bei AL, ST Ab 
	{
		fb9(MyMsg->szText1);		// Wichtig damit string laenge 9 ist, ansonsten kann nicht kopiert werden
		strncpy(&MyMsg->szText1[9],"           ",11); 
	}

	if ((MyMsg->cModus == SET_ALARM) || (MyMsg->cModus == SET_VORALARM) || (MyMsg->cModus == SET_REVISION))		// Gruppen + Melder   Zeile zwei bleibt leer
	{
//		strcpy(MyMsg->szText2,MsgLeer);
		fb20(MyMsg->szText2);
		fb20(MyMsg->szText3);
	}

	if ((MyMsg->cModus == SET_STOERUNG) || (MyMsg->cModus == SET_TECHALARM))		// Gruppen + Melder   Zeile zwei bleibt leer
	{
		//if ((mbDIN) && (!sysconpro_config.Text1ABUndSTWieAL()))  SH261015 raus in letzten SysconPro entfallen: Text1ABUndSTWieAL
		if(mbDIN)//SH261015 neu
		{
			if (MyMsg->cModus == SET_STOERUNG)
				snprintf(&MyMsg->szText1[8], 12, " %s", get_s_stoerung(LEN_12, BMZSTOERUNG));
			else//SH230721 separat
				snprintf(&MyMsg->szText1[8], 12, " %s", (char *)s_techalarm_12[currentLanguage]);
		}
//		strcpy(MyMsg->szText2,MsgLeer);
		fb20(MyMsg->szText2);
		fb20(MyMsg->szText3);
	}

	if ((MyMsg->cModus == SET_SYSTEMSTOERUNG) || (MyMsg->cModus == SET_FATSTOERUNG))
	{
		strcpy(MyMsg->szText1,get_s_stoerung(LEN_21, MyMsg->cModus == SET_SYSTEMSTOERUNG ? BMZSTOERUNG : enFATSTOERUNG));
		fb20(MyMsg->szText2);									
		fb20(MyMsg->szText3);
	}

	if ((MyMsg->cModus == SET_ABSCHALTUNG)) 				// Gruppen + Melder   Zeile zwei bleibt leer
	{
		//if ((mbDIN) && (!sysconpro_config.Text1ABUndSTWieAL()))  SH261015 raus in letzten SysconPro entfallen: Text1ABUndSTWieAL
		if(mbDIN)//SH261015 neu
			snprintf(&MyMsg->szText1[8], 12, " %s", get_s_abschaltung(LEN_12));
//		strcpy(MyMsg->szText2,MsgLeer);
		fb20(MyMsg->szText2);
		fb20(MyMsg->szText3);
	}

	if ((MyMsg->cModus == SET_SYSTEMABSCHALTUNG))		// ## chk SET_SYSTEMABSCHALTUNG
	{
		strcpy(MyMsg->szText1,get_s_abschaltung(LEN_21));
		fb20(MyMsg->szText2);									
		fb20(MyMsg->szText3);
	}
}

uint8_t sysconTextExist(MELDUNG_T *MyMsg) {		// Pruefen ob Syscon Text vorhanden
	uint8_t msgFound = false;
	//CommTxString(COM1, "\tsysconTextExists() TForm:");CommTxChar(COM1, devTextFormat);//
	if (devTextFormat == 1) msgFound = TextSuchenStandard2Md2(MyMsg);
	if (devTextFormat == 2) msgFound = TextSuchen2x20(MyMsg);
	if (devTextFormat == 3) msgFound = TextSuchenStandard3Md2(MyMsg);
	if (devTextFormat == 4) msgFound = TextSuchen3x20(MyMsg);
	if (devTextFormat == 5) msgFound = TextSuchenStandard2Md3(MyMsg);
	if (devTextFormat == 6) msgFound = TextSuchenStandard3Md3(MyMsg);
	return msgFound;
}

void MeldungFertigTCStandard(MELDUNG_T *MyMsg)
{ 	
	uint8_t msgFound = false;

	//CommTxString(COM1, "\tMeldungFertigTCStandard()");//
	char OldText1[20];
	strcpy(OldText1, MyMsg->szText1);//SH240208 sichern falls Syscon/P&P mix
	memset(MyMsg->szText1,0,sizeof(MyMsg->szText1)); //alles loeschen

	if(m_bDIN) 	{
		Format5_2(MyMsg);
							
		fb9(MyMsg->szText1);
//printDbg("DBG8600 ##2 szText1 ",MyMsg->szText1);

		// für BOSCH
		if(MyMsg->cModus == SET_SYSTEMSTOERUNG || MyMsg->cModus == SET_SYSTEMABSCHALTUNG) 
			strncpy(&MyMsg->szText1[0],"         ",9);

		if (devTextFormat == 1) msgFound = TextSuchenStandard2Md2(MyMsg);
		if (devTextFormat == 3) msgFound = TextSuchenStandard3Md2(MyMsg);
		if (devTextFormat == 5) msgFound = TextSuchenStandard2Md3(MyMsg);
		if (devTextFormat == 6) msgFound = TextSuchenStandard3Md3(MyMsg);
																																	 
		if (msgFound)
		{
			if (PlugPlayActiv == dTxtPlugAndPlayOrSyscon) {			//DM240920  Option Syscon, sonst plug and play;  Wenn Text da, keine Anforderung an BMZ mehr noetig, Bsp.: Bosch
				SetByte(&MyMsg->arUSE[0], bMsgRequest, OFF); // 090604
			}
			if ((devTextFormat == 1) || (devTextFormat == 5)) {		//DM250429 Bei 2 Zeilen Syscon Text die dritte Zeile aus PLug and Play Leeren
				strcpy(MyMsg->szText3," ");
				fb20(MyMsg->szText3);
			}

			printDbgLevel(DebugInternalInfo, "MSG5040 TextSuchenStandard gefunden ",MyMsg->szGruppe);
		}
		else  // Kein Text gefunden
		{																// Kein Text gefunden
			if (ShowOnlyWhenSysconText(MyMsg))  { 			// Nur anzeigen wenn Text vorhanden, da kein Text Return
				DbgMeldung("MSG5034 Kein Syscon StText: ","keine Anzeige");//
				//NoTextFound(MyMsg, true); //="STÖRUNG" in erste Zeile? mbDIN=true
				//Format5_2(MyMsg);
				//MeldungSave(MyMsg);
				return;
			}
/*DM250428 Diese Kombination gibt es nict
			if (PlugPlayActiv == dTxtSysconOnly)//SH240208 nur wenn 'nur SysconTexte'
			{
				printDbgLevel(DebugInternalInfo, "MSG5044 Kein Syscon Text ","Standard Text erzeugt");
				NoTextFound(MyMsg,true);		// Keine Texte im Syscon: Standard-Text1 erzeugen (
			}
*/
			//SH240208 ruecksichern wenn nicht 'nur SysconTexte' (memset Anfang und NoTextFound() Text1 kaputt gemacht)
			if (PlugPlayActiv != dTxtSysconOnly)
			{
				strcpy(MyMsg->szText1, OldText1);	//SH240208 sichern falls Syscon/P&P mix
			}
		}
	} else {  // m_bDIN
		GetLinie11(MyMsg);	
		GetMelder11_3(MyMsg);
	}
	MeldungSave(MyMsg);
}

void MeldungFertigTCFrei(MELDUNG_T *MyMsg)
{
	uint8_t msgFound = false;
 
	memset(MyMsg->szText1,0,sizeof(MyMsg->szText1));
	GetLinie11(MyMsg);	
	GetMelder11_3(MyMsg);
	//CommTxString(COM1, "\tMeldungFertigTCFrei() = 2x20Zeichen");//
	fb20(MyMsg->szText1);

	if (devTextFormat == 2) msgFound = TextSuchen2x20(MyMsg);
	if (devTextFormat == 4) msgFound = TextSuchen3x20(MyMsg);

	if (msgFound) 	{
		if (PlugPlayActiv == 0x03) {			//DM240920  Option Syscon, sonst plug and play;  Wenn Text da, keine Anforderung an BMZ mehr noetig, Bsp.: Bosch
			SetByte(&MyMsg->arUSE[0], bMsgRequest, OFF); // 090604
		}
		if (devTextFormat == 2)  {		//DM250429 Bei 2 Zeilen Syscon Text die dritte Zeile aus PLug and Play Leeren
			strcpy(MyMsg->szText3," ");
			fb20(MyMsg->szText3);
		}
	} else {
		if(ShowOnlyWhenSysconText(MyMsg))  { 			// Nur anzeigen wenn Text vorhanden, da kein Text Return
			DbgMeldung("MSG5034 Kein Syscon FrText ","keine Anzeige");
			//Format5_2(MyMsg);
			//NoTextFound(MyMsg,true);		// Keine Texte im TabCon  5/2 Standard wird erzeugt
			//MeldungSave(MyMsg);
			return;
		}
		fb20(MyMsg->szText1);
		NoTextFound(MyMsg,false);		// Keine Texte im TabCon  11/3 Standard wird erzeugt
	}
	MeldungSave(MyMsg);
}

int MsgExists(struct MELDUNG MyMsg, unsigned char MsgMode)  // Pruefen ob Meldung schon existiert
{
	int rc = 0;
	MyMsg.cModus = MsgMode;
	rc = ((int) SuchMsg(MyMsg, FirstMessage));
//	printDbgHex("DBG7080 Result of MsgExists",rc);
	return(rc);
}
//-------------------------------------------------------------------------------------------------------------

void Chk_PlugPlayMsg(MELDUNG_T *MyMsg)
{
	if (0 == strlen(MyMsg->szText1))
	{
		Format5_2(MyMsg);
//		GetLinie5(MyMsg);
//		GetMelder5_2(MyMsg);
		NoTextFound(MyMsg,true);		// Keine Texte im TabCon  5/2 Standard wird erzeugt
	}
//	printDbg("TRC4012  szText2  ",MyMsg->szText2);
}

void MeldungFertigTC(MELDUNG_T *MyMsg)
{	
	ReplaceUmlautCP1252(MyMsg->szText1);//SH220113
	ReplaceUmlautCP1252(MyMsg->szText2);//SH220113
	ReplaceUmlautCP1252(MyMsg->szText3);//SH220113

	if (PlugPlayActiv == 0x01)					//SH240206 'nur P&P'
	{		
		DbgMeldung("MSG2004 ","Plug und Play Meldung");
		Chk_PlugPlayMsg(MyMsg);
		MeldungSave(MyMsg);
		return;
	} 

	switch(devTextFormat) {
		case 1 : 	{ DbgMeldung("MSG0051 ", "Standard 2 Zeilen Md2"); 	 		MeldungFertigTCStandard(MyMsg); }	break;
		case 2 : 	{ DbgMeldung("MSG0052 ", "2*20 Zeichen"); 			 				MeldungFertigTCFrei(MyMsg); 		}	break;
		case 3 : 	{ DbgMeldung("MSG0053 ", "3 Zeilen Standard"); 					MeldungFertigTCStandard(MyMsg); }	break;
		case 4 : 	{ DbgMeldung("MSG0054 ", "3*20 Zeichen"); 		 					MeldungFertigTCFrei(MyMsg); 		}	break;
		case 5 : 	{ DbgMeldung("MSG0055 ", "Standard 2 Zeilen Md3"); 			MeldungFertigTCStandard(MyMsg); }	break;
		case 6 : 	{ DbgMeldung("MSG0056 ", "Standard 3 Zeilen Md3"); 			MeldungFertigTCStandard(MyMsg);	}	break;			//DM240919 Korrigiert Falsche Zuweisung
		default : { printDbgLevelHex(DebugError, "ERR0060 Fehler Unbekanntes Textformat", devTextFormat); 				 		}	break;
	}
}                             

void DbgInterface(MELDUNG_T *DbgMsg, char* Caption)
{
	char h_modus[40] = " ";		//DM230222 Laenge 20 --> Pufferueberlauf bei SET_Systemstoerung, ...

	if (isDebugLevel(DebugMsg))
	{
		ResetWatchdog();							//##DM_Reset Watchdog schlaegt zu wenn viele MSG im Debugmode geloescht werden
		h_modus[0] = DbgMsg->cModus;

		switch(DbgMsg->cModus)			//DM100714 erweiterte Debug Ausgabe
		{
			case SET_VORALARM 					:	strcat(h_modus,"  SET_VORALARM"); break;
			case SET_ALARM 							:	strcat(h_modus,"  SET_ALARM"); break;
			case SET_STOERUNG 					:	strcat(h_modus,"  SET_STOERUNG"); break;
			case SET_BFSTEUERUNG				:	strcat(h_modus,"  SET_BFSTEUERUNG"); break;//SH241010 hinzu
			case SET_ABSCHALTUNG 				:	strcat(h_modus,"  SET_ABSCHALTUNG"); break;
			case SET_SYSTEMSTOERUNG 		:	strcat(h_modus,"  SET_SYSTEMSTOERUNG"); break;
			case SET_SYSTEMABSCHALTUNG 	:	strcat(h_modus,"  SET_SYSTEMABSCHALTUNG"); break;
			case SET_FATSTOERUNG				:	strcat(h_modus,"  SET_FATSTOERUNG"); break;//SH241010 hinzu
			case SET_REVISION 					:	strcat(h_modus,"  SET_REVISION"); break;
			case SET_TECHALARM					:	strcat(h_modus,"  SET_TECHALARM"); break;
			case SET_DEVSTOERUNG				:	strcat(h_modus,"  SET_DEVSTOERUNG"); break;//SH241010 hinzu

			case RESET_VORALARM					:	strcat(h_modus,"  RESET_VORALARM"); break;
			case RESET_ALARM	 					:	strcat(h_modus,"  RESET_ALARM"); break;
			case RESET_STOERUNG					:	strcat(h_modus,"  RESET_STOERUNG"); break;
			case RESET_BFSTEUERUNG	 		:	strcat(h_modus,"  RESET_BFSTEUERUNG"); break;
			case RESET_ABSCHALTUNG			:	strcat(h_modus,"  RESET_ABSCHALTUNG"); break;
			case RESET_SYSTEMSTOERUNG		:	strcat(h_modus,"  RESET_SYSTEMSTOERUNG"); break;//SH241010 hinzu
			case RESET_SYSTEMABSCHALTUNG:	strcat(h_modus,"  RESET_SYSTEMABSCHALTUNG"); break;//25Zeichen
			case RESET_FATSTOERUNG			:	strcat(h_modus,"  RESET_FATSTOERUNG"); break;
			case RESET_REVISION					:	strcat(h_modus,"  RESET_REVISION"); break;
			case RESET_TECHALARM				:	strcat(h_modus,"  RESET_TECHALARM"); break;
			case RESET_DEVSTOERUNG			:	strcat(h_modus,"  RESET_DEVSTOERUNG"); break;//SH241010 hinzu
			case RESET_MSGALL						:	strcat(h_modus,"  RESET_MSGALL"); break;//SH241010 hinzu
			case RESET_MSGAFTERSEND			:	strcat(h_modus,"  RESET_MSGAFTERSEND"); break;//SH241010 hinzu
			default											: strcpy(h_modus, " 0x");
																		itoa(DbgMsg->cModus,&h_modus[3],16);
																		strcat(h_modus,"  unbekannter cModus"); break;//SH241010 hinzu
		}

		printDbgLevel(DebugMsg,    "§ DBG5030 -----",Caption);
		printDbgLevel(DebugMsg,    "szGruppe ",DbgMsg->szGruppe);
		printDbgLevel(DebugMsg,    "szMelder ",DbgMsg->szMelder);
		printDbgLevel(DebugMsg,    "cModus   ",h_modus);
		printDbgLevel(DebugMsg,    "szText1  ",DbgMsg->szText1);
		printDbgLevel(DebugMsg,    "szText2  ",DbgMsg->szText2);
		printDbgLevel(DebugMsg,    "szText3  ",DbgMsg->szText3);
		printDbgLevelInt(DebugMsg, "SourceID ",DbgMsg->msgSource,2);
//		printDbgInt("RedStatus ",DbgMsg->RedStatus,2);
	}
}

unsigned char BereichOk(struct MELDUNG *NewMsg)
{
	int i;
	//	struct Bereich_t *Bereich;

	//	Bereich = (struct BEREICH*)(START_selfBereiche);
	//	extern BereichArr_t BereichArray;
	//	BereichArr = (void *)(START_selfBereiche);
	BereichArr_t *BereichArray = (BereichArr_t *)(START_selfBereiche);

	if (!sysconpro_config.Bereichsanzeige())  // Keine Meldergruppenauswertung
		return(1);

	for(i=0; i<11; i++)		// Systemmeldungen (Buchstabe in MG) wird angezeigt
		if (NewMsg->szGruppe[i] > '9')
			return(1);

	for(i=0; i<24; i++)		// Bereichs Array durchsuchen
	{
		if (BereichArray->BereichArr[i].cBereichAttr2 & 0x01)
		{																													// ! -> Bereiche invertieren
			if ((memcmp(BereichArray->BereichArr[i].szBereichAnfang, NewMsg->szGruppe, 11) <= 0) &&
					(memcmp(BereichArray->BereichArr[i].szBereichEnde, NewMsg->szGruppe, 11) >= 0))
			{
				return(1);
			}
		}
	}
	return(0);
}

int CheckLogic(struct MELDUNG NewMsg)	// DM100714  Bei Abschaltungen werden Al & ST gelöscht, bzw. nicht ausgelöst
{
	if 	(!(  ((NewMsg.cModus >= SET_VORALARM)   && (NewMsg.cModus <= SET_END))
			|| ((NewMsg.cModus >= RESET_VORALARM) && (NewMsg.cModus <= RESET_MSGALL)))) {
		printDbgLevelHex(DebugMsg2Mem, "DBG2019  Error ungueltiger cModus", NewMsg.cModus);
		return true;//true = Logic spricht dagegen -> bricht ab
	}

	if (NewMsg.cModus == SET_ABSCHALTUNG)
	{

		/*SH261015 raus in letzten SysconPro entfallen
		if ((NoAlOnOff) && MsgExists(NewMsg,SET_ALARM))				// Vorhandene Alarme loeschen
		{
			DbgMeldung("DBG2020 ","Alarm loeschen weil Abschaltung");
			DeleteAlarm(NewMsg,FirstMessage);
		}
		if ((NoStOnOff) && MsgExists(NewMsg,SET_STOERUNG))		// Vorhandene Stoerungen loeschen
		{
			DbgMeldung("DBG2021  ","Stoerung loeschen weil Abschaltung");
			DeleteStoerung(NewMsg,FirstMessage);
		}
		*/
		if (!strcmp("000",NewMsg.szMelder)) {					// DM221011 Gruppenabschaltung  Dann werden alle Einzelmelder Abschaltungen der Gruppe geloescht
			DbgMeldung("DBG2042  ","Gruppenabschaltung Einzelabschaltungen werden geloescht");
			DeleteAbschaltung(NewMsg,FirstMessage);			// Danach wird nur die Gruppenabschaltung gesetzt
		}
	}
	/*SH261015 raus in letzten SysconPro entfallen
	if ((NewMsg.cModus == SET_ALARM) || (NewMsg.cModus == SET_VORALARM) || (NewMsg.cModus == SET_REVISION))//SH230203 Rev hinzu
	{
		if ((NoAlOnOff) && MsgExists(NewMsg,SET_ABSCHALTUNG))
		{
			DbgMeldung("DBG2022  ","Kein Alarm weil Abschaltung");
			return true;
		}
	}

	if (NewMsg.cModus == SET_STOERUNG)
	{
		if ((NoStOnOff) && MsgExists(NewMsg,SET_ABSCHALTUNG))
		{
			DbgMeldung("DBG2023  ","Keine Stoerung weil Abschaltung");
			return true;
		}
	}
	*/
	return false;
}

int MsgNew(MELDUNG_T NewMsg) {
	//MELDUNG_T *SuchItem;

	Leding0(NewMsg.szGruppe,11);	// ##DM2 Gruppe 11 Stellen mit fuehernden Nullen
	Leding0(NewMsg.szMelder,3);		// ##DM2 Melder 3 Stellen mit fuehernden Nullen
	fb20(NewMsg.szText1);
	fb20(NewMsg.szText2);
	fb20(NewMsg.szText3);
	//	printDbgInt("Dbg Level",debugLevel,3);
	DbgInterface(&NewMsg,"MsgAdd   ");

	//DbgMeldung("MSG044 ","************************************************************");
/*SH260807 raus: erstellt und im Bus verteilen immer - ob anzeigen in Display entschieden
	if (!isShowMsg(NewMsg))	  	// Pruefen auf Systemeinstellungen diese MsgArd anzuzeigen
		return false;
*/
	if (CheckLogic(NewMsg))		//DM221010 hierher verschoben  DM100714  Bei Abschaltungen werden Al & ST gelöscht, bzw. nicht ausgelöst
		return false;

							 
/*	DM260824 falsche Stelle um zu pruefen ob Meldung existiert
	//	DbgMeldung("DBG0002 ","MsgNew ");
	SuchItem = SuchMsg(NewMsg,FirstMessage);			//DM250212 TODO
	if (SuchItem != NULL) {
		if (SuchItem->cModus != NewMsg.cModus) {    // Den cModus setzen
			DbgMeldung("MSG1002 Meldung schon im Speicher mit anderem cModus ",SuchItem->szGruppe);
			SuchItem->cModus = NewMsg.cModus;
			Msg2ExtDevice(SuchItem);									// Meldung ans externe Device
// printDbgLevel(DebugExternIfInfo, "EXT0084 MsgNew *********** Group ", SuchItem->szGruppe);
			if (MSG2RED)
				SuchItem->RedStatus = bMsg2Red;
		} else {
			DbgMeldung("MSG1002 Meldung schon im Speicher ",SuchItem->szGruppe);
		}
		return false;
	}
*/
	if (!BereichOk(&NewMsg)) {			// Breichsprüfung negativ
		DbgMeldung("MSG1003 ","Meldung außerhalb der Bereiche");
		return false;
	}

#ifdef deviceFBF_C
	uint16_t copySize = 0;
	// MS220916: Letze Stoerung, Abschaltung, BFSteuerung fuer FBF-C speichern
	copySize = sizeof(MELDUNG_T);	
	if (NewMsg.cModus == SET_ALARM) {
		memcpy(&letzterAlarm, &NewMsg, copySize);
		isLetzterAlarmInitialised = true;
	}
#endif

//	if (CheckLogic(NewMsg))		//DM100714  Bei Abschaltungen werden Al & ST gelöscht, bzw. nicht ausgelöst
//		return false;
//	DbgMeldung("TRC0002 MsgNew",NewMsg.szGruppe);
	MeldungFertigTC(&NewMsg);
	return true;		
}

int MsgAdd(MELDUNG_T NewMsg, TMsgSource msgSrc)	  // Alle Interfaces benutzen MsgAdd
{
	if( (msgSrc == sSrcBmz) || (msgSrc == sSrcDevice) )//SH241105 auch Device-Meldungen uebertragen
	{
		NewMsg.msgSource = cMyAdr;    			// Meldungen von BMZ an diesem Geraet
		NewMsg.AdrArray = TargetAddresses;	// Zieladressen der Geraete im UGISBus
		OffsetAddieren(&NewMsg);
	}
	if (msgSrc == sSrcUGISBus)
		NewMsg.AdrArray = 0;       			// Meldung kommt aus dem Bus
	if (msgSrc == sSrcSelf)
		NewMsg.AdrArray = 0;       			//DM231019 Nur lokale Meldung geht nicht ueber den Bus

	ReplaceUmlautCP1252(NewMsg.szText1);//SH220113
	ReplaceUmlautCP1252(NewMsg.szText2);//SH220113
	ReplaceUmlautCP1252(NewMsg.szText3);//SH220113
	return MsgNew(NewMsg);
}

void MsgUpDate(MELDUNG_T NewMsg, TMsgSource msgSrc)
{
	MELDUNG_T *SuchItem;	
//	printDbgHex("DGB5500 MsgUpDate PlugPlayActiv ",PlugPlayActiv);  //DM250422

/* Nicht korrekt
	if (!PlugPlayActiv & 0x01) 		// Kein Plug&Play ==> Kein Update SH240206
		return; // false;
*/
	//DM250424 Ueberarbeitung Plug and Play in Verbindung mit Syscon Texte
	if (PlugPlayActiv == dTxtSysconOnly) {		// Nur Syscon Texte
		DbgMeldung("DBG2102 Kein MsgUpDate Nur Syscon Text ",NewMsg.szGruppe);
		return;
	}

	if (PlugPlayActiv == 0x03) {   				// Plug and Play oder Syscon Text
		if (sysconTextExist(&NewMsg)) {			// Wenn Syscon Text dann kein Plug and Play
			DbgMeldung("DBG2103 Kein MsgUpDate Weil Syscon Text existiert ",NewMsg.szGruppe);
			return;
		}
	}

	if (msgSrc == sSrcBmz) {
		DbgMeldung("DBG7050 MsgUpDate Group ", NewMsg.szGruppe);
		OffsetAddieren(&NewMsg);
	}

	Leding0(NewMsg.szGruppe,11);	
	Leding0(NewMsg.szMelder,3);		
	fb20(NewMsg.szText1);
	fb20(NewMsg.szText2);
	fb20(NewMsg.szText3);

	DbgInterface(&NewMsg,"MsgUpDate");

	SuchItem = SuchMsg(NewMsg,FirstMessage);
	if (SuchItem == NULL)	{				// Wenn nicht gefunden dann zurueck
		printDbgLevel(DebugError, "TRC4500 ***** Message ","not found");
		return; // false;
	}
	if (SuchItem->msgSource == 0) {   //DM211019 msgSource bin ich selber ansonsten wirds im UGISBus gesetzt
		SuchItem->msgSource = cMyAdr;
	}

	//	printDbgInt("§ TRC0123 MyAdr    ", cMyAdr, 3);
	if (SuchItem->msgSource  == cMyAdr) {			// Nur eigene Meldungen ueber den UGISBus schicken
		SetByte(&NewMsg.RedStatus, bMsgUpDate, ON);
		if (MSG2RED)
			SetByte(&NewMsg.RedStatus, bMsg2Red, ON);
	}

	UpDateMsg(&NewMsg,SuchItem);

	// Display neu aufsetzen, damit die ggf. angezeigte Meldung geupdated wird.
	switch_ebene(lvl_unknown);
	return; // true;
}

void MsgDeleteEx(MELDUNG_T MyMsg, TMsgSource msgSrc, bool SameMode) {

	uint8_t shouldDelete = true;
	uint8_t delDirect = true;
	MELDUNG_T *SuchItem;
	MELDUNG_T *Hilf2;


	if (msgSrc == sSrcBmz) {
		MyMsg.msgSource = cMyAdr;     // Meldungen von BMZ an diesem Geraet
		OffsetAddieren(&MyMsg);				// Hier muss der Offset adiert werden
		DbgMeldungInt("DBG4120 MsgDelete msgSource ", MyMsg.msgSource, 2);
	}

	Leding0(MyMsg.szGruppe,11);  // ##DM2 Gruppe 11 Stellen mit fuehernden Nullen
	Leding0(MyMsg.szMelder,3);	 // ##DM2 Melder 3 Stellen mit fuehernden Nullen
	DbgInterface(&MyMsg,"MsgDelete");
//printDbgHex("DBG5555  xxxxx", FirstMessage->cModus);
//	MyMsg.cModus = MyMsg.cModus - 0x20; 								//DM230302
//	MyMsg.cModus = RESET_MSGALL;													//SH250207 -egal welcher Zustand vorher

	Hilf2 = SuchMsg(MyMsg, FirstMessage);
	if (Hilf2 == NULL)//Msg gibts nicht 
	{
		if ((MSG2RED == true) && (MyMsg.msgSource == cMyAdr)) { 				//DM261021 Ruhemeldungen im UGIS-Bus verteilen, nur wenn es Ruhemeldung von eigenem Geraet
			if (RESET_FATSTOERUNG != MyMsg.cModus && SET_FATSTOERUNG != MyMsg.cModus)   //Keine FATStoerungen weiterleiten, wenn sie nicht lokal vorhanden sind SH260710??
			{
				DbgMeldung("DBG4062 ****** Message will send to UGIS ", MyMsg.szGruppe);
				SetByte(&MyMsg.RedStatus, bMsg2Delete, ON);
				MsgAdd(MyMsg, msgSrc);     //DM240516 Loeschmeldungen an den Server weiterleiten auch wenn lokal nicht existent
			}														//DM261020 Es kommt zu einem Loop wenn zwei UGIS-RM Module mit BMZ aktiv
		}
		else if ((mobileFInterface == t_IfRunning) && (devOperatingMode == opOnlySlave)) {		// Ruhemeldungen nur neu creiren, wenn Geraet ein reiner Slave
		                                                                                      // ESPA oder Webaccesor Meldungen  Hier merken und an entsprechender Schnittstelle ausgeben
			if (RESET_FATSTOERUNG != MyMsg.cModus && SET_FATSTOERUNG != MyMsg.cModus)   //Keine FATStoerungen weiterleiten, wenn sie nicht lokal vorhanden sind SH260710??
			{
				DbgMeldung("DBG4063 ****** Message will send to Extern Interface ", MyMsg.szGruppe);
				SetByte(&MyMsg.RedStatus, bMsg2Delete, ON);
				MsgAdd(MyMsg, msgSrc);     //DM240516 Loeschmeldungen an den Server weiterleiten auch wenn lokal nicht existent
			}														//DM261020 Es kommt zu einem Loop wenn zwei UGIS-RM Module mit BMZ aktiv
		} else {
			DbgMeldung("DBG4061 No Message found keine Weiterverarbeitung ", MyMsg.szGruppe);
		}
		return;
	}

	while (Hilf2 != NULL) {
		shouldDelete = true;
		SuchItem = Hilf2;
		Hilf2 = SuchMsg(MyMsg, Hilf2->next);  // Pruefen ob weiterer Eintrag vorhanden

		if (SameMode == true) {				//DM260916 Nur Meldungen mit entsprechendem Zustand loeschen
			if (MyMsg.cModus - 0x20 != SuchItem->cModus) {
				shouldDelete = false;
			}
		}

		if (shouldDelete == true) {
																					// cModus wird auf entsprechenden RESET cModus gesetzt
			if ((SuchItem->cModus >= SET_VORALARM) && (SuchItem->cModus <= SET_msgAll)) {
				SuchItem->cModus = SuchItem->cModus + 0x20;		// cModus auf entsprechende RESET Msg setzen
//printDbgHex("DBG6400 MsgDelete ##1 setze cModus ",SuchItem->cModus);
			} else if ((SuchItem->cModus >= RESET_VORALARM) && (SuchItem->cModus <= RESET_MSGALL)) {
			// steht schon richtig da muessen wir nichts machen
//printDbgHex("DBG6400 MsgDelete ##2 setze cModus ",SuchItem->cModus);
			} else {
				SuchItem->cModus = RESET_MSGALL;							// Bei ungueltigem Wert auf RESET_MSGALL setzen
//printDbgHex("DBG6400 MsgDelete ##2 setze cModus ",SuchItem->cModus);
			}

//	printDbgFormat("DBG5005  **** MsgDelete Gruppe %s  cModus 0x%02X,  MyMsg  0x%02X\n", SuchItem->szGruppe,  SuchItem->cModus, MyMsg.cModus);

			if (true == Msg2ExtDevice(SuchItem)) {			// Loeschmeldung muss noch an externes Geraet gesendet werden
				printDbg("EXT0042 MsgDelete Msg2ExtDevice Gruppe ", SuchItem->szGruppe);
				printDbgLevel(DebugExternIfInfo, "EXT0042 MsgDelete Msg2ExtDevice Gruppe ", SuchItem->szGruppe);
				delDirect = false;
			}

			if ((MSG2RED) && (SuchItem->msgSource == cMyAdr))	// Wenn UGISBus dann nicht direkt loeschen sondern nur markierung setzen
			{
//				SuchItem->cModus = MyMsg.cModus;  					    // DM230302 cModus auf entsprechende RESET Msg setzen
				SuchItem->AdrArray = TargetAddresses; 					//DM100722 Ziel hier setzen
				SetByte(&SuchItem->RedStatus, bMsg2Delete, ON);
				DbgMeldung("DBG4120 RedStatus ","bMsg2Delete");
				printDbgLevelHex(DebugUGISInfo, "DBG4023 Mark for delete after send RedStatus",SuchItem->RedStatus);
				delDirect = false;
			}

			if (delDirect == true) {
				DbgMeldung("DBG4123 Normal Delete", SuchItem->szGruppe);
	//	printDbgHex("DBG4124 Delete  ",SuchItem->cModus);
				DeleteFromMsgList(MyMsg, FirstMessage); // Normales Löschen
			}
		}
	}
}

void MsgDelete(MELDUNG_T MyMsg, TMsgSource msgSrc) {
	MsgDeleteEx(MyMsg, msgSrc, false);		// Meldung wird gelöscht egal welcher cModus
}

void MsgDeleteWithStatus(MELDUNG_T MyMsg, TMsgSource msgSrc) {
	MsgDeleteEx(MyMsg, msgSrc, true);		// Meldung wird gelöscht wenn cModus stimmt
}

void MsgPut(MELDUNG_T MyMsg, TMsgSource msgSrc)//wie MsgAdd/MsgDelete() aber SET / RESET automatisch
{
	// printDbgInt("§ MSGA ",MyMsg.cModus,3);
	switch(MyMsg.cModus)
	{
	case RESET_ALARM :
	case RESET_VORALARM :
	case RESET_REVISION :
	case RESET_STOERUNG :
	case RESET_TECHALARM :
	case RESET_FATSTOERUNG :
	case RESET_SYSTEMSTOERUNG :
	case RESET_ABSCHALTUNG :
	case RESET_SYSTEMABSCHALTUNG :
	case RESET_BFSTEUERUNG :
	case RESET_MSGALL :
		DbgMeldung("DBG5060 ##1 MsgDelete ", MyMsg.szGruppe);
		MsgDelete(MyMsg, msgSrc);
		break;
/*
	case RESET_MSGALL :
		DbgMeldung("DBG5061 ##2 MsgDelete ", MyMsg.szGruppe);
		break;
*/
	default :
		//				printDbg("DBG5062 MsgAddRed ", MyMsg.szGruppe);
		MsgAdd(MyMsg, msgSrc);
		break;
	}		
}

//  Msg2Mem und MsgOut werden benutzt wenn alle Meldungen in den AL Speicher laufen
//  und nach dem senden geloescht werden 
void Msg2Mem(MELDUNG_T *MyMsg) 
{
	if(FirstMessage == NULL)
	{
		FirstMessage = ErzeugeMeldung(MyMsg);
		LastMessage = FirstMessage;
	}
	else                 
	{
		LastMessage = ErzeugeMeldung(MyMsg);
	}
}

void CountMessages()//zyklisch in while(1) //SH230721 Voralarme, Revisionsalarm, TAL hinzu
{
	// MS24115 TODO: Zaehlen raus oder konsequent zaehlen? Teilweise werden SysconPro-Optionen beruecksichtigt (technische Alarme anzeigen etc.),
	// teilweise aber nicht (Systemstoerungen anzeigen etc.). Falls hier etwas geaendert wird und altes mobileF noch aktiv: unbedingt ChkQueue
	// anpassen, sonst Inkonsistenz zwischen Anzahl Meldungen in HB und Anzahl Meldungen gesendet pro Kategorie.

	//*Anfang und *Ende werden gesetzt(in verketteteListe bereits unabh. ob anzuzeigen einsortiert)
	//Msg werden gezaehlt																																																
	MELDUNG_T *Hilf;
	int i;
	int k = 0;
	int devIdx; 						// Device Index ==> Nummer des Geraetes

	// MS220919: Variablen zum Zaehlen der Meldung im cModus
	uint8_t alarm_iterator = 1;
	uint8_t absch_iterator = 1;
	uint8_t stoer_iterator = 1;
	uint8_t bfstr_iterator = 1;
	uint8_t VA_iterator = 1;//SH230203 hinzu
	uint8_t Rev_iterator = 1;//SH230203 hinzu

	OldAnz_AL = MsgAnz_AL;
	OldAnz_ST = MsgAnz_ST;
	OldAnz_AB = MsgAnz_AB;
	OldAnz_BF = MsgAnz_BF;
	OldAnz_VA = MsgAnz_VA;//SH230203 hinzu
	OldAnz_Rev = MsgAnz_REV;	//SH230203 hinzu
	OldAnz_LA = MsgAnz_LA;
	OldAnz_Hi = MsgAnz_Hi;
	OldAnz_ELSE = MsgAnz_ELSE;
	//OldAnz_TAL = MsgAnz_TAL;nicht genutzt
	//MsgAnz_TAL = 0; nicht genutzt
	MsgAnz_AL = 0;
	MsgAnz_ST = 0;
	MsgAnz_AB = 0;
	MsgAnz_BF = 0;
	MsgAnz_VA = 0;//SH230203 hinzu
	MsgAnz_REV = 0;//SH230203 hinzu
	MsgAnz_ELSE = 0;
	MsgAnz_RUHE = 0; //DM250929

	// MS241114: Wenn FATSTOERUNG neu: IFStatus ERR_FATSTOERUNG. Wenn keine FATSTOERUNG mehr: IFStatus Reset ERR_FATSTOERUNG fuer Stoerungs-Relais
	static bool was_fatstoerung = false;
	bool is_fatstoerung = false;

	for (i = 1; i <= deviceAnz; i++) {
		deviceArr[i].devAnz_AL = 0;
		deviceArr[i].devAnz_ST = 0;
		deviceArr[i].devAnz_AB = 0;
		deviceArr[i].devAnz_BF = 0;
		deviceArr[i].devAnz_VA = 0;  //SH230203 hinzu
		deviceArr[i].devAnz_REV = 0; //SH230203 hinzu
		deviceArr[i].devAnz_TAL = 0; //DM230908 Wurde nicht auf 0 gesetzt
		deviceArr[i].devAnz_ELSE = 0;
	}

	AnfangAlarm = NULL;
	EndeAlarm = NULL;
	AnfangStoerung = NULL;
	EndeStoerung = NULL;
	AnfangAbschaltung = NULL;
	EndeAbschaltung = NULL;
	AnfangBFSteuerung = NULL;
	EndeBFSteuerung = NULL;
	AnfangVoralarm = NULL;//SH230203 hinzu
	EndeVoralarm = NULL;
	AnfangRevision = NULL;//SH230203 hinzu
	EndeRevision = NULL;
	// TODO: MS220919: lfndeNr der jeweiligen Meldung sollte nach Syscon-Einstellung (Voralarm?, ...) gezaehlt werden.
	// (Hier werden Voralarme mitgezaehlt, obwohl sie vielleicht nicht angezeigt werden sollen -> lfndeNr und wahre Nummer unstimmig)

	Hilf = FirstMessage;			//DM200630
	//SH230622 TAL, Revision, Voralarm mit hinter *Anfang und *Ende einsortieren - je nachdem ob Geraet separate Ebene oder mit in anderen Ebene
	while (Hilf != NULL)
	{
		k++;
		devIdx = Hilf->msgSource;
		switch(Hilf->cModus)
		{
		case SET_ALARM :
									if (AnfangAlarm == NULL)
										AnfangAlarm = Hilf;
									EndeAlarm = Hilf;
									MsgAnz_AL ++;
									deviceArr[devIdx].devAnz_AL++;
									// MS220919: Meldung laufende Nummer zuweisen
									Hilf->lfndNr = alarm_iterator;
									alarm_iterator++;
									break;
		case SET_STOERUNG :
		case SET_SYSTEMSTOERUNG :
		case SET_FATSTOERUNG:										// DM080603 GSM und ESPA Stoerungen
									if (Hilf->cModus == SET_FATSTOERUNG)
										is_fatstoerung = true;
								//case SET_TECHALARM ://SH230621 separat
									if (AnfangStoerung == NULL)
										AnfangStoerung = Hilf;
									EndeStoerung = Hilf;
									MsgAnz_ST++;
									deviceArr[devIdx].devAnz_ST++;
									// MS220919: Meldung laufende Nummer zuweisen
									Hilf->lfndNr = stoer_iterator;
									stoer_iterator++;
									break;

		case SET_TECHALARM ://SH230621 separat zaehlen aber in Störungsliste/Alarmliste
									//TAL anzeigen?
									if( !sysconpro_config.TechnischeAlarmeAnzeigen())
									{
										//CommTxString(COM1, "\tkeineTAL zaehlen");//
										break;//keine TAL anzeigen/zaehlen
									}
									//Zeiger, iterator
									if(sysconpro_config.TechnischeAlarmeAlsAlarme())//TAL in AL-Ebene
									{
										if (AnfangAlarm == NULL)
											AnfangAlarm = Hilf;
										EndeAlarm = Hilf;
										Hilf->lfndNr = alarm_iterator;
										alarm_iterator++;
										MsgAnz_AL++;//TAL
									}
									else//TAL in St-Ebene
									{
										if (AnfangStoerung == NULL)
											AnfangStoerung = Hilf;
										EndeStoerung = Hilf;
										Hilf->lfndNr = stoer_iterator;
										stoer_iterator++;
										MsgAnz_ST++;//TAL
									}
									//zaehlen
									//MsgAnz_TAL++;//TAL nicht genutzt
									deviceArr[devIdx].devAnz_TAL++;//TAL
									break;
									/*  DM230725
											case SET_TECHALARM ://SH230621 hinzu nur zaehlen
												MsgAnz_TAL++;
												deviceArr[devIdx].devAnz_TAL++;
												break;
									*/

		case SET_ABSCHALTUNG :
		case SET_SYSTEMABSCHALTUNG :
									if (AnfangAbschaltung == NULL)
										AnfangAbschaltung = Hilf;
									EndeAbschaltung = Hilf;
									MsgAnz_AB++;
									deviceArr[devIdx].devAnz_AB++;
									// MS220919: Meldung laufende Nummer zuweisen
									Hilf->lfndNr = absch_iterator;
									absch_iterator++;
									break;
		case SET_BFSTEUERUNG :
									if (AnfangBFSteuerung == NULL)
										AnfangBFSteuerung = Hilf;
									EndeBFSteuerung = Hilf;
									MsgAnz_BF++;
									deviceArr[devIdx].devAnz_BF++;
									// MS220919: Meldung laufende Nummer zuweisen
									Hilf->lfndNr = bfstr_iterator;
									bfstr_iterator++;
									break;
		case SET_VORALARM ://SH230203 hinzu
									//VA anzeigen?
									if( !sysconpro_config.VoralarmeAnzeigen())
									{
										//CommTxChar(COM1, 'V');//CommTxString(COM1, "\tkeineTAL zaehlen");//
										break;//keine TAL anzeigen
									}
									//Zeiger, iterator
									switch(get_display())
									{
									case devSIT_FT://Voralarmebene
									case devWA_FT://Voralarmebene
																	if (AnfangVoralarm == NULL)
																		AnfangVoralarm = Hilf;
																	EndeVoralarm = Hilf;
																	Hilf->lfndNr = VA_iterator;
																		VA_iterator++;
																	break;
									case devFAT_FT://Alarmebene
																	if (AnfangAlarm == NULL)
																		AnfangAlarm = Hilf;
																	EndeAlarm = Hilf;
																	Hilf->lfndNr = alarm_iterator;
																	alarm_iterator++;
																	break;
									default://FBF-C, nur SM4
																	break;
									}
									//zaehlen

									MsgAnz_VA++;
									deviceArr[devIdx].devAnz_VA++;
									break;
		case SET_REVISION ://SH230203 hinzu
									//Rev anzeigen?
									if( !sysconpro_config.RevisionsalarmeAnzeigen())
										break;//keine TAL anzeigen
									//Zeiger, iterator
									switch(get_display())
									{
										case devSIT_FT://Voralarmebene
																	if (AnfangVoralarm == NULL)
																		AnfangVoralarm = Hilf;
																	EndeVoralarm = Hilf;
																	Hilf->lfndNr = VA_iterator;
																		VA_iterator++;
																	break;
										case devWA_FT://Revisionsalarmebene
																	if (AnfangRevision == NULL)
																		AnfangRevision = Hilf;
																	EndeRevision = Hilf;
																	Hilf->lfndNr = Rev_iterator;
																	Rev_iterator++;
																	break;
										case devFAT_FT://Alarmebene
																	if (AnfangAlarm == NULL)
																		AnfangAlarm = Hilf;
																	EndeAlarm = Hilf;
																	Hilf->lfndNr = alarm_iterator;
																	alarm_iterator++;
																	break;
										default://FBF-C, nur SM4
																	break;
									}
									//zaehlen
									MsgAnz_REV++;
									deviceArr[devIdx].devAnz_REV++;
									break;
		default:
									MsgAnz_ELSE++;
									deviceArr[devIdx].devAnz_ELSE++;
		}

		if (Hilf->cModus >= RESET_VORALARM) {
			MsgAnz_RUHE++;
		}
		Hilf = Hilf->next;
	}//while

	if (is_fatstoerung != was_fatstoerung) {
		// jetzt nicht mehr
		if (was_fatstoerung)
			GetSetResetIFStatus(RESET_STATUS, ERR_FATSTOERUNG);
		// jetzt Stoerung
		else
			GetSetResetIFStatus(SET_STATUS, ERR_FATSTOERUNG);
		was_fatstoerung = is_fatstoerung;
	}
	return;
}

void deleteAllMsgDirect(void) {			// Alle Meldungen direkt loeschen, ohne Uebermittelung im UGIS Bus oder zu externen
	MELDUNG_T *SuchItem;							// Zuruesetzen der Meldungen durch HB mit Anzahl 0
	MELDUNG_T *Hilf;									// WEB-Accessor zuruecksetzen durch HB mit Anzahl 0

	SuchItem = FirstMessage;
	while (SuchItem != NULL) {
		Hilf = SuchItem->next;
		DeleteFromList(SuchItem,&FirstMessage,&LastMessage);
		SuchItem = Hilf;
	}
	return;
}


