/*
 *  FILE        : can.c
 *	DATE        : Fri, Nov 16, 2018
 *	DESCRIPTION : CAN BUS
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 * SH201120 Vers. "d" CanSendBuffer() Fehlerbehandlung hinzu, Timer Ruhepolling berichtigt
 * geaender gegenueber Standard: config_r_can_rapi.h: extended_ID_Mode, r_can_api.c: int32_t->uint32_t bit_set
 *
 * ToDo markiert: "SH_TODO"
 * Ereignisse abfragen: nicht jedesmal komplett mit Texten sondern erst nur vergl ob ich schon alles weiss
 *
 * FBF-Funktionen noch rudimentaer in tastenfunktionen.c und hie LEDs schalten... nicht RedBus-kompatibel! SH210105
 * SH210615 FBF-Funktionen nur ueber Arr
 * SH221213 LED_FBF_TASTAKA->LED_FBF_KeyAkustik
 *          R_BSP_InterruptsDisable() und R_BSP_InterruptsEnable()  muss raus!
 *          ResetWatchdog() muss raus! darf nicht so lange dauern!
 * SH230712 TEST Vers. "z" Drahteingang: sobald Text angefordert wird mact BMZ RESET
 * SH230808 Absprache Herr Netzer: Drahteingang MGr(Bereich)+=100 da es Funkmelder 1/1 gibt und Drahteingang mit Unter auch 1/1(Bereich/Melder)
 * SH230815 Nun auch bei Funkmeldern RESET bei Textabfrage(SN312AD) -> Drahteingang immer fester Text und Funkmelder in Syscon Text deaktivierbar
 * SH231110 Version"c": FW auszulesen -> bei SN312AD(Version 4.xxx) keine Texte abfragen
 * SH231215 >Version "d" nicht mehr aus Timer-Interrupt senden.
 * SH240109 bei Melderstoerung "1/2 Batterie leer" kommen nur Hiroglyphen an SN301AD Wiso??? (Melderstörung weil entfernt=OK
 * SH240116 Melder 3stellig hinzu: Format5_2() in utils ueberarbeitet
 * SH240424 Umgebaut: textteile nacheinander anfordern sonst SN312AD = RESET(war gleichzeitig üueber MBX20...23)
 * 					Wenn Msg schon erstellt nicht nochmal erstellen - wiederinbetriebnahme, Fehlerbeseitigung: wenn Msg nicht mehr in Ereignisspeicher: loeschen
 * 					Texte Anfordern(parameter-Textnummer korrigiert
 * 					Bei SN312AD noch keine Texte bei Drahteingang anfordern! sonst RESET!!
 * SH240502 Version "e" nur editTexte anfordern - fixe Texte siehe Daitem.h(nun mit Umlauten); Uhr von BMZ aktiv war invers
 * SH240729 Trace2 eingebaut, CanWriteSendBuffer() gabs doppelt
 * SH241017 SIT: SummerAb>2sec = Akustik stumm; Hoch+Runter>5sec = BMZ ruecksetzen
 * SH251219-260319 Vers. "f" Alarmierung ueber UGIS verteilen und an andere BMZ an CAN senden-> alle werden alarmiert
 * SH260324 Sirenenstatus im UGIS verteilen(an allen als Relais8 auskoppeln-> verdrahtet auf Eingang) Herr Netzer gewünscht
 * 					cModus/MsgUpdate() zu bestehender Meldung nur aendern wenn neuer Status hoehere Prio! (HM in Feuer -> Tür oeffnen=Stoerung)
 * SH261015 Wenn Meldung suchen: nach Msg inkl. Offset suchen
 * SH261209 Sammelstoe/-absch/Sabo... mit BMZ-Nummer falls Slave
 * SH261210 Bugfix: Netzstoerung kam nicht
 */

/*TODO:
 * Trace2RX()/Trace2TX() in r_can_api.c einbauen?
 * CanWriteSendBuffer() und CanWriteSendBuffer8Bytes() vereinen? -> darin sofort: CanSendBuffer()
 * BWA: LEDs und Tasten FBF die es nicht gibt immer ausschalten - suche nach: "//TODO"
*/

/*to know
 * Alarmzähler senden/empfangen: 0D 00...
 * ext. AL bei Feuer: 04 14...
 * Zentralensirene Alarmsignalisierung: 04 60...
 * Alle FISIR eines Bereichs ansteuern: 10 18...; 10 22...
 * MsgAnz_AL: auch von anderen; EndeAlarm->msgSource: bleibt, auch wenn Feuer geloescht!
 * LED64: müssen beide(or+gn) blinken:
 *  	LED_DIAG_CAN_GN = etwas gesendet
 *  	LED_DIAG_CAN_GE = etwas empfangen
 *
*/

/* SH251028
 * Besprochen Herr Netzer:
 * haben Projekt mehrere BWZ aber koennen nicht vernetzen und CAN via LWL = kein Relaiskontakt...
 * -> wenn an einer BMZ Sirenen an gehen sollen an allen BWZ an gehen: als LED_Alarmierung versenden
 * -> wenn Sirenen an einer Zentrale stumm geschaltet werden soll an allen Zentralen stumm werden: als LED_Alarmierung versenden.(Bereiche einzeln in versch Mailboxen)
 * -> CAN-Befehl verzoegert senden(UGIS-Adr in sec) sonst stoeren sich Funk-Podcast falls mehreren BMZ gleichzeitig (SH251201
 *
 * Neu:
 * Status Sirenen zyklisch(SendFlag&ALERTSTATE) von BMZ abfragen: wenn geaendert als LED_Alarmierung versenden
 */
//nur allgemein "Abschaltungen Vorhanden" -> nicht genau Gr/Adr
#include "init.h"
#ifdef BMZ_Daitem

//allgemein:
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


//device_hw
#include "hardware.h"
#include "seriell.h"
#include "UGISbus.h"

//shared
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "moduldata.h"
#include "meldungen.h"
#include "control.h"
#include "syscon.h"
#include "timeUTC.h"
#include "anzeige.h"
#include "strings.h"
#include "frontend.h"//StateAlerting


//Anpassung
#include "BMZ_Interface.h"
#include "BMZ_Daitem.h"
#include <r_can_api.h>
#include <config_r_can_rapi.h>
#include "watchdog.h"
#include "init.h" //MZ210406
#include "rtc.h" //MZ210507
#include "fbf.h" //MZ210519


//*CnaPollTimer nix senden! -> processBMZ()
//*in Timerr


/*Mailboxen: eigentlich lt. CAN jedes Ereignis eigene(z.B. immer aktueller Zustand eines Sensors drin)
CAN MBX_0
CAN MBX_1			Send 		Poll Frame/FW abfragen
CAN MBX_2			Receive ID 108		x 1..8
CAN MBX_3			Receive	ID  08		x	1..8	=> FIFO zu implementieren!
CAN MBX_4			Send		Bereiche lesen / schreiben EEPROM
CAN MBX_5			Send 		Ereignis Frame 1
CAN MBX_6			Send 		Ereignis Frame 2
CAN MBX_7			Send 		Ereignis Frame 1	next
CAN MBX_8			Send 		Ereignis Frame 2	next
CAN MBX_9			Send		Sirenen abfragen
CAN MBX_10		Send		Akustik AB/AN wo AL ist
CAN MBX_11		Send		Reset Alarm
CAN MBX_12		Send 		Reset sonstiges, Test signalgeber Ber1
CAN MBX_13		Send		Test signalgeber Ber2
CAN MBX_14		Send		Test signalgeber Ber3
CAN MBX_15		Send		Test signalgeber Ber4
CAN MBX_16		Send		Test signalgeber Ber5
CAN MBX_17		Send		Test signalgeber Ber6
CAN MBX_18		Send 		Textnummer abfragen fuer Meldernummer XY
CAN MBX_19		Send		Test signalgeber Ber7
CAN MBX_20		Send 		Signalgeber Bereich 8
CAN MBX_21		Send 		Text Teil1 anfordern
CAN MBX_22		Send		Text Teil2 anfordern
CAN MBX_23		Send 		Text Teil3 anfordern
=> FIFO zu implementieren!

typedef struct
{
    uint32_t id;
    uint8_t dlc;//=len 1...8
    uint8_t data[8];
} can_frame_t;//r_can_api
 */

//#define can_debug ConDebug												// oder 1 fuer on
//#define IfDebug if(can_debug)

#define MAX_CHANNELS 1  													// FAT6
#define CanSendId	0x06														//FAT Adresse spaeter Syscon MZ210507
#define CanReceiveId 0x106												//Empfangsadresse FAT-Adresse+0x100 MZ210507
#define MELDEROFFSET 0x0065
#define TIMEUPDATETIME 4000//8h=32000*0,9sec | 4000*0,9sec=1h mal der Polltimer
//defines der Bits SendFlag:
#define POLL 0x01
#define UHRSYNC 0x02
#define ALERTSTATE 0x04

typedef enum {
	MAXBUF 		= 12,
	MAXEVENT 	= 100,
	OLD				= 20,
	NEW				= 21
} max_t;


typedef struct
{
	uint8_t process;
	uint8_t mbx;
	uint8_t data[8];
} can_send_t;

typedef struct
{
	uint8_t Nr;							//Ereignisnummer
	unsigned char cModus;
	char szGruppe[12];
	char szMelder[4];
	char szText1[21];
	char szText2[21];
} eventFieldNew_t;

typedef struct
{
	uint8_t Nr;						//Ereignisnummer
	unsigned char cModus;
	char szGruppe[12];
	char szMelder[4];
} eventFieldOld_t;

union CMD_union																		//ersten 2Byte=CMD aus Datagramm
{
	uint16_t CMD_w;
	uint8_t  CMD_b[2];
}CMD;

//Variablen
uint8_t textParameter = 0;												//Parameter: Meldertext lesen: 0=Benutzerdef.Text(16Byte) | 1=fester Text(16Byte) | 2= Ereignistext(22Byte)
uint8_t OffsetDrahteingang=false;//bei Drahteingang Offset addieren da z.B. Drahteingang3 != Funkmelder 3
com_t COM_BMZ=COM_CAN;//= 0xFF;//SH230112 ist CAN
static uint32_t		error_bus_status;
static uint32_t   error_bus_status_prev;
uint8_t m_Timer_CANPoll;
uint8_t m_Timer_CanDiagLed;
uint8_t SendFlag=0;//SH231214 was zu senden. Bits siehe defines
uint16_t CounterTimeUpdate = 0;//32000 -> short
static uint8_t CANStartCount=0; //Poll-Zähler nach start(nach 3. FW abfragen)
char BmzFwVersion[10]={0,0,0,0,0,0,0,0,0,0};//SH231110 noch lokal TODO global//Daitem: 6stellig = "System" (SN301="3.0062" ASCII)
uint8_t MyRxData[8];
uint8_t MyTxData[8];
uint8_t PollCount=4;//SH240208 gleich nach Init() Poll senden																//Zaehler sekunden Poll ausloesen
uint16_t CANPOLL_TIME_READ = 0; 									//Zaehler sekunden Poll ausloesen
//uint8_t batterie_stoerung = 0;  //MZ211001 Schwache Batterie ist ein speziale Stoerung in Daitem. die Stoerung liegt in Byte[4] nicht Byte[3]
uint8_t CanFirstStart = true;
uint8_t EreignisNummer=1;													//Zaehler in Ereignisspeicher der BMZ -> intern "hv"
uint16_t StMa=0;																	//Zaehler ProcessBMZ() -> alle 600 pruefen ob eetwas zu senden
uint8_t m_Timer_BMZ;
static uint8_t TimeOutTick;//Leitungsstoerung BMZ alle 1sec +++
struct MELDUNG CANMsg, CANDel;
//static unsigned char TRACEold=false;//SH240729 Trace2 eingebaut
static uint8_t TimeTickSendSounder=0;//SH251219 Sounder an anderen BMZ zeitversetzt schalten
static uint8_t Flag_IgnoreOwnCommand=0;//nicht eigene LED-Empfang nochmal auswerten(H-Bis=Flag, Low-Bits=akt.PollCount) SH251216
static uint8_t RxSirenenStatus=0;//aktueller Sirenenstatus von BMZ empfangen

can_frame_t my_rx_frame;													//Empfangsbuffer(id, dlc, data[8]
can_send_t CanSB[MAXBUF];													//Array Daten zu sendenden
eventFieldOld_t EventTable_old[MAXEVENT];//ohne Text
eventFieldNew_t EventTable_new[MAXEVENT];//mit Meldertext

//Prototypen
uint32_t SendPollCan(void);//SH231214 return: sendefehler																				1407
uint32_t UhrZeitVonBmz(void);//Uhr mit BMZ sync in beide Richtungen; Return: Sendefehler SH231214
//uint32_t UhrZeitAnBmz(void);//Uhrzeit an BMZ senden(wenn eben gerade durch SysconPro upgedatet) Return: Sendefehler SH231214
void OnTimer_CANPoll(void);//SendFlag sezen: Poll senden oder Uhrsync -> in ProcessBMZ() gesendet
void CanTrafficRX(void);//RX-DebugLED schalten
void CanTrafficTX(void);//TX-DebugLED schalten
void CheckCanBus(void);//ERROR-Flag in r_can_api gesetzt?
void OnTimerBMZ(void);//Leitungsstoerung setzen
void ProcessFBF_Daitem(void); //MZ210525
void CanWriteSendBuffer(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t p4, uint8_t p5, uint8_t mbx);//5Bytes in CanSB[]
void CanWriteSendBuffer8Bytes(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t p4, uint8_t p5, uint8_t p6, uint8_t p7, uint8_t mbx);//8Bytes in CanSB[]
uint32_t CanSendBuffer(void);//CanSB[] durchsuchen if(.process==true) senden im CAN eigentlich nur in ProcessBMZ() aufrufen: TODO
void CanReceiveId0001(void);//Daten aus MBX3 auswerten(keine Pollantwort)
void CanReceiveId0101(void);//Daten aus MBX2 auswerten(Pollantwort)
bool IstTelFuerFat_can(void);
bool IstTelFuerFat_system(void);
//void FillText1(void);
void MeldungToOs(void);
void CopyTable(void);																	//gesamte EventTable_neu -> _old
void CheckTable(void);																//EventTable_old: alle Msg loeschen
void ResetTable(max_t table);													//EventTable_new/_old leeren
uint8_t EventTableNewDurchsuchen(eventFieldOld_t SuchTab);
uint8_t EventTableOldDurchsuchen(eventFieldOld_t SuchTab);
void MeldungToOsSystem(void);
void SetSammelAbschaltung(uint8_t Zustand);
void SetSammelSabotage(uint8_t Zustand);
void SetSammelStoerung(uint8_t Zustand);
void SendSwitchSounder(void);//SH251219 ausgelagert: send an BMZ Sounder aktivieren/deaktivieren
void Byte2Ascii(uint8_t b);
void Word2Ascii( uint16_t w);
uint8_t h2a(uint8_t b);
//extern void onFBF_15Min_FehlerLoeschenAusBMZ(void);
extern void OffsetAddieren(MELDUNG_T *MyMsg);			// Offset wird auf die szGruppe addiert in meldungen.c





#pragma section DeviceInfo
// 16 Byte Protokoll Informationen
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="DAIT ";		// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="D24H ";		// 9..13  ID Zentrale
const unsigned char devVer[1]  ="f";			  // SH251027...251219 test sirenen an/aus
//const unsigned char devVer[1]  ="z";			  //test Akku/Netzstoerung
const uint8_t LicenceBmzBit = 1;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung

#pragma section


//*****Timer*************
void OnTimerBMZ(void)																																// Timer jede Sekunde
{
	//BMZ_TimeTick++; ungenutzt

	if (TimeOutTick < 30)//Leitungsstoerung BMZ
		TimeOutTick++;

	if( (TimeOutTick > 25) )//&& ((GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ)==0) )							//Leitungsstoerung nach 20sec  SH230202 nur einmalig
		LeitungsstoerungOn();
	else if( (TimeOutTick < 3) )//&& (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ) )
		LeitungsstoerungOff();

	//SetIfStat(&IFStatus,ERR_BMZ, ON);					// Stoerung BMZ Interface

	//Sounder an anderen Zentralen aktivieren Zeitversetzt SH251219
	if( TimeTickSendSounder)//&&(false == optUGISBusActive) // Kein UGIS Bus Betrieb: sofort
	{
		TimeTickSendSounder++;//senden dann in ProcessBMZ()
		//CommTxString(COM1, "\nTick");//
	}
}



void OnTimer_CANPoll(void)//alle 900ms
{
	//Poll alle ca. 4,5sec (soll <8sec!)
	static uint8_t RequestCount=0;//anzahl polls fuer zykische Sonderanfragen nach Start(FW-Version...)
	//uint32_t err_can_broadcast = R_CAN_OK;//check the error of can bus

	if(PollCount==0)//gerade eben Poll gesendet
		if(RequestCount<255)RequestCount++;//Sonderanfragen(Zeitsync...) alle xxPolls

	PollCount++;//900ms
	CounterTimeUpdate++;
	//CommTxString(COM1, "\tCount:");CommTxChar(COM1, CounterTimeUpdate);//
	if(PollCount==4)
		SendFlag |= ALERTSTATE;//Status Sirenen abfragen
	if(PollCount > 4)//alle 4x900ms=3,6sec
		SendFlag |= POLL;//SendPoll() über SendFlag
	else if(CounterTimeUpdate > TIMEUPDATETIME)// 1Stunden 3200*900ms=2880s=48min
		SendFlag |= UHRSYNC;//UhrZeitSync() über SendFlag

//Flag in ProcessBMZ auswerten
}

//*****INIT**************
void InitBMZInfo(void)//szBMZTyp nicht szAnpassung!
{
	char szTemp[4];

	//CommTxString(COM1, "\tInitBmzInfo:");//
	//if(deviceConfig->cDevIf & 0x01)//SH230710 korr alt
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{
		strcpy(szBMZTyp,"DAITEM CAN-Adr: ");
		itoa( deviceConfig->cBmzAdr,szTemp,10);//SH220627
		strcat(szBMZTyp,szTemp);//und Adresse SH230301
	}
	else
	{
		strcpy(szBMZTyp,"DAITEM RedBus Adr:");
		itoa( deviceConfig->cUGISAdr,szTemp,10);//SH220627
		strcat(szBMZTyp,szTemp);//und Adresse SH230301
	}
}
//***************************************************
//Funktion:	Init BMZ()
//			Init CAN-SCI, Timer
//In:	/
//Out:/
//***************************************************
void InitBMZ(void)
{
	uint32_t err_can;
	uint8_t i;
	//Init Buffer...
	for(i=0;i<MAXBUF;i++)//max.12
		memset(&CanSB[i],0,sizeof(can_send_t));
	ResetTable(OLD);ResetTable(NEW);//SH210105

	//Init/Start Timer
	TimeOutTick = 0;//Leitungsstoerung BMZ
	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ);												//Leitungsstoerung BMZ
	m_Timer_CANPoll = SetTimer(900, OnTimer_CANPoll);						//4 Sekunden Polltimer)
	TimeTickSendSounder=0;

	err_can = R_CAN_OK;
	for(i=0;i<4;i++)//maximal 4x
	{
	//Init CAN-Bus
		err_can |= R_CAN_Create(CAN_CH_0);
	  err_can |= R_CAN_PortSet(CAN_CH_0, ENABLE);


    err_can |= R_CAN_Control(CAN_CH_0, HALT_CANMODE);                                                                                                        //CAN-Modus vorerst HALT-Mode=connected aber stop Kommunikation
    //err_can = R_CAN_RxSetXid(CAN_CH_0, MBX_2, CanReceiveId, DATA_FRAME);                     // receice MBX ID108
	  err_can |= R_CAN_RxSetXid(CAN_CH_0, MBX_2, 0x100 + deviceConfig->cBmzAdr, DATA_FRAME);       //MZ210507 take the date fron syscon
	  //err_can = R_CAN_RxSetXid(CAN_CH_0, MBX_3, CanSendId, DATA_FRAME);                         // receice MBX ID08
	  err_can |= R_CAN_RxSetXid(CAN_CH_0, MBX_3, deviceConfig->cBmzAdr, DATA_FRAME);             // receice //MZ210507 take the date fron syscon
	  err_can |= R_CAN_Control(CAN_CH_0, OPERATE_CANMODE);

	  //CAN-Modus Fehler?
	  if (err_can != R_CAN_OK) break;
	  	delay_ms(2);//5ms pause dann nochmal probiern
	}
	//TODO Fehlerbehandlung Init

	//Init Variablen
	CANStartCount=1; //einmalig anstatt 3.Poll FW abfragen
	SendFlag=0;
	CounterTimeUpdate = TIMEUPDATETIME-333;//erstes Uhrzeitupdate in 5min
	InitMsg(&CANMsg);//memset(&CANMsg,0,sizeof(struct MELDUNG));
	InitMsg(&CANDel);//memset(&CANDel,0,sizeof(struct MELDUNG));

	InitBMZInfo();//Name in szBMZTyp[]
	//TRACEold=false;
}





//***************************************************
//Funktion:	ProcessBMZ()
//			in Main zyklisch aufgerufen. Abfrage Mailboxen CAN
//In:	/
//Out:/
//Return value:   R_CAN_OK            There is a message waiting.
//R_CAN_NOT_OK        No message waiting.
//R_CAN_RXPOLL_TMO    Message pending but timed out.
//R_CAN_SW_BAD_MBX    Bad mailbox number.
//R_CAN_BAD_CH_NR     The channel number does not exist.
//***************************************************
void ProcessBMZ(void)
{
	//CanSendBuffer();																		//etwas zu senden? -> alle 600 durchlaeufe in TX-buffer
	//beide Mailboxen in my_rx_frame aber versch. Handling: CanReceiveId0001() bzw. ...0101()
	//ID 08: alles andere
	uint32_t err_can_broadcast = R_CAN_OK;//check the error of can bus
	static zus_t StateAlertingOld=tBLINK;//vorerst ungueltig=anders => StateAlerting als LED empfangen in frontend.c
	static uint8_t RxSirenenStatusOld=0xFF;
	static uint8_t tmp_AlStatOld=0, tmp_MsgAnzOld=0, tmp_SirStatOld=0;//nur dass Debugausgabe einmalig

	//Trace CAN SH240729
	// if ((traceLevel & TraceBMZ)==0)
		// TRACEold=false;//Trace beendet

	//Etwas zu senden SH231214 aus Timer raus
	if( (SendFlag & ALERTSTATE) && sysconpro_config.AlarmierungSenden() )//Sirenenstatus abfragen
	{
		//CommTxString(COM1, "\nDait UEab =Sir abfrag");// Sirenen abfragen
		CanWriteSendBuffer(0x01, 0x3D, 0xff, 0x00, 0x00, 0x00, MBX_9);										// Sirenen abfragen
		CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
		SendFlag &= ~ALERTSTATE;
	}
	else if(SendFlag & POLL)
	{
		err_can_broadcast =SendPollCan();
		SendFlag &= ~POLL;
	}
	else if(SendFlag & UHRSYNC)
	{
/*### war raus?!
		if (NewTimeFromSyscon && CANPOLL_TIME_READ != 1)//Uhr durch Syscon/PC gesetzt && nict eben grad von BMZ abgefragt: meine Zeit an BMZ senden
			err_can_broadcast =UhrZeitAnBmz();
		else
*/
			err_can_broadcast =UhrZeitVonBmz();//Uhrzeit von BMZ anfordern
		SendFlag &= ~UHRSYNC;
		//CommTxString(COM1, "\t Zeit anzufordern");//
		CounterTimeUpdate = 0;//gesenet. Wenn Syscon wieder updatet in syscon.c =1
	}

	//Sendefehler
	if(err_can_broadcast)
		err_can_broadcast=0;//TODO Fehlerbehandlung

	//Mailboxen abfragen
	if(!R_CAN_RxPoll(CAN_CH_0, MBX_3))									// ID 08 //CAN0, Mailbox3 abfragen r_can_api.c = Datenmeldung von BMZ
	{
		TimeOutTick = 0;//Leitungsstoerung BMZ
		//R_BSP_InterruptsDisable(); //MZ210226, Read the data from Can bus safely, all interrupt is closed.
		R_CAN_RxRead(CAN_CH_0, MBX_3, &my_rx_frame);
		//Trace2RX(my_rx_frame.data,8);//SH240729 noch in hex
		CanReceiveId0001();
		CanTrafficRX();//toggle LED_DIAG2/CAN_Diag
	}
	//ID 108: 01 04... allg.Zust BMZ
	if(!R_CAN_RxPoll(CAN_CH_0, MBX_2))									// ID 108	//CAN0, MAilbox2 abfragen r_can_api.c = Pollantwort von BMZ
	{
		TimeOutTick = 0;//Leitungsstoerung BMZ
		R_CAN_RxRead(CAN_CH_0, MBX_2, &my_rx_frame);			// Frame 0x0101
		//Trace2RX(my_rx_frame.data,8);//SH240729 noch in hex
		CanReceiveId0101();
		CanTrafficRX();//toggle LED_DIAG2/CAN_Diag
	}

	CheckCanBus();																			//ERROR-Flag in r_can_api gesetzt? -> Debugmeldung

	ProcessFBF_Daitem(); //Taste an BMZ

	if(sysconpro_config.AlarmierungSenden())//nicht in SysconPro aktiviert: weiteres nicht auswerten
	{
		//mein Sirenenstatus geaendert?
		if( RxSirenenStatus != RxSirenenStatusOld)//Sirenenstatus geaendert bei letzten Abfrage
		{
			/*Status Innensirene:
			 * 0=aus,
			 * 0x80=ein,
			 * 0x81=ein -> versenden als LED_Alarmierung im UGIS(andere BMZ auch Sirenen an schalten)
			*/
			if((tmp_SirStatOld!=RxSirenenStatus) || (StateAlerting != tmp_AlStatOld) || (tmp_MsgAnzOld != MsgAnz_AL) )//SH260324 nur einmalig
				printDbgLevelFormat(DebugBmzIfInfo, "\n§ SirStat NEU erk.: %x, Alarmier:%x (AnzAL: %x, Ptr:%x)", RxSirenenStatus, StateAlerting, MsgAnz_AL, (EndeAlarm==NULL)? 0:1);
			tmp_SirStatOld=RxSirenenStatus;	tmp_AlStatOld=StateAlerting;	tmp_MsgAnzOld=MsgAnz_AL;
			//CommTxString(COM1, "\nNeu eigner Sirenenstatus:");CommTxChar(COM1,RxSirenenStatus );CommTxChar(COM1,RxSirenenStatusOld );//

			if( (RxSirenenStatus) && (StateAlerting==tLED_OFF)  )//nun meine BMZ Sirenen=an
			{
				if(  MsgAnz_AL && (EndeAlarm->msgSource == cMyAdr))//ist mein Alarm: Systemweit einschalten
				{
					printDbgLevelFormat(DebugBmzIfInfo, " Eigenanlarm ->SirON an alle");//
					//CommTxString(COM1, "\nNeu eigner Sirenenstatus: ->SirON an alle");// 2=eigenes Feuer
					FBFLed2Arr(LED_Alarmierung, tLED_ON);//Alle sirenen einschalten FBF-C led Alarmierung ein an alle (eigene bereits von BMZ an)
					Flag_IgnoreOwnCommand=0x10; Flag_IgnoreOwnCommand |= PollCount;//nicht eigene LED-Empfang nochmal auswerten
					ReStartTimer(m_Timer_CANPoll);//dass mind. 900ms
					//StateAlerting=tLED_ON; erst bei Empfang LED
					RxSirenenStatusOld = RxSirenenStatus;//abgearbeitet
				}
				else if(MsgAnz_AL && (EndeAlarm->msgSource != cMyAdr) ){//AL aber nicht von mir)
						RxSirenenStatusOld = RxSirenenStatus;//abgearbeitet
						printDbgLevelFormat(DebugBmzIfInfo, " FremdAL: nix tun");//
				}
				else//(noch) kein AL erkannt
					nop();//warten ob auch gleich AL von mir...
			}
			else if( (RxSirenenStatus==0) && (StateAlerting==tLED_ON) )//Sirenen an dieser Zentrale nun aus aber Systemweit noch an: aus an alle
			{
				//StateAlerting=tLED_OFF; erst  bei Empfang LED
				//CommTxString(COM1, "\nNeu eigner Sirenenstatus: ->SirOFF an alle");//
				printDbgLevelFormat(DebugBmzIfInfo, " ->SirOFF an alle");//
				FBFLed2Arr(LED_Alarmierung, tLED_OFF);//Alle sirenen ausschalten: FBF-C led Alarmierung aus an alle

				//auch an eigen schicken: Eingang"Sirenen aus" schaltet nicht Zentralensirene aus TEST aus! -> nicht ignore!
				//Flag_IgnoreOwnCommand=0x10; Flag_IgnoreOwnCommand |= PollCount;//nicht eigene LED-Empfang nochmal auswerten
				//ReStartTimer(m_Timer_CANPoll);//dass mind. 900ms
				RxSirenenStatusOld = RxSirenenStatus;
			}

			else if( (RxSirenenStatus==0) && (StateAlerting==tLED_OFF) ){
				RxSirenenStatusOld=RxSirenenStatus;//alles ruhig=OK(nach RESET?!)
				printDbgLevelFormat(DebugBmzIfInfo, " alles ruhig");//
			}
			else if( (RxSirenenStatus) && (StateAlerting==tLED_ON) ){//Alarmierung laeuft=OK(nach RESET?!)
				printDbgLevelFormat(DebugBmzIfInfo, " Sir. laeuft");//
				RxSirenenStatusOld=RxSirenenStatus;
			}

			//else if( (RxSirenenStatus==0x01) && (RxSirenenStatusOld==0) ){RxSirenenStatusOld=RxSirenenStatus;}//Alarmierung empfangen von anderen=OK
			else if( (RxSirenenStatus) && (RxSirenenStatusOld==0) ){//Alarmierung empfangen von anderen=OK
				RxSirenenStatusOld=RxSirenenStatus;
				printDbgLevelFormat(DebugBmzIfInfo, " SirON von ext.");//
				//eigene Sirenen wurden eingeschaltet weil Alerting(als LED) empfangen
			}
			else
			{
				//printDbgLevelFormat(DebugBmzIfInfo, " nix tun:  StatOld: %x, Alerting:%x, ", RxSirenenStatusOld, StateAlerting);//
				//CommTxString(COM1, " nix (ist,RX):");CommTxChar(COM1,StateAlerting );CommTxChar(COM1,RxSirenenStatus );Achtung: auch zyklisch bis Alarm angezeigt!
				/*else: nix tun
				 * Sirenenstatus an aber (noch) kein Alarm: warten dass auch Alarm da(noch nicht: old=aktuell!)
				 * sirenen ein aber kein AL: ist nicht mein Feuer: Befehl nicht weiter senden: warten bis auch AL hab(falls erst LED und dann AL -> noch nicht RxSirenenStatus=MyRxData[2];
				 * alarm aber keine Sirene: wurden deaktiviert oder Sirene noch(!) nicht an:
				 *
				 * 01 = wenn Alarmierung empfangen = in TESTm (Feuer an anderen BMZ)
				 * 02 = Feuer Rückgesetzt -> wieder in Alarm(eigen)
				 */
			}
		}

		//Alarmierung empfangen als LED: senden ueber CAN
		if(StateAlerting != StateAlertingOld)//SH251219 Systemnweiten Alarmierungen Status geaendert(als LED empfangen)
		{
			//wird dann nur wirklich gesendet wenn in SysconPro aktiviert
			printDbgLevelFormat(DebugBmzIfInfo, "\n§ StateAlerting aus LED empf: %u", StateAlerting);
			if(Flag_IgnoreOwnCommand)
			{
				printDbgLevel(DebugBmzIfInfo, " ignorieren", "(Eigenstatus)");
				//CommTxString(COM1, " ignore");//
				Flag_IgnoreOwnCommand=0;
			}
			else if( false == optUGISBusActive)// Kein UGIS Bus Betrieb: sofort
			{
				printDbgLevel(DebugBmzIfInfo, " send:", "sofort an CAN");
				SendSwitchSounder();//alt: sofort
			}
			else//UGIS-Betrieb: senden erst nach UGIS-Adr. in sec -> OnTimerBmz
			{
				printDbgLevelFormat(DebugBmzIfInfo, " send:verzoegert an CAN %uSekunden", deviceConfig->cUGISAdr);
				TimeTickSendSounder=1;//weiter gezaehlt in OnTimerBMZ alle 1sec -> nach UGIS-Adr. in sec: an CAN senden
			}
			StateAlertingOld=StateAlerting;//abgearbeitet
		}

		//TODO: BWA: LED-Arr durchsuchen: alle LEDs die es nicht gibt: immer ausschalten

		//senden aber nicht im Timer
		if( (TimeTickSendSounder>=(deviceConfig->cUGISAdr+1)) && (optUGISBusActive) )//Sounder von anderen BMZ versetzt in CAN senden: UGIS-Adr in sec
		{
			TimeTickSendSounder=0;
			SendSwitchSounder();
		}

		//nach next Poll verflogen
		if( Flag_IgnoreOwnCommand && (PollCount > (Flag_IgnoreOwnCommand & 0x0F)))//nur low-Bits
		{
			Flag_IgnoreOwnCommand=false;//nicht eigene LED-Empfang nochmal auswerten (egal was Empfang)
			printDbgLevel(DebugBmzIfInfo, "\n§    ignorieren:", "(verflogen)");
		}
	}//nur wenn in SysconPro aktiviert dass Sirenen zu senden

}

//***************************************************
//Funktion:	CanReceiveId0001()
//			Daten aus MBX_3: ID08 Daten von BMZ(keine Pollantwort)
//In:
//Out:
//***************************************************
void CanReceiveId0001(void)//aus MBX_3 ID=08
{
	uint8_t i;
	uint8_t hv;								//case 0b02
	char szZahl[4];								//case 0b02
	static uint16_t cTextNr=0;			//Textnummer merken
	static uint8_t cTextPart=0;
	//static uint8_t RxSirenenStatusOld=0xFF;//nur zum test hier -> in ProcessBMZ
	uint32_t err_can = R_CAN_OK;   //MZ210310
	tmUnix_t uxTimestamp;
	char szText[40];//3mal so gross wie RX-String
	char cZeichen[3]={0,0,0};

	Word2Ascii(my_rx_frame.id);
	for(i=0;i<8;i++)
		Byte2Ascii(my_rx_frame.data[i]);

	memcpy(MyRxData, my_rx_frame.data, sizeof(MyRxData));															//my_rx_frame Data -> MyRxData
	memcpy(CMD.CMD_b, my_rx_frame.data,2);																						//ersten 2Byte = CMD
	//=>union: CMD.CMD_w

	//CommTxString(COM1, "\tCanReceiveID0001 CAN_w:");CommTxChar(COM1, CMD.CMD_b[0]);CommTxChar(COM1, CMD.CMD_b[1]);//
	//Auswertung [0]+[1]
	switch(CMD.CMD_w)
	{

	case 0x013E://CommTxString(COM1, "\n             State: Sir,Aler,Anz,Src,MyAdr:"); //
							//CommTxChar(COM1,MyRxData[2] );CommTxChar(COM1,StateAlerting);CommTxChar(COM1,MsgAnz_AL );CommTxChar(COM1,EndeAlarm->msgSource );CommTxChar(COM1,cMyAdr);//
							//Status Innensirene: 0=aus, 0x80=ein, 0x81=ein , 0x01=in Testbetrieb(von anderen) -> versenden als LED_Alarmierung im UGIS(andere BMZ auch Sirenen an schalten)
							if(RxSirenenStatus != MyRxData[2]) 	printDbgLevelFormat(DebugBmzIfInfo, "\n§  NEUER SirStat empfangen: %x", MyRxData[2]);
				 	 	 	//else printDbgLevelFormat(DebugBmzIfInfo, "\n§                                        Empf.akt.SirStat: %x", RxSirenenStatus);
							RxSirenenStatus=MyRxData[2];//pruefen ob geaendert: ProcessBMZ()//immer: auch wenn bei mir Alarmierung beendet wurde! SH260324
							break;

	//Uhrzeit
	case 0x0403:
							current_time.tm_mday = MyRxData[2] / 16 * 10 + MyRxData[2] % 16;
							current_time.tm_mon  = MyRxData[3] / 16 * 10 + MyRxData[3] % 16 - 1;
							current_time.tm_year = MyRxData[4] / 16 * 10 + MyRxData[4] % 16 + 100;
							current_time.tm_hour = MyRxData[5] / 16 * 10 + MyRxData[5] % 16;
							current_time.tm_min  = MyRxData[6] / 16 * 10 + MyRxData[5] % 16;
							current_time.tm_sec  = MyRxData[7] / 16 * 10 + MyRxData[5] % 16;

							//Alte Art Zeit einstellen:
							//Time2Str(&current_time, szRtcTime);//sTime); SH221213 nun szRtcTime
							//CommTxString(COM1, "\t Uhrzeit empfangen:");for(i=2;i<8;i++)CommTxChar(COM1, MyRxData[i]);//
							//R_RTC_Control(RTC_CMD_SET_CURRENT_TIME, &current_time);

							//Neu Zeit einstellen:Zeit nur setzen, wenn durch Syscon gewaehlt.
							uxTimestamp = GetUxTimeFromDt(&current_time);
							SetTimeFromBMZ(uxTimestamp);
							break;

	case 0x0c09:																																							//fertig mit Daten aendern // Bereiche wurden geschrieben
		//Poll senden
							break;
	case 0x0c02:																																							//BMZ an Bedienteil Teilnehmernummer senden S.56
							//if(MyRxData[2]==CanSendId)
							if(MyRxData[2] == deviceConfig->cBmzAdr)	//MZ210507
							{
								if(MyRxData[5] != 0xfe)
								{
									//CanWriteSendBuffer(0x0c, 0x03, CanSendId, MyRxData[3], MyRxData[4], 0xfe, MBX_4);	// und schreiben
									CanWriteSendBuffer(0x0c, 0x03, deviceConfig->cBmzAdr, MyRxData[3], MyRxData[4], 0xfe, MBX_4);	// und schreiben MZ210507
									CanSendBuffer();	//MZ210226, send here the data by can bus
								}
								//else: Poll senden = erster Start
							}
							break;
	//case 0x71XX: abh. von Textnummer -> in default als if()
	case 0x0805: //MGr von Funkmelder -> Textopt.0 anfordern
							if(MyRxData[7]>0x64)
							{
								//editierbare Texte 101...250
								cTextNr=(uint16_t)MyRxData[7]-MELDEROFFSET;//Offset bei editierbaren Texten: 0x65
								textParameter = 0; //"MANDMELDER MITTE ROT" ab Paket0
							}
							else
							{
								//feste texte 1...100 z.B. 1="Abstellraum"
								cTextNr=(uint16_t)MyRxData[7];
								textParameter = 1;//0=Benutzerdef.Text(16Byte)"Meldertext 12" | 1=fester Text(16Byte) | 2= Ereignistext(22Byte)  //SH230811 textparameter setzen auch zur Erkennung dass Offset auf MGr
								//textParameter=0 -> Abfrage 0x63=99 -> "Meldertext200"(63+65=0xC8=200)
							}
							OffsetDrahteingang=false;//kein zus. Offset


							//SH240424 Wenn Drahteingang und Text mit Parameter=1 anfordern: SN312AD=RESET
							if(textParameter == 1)//wenn feste Texte(1....100 abgefragt werden sollen macht SN312AD RESET
							{
								//SN312AD Texte nicht anfordern!! -> auch bei alten Zentrale nicht anfordern... //SH240507
								//if( (BmzFwVersion[0]=='4') || (BmzFwVersion[0]==0) || (PlugPlayActiv & 0x02))//SH231110 SN312AD oder noch nicht abgefragt oder Syscon
								//CommTxString(COM1, "\t fix Text->Mem");//
								strcpy(EventTable_new[EreignisNummer].szText2, FesterText[cTextNr] );
								fb20(EventTable_new[EreignisNummer].szText2);
								MeldungToOs();
								EreignisNummer++;
								CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x00, MBX_8);		// naechster Eintrag
								CanSendBuffer();	//MZ210226, send here the data by can bus
								cTextNr=0;
								cTextPart=0;
							}
							else//Text anfordern(P&P-Texte)
							{
								CanWriteSendBuffer(0x70, cTextNr, 0 , textParameter, 0, 0, MBX_20);							// Text anfordern
								err_can = CanSendBuffer();	//MZ210226, send here the data by can bus
								cTextPart=0;
								//MZ210310, the message sends again, wenn meessage doesn't send
								if (err_can != R_CAN_OK)
								{
									//CommTxString(COM1, "\tERROR Textanfrage");//
									for (uint32_t ii = 0; ii < 0x1FFFF; ii++);
									CanWriteSendBuffer(0x70, cTextNr, 0 , textParameter, 0, 0, MBX_20);							// Text anfordern
									CanSendBuffer();	//MZ210226, send here the data by can bus
								}
							}
		break;

	case 0x0902: //MGR von Drahteingang ->Textopt.1 anfordern  - wenig Debug sonst kommen Texte nicht

	 	 	 	 	 	 	if(MyRxData[6]>0x64)
							{
								//editierbare Texte 101...250
								cTextNr=(uint16_t)MyRxData[6]-MELDEROFFSET;//Offset bei editierbaren Texten: 0x65
								textParameter = 0; //"MANDMELDER MITTE ROT" ab Paket0
								//CommTxString(COM1, "\t Mein Drahteingang edit:");CommTxChar(COM1, MyRxData[6]);CommTxChar(COM1, cTextNr);//
								//auch bei SN312AD = OK
							}
							else
							{
								//feste texte 1...100 z.B. 1="Abstellraum"
								cTextNr=(uint16_t)MyRxData[6];
								textParameter = 1;//0=Benutzerdef.Text(16Byte)"Meldertext 12" | 1=fester Text(16Byte) | 2= Ereignistext(22Byte)  //SH230811 textparameter setzen auch zur Erkennung dass Offset auf MGr
								//CommTxString(COM1, "\t Mein Drahteingang fix:");CommTxChar(COM1, cTextNr);//
							}
							OffsetDrahteingang=true;//Offset auf Drahteingang in MeldungToOs()

							//SH240424 Wenn Drahteingang und Text mit Parameter=1 anfordern: SN312AD=RESET
							if(textParameter == 1)//wenn feste Texte(1....100 abgefragt werden sollen macht SN312AD RESET
							{
								//SN312AD Texte nicht anfordern!! -> auch bei alten Zentrale nicht anfordern... //SH240507
								//if( (BmzFwVersion[0]=='4') || (BmzFwVersion[0]==0) || (PlugPlayActiv & 0x02))//SH231110 SN312AD oder noch nicht abgefragt oder Syscon
								//CommTxString(COM1, "\tno Text");//
								strcpy(EventTable_new[EreignisNummer].szText2,FesterText[cTextNr] );
								fb20(EventTable_new[EreignisNummer].szText2);
								MeldungToOs();
								EreignisNummer++;
								CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x00, MBX_8);		// naechster Eintrag
								CanSendBuffer();	//MZ210226, send here the data by can bus
								cTextNr=0;
								cTextPart=0;
							}
							else //Text anfordern (SN301AD und bei SN312AD editierbare Texte=OK)
							{
								CanWriteSendBuffer(0x70, cTextNr, 0 , textParameter, 0, 0, MBX_20);							// Text anfordern
								err_can = CanSendBuffer();	//MZ210226, send here the data by can bus
								cTextPart=0;
								//MZ210310, the message sends again, wenn meessage doesn't send
								if (err_can != R_CAN_OK)
								{
									for (uint32_t ii = 0; ii < 0x1FFFF; ii++);
									//CommTxString(COM1, "\t#3 Text anfordern nio MBX20");//
									CanWriteSendBuffer(0x70, cTextNr, 0 , textParameter, 0, 0, MBX_20);							// Text anfordern 3
									CanSendBuffer();	//MZ210226, send here the data by can bus
								}
								// immer 4Teie(je 5Zeichen) abgerufen: wenn ersten Teil empfangen
							}
		break;

	//0b 02 Ereignisspeicher Eintrag x empfangen
	case 0x0b02:
							//CommTxString(COM1, "\t0b02 Ereignissp:");for(i=0;i<8;i++)CommTxChar(COM1, MyRxData[i]);//
							hv = EreignisNummer;
							itoa(hv, szZahl,10);
							switch(MyRxData[2])
							{
								case	0x81	://leere Uhrzeit???
															break;
								case	0x82	://ENDE: eben war letzter Eintrag
															EreignisNummer=1;
															if(EventTable_old[1].Nr == 0x00) 	// EventTable_old ist leer
																CopyTable();					// new->old
															CheckTable();						// old mit new vergleichen: wenn nicht mehr in new-> Msg loeschen
															CopyTable();						// new-> old
															//CommTxChar(COM1, '\t');//
															break;
								case  0x01	:	//Datum/Zeit
															//Uhr stellen??? -> Uhr stellen bei 0403
															break;
								case	0x02	:	//Teil 2 -> Daten Melderereignis
															/*RxData[3]: ???
															 * Bit0
															 * Bit1
															 * Bit2
															 * Bit3
															 * Bit4
															 * Bit5
															 * Bit6
															 * Bit7 oder==0 Systemereignis
															 */
															//Bit6: MG_Bereich	=> Funkmelder
															if(MyRxData[3] & 0x40)
															{
																if(IstTelFuerFat_can()==false)//eintrag gabs schon SH240426
																{
																	//CommTxString(COM1, "\tMelEintrag gibts schon: Abbruch----");//
																	EreignisNummer++;																															//naechster Eintrag
																	CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x0, MBX_8);				// naechster Eintrag
																	CanSendBuffer();	//MZ210226, send here the data by can bus
																	return;//kein Text abfragen
																}
																//else CommTxString(COM1, "\tMelEintrag erstellen----");//
															}
															//Bi7 oder 0x00: => Systemereignis
															if(MyRxData[3] == 0x80 || MyRxData[3] == 0x00)		// Systemstoerungen
															{
																//CommTxString(COM1, "\tSysEintrag:");//
																if(IstTelFuerFat_system()==false)//Eintrag gabs schon SH240426
																{
																	//CommTxString(COM1, " ->SysEintrag gibts schon: Abbruch----");//
																	EreignisNummer++;																															//naechster Eintrag
																	CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x0, MBX_8);				// naechster Eintrag
																	CanSendBuffer();	//MZ210226, send here the data by can bus
																	return;//kein Text abfragen
																}
																//else CommTxString(COM1, " ->SysEintrag erstellt");//
															}

															switch(EventTable_new[EreignisNummer].cModus)//dieses eben erstellte Ereignis
															{
																case	SET_ALARM	:
																case	SET_VORALARM	:
																case	SET_REVISION	:
																case	SET_STOERUNG	:
																									if ((MyRxData[3] & 0xE0)== 0x60)//"MGR_Bereich" != Bereich1...8 !!!
																									{
																										//Drahteingang BMZ:
																											//CommTxString(COM1, "\t#2 MGr Drahteing 0901 ");// siehe IstTelFuerFat_can() SH230808
																											//CommTxString(COM1, EventTable_new[EreignisNummer].szGruppe);//
																											CanWriteSendBuffer(0x09, 0x01, MyRxData[4], 0, 0, 0, MBX_18);
																									}
																									else
																									{
																											//MZ210406 Funk-Melder anfordern 2
																											//CommTxString(COM1, "\t#2 Funkmelder anfordern 0804");//
																											CanWriteSendBuffer(0x08, 0x04, MyRxData[4], 0, 0, 0, MBX_18);
																									}
																									CanSendBuffer();	//MZ210226, send here the data by can bus
																									break;
																case SET_SYSTEMSTOERUNG :
																									MeldungToOsSystem();
																									EreignisNummer++;																															//naechster Eintrag
																									// CanWriteSendBuffer(0x0b, 0x01, 0x01, EreignisNummer, 0x00, 0x00, MBX_7);		// nur Uhrzeit
																									CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x0, MBX_8);				// naechster Eintrag
																									CanSendBuffer();	//MZ210226, send here the data by can bus
																									break;
																default	:
																									EreignisNummer++;																															//naechster eintrag
																									// CanWriteSendBuffer(0x0b, 0x01, 0x01, EreignisNummer, 0x00, 0x00, MBX_7);		// nur Uhrzeit
																									CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x00, MBX_8);			// sonst naechster Eintrag
																									CanSendBuffer();	//MZ210226, send here the data by can bus
																									break;
															}//cModus
															break;//MyRxData[2]==0x02
								default:
														break;
							}
							break;//0x0b02

	case 0x0102: //FW-Version der BZ empfangen SH231110 angefordert bei 2.Poll
							strncpy(BmzFwVersion, &(char)MyRxData[2],6);
							//CommTxString(COM1, "\tBMZ Version:");for(i=0;i<10;i++)CommTxChar(COM1, BmzFwVersion[i]);//
							break;// 0x0102

	default:
								//CommTxChar(COM1, '\t');CommTxChar(COM1, MyRxData[0]);CommTxChar(COM1, MyRxData[1]);CommTxChar(COM1, cTextNr);
								//MZ210406 die Informationen von Melder Gruppe oder Meldung werden nach Zentral gesendet.
								if(MyRxData[0] == 0x71  && (MyRxData[1]==cTextNr))
								{
									//keine debugausgabe 19200bps sonst kein Text am FAT!
									//CommTxString(COM1, "\tP:");CommTxChar(COM1, textParameter);for(i=2;i<8;i++)CommTxChar(COM1, MyRxData[i]);//

									switch(MyRxData[2])//n. Teil vom Gesamttext
									{
										case 	0		://CommTxString(COM1, "\t# Text0");//
																//bei textParameter==1 im 0.Teil nur quatsch//jeweils 5Zeichen(Ende: mit \0 gefaellt
																if(textParameter!=1)	strncpy(&EventTable_new[EreignisNummer].szText2[0], (char *)&MyRxData[3], 5);
																cTextPart++;
																err_can = R_CAN_OK;
																CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_21);		//SH240419 der reihe nach anfordern - welche MBX??
																err_can = CanSendBuffer();	//MZ210226, send here the data by can bus
																if (err_can != R_CAN_OK)
																{
																	delay_ms(11);//SH240513 bisher for(i=0...1FFFF)
																	//CommTxString(COM1, "\t#E Text0");//
																	CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_21);
																	CanSendBuffer();	//MZ210226, send here the data by can bus
																}
																break;
										case 	1		://CommTxString(COM1, "\t# Text1");//
																//bei textParameter==0 im 0.Teil nur quatsch
																if(textParameter!=1)	strncpy(&EventTable_new[EreignisNummer].szText2[5], (char *)&MyRxData[3], 5);
																else 							strncpy(&EventTable_new[EreignisNummer].szText2[0], (char *)&MyRxData[3], 5);
																cTextPart++;
																CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_22);
																err_can = CanSendBuffer();	//MZ210226, send here the data by can bus
																if (err_can != R_CAN_OK)
																{
																	delay_ms(11);//SH240513 bisher for(i=0...1FFFF)
																	//CommTxString(COM1, "\t#E Text1");//
																	CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_22);
																	CanSendBuffer();	//MZ210226, send here the data by can bus
																}
																break;
										case	2		://CommTxString(COM1, "\t# Text2");//
																//bei textParameter==0 im 0.Teil nur quatsch
																if(textParameter!=1)	strncpy(&EventTable_new[EreignisNummer].szText2[10],(char *)&MyRxData[3], 5);
																else 							strncpy(&EventTable_new[EreignisNummer].szText2[5], (char *)&MyRxData[3], 5);
																cTextPart++;
																CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_23);
																err_can = CanSendBuffer();	//MZ210226, send here the data by can bus
																if (err_can != R_CAN_OK)
																{
																	delay_ms(11);//SH240513 bisher for(i=0...1FFFF)
																	//CommTxString(COM1, "\t#E Text2");//
																	CanWriteSendBuffer(0x70, cTextNr, cTextPart , textParameter, 0, 0, MBX_23);
																	CanSendBuffer();	//MZ210226, send here the data by can bus
																}
																break;
										case	3		://CommTxString(COM1, "\t# Text3");//
																//bei textParameter==0 im 0.Teil nur quatsch
																if(textParameter!=1)	strncpy(&EventTable_new[EreignisNummer].szText2[15], (char *)&MyRxData[3], 5);
																else 							strncpy(&EventTable_new[EreignisNummer].szText2[10], (char *)&MyRxData[3], 5);
																fb20(EventTable_new[EreignisNummer].szText2);
																MeldungToOs();
																EreignisNummer++;
																cTextNr=0;
																cTextPart=0;
																CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x00, MBX_8);		// naechster Eintrag
																CanSendBuffer();	//MZ210226, send here the data by can bus
																break;
																//auch mehr als 3 Textteile -> lesen bis nur noch \0 kommt! TODO_SH

									}

								}//if(RX 0x71
								else if(MyRxData[0] == 0x0B  && (MyRxData[1]==0x0A))nop();//0B 0A 01 00 00 00 00 00 = Ergebnis Sammellöschens(01=OK) SH251219
								else//Unbekanntes Datagramm SH251219
								{
									//CommTxString(COM1, "\nUnausgewertet MBX3:");CommTxArr(COM1,my_rx_frame.data, 8);//
									memset(szText, 0,sizeof(szText));
									for(i=0;i<8;i++)//Ausgabe in ASCII gewandelt fuer Debug
									{
										memset(cZeichen,0,sizeof(cZeichen));//inkl Textende
										itoa(my_rx_frame.data[i],(char*)cZeichen,16);
										if(strlen((char*)cZeichen)==1)strcat(szText, "0");//fuehrende NULL
										strcat(szText, cZeichen);
										strcat(szText, " ");//Leerzeichen
									}
									printDbgLevel(DebugError, "\n§ unbekanntes Datagramm MBX3:", szText);//SH250204
								}
								break;
	}//switch CMD

}

//***************************************************
//Funktion:	funktion()
//			Daten aus MBX_2 (ID08) Pollantwort  01 04...
//In:	my_rx_frame -> MyRxData
//Out:
//***************************************************
void CanReceiveId0101(void)//aus MBX_2 ID=108
{
	uint8_t i;
	static uint8_t BMZrLED=false;//LED ist aus
	char szText[40];//3mal so gross wie RX-String
	char cZeichen[3]={0,0,0};


	memcpy(CMD.CMD_b, my_rx_frame.data,2);																						//ersten 2Byte = CMD

	Word2Ascii(my_rx_frame.id);
	for(i=0;i<8;i++)
		Byte2Ascii(my_rx_frame.data[i]);
	memcpy(MyRxData, my_rx_frame.data, sizeof(MyRxData));
	//[0]+[1]-> union -> uint16_t -> switch case Auswertung TODO_SH

	//Zu ueberarbeiten: wiso jedesmal alles abfragen? evtl kenn ich ja schon alle AL/ST/AB?? SH_TODO
	//Send 0103 Poll an BMZ -
	//Rec: 0104... allgemeinzustand ob STOE/AL/Ab....
	//wenn ja Send: 0b01 Eintrag 1 bis "0000" abfragen
	//Send 0804 Typ, Bereich, Opt abfragen
	//Rec 0805 Typ, Bereich, Opt
	//send 7001 Text Teile abfragen
	//Rec: 7101 Textteile...
	//Send 0b01 fuer naechsten Eintrag

	//Auswerten
	//Pollantwort:  BMZ-Zustand Bits für Stoerungen, Alarme...
	if(CMD.CMD_w==0x0104)																															//ersten 2Byte = CMD: 01 04... Pollantwort von BMZ
	{
		if(CanFirstStart==true)																								// Bereiche eintragen in EEPROM
		{
			CanFirstStart = false;
			//CanWriteSendBuffer(0x0c, 0x01, CanSendId, 0x00, 0x00, 0x00, MBX_6);					// Bereiche pruefen abfragen  //SH: TlnNr"SendID" anfragen
			CanWriteSendBuffer(0x0c, 0x01, deviceConfig->cBmzAdr, 0x00, 0x00, 0x00, MBX_6);					// Bereiche pruefen abfragen  //SH: TlnNr"SendID" anfragen //MZ210507
			CanSendBuffer();	//MZ210226, send here the data by can bus
		}
		else
		{
			//CommTxString(COM1, "\t\tMeldungen:");CommTxChar(COM1, MyRxData[3]);CommTxChar(COM1, MyRxData[4]);//
			//Byte3: Es gibt Meldungen

			if ((MyRxData[3] & 0x17) || (MyRxData[4] & 0x10))//Es gibt Meldungen || ??(leere Batt??)
			{
				EreignisNummer=1;//Aktiv=1.Msg
				CanWriteSendBuffer(0x0b, 0x01, 0x02, EreignisNummer, 0x00, 0x00, MBX_6);	 //Ereignisspeicher Teil2 Eintrag 1 anfordern		1
				CanSendBuffer();	//MZ210226, send here the data by can bus
				ResetTable(NEW);//SH240426
				//                             Teil   EintrNr       0=alles
			}
			else
			{
				ResetTable(OLD);
				ResetTable(NEW);
			}
			//Bit0=Feuer
			//Bit2=Voralarm nur EMA - nicht auf CAN uebermittelt
			//Revision: - nicht auf CAN uebermittelt
			//CommTxString(COM1, "\tBit3=");CommTxChar(COM1, (MyRxData[3] & 0x01)+0x30 );//zyklisch alle 5sec
			if(MyRxData[3] & 0x01 )//Alarm(e)
			{
				//CommTxString(COM1, "\tAlarme");//
				if(BMZrLED==false) FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);	//SH230201
				BMZrLED=true;
			}
			else//Ruhe
			{
				//CommTxString(COM1, "\tkeine Alarme");//
				AlarmReset(cMyAdr);
				if(BMZrLED==true) FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);	//SH230201
				BMZrLED=false;
			}
			//Bit1=Netzausfall
			//Bit3=Alarm(Einbruch)
			//Bit4=Stoerung
			//if((MyRxData[3] & 0x10)==0)war bisher
			if(!(MyRxData[3] & 0x02) && !(MyRxData[3] & 0x10))//Netzstoe oder Stoe SH261210
			{
				//CommTxString(COM1, "\t\tgibt keine Stoerungen:");CommTxChar(COM1, MyRxData[3]);//
				StoerungReset(cMyAdr, bmzstoerReset);
				//if(batterie_stoerung)batterie_stoerung = 0;//SH261210 kann weg nie genutzt
				//SetSammelStoerung(0);//Wozu Sammelstoerung?
			}
			//else SetSammelStoerung(1);//Wozu Sammelstoerung?
			//Byte4 Bit7: Sabo
/*SH230807 raus
			//MZ210309, the information of empty battery is absent.(0x10 is for empty battery)
			//MZ210310, reset the stoerung
			//MZ211001 Fehler 4. Byte is not for Stoerung
			if((MyRxData[4] & 0x10) == 0 && batterie_stoerung == 1)
			{
				CommTxString(COM1, ",keine Stoerungen2");//
				StoerungReset(cMyAdr, bmzstoerReset);
				batterie_stoerung = 0;
			}
*/
			if(MyRxData[4] & 0x80)// Sammel Sabotage(FSD oder nur EMA?)
				SetSammelSabotage(1);
			else
				SetSammelSabotage(0);

			//Byte7 Bit2: Sammel-Abschaltungen - Zentrale sendet nicht einzelne
			if((MyRxData[7] & 0x04)==0)																											// Abschaltungen Melder oder Bereich (Deaktivierung)
			{
				AbschaltungReset(cMyAdr);
				SetSammelAbschaltung(0);//Sammelabschaltung da Einzelnen nicht kommen
			}
			else
			{
				SetSammelAbschaltung(1);//-> wie Absch abfragen??in "0b02" kommen nicht.
			}
		}//else FirstStart
	}//CMD==0x0104
	else//Unbekanntes Datagramm SH251219
	{
		//CommTxString(COM1, "\nUnausgewertet MBX2:");CommTxArr(COM1,my_rx_frame.data, 8);//
		memset(szText, 0,sizeof(szText));
		for(i=0;i<8;i++)//Ausgabe in ASCII gewandelt fuer Debug
		{
			memset(cZeichen,0,sizeof(cZeichen));//inkl Textende
			itoa(my_rx_frame.data[i],(char*)cZeichen,16);
			if(strlen((char*)cZeichen)==1)strcat(szText, "0");//fuehrende NULL
			strcat(szText, cZeichen);
			strcat(szText, " ");//Leerzeichen
		}
		printDbgLevel(DebugError, "\n§ unbekanntes Datagramm MBX2:", szText);//SH250204
	}
}

//***************************************************
//Funktion:	CanWriteSendBuffer()
//			Sendebuffer zusammenstellen: in jew Anwendung aufgerufen mit Datenbytes
//In:  5Datenbits, MBX
//Out: CanSB[i]
//***************************************************
void CanWriteSendBuffer(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t p4, uint8_t p5, uint8_t mbx)
{
	//gibts auch als void-Funktion Z.1528?! SH240729 dort auskommentiert!

	//CanWriteSendBuffer8Bytes(p0,p1,p2,p3,p4,p5,0,0,mbx);return; //-> Funktionen vereinen? TODO
	uint8_t i;

	for(i=0;i<MAXBUF;i++)
	{
		if(!CanSB[i].process)
		{
			CanSB[i].process = 1;
			CanSB[i].mbx = mbx;
			CanSB[i].data[0]=p0;
			CanSB[i].data[1]=p1;
			CanSB[i].data[2]=p2;
			CanSB[i].data[3]=p3;
			CanSB[i].data[4]=p4;
			CanSB[i].data[5]=p5;
			//was mit .data[6-7]?? werden in CanSendBuffer() immer 8Byte gesendet?!
			CanSB[i].data[6]=0;//SHG260326 in CanSendBuffer() immer 8Byte gesendet: immer =0
			CanSB[i].data[7]=0;
			return;
		}
	}
}

//MZ210510
//***************************************************
//Funktion:	CanWriteSendBuffer8Bytes()
//			Sendebuffer zusammenstellen: in jew Anwendung aufgerufen mit Datenbytes
//In:  5Datenbits, MBX
//Out: CanSB[i]
//***************************************************
void CanWriteSendBuffer8Bytes(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3, uint8_t p4, uint8_t p5, uint8_t p6, uint8_t p7, uint8_t mbx)
{
	//nur genutzt in
	uint8_t i;

	for(i=0;i<MAXBUF;i++)
	{
		if(!CanSB[i].process)
		{
			//CommTxChar(DEBUG, 0x57);//shdebug W
			CanSB[i].process = 1;
			CanSB[i].mbx = mbx;
			CanSB[i].data[0]=p0;
			CanSB[i].data[1]=p1;
			CanSB[i].data[2]=p2;
			CanSB[i].data[3]=p3;
			CanSB[i].data[4]=p4;
			CanSB[i].data[5]=p5;
			CanSB[i].data[6]=p6;
			CanSB[i].data[7]=p7;
			return;
		}
	}
}

//***************************************************
//Funktion:	CanSendBuffer()
//			in ProcessCan() aufgerufen: etwas zu senden? -> CanSB[i] -> my_tx_frame kopiern
//In:  CanSB[i]
//Out: my_tx_frame (Sendemailbox)
//***************************************************
//MZ210226, give a return value back to check the work of can bus
uint32_t CanSendBuffer(void)//
{
	uint8_t i;
	uint32_t err_can = R_CAN_OK;
	can_frame_t	my_tx_frame;													//Sendebuffer fertig aufbereitet mit ID, MBX... SH240729 nun local

	//aus Init()
	 //my_tx_frame.id = CanSendId;                                                                                                                                                                                         // Frame Nr 08
		  my_tx_frame.id = deviceConfig->cBmzAdr;                    //MZ210507 Frame from syscon
		  my_tx_frame.dlc = 8;                                                                                                                                      // Daten Bytes
		  memset(&my_tx_frame.data[0],0,sizeof(my_tx_frame.data));

	for(i=0;i<MAXBUF;i++)
	{
		if(CanSB[i].process)		//zu senden
		{
			memcpy(my_tx_frame.data, CanSB[i].data, sizeof(my_tx_frame.data));					//in TX-buffer
			//Trace2TX(CanSB[i].data, 8);//SH240729 Sendarray als TRACE2 ausgeben
			err_can=R_CAN_TxSetXid(CAN_CH_0, CanSB[i].mbx, &my_tx_frame, DATA_FRAME);		//Setup mailbox to transmit ->siehe r_can_api.c return: falsche Mailbox/channel/action type
			err_can=R_CAN_OK;
			err_can=R_CAN_Tx(CAN_CH_0, CanSB[i].mbx); //starts transmission return: falsche MBX/channel/timeout
			CanSB[i].process = 0;//TODO erst mal immer oder spaeter pruefen ob gesendet
			CanTrafficTX();//toggle Diag-LED
		}
	}

	return err_can;
}

void CheckCanBus(void)//ERROR-Flag in r_can_api gesetzt? -> Debugmeldung
{
	error_bus_status = R_CAN_CheckErr(CAN_CH_0);
	if (error_bus_status != error_bus_status_prev)
	{
		if(error_bus_status== R_CAN_STATUS_ERROR_ACTIVE)
			if (error_bus_status_prev == R_CAN_STATUS_BUSOFF)
			{
				// Restart CAN Interfce
				R_CAN_TxStopMsg(CAN_CH_0, MBX_1);
				R_CAN_Control(CAN_CH_0, HALT_CANMODE);
				R_BSP_SoftwareDelay(5, BSP_DELAY_MILLISECS);
				R_CAN_Control(CAN_CH_0, OPERATE_CANMODE);
			}
		error_bus_status_prev = error_bus_status;
	}
}

//***************************************************
//Funktion:	funktion()
//			das tue ich
//In:
//Out:
//***************************************************

void MeldungToOs(void)//Meldung erzeugen
{
	MELDUNG_T *SuchItem;
	MELDUNG_T TempMsg;//SH261015 mit Offset suchen
	char sGruppe[12]="00000000000";
	extern void Kopieren(MELDUNG_T *NewMsg, MELDUNG_T *Liste);//meldungen.c

	CANMsg.cModus = EventTable_new[EreignisNummer].cModus;
	strcpy(CANMsg.szGruppe, EventTable_new[EreignisNummer].szGruppe);
	strcpy(CANMsg.szMelder, EventTable_new[EreignisNummer].szMelder);
	strcpy(CANMsg.szText2, EventTable_new[EreignisNummer].szText2);

	//CommTxString(COM1,"\tMeldungToOs() EvTab:");CommTxString(COM1, EventTable_new[EreignisNummer].szMelder);//
	//CommTxString(COM1,"\t\tMeldungToOs()   Msg:");CommTxString(COM1, CANMsg.szMelder);//

	if(OffsetDrahteingang==true)//Drahteingang SH230815
	{
		CANMsg.szGruppe[8]='1';//Offset 100 Besprochen Herr Netzer 8.8.2023
		if(strlen(CANMsg.szText2)==0)
		{
			//strcpy(CANMsg.szText2, "Drahteingang Zentr. ");//text vorerst fix bis Problem SN312AD gelöst: RESET bei Textanfordern mit Parameter1
			strcpy(CANMsg.szText2, "Drahteingang");//12Zeichen
			strncat(CANMsg.szText2, &CANMsg.szMelder[2],1);//1Zeichen
			strcat(CANMsg.szText2, " Zentr.");//7Zeichen
		}
	}


	Format5_2(&CANMsg);
	fb20(CANMsg.szText1);
	fb20(CANMsg.szText2);

	//"FEUER" / "STOERUNG" in Text1
	if(CANMsg.cModus == SET_ALARM)
		strncpy(&CANMsg.szText1[9], (char *)s_feuer_12[currentLanguage], 11);
	if((CANMsg.cModus == SET_STOERUNG) || (CANMsg.cModus == SET_SYSTEMSTOERUNG))
		strncpy(&CANMsg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG), 11);
	if(CANMsg.cModus == SET_ABSCHALTUNG)
		strncpy(&CANMsg.szText1[9], get_s_abschaltung(LEN_12), 11);


	//SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
	//memcpy(&TempMsg, &CANMsg, sizeof(CANMsg));//void Kopieren(MELDUNG_T *NewMsg, MELDUNG_T *Liste)

	//CommTxString(COM1,"\tCANMsg :");CommTxString(COM1, CANMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, CANMsg.szMelder);//
	Kopieren(&CANMsg, &TempMsg);
	OffsetAddieren(&TempMsg); //macht nur Gruppe nur 5.stellig!!
	strncpy(&sGruppe[6], TempMsg.szGruppe, 5);
	strncpy(TempMsg.szGruppe, sGruppe,12);
	//CommTxString(COM1,"\tTempMsg:");CommTxString(COM1, TempMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, TempMsg.szMelder);//

	// Mmeldung Speichern:
	//SH240419 suchen -> add oder update
	//SH260324 wenn HM oeffnen: Melder als Stoerung -> Knopf druecken: kommt als Feuer... MsgUpDate aendert cModus nicht
	SuchItem=SuchMsg(TempMsg, FirstMessage);//eigentlich alle in einer Liste -> nicht AnfangAlarm... setzen
	if( (SuchItem != NULL) )//gefunden
	{
		if(SuchItem->cModus >= CANMsg.cModus){//neue wichtiger oder nur Text geaendert
			//CommTxString(COM1,"\tgefunden:neue Msg wichtiger:");CommTxString(COM1, CANMsg.szMelder);//
			//CommTxString(COM1, " (");CommTxChar(COM1, SuchItem->cModus);CommTxString(COM1, "->");CommTxChar(COM1, CANMsg.cModus);CommTxChar(COM1, ')');//
			//SuchItem->cModus = CANMsg.cModus;//cModus in gefundenen Nachricht korr
			//MsgUpDate(CANMsg, sSrcBmz);//Update nur Text (Offset wird addiert)
			MsgAdd(CANMsg, sSrcBmz);//SH261019 kein Update
		}
		else //Bestand-Msg ist wichtiger: nix tun: vorigere bleibt stehen
		{
			//CommTxString(COM1,"\tgefunden:BestandMsg wichtiger:");CommTxString(COM1, CANMsg.szMelder);//
			//CommTxString(COM1, " (");CommTxChar(COM1, SuchItem->cModus);CommTxChar(COM1, CANMsg.cModus);CommTxChar(COM1, ')');//
		}


		/*Var2: Alte loeschen und neue erstellen: geht irgendwie nicht: Meldung kommt als MsgPut ueber UGISBUS doch wieder rein mit altem Text...
		CANMsg.cModus=SuchItem->cModus | DEL;
		MsgDelete(CANMsg, sSrcBmz);
		CANMsg.cModus = EventTable_new[EreignisNummer].cModus;
		MsgAdd(CANMsg, sSrcBmz);
		*/
	}
	else//neue Msg
	{
		//CommTxString(COM1,"\tneue Msg:");CommTxString(COM1, CANMsg.szMelder);//
		MsgAdd(CANMsg, sSrcBmz);//offset wird addiert
	}
	InitMsg(&CANMsg);
}

//***************************************************
//Funktion:	funktion()
//			das tue ich
//In:
//Out:
//***************************************************
void MeldungToOsSystem(void)//Systemstörung erzeugen
{
	//CommTxString(COM1, "\tMeldungToOs T2 :");CommTxString(COM1,  EventTable_new[EreignisNummer].szText2);//for(i=0;i<8;i++)CommTxChar(COM1, MyRxData[i]);//
	CANMsg.cModus = EventTable_new[EreignisNummer].cModus;
	strcpy(CANMsg.szGruppe, EventTable_new[EreignisNummer].szGruppe);
	strcpy(CANMsg.szMelder, EventTable_new[EreignisNummer].szMelder);
	strcpy(CANMsg.szText1, EventTable_new[EreignisNummer].szText1);
	strcpy(CANMsg.szText2, EventTable_new[EreignisNummer].szText2);

	//CommTxString(COM1,"\tMeldungToOsSys() EvTab:");CommTxString(COM1, EventTable_new[EreignisNummer].szMelder);//
	//CommTxString(COM1,"\tMeldungToOsSys()   Msg:");CommTxString(COM1, CANMsg.szMelder);//
	//printDbgLevel(DebugBmzIfDebug, "\nMsg System", 0);//
	MsgAdd(CANMsg, sSrcBmz);	// Mmeldung Speichern
	InitMsg(&CANMsg);
}

//***************************************************
//Funktion:	IstTelFuerFat_can()
//			Ereignis empfangen "0b 02 02 &0x40 ..."
//return: true = Eintrag neu erstellt[Ereignisnummer]  |  false: gabs schon = nix getan
//SH230802 Abschaltung, Revision, Voralarm hinzu und einige Stoerungen
//
//***************************************************
bool IstTelFuerFat_can(void)
{
	uint8_t hv;//Gruppe 1stellig
	//CommTxString(COM1, "\t IstTelFuerFat_can() Ereignisnummer:");CommTxChar(COM1, MyRxData[5]);//
	eventFieldOld_t NeuerEintrag;
	memset(&NeuerEintrag,0,sizeof(eventFieldOld_t));//init

	switch(MyRxData[5])//Ereignis
	{
	//ALARM
	case 0x09	:	// Feuer
	case 0x55 : //Feuer Interlink(Beam??)
	case 0x52	:	// Feuer Rauch
	case 0x53	:	// Feuer Waerme
						NeuerEintrag.Nr = EreignisNummer;
						NeuerEintrag.cModus = SET_ALARM;
						hv = MyRxData[3];						//MG_Bereich
						hv &= 0x07; //MZ210301  simplify the line code.
						hv = hv + 1;
						hv = hv + 0x30;							//ASCII
						strcpy(NeuerEintrag.szGruppe, "00000000000");
						NeuerEintrag.szGruppe[10]=hv;
						/*
						if((MyRxData[3] & 0xE0) == 0x60)
						{
							NeuerEintrag.szGruppe[8]='1';//SH230808 Offset 100 bei Drahteingang
						}
						*/
						strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
						itoa_3(MyRxData[4], NeuerEintrag.szMelder);
						break;
	//STOERUNG
	case 0x0A:// Funkstoerung
	case 0x10:// Melderausfall
	case 0x1E:// Batterie schwach
	case 0x1F://Batterie leer
	case 0x2e:// Feuerknopf Deckel offen
	case 0x42://Geraet defekt
	case 0x43://Tuer geoeffnet
	case 0x54:// falscher Kopf
						NeuerEintrag.Nr = EreignisNummer;
						NeuerEintrag.cModus = SET_STOERUNG;
						hv = MyRxData[3];
						hv = hv &= ~0xf8;
						hv = hv + 1;
						hv = hv + 0x30;
						strcpy(NeuerEintrag.szGruppe, "00000000000");
						NeuerEintrag.szGruppe[10]=hv;
						strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
						itoa_3(MyRxData[4], NeuerEintrag.szMelder);
						break;
	//Abschaltung
	case 0x3E:// deaktiviert
						NeuerEintrag.Nr = EreignisNummer;
						NeuerEintrag.cModus = SET_ABSCHALTUNG;
						hv = MyRxData[3];
						hv = hv &= ~0xf8;
						hv = hv + 1;
						hv = hv + 0x30;
						strcpy(NeuerEintrag.szGruppe, "00000000000");
						NeuerEintrag.szGruppe[10]=hv;
						strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
						itoa_3(MyRxData[4], NeuerEintrag.szMelder);
						// CommTxString(DEBUG, "\n");
						// CommTxChar(DEBUG, NeuerEintrag.cModus);
						// CommTxString(DEBUG, NeuerEintrag.szGruppe);
						// CommTxString(DEBUG, NeuerEintrag.szMelder);
						break;
	//VORALARM - nur EMA? - nicht auf CAN uebermittelt
	case 0x65://Voralarm Rauchmelder
	case 0x66://Voralarm Waermemelder
						NeuerEintrag.Nr = EreignisNummer;
						NeuerEintrag.cModus = SET_VORALARM;
						hv = MyRxData[3];
						hv = hv &= ~0xf8;
						hv = hv + 1;
						hv = hv + 0x30;
						strcpy(NeuerEintrag.szGruppe, "00000000000");
						NeuerEintrag.szGruppe[10]=hv;
						strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
						itoa_3(MyRxData[4], NeuerEintrag.szMelder);
						// CommTxString(DEBUG, "\n");
						// CommTxChar(DEBUG, NeuerEintrag.cModus);
						// CommTxString(DEBUG, NeuerEintrag.szGruppe);
						// CommTxString(DEBUG, NeuerEintrag.szMelder);
						break;
	//REVISIONSALARM - nicht auf CAN uebermittelt
	case 0x69://Testausloesung Rauchkammer
	case 0x6A://Testausloesung Thermo
	case 0x6B://Testausloesung Usertaste
						NeuerEintrag.Nr = EreignisNummer;
						NeuerEintrag.cModus = SET_REVISION;
						hv = MyRxData[3];
						hv = hv &= ~0xf8;
						hv = hv + 1;
						hv = hv + 0x30;
						strcpy(NeuerEintrag.szGruppe, "00000000000");
						NeuerEintrag.szGruppe[10]=hv;
						strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
						itoa_3(MyRxData[4], NeuerEintrag.szMelder);
						// CommTxString(DEBUG, "\n");
						// CommTxChar(DEBUG, NeuerEintrag.cModus);
						// CommTxString(DEBUG, NeuerEintrag.szGruppe);
						// CommTxString(DEBUG, NeuerEintrag.szMelder);
						break;

	default	:
		//CommTxString(COM1, "\tIstTelFuerFat_can() Unbekanne Ereignisnummer:");CommTxChar(COM1, MyRxData[5]);//
		printDbgLevelInt(DebugBmzIfInfo, "\n§ Unbekannte Ereignisnummer(Melder):", MyRxData[5], 3);
		NeuerEintrag.Nr = EreignisNummer;														// falls nicht fuer FAT damit Nr stimmt
		break;
	}
	//CommTxString(COM1, "\t\tIstTelFuerFat():");CommTxString(COM1, EventTable_new[EreignisNummer].szMelder);//
	//CommTxString(COM1, "\tIstTelFuerFat():");CommTxChar(COM1, MyRxData[4]);//


	memcpy(&EventTable_new[EreignisNummer], &NeuerEintrag, sizeof(eventFieldOld_t));//kopiern in neuen Tabelle(auch wenn schon gab sonst dann geloescht bei CheckTable!

	//wennletzter Eintrag vorhanden: keinen text abfragen(hab ich schon)
	//CommTxString(COM1, "\tMsg such:");CommTxChar(COM1, NeuerEintrag.cModus);//CommTxChar(COM1, NeuerEintrag.szGruppe[10]);CommTxChar(COM1, NeuerEintrag.szMelder[2]);//
	//CommTxString(COM1,&NeuerEintrag.szGruppe[6]);CommTxChar(COM1, '/');CommTxString(COM1,NeuerEintrag.szMelder);//

	if(EventTableOldDurchsuchen(NeuerEintrag)==false)//Eintrag schon vorhanden(Gr, Mel, Modus sind gleich)
	{
		//CommTxString(COM1, "\t gibts schon\t");
		return false;//gibts schon -> keinen Text abfragen
	}
	else
	{
		//CommTxString(COM1, "\t Eintrag neu\t");
		return true; //neue erstellt: nun Text abfragen
	}
}

//***************************************************
//Funktion:	funktion()
//			Ereignis empfangen "0b 02 02 0x80|0x00 ..."
//SH230802 einige Stoerungen hinzu
//
//***************************************************
bool IstTelFuerFat_system(void)// Systemstoerungen
{
	eventFieldOld_t NeuerEintrag;
	char szText1[21], szText2[21];//da in EventTable_old keine Texte
	memset(&NeuerEintrag,0,sizeof(eventFieldOld_t));//init


	switch(MyRxData[5])//Ereignis
	{
	//MZ210419 Frueher ist nicht da. Da ist besser.
	case		0x10	:// Melderausfall
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, "000000SSCAN");
							strcpy(NeuerEintrag.szMelder, s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2,"Melderausfall       ");
							sprintf(szText2, "Melderausfall BMZ%i", cMyAdr);//SH261019 Adr. hinzu
							break;
	//Stoerung Akku
	case		0x0e	:	//Akku Aausfall
	case		0x7C	:	//Ladeschaltung
	case		0x7D	:	//Akku Ri zu hoch
	case 	0x81	: //Akku BMZ abgeklemmt - nicht in Doku
							//CommTxString(COM1, "\tAkkuausfall:");CommTxChar(COM1,MyRxData[5] );//
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, (char *)s_gruppe_stoerung_batterie);
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, (char *)s_batterie[currentLanguage]);
							sprintf(szText2, "%s BMZ%i",(char *)s_batterie[currentLanguage], cMyAdr);//SH261209 Adr. hinzu
							fb20(szText2);
							//batterie_stoerung = 1;//kann eigentlich weg
							break;
	//Stoerung Netz
	case		0x0c	:// Netzausfall kurz (3Sec-29min)
	case		0x7e	:// Netzausfall < 30 min
							//CommTxString(COM1, "\tNetzausfall:");CommTxChar(COM1,MyRxData[5] );//
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, (char *)s_gruppe_stoerung_netz);
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, (char *)s_netz[currentLanguage]);
							sprintf(szText2, "%s BMZ%i",(char *)s_netz[currentLanguage], cMyAdr);//SH261209 Adr. hinzu
							fb20(szText2);
							break;
	//Stoerung TWG
	case		0x15	://TWG
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, "000000SSTWG");
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "TWG                 ");
							sprintf(szText2, "TWG BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Stoerung TAS
	case		0x44	://TAS
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, "000000SSTAS");
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "TAS Wählgerät       ");
							sprintf(szText2, "TAS Wählgerät BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Stoerung GSM
	case		0x5A	://Fehler SMS
	case		0x5B	://Fehler mail
	case		0x5C	://Fehler Voice
	case		0x5E	://Fehler SIM
	case		0x5F	://Fehler keinePIN
	case		0x60	://Fehler falsche PIN
	case 		0x61	://PIN gesperrt
	case		0x62	://SIM gesperrt
	case		0x63	://GSM keine Komm
	case		0x64	://keine Verb >1h
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, "000000SSGSM");
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "GSM Modul           ");
							sprintf(szText2, "GSM Modul BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Stoerung BMZ allg.
	case		0x0A	://Funkstoerung
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, get_s_gruppe_stoerung_system(0));
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "Zentrale            ");
							sprintf(szText2, "allg.Zentrale %i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Stoerung Speicher
	case		0x72	://unerwarteter Fehler
	case		0x73	://CS FunkTln.
	case		0x74	://CS BusTln
	case		0x75	://CS Eingaenge
	case		0x76	://CS Ausgaenge
	case		0x77	://CS sonst.Daten
	case		0x78	://CS Benutzerdaten
	case		0x79	://Zentrale >90s offline
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, get_s_gruppe_stoerung_system(1));
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "Zentrale EEPROM     ");
							sprintf(szText2, "Zentr.EEPROM BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Stoerung Sicherung
	case		0x16	://Sicherung1
	case		0x17	://Sicherung2
	case		0x18	://Sicherung3
	case		0x19	://Sicherung4
	case		0x1A	://Sicherung5
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, get_s_gruppe_stoerung_system(2));
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "Zentrale Sicherung  ");
							sprintf(szText2, "Zentr.Sicherung BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;
	//Gehaeuse BMZ offen
	case		0x14	://Deckelkontakt
							NeuerEintrag.Nr = EreignisNummer;
							NeuerEintrag.cModus = SET_SYSTEMSTOERUNG;
							strcpy(NeuerEintrag.szGruppe, get_s_gruppe_stoerung_system(3));
							strcpy(NeuerEintrag.szMelder, (char *)s_melder_000);
							strcpy(szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							//strcpy(szText2, "Zentr. Deckel offen ");
							sprintf(szText2, "Zentr.Deckel BMZ%i", cMyAdr);//SH261209 Adr. hinzu
							break;

	default	:
		//CommTxString(COM1, "\tIstTelFuerFat_system() Unbekanne Ereignisnummer:");CommTxChar(COM1, MyRxData[5]);//
		printDbgLevelInt(DebugBmzIfInfo, "\n§ Unbekannte Ereignisnummer(System):", MyRxData[5], 3);
		EventTable_new[EreignisNummer].Nr = EreignisNummer;														// falls nicht fuer FAT damit Nr stimmt
		break;
	}
	//CommTxString(COM1, "\t SysGr erstellt:");CommTxString(COM1, EventTable_new[EreignisNummer].szGruppe);//

	//wennletzter Eintrag vorhanden: keinen text abfragen(hab ich schon)
	//CommTxString(COM1, "\tMsg such:");CommTxChar(COM1, NeuerEintrag.cModus);//CommTxChar(COM1, NeuerEintrag.szGruppe[10]);CommTxChar(COM1, NeuerEintrag.szMelder[2]);//
	//CommTxString(COM1,&NeuerEintrag.szGruppe[6]);CommTxChar(COM1, '/');CommTxString(COM1,NeuerEintrag.szMelder);//

	//immer kopiern auch wenn schon da sonst bei CheckTable geloescht
	memcpy(&EventTable_new[EreignisNummer], &NeuerEintrag, sizeof(eventFieldOld_t));
	strcpy(EventTable_new[EreignisNummer].szText1, szText1);
	strcpy(EventTable_new[EreignisNummer].szText2, szText2);

	if(EventTableOldDurchsuchen(NeuerEintrag)==false)//Eintrag schon vorhanden(Gr, Mel, Modus sind gleich)
		return false;//gibts schon -> keinen Text abfragen
	else
		return true; //neue erstellt: nun Text abfragen

}

//***************************************************
//Funktion:	funktion()
//			das tue ich
//In:
//Out:
//***************************************************
uint8_t SammelSabotage_bool = 0;
void SetSammelSabotage(uint8_t Zustand)
{
	MELDUNG_T TempMsg;
	if(Zustand)																																				// Sammel Sabotage
	{
		CANMsg.cModus = SET_SYSTEMSTOERUNG;																							// Sabotage SET
		strcpy(CANMsg.szGruppe, (char *)s_gruppe_stoerung_sabotage);
		strcpy(CANMsg.szMelder, (char *)s_melder_000);
		strcpy(CANMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
		//strcpy(CANMsg.szText2, "SABOTAGE            ");
		CANMsg.szText2[0]=0;
		sprintf(CANMsg.szText2, "Sabotage BMZ%i", cMyAdr);//SH261209 Adr. hinzu

		//SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
		memcpy(&TempMsg, &CANMsg, sizeof(CANMsg));
		OffsetAddieren(&TempMsg);

		if (!SuchMsg(TempMsg, AnfangStoerung)) //SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
			MsgAdd(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
		InitMsg(&CANMsg);
		SammelSabotage_bool = 1;
	}
	else
	{
		if (SammelSabotage_bool == 1)
		{
			CANMsg.cModus = RESET_SYSTEMSTOERUNG;																						// RESET
			strcpy(CANMsg.szGruppe, (char *)s_gruppe_stoerung_sabotage);
			strcpy(CANMsg.szMelder, (char *)s_melder_000);
			MsgDelete(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
			InitMsg(&CANMsg);
			SammelSabotage_bool = 0;
		}
	}
}

uint8_t SammelAbschaltung_bool = 0;
void SetSammelAbschaltung(uint8_t Zustand)
{
	MELDUNG_T TempMsg;
	if(Zustand)																																				// Abschaltungen (Deaktivierung)
	{
		CANMsg.cModus = SET_SYSTEMABSCHALTUNG;																					// Sammelabschaltung SET
		strcpy(CANMsg.szGruppe, "000000SADEA");
		strcpy(CANMsg.szMelder, (char *)s_melder_000);
		strcpy(CANMsg.szText1, "       ABSCHALTUNGEN");
		//strcpy(CANMsg.szText2, "Vorhanden           ");
		CANMsg.szText2[0]=0;
		sprintf(CANMsg.szText2, "Vorhanden BMZ%i", cMyAdr);//SH261209 Adr. hinzu

		//SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
		memcpy(&TempMsg, &CANMsg, sizeof(CANMsg));
		OffsetAddieren(&TempMsg);

		if (!SuchMsg(TempMsg, AnfangAbschaltung)) //SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
			MsgAdd(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
		InitMsg(&CANMsg);
		SammelAbschaltung_bool = 1;
	}
	else
	{
		if (SammelAbschaltung_bool == 1)
		{
			CANMsg.cModus = RESET_SYSTEMABSCHALTUNG;																				// RESET
			strcpy(CANMsg.szGruppe, "000000SADEA");
			strcpy(CANMsg.szMelder, "000");
			MsgDelete(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
			InitMsg(&CANMsg);
			SammelAbschaltung_bool = 0;
		}
	}
}
/*SH261210 raus nicht benoetigt
//***************************************************
//Funktion:	funktion()
//			das tue ich
//In:
//Out:
//***************************************************
uint8_t SammelStoerung_bool = 0;
void SetSammelStoerung(uint8_t Zustand)
{
	MELDUNG_T TempMsg;
	if(Zustand)																																		// Systemstoerungen
	{
		CANMsg.cModus = SET_SYSTEMSTOERUNG;																					// Sammelstoerung SET
		strcpy(CANMsg.szGruppe, "000000SSSAM");
		strcpy(CANMsg.szMelder, (char *)s_melder_000);
		strcpy(CANMsg.szText1, "           STÖRUNGEN");
		//strcpy(CANMsg.szText2, "Vorhanden           ");//
		CANMsg.szText2[0]=0;
		sprintf(CANMsg.szText2, "Vorhanden BMZ%i", cMyAdr);//SH261209 Adr. hinzu

		//SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
		memcpy(&TempMsg, &CANMsg, sizeof(CANMsg));
		OffsetAddieren(&TempMsg);

		if (!SuchMsg(TempMsg, AnfangStoerung)) //SH261015 suchen inkl. Offsen -> MsgAdd ohne Offset
			MsgAdd(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
		InitMsg(&CANMsg);
		SammelStoerung_bool = 1;
	}
	else
	{
		if (SammelStoerung_bool == 1)
		{
			CANMsg.cModus = RESET_SYSTEMSTOERUNG;																				// RESET
			strcpy(CANMsg.szGruppe, "000000SSSAM");
			strcpy(CANMsg.szMelder, (char *)s_melder_000);
			MsgDelete(CANMsg, sSrcBmz);//SH241105 war sSrcDevice
			InitMsg(&CANMsg);
			SammelStoerung_bool = 0;
		}
	}
}
*/

uint32_t  SendPollCan(void)//SH231214 return: sendefehler
{
	PollCount=0;
	if(CANStartCount)CANStartCount++;//anstelle Poll etwas anderes senden

	//ResetTable(NEW);			// alle neuen Ereignisse loeschen
	memset(MyRxData, 0, sizeof(MyRxData));//memcpy(MyRxData, 0, sizeof(MyRxData));//Empfangsbuffer leeren
	EreignisNummer = 1;
	if(CANStartCount==3)//FW BMZ abfragen SH231110
	{
		CanWriteSendBuffer(0x01, 0x01, 0x00, 0x00, 0x00, 0x00, MBX_1);	//FW-Version abfragen
		CANStartCount=0;//einmalig -> Ende
	}
	else//normaler Poll
		CanWriteSendBuffer(0x01, 0x03, 0x00, 0x00, 0x00, 0x00, MBX_1);	//Poll senden
	return CanSendBuffer();
}

uint32_t UhrZeitVonBmz(void)//Return: Sendefehler SH231214
{
	//if(deviceConfig->cBmzArg1 & 0x01)//alt
	if (sysconpro_config.BMZZeitUebernehmen()) // Syscon Uhrzeit aus BMZ aktiviert	//SH240507 war invers
	{
		CanWriteSendBuffer(0x04, 0x02, 0x00, 0x00, 0x00, 0x00, MBX_1);			//MZ210507
		//CommTxString(COM1, "\t Uhrzeit angefordert");//
		return CanSendBuffer();
	}
	else
	{
		//CommTxString(COM1, "\t Uhrzeit NICHT ANFORDERN");//
		return R_CAN_OK;
	}
}

/*wiso hier nochmal als void-Funktion?? gibts schon Z.913 mit Uebergabe der Bytes to send?! SH240729 raus
uint32_t CanWriteSendBuffer(void)//Uhrzeit an BMZ senden(wenn eben gerade durch SysconPro upgedatet) Return: Sendefehler SH231214
{
	uint8_t CAN_Date[6]; //MZ210510

			//CommTxString(COM1, "\t Uhrzeitupdate erghalten");//																									
			CAN_Date[0] = (szRtcTime[0]  - 0x30) * 16 + (szRtcTime[1]  - 0x30);	//SH221213 sTime[] nun szRtcTime[]
			CAN_Date[1] = (szRtcTime[3]  - 0x30) * 16 + (szRtcTime[4]  - 0x30);
			CAN_Date[2] = (szRtcTime[8]  - 0x30) * 16 + (szRtcTime[9]  - 0x30);
			CAN_Date[3] = (szRtcTime[11] - 0x30) * 16 + (szRtcTime[12] - 0x30);
			CAN_Date[4] = (szRtcTime[15] - 0x30) * 16 + (szRtcTime[16] - 0x30);
			CAN_Date[5] = (szRtcTime[17] - 0x30) * 16 + (szRtcTime[18] - 0x30);

			//meine Zeit an BMZ:
			CanWriteSendBuffer8Bytes(	0x04, 0x01, CAN_Date[0], CAN_Date[1], CAN_Date[2], CAN_Date[3], CAN_Date[4], CAN_Date[5], MBX_1);//Fkt nur hier genutzt
			return CanSendBuffer();
}
*/

//***************************************************
//Funktion:	CheckTable()
//			EventTables_New und _old vergleichen -> alle Msg loeschen die nicht in EventTable_new
//				-> ganze EventTable_old loeschen
//Out: Msg die nicht mehr vorhanden: loeschen
//***************************************************
void CheckTable(void)
{
	uint8_t i=1;
/*
	CommTxString(COM1, "\tCheckTableOld:");//
	i=1;
	while((EventTable_old[i].Nr != 0) && (i<MAXEVENT))
	{
		CommTxString(COM1, "\t");CommTxChar(COM1, EventTable_old[i].cModus);CommTxString(COM1,&EventTable_old[i].szGruppe[6]);CommTxChar(COM1, '/');CommTxString(COM1,EventTable_old[i].szMelder);//
		i++;
	}
	CommTxString(COM1, "\tCheckTableNew:");//
	i=1;
	while((EventTable_new[i].Nr != 0) && (i<MAXEVENT))
	{
		CommTxString(COM1, "\t");CommTxChar(COM1, EventTable_new[i].cModus);CommTxString(COM1,&EventTable_new[i].szGruppe[6]);CommTxChar(COM1, '/');CommTxString(COM1,EventTable_new[i].szMelder);//
		i++;
	}
	CommTxString(COM1, "\tCheckForDelete:");
*/

	i=1;
	while(i<MAXEVENT)
	{
		if(EventTable_old[i].Nr != 0)
			if(EventTableNewDurchsuchen(EventTable_old[i])==true)//return true = gibt es nicht in EventTable_new
			{
				if(EventTable_old[i].cModus == SET_ALARM)
					CANDel.cModus = RESET_ALARM;
				if(EventTable_old[i].cModus == SET_STOERUNG)
					CANDel.cModus = RESET_STOERUNG;
				if(EventTable_old[i].cModus == SET_SYSTEMSTOERUNG)
					CANDel.cModus = RESET_SYSTEMSTOERUNG;
				if(EventTable_old[i].cModus == SET_ABSCHALTUNG)
					CANDel.cModus = RESET_ABSCHALTUNG;

				strcpy(CANDel.szGruppe, EventTable_old[i].szGruppe);
				strcpy(CANDel.szMelder, EventTable_old[i].szMelder);

				//CommTxString(COM1, "\tEintrag loeschen:");CommTxChar(COM1, CANDel.cModus);CommTxString(COM1,&CANDel.szGruppe[6]);CommTxChar(COM1, '/');CommTxString(COM1,CANDel.szMelder);//
				MsgDelete(CANDel, sSrcBmz); // SH240426 wieder aktiviert wiso war raus??
				EventTable_old[i].Nr = 0;//geloescht - bei next aufruf nicht finden
			}
		i++;
	}
	//ResetTable(OLD); //EventTable_old löschen SH240426 raus: nicht loeschen nur kopieren

}

//***************************************************
//Funktion:	funktion()
//			gibt es diesen Eintrag in EventTable_New
//return: false= gibt es  |  true=Eintrag nicht gefunden
//Out:
//***************************************************
uint8_t EventTableNewDurchsuchen(eventFieldOld_t SuchTab)
{
	uint8_t i=1;
	//SH261015 IventTable: lokale Meldungen ohne Offset
	//CommTxString(COM1, "\tSuch:");CommTxChar(COM1, SuchTab.cModus);CommTxChar(COM1, SuchTab.szGruppe[10]);CommTxChar(COM1, SuchTab.szMelder[2]);//
	//CommTxString(COM1,SuchTab.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1,SuchTab.szMelder);

	while((EventTable_new[i].Nr != 0) && (i<MAXEVENT))//SH201222 hinzu begrenzung
	{
		if(!strncmp(SuchTab.szGruppe, EventTable_new[i].szGruppe, 11))//Gruppe gleich
			if(!strncmp(SuchTab.szMelder, EventTable_new[i].szMelder, 3))//Melder gleich
				if(SuchTab.cModus == EventTable_new[i].cModus)//Modus gleich
					return(false);
		i++;
	}
	//CommTxString(COM1, "nicht gefunden");
	return(true);
}

//***************************************************
//Funktion:	EventTableOldDurchsuchen()
//			gibt es diesen Eintrag in EventTable_New
//return: false= gibt es  |  true=Eintrag nicht gefunden
//Out:
//***************************************************
uint8_t EventTableOldDurchsuchen(eventFieldOld_t SuchTab)
{
	uint8_t i=1;

	//CommTxString(COM1, "\tSuch:");CommTxChar(COM1, SuchTab.cModus);CommTxChar(COM1, '_');CommTxString(COM1, &SuchTab.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, &SuchTab.szMelder[1]);//
	//CommTxString(COM1,SuchTab.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1,SuchTab.szMelder);
	//SH261015 IventTable: lokale Meldungen ohne Offset
	while((EventTable_old[i].Nr != 0) && (i<MAXEVENT))//SH201222 hinzu begrenzung
	{
		//CommTxChar(COM1, '\t');CommTxChar(COM1, i);CommTxChar(COM1, EventTable_old[i].cModus);CommTxChar(COM1, EventTable_old[i].szGruppe[10]);CommTxChar(COM1, EventTable_old[i].szMelder[2]);//
		//CommTxChar(COM1, '*');
		if(!strncmp(SuchTab.szGruppe, EventTable_old[i].szGruppe, 11))//Gruppe gleich
		{
			//CommTxString(COM1, ": Gr");//
			if(!strncmp(SuchTab.szMelder, EventTable_old[i].szMelder, 3))//Melder gleich
			{
				//CommTxString(COM1, " Mel");//
				if(SuchTab.cModus == EventTable_old[i].cModus)//Modus gleich
				{
					//CommTxString(COM1, "=gefunden");//
					return(false);
				}
			}
		}
		i++;
	}
	//CommTxString(COM1, "=nicht gefunden");
	return(true);
}

//***************************************************
//Funktion:	CopyTable()
//			gesamte EventTable_neu -> _old(auch leere Eintraege)
//In:	EventTable_new[]
//Out:EventTable_old[]
//***************************************************
void CopyTable(void)
{
	uint8_t i;
	ResetTable(OLD);//SH240426
	for(i=0;i<MAXEVENT;i++)
	{
		EventTable_old[i].Nr = EventTable_new[i].Nr;
		EventTable_old[i].cModus = EventTable_new[i].cModus;
		strcpy(EventTable_old[i].szGruppe, EventTable_new[i].szGruppe);
		strcpy(EventTable_old[i].szMelder, EventTable_new[i].szMelder);
		//in EventTable_old keine Texte da nur zum vergleichen
	}
	//
}

//***************************************************
//Funktion:	ResetTable()
//			EventTable_new/_old leeren
//In:	EventTable_new[] / EventTable_old[]
//Out:EventTable_new[] / EventTable_old[]
//***************************************************
void ResetTable(max_t table)
{
	uint8_t i;

	switch(table)
	{
	case	NEW	:// RESET Table new
		//CommTxString(COM1, "\tResetTable(new)");//
		for(i=0;i<MAXEVENT;i++)
			memset(&EventTable_new[i],0,sizeof(eventFieldNew_t));
		break;
	case	OLD	:// RESET Table old
		//CommTxString(COM1, "\tResetTable(old)");//
		for(i=0;i<MAXEVENT;i++)
			memset(&EventTable_old[i],0,sizeof(eventFieldOld_t));
		break;
	}
}




//***************************************************
//Funktion:	yte2Ascii()
//			1Byte hex->ASCII
//In:		b
//Out:	b (Rueckschreiben)
//***************************************************
void Byte2Ascii(uint8_t b)
{
	uint8_t hilf;

	hilf = b;
	hilf &= ~0x0f;
	hilf= hilf>>4;
	hilf = b;
	hilf &= ~0xf0;
}

//***************************************************
//Funktion:	Word2Ascii()
//			2Byte hex->ASCII
//In:		w
//Out:	w(Rueckschreiben
//***************************************************
void Word2Ascii( uint16_t w)
{
	uint16_t hilfw=0;
	uint8_t hilfb=0;

	//Hight
	hilfw = w;
	hilfw &= ~0x00ff;
	hilfw = hilfw >> 8;
	hilfb = hilfw;
	Byte2Ascii(hilfb);
	//Low
	hilfw = w;
	hilfw &= ~0xff00;
	hilfb = hilfw;
	Byte2Ascii(hilfb);
}

//***************************************************
//Funktion:	h2a()
//			hex->ASCII nur 0x00-0x0f -> '0'-'f'
//In:		b
//Out:	return
//***************************************************
uint8_t h2a(uint8_t b)
{
	switch (b)
	{
	case 0x00	:	return (0x30);	break;
	case 0x01	:	return (0x31);	break;
	case 0x02	:	return (0x32);	break;
	case 0x03	:	return (0x33);	break;
	case 0x04	:	return (0x34);	break;
	case 0x05	:	return (0x35);	break;
	case 0x06	:	return (0x36);	break;
	case 0x07	:	return (0x37);	break;
	case 0x08	:	return (0x38);	break;
	case 0x09	:	return (0x39);	break;
	case 0x0a	:	return (0x41);	break;
	case 0x0b	:	return (0x42);	break;
	case 0x0c	:	return (0x43);	break;
	case 0x0d	:	return (0x44);	break;
	case 0x0e	:	return (0x45);	break;
	case 0x0f	:	return (0x46);	break;
	default :										break;
	}
	return(0);
}

void ProcessFBF_Daitem(void)//Tastendruck in Array gefunden -> BMZ SH230726 neu
{
	extern uint8_t m_TimerBF_LedAkustikAb; //frontend.c
	uint8_t OutElement;
	uint8_t OutState;
	//static uint8_t test=0;
	/*
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		if( (OutElement == Taste_Akustik) || (OutElement == Taste_Alarmierung_Ab) )			//SH241017 SIT Taste SummerAb lange = Akustik stumm = Österreich "Taste_Alarmierung_Ab"
		{
			//nur T_DOWN (T-UP in 2sec-imer ausgeführt - nur TAstenbeleuchtung aus) Brandwarn
			if (OutState == T_DOWN)							 	// TR_ON
			{
				//CommTxString(COM1, "\nDait AkAb aus Arr an BMZ senden");//
				CanWriteSendBuffer(0x01, 0x3f, 0x00, 0x00, 0x00, 0x00, MBX_11);										// Akustik AB
				CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
			}
			//CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 raus: bei else "nix"/altes senden
		}
		if (OutElement == Taste_BMZ_Rueck)							// T_SYSTEM
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				//CommTxString(COM1, "\nDait BMZr aus Arr an BMZ senden");//
				CanWriteSendBuffer(0x0b, 0x09, 0x01, 0x03, 0x00, 0x00, MBX_11);										// RESET Alarm
				CanSendBuffer();	//MZ210226, send here the data by can bus
				CanWriteSendBuffer(0x0b, 0x09, 0x02, 0x03, 0x00, 0x00, MBX_12);										// RESET sonstiges
				CanSendBuffer();	//MZ210226, send here the data by can bus
				//FBFLed2Arr(T_SYSTEM, T_RESET);//SH210615 über Array senden
			}
		}
	}//if
	*/
	//SH250821 witch case fuer alle Tasten
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//TODO: BWA: Tasten die es nicht gibt: immer aus
		switch (OutElement)
		{
			case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
			//case Taste_Alarmierung_Ab:
											if (OutState == T_DOWN)
											{
												//CommTxString(COM1, "\nDait AkAb aus Arr an BMZ senden");//
												//auch Zentralensirene wenn aktiv!!

												//alle Test beenden(eigentlich nix getestet?! und Sirenen aus wo AL
												/*
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber.1 aus
												CanSendBuffer();
												*/
												CanWriteSendBuffer(0x01, 0x3f, 0x00, 0x00, 0x00, 0x00, MBX_10);										// Akustik AB = Sirenen aus wo AL
												CanSendBuffer();	//send here the data by can bus

												//FBFLed2Arr(LED_Alarmierung, tLED_OFF);//Alle sirenen ausschalten: wird versendet wenn "aus" von BMZ empfangen. Schon mal hier dass schneller(-> 2mal)
												ReStartTimer(m_TimerBF_LedAkustikAb); //LED in Taste bei Brandwarn nur kurz an SH251103 SH260424 nun automatisch
											}
											break;
/*/ test
			case Taste_Brandfall:	//Sirenen an/aus wo AL
											if (OutState == T_DOWN)//Sirenen aus wo AL
											{
												//CommTxString(COM1, "\n\nTaste BFS: Sirenen an: FISR");//
												//CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber Ber1 an ohne Summer VdS-A
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_12);//Test Signalgeber Ber1 an
												CanSendBuffer();
												//CanWriteSendBuffer8Bytes(	0x04, 0x61, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//zentralensirene schreiben geht nix
											}
											else//Sirenen an wo AL
											{
												//CommTxString(COM1, "\n\nTaste BFS: Sirenen aus ASIR");//
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Signalgeber Ber.1 aus
												CanSendBuffer();

											}
											break;
*/
			case Taste_BMZ_Rueck:							// T_SYSTEM
											if (OutState == T_DOWN)
											{
												//CommTxString(COM1, "\nDait BMZr aus Arr an BMZ senden");//

												//Sirenen aus: macht BMZ
												CanWriteSendBuffer(0x0b, 0x09, 0x01, 0x03, 0x00, 0x00, MBX_11);										// RESET Alarm
												CanSendBuffer();	//MZ210226, send here the data by can bus
												CanWriteSendBuffer(0x0b, 0x09, 0x02, 0x03, 0x00, 0x00, MBX_12);										// RESET sonstiges
												CanSendBuffer();	//MZ210226, send here the data by can bus
												//FBFLed2Arr(T_SYSTEM, T_RESET);//SH210615 über Array senden
											}
											break;
/*/test
			case Taste_UE_Ab://Sirenen abfragen
											if (OutState == T_DOWN)
											{
												//CommTxString(COM1, "\nDait UEab DOWN ISIR");// Sirenen abfragen
												//CanWriteSendBuffer(0x01, 0x3D, 0xff, 0x00, 0x00, 0x00, MBX_11);										// Sirenen abfragen
												//CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, MBX_11);//Test Signalgeber Ber1 an ohne Summer VdS-A
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, MBX_12);//Test Signalgeber Ber1 an mit/ohne Summer VdS-A kein Unterschied
												CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
											}
											if (OutState == T_UP)
											{
												CommTxString(COM1, "\nDait UEab UP Summer");// Sirenen abfragen
												//CanWriteSendBuffer(0x01, 0x3D, 0xff, 0x00, 0x00, 0x00, MBX_11);										// Sirenen abfragen
												CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Signalgeber Ber1 an ohne Summer VdS-A

												CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
											}

											break;
			case Taste_UE_Pruefen:
										if (OutState == T_DOWN)//Sirenen aus wo AL
										{
											//CommTxString(COM1, "\nDait UEp");//
											//CanWriteSendBuffer8Bytes(	0x02, 0x01, 0xFF, 0x02, 0x02, 0x02, 0x02, 0x00, MBX_11);//Test Signalgeber alle an - gibts alle??
											//CanWriteSendBuffer(0x01, 0x3f, 0x00, 0x00, 0x00, 0x00, MBX_11);										// alle Sirenen an wo Alarm
											//CanWriteSendBuffer8Bytes(	0x01, 0x3D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Abfrage Alarmierungseinrichtungen -> 01 3E...
											//CanWriteSendBuffer8Bytes(	0x04, 0x60, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//zentralensirene senden geht nix
											CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_11);//Test Signalgeber
											CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
										}
										else//Sirenen an wo AL
										{
											CommTxString(COM1, "\nDait UEpruef UP");//

											//CanWriteSendBuffer(0x01, 0x3f, 0xff, 0x00, 0x00, 0x00, MBX_11);										// alle Sirenen an wo Alarm
											//CanSendBuffer();	//MZ210226, send here the data by can bus SH240729 hier
										}
										break;
*/
			case Taste_Summer_Ab:
											summer_pressed();
											/*
												CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Relais4 einschalten
												CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Relais4 ausschalten
												CanSendBuffer();
											*/
											break;//SH250821
			//case Taste_Alarmierung_Ab:			// Sirene Austria: immer umschalten!
			default:
											printDbgLevelInt(DebugBmzIfInfo, "\n§ Diese Taste gibts nicht",OutElement ,2);
											//CommTxString(COM1,"Daitem FBF-Taste gibts nicht:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
		}//if

}


//----------------------------------------------------------------------
	/*DiagLED
	 * FAT6: SetLed(LED_DIAG2, tLED_OFF);
	 * SM4:    SetLed(LED_DIAG_CAN_GE, tLED_ON);//OK
	 * (LED64) SetLed(LED_DIAG_CAN_GN, tLED_ON);//OK
	 *
	 */
void CanTrafficRX(void)//CanReceiveId...() MBX2+3 empfang ausgewertet
{
	static uint8_t LedState=0;
//orangene LED blinkt = bei jedem Empfang
#ifdef deviceFAT6
		SetLed(LED_DIAG2, (zus_t)LedState);
#else
		SetLed(LED_DIAG_CAN_GE, (zus_t)LedState);
#endif
	LedState ^= 0x01;
}

void CanTrafficTX(void)//CanSendBuffer
{
	static uint8_t LedState=0;//tLED_ON=1, tLED_OFF=0
//grüne LED blinkt = bei jedem senden
#ifdef deviceFAT6
		//LetLed(LED_DIAG2, LedState); am FAT6 nur eine LED?! -> nur zum empfang genutzt
#else
		SetLed(LED_DIAG_CAN_GN, (zus_t)LedState);
#endif
	LedState ^= 0x01;
}

void SendSwitchSounder(void)//SH251219 ausgelagert: send an BMZ Sounder aktivieren/deaktivieren
{
	TimeTickSendSounder=0;//auf jeden Fall abgearbeitet
	 if(!sysconpro_config.AlarmierungSenden())//nicht in SysconPro aktiviert: eigentlich nie hier ankommen?!
	 {
		 Flag_IgnoreOwnCommand=false;
		 return;
	 }

	if(Flag_IgnoreOwnCommand) //return;//nicht eigene LED-Empfang nochmal auswerten){
	{
		printDbgLevel(DebugBmzIfInfo, "\n§ Send CAN Sirene:", "(Eigen-CMD ignorieren)");
		Flag_IgnoreOwnCommand=false;//nicht eigene LED-Empfang nochmal auswerten
		return;
	}

	//nur wenn StateAlertingOld != StateAlerting bereits geprueft bei start Timer
	if(StateAlerting==tLED_ON)//Sir an(Test weil nicht Eigenfeuer)
	{
		if( MsgAnz_AL && (EndeAlarm->msgSource == cMyAdr) )//eigenes Feuer
		{
			printDbgLevel(DebugBmzIfInfo, "\n§ Send CAN Sirene:", "EigenFeuer: anderer gesagt wieder sSir=ON(da wo Feuer)");
			CanWriteSendBuffer(0x01, 0x3f, 0xFF, 0x00, 0x00, 0x00, MBX_10);//sirenen an wo AL
			CanSendBuffer();	//send here the data by can bus
		}
		else
		{
			printDbgLevel(DebugBmzIfInfo, "\n§ Send CAN Sirene:", "FremdFeuer: Sir=ON(Rel.8)");
			/*/Sirenen in Testmodus:
			//Wenn eigener Alarm: Sirenen an von BMZ + in Testmodus!!
			//                                    FISIR
			//                          02    01  Ber   ASIR1 ASIR2 Blitz ISIR  Summer
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_12);//Test Signalgeber Ber1 an ohne Summer VdS-A
			CanSendBuffer();
		//erst mal nur Ber1 (bisher alles MBX11)
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x02, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_13);//Test Signalgeber Ber2 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x03, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_14);//Test Signalgeber Ber3 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x04, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_15);//Test Signalgeber Ber4 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_16);//Test Signalgeber Ber5 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x06, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_17);//Test Signalgeber Ber6 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x07, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_19);//Test Signalgeber Ber7 an
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x08, 0x01, 0x01, 0x01, 0x01, 0x01, MBX_20);//Test Signalgeber Ber8 an
			CanSendBuffer();*/
			 //Relais Testmodus:
			CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x08, 0x01, 0x00, 0x00, 0x00, 0x00, MBX_12);//Relais8 einschalten SH260324
			//CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Relais4 einschalten
			CanSendBuffer();

		}
		//else//AL ist von mir aber Befehl dass Sirenen an kam von anderem?!

	}
	else//Sir aus
	{
		if( MsgAnz_AL && (EndeAlarm->msgSource == cMyAdr) )//eignes Feuer
		{
			printDbgLevel(DebugBmzIfInfo, "\n§ Send CAN Sirene:", "EigenFeuer: Sir=OFF(da wo Feuer)");
			CanWriteSendBuffer(0x01, 0x3f, 0x00, 0x00, 0x00, 0x00, MBX_10);										// Akustik AB = Sirenen aus wo AL = Taste BF
			CanSendBuffer();	//send here the data by can bus
		}
		else//Sirenen waren im Test
		{
			printDbgLevel(DebugBmzIfInfo, "\n§ Send CAN Sirene:", "FremdFeuer: Sir=OFF(Rel.8)");

			//CanWriteSendBuffer8Bytes(	0x02, 0x01, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_13);//Test Signalgeber alle aus??? gibts alle?
			//CanWriteSendBuffer8Bytes(	0x02, 0x01, 0xFF, 0x02, 0x02, 0x02, 0x02, 0x02, MBX_11);//Test Signalgeber alle aus
			/*Test Signalgeber
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Signalgeber Ber.1 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_13);//Test Signalgeber Ber.2 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_14);//Test Signalgeber Ber.3 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_15);//Test Signalgeber Ber.4 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_16);//Test Signalgeber Ber.5 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_17);//Test Signalgeber Ber.6 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_19);//Test Signalgeber Ber.7 aus
			CanSendBuffer();
			CanWriteSendBuffer8Bytes(	0x02, 0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_20);//Test Signalgeber Ber.8 aus
			CanSendBuffer();*/
			//Relais Test:
			CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Relais8 ausschalten SH260324
			//CanWriteSendBuffer8Bytes(	0x02, 0x02, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, MBX_12);//Test Relais4 ausschalten
			CanSendBuffer();

		}

		//alle wieder einzeln oder:   ??
	}

}

#endif//ifdef BMZ_
