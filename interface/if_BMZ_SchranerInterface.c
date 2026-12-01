/***********************************************************************
*                                                                     *
*  FILE        :BMZ_Redbus.c                                          *
*  DATE        :11.01.2017                                            *
*  DESCRIPTION :Auswertung Redbus Protokoll an BMZ-Schnittstelle      *
*               "BMZ FPG-Interface"																		*
*  CPU TYPE    :H8/3052BF                                             *
*  Created			:D.Meyer                                               *
*  Rev.        :1.0                                             			 *
*  Copyright 2017 SCHRANER GmbH                                       *
*                                                                     *
*  SH201124 ClearRedBus() und Chk_Status() als leere Funktion für FAT hinzu*
*  DM220124 SET_BFSTEUERUNG eingefuegt																 *
*  SH240409 Version b mit Hertek Expera/Teletek Simpo                 *
*  SH241023 Tasten/LED convert wie TycoRedBus = passt bei Hertek Expera und Hertek Penta*
*  SH241205 BMZr-LED State 0x03 gibts nicht?!                         *
*  SH241209 Ver."c" zzgl. Token T_SETTIME, T_COUNTER                  *
*	 SH250428 Timer eingebaut: 2sec nach Taste_BMZ_Rueck=T_DOWN wird T_UP gesendet da in UGIS_BUS kein T_UP uebermittelt
*  SH250606 Wenn "als alternatives Gerät" UeEpruefen umschalten = alter RedBus
*	 SH250825 Vers."d"AdressCheck am Anfang, Nur Datagramme an mich auswerten, Stoerung erstellen wenn Adr. doppelt(in Betrieb dann nur Debugausgabe ERR0001
*                                                                     *
***********************************************************************/
#include "init.h"
//9600bps  8n1 = theoretisch bis 150m
//Summer ab an BMZ gibts nicht
//Geraet im alten RedBus: nun separate Anpassung SH260402
//wenn BWA: alle LEDs/Tasten die es nicht gibt: immer ausschalten

/* Anpassungen mit SchranerInterface = RedBusProtokoll als Einkanal:
 * ----------------------------------------------------------------
 *Hertek Penta = Advanced Penta: BMA, alle 2min LED-Update -> BMZr nach 15min Timer nicht wieder neu starten falls BMZ noch in Alarm(>15min)
 *                              (Zentrale kann IFAM-IHD und SchranerInterface -> SysconPRO: IHD = "alternatives BMZ-Protokoll"
 *Hertek Expera = Teletek Simpo als BWA: lt. Teletek Zusammenarbeit mit Hertek beendet = Anlage gibts nicht mehr! Expera beruht auf alten FW-Stand mit vielen Fehlern.
 *Teletek Iris = in D als BWA über Sonax vertrieben
 *Kentec Taktis
 *auch als Polon Alfa: bisher nur FBF-C
*/



#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "UGISbus.h"
#include "BMZ_Interface.h"
#include "if_BMZ_SchranerInterface.h"

//device_hw
#include "hardware.h"

//shared
#include "seriell.h"
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "frontend.h"//ft_states
#include "fbf.h"//isTasterUEEAbPressed
#include "meldungen.h"
#include "control.h"
#include "syscon.h"
#include "timeUTC.h"
#include "anzeige.h"
#include "strings.h"

//siehe alte fbfdata.h:
#define LED_BMZ_Redbus_LoeschAnlage         0x00
#define LED_BMZ_Redbus_Brandfall            0x01
#define LED_BMZ_Redbus_UE                   0x02
#define LED_BMZ_Redbus_Akustik              0x03
#define LED_BMZ_Redbus_BMZ_Rueck            0x04

#define LED_State_BMZ_Redbus_ACTIVE         0x00
#define LED_State_BMZ_Redbus_INACTIVE       0x01
#define LED_State_BMZ_Redbus_OFF            0x02
#define LED_State_BMZ_Redbus_ON             0x03
#define LED_State_BMZ_Redbus_ALERT          0x04
#define LED_State_BMZ_Redbus_RESET          0x05
#define LED_State_BMZ_Redbus_RESET_NO_TIMER 0x08

#define Taste_BMZ_Redbus_UE		   0x02
#define Taste_BMZ_Redbus_pruefen 0x02

//SH260807 nun hier weil nicht mehr allegem(UGISbus anders)
#define bStatAL			0x02 // Bit fuer Status Alarme vorhanden
#define bStatST			0x04 // Bit fuer Status Stoerungen vorhanden
#define bStatAB			0x08 // Bit fuer Status Abschaltungen vorhanden
#define bStatBF   	0x01 // Bit fuer Status Brandfallsteuerung
/*
// ------------ Datenart (Token)
#define T_INIT	 	(unsigned char) 0x41  // char A not used -> bStatInit?
#define T_RUHE	 	(unsigned char) 0x42	// char B not used
#define T_ERROR	 	(unsigned char) 0x43	// char C not used
#define T_REQUEST (unsigned char) 0x44	// char D not used
#define T_DATA	 	(unsigned char) 0x45	// char E
#define T_BMT	 		(unsigned char) 0x46	// char F not used
#define T_ACK	 		(unsigned char) 0x47	// char G
#define T_NAK	 		(unsigned char) 0x48	// char H not used
#define T_HB	 		(unsigned char) 0x49	// char I
#define T_KText	 	(unsigned char) 0x50	// char E
//#define T_FBF   	(unsigned char) 0x51	// char K
#define T_FBFCMD	(unsigned char) 0x51	// char K	 // ##DM_FBF Taste
#define T_UPDATE 	(unsigned char) 0x52	// char L
#define T_FBFSTAT	(unsigned char) 0x53	// char M  // ##DM_FBF LED

#define T_BMZ	 	(unsigned char) 0x30	// char 0
#define U_SM3		(unsigned char) 0x33
*/
#define TAB 	0x09

//extern com_t COM_BMZ;
unsigned char m_RbusIfTimer;
uint8_t m_timer_BMZrLos;	//BMZr loslassen senden nach2sec wiel T_UP nicht mehr in Array //SH250428
uint8_t SendBMZrLos;			//true wenn zu senden(nach 2sec)

unsigned int  bmzSendDelay = 10;
unsigned char bmzTimerCnt = 0;  // 10 ms Zaehler fuer Sekundenzaehler
unsigned char bmzTimeTick;			// Status RedBus 1
uint16_t ModulStart=1;					//10ms-Zaehler: nach Modulstart 5sec hoeren ob meine Adresse frei SH250825
uint8_t FlagBmzAdrDbl=false;				//meine Adresse bereits anderweitig vergeben
unsigned char bmzState;	  			// BMZ Status
unsigned char bmzStateOld;			// BMZ Status
uint8_t StateMsgToLed=0;				//bei Hertek aus LEDs Meldung fuer FAT generieren-wieder ruecksetzen: Bit1=AkAb, Bi2=UeEab, Bit3=BFS,

unsigned char myBmzAdr=0; 			//aus Syscon SH250825
unsigned char myFrameNr    = 0; // FrameNummer ==> Telegramm ID
unsigned char myToken;					//Token Datagramm
unsigned char myDevSource;			//Absenderadresse Datagramm
unsigned char myDevTarget;			//Zieladressse Datagramm
unsigned char myDevTyp;
unsigned char myDevCmd;
unsigned char myDeviveTyp;
SchranerCmd_t redCmdReceive;	//SH230830 hinzu

char bmzInit					= false;	// true  beim Start == Initialisierung anfordern Kanal A
char bmzInitHBCount		= 0;		  // Zaehler wird bei jedem HB erhoeht bei 10 wird cmdInit auf true gesetzt
unsigned char devStatus[11]={0x02,0x09,0x20, 0x20,0x20,  0x20,0x20,  0x20,  0x20,  0x03,0x20}; 

//---------------- Definition der beiden Redbus Schnittstellen
struct	
{
	unsigned char ComNr;			//RedSchnittstelle
	unsigned char TransEn;		//true ==> Schnittstelle darf senden
	unsigned char TimeoutCnt;	//100ms Zaehler nach 400 sec wird Schnittstelle freigegeben
	unsigned char t_start;		//Datagrammstart gewesen
	unsigned char t_cs;				//Checksum parallel zu empfang gerechnet
	unsigned char t_dal;			//Datagrammlaenge
	unsigned char t_dal_sp;		//nur STX
	unsigned char t_dal_z;		//Zaehler Zeichen bisher
	unsigned char ti;					//Zaehler Bufferdaten
	unsigned char t_ende;			//Datagrammende gewesen - kommt noch CS -> auswerten
	unsigned char t_Data[257];//DAtagramm
} BMZ_DATA[1];


//Prototypen
#ifdef BMZ_Teletek_Expera
void ReplaceUmlautTeletek(unsigned char RedNr);//Umlaute bei Teletek_Expera nicht ANSI
#endif
//void InitSchranerInterface(void);
//void ProcessBmzSchraner(void); //Hertek: IFAM-IHD oder SchranerInterface: Funktion nachgelagert
uint8_t Convert_TasteszFBF_SM4_to_SM3(char* szFBF, unsigned char OutElement, unsigned char OutState);//convertiere FBF-Tasten SM4->SM3(alter RedBus) auch in BMZ_TycoRedbus.c genutzt
void Convert_Set_LEDszFBF_SM3_to_SM4(char* szFBF);//convertiere FBF-LED SM3(alter RedBus)->SM4 SH241023 auch in TycoRedbus.c genutzt
void OnTimerBMZrLos(void);//SH250428

#if defined(BMZ_Teletek) || defined(BMZ_Kentec) || defined(BMZ_Advanced) || defined(BMZ_Polon) || defined(BMZ_Schraner)//und andere... vorerst Platz sparen - eigentlich sollte Linker-Optimizer alles raus nehmen was nicht genutzt

//Prototypen SchranerInterface:
void SendTaste2(char* szFBF);  // (FBF an SM3 oder SIT an SM3)  FBF Command im REDBUS senden SH241023 wie TycoRedBus
void ser_BMZ_auswerten(unsigned char RedNr);
void bmzTransmit(void);

//Interne Hilfsroutinen
void ComTxRedTrc3Arr(uint8_t com, uint8_t Arr[], uint16_t Len);//nur RTrace
void ClearRbus(int BusNr);  				// Emfangspuffer wird initialisiert
void onRbusTimer(void);  // alle 10 ms
void InitSchranerInterface(void);
void ProcessBmzSchraner(void); //Hertek: IFAM-IHD oder SchranerInterface: Funktion nachgelagert
void Getword(char *szText, char*  szWord);
void bmzAuswertData(unsigned char RedNr);
void bmzSet_Status(char Status, char Status2);	// [7],[6] = StatusBMZ, ststusdevice
void BMZ_auswerten(unsigned char RedNr, unsigned char cs);
void bmzACK(unsigned char Target); 		// ACK Telegramm aufbereiten
void Set_BmzHeader(char Token);
void SetSendRedArr(unsigned char Arr[]);
void Send_FBF2BMZ(char* UGIS_szFBF);  				// FBF Taste an BMZ senden

//----------------------------------------------------------------------------------------------------------------------------------------------

void ComTxRedTrc3Arr(uint8_t com, uint8_t Arr[], uint16_t Len) {
#ifdef RTraceSM3Activ
	int i;
	for (i = 0; i < Len; i++) {
		CommTxChar(COM7, 0x41);	// Bei BMZ Anpassung immer Channel A  aus Kompatibilitaet mit RTraceSM3 Programm
		CommTxChar(COM7, *Arr++);
	}
#endif
}

void ClearRbus(int BusNr)  				// Emfangspuffer wird initialisiert
{
		BMZ_DATA[BusNr].t_start  = 0;
		BMZ_DATA[BusNr].t_cs     = 0;
		BMZ_DATA[BusNr].t_dal    = 0;
		BMZ_DATA[BusNr].t_dal_sp = 0;
		BMZ_DATA[BusNr].t_dal_z  = 0;
		BMZ_DATA[BusNr].ti       = 0;
		BMZ_DATA[BusNr].t_ende   = 0;
		BMZ_DATA[BusNr].TransEn  = true;
		BMZ_DATA[BusNr].TimeoutCnt = 0;
}
	
void onRbusTimer(void)  // alle 10 ms
{
	static uint8_t OnlyOnetime=false;
	//nach RESET erst mal 5HB nur hoeren ob meine Adresse frei SH250825
	if(ModulStart)
	{
		//ModulStart++ bei jedem HB
		if(ModulStart>5) ModulStart=0;//Ende -> Normalbetrieb
		else 	if(FlagBmzAdrDbl)
		{
			if(!OnlyOnetime)
				CommTxString(COM1, "\t Fehlermeldung erzeugen: Adresse doppelt");// oder in untersten Zeile?? vgl. "Leitungsstörung BMZ 1"
			OnlyOnetime=true;
			return;//Adresse bereits benutzt+gemeldet: KLappe halten
		}
	}

	if (bmzSendDelay < 20)
		bmzSendDelay++;

	bmzTimerCnt++;
	if (bmzTimerCnt < 100)
		return;
	bmzTimerCnt = 0;
	// Ab hier jede sec-------------------

	// Nach 30 sec Schnittstelle freigegeben
	BMZ_DATA[0].TimeoutCnt++;
	if (BMZ_DATA[0].TimeoutCnt > 30)
		ClearRbus(0);

	//Leitungsstoerung BMZ
	if (bmzTimeTick < 0xFF)
			bmzTimeTick++;	
	if ((bmzTimeTick > RTimeout))// >20sec
		bmzState |= DEV_ErrChBmz;
	else
		bmzState &= ~DEV_ErrChBmz;

	if (bmzState != bmzStateOld)  // Meldung ausgeben nur einmal
	{
		bmzStateOld = bmzState;
		if (bmzState & DEV_ErrChBmz)
			LeitungsstoerungOn();
		else
		{
			bmzInitHBCount = 0;				// Nach Stoerung Init request senden
			LeitungsstoerungOff();
		}	
	}
}



void InitSchranerInterface(void)
{
	int i;

 	COM_BMZ = COM0;
 	InitCom(COM_BMZ, br9600, paNone, db8, sb1);
//	FatHeader =(* (struct HEADER *) START_HEADER);

	bmzTimeTick = 0;
	ModulStart=1;//nach Modulstart erst mal 5sec hoeren ob meine Adresse belegt SH250825

		
	for(i=0;i<1;i++)	
	{
		ClearRbus(i);
	}
	BMZ_DATA[0].ComNr = COM_BMZ;
	m_RbusIfTimer = SetTimer(10,onRbusTimer);
	m_timer_BMZrLos=SetTimer(2000,OnTimerBMZrLos);//SH250428 2sec nach BMZr =T_DOWN -> T_UP senden
	StoppTimer(m_timer_BMZrLos);//SH250428
	printDbgLevelHex(DebugBmzIfInfo, "DBG3382 SetTimer m_RbusIfTimer",m_RbusIfTimer);
#ifdef BMZ_Teletek_Expera
	FBFLed2Arr(LED_Akustik, tLED_ON);//CommTxString(COM1, "\t LED Akustik ab eingesch");//
	FBFLed2Arr(LED_Brandfall, tLED_ON);//CommTxString(COM1, "\t LED BFS ab eingesch");//
	FBFLed2Arr(LED_UE_Ab, tLED_ON);//CommTxString(COM1, "\t LED UeE ab eingesch");//
#elif defined(deviceBWA)//SH250709 die LEDs die es nicht gibt abschalten
	FBFLed2Arr(LED_Key_AK, tLED_OFF);
	FBFLed2Arr(LED_Akustik, tLED_OFF);
	FBFLed2Arr(LED_Key_BF, tLED_OFF);
	FBFLed2Arr(LED_Brandfall, tLED_OFF);
	FBFLed2Arr(LED_Key_UE_Ab, tLED_OFF);
	FBFLed2Arr(LED_UE_Ab, tLED_OFF);
	FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
	FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
#endif

}
//-----------------------------------------------------------------------
void ProcessBmzSchraner(void) //Hertek: IFAM-IHD oder SchranerInterface: Funktion nachgelagert
{
	static uint8_t OnlyOnetime=false;

	if(FlagBmzAdrDbl && (OnlyOnetime==false) )//SH250825
	{
		OnlyOnetime=true;
		struct MELDUNG BmzMsg;
		InitMsg(&BmzMsg);
		BmzMsg.cModus = SET_FATSTOERUNG;
		strcpy(BmzMsg.szGruppe,(char *)s_gruppe_stoerung_schnittstelle);
		strcpy(BmzMsg.szMelder,(char *)s_melder_000);
		strcpy(BmzMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));//"STÖRUNG"
		strncpy(BmzMsg.szText2 ,get_s_ugis_adresse_doppelt(deviceConfig->cBmzAdr),19);//"Adresse 01 doppelt UGIS" ohne UGIS
		strcpy(BmzMsg.szText3, get_s_reset_modul_notwendig_21((uint8_t)deviceConfig->cBmzAdr));
		MsgAdd(BmzMsg,sSrcBmz);
		LeitungsstoerungOn();
		//CommTxString(COM1, "\tSTOERUNG erstellt+unterste Zeile ");// mein Doppelgaenger?!
		//SetByte(&RelErrStatus, RelErrBMZ, ON);		// Error BIT
		//GetSetResetIFStatus(SET_STATUS, ERR_BMZ);//unterste Zeile "LtgStoe BMZ"
	}
	ser_BMZ_auswerten(COM_BMZ);
	bmzTransmit();
}
void Getword(char *szText, char*  szWord) 
{
	int i = 0;
	while (szText[i] != TAB)
		i++;
	memcpy(&szWord[0],&szText[0],i);
	szWord[i] = '\0';
	memcpy(&szText[0],&szText[i+1],strlen(szText));
}

/*
msgLen Datenlaenge ==> Inhalt
68
76  TimeStamp
88	Text3
96  Text3 und TimeStamp
*/

void bmzAuswertData(unsigned char RedNr)
{
	int msgLen = 0;
	struct MELDUNG RedMsg;
	struct MELDUNG *SuchItem;	
	unsigned char cMod = 0;
	//uint8_t i=0;
	//char szTmp[2] = " ";
	msgLen = BMZ_DATA[RedNr].t_Data[1];
//printDbgLevelInt(DebugBmzIfInfo, "DBG7004 *****Length ", msgLen ,3);
	InitMsg(&RedMsg);  
	strcpy(RedMsg.szGruppe ,"00000000000");
	strcpy(RedMsg.szMelder , (char *)s_melder_000);
	RedMsg.cModus = BMZ_DATA[RedNr].t_Data[12];
	cMod = RedMsg.cModus;
	
#ifdef BMZ_Teletek_Expera//SH240405 in Text1 nicht automatisch Gr/Mel
	// BMZ max. 48Zonen aber MGr kommt: "000000100xx"->3stellig nutzen; Bei Systemgr: "000000SBATT"->5stellig nutzen
	strncpy(&RedMsg.szGruppe[6],&(char)BMZ_DATA[RedNr].t_Data[13+6],5);
	if(RedMsg.szGruppe[6] < 'A') RedMsg.szGruppe[6]='0';//dubiose 1 weg bei MGr von Meldern
	strncpy(RedMsg.szMelder,&(char)BMZ_DATA[RedNr].t_Data[24],3);//Melder
	
	//CommTxString(COM1, "\t\tDaten:");for(i=0;i<55;i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[13+6+i]);//

	Format5_2(&RedMsg);
	//CommTxString(COM1, "\tText1:");for(i=0;i<20;i++)CommTxChar(COM1, RedMsg.szText1[i]);//

	if( (cMod == SET_STOERUNG) || (cMod == SET_SYSTEMSTOERUNG) || (cMod == SET_FATSTOERUNG) 
			||(cMod == RESET_STOERUNG) || (cMod == RESET_SYSTEMSTOERUNG) || (cMod == RESET_FATSTOERUNG) )
		strcpy(&RedMsg.szText1[8] ,"STÖRUNG");	//Bei Störungen nur "STÖRUNG" in Text1(Text2=Gruppentext/"Akkuspannung...")
	else if( (cMod == SET_ABSCHALTUNG) || (cMod == SET_SYSTEMABSCHALTUNG) 
			|| (cMod == RESET_ABSCHALTUNG) || (cMod == RESET_SYSTEMABSCHALTUNG) )
		strcpy(&RedMsg.szText1[8] ,"ABSCHALTUNG");	//Bei Absch nur "ABSCHALTUNG" in Text1(Text2=Gruppentext)
	else	
		memcpy(&RedMsg.szText1[9] ,&BMZ_DATA[RedNr].t_Data[28],11);	//Bei Alarm Meldertext in Text1
	
	if( ((cMod==SET_ALARM) || (cMod==RESET_ALARM)) && (strcmp(&RedMsg.szGruppe[6], "FEVAC")==0))//Taste Feuer an BMZ: kommt kein Text
	{
		strcpy(RedMsg.szText1 ,"        FEUER  ");
		strcpy(RedMsg.szText2 ,"EVAKUIERUNG BWA");
	}
	else if( ((cMod==SET_ABSCHALTUNG) || (cMod==RESET_ABSCHALTUNG) || (cMod==SET_SYSTEMABSCHALTUNG) || (cMod==RESET_SYSTEMABSCHALTUNG)) && (strcmp(&RedMsg.szGruppe[6], "SZONE")==0))//Abschaltung MGr kommt Text aber keine MGr
	{
		//Abschaltung MGr=SZONE; Modus=SYSTEMABSCHALTUNG; sofern verfügbar Gruppentext aber keine explizite Gruppennummer
		strcpy(RedMsg.szText1 ,"   ABSCHALTUNG allg.");
		strcpy(RedMsg.szText2 ,"Meldegruppe BWA     ");
	}
	else	memcpy(RedMsg.szText2 ,&BMZ_DATA[RedNr].t_Data[48],20);  //bei allen anderen Msg kommt Text mit
	
	fb20(RedMsg.szText1);
	fb20(RedMsg.szText2);

	//CommTxString(COM1, "\tGr:");for(i=0;i<11;i++)CommTxChar(COM1, RedMsg.szGruppe[i]);//
	//CommTxString(COM1, "/");for(i=0;i<3;i++)CommTxChar(COM1, RedMsg.szMelder[i]);CommTxChar(COM1, RedMsg.cModus);//
	//CommTxString(COM1, "\tText1:");for(i=0;i<20;i++)CommTxChar(COM1, RedMsg.szText1[i]);//
	//CommTxString(COM1, "\tText2:");for(i=0;i<20;i++)CommTxChar(COM1, RedMsg.szText2[i]);//

#else
	memcpy(RedMsg.szGruppe,&BMZ_DATA[RedNr].t_Data[13],11);
	memcpy(RedMsg.szMelder,&BMZ_DATA[RedNr].t_Data[24],3);
	memcpy(RedMsg.szText1 ,&BMZ_DATA[RedNr].t_Data[28],20);
	memcpy(RedMsg.szText2 ,&BMZ_DATA[RedNr].t_Data[48],20);
#endif	
	if ((88 == msgLen) || (96 == msgLen)) { 		// Text3 ist vorhanden
		memcpy(RedMsg.szText3 ,&BMZ_DATA[RedNr].t_Data[68],20);
	}

	if((cMod & DEL)==DEL) //DEL=0x60=0110 0000 | ADD=0x40=0100 0000 ==> 0100 in beiden enthalten
	{
		MsgDelete(RedMsg, sSrcBmz);
/* nicht bei BWA
#ifdef BMZ_Teletek_Expera//SH240405 LEDs FBF steuern wenn ueber Menu abgeschaltt														MSG->LED
		if(strcmp(&RedMsg.szGruppe[6], "AAKUS")==0)
			{FBFLed2Arr(LED_Akustik, tLED_OFF);StateMsgToLed &= ~0x01;}//CommTxString(COM1, "\t LED Akustik ab eingesch");//
		if(strcmp(&RedMsg.szGruppe[6], "MFPOD")==0)
			{FBFLed2Arr(LED_Brandfall, tLED_OFF);StateMsgToLed &= ~0x04;}//CommTxString(COM1, "\t LED BFS ab eingesch");//
		if(strcmp(&RedMsg.szGruppe[6], "MFBOD")==0)
			{FBFLed2Arr(LED_UE_Ab, tLED_OFF);StateMsgToLed &= ~0x02;}//CommTxString(COM1, "\t LED UeE ab eingesch");//
#endif
*/
		return;//sonst noch in ADD rein!!
	}

	if((cMod & ADD)==ADD)
	{
#ifdef BMZ_Teletek_Expera
		if( ((StateMsgToLed&0x01)==0x01) && (cMod==SET_ALARM) )//bei neuen Alarm gehen Hupen wieder an da nur stummgeschaltet
		{
			InitMsg(&RedMsg);
			strcpy(RedMsg.szGruppe, "00000000000");strcpy(&RedMsg.szGruppe[5], "FAAKUS");//Stummschaltung Akustik loeschen
			strcpy(RedMsg.szMelder, (char *)s_melder_000);
			strcpy(RedMsg.szText1,"      Stummschaltung");
			strcpy(RedMsg.szText2,"Signalgeber         ");
			RedMsg.cModus=RESET_ABSCHALTUNG;
			MsgDelete(RedMsg, sSrcBmz);
			StateMsgToLed&=~0x01;
		}
#endif

		if (myToken == T_UPDATE)
		{
			SuchItem = SuchMsg(RedMsg,FirstMessage);
			if (SuchItem == NULL)				
				MsgAdd(RedMsg, sSrcBmz);				//090619 Neu anlegen
			else
				MsgUpDate(RedMsg, sSrcBmz);
		}		
		else {
			MsgAdd(RedMsg, sSrcBmz);
		}	
/* nicht BWA
#ifdef BMZ_Teletek_Expera//SH240405 LEDs FBF steuern wenn ueber Menu abgeschaltet
	//Teletek: wenn Fkt ueber Menu abgeschaltet wird Msg an FAT erstellt aber keine FBF-LED geschaltet
		if(strcmp(&RedMsg.szGruppe[6], "AAKUS")==0)																															//MSG->LED
			{FBFLed2Arr(LED_Akustik, tLED_ON);StateMsgToLed |= 0x01;}//CommTxString(COM1, "\t LED Akustik abgesch");//
		if(strcmp(&RedMsg.szGruppe[6], "MFPOD")==0)
			{FBFLed2Arr(LED_Brandfall, tLED_ON);StateMsgToLed |= 0x04;}//CommTxString(COM1, "\t LED BFS abgesch");//
		if(strcmp(&RedMsg.szGruppe[6], "MFBOD")==0)
			{FBFLed2Arr(LED_UE_Ab, tLED_ON);StateMsgToLed |= 0x02;}//CommTxString(COM1, "\t LED UeE abgesch");//
#endif
*/
		return;
	}

	if (cMod == ZENTRALENRESET)
		ZentralenReset();		  		
	if (cMod == ALARMRESET)
		AlarmReset(cMyAdr);
	if (cMod == STOERUNGRESET)
		StoerungReset(cMyAdr, bmzstoerReset);
	if (cMod == ABSCHALTUNGRESET)
		AbschaltungReset(cMyAdr);

}

void bmzSet_Status(char Status, char Status2)	// [7],[6] = StatusBMZ, ststusdevice
{
#ifdef BMZ_Teletek_Expera
	struct MELDUNG RedMsg;
#endif
	static char OldStatus=0;
	if (bmzInitHBCount < 20) bmzInitHBCount++;
	if (bmzInitHBCount == 10) 
	{ 
		bmzInit = true; 
	}	
	//TODO Uhr senden wenn Master
	//TODO Alarmzaehler senden wenn Master
	//Tasten senden

	if(Status ==OldStatus)return;//nur einmalig
	OldStatus=Status;

	if (!(Status & bStatAL))
	{
		//CommTxString(COM1, "\tALARMRESET(Statusbit)");//
		AlarmReset(cMyAdr);
#ifdef BMZ_Teletek_Expera
		InitMsg(&RedMsg);
		if((StateMsgToLed&0x01)==0x01)
		{
			strcpy(RedMsg.szGruppe, "00000FAAKUS");//Stummschaltung Akustik loeschen
			strcpy(RedMsg.szMelder, (char *)s_melder_000);
			strcpy(RedMsg.szText1,"      Stummschaltung");
			strcpy(RedMsg.szText2,"Signalgeber         ");
			RedMsg.cModus=RESET_ABSCHALTUNG;
			MsgDelete(RedMsg, sSrcBmz);
			StateMsgToLed&=~0x01;
		}

		//LEDs aus
		FBFLed2Arr(LED_Akustik, tLED_OFF);
		FBFLed2Arr(LED_Brandfall, tLED_OFF);
		FBFLed2Arr(LED_UE_Ab, tLED_OFF);
		FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
		FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
		FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);//geht in 15min aus
		//CommTxString(COM1, "\t BMZr geht in 15min aus...");//
	#endif
	}
	if (!(Status & bStatST))
		StoerungReset(cMyAdr, bmzstoerReset);
#ifndef	BMZ_Teletek_Expera		//sonst aus FBF-LEDs erstellte Abschaltungen weg
	if (!(Status & bStatAB))
		AbschaltungReset(cMyAdr);
#endif
}

#ifdef FAT	//SH201124 hinzu für FAT
	void Chk_Status(unsigned char UnitAdr, unsigned char Status, unsigned char Status2)//SH201123 hinzu aus RedBus.c vom SIT für Anpassung Kentec/Teletek
	{
		return;//SH201124 eigentlich Funktion in redbus.c aber FAT hat andere redbus.c -> laut DM irrelevant für diese Anpassung
	}
#else
	void Chk_Status(unsigned char UnitAdr, unsigned char Status, unsigned char Status2)
	{
		UnitAdr = UnitAdr - 0x30;
//		SM4_BMZ_StatusA |= (Status & 0x0F);
//		SM4_BMZ_StatusB |= (Status2 & 0x0F);
	}
#endif

// Empfangenes Datagramm auswerten
void BMZ_auswerten(unsigned char RedNr, unsigned char cs)
{   
	uint8_t tmpBuf[10];
	//uint8_t test=0;
	char tmp[2]={0,0};
#ifdef BMZ_Teletek_Expera
	uint8_t cMyState=0;
	struct MELDUNG RedMsg;
#endif
	//CommTxString(COM1, "\n\nDatagramm:");for(char i=0;i<(BMZ_DATA[RedNr].t_Data[1]+5);i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[i]);//

	//Checksum ok?
	if(BMZ_DATA[RedNr].t_cs != cs)		// Checksum Error
	{
		printDbgLevelInt(DebugError, "§ DBG4801 CS Error Ist ", cs, 3);
		printDbgLevelInt(DebugError, "§ CS Error Soll        ", BMZ_DATA[RedNr].t_cs, 3);
		//CommTxString(COM1, "\t\tDatagramm:");for(i=0;i<(BMZ_DATA[RedNr].t_Data[1]+5);i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[i]);//
		//CommTxString(COM1, "\nCS ERROR ist-soll:");CommTxChar(COM1, BMZ_DATA[RedNr].t_cs);CommTxChar(COM1, cs);//
		return; // Fehler in CS: TODO NAK senden(Token 0x48) ??
	}
	//else CommTxString(COM1, "\t\tCS = OK");//

	bmzTimeTick = 0;
	BMZ_DATA[0].TimeoutCnt = 0;			// Timeout neu setzen
	// Daten sind OK
	myFrameNr 	= BMZ_DATA[RedNr].t_Data[2];  // Frame Nr Merken
	myToken 		= BMZ_DATA[RedNr].t_Data[3];  // Token
	myDevSource = BMZ_DATA[RedNr].t_Data[4];  // Quelle 
	tmp[0]			= BMZ_DATA[RedNr].t_Data[5];  // Ziel in ASCII
	myDevTarget =	atoi(tmp);//in hex
	myDevTyp    = BMZ_DATA[RedNr].t_Data[6];  // Master oder Slave 
	myDevCmd    = BMZ_DATA[RedNr].t_Data[7];  // Kommando 0x20 ==> nichts
	myDeviveTyp = BMZ_DATA[RedNr].t_Data[8];  // Geraet 

#ifdef BMZ_Teletek_Expera
	ReplaceUmlautTeletek(RedNr);
#endif

	//CommTxString(COM1, "\t\tcMyAdr     :");CommTxChar(COM1, cMyAdr);// 0x01 UGIS-Bus-Adr = irrelevant
	//CommTxString(COM1, "\t cBmzAdr    :");CommTxChar(COM1, deviceConfig->cBmzAdr);// 0x01 = BMZ-Adr
	//CommTxString(COM1, "\t myDevTarget:");CommTxChar(COM1, myDevTarget);// 0x31-> 0x01 aus Datagr

	//meine Adr bereits vergeben? SH250825
	if(ModulStart)
	{
		tmp[0]			= myDevSource;  // Absender in ASCII
		if(atoi(tmp) == deviceConfig->cBmzAdr)//jmd als ich geantwortet
			FlagBmzAdrDbl=true;

		if ( (myToken == T_HB) && (myDevTarget == deviceConfig->cBmzAdr) ) //ich angepollt
		{
			//CommTxString(COM1, "\nHEARTBEAT");//
			//bmzSet_Status(BMZ_DATA[RedNr].t_Data[7],BMZ_DATA[RedNr].t_Data[6]);
			ModulStart++;
		}
		return;//5HB erst mal nur zuhoeren
	}
	if(FlagBmzAdrDbl==true) return;//erst nach RESET nochmal Adresse prüfen

	//Nicht fuer mich?
	if(myDevTarget != deviceConfig->cBmzAdr)//nicht an mich SH250825
	{
		tmp[0]			= myDevSource;  // Absender in ASCII
		if  (atoi(tmp) == deviceConfig->cBmzAdr) //CommTxString(COM1, "\tmein Doppelgaenger ");//ich mein Doppelgaenger?! -> Debug
			printDbgLevel(DebugError, "ERR0001 BMZ-Adresse doppelt ", tmp);
		//else CommTxString(COM1, "\tnicht fuer mich ");//
		return;
	}

	//CommTxString(COM1, "\tToken:"); CommTxChar(COM1, myToken);//

	if (myToken == T_RUHE)		// DM091018 Zurücksetzen über RedBus (Syscon)
	{
		//CommTxString(COM1, "\tZENTRALENRESET");//
		printDbgLevel(DebugBmzIfInfo, "§ DBG4802 RX RUHE  ","");		// Meldung nach test deaktivieren
		ZentralenReset();
#ifdef BMZ_Teletek_Expera
		if((StateMsgToLed&0x01)==0x01)
		{
			InitMsg(&RedMsg);
			strcpy(RedMsg.szGruppe, "00000000000");strcpy(&RedMsg.szGruppe[5], "FAAKUS");//Stummschaltung Akustik loeschen
			strcpy(RedMsg.szMelder, (char *)s_melder_000);
			strcpy(RedMsg.szText1,"      Stummschaltung");
			strcpy(RedMsg.szText2,"Signalgeber         ");
			RedMsg.cModus=RESET_ABSCHALTUNG;
			MsgDelete(RedMsg, sSrcBmz);
			StateMsgToLed&=~0x01;
		}

		//LEDs aus
		FBFLed2Arr(LED_Akustik, tLED_OFF);
		FBFLed2Arr(LED_Brandfall, tLED_OFF);
		FBFLed2Arr(LED_UE_Ab, tLED_OFF);
		FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
		FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
		FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
#endif
	}
	

	if (myToken == T_ACK) {
		printDbgLevel(DebugBmzIfInfo, "§ DBG4803 RX ACK  ","");		// Meldung nach test deaktivieren
		Chk_Status(myDevSource,myDevCmd,myDevTyp);
	}
	
	if (myToken == T_FBFSTAT)
	{
		printDbgLevel(DebugBmzIfInfo, "§ DBG4804 RX BMZ2FBF  ","");		// Meldung nach test deaktivieren
//		SetFBFData(BMZ_DATA[RedNr].t_Data, BMZ2FBF);
		// Uebersetzung Redbus <-> UGIS LED-Zuordnung
		//unsigned char UGIS_LED_Data[17] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0xFF, 0x30, 0xFF, 0x00, 0x00 };
		char szFBF[6] = "     ";//SH241023

//		cMyState=BMZ_DATA[RedNr].t_Data[15] - '0';
		//CommTxString(COM1, "\t\tFBF-LED:");CommTxChar(COM1, cMyLed);CommTxChar(COM1, cMyState);//

		//SH241023 wie TycoRedBus:
		memcpy(szFBF,&BMZ_DATA[RedNr].t_Data[12],5);
		//CommTxString(COM1, "\t\tLEDs empfangen FBI->UGISBus:");for(i=0;i<6;i++)CommTxChar(COM1, szFBF[i]);//
		Convert_Set_LEDszFBF_SM3_to_SM4(szFBF);//szFBF konvertieren

/*geht bei Teletek??? SH241023 ersetzt durch s.o.
		switch (cMyLed)
		{
//#ifndef BMZ_Teletek_Expera//nicht BWA
		case LED_BMZ_Redbus_LoeschAnlage:
				UGIS_LED_Data[12] = LED_LoeschAnlage + '0';
				switch (BMZ_DATA[RedNr].t_Data[15] - '0') {
					case LED_State_BMZ_Redbus_ACTIVE:
						UGIS_LED_Data[14] = tLED_ON + '0';
						break;
					case LED_State_BMZ_Redbus_INACTIVE:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						break;
					default:
						printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannten FBF-LED-Status LoeschAnlage erhalten ", BMZ_DATA[RedNr].t_Data[15]);
						break;
				}
				break;
			case LED_BMZ_Redbus_Brandfall://BFS
				UGIS_LED_Data[12] = LED_Brandfall + '0';
				switch (BMZ_DATA[RedNr].t_Data[15] - '0') {
					case LED_State_BMZ_Redbus_OFF:
						UGIS_LED_Data[14] = tLED_ON + '0';
						break;
					case LED_State_BMZ_Redbus_ON:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						break;
					default:
						printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannten FBF-LED-Status Brandfall erhalten ", BMZ_DATA[RedNr].t_Data[15]);
						break;
				}
				break;
			case LED_BMZ_Redbus_UE://UE
				switch (BMZ_DATA[RedNr].t_Data[15] - '0') {
					case LED_State_BMZ_Redbus_ACTIVE:
						UGIS_LED_Data[14] = tLED_ON + '0';
						UGIS_LED_Data[12] = LED_UE_Ausg + '0';
						break;
					case LED_State_BMZ_Redbus_INACTIVE:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						UGIS_LED_Data[12] = LED_UE_Ausg + '0';
						break;
					case LED_State_BMZ_Redbus_OFF:
						UGIS_LED_Data[14] = tLED_ON + '0';
						UGIS_LED_Data[12] = LED_UE_Ab + '0';
						break;
					case LED_State_BMZ_Redbus_ON:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						UGIS_LED_Data[12] = LED_UE_Ab + '0';
						break;
					default:
						printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannten FBF-LED-Status UE erhalten ", BMZ_DATA[RedNr].t_Data[15]);
						break;
				}
				break;
			case LED_BMZ_Redbus_Akustik://AkAb
				UGIS_LED_Data[12] = LED_Akustik + '0';
				switch (BMZ_DATA[RedNr].t_Data[15] - '0') {
					case LED_State_BMZ_Redbus_OFF:
						UGIS_LED_Data[14] = tLED_ON + '0';

						break;
					case LED_State_BMZ_Redbus_ON:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						break;
					default:
						printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannten FBF-LED-Status Akustik erhalten ", BMZ_DATA[RedNr].t_Data[15]);
						break;
				}
				break;
//#endif
			case LED_BMZ_Redbus_BMZ_Rueck://BMZr
				//CommTxString(COM1, "\tBMZr :");//
				UGIS_LED_Data[12] = LED_BMZ_Rueck + '0';
				switch (BMZ_DATA[RedNr].t_Data[15] - '0') {
					case LED_State_BMZ_Redbus_ALERT:
						UGIS_LED_Data[14] = tLED_ON + '0';
						//CommTxString(COM1, "an");//
						break;
					case LED_State_BMZ_Redbus_RESET_NO_TIMER:
						UGIS_LED_Data[14] = tLED_RESET_NO_TIMER + '0';
						//CommTxString(COM1, " reset-no-timer ");//
						break;
					case LED_State_BMZ_Redbus_RESET:
						UGIS_LED_Data[14] = tLED_OFF + '0';
						//CommTxString(COM1, "aus");//
						break;
					default:
						printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannten FBF-LED-Status BMZ Rueck erhalten ", BMZ_DATA[RedNr].t_Data[15]);
						break;
				}
				break;
			default:
				printDbgLevelHex(DebugError, "BMZ_Redbus: Unbekannte FBF-LED-ID erhalten ", BMZ_DATA[RedNr].t_Data[13]);
				break;
		}
		SetFBFData(UGIS_LED_Data, BMZ2FBF);	//DM211207 Workaround wegen MHEAD byte 10 und 11 die es nicht mehr gibt
*/
#ifdef BMZ_Teletek_Expera	//Meldungen fuer FAT erstellen aus LEDs																						LED->Msg
	//Teletek sendet LED-Zustaende an FBF wenn Fkt ueber FBF abgeschaltet-aber keine Msg
		uint8_t cMyLed=BMZ_DATA[RedNr].t_Data[13] - '0';
		InitMsg(&RedMsg);  
		strcpy(RedMsg.szGruppe, "00000000000");
		strcpy(RedMsg.szMelder, (char *)s_melder_000);
	
		//memcpy(sp,&BMZ_DATA[RedNr].t_Data[13],2);
		//CommTxString(COM1, "\tFbf-led von BMZ:");	CommTxChar(COM1, cMyLed+'0');CommTxChar(COM1, cMyState+'0');//

		if(cMyLed==LED_BMZ_Redbus_Akustik)
		{
			//CommTxString(COM1, " Sounder");//
			strcpy(&RedMsg.szGruppe[5], "FAAKUS");
			strcpy(RedMsg.szText1,"      Stummschaltung");
     	strcpy(RedMsg.szText2,"Signalgeber         ");//geht nicht praeventiv-nur stumm schalten wenn aktiv. LED geht auch an wenn von BMZ stumm geschaltet
     	if(cMyState== LED_State_BMZ_Redbus_OFF)StateMsgToLed|=0x01;
     	else StateMsgToLed&=~0x01;

		}
/* nicht BWA
		if(cMyLed==LED_BMZ_Redbus_Brandfall)
		{
			//CommTxString(COM1, " BFS");//
			strcpy(&RedMsg.szGruppe[5], "FMFPOD");
			strcpy(RedMsg.szText1,"         ABSCHALTUNG");
     	strcpy(RedMsg.szText2,"Brandfallsteuer(FBF)");
     	if(cMyState== LED_State_BMZ_Redbus_OFF)StateMsgToLed|=0x04;
     	else StateMsgToLed&=~0x04;
		}
		if(cMyLed==LED_BMZ_Redbus_UE)
		{
			//CommTxString(COM1, " UeE");//
			strcpy(&RedMsg.szGruppe[5], "FMFBOD");
			strcpy(RedMsg.szText1,"         ABSCHALTUNG");
     	strcpy(RedMsg.szText2,"Weitermeldung (FBF) ");
     	if(cMyState== LED_State_BMZ_Redbus_OFF)StateMsgToLed|=0x02;
     	else StateMsgToLed&=~0x02;
		}
*/
		//on/off-> MsgAdd/DeleteMsg
		//memcpy(sp,&BMZ_DATA[RedNr].t_Data[15],2);
		//CommTxChar(COM1, BuildByte(sp));//
		if((cMyLed==LED_BMZ_Redbus_Akustik) )//|| (cMyLed==LED_BMZ_Redbus_UE) || (cMyLed==LED_BMZ_Redbus_Brandfall) )
		{
			if(cMyState== LED_State_BMZ_Redbus_OFF)
			{
				//CommTxString(COM1, " SET");//
				RedMsg.cModus=SET_ABSCHALTUNG;
				MsgAdd(RedMsg, sSrcBmz);
			}
			else if(cMyState== LED_State_BMZ_Redbus_ON)
			{
				//CommTxString(COM1, " RESET");//
				RedMsg.cModus=RESET_ABSCHALTUNG;
				MsgDelete(RedMsg, sSrcBmz);
			}
			//else CommTxString(COM1, " active/inaktiv0,1,4,5...keine Msg");//
		}

#endif
	}
	if (myToken == T_SETTIME )// 0x54 (SM3 an BMZ)  BMZ Uhrzeit uebernehmen / setzen
	{
	 	//tmUnix_t uxTimestamp=0;//long
	 	tm_t myTime;
	 	//CommTxString(COM1, "\t Token=aktuelle Zeit:");for(char i=0;i<20;i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[i]);//
		printDbgLevel(DebugBmzIfInfo, "§ DBG4809 RED_auswerten T_SETTIME ", "");
		/*falsch als Zeit von Syscon
		memcpy(tmpBuf, &BMZ_DATA[RedNr].t_Data[6], 6);
		//SetTimeFromSyscon(tmpBuf);//nicht von Syscon!
		*/
		//sortiern in Struktur tm_t
		myTime.tm_year = BMZ_DATA[RedNr].t_Data[6] + 100;			// Jahr seit 1900   time[0] = 23 ==> 123
		myTime.tm_mon	= BMZ_DATA[RedNr].t_Data[7] - 1;				// Monat (0 .. 11)  7 ==>  7-1 = 6  ==>  July
		myTime.tm_mday = BMZ_DATA[RedNr].t_Data[8];
		myTime.tm_hour = BMZ_DATA[RedNr].t_Data[9];
		myTime.tm_min	= BMZ_DATA[RedNr].t_Data[10];
		myTime.tm_sec	= BMZ_DATA[RedNr].t_Data[11];
		//uxTimestamp =  GetUxTimeFromDt(&myTime);// in UnixTime   27.07.2023 14:55 ==>  1690469700
  	SetTimeFromBMZ(GetUxTimeFromDt(&myTime));

  	/*SetTime() verteilt auch im UGIS-Bus!
  	//SH230830 redCmd -> redCmdReceive
  	initSchranerCmdAdr(&redCmdReceive, TargetAddresses);				// DM211119  Verteilen an alle Bus Teilnehmer  SH230830 "(redCmdReceive,..." hinzu
  	redCmdReceive.szCmdDataLen = 6;
  	memcpy(redCmdReceive.szCmdData, tmpBuf, redCmdReceive.szCmdDataLen);
  	redCmdReceive.cmd2Execute = T_SETTIME;
  	*/
	}

	if (myToken == T_COUNTER )// 0x55 (SM3 an BMZ)  BMZ Alarme Gesamtanzahl
	{
		//CommTxString(COM1, "\t Token=Alarmcounter:"); for(char i=0;i<20;i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[i]);//
		if(BMZ_DATA[RedNr].t_Data[6]==0x01)//nur wenn dies ALARMcounter
		{
			memcpy(tmpBuf, &BMZ_DATA[RedNr].t_Data[7], 4);			// Byte 0 ist die Kennung
			BMZ_AL_COUNT = *(uint32_t*)&tmpBuf[0];    // Umwandlung von 4 Bytes aus tmpBuf in uint32_t
			printDbgLevelInt(DebugBmzIfInfo, "§ DBG4809 RED_auswerten BMZ_AL_COUNT ", BMZ_AL_COUNT, 8);
			//CommTxString(COM1, "\t Token=Alarmcounter:"); CommTxShort(COM1, (short)BMZ_AL_COUNT);//
			addBmzAlCounter2Ugis(BMZ_AL_COUNT);//AL-Zaehler ueber SchranerInterface empfangen -> im UGISBus verteilen
		}//else StoerCounter, AbschCounter...
	}

	if ((myToken == T_DATA) || (myToken == T_UPDATE))
		bmzAuswertData(RedNr);		// Telegramm Auswerten

	if (myToken == T_HB) 
	{
		//CommTxString(COM1, "\nHEARTBEAT");//
//		printDbgLevel(DebugBmzIfInfo, "§ DBG4805 RX HB  ","");		// Meldung nach test deaktivieren
		bmzSet_Status(BMZ_DATA[RedNr].t_Data[7],BMZ_DATA[RedNr].t_Data[6]);

	}
	
	//Token T_FBFCMD???
	//Token T_KText??? -> auch Tasten nochmal wiederholen
	//Token T_FBFCMD???
	
	bmzSendDelay = 1;
}

void ser_BMZ_auswerten(unsigned char RedNr)
{                          
	unsigned char z1;
	//char hilf[2] = "0";
	//unsigned char i=0;//debug
	//Buffer: 				BMZ_DATA[RedNr].t_Data[]
	//Zaehler Buffer: BMZ_DATA[RedNr].ti

	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &z1, 1)) {

#ifdef RTraceSM3Activ
		CommTxChar(COM7, 0x41);   // Bei BMZ Anpassung immer Channel A  aus Kompatibilitaet mit RTraceSM3 Programm
		CommTxChar(COM7, z1);
#endif

		//CommTxChar(COM1, 'S');//CommTxChar(COM1, z1);//
		//vollstaendig, z1==Cheksumme
		if(BMZ_DATA[RedNr].t_ende == 1)
		{
			//CommTxString(COM1, "\tVollstaendig:");//
			//CommTxString(COM1, "\tCS :");CommTxChar(COM1, z1);//
			BMZ_DATA[RedNr].t_ende = 0;
    	BMZ_auswerten(RedNr,z1);		//Datagramm vollst -> auswerten und uebergabe CS aus Datagramm

    	//Emfangenes loeschen:
			BMZ_DATA[RedNr].ti=0;				//Zaehler Bufferdaten
			BMZ_DATA[RedNr].t_cs=0;			//Cheksum
			BMZ_DATA[RedNr].t_dal=0;		//Datagrammlaenge(soll-len)
			BMZ_DATA[RedNr].t_ende=0; 	//Datagrammende gewesen-> CS kommt + auszuwerten
			BMZ_DATA[RedNr].t_dal_z=0;	//Zaehler Zeichen bisher(ist-len)
			BMZ_DATA[RedNr].t_start=0;	//Datagrammstart gewesen
			memset(BMZ_DATA, 0, sizeof(BMZ_DATA) );
		}

		//laufende Aufzeichnung
		else if(BMZ_DATA[RedNr].t_start == 1)
		{
			//CommTxChar(COM1,z1);//
 		  BMZ_DATA[RedNr].t_Data[BMZ_DATA[RedNr].ti++]=z1;//in Buffer
			BMZ_DATA[RedNr].t_cs = BMZ_DATA[RedNr].t_cs ^ z1;//CS nebenbei rechnen
		  BMZ_DATA[RedNr].t_dal_z++;
			if(BMZ_DATA[RedNr].t_dal_sp == 1)//bisher nur STX = Start
			{
				BMZ_DATA[RedNr].t_dal = z1;//soll-laenge gesetzt
				BMZ_DATA[RedNr].t_dal_sp = 0;
		  }
			//len komplett? (soll==ist)
			if((BMZ_DATA[RedNr].t_dal) == BMZ_DATA[RedNr].t_dal_z)
			{
				//CommTxString(COM1, "\tDatagramm o.cs:");for(i=0;i<(BMZ_DATA[RedNr].t_Data[1]+5);i++)CommTxChar(COM1, BMZ_DATA[RedNr].t_Data[i]);//
				//CommTxString(COM1, "\t letztes Zeichen:");	CommTxChar(COM1, z1);//
				BMZ_DATA[RedNr].t_ende=1;//vollstaendig(CS kommt noch)
				//CommTxString(COM1, "\t noch CS...");//
			}
		}

		//Datagrammstart: STX = 0x02
		else if((z1==0x02) )//&& (BMZ_DATA[RedNr].ti != 0x03))		// nicht die Frame Nr
		{
			if (RedNr == 0)
				BMZ_DATA[0].TimeoutCnt = 20;			// Timeout neu setzen
			//printDbgLevelInt(DebugBmzIfInfo, "§ STX1",RedNr,1);
			BMZ_DATA[RedNr].t_start=1;  //Datagrammstart
			BMZ_DATA[RedNr].t_dal_sp=1; //nur STX
			BMZ_DATA[RedNr].t_cs=0;
			BMZ_DATA[RedNr].t_dal=0;
			BMZ_DATA[RedNr].t_ende=0; 
			BMZ_DATA[RedNr].t_dal_z=0;
			BMZ_DATA[RedNr].t_Data[BMZ_DATA[RedNr].ti++] = z1;
			//CommTxString(COM1, "\t\tStart:");//
			//bei Teletek auch mitten im Datagramm als Umlaut grosses "UE"
		}

		else if((z1==0x03) )//Datagrammende aber keine laufende Aufzeichnung
		{
			// ist nur Datagrammfragment ->CS kommt noch -> ist dann eh falsch -> warten auf next 0x02
			BMZ_DATA[RedNr].t_ende=0;
			BMZ_DATA[RedNr].ti=0;				//Zaehler Bufferdaten
			BMZ_DATA[RedNr].t_cs=0;			//Cheksum
			BMZ_DATA[RedNr].t_dal=0;		//Datagrammlaenge
			BMZ_DATA[RedNr].t_ende=0; 	//Datagrammende gewesen-> CS kommt + auszuwerten
			BMZ_DATA[RedNr].t_dal_z=0;	//Zaehler Zeichen bisher
			BMZ_DATA[RedNr].t_start=0;	//Datagrammstart gewesen
			//CommTxString(COM1, "\t Error Ende ohne Anfang");//
			//bei Teletek muss raus weil koennte auch Umlaut kleines"ae" sein
		}

		if(BMZ_DATA[RedNr].ti>252)//char max 127 / unsigned char max 254!!
		{
			// Ende und len ueberschritten verpasst -> warten auf next 0x02
			BMZ_DATA[RedNr].t_ende=0;
			BMZ_DATA[RedNr].ti=0;				//Zaehler Bufferdaten
			BMZ_DATA[RedNr].t_cs=0;			//Cheksum
			BMZ_DATA[RedNr].t_dal=0;		//Datagrammlaenge
			BMZ_DATA[RedNr].t_ende=0; 	//Datagrammende gewesen-> CS kommt + auszuwerten
			BMZ_DATA[RedNr].t_dal_z=0;	//Zaehler Zeichen bisher
			BMZ_DATA[RedNr].t_start=0;	//Datagrammstart gewesen
			//CommTxString(COM1, "\t Error zu lang");//
		}

	}
}
void bmzACK(unsigned char Target) 		// ACK Telegramm aufbereiten
{
//	int len = 9;
//	int len = 10;
	devStatus[2] = myFrameNr;  							// Frame Nr bestaetigen
	devStatus[3] = T_ACK;
	devStatus[4] = '1';
	devStatus[5] = Target;
	devStatus[6] = T_BMZ;
	devStatus[7] = 0x20;		// Alles OK
	if (bmzInit) {
		bmzInit = false;
		devStatus[7] |= bStatInit;							// Update Aufforderung
		printDbgLevel(DebugBmzIfInfo, "§ Init ","REQUEST");
	}
	devStatus[8] = U_SM3;	
	Set_BCC(devStatus, devStatus[1]);			//DM21116  statt FIX 11
}

int myLength;
unsigned char msg2BMZ[257];

void Set_BmzHeader(char Token)
{
		myLength = 0;
		msg2BMZ[myLength] = 0x02;		myLength++;  		// 0 STX
		msg2BMZ[myLength] = 0x00;		myLength++;			// 1 DATAL
		msg2BMZ[myLength] = 0x00;		myLength++;			// 2 Frame Nr.
		msg2BMZ[myLength] = Token;	myLength++;	  	// 3 Token
		msg2BMZ[myLength] = 0x31;		myLength++;			// 4 Quelle
		msg2BMZ[myLength] = 0x30;		myLength++;	  	// 5 Ziel
		msg2BMZ[myLength] = 0x20;		myLength++;			// 6 Routing
		msg2BMZ[myLength] = Token;	myLength++;	  	// 7 Datenart
		msg2BMZ[myLength] = U_SM3;	myLength++;			// 8 Geraet
		msg2BMZ[myLength] = 0x31;		myLength++;			// 9 UGIS
		msg2BMZ[myLength] = 0x20;		myLength++;			// 10 Reserviert
		msg2BMZ[myLength] = 0x20;		myLength++;			// 11 Reserviert
}

void SetSendRedArr(unsigned char Arr[]) {
	uint8_t SendLen;
	SendLen = Arr[1]+2;
	memcpy(msg2BMZ, Arr, SendLen);
}

void Send_FBF2BMZ(char* UGIS_szFBF)  				// FBF Taste an BMZ senden
{
//	Set_MsgHeader(T_FBFCMD, cDevSource);
	Set_BmzHeader(T_FBFCMD);

	// MS231114: Uebersetzung UGIS -> Redbus
	uint8_t Redbus_szFBF[5] = { UGIS_szFBF[0], 0xFF, UGIS_szFBF[2], 0xFF, UGIS_szFBF[4] };
	if (UGIS_szFBF[1] - '0' == Taste_UE_Pruefen) {
		Redbus_szFBF[1] = Taste_BMZ_Redbus_UE + '0';
		Redbus_szFBF[3] = Taste_BMZ_Redbus_pruefen + '0';
	} else {
		Redbus_szFBF[1] = UGIS_szFBF[1];
		Redbus_szFBF[3] = UGIS_szFBF[3];
	}

	memcpy(&msg2BMZ[myLength], Redbus_szFBF, 5); 		myLength = myLength + 5;

	msg2BMZ[myLength] = 0x03;	myLength++;
 	msg2BMZ[1] = myLength - 1;
	msg2BMZ[2] = myFrameNr;  							// Frame Nr bestaetigen
	
//	SetSendRedArr(msg2BMZ);
	myLength = msg2BMZ[1]+2;

	Set_BCC(msg2BMZ, msg2BMZ[1]);

	CommTxArr(COM_BMZ,(uint8_t*) msg2BMZ, myLength);
	ComTxRedTrc3Arr(COM_BMZ, (uint8_t*) msg2BMZ, myLength); 		// Trace Ausgabe auf COM 7
}
/*
void SendTaste(uint8_t ugis_element, uint8_t ugis_state) nur Expera = ersetzt durch Convert + SendTaste2 SH241023
{
	//CommTxString(COM1, "\tUGIS-Taste  :");CommTxChar(COM1, ugis_element);CommTxChar(COM1, ugis_state);//

	Set_BmzHeader(T_FBFCMD);
	uint8_t redbus_element, redbus_state;

	if (ugis_element == Taste_UE_Pruefen)
	{
		redbus_element = Taste_BMZ_Redbus_UE;
		redbus_state = Taste_BMZ_Redbus_pruefen;
		//gedrueckt und losgelassen RedBus gleicher Befehl
	}
	else
	{
		redbus_element = ugis_element;
		redbus_state = ugis_state^0x01;//SH240410 UGIS:01=gedrueckt <-> Redbus: 00=gedrueckt
	}
	//CommTxString(COM1, "\tSend RedBus-Taste:");CommTxChar(COM1, redbus_element+'0');CommTxChar(COM1, redbus_state+'0');//
	msg2BMZ[myLength++] = '0';//immer 0
	msg2BMZ[myLength++] = '0' + redbus_element;
	msg2BMZ[myLength++] = '0';//element
	msg2BMZ[myLength++] = '0' + redbus_state;
	msg2BMZ[myLength++] = '0';//state
	msg2BMZ[myLength++] = 0x03;
	msg2BMZ[1] = myLength - 1;
	msg2BMZ[2] = myFrameNr;

	myLength = msg2BMZ[1] + 2;
	Set_BCC(msg2BMZ, msg2BMZ[1]);

	printDbgLevel(DebugBmzIfInfo, "SendeTaste", "");
	CommTxArr(COM_BMZ,(uint8_t*) msg2BMZ, myLength);
}
*/
void SendTaste2(char* szFBF)  // (FBF an SM3 oder SIT an SM3)  FBF Command im REDBUS senden SH241023 wie TycoRedBus
{
	Set_BmzHeader(T_FBFCMD);
	memcpy(&msg2BMZ[myLength], szFBF, 5); 		myLength = myLength + 5;

	msg2BMZ[myLength++] = 0x03;//Datagrammende
	msg2BMZ[1] = myLength - 1;//Laenge an Anfang
	msg2BMZ[2] = myFrameNr;//Framenummer an Anfang
	myLength = msg2BMZ[1] + 2;//neue Gesamtlaenge
	//Checksum
	Set_BCC(msg2BMZ, msg2BMZ[1]);

	printDbgLevel(DebugBmzIfInfo, "SendeTaste", "");
	CommTxArr(COM_BMZ,(uint8_t*) msg2BMZ, myLength);///senden
}

void bmzTransmit(void) 
{
#ifdef BMZ_Teletek_Expera
	static uint8_t LastState=0;
	struct MELDUNG RedMsg;
#endif
	char szFBF[6] = "     ";
	extern uint8_t m_TimerBF_LedAkustikAb; //frontend.c
	//char i=0;
	uint8_t element, state;
	static uint8_t isTasterUepPressedOld=0;

	if (bmzSendDelay == 7)   				// ca 60 ms Verzoegern nach erhaltenem Telegramm ==> Umschalten des Kanals auf BMZ
	{
		//CommTxString(COM1, "\n Antrwort:");//
		if (NewFBF4BMZ(&element, &state))//Taste zu senden (if(FBF_Present) nicht abgefragt)
		{
#ifdef BMZ_Teletek_Expera//Meldung Akustik ab loeschen, AkustikAb nur T_DOWN auswerten
			if(element==Taste_Akustik) //LED in Taste bei Brandwarn nur kurz an
			{
				if(state==T_DOWN)//nur gedrueckt auswerten
				{
					if(LastState==T_DOWN) state=T_UP;//Status bei jedem Druck umschalten(loesen nicht wen Taste losgelassen(kurz drauf)
					else state=T_DOWN;
					LastState=state;
					//CommTxString(COM1, "\tAkustikUmschalten:");CommTxChar(COM1, state);//

					//SendTaste(element, state);SH241023 ersetzt
					Convert_TasteszFBF_SM4_to_SM3(szFBF, element, state);//convertiere FBF-Tasten SM4->SM3(alter RedBus)
					SendTaste2(szFBF);//SH241023 neu
				}
			}

			else if(element==Taste_BMZ_Rueck	)
			{
				if((StateMsgToLed&0x01)==0x01)
				{
					InitMsg(&RedMsg);
					strcpy(RedMsg.szGruppe, "00000000000");strcpy(&RedMsg.szGruppe[5], "FAAKUS");//Stummschaltung Akustik loeschen
					strcpy(RedMsg.szMelder, (char *)s_melder_000);
					strcpy(RedMsg.szText1,"      Stummschaltung");
					strcpy(RedMsg.szText2,"Signalgeber         ");
					RedMsg.cModus=RESET_ABSCHALTUNG;
					MsgDelete(RedMsg, sSrcBmz);
					StateMsgToLed&=~0x01;
				}
	     	//SendTaste(element, state);SH241023 ersetzt
				Convert_TasteszFBF_SM4_to_SM3(szFBF, element, state);//convertiere FBF-Tasten SM4->SM3(alter RedBus)
				SendTaste2(szFBF);//SH241023 neu
			}
			else
#endif

/*			SH250819 einbauen fuer Teletek? oder kommunizieren dass  Taste loslassen ignorieren???
#ifdef deviceBWA	//BWA: keine Akustik ab losgelassen senden weil ncht-rastend
			if( (element==Taste_Akustik) && (state==T_UP) )//-> Pollantwort senden
			{
				bmzACK('0');
				CommTxArr(COM_BMZ,(uint8_t*) devStatus,11);
				ComTxRedTrc3Arr(COM_BMZ, (uint8_t*) devStatus, 11); 		// Trace Ausgabe auf COM 7
			}
			else
			{
				Convert_TasteszFBF_SM4_to_SM3(szFBF, element, state);//convertiere FBF-Tasten SM4->SM3(alter RedBus)
				SendTaste2(szFBF);//SH241023 neu
			}
#else	//BMZ: alle Tasten auch losgelassen
*/
			//SendTaste(element, state);//alt
			//CommTxString(COM1, "\t\tTest Uep:");CommTxChar(COM1, isTasterUepPressed); //
			//CommTxString(COM1, "\tNeue Taste:");CommTxChar(COM1, element);CommTxChar(COM1, state);//
			if(isTasterUepPressed==isTasterUepPressedOld && element==Taste_UE_Pruefen)//SH260112 im alten RedBus immer umschalten: nicht senden dass losgelassen
				return;
			isTasterUepPressedOld=isTasterUepPressed;//SH260112
			Convert_TasteszFBF_SM4_to_SM3(szFBF, element, state);//convertiere FBF-Tasten SM4->SM3(alter RedBus)
			SendTaste2(szFBF);//SH241023 neu

			//wenn Akustik nur stumm schalten
#ifdef BMZ_Teletek//Teletek schaltet nur stumm(als BWA) Haben Ambitionen dass einst mal als BMA aber unklar ob/wann...
			if( (element==Taste_Akustik) && (state==T_DOWN) )//LED in Taste bei Brandwarn nur kurz an
				ReStartTimer(m_TimerBF_LedAkustikAb); //> onTimerBF_LedAkustikAb() in fbf_ft.c => verschieben in andere
#endif

		}
		else if(SendBMZrLos==true)//BMZr gibt nur T_DOWN in UGIS-Bus -> 2sec nach T_DOWN: T_UP senden //SH250428
		{
			SendBMZrLos=false;
			element=Taste_BMZ_Rueck;
			state=T_UP;
			Convert_TasteszFBF_SM4_to_SM3(szFBF, element, state);//convertiere FBF-Tasten SM4->SM3(alter RedBus)
			SendTaste2(szFBF);//SH241023 neu
		}

		else //keine neue Taste: Pollantwort
		{
			bmzACK('0');

			CommTxArr(COM_BMZ,(uint8_t*) devStatus,11);
			ComTxRedTrc3Arr(COM_BMZ, (uint8_t*) devStatus, 11); 		// Trace Ausgabe auf COM 7
		}
		bmzSendDelay = 10;
	}	
}


#endif//SH260126 weitere Funktionen auch von TycoProfile genutzt!


void OnTimerBMZrLos(void)//SH250428 2sech nachdem BMZr=T_DOWN
{
	StoppTimer(m_timer_BMZrLos);
	//SendBMZrLos=false; //nix senden
	SendBMZrLos=true; //Taste loslassen senden bei next bmzTransmit()
}




uint8_t Convert_TasteszFBF_SM4_to_SM3(char* szFBF, unsigned char OutElement, unsigned char OutState)//convertiere FBF-Tasten SM4->SM3(szFBF[6] im alter RedBus)
{
	//szBFB[6] = "ii ElH ElL StH StL \0" im alten RedBus(UGISBus: szFBF[8]!!!)
	extern uint8_t TyUeTestUmschalt;// if_BMZ_AlterRedbus.c sysconpro_config.AKabAlsTaster();// 1 = urspruenglich RedBus: gleicher Befehl fuer ON/OFF
	//uint8_t i=0;
	char sp[3] = "  ";
	//uint8_t OutElement;
	//uint8_t OutState;

	//CommTxString(COM1, "\tConvert Taste(SM4):");	CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//

	//TODO: wenn BWA: Tasten die es nicht gibt: immer aus

	//Element/State convertieren:
	if( OutElement==Taste_UE_Pruefen) //UeE pruefen war immer umschalten
	{
		//CommTxString(COM1, "\t\tUeEpruef:");CommTxChar(COM1, OutState+0x30);//
		//CommTxString(COM1, "\tTyUeTestUmschalt(sysconpro_config.AKabAlsTaster):");CommTxChar(COM1, TyUeTestUmschalt);//
		OutElement=0x02;//Element inkompatibel RTFIRE(0x02)->Taste_UE_Pruefen(0x0D)

		if(OutState == T_DOWN )		OutState=0x02;//T_DOWN -> TEST
		else if(OutState == T_UP)
		{
			if(sysconpro_config.AKabAlsTaster() )//sysconpro_config.AKabAlsTaster() = TyUeTestUmschalt
				OutState=0x02;//alter RedBus: Taste druecken und loslassen ist gleicher Befehl
			else
				OutState=0x07;//T_UP loslassen = separater Befehl
		}
		szFBF[0] = 0x30;//Stelle im Arr
		//CommTxString(COM1, "\t szFBF:");CommTxArr(COM1, szFBF, 5);//

		//return;//nicht noch state drehen
	}
	else if(OutElement==Taste_BMZ_Rueck)//BMZ rueckstellen -> el=T_SYSTEM=Taste_BMZ_Rueck(0x04), St=TEST(0x03)
	{
		//CommTxString(COM1, "\tBMZr:");CommTxChar(COM1, OutState+0x30);//
		if(OutState == T_DOWN )
		{
			OutState=0x03;//T_DOWN -> Druck senden
			//CommTxString(COM1, " losgelassen: Timerstart...");//
			//if(sysconpro_config.AlternativesProtokoll() )ReStartTimer(m_timer_BMZrLos);//Geraet in aten RedBus SH250623

		}
		else if(OutState == T_UP)//kommt nicht mehr SH250600
			return false;//SH250225 kein loslassen senden sonst macht Tyco kein RESET mehr
		szFBF[0] = 0x34;//Stelle im Arr
		//CommTxString(COM1, "\t szFBF:");CommTxArr(COM1, szFBF, 5);//
	}
	//TR_SINLENCEBUZZER inkompatibel - restliche Element  ist  kompatibel
	else //restliche Elemente sind kompatibel - nur State drehen
	{
		if(OutState == T_DOWN )OutState=0x00;//T_DOWN -> OFF
		else if(OutState == T_UP)OutState=0x01;//T_UP -> ON
		if(OutElement==Taste_Akustik) 	szFBF[0] = 0x33;//Stelle im Arr Akustik
		//if(OutElement==Taste_Alarmierung_Ab)   szFBF[0] = ??
		if(OutElement==Taste_Summer_Ab)//SH250821
		{
			if (sysconpro_config.SummerAbZurBMZSenden() )
				szFBF[0] = 0x35;//Stelle im Arr
			summer_pressed(); //SH250821 lokal
		}
		if(OutElement==Taste_Brandfall) szFBF[0] = 0x31;//Stelle im Arr BFS
		if(OutElement==Taste_UE_Ab) 		szFBF[0] = 0x32;//Stelle im Arr ÜE ab
		else szFBF[0] = 0x35;//Stelle im Arr(alle anderen Tasten

		/*T_OUT1-8 = Element05-0C
		            ------szFBF---
		Command: ...30 32 30 30 30 <03 CS>
				->         32 30       in ASCII und gedreht: 02  Element = RTFIRE = ÜE
				->               30 30 in ASCII und gedreht: 00  Status = ab            ==> "ÜE ab"= ON
		Command: ...31 33 30 31 30<03 CS>
				->         33 30       in ASCII und gedreht: 03  Element = Akustok
				->               31 30 in ASCII und gedreht: 01  Status = on            ==> "Akustik ab"= OFF"

		Also sollte "Summer ab" = El=03; St=05 => szFBF[]= ?? 33 30 35 30 -> ??=35 => FbfArr[i] i=5

		Also sollte ButtonSwitch:
		T_OUT1 = 05	-> szFBF[1-2] = 35 30
		...
		T_OUT8 = 0C -> szFBF[1-2] = 3C 30

		*/
	}
	//CommTxString(COM1, " ->(SM3):");	CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//

	//wieder wandeln in szFBF-neu
	SplittByte(sp,FlipByte(OutElement));
	memcpy(&szFBF[1],sp,2);
	SplittByte(sp,FlipByte(OutState));
	memcpy(&szFBF[3],sp,2);
	//CommTxString(COM1, "\t szFBF RedBus(FBI):");CommTxArr(COM1, (uint8_t*)szFBF,5);//
	return true;
}

void Convert_Set_LEDszFBF_SM3_to_SM4(char* szFBF)//convertiere FBF-LED SM3(alter RedBus)->SM4
{
	//uint8_t i=0;
	char sp[3] = "  ";
	uint8_t InElement;
	uint8_t InState;

	//wandeln in Element/State: Zwischenschritt
	//szFBF[0] = 0x30 + i; Stelle im Arr bleibt erhalten
	memcpy(sp,&szFBF[1],2);//SH211221 Versuch szFBF[2] bei BMZ_RedBus.c
	InElement = FlipByte(BuildByte(sp));
	memcpy(sp,&szFBF[3],2);//SH211221 Versuch szFBF[4] bei BMZ_RedBus.c
	InState = FlipByte(BuildByte(sp));
	//CommTxString(COM1, "\t Convert LED(RedB):");	CommTxChar(COM1, InElement+0x30);CommTxChar(COM1, InState+0x30);//

	//TODO: wenn BWA: LEDs die es nicht gigt: immer aus
	//Element/State convertieren:
	switch(InElement)
	{
		case	T_EXTING: InElement=LED_LoeschAnlage;
								if(InState==T_ACTIVE)//ACTIVE->Loe ausgel. an
									InState=tLED_ON;
								else //0x01=INACTIVE = Loe ausgel aus
									InState=tLED_OFF;
								break;
		case	T_FIRECTRL: InElement=LED_Brandfall; //BFS
								if(InState==T_OFF)//OFF->BFS an
									InState=tLED_ON;
								else //0x03=ON = BFS aus
									InState=tLED_OFF;
								break;
		case	T_RTFIRE: //Ue ab / Ue ausgel
								if(InState==T_ACTIVE)//ACTIVE->UE ausgel. an
									{InElement=LED_UE_Ausg; InState=tLED_ON;}//UeE ab/ausgeloest
								else if(InState==T_INACTIVE)//INACTIVE->UE ausgel. aus
									{InElement=LED_UE_Ausg; InState=tLED_OFF;}//UeE ab/ausgeloest
								else if(InState==T_OFF)//OFF->UE ausgel. an
									{InElement=LED_UE_Ab; 	InState=tLED_ON;}//UeE ab/ausgeloest
								else //0x03=ON = UE abgesch. aus
									{InElement=LED_UE_Ab; 	InState=tLED_OFF;}//UeE ab/ausgeloest
								break;
		case	T_SOUNDER: InElement=LED_Akustik;	//Akustik
								if(InState==T_OFF)//OFF->AkAb an
									InState=tLED_ON;
								else //0x03=ON = AkAb aus
									InState=tLED_OFF;
								break;
		case	T_SYSTEM: InElement=LED_BMZ_Rueck; 	//BMZ rueckstellen
								if(InState==T_ALARM)//Alert ->BMZr an
									InState=tLED_ON;
								else if(InState==T_RESET)//RESET = BMZr aus nach 15min
									InState=tLED_OFF;
								else//0x08=RESET_NO_TIMER sofort aus
									InState=tLED_RESET_NO_TIMER;
								break;
		//###Musterkoffer: auf ZusatzLEDs am FAT ###
		case	T_OUT3: InElement=LED_Zusatz3;	//Out3
								//CommTxString(COM1, "(Musterkoffer Zusatz3)");//
								//InState=TR_ON==tLED_ON | TR_OFF==tLED_OFF
								break;
		case	T_OUT4: InElement=LED_Zusatz4;	//Out4
								//CommTxString(COM1, "(Musterkoffer Zusatz4)");//
								//InState=TR_ON==tLED_ON | TR_OFF==tLED_OFF
								break;
/*vorbereitet IO
		case	T_OUT1: InElement=LED_OUT1;	//Out1
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT2: InElement=LED_OUT2;	//Out2
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT3: InElement=LED_OUT3;	//Out3
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT4: InElement=LED_OUT4;	//Out4
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT5: InElement=LED_OUT5;	//Out5
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT6: InElement=LED_OUT6;	//Out6
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT7: InElement=LED_OUT7;	//Out7
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
		case	T_OUT8: InElement=LED_OUT8;	//Out8
								if(InState==0x02)		InState=tLED_ON;
								else 								InState=tLED_OFF;
								break;
*/
		default: 		//CommTxString(COM1, "  UNBEKANNTE LED");//
								printDbgLevelInt(DebugBmzIfInfo, "§ SchranerInterface RX ungueltige LED:",InElement,2);///SH261013
								return;//		InElement=0xFF; InState=tLED_OFF;//ungueltige LED
	}
	//CommTxString(COM1, "  in(UGIS):");	CommTxChar(COM1, InElement);CommTxChar(COM1, InState);//

	//FBFLed2Arr(InElement, InState);//SH240918 in Arr setzen und in UGISbus zu versenden
	FBF2LedArr(InElement, InState,false);//SH240918 in Arr setzen aber nicht UGIS!! SH261009
/*
	//wieder wandeln in szFBF-neu
	//szFBF[0] = 0x30 + i; Stelle im Arr bleibt erhalten
	SplittByte(sp,InElement );//ohne FlipByte
	memcpy(&szFBF[1],sp,2);
	SplittByte(sp,InState );
	memcpy(&szFBF[3],sp,2);
*/
	//CommTxString(COM1, "\tszFBF UGISBus:");for(i=0;i<6;i++)CommTxChar(COM1, szFBF[i]);//
	//SetByte(&ArrFBFData[i].FBFInProcess, BMZ_Red, OFF);	// LED wird ueber REDBUS gesendet
}



