/***********************************************************************/
/*                                                                     */
/*  FILE        : BMZ_ESPA.c   	  		                	               */
/*  DATE        : 18.04.2023                                           */
/*  DESCRIPTION : BMZ-Anpassung fuer Hekatron ESPA Protokoll  	       */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 1.0                                            			 */		 
/*                                                                     */
/*  Copyright 2023 SCHRANER GmbH                                       */
/*                                                                     */
/*  AN261202 Version b: Auswertung an BMZ_Flex.c (Esser Flex/Compact)  */
/*           angeglichen, Grundlage Aufzeichnung IFAM ESPA:        */
/*   - Empfang als Zustandsautomat: SOH = immer Telegrammanfang (wie   */
/*     Flex DM260609), BCC darf jedes Zeichen sein (auch 0x00, SOH,    */
/*     STX, ETX - kommt in Aufzeichnung vor), Pufferueberlauf          */
/*     abgesichert (wie Flex DM260608)                                 */
/*   - Record 4 (Call Type): 3 = Meldung kommend, 1 = Meldung gehend   */
/*   - Gleiche Meldung kommt an mehrere Pager (800/801/802):           */
/*     Duplikate innerhalb EspaDupTime werden ignoriert                */
/*   - Neue Typen: "Tech.Al." (TAL), "Absch. BFST" (BFS ab + FBF-LED), */
/*     "Absch./Storung Ltg: nnnn" bzw. "LoopNNN" (Ringleitung)         */
/*   - Meldungsaufbau wie Flex MakeStdMld(): Text1 fest (Gr/Mel + Typ),*/
/*     BMZ-Text in Zeile 2-3 ("Neue Standardanzeige" SH261022)         */
/*   - Setzen MsgAdd(), Ruhe MsgDelete() (VA: MsgDeleteWithStatus())   */
/*     jeweils mit sSrcBmz wie Flex                                    */
/*                                                                     */
/*  AN261202 Version c: Geraet kann Leitstation (Control Station,      */
/*           Master) sein, BMZ ist dann Slave (ESPA_CONTROL_STATION):  */
/*   FAT -> <EOT>1<ENQ>        Poll BMZ (Adresse '1')                  */
/*   BMZ -> <EOT>              nichts zu senden                        */
/*   BMZ -> 2<ENQ>             BMZ (Temporary Master) waehlt FAT an    */
/*   FAT -> <ACK>              FAT ist Slave                           */
/*   BMZ -> <SOH>...<ETX><BCC> FAT -> <ACK>/<NAK>  (ggf. mehrere)      */
/*   BMZ -> <EOT>              Kontrolle zurueck an FAT -> Pause, Poll */
/*   Keine gueltige Antwort: nach Timeout <EOT> (ESPA 4.4.4 Kap.3.3)   */
/*   !!BMZ muss als Slave (nicht Leitstation) parametriert sein!!      */
/***********************************************************************/ 

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//Bisher nur an SM3(Netaccessor) getestet/verkauft. Sollte theoretisch auch mit SM4 laufen(diese BMZ_ESPA.c): müsste noch von Dato FW-Übernahme SM3->SM4 beauftragt werden und getestet werden.
//Generell: IFAM-ESPA-Anpassung ist noch nicht vollständig(Netzstö, Erdschluss, VA, TAL...) siehe: Y:\UGIS_INTERFACE\2025\ESPA_IFAM_Hekatron\neu.txt

//device_hw

//shared
#include "seriell.h"
#include "anzeige.h"
#include "meldungen.h"
#include "UGISbus.h"
#include "timer.h"
#include "utils.h"
#include "if_espa.h"
#include "syscon.h"
#include "moduldata.h"//FBF-Tasten
//interface
#include "BMZ_Interface.h"
#include "BMZ_ESPA.h"


com_t COM_BMZ=COM0;

#pragma section DeviceInfo
	// 16 Byte Protokoll Informationen
	const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="TKAN ";		// 4..8   ID Hersteller Telefonanlage
	const unsigned char devBMZ[5]  ="ESPA ";		// 9..13  ID Zentrale		Protokoll ESPA
	const unsigned char devVer[1]  ="a";			  // 14		  ID Interface Version
	const uint8_t LicenceBmzBit = 20;			 			// 20     AN261202 Licence Id Nummer ==> Bit in der Lizenzierung
	/*#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif*/
#pragma section


//  EOT gibt Leitung frei nach 5sec wenn ESPA-Error

//  Ablauf nach ESPA 4.4.4 (BMZ = Control Station '1', FAT = Station '2'):
//  RX 2<ENQ>          -> TX <EOT>   Polling: okay, keine Daten zum Senden
//  RX 1<ENQ>2<ENQ>    -> TX <ACK>   Select: bereit zum Datenempfang
//                     -> TX <EOT>   Select: keine Empfangsbereitschaft (espaEmpfangsbereit()==false)
//  RX <SOH>1<STX>1<US>801<RS>2<US>Feuer 3/1 Text<RS>3<US>1<RS>4<US>3<RS>5<US>1<RS>6<US>1<ETX><BCC> -> TX <ACK>  Block korrekt / <NAK> Uebertragungsfehler -> BMZ wiederholt Block
//  RX <EOT>           Ende der Uebertragung (keine Antwort)
//  RX <EOT>2<ENQ>     -> TX <EOT>   naechstes Polling

//AN261202 Rolle auf der ESPA-Leitung
#define ESPA_CONTROL_STATION  0					// 0 = BMZ ist Leitstation(Master), FAT Slave mit Adresse ESPA_ADR_FAT;  1 = FAT pollt BMZ
#define ESPA_ADR_FAT          '2'				// ESPA-Adresse dieses Geraets (Empfehlung ESPA: Paging = '2')
#define ESPA_ADR_BMZ          '1'				// ESPA-Adresse der BMZ        (Empfehlung ESPA: Telefon/Zentrale = '1')
#define ESPA_POLL_ANTWORT     ACK				// AN261202 Antwort auf Poll 2<ENQ> (ESPA-Standard waere EOT = nichts zu senden)
#define ESPA_POLL_PAUSE       10				// x100ms Pause nach Transaktion bis naechster Poll
#define ESPA_ANSWER_TIMEOUT   30				// x100ms warten auf Antwort Poll (EOT oder Anwahl)
#define ESPA_TRANS_TIMEOUT    100				// x100ms = 10s ohne gueltige Transaktion -> EOT (ESPA 4.4.4 Kap. 3.3)

typedef enum {MS_PAUSE = 0, MS_POLLED, MS_SLAVE} espa_master_t;				//AN261202 Zustand als Leitstation

char read_HB	    [3] 	= {ESPA_ADR_FAT, ENQ, '\0'};  					// 2<ENQ>       BMZ pollt FAT       (nur ESPA_CONTROL_STATION 0)
char read_Poll	  [5] 	= {ESPA_ADR_BMZ, ENQ, ESPA_ADR_FAT, ENQ, '\0'};  	// 1<ENQ>2<ENQ> BMZ waehlt FAT an   (nur ESPA_CONTROL_STATION 0)
static const char read_Select[3] = {ESPA_ADR_FAT, ENQ, '\0'};				// 2<ENQ>       BMZ (Temp. Master) waehlt FAT an (ESPA_CONTROL_STATION 1)

char ReceiveStr[255];
uint8_t ReceivePos;
char SendStr[10];

static espa_master_t MsState = MS_PAUSE;									//AN261202 Leitstation
static volatile uint16_t EspaTick100 = 0;									// 100ms-Zaehler
static uint16_t MsTimer = 0;												// Startzeitpunkt aktueller Zustand
uint8_t  m_EspaTick100Timer = 0;
static uint8_t  MsWarnBmzPollt = false;										// Warnung "BMZ ist selbst Leitstation" nur einmal

#define EspaTimeout   (unsigned char) 10									// 10 Sekunden Timeout
#define EspaDupTime   (unsigned char) 3										// AN261202 Sekunden: gleiche Meldung an weiteren Pager ignorieren
#define DEV_ErrChBmz	(unsigned char) 0x01								// Chanel 1 Error
#define ESPA_TXT_MAX  80													// max. Laenge Record-Wert
#define ESPA_GRP_MAX  9999													// wie Flex MakeStdMld()
#define ESPA_MEL_MAX  99													// wie Flex MakeStdMld()

#define TXT_FEUER           "FEUER"								// Text1 ab Zeichen 9 (max 11 Zeichen)
#define TXT_VORALARM        "VORALARM"
#define TXT_TECHALARM       "TECH.ALARM"
#define TXT_STOERUNG        "ST\xD6RUNG"
#define TXT_ABSCHALTUNG     "ABSCHALTUNG"
#define TXT_BFS             "Brandfallsteuerung"
#define TXT_BATTERIE        "Batterie"
#define TXT_NETZ            "Netz"
#define TXT_ERDSCHLUSS      "Erdschluss"
//Systemgruppen (11 Zeichen) - falls im SM4 schon Konstanten existieren, diese verwenden!
#define GRP_LOOP            "000000SLOOP"						// wie Flex s_gruppe_stoerung_loop, Nr. in [2..5]
#define GRP_BFS_AB          "000000ABBFS"						// Abschaltung Brandfallsteuerung
#define GRP_SYS_AKKUNETZERDE "000000SAKNE"						// wie Flex
#define MEL_000             "000"

typedef enum {RX_IDLE = 0, RX_FRAME, RX_BCC} espa_rx_t;						//AN261202 Empfangszustand

typedef enum {																//AN261202 Meldungstyp = erstes Wort Record 2
	ESPA_NONE = 0,
	ESPA_FEUER,																// "Feuer"
	ESPA_VORALARM,															// "Voralarm"  !!nicht in Aufzeichnung!!
	ESPA_TAL,																// "Tech.Al."
	ESPA_STOERUNG,															// "Storung"
	ESPA_ABSCHALTUNG,														// "Absch."
	ESPA_REVISION															// "RevFeuer"
} espa_typ_t;

typedef enum {																// AN261202 Systemstoerungen wie Flex ProcessStoerungSystem() !!Texte nicht in Aufzeichnung!!
	ESPA_SYS_AKKU,
	ESPA_SYS_NETZ,
	ESPA_SYS_ERDE
} espa_sys_t;

uint8_t m_EspaIfTimer;
uint8_t FEspaErrorCount 	= 0;
unsigned char bmzState 		= 0;											// BMZ Status
unsigned char bmzStateOld = 0;												// vorheriger BMZ Status

static espa_rx_t RxState = RX_IDLE;
static char    LastMsgText[ESPA_TXT_MAX + 1];								// AN261202 letzte ausgewertete Meldung (Duplikatfilter)
static uint8_t LastMsgDir = 0;
static uint8_t LastMsgAge = 0xFF;											// Sekunden seit letzter Meldung, 0xFF = keine

static const char * const RecName[9] = {									// nur Debugausgabe
	"Unbekannt      ", "Pager Nr.      ", "Message        ", "Beep           ", "Call Type      ",
	"Transm.        ", "Priority       ", "Call Status    ", "System Status  "
};

//Prototypen
void FbfTasten2BMZ(void);													//FBF-Tasten z.Zt nur Summer ab - andere ueber KM-Modul?

void onEspaTimer(void)  													// jede Sekunde
{
	if (FEspaErrorCount < 0xFF)
			FEspaErrorCount++;

	if (LastMsgAge < 0xFF)		//XX261202 Duplikatfilter
		LastMsgAge++;

	if ((FEspaErrorCount > EspaTimeout))
	{
		bmzState |= DEV_ErrChBmz;
	}
	else
	{
		bmzState &= ~DEV_ErrChBmz;
	}

	if (bmzState != bmzStateOld)  // Meldung ausgeben
	{
		bmzStateOld = bmzState;
		if (bmzState & DEV_ErrChBmz)
			LeitungsstoerungOn();
		else {
			LeitungsstoerungOff();
		}
	}
}

void FbfTasten2BMZ(void)
{
	uint8_t OutElement;
	uint8_t OutState;

	// ESPA ist nur Richtung BMZ->FAT: Tasten koennen nicht an BMZ gesendet werden (anders als Flex T1214)
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
			case Taste_Summer_Ab: summer_pressed(); break;//SH250821 lokal
			default:							break;
		}
	}
}

//***************************************************
//Hilfsfunktionen Text zerlegen AN261202
//***************************************************
static const char *wortHolen(const char *p, char *dst, uint8_t max)	// naechstes Wort bis Leerzeichen, Rueckgabe: Rest
{
	uint8_t n = 0;
	while (*p == ' ') p++;
	while ((*p != '\0') && (*p != ' ')) {
		if (n < max) dst[n++] = *p;
		p++;
	}
	dst[n] = '\0';
	while (*p == ' ') p++;
	return p;
}

static void strGross(char *s)
{
	for (; *s; s++)
		*s = (char)toupper((unsigned char)*s);
}

static bool zahlLesen(const char *s, uint16_t *wert)	// nur Ziffern erlaubt ("0100" -> 100)
{
	uint32_t v = 0;
	if (!isdigit((unsigned char)*s)) return false;
	while (isdigit((unsigned char)*s)) {
		v = v * 10 + (uint32_t)(*s - '0');
		if (v > 0xFFFF) return false;
		s++;
	}
	*wert = (uint16_t)v;
	return (*s == '\0');
}

static bool grpMelLesen(char *w, uint16_t *grp, uint16_t *mel)	// "5600/1" oder "2"
{
	char *slash = strchr(w, '/');
	*mel = 0;
	if (slash != NULL) {
		*slash = '\0';
		if (!zahlLesen(slash + 1, mel)) return false;
	}
	return zahlLesen(w, grp);
}

static espa_typ_t typErmitteln(const char *w)	// w in Grossbuchstaben
{
	size_t n = strlen(w);
	if (!strcmp(w, "FEUER"))												return ESPA_FEUER;
	if (!strcmp(w, "REVFEUER"))												return ESPA_REVISION;
	if (!strncmp(w, "VORAL", 5))											return ESPA_VORALARM;		// !!nicht verifiziert!!
	if (!strncmp(w, "TECH.AL", 7) || !strcmp(w, "TAL"))						return ESPA_TAL;
	if (!strncmp(w, "ABSCH", 5))											return ESPA_ABSCHALTUNG;
	if ((n >= 6) && !strncmp(w, "ST", 2) && !strcmp(&w[n - 4], "RUNG"))		return ESPA_STOERUNG;	// Storung/Stoerung/Störung
	return ESPA_NONE;
}

//Kopie in MELDUNG-Felder (szText1..3[21], szGruppe[12], szMelder[4]) mit Laengenbegrenzung
static void txtKopie(char *dst, const char *src, uint8_t maxLen)
{
	strncpy(dst, src, maxLen);
	dst[maxLen] = '\0';
}

//Text1 ganze Zeile: txt rechtsbuendig auf LINE_LEN Zeichen ("         ABSCHALTUNG")
static void text1Rechts(char *dst, const char *txt)
{
	uint8_t n = (uint8_t)strlen(txt);
	if (n > LINE_LEN) n = LINE_LEN;
	memset(dst, ' ', LINE_LEN - n);
	memcpy(&dst[LINE_LEN - n], txt, n);
	dst[LINE_LEN] = '\0';
}

static void textZeilen23(MELDUNG_T *m, const char *txt)	// BMZ-Text in Zeile 2+3 (wie Flex TextFromBmz)
{
	uint8_t i;
	for (i = 0; (i < LINE_LEN) && (txt[i] != '\0'); i++)
		m->szText2[i] = txt[i];
	m->szText2[i] = '\0';
	if (strlen(txt) > LINE_LEN) {
		txtKopie(m->szText3, &txt[LINE_LEN], LINE_LEN);
	} else {
		m->szText3[0] = '\0';
	}
	fb20(m->szText2);
	fb20(m->szText3);
}

static void espaSetzenLoeschen(MELDUNG_T *m, bool kommend, bool istVoralarm)
{
	if (kommend)
		(void)MsgAdd(*m, sSrcBmz);			// sSrcBmz: Offset + Verteilung UGISBus (meldungen.h)
	else if (istVoralarm)
		MsgDeleteWithStatus(*m, sSrcBmz);	// wie Flex SH260917: nur Voralarm loeschen
	else
		MsgDelete(*m, sSrcBmz);
}

//***************************************************
//Funktion:	normale Meldung Gruppe/Melder (wie Flex MakeStdMld)
//***************************************************
static void espaStdMeldung(espa_typ_t typ, bool kommend, uint16_t grp, uint16_t mel, const char *text)
{
	MELDUNG_T m;

	if (((grp == 0) && (mel == 0)) || (grp > ESPA_GRP_MAX) || (mel > ESPA_MEL_MAX)) {
		printDbgLevel(DebugBmzIfWarning, "WRN7510 ESPA Gruppe/Melder ungueltig ", (char *)text);
		return;
	}

	InitMsg(&m);
	sprintf(m.szGruppe, "%011u", (unsigned int)grp);
	sprintf(m.szMelder, "%03u", (unsigned int)mel);

	switch (typ) {
		case ESPA_FEUER:				m.cModus = kommend ? SET_ALARM       : RESET_ALARM;       break;
		case ESPA_VORALARM:			m.cModus = kommend ? SET_VORALARM    : RESET_VORALARM;    break;
		case ESPA_TAL:					m.cModus = kommend ? SET_TECHALARM   : RESET_TECHALARM;   break;
		case ESPA_STOERUNG:			m.cModus = kommend ? SET_STOERUNG    : RESET_STOERUNG;    break;
		case ESPA_ABSCHALTUNG:	m.cModus = kommend ? SET_ABSCHALTUNG : RESET_ABSCHALTUNG; break;
		case ESPA_REVISION:			m.cModus = kommend ? SET_REVISION    : RESET_REVISION;  break;
		default:								return;
	}

	//Text1: Gr/Mel + Typ fest (wie Flex MakeStdMld SH250709)
	if (typ == ESPA_REVISION) {
		GetLinie5(&m);					// wie bisher - Flex kennt keine Revision
	} else {
		Format5_2(&m);
		switch (typ) {
			case ESPA_FEUER:				txtKopie(&m.szText1[9], TXT_FEUER, LINE_LEN - 9);					break;
			case ESPA_VORALARM:			txtKopie(&m.szText1[9], TXT_VORALARM, LINE_LEN - 9);			break;
			case ESPA_TAL:					txtKopie(&m.szText1[9], TXT_TECHALARM, LINE_LEN - 9);			break;
			case ESPA_STOERUNG:			txtKopie(&m.szText1[9], TXT_STOERUNG, LINE_LEN - 9);	break;
			case ESPA_ABSCHALTUNG:	txtKopie(&m.szText1[9], TXT_ABSCHALTUNG, LINE_LEN - 9);						break;
			default:								break;
		}
	}
	fb20(m.szText1);
	//Text2+3: BMZ-Text
	textZeilen23(&m, text);

	espaSetzenLoeschen(&m, kommend, (typ == ESPA_VORALARM));
}

//***************************************************
//Funktion:	Stoerung/Abschaltung Ringleitung (wie Flex ProcessFunktionAE CMD2=0x09)
//			"Absch. Ltg: 0100" / "Storung Loop101 Storung oder Ausfall"
//***************************************************
static void espaLoopMeldung(espa_typ_t typ, bool kommend, uint16_t loop, const char *text)
{
	MELDUNG_T m;
	char nr[6];

	if (loop > ESPA_GRP_MAX) {
		printDbgLevel(DebugBmzIfWarning, "WRN7511 ESPA Ltg-Nummer ungueltig ", (char *)text);
		return;
	}
	InitMsg(&m);
	fb20(m.szText3);

	sprintf(nr, "%04u", (unsigned int)loop);
	txtKopie(m.szGruppe, GRP_LOOP, 11);	// "000000SLOOP"
	memcpy(&m.szGruppe[2], nr, 4);											// "000100SLOOP" (Flex: [3..5])
	txtKopie(m.szMelder, MEL_000, 3);

	sprintf(m.szText2, "LOOP %03u", (unsigned int)loop);
	fb20(m.szText2);
	if (*text != '\0') {																// Zusatztext BMZ in Zeile 3
		txtKopie(m.szText3, text, LINE_LEN);
		fb20(m.szText3);
	}

	if (typ == ESPA_STOERUNG) {
		m.cModus = kommend ? SET_SYSTEMSTOERUNG : RESET_SYSTEMSTOERUNG;
		text1Rechts(m.szText1, TXT_STOERUNG);
	} else {
		m.cModus = kommend ? SET_SYSTEMABSCHALTUNG : RESET_SYSTEMABSCHALTUNG;
		text1Rechts(m.szText1, TXT_ABSCHALTUNG);
	}
	fb20(m.szText1);

	espaSetzenLoeschen(&m, kommend, false);
}

//***************************************************
//Funktion:	"Absch. BFST Brandfallsteuerung" (wie Flex AbschaltungFbfFunktionen(LED_Brandfall))
//			ESPA hat keine FBF-LED-Telegramme -> LED hier aus Meldung
//***************************************************
static void espaBfsAbschaltung(bool kommend)
{
	MELDUNG_T m;

	InitMsg(&m);
	m.cModus = kommend ? SET_SYSTEMABSCHALTUNG : RESET_SYSTEMABSCHALTUNG;
	txtKopie(m.szGruppe, GRP_BFS_AB, 11);
	txtKopie(m.szMelder, MEL_000, 3);
	text1Rechts(m.szText1, TXT_ABSCHALTUNG);
	txtKopie(m.szText2, TXT_BFS, LINE_LEN);
	fb20(m.szText1);
	fb20(m.szText2);
	fb20(m.szText3);

	FBFLed2Arr(LED_Brandfall, kommend ? tLED_ON : tLED_OFF);

	espaSetzenLoeschen(&m, kommend, false);
}

//***************************************************
//Funktion:	Netz/Akku/Erdschluss (wie Flex ProcessStoerungSystem)
//			!!Texte nicht in Aufzeichnung - an BMZ pruefen!!
//***************************************************
static void espaSystemStoerung(espa_sys_t art, bool kommend)
{
	MELDUNG_T m;

	InitMsg(&m);
	txtKopie(m.szGruppe, GRP_SYS_AKKUNETZERDE, 11);
	txtKopie(m.szMelder, MEL_000, 3);
	text1Rechts(m.szText1, TXT_STOERUNG);
	switch (art) {
		case ESPA_SYS_AKKU:	txtKopie(m.szText2, TXT_BATTERIE, LINE_LEN);								break;
		case ESPA_SYS_NETZ:	txtKopie(m.szText2, TXT_NETZ, LINE_LEN);									break;
		default:						txtKopie(m.szText2, TXT_ERDSCHLUSS, LINE_LEN);					break;
	}
	fb20(m.szText1);
	fb20(m.szText2);
	fb20(m.szText3);

	m.cModus = kommend ? SET_SYSTEMSTOERUNG : RESET_SYSTEMSTOERUNG;
	espaSetzenLoeschen(&m, kommend, false);
}

//***************************************************
//Funktion:	Record 2 (Message) auswerten
//In:		parValue z.B.
//			"Feuer 3/1 HM oben links"           Alarm Gr 3 Mel 1
//			"Feuer Grp 2 Gruppe 2"              Alarm Gr 2
//			"Storung 5600/1 Gr. 5600"           Stoerung Gr 5600 Mel 1
//			"Storung Grp 6 LA Stoung Taste"     Stoerung Gr 6
//			"Tech.Al. Grp 409 TAL Koppler Gr3"  TAL Gr 409
//			"Absch. BFST Brandfallsteuerung"    BFS ab
//			"Absch. Ltg: 0100"                  Abschaltung Ringleitung 100
//			"Absch. Grp 2" / "RevFeuer 2/1 ..." / "Storung Loop101 ..."
//			myDir: 1 = kommend (Call Type 3), 0 = gehend (Call Type 1)
//***************************************************
void msgAuswerten(char* parValue, uint8_t myDir)
{
	char wort[21];
	char nr[21];
	const char *rest;
	const char *pNr;
	espa_typ_t typ;
	uint16_t grp = 0;
	uint16_t mel = 0;
	bool kommend = (myDir != 0);

	//1.Wort: Meldungstyp
	rest = wortHolen(parValue, wort, 20);
	strGross(wort);
	typ = typErmitteln(wort);
	if (typ == ESPA_NONE) {
		printDbgLevel(DebugBmzIfWarning, "WRN7500 ESPA unbekannter Meldungstyp ", parValue);
		return;
	}

	//2.Wort: Gruppe/Melder oder Systemkennung
	rest = wortHolen(rest, wort, 20);
	strGross(wort);

	if ((typ == ESPA_ABSCHALTUNG) && !strcmp(wort, "BFST")) {
		espaBfsAbschaltung(kommend);
		return;
	}

	if (((typ == ESPA_STOERUNG) || (typ == ESPA_ABSCHALTUNG))
			&& (!strncmp(wort, "LTG", 3) || !strncmp(wort, "LOOP", 4))) {
		pNr = (wort[1] == 'T') ? &wort[3] : &wort[4];		// "LTG:" / "LTG:0100" / "LOOP101"
		if (*pNr == ':') pNr++;
		if (*pNr == '\0') {															// Nummer im naechsten Wort: "Ltg: 0100"
			rest = wortHolen(rest, nr, 20);
			pNr = nr;
		}
		if (!zahlLesen(pNr, &grp)) {
			printDbgLevel(DebugBmzIfWarning, "WRN7501 ESPA Ltg-Nummer unklar ", parValue);
			return;
		}
		espaLoopMeldung(typ, kommend, grp, rest);
		return;
	}

	if (typ == ESPA_STOERUNG) {												// !!Schluesselwoerter angenommen!!
		if (!strncmp(wort, "NETZ", 4))																{ espaSystemStoerung(ESPA_SYS_NETZ, kommend); return; }
		if (!strncmp(wort, "AKKU", 4) || !strncmp(wort, "BATT", 4))	{ espaSystemStoerung(ESPA_SYS_AKKU, kommend); return; }
		if (!strncmp(wort, "ERDSCHL", 7))														{ espaSystemStoerung(ESPA_SYS_ERDE, kommend); return; }
	}

	if (!strcmp(wort, "GRP") || !strcmp(wort, "GR.") || !strcmp(wort, "GRUPPE"))
		rest = wortHolen(rest, wort, 20);								// Gruppennummer folgt

	if (!grpMelLesen(wort, &grp, &mel)) {
		printDbgLevel(DebugBmzIfWarning, "WRN7502 ESPA Gruppe/Melder unklar ", parValue);
		return;
	}
	espaStdMeldung(typ, kommend, grp, mel, rest);
}

//***************************************************
//Funktion:	BCC pruefen: XOR aller Zeichen nach SOH bis inkl. ETX
//In:		ReceiveStr[0..ReceivePos-1] = <SOH>...<ETX><BCC>
//			nicht ueber strlen(): BCC kann 0x00 sein
//***************************************************
bool CheckBccOk(void)
{
	uint8_t i;
	uint8_t x = 0;

	if (ReceivePos < 4)
		return false;
	for (i = 1; i < (uint8_t)(ReceivePos - 1); i++)
		x ^= (uint8_t)ReceiveStr[i];
	return ((uint8_t)ReceiveStr[ReceivePos - 1] == x);
}

//***************************************************
//Funktion:	Telegramm zerlegen
//In:		szReceiveStr = <SOH>1<STX>1<US>801<RS>2<US>Feuer 3/1 ...<RS>...<RS>6<US>1<ETX><BCC>
//			Laenge = ReceivePos
//***************************************************
void datenAuswerten(char *szReceiveStr)
{
	uint8_t len = ReceivePos;
	uint8_t i;
	uint8_t start;
	uint8_t n;
	char rec;
	char msgStr[ESPA_TXT_MAX + 1] = "";
	char wert[ESPA_TXT_MAX + 1];
	uint8_t msgDir = 0;

	if ((len < 6) || (szReceiveStr[0] != SOH) || (szReceiveStr[2] != STX)) {
		printDbgLevel(DebugBmzIfWarning, "WRN7080 ESPA Telegramm Format ", szReceiveStr);
		return;
	}
	if (szReceiveStr[1] != '1') {											// Header 1 = Call to pager
		printDbgLevel(DebugBmzIf, "DBG7080 ESPA Header ignoriert ", szReceiveStr);
		return;
	}

	i = 3;
	while (i < (uint8_t)(len - 2)) {									// len-2 = ETX
		rec = szReceiveStr[i++];
		if (szReceiveStr[i] != US) {
			printDbgLevel(DebugBmzIfWarning, "WRN7081 ESPA Record ohne US ", szReceiveStr);
			return;
		}
		i++;
		start = i;
		while ((i < (uint8_t)(len - 2)) && (szReceiveStr[i] != RS))
			i++;
		n = i - start;
		if (n > ESPA_TXT_MAX) n = ESPA_TXT_MAX;
		memcpy(wert, &szReceiveStr[start], n);
		wert[n] = '\0';

		if (rec == '2') strcpy(msgStr, wert);							//  Feuer 2/1 Ich bin ein DKM
		if (rec == '4') msgDir = (wert[0] == '3') ? 1 : 0;	//  Call Type 3 = kommend, 1 = gehend

		printDbgLevel(DebugBmzIf, (char *)RecName[((rec >= '1') && (rec <= '8')) ? (rec - '0') : 0], wert);
		if (i < (uint8_t)(len - 2)) i++;									// RS ueberspringen
	}

	if (msgStr[0] == '\0')
		return;

	//Duplikatfilter: BMZ sendet gleiche Meldung an mehrere Pager (800/801/802)
	if ((LastMsgAge <= EspaDupTime) && (LastMsgDir == msgDir) && !strcmp(LastMsgText, msgStr)) {
		printDbgLevel(DebugBmzIf, "DBG7082 ESPA Duplikat ignoriert ", msgStr);
		LastMsgAge = 0;
		return;
	}
	strcpy(LastMsgText, msgStr);
	LastMsgDir = msgDir;
	LastMsgAge = 0;

	msgAuswerten(msgStr, msgDir);
}

//***************************************************
//Funktion:	Empfangsbereitschaft fuer Select 1<ENQ>2<ENQ>
//			false -> Antwort EOT "keine Empfangsbereitschaft" (ESPA 4.4.4)
//			z.Zt. immer bereit - hier ggf. Bedingung ergaenzen (z.B. Meldungsspeicher voll)
//***************************************************
static bool espaEmpfangsbereit(void)
{
	return true;
}

//***************************************************
//Funktion:	Zeichen ausserhalb Telegramm: Poll/Heartbeat erkennen
//***************************************************
static void espaIdleZeichen(char c)
{
	if (c == '\0')
		return;
	if (ReceivePos >= sizeof(ReceiveStr) - 1)
		ReceivePos = 0;
	ReceiveStr[ReceivePos++] = c;
	ReceiveStr[ReceivePos] = '\0';

	if (strstr(ReceiveStr, read_Poll) != NULL) {				// 1<ENQ>2<ENQ> Select (vor Poll pruefen: enthaelt 2<ENQ>)
		printDbgLevel(DebugBmzIf, "DBG7063 ReceiveStr ","1<ENQ>2<ENQ>");
		memset(ReceiveStr, 0, sizeof(ReceiveStr));
		ReceivePos = 0;
		if (espaEmpfangsbereit()) {
			SendStr[0] = ACK;															// okay, bereit zum Datenempfang
		} else {
			SendStr[0] = EOT;															// keine Empfangsbereitschaft -> BMZ versucht spaeter erneut
			printDbgLevel(DebugBmzIfWarning, "WRN7069 ESPA ","Select abgelehnt: nicht empfangsbereit");
		}
		FEspaErrorCount = 0;
	} else if (strstr(ReceiveStr, read_HB) != NULL) {	// 2<ENQ> bzw. <EOT>2<ENQ>
		printDbgLevel(DebugBmzIf, "DBG7064 ReceiveStr ","2<ENQ>");
		memset(ReceiveStr, 0, sizeof(ReceiveStr));
		ReceivePos = 0;
		SendStr[0] = ESPA_POLL_ANTWORT;		// EOT = keine Daten zum Senden
		FEspaErrorCount = 0;
	}
}

static void espaEmpfangReset(void)
{
	memset(ReceiveStr, 0, sizeof(ReceiveStr));
	ReceivePos = 0;
	RxState = RX_IDLE;
}

//***************************************************
//Leitstation (ESPA_CONTROL_STATION 1) XX261202
//***************************************************
void onEspaTick100(void)	// alle 100ms
{
	EspaTick100++;
}

static void espaMasterPause(void)	// Transaktion beendet -> Kontrolle beim FAT, nach Pause wieder pollen
{
	MsState = MS_PAUSE;
	MsTimer = EspaTick100;
	memset(ReceiveStr, 0, sizeof(ReceiveStr));
	ReceivePos = 0;
}

static void espaMasterZeichen(char c)	// Zeichen ausserhalb Datenblock
{
	if (c == '\0')
		return;
	if (ReceivePos >= sizeof(ReceiveStr) - 1)
		ReceivePos = 0;
	ReceiveStr[ReceivePos++] = c;
	ReceiveStr[ReceivePos] = '\0';

	switch (MsState) {
		case MS_POLLED:																		// Antwort auf <EOT>1<ENQ>
			if (c == EOT) {																	// BMZ hat nichts zu senden
				FEspaErrorCount = 0;
				espaMasterPause();
			} else if (strstr(ReceiveStr, read_Select) != NULL) {	// BMZ waehlt FAT an: 2<ENQ>
				printDbgLevel(DebugBmzIf, "DBG7092 ESPA ", "BMZ waehlt FAT an -> ACK");
				SendStr[0] = ACK;
				MsState = MS_SLAVE;
				MsTimer = EspaTick100;
				FEspaErrorCount = 0;
				memset(ReceiveStr, 0, sizeof(ReceiveStr));
				ReceivePos = 0;
			}
			break;

		case MS_SLAVE:																		// FAT ist angewaehlt, Datenbloecke kommen
			if (c == EOT) {																	// BMZ fertig: Kontrolle zurueck
				FEspaErrorCount = 0;
				espaMasterPause();
			} else if (strstr(ReceiveStr, read_Select) != NULL) {	// Anwahl wiederholt (unser ACK verloren?)
				SendStr[0] = ACK;
				MsTimer = EspaTick100;
				memset(ReceiveStr, 0, sizeof(ReceiveStr));
				ReceivePos = 0;
			}
			break;

		default:																					// MS_PAUSE: BMZ darf jetzt nichts senden
			if ((c == ENQ) && !MsWarnBmzPollt) {
				printDbgLevel(DebugBmzIfWarning, "WRN7090 ESPA ", "BMZ sendet ENQ ohne Poll - BMZ als Leitstation parametriert?");
				MsWarnBmzPollt = true;
			}
			memset(ReceiveStr, 0, sizeof(ReceiveStr));
			ReceivePos = 0;
			break;
	}
}

static void espaMasterProcess(void)	// zyklisch aus ProcessBMZ()
{
	uint16_t dt = (uint16_t)(EspaTick100 - MsTimer);

	switch (MsState) {
		case MS_PAUSE:
			if ((dt >= ESPA_POLL_PAUSE) && (RxState == RX_IDLE) && (SendStr[0] == '\0')) {
				SendStr[0] = EOT;							// Poll folgt immer auf EOT (ESPA 4.4.4 Kap. 3.1)
				SendStr[1] = ESPA_ADR_BMZ;
				SendStr[2] = ENQ;
				SendStr[3] = '\0';
				memset(ReceiveStr, 0, sizeof(ReceiveStr));
				ReceivePos = 0;
				MsState = MS_POLLED;
				MsTimer = EspaTick100;
			}
			break;

		case MS_POLLED:
			if (dt >= ESPA_ANSWER_TIMEOUT) {	// keine Antwort -> naechster Poll; LtgStoe ueber FEspaErrorCount
				printDbgLevel(DebugBmzIfWarning, "WRN7091 ESPA ", "BMZ antwortet nicht auf Poll");
				espaEmpfangReset();
				espaMasterPause();
			}
			break;

		case MS_SLAVE:
			if (dt >= ESPA_TRANS_TIMEOUT) {		// 10s keine gueltige Transaktion: EOT, Kontrolle zurueck (Kap. 3.3)
				printDbgLevel(DebugBmzIfWarning, "WRN7093 ESPA ", "Transaktion Timeout -> EOT");
				SendStr[0] = EOT;
				SendStr[1] = '\0';
				espaEmpfangReset();
				espaMasterPause();
			}
			break;
	}
}

static void espaZeichenAusserhalb(char c)	// Zeichen ausserhalb Datenblock je nach Rolle
{
	if (ESPA_CONTROL_STATION)
		espaMasterZeichen(c);
	else
		espaIdleZeichen(c);
}


//***************************************************
//Funktion:	Empfang zeichenweise (Zustandsautomat XX261202)
//			IDLE : Poll/HB erkennen, SOH -> FRAME
//			FRAME: bis ETX sammeln, SOH = Neuanfang, ENQ/EOT = Abbruch
//			BCC  : naechstes Zeichen ist BCC (beliebiger Wert!)
//***************************************************
void ser_BMZ_auswerten(unsigned char RedNr)
{
	unsigned char z1;
	char c;

	if (SCI_SUCCESS != R_SCI_Receive(SCI_CH_0_handle, &z1, 1))
		return;
	c = (char)(z1 & 0x7F);																	// 7 Datenbits

	switch (RxState) {
		case RX_FRAME:
			if ((c == ENQ) || (c == EOT)) {											// kein gueltiges Telegramm -> verwerfen
				printDbgLevel(DebugBmzIfWarning, "WRN7067 ESPA Telegramm abgebrochen ", ReceiveStr);
				espaEmpfangReset();
				espaZeichenAusserhalb(c);
				break;
			}
			if (c == SOH)																				// SOH immer Telegrammanfang
				ReceivePos = 0;
			if (ReceivePos >= sizeof(ReceiveStr) - 2) {					// Pufferueberlauf absichern
				printDbgLevel(DebugError, "ERR7068 ESPA ","Pufferueberlauf");
				espaEmpfangReset();
				break;
			}
			ReceiveStr[ReceivePos++] = c;
			ReceiveStr[ReceivePos] = '\0';
			if (c == ETX)
				RxState = RX_BCC;
			break;

		case RX_BCC:
			ReceiveStr[ReceivePos++] = c;
			ReceiveStr[ReceivePos] = '\0';
			printDbgLevel(DebugBmzIf, "DBG7065 ReceiveStr ", ReceiveStr);
			if (CheckBccOk()) {
				datenAuswerten(ReceiveStr);
				SendStr[0] = ACK;
			} else {
				SendStr[0] = NAK;
				printDbgLevel(DebugError, "DBG7066 ReceiveStr ","Checksum ERROR");
			}
			espaEmpfangReset();
			FEspaErrorCount = 0;
			if (ESPA_CONTROL_STATION) {												// Leitstation: weiter als Slave auf Bloecke/EOT warten
				MsState = MS_SLAVE;															// (auch wenn Anwahl 2<ENQ> nicht erkannt wurde)
				MsTimer = EspaTick100;
			}
			break;

		default:	// RX_IDLE
			if (c == SOH) {
				memset(ReceiveStr, 0, sizeof(ReceiveStr));
				ReceivePos = 0;
				ReceiveStr[ReceivePos++] = c;
				RxState = RX_FRAME;
			} else {
				espaZeichenAusserhalb(c);
			}
			break;
	}
}

void InitBMZInfo()	   // Laden der Informationen nur fuer Anzeige
{
	printDbgLevelInt(DebugAlways, "BMZ3001 cBmzAdr  ", deviceConfig->cBmzAdr, 2);  //DM220104 BMZ Adresse 2 = FPA Mode
	strcpy(szBMZTyp,  "TKAN  ESPA Proto");
}

void InitBMZ()				// Programmstart Initialisieren
{
	InitBMZInfo();
	InitCom(COM_BMZ, br19200, paEven, db7, sb2);
	espaEmpfangReset();
	memset(SendStr,0,sizeof(SendStr)) ;
	memset(LastMsgText,0,sizeof(LastMsgText));
	LastMsgAge = 0xFF;
	m_EspaIfTimer = SetTimer(1000,onEspaTimer);				// Jede Sekunde
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_EspaIfTimer",m_EspaIfTimer);
	EspaTick100 = 0;
	MsTimer = 0;
	MsState = MS_PAUSE;
	MsWarnBmzPollt = false;
	if (ESPA_CONTROL_STATION)
		m_EspaTick100Timer = SetTimer(100, onEspaTick100);	// XX261202 Timing Leitstation

}

void EspaTxString(char *str)
{
	while(*str) {
		CommTxChar(COM_BMZ,*str++);
	}
}

void ProcessBMZ() 			//
{
	ser_BMZ_auswerten(COM_BMZ);
	if (ESPA_CONTROL_STATION)
		espaMasterProcess();						// XX261202 BMZ pollen / Timeouts
	if (strlen(SendStr) > 0) {
		printDbgLevel(DebugBmzIfInfo, "DBG7070 SendStr    ", SendStr);
		EspaTxString(SendStr);
		memset(SendStr,0,sizeof(SendStr)) ;
	}
	FbfTasten2BMZ();//z.zT nur Summerab auswerten: Tasten ueber KM-Modul?
}
