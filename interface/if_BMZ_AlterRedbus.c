/**************************************************************************************************************************
*                                                                   																											*						
*  FILE        : redbus.c                                           																											*
*  DATE        : Thu, Nov 15, 2007                                  																											*
*  DESCRIPTION : Redundant Bus Routinen                             																											*
*  CPU TYPE    : H8S/2368F                                          																											*
*  Created		  : Dieter Meyer                                       																											*
*  Rev.        : 1.0                                      			 		 																											*		 
*  Copyright 2007 SCHRANER GmbH                                     																											*
*                                                                   																											*
* SH240822 Basis alte redbus.c(Stand 22.8.2024) aus SM3 um SM4 an FBI800 von Tyco anzukoppelt (Schnittsteelle COM0 + COM2)*
* SH241024 Tatagramme in Trace auch von COM2 ausgeben(COM0 normal in Trace drin) - egal ob CS falsch oder nicht an mich...*
*          aber keinen Ruheverkehr(auch kein ACK auf gesendete Tasten)
* SH250225 Convert_TasteszFBF_SM4_to_SM3() nun mit return true/false: bei BMZr kein loslassen senden sonst macht TyFBI kein RESET        																								*
* SH250612 auch mit define BMZ_Schraner als Gerät im alten RedBus
* SH250623 nun wenn alternatives Geraet=im alten RedBus ABER: keine Msg in alten RedBus senden - nur FBF!!
* SH250917 DbgTyBus() hinzu -> nicht mehr DbgBus=UGIS-Bus nutzen
* SH260414 Vers. "a"als "Alter RedBus"(Lizenzbit 17): keine Msg in alten RedBus senden - nur FBF!!
*          (nicht mehr moeglich: TyProfile mit "alternatives Protokoll"!)
*          nicht mehr auf RelErrUGISA/RelErrUGISB: neu TyChan1(2)_Error -> RelErrBMZ in ProcessTyRedBus();
*          GruppeSREDA->SFBI1, Meldung erstellen wenn Bus ausfaellt,
*
*
***************************************************************************************************************************/
//Option 1Kanal fuer Kentec/Teletec... (Z.2007)??
//Adresscheck am Anfang: TyAdr_Chk_Enabled: OK?
//wenn nicht nicht an mich->return: OK?

/* Tyco RS232COM3 an SM4 ->  Konfig BMZ(COM0) als RS232 (automatisch im SM4 altes Expert-Protokoll ausgewählt
 * RedBus->COM0(Red1) und COM2(Red2) -> Konfig BMZ(COM0) als RS485HD und Termiierung aktiv
 * SM4 RedBus:		SM3-RS232:
 * 8						GND ws/or
 * 7 B2 ws/gn
 * 6 A2 bl
 * 5 B1 ws/or
 * 4 A1 or			TX  ws/gn
 * 3
 * 2						RX  or
 * 1						+5V bl
 */
//2x "#ifdef BMZ_TycoProfile" weil TycoFBI800 nur ähnlich RedBus -> sonst kompatibel mit Schraner RedBus

#include "init.h"
#if defined(BMZ_AlterRedBus) || defined(BMZ_TycoProfile)


#include "if_BMZ_AlterRedbus.h"
#include <stdio.h>
//#include <UGISbus.h>
#include "display.h"//SH200520 hinzu wegen HD_DisplayIsON
#include "string.h"
#include "timer.h"
#include "seriell.h"
#include "syscon.h"
#include "fbf.h"
#include "moduldata.h"
#include "anzeige.h"
#include "meldungen.h"
#include "frontend.h"//LED_HGB
#include "strings.h"
#include "fbf_ft.h"//FT_TasteUEEPruef gedrueckt?
#include "if_BMZ_SchranerInterface.h"

//#define LED_Stoer_Red1  1		// Stoerung Kanal A
//#define LED_Stoer_Red2  2		// Stoerung Kanal B
//#define LED_Stoer_All   3		// Stoerung Kanal A + B oder FAT
#define SlaveTransRepMax 7

//#ifdef BMZ_TycoProfile		// NickP: start of additional code block SH200520 als Profile hinzu
	#define T_BackLightON 	((unsigned char) 0x80)		// NickP: bitmask to set if backlight is currently powered on
	#define T_BackLightOFF 	((unsigned char) 0x00)		// NickP: bitmask to set if backlight is currently powered off
	#define T_MajorVersion  ((unsigned char) 0x02)		// NickP: "2" ==> 1.x major version number (previously was 0.x version number)
//#endif						// NickP: end of additional code block

#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
com_t TyRedBus1 =COM4;// obere Klemme
com_t TyRedBus2 =COM5;// untere Klemme
#else//Tyco Profile an orangenem Klemmblock
com_t TyRedBus1 =COM0;//obere KLemme
com_t TyRedBus2 =COM2;//untre Klemme
#endif
//com_t COM_BMZ=COM0;			//muss definiert sonst Fehler -> in BMZ_TycoProfile
uint8_t HD_DisplayIsON=1;//Displaybeleuchtung aktuell 1=on | 0=off
		//HD_DisplayIsON=ft.leds[get_display()][LED_HGB].ist;//SH240902 akt. Status
												//	STX	 Len	Frame ID 	Quelle Ziel Rout      ETX  BCC
//unsigned char TyD_Status[10]={0x02,0x08,0x20,0x20,0x20,  0x20,0x20,0x20,0x03,0x20};

												    //																	 Master Slave
												    //	STX	 Len	Frame ID 	 Quelle Ziel M/S    Status Geraet ETX  BCC
												    //	0		 1		2			3		 4			5		 6			7			 8			9    10
unsigned char TyD_Status[11]={0x02,0x09,0x20, 0x20,0x20,  0x20,0x20,  0x20,  0x20,  0x03,0x20};
unsigned char TySendArr[255];

uint8_t TransmitCounter=0;
int TySendLen;
char TyDataLenght;
unsigned char TyMessageToSend[257];//???TySendArr vs. TyMessageToSend ???

unsigned char TyTenMsCnt = 0;  // 10ms Zaehler
static unsigned char TyFrameNr    = 0;  // FrameNummer ==> Telegramm ID
static unsigned char ActTyFrameNr = 0;
static unsigned char TyFrameOK     = 1;
static unsigned char TyFrameCount  = 0;
static unsigned char AktTyHeartbeat = 1;
static unsigned char TySlaveTransErrCount = 0;
static unsigned char TySlaveTransRepCount = 0;
static unsigned char SlaveNewTyData = 0;
static unsigned char SlaveTyFrameNr = 0;
static unsigned char TyFBFMsgProcess = 0;					// DM091119 Fuer wiederholung FBF CMD

unsigned char ReqInitTyKundenText = false;  // Markierung fuer Kundentext senden
unsigned char NewTyMsg2Send = false;
unsigned char TyCurrentTyTargetBMZBin = 0;  	// Binaer 1 statt 0x31
unsigned char CurrentTyTargetBMZ = 0;
unsigned long TargetTyAddresses = 0;  			// BIT Muster für die ZielAdressen max 32 Geraete wird im Init gesetzt
																					// Jedes Geraet wird durch entsprechendes BIT gekennzeichnet
//unsigned char TySM3STANDALONE=0;			//SH191121 ehem. RedBox -> SM3 als Standalone für Wartungsbox/ESPA
																		
struct sTyMsg
{
	char TyToken;					 // Was soll gesendet werden
	unsigned long Target;  // Maximal 32 Zieladressen 
	unsigned char MsgNr;	 // Interne Meldungsnummer 
	unsigned char cModus;  // Meldungstyp
	struct MELDUNG *msgRec; // DM170925 Zeiger auf aktuelle Meldung
	char szData[8];				 // Zusatz Informationen
};

struct sTyMsg TyMsgData;
struct sTyMsg NewTyMsg;

unsigned char cSingleTyRedBusB = false;
unsigned char TyComToggle;
unsigned char m_TyRedBusTimer;
unsigned int  SendTyDelay = 1;
unsigned char StartTyDelay = 0;

// Nur fuer Test
//unsigned char TyTSTALNUM = 0;
//unsigned char TyTSTSTNUM = 0;
//unsigned char TyTSTABNUM = 0;
//unsigned char TyTestCount  = 0;

unsigned char TyCh1_TimeTick;			// Status RedBus 1
unsigned char TyCh2_TimeTick;			// Status RedBus 2
unsigned char LastTyAccess_Tick;	// Sekunden seit der letzten Adressierung
//uint8_t TyChan1_Error=false, TyChan2_Error=false;//SH260414 => beide auf RelErrBMZ

unsigned char ExecTyRuheCmd; // DM091018

																// SIT im Slave Betrieb true  beim Start == Initialisierung anfordern
//char cmdInit 					= false;	// 090812
char isTyMessage 		= false;	 //DM240628 Markierung das es eine Meldung aus dem REDBUS ist
char TyCmdInitA					= false;	// true  beim Start == Initialisierung anfordern Kanal A
char TyCmdInitB					= false;	// true  beim Start == Initialisierung anfordern Kanal B
char TycmdInitHBCount		= 0;		  // Zaehler wird bei jedem HB erhoeht bei 4 wird cmdInit auf true gesetzt
char TyActChanel = COM0;

unsigned char TyToken;
unsigned char TyDevSource;
unsigned char TyDevTarget;
unsigned char TyDevTyp;
unsigned char TyDevCmd;
unsigned char TyDeviveTyp;

unsigned char Ty_DevStatus   = T_Master;
unsigned char Ty_DevTyp 			= T_Master; // Aresse 0 ==> Haupt Master
unsigned char Ty_SlaveCh;
unsigned char Ty_SlaveCmd 			= 0;//Befehlart die gesendet werden soll
unsigned int  Ty_MasterTimeout = 0; // Nach max 20 sec wird Geraet 0 wieder Master
unsigned int  Ty_SlaveTimeout 	= 0; // Nach max 18 sec wird SM3 Slave wieder Slave

//Status-Variablen
unsigned char TyFatStoerung = 0;      // FAT Stoerung ueber alle FAT
unsigned char Ty_BMZ_StatusA;				// Gesamt Status fuer alle SM3 Module BMZ Stoer, Al, St, AB,
unsigned char Ty_BMZ_StatusB;				// Gesamt Status fuer alle SM3 Module BF
//uint8_t TyErrByte=0;//=> TyChan1_Error, TyChan2_Error

unsigned char TyAdr = 0x30;

#define Adr_Chk_Time 5		// 5 Sec wird der Bus abgehoert
char TyAdr_Chk_Enabled = true;
char TyAdr_Chk_OK   = true;//AdrCheck am Anfang durchlaufen: true wenn Ar nicht doppelt
char TyAdr_Chk_Wait = 0;

unsigned char TyStartCount = 0;

unsigned char TyHB_Ch_Change = true;  // Markierung, damit HB auf beiden Kanaelen gesendet wird
unsigned char FBF_Present  = true;  // Geraet besitzt ein FBF Bedienfeld

struct
	{
		unsigned char Address;	// Adresse des Geraets
		unsigned char Unit;		  // Geraete Typ
		unsigned char State;	  // Geraete Status
		unsigned char StateOld;	// Geraete Status
		unsigned char Ch1_Time;	// Sekunden seit letztem Empfang auf Kanal A
		unsigned char Ch2_Time;	// Sekunden seit letztem Empfang auf Kanal B
 	} device[MaxDevice]; 

char TydeviceAnz = 0;//Anz der RedBusTln(Slaves)

//---------------- Definition der beiden Redbus Schnittstellen
struct	//je 10+257Byte =267Byte
{
	com_t ComNr;
	unsigned char TransEn;	// true ==> Schnittstelle darf senden
	unsigned char TimeoutCnt;	// 100ms Zaehler nach 400 sec wird Schnittstelle freigegeben
	unsigned char t_start;	//Datagrammstart gewesen
	unsigned char t_cs;			//CS rechnen waehrend Empfang
	unsigned char t_dal;		//Datagrammlaenge
	unsigned char t_dal_sp;	//nur STX(Datagrammstart
	unsigned char t_dal_z;	//Zaehler Zeichen bisher
	unsigned char ti;				//Zaehler Bufferdaten
	unsigned char t_ende;		//Datagrammende gewesen - kommt noch CS ->auswerten
	unsigned char t_Data[257];//Datagramm
} TyCOM_Data[6];//3 weil COM0 und COM2 = 0 und 2 //SH260429 nun COM4+5=UGISBus-Klemmen
 
//extern uint8_t m_timer_BMZrLos;//SH250623 immer da in if_BMZ_SchranerInterface.c
//extern uint8_t SendBMZrLos;//SH250623 immer da in if_BMZ_SchranerInterface
extern uint8_t InitRedBus_LedBlink = 0;//UGISbus.c

//aus anderen Dateien her(in SM4 hier einmalig)
typedef enum {grUndefined = 0x30, gruSM3,gruBMZ,gruSlave,gruMaster} TUnit;
TUnit iUnitTyp = gruSM3;
//extern void DbgBus(char Cannel, char source, char target, char myToken, char direction);//in ugisbus.c
char Unit_Adress =0;// eigene Adr im RedBus
unsigned char Unit_Number=1;   						// Anzahl Geräte im Bus
uint8_t TyRedBusActiv=false;//eigentlich Redbus=UGISbus
extern uint8_t cMyAdr;//UGISbus.c
uint8_t TyUeTestUmschalt = 0;// sysconpro_config.AKabAlsTaster();// 1 = urspruenglich RedBus: gleicher Befehl fuer ON/OFF
uint8_t TyImmerAlsFATFBF = 0;//sysconpro_config.AlsAlternativesGeraetAusgeben();
// ??? = sysconpro_config.AlternativesProtokoll(); reserviert: Umschaltung UGISBus/RedBus??

//Prototypen
//extern unsigned long TargetTyAddresses;  // BIT Muster für die ZielAdressen max 32 Geraete wird im Init gesetzt
//extern unsigned char TySM3STANDALONE;			//SH191121 ehem. RedBox -> SM3 als Standalone für Wartungsbox/ESPA
/*
extern struct sRedMsg
{
char TyToken;					// Was soll gesendet werden
char cTarget;					// Zieladresse
unsigned char MsgNr;	// Interne Meldungsnummer
unsigned char cModus;
char szData[8];				// Zusatz Informationen
//	char szGrp[12];
//	char szMeld[4];
//	unsigned char cModus;
//	char szText1[21];
//	char szText2[21];
};
*/
/*
void InitTyRedBus(void);
void ProcessTyRedBus(void);
void TyMsg_Add(struct MELDUNG *RedMsg, char Token); 	// Neue Nachricht in Warteschlange
void Debug_ErrMsg(unsigned char MsgTyp);	// Fehlermeldungen ausgeben aufgerufen von tabcon.c
//extern void testxxx();
void ClearTyRedBus(int BusNr);  				// Emfangspuffer wird initialisiert //SH201123 hinzu aus RedBus.c vom SIT für Anpassung Kentec/Teletek
void Chk_TyStatus(unsigned char UnitAdr, unsigned char Status, unsigned char Status2);//SH201123 hinzu aus RedBus.c vom SIT für Anpassung Kentec/Teletek
*/
void ProcessTyRedBus(void);				// Hauptroutine
void Ser_Empfang(unsigned char RedNr);//Schnittstellen abfragen
void TyRED_auswerten(unsigned char RedNr, unsigned char cs);//Datagramm vollstaendig-> CS pruefen, auswerten
char TyAdr_Check();								// Check Bus Addresses during Initialization
void InitTyRedBus(void);
//char GetTydeviceAnz();
void TyOnRedBusTimer(void);  			// alle 10 ms
void TyCheckBus(void);						// Address Check during initialisation
void TyTransmit(void);						//Antwort(ACK oder Taste) zusammenstellen -> TySenden
void TySend_FBFCMD(char* szFBF);  // FBF-Taste als Antwort im REDBUS senden

void TyNextData();								// naechste Sendedaten holen
unsigned char TyNextBMZ(unsigned long val)	;	// Fuer jedes Geraet gibt es ein BIT (4 Byte)
void TyGetD_HB_Master() ; 				// Telegramm um SM3 0  wieder zum Master zu machen
void TyGetD_HB(unsigned char Target);
void TyGetD_ACK(unsigned char Target); 		// ACK Telegramm aufbereiten
void TyGet_Msg2Send(struct sTyMsg *TyMsg, unsigned char cTargetBMZ);
void TySet_MsgHeader(char Token, char Target);
void SetTySendArr(unsigned char Arr[], unsigned char len);

void TySenden(uint8_t Arr[]);			//sende Arr[]

char TyNewData();
int TyCheckFBFTasten();							//gibts ueberhaupt neue FBF-Tasten?(egal welche, nicht bestaetigen)
int TyNewFBFStat();								//pruefen und FBF-Taste->Datagramm

int TyChkMsg(struct MELDUNG *Liste);									// Meldungslisten durchsuchen

char TyGet_Status2();							// 090606 Brandfallsteuerung in Byte 6 packen
char TyGet_Status();
void ClearTyRedBus(int BusNr);  				// Emfangspuffer wird initialisiert
void Chk_TyStatus(unsigned char UnitAdr, unsigned char Status, unsigned char Status2);
void TyFbfStatRepeat(void);//SH230921 wenn Slave neu startet FBFLedMem wieder herstellen
void TyCheckForRepeat();   // Pruefen ob eine Meldung noch nicht gesendet wurde
void TyInitFAT();   // Ein FAT hat Update Anforderung gesendet

void TyInitKundenText();
void TyMsg_Add(struct MELDUNG *Msg, char Token); 	// Neue Nachricht in Warteschlange
void InitTyMsg(struct sTyMsg *TyMsg);
void TyCheckRedStoerung();
void TyAuswertData(unsigned char RedNr);
void TySet_Status(char Status, char Status2);							// SIT Slave
void TyauswertKText(unsigned char RedNr);		// SIT Slave
void TyClearCh2Stoerung();
void TyClearCh1Stoerung();
void TySetCh2Stoerung();
void TySetCh1Stoerung();
void TyDbgRed(struct MELDUNG *DbgMsg);
void TyDebug_ErrMsg(unsigned char MsgTyp);
uint8_t CalcBCC(unsigned char bcc_Arr[], int len); // Block Check Summe berechnen und als return
extern uint8_t Convert_TasteszFBF_SM4_to_SM3(char* szFBF, unsigned char OutElement, unsigned char OutState);//convertiere FBF-Tasten SM4->SM3(alter RedBus): if_BMZ_SchranerInterface.c
extern void Convert_Set_LEDszFBF_SM3_to_SM4(char* szFBF);//convertiere FBF-LED SM3(alter RedBus)->SM4: -> if_BMZ_SchranerInterface.c
extern void ReplaceUmlautTyco(char *pCharOut, char *pCharIn, uint8_t Count);//Umlaute bei TycoRedbus nicht ANSI in BMZ_TycoExpert.c
void TyTraceRed2(unsigned char TraceArray[], uint8_t len, com_t Sci, uint8_t Richtung);//Wenn TRACE auch senden was ueber andere Schnittstelle gesendet(COM0 ist automatisch TraceBMZ)//SH241024
void DbgTyBus(char Cannel, char source, char target, char myToken, char direction); //SH250917 separat da nicht UGIS-Bus



void ReplaceUmlautTyco(char *pCharOut,char *pCharIn, uint8_t Count)//Umlaute bei TycoAExpert nicht ANSI - sonst siehe BMZ_TycoExpert.c
{
	unsigned char i=0;
	//CommTxChar(COM1, '\t');//
	for(i=0;i<Count ;i++)
	{
		//CommTxChar(COM1, *pCharIn);//
		switch(	*pCharIn)
		{
			//orginal in Datagramm
			case 0x84: 	//SH250225 wenn schon richtig
			case 0xE4:	*pCharOut=0xE4;	break;//ae=E4
			case 0x94:
			case 0xF6:	*pCharOut=0xF6;	break;//oe=0xF6
			case 0xFC:
			case 0x81: 	*pCharOut=0xFC;	break;//ue=0xFC
			case 0xDF:
			case 0xe1: 	*pCharOut=0xDF;	break;//sz=0xDF
			case 0xC4:
			case 0x8E: 	*pCharOut=0xC4;	break;//AE=0xC4
			case 0xD6:
			case 0x99: 	*pCharOut=0xD6;	break;//OE=0xD6
			case 0xDC:
			case 0x9A: 	*pCharOut=0xDC;	break;//UE=0xDC
			default: 		if((*pCharIn > 0x7F) || (*pCharIn < 0x20) )  *pCharOut=0x20;//nicht darstellbare Zeichen auch franzoesisch/CZ/... TODO
							 	 	else *pCharOut=*pCharIn;//alle anderen Zeichen lassen
		}
		pCharIn++;pCharOut++;
	}
}


void InitTyBMZInfo()	 					// Meldungen fuer Programmstart Initialisieren
{
	char szTemp[4];

	//strcpy(szBMZTyp,"TYCO red. an FBI800");
	printDbgLevel(DebugAlways, "TycoProfile ", "redundant an FBI800");

	strcpy(szBMZTyp, "TYCO Adr. an FBI:");
	itoa( deviceConfig->cRedBAdr,szTemp,10);//itoa( deviceConfig->cBmzAdr,szTemp,10);
	strcat(szBMZTyp,szTemp);
	//strcpy(szAnpassung,"????????"); raus sonst nur ? in Displayanzeige statt FW
}

// Syscon Debug Start  Ausgabe von Fehlermeldungen
void TyDebug_ErrMsg(unsigned char MsgTyp)
{
								
	char MText[20]; // Bsp.:  "Modul FAT Adresse 21"		
	char Temp[5] = "     ";
	unsigned char i;
/*
	unsigned char b = false;

	for(i=1;i<TydeviceAnz+1;i++)
		if (device[i].State & MsgTyp)   // 
			b = true;

	if (!b)
		return;
		
	if (RelErrUGISA & MsgTyp)
		printDbg("STOERUNG Modul ","REDBUS Schnittstelle  1 ");
	if (RelErrUGISB & MsgTyp)
		printDbg("STOERUNG Modul ","REDBUS Schnittstelle  2 ");
*/
	for(i=1;i<TydeviceAnz+1;i++)
	{
		if (device[i].State & MsgTyp)   // 
		{
			strcpy(MText,"Modul ");

			switch(device[i].Unit) 
			{
				case U_FAT 		: strcat(MText,"FAT"); 		break;
				case U_FATFBF : strcat(MText,"FATFBF"); break;
				case U_SM3 		: strcat(MText,"SM3"); 		break;
				case U_IO 		: strcat(MText,"I/O"); 		break;
				case U_FBFB		: strcat(MText,"FBFB"); 	break;
				case U_SIT 		: strcat(MText,"SIT"); 		break;
				case 0x03 		: strcat(MText,"V4 "); 		break; // ETX ==> Geraet laeuft auf Version < 5
				default 			: strcat(MText,"???"); 		break;
			}

			strcat(MText," Adresse ");
			itoa_0(i, Temp, 2);
			strcat(MText,Temp);
			printDbg("STOERUNG       ",MText);
		}
	}
}

						// Syscon Debug  von Meldungen in den REDBUS 
void TyDbgRed(struct MELDUNG *DbgMsg)
{
	char hilf[2] = " ";
	
	if (isDebugLevel(DebugMsg2UGIS))
	{
//		printDbg("MSG2RED  ","------------------------");	
		printDbg("MSG2RED  ","§ -----");	
//		printDbgInt("MsgNr    ",DbgMsg->MsgNr,3); //DM170925 
		printDbg("szGruppe ",DbgMsg->szGruppe);
		printDbg("szMelder ",DbgMsg->szMelder);
		hilf[0] = DbgMsg->cModus;
		printDbg("cModus   ",hilf);
		printDbg("szText1  ",DbgMsg->szText1);
		printDbg("szText2  ",DbgMsg->szText2);
	}
}
// 090812 Anfang
void TySetCh1Stoerung()
{
	//wird auch eine Stoerung in SM3/TycoProfile gesetzt und ueber anderen Kanal uebertragen: stehen 2Stoerungen an
	//Beachte: sollte eigene Stoerung erst setzen wenn andere bereits ansteht: sonst bStatST=0 -> bei next HB loesche alle Stoerungen!
	struct MELDUNG TyMsg;
	InitMsg(&TyMsg);
	TyMsg.cModus = SET_FATSTOERUNG;
	strncpy(TyMsg.szGruppe,"000000SFBI1",11);//SH260414 nicht SREDA sonst verwechslung UGISBus
	strcpy(TyMsg.szMelder,(char *)s_melder_000);
	strcpy(TyMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
	strncpy(TyMsg.szText2 ," UGIS1 <-> RedBus   ",20);// fertig uebersetzten Text gibts nicht: RedBus != UGISbus
	SetLed(LED_DIAG_UGIS1, tLED_ON);
	InitRedBus_LedBlink &= ~0x01;//SH240129 Init fertig
#else
	strncpy(TyMsg.szText2 ," BMZ1 <-> RedBus   ",20);// fertig uebersetzten Text gibts nicht: RedBus != UGISbus
#endif
	MsgAdd(TyMsg,sSrcDevice);
	SysEvent2Flash("ERR034 Leitungsstör RedBus1");
}

void TySetCh2Stoerung()
{
	//wird auch eine Stoerung in SM3/TycoProfile gesetzt und ueber anderen Kanal uebertragen: stehen 2Stoerungen an
	//Beachte: sollte eigene Stoerung erst setzen wenn andere bereits ansteht: sonst bStatST=0 -> bei next HB loesche alle Stoerungen!
	struct MELDUNG TyMsg;
	InitMsg(&TyMsg);
	TyMsg.cModus = SET_FATSTOERUNG;
	strncpy(TyMsg.szGruppe,"000000SFBI2",11);//SH260414 nicht SREDA sonst verwechslung UGISBus
	strcpy(TyMsg.szMelder,(char *)s_melder_000);
	strcpy(TyMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
	strncpy(TyMsg.szText2 ," UGIS2 <-> RedBus   ",20);// fertig uebersetzten Text gibts nicht: RedBus != UGISbus
	SetLed(LED_DIAG_UGIS2, tLED_ON);
	InitRedBus_LedBlink &= ~0x01;//SH240129 Init fertig
#else
	strncpy(TyMsg.szText2 ," BMZ2 <-> RedBus   ",20);
#endif
	MsgAdd(TyMsg,sSrcDevice);
	SysEvent2Flash("ERR034 Leitungsstör RedBus1");
}

void TyClearCh1Stoerung()
{
	struct MELDUNG TyMsg;
	InitMsg(&TyMsg);
	TyMsg.cModus = RESET_FATSTOERUNG;				// ##DM080717
	strncpy(TyMsg.szGruppe,"000000SFBI1",11);//SH260414 nicht SREDA sonst verwechslung UGISBus
	strcpy(TyMsg.szMelder, (char *)s_melder_000);
	strcpy(TyMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
	strncpy(TyMsg.szText2 ," UGIS1 <-> RedBus   ",20);// fertig uebersetzten Text gibts nicht: RedBus != UGISbus
	SetLed(LED_DIAG_UGIS1, tLED_OFF);
	InitRedBus_LedBlink &= ~0x01;//SH240129 Init fertig
#else
	strncpy(TyMsg.szText2 ," BMZ1 <-> RedBus   ",20);
#endif
  MsgDelete(TyMsg,sSrcDevice);
	SysEvent2Flash("INF034 Ltg-Stör RedBus1 OK ");
}

void TyClearCh2Stoerung()
{
	struct MELDUNG TyMsg;
	InitMsg(&TyMsg);
	TyMsg.cModus = RESET_FATSTOERUNG;				// ##DM080717
	strncpy(TyMsg.szGruppe,"000000SFBI2",11);//SH260414 nicht SREDA sonst verwechslung UGISBus
	strcpy(TyMsg.szMelder, (char *)s_melder_000);
	strcpy(TyMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
	strncpy(TyMsg.szText2 ," UGIS2 <-> RedBus   ",20);// fertig uebersetzten Text gibts nicht: RedBus != UGISbus
	SetLed(LED_DIAG_UGIS2, tLED_OFF);
	InitRedBus_LedBlink &= ~0x02;//SH240129 Init fertig SH260624 bugfix
#else
	strncpy(TyMsg.szText2 ," BMZ2 <-> RedBus   ",20);
#endif
  MsgDelete(TyMsg,sSrcDevice);
	SysEvent2Flash("INF034 Ltg-Stör RedBus2 OK ");
}

void TyauswertKText(unsigned char RedNr)		// SIT Slave
{
	if(!PlugPlayActiv) 
		return;
	memcpy(DispKundenText.line0, &TyCOM_Data[RedNr].t_Data[12],20);
	memcpy(DispKundenText.line1, &TyCOM_Data[RedNr].t_Data[32],20);
	memcpy(DispKundenText.line2, &TyCOM_Data[RedNr].t_Data[52],20);
}

void TySet_Status(char Status, char Status2)							// Statusbyte vom Master: best. MsgTyp loeschen?
{
/*
	if (Status & bStatBMZErr)
	{
		LeitungsstoerungOn();
	}
	else
	{
		LeitungsstoerungOff();
	}
	*/
	if (!(Status & bStatAL))
		AlarmReset(cMyAdr);
	if (!(Status & bStatST))
		StoerungReset(cMyAdr, bmzstoerReset);
	if (!(Status & bStatAB))
		AbschaltungReset(cMyAdr);
	if (!(Status2	& bStatBF))
		BrandfallReset(cMyAdr);

	if (Status2 & b_REDA)				//DM100608 Master sendet Signal das nur ein Kanal Aktiv
		cSingleTyRedBusB = true;
}

void TyAuswertData(unsigned char RedNr)
{
	struct MELDUNG TyMsg;
	struct MELDUNG *SuchItem;	
	char sTime[9];
	unsigned char i=0;
	//uint8_t InElement=0, InState=0;

	if ((TyToken == T_DATA) || (TyToken == T_UPDATE))
	{
		//CommTxString(COM1, "\t  Msg");//
		InitMsg(&TyMsg);
		if (TyCOM_Data[RedNr].t_Data[11] & bMsgIncomplete)
			TyMsg.cDStatus = bMsgIncomplete;
		TyMsg.cModus = TyCOM_Data[RedNr].t_Data[12];
		memcpy(TyMsg.szGruppe,&TyCOM_Data[RedNr].t_Data[13],11);
		memcpy(TyMsg.szMelder,&TyCOM_Data[RedNr].t_Data[24],3);
		//memcpy(TyMsg.szText1 ,&TyCOM_Data[RedNr].t_Data[28],20);
		ReplaceUmlautTyco(TyMsg.szText1, &(char)TyCOM_Data[RedNr].t_Data[28],20);//SH240911
		//memcpy(TyMsg.szText2 ,&TyCOM_Data[RedNr].t_Data[48],20);
		ReplaceUmlautTyco(TyMsg.szText2, &(char)TyCOM_Data[RedNr].t_Data[48],20);//SH240911
		TyMsg.szText1[20]=0;
		TyMsg.szText2[20]=0;
		TyMsg.szText3[20]=0;

		if (TyCOM_Data[RedNr].t_Data[68] != 0x03)
		{
			memcpy(sTime ,&TyCOM_Data[RedNr].t_Data[68],8);
			sTime[8] = 0;
			TyMsg.TimeStamp = atoibf(sTime,16);
		}
	}

	if ((FBF_Present) && (TyToken == T_FBFSTAT))	// (SM3 / SIT mit FBF) Status-LEDs fuer FBF empfangen
	{
		//CommTxString(COM1, "\t  FBFLeds empf");//
		char szFBF[6] = "     ";
		memcpy(szFBF,&TyCOM_Data[RedNr].t_Data[12],5);
		//CommTxString(COM1, "\t\tLEDs empfangen FBI->UGISBus:");for(i=0;i<6;i++)CommTxChar(COM1, szFBF[i]);//
		Convert_Set_LEDszFBF_SM3_to_SM4(szFBF);//szFBF konvertieren
		//SetFBFStatus(szFBF);//led to arr aber nicht in RedBus senden
		//FBF2LedArr(InElement, InState, true);
	}

	if (iUnitTyp == gruSlave)			// Es ist ein Slave Geraet
	{
		if (TyToken == T_HB)
		{
			if (TycmdInitHBCount < 20) TycmdInitHBCount++;
			if (TycmdInitHBCount == 10)
			{
				TyCmdInitA = true;
				TyCmdInitB = true;
			}	
			//CommTxString(COM1, "\t  HB meFr:");CommTxChar(COM1, TyCOM_Data[RedNr].t_Data[2]);//
			TySet_Status(TyCOM_Data[RedNr].t_Data[7],TyCOM_Data[RedNr].t_Data[6]);// Statusbyte vom Master: best. MsgTyp loeschen?
		} 
		if (TyToken == T_KText)
		{
			TyauswertKText(RedNr);	  	// Telegramm Auswerten
			//FBF-Tasten als ungesendet markieren SH230920
			//CommTxString(COM1, "\t  KText");//
			for(i=0;i<10;i++)
			{
				if( (ArrFBFData[i].FBFOutElement == Taste_Akustik) || (ArrFBFData[i].FBFOutElement == Taste_UE_Ab)
				 //|| (ArrFBFData[i].FBFOutElement == Taste_UE_Pruefen)	//UE_Pruefen
				 ||(ArrFBFData[i].FBFOutElement == Taste_Brandfall) )
				{
					//CommTxString(COM1, "\t##RepeatTaste:");CommTxChar(COM1,ArrFBFData[i].FBFOutElement );CommTxChar(COM1,ArrFBFData[i].FBFOutState );
					ArrFBFData[i].FBFOutProcess = true;
					SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, ON);	// Taste soll an BMZ an diesem Geraet gesendet
				}
				else if( ArrFBFData[i].FBFOutElement == Taste_UE_Pruefen)
				{
					//CommTxString(COM1, "\t##UEpruef nix repeat");//CommTxChar(COM1,ArrFBFData[i].FBFOutElement );CommTxChar(COM1,ArrFBFData[i].FBFOutState );
					ArrFBFData[i].FBFOutProcess = false;
					SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, OFF);	//
				}
			}//for
		}//if KText
	}//if gruSlave
	else //kein Slave									//DM211018 SM3 mit Adr2 und hoeher auf Ein Kanal umstellen
	{
		if (TyToken == T_HB) 		//         durch Heartbeat Telegramm vom Master
		{
			//CommTxString(COM1, "\t  HB2");// Ich Master aber wer anders mich angepollt = gibt Senderecht zurueck
			if (TyCOM_Data[RedNr].t_Data[6] & b_REDA)
			cSingleTyRedBusB = true;
		}
	}	

	isTyMessage = true; //DM240628
/*
	if (MSG2RED) //SH240918 raus sonst keine Msg von Tyco erstellt noch weitere Module im UGIS-Bus
	{
		CommTxString(COM1, "\t  Ich hab BMZ!-return");//
		return; //DM240701 Wenn SM3 selbst in den REDBUS sendet, keine Meldungen aus dem REBUS uebernehmen sonst werden als eigene Msg wieder neu versendet
	}
*/
	if (TyToken == T_UPDATE)
	{
		//CommTxString(COM1, "\t  Update Msg von FBI/SM3");//
		SuchItem=SuchMsg(TyMsg, FirstMessage);//cModus uninteressant?
		if (SuchItem == NULL)	{	
			//DbgMessage("DBG4502 AuswertData MsgAdd ", TyMsg.szGruppe);
			printDbgLevel(DebugBmzIfInfo, "DBG4502 AuswertData MsgAdd ", TyMsg.szGruppe);
			MsgAdd(TyMsg,sSrcBmz);
		} else {
			//DbgMessage("DBG4504 AuswertData MsgUpDate ", TyMsg.szGruppe);
			printDbgLevel(DebugBmzIfInfo, "DBG4504 AuswertData MsgUpDate ", TyMsg.szGruppe);
			MsgUpDate(TyMsg, sSrcBmz);
		}
	}
	if (TyToken == T_DATA)
	{
		//CommTxString(COM1, "\t  Neue Msg von FBI/SM3");//
		printDbgLevel(DebugBmzIfInfo,"DBG4506 AuswertData MsgPut ", TyMsg.szGruppe);
		MsgPut(TyMsg, sSrcBmz);//wie MasgAdd aber automatisch Auswahl nach cModus MsgAdd/DeleteMsg
	}
	isTyMessage = false; //DM240628
}

void TyCheckRedStoerung()
{
/*
	if (TyFatStoerung)
		SetByte(&RelErrStatus, RelErrBMZext, ON);	// Error BIT fuer BMZ Stoerung von anderem SM3 setzen
	else	
		SetByte(&RelErrStatus, RelErrBMZext, OFF);	// Error BIT fuer BMZ Stoerung von anderem SM3 loeschen
*/
}


//-----------------------------------------------------------------------------
void InitTyMsg(struct sTyMsg *TyMsg)
{
	memset(TyMsg,0,sizeof(struct sTyMsg));
	NewTyMsg2Send = true;
//	NewTyMsg.Target = TargetTyAddresses;
	TyMsg->Target = TargetTyAddresses;
//printDbgInt("DMxx3 ",TyMsg->Target,3);
}

void TyMsg_Add(struct MELDUNG *Msg, char Token) 	// Neue Nachricht in Warteschlange
{
	InitTyMsg(&NewTyMsg);
	NewTyMsg.TyToken  = Token;
	NewTyMsg.cModus  = Msg->cModus;
//	NewTyMsg.MsgNr  = Msg->MsgNr;   //DM170925
	TyDbgRed(Msg);
	NewTyMsg.msgRec = Msg; //DM170925
	memcpy(&TyMsgData,&NewTyMsg,sizeof(struct sTyMsg));
// printDbgInt("WNr  ",TyMsgData.MsgNr,3);
}

void TyInitKundenText()
{
	struct sTyMsg NewTyMsg;
	InitTyMsg(&NewTyMsg);
	NewTyMsg.TyToken = T_KText;
	ReqInitTyKundenText = false;
	memcpy(&TyMsgData,&NewTyMsg,sizeof(struct sTyMsg));
}

int TyNewFBFStat()//Taste zu senden?
{
	struct sTyMsg NewTyMsg;
	char szFBF[6] = "     ";
	uint8_t OutElement;
	uint8_t OutState;
	//CommTxString(COM1, "\tTyNewFBFStat()");//
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//CommTxString(COM1, " Abholung: TyNewFBFStat()");//

		if(false==Convert_TasteszFBF_SM4_to_SM3(szFBF, OutElement, OutState) ) return false;//convertiere FBF-Tasten SM4->SM3(alter RedBus)
		InitTyMsg(&NewTyMsg);
		NewTyMsg.TyToken = T_FBFSTAT;
		strcpy(NewTyMsg.szData,szFBF);
		memcpy(&TyMsgData,&NewTyMsg,sizeof(struct sTyMsg));
		TyFBFMsgProcess++;
		return(true);
	}
	return(false);
}

void TyInitFAT()   // Ein FAT hat Update Anforderung gesendet -> nur wenn ich Master -> ich bin an TyProfile nie Master!
{								 //	Meldungen des SM3 werden neu gesendet 
	struct MELDUNG *AktMeldung;
	unsigned long UpDateAddress = 0;

	UpDateAddress = TyDevSource-0x30;
//printDbgInt("DMxx10  BIT",UpDateAddress,3);

	//SH240904 nun eine Liste
	AktMeldung = FirstMessage;
	while (AktMeldung != NULL) //oder != LastMessage aber dann diese noch separat!
	{
		SetByte(&AktMeldung->RedStatus,bMsgUpDate,ON);//SH240904 war bMsg2Red aber nicht im Redbus versenden sondern an BMZ?! ueberhaupt noetig?###
		Bit2Long(&AktMeldung->AdrArray, UpDateAddress, ON);
		AktMeldung = AktMeldung->next;
	}
/*
#ifdef UNIT_EXTERN			// 090812
	AktMeldung = AnfangStoerung;
	while (AktMeldung != NULL)
	{
		if (AktMeldung->cModus == SET_FATSTOERUNG)
		{
			SetByte(&AktMeldung->RedStatus,bMsg2Red,ON);
			Bit2Long(&AktMeldung->FATStatus, UpDateAddress, ON);
		}	
    AktMeldung = AktMeldung->next;
	}
	return;
#endif
	AktMeldung = AnfangAlarm;
	while (AktMeldung != NULL)
	{
		SetByte(&AktMeldung->RedStatus,bMsg2Red,ON);
		Bit2Long(&AktMeldung->AdrArray, UpDateAddress, ON);
    AktMeldung = AktMeldung->next;
	}

	AktMeldung = AnfangStoerung;
	while (AktMeldung != NULL)
	{
		SetByte(&AktMeldung->RedStatus,bMsg2Red,ON);
		Bit2Long(&AktMeldung->AdrArray, UpDateAddress, ON);
    AktMeldung = AktMeldung->next;
	}

	AktMeldung = AnfangAbschaltung;
	while (AktMeldung != NULL)
	{
		SetByte(&AktMeldung->RedStatus,bMsg2Red,ON);
		Bit2Long(&AktMeldung->AdrArray, UpDateAddress, ON);
    AktMeldung = AktMeldung->next;
	}

	AktMeldung = AnfangBFSteuerung;
	while (AktMeldung != NULL)
	{
		SetByte(&AktMeldung->RedStatus,bMsg2Red,ON);
		Bit2Long(&AktMeldung->AdrArray, UpDateAddress, ON);
    AktMeldung = AktMeldung->next;
	}
*/
}

void TyCheckForRepeat()   // Pruefen ob eine Meldung noch nicht gesendet wurde-> nur wenn ich Master
{
	struct MELDUNG *AktMeldung;

	AktMeldung = FirstMessage;//SH240904 nun eine Liste
	while (AktMeldung != NULL)
	{
		if (AktMeldung->RedStatus)
			SetByte(&AktMeldung->RedStatus,bMsgUpDate,ON);//SH240904 war bMsg2Red aber nicht im Redbus versenden sondern an BMZ?! ueberhaupt noetig?
    AktMeldung = AktMeldung->next;
	}
}
void TyFbfStatRepeat(void)//SH230921 wenn Slave neu startet FBFLedMem wieder herstellen-> nur wenn ich Master
{

	/*FBF-State/Elem transformieren: unnoetig da ich nur Slave(FBI ist Master)
	if(FBFLedMem & 0x01)  statBMZ2FBF(T_RTFIRE, T_ACTIVE); 	else statBMZ2FBF(T_RTFIRE, T_INACTIVE);				//UeE ausgel
	if(FBFLedMem & 0x02)  statBMZ2FBF(T_FIRECTRL, T_OFF); 	else statBMZ2FBF(T_FIRECTRL, T_ON);						//BFS ab
	if(FBFLedMem & 0x04)  statBMZ2FBF(T_SYSTEM, T_ALARM); 	else statBMZ2FBF(T_SYSTEM, T_RESET_NO_TIMER);	//BMZrueck sofort aus
	if(FBFLedMem & 0x08)  statBMZ2FBF(T_RTFIRE, T_OFF); 		else statBMZ2FBF(T_RTFIRE, T_ON);							//UeE ab
	if(FBFLedMem & 0x10)  statBMZ2FBF(T_SOUNDER, T_OFF); 		else statBMZ2FBF(T_SOUNDER, T_ON);						//Ak ab
	if(FBFLedMem & 0x20)  statBMZ2FBF(T_EXTING, T_ACTIVE); 	else statBMZ2FBF(T_EXTING, T_INACTIVE);				//Loeschanlage
	*/
}	

void Chk_TyStatus(unsigned char UnitAdr, unsigned char Status, unsigned char Status2)
{
	if (Status & bStatInit)			// Ein FAT hat Initialisierung angefordert
	{
		if (T_Master == Ty_DevTyp)//nie
		{
			ReqInitTyKundenText = true;	//Ruhetext T_KText nochmal senden
			TyFbfStatRepeat();//LEDs nochmal senden SH230921
		}
//	InitKundenText();						// Nur der Master hat Kundentext
		TyInitFAT();
		//FBFStatus = true; SH260420 raus: Variable FBFStatus nie genutzt
	}
	if (Status & bStatMaster)		// Ein SM3 will Master werden
	{														// Entweder hat ein Slave das gesendet oder 
															// ein Slave hat ein HB Anforderung geschickt 
															// und der Master antwortet das er wieder der Master sein will
		Ty_DevStatus = T_Slave;  // Jetzt bin ich Slave
		Ty_MasterTimeout = 0;		// MasterTimeout auf 0
	}

	UnitAdr = UnitAdr - 0x30;
	if (Status & bStatBMZ)//Geraet hat FATSTOERUNG(ESPA, FT, ...)
	{
		TyFatStoerung |= bStatBMZ;
		SetByte(&device[UnitAdr].State,DEV_Error,ON);
	}
	else
		SetByte(&device[UnitAdr].State,DEV_Error,OFF);
	device[UnitAdr].Unit = TyDeviveTyp;
	
//	TyFatStoerung |= (Status & bStatBMZ);
	Ty_BMZ_StatusA |= (Status & 0x0F);
	Ty_BMZ_StatusB |= (Status2 & 0x0F);
}

void ClearTyRedBus(int BusNr)  				// Emfangspuffer wird initialisiert
{
	//CommTxString(COM1, "***ClearRedBus");CommTxChar(COM1, BusNr+0x30);//
	TyCOM_Data[BusNr].t_start  = 0;
		TyCOM_Data[BusNr].t_cs     = 0;
		TyCOM_Data[BusNr].t_dal    = 0;
		TyCOM_Data[BusNr].t_dal_sp = 0;
		TyCOM_Data[BusNr].t_dal_z  = 0;
		TyCOM_Data[BusNr].ti       = 0;
		TyCOM_Data[BusNr].t_ende   = 0;
		TyCOM_Data[BusNr].TransEn  = true;
		TyCOM_Data[BusNr].TimeoutCnt = 0;
}	

struct sTyMsg NewTyMsg;

char TyGet_Status()
{
	char Stat = 0x20;
	
	if(iUnitTyp == gruSlave)			// Geraet Arbeitet als Slave
	{
		if (SystemStAktiv())
			Stat |= bStatBMZ;						// 090730 FAT Störung Rückmelden
//			TyD_Status[7] |= bStatBMZ;	// alt FAT Störung Rückmelden
		if ((TyCmdInitA) && (TyActChanel == TyRedBus1))
		{
			TyCmdInitA = false;
			Stat |= bStatInit;			// Update Aufforderung
		}	
		if ((TyCmdInitB) && (TyActChanel == TyRedBus2))
		{
			TyCmdInitB = false;
			Stat |= bStatInit;			// Update Aufforderung
		}	
/*
		if (cmdInit)
		{
			cmdInit = false;
			Stat |= bStatInit;			// Update Aufforderung
		}
*/
		return Stat;							// Zurück Rest nur für SM3 oder SIT Master
	}

	if	(Ty_DevStatus == T_Master)
	{	
		Stat |= Ty_BMZ_StatusA;
//if (Ty_BMZ_StatusA)
//	printDbgInt("STAT A",Ty_BMZ_StatusA,3);
	}
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ)
	{
		Stat |= bStatBMZErr;
//		Stat |= bStatBMZ;
	}
	if ((TyCh1_TimeTick > RedTimeout) || (TyCh2_TimeTick > RedTimeout)) // Kanalstoerung rückmelden
		Stat |= bStatBMZ;

#ifdef UNIT_EXTERN			// 090812 ???
	if (AnfangStoerung != NULL)
		Stat |= bStatST;
	return Stat; 
#endif

	if (AnfangAlarm != NULL)
		Stat |= bStatAL;

	if (AnfangStoerung != NULL)
		Stat |= bStatST;

	if (AnfangAbschaltung != NULL)
		Stat |= bStatAB;
	


	return Stat; 
}

char TyGet_Status2()							// 090606 Brandfallsteuerung in Byte 6 packen
{
	char Stat = 0x00;
	if(iUnitTyp == gruSlave)			// Geraet Arbeitet als Slave
		return Stat;		
	
	if (Ty_DevStatus == T_Master)
	{ 
		Stat |= (Ty_BMZ_StatusB);
		if (cSingleTyRedBusB)					//DM100608 BIT fuer Einkanal Betrieb ueber Bus schicken
			Stat |= b_REDA;
	}
	if (AnfangBFSteuerung != NULL)	
		Stat |= bStatBF;
	return Stat;		
}

void TyGetD_HB(unsigned char Target)//HB-Datagramm zusammenstellen
{
						//                                         Byte   0  1  2  3  4  5  6  7  8
						// MA 1 > 0, HB        , AL AB               , , 02 09 24 49 31 30 22 2A 33 03 5D 
						
	TyD_Status[3] = T_HB;									// 3 ID 		==> Heartbeat
	if (ExecTyRuheCmd) 						//  DM091018 Ruhebefehl über den Bus schicken
	{
		TyD_Status[3] = T_RUHE;
		ExecTyRuheCmd = false;
	}
	TyD_Status[4] = device[0].Address;		// 4 Quelle ==>
	TyD_Status[5] = Target;								// 5 Ziel		==>
	TyD_Status[6] = Ty_DevStatus;				// 6 Geräte Modus ==> Master oder Slave
	TyD_Status[6] |= TyGet_Status2();				// 6 Geräte Modus ==> Zusätzlich Status Brandfallsteuerung
 //printDbgInt("Stat2",TyD_Status[6],3);
	TyD_Status[7] = TyGet_Status();					// 7 Status ==>
	TyD_Status[8] = device[0].Unit;				// 8 Geraet ==>
}

int TyChkMsg(struct MELDUNG *Liste)									// Meldungslisten durchsuchen-> nur wenn ich Master
{
	return false;//SH240911 es werden keine Msg in Tyco gesendet
/*
	struct MELDUNG *Hilf;	

	Hilf = Liste;
	while (Hilf != NULL)
	{
		if (Hilf->RedStatus & bMsg2Red)								// Meldung ist zum Senden markiert
		{
			SetByte(&Hilf->RedStatus, bMsg2Red, OFF);
			if (Hilf->RedStatus & bMsgUpDate)						// Meldung ist eine Update Meldung
			{
				TyMsg_Add(Hilf,T_UPDATE);
				SetByte(&Hilf->RedStatus, bMsgUpDate, OFF);
			}
			else
				TyMsg_Add(Hilf,T_DATA);
			if (Hilf->RedStatus)
			{
				TyMsgData.Target = Hilf->RedStatus;	// Ueberschreiben von Target gesetzt in TyMsg_Add
//printDbgInt("DMxx2 ",TyMsgData.Target,3);
				Hilf->RedStatus = 0;
//printDbgInt("CHKMSG 2",Hilf->MsgNr,4);
			}

//printDbgInt("xxRED  ",Hilf->MsgNr,4);

//			if (Hilf->RedStatus & bMsgDelete)						// Meldung soll nach Verarbeitung gelöscht werden
//				SetByte(&Hilf->RedStatus, bMsgFree, ON);	// Setzen des loeschbits
			AktUGISBusMsg = Hilf;
			return(true);
		}

		if (Hilf->RedStatus)
		{
// printDbgInt("CHKMSG 3",Hilf->MsgNr,4);
				SetByte(&Hilf->RedStatus, bMsg2Red, ON); // Mit Verzoegerung Meldung erneut uebertragen
		}		

		Hilf = Hilf->next;	
	}	
	return(false);
	*/
}

int TyCheckFBFTasten()//SH240823 nur hier gebraucht: gibts neue LEDs?(egal welche, nicht bestaetigen)
{
	int i;

	if ((!FBFAktiv) && (!SuAb2BMZ))					// FBF nicht aktiv zurueck
		return false;

	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFOutProcess)
		{
			//CommTxString(COM1, "\tNeue Taste(n) im Arr gefunden");//
			return true;  // Neue Daten
		}
	}
	return false;	  // Nichts neues
}

char TyNewData()
{
	//CommTxString(COM1, "\tTyNewData(Taste check)");//
	/* SH240911 werden keine Msg in Tyco gesendet -> nur wenn ich Master
	if (TyMsgData.Target)
		return(true);
	if (TyChkMsg(AnfangAlarm))
		return(true);
	if (TyChkMsg(AnfangStoerung))								// !=0 Pruefe ob neue MSG im Stoerungsspeicher
		return(true);
	if (TyChkMsg(AnfangAbschaltung))						// !=0 Pruefe ob neue MSG im Abschaltungsspeicher
		return(true);
	if (TyChkMsg(AnfangBFSteuerung))						// !=0 Pruefe ob neue MSG im Brandfall Speicher
		return(true);
	*/
	if (TyCheckFBFTasten())									// gibts irgend neue FBF-Tasten?
		return(true);
	return(false);	
}

//------------------------------------------------------------------------------------------------------------------
void TyGetD_ACK(unsigned char Target) 		// ACK Telegramm aufbereiten
{
//	int len = 9;
	int len =0;

	len = TyD_Status[1] ; //Arr[1] = 0x09 = len
	TyD_Status[2] = TyFrameNr;  							// Frame Nr bestaetigen
	TyD_Status[3] = T_ACK;
	TyD_Status[4] = device[0].Address;
	TyD_Status[5] = Target;
//#ifdef BMZ_TycoProfile //SH200520

	//if(sysconpro_config.AlternativesProtokoll() )  //SH260414 gibts nicht mehr: eigene Anpassung
#ifdef BMZ_AlterRedBus
	{
		TyD_Status[6] = T_Slave;
		TyD_Status[6] |= TyGet_Status2(); //im normalen RedBus Status und Brandfall
		TyD_Status[7] = TyGet_Status();


		if ((iUnitTyp != gruSlave) && (!ExecTyRuheCmd))			// DM091018 Geraet ist Master
		{
			//CommTxString(COM1, "\tICH BIN KEIN MASTER!");//
			// (Hearbeat UND neue Meldung im Puffer)  ODER ( Geraet 0 )
			if ((T_HB == TyToken) && ((TyNewData())	|| (Ty_DevTyp == T_Master)))
																															// Wenn Meldung im Puffer, diese senden
			{
				TyD_Status[7] = TyD_Status[7] |= bStatMaster;
				Ty_DevStatus = T_Master;  // Jetzt bin ich Master
				Ty_SlaveTimeout = 0;
			}
		}

		if (ExecTyRuheCmd) 						//  DM091018 Ruhebefehl über den Bus schicken
		{
			TyD_Status[3] = T_RUHE;
			ExecTyRuheCmd = false;
		}
		TyD_Status[8] = device[0].Unit;
	}
#else//Tyco FBI
	{
		HD_DisplayIsON=ft.leds[get_display()][LED_HGB].ist;//SH240902 akt. Status  ###ft.leds[] geht nur an diesem Geraet!!
		TyD_Status[6] = T_Slave | T_MajorVersion | (HD_DisplayIsON ? T_BackLightON : T_BackLightOFF);//bei Tyco anstatt Brandfall
				/*T_Slave 				0x30
				 * T_MajorVersion	0x02
				 * Backlight_ON 	0x80
				 * Backlight_OFF 	0x00
				 * => 0x32 || 0xB2     */
		TyD_Status[7] = TyGet_Status();
		//TyD_Status[8] = U_FATFBF;//fuer Tyco immer FAT/FBF!!
		TyD_Status[8] = device[0].Unit;//SH260512 nun mit echtem Geraet ###-> immer U_FATFBF?
	}
#endif
	TyD_Status[len+1] = CalcBCC(TyD_Status, len);//SH240903
	//CommTxString(COM1, "\nmit  BCC:");CommTxArr(COM1, TyD_Status,11);//
}
//------------------------------------------------------------------------------------------------------------------senden
void TySenden(uint8_t Arr[])
{
	int len;
	//CommTxString(COM1, " =>TySenden\t");//

	TyComToggle++;
	TyFrameNr++;

	Arr[2] = TyFrameNr;			// Frame Nummer setzen
	ActTyFrameNr = TyFrameNr;

	SlaveTyFrameNr = TySendArr[2];
	if ((Arr[3] != T_DATA)	&& (Arr[3] != T_UPDATE))	   // Wenns keine Daten sind ACK Frame Nr ungültig machen
		SlaveTyFrameNr++;

	len = Arr[1] ;
	//Set_BCC((unsigned char*) Arr, len);
	TyD_Status[len+1] = CalcBCC(Arr, len);//SH240903

	if (cSingleTyRedBusB)
	  TyComToggle = 0;		// DM100608 Es wird immer nur auf einem Kanal gesendet (Keine Redundanz)
	
	if ((TyComToggle % 2) == 0)
	{
		TyActChanel = TyRedBus1;
		DbgTyBus(TyCOM_Data[TyRedBus1].ComNr,Arr[4], Arr[5], Arr[3],'T');

		TyCOM_Data[TyRedBus1].TransEn = false;
		CommTxArr(TyCOM_Data[TyRedBus1].ComNr,(uint8_t*)Arr,len+1);
		TyTraceRed2(Arr, len+1,TyCOM_Data[TyRedBus1].ComNr,SM42BMZ);//SH241024
	}
	else
	{
		TyActChanel = TyRedBus2;
		DbgTyBus(TyCOM_Data[TyRedBus2].ComNr,Arr[4], Arr[5], Arr[3],'T');

		TyCOM_Data[TyRedBus2].TransEn = false;
		CommTxArr(TyCOM_Data[TyRedBus2].ComNr,(uint8_t*)Arr,len+1);
		TyTraceRed2(Arr, len+1,TyCOM_Data[TyRedBus2].ComNr,SM42BMZ);//SH241024
	}

	TyCOM_Data[TyRedBus1].TimeoutCnt = 0;			// Timeout neu setzen
	TyCOM_Data[TyRedBus2].TimeoutCnt = 0;			// Timeout neu setzen
}
//------------------------------------------------------------------------------------------------------------------

void SetTySendArr(unsigned char Arr[], unsigned char len)
{
	TySendLen = len;
	memcpy(TySendArr,Arr,TySendLen);
}
//------------------------------------------------------------------------------------------------------------------

void TySet_MsgHeader(char Token, char Target)
{
		TyDataLenght = 0;
		TyMessageToSend[TyDataLenght] = 0x02;	TyDataLenght++;  		// 0 STX
		TyMessageToSend[TyDataLenght] = 0x00;	TyDataLenght++;			// 1 DATAL
		TyMessageToSend[TyDataLenght] = 0x00;	TyDataLenght++;			// 2 Frame Nr.
		TyMessageToSend[TyDataLenght] = Token;	TyDataLenght++;	  // 3 Token
		TyMessageToSend[TyDataLenght] = TyAdr;	TyDataLenght++;		// 4 Quelle
		TyMessageToSend[TyDataLenght] = Target;	TyDataLenght++;	  // 5 Ziel
		//if(sysconpro_config.AlternativesProtokoll() )  //SH260414 gibts nicht mehr: eigene Anpassung
#ifdef BMZ_AlterRedBus
		{
			//TyMessageToSend[TyDataLenght++] = T_Slave;							// 6 Routing FAT
			TyMessageToSend[TyDataLenght++] = Ty_DevStatus;						// 6 Status
			TyMessageToSend[TyDataLenght++] = Token;	  							// 7 Datenart
			TyMessageToSend[TyDataLenght++] = device[0].Unit;//U_SM3	// 8 Geraet
		}
#else
		{
			HD_DisplayIsON=ft.leds[get_display()][LED_HGB].ist;//SH240902 akt. Status  ###ft.leds[] geht nur an diesem Geraet
			TyMessageToSend[TyDataLenght++] = T_Slave | T_MajorVersion | (HD_DisplayIsON ? T_BackLightON : T_BackLightOFF);	// 6 Routing
			/*T_Slave 				0x30
			 * T_MajorVersion	0x02
			 * Backlight_ON 	0x80
			 * Backlight_OFF 	0x00
			 * => 0x32 || 0xB2     */
			TyMessageToSend[TyDataLenght++] = Token;	  							// 7 Datenart
			//TyMessageToSend[TyDataLenght++] = U_FATFBF;								// 8 Geraet Ich bin ein FAT/FBF!!!
			TyMessageToSend[TyDataLenght++] = device[0].Unit;//U_SM3	// 8 Geraet SH260512 nun echtes Geraet ###-> immer U_FATFBF?
		}
#endif
/*
#else
		//TyMessageToSend[TyDataLenght++] = T_Slave;							// 6 Routing FAT
		TyMessageToSend[TyDataLenght++] = Ty_DevStatus;						// 6 Status
		TyMessageToSend[TyDataLenght++] = Token;	  							// 7 Datenart
		TyMessageToSend[TyDataLenght++] = device[0].Unit;//U_SM3	// 8 Geraet
#endif
*/
		TyMessageToSend[TyDataLenght] = 0x31;	TyDataLenght++;			// 9 UGIS
		TyMessageToSend[TyDataLenght] = 0x20;	TyDataLenght++;			// 10 Reserviert
		TyMessageToSend[TyDataLenght] = 0x20;	TyDataLenght++;			// 11 Reserviert
}

//------------------------------------------------------------------------------------------------------------------
void TyGet_Msg2Send(struct sTyMsg *TyMsg, unsigned char cTargetBMZ) // -> nur wenn ich Master
{

	char sz_MyGruppe[12]= "00000000000";
	char sz_MyMelder[4] = "0000"; 
	char sz_MyText1[21] = "                    ";
	char sz_MyText2[21] = "                    ";
	//struct MELDUNG *SuchItem;
	//char hilf[2] = " ";
	char sTime[9];
	long tmpTime;
	unsigned char tmpDStatus;  // ##DM100506 
	struct MELDUNG *myMsgRec;
	
	if (T_FBFSTAT == TyMsg->TyToken)			// (SM3 an BMZ) FBF Status von BMZ im REDBUS senden
	{
		//CommTxString(COM1, "\t Token T_FBFSTAT:FBF-LEDs zu senden??");// eigentlich nie da immer von FBI
		TySet_MsgHeader(T_FBFSTAT, cTargetBMZ);
		memcpy(&TyMessageToSend[TyDataLenght],TyMsg->szData,5); 	TyDataLenght = TyDataLenght + 5;
		TyMessageToSend[TyDataLenght] = 0x03;	TyDataLenght++;
		TyMessageToSend[1] = TyDataLenght - 1;
		return;
	}

	if (T_FBFCMD == TyMsg->TyToken)			// ##DM_SIT  (SM3 mit FBF oder SIT mit FBF) FBF Commando im REDBUS senden
	{
		//CommTxString(COM1, "\t Token T_FBFCMD:FBF-Taste zu senden");// Taste an FBI
		TySet_MsgHeader(T_FBFCMD, cTargetBMZ);
		memcpy(&TyMessageToSend[TyDataLenght],TyMsg->szData,5); 	TyDataLenght = TyDataLenght + 5;
		TyMessageToSend[TyDataLenght] = 0x03;	TyDataLenght++;
		TyMessageToSend[1] = TyDataLenght - 1;
		return;
	}

	if (T_KText == TyMsg->TyToken)							// Kunden Texte senden
	{
		TySet_MsgHeader(T_KText, cTargetBMZ);
		//memcpy(&TyMessageToSend[TyDataLenght], DispKundenText.line0,20); 		TyDataLenght = TyDataLenght + 20;
		ReplaceUmlautTyco(&(char)TyMessageToSend[TyDataLenght], DispKundenText.line0,20); TyDataLenght = TyDataLenght + 20;//SH240911
		//memcpy(&TyMessageToSend[TyDataLenght], DispKundenText.line1,20); 		TyDataLenght = TyDataLenght + 20;
		ReplaceUmlautTyco(&(char)TyMessageToSend[TyDataLenght], DispKundenText.line1,20); 		TyDataLenght = TyDataLenght + 20;//SH240911
		//memcpy(&TyMessageToSend[TyDataLenght], DispKundenText.line2,20); 		TyDataLenght = TyDataLenght + 20;
		ReplaceUmlautTyco(&(char)TyMessageToSend[TyDataLenght], DispKundenText.line2,20); 		TyDataLenght = TyDataLenght + 20;//SH240911
		TyMessageToSend[TyDataLenght] = 0x03;	TyDataLenght++;
		TyMessageToSend[1] = TyDataLenght - 1;

		return;
	}

	//DM170925 Neue Routine
	myMsgRec = TyMsg->msgRec;
	strcpy(sz_MyGruppe, myMsgRec->szGruppe);
	strcpy(sz_MyMelder,myMsgRec->szMelder);
	//memcpy(sz_MyText1,myMsgRec->szText1,20);
	ReplaceUmlautTyco(sz_MyText1,myMsgRec->szText1,20);//SH240911
	//memcpy(sz_MyText2,myMsgRec->szText2,20);
	ReplaceUmlautTyco(sz_MyText2,myMsgRec->szText2,20);//SH240911

	tmpTime = myMsgRec->TimeStamp;
	tmpDStatus = myMsgRec->cDStatus;
	if (myMsgRec->RedStatus & bMsgDelete)						// Meldung soll nach Verarbeitung gelöscht werden
		SetByte(&myMsgRec->RedStatus, bMsgFree, ON);	// Setzen des loeschbits
		

	itoa(tmpTime,sTime,16);
// printDbg("sTime  ",sTime);
	Leding0(sTime,8);
	
//	Set_MsgHeader(T_DATA, TyMsg->cTarget);
	TySet_MsgHeader(TyMsg->TyToken, cTargetBMZ);
	if (tmpDStatus)
	  SetByte(&TyMessageToSend[TyDataLenght-1],tmpDStatus, ON); //DM100506 Byte 11 aus Header wird missbraucht

	TyMessageToSend[TyDataLenght] = TyMsg->cModus; 					TyDataLenght++; // 12 Modus
	memcpy(&TyMessageToSend[TyDataLenght],sz_MyGruppe,11);    TyDataLenght = TyDataLenght + 11;
	memcpy(&TyMessageToSend[TyDataLenght],sz_MyMelder,3); 		TyDataLenght = TyDataLenght + 3;
	TyMessageToSend[TyDataLenght] = 0x41;	TyDataLenght++;  // Text Parameter
	memcpy(&TyMessageToSend[TyDataLenght],sz_MyText1,20); 		TyDataLenght = TyDataLenght + 20;
	memcpy(&TyMessageToSend[TyDataLenght],sz_MyText2,20); 		TyDataLenght = TyDataLenght + 20;
	memcpy(&TyMessageToSend[TyDataLenght],sTime,8); 					TyDataLenght = TyDataLenght + 8;
	TyMessageToSend[TyDataLenght] = 0x03;											TyDataLenght++;
	TyMessageToSend[1] = TyDataLenght - 1;
}

void TyGetD_HB_Master()  // Telegramm um SM3 0  wieder zum Master zu machen
{
	TyGetD_HB(0x30);			// HB zum Master
	SetTySendArr(TyD_Status,10);
}

unsigned char TyNextBMZ(unsigned long val)		// Fuer jedes Geraet gibt es ein BIT (4 Byte)
{
	unsigned char i;
	long x = 1;
	for(i=1;i<32;i++)													// Pruefen ob ein BIT gesetzt ist
	{
		if (val & x)
			return(i);
		x<<=1;
	}	
	return 0;//SH240823 sonstFehler weil kein return
}

void TyNextData()						// naechste Sendedaten holen
{
	char count;

	if ((Ty_DevTyp == T_Slave) && (Ty_SlaveTimeout > 16))	// Nach max 17 sec wird wieder an Master uebergeben
	{
		TyGetD_HB(0x30);
		SetTySendArr(TyD_Status,10);
		TyFrameCount = 0;
		return;
	}	
//CommTxString(COM1, "\tTyNextData(Taste raus)");//
	if (TyStartCount > 5)															// DM100721  Die ersten 5 Sek nichts schicken
/*SH240911 es werden keine MSG in Tyco geschickt
	 if (!TyMsgData.Target)												// !=0 Aktuelle MSG ist noch nicht an alle BMZ gesendet
		if (!TyChkMsg(AnfangAlarm))											// !=0 Pruefe ob neue MSG im Alarmspeicher
			if (!TyChkMsg(AnfangStoerung))								// !=0 Pruefe ob neue MSG im Stoerungsspeicher
			 if (!TyChkMsg(AnfangAbschaltung))						// !=0 Pruefe ob neue MSG im Abschaltungsspeicher
				if (!TyChkMsg(AnfangBFSteuerung))						// !=0 Pruefe ob neue MSG im Brandfall Speicher
				 if (!TyChkMsg(AnfangHistory))						// DM230626 Alle Ruhemeldungen ueber Redbus !=0 Pruefe ob neue MSG im Brandfall Speicher
*/
				  if (!TyNewFBFStat())												// !=0 Pruefe ob neuese FBF-Taste Kommando existiert
				   if (ReqInitTyKundenText) TyInitKundenText();// Pruefe Kundentext
//					 else
//					 	CheckForRepeat();  // Pruefen ob Meldung widerholt werden muß 
	
	if (TyMsgData.Target)		// Wenn Meldung im Puffer, diese senden
	{ 

		TyCurrentTyTargetBMZBin = TyNextBMZ(TyMsgData.Target);
		Bit2Long(&TyMsgData.Target,TyCurrentTyTargetBMZBin,OFF);
		CurrentTyTargetBMZ = TyCurrentTyTargetBMZBin + 0x30;

		if (NewTyMsg2Send)					// Neue Meldung im Puffer wird an das erste Geraet gesendet
		{
			NewTyMsg2Send = false;
			TyGet_Msg2Send(&TyMsgData,CurrentTyTargetBMZ);
		}
		else											// Aktuelle Meldung wird an alle weiteren Geraete gesendet
		{	
			TyMessageToSend[5] = CurrentTyTargetBMZ;	  // 5 Ziel
		}	
		SetTySendArr(TyMessageToSend,TyMessageToSend[1]+2);
		SlaveNewTyData = 1;
	}
	else							// Ansonsten Heartbeat senden
	{
		if (Ty_DevTyp == T_Master)
		{
			TyHB_Ch_Change = !TyHB_Ch_Change;
			if ((TyHB_Ch_Change) || (cSingleTyRedBusB))   //DM211019 Heartbeat nur einmal wenn Ein Kanal Betrieb
			{
				count = AktTyHeartbeat;
				count++;
				if (device[count].Address != NoDevice) 
					AktTyHeartbeat = count;
				else
				{
					TyCheckRedStoerung();
					AktTyHeartbeat = 1;
					Ty_BMZ_StatusA = 0;
					Ty_BMZ_StatusB = 0;
					TyFatStoerung = 0;			// Erstes Geraet  Gesamtstoerung zuruecksetzen
				}
			}	
			TyGetD_HB(device[AktTyHeartbeat].Address);
			SetTySendArr(TyD_Status,10);
		}
		else
		{
			TyGetD_HB(0x30);
			SetTySendArr(TyD_Status,10);
		}	
	}
	TyFrameCount = 0;
}

void TySend_FBFCMD(char* szFBF)  // (FBF an SM3 oder SIT an SM3)  FBF Command im REDBUS senden
{
//	Set_MsgHeader(T_FBFCMD, TyDevSource);
	TySet_MsgHeader(T_FBFCMD, TyDevSource);
	//CommTxString(COM1, " =>TySend_FBFCMD");//
	memcpy(&TyMessageToSend[TyDataLenght], szFBF, 5); 		TyDataLenght = TyDataLenght + 5;

	TyMessageToSend[TyDataLenght] = 0x03;	TyDataLenght++;
 	TyMessageToSend[1] = TyDataLenght - 1;
	TyMessageToSend[2] = TyFrameNr;  							// Frame Nr bestaetigen
	
	SetTySendArr(TyMessageToSend,TyDataLenght);
	TyMessageToSend[18] = CalcBCC(TyMessageToSend, TyMessageToSend[1]);//Cheksum
	DbgTyBus(Ty_SlaveCh,TyMessageToSend[4], TyMessageToSend[5], TyMessageToSend[3],'T');

	CommTxArr((com_t)Ty_SlaveCh, (uint8_t*) TyMessageToSend,TyMessageToSend[1]+2);
	TyTraceRed2(TyMessageToSend, TyMessageToSend[2]+2,(com_t)Ty_SlaveCh,SM42BMZ);//SH241024
	//CommTxArr(COM1, (uint8_t*) TyMessageToSend,TyMessageToSend[1]+2);//oder TyDataLenth
}

void TyTransmit(void)//etwas zu antworten?(in Process aufgerufen - auch wenn anderer angepollt!)
{
	char szFBF[6] = "     ", i=0;
	unsigned char OutElement=0, OutState=0;

	if (SendTyDelay > 7)   // ca 60 ms Verzoegern nach erhaltenem Telegramm ==> Umschalten des Kanals auf BMZ
	{
		if ((TyCOM_Data[TyRedBus1].TransEn != true) || (TyCOM_Data[TyRedBus2].TransEn != true))
		{
			//CommTxString(COM1, "\tTransmit return");//
			return;
		}

		if (T_Slave == Ty_DevStatus)		// Ich bin Slave (FBF-Tasten nur Slave->Master moeglich)
		{
			//CommTxString(COM1, " #1");//
			if (T_ACK == Ty_SlaveCmd)   	// Acknowledge senden
			{
				if(TransmitCounter<100)
				{
					TransmitCounter++;
					//CommTxString(COM1, "\tTransmitCounter: ");CommTxChar(COM1, TransmitCounter);//
					if(TransmitCounter<2)//alle Tasten Standardzustand senden: nicht UeE pruefen!
						for(i=0;i<10;i++)//normal: alle Tastenzustaende senden: UEpruef nicht weil immer umschalten
							if( ArrFBFData[i].FBFOutElement == Taste_UE_Pruefen)
							{
								//CommTxString(COM1, "\t##Start: UEpruef nix repeat");//
								ArrFBFData[i].FBFOutProcess = false;
								SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, OFF);	//
							}
				}

#ifdef BMZ_AlterRedBus
				//if(sysconpro_config.AlternativesProtokoll() && (SendBMZrLos && FBF_Present) )//SH260414 hier raus: separate Anpassung
				if(SendBMZrLos && FBF_Present)
				{
					//CommTxString(COM1, "\tBMZr los senden\t");//
					SendBMZrLos=false;
					strcpy(szFBF, "44000");//Stelle=0x34, Element=0x34,0x30, State=0x30,0x30
					TySend_FBFCMD(szFBF);//szFBF[6]=
				}
				else
#endif
				//eigentlich NewFBFCmd2BMZ(zsFBF) nutzen = Funktion um in UGIS zu senden - diese Funktion als an BMZ gesendet. szFBFin RedBus[6] und UGIS[8]
				if( (FBF_Present) && (true == NewFBF4BMZ(&OutElement, &OutState)) )//neue Taste?
				{
					//CommTxString(COM1, " Abholung: TyTransmit()");//hier werden Tasten abgeholt
					//Convert_TasteszFBF_SM4_to_SM3(szFBF, OutElement, OutState);
					if(false==Convert_TasteszFBF_SM4_to_SM3(szFBF, OutElement, OutState) )//FBF-Befehl abgeholt aber nicht zu senden->ACK senden
					{
						//CommTxString(COM1, "\tFBF (BMZr los) nicht senden =>ACK senden");//
						//SH250226 nur ACK senden: TyFBI macht bei loslassen BMZr keinen RESET
						TyGetD_ACK(TyDevSource);//ACK senden ( TyNextData()//HB senden
						DbgTyBus(Ty_SlaveCh,TyD_Status[4], TyD_Status[5], TyD_Status[3],'T');
						CommTxArr((com_t)Ty_SlaveCh, TyD_Status,11);
						TyTraceRed2(TyD_Status, 11,(com_t)Ty_SlaveCh,SM42BMZ);//SH241024
					}
					else//gueltiger FBF-CMD
					{
						//CommTxString(COM1, "\tFBF-Taste senden");//
						TySend_FBFCMD(szFBF);//Taste gefunden
					}
				}
				else//keine Taste: ACK senden
				{
					TyGetD_ACK(TyDevSource);//ACK senden ( TyNextData()//HB senden
					DbgTyBus(Ty_SlaveCh,TyD_Status[4], TyD_Status[5], TyD_Status[3],'T');
					CommTxArr((com_t)Ty_SlaveCh, TyD_Status,11);
					TyTraceRed2(TyD_Status, 11,(com_t)Ty_SlaveCh,SM42BMZ);//SH241024
					//CommTxString(COM1, " =>ACK senden");CommTxChar(COM1, Ty_SlaveCh);//
				}
//****************************************************
				if (Ty_SlaveCh == TyRedBus1)
					TyComToggle = 0;
				else
					TyComToggle = 1;
				TyCOM_Data[TyRedBus1].TimeoutCnt = 0;			// Timeout neu setzen
				TyCOM_Data[TyRedBus2].TimeoutCnt = 0;			// Timeout neu setzen //wiso beide?
			}
			Ty_SlaveCmd = 0;
			SendTyDelay = 1;
			return;
		}

// printDbgInt("STEC",TySlaveTransErrCount,5);
//		if ((Ty_DevTyp != T_Master)	&& (TySlaveTransErrCount > 2))	// 081218 Wenn Slave nicht senden kann
		if ((Ty_DevTyp != T_Master)	&& (TySlaveTransErrCount > 6))	// 090812 Wenn Slave nicht senden kann
		{																		// Slave konnte Telegramm nicht senden
			//CommTxString(COM1, " #2");//
			TySlaveTransRepCount++;
//printDbgInt("STRC",TySlaveTransRepCount,5);
			TySlaveTransErrCount=0;							// Zurücksetzen für naechsten 3 Versuche
			if (TySlaveTransRepCount < SlaveTransRepMax)
			{
				TyGetD_HB_Master();									// Ich gebe auf und sende HB zum Master
			 	TyFrameOK = 0;
				TySenden( TySendArr);
				SendTyDelay = 1;
				if (SlaveNewTyData == 1)
				{
					SlaveNewTyData = 0;
					if (AktUGISBusMsg != NULL)
					{
						Bit2Long(&(uint32_t)AktUGISBusMsg->RedStatus,TyCurrentTyTargetBMZBin,ON);  // Konnte nicht gesendet werden
// printDbgInt("Repeat",AktUGISBusMsg->FATStatus,2);
					}	
					if (TyFBFMsgProcess < 5) // Max 5 mal FBF Status senden
					{
						ArrFBFData[FBFActArrNr].FBFInProcess = true;  // Aus nicht verarbeitet auf nicht verarbeitet setzen
					}
					else
						TyFBFMsgProcess = 0;		// Meldung wird nach 5 Fehlversuchen verworfen
				}
				return;
			}
			else
			{
// printDbg("WEITER","------");
				TySlaveTransRepCount = 0;
				TyFrameCount = 6;
				TyFBFMsgProcess = 0;
			}
		}

// printDbgInt("A_TAIL",Msg_Tail,3);
		if ((TyFrameOK == 1) || (TyFrameCount > 5)) // Bestaetigt oder 5 Fehlversuche
		{
			//CommTxString(COM1, " #3");//
			TyNextData();
			TySlaveTransErrCount = 0;
//printDbgInt("B_TAIL",Msg_Tail,3);
		}
		else
		{
			//CommTxString(COM1, " #4");//
			TyHB_Ch_Change = false;		// Probleme auf einem Kanal deshalb kein extra HB auf anderem Kanal
		}

		TyFrameCount++;
		if (Ty_DevTyp != T_Master)		// 081218 Wenn Slave nicht senden kann
		{
			TySlaveTransErrCount++;
		}
	 	TyFrameOK = 0;

		TySenden( TySendArr);
		SendTyDelay = 1;
	}	
}

void TyCheckBus(void)											// Address Check during initialisation
{
	if (TyAdr_Chk_Wait == Adr_Chk_Time)
	{
		TyAdr_Chk_Enabled = false;						// Address check ended
	}
	TyAdr_Chk_Wait++;//jede sec
	//CommTxString(COM1, "\tTyCheckBus...");
}

void TyOnRedBusTimer(void)  // alle 10 ms
{
	int i = 0;
	//static uint8_t TyCh1Err = 0;
	//static uint8_t TyCh2Err = 0;


	TyCOM_Data[TyRedBus1].TimeoutCnt++;
	if (TyCOM_Data[TyRedBus1].TimeoutCnt > 30)  // nach 30 * 10 ms = 300 ms muß Antwort da sein
		ClearTyRedBus(TyRedBus1);									// ansonsten wird Schnittstelle freigegeben
	TyCOM_Data[TyRedBus2].TimeoutCnt++;
	if (TyCOM_Data[TyRedBus2].TimeoutCnt > 30)  // nach 30 * 10 ms = 300 ms muß Antwort da sein
		ClearTyRedBus(TyRedBus2);									// ansonsten wird Schnittstelle freigegeben



	SendTyDelay++;

	TyTenMsCnt++;
	if (TyTenMsCnt < 100)
	{
		return;
	}
	TyTenMsCnt = 0;
	// **********************************************************************Ab hier jede sec

//printDbg("§ ","");

	if ((Ty_DevTyp == T_Master) && (Ty_DevStatus == T_Slave))
	{
		Ty_MasterTimeout++;
		if (Ty_MasterTimeout > 20)				// Nach max 20 sec wird Geraet 0 automatisch der Master
		{
			Ty_DevStatus = T_Master;
			Ty_MasterTimeout = 0;
		}	
	}

	if (TyAdr_Chk_Wait <= Adr_Chk_Time) 				// Address Check  ersten 5 sek nichts machen
	{
		TyCheckBus();
		return;
	}

	if (TyStartCount < 100)
		TyStartCount++;

	if ((Ty_DevTyp == T_Slave) && (Ty_DevStatus == T_Master))
	{
		Ty_SlaveTimeout++;
		if (Ty_SlaveTimeout > 18)				// Nach max 18 sec wird SM3 Slave wieder Slave
		{
			Ty_DevStatus = T_Slave;
			Ty_SlaveTimeout = 0;
		}	
	}

	//Timeout letzter Empfang Slaves(nur gibt nur [1]) -> Ch_Err
	for(i=1;i<TydeviceAnz+1;i++)
	{
		if (Unit_Adress != i)  // Nicht meine eigene Adresse pruefen ehem. Unit_Adress
		{
			if (cSingleTyRedBusB)  device[i].Ch1_Time = 1;			// DM100608 Keine Redundanz Kanal 1 immer OK

			if (device[i].Ch1_Time < 100)
			{
				device[i].Ch1_Time++;
				//TyCh1Err=false;
			}	
			//else TyCh1Err = true;//100sec nix empfangen
	
			if (device[i].Ch2_Time < 100) 
			{
				device[i].Ch2_Time++;
				//TyCh2Err=false;
			}	
			//else TyCh2Err=true;
		}	
	}

	//++
	if (TyCh1_TimeTick < 0xFE)	TyCh1_TimeTick++;	//=0 bei Empfang
	if (TyCh2_TimeTick < 0xFE)	TyCh2_TimeTick++;
	if (cSingleTyRedBusB) TyCh2_TimeTick = 0;						// DM100608 Keine Redundanz Kanal 2 immer OK
	if (LastTyAccess_Tick < 0xFF)	LastTyAccess_Tick++;
/*
	if( ((TyCh1_TimeTick>4) || (TyCh2_TimeTick>4)) &&((TyCh1_TimeTick%5==0) || (TyCh2_TimeTick%5==0)) ){
	CommTxString(COM1, "\n\nTyCh1_TimeTick:");CommTxChar(COM1, TyCh1_TimeTick);//
	CommTxString(COM1,   "\nTyCh2_TimeTick:");CommTxChar(COM1, TyCh2_TimeTick);}//
*/

	//Timeout Stoerung Einzelkanal:(sollte kommen nachdem BMZ erkannt hat: sonst wenn bStatSt==0 gleich wieder geloescht
	//Timeout1
	if ((TyCh2_TimeTick > RedTimeout) && !(device[0].State & DEV_ErrCh2) )
	//if ((TyCh1_TimeTick > RedTimeout) && !(TyCh1Err) )
	{
		//CommTxString(COM1, "\nSetTimeout2");//
		device[0].State |= DEV_ErrCh2;
		TySetCh2Stoerung();
	}
	else if((TyCh2_TimeTick < RedTimeout) && (device[0].State & DEV_ErrCh2) )
	//else if((TyCh1_TimeTick < RedTimeout) && (TyCh1Err) )
	{
		//CommTxString(COM1, "\nReSetTimeout2");//
		device[0].State &= ~DEV_ErrCh2;
		TyClearCh2Stoerung();
	}
	//Timeout2
	if ((TyCh1_TimeTick > RedTimeout) && !(device[0].State & DEV_ErrCh1) )
	{
		//CommTxString(COM1, "\nSetTimeout1");//
		device[0].State |= DEV_ErrCh1;
		//TyCh2Err=true;
		TySetCh1Stoerung();
	}
	else if((TyCh1_TimeTick < RedTimeout) && (device[0].State & DEV_ErrCh1) )
	{
		//CommTxString(COM1, "\nReSetTimeout1");//
		device[0].State &= ~DEV_ErrCh1;
		TyClearCh1Stoerung();
	}

	//Leitungstoerung: nix geht
	if( (LastTyAccess_Tick > RedTimeout)
	|| ((device[0].State & DEV_ErrCh1) && (device[0].State & DEV_ErrCh2)) //beide Kanaele gestoert
	|| (cSingleTyRedBusB && (device[0].State & DEV_ErrCh1)) )//Einkanalbetrieb: einziger gestoert
	{
		//CommTxString(COM1, "\nLeitungsstoerung BMZ\n");//
		LeitungsstoerungOn();
	}
	else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ)//noch ansteht
		LeitungsstoerungOff();

	/* SH260414 gibts nicht da FBI/RedBus-Anpassung immer Slave
	//dev[0].Status = ich -> Meldung ausgeben, LeitungsstoerungBMZ
	if (device[0].State != device[0].StateOld)  // Meldung ausgeben
	{
		device[0].StateOld = device[0].State;
		if (device[0].State & DEV_ErrCh1){
			TySetCh1Stoerung();
		}
		else
		{
			TyClearCh1Stoerung();
		}

		if (device[0].State & DEV_ErrCh2){
			TySetCh2Stoerung();
		}
		else{
			TyClearCh2Stoerung();
		}
	 */
}
/*
char GetTydeviceAnz()
{
	unsigned char cByte;

	cByte = 1;//DeviceAnzahl im Bus -> hier irrelevant da FBI immer Master! Sende nie selbst im alten RedBus an Tln??
	cByte &= 0x0f;
	return(cByte);
}
*/
//-------------------------------------------------------------------------------------------------------------
void InitTyRedBus(void)
{
	//SH200122 SM3 && TydeviceAnz>0 -> MSG2RED=true
	int i;
	//char tmp[2] = " ";
	/*
	device[0].Address 	eigene Adresse in ASCII
	TyAdr 							eigene Adresse in ASCII
	cMyAdr 							eigene Adressein hex nur für Cursoranzeige
	TydeviceAnz 					Anz. weitere RedBus-Tln. in hex
	*/
	
	//Init COM
 	InitCom(TyRedBus1, br9600, paNone, db8, sb1);
 	InitCom(TyRedBus2, br9600, paNone, db8, sb1);


 	// Alle 32 Geraete auf LEER setzen
	for(i=0;i<MaxDevice-1;i++)	
	{
		device[i].Address = NoDevice;
		device[i].Unit 	  = 0;
		device[i].State   = 0;
		device[i].StateOld = 0;
	}

	//Datenstruktur beide Kanaele
	TyCOM_Data[TyRedBus1].t_start  = 0;
	TyCOM_Data[TyRedBus1].t_cs     = 0;
	TyCOM_Data[TyRedBus1].t_dal    = 0;
	TyCOM_Data[TyRedBus1].t_dal_sp = 0;
	TyCOM_Data[TyRedBus1].t_dal_z  = 0;
	TyCOM_Data[TyRedBus1].ti       = 0;
	TyCOM_Data[TyRedBus1].t_ende   = 0;
	TyCOM_Data[TyRedBus1].TransEn  = true;
	TyCOM_Data[TyRedBus1].TimeoutCnt = 0;
	TyCOM_Data[TyRedBus1].t_start  = 0;
	TyCOM_Data[TyRedBus1].ComNr = TyRedBus1;

	TyCOM_Data[TyRedBus2].t_cs     = 0;
	TyCOM_Data[TyRedBus2].t_dal    = 0;
	TyCOM_Data[TyRedBus2].t_dal_sp = 0;
	TyCOM_Data[TyRedBus2].t_dal_z  = 0;
	TyCOM_Data[TyRedBus2].ti       = 0;
	TyCOM_Data[TyRedBus2].t_ende   = 0;
	TyCOM_Data[TyRedBus2].TransEn  = true;
	TyCOM_Data[TyRedBus2].TimeoutCnt = 0;
	TyCOM_Data[TyRedBus2].ComNr = TyRedBus2;


	//Adresse: device[0].Address / TyAdr =Syscon; Anzahl=DIP
#if defined(BMZ_AlterRedBus)
	Unit_Adress = deviceConfig->cRedBAdr; //eigene Adr //->cUGISAdr
	device[0].Address = 0x30;				// Im ersten Schritt 0
	if (deviceConfig->cRedBAdr < 33)			// Per Software auf Adresse <> 0 ==> Slave	UGIS-Adresse aber nur wenn RedBus
		device[0].Address = 0x30 + deviceConfig->cRedBAdr;//ugis-Adr aber nur wenn RedBus
#else//defined(BMZ_TycoProfile)
	// TycoProfile bisher: FBI kann nur ein Tln"FAT/FBF" => FBI->UGIS-RM(COM0+COM2) und weitere Module in unserem UGISBus
	Unit_Adress = deviceConfig->cBmzAdr; //eigene Adr hier BMZ-Adr
	device[0].Address = 0x30;				// Im ersten Schritt 0
	if (deviceConfig->cBmzAdr < 33)			// Per Software auf Adresse <> 0 ==> Slave
		device[0].Address = 0x30 + deviceConfig->cBmzAdr;
#endif
	TyAdr = device[0].Address;
	//cMyAdr = device[0].Address-0x30;			// darf nicht RdBusAdr!!
	cMyAdr = deviceConfig->cUGISAdr;// sollte(wenn auch verborgene) UGIS-Adr sein SH260626

	if (0x30 != TyAdr)						//Syscon-Slave
		Ty_DevTyp = T_Slave;				// Adresse <> 0 ==> Slave
	Ty_DevStatus = Ty_DevTyp;		// Aktueller device Status
	TydeviceAnz=1;//Anzahl der RedBus-Tln
	Unit_Number=1;   						// Anzahl Geräte im Bus immer 1? weil FBI800=Master

	//Geraet
	//device[0].Unit 	  	= U_FATFBF;
	//SH260508 wirkliches Geraet:
	if(TyImmerAlsFATFBF) device[0].Unit = U_FATFBF; //sysconpro_config.AlsAlternativesGeraetAusgeben();
	else switch(myDevice)//eigenes Geraet
	{
		case devFAT_FT:	device[0].Unit = U_FAT; 	break;//nur FAT
		case devFBT_FT: device[0].Unit = U_FATFBF;break;//FAT/FBF
		case devFBA_FT: device[0].Unit = U_FBA; 	break;//FBA-CH
		case devFBF_FT: device[0].Unit = U_FBF; 	break;//FBF-D
		case devFBF_C: 	device[0].Unit = U_FBFB;	break;//FBF-C
		case devSIT_FT: device[0].Unit = U_SIT; 	break;//SIT-SB
		case devWA_FT: 	device[0].Unit = U_SIT; 	break;//Webacc
		case devNo: 		device[0].Unit = U_SM3; 	break;//SM4-RM/ESPA-Modul
		default: 				device[0].Unit = U_FATFBF;break;//ERROR neues Geraet: U_IO? UFMRUAT?
	}
	/* oder Zusammenfassung aus Bus wie FC20? ...zu wenig typen
	  switch(UgisDeviceContent)
		{
			case 1: cMyDevice = U_FAT; break;//nur FATs
			case 2: cMyDevice = U_FBF; break;//nur FBFs
			case 3: cMyDevice = U_FATFBFDE; break;//nur FATs & FBFs / FBTs
			//case ??: cMyDevice = T_FBFAT; break;//nur FBF-B/C
			default: cMyDevice = T_FATDE; break;//nur FATs weil ungueltig
		}
	 */
	//#ifdef BMZ_TycoProfile device[0].Unit=U_FATFBF;//immer FATFBF


	device[0].State   	= DEV_OK;
	device[0].StateOld 	= DEV_OK;
	device[0].Ch1_Time 	= 0;
	device[0].Ch2_Time 	= 0;
	TyRedBusActiv=true;
	FBF_Present = true;//FBF immer vorhanden: falls nicht ich dann zumindest im UGISbus weitergeben
	iUnitTyp = gruSlave;						// Nur Anzeigebetrieb Slave Geraet am RED Bus

	//weitere Busgeräte device[i] 
	for(i=1;i<=TydeviceAnz;i++)	// 15 DIP Schalter  / 32 Software
	{
		device[i].Address  = 0x30 + i;
		if (TyAdr == device[i].Address)
			device[i].Unit 	   = U_SM3;
		else
		{
			Bit2Long(&TargetTyAddresses, i,ON);
			device[i].Unit 	   = U_FAT;
		}
		device[i].State    = DEV_OK;
		device[i].StateOld = DEV_OK;
	}

	//nur 1Kanal fur z.G. Kentec/Teletek...???
	/*
	if (Ty_DevTyp == T_Master) 	//DM100608 Nur der Master bestimmt ueber Redundant Betrieb
		if (FatHeader.cSystemeinstellungen0 & 0x01)	// Bit 1 In Systemeinstellung0 
			cSingleTyRedBusB = true;
	*/

	//TyRedBus start
	Unit_Error = 0;
	ClearTyRedBus(TyRedBus1);
	ClearTyRedBus(TyRedBus2);
	m_TyRedBusTimer = SetTimer(10,TyOnRedBusTimer); //Timerstart
	TyAdr_Chk_Enabled=true;//erst mal nur zuhören -> in TyCheckBus() =false
	//TyChan1_Error=false; TyChan2_Error=false;//TyErrByte=0;
	Ty_BMZ_StatusA = 0;
	Ty_BMZ_StatusB = 0;
	TyCh1_TimeTick = 0;
	TyCh2_TimeTick = 0;
	TyActChanel = TyRedBus1;//SetCommChanel

 	//normal: alle Tastenzustaende senden: UEpruef nicht weil immer umschalten
	/*is eh alles noch leer
	for(i=0;i<10;i++)
		if( ArrFBFData[i].FBFOutElement == Taste_UE_Pruefen)
		{
			//CommTxString(COM1, "\t##Start: UEpruef nix repeat");//CommTxChar(COM1,ArrFBFData[i].FBFOutElement );CommTxChar(COM1,ArrFBFData[i].FBFOutState );
			ArrFBFData[i].FBFOutProcess = false;
			SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, OFF);	//
		}
		*/
	SendBMZrLos=false;
}

//-------------------------------------------------------------------------------------------------------------------------

char TyAdr_Check()							// Check Bus Addresses during Initialization
{
	if (TyAdr_Chk_Enabled) 					// Adr Check is enabled
	{
		//CommTxString(COM1, "AdrCheck...");//
		if (TyDevSource == device[0].Address)  // My address is found as sender in the BUS
		{
			if (TyAdr_Chk_OK)
			{
		 		//printDbg(   "ACHTUNG          ","******* Fataler Fehler ******");
				printDbgInt("Doppelte Adresse ",Unit_Adress,2);
			}
			GetSetResetIFStatus(SET_STATUS, ERR_BMZ);	// Adresse doppelt im Bus vorhanden
			TyAdr_Chk_OK = false;
			Unit_Error |= ErrorAdr;
			SetLed(LED_DIAG_UGIS1, tLED_ON);//Stoerung Kanal
			SetLed(LED_DIAG_UGIS2, tLED_ON);
		}	
		else
		{
			SetLed(LED_DIAG_UGIS1, tBLINK);//init
			SetLed(LED_DIAG_UGIS2, tBLINK);
			InitRedBus_LedBlink |= 0x03;//SH260227
		}
	}
	return(TyAdr_Chk_Enabled);
}
 
 
// Empfangene Daten auswerten
void TyRED_auswerten(unsigned char RedNr, unsigned char cs)//Re
{   

	//CommTxString(COM1, "\tTyRED_auswerten: ");//auch an andere
	if(TyCOM_Data[RedNr].t_cs != cs)		// Checksum Error: parallel errechnetes struktur.cs != letztes Zeichen
	{
		//CommTxString(COM1, "ERR Checksum falsch");//
//		printDbgInt("§ CS Error ",TyCOM_Data[RedNr].ComNr,1);
		return; // Fehler in CS		
	}
	TyCOM_Data[RedNr].TimeoutCnt = 0;			// Timeout neu setzen
	//TyCOM_Data[TyRedBus2].TimeoutCnt = 0;			// Timeout neu setzen
	// Daten sind OK
	TyFrameNr 	 = TyCOM_Data[RedNr].t_Data[2];  // Frame Nr Merken
	TyToken 		 = TyCOM_Data[RedNr].t_Data[3];  // Token
	TyDevSource = TyCOM_Data[RedNr].t_Data[4];  // Quelle
	TyDevTarget = TyCOM_Data[RedNr].t_Data[5];  // Ziel
	TyDevTyp    = TyCOM_Data[RedNr].t_Data[6];  // Master oder Slave
	TyDevCmd    = TyCOM_Data[RedNr].t_Data[7];  // Kommando 0x20 ==> nichts
	TyDeviveTyp = TyCOM_Data[RedNr].t_Data[8];  // Geraet

			// Quelle == Ziel               und nicht Adresspruefung 
	if ((TyDevSource == device[0].Address) && (!TyAdr_Chk_Enabled)) // Ziel
	{
//	printDbgInt("§ ICH ",TyCOM_Data[RedNr].ComNr,1);
		//CommTxString(COM1, "ERR hab mir selbst gesendet");//
		return;			// Hab ich mir selbst gesendet FBF_B
	}

	DbgTyBus(TyCOM_Data[RedNr].ComNr, TyDevSource, TyDevTarget, TyToken,'R');

	TyCOM_Data[RedNr].TransEn = true;			// Telegramm OK Senden Erlaubt
	SendTyDelay = 1;
	//CommTxChar(COM1, RedNr);//
	//if (RedNr == 0)	   // COM0 = TyRedBus1
	if(RedNr == TyRedBus1)//SH260511
	{
		TyCh1_TimeTick = 0; 								// Timer fuer Chanel 2 auf 0 setzen (ich)
		if(InitRedBus_LedBlink&0x01)
			TyClearCh1Stoerung();
		device[TyDevSource-0x30].Ch1_Time = 0;// Timer fuer Chanel 2 auf 0 setzen (andere Adr)
	}
	else							//COM2=TyRedBus2 Klemmen Richtung D-SUB Stecker ==>  Kanal 1
	{
		//CommTxChar(COM1, '2');//
		TyCh2_TimeTick = 0; 								// Timer fuer Chanel 1 auf 0 setzen
		if(InitRedBus_LedBlink&0x02)
			TyClearCh2Stoerung();
		device[TyDevSource-0x30].Ch2_Time = 0;
	}
	
	if (TyAdr_Check())								// Check Bus Addresses during Initialization
	{
		//CommTxString(COM1, "AdrCheck...(Klappe halten)");//
		return;
	}

	if (TyToken == T_RUHE)		// DM091018 Zurücksetzen über RedBus (Syscon)
	{
		//CommTxString(COM1, "Zentralenreset alle Slave");//
		ZentralenReset();
	}
	
	if (TyToken == T_ACK)
		Chk_TyStatus(TyDevSource,TyDevCmd,TyDevTyp);

/*
	if ((!FBF_Present) && (TyToken == T_FBFCMD))		// (SM3 an BMZ)  FBF Command to BMZ
//	if ((TyToken == T_FBFCMD))		// (SM3 an BMZ)  FBF Command to BMZ
	{
		CommTxString(COM1, "FBF zu senden?? hier raus");//wird erst abgeholt wenn jetzt gesendet werden könnte
		//printDbgLevel(DebugBmzIfInfo, "§ FBF2BMZ ","");
		//SetFBFData(TyCOM_Data[RedNr].t_Data, FBF2BMZ);
	}
*/
	if(TyDevTarget != device[0].Address) // Ziel
	{
		//CommTxString(COM1, " nicht fuer mich");//
		return;			// Nicht fuer mich bestimmt  also zurueck
	}
	//else CommTxString(COM1, "\t\tData fuer mich:");//

	LastTyAccess_Tick = 0;
	
	if (StartTyDelay < 20)
		StartTyDelay++;
	if ((10 == StartTyDelay) && (T_Master == Ty_DevTyp))  // Nur Master mit KundenText
			ReqInitTyKundenText = true;

	//CommTxString(COM1, "-Was auszuwerten");//



	//alles ausser ACK empfangen SH240913 vor auswerten(Chanel schon einstellen
		if ((T_Slave == Ty_DevStatus) && (T_ACK != TyToken))
		{
	  	//Etwas an mich: ACK senden
			Ty_SlaveCh = TyCOM_Data[RedNr].ComNr;
			TyActChanel = Ty_SlaveCh;
	 		Ty_SlaveCmd = T_ACK;//in Transmit dann ACK senden
		}
		else
		{
			//ACK an mich
			if (TyFrameNr == ActTyFrameNr) 			// Frame wurde bestätigt
			 	TyFrameOK = 1;
			if (TyFrameNr == SlaveTyFrameNr)
				TySlaveTransRepCount=0;
		}

	//Daten auswerten
	TyAuswertData(RedNr);						// Telegramm Auswerten

	//angepollt
	if(TyToken == T_HB)
	{
		if(T_Master == Ty_DevTyp)   //DM120703 Wenn Slave SM3 mehr als 1 Meldung verarbeitet muss der Status im Master upgedatet werden sonst koennen Meldungen verloren gehen
		{
			printDbgLevel(DebugBmzIfInfo,"HB Update Status","===========");		// Meldung nach test deaktivieren
			Chk_TyStatus(TyDevSource,TyDevCmd,TyDevTyp);
			//Ich bin Master und wurde angepollt = Jemand gibt Senderecht zurueck
		}
		else//ich bin Slave -> TAsten oder ACK zu senden?
		{
			//CommTxString(COM1, "Ich angepollt(ACK/FBF in Transmit?)");//
			//if() FBF-Tatsen senden
			//else ACK senden
		}
	}
/*
	//alles ausser ACK empfangen
	if ((T_Slave == Ty_DevStatus) && (T_ACK != TyToken))
	{
  	Ty_SlaveCh = TyCOM_Data[RedNr].ComNr;
		TyActChanel = Ty_SlaveCh;
//  printDbgInt("Chanel ",TyActChanel,3);
 		Ty_SlaveCmd = T_ACK;//ACK senden
	}
	else
	{
		if (TyFrameNr == ActTyFrameNr) 			// Frame wurde bestätigt
		{
		 	TyFrameOK = 1;
		}
//printDbgInt("FR ",TyFrameNr,3);
//printDbgInt("SFR",SlaveTyFrameNr,3);
		if (TyFrameNr == SlaveTyFrameNr)
		{
			TySlaveTransRepCount=0;
//printDbg("OK","===========");
		}	
	}
	*/
}

// Daten von beiden Schnittstellen lesen
void Ser_Empfang(unsigned char RedNr)//COM0/COM2
{                          
	unsigned char z1;
	//uint8_t i=0;
	//char hilf[2] = "0";
	uint8_t neu=0;//ein neues Zeichen von einer der Schnittstellen
	//if(TyCOM_Data[RedNr].ComNr ==TyRedBus1)

#if defined(BMZ_AlterRedBus)//SH260429 nun an UGIS-Klemmblock	SH260429
	if(RedNr==TyRedBus1)
		neu= R_SCI_Receive(SCI_CH_4_handle, &z1, 1);
	else
		neu= R_SCI_Receive(SCI_CH_5_handle, &z1, 1);
#else//Tyco Profile an orangenem Klemmblock
	if(RedNr==TyRedBus1)
		neu= R_SCI_Receive(SCI_CH_0_handle, &z1, 1);
	else
		neu= R_SCI_Receive(SCI_CH_2_handle, &z1, 1);
#endif

	if (neu==SCI_SUCCESS)//neues Zeichen von einer der Schnittstellen
	{    		 

//CommTxChar(COM1,z1);//
//printDbgInt("",z1,3);

		//Datagr vollstaendig - noch CS+auswert
		if(TyCOM_Data[RedNr].t_ende == 1)
		{
			//printDbgInt("ETX1",TyCOM_Data[RedNr].ComNr,1);
			//CommTxString(COM1, "\tDatagramm vollstaendig - auswerten");//
			TyCOM_Data[RedNr].t_ende = 0;
    	TyRED_auswerten(RedNr,z1);//AUSWERTEN empfangenes
    	TyTraceRed2(TyCOM_Data[RedNr].t_Data, TyCOM_Data[RedNr].ti,(com_t)RedNr,BMZ2SM4);//SH241024
    	//Init:
    	TyCOM_Data[RedNr].ti=0;//Zeichen counter
			TyCOM_Data[RedNr].t_cs=0;//CS gerechnet bei Empfang
			TyCOM_Data[RedNr].t_dal=0;//Datagrammlaenge
			TyCOM_Data[RedNr].t_ende=0;	//Datagramm vollstaendig - noch next=CS
			TyCOM_Data[RedNr].t_dal_z=0;//Zaehler Zeichen bisher
			TyCOM_Data[RedNr].t_start=0;//Datagrammstart erkannt


		}
		else
		{            				          				        
			//Datagr vollstaendig
			if((TyCOM_Data[RedNr].t_dal-1 == TyCOM_Data[RedNr].t_dal_z))
			{
				//CommTxString(COM1, "\tDatagramm voll - noch CS");//
				TyCOM_Data[RedNr].t_ende=1;
			}
			//Aufzeichnung...
			if(TyCOM_Data[RedNr].t_start == 1)
			{
				//CommTxChar(COM1, z1);//
				TyCOM_Data[RedNr].t_Data[TyCOM_Data[RedNr].ti++]=z1;//in Arr anhaengen
				TyCOM_Data[RedNr].t_cs = TyCOM_Data[RedNr].t_cs ^ z1;//checksum parallel bei empfang rechnen
		    TyCOM_Data[RedNr].t_dal_z++;
				if(TyCOM_Data[RedNr].t_dal_sp == 1)
				{
					TyCOM_Data[RedNr].t_dal = z1;
					TyCOM_Data[RedNr].t_dal_sp = 0;
			  }
			}				          				          
			// Nicht das 3 byte (TyFrameNr. )
			//Datagrammstart
			if((z1==0x02) && (TyCOM_Data[RedNr].ti != 0x03))		// nicht die Frame Nr
			{ 

				TyCOM_Data[RedNr].TimeoutCnt = 20;			// Timeout neu setzen
				
//printDbgInt("§ STX1",RedNr,1);
				//CommTxString(COM1, "\tDatagramm Neustart");//
				ReStartTimer(m_TyRedBusTimer);//
				TyCOM_Data[RedNr].t_start=1;
				//.ti=0 schon gesetzt?
				TyCOM_Data[RedNr].t_dal_sp=1;
				TyCOM_Data[RedNr].t_cs=0;
				TyCOM_Data[RedNr].t_dal=0;
				TyCOM_Data[RedNr].t_ende=0;
				TyCOM_Data[RedNr].t_dal_z=0;
				TyCOM_Data[RedNr].t_Data[TyCOM_Data[RedNr].ti++]=z1;
			}  
		}	
	}
}

void ProcessTyRedBus(void)			// Hauptroutine
{
	if(iUnitTyp == gruBMZ)   // Geraet arbeitet an BMZ und nicht am REDBUS
		return;

	Ser_Empfang(TyRedBus1);
 	Ser_Empfang(TyRedBus2);
	if ((TyAdr_Chk_OK) && (!TyAdr_Chk_Enabled))  // During Address Check or on Address Error NO TRANSMISSION
		TyTransmit();
	//else CommTxString(COM1, "\tERRTX wait...");//
}

uint8_t CalcBCC(unsigned char bcc_Arr[], int len) // Block Check Summe berechnen und als return
{
	int bcc = 0;
	int i = 0;
	for(i=1; i<=len; i++)		// Ohne STX
	{
		bcc = bcc ^ bcc_Arr[i];
	}
	//bcc_Arr[i] = bcc;
	//CommTxString(COM1, "\nBCC:");CommTxChar(COM1, bcc);CommTxChar(COM1, i);//
	return bcc;
}




void TyTraceRed2(unsigned char TraceArray[], uint8_t len, com_t Sci, uint8_t Richtung)//Wenn TRACE auch senden was ueber andere Schnittstelle gesendet(COM0 ist automatisch TraceBMZ) SH241024
{
	uint8_t i=0;//len max 255byte
	//traceLevel=00->01 bei Trace BMZ
	//COM_TRACE=01 ==COM_Debug
	if (traceLevel == TraceBMZ && Sci==TyRedBus2 )//wenn TRACE wird automatisch nur COM0 ausgegeben - aber Datagr von COM2 empfangen SH241024
	{
		if( (Richtung!=SM42BMZ) && (Richtung != BMZ2SM4) ) return;//gibts nicht
		if(len<10)return;//zu kurzes Datagr
		if( (TraceArray[3] != T_HB) && (TraceArray[3] != T_ACK) )//Token kein Ruheverkehr dieser Schnittstelle -> fehlt leider auch ACK auf gesendete Taste
		{
			//CommTxChar(COM_TRACE, Richtung);CommTxChar(COM_TRACE, '#');CommTxChar(COM_TRACE, Richtung);CommTxChar(COM_TRACE, '#');//TEST
			for(i=0;i<len;i++)
			{
				CommTxChar(COM_TRACE, Richtung);
				CommTxChar(COM_TRACE, TraceArray[i]);
			}
		}
	}
}

void DbgTyBus(char Cannel, char source, char target, char myToken, char direction) //SH250917 separat da nicht UGIS-Bus
{

	char hilf[22];
	char szTmp[3];

	if (!isDebugLevel(DebugUGIS))
		return;

	memset(hilf,0,20);
//	strcpy(hilf,"§T CH1 1 -> 2  ");
	strcpy(hilf,"§T CHA ");
	hilf[1] = direction;						// T ==> ich sende;  R ==> ich Empfange
	if (Cannel == TyRedBus1)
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

	// 	switch(redRxData.cToken)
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
	case T_KText		:	strcat(hilf,"KText");	 		break;
	case T_FBFCMD		: strcat(hilf,"FBFCMD");
									//TODO strcat element,stst
									break;
	case T_FBFSTAT	:	strcat(hilf,"FBFSTAT");
									//TODO strcat element,stst
									break;
	case T_UPDATE		: strcat(hilf,"Update"); 		break;
	//case T_SETTIME	:	strcat(hilf,"RTC Clock");	break;
	//case T_COUNTER	:	strcat(hilf,"T_COUNTER");	break;
	//case T_REBOOT		:	strcat(hilf,"Reboot");	 	break;
	//case T_DEVCMD		:	strcat(hilf,"T_DEVCMD");	break;
	}

	printDbgLevel(DebugUGISInfo, hilf,"");
}



#endif//ifdef BMZ_AlterRedBus oder BMZ_TycoProfiel = ganze Datei
