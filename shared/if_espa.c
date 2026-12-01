/***********************************************************************/
/*                                                                     */
/*  FILE        :ESPA.c                                                */
/*  DATE        :19.10.2007                                            */
/*  DESCRIPTION :ESPA Schnittstelle                                    */
/*  CPU TYPE    :                                                      */
/*  Created		  :D.Meyer                                               */
/*  Rev.        :1.0                                                   */
/*  Copyright 2007 SCHRANER GmbH                                       */
/*                                                                     */
/*  DATE        : 10.03.2021 FAT6 und SM4                              */
/*						                                                         */
/*	DM100518 Problem mit GSM Zeichensatz 															 */
/*	DM100519 Header Texte auch bei GSM   															 */
/*	DM110610 Trace bei ESPA auf COM0 war nicht implementiert				   */
/*	DM110824 Heartbeat von 1ENQ2ENQ  auf 2ENQ umgestellt    				   */
/*  CR111221 ESPA-Trace auch beim EOT "für Ackermann"                  */
/*  DM120412 protect against buffer overrun                            */
/*	DM120412 Point out of ringbuffer																	 */
/*  DM120515 Freigabe nur bei ESPA Protokoll													 */
/*	DM130916 250 ms für Timer wegen HB alle 5 sec wegen          			 */
/*					 Herr Hauschka, Firma Telefonbau Arthur Schwabe GmbH 			 */
/*	DM130929 wegen zu vieler Ruhemeldungen														 */
/*  DM130929 wegen CALL Type anhand cESPAModus												 */	
/*  DM140128 Einige DEBUG Meldungen entfernt, die stören können			   */
/*	DM140627 Telegramme werden angenommen und quittiert								 */
/*					 aber nicht ausgewertet                                    */
/*	DM140731 Auskommentieren wenn nur Text2 uebermittelt werden soll	 */
/*	DM140804 Variable pg_DataMax als define definiert	wegen sizeof     */
/*  SH160615 in pg_ESPA_add() Vergleichsgruppe ohne "/" für TycoExpert */
/*  DM160912 Header Texte fuer Technische Alarme											 */	 
/*	DM161025 Falscher CALL Type bei Technischen Alarmen			 					 */
/*  DM210629 Cancel von ESPA Simulation																 */
/*  DM210820 Wenn Timer aktiv dann stoppen														 */
/* 	DM221009 Laenge Headertext falsch gesetzt													 */
/* 	DM230120 Nur wenn neue Meldung gefunden														 */
/*	DM261105 Schnittstelle freigeben bevor sie mit anderen Parametern neu geoeffnet wird
/*                                                    	               */
/***********************************************************************/

#include <string.h>
#include "init.h"

//device_hw
#include "hardware.h"
#include "seriell.h"

//shared
#include "flashprog.h"
#include "timer.h"
#include "utils.h"
#include "syscon.h"
#include "meldungen.h"

#include "checksum.h"
#include "strings.h"
#include "if_espa.h"

bool EspaMonitorTstActive = false;
uint8_t EspaMonitorTimeTick = 0;
uint8_t m_TimerEspaMonitor;


com_t COM_ESPA = COM7; // ESPA GSM Schnittstelle Standard ist COM7

#ifdef deviceFAT6
	#define LED_ESPA LED_DIAG4
#elif defined(deviceSM4) || defined(deviceSM4_1a) //SH210621 beide HW-Staende
	#define LED_ESPA LED_DIAG_ESPA_GE
#endif


#define ESPA_Data_ArrAnz (unsigned char) 50				// max 50 Pager pro Meldung
#define pg_DataMax 100

uint8_t DeleteAfterSend = false;	 // Ruhe Meldung nach dem senden loeschen
MELDUNG_T *actEspaItem; // Aktuelle ESPA Meldung

sci_hdl_t ESPA_Com_handle;

unsigned char ESPA_Stoer_delay;
uint8_t m_Timer_ESPA;
uint8_t m_Timer_ESPA_Start;		// ESPA erst nach 20 Sec starten,
																		// Möglichkeit um in Programmiermodus zu kommen

const int	ESPA_Msg_Max  = ESPA_Data_ArrAnz;	// Maximal und Nachrichten im Ringpuffer
int		ESPA_Msg_Head = 0;
int		ESPA_Msg_Tail = 0;
int		ESPA_Stoerung = 0;

int		ESPA_Geraet = 0;
int   EspaInError = 0;  //DM130929 wegen zu vieler Ruhemeldungen

unsigned int ESPA_TimeTick; // Wird durch Timer jede sec hochgezaehlt
unsigned int GSM_TimeTick; 	// Wird durch Timer jede sec hochgezaehlt
unsigned char EPC_MASTER, EPC_Block;

unsigned char cESPAModus;

struct ESPA_Data             // Struktur für die ESPA Meldungen
	{             
		char *ESPA_Nr;          // Zeiger auf die PagerNummer in der ESPA Struktur
	  unsigned char MsgNr;		// Meldungsnummer der Meldung
	  unsigned char MsgNr2;		// Wenn <> 255 dann Text aus ESPA Array nehmen
	};   


struct ESPA_Data ESPA_Data_Arr[ESPA_Data_ArrAnz];


const int Pg_Namen_Max = 10;
const int MaxArr = 20;

struct s_ESPA *ESPA;
struct s_IdxArr *ESPAIDX;
struct s_Regel Regel;
struct s_Grp Gruppe;
struct s_Pager Pager;


char RecvStr[254];
char sz_GSM_CMD[160];
int GSMStat = 0;  
int GSMStep = 0;
int GSMStoer = 0;
int GSMWTime = 0;
unsigned char ESPA_HearbeatActive = 0;
unsigned char GSM_WaitForReceive = 0;
unsigned char TransErr = 0;    // Fehler Zähler für ESPA Meldungen nach 3 Versuchen wird MSG geloescht
unsigned char LastChar = 0;    //DM140627 ESPA Vorletztes Zeichen um ETX zu erkennen


void OnTimerESPA() {           // Alle 500 mSek
	ESPA_TimeTick++ ;
	GSM_TimeTick++ ;
	//CommTxChar(COM1, 'X');//
	if (GSM_TimeTick == 10) {
		if (GSM_WaitForReceive) {
				printDbgLevel(DebugError, "§ GSM Timeout","");
		}
		GSM_WaitForReceive = false;
	}
// printDbgInt("TR Time",GSM_TimeTick,5);
// printDbgInt("TR St  ",ESPA_Stoerung,5);
} 

void delSpace(char *szText)	 // Leerzeichen entfernen
{
}

int Get_BCC_Espa(char* bcc_str) // Block Check Summe berechnen
{
	int bcc = 0;
	int i = 0;
	int len;
	len = strlen(bcc_str);
	for(i=1;i<len;i++)		// Ohne SOH
	{
		bcc = bcc ^ bcc_str[i];
	}
	return bcc;
}

void GetRegelNr(unsigned short Nr)
{
	unsigned char *ptr;

//printDbgInt("Idx   ",Offset,5);

	ptr =( unsigned char *)(START_ESPA) + ESPAIDX->IdxArr[Nr];

//printDbgInt("Adr   ",(int) ptr,5);

	Regel.cMSGTyp = *ptr++;
	Regel.cMSGSysTyp = *ptr++;
	Regel.cBeepCode = *ptr++;  // DM091109

	strcpy(Regel.szRegel,(char*) ptr);
	ptr = ptr + strlen(Regel.szRegel) + 1;

	strcpy(Regel.szGrpStart,(char*) ptr);
	ptr = ptr + strlen(Regel.szGrpStart) + 1;

	strcpy(Regel.szGrpEnde,(char*) ptr);
	ptr = ptr + strlen(Regel.szGrpEnde) + 1;

	strcpy(Regel.szNewText,(char*) ptr);
	ptr = ptr + strlen(Regel.szNewText) + 1;

	strcpy(Regel.bGArr,(char*) ptr);
	ptr = ptr + strlen(Regel.bGArr) + 1;
/*
printDbgInt("MSGTyp ",Regel.cMSGTyp,2);
printDbgInt("SSYMSG ",Regel.cMSGSysTyp,2);
printDbg("Regel  ",Regel.szRegel);
printDbg("szStart ",Regel.szGrpStart);
printDbg("szEnde  ",Regel.szGrpEnde);
printDbg("NewText ",Regel.szNewText);
printDbg("GrpArr  ",Regel.bGArr);
*/
}	

void GetGruppeNr(unsigned char Nr)
{
	unsigned char *ptr;

	ptr =( unsigned char *)(START_ESPA) + ESPAIDX->IdxArr[Nr+ESPA->RegelAnz];

	strcpy(Gruppe.szGruppe,(char*) ptr);
	ptr = ptr + strlen(Gruppe.szGruppe) + 1;

	strcpy(Gruppe.bPArr,(char*) ptr);
/*
printDbg("Gruppe  ",Gruppe.szGruppe);
printDbg("GrpArr  ",Gruppe.szGruppe);
*/
}

void PrintHead()
{
}

void pg_add(char* pg_Nr, unsigned char cMsgNr2) {// Neue Nachricht in Warteschlange
	int tempHead;

	ESPA_Data_Arr[ESPA_Msg_Head].ESPA_Nr = pg_Nr;
	ESPA_Data_Arr[ESPA_Msg_Head].MsgNr2 = cMsgNr2;

//	printDbgInt("ESPA060 MSG Head ",ESPA_Msg_Head,3);
//	printDbg(   "ESPA061 Pager    ",ESPA_Data_Arr[ESPA_Msg_Head].ESPA_Nr);
//	printDbgInt("ESPA062 Msg Nr2  ",ESPA_Data_Arr[ESPA_Msg_Head].MsgNr2,3);

	tempHead = ESPA_Msg_Head;					// DM120412  protect against buffer overrun
	if (tempHead < ESPA_Msg_Max - 1)
	{
		tempHead++;
	}
	else
	{
    tempHead = 0;
	}
	if (tempHead == ESPA_Msg_Tail)
		printDbgLevel(DebugError, "ESPA064 ERROR ESPA Buffer Overflow Pager ",pg_Nr);
	else
	  ESPA_Msg_Head = tempHead;
}

char* GetPagerNr(unsigned char Nr)
{
	unsigned char *ptr;

//	ptr =( unsigned char *)(START_ESPA) + Offset;
	ptr =( unsigned char *)(START_ESPA) + ESPAIDX->IdxArr[Nr+ESPA->RegelAnz+ESPA->GruppenAnz];

	strcpy(Pager.szPgName,(char*) ptr);
	ptr = ptr + strlen(Pager.szPgName) + 1;

	strcpy(Pager.szPgNum,(char*) ptr);
	return (char*) ptr;									// Zeiger auf Speicherbereich mit Rufnummer

/*
printDbgInt("Pager Arr ",Nr,3);
printDbg("Pager  ",Pager.szPgName);
printDbg("Nummer  ",Pager.szPgNum);
*/
}

void CheckGrp(unsigned char GrpNr, unsigned char cMsgNr2) {
	int j;
	unsigned char x;
	char* ptr;

	ESPA = (struct s_ESPA*)(START_ESPA);
	GrpNr = GrpNr - 201;  							// Gruppennummer 0..19
	GetGruppeNr(GrpNr);
	for(j=0; j<strlen(Gruppe.bPArr); j++) {
		x = Gruppe.bPArr[j];
//printDbgInt("ESPA053 Gruppe",x,3);
		if (x != 0)	{
			ptr = GetPagerNr(x-1);
			pg_add(ptr, cMsgNr2);
		}
	}
}	

// Pruefen ob eine der Regeln zutrifft
//void CheckRegel(sESPA ESPA, unsigned char MsgTyp, char* sz_Grp, char* sz_PG_MSG)
void CheckRegel(unsigned char cMsgType, char* sz_Grp) {
	int i;
	int j;
	char b;
	unsigned char cMsgNr2;
	unsigned char PNr;
	unsigned char maxPager = 200;     // 0xC8 ==>  Pager index 0 ..200 ueber 200 ==> Gruppen
	char* ptr;
//CommTxString(COM1, "\t CheckRegel");//
	ESPA = (struct s_ESPA*)(START_ESPA);

	if ((ESPA->RegelAnz < 0) || (ESPA->RegelAnz > 400))
	{
		printDbgLevelInt(DebugError, "ERROR Regelanzahl ",ESPA->RegelAnz,3);
		return;
	}

	if (cMsgType == SET_VORALARM) 	cMsgType = SET_ALARM;			// DM091019 Voralarme behandeln
	if (cMsgType == RESET_VORALARM) cMsgType = RESET_ALARM;		// DM091019

	for(i=0; i<ESPA->RegelAnz; i++)		// ESPA RegelArray durchsuchen
	{

		GetRegelNr(i);
//	printDbgInt("REGEL     ",i,3);
		b = 0;
		if ((cMsgType == SET_TECHALARM) 				&& (0x01 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == SET_SYSTEMSTOERUNG || cMsgType == SET_FATSTOERUNG) 		&& (0x02 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == SET_SYSTEMABSCHALTUNG) && (0x04 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == RESET_TECHALARM) 			&& (0x10 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == RESET_SYSTEMSTOERUNG || cMsgType == RESET_FATSTOERUNG) 	&& (0x20 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == RESET_SYSTEMABSCHALTUNG) && (0x40 & Regel.cMSGSysTyp))
			b = 1;
		if ((cMsgType == RESET_MSGALL)          && (0x10 & Regel.cMSGTyp))			//DM250212 Ruhe Meldungen werden ausgegeben wenn Alarm Ruhe aktiviert ist
			b = 1;

		if ((cMsgType == SET_ALARM) 						&& (0x01 & Regel.cMSGTyp))
			b = 2;
		if ((cMsgType == SET_STOERUNG) 					&& (0x02 & Regel.cMSGTyp))
			b = 2;
		if ((cMsgType == SET_ABSCHALTUNG) 			&& (0x04 & Regel.cMSGTyp))
			b = 2;
		if ((cMsgType == RESET_ALARM) 					&& (0x10 & Regel.cMSGTyp))
			b = 2;
		if ((cMsgType == RESET_STOERUNG) 				&& (0x20 & Regel.cMSGTyp))
			b = 2;
		if ((cMsgType == RESET_ABSCHALTUNG) 		&& (0x40 & Regel.cMSGTyp))
			b = 2;

		if (2 == b)//
		{
//			printDbgInt("ESPA050 Regel Nr ", i, 2);
			Leding0(Regel.szGrpStart,11);
			Leding0(Regel.szGrpEnde,11);
			if ((strcmp(Regel.szGrpStart,sz_Grp) <= 0) &&
			    (strcmp(Regel.szGrpEnde, sz_Grp) >= 0))
					b = 2;
			else
					b = 0;
		}
		cMsgNr2 = 0xFF;
		if (b)
		{
/* DM091109
			k = strlen(Regel.szNewText);
			if (k > 0)
			{
				cMsgNr2 = i;
			}
*/
			cMsgNr2 = i;	//DM091109
			for(j=0; j<strlen(Regel.bGArr); j++)
			{
				PNr = Regel.bGArr[j];
				if (PNr != 0)
				{
					if (PNr <= maxPager)	// unter 200 ==> Einzelner Pager
					{
						ptr = GetPagerNr(PNr-1);
// printDbgInt("ESPA052 Pager  ",PNr,2);
						pg_add(ptr, cMsgNr2);
					}
					if (PNr > maxPager)	// ueber 200 ==> Pager Gruppe
					{
// printDbgInt("ESPA054 Gruppe ",PNr,2);
						CheckGrp(PNr, cMsgNr2);
					}
				}
			}
		}
	}
}

void pg_ESPA_add(unsigned char cMsgType, char* sz_Grp) {	// Neue Nachricht in Warteschlange
	int len;
	char sz_MyGrp[20] = "00000000000";

	if (EspaInterface != t_IfRunning) 							// ##DM090110  CheckRegel wurde immer ausgefuehrt
		return;

	len = strlen(sz_Grp);
	//CommTxString(COM1, "\t pg_ESPA_add");//
	strncpy(&sz_MyGrp[11 - len],sz_Grp,len);

#ifdef BMZ_TycoRBUS	//SH160615 weil TycoRBus Guppe = "BMZ/Gruppe" -> "/" keine Zahl!!
	int i=0, j=0;			//DM220106 weil nur bei Tyco
	for(i=0;i<11;i++)
	{
		if(	sz_MyGrp[i]<0x30 && sz_Grp[i]>0x40)//nicht Zahlen
			 {
				 sz_MyGrp[i]=sz_MyGrp[i+1];
			 	//j--; //nicht weiterzählen
			 }
		else j++;//zahl = weiterzählen dass i==j
	}
	//-> Bei Tyco Regel zu definieren mit BMZ-Nummer!!!
#endif

  printDbgLevel(DebugExternIfInfo, "ESPA046 pg_ESPA_add  ",sz_Grp);
	CheckRegel(cMsgType,sz_MyGrp);

}

void EspaTxChar (unsigned char c) {
  CommTxChar(COM_ESPA, c);              // zum ESPA Geraet
}

void EspaTxArr(uint8_t myArr[], uint16_t myLen) {
	CommTxArr(COM_ESPA, (uint8_t *) myArr, myLen);
}


void ESPA_Get_Master() {
	const uint8_t arENQ[5] = {0x31,0x05,0x32,0x05,'\0'};
	EspaTxArr((uint8_t *) arENQ, 4);
}

void ESPA_Heartbeat()						//DM110824 Heartbeat is polling
{
	const uint8_t arENQ[3] = {0x32,0x05,'\0'};
	//CommTxString(COM1, "\t ESPA_Heartbeat");//  // Erzeugt in Syscon Debug DBG TIMEOUT >	 ESPA_Heartbeat<
																								 //	Das liegt daran, dass die Ausgabe nicht mit einem CRLF abgeschlossen wird
	EspaTxArr((uint8_t *) arENQ, 2);
}

void ZeichenTausch(char* MsgText)
{
	int i;
	unsigned char* Stausch;

		Stausch=(unsigned char *)MsgText;
//		for(i=0;i<60;i++)
		for(i=0;i<strlen(MsgText);i++)
			{
				switch(*Stausch)
					{

						case 'Ä'	:	*Stausch=0x5B; break;						// 0xC4 ==> Ä
						case 0x8E	:	*Stausch=0x5B; break;						// 0x8E ==> Ä ASCII

						case 'Ö'	:	*Stausch=0x5C; break;						// 0xD6 ==> Ö
						case 0x99	:	*Stausch=0x5C; break;						// 0x99 ==> Ö ASCII

						case 'Ü'	:	*Stausch=0x5D; break;						// 0xDC ==> Ü
						case 0x9A	:	*Stausch=0x5D; break;						// 0x9A ==> Ü ASCII

						case 0xE4	:	*Stausch=0x7B; break;						// 0xE4 ==> ä
						case 0x84	:	*Stausch=0x7B; break;						// 0x84 ==> ä ASCII

						case 0xF6	:	*Stausch=0x7C; break;						// 0xF6 ==> ö
						case 0x94	:	*Stausch=0x7C; break;						// 0xF6 ==> ö ASCII

						case 0xFC	:	*Stausch=0x7D; break;						// 0xFC ==> ü
						case 0x81	:	*Stausch=0x7D; break;						// 0xFC ==> ü ASCII

						case 'ß'	:	*Stausch=0x7E; break;						// 0xDF ==> ß
						case 0xE1	:	*Stausch=0x7E; break;						// 0xDF ==> ß ASCII

						default :
							break;
					}
					if ((*Stausch < 32) || (*Stausch > 127))
						*Stausch=0x20;
				Stausch++;
			}
}

																		// Main Character Table GSM 03.38 Alphabet  7 bit characterset
void TranslateGSM(char* MsgText)		// DM100518 Problem mit GSM Zeichensatz
{							
	int i;
	unsigned char* Stausch;

		Stausch=(unsigned char *)MsgText;
//		for(i=0;i<60;i++)
		for(i=0;i<strlen(MsgText);i++)
			{
				switch(*Stausch)
					{

						case 0x5B	:
							*Stausch=0x3C;		// 3CH ==> 91  ==> <    [ ==> <
							break;
						case 0x5D	:
							*Stausch=0x3E;		// 3EH ==> 93  ==> <    ] ==> >
							break;
						case 0x7B	:
							*Stausch=0x28;		// 28H ==> 40  ==> (    { ==> (
							break;
						case 0x7C	:
							*Stausch=0x2F;		// 2FH ==> 47  ==> (    | ==> /
							break;
						case 0x7D	:
							*Stausch=0x29;		// 29H ==> 41  ==> (    } ==> )
							break;

						case 0xC4	:
						case 0x8E	:
							*Stausch=0x5B;		// 5BH ==> 91  ==> Ä
							break;
						case 0xD6	:
						case 0x99	:
							*Stausch=0x5C;		// 5CH ==> 92  ==> Ö
							break;
						case 0xDC	:
						case 0x9A	:
							*Stausch=0x5E;		// 5EH ==> 94	 ==> Ü
							break;
						case 0xE4	:
						case 0x84	:
							*Stausch=0x7B;  	// 7BH ==> 123 ==> ä
							break;
						case 0xF6	:
						case 0x94	:
							*Stausch=0x7C;	 	// 7CH ==> 124 ==> ö
							break;
						case 0xFC	:
						case 0x81	:
							*Stausch=0x7E;	 	// 7EH ==> 126 ==> ü
							break;
						case 0xDF	:
						case 0xE1	:
							*Stausch=0x1E;	 	// 1EH ==> 30  ==> ß
							break;
						default :
							if ((*Stausch < 0x20) || (*Stausch > 0x7F))
								*Stausch=0x20;	 	// Unbekanntes Zeichen durch Blank ersetzen
							break;
					}
				Stausch++;
			}
}

void GetText(char* MsgText, unsigned char MsgNr2)
{
	int pg_DataLenght;

	cESPAModus = SET_ALARM;

	GetRegelNr(MsgNr2);									// DM091109 Anfang

	if (actEspaItem != NULL) 	{
		cESPAModus = actEspaItem->cModus;
		memset(MsgText,0,pg_DataMax);		//DM140804 Variable pg_DataMax als define definiert	wegen sizeof

		//printDbgInt("##1 Laenge",pg_DataMax,3);

		if (strlen(Regel.szNewText) > 0)		//DM130929 wegen CALL Type anhand cESPAModus
		{
			strcpy(MsgText,Regel.szNewText);
			return;
		}																		// DM091109 Ende



		pg_DataLenght = 0;	// Header Texte werden hier eingefuegt

		if (ESPA->cProtDef & 0x80)
		{
	 		switch(cESPAModus) //DM160912 Renumber of HeaderArr alarm 0 new 2
			{
				case SET_ALARM :
				case SET_VORALARM :
												strcat(MsgText,ESPA->HeaderArr[0].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[0].szHead); //DM221009 Laenge Headertext falsch gesetzt
												break;
				case SET_STOERUNG:
				case SET_SYSTEMSTOERUNG :
				case SET_FATSTOERUNG:
//				case SET_TECHALARM :
												strcat(MsgText,ESPA->HeaderArr[1].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[1].szHead);
												break;
				case SET_ABSCHALTUNG:
		 		case SET_SYSTEMABSCHALTUNG:
												strcat(MsgText,ESPA->HeaderArr[2].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[2].szHead);
												break;
				case SET_TECHALARM :
												strcat(MsgText,ESPA->HeaderArr[3].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[3].szHead);
												break;
				case RESET_ALARM :
				case RESET_VORALARM :
												strcat(MsgText,ESPA->HeaderArr[4].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[4].szHead);
												break;
				case RESET_STOERUNG:
				case RESET_SYSTEMSTOERUNG :
				case RESET_FATSTOERUNG :
//				case RESET_TECHALARM :
												strcat(MsgText,ESPA->HeaderArr[5].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[5].szHead);
												break;
				case RESET_ABSCHALTUNG:
				case RESET_SYSTEMABSCHALTUNG :
												strcat(MsgText,ESPA->HeaderArr[6].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[6].szHead);
												break;
				case RESET_TECHALARM :
												strcat(MsgText,ESPA->HeaderArr[7].szHead);
												pg_DataLenght = pg_DataLenght + strlen(ESPA->HeaderArr[7].szHead);
												break;
				case RESET_MSGALL :
												strcat(MsgText,"RUHE ");
												pg_DataLenght = pg_DataLenght + 5;
												break;
			}
		}
//printDbg("DBG7800 ESPA MsgText",MsgText);
//printDbgHex("DBG7800 ESPA Textlength",pg_DataLenght);
		memcpy(&MsgText[pg_DataLenght],actEspaItem->szText1,20); pg_DataLenght = pg_DataLenght + 20;   //DM140731 Auskommentieren wenn nur Text2 uebermittelt werden soll
		memcpy(&MsgText[pg_DataLenght],actEspaItem->szText2,20); pg_DataLenght = pg_DataLenght + 20;
		memcpy(&MsgText[pg_DataLenght],actEspaItem->szText3,20); pg_DataLenght = pg_DataLenght + 20;		//DM140731 Auskommentieren wenn nur Text2 uebermittelt werden soll

		//printDbg("##4 ESPA Text    ",MsgText);  //DM140804  DEBUG muss wieder wegp

		trim(MsgText);
		if (ESPA_Geraet == GeraetGSM)
			TranslateGSM(MsgText);
		else
			ZeichenTausch(MsgText);			//# CHK 10.04.2008
	}
}
/*
void pg_debug() {
	if (ESPA_Msg_Head != ESPA_Msg_Tail)
	{
		printDbgInt("ESPA001 Tail ",ESPA_Msg_Tail,3);
		printDbg(   "Pager 	   ",ESPA_Data_Arr[ESPA_Msg_Tail].ESPA_Nr);
		printDbgInt("Msg Nr2   ",ESPA_Data_Arr[ESPA_Msg_Tail].MsgNr2,3);
	}
}
*/
//------------------------------------------------
void pg_send(char* pg_Nr, unsigned char MsgNr2) { // Nachricht auf Pager ausgeben
	int  pg_DataLenght;
	char pg_Data[pg_DataMax];
	char pg_Text[pg_DataMax];
	char* Pager;

	GetText(pg_Text, MsgNr2);
	Pager = pg_Nr;

	trimr(pg_Text);
	memset(pg_Data,0,sizeof(pg_Data)) ;
	pg_DataLenght = 0;
	pg_Data[pg_DataLenght] = SOH;	pg_DataLenght++;
	pg_Data[pg_DataLenght] = '1';	pg_DataLenght++;
	pg_Data[pg_DataLenght] = STX;	pg_DataLenght++;
	pg_Data[pg_DataLenght] = '1';	pg_DataLenght++;		// ***** Adr 1  Call address
	pg_Data[pg_DataLenght] = US;	pg_DataLenght++;
	strcat(pg_Data,pg_Nr);			pg_DataLenght = pg_DataLenght + strlen(Pager);
	pg_Data[pg_DataLenght] = RS;	pg_DataLenght++;
	pg_Data[pg_DataLenght] = '2';	pg_DataLenght++;		// ***** Adr 2 Display message
	pg_Data[pg_DataLenght] = US;	pg_DataLenght++;

	strcat(pg_Data,pg_Text);	pg_DataLenght = pg_DataLenght + strlen(pg_Text);

	if ((Regel.cBeepCode > 0) && (Regel.cBeepCode <= 9))
	{
		pg_Data[pg_DataLenght] = RS;	pg_DataLenght++;		//
		pg_Data[pg_DataLenght] = '3';	pg_DataLenght++;  	// ***** Beep Coding
		pg_Data[pg_DataLenght] = US;	pg_DataLenght++;
		pg_Data[pg_DataLenght] = 0x30 + Regel.cBeepCode;	pg_DataLenght++;  	// 1 to 9 System dependant
	}

	pg_Data[pg_DataLenght] = RS;	pg_DataLenght++;		//
	pg_Data[pg_DataLenght] = '4';	pg_DataLenght++;  	// ***** Adr 4 Call type
	pg_Data[pg_DataLenght] = US;	pg_DataLenght++;
//	if (SET_FATSTOERUNG <= cESPAModus)
	if (SET_TECHALARM < cESPAModus)    //DM161025  Falscher CALL Type bei Technischen Alarmen
		pg_Data[pg_DataLenght] = '1';	  								// Reset (Cancel) call
	else
		pg_Data[pg_DataLenght] = '3';	 									// Standard call
	pg_DataLenght++;

	pg_Data[pg_DataLenght] = RS;	pg_DataLenght++;		//
	pg_Data[pg_DataLenght] = '5';	pg_DataLenght++;  	// ***** Adr 5 Number of transm.
	pg_Data[pg_DataLenght] = US;	pg_DataLenght++;
	pg_Data[pg_DataLenght] = '1';	pg_DataLenght++;  	// one transmission

	pg_Data[pg_DataLenght] = RS;	pg_DataLenght++;		// DM080910
	pg_Data[pg_DataLenght] = '6';	pg_DataLenght++;  	// ***** Adr 6 Priority
	pg_Data[pg_DataLenght] = US;	pg_DataLenght++;
	if (SET_ALARM == cESPAModus)
		pg_Data[pg_DataLenght] = '1';									  // Alarm (Emergency)
	else
		pg_Data[pg_DataLenght] = '3';	  								// Normal
	pg_DataLenght++;

	pg_Data[pg_DataLenght] = ETX;	pg_DataLenght++;
	pg_Data[pg_DataLenght] = get_XOR_Checksum((unsigned char *)&pg_Data[1]);	pg_DataLenght++;

	EspaTxArr((uint8_t *) pg_Data, pg_DataLenght);
}

void ser_ESPA_auswerten()
{
//	unsigned char c0=0;
	unsigned char z1;

//	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_7_handle, &c7, 1)) {
  if (SCI_SUCCESS == R_SCI_Receive(ESPA_Com_handle, &z1, 1)) {
//		z1 = c7;

 		if ((z1 == CAN) && (EspaMonitorTstActive == true))	{		//DM210629 Cancel von ESPA Simulation
 			InitPagerInterface();																	//   Kein ESPA Befehl sondern nur ESPA_Monitor
 			R_SCI_Close(SCI_CH_1_handle);			//DM261105 Schnittstelle freigeben bevor sie mit anderen Parametern neu geoeffnet wird
 			InitCom(COM_SYSCON, br19200, paNone, db8, sb1);
 			EspaMonitorTstActive = false;
 			KillTimer(&m_TimerEspaMonitor);
 		}

 		if (z1 == ENQ)	{		//DM140627 ENQ von Gegenstelle empfangen
				EPC_MASTER = 4;		// FAT ist Slave und bereit Daten zu empfangen
		}
		if (LastChar == ETX) {
				EPC_MASTER = 6;		// FAT ist Slave und und hat Telegramm empfangen
		}
		LastChar = z1;

		if (z1 == ACK) {
			if (EPC_MASTER == 2) {
					EPC_Block = 2;   // Block ist OK
			}

	 		if (EPC_MASTER == 1) {
					EPC_MASTER = 2;		// FAT ist Master
			}
		}

 		if (z1 == NAK)	{
			EPC_MASTER = 0;
			EPC_Block = 0;   // Block ist NICHT OK
		}
		if (z1 == EOT) {
//printDbg("Recv ","EOT");
			EspaMonitorTimeTick = 0;
			ESPA_Stoerung = 0;
			EspaInterface = t_IfRunning;
			EPC_MASTER = 0;
			EPC_Block = 0;   // Schnittstelle freigabe
		}
	}
}

void SetESPAStoerung() {
	struct MELDUNG ActMsg;
  #ifdef LED_ESPA
		SetLed(LED_ESPA,tLED_ON);
	#endif
	EspaInterface = t_IfError;
	EspaInError = 1;
	InitMsg(&ActMsg);
	ActMsg.cModus = SET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,(char *)s_gruppe_stoerung_espa);
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, enFATSTOERUNG));
  strcpy(ActMsg.szText2 ,(char *)s_espa_schnittstelle_21[currentLanguage]);
	MsgAdd(ActMsg, sSrcDevice);
// #endif
	SetByte(&RelErrStatus, RelErrESPA, ON);		// Error BIT fuer ESPA Stoerung setzen

	SysEvent2Flash("ERR003 ESPA-Störung");
}

void ClearESPAStoerung() {
	struct MELDUNG ActMsg;
  #ifdef LED_ESPA
		SetLed(LED_ESPA,tBLINK);
	#endif
	EspaInterface = t_IfRunning;
	EspaInError = 0;
	InitMsg(&ActMsg);
	ActMsg.cModus = RESET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,(char *)s_gruppe_stoerung_espa);
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, enFATSTOERUNG));
  strcpy(ActMsg.szText2 ,(char *)s_espa_schnittstelle_21[currentLanguage]);
  MsgDelete(ActMsg, sSrcDevice);
// #endif
	SetByte(&RelErrStatus, RelErrESPA, OFF);		// Error BIT fuer ESPA Stoerung setzen

	SysEvent2Flash("INF002 Keine ESPA-Störung");
}

void pg_ProcessESPA()	{			// Nachricht auf Pager ausgeben

	ser_ESPA_auswerten();
																//DM140627 Anfang
	if (EPC_MASTER == 4) {				// FAT ist Slave und bereit Daten zu empfangen

		EspaTxChar(ACK);	  // acknowledge senden
		EPC_MASTER = 5;
		return;
	}

	if (EPC_MASTER == 6) {				// FAT ist Slave und und hat Telegramm empfangen
		EspaTxChar(ACK);	  // acknowledge senden
		EPC_MASTER = 0;
		return;
	}
																//DM140627 Ende

	if (ESPA_Msg_Head != ESPA_Msg_Tail)		// Nachricht in Warteschlange
	{
		//CommTxString(COM1, "\t pg_ProcessESPA() Msg in Warteschlange");//
//printDbg("##4","");
		if (EPC_MASTER == 0)
		{
			ESPA_TimeTick = 0;      // ESPA Zeitzähler auf 0 setzen
			ESPA_HearbeatActive = false;
			ESPA_Get_Master();
			EPC_MASTER = 1;			// Warten auf Master
		}

		if ((EPC_MASTER == 2) && (EPC_Block == 0)) // Ist Master und sendet Block
		{
			EPC_Block = 1;
//			pg_send(ESPA_Data_Arr[ESPA_Msg_Tail].ESPA_Nr, ESPA_Data_Arr[ESPA_Msg_Tail].ESPA_Text);

//printDbgInt("ESPA Tail",ESPA_Msg_Tail,3);
			pg_send(ESPA_Data_Arr[ESPA_Msg_Tail].ESPA_Nr, ESPA_Data_Arr[ESPA_Msg_Tail].MsgNr2);
			TransErr = TransErr + 1;
		}

		if ((EPC_Block == 2) ||	(TransErr > 2))	{	// Naechstes Telegramm
			TransErr = 0;     											// ACK Empfangen
			EPC_Block = 0;
			if (ESPA_Msg_Tail < ESPA_Msg_Max -1) {
				ESPA_Msg_Tail++;
			} else {
    		ESPA_Msg_Tail = 0;
			}
		}
	} else {
		if (ESPA_TimeTick > 20)	{	// 20 * 0,5 Sek ==> 10 Sewkunden
			HistoryReset();
			ESPA_TimeTick = 0;
			EPC_MASTER = 1;			// Warten auf Master
			ESPA_HearbeatActive = true;
			ESPA_Heartbeat();		// DM110824 neue Heartbeat Funktion
		}

		if (EPC_MASTER == 2) {
			ESPA_Stoerung = 0;
			EPC_MASTER = 0;

	    ESPA_Stoer_delay = 0;       // Delay löschen nach erfolgreicher Übertragung
			EspaTxChar(EOT);	          // Schnittstelle freigeben
		}
	}

	if ((ESPA_TimeTick > 10) && (EPC_MASTER != 0))
	{
		//ESPA_TimeTick = 0;				// Timer auf 0; CR 111025 ENQ in 10s Abstand statt 15
		EPC_MASTER = 0;					// Reset fuer neuen ENQ
		EPC_Block = 0;
		if (ESPA_Stoer_delay > 2) {
 			SetESPAStoerung();
			ESPA_Stoer_delay = 0;
		} else {
			ESPA_Stoer_delay++;
		}
		ESPA_Stoerung = 1;
    //CR 111025 speziell wega Ackermann -> Senden komplett abbrechen
		EspaTxChar(EOT);	          // Schnittstelle freigeben
	}
	else if ((ESPA_Stoerung == 0) && (EspaInError == 1))
	{
 		ESPA_Stoerung = 2;
		ClearESPAStoerung();
	}
}
//------------------------------------------------ 
void SetGSMStoerung(unsigned char ErrorCode)//TODO
{
}

void ClearGSMStoerung()//TODO
{
}

void ser_GSM_auswerten()//TODO
{                          
}

void GSM_CMD(char* G_CMD)//TODO
{
}

void pg_ProcessGSM()				// Nachricht auf GSM Modem ausgeben	TODO
{
}

void ProcessPagerInterface()	{	// Nachricht auf Pager ausgeben
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	if (EspaInterface == t_IfNo)				// ESPA ist nicht aktiv
			return;

	if (ESPA_Msg_Head == ESPA_Msg_Tail)		//DM130125 Wenn keine Nachricht in Warteschlange
	{
		if (DeleteAfterSend) {
			printDbgLevel(DebugExternIfInfo, "ESPA080 DeleteAfterSend ",actEspaItem->szGruppe);
			SetByte(&actEspaItem->extStatus, extMsgIsInProcess, OFF);
			SetByte(&actEspaItem->extStatus, extMsgReady2Delete, ON);
			DeleteAfterSend = false;
			return;
//			DeleteFromList(actEspaItem,&FirstMessage,&LastMessage);
		}
		DeleteAfterSend = false;
		actEspaItem = NULL;
		actEspaItem = SuchEspaMsg(FirstMessage);
		if (actEspaItem != NULL) {    // DM230120 Nur wenn neue Meldung gefunden
			printDbgLevel(DebugExternIfInfo, "ESPA082 Neue Meldung gefunden ",actEspaItem->szGruppe);
			if (actEspaItem->cModus >= RESET_VORALARM)	{
				DeleteAfterSend = true;														//DM250212 TODO
			}
		} else {
			actEspaItem = SuchEspaMsg2Delete(FirstMessage);
			if (actEspaItem != NULL) {    // DM250625 Es ist eine Loeschmeldung, die aber nicht ueber ESPA gesendet werden soll
//				if ((tstcnt % 10000 == 0)) { 	printDbg("ESPA082 *******  Meldung loeschen da ESPA sie nicht senden soll  ",actEspaItem->szGruppe); 	}
				SetByte(&actEspaItem->extStatus, extMsgIsInProcess, OFF);
				SetByte(&actEspaItem->extStatus, extMsgReady2Delete, ON);
			}

		}
		if (actEspaItem != NULL) {
			pg_ESPA_add(actEspaItem->cModus,actEspaItem->szGruppe);
		}
	}

	if (ESPA_Geraet == GeraetGSM)	{
		pg_ProcessGSM();
	} else {
		pg_ProcessESPA();
	}
}

void ClearEspaDaten() {   // Speicherbereich Espa 00103000 mit 0xFF fuellen
	uint8_t myLen = 128;
	uint8_t i = 0;
	uint8_t tmpBuf[128];
	uint32_t tmpAdr = 0;
	memset(&tmpBuf[0], 0xFF, myLen);

	for(i=0; i<32; i++) {
		tmpAdr = START_selfEspa + (myLen * i);
		flash128Byte(tmpAdr, tmpBuf);	}

}

void InitPagerIf() 				// Pruefen ob ESPA Interface aktiv ist und gegebenenfals starten
{
	baud_t br;
	TParity pa;
	TDataBits db;
	TStopBits sb;
	unsigned long i;

	ESPA = (struct s_ESPA*)(START_ESPA);
	ESPAIDX = (struct s_IdxArr*) (START_ESPAIDX);
	EspaInterface = t_IfNo;
	if (sysconpro_config.ExternesProtokollESPA() || sysconpro_config.ExternesProtokollSMS()) {  //ESPA oder SMS in Konfig aktiv
		if (strlen(ESPA->sz_EspaId) != 6) {
			EspaInterface = t_IfConfError;
			//CommTxString(COM1, "\t InitPagerIf ESPA nicht konfig1");//
			printDbgLevel(DebugError, "ERR1004 ESPA ", "ESPA nicht konfiguriert");
			return;
		}
		if (pos(ESPA->sz_EspaId, "ESPA") != 0 ) {
			EspaInterface = t_IfConfError;
			printDbgLevel(DebugError, "ERR1005 ESPA ", "ESPA nicht konfiguriert");
			//CommTxString(COM1, "\t InitPagerIf ESPA nicht konfig2");//
			return;
		}
	} else {			//ESPA nicht Aktiv
		printDbgLevel(DebugError, "ERR4001 ESPA Interface ", "Nicht Aktiv");

		if ((ESPA->sz_EspaId[0] != 0xFF) || (ESPA->sz_EspaId[1] != 0xFF)) {
			printDbgLevel(DebugError, "ERR4002 ESPA Daten im ESPA Speicher werden geloescht ", "ACHTUNG ACHTUNG");
			printDbgLevel(DebugError, "ERR4003 ESPA Interface ", "Daten nicht leer");
			//CommTxString(COM1, "\t InitPagerIf ESPA Daten leer");//
			ClearEspaDaten();
		}
		return;
	}

#ifdef RTraceSM4Activ
	printDbgLevel(DebugError, "WRN4008 ***** ACHTUNG","UGISBusTRACE ist Activ ");
	printDbgLevel(DebugError, "WRN4009 ACHTUNG","ESPA nicht Activ  ");
	return;
#endif
#ifdef RTraceSM3Activ
	printDbgLevel(DebugError, "WRN4008 ***** ACHTUNG","BMZ UGISBusTRACE ist Activ ");
	printDbgLevel(DebugError, "WRN4009 ACHTUNG","ESPA nicht Activ  ");
	return;
#endif
	//CommTxString(COM1, "\t InitPagerIf ESPA start");//
	printDbgLevel(DebugError, "ESPA001     ","Start");
	printDbgLevel(DebugError, "ESPA Version", ESPA_VERSION);

#ifdef LED_ESPA									// DM091012
	SetLed(LED_ESPA,tBLINK);				//##CHK ESPA Diagnose blink
	printDbgLevel(DebugError, "LED_ESPA","tBLINK");
#endif
	printDbgLevelInt(DebugError, "AnzRegeln   ",ESPA->RegelAnz,3);
	printDbgLevelInt(DebugError, "AnzGruppen  ",ESPA->GruppenAnz,3);
	printDbgLevelInt(DebugError, "AnzPager    ",ESPA->PagerAnz,3);

//	br = (baud_t)  ESPA->eBaudRate;
	switch(ESPA->eBaudRate) {
		case 0 : br = br600;  break;
		case 1 : br = br1200;  break;
		case 2 : br = br2400;  break;
		case 3 : br = br4800;  break;
		case 4 : br = br9600;  break;
		case 5 : br = br19200; break;
		case 6 : br = br38400; break;
		case 7 : br = br56000; break;
	}
	printDbgLevelInt(DebugError, "Baudrate    ", br, 6);

	switch(ESPA->eParity) {
		case 0 : pa = paNone; printDbgLevel(DebugError, "Parity      ", "paNone"); break;
		case 1 : pa = paEven; printDbgLevel(DebugError, "Parity      ", "paEven"); break;
		case 2 : pa = paOdd;  printDbgLevel(DebugError, "Parity      ", "paOdd");  break;
	}
	switch(ESPA->eDataBits) {
		case 0 : db = db7; printDbgLevel(DebugError, "Databits    ", "db7"); break;
		case 1 : db = db8; printDbgLevel(DebugError, "Databits    ", "db8"); break;
	}
	switch(ESPA->eStopbits) {
		case 0 : sb = sb1; printDbgLevel(DebugError, "Stoppbits   ", "sb1"); break;
		case 1 : sb = sb2; printDbgLevel(DebugError, "Stoppbits   ", "sb2"); break;
	}

	if (0xFFFF == br)	{
		printDbgLevel(DebugError, "FEHLER   ","ESPA Daten sind nicht versorgt");
		printDbgLevel(DebugError, "Parameter","19200 8-N-1");
		br = br19200;
		pa = paNone;
		db = db8;
		sb = sb1;
	}

	//return; //DM231208 Temporaer

	ESPA_Geraet = GeraetESPA;
	if (sysconpro_config.ExternesProtokollSMS())
		ESPA_Geraet = GeraetGSM;

	EPC_MASTER = 0;
	EPC_Block = 0;
	ESPA_TimeTick = 0;
	GSM_TimeTick = 0;
	TransErr = 0;
	KillTimer(&m_Timer_ESPA);   										// DM210820 Wenn Timer aktiv dann stoppen
  m_Timer_ESPA = SetTimer(500, OnTimerESPA);  	// 0,5 Sekunde
/*
	printDbgInt("Baudrate ",br, 6);
	printDbgInt("Parity ",pa, 6);
	printDbgInt("db ",db, 6);
	printDbgInt("sb ",sb, 6);
*/
	for(i=0;i<100000;i++);//delay_ms ###
	InitCom(COM_ESPA,br,pa,db,sb);

	EspaInterface = t_IfYes;
	ESPA_Stoer_delay = 0;

	if (COM_ESPA == COM0) {								// DM210614 Verschieden Schnittstellen fuer ESPA
		ESPA_Com_handle = SCI_CH_0_handle;  // COM0 BMZ Schnittstelle nur SM4 ohne BMZ wegen Galvanischer Trennung
		printDbgLevel(DebugError, "ESPA COM    ","COM0");
		switch(ESPA->eHwPort) {			//DM210311 Ausgabe Hardware Schnittstelle zur ESPA Anlage
				case 0 : printDbgLevel(DebugError, "DBG4404 ESPA Schnittstelle ","RS232"); 							SetCom0_RS232(); 		break; // COM0 ==> BMZ Schnittstelle aktivieren
				case 1 : printDbgLevel(DebugError, "DBG4405 ESPA Schnittstelle ","RS485 Halb Duplex");		SetCom0_RS485HD(); 	break; // COM0 ==> 485 voll duplex //SH200630 HD
				case 2 : printDbgLevel(DebugError, "DBG4406 ESPA Schnittstelle ","RS422 Voll Duplex"); 	SetCom0_RS485VD();	break; // COM0 ==> 485 halb duplex	//SH200630 VD
				default : printDbgLevelInt(DebugError, "DBG4407 ERROR Schnittstelle ",ESPA->eHwPort,3); 											break;
		}

	} else if (COM_ESPA == COM1) {
		ESPA_Com_handle = SCI_CH_1_handle;  // COM1 SysconPro Schnittstelle
		printDbgLevel(DebugError, "ESPA COM    ","COM1");
	} else {
		ESPA_Com_handle = SCI_CH_7_handle;  // COM7 Schnittstelle Standard
		printDbgLevel(DebugError, "ESPA COM    ","COM7");
	}

/*
	if (ESPA_Geraet != GeraetGSM)
			ESPA_Get_Master();
			*/
}

void InitPagerInterface()
{
	ESPA = (struct s_ESPA*)(START_ESPA);
//	printDbgInt("ESPA ePort x****  ",ESPA->ePort,2);
	switch(ESPA->ePort) {
		case 0  : COM_ESPA = COM0; break;
		default : COM_ESPA = COM7;
	}
	//CommTxString(COM1, "\tInitEspa com:");CommTxChar(COM1, ESPA->ePort);//
	InitPagerIf();
}

void onEspaMonitorTimer(void) {
	EspaMonitorTimeTick++;
	if (EspaMonitorTimeTick > 60) {     // 1 Minute kein EOT empfangen, Rücksprung auf reale ESPA Schnittstelle
		InitPagerInterface();
		R_SCI_Close(SCI_CH_1_handle);    //DM261105 Schnittstelle freigeben bevor sie mit anderen Parametern neu geoeffnet wird
		InitCom(COM_SYSCON, br19200, paNone, db8, sb1);
		EspaMonitorTstActive = false;
		KillTimer(&m_TimerEspaMonitor);
	}
}

void InitPagerSimulation() {
	ESPA = (struct s_ESPA*)(START_ESPA);
	COM_ESPA = COM_DBG;  // COM1 ==> SysconPro Schnittstelle
	EspaMonitorTstActive = true;
	m_TimerEspaMonitor = SetTimer(1000, onEspaMonitorTimer); // 1 Sekunden
	EspaMonitorTimeTick = 0;
	R_SCI_Close(SCI_CH_1_handle);			//DM261105 Schnittstelle freigeben bevor sie mit anderen Parametern neu geoeffnet wird
	InitPagerIf();
}
