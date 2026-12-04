/**************************************************************************
*                                                                   			*
*  FILE        : UGISbus.c                                           			*
*  DATE        : Thu, Nov 15, 2007                                  			*
*  DESCRIPTION : Redundant Bus Routinen                             			*
*  CPU TYPE    : H8S/2368F                                          			*
*  Created		  : Dieter Meyer                                       			*
*  Rev.        : 1.0                                      			 		 			*
*  Copyright 2007 SCHRANER GmbH                                     			*
*                                                                   			*
*  20.10.08 Rev. 1.2  MaxDevice in Schleife muss maxdevice-1 sein   			*
*  25.10.08 Rev. 1.3  Problem mit 14 SM3 Modulen                    			*
*  29.03.09 Rev. 1.4  Adr_Chk BUS auf gleiche Adresse pruefen       			*
*  29.03.09 Rev. 1.4  FBF Datenaustausch ueberarbeitet              			*
*  31.03.09 Rev. 1.5  ##DM_SIT                                      			*
*  17.04.09 Rev. 1.6  RelErrStatus                                  			*
*  18.04.09 Frueher REDSM3.C in Share_SM3_SIT                     	 			*
*  27.04.09 Waehrend Adr_Check wurden Daten ausgewertet, 					 				*
*					 dadurch asyncrones senden und kaputte Telegramme        				*
*  090730   Zwei Fehler behoben                                     			*
*  090812   Rev. 1.7  Synchronisationsproblem wenn ein Kanal gestoer			*
*  090812   Rev. 1.7  Initialisierung auf beiden Kanaele anfordern  			*
*  090812   Rev. 1.7  REDBUS Stoerungen in den Meldungsspeicher     			*
*  DM091018 Zuruecksetzen über RedBus (Syscon)											 			*
*	DM091104 Damit Slave FBF Status senden kann											 				*
*	DM091111 SM3 ESPA Slave eingefuegt															 				*
*	DM091119 Fuer wiederholung FBF CMD															 				*
*	DM091119 Init ESPA																						   				*
*	DM100608 Keine Redundanz 																				 				*
*	DM100608 BIT fuer Einkanal Betrieb ueber Bus schicken						 				*
*	DM100721  Die ersten 5 Sek nichts schicken										   				*
*  DM100722 TargetAddresses global verfuebar machen			  				 				*
*	DM120703 Wenn Slave SM3 mehr als 1 Meldung verarbeitet									*
*	DM130929 ESPA Ruhemeldungen wurden mehrfach ausgeloes UNIT_EXTERN				*
*  DM140424 korrektur &Hilf 																				 			*
*                                                                   			*
*  SH170522 FBF-D auch als Master (InitRedFBF_D() hinzu + InitRedBus() geaendert  *
*  SH170810 AuswertData() hinzu ifdef UNIT_EXTERN und SMARTRYX 		 				*
* 					 Webacc Slave mit IO-Master an Flex auch Meldungsupdate  			*
*  SH171116 initRedbus() Kommentare hinzu, InitFBF-D() ueberarbeitet 			*
*  DM230120 Reboot auch ueber den REDBUS														 			*
*  DM230125 Befehlsausfuehrung via REDBUS													 				*
*  DM230807 BMZ_AlarmCounter im REDBUS verteilen										 			*
*  DM230831  Wenn Geraet eigenen Ruhetext hat diesen verwenden      			*
*  DM230905 Richtige Anzeige auch bei Geraetenummern groesser 9     			*
*  DM250708 Logik ueberarbeitet  Antwort auf empfangenes Telegramm	 			*
*  SH260529 umbennannt Funktionen/Variablen: RedBus->UGISBus        			*
*  DM260617 Nur wenn beide Bits gesetzt sind												 			*
*  DM260804 Master sendet nach Neustart jetzt auch ein cmdInit in den Bus allerdings im Heartbeat *
*  SH260807 Meldungen/LEDs im UGIS versenden - Verhalten bei RESET eines Tln *
* DM260826 Ein Slave hat keine Meldungen die er übertragen kann    			*
* SH260928 InitRequest() zusammengefasst #ifndef FAT6... 								*
* DM261001 UGIS-Bus Optimierung der Datenuebertragung wenn Kanal A oder B gestoert ist
* DM261009 Nach UGIS-Bus Stoerung ==> Daten neu anfordern mit IntReq
* DM261014 Nur wenn 4 ACK aus dem UGIS-Bus empfangen geht es weiter
* DM261015 Neue Logik Beim Start Ruhemeldung ueber den UGIS-Bus schicken
* DM261021 Logik verbessert
* SH261102 BMZr=aus in StateFbfLed[] erst wenn Timer abgelaufen(laeuft nun auch in SM4-RM)
***************************************************************************/

/*Broadcastmeldungen: ans erste und letzte Geraet gesendet:
 *  								Bit2Long(&TargetAddresses, AdrFirst, ON);  //DM231101 Erste Adresse
 *               		Bit2Long(&TargetAddresses, AdrLast, ON);   // Letzte Adresse
 *
 *
 */

#include <string.h>
#include <stdio.h>
#include <UGISbus.h>

#include "init.h"

//device_hw
#include "hardware.h"
#include "seriell.h"

//shared
#include "meldungen.h"		// StoreRuhetext
#include "rtc.h"
#include "timer.h"
#include "utils.h"//enum OFF, ON
#include "syscon.h"
#include "meldungen.h"
#include "anzeige.h"
#include "moduldata.h"
#include "strings.h"
#include "rtc.h"
#ifndef deviceFAT6 //SH231220 LEDs widerholen
	#include "frontend.h"
#endif
#include "fbf.h"//SH231220 Tasten nachsenden
#include "measurements/input_voltage.h"

// um zu setzen, dass ein Ausgang ausgeschaltet werden soll
// #include "measurements/output_current.h" // Weiter Unten nur im SM4 Bereich

#ifdef deviceFAT6 //SH200430 hinzu

struct Drahtbruch_Channel_Settings {
	char channel_num;
	bool shutdown;
};
struct Drahtbruch_Channel_Settings drahtbruch_channel_settings = { 1, false };

#define LED_Stoer_All   LED_DIAG4		// Stoerung Kanal A + B oder FAT
#define LED_Stoer_UGIS1  LED_DIAG5		// Stoerung Kanal A
#define LED_Stoer_UGIS2  LED_DIAG6		// Stoerung Kanal B
#else
#include "measurements/output_current.h"
//#define LED_Stoer_All   LED_BETRIEB_GE		// Stoerung Kanal A + B oder FAT	//SH240118 raus
#define LED_Stoer_UGIS1  LED_DIAG_UGIS1	  // Stoerung Kanal A
#define LED_Stoer_UGIS2  LED_DIAG_UGIS2		// Stoerung Kanal B
#endif

#define SlaveTransRepMax 7

uint16_t drahtbruch_ugis_timeout = 0xFFFF;
uint8_t StartUpCount = 0;		//DM261014 Datenverkehr erst, wenn einige Heartbeats laufen

//																	   Master Slave
//	STX	 Len	Frame Token	Quelle Ziel  M/S   Stat  Data1 Data2 Data3 Data4 ETX 	 BCC
//	0		 1		2			3		  4			 5		 6		 7		 8		 9     10		 11		 12	 	 13
//unsigned char D_Status[14] = { 0x02, 0x0C, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x20 };
unsigned char SendArr[255];
int SendLen;

//
//	STX	  Len	 Frame Token	Quelle Ziel  M/S   Stat  DATA1 DATA2  DATA3 DATA4  ETX   BCC
//	0		  1		 2			3		  4			 5		 6		 7		 8		 9      10    11		 12		 13
//unsigned char devStatus[14] = { 0x02, 0x0C, 0x20, 0x20, 0x20, 0x20,  0x00, 0x00, 0x00, 0x00,	0x00, 0x00,  0x03, 0x20 };

//ugisCmd_t redCmd;
ugisCmd_t ugisCmd2Send;			//  DM231016 Only Local contains current CMD for the UGIS bus
ugisCmd_t ugisCmdAnswer;		// Antwort auf ein UGISBus Telegramm
ugisCmd_t ugisReturnCmd;		// sendDeviceData()  Slave sendet statt eines ACK ein Kommando zurueck

ugisCmd_t ugisCmd2SendArr[Cmd2SendArrMax];
uint8_t ugisCmd2SendHead = 0;
uint8_t ugisCmd2SendTail;
ugisCmd_t *pugisCmd2Send;     	// Zeiger auf das zu sendende Kommando

#define MsgSendMaxCount 10
uint8_t MsgSendCount;					//DM231031 Spaetestens nach 10 Telegrammen einen HB senden

unsigned char UGISBusActiv = 0;   	// JP15 BMZ oder UGISBus
unsigned char t_TimerCnt = 0;  // 100 ms Zaehler;
unsigned char FrameNr = 0;  // FrameNummer ==> Telegramm ID
unsigned char ActFrameNr = 0;
unsigned char FrameOK = true;
unsigned char FrameCount = 0;
unsigned char AktHeartbeat = 2;
unsigned char SlaveTransErrCount = 0;
unsigned char SlaveTransRepCount = 0;
unsigned char SlaveNewData = 0;
unsigned char SlaveFrameNr = 0;
unsigned char FBFMsgProcess = 0;					// DM091119 Fuer wiederholung FBF CMD
uint8_t InitUGISBus_LedBlink=0x03;//SH240129nach Init bis erste HB blinken UGISBus-LEDs

uint32_t KundenTextAdresses = 0;  // InitKundentext Adress BIT Kodierung fuer die Uebertragung der Kundentexte

unsigned char NewMsg2Send = false;
unsigned char CurrentTargetBMZBin = 0;  	// Binaer 1 statt 0x31
//unsigned char CurrentTargetBMZ = 0;
uint32_t TargetAddresses = 0; // BIT Muster für die ZielAdressen max 32 Geraete wird im Init gesetzt
// Jedes Geraet wird durch entsprechendes BIT gekennzeichnet

struct sUGISMsg {
	uint8_t  cToken;					// Was soll gesendet werden
	uint32_t Target;   				// Maximal 32 Zieladressen Geraete Bitweise BIT 0 .. 31
	struct MELDUNG *msgRec; 	// DM170925 Zeiger auf aktuelle Meldung
	char szFbfData[8];				  	// Zusatz Informationen
};

struct sUGISMsg UgisMsgData;
struct sUGISMsg NewUgisMsg;

unsigned char cSingleUGISBusA = false;  	//DM231006  COM4 ==> Kanal A ==> SingleBus Betrieb
																				//					COM5 ==> Kanal B ==> außer Betrieb
uint8_t ComToggle;
uint8_t m_TimerUGISBus = 0;
uint16_t SendDelayCount = 1;
uint8_t StartDelay = 0;

// Nur fuer Test
unsigned char TSTALNUM = 0;
unsigned char TSTSTNUM = 0;
unsigned char TSTABNUM = 0;
unsigned char testCount = 0;

unsigned char Ch1_TimeTick;			// Status UGISBus 1
unsigned char Ch2_TimeTick;			// Status UGISBus 2
unsigned char LastAccess_Tick;	// Sekunden seit der letzten Adressierung
int8_t Adr_StatusPrevious = -1;


uint8_t m_TimerReboot = 0;
uint8_t SendDelayTime = 8;     //  80 ms Delay Time after receiving data before send DM230908

typedef enum {
    RUHE_IDLE = 0,       // Kein Ruheauftrag
    RUHE_REQUESTED,      // Ruheauftrag soll gesendet werden
    RUHE_IN_PROCESS      // Ruhetelegramm gesendet, ACK erwartet
} RuheStatus_t;

RuheStatus_t ExecRuheStatus = RUHE_REQUESTED;  //DM261015 Neue Logik Beim Start Ruhemeldung ueber den UGIS-Bus schicken

// SIT im Slave Betrieb true  beim Start == Initialisierung anfordern
//char cmdInit 					= false;	// 090812
uint8_t  cmdInitA = false;		// true  beim Start == Initialisierung anfordern Kanal A
uint8_t  cmdInitB = false;		// true  beim Start == Initialisierung anfordern Kanal B
uint8_t  cmdInitHBCount = 0;	// Zaehler wird bei jedem HB erhoeht bei 20 wird cmdInit auf true gesetzt
uint8_t  cmdInitDone = false;	// Wenn Master Kundentext kurz nach dem Start sendet ist keine Initialisierung notwendig
uint8_t  ActChanel = UgisCom1;

UgisMsgData_t UgisRxData;  //

uint8_t SM4_DevStatus = T_Master;
uint8_t SM4_DevTyp = T_Master; 			// Adresse 1 ==> Haupt Master
uint8_t SM4_SlaveCh;
uint8_t SM4_SlaveCmd = T_IDLE;
unsigned int SM4_MasterTimeout = 0; // Nach max 20 sec wird Geraet 0 wieder Master
unsigned int SM4_SlaveTimeout = 0; // Nach max 18 sec wird SM4 Slave wieder Slave

unsigned char FatStoerung = 0;      // FAT Stoerung ueber alle FAT
unsigned char SM4_BMZ_StatusA;// Gesamt Status fuer alle SM4 Module BMZ Stoer, Al, St, AB,
unsigned char SM4_BMZ_StatusB;				// Gesamt Status fuer alle SM4 Module BF

#define Adr_Chk_Time 5		  // 5 Sec wird der Bus abgehoert
#define FrameMaxErrCount 4  // DM231031 Bei Fehler maximal 4 Wiederholungen
//die Stati für UGIS-Bus
char AdrChkRunning = true;	//die ersten 5sec =1 -> dann =0
char Adr_Chk_OK = true;			//wenn AdrDoppelt=false
char Adr_Chk_Wait = 0;
//zzgl: InitUGISBus_LedBlink, StartCount

uint8_t UGIS_Stoerung = false;		// DM100309 UGISBus Stoerung Stoerung im UGIS-BUS beide Kanaele
uint8_t UgisBusTimeout  = 3;		// DM261027 Maximal x Sekunden auf Telegramm warten
uint8_t UgisDeviceTimeout  = 10;		// DM231023 Dynamischer Timeout min 10 Sekunden + GeraeteAnzahl * 6 in Sekunden
																// 17:28:52.876  00.113 A  MA 1 > 2, HB        ,  159 0 0 0 0 0 0 0  , , 02 14 8E 49 31 32 20 00 30 00 20 20 9F 00 00 00 00 00 00 00 03 5C , 5C
																// 17:29:04.516  00.113 A  MA 1 > 2, HB        ,  159 0 0 0 0 0 0 0  , , 02 14 BA 49 31 32 20 00 30 00 20 20 9F 00 00 00 00 00 00 00 03 68 , 68
																//	     11.640  2 Slave Geräte
/*
	    12 Sek  2 Geräte
	    24 Sek  4 Geräte
			48 Sek  8 Geräte
			96 Sek  16 Geräte
		 120 Sek	20 Geräte

		 10 + Anzahl * 6    UgisDeviceTimeout
*/

unsigned char StartCount = 0;			// sec nach Start: 0...100
uint8_t ConfigDataGesendet = 0;		// Konfig Daten sind gesendet


unsigned char HB_Ch_Change = true; // Markierung, damit HB auf beiden Kanaelen gesendet wird
//unsigned char FBF_Present = false;  // Geraet besitzt ein FBF Bedienfeld
/*
 struct
 {
 unsigned char Address;	// Adresse des Geraets
 unsigned char Unit;		  // Geraete Typ
 unsigned char State;	  // Geraete Status
 unsigned char StateOld;	// Geraete Status
 unsigned char Ch1_Time;	// Sekunden seit letztem Empfang auf Kanal A
 unsigned char Ch2_Time;	// Sekunden seit letztem Empfang auf Kanal B
 } deviceArr[MaxDeviceAnz];

 */
devData_t deviceArr[MaxDeviceAnz ];
devData_t *myDeviceDataRec = NULL;
int8_t deviceAnz = 0;
int8_t cMyAdr = 0;

//---------------- Definition der beiden UGISBus Schnittstellen
struct {
	sci_hdl_t ComHandle;
	unsigned char ComNr;
	unsigned char TransEn;		// true ==> Schnittstelle darf senden
	unsigned char TimeoutCnt;	// 100ms Zaehler nach 500 ms wird Schnittstelle freigegeben
	unsigned char t_start;
	unsigned char t_cs;
	unsigned char t_dal;
	unsigned char t_dal_sp;
	unsigned char t_dal_z;
	unsigned char ti;
	unsigned char t_ende;
	unsigned char t_Data[257];
} COM_Data[2];

char DataLenght;
unsigned char MessageToSend[257];

int ktmp = 0;


//Funktionsprototypen
#ifdef BMZ_AlterRedBus
	//extern void InitAlterRedbusInfo();//BMZ_AlterRedbus.c
	extern void InitAlterRedbus(void);//BMZ_AlterRedbus.c
	extern void ProcessTyRedBus(void);//if_BMZ_AlterRedbus.c
#endif
	static void InitRequest(uint8_t cDevAdr);   // Adr neu gestartet:  = Update Anforderung

// Syscon Debug  von Meldungen in den UGISBus
void DbgBus(char Cannel, char source, char target, char myToken, char direction)
{

	char hilf[22];
	char szTmp[3];

	if (!isDebugLevel(DebugUGIS))
		return;

	memset(hilf,0,20);
//	strcpy(hilf,"§T CH1 1 -> 2  ");
	strcpy(hilf,"§T CHA ");
	hilf[1] = direction;						// T ==> ich sende;  R ==> ich Empfange
	if (Cannel == UgisCom1)
		hilf[5] = 0x41;			// Kanal 1
	else
		hilf[5] = 0x42;			// Kanal 2

	itoa(source, szTmp, 10);				//DM230905 Richtige Anzeige auch bei Geraetenummern groesser 9
	strcat(hilf,szTmp);
	strcat(hilf," -> ");
	itoa(target, szTmp, 10);
	strcat(hilf,szTmp);
	strcat(hilf," ");

//	hilf[7]  = source;   //Als Buchstabe
//	hilf[12] = target;

	// 	switch(UgisRxData.cToken)
	switch(myToken) {
	case T_INIT			:	strcat(hilf,"Init");	 		break;
	case T_RUHE			:	strcat(hilf,"Ruhe");	 		break;
	case T_ERROR		:	strcat(hilf,"ERROR");	 		break;
	case T_REQUEST	: strcat(hilf,"Request");		break;
	case T_DATA			:	strcat(hilf,"Daten");	 		break;
	case T_BMT			:	strcat(hilf,"BMT");		 		break;
	case T_ACK			:	strcat(hilf,"ACK");		 		break;
	case T_NAK			:	strcat(hilf,"NCK");		 		break;
	case T_HB				:	strcat(hilf,"HB");		 		break;
	case T_RText		:	strcat(hilf,"RText");	 		break;
	case T_FBFCMD		: strcat(hilf,"FBFCMD");
									//TODO strcat element,stst
									break;
	case T_FBFSTAT	:	strcat(hilf,"FBFSTAT");
									//TODO strcat element,stst
									break;
	case T_UPDATE		: strcat(hilf,"Update"); 		break;
	case T_SETTIME	:	strcat(hilf,"RTC Clock");	break;
	case T_COUNTER	:	strcat(hilf,"T_COUNTER");	break;
	case T_REBOOT		:	strcat(hilf,"Reboot");	 	break;
	case T_DEVCMD		:	strcat(hilf,"T_DEVCMD");	break;
	}

	printDbgLevel(DebugUGISInfo, hilf,"");
}

uint8_t GetDeviceErr(uint8_t MsgTyp) {  //DM231005 Erste Stoerung im UGISBUS wird im Display angezeigt  weitere nicht
	uint8_t i;
	for (i = 1; i <= deviceAnz; i++) {
		if (deviceArr[i].State & MsgTyp) 	{
			return i;
		}
	}
	return 0;
}

// Syscon Debug Start  Ausgabe von Fehlermeldungen
void Debug_ErrMsg(uint8_t MsgTyp) {

	char MText[30]; // Bsp.:  "Modul FAT Adresse 21"
	char Temp[5] = "     ";
	uint8_t i;

	for (i = 1; i <= deviceAnz; i++) {
		if (deviceArr[i].State & MsgTyp)   //
		{
			memset(MText, 0, sizeof(MText));
			strcpy(MText, "Modul ");

			switch (deviceArr[i].devModel) {
				case devSM4 :				strcat(MText, "SM4  ");		break;
				case devFAT_FT :		strcat(MText, "FAT  ");		break;
				case devFBF_FT :		strcat(MText, "FBF  ");		break;
				case devFBT_FT : 		strcat(MText, "FBT  ");		break;
				case devFBF_C :			strcat(MText, "FBFC ");		break;
				case devSIT_FT :		strcat(MText, "SIT  ");		break;
				case devWA_FT :			strcat(MText, "YXSB ");		break;
				case devFAT6 :			strcat(MText, "FAT6 ");		break;
				case dev_BMZ :			strcat(MText, "BMZ  ");		break;
				default:						strcat(MText, "???  ");		break;
			}
			strcat(MText, " Adresse ");
			itoa_0(i, Temp, 2);
			strcat(MText, Temp);
			printDbgLevel(DebugError, "STOERUNG       ", MText);
		}
	}
}

// Syscon Debug  von Meldungen in den UGISBus
void DbgRed(struct MELDUNG *DbgMsg) {
	char hilf[2] = " ";

	if (isDebugLevel(DebugMsg2UGIS)) {
		//		printDbg("MSG2RED  ","------------------------");
		printDbgLevel(DebugAlways, "DBG4050 MSG2UGIS ", "§ -----");
		//		printDbgInt("MsgNr    ",DbgMsg->MsgNr,3); //DM170925
		printDbgLevel(DebugAlways, "szGruppe ", DbgMsg->szGruppe);
		printDbgLevel(DebugAlways, "szMelder ", DbgMsg->szMelder);
		hilf[0] = DbgMsg->cModus;
		printDbgLevel(DebugAlways, "cModus   ", hilf);
		printDbgLevel(DebugAlways, "szText1  ", DbgMsg->szText1);
		printDbgLevel(DebugAlways, "szText2  ", DbgMsg->szText2);
		if (strlen(DbgMsg->szText3) > 0) {
			printDbgLevel(DebugAlways, "szText3  ", DbgMsg->szText3);
		}
	}
}

void checkUgisContent() {  //DM260409 Welche Geraete sind im Bus
	uint8_t i;
	uint8_t hasFAT=0;
	uint8_t hasFBF=0;
	uint8_t hasFBT=0;
	uint8_t myContent=0;
	for (i = 1; i <= deviceAnz; i++) //was fuer Geraete im UGIS: ich=deviceArr[cMyAdr]
	{
		switch (deviceArr[i].devModel)
	  {
	    case devFAT_FT: hasFAT = 1; break;
	    case devFBF_FT: hasFBF = 1; break;
	    case devFBT_FT: hasFBT = 1; break;
	    //default: SIT, Webacc, FBF-C
	  }
	}
	if (hasFBT || (hasFAT && hasFBF)) { //FAT und FBF vorhanden
	    myContent = 3;
	} else if (hasFBF) {								// nur FBF vorhanden
	    myContent = 2;
	} else {
	    myContent = 1;									// Standard ein FAT
	}
	if (UgisDeviceContent != myContent) {//im UGIS alle Geraete
		UgisDeviceContent = myContent;
		progData.prgUgisContent = UgisDeviceContent;
		writeprogData();							// Geraetestatus vom UgisBus speichern
	}
}

void initUgisCmdAdr(ugisCmd_t *myUgisCmd, uint32_t myTargets)       	//  Zieladresse BIT weise kodiert
{
	memset(myUgisCmd->szCmdData, 0, sizeof(myUgisCmd->szCmdData));
	myUgisCmd->szCmdDataLen=0;
	myUgisCmd->cmd2Execute = T_IDLE;
	myUgisCmd->cmdSub = T_ConfIDLE;
	myUgisCmd->cmdTarget = myTargets; 		//  Zieladressen Bitweise Kodiert
}

void initUgisCmdSingleAdr(ugisCmd_t *myUgisCmd, int8_t myTarget)			//  Einzelne Zieladresse Gerätenummer
{
  uint32_t myTargets;
	myTargets = 1 << (myTarget-1);
// printDbgLevelHex(DebugAlways, "DBG3003 initRedCmd Device myTargets ", myTargets);
	initUgisCmdAdr(myUgisCmd, myTargets);
}

void add2UgisCmdArr(ugisCmd_t *myUgisCmd)  {   														// new command to recCmd Array
	ugisCmd2SendHead++;
	if (ugisCmd2SendHead > Cmd2SendArrMax-1) 																// Ring buffer
		ugisCmd2SendHead = 0;

//	printDbgHex("INF1000 add2UgisCmdArr ugisCmd2SendHead ",ugisCmd2SendHead);
//	printDbgHex("§ INF1022A add2UgisCmdArr  myTargetDev ", myUgisCmd->cmdTarget);
	memcpy(&ugisCmd2SendArr[ugisCmd2SendHead], myUgisCmd, sizeof(ugisCmd_t));	//
//	printDbgHex("§ INF1022B add2UgisCmdArr  myTargetDev ", ugisCmd2SendArr[ugisCmd2SendHead].cmdSub);
}

bool isNnewRedCmd() {																											// new REDCMD in Ringbuffer
	if ((ugisCmd2SendHead != ugisCmd2SendTail)) {
//		printDbgHex("INF1010 isNnewRedCmd TRUE ugisCmd2SendTail ",ugisCmd2SendTail);
	}
	return (ugisCmd2SendHead != ugisCmd2SendTail);
}

void ExecRuheAnfordern(void) {
  if (ExecRuheStatus == RUHE_IDLE) {
    ExecRuheStatus = RUHE_REQUESTED;
  }
}

ugisCmd_t *getCmdFromRedCmdArr() {
	ugisCmd_t *pMyugisCmd2Send = NULL;
	ugisCmd2SendTail++;
	if (ugisCmd2SendTail > Cmd2SendArrMax-1) 																// Ring buffer
		ugisCmd2SendTail = 0;
//	printDbgHex("INF1020 getCmdFromRedCmdArr  ugisCmd2SendTail ",ugisCmd2SendTail);

//	printDbgHex("§ INF1024A myugisCmd2Send  myTargetDev ", ugisCmd2SendArr[ugisCmd2SendTail].cmdTarget);

	pMyugisCmd2Send = &ugisCmd2SendArr[ugisCmd2SendTail];     	// Zeiger auf das zu sendende Kommando
//	printDbgHex("§ INF1024B myugisCmd2Send  cmdSub ",pMyugisCmd2Send->cmdSub);
	return(pMyugisCmd2Send);
}

void addUgisUserCmd(int8_t myTargetDev, int8_t mySubCmd, char* myUsrParam) {		//DM230925  Master an Slave
	uint8_t AnzByte;
	ugisCmd_t MyugisCmd2Send;
	printDbgLevelHex(DebugUGISInfo, "DBG2001 addUgisUserCmd  myTargetDev",myTargetDev);
//printDbgHexCom(COM7,"DBG2001 addUgisUserCmd  myTargetDev",myTargetDev);
	initUgisCmdSingleAdr(&MyugisCmd2Send, myTargetDev);
	MyugisCmd2Send.cmd2Execute = T_CMD2UGIS;			// Benutzer Cmd ausfuehren
	MyugisCmd2Send.cmdSub = mySubCmd;						// Sub Kommando
	AnzByte = strlen(myUsrParam);
	MyugisCmd2Send.szCmdDataLen = AnzByte;			// Anzahl der Bytes
//printDbgCom(COM7,"DBG2002 addUgisUserCmd  myUsrParam", myUsrParam);
	memcpy(MyugisCmd2Send.szCmdData, myUsrParam, AnzByte);		//
	printDbgLevelFormat(DebugUGISInfo, "DBG5600 addUgisUserCmd SubCmd >%02x< to device >%d< with UserParams >%s<\n", mySubCmd, myTargetDev, myUsrParam);
 	add2UgisCmdArr(&MyugisCmd2Send);
}

void addUgisReturnCmd(int8_t mySubCmd, char* myUsrParam) {				 //DM250708 Slave sendet Command an Master
	uint8_t AnzByte;
	printDbgLevelHex(DebugUGISInfo, "DBG2001 addUgisUserCmd  myTargetDev", UgisRxData.cDevSource);
//printDbgHexCom(COM7,"DBG2001 addUgisUserCmd  myTargetDev",myTargetDev);
	initUgisCmdSingleAdr(&ugisReturnCmd, UgisRxData.cDevSource);
	ugisReturnCmd.cmd2Execute = T_CMDRETURN; 			   //
	ugisReturnCmd.cmdSub = mySubCmd;						// Sub Kommando
	AnzByte = strlen(myUsrParam);
	ugisReturnCmd.szCmdDataLen = AnzByte;			// Anzahl der Bytes
//printDbgCom(COM7,"DBG2002 addUgisUserCmd  myUsrParam", myUsrParam);
	memcpy(ugisReturnCmd.szCmdData, myUsrParam, AnzByte);		//
	printDbgLevelFormat(DebugUGISInfo, "DBG5640 addUgisUserCmd SubCmd >%02x< to device >%d< with UserParams >%s<\n", mySubCmd, UgisRxData.cDevSource, myUsrParam);
}

void addBmzAlCounter2Ugis(uint32_t myBMZ_AL_COUNTER) {		//DM230807 BMZ_AlarmCounter im UGISBus verteilen
	ugisCmd_t MyugisCmd2Send;
	if (MSG2RED != true) {   // Kein UGISBus Betrieb
		printDbgLevel(DebugUGISInfo, "DBG2003 addBmzAlCounter2Ugis  UGIS Bus ","nicht aktiv");
		return;
	}
	printDbgLevelInt(DebugUGISInfo, "DBG2002 addBmzAlCounter2Ugis  myBMZ_AL_COUNTER ",myBMZ_AL_COUNTER,4);
	initUgisCmdAdr(&MyugisCmd2Send, TargetAddresses);
	MyugisCmd2Send.cmd2Execute = T_COUNTER;			// Benutzer Cmd ausfuehren
	MyugisCmd2Send.cmdSub = T_CounterAL;
	MyugisCmd2Send.idxBlock = 0;
//	MyugisCmd2Send.szCmdData[0] = T_CounterAL;		       										// A ==> BMZ Gesamtanzahl der Alarme von der BMZ
//	memcpy(&MyugisCmd2Send.szCmdData[1], (uint8_t*) &myBMZ_AL_COUNTER, 4);	// uint32_t ==> 4 Byte Zahl
	memcpy(&MyugisCmd2Send.szCmdData[0], (uint8_t*) &myBMZ_AL_COUNTER, 4);	// uint32_t ==> 4 Byte Zahl
	MyugisCmd2Send.szCmdDataLen = 4;																				// 5 Bytes sind zu senden
 	add2UgisCmdArr(&MyugisCmd2Send);
	return;
}

// 090812 Anfang
void SetCh1Stoerung() {
	uint8_t adr;
	char szAdr[3] = "  ";
	struct MELDUNG UgisMsg;
	adr = GetDeviceErr(RelErrUGISA);
	itoa_0(adr, szAdr, 2);
//printDbg("DBG5001 SetCh1Stoerung szAdr ", szAdr);

	InitMsg(&UgisMsg);
	UgisMsg.cModus = SET_FATSTOERUNG;					// ##DM080717
	strncpy(UgisMsg.szGruppe, get_s_gruppe_stoerung_ugis('A'), 11);
	strcpy(UgisMsg.szMelder, (char *)s_melder_000);
	strncpy(UgisMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG), 20);
	//strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('A', adr), 20);
	strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('1', adr), 20);//SH250709 Bus 1 und 2 nicht A und B
//	UgisMsg.msgSource = cMyAdr;
	UgisMsg.msgSource = 0;		//DM231020 UGISBus Stoerungen nicht ueber den Bus schicken
	MsgAdd(UgisMsg, sSrcSelf);

	SysEvent2Flash("ERR008 Störung UGIS Kanal 1");

	SetByte(&RelErrStatus, RelErrUGISA, ON);	// Error BIT fuer UGISBUS Stoerung setzen
	SetLed(LED_Stoer_UGIS1, tLED_ON);
	InitUGISBus_LedBlink &= ~0x01;//SH240129 Init fertig
	//CommTxString(COM1, "\tTimerUGISBus=1ON");//
}

void SetCh2Stoerung() {
	uint8_t adr;
	char szAdr[3] = "  ";
	struct MELDUNG UgisMsg;
	adr = GetDeviceErr(RelErrUGISB);
	itoa_0(adr, szAdr, 2);
	printDbgLevel(DebugError, "DBG5004 SetCh2Stoerung szAdr ", szAdr);

	InitMsg(&UgisMsg);
	UgisMsg.cModus = SET_FATSTOERUNG;					// ##DM080717
	strncpy(UgisMsg.szGruppe, get_s_gruppe_stoerung_ugis('B'), 11);
	strcpy(UgisMsg.szMelder, (char *)s_melder_000);
	strncpy(UgisMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG), 20);
	//strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('B', adr), 20);
	strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('2', adr), 20);//SH250709 Bus 1 und 2 nicht A und B
	printDbgLevel(DebugError, "DBG5006 SetCh2Stoerung szText2 ", UgisMsg.szText2);
	UgisMsg.msgSource = 0;		//DM231020 UGISBus Stoerungen nicht ueber den Bus schicken
	MsgAdd(UgisMsg, sSrcSelf);

	SysEvent2Flash("ERR009 Störung UGIS Kanal 2");


	SetByte(&RelErrStatus, RelErrUGISB, ON);	// Error BIT fuer UGISBUS Stoerung setzen
	SetLed(LED_Stoer_UGIS2, tLED_ON);//SH240129 hier setzen dass waehrend Init blink
	InitUGISBus_LedBlink &= ~0x02;//SH240129 Init fertig
	//CommTxString(COM1, "\tTimerUGISBus=2ON SetCh2Stoerung");//
}

void ClearCh1Stoerung() {
	struct MELDUNG UgisMsg;
	InitMsg(&UgisMsg);
	UgisMsg.cModus = RESET_FATSTOERUNG;				// ##DM080717
	strncpy(UgisMsg.szGruppe, get_s_gruppe_stoerung_ugis('A'), 11);
	strcpy(UgisMsg.szMelder, (char *)s_melder_000);
	strncpy(UgisMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG), 20);
	//strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('A', 0), 20);
	strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('1', 0), 20);//SH250709 Bus 1 und 2 nicht A und B
//	UgisMsg.msgSource = cMyAdr;
	UgisMsg.msgSource = 0;		//DM231020 UGISBus Stoerungen nicht ueber den Bus schicken
	MsgDelete(UgisMsg, sSrcSelf);

	if (optUGISBusActive)
		SysEvent2Flash("INF006 Keine Stör. UGIS K1");

	SetByte(&RelErrStatus, RelErrUGISA, OFF);// Error BIT fuer UGISBUS Stoerung setzen

	if(AdrChkRunning==false)//SH270227 nur wenn nicht AdrCheck
	{
		SetLed(LED_Stoer_UGIS1, tLED_OFF);
		InitUGISBus_LedBlink &= ~0x01;//SH240129 Init fertig
		//CommTxString(COM1, "\tClearCh1Stoerung()");//
	}
}

void ClearCh2Stoerung() {
	struct MELDUNG UgisMsg;
	InitMsg(&UgisMsg);
	UgisMsg.cModus = RESET_FATSTOERUNG;			// ##DM080717
	strncpy(UgisMsg.szGruppe, get_s_gruppe_stoerung_ugis('B'), 11);
	strcpy(UgisMsg.szMelder, (char *)s_melder_000);
	strncpy(UgisMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG), 20);
	//strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('B', 0), 20);
	strncpy(UgisMsg.szText2, get_s_stoerung_ugisbus_21('2', 0), 20);//SH250709 Bus 1 und 2 nicht A und B
//	UgisMsg.msgSource = cMyAdr;
	UgisMsg.msgSource = 0;		//DM231020 UGISBus Stoerungen nicht ueber den Bus schicken
	MsgDelete(UgisMsg, sSrcSelf);

	if (optUGISBusActive)
		SysEvent2Flash("INF007 Keine Stör. UGIS K2");

	SetByte(&RelErrStatus, RelErrUGISB, OFF);// Error BIT fuer UGISBUS Stoerung setzen
	if(AdrChkRunning==false)//SH270227 nur wenn nicht AdrCheck
	{
		SetLed(LED_Stoer_UGIS2, tLED_OFF);
		InitUGISBus_LedBlink &= ~0x02;//SH240129 Init fertig
		//CommTxString(COM1, "\tClearCh2Stoerung()");//
	}
}
// 090812 Ende

void auswertRText(unsigned char RedNr)//Ruhetext vom Master empfangen(nachdem irgendeiner neu gestartet)
{
	uint8_t b;
	cmdInitDone = true;
	b = strncmp((char*)ruheTexte->szRText1, "               ",15);  //DM230831  Wenn Geraet eigenen Ruhetext hat diesen verwenden
	if (b == 0) b = strncmp((char*)ruheTexte->szRText2, "               ",15);
	if (b == 0) b = strncmp((char*)ruheTexte->szRText3, "               ",15);

	if (0 == b)
	{
		memcpy(DispKundenText.line0, &COM_Data[RedNr].t_Data[10], 20);
		memcpy(DispKundenText.line1, &COM_Data[RedNr].t_Data[30], 20);
		memcpy(DispKundenText.line2, &COM_Data[RedNr].t_Data[50], 20);
		//printDbgLevel(DebugAlways, "DBG3310 auswertRText verwende UGIS Text ",DispKundenText.line0);
	}
	//else printDbgLevel(DebugAlways, "DBG3312 auswertRText verwende GeraeteText ",DispKundenText.line0);

	switch_ebene(lvl_unknown);
}
void auswertRtcData(unsigned char RedNr) {
	uint8_t hbuf[6];
	memcpy(hbuf, &COM_Data[RedNr].t_Data[10], 6);
	SetTimeFromSyscon(hbuf);
}

void auswertCounterData(unsigned char RedNr) {
	uint8_t mySubCmd;
	uint8_t hbuf[6];
	mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];
	if (T_CounterAL == mySubCmd) {
		memcpy(hbuf, &COM_Data[RedNr].t_Data[10], 4);
		BMZ_AL_COUNT = *(uint32_t*)&hbuf[0];    // Umwandlung von 4 Bytes aus tmpBuf in uint32_t
//		printDbgLevelInt(DebugAlways, "§ DBG5810 auswertCounterData BMZ_AL_COUNT Counter ", BMZ_AL_COUNT,6);
	} else {
		printDbgLevelHex(DebugError, "§ DBG5812 auswertCounterData Unbekannter Counter ", mySubCmd);
	}
/*
	memcpy(hbuf, &COM_Data[RedNr].t_Data[10], 5);
	BMZ_AL_COUNT = *(uint32_t*)&hbuf[1];    // Umwandlung von 4 Bytes aus tmpBuf in uint32_t
	if (hbuf[0] == 'A' ) {
		printDbgLevelInt(DebugAlways, "§ DBG5809 auswertCounterData BMZ_AL_COUNT ", BMZ_AL_COUNT, 2);
	} else {
		printDbgLevelHex(DebugAlways, "§ DBG5810 auswertCounterData Unbekannter Counter ", hbuf[0]);
	}
*/
}
// Geraet im UGISBus fordert Konfigurationsdaten von diesem Geraet
// Jetzt werden Sie gelesen
void readConfData(uint8_t RedNr) {
	uint8_t mySubCmd;
	uint8_t myIdxBlk;
	uint8_t myDevAdr;
	mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];
	myIdxBlk = COM_Data[RedNr].t_Data[T_PosSubCmd+1];
	myDevAdr = UgisRxData.cDevSource;
	//	printDbgLevelHex(DebugAlways, "DBG3001 readConfData  SubCMD", mySubCmd);
printDbgHex("DBG3001 readConfData  SubCMD", mySubCmd);
	getConfigDataToUGISBus(myDevAdr, mySubCmd, myIdxBlk);
}


// Geraet im UGISBus send Befehl der auf diesem Geraet ausgefuehrt werden soll
void execUsrCmd(uint8_t RedNr) {     //DM230125 Befehlsausfuehrung via UGISBus  (Sender addUgisUserCmd)
	uint8_t mySubCmd;
	uint8_t confDataLength;
	char confDataArr[255] = { 0 };
	if (COM_Data[RedNr].t_Data[1] < 10)
		return;
	mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];
	confDataLength = COM_Data[RedNr].t_Data[1] - 10;
	memcpy(confDataArr, &COM_Data[RedNr].t_Data[10], confDataLength);

	printDbgLevelFormat(DebugUGISInfo, "INF3002 execUsrCmd SubCmd >%02XH< to device >%d< with UserParams >%s<\n", mySubCmd, cMyAdr, confDataArr);
	if (mySubCmd == T_SubCmdHakenSpannungsueberwachung && confDataLength == 0
			&& cMyAdr == 2 && UgisRxData.cDevSource == 1)
		sendDrahtbruchConfig();
}

//Slave Geraet antwortet mit einem Kommando an den Master
void execReturnCmd(uint8_t RedNr) {  //DM250708 CMD vom Slave an den Master    (Sender addUgisReturnCmd)
	uint8_t mySubCmd;
	uint8_t confDataLength;
	char confDataArr[255] = { 0 };
	if (COM_Data[RedNr].t_Data[1] < 10)
		return;
	mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];
	confDataLength = COM_Data[RedNr].t_Data[1] - 10;
	memcpy(confDataArr, &COM_Data[RedNr].t_Data[10], confDataLength);

	printDbgLevelFormat(DebugUGISInfo, "INF3004 execReturnCmd SubCmd >%02XH< to device >%d< with UserParams >%s<\n", mySubCmd, cMyAdr, confDataArr);
	if (mySubCmd == T_SubCmdTest) {
		printDbg("DBG3004 execReturnCmd  Parameter", confDataArr);
	} else if (T_SubCmdSpannungZuGering == mySubCmd) {
		if (confDataLength == 0 && cMyAdr == 1 && UgisRxData.cDevSource == 2
				&& isDrahtbruchConfigured() && GetSetIsVdSSpannungsueberwachung(GET_STATUS, false))
			setVdSSpannungsueberwachung('0', false);
	} else if (T_SubCmdStartDrahtbruch == mySubCmd) {
		if (confDataLength == 0)
			requestDrahtbruchcheck(UgisRxData.cDevSource);
	} else if (T_SubCmdHakenSpannungsueberwachung == mySubCmd) {
		if (confDataLength == 1)
			receiveDrahtbruchConfig(UgisRxData.cDevSource, confDataArr[0]);
	} else if (T_SubCmdMesswertSchleichenderDrahtbruchKanal1 == mySubCmd) {
		if (confDataLength == 1)
			addSchleichenderDrahtbruchValue(true, UgisRxData.cDevSource, confDataArr[0]);
	} else if (T_SubCmdMesswertSchleichenderDrahtbruchKanal2 == mySubCmd) {
		if (confDataLength == 1)
			addSchleichenderDrahtbruchValue(false, UgisRxData.cDevSource, confDataArr[0]);
	} else {
		printDbgLevelHex(DebugUGISWarning, "INF3006 execReturnCmd  mit mySubCmd", mySubCmd);
	}
}

// Konfigurations Daten ueber den UGISBus empfangen
// Jetzt werden Sie ins Gerae geschrieben
void writeConfData(uint8_t RedNr) {
	uint8_t mySubCmd;
	uint8_t myIdxBlk;
	uint8_t confDataLength = 128;
	uint8_t confDataArr[255];

	mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];
	myIdxBlk = COM_Data[RedNr].t_Data[T_PosSubCmd+1];
	memcpy(confDataArr, &COM_Data[RedNr].t_Data[10], confDataLength);
	printDbgLevelHex(DebugUGISInfo, "DBG2002 writeConfData", mySubCmd);
	writeConfigDataToROM(mySubCmd, myIdxBlk, confDataArr, confDataLength);
}


void Set_Status(char Status, char Status2)//Auswertung im UGIS Empfangener Status 1 und 2 vom Master
{
	/*Status: bStatBMZ bStatInit ??? bStatMaster | ??? bStatPwrB bStatPwrA bStatBMZErr
	*		bStatBMZ=Ger hat FATSTOERUNG
	*		bStatInit=Ger hat reboot
	*		bStatMaster=Ger will Master werden
	*		bStatBmzErr=Ger hat LtgStoer BMZ
	*Status2: ??? b_UGISA T_MASTER T_SLAVE | ??? ??? ??? ???
	*		bUGISA=Einkanalbetrieb A
	*		T_Master=Ger ist Master
	*		T_Slave=Ger ist Slave
	*/

	//  setzt "Leitungsstoerung BMZ" in letzten Zeile an Slave
	if (Status & bStatBMZErr) {
		LeitungsstoerungDevOn(0);		//0 = in letzten Zeile ohne Nummer -> in Msg mit Adr.
	} else {
		LeitungsstoerungDevOff(0);
	}

	if (Status & bStatInit) {//DM260804
		printDbg("DBG2004 Init Master Neustart empfangen","****************"); //DM260804
		InitRequest(UgisRxData.cDevSource);//SH260807 hier dann auswerten wer neu gestartet
	}

	if (Status2 & b_UGISA)	{    //RedB gestoert: Master sendet Signal das nur ein Kanal(A) Aktiv
		cSingleUGISBusA = true;
		SetLed(LED_Stoer_UGIS2, tLED_OFF);		//DM250605  UGIS Bus B spielt keine Rolle
	}
	//else: RedA ist ausgefallen

	// Info von Master: VdS-Spannungsueberwachung nicht aktiv
	if (cMyAdr > 1 && ((Status & bStatPwrA) == 0 || (Status & bStatPwrB) == 0)) {
		setVdSSpannungsueberwachung('0', true);
	// Info von Master: VdS-Spannungsueberwachung aktiv
	} else if (cMyAdr > 1 && ((Status & bStatPwrA) && (Status & bStatPwrB))) {
		setVdSSpannungsueberwachung('1', true);
	}
}

void processStatusInfo(unsigned char UnitAdr, unsigned char Status, unsigned char Status2)//Status vom Slave
{
	/*Status: bStatBMZ bStatInit ??? bStatMaster | ??? bStatPwrB bStatPwrA bStatBMZErr
	*		bStatBMZ=Ger hat FATSTOERUNG
	*		bStatInit=Ger hat reboot
	*		bStatMaster=Ger will Master werden
	*		bStatBmzErr=Ger hat LtgStoer BMZ
	*Status2: ??? b_UGISA T_MASTER T_SLAVE | ??? ??? ??? ???
	*		bUGISA=Einkanalbetrieb A
	*		T_Master=Ger ist Master
	*		T_Slave=Ger ist Slave
	*/
	//	printDbgHex("DBG7001 processStatusInfo device ",UnitAdr);
	//	printDbgHex("DBG7002 processStatusInfo Status ", Status);

	if (Status & bStatInit)			// Ein FAT hat Initialisierung angefordert
	{
		if (T_Master == SM4_DevTyp) {
			Bit2Long(&KundenTextAdresses, UnitAdr, ON);
			printDbgLevelHex(DebugUGISInfo, "DBG1200 processStatusInfo bStatInit KundenTextAdresses ",KundenTextAdresses);
		}
		InitRequest(UgisRxData.cDevSource);// SH260807 hier auswerten
	}

	if (Status & bStatMaster)		// Ein SM4 will Master werden
	{														// Entweder hat ein Slave das gesendet oder
		// ein Slave hat ein HB Anforderung geschickt
		// und der Master antwortet das er wieder der Master sein will
//printDbg("TRC2005 processStatusInfo SM4_DevStatus","T_Slave");
		SM4_DevStatus = T_Slave;  // Jetzt bin ich Slave
		//    printDbgInt("DBG7777 Slave will Master werden ", UnitAdr, 3);
		SM4_MasterTimeout = 0;		// MasterTimeout auf 0
	}

	//Geraet hat FATSTOERUNG(z.B. ESPA, FBF, FT...)
	if (Status & bStatBMZ)
	{
		//CommTxString(COM1, "\tStatus BmzErr set");//
		FatStoerung |= bStatBMZ;
		SetByte(&deviceArr[UnitAdr].State, DEV_Error, ON);
	}
	else
	{
		//CommTxString(COM1, "\tStatus BmzErr reset");//
		SetByte(&deviceArr[UnitAdr].State, DEV_Error, OFF);
	}

	//dieses Modul(Adr) hat LeitungsstoerungBMZ
 	if (Status & bStatBMZErr) {
		LeitungsstoerungDevOn(UnitAdr);
	} else {
   	LeitungsstoerungDevOff(UnitAdr);
	}

 	// Master hat Info erhalten, dass Slave nicht beide Spannungen hat -> VdS-Spannungsueberwachung stoppen, damit Slave nicht unendlich oft resettet.
	if (cMyAdr == 1) {
		bool voltage_a_missing = (Status & bStatPwrA) == 0;
		bool voltage_b_missing = (Status & bStatPwrB) == 0;
		bool both_voltages_missing = voltage_a_missing && voltage_b_missing;
		bool one_voltage_missing_unexpected = voltage_a_missing != voltage_b_missing
				&& !isDrahtbruchcheckChannelOff();

		if (both_voltages_missing || one_voltage_missing_unexpected)
			setVdSSpannungsueberwachung('0', true);
	}

	//	FatStoerung |= (Status & bStatBMZ);
	SM4_BMZ_StatusA |= (Status & 0x0F);
	SM4_BMZ_StatusB |= (Status2 & 0x0F);
}

void InitRequest(uint8_t cResetAdr)   //diese Adr hat neu gestartet: = Update Anforderung SH260807 ueberarbeitet
{
	MELDUNG_T *AktMeldung;
	ResetFbfKeySource(cResetAdr);
	//UpDateAddress = UgisRxData.cDevSource;
	printDbgLevelInt(DebugUGISInfo, "DBG2029 Device Init request adress", cResetAdr, 3);
	printDbgLevelInt(DebugUGISInfo, "DBG2010 My Adress", cMyAdr, 3);
	if (devOperatingMode == opOnlySlave)   //DM260826 Ein Slave hat keine Meldungen die er übertragen kann
		return;

	//Jeder seine eigenen Msg nochmals uebertragen
	AktMeldung = FirstMessage;
	while (AktMeldung != NULL) {
		if (AktMeldung->msgSource == cMyAdr) {	// Nur Meldungen dieses Geraets senden
			printDbgLevel(DebugUGISInfo, "DBG2012 Gruppe " ,AktMeldung->szGruppe);
			SetByte(&AktMeldung->RedStatus, bMsg2Red, ON);
			Bit2Long(&AktMeldung->AdrArray, cResetAdr, ON);//nur an diesen Tln
		}
		AktMeldung = AktMeldung->next;
	}

	//aktuelle Uhrzeit verteilen: nur Master
	if(cMyAdr==1)	Time2UGISBus(&current_time);	//wenn ich Master: akt. Zeit ueber UGISBUS verteilen SH260723
}

void chk4Reset(uint8_t devSource, uint8_t alCount, uint8_t stCount, uint8_t abCount, uint8_t bfCount, uint8_t vaCount, uint8_t revCount, uint8_t talCount, uint8_t elseCount ) {
	if (alCount == 0)  { AlarmReset(devSource); 			}
	if (stCount == 0)  { StoerungReset(devSource, allstoerReset); 		}
	if (vaCount == 0)  { VoralarmReset(devSource); 		}
	if (revCount == 0) { RevisionReset(devSource); 		}
	if (talCount == 0) { TalReset(devSource); 				}
	if (abCount == 0)  { AbschaltungReset(devSource);	}
	if (bfCount == 0)  { BrandfallReset(devSource); 	}
}



void ClearUGISBus(uint8_t BusNr)  				// Emfangspuffer wird initialisiert
{
//	printDbgIntCom(COM7,"§ PUGIS6 ClearUGISBus ",COM_Data[BusNr].ti,3);
	COM_Data[BusNr].t_start = 0;
	COM_Data[BusNr].t_cs = 0;
	COM_Data[BusNr].t_dal = 0;
	COM_Data[BusNr].t_dal_sp = 0;
	COM_Data[BusNr].t_dal_z = 0;
	COM_Data[BusNr].ti = 0;
	COM_Data[BusNr].t_ende = 0;
	COM_Data[BusNr].TransEn = true;
	COM_Data[BusNr].TimeoutCnt = 0;
}

void onTimerReboot(void) {
	printDbgLevel(DebugError, "DBG9901 onTimerReboot Reboot Device ","******");
	RebootDeviceWithExtendedReset(); // Weitergeleiteter SysconPro-Neustart.
}

//00 01                         10 11                               22          26                                                          46                                                          66                      74
//02 4A 3A 45 31 32 20 39 30 00 41 30 30 30 30 30 30 30 31 30 30 34 30 30 31 41 20 31 30 30 34 2F 30 31 20 44 4B 4D 20 20 20 20 20 20 20 20 48 61 6C 6C 65 20 33 20 20 32 2E 4F 47 20 20 20 20 20 20 20 30 30 30 30 30 30 30 30 03 1A
//02 5E 99 52 31 32 20 39 30 00 41 30 30 30 30 30 30 30 31 30 30 31 30 30 32 41 20 31 30 30 31 2F 32 20 20 20 20 20 20 20 20 20 20 20 20 20 5A 65 69 6C 65 20 32 20 47 72 75 70 70 65 20 31 30 30 31 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 34 39 33 37 41 44 45 30 03 92 , 92
// Erster Datensatz ohne Text3
// Zweiter Datensatz mit Text3

void processCmdInit() {//DM260804
	if (cmdInitHBCount < 60)
		cmdInitHBCount++;
	if (cmdInitHBCount == 15 + cMyAdr) {  //Damit nicht alle Slave gleichzeitig senden
		if (cmdInitDone == false) {
			cmdInitA = true;
			cmdInitB = true;
		}
	}
}

//Receive Data			Daten aus dem UGISBus empfangen
void auswertData(unsigned char RedNr) {
	struct MELDUNG UgisMsg;
	struct MELDUNG *SuchItem;
	char sTime[9];
	uint8_t stat1, stat2;
	uint8_t b1, b2, b3, b4, b5, b6, b7, b8;
	uint8_t confDataLength;
	uint8_t confDataArr[255];
	uint8_t mySubCmd;
	uint8_t myDataLength;
//	unsigned char myChar;

//printDbgHex("§ auswertData MESSAGE Token ",UgisRxData.cToken);
	myDataLength = COM_Data[RedNr].ti;
	if ((UgisRxData.cToken == T_DATA ) || (UgisRxData.cToken == T_UPDATE )) {

//		printDbgLevelInt(DebugAlways, "§ DBG4700 RX Data Length ******** ", myDataLength, 4);
//		myChar = COM_Data[RedNr].t_Data[74];
//		printDbgLevelHex(DebugAlways, "§ DBG4700 Zeichen an 74  ******** ", myChar);
//		printDbgInt("§ DBG4700 RX RedData Token", UgisRxData.cToken, 3);
		InitMsg(&UgisMsg);
		//		if (COM_Data[RedNr].t_Data[11] & bMsgIncomplete)
		//			UgisMsg.cDStatus = bMsgIncomplete;
		UgisMsg.cModus = COM_Data[RedNr].t_Data[10];
		memcpy(UgisMsg.szGruppe, &COM_Data[RedNr].t_Data[11], 11);
		memcpy(UgisMsg.szMelder, &COM_Data[RedNr].t_Data[22], 3);
		memcpy(UgisMsg.szText1, &COM_Data[RedNr].t_Data[26], 20);
		memcpy(UgisMsg.szText2, &COM_Data[RedNr].t_Data[46], 20);
		if (myDataLength == 95) {
			memcpy(UgisMsg.szText3, &COM_Data[RedNr].t_Data[66], 20);
//			printDbgLevel(DebugAlways, "§ DBG4700 Text3          ******** ", UgisMsg.szText3);
		}
		memcpy(sTime, &COM_Data[RedNr].t_Data[myDataLength-9], 8);
		sTime[8] = 0;
		UgisMsg.TimeStamp = atoibf(sTime, 16);

		UgisMsg.msgSource = UgisRxData.cDevSource;
	}

	if (UgisRxData.cToken == T_UPDATE) {
		SuchItem = SuchMsg(UgisMsg,FirstMessage);
		//printDbgLevelFormat(DebugBmzIfDebug, "\n MsgAdd/Update  bei Updatetoken weil neu");//
		if (SuchItem == NULL)					//090513 Wenn nicht gefunden dann zurueck
			MsgAdd(UgisMsg, sSrcUGISBus);				//090513 Neu anlegen
		else
			if (SuchItem->msgSource != cMyAdr) {  // Nur Update Meldungen von anderen Geraeten
				MsgUpDate(UgisMsg, sSrcUGISBus);
			}
	}
	if (UgisRxData.cToken == T_DATA) {
		printDbgLevel(DebugUGISInfo, "DBG4070 MsgPutx ", UgisMsg.szGruppe);
		printDbgLevelHex(DebugUGISInfo, "DBG4071 cModus ", UgisMsg.cModus);
		MsgPut(UgisMsg, sSrcUGISBus);
	}

	if (UgisRxData.cToken == T_FBFSTAT )		// FBF Status Information ueber UGISBus erhalten
	{
		//CommTxString(COM1, "\tNewFBFState erhalten:");//
		if (myDataLength >= 17)
			ReceiveUgisLedStatus(COM_Data[RedNr].t_Data);
	}

	if (UgisRxData.cToken == T_HB) {
		processCmdInit();

// printDbgLevelHex(DebugAlways, "DBG9100 HB Status ", COM_Data[RedNr].t_Data[11]);
//printDbgLevelInt(DebugAlways, "§ DBG4701 RX Data Length ******** ", myDataLength, 4);
		Set_Status(COM_Data[RedNr].t_Data[11], COM_Data[RedNr].t_Data[10]);  //DM230729 Status Auswertung war nicht aktiv
		b1 = COM_Data[RedNr].t_Data[12];
		b2 = COM_Data[RedNr].t_Data[13];
		b3 = COM_Data[RedNr].t_Data[14];
		b4 = COM_Data[RedNr].t_Data[15];
		if (myDataLength > 17) {
			b5 = COM_Data[RedNr].t_Data[16];
			b6 = COM_Data[RedNr].t_Data[17];
			b7 = COM_Data[RedNr].t_Data[18];
			b8 = COM_Data[RedNr].t_Data[19];
		}
		if (UgisRxData.cDevSource == 1 && cMyAdr != 1 &&
		    myDataLength >= 22) {
			const unsigned char *data = COM_Data[RedNr].t_Data;
			const uint16_t ledBits = (uint16_t)data[20] | ((uint16_t)data[21] << 8);
			ReceiveFbfHeartbeatLeds(ledBits);

			// Aeltere Heartbeats enthalten vor der Tastenquittierung 30 oder 15 LED-Bytes.
			uint8_t ackOffset = 22;
			if (data[1] == 56)
				ackOffset += 30;
			else if (data[1] == 41)
				ackOffset += 15;
			// Das kompakte ACK gilt auch in Heartbeats an andere Teilnehmer.
			if (data[1] == 22 + FBF_KEY_ACK_SIZE && myDataLength >= data[1])
				ReceiveFbfKeyAck(data + 22);
			else if (UgisRxData.cDevTarget == cMyAdr &&
			         data[1] == ackOffset + 4 && myDataLength >= ackOffset + 4)
				ReceiveLegacyFbfKeyAck(data + ackOffset);
		}
		chk4Reset(UgisRxData.cDevSource, b1, b2, b3, b4, b5, b6, b7, b8);  //DM230730
		if ((SM4_DevTyp == T_Slave  ) && (SM4_DevStatus == T_Master )) {
			SM4_DevStatus = T_Slave;
			printDbgLevelInt(DebugUGISInfo, "ERR9100 HB vom Master ", UgisRxData.cDevSource, 2);
		}
	}

	if (UgisRxData.cToken == T_ACK) {
		if (StartUpCount < 20)
			StartUpCount++;

		if (ExecRuheStatus == RUHE_IN_PROCESS) {
//printDbgHex("TRC0422 auswertData T_ACK ExecRuheStatus  ",ExecRuheStatus);
		    ExecRuheStatus = RUHE_IDLE;
		}

		processCmdInit();    //DM260804 Master sendet nach Neustart jetzt auch ein cmdInit in den Bus allerdings im Heartbeat
		stat1 = COM_Data[RedNr].t_Data[10];
		stat2 = COM_Data[RedNr].t_Data[11];
//		printDbgHex("INF0420 T_ACK Stat1  ",UgisRxData.cDevSource);
//		printDbgHex("INF0422 T_ACK Stat1  ",stat2);
		processStatusInfo(UgisRxData.cDevSource, stat2, stat1);
		b1 = COM_Data[RedNr].t_Data[12];
		b2 = COM_Data[RedNr].t_Data[13];
		b3 = COM_Data[RedNr].t_Data[14];
		b4 = COM_Data[RedNr].t_Data[15];
		if (myDataLength > 17) {
			b5 = COM_Data[RedNr].t_Data[16];
			b6 = COM_Data[RedNr].t_Data[17];
			b7 = COM_Data[RedNr].t_Data[18];
			b8 = COM_Data[RedNr].t_Data[19];
		}
		chk4Reset(UgisRxData.cDevSource, b1, b2, b3, b4, b5, b6, b7, b8);
		//		printDbgInt("DBG2008 Anz AL  ", b1, 2);
	}
	if (UgisRxData.cToken == T_RText)			// Ruhetext vom Master
		auswertRText(RedNr);
	if (UgisRxData.cToken == T_SETTIME)		// Uhrzeit aus dem UGIS Bus ==> device
		auswertRtcData(RedNr);	  					// set device clock
	if (UgisRxData.cToken == T_COUNTER)		// BMZ Alarmzaehler aus UGIS Bus ==> device
		auswertCounterData(RedNr);	  			// Read Counter

	if (UgisRxData.cDevTarget != myDeviceDataRec->devAddress) // Ziel
	{
//		printDbgCom(COM7, "DBG4408  ","RED_auswerten");    //DM230731
		return;			// Nicht fuer mich bestimmt  also zurueck
	}

	if (UgisRxData.cToken == T_CMD2UGIS)		// Benutzer Kommando aus UGIS Bus ==> device
		execUsrCmd(RedNr);	  							// Ausfuehren Benutzer Kommando
	if (UgisRxData.cToken == T_CMDRETURN)	// DM250708 statt ACK sendet Slave ein Kommando
		execReturnCmd(RedNr);	  						// Ausfuehren Benutzer Kommando
	if (UgisRxData.cToken == T_DEVCMD)	{		// Geraete Kommando aus UGIS Bus ==> device
		mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];  // Sub Command at Position 8
		Cmd2Device(mySubCmd);
	}
	if (UgisRxData.cToken == T_REBOOT)	{			// UGISBus ==> device
		m_TimerReboot = SetTimer(1000, onTimerReboot); // // DM230120 Reboot auch ueber den UGISBus
		printDbgLevelHex(DebugUGISInfo, "DBG3382 SetTimer m_TimerReboot",m_TimerReboot);
	}
	if (UgisRxData.cToken == T_CONFREAD)		// Read Konfiguration Data
		readConfData(RedNr);	  						//
	if (UgisRxData.cToken == T_CONFWRITE)	// Konfig Daten ueber UGISBus empfangen (ConfWrite)
		writeConfData(RedNr);	  			//
	if ((UgisRxData.cToken == T_CONFTRANSMIT)	|| (UgisRxData.cToken == T_CONFRESULT))	// Device has send configuration data via UGISBus
	{																// Slave  ==>  Master
//printDbgHexCom(COM7, "DBG4416 T_CONFTRANSMIT ",UgisRxData.cToken);
		confDataLength = COM_Data[RedNr].t_Data[1] - 10;
		mySubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd];       				// Sub Command Position 8 Bsp.: T_ConfReadLZ
		memcpy(confDataArr, &COM_Data[RedNr].t_Data[10], confDataLength);
		configDataToSyscon(mySubCmd, confDataArr, confDataLength);		// Daten aus dem UGISBus werden an Syscon gesendet
	}
}

void CheckRedStoerung() {
	if (FatStoerung)
		SetByte(&RelErrStatus, RelErrBMZext, ON);	// Error BIT fuer BMZ Stoerung von anderem SM4 setzen
	else
		SetByte(&RelErrStatus, RelErrBMZext, OFF);// Error BIT fuer BMZ Stoerung von anderem SM4 loeschen
}

//-----------------------------------------------------------------------------
void InitUgisMsg(struct sUGISMsg *UgisMsg, uint32_t myAddresses) {
	memset(UgisMsg, 0, sizeof(struct sUGISMsg));
	NewMsg2Send = true;
	UgisMsg->Target = myAddresses;  // Jedes BIT steht für eine Adresse 0..31 ==> Device 1 .. 32
	//	printDbgInt("DBG4070 Target Adresses ", UgisMsg->Target, 3);
}

void Msg_Add2Red(struct MELDUNG *Msg, char Token) // Neue Nachricht in Warteschlange
{
	InitUgisMsg(&NewUgisMsg, TargetAddresses);
	NewUgisMsg.cToken = Token;
	DbgRed(Msg);
	NewUgisMsg.msgRec = Msg; //DM170925
	memcpy(&UgisMsgData, &NewUgisMsg, sizeof(struct sUGISMsg));
}

void InitKundenText() {
	//	struct sUGISMsg NewUgisMsg;
	InitUgisMsg(&NewUgisMsg, KundenTextAdresses);
	NewUgisMsg.cToken = T_RText;
	KundenTextAdresses = 0;//an alle? Podcast?
	memcpy(&UgisMsgData, &NewUgisMsg, sizeof(struct sUGISMsg));
}

/*
//DM261204 obsolete
int NewFBFStat()			//  FBF Status aus Interface Teil
{
	char szFBF[8] = "       ";
	//uint8_t i=0;//

	if (NewFBFStat2FBF(szFBF))//FBF-LED zu senden
	{
		InitUgisMsg(&NewUgisMsg, TargetAddresses);
		NewUgisMsg.cToken = T_FBFSTAT;
		strcpy(NewUgisMsg.szFbfData, szFBF);
		memcpy(&UgisMsgData, &NewUgisMsg, sizeof(struct sUGISMsg));
		FBFMsgProcess++;
		//CommTxString(COM1, "\t     UGIS send LED szFBF:");CommTxArr(COM1, szFBF,8);//
		return (true);
	}
	return (false);
}
*/
int NewFBFCmd()			//  FBF Kommand ueber UGISBus weiterleiten
{
	char szFBF[8] = "       ";
	if (NewFBFCmd2BMZ(szFBF, false, 0))
	{
		//CommTxString(COM1, "\t UGIS-Bus: FBF-Taste weiterleiten ");//
		InitUgisMsg(&NewUgisMsg, TargetAddresses);
		NewUgisMsg.cToken = T_FBFCMD;
		strcpy(NewUgisMsg.szFbfData, szFBF);
		memcpy(&UgisMsgData, &NewUgisMsg, sizeof(struct sUGISMsg));
		FBFMsgProcess++;
		return (true);
	}
	return (false);
}

// Kommando wird zum senden vorbereitet
int NewRedCmd() {
	ugisCmd_t myugisCmd2Send;
	ugisCmd_t *pugisCmd2Send = NULL;;

	if (isNnewRedCmd() == false)
		return (false);

	pugisCmd2Send = getCmdFromRedCmdArr();    //DM231016 Pointer to the new Command from the ugisCmd2SendArr
	if (pugisCmd2Send == NULL) {
//		printDbg("§ INF1060 NewRedCmd getCmdFromRedCmdArr pugisCmd2Send ","NULL");
		return (false);
	}

	myugisCmd2Send = *pugisCmd2Send;
//	printDbgHex("§ INF1061 myugisCmd2Send  myTargetDev ",myugisCmd2Send.cmdTarget);

	if (myugisCmd2Send.cmd2Execute == T_IDLE)
		return (false);

//	printDbgHex("§ DBG3426 addUgisUserCmd  myTargetDev ",myugisCmd2Send.cmdTarget);
// 	printDbgHex("§ DBG3426 addUgisUserCmd  cmd2Execute ",myugisCmd2Send.cmd2Execute);  //DM231003
// 	printDbgHex("§ DBG3427 addUgisUserCmd  cmdSub      ",myugisCmd2Send.cmdSub);

 	//	printDbgLevelHex(DebugUGISInfo, "DBG3416 NewRedCmd ugisCmd2Send.cmdTarget ", ugisCmd2Send.cmdTarget);
 	//	printDbgHexCom(COM7,"§ DBG3416 addUgisUserCmd  myTargetDev ",ugisCmd2Send.cmdTarget);
 	//	printDbgHexCom(COM7,"§ DBG3416 addUgisUserCmd  myUgisCmd    ",ugisCmd2Send.cmd2Execute);  //DM231003
	InitUgisMsg(&NewUgisMsg, myugisCmd2Send.cmdTarget);	// Alle Geraete an die gesendet werden soll
	NewUgisMsg.cToken = myugisCmd2Send.cmd2Execute;  	// Bsp.:  T_SETTIME
 	ugisCmd2Send.cmdSub = myugisCmd2Send.cmdSub;
 	ugisCmd2Send.idxBlock = myugisCmd2Send.idxBlock;
 	ugisCmd2Send.szCmdDataLen = myugisCmd2Send.szCmdDataLen;
	memcpy(ugisCmd2Send.szCmdData, myugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);

//	printDbgLevelHex(DebugAlways, "DBG3416 NewRedCmd Target Adresses ", myTarget);

	memcpy(&UgisMsgData, &NewUgisMsg, sizeof(struct sUGISMsg));
	myugisCmd2Send.cmd2Execute = T_IDLE;
	return (true);
}

void CheckForRepeat()   // Pruefen ob eine Meldung noch nicht gesendet wurde 
{
	struct MELDUNG *AktMeldung;

	//printDbg("CHeckR  ","");
	AktMeldung = FirstMessage;
	while (AktMeldung != NULL) {
		if (AktMeldung->AdrArray) {
			SetByte(&AktMeldung->RedStatus, bMsg2Red, ON);
			//printDbg("CHeckA  ","");
		}
		AktMeldung = AktMeldung->next;
	}
}

char Get_StatusA() {
	char Stat = 0x20;

	static bool wasbStatPwrB = false;
	static bool wasbStatPwrA = false;

	// Einmalig ausfuehren
	ONCE({
		if (readMin(&voltage_measures1) > NO_VOLTAGE_LIMIT)
			wasbStatPwrB = true;
		if (readMin(&voltage_measures2) > NO_VOLTAGE_LIMIT)
			wasbStatPwrA = true;
	});

	if (SystemStAktiv())					// BMZErr2  in UGISBus Trace
		Stat |= bStatBMZ;						// Geraet hat FATSTOERUNG(ESPA, FBF, FT...)
	if ((cmdInitA) && (ActChanel == UgisCom1)) {
		cmdInitA = false;
		Stat |= bStatInit;			// Update Aufforderung
	}

	// V1C kann keine Spannung messen -> Wenn eins im System ist, nix VdS-Spannungsmessung
	if (cMyAdr > 1 && HardwareRevision > V1C) {
		// Master signalisieren welche Spannungen vorhanden sind, damit er aufhoert, Kanaele auszumachen, falls eine Spannung fehlt.
		value_t min1 = readMin(&voltage_measures1);
		value_t min2 = readMin(&voltage_measures2);
		if (!wasbStatPwrA && min1 > NO_VOLTAGE_LIMIT) {
			wasbStatPwrA = true;
		} else if (wasbStatPwrA && min1 <= NO_VOLTAGE_LIMIT) {
			wasbStatPwrA = false;
		}
		if (!wasbStatPwrB && min2 > NO_VOLTAGE_LIMIT) {
			wasbStatPwrB = true;
		} else if (wasbStatPwrB && min2 <= NO_VOLTAGE_LIMIT) {
			wasbStatPwrB = false;
		}
		if (wasbStatPwrA)
			Stat |= bStatPwrA;
		if (wasbStatPwrB)
			Stat |= bStatPwrB;
	} else if (HardwareRevision > V1C) {
		// Slave signalisieren, dass VdS-Spannungsueberwachung aktiv ist
		if (GetSetIsVdSSpannungsueberwachung(GET_STATUS, true)) {
			Stat |= bStatPwrA;
			Stat |= bStatPwrB;
		}
	}

	if ((cmdInitB) && (ActChanel == UgisCom2)) {
		cmdInitB = false;
		Stat |= bStatInit;			// Update Aufforderung
	}

	//DM240611  Alles ganz einfach
	if ((GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ) && (true == optBmzActive)) {   //DM240612 Nur eigene BMZ Schnittstelle rueckmelden
			Stat |= bStatBMZErr;//ich habe LeitungsstoerungBMZ
	}

	//printDbgLevelFormat(DebugSensorInfo, "%s. Get_StatusA: bStatPwrA: %s, bStatPwrB: %s\n", cMyAdr == 1 ? "Master an Slave" : "Slave an Master", (Stat & bStatPwrA) ? "gesetzt" : "nicht gesetzt", (Stat & bStatPwrA) ? "gesetzt" : "nicht gesetzt");

	return Stat;
}

char Get_Status2()							// 090606 Brandfallsteuerung in Byte 6 packen
{
	char Stat = 0x00;
	if (devOperatingMode <= opSlave)			// Geraet Arbeitet als Slave
		return Stat;

	if (SM4_DevStatus == T_Master) {
		Stat |= (SM4_BMZ_StatusB);
		if (cSingleUGISBusA) {	//DM100608 BIT fuer Einkanal Betrieb ueber Bus schicken
			Stat |= b_UGISA;
		}
	}
	return Stat;
}

int ChkMsg(struct MELDUNG *Liste)									// Meldungslisten durchsuchen
{
	struct MELDUNG *Hilf;

	Hilf = Liste;
	while (Hilf != NULL) {
		if (Hilf->RedStatus & bMsg2Red)						// Meldung ist zum Senden markiert
		{
			SetByte(&Hilf->RedStatus, bMsg2Red, OFF);
			if (Hilf->RedStatus & bMsgUpDate)				// Meldung ist eine Update Meldung
			{
				Msg_Add2Red(Hilf, T_UPDATE);
				SetByte(&Hilf->RedStatus, bMsgUpDate, OFF);
			} else
				Msg_Add2Red(Hilf, T_DATA);

			if (Hilf->AdrArray) {
				UgisMsgData.Target = Hilf->AdrArray;// Ueberschreiben von Target gesetzt in Msg_Add2Red
				//printDbgInt("DMxx2 ",UgisMsgData.Target,3);
				Hilf->AdrArray = 0;
				//printDbgInt("CHKMSG 2",Hilf->MsgNr,4);
			}

			//printDbgInt("xxRED  ",Hilf->MsgNr,4);

			//			if (Hilf->RedStatus & bMsgDelete)						// Meldung soll nach Verarbeitung gelöscht werden
			//				SetByte(&Hilf->RedStatus, bMsgFree, ON);	// Setzen des loeschbits
			AktUGISBusMsg = Hilf;
			return (true);
		}
		if (Hilf->AdrArray) {
			// printDbgInt("CHKMSG 3",Hilf->MsgNr,4);
			SetByte(&Hilf->RedStatus, bMsg2Red, ON); // Mit Verzoegerung Meldung erneut uebertragen
		}
		Hilf = Hilf->next;
	}
	return (false);
}



char NewData() {
//printDbgCom(COM7,"§ NewData ","*");
	if (UgisMsgData.Target) {
		printDbgLevel(DebugUGISInfo, "DBG3400 NewData ","UgisMsgData");
		return (true);
	}
	if (ChkMsg(FirstMessage)) {
		printDbgLevel(DebugUGISInfo, "DBG3400 NewData ","FirstMessage");
		return (true);
	}
	if (NewRedCmd())	{							// Kommando fuer den Bus existiert
//		printDbgLevel(DebugUGISInfo, "DBG3400 NewData ","NewRedCmd");
		return (true);
	}
	return (false);
}

void CommTxRedTrcArr(uint8_t com, uint8_t Arr[], uint16_t Len) {
#ifdef RTraceSM4Activ
	int i;
	for (i = 0; i < Len; i++) {
		if (UgisCom1 == com) {
			CommTxChar(COM7, 0x41);	// Bei jedem Zeichen wird erst ein A oder B fuer den Kanal gesendet
		} else {
			CommTxChar(COM7, 0x42);
		}
		CommTxChar(COM7, *Arr++);
	}
#endif
}

//------------------------------------------------------------------------------------------------------------------senden
void CommTxRedArr(uint8_t comNr, uint8_t Arr[]) {
	int Anz;
	Anz = Arr[1] + 2;
	CommTxArr((com_t) comNr, Arr, Anz);		// Ausgabe auf den UGISBus
	CommTxRedTrcArr(comNr, Arr, Anz); 		// Trace Ausgabe auf COM 7
}

// Slave Geraet sendet
void sendSlaveRecord(uint8_t Arr[]) {
	Arr[2] = UgisRxData.cFrameNr;				// Frame Nummer setzen
	Set_BCC(Arr, Arr[1]);		// Checksumme setzen

	DbgBus(SM4_SlaveCh, SendArr[4]-0x30, SendArr[5]-0x30, SendArr[3], 'T');
	CommTxRedArr(SM4_SlaveCh, (uint8_t *) Arr);
	//xxxxxxxxxxxxxx
}

// Master Geraet sendet
void sendRecord(uint8_t Arr[]) {
	uint8_t myToken;
	ComToggle++;
	if (SM4_DevStatus == T_Master ) {
		FrameNr++;
	}

	Arr[2] = FrameNr;			// Frame Nummer setzen
	ActFrameNr = FrameNr;
	myToken = Arr[3];

	SlaveFrameNr = SendArr[2];
	if ((Arr[3] != T_DATA ) && (Arr[3] != T_UPDATE ))	// Wenns keine Daten sind ACK Frame Nr ungültig machen
		SlaveFrameNr++;

	Set_BCC(Arr, Arr[1]);

	if (cSingleUGISBusA)
		ComToggle = 0;					// DM100608 Es wird immer nur auf einem Kanal gesendet (Keine Redundanz)

	if ((ComToggle % 2) == 0) {
		ActChanel = UgisCom1;
//		if (Arr[3] != T_ACK ) {						//DM230913 deaktiviert   Master muß auf Antwort warten Ausnahme T_ACK
			COM_Data[0].TransEn = false;
//}
	} else {
		ActChanel = UgisCom2;
//		if (Arr[3] != T_ACK ) {
			COM_Data[1].TransEn = false;
//		}
	}

	if (myToken != T_HB) {
		if ((RelErrStatus & RelErrUGISA) && !(RelErrStatus & RelErrUGISB)) {
			COM_Data[0].TransEn = true;
			COM_Data[1].TransEn = false;
			ActChanel = UgisCom2;
			printDbgCom(COM7,"TRC1000 sendRecord ","UgisCom2");  //DM261001 Optimierung der Datenuebertragung wenn Kanal A oder B gestoert ist
		}
		if ((RelErrStatus & RelErrUGISB) && !(RelErrStatus & RelErrUGISA)) {
			COM_Data[0].TransEn = false;
			COM_Data[1].TransEn = true;
			ActChanel = UgisCom1;
			printDbgCom(COM7,"TRC1000 sendRecord ","UgisCom1");  //DM261001
		}
	}

	DbgBus(ActChanel, Arr[4]-0x30, Arr[5]-0x30, Arr[3], 'T');
	CommTxRedArr(ActChanel, Arr);
	//printDbg("INF0127 sendRecord","T_ACK");

//	printDbgHexCom(COM7,"§ PUGIS1 sendRecord ",3);

	COM_Data[0].TimeoutCnt = 0;			// Timeout neu setzen
	COM_Data[1].TimeoutCnt = 0;			// Timeout neu setzen
}
//------------------------------------------------------------------------------------------------------------------

void SetSendArr(unsigned char Arr[]) {
	SendLen = Arr[1]+2;
	memcpy(SendArr, Arr, SendLen);
}
//------------------------------------------------------------------------------------------------------------------

void Set_MsgHeader(char Token, char Target) {
	memset(MessageToSend, 0, sizeof(MessageToSend));
	DataLenght = 0;
	MessageToSend[DataLenght] = 0x02;						DataLenght++;  		// 0 STX
	MessageToSend[DataLenght] = 0x00;						DataLenght++;			// 1 DATAL
	MessageToSend[DataLenght] = 0x00;						DataLenght++;			// 2 Frame Nr.
	MessageToSend[DataLenght] = Token;					DataLenght++;	  	// 3 Token / Command
	MessageToSend[DataLenght] = 0x30 + cMyAdr;	DataLenght++;			// 4 Quelle
	MessageToSend[DataLenght] = 0x30 + Target;	DataLenght++;	  	// 5 Ziel
	MessageToSend[DataLenght] = SM4_DevStatus;	DataLenght++;			// 6 Device Status Master / Slave
	MessageToSend[DataLenght] = myDevice;				DataLenght++;			// 7 Device model
	MessageToSend[DataLenght] = T_ConfIDLE;			DataLenght++;			// 8 SubCommand
	MessageToSend[DataLenght] = 0x00;						DataLenght++;			// 9 idxBlock Block Nummer wenn es mehrere Bloecke gibt
}

uint8_t getByte(uint16_t myNumber) {	//DM250924 Verhindern das bei 256 Melddungen ein Heartbeat mit 0 gesendet wird
 	if (myNumber < 255) {
		return myNumber;
	} else
		return 255;
}
//------------------------------------------------------------------------------------------------------------------
void GetAckData(unsigned char Target) 		// ACK Telegramm aufbereiten
{
	bool RuheGesendet = false;
	if (ExecRuheStatus > RUHE_IDLE) {										//  DM091018 Ruhebefehl über den Bus schicken
		Set_MsgHeader(T_RUHE, Target);
		 RuheGesendet = true;
//printDbgHex("TRC0421 GetAckData ExecRuheStatus  ",RUHE_REQUESTED);
		ExecRuheStatus = RUHE_IDLE;
	} else {
		Set_MsgHeader(T_ACK, Target);
	}



	MessageToSend[DataLenght] = T_Slave;
	MessageToSend[DataLenght] |= Get_Status2();
	DataLenght++;
	MessageToSend[DataLenght] = Get_StatusA();
	if ((devOperatingMode >= opOnlySlave) && (ExecRuheStatus == RUHE_IDLE) && (!RuheGesendet))	// Geraet ist Master oder Slave
	{																																														//DM261021 Logik verbessert
//printDbgInt("TRC4502 GetAckData Operating Mode ********* ", devOperatingMode, 3);
		// (Hearbeat UND neue Meldung im Puffer)  ODER ( Geraet 0 )
		// Wenn Meldung im Puffer, diese senden
		if ((T_HB == UgisRxData.cToken) && ((NewData()) || (SM4_DevTyp == T_Master )))
		{
//			printDbgCom(COM7,"DBG7600 GetAckData ","bStatMaster");
			MessageToSend[DataLenght] = MessageToSend[DataLenght] |= bStatMaster;    // MasterREQm
			SM4_DevStatus = T_Master;  // Jetzt bin ich Master
			SM4_SlaveTimeout = 0;
//printDbgHex("TRC2003 GetAckData SM4_DevTyp",SM4_DevTyp);
			FrameOK = true;						// Auf dieses ACK gibt es kein Antworttelegram
		}
	}
	DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_AL); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_ST); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_AB); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_BF); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_VA); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_REV); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_TAL); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_ELSE); DataLenght++;
	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;
}

void Get_HB(unsigned char Target) {
	if (ExecRuheStatus > RUHE_IDLE) {										//  DM091018 Ruhebefehl über den Bus schicken
		Set_MsgHeader(T_RUHE, Target);
//	printDbgHex("TRC0425 Get_HB ExecRuheStatus  ",RUHE_REQUESTED);
		ExecRuheStatus = RUHE_IN_PROCESS;
	} else {
		Set_MsgHeader(T_HB, Target);
	}

	MessageToSend[DataLenght]  = SM4_DevStatus;																// 6 Geräte Modus ==> Master oder Slave
	MessageToSend[DataLenght] |= Get_Status2();								DataLenght++;   // 6 Geräte Modus ==> Zusätzlich Status Brandfallsteuerung
	MessageToSend[DataLenght] = Get_StatusA();							  DataLenght++;   // 7 Status ==>
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_AL); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_ST); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_AB); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_BF); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_VA); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_REV); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_TAL); DataLenght++;
	MessageToSend[DataLenght] = getByte(deviceArr[cMyAdr].devAnz_ELSE); DataLenght++;  //DM261020  plus 2 Byte FBF Status
	MessageToSend[DataLenght] = (uint8_t)(StateFbfLedBits & 0x00FF); DataLenght++;
	MessageToSend[DataLenght] = (uint8_t)(StateFbfLedBits >> 8); DataLenght++;
	if (cMyAdr == 1 && MessageToSend[3] == T_HB) {
		WriteFbfKeyAck(MessageToSend + DataLenght);
		DataLenght += FBF_KEY_ACK_SIZE;
	}
	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;
}

//---------------------------------------------------------------------------------
void prepareCmdParmeter(char Token, char cTargetBMZ) {
	Set_MsgHeader(Token, cTargetBMZ);
	MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
	MessageToSend[T_PosSubCmd+1] = ugisCmd2Send.idxBlock;     // Blocknummer
	memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
	DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
}

//Sende Daten holen
void Get_Msg2Send(struct sUGISMsg *UgisMsg, unsigned char cTargetBMZ) {

	char sz_MyGruppe[12] = "00000000000";
	char sz_MyMelder[4] = "0000";
	char sz_MyText1[21] = "                    ";
	char sz_MyText2[21] = "                    ";
	char sz_MyText3[21] = "                    ";
	//struct MELDUNG *SuchItem;
	//char hilf[2] = " ";
	char sTime[9];
	long tmpTime;
	unsigned char tmpDStatus;  // ##DM100506 
	struct MELDUNG *myMsgRec;

	if (T_FBFSTAT == UgisMsg->cToken)// FBF Status aus Array holen und im UGISBus senden
	{
		Set_MsgHeader(T_FBFSTAT, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], UgisMsg->szFbfData, 7);
		DataLenght = DataLenght + 7;
	}

	if (T_FBFCMD == UgisMsg->cToken)	// ##DM_SIT  (SM4 mit FBF oder SIT mit FBF) FBF Commando im UGISBus senden
	{

		//CommTxString(COM1, "\tFBF-Taste von UGISBus ");//
		Set_MsgHeader(T_FBFCMD, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], UgisMsg->szFbfData, 7);
		DataLenght = DataLenght + 7;
	}

	if (T_RText == UgisMsg->cToken)							// Ruhetext senden an alle oder Proadcast?
	{
		Set_MsgHeader(T_RText, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], DispKundenText.line0, 20);
		DataLenght = DataLenght + 20;
		memcpy(&MessageToSend[DataLenght], DispKundenText.line1, 20);
		DataLenght = DataLenght + 20;
		memcpy(&MessageToSend[DataLenght], DispKundenText.line2, 20);
		DataLenght = DataLenght + 20;
	}

	if (T_REBOOT == UgisMsg->cToken)												//  Reboot Kommando  ==>  UGISBus
	{
		printDbgLevel(DebugUGISInfo, "DBG1007 Get_Msg2Send ","T_REBOOT");
		prepareCmdParmeter(T_REBOOT, cTargetBMZ);
/*
		Set_MsgHeader(T_REBOOT, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	if (T_DEVCMD == UgisMsg->cToken)												//  DEVCMD Kommando  ==>  UGISBus
	{
		printDbgLevel(DebugUGISInfo, "DBG1008 Get_Msg2Send ","T_DEVCMD");
		prepareCmdParmeter(T_DEVCMD, cTargetBMZ);
/*
		Set_MsgHeader(T_DEVCMD, cTargetBMZ);
		MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	if (T_SETTIME == UgisMsg->cToken)												//  RTC  ==>  UGISBus
	{
//		printDbgLevel(DebugAlways, "DBG3404 Get_Msg2Send ","T_SETTIME");
		printDbgLevelHex(DebugUGISInfo, "DBG3404 cTargetBMZ ",cTargetBMZ);
		prepareCmdParmeter(T_SETTIME, cTargetBMZ);
/*
		Set_MsgHeader(T_SETTIME, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	if (T_COUNTER == UgisMsg->cToken)												//
	{
//		printDbg("DBG1008 Get_Msg2Send ","T_COUNTER");
		prepareCmdParmeter(T_COUNTER, cTargetBMZ);
/*
		Set_MsgHeader(T_COUNTER, cTargetBMZ);
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	//  Master ==> Slave


	if (T_CMD2UGIS == UgisMsg->cToken)											//  CMD senden  ==>  UGISBus
	{
	printDbgLevel(DebugUGISInfo, "DBG3408 Get_Msg2Send ","T_CMD2UGIS");
	prepareCmdParmeter(T_CMD2UGIS, cTargetBMZ);
/*
	Set_MsgHeader(T_CMD2UGIS, cTargetBMZ);
		MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
		MessageToSend[T_PosSubCmd+1] = ugisCmd2Send.idxBlock;     // Blocknummer
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	if (T_CONFREAD == UgisMsg->cToken)											//  SysconPro Read Configuration  ==>  via UGISBus
	{
		//DBG34xx	printDbg("DBG3408 Get_Msg2Send ","T_CONFREAD");
		prepareCmdParmeter(T_CONFREAD, cTargetBMZ);
/*
		Set_MsgHeader(T_CONFREAD, cTargetBMZ);
		MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
		MessageToSend[T_PosSubCmd+1] = ugisCmd2Send.idxBlock;     // Blocknummer
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}
	//  Slave ==> Master
	if (T_CONFTRANSMIT == UgisMsg->cToken)								  //  Transmit Conf data to device via UGISBus To SysconPro (T_CONFREAD)
	{
		//printDbg("DBG1009 Get_Msg2Send ","T_CONFTRANSMIT");
		prepareCmdParmeter(T_CONFTRANSMIT, cTargetBMZ);
/*
		Set_MsgHeader(T_CONFTRANSMIT, cTargetBMZ);
		MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
		MessageToSend[T_PosSubCmd+1] = ugisCmd2Send.idxBlock;     // 9 ==> aktueller Block Index
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
		printDbgLevel(DebugUGISInfo, "DBG1009 Get_Msg2Send ","T_CONFTRANSMIT");
		printDbgLevelInt(DebugUGISInfo, "DBG1010 Index ",ugisCmd2Send.idxBlock,2);
	}
	//  Master ==> Slave
	if (T_CONFWRITE == UgisMsg->cToken)										//  SysconPro Write Configuration  ==>  UGISBus
	{
		//printDbg("DBG1010 Get_Msg2Send ","T_CONFWRITE");
		prepareCmdParmeter(T_CONFWRITE, cTargetBMZ);
/*
		Set_MsgHeader(T_CONFWRITE, cTargetBMZ);
		MessageToSend[T_PosSubCmd] = ugisCmd2Send.cmdSub;         // 8 ==> subcmd
		MessageToSend[T_PosSubCmd+1] = ugisCmd2Send.idxBlock;     // Blocknummer
		memcpy(&MessageToSend[DataLenght], ugisCmd2Send.szCmdData, ugisCmd2Send.szCmdDataLen);
		DataLenght = DataLenght + ugisCmd2Send.szCmdDataLen;
*/
	}

	//	if ((T_DATA == UgisMsg->cToken) || (T_DATA == UgisMsg->cToken)) {
	if ((T_DATA == UgisMsg->cToken) || (T_UPDATE == UgisMsg->cToken)) {
		myMsgRec = UgisMsg->msgRec;
		strcpy(sz_MyGruppe, myMsgRec->szGruppe);
		strcpy(sz_MyMelder, myMsgRec->szMelder);
		memcpy(sz_MyText1, myMsgRec->szText1, 20);
		memcpy(sz_MyText2, myMsgRec->szText2, 20);
		memcpy(sz_MyText3, myMsgRec->szText3, 20);
		tmpTime = myMsgRec->TimeStamp;
		tmpDStatus = myMsgRec->cDStatus;
		if (myMsgRec->RedStatus & bMsgDelete)	// Meldung soll nach Verarbeitung gelöscht werden
			SetByte(&myMsgRec->RedStatus, bMsgFree, ON);	// Setzen des loeschbits

		itoa(tmpTime, sTime, 16);
		// printDbg("sTime  ",sTime);
		Leding0(sTime, 8);

		//	Set_MsgHeader(T_DATA, UgisMsg->cTarget);
		Set_MsgHeader(UgisMsg->cToken, cTargetBMZ);
		if (tmpDStatus)
			SetByte(&MessageToSend[DataLenght - 1], tmpDStatus, ON); //DM100506 Byte 11 aus Header wird missbraucht

		MessageToSend[DataLenght] = myMsgRec->cModus;
		DataLenght++; // 12 Modus
		memcpy(&MessageToSend[DataLenght], sz_MyGruppe, 11);		DataLenght = DataLenght + 11;
		memcpy(&MessageToSend[DataLenght], sz_MyMelder, 3);			DataLenght = DataLenght + 3;
		MessageToSend[DataLenght] = 0x41;												DataLenght++;
		memcpy(&MessageToSend[DataLenght], sz_MyText1, 20);			DataLenght = DataLenght + 20;
		memcpy(&MessageToSend[DataLenght], sz_MyText2, 20);			DataLenght = DataLenght + 20;
		memcpy(&MessageToSend[DataLenght], sz_MyText3, 20);			DataLenght = DataLenght + 20;
		memcpy(&MessageToSend[DataLenght], sTime, 8);						DataLenght = DataLenght + 8;
	}
	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;
}

void GetD_HB_Master()  // Telegramm um SM4 0  wieder zum Master zu machen
{
	Get_HB(0x01);			// HB zum Master
	SetSendArr(MessageToSend);
}

uint8_t NextBMZ(unsigned long val)// Fuer jedes Geraet gibt es ein BIT (4 Byte)
{
	unsigned char i;
	long x = 1;
	for (i = 1; i < 32; i++)										// Pruefen ob ein BIT gesetzt ist
	{
		if (val & x)
			return i;
		x <<= 1;
	}
	return 0;
}

void nextData()						// naechste Sendedaten holen
{
	char count;

	//	printDbg("INF0140 ","");
	if ((SM4_DevTyp == T_Slave ) && (SM4_SlaveTimeout > 16))	// Nach max 17 sec wird wieder an Master uebergeben
	{
		GetD_HB_Master();
		FrameCount = 0;
		return;
	}

	//	printDbgInt("INF0128 FrameCount A ",FrameCount,2);
	//printDbgInt("INF0150 ", StartCount, 3);
	/*	if (StartCount < 6)												// Die ersten 5 Sek nichts schicken
		return;
	 */
//CommTxString(COM1,"\tCheck");//
	if (StartUpCount > 4)								// DM261014 Nur wenn 4 ACK aus dem UGIS-Bus empfangen geht es weiter
	if (!UgisMsgData.Target)								// !=0 Aktuelle MSG ist noch nicht an alle BMZ gesendet
		if (!ChkMsg(FirstMessage))					// !=0 Pruefe ob neue MSG im Alarmspeicher
//DM261204 obsolete			if (!NewFBFStat())								// !=0 Pruefe ob neuese FBF Status Kommando existiert
				if (!NewFBFCmd())								// !=0 Pruefe ob neuese FBF Kommando existiert
					if (!NewRedCmd())								// !=0 Pruefe ob neuese Kommando fuer den Bus existiert
						if (KundenTextAdresses)
							InitKundenText();						// Pruefe Kundentext
	//					 else
	//					 	CheckForRepeat();  // Pruefen ob Meldung widerholt werden muß

	//	printDbgInt("INF0128 FrameCount D ",FrameCount,2);

	if ((UgisMsgData.Target) && (MsgSendCount < MsgSendMaxCount))		// Wenn Meldung im Puffer, diese senden
	{
//DBG34xx			printDbgInt("INF0170 UgisMsgData Zieladressen", UgisMsgData.Target, 3);
// printDbgHex("DBG5023 Zieladressen ",UgisMsgData.Target);
		MsgSendCount++;
		CurrentTargetBMZBin = NextBMZ(UgisMsgData.Target);
		Bit2Long(&UgisMsgData.Target, CurrentTargetBMZBin, OFF);
//if (deviceArr[CurrentTargetBMZBin].State & RelErrUGISA + RelErrUGISB) {		//DM231102 Keine Nachrichten Geraete mit UGISBUS Stoerung auf beiden Kanaelen
		if ((deviceArr[CurrentTargetBMZBin].State & (RelErrUGISA | RelErrUGISB)) == (RelErrUGISA | RelErrUGISB)) {		//DM260617 Nur wenn beide Bits gesetzt sind
			printDbgLevelHex(DebugUGISInfo, "ERR9820 nextData Kein Senden UGISBUS Stoerung Gerät ",CurrentTargetBMZBin);
			return;
		}

		if (NewMsg2Send)// Neue Meldung im Puffer wird an das erste Geraet gesendet
		{
			NewMsg2Send = false;
// printDbgHex("DBG5024 nextData Zieladresse ",CurrentTargetBMZBin);
			Get_Msg2Send(&UgisMsgData, CurrentTargetBMZBin);
		} else						// Aktuelle Meldung wird an alle weiteren Geraete gesendet
		{
			MessageToSend[5] = 0x30 + CurrentTargetBMZBin;	  // 5 Ziel
		}
		SetSendArr(MessageToSend);
		SlaveNewData = 1;
	} else							// Ansonsten Heartbeat senden
	{
		MsgSendCount = 0;
//	printDbgHex("INF0180 nextData AktHeartbeat ",AktHeartbeat);
		if (SM4_DevTyp == T_Master) {
			//printDbgInt("INF0120 AktHeartbeat A ", AktHeartbeat, 2);
			HB_Ch_Change = !HB_Ch_Change;
			if (HB_Ch_Change) {
				count = AktHeartbeat;
				count++;
				if (deviceArr[count].devAddress != NoDevice)
					AktHeartbeat = count;
				else {
					CheckRedStoerung();
					AktHeartbeat = 2;
					SM4_BMZ_StatusA = 0;
					SM4_BMZ_StatusB = 0;
					FatStoerung = 0;			// Erstes Geraet  Gesamtstoerung zuruecksetzen
				}
				//printDbgInt("INF0122 ", HB_Ch_Change, 2);
			}
			//printDbgInt("INF0124 Adr B ", AktHeartbeat, 2);
			Get_HB(deviceArr[AktHeartbeat].devAddress);
			//printDbgInt("INF0125 *********A ",MessageToSend[1],3);
			SetSendArr(MessageToSend);
			//printDbgInt("INF0126 *********B ",SendArr[1],3);
		} else {
			//printDbgInt("INF0128 ",1234,2);
			GetD_HB_Master();
		}
	}
	FrameCount = 0;
}

int sendDeviceData(ugisCmd_t *myCmdAnswer) 		//  Antwort Telegramme, ansonsten wird ACK Telegramm gesendet
{
	uint8_t myTarget;

	myTarget = NextBMZ(myCmdAnswer->cmdTarget);
	Bit2Long(&myCmdAnswer->cmdTarget, myTarget, OFF);
	Set_MsgHeader(myCmdAnswer->cmd2Execute, myTarget);

//	sprintf(dbg_msg, "INF3008 sendDeviceData CMD %02XH SubCmd %02XH to device %d ParamsLength %d", myCmdAnswer->cmd2Execute, myCmdAnswer->cmdSub, myCmdAnswer->cmdTarget, myCmdAnswer->szCmdDataLen);
//	printDbg(dbg_msg,"");

	MessageToSend[T_PosSubCmd] = myCmdAnswer->cmdSub;
	MessageToSend[T_PosSubCmd+1] = myCmdAnswer->idxBlock;
	memcpy(&MessageToSend[DataLenght], myCmdAnswer->szCmdData, myCmdAnswer->szCmdDataLen);
	DataLenght = DataLenght + myCmdAnswer->szCmdDataLen;

	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;

	SetSendArr(MessageToSend);
	sendSlaveRecord((uint8_t *) SendArr);
	myCmdAnswer->cmd2Execute = T_IDLE;
	return (true);
}

void Send_FBFCMD(char *szFBF) //  FBF Command via UGISBus an SM4 senden
{
	uint8_t len = szFBF[0] == 'K' ? FBF_KEY_CMD_SIZE : FBF_KEY_CMD_LEGACY_SIZE;
	//CommTxString(COM1, "\tsend FBF-Taste UGISBus ");//
	Set_MsgHeader(T_FBFCMD, UgisRxData.cDevSource);
	memcpy(&MessageToSend[DataLenght], szFBF, len);
	DataLenght = DataLenght + len;

	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;

	SetSendArr(MessageToSend);
	sendSlaveRecord((uint8_t *) SendArr);
}

/*
//DM261204 obsolete

void Send_FBFLED(char *szFBF) //  FBF LED Status via UGISBus an Geraete senden
{
	uint8_t len = 7;
	Set_MsgHeader(T_FBFSTAT, UgisRxData.cDevSource);
	memcpy(&MessageToSend[DataLenght], szFBF, len);
	DataLenght = DataLenght + len;

	MessageToSend[DataLenght] = 0x03;
	MessageToSend[1] = DataLenght;

	SetSendArr(MessageToSend);
	sendSlaveRecord((uint8_t *) SendArr);

	//CommTxString(COM1, "\tFBF-LED versenden(2)");for(i=0;i<5;i++)CommTxChar(COM1, szFBF[i]);//
}
*/

bool retFbfCmd() {							// Return FBF Command FBF Kommando existiert dann senden
	char szFBF[FBF_KEY_CMD_SIZE] = "       ";
	bool heartbeat = UgisRxData.cToken == T_HB && UgisRxData.cDevTarget == cMyAdr;
	if (UgisRxData.cDevSource == 1 &&
	    NewFBFCmd2BMZ(szFBF, heartbeat, UgisRxData.cFrameNr)) {
		printDbgLevelFormat(DebugUGISInfo, "INF2141 FBF Cmd %.7s\n", szFBF);
		Send_FBFCMD(szFBF);
		return true;
	}
	return false;
}

/*
//DM261204 obsolete
bool retFbfLed() {							// Return FBF Led's FBF Leds im UGIS Bus verteilen
	char szFBF[8] = "       ";    // 1Byte Array Nr,  2 Byte Element Nr, 2 Byte Element Zustand, 2 Byte Frei (evt. Adresse )
	if(NewFBFStat2FBF(szFBF)) {   //SH231220 auch LEDs in Tasten auch wenn keine BMZ dran		senden Slave
		printDbgLevel(DebugUGISInfo, "INF2142 FBF LED szFBF",szFBF);
		Send_FBFLED(szFBF);
		return true;
	}
	return false;
}
*/

bool retConfigData() {							// Return Configuration Data
	if ((ugisCmdAnswer.cmd2Execute != T_CONFTRANSMIT) && (ugisCmdAnswer.cmd2Execute != T_CONFRESULT))
		return (false);
	sendDeviceData(&ugisCmdAnswer);
	ConfigDataGesendet = 1;				// Konfig Daten sind gesendet
	return true;
}

bool retSlaveCmd() {							// Return Command from Slave instead ACK
	if (ugisReturnCmd.cmd2Execute != T_CMDRETURN)
		return (false);
	sendDeviceData(&ugisReturnCmd);
	ConfigDataGesendet = 1;				// Konfig Daten sind gesendet
	return true;
}

bool retAcknowledge() {							// Return Acknowledge
	GetAckData(UgisRxData.cDevSource);
	//				DbgBus(SM4_SlaveCh, MessageToSend[4], MessageToSend[5], MessageToSend[3], 'T');
	SetSendArr(MessageToSend);
	//printDbg("INF0120 SM4_SlaveCmd","T_ACK");
	//				CommTxRedArr(SM4_SlaveCh, (uint8_t *) MessageToSend);
	sendSlaveRecord((uint8_t *) SendArr);
	return false;
}

void TransmitRED(void) {
	if (StartCount < 5)	{											// Die ersten 4 Sek nichts schicken
		//		printDbg("DBG1046 Start Delay","");
		return;
	}

	if (SendDelayCount < SendDelayTime) // ca 80 ms Verzoegern nach erhaltenem Telegramm
		return;

	//printDbgInt("INF0210 ", SM4_SlaveCmd, 2);
	if ((COM_Data[0].TransEn != true) || (COM_Data[1].TransEn != true)) {
//		printDbg("DBG2141 TransmitRED TransEn "," FALSE ");
		return;
	}

	//printDbgInt("INF0220 ", SM4_SlaveCmd, 2);
	if (T_Slave == SM4_DevStatus)		// SM4 ist Slave
	{																// DM250708 Logik ueberarbeitet  Antwort auf empfangenes Telegramm
		if (T_ACK == SM4_SlaveCmd) {  // Auf Telegramm antworten (Acknowledge senden)
			if (!retFbfCmd()) 					// !=0   FBF Kommando gesendet
//DM261204 obsolete				if (!retFbfLed()) 				// !=0   FBF Led gesendet
					if (!retConfigData()) 	// !=0   Konfig Daten gesendet
						if (!retSlaveCmd()) 	// !=0   Slave CMD gesendet
							retAcknowledge();			// Send ACK zurueck

			//****************************************************
			if (SM4_SlaveCh == UgisCom1)
				ComToggle = 0;
			else
				ComToggle = 1;
			COM_Data[0].TimeoutCnt = 0;			// Timeout neu setzen
			COM_Data[1].TimeoutCnt = 0;			// Timeout neu setzen
		}
		SM4_SlaveCmd = T_IDLE;
		SendDelayCount = 1;
		return;
	}

	if ((SM4_DevTyp != T_Master ) && (SlaveTransErrCount > 6))// 090812 Wenn Slave nicht senden kann
	{																		// Slave konnte Telegramm nicht senden
		//printDbg("INF0260 ","");
		SlaveTransRepCount++;
		//printDbgInt("STRC",SlaveTransRepCount,5);
		SlaveTransErrCount = 0;							// Zurücksetzen für naechsten 3 Versuche
		if (SlaveTransRepCount < SlaveTransRepMax) {
			GetD_HB_Master();									// Ich gebe auf und sende HB zum Master
			FrameOK = false;
			sendRecord((uint8_t *) SendArr);
			SendDelayCount = 1;
			if (SlaveNewData == 1) {
				SlaveNewData = 0;
				if (AktUGISBusMsg != NULL) {
					Bit2Long(&AktUGISBusMsg->AdrArray, CurrentTargetBMZBin, ON); // Konnte nicht gesendet werden
					// printDbgInt("Repeat",AktUGISBusMsg->FATStatus,2);
				}
				if (FBFMsgProcess < 5) // Max 5 mal FBF Status senden
				{
					ArrFBFData[FBFActArrNr].FBFInProcess = true; // Aus nicht verarbeitet auf nicht verarbeitet setzen
				} else
					FBFMsgProcess = 0;		// Meldung wird nach 5 Fehlversuchen verworfen
			}
			return;
		} else {
			// printDbg("WEITER","------");
			SlaveTransRepCount = 0;
			FrameCount = 6;
			FBFMsgProcess = 0;
		}
	}

//printDbgHexCom(COM7, "DBG5901 TransmitRED SendArr[3] ", SendArr[3]);
	//	if ((FrameOK == true) || (FrameCount > 5)) 	// Bestaetigt oder 6 Fehlversuche bei altem FAT5 wegen synchronization
//	if ((FrameOK == true) || (FrameCount > FrameMaxErrCount)) 	// Bestaetigt oder 4 Fehlversuche
																																// DM231031 Beim Heartbeat pro Kanal nur einmal senden
	if ((FrameOK == true) || (FrameCount > FrameMaxErrCount) || ((FrameCount > 1) && (SendArr[3] == T_HB)) ) 	// Bestaetigt oder 4 Fehlversuche
	{
		//		if (FrameCount > 1) {
		//			printDbgInt("INF0123 ", FrameCount, 3);
		//		}
		nextData();
		SlaveTransErrCount = 0;
		//printDbgInt("B_TAIL",Msg_Tail,3);
	} else
		HB_Ch_Change = false;	// Probleme auf einem Kanal deshalb kein extra HB auf anderem Kanal

	FrameCount++;
	if (SM4_DevTyp != T_Master)		// 081218 Wenn Slave nicht senden kann
	{
		SlaveTransErrCount++;
	}
	FrameOK = false;

	//printDbgInt("INF7126 *********C ",SendArr[1],3);
	if (FrameCount > 1) {
		//		printDbgInt("INF0124 ", FrameCount, 3);
	}

	sendRecord((uint8_t *) SendArr);
	SendDelayCount = 1;
}

void CheckBus(void)											// Address Check during initialisation
{
	if (Adr_Chk_Wait >= Adr_Chk_Time)
	{
		AdrChkRunning = false;						// Address check ended
		//erst spaeter LEDs aus
	}
	//else: waehrend Pruefung: blink(siehe Adr_Check()
	Adr_Chk_Wait++;
}

static void SetBitState(uint8_t *state, uint8_t bit, bool set) {
    if (set) {
        *state |= bit;
    } else {
        *state &= ~bit;
    }
}

void onTimerUGISBus(void)  // alle 10 ms
{
	uint8_t i = 0;
	int Ch1Err = 0;
	int Ch2Err = 0;

	if (drahtbruch_ugis_timeout != 0xFFFF) {
		drahtbruch_ugis_timeout++;
		if (drahtbruch_ugis_timeout > 150 && GetSetIsVdSSpannungsueberwachung(GET_STATUS, NULL))
			setVdSSpannungsueberwachung('0', false);		// Spannungsmessung stoppen, evtl. hat Slave keine Spannung mehr
	}

	for (i = 0; i < 2; i++) {
		COM_Data[i].TimeoutCnt++;
//		if (COM_Data[i].TimeoutCnt > 40)  // nach 40 * 10 ms = 400 ms muß Antwort da sein
		if (COM_Data[i].TimeoutCnt > 50)  // DM230905  nach 50 * 10 ms = 500 ms muß Antwort da sein
//			if (COM_Data[i].TimeoutCnt > 100)  // DM230925  nach 100 * 10 ms = 1 s muß Antwort da sein zum testen benutzt
		{													// ansonsten wird Schnittstelle freigegeben

//	printDbgHexCom(COM7,"§ PUGIS2 onTimerUGISBus ",i);
//			printDbgInt("§ C1",i,2);
			ClearUGISBus(i);				//   onTimerUGISBus  Timeout
		}
	}

	SendDelayCount++;

	if (UGIS_FBFCMD_Timeout > 0) {				//DM260220 FBF Tasten Prellschutz aufheben
		UGIS_FBFCMD_Timeout--;
		if (UGIS_FBFCMD_Timeout == 0) {
			strcpy(szLastFbfCmd,"       ");
		}
	}

	t_TimerCnt++;
	if (t_TimerCnt < 100) {
		return;
	}
	t_TimerCnt = 0;    // Ab hier jede sec

	//printDbg("§ ","");

	if ((SM4_DevTyp == T_Master ) && (SM4_DevStatus == T_Slave )) {
		SM4_MasterTimeout++;
		if (SM4_MasterTimeout > 20)	// Nach max 20 sec wird Geraet 0 automatisch der Master
		{
			printDbgLevel(DebugError, "DBG7778 onTimerUGISBus SM4_MasterTimeout","===========================");
			SM4_DevStatus = T_Master;
			SM4_MasterTimeout = 0;
		}
	}

	if (Adr_Chk_Wait <= Adr_Chk_Time) // Address Check  ersten 5 sek nichts machen
	{
		CheckBus();
		return;
	}

	if (StartCount == 10) {		//DM260409 10Sec nach Start
			checkUgisContent();
		}

	if (StartCount < 100)
		StartCount++;

	if ((SM4_DevTyp == T_Slave ) && (SM4_DevStatus == T_Master )) {
		SM4_SlaveTimeout++;
		if (SM4_SlaveTimeout > 18)		// Nach max 18 sec wird SM4 Slave wieder Slave
		{
			printDbgLevel(DebugError, "DBG7778 onTimerUGISBus SM4_SlaveTimeout","===========================");
			//printDbgCom(COM7,"DBG7778 SM4_SlaveTimeout","===========================");
			SM4_DevStatus = T_Slave;
			SM4_SlaveTimeout = 0;
		}
	}

	for (i = 1; i <= deviceAnz; i++) {
		if (myDeviceDataRec->devAddress != i)  // Nicht meine eigene Adresse pruefen
		{
			if (cSingleUGISBusA)
				deviceArr[i].Ch2_Time = 0;	// DM100608 Keine Redundanz Kanal B (COM5) immer OK

			if (deviceArr[i].Ch1_Time < UgisDeviceTimeout) { // dynamisch
				deviceArr[i].Ch1_Time++;
//printDbgInt("DBG5022 onTimerUGISBus Ch1_Time ",deviceArr[i].Ch1_Time,3);
				SetByte(&deviceArr[i].State, RelErrUGISA, OFF);// Error BIT fuer UGISBus Stoerung setzen
			} else {
				SetByte(&deviceArr[i].State, RelErrUGISA, ON);	// Error BIT fuer UGISBus Stoerung setzen
				Ch1Err = true;
				//printDbgInt("ERR8401 CH1 Err Device",i,3);
			}

			if (deviceArr[i].Ch2_Time < UgisDeviceTimeout) { // dynamisch
				deviceArr[i].Ch2_Time++;
//printDbgInt("DBG5022 onTimerUGISBus Ch2_Time ",deviceArr[i].Ch2_Time,3);
				SetByte(&deviceArr[i].State, RelErrUGISB, OFF);// Error BIT fuer UGISBus Stoerung setzen
			} else {
				SetByte(&deviceArr[i].State, RelErrUGISB, ON);	// Error BIT fuer UGISBus Stoerung setzen
				Ch2Err = true;
			}
		}
	}

	if (Ch1_TimeTick < 0xFF)
		Ch1_TimeTick++;

	if (Ch2_TimeTick < 0xFF)
		Ch2_TimeTick++;

	if (LastAccess_Tick < 0xFF)
		LastAccess_Tick++;

	if (cSingleUGISBusA)
		Ch2_TimeTick = 0;						// DM231006 Keine Redundanz Kanal B immer OK

	const bool ch1Timeout = (Ch1_TimeTick > UgisDeviceTimeout);
	const bool ch2Timeout = (Ch2_TimeTick > UgisDeviceTimeout);

	const bool ch1Error = ch1Timeout || Ch1Err;
	const bool ch2Error = ch2Timeout || Ch2Err;

	const bool ch1UgisBusTimeout = (Ch1_TimeTick > UgisBusTimeout); // DM261028 Kurzer Timeout um nach OK die Daten Neu anzufordern
	const bool ch2UgisBusTimeout = (Ch2_TimeTick > UgisBusTimeout);

	/* UGIS Kanal 1 */
	SetBitState(&myDeviceDataRec->State, DEV_TimeOutCh1, ch1Timeout);
	SetBitState(&myDeviceDataRec->State, DEV_ErrCh1,     ch1Error);
	SetByte(&RelErrStatus, RelErrUGISA, ch1Error ? ON : OFF);


	/* UGIS Kanal 2 */
	SetBitState(&myDeviceDataRec->State, DEV_TimeOutCh2, ch2Timeout);
	SetBitState(&myDeviceDataRec->State, DEV_ErrCh2,     ch2Error);
	SetByte(&RelErrStatus, RelErrUGISB, ch2Error ? ON : OFF);

	bool adrReachable = (LastAccess_Tick <= UgisDeviceTimeout);
	if (adrReachable != Adr_StatusPrevious) {										 //	DM260220 nicht jedesmal Adr_StatusPrevious aufrufen (Timing Probleme da innerhalb eines Interrupts)
	    if (!adrReachable) {
//	        printDbgHex("DBG5501 ******** ", ERR_ADR_FAIL);
	        GetSetResetIFStatus(SET_STATUS, ERR_ADR_FAIL);				// RED Bus Geraet wird nicht angesprochen
	    } else {
//	        printDbgHex("DBG5502 ******** ", ERR_ADR_FAIL);
	        GetSetResetIFStatus(RESET_STATUS, ERR_ADR_FAIL);			// RED Bus Geraet wird angesprochen
	    }
	    Adr_StatusPrevious = adrReachable;
	}

	if (myDeviceDataRec->State != myDeviceDataRec->StateOld)  // Meldung ausgeben
	{
		//Leitungsstoerung UGIS erkannt:
//		const bool chTimeOut = (myDeviceDataRec->State & (DEV_TimeOutCh1 | DEV_TimeOutCh2)) != 0;    // Ist war wenn einer der beiden Timeouts gesetzt ist

//		printDbgHex("TRC1010 onTimerUGISBus myDeviceDataRec->State myDeviceDataRec->State ",myDeviceDataRec->State);

		myDeviceDataRec->StateOld = myDeviceDataRec->State;
		if (myDeviceDataRec->State & DEV_ErrCh1) {
			SetCh1Stoerung();
		} else {
			ClearCh1Stoerung();
		}

		if (myDeviceDataRec->State & DEV_ErrCh2) {
			SetCh2Stoerung();
		}	else {
			ClearCh2Stoerung();
		}

		if ((myDeviceDataRec->State & DEV_ErrCh1) && ((myDeviceDataRec->State & DEV_ErrCh2 ) || cSingleUGISBusA))  // Channel A und (Chanel B oder SingleBus)
		{
			GetSetResetIFStatus(SET_STATUS, ERR_UGIS);
		} else {
//			printDbgHex("TRC1020 onTimerUGISBus ERR_UGIS geht chTimeOut ",chTimeOut);
			GetSetResetIFStatus(RESET_STATUS, ERR_UGIS);
		}
	}

//	printDbgHex("TRC1021 ch1UgisBusTimeout ", ch1UgisBusTimeout);
	if ((ch1UgisBusTimeout) && ((ch2UgisBusTimeout) || cSingleUGISBusA))  // DM261028 Kurzer Ausfall des UGIS Bus
	{
		if (UGIS_Stoerung == false) {
//			printDbg("§ TRC1022 onTimerUGISBus chUgisBusTimeout Kommt ","**********");
		}
		UGIS_Stoerung = true;
	} else {
//			printDbgHex("TRC1020 onTimerUGISBus ERR_UGIS geht chTimeOut ",chTimeOut);
		if (UGIS_Stoerung == true) {    												//DM261009 Nach UGIS-Bus Stoerung ==> Daten neu anfordern mit IntReq
//			printDbg("§ TRC1023 onTimerUGISBus chUgisBusTimeout Geht  ","**********");
			cmdInitHBCount = 10;
			cmdInitDone = false;
			if (cMyAdr != 1) {				// Wenn es nicht der Master ist werden alle Meldungen gelöscht und neu angefordert
				ZentralenResetRed(1);
			}
		}
		UGIS_Stoerung = false;
	}
}

void InitRedUnitExtern(void) {
}

void InitRedFBF(void)	//FBF-B
{
}

void InitRedSIT(void) {
}

void InitRedFBF_D(void)	//Muster: SIT  SH171116 überarbeitet
{
}

void InitRedBox(void)	//geä  SH20160815 auch sauber Standalone/Master/Slave (Meldungen sauber löschen)
{
}

void InitUGISBus(void) {
	int i;
	uint8_t AdrFirst = 0;
	uint8_t AdrLast = 0;
	uint8_t myContent = 0;

#ifdef BMZ_AlterRedBus
	InitAlterRedbus();
	return;//folgendes weglassen!
#endif




	/*
	 myDeviceDataRec->Address 	eigene Adresse in ASCII
	 MyAdr 							eigene Adresse in ASCII
	 cMyAdr 							eigene Adressein hex nur fuer Cursoranzeige
	 deviceAnz 					Anz. weitere UGISBus-Tln. in hex
	 */

	if (true == fastStartActive)	// Schnellstart
		Adr_Chk_Wait = 3;//SH260225 war 4: LEDs blinkten weiter

	cMyAdr = deviceConfig->cUGISAdr;
	if (false == optUGISBusActive) {				//DM230925 Kein UGIS Bus Betrieb
		devOperatingMode = opStandAlone;
		ClearCh1Stoerung();
		ClearCh2Stoerung();

		myContent = 1;											// Geraete Art ermitteln
		if (myDevice == devFBT_FT)
			myContent = 3;
		if (myDevice == devFBF_FT)
			myContent = 2;
		if (UgisDeviceContent != myContent) {  //Wenn noch nicht gespeichert dann speichern
			UgisDeviceContent = myContent;
			progData.prgUgisContent = UgisDeviceContent;
			writeprogData();							// Geraetestatus vom UgisBus speichern
		}
		return;
	}

	//Init COM
	InitCom(UgisCom1, br9600, paNone, db8, sb1);			//	UgisCom1  ==>  COM4  ==>  Channel A
	InitCom(UgisCom2, br9600, paNone, db8, sb1);			//	UgisCom2  ==>  COM5  ==>  Channel B

	// Alle 32 Geraete auf LEER setzen
	for (i = 0; i < MaxDeviceAnz - 1; i++) {
		deviceArr[i].devAddress = NoDevice;
		deviceArr[i].devModel = devNo;
		deviceArr[i].State = 0;
		deviceArr[i].StateOld = 0;
		deviceArr[i].Ch1_Time = 0;
		deviceArr[i].Ch2_Time = 0;
		deviceArr[i].devAnz_AL = 0;
		deviceArr[i].devAnz_ST = 0;
		deviceArr[i].devAnz_AB = 0;
		deviceArr[i].devAnz_BF = 0;
		deviceArr[i].devAnz_ELSE = 0;
	}
	TargetAddresses = 0;  //DM230915 Problem wenn Geraete Anzahl in SysconPro verkleinert wird
	Ch1_TimeTick = 0;
	Ch2_TimeTick = 0;

	cMyAdr = deviceConfig->cUGISAdr;
	myDeviceDataRec = &deviceArr[cMyAdr];

	myDeviceDataRec->devAddress = cMyAdr;
	printDbgLevelInt(DebugError, "DBG3420 Meine Adresse ", myDeviceDataRec->devAddress, 2);
	myDeviceDataRec->devModel = myDevice;
	myDeviceDataRec->State = DEV_OK;
	myDeviceDataRec->StateOld = DEV_OK;

	if (myDeviceDataRec->devAddress == 1) {  //DM250604 war vor Zuweisung von myDeviceDataRec
		devOperatingMode = opMaster;				// Master mit BMZ Schnittstelle
	} else {
		if (optBmzActive == true) {
			devOperatingMode = opSlave;				// Slave mit BMZ Schnittstelle
		} else {
			devOperatingMode = opOnlySlave;		//DM230912 Keine Meldungen an andere Geraete senden
		}
	}

	SM4_DevTyp = T_Master;
	if (0x1 != cMyAdr)
		SM4_DevTyp = T_Slave;				// Adresse <> 1 ==> Slave

//printDbgHex("TRC2002 InitUGISBus SM4_SlaveTimeout",SM4_DevTyp);
	SM4_DevStatus = SM4_DevTyp;		// Aktueller device Status
	SM4_BMZ_StatusA = 0;
	SM4_BMZ_StatusB = 0;
	//Geräteanz=DIP
	deviceAnz = 1;   //DM210517 Stabdard Geraeteanzahl ist eins
	if ((deviceConfig->cUGISAdr > 0) && (deviceConfig->cUGISAnz < 33))// Per Software auf Adresse <> 0 ==> Slave
		deviceAnz = deviceConfig->cUGISAnz;

	//Gerätespezivisch Init
/* TODO noch gebraucht??
#ifdef deviceFBF_C
	//#ifdef FBF_B
	InitRedFBF();
#endif
//#ifdef SIT
#ifdef deviceSIT_FT
	InitRedSIT();
	if (iUnitTyp == gruBMZ)
		return;							// Nur Anzeigebetrieb
#endif
#ifdef FBF//SH170522 hinzu
	InitRedFBF_D();
	if (iUnitTyp == gruBMZ)
		return;							// Nur Anzeigebetrieb
#endif
#ifdef RedBox 					// Redbox auch Standalone oder Slave oder Master
	InitRedBox();
	if (iUnitTyp == gruBMZ)
		return;							// Nur Anzeigebetrieb
#endif
#ifdef UNIT_EXTERN
	InitRedUnitExtern();
#endif
*/
	//weitere Busgeräte deviceArr[i]
	for (i = 1; i <= deviceAnz; i++)	//  32 Software
	{
		deviceArr[i].devAddress = i;
		//		printDbgInt("DBG2002 Meine Adresse ", deviceArr[i].devAddress, 2);
		if (cMyAdr == deviceArr[i].devAddress)
			deviceArr[i].devModel = myDevice;
		else {
//			Bit2Long(&TargetAddresses, i, ON);   //DM231101 Nicht an jedes Geraet senden sondern nur an erstes und letztes Geraet
			if (AdrFirst == 0)
				AdrFirst = i;					// Erste Geraete Adresse setzen
			AdrLast = i;
			deviceArr[i].devModel = devUnknown;
		}
		deviceArr[i].State = DEV_OK;
		deviceArr[i].StateOld = DEV_OK;
	}
	Bit2Long(&TargetAddresses, AdrFirst, ON);  	//DM231101 Erste Adresse
	Bit2Long(&TargetAddresses, AdrLast, ON);		// Letzte Adresse
	printDbgLevelHex(DebugError, "DBG3401 Ziel Adressen  ", (int) TargetAddresses);
	//UGISBus start
	Unit_Error = 0;
	for (i = 0; i < 2; i++) {
		ClearUGISBus(i);										// InitUGISBus
	}
	COM_Data[0].ComNr = UgisCom1;
	COM_Data[1].ComNr = UgisCom2;
	COM_Data[0].ComHandle = SCI_CH_4_handle;
	COM_Data[1].ComHandle = SCI_CH_5_handle;

	if ((devOperatingMode == opSlave) || (devOperatingMode == opOnlySlave))
		UGISBusActiv = true;

	printDbgLevelInt(DebugAlways, "DBG3402 Adresse        ", myDeviceDataRec->devAddress, 2);
	printDbgLevelInt(DebugAlways, "DBG3403 Geraete Anzahl ", deviceAnz, 2);
	UgisDeviceTimeout = UgisDeviceTimeout + (deviceAnz * 6);
	printDbgLevelInt(DebugAlways, "DBG3404 UgisDeviceTimeout ", UgisDeviceTimeout, 2);

	if (T_Slave == SM4_DevTyp) {
		printDbgLevelInt(DebugAlways, "DBG3405 Bin Slave      ", cMyAdr, 2);
	}

	//	if (iUnitTyp == gruBMZ)
	//	 return;

	//nicht Standalone: nur 1Kanal?
	if (SM4_DevTyp == T_Master) {   //DM100608 Nur der Master bestimmt ueber Redundant Betrieb
		if (sysconpro_config.UGISSendenNurUeberKanal1()) {	// Bit 1 In Systemeinstellung0
			cSingleUGISBusA = true;
			printDbgLevel(DebugAlways, "DBG3406 Ein-Kanal Betrieb   ", "******");
		} else {
			cSingleUGISBusA = false;				//DM231006 Zurueck auf Zweikanal durch SysconPro funktionierte nicht
			printDbgLevel(DebugAlways, "DBG3406 Zwei-Kanal Betrieb  ", "");
		}
	}

	Get_HB(deviceArr[2].devAddress);  // Ersten Hearbeat setzen
	SetSendArr(MessageToSend);

	if (m_TimerUGISBus == 0) m_TimerUGISBus = SetTimer(10, onTimerUGISBus);

	InitUGISBus_LedBlink=0x03;//SH240129 LEDs blinken bis Bus laeuft

//	printDbgHexCom(COM7,"§ PUGIS5 m_TimerUGISBus ",m_TimerUGISBus);
	printDbgLevel(DebugAlways, "DBG3405 InitUGISBus     ", "OK");
}

char Adr_Check()							// Check Bus Addresses during Initialization every recive
{
	if (AdrChkRunning) 					// Adr Check is enabled
	{
		if (UgisRxData.cDevSource == myDeviceDataRec->devAddress) // My address is found as sender in the BUS
		{
			if (Adr_Chk_OK)
			{
				printDbgLevel(DebugError, "ACHTUNG          ", "******* Fataler Fehler ******");
				printDbgLevelInt(DebugError, "Doppelte Adresse ", myDeviceDataRec->devAddress, 2);
				SetLed(LED_DIAG_UGIS1, tLED_ON);//SH260225
				SetLed(LED_DIAG_UGIS2, tLED_ON);//SH260225
				//InitUGISBus_LedBlink |= 0x03; nicht da ON=Stoer
			}
			GetSetResetIFStatus(SET_STATUS, ERR_ADR_DBL);	// Adresse doppelt im Bus vorhanden
			Adr_Chk_OK = false;//das war letzter aufruf
#ifdef deviceFAT6 //SH200430 hinzu
			SetLed(LED_DIAG1, tLED_ON);//SH260225 war blink(ON=Fehleranzeige)
			SetLed(LED_DIAG2, tLED_ON);
			SetLed(LED_DIAG3, tLED_ON);
			SetLed(LED_DIAG4, tLED_ON);
#elif defined(deviceSM4) || defined(deviceSM4_1a) //SH210621 beide HW-Staende
			SetLed(LED_DIAG_UGIS1, tLED_ON);//SH260225 war blink(ON=Fehleranzeige)
			SetLed(LED_DIAG_UGIS2, tLED_ON);
			//InitUGISBus_LedBlink |= 0x03; nicht da ON=Stoer
			//CommTxString(COM1, "\tERR Adresscheck: Adr doppelt ->ON");//
#endif
			Unit_Error |= ErrorAdr;
		}
		else//waehrend Pruefung
		{
			SetLed(LED_DIAG_UGIS1, tBLINK);
			SetLed(LED_DIAG_UGIS2, tBLINK);
			InitUGISBus_LedBlink |= 0x03;//SH260227
			//CommTxString(COM1, "\tUGIS Adr_Chk(): blink");//
		}

	}
	return (AdrChkRunning);
}

// Empfangene Daten auswerten
void RED_auswerten(unsigned char RedNr, unsigned char cs) {
	int sourceId;

//	char szTmp[40]    = "§ PUGIS3  RED_auswerten Chanel    Frame ";
//	szTmp[31] = RedNr + 0x30;
//	printDbgHexCom(COM7, szTmp, COM_Data[RedNr].t_Data[2]);

	//	printDbgInt("INF0122 ", RedNr, 2);
	if (COM_Data[RedNr].t_cs != cs)		// Checksum Error
	{
		printDbgLevelHex(DebugError, "§ ERR9700 UGIS CS Error  Channel ",COM_Data[RedNr].ComNr);
		return;// Fehler in CS
	}
//	printDbgLevelHex(DebugError, "DBG3334 RED_auswerten",COM_Data[RedNr].ComNr);

	drahtbruch_ugis_timeout = 0;

	COM_Data[0].TimeoutCnt = 0;			// Timeout neu setzen
	COM_Data[1].TimeoutCnt = 0;			// Timeout neu setzen
	// Daten sind OK
	UgisRxData.cFrameNr   = COM_Data[RedNr].t_Data[2];  	// Frame Nr Merken
	UgisRxData.cToken 		 = COM_Data[RedNr].t_Data[3];
	UgisRxData.cDevSource = COM_Data[RedNr].t_Data[4] - 0x30; 	// Quelle
	UgisRxData.cDevTarget = COM_Data[RedNr].t_Data[5] - 0x30;  // Ziel
	UgisRxData.cDevTyp    = COM_Data[RedNr].t_Data[6];  	// Master oder Slave
	UgisRxData.cDevModel  = COM_Data[RedNr].t_Data[7];  	// Device model (UgisMsgData_t)
	UgisRxData.cDevSubCmd = COM_Data[RedNr].t_Data[T_PosSubCmd]; // Geraet
	sourceId = UgisRxData.cDevSource;

	DbgBus(COM_Data[RedNr].ComNr, UgisRxData.cDevSource, UgisRxData.cDevTarget, UgisRxData.cToken, 'R');

	deviceArr[sourceId].devModel = UgisRxData.cDevModel;
	COM_Data[RedNr].TransEn = true;			// Telegramm OK Senden Erlaubt
	SendDelayCount = 1;
	if (RedNr == 0)	   // Kanal 2 
	{
		Ch1_TimeTick = 0; 								// Timer fuer Chanel 1  COM4 Kanal A
		if(InitUGISBus_LedBlink&0x01)
			ClearCh1Stoerung();
		deviceArr[sourceId].Ch1_Time = 0;
	}
	else							// Klemmen Richtung D-SUB Stecker ==>  Kanal 1
	{
		Ch2_TimeTick = 0; 								// Timer fuer Chanel 2  COM5 Kanal B
		if(InitUGISBus_LedBlink&0x02)
			ClearCh2Stoerung();
		deviceArr[sourceId].Ch2_Time = 0;
	}

	if (Adr_Check())		// Check Bus Addresses during Initialization
		return;						//nix weiter auswerten

	if (UgisRxData.cToken == T_RUHE)		// DM091018 Zurücksetzen über UGISBus (Syscon)
	{
		ZentralenResetRed(sourceId);
	}

	if (UgisRxData.cToken == T_FBFCMD )// (SM4 an BMZ)  FBF Command to BMZ (Taste empfangen)
	{
		printDbgLevel(DebugUGISInfo, "§ DBG3500 RED_auswerten FBF2BMZ ", "");
		//CommTxString(COM1, "\tUGISBus FBF-Taste empfangen ");//
		if (COM_Data[RedNr].ti >= 17) {
			if (COM_Data[RedNr].t_Data[10] != 'K')
				SetFBFData(COM_Data[RedNr].t_Data, FBF2BMZ);
			else if (cMyAdr == 1 && UgisRxData.cDevTarget == 1) {
				const unsigned char *data = COM_Data[RedNr].t_Data;
				const uint8_t payloadOffset = 10;
				uint8_t ackSequence = UgisRxData.cFrameNr;
				if (data[1] == payloadOffset + FBF_KEY_CMD_SIZE && COM_Data[RedNr].ti >= data[1])
					ackSequence = data[payloadOffset + FBF_KEY_CMD_LEGACY_SIZE];
				ReceiveFbfKey(data + payloadOffset, sourceId, ackSequence);
			}
		}
	}

	auswertData(RedNr);						// DM230907 Jedes Telegramm auswerten
	if (UgisRxData.cDevTarget != myDeviceDataRec->devAddress) // Ziel
	{
//printDbgHexCom(COM7, "DBG4407 cDevTarget ",UgisRxData.cDevTarget);    //DM230731
//printDbgHexCom(COM7, "DBG4408 devAddress ",myDeviceDataRec->devAddress);    //DM230731
		return;			// Nicht fuer mich bestimmt  also zurueck
	}
	LastAccess_Tick = 0;


	if (StartDelay < 20)
		StartDelay++;
	if ((10 == StartDelay) && (T_Master == SM4_DevTyp)) { // Nur Master mit KundenText
		KundenTextAdresses = TargetAddresses;              // Kundentext an alle Geraete

//		printDbgHex("DBG6200 RED_auswerten Startdelay KundenTextAdresses ",KundenTextAdresses);
	}
	if ( (15 == StartDelay) && (cMyAdr==1) ) //ich=Master nach 15sec
	Time2UGISBus(&current_time);										//akt. Zeit ueber UGISBUS verteilen SH260723


//	auswertData(RedNr);						// Telegramm Auswerten Nur wenn an mich adressiert
	/*
	if ((UgisRxData.cToken == T_HB ) && (T_Master == SM4_DevTyp)) //DM120703 Wenn Slave SM4 mehr als 1 Meldung verarbeitet
	{												//         muss der Status im Master upgedatet werden
													//				 sonst koennen Meldungen verloren gehen

		printDbgInt("DBG4004 T_HB to ", UgisRxData.cDevTarget, 2);
		if (debugLevel & DebugMsg2UGIS) {
			printDbg("HB Update Status", "===========");// Meldung nach test deaktivieren
//			processStatusInfo(UgisRxData);
			processStatusInfo(UgisRxData.cDevSource, UgisRxData.cDevCmd, UgisRxData.cDevTyp);
		}
	}
	 */
	if ((T_Slave == SM4_DevStatus) && (T_ACK != UgisRxData.cToken)) {
		SM4_SlaveCh = COM_Data[RedNr].ComNr;
		ActChanel = SM4_SlaveCh;
		//printDbgInt("INF0122 SET T_ACK", cDevTarget, 2);
		SM4_SlaveCmd = T_ACK;
	} else {
		if (UgisRxData.cFrameNr  == ActFrameNr) 			// Frame wurde bestätigt
		{
// printDbgHex("DBG4005 FrameOK ", UgisRxData.cFrameNr);  //DM230731
			FrameOK = true;
		}
		if (UgisRxData.cFrameNr  == SlaveFrameNr) {
			SlaveTransRepCount = 0;
			//			printDbgInt("DBG1400 SlaveFrameNr OK", SlaveFrameNr, 3);
		}
	}
}

// Daten von beiden Schnittstellen lesen
void ser_RED_auswerten(unsigned char RedNr) {
	unsigned char z1;
//	if (SCI_SUCCESS == R_SCI_Receive(COM_Data[RedNr].ComHandle, &z1, 1)) {
	while (SCI_SUCCESS == R_SCI_Receive(COM_Data[RedNr].ComHandle, &z1, 1)) {  //DM230907
		//printDbgInt("",z1,3);
#ifdef RTraceSM4Activ
		if (RedNr == 0)
			CommTxChar(COM7, 0x41);
		else
			CommTxChar(COM7, 0x42);
		CommTxChar(COM7, z1);
#endif

		if (COM_Data[RedNr].t_ende == 1) {
			//printDbgInt("ETX1",COM_Data[RedNr].ComNr,1);
			COM_Data[RedNr].t_ende = 0;
			RED_auswerten(RedNr, z1);     // ************************ Telegramm auswerten
			// printDbgInt("RX ",RedNr,2);
			COM_Data[RedNr].ti = 0;
			COM_Data[RedNr].t_cs = 0;
			COM_Data[RedNr].t_dal = 0;
			COM_Data[RedNr].t_ende = 0;
			COM_Data[RedNr].t_dal_z = 0;
			COM_Data[RedNr].t_start = 0;
		} else {
			if ((COM_Data[RedNr].t_dal - 1 == COM_Data[RedNr].t_dal_z))
				COM_Data[RedNr].t_ende = 1;
			if (COM_Data[RedNr].t_start == 1) {
				COM_Data[RedNr].t_Data[COM_Data[RedNr].ti++] = z1;
				COM_Data[RedNr].t_cs = COM_Data[RedNr].t_cs ^ z1;
				COM_Data[RedNr].t_dal_z++;
				if (COM_Data[RedNr].t_dal_sp == 1) {
					COM_Data[RedNr].t_dal = z1;
					COM_Data[RedNr].t_dal_sp = 0;
				}
			}
			// Nicht das 3 byte (Frame Nr. )
			//			if ((z1 == 0x02) && (COM_Data[RedNr].ti != 0x03))		// nicht die Frame Nr
			if ((z1 == 0x02) && (COM_Data[RedNr].t_start == 0x00))
			{
				//printDbgInt("§ STX1",RedNr,1);
//				COM_Data[RedNr].TimeoutCnt = 20;		// Timeout neu setzen
				COM_Data[RedNr].TransEn = false;		// DM230913 Empfang gestartet, jetzt darf ich nicht senden
				COM_Data[RedNr].t_start = 1;
				COM_Data[RedNr].t_dal_sp = 1;
				COM_Data[RedNr].t_cs = 0;
				COM_Data[RedNr].t_dal = 0;
				COM_Data[RedNr].t_ende = 0;
				COM_Data[RedNr].t_dal_z = 0;
				COM_Data[RedNr].t_Data[COM_Data[RedNr].ti++] = z1;
			}
		}
	}
}

void ProcessFurtherAction() {
	if (ConfigDataGesendet == 1) {			// Geraet muss erst Antworttelegramm senden bevor weitere Aktionen stattfinden
		ConfigDataGesendet = 0;
		if (furtherConfigAction == 1) {  //DM231006 Aktion nach Konfig Aenderung
			printDbgLevel(DebugError, "DBG3049 ProcessFurtherAction ", "InitDevice");
			furtherConfigAction = 0;
			InitDevice();								// Neu Initialisierung nach Konfig Aenderung ueber UGISBUS
		}
		if (furtherConfigAction == 2) {  //DM231006 Aktion nach Ruhetext Aenderung
			printDbgLevel(DebugError, "DBG3049 ProcessFurtherAction ", "InitRuhetext");
			furtherConfigAction = 0;
			StoreRuhetext();
		}
	}
}

void ProcessUGISBus(void)			// Hauptroutine
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

#ifdef BMZ_AlterRedBus
	ProcessTyRedBus();
	return;
#endif


	if (true != optUGISBusActive)
		return;
	ser_RED_auswerten(0);
	ser_RED_auswerten(1);
	if ((Adr_Chk_OK) && (!AdrChkRunning)) // During Address Check or on Address Error NO TRANSMISSION
	{
		if (cMyAdr == 1) {
			const uint8_t bothChannels = RelErrUGISA | RelErrUGISB;
			for (uint8_t source = 2; source < sizeof(deviceArr) / sizeof(deviceArr[0]); ++source) {
				if ((deviceArr[source].State & bothChannels) == bothChannels)
					ReleaseFbfTestFrom(source);
			}
		}
		TransmitRED();
		ProcessFurtherAction();
	}
}
