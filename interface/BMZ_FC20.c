/****************************************************************************************************************
*                                                                     																					*
*  FILE        :BMZ_FC20.c                                            																					*
*  SM4-Version :basierend auf der SM3-Version vom 21.10.21            																					*
*  DATE        :02.05.2022                                            																					*
*  DESCRIPTION :Auswertung Siemens Schnittstelle Bacnet               																					*
*  CPU TYPE    :H8/3052BF                                             																					*
*  Created			:Ch.K.                                             		 																					*
*  Angepasst		:M.S.                                             		 																					*
*  Rev.        :1.0                                       			   		 																					*
*  Copyright 2022 SCHRANER GmbH                                       																					*
*                                                                     																					*
*  CK170913 VOR-ALARM mit hinzu                                       																					*
*  SH170914 FallsSonderzeichen() Trennung Gross/Kleinbuchstaben Ver. o 																					*
*  CK180423 Send_M_DevinfoInit() auch FBF-B fuer Oesterreich moeglich    																				*
*	 SH190701 Sundersoftw.Augsburg"y"  Daten_2_Fat() Anzeige Automaltischer Melder/Handmelder in 1.Zeile 					*
*	 SH191001 Ver. q automatisch kleines SM3 "FBF aktiv" ignoriern		 																						*
*  SH191022 Ver. r Anzeige Meldertyp in Text1 bei Sonderoption8 = allgemeinfirmware uebernommen 								*
*  SH201001 Ver.z: FS20_2_FAT() Uniklinik-Regensburg Test: auch "MG" anstatt "Gruppe" - geht noch nicht nur "ABSCHALTUNG Melder" angezeigt aber keine GrNr*
*	 MS220502: Anpassung SM4																						 																					*
*  SH241204 UEP reaktiviert: Zwischenspeicher ob Taste gerade gedrueckt																					*
*  SH241212 struktur M_REQUEST->sM_REQUEST umbenannt, UEP return false wenn keine Aenderung											*
*  SH250617 fb20(text1) hinzu bevor Text1 beschreiben sonst fehlt "STÖRUNG" in Text1														*
*  MS250818 Unkritische Debug-Meldungen raus. Nach VdS wieder rein (Suchen nach &&& )														*
*  SH260303 Vers."b"nur noch ein Timer fuer senden, Senderoutine ausgelagert: aufgerufen aus ProcessBMZ und aus Timer(!kritisch!) als Notnagel antworten bei Debug*
*          -> Debug und FW-Update geht(bei FW-Update kann Verbindung zu BMZ abbrechen, bei Debug LED-FBF unzuverlaessig)
*  SH260416 Vers. "c" Meldet sich an Siemens je nachdem was fuer Geraete im UGIS vorhanden                      *
*  SH260420 MYDEVICE umbenannt in cMyDevice(kein define); Set_cMyDevice() weil zur Laufzeit aendern             *
*  SH260710 Send_M_DevinfoInit() ueberarbeitet und Initialisierungsstatus detailierter													*
*  SH260811 Systemabsch nur die vom FBF anzeigen: nicht aus Msg sondern aus FBF-LED generiert                   *
*  SH260817 vor MsgAdd() erst pruefen ob es die Msg schon gbt: MsgUpDate()		SH260910 wieder raussonst nur Textupdate*
*  SH260924 letzte Taste nach Unterbrechung wiederholen, Tasten/LEDs Zustand: Zahlen->enum(0x02->T_OFF)					*
*  SH260928 nach Unterbrechung und Init: alle Tasten erneut senden(LEDs kommen als sep. Datagr)									*
*  SH261028 Bugfix Taste senden nach Unterbrechung siehe Process_M_Request()																		*
*  SH261111 weitere nichtspeichernde Stoerung hinzu, Debugausgabe Events bei "DebugBmzIfDebug"									*
*  SH261125 Wenn CustText<25Zeichen und bei SysStoerungen in Zeile3 Eventtext
*                                                                     																					*
*  Meldegruppe max 11stellig "s_szMGFrei"                               																				*
***************************************************************************************************************/
//LEDs werden sep. als Nachricht = gibt kein Byte mit allen LED-Zustaendn
//TODO TimeOutTick nur ruecksetzen wenn Komm laeuft (nicht wenn andere angepollt)
/*Datagramm: "0x55 0xFF ... 0xFF" -> in buffer siehe seriell.c im RX-Interrupt; len=len+11
	55 FF 82 08 00 00 03 75 03 C6 4F 21 0D FF //len=3+11=14
	55 FF 80 01 00 00 00 B6 FF 								//len=0+ 9=11 Status nur len+9
	55 FF 89 FF 00 00 0C 8E 03 FF 4F 19 06 14 0F 39 0B 01 1B 00 6B 92 FF //len=12(0x0c)+11=23
*/
//Uhrsync alle 10min immer xx:x5
//Timing: Antwort an BMZ 5...75ms
//ab Dez25: Debug/Trace funktioniert. Sicherheitshalber bei Debug"debug mit maximaler Geschwindigkeit"
//Bei RX; Daten -> fc20_rx_buffer -> ReadTelegramm(): Wenn CS OK: copy-> BacDataRx. und to_process.isdone=false, Antwort festlegen und Send-Timer starten -> in ProcessBMZ() Antwort senden und auswerten...

//Todo:
//      alle wieviel ms kommt neues Datagr? -> mehrere verpasst?
//      oder "vergisst" Taste zu senden weil zwischendurch Poll geantwortet?? -> nein: BMZ schaltet Akab aber LED geht nicht an


/*
 in Interrupt-RX: Msg-Daten rauskopiern und in ProcessBMZ nur diese kopierten Daten auswerten. (Antwort festlegen und nach max. 60ms senden ohnehin drin)
Timeot Protokollbeschreibung: S. 14
*/
#include "init.h"
#ifdef BMZ_FC20

#include "BMZ_FC20.h"		
#include "BMZ_Interface.h"
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

#include "timer.h"
#include "seriell.h"
#include "meldungen.h"
#include "anzeige.h"			// MS220503
#include "utils.h"				// MS220510
#include "timeUTC.h"
#include "syscon.h"				// MS220502
#include "moduldata.h"		// MS220502
#include "timeUTC.h"
#include "rtc.h"
#include "strings.h"
#include "UGISbus.h"
#include "fbf.h"//isTaster...pressed

#ifdef deviceFBF_C
	#error "ERROR: FBF-C fuer Siemens noch nicht implementiert"
#endif


#pragma section DeviceInfo	// SAFC201f
const unsigned char devProt[4] = "PRO ";
const unsigned char devFab[5] = "SIEM ";
const unsigned char devBMZ[5] = "FC20 ";
const unsigned char devVer[1] = "c";
//const unsigned char devVer[1] = "z";//test erdschluss
const uint8_t LicenceBmzBit = 5;			 			// 5      Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

typedef enum telegram_indices {
	preamble1_idx       = 0,
	preamble2_idx       = 1,
	frametype_idx       = 2,
	dest_addr_idx       = 3,
	src_addr_idx        = 4,
	header_high_len_idx = 5,
	header_low_len_idx  = 6,
	header_crc_idx      = 7,
	data_start_idx      = 8,
	msg_info_idx        = 8,
	pdu_type_idx        = 9,
	msg_id_idx          = 10,
	segment_id_idx      = 11,
	data_high_len_idx   = 12,
	data_low_len_idx    = 13
} telegram_indices_t;

typedef enum PDU		// enum für PDU-Typen
{
	NAN       = 0,
	CONFIG		= 1,
	CONFIRM		= 2,
	DEVINFO		= 3,
	UGA				= 12,
	UGACTRL		= 13,
	INCIDENT	= 14,
	REQUEST		= 15,
	STATE			= 16,
	SYNC			= 17,
} PDU_t;

//----------------------------------------------------------------------- M_INCIDENT Property List
enum PROPERTY_ID {
	ELEMID		= 0x00,
	ELEMADDR	= 0x01,
	ELEMCAT		= 0x02,
	ELEMTEXT	= 0x03,
	PLANNUM		= 0x04,
	CHILDADDR = 0x05,
	EVTTEXT		= 0x06,
	CUSTTEXT	= 0x07,
} PROP_ID;

//----------------------------------------------------------------------- M_INCIDENT EVENT CATEGORY
enum INCIDENT_EVENT_CATEGORY {
	T_ALARM_FIRE_MANUAL						= 20101,
	T_ALARM_FIRE_AUTOMATIC_OTHER	= 3010101,
	T_ALARM_FIRE_EXTRELEASED			= 1010101,			// 0F69B5
	T_ALARM_FIRE_AUTOMATIC_FIRST	= 4010101,			// 3D3075
	//T_ALARM_FIRE_PROGRAMMABLE		= 6010101,			// 5664F5 SH190701 hinzu Automatic Alarm used for Australia
	//T_ALARM_FIRE_WATERFLOW			= 40101,				// 009CA5 SH190701 hinzu Loeschanlage??
	//T_ALARM_GAS_CO							= 10201,				// 0027D9 SH190701 hinzu Gas/CO) alarm Loeschanlage??
	T_PREALARM_FIRE								= 102,					// 000066		VORALARM
	T_ACTIV_OTHER									= 608,					// 000260
	T_TEST_MODE_DETECTOR					= 10106,				// 00277A		TEST MODUS / REVISION
	T_TEST_ACTIVATION_OTHER				= 30206,				// 0075FE
	T_FAULT_BATTERY								= 104,					// 000068		SYSTEMSTOERUNGEN
	T_FAULT_MAINS									= 204,					// 0000CC
	T_FAULT_EMERGENCYPOWER				= 304,					// 00012C
	T_FAULT_OTHER									= 704,					// 0002C0		STOERUNGEN "Stoerung Subsystem"
	T_ISOL_FIRERELATED						= 105,					// 000069		ABSCHALTUNGEN
	T_ISOL_OTHER									= 805,					// 000325
	T_ISOL_SOUNDERRELATED					= 705,					// 0002C1
	T_ISOL_TEMPORARY							= 905,					// 000389		R&S 20.02.1017
	T_TECHNICAL_SABOTAGE					= 107,					// 00006B
	T_TECHNICAL_OTHER							= 907,					// 00038B
	T_TECHNICAL_PROGRAMMABLE			= 807,					// 000327 "Technische Meldung" -> Stoerung
	T_TECHNICAL_PROGRAMMABLE2			= 1207,					// 0004B7 SH261111 "Störung nicht speichernd" -> Stoerung
	T_FAULT_EARTH									= 1004,					// 0003EC MS220519: hinzugefügt
//---------------------------------------------------------------------------------		nicht benötigt getestet
	//T_VERIFICATION_ALARM_FIRE			= 10103,				// 002777
	//T_ACTIVE_UNCONFIRMED					= 408,					// 000198
	//T_VERIFICATION_FAULT					= 303,					// 00012F	//
	//T_INFO_SYSTEM									= 409,					// 000199
	//T_INFO_OPMODE_UNMANNED				= 20109,				// 004E8D
	//T_INFO_ACCESS_LEVEL30					= 40609,				// 009EA1
} EVENT_CAT;

//----------------------------------------------------------------------- M_INCIDENT TAG
enum INCIDENT_STATE {
	T_PRESENT = 0x00,
	T_UNACKED =	0x01,
	T_ACKED		=	0x02,
	T_UNRESET = 0x03,
	T_GONE		= 0x04,
} INCID_STAT;

enum DEVINFO_STATE {			// auch genutzt: M_DEVINFO[10] =
	T_STATE_INIT		= 0x00,	//INIT an Siemns gesendet
	T_STATE_READY		= 0x01,	//READY an Siemns gesendet
	T_STATE_RUNNING = 0x02,	//RUNNING an Siemns gesendet
	//T_STATE_READY2 = 0xEF,	//SH260710 hinzu???
	T_STATE_UNKNOWN = 0xFF, //SH260710 hinzu: nachdem Gerät initialisiert aber noch nix an BMZ gesendet
//} DEVINFO_STAT;
}State_bacnet_initialised;//SH260710 eigner Status genauer(bisher b_bacnet_initialised=true/false

enum FBF_COMMAND {//SH260924 hinzu fuer setTasterBytes()
	T_EXTING		= 0x00,
	T_FIRECTRL 	= 0x01,
	T_RTFIRE		= 0x02,
	T_SOUNDER		= 0x03,
	T_SYSTEM		= 0x04,
	TR_OFF			= 0x00, //Taste
	T_OFF				= 0x02, //LEDs
	T_ACTIVE		= 0x00, //Led
	TR_ON				= 0x01, //Taste
	T_ON				= 0x03, //LEDs
	T_INACTIVE	= 0x01, //LEDs
	TR_TEST			= 0x02, //TAste
	TR_RESET		= 0x03, //Taste
	T_RESET			= 0x05, //LED BMZr
	T_ALARM			= 0x04	//BMZr LED
}FBF_CMD;

enum DEVINFO_DEVICE_TYPE {
	T_FATDE			= 0x04,		// Device Type fuer Device Info Nachrichten
	T_FATFBFDE	= 0x05,		// Device Type fuer Device Info Nachrichten
	T_FBFAT			= 0x06,		// Device Type fuer Device Info Nachrichten
	T_FBFDE			= 0x07,		// Device Type fuer Device Info Nachrichten
	//gibt noch weitere(NL, FR, ...)... siehe Protokollbeschreibung 2.4.7.3 M_DEVICEINFO
} cMyDevice = T_FATDE;

enum DEVINFO_TAG {
	T_TAG_GET		= 0x00,
	T_TAG_DATA	= 0x01,
} DEVINFO_TAG;

enum msg_to_send {
	nothing,
	devinfo,
	ruhe,
	confirm_positive,
	confirm_negative,
	bacnet_ruhe,
} msg_to_send = nothing;

const char * const s_msg_to_send[] = {
		[nothing] = "nothing",
		[devinfo] = "devinfo",
		[ruhe] = "ruhe",
		[confirm_positive] = "confirm ack",
		[confirm_negative] = "confirm nak",
		[bacnet_ruhe] = "bacnet_ruhe",
};

struct set_time {
	bool to_be_done;
	unsigned char s_data[5];
} set_time = {false, {0}};

volatile struct to_process {
	PDU_t pdu_type;
	bool is_done;
	bool sync_pending;
} to_process = {NAN, true, false};

enum print_type {
	hex,
	dec,
	str,
};
struct to_print {
	bool something;
	enum print_type type;
	t_DebugLevel level;
	char text1[51];
	char text2[51];
	int num;
} to_print = { false, str, DebugAlways, {0} , {0}, 0 };

struct BAC_HEADER {
	unsigned char c_frametype;
	unsigned char c_destaddr;
	unsigned char c_srcaddr;
	union hdr_length {
		struct c_hdr_length {
			uint8_t high;
			uint8_t low;
		} c_length;
		uint16_t i_length;
	} length;
  unsigned char c_bac_crc;
}; 

struct BAC_DATA {
  unsigned char c_msg_info;
  unsigned char c_PDU_type;
  unsigned char c_msg_id;
  union dta_length {
  	struct c_dta_length {
  		uint8_t high;
  		uint8_t low;
  	} c_length;
  	uint16_t i_length;
  } length;
  unsigned char s_body[459 + 6];		  // MS230814: maximale Länge von Data + Dataheader
  union crc {
  	struct c_crc {
  		uint8_t low;
  		uint8_t high;
  	} c_crc;
  	uint16_t i_crc;
  } crc;
};  

struct M_STATE
{
	unsigned char c_BMZ_element;	// Nummer des Elements, die die BMZ schickt
	unsigned char c_BMZ_state;		// Nummer des Status, den die BMZ schickt
	unsigned char c_FBF_element;	// Nummer des entsprechenden Elements auf dem FBF
	unsigned char c_FBF_state;		// Nummer des entsprechenden Status auf dem FBF
};	

struct sM_REQUEST
{
	unsigned char c_BMZ_element;	// Nummer des Elements, die an die BMZ geschickt werden soll
	unsigned char c_BMZ_state;		// Nummer des Status, der an die BMZ geschickt werden soll
	unsigned char c_FBF_element;	// Nummer des Elements des FBF
	unsigned char c_FBF_state;		// Nummer des Status des FBF
};	

struct M_INCIDENT
{
	unsigned char s_laenge[2];
	unsigned char c_state;
	unsigned char s_id[8];
	union time {
		unsigned char s_time[8];
		uint64_t ll_time;
	} time;
	union event {
		unsigned char s_event[4];
		uint32_t l_event;
	} event;
	unsigned char c_property_length;
	unsigned char s_property_list[255];
	unsigned char s_elem_id[8];
	unsigned char s_elem_addr[16];
	unsigned char c_elem_addr_len;
	union elem_cat {
		unsigned char s_elem_cat[4];
		uint32_t i_elem_cat;
	} elem_cat;
	unsigned char s_elem_text[21];
	unsigned char c_elem_text_len;
	// child_addr wird als 4 byte uebergeben. Wir benötigen aber nur untere zwei, deshalb noch i_high und i_low
	union child_addr {
		unsigned char s_child_addr[4];
		union i_child_addr {
			uint32_t l_child_addr;
			struct high_low_child_addr {
				uint16_t i_high;
				uint16_t i_low;
			} high_low_child_addr;
		} i_child_addr;
	} child_addr;
	unsigned char s_event_text[41];
	unsigned char c_event_text_len;
	unsigned char s_cust_text[41];
	unsigned char c_cust_text_len;
	unsigned char b_DIN;
	char					s_szMGFrei[12];
	char					s_szMDFrei[4];
};


union DATA_CHECKSUM {
	struct c_checksum {
		unsigned char high;
		unsigned char low;
	} c_chcksm;
	uint16_t i_chcksm;
} data_chcksm;

const unsigned char NOTDIN                = 0x00;
const unsigned char	ISTDIN                = 0x01;
const unsigned char BMZ_ADDR		          = 0x00;	// Adresse der BMZ
const unsigned char CONFIRMATION_EXPECTED = 0x10;		// Zum Prüfen des Confirmation needed flags in MsgInfo eines UFP ADPUs

com_t					 COM_BMZ = COM0;
unsigned char  m_Timer_BMZ;//1sec -> OnTimerBMZ() -> TimeOutTick++ ->Leitungsstoerung
unsigned char  m_Timer_send;//5ms -> OnTimerSend()
uint8_t TimeTickSend=0;
uint8_t	TimeOutTick;			// Counter Timer fuer Leitungsstoerung(bei Empfang =0) //SH260924 uint16_t->uint8_t weil Secundenzaehler
uint8_t TimeGap=0;//SH260924 hinzu: war Unterbrechung: Taste nochmal senden
struct MELDUNG FS20Msg;

unsigned char Header[7]			= {0x55,0xff,0x81,0x00,0x01,0x00,0x0a};
unsigned char M_DEVINFO[11] = {0x02,0x03,0x01,0x00,0x00,0x05,0x01,0x00,0x07,0x01,0x01};
unsigned char M_CONFIRM[9] 	= {0x02,0x02,0x03,0x00,0x00,0x03,0x00, 0x00, 0x00};			// Länge 9
unsigned char M_REQUEST[8]	=	{0x12,0x0f,0x00,0x00,0x00,0x02,0x02,0x02};					// Länge 8
unsigned char M_CONFIG[7] 	= {0x02,0x01,0x00,0x00,0x00,0x01,0x00};

struct BAC_HEADER	BacHeaderRx;
struct BAC_DATA		BacDataRx;
struct M_STATE		m_State;
struct M_INCIDENT m_Incident;
struct sM_REQUEST	m_Request;

// Zähler für msg-id an BMZ
unsigned char c_msg_id_fat2bmz     = 0x01;
//DEVINFO_STAT State_bacnet_initialised = 0;//SH260710 erweitert: 0=nicht initialisiert; 1 INIT wurde gesendet; 2=READY wurde gesendet; 3=RUNNING
unsigned char c_bacnet_busaddr     = 0x00;
extern struct rx_buffer fc20_rx_buffer;//seriell.c

// Prototypen
//void OnTimerSendTimeout();
void OnTimerSend();
void InitBMZ_FC20(void);
void ProcessBMZ_FC20(void);
unsigned char GetHeaderChecksum(int16_t i_from, int16_t i_to, unsigned char *s_header);
unsigned char CRC_Header(unsigned char c_data_val, unsigned char c_crc_val);
int16_t GetDataChecksum(int16_t i_from, int16_t i_to, unsigned char *s_data);
uint16_t CRC_Data(unsigned char c_data_val, uint16_t i_crc_val);
bool Process_M_Request(void);
void ProcessBacnetRuhe(void);
bool ProcessPropertyList(unsigned char c_num_properties);
bool GetProperty(unsigned char *c_property_pos);
void Send_M_DevinfoInit(void);
void Send_M_Confirm(bool is_positive);
void Send_M_Request(unsigned char c_element, unsigned char c_request);
void SendRuhe(void);
void setLEDBytes(struct M_STATE *m);
bool setTasterBytes(struct sM_REQUEST *m);		// gibt false zurück, falls Taste BMZ rücksetzen losgelassen wurde, sonst true
void ProcessSonderzeichen(unsigned char *s_buf);
void printASAP(t_DebugLevel level, enum print_type type, int num, char *text1, char *text2);
void FS20_2_FAT(void);											//Meldung erstellen
void Daten_2_Fat(void);											//Text hinzu
void ClearText(void);
unsigned char IstDinFC20(void);
void FallsDin(void);												//Bearbeitung Text1 erste 5 Zeichen??
void ConvertElemaddr2MgMd(void);
void CopyIdent2MgMd(void);
unsigned char GetFS20Addr(void);
void SetTime(struct set_time *st);
long GetTimeStamp(tmUnix_t fs20_time);   // UTC-FC20-Zeit -> lokaler Msg-Timestamp
void ReadTelegram(struct rx_buffer *rx_buf);//aufgerufen, wenn Telegramm interruptbasiert fertig empfangen wurde
void TimeToSendBmz(void);//SH260303 ausgelagert aus ProcessBMZ()
void Set_cMyDevice(void);//Geraetetyp an Siemens(MYDEVICE) setzen nach Geraetetypen im UGIS
void GenerateMsgFromLed (unsigned char InElement, unsigned char InState);//Msg erzeugen aus FBF-LED
void SendSoon(enum msg_to_send type);
//void MsgAdd_FC20(MELDUNG_T NewMsg);//SH260817 erst pruefen ob Msg existiert: aendern/updaten oder neu erstellen
//-----------------------------------------------------------------------

void InitBMZInfo(void) {
	//strcpy(szBMZTyp,"SIEMENS Fx20xx      ");
	switch(cMyDevice)//SH160416
	{
		case T_FATDE: 		strcpy(szBMZTyp,"SIEMENS FC20 FATDE  "); break;
		case T_FBFDE: 		strcpy(szBMZTyp,"SIEMENS FC20 FBFDE  "); break;
		case T_FATFBFDE: 	strcpy(szBMZTyp,"SIEMENS FC20 FATFBFD"); break;
		case T_FBFAT: 		strcpy(szBMZTyp,"SIEMENS FC20 FBF-C  "); break;
		default: 		 			strcpy(szBMZTyp,"SIEMENS FC20 ????   "); break;
	}
	//CommTxString(COM1, "\t\tcMyDevice,UgisDeviceContent:");CommTxChar(COM1, cMyDevice);CommTxChar(COM1, UgisDeviceContent);//
}

void InitBMZ(void) {
	InitMsg(&FS20Msg);	
	InitBMZ_FC20();
	InitBMZInfo();
}

void ProcessBMZ(void) {
	ProcessBMZ_FC20();//etwas senden?
}

// jede Sekunde
void OnTimerBMZ(void) {
	static uint8_t LtgStoe=false;//SH250113 einmalig

	if (TimeOutTick < 35)			// Leitungsstoerung
		TimeOutTick++;
	//TimeOutTick=0 bei Empfang und CS==OK
	if(TimeOutTick>1)TimeGap=TimeOutTick;//SH260924 kurze Unterbrechung: Taste nicht gesendet?

	if (TimeOutTick > 30)			// Leitungsstoerung  SH260708 nach Doku: 30sec (war 20sec)
	{
		if(LtgStoe==false)
		{
			LeitungsstoerungOn();
			//CommTxString(COM1, "\tLtgStoerungBMZ ON");//
			LtgStoe=true;
		}
	}
	else
	{
		if(LtgStoe==true)
		{
			LeitungsstoerungOff();
			//CommTxString(COM1, "\tLtgStoerungBMZ OFF");//
			LtgStoe=false;
		}
	}
} 

unsigned char GetFS20Addr(void)
{
	return (deviceConfig->cBmzAdr == 0xFF)
			? 0x00
			: deviceConfig->cBmzAdr;
}

void InitBMZ_FC20(void)
{   
	COM_BMZ              = COM0;
	TimeOutTick          = 0;
	data_chcksm.i_chcksm = 0;
	//m_Timer_SendTimeout  = SetTimer(75, OnTimerSendTimeout);
 	m_Timer_BMZ          = SetTimer(1000, OnTimerBMZ); 		// Timer alle 1sec -> 20sec Leitungsstoerung
 	m_Timer_send         = SetTimer(10, OnTimerSend);//10ms
 	TimeTickSend=0;
 	StoppTimer(m_Timer_send);
 	InitCom(COM_BMZ, br9600, paNone, db8, sb1);
 	//InitCom(COM7, br19200, paNone, db8, sb1);//
	c_bacnet_busaddr     = GetFS20Addr();
  if (!c_bacnet_busaddr)
		c_bacnet_busaddr = 1;
  State_bacnet_initialised = T_STATE_UNKNOWN;//noch nicht initialisiert
	ClearText();

	// Ich bin ein ... -> an BMZ gesendet bei Send_M_DevinfoInit(); SH260303: Ob FBF-Befehle zu behandeln auskommentiert->immer -> bei if deviceConfig hinzu

	//SH260416 nun automatisch erkannt was für Geräte im UGISBus
	//derzeit Standard FAT = auch SIT/Webacc = kann keine FBF-Befehle(Sirenen ab  bei opt. lange Summer ab) falls kein FBF/FBT im Bus ist
	Set_cMyDevice();
	//VdS: in Set_cMyDevice fix auf FATFBFDE

	/* alt - fix
	if (myDevice == devFBF_FT)		// FIXME: Falls noetig, dann bei FBF noch wenn GeraetHatFBF, dann FATFBF, sonst FAT.
		cMyDevice = T_FBFDE;
	else if (myDevice == devFBT_FT)
		cMyDevice = T_FATFBFDE;
	else if (myDevice == devFAT_FT)
		cMyDevice = T_FATDE;
	// Wenn standalone SM4 (vermutlich als Master), dann je nach Geraet hat FBF FATFBF oder nur FAT nehmen. FBF-C, SIT und Co. hier noch ignoriert TODO
	else if (sysconpro_config.GeraetHatFBF())//SIT/WA mit FBF aktiv
		cMyDevice = T_FATFBFDE;
	else
		cMyDevice = T_FATDE;
	//TODO FBF-C = "T_FBFAT" - noch nicht getestet! Sirenensteuerung??
	*/

	//Init Buffer(in seriell.c) SH250116
	fc20_rx_buffer.idx=0;//uint16_t
	memset(fc20_rx_buffer.bytes,0,sizeof(fc20_rx_buffer.bytes));//467Bytes

	//SH260928 alle Taste sind neu:
	//if(sysconpro_config.BMZSchnittstelleAktiv()) sonst waer ich nicht hier
	//for(i=0;i<10;i++)	SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, ON);	  nur letzte Taste...
	if(isTasterBFSAbPressed) FBFKey2Arr(Taste_Brandfall, T_DOWN, false);//als neu aber nicht im UGIS verteilen SH260928
	else FBFKey2Arr(Taste_Brandfall, T_UP, false);
	if(isTasterAkustikAbPressed)FBFKey2Arr(Taste_Akustik, T_DOWN, false);
	else FBFKey2Arr(Taste_Akustik, T_UP, false);
	if(isTasterUEEAbPressed)FBFKey2Arr(Taste_UE_Ab, T_DOWN, false);
	else FBFKey2Arr(Taste_UE_Ab, T_UP, false);
		//LEDs kommen als sep. Nachricht wenn Schnittstelle initialisiert...
}

void Set_cMyDevice(void)//Geraetetyp an Siemens(MYDEVICE) setzen nach Geraetetypen im UGIS
{
	static uint8_t OldUgisDeviceContent=0xFF;//ungueltig
	//UgisDeviceContent nur einmalig bei Modulstart gesetzt und nach 10sec(inkl. andere Geräte im UGISBus)
	//-> Am Anfang kann ich nur eigenen Typ an Siemens senden _ falls andere im UGIS: neuer Content nach InitUGIS
	//wenn spaet Tln hinzu oder Adresse Typ geaendert: muss alle Module RESET dass aktuelle Content an Siemens

	if(OldUgisDeviceContent != UgisDeviceContent) //geaendert
	{
		switch(UgisDeviceContent)
			{
				case 1: cMyDevice = T_FATDE; break;//nur FATs
				case 2: cMyDevice = T_FBFDE; break;//nur FBFs
				case 3: cMyDevice = T_FATFBFDE; break;//nur FATs & FBFs / FBTs
				//case ??: cMyDevice = T_FBFAT; break;//nur FBF-B/C
				default: cMyDevice = T_FATDE; break;//nur FATs weil ungueltig
			}
		//UgisDeviceContent=3;cMyDevice = T_FATFBFDE;//VdS Version 06c01: immer als FAT/FBF ###
		InitBMZInfo();//Text bei Debug
		OldUgisDeviceContent = UgisDeviceContent;//SH261111
	}
}

void OnTimerSend()//alle 10ms
{
	TimeTickSend+=10;//ms seit Datagrammempfang: Antwort in 5...75ms

	if( TimeTickSend>59 )//60ms = auf letzten Druecker - falls noch nicht aus ProcessBMZ()
		TimeToSendBmz();//SH260303 im Timer(Interrupt) zumindest senden (Auswertung dann in ProcessBMZ)
		//wenn zu kurz(<20): geht kein Debug-start

	if(TimeTickSend>75)//80ms = 15*5ms=75ms = Timeot -> ERROR Senden abbrechen
	{
		//CommTxChar(COM7, 'X');//
		msg_to_send = nothing;//zu spaet
		StoppTimer(m_Timer_send);
		TimeTickSend=0;
	}
}
/*
void OnTimerSend() {//nix tun - wird abgefragt ob abgelaufen
	StoppTimer(m_Timer_send);

}
*/
//----------------------------------------------------------------------- CRC 8
unsigned char CRC_Header(unsigned char c_data_val, unsigned char c_crc_val)
{
  uint16_t i_crc;
  
  i_crc = c_crc_val ^ c_data_val;
  i_crc = i_crc ^ (i_crc << 1) ^ (i_crc << 2) ^ (i_crc << 3)
      ^ (i_crc << 4) ^ (i_crc << 5) ^ (i_crc << 6) ^ (i_crc << 7);
  return (i_crc & 0xfe) ^ ((i_crc >> 8) & 1);
}
//----------------------------------------------------------------------- CRC 16 nach IBM-SDLC, Startwert 0xffff
uint16_t CRC_Data(unsigned char c_data_val, uint16_t i_crc_val)
{
  uint16_t i_crc_low;
  
  i_crc_low = (i_crc_val & 0xff) ^ c_data_val;
  return (i_crc_val >> 8) ^ (i_crc_low << 8) ^ (i_crc_low << 3)
         ^ (i_crc_low << 12) ^ (i_crc_low >> 4) ^ (i_crc_low & 0x0f)
         ^ ((i_crc_low & 0x0f) << 7);
}

void printASAP(t_DebugLevel level, enum print_type type, int num, char *text1, char *text2) {
	strncpy(to_print.text1, text1, 50);
	to_print.level = level;
	to_print.type = type;
	switch (type) {
		case hex:
		case dec:
			to_print.num = num;
			break;
		case str:
			strncpy(to_print.text2, text2, 50);
			break;
	}
	to_print.something = true;
}

void SetTime(struct set_time *st) {
	char s_time[] = {"xx.xx.20xx xx:xx:04"};                // Sekunden fuer Umrechnung noetig. Werden aber nicht mitgesendet, deshalb auf 4 setzen (4s Verzoegerung erwartet).
	char s_buf[3] = {0};

	// Stunde
	if (st->s_data[3] > 23)
		return;
	itoa_2(st->s_data[3], s_buf);
	strncpy(&s_time[11], s_buf, 2);

	// Minute
	if (st->s_data[4] > 59)
		return;
	itoa_2(st->s_data[4], s_buf);
	strncpy(&s_time[14], s_buf, 2);

	// Tag
	if (st->s_data[2] > 31)
		return;
	itoa_2(st->s_data[2], s_buf);
	strncpy(&s_time[0], s_buf, 2);

	// Monat
	if (st->s_data[1] > 12)
		return;
	itoa_2(st->s_data[1], s_buf);
	strncpy(&s_time[3], s_buf, 2);

	// Jahr
	itoa_2(st->s_data[0], s_buf);
	strncpy(&s_time[8], s_buf, 2);

	// string -> tmUnix_t
	tmUnix_t utc_tmUnix_t = GetUxTimeFromStr(s_time);
	// tmUnix_t -> tm_t
	tm_t buf_tm_t;
	GetDtFromUxTime(&utc_tmUnix_t, &buf_tm_t);
	// UTC tm_t -> local tm_t
	UTC2local(&buf_tm_t);						// von Zentrale kommt UTC-Zeit -> in lokal umrechnen
	// local tm_t -> local tmUnix_t
	SetTimeFromBMZ(GetUxTimeFromDt(&buf_tm_t));   // wird in rtc.h entschieden ob die Uhrzeit genutzt wird (je nach Syscon-Option)
	st->to_be_done = false;
}

int16_t GetDataChecksum(int16_t i_from, int16_t i_to, unsigned char *s_data)
{
	int16_t i;
	int16_t i_chcksm = 0xffff;

	for (i = i_from; i <= i_to; i++)
		i_chcksm = CRC_Data(s_data[i], i_chcksm);

	i_chcksm ^= 0xffff;
	return i_chcksm;
}

unsigned char GetHeaderChecksum(int16_t i_from, int16_t i_to, unsigned char *s_header)
{
	int16_t i;
	unsigned char c_chcksm = 0xff;
	
	for (i = i_from; i <= i_to; i++)
		c_chcksm = CRC_Header(s_header[i], c_chcksm);

	c_chcksm ^= 0xff;

	return c_chcksm;
}

void ProcessBacnetRuhe(void)
{
	if (State_bacnet_initialised==T_STATE_RUNNING)//Ruhe oder FBF-Taste senden
	{
		if (!Process_M_Request())//gerade keine neue Taste an BMZ zu senden
			SendRuhe();
		//else: Taste bereits in Process_M_Request() sofort gesendet
	}
	else//Neustart an BMZ signalisieren
	{
		Send_M_DevinfoInit();
		//CommTxString(COM1, "\t\tPBR_In");//
		//FBFStatus = false; SH260420 raus: Variable FBFStatus nie gesetzt
	}
}

//----------------------------------------------------------------------- M_RUHE
void SendRuhe(void)
{
  int16_t i;
	Header[src_addr_idx]        = c_bacnet_busaddr;
  Header[dest_addr_idx]       = BMZ_ADDR;
  Header[header_high_len_idx] = 0x00;
  Header[header_low_len_idx]  = 0x00;
	uint8_t c_header_chcksm     = GetHeaderChecksum(frametype_idx, header_low_len_idx, Header);

  for (i = 0; i < 7; i++)
    CommTxChar(COM_BMZ, Header[i]); 
  CommTxChar(COM_BMZ, c_header_chcksm);  
  CommTxChar(COM_BMZ, 0xff);					// pad
}

//----------------------------------------------------------------------- M_DEVINFO
void Send_M_DevinfoInit(void)//Status UNKNOWN->INIT->READY
{
  int16_t i;
  static uint8_t cCount=0;//jeden Status mehrfach übermitteln
	
  Header[src_addr_idx]       = c_bacnet_busaddr;
	Header[header_low_len_idx] = 0x0b;
	uint8_t c_header_chcksm     = GetHeaderChecksum(frametype_idx, header_low_len_idx, Header);
  M_DEVINFO[2] = c_msg_id_fat2bmz++;		// MsgId

  if (State_bacnet_initialised != T_STATE_RUNNING)
  {
		M_DEVINFO[7]	= 0x00;								// Request ID
		cCount++;

		switch(State_bacnet_initialised)//SH260710
    {
    case T_STATE_UNKNOWN: //CommTxString(COM1, "INIT");//
											M_DEVINFO[10] = T_STATE_INIT;
											if(cCount>4)State_bacnet_initialised=T_STATE_INIT;
											break;
    case T_STATE_INIT: //CommTxString(COM1, "RDY");//
											M_DEVINFO[10] = T_STATE_READY;
											if(cCount>14)State_bacnet_initialised=T_STATE_READY;
											//for(i=0;i<10;i++)	SetByte(&ArrFBFData[i].FBFOutProcess, BMZ_Local, ON);	  nur letzte Taste noch drin...
											//CommTxString(COM1, "\t\tFC20 DevInit isTaster:");CommTxChar(COM1, isTasterAkustikAbPressed);CommTxChar(COM1, isTasterUEEAbPressed);CommTxChar(COM1,isTasterBFSAbPressed );//
											if(isTasterBFSAbPressed) FBFKey2Arr(Taste_Brandfall, T_DOWN, false);//als neu aber nicht im UGIS verteilen SH260928
											else FBFKey2Arr(Taste_Brandfall, T_UP, false);
											if(isTasterAkustikAbPressed)FBFKey2Arr(Taste_Akustik, T_DOWN, false);
											else FBFKey2Arr(Taste_Akustik, T_UP, false);
											if(isTasterUEEAbPressed)FBFKey2Arr(Taste_UE_Ab, T_DOWN, false);
											else FBFKey2Arr(Taste_UE_Ab, T_UP, false);
											//LEDs kommen als sep. Nachricht wenn Schnittstelle initialisiert...
											break;
    case T_STATE_READY: //CommTxString(COM1, "RDY2");//
											M_DEVINFO[10] = T_STATE_RUNNING;
											if(cCount>16)State_bacnet_initialised=T_STATE_RUNNING;//T_STATE_READY2;
											break;
    default:					//CommTxString(COM1, "\tERR");//ERROR = unbekannter Status
											//M_DEVINFO[10] = T_STATE_???;//nochmal los
											State_bacnet_initialised=T_STATE_UNKNOWN;//next: send INIT
											break;
    }
  }
  else//State_bacnet_initialised == T_STATE_RUNNING
  {
  	//CommTxString(COM1, "\tRUN2???");//
  	//hier wenn explizit Send_M_DevinfoInit() aufgerufen oder msg_to_send=devinfo bzw. SendSoon(devinfo)
  	M_DEVINFO[7]	= BacDataRx.c_msg_id;	// Request ID
		M_DEVINFO[10] = T_STATE_RUNNING;					// State
		//CommTxString(COM1, " RUN");//
  } 

  M_DEVINFO[8] = cMyDevice;   // DM260316
	data_chcksm.i_chcksm = GetDataChecksum(0, 10, M_DEVINFO);

	//senden
  for (i = 0; i < 7; i++)
    CommTxChar(COM_BMZ, Header[i]);
  CommTxChar(COM_BMZ, c_header_chcksm);    
  for (i = 0; i < 11; i++)
    CommTxChar(COM_BMZ, M_DEVINFO[i]);
  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.low);
  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.high);
  CommTxChar(COM_BMZ, 0xff);  
}

//----------------------------------------------------------------------- M_CONFIRM
void Send_M_Confirm(bool is_positive)
{
	// Zentrale sendet Telegramme nur 4 Mal, wenn sie eine negative Antwort erhalten hat.
	// Es entsteht also kein Endless-Loop

  int16_t i;

	Header[src_addr_idx]       = c_bacnet_busaddr;
  Header[header_low_len_idx] = 0x09;

	uint8_t c_header_chcksm     = GetHeaderChecksum(frametype_idx, header_low_len_idx, Header);

  M_CONFIRM[2] = c_msg_id_fat2bmz++;		// msg id
  M_CONFIRM[6] = BacDataRx.c_msg_id;		// msg id to be confirmed
  if (is_positive) {
  	M_CONFIRM[8] = 0x00;
  } else {
  	M_CONFIRM[8] = 0x01;
  	printASAP(DebugError, str, 0, "Send_M_Confirm ", "negative");//SH250113 kommt nach Uhrzeitupdate
  }
  data_chcksm.i_chcksm = GetDataChecksum(0, 8, M_CONFIRM);

  for (i = 0; i < 7; i++)
    CommTxChar(COM_BMZ, Header[i]);

  CommTxChar(COM_BMZ, c_header_chcksm); 

  for (i = 0; i < 9; i++)
    CommTxChar(COM_BMZ,M_CONFIRM[i]);

  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.low);
  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.high);

  CommTxChar(COM_BMZ, 0xff);   
}

//----------------------------------------------------------------------- M_REQUEST: Tasten zur BMZ
void Send_M_Request(unsigned char c_BMZ_element, unsigned char c_BMZ_request)//(element, state)
{
  int16_t i;
	Header[src_addr_idx]       = c_bacnet_busaddr;
  Header[header_low_len_idx] = 0x08;
  uint8_t c_header_chcksm     = GetHeaderChecksum(frametype_idx, header_low_len_idx, Header);
  //CommTxString(COM1, "\t SendM_R:");CommTxChar(COM1, c_BMZ_element);CommTxChar(COM1, c_BMZ_request);//

  M_REQUEST[2] = c_msg_id_fat2bmz++;		// msg id
	M_REQUEST[6] = c_BMZ_element;							// element of request
	M_REQUEST[7] = c_BMZ_request;							// request for element = state
  data_chcksm.i_chcksm = GetDataChecksum(0, 7, M_REQUEST);

  for (i = 0; i < 7; i++)
    CommTxChar(COM_BMZ, Header[i]);
  CommTxChar(COM_BMZ, c_header_chcksm); 

  for(i = 0; i < 8; i++)
    CommTxChar(COM_BMZ, M_REQUEST[i]);
  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.low);
  CommTxChar(COM_BMZ, data_chcksm.c_chcksm.high);
  CommTxChar(COM_BMZ, 0xff);
}

//-------------------------------LEDs von BMZ zur FBF
void Process_M_State(void)
{
	setLEDBytes(&m_State);//convert Siemens(=alter RedBus) -> UGIS_LED
	FBFLed2Arr(m_State.c_FBF_element, m_State.c_FBF_state);
	GenerateMsgFromLed(m_State.c_FBF_element, m_State.c_FBF_state);//SH260811 Msg aus FBF-LED
}

bool setTasterBytes(struct sM_REQUEST *m)//Umrechnung UGIS-Bus(Taste,Element) -> Siemens(Taste, Element = RedBus)
{
	//SH260924 Zahlen durch enum ersetzt(0x01 -> T_FIRECTRL bzw. T_ON...)
	//c_BMZ_element/state: Siemens-Format = an BMZ senden
	//c_FBF_element/state: UGIS-Format aus Arr
	//return: true = Taste wurde in Siemens-Format gewandelt | false = nix zu senden
	//static unsigned char OldPruefenState=T_UP;//alter Status Taste UeE pruefen weil bei Siemens nur Befehl "umschalten" -> init=0=losgelassen


	//CommTxString(COM1, "\tTaste aus Arr an Siemens:");CommTxChar(COM1,m->c_FBF_element);CommTxChar(COM1, m->c_FBF_state);// von FBF-Arr (UGIS-Bus)
	//CommTxString(COM1, "\tTaste UeEp old:");CommTxChar(COM1, UEP);//

	switch (m->c_FBF_element)//aus UGIS-Bus-Format
	{
		case Taste_Brandfall://0x01
											m->c_BMZ_element = T_FIRECTRL;			// T_FIRECTRL
											if (m->c_FBF_state == T_DOWN)
												m->c_BMZ_state = TR_OFF;			// T_OFF				->Siemens-Format
											else
												m->c_BMZ_state = TR_ON;			// T_ON
											break;
		case Taste_UE_Ab://0x02
											m->c_BMZ_element = T_RTFIRE;			// T_RTFIRE
											if (m->c_FBF_state == T_DOWN)
												m->c_BMZ_state = TR_OFF;			// T_OFF
											else
												m->c_BMZ_state = TR_ON;			// T_ON
											break;
		case Taste_UE_Pruefen://0x0d
											//CommTxString(COM1, "\t Taste UEPr:");CommTxChar(COM1, m->c_FBF_state);CommTxChar(COM1, UEP);//
											if(m->c_FBF_state != UEP)// realer Tastenstatus vs. alter tastenstatus
											{
												//if(m->c_FBF_state == T_DOWN)CommTxString(COM1, " -> send pressed");//
												//else CommTxString(COM1, " -> send released");//
												m->c_BMZ_element = T_RTFIRE;			// T_RTFIRE
												m->c_BMZ_state = TR_TEST;				//
												UEP=m->c_FBF_state;
											}
											else
											{
												//wird trotzdem irgendwo was gesendet... BMZ bekommt mit wie lange ich druecke!!!
												//CommTxString(COM1, " =>return: Taste gleich = nix senden");//
												return false;//nix senden!! SH241212
											}
											break;
		case Taste_Akustik://0x03
											m->c_BMZ_element = T_SOUNDER;			// T_SOUNDER
											if (m->c_FBF_state == T_DOWN)
												m->c_BMZ_state = TR_OFF;			// T_OFF
											else
												m->c_BMZ_state = TR_ON;			// T_ON
											break;
		case Taste_BMZ_Rueck://0x04
											//CommTxString(COM1, "\t Taste BMZr:");CommTxChar(COM1, m->c_FBF_state);//
											m->c_BMZ_element = T_SYSTEM;			// T_SYSTEM
											if (m->c_FBF_state == T_DOWN)
												m->c_BMZ_state = TR_RESET;			// T_RESET
											else
											{
												//wird trotzdem irgendwo was gesendet... BMZ bekommt mit wie lange ich druecke!!!
												//CommTxString(COM1, " =>return: Taste BMZr losgelasssen = nix senden ");//
												return false;
											}
											break;
		//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
		case Taste_Summer_Ab:
											summer_pressed();
											return false;
		default:
											//CommTxString(COM1, " =>return ERR unbekannte Taste:");CommTxChar(COM1,m->c_FBF_element);CommTxChar(COM1, m->c_FBF_state);//
											printDbgLevelFormat(DebugError, "Unbekannte Taste an Siemens (Taste 0x%02X, Zustand 0x%02X)\n", m->c_FBF_element, m->c_FBF_state);
											return false;//Unbekannte Taste = nix senden SH241212
											break;//sinnlos nach return
	}
	//CommTxChar(COM1, m->c_BMZ_element);CommTxChar(COM1, m->c_BMZ_state);// Siemens (Siemens=RedBus-Format)
	return true;
}


void setLEDBytes(struct M_STATE *m)//umrechnen FBF-LED Siemens->UGIS
{
	//SH260924 Zahlen ersetzt durch enum z.B. 0x00->T_ACTIVE
	//c_BMZ_element/state = von BMZ
	//c_FBF_element/state = an FBF
	bool is_unknown = false;
	switch (m->c_BMZ_element)
	{
		case T_EXTING:	// T_EXTING == LED_LoeschAnlage T_ACTIVE ist LED an und T_ON auch
			m->c_FBF_element = LED_LoeschAnlage;
			if (m->c_BMZ_state == T_ACTIVE) {
				m->c_FBF_state = LED_OFF;
			} else if (m->c_BMZ_state == T_INACTIVE) {
				m->c_FBF_state = LED_ON;
			} else {
				is_unknown = true;
			}
			break;
		case T_FIRECTRL:	// T_FIRECTRL == BFS T_ACTIVE ist LED an und T_ON auch
			m->c_FBF_element = LED_Brandfall;
			if (m->c_BMZ_state == T_ON) {
				m->c_FBF_state = LED_ON;
			} else if (m->c_BMZ_state == T_OFF) {
				m->c_FBF_state = LED_OFF;
			} else
				is_unknown = true;
			break;
		case T_RTFIRE:	// T_RTFIRE == ÜE ab/ausgelöst
			switch (m->c_BMZ_state)
			{
				case T_ACTIVE:	// T_ACTIVE
					m->c_FBF_element = LED_UE_Ausg;
					m->c_FBF_state = LED_OFF;
					break;
				case T_INACTIVE:	// T_INACTIVE
					m->c_FBF_element = LED_UE_Ausg;
					m->c_FBF_state = LED_ON;
					break;
				case T_OFF:	// T_OFF
					m->c_FBF_element = LED_UE_Ab;
					m->c_FBF_state = LED_OFF;
					break;
				case T_ON:	// T_OFF
					m->c_FBF_element = LED_UE_Ab;
					m->c_FBF_state = LED_ON;
					break;
				default:
					is_unknown = true;
					break;
			}
			break;
		case T_SOUNDER:	// T_SOUNDER == Akustik
			m->c_FBF_element = LED_Akustik;
			if (m->c_BMZ_state == T_ON) {
				m->c_FBF_state = LED_ON;
			} else if (m->c_BMZ_state == T_OFF) {
				m->c_FBF_state = LED_OFF;
			} else
				is_unknown = true;
			break;
		case T_SYSTEM:	// T_SYSTEM == BMZ_Rueck
			m->c_FBF_element = LED_BMZ_Rueck;
			if (m->c_BMZ_state == T_RESET) {
				m->c_FBF_state = LED_ON;
			} else if (m->c_BMZ_state == T_ALARM) {
				m->c_FBF_state = LED_OFF;
			} else
				is_unknown = true;
			break;
		default:
			is_unknown = true;
			break;
	}
	if (is_unknown)
		printDbgLevelFormat(DebugError, "Unbekannte LED-Zustand-Kombination (LED 0x%02X, Zustand 0x%02X)\n", m->c_BMZ_element, m->c_BMZ_state);

}

void GenerateMsgFromLed (unsigned char InElement, unsigned char InState)
{
	//SH260811 nun Msg im FAT generiert aus FBF-LEDs
	struct MELDUNG FBFMsg;
	InitMsg(&FBFMsg);
	strcpy(FBFMsg.szMelder, (char *)s_melder_000);
	fb20(FBFMsg.szText1);fb20(FBFMsg.szText2);fb20(FBFMsg.szText3);//SH260817

	//FBFMsg.TimeStamp = GetTimeStamp((tmUnix_t)m_Incident.time.ll_time);//aus letzten datagramm?!
	FBFMsg.TimeStamp = GetUxTimeFromDt(&current_time);//typedef long tmUnix_t

	switch(InElement)
	{
		case LED_Brandfall:	strcpy(FBFMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
												strcpy(FBFMsg.szText2, get_s_brandfallsteuerung(0));
												break;
		case LED_UE_Ab:	strcpy(FBFMsg.szGruppe, get_s_gruppe_abschaltung_uee(1));
												strcpy(FBFMsg.szText2, get_s_uebertragungseinheit(-1));
												break;
		case LED_Akustik:	strcpy(FBFMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik);
												strcpy(FBFMsg.szText2, (char *)s_akustik[currentLanguage]);
												break;

		default: return;//keine Msg erzeugen/loeschen
	}

	fb20(FBFMsg.szText1);
	strncpy(&FBFMsg.szText1[9], get_s_abschaltung(LEN_12),11);
	fb20(FBFMsg.szText2);
	if(InState==LED_OFF)
	{
		FBFMsg.cModus = SET_SYSTEMABSCHALTUNG;
		MsgAdd(FBFMsg, sSrcBmz);
	}
	else
	{
		FBFMsg.cModus = RESET_SYSTEMABSCHALTUNG;
		MsgDelete(FBFMsg, sSrcBmz);
	}


}

bool ProcessPropertyList(unsigned char c_num_properties)
{
	unsigned char c_property_pos = 0;
	unsigned char *s_slash;
	unsigned char c_group_len, c_detector_len;

	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == ELEMID)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == ELEMADDR)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == ELEMCAT)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == ELEMTEXT)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == PLANNUM)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == CHILDADDR)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == EVTTEXT)
		if (!GetProperty(&c_property_pos))
			return false;
	if (c_property_pos < c_num_properties && m_Incident.s_property_list[c_property_pos] == CUSTTEXT)
		if (!GetProperty(&c_property_pos))
			return false;

	// Adressen nicht abschneiden: Sonst koennen verschiedene Melder dieselbe Kennung erhalten.
	if (strlen((char *)m_Incident.s_elem_addr) != m_Incident.c_elem_addr_len)
		return false;
	s_slash = (unsigned char *)strchr((char *)m_Incident.s_elem_addr, '/');
	if (s_slash != NULL && strchr((char *)(s_slash + 1), '/') == NULL)
	{
		c_group_len = s_slash - m_Incident.s_elem_addr;
		c_detector_len = m_Incident.c_elem_addr_len - c_group_len - 1;
		if (c_group_len == 0 || c_group_len > 11 || c_detector_len == 0 || c_detector_len > 3)
			return false;
	}
	else if (m_Incident.c_elem_addr_len > 11)
		return false;

	if (IstDinFC20())
		m_Incident.b_DIN = ISTDIN;
	else
		m_Incident.b_DIN = NOTDIN;
	return true;
}

bool GetProperty(unsigned char *c_property_pos)
{
	unsigned char c_property_id, c_copy_len;
	uint16_t i_len;

	if (*c_property_pos >= m_Incident.c_property_length)
		return false;
	c_property_id = m_Incident.s_property_list[(*c_property_pos)++];
	switch (c_property_id)
	{
		case ELEMID:
			i_len = 8;
			break;
		case ELEMCAT:
		case PLANNUM:
		case CHILDADDR:
			i_len = 4;
			break;
		case ELEMADDR:
		case ELEMTEXT:
		case EVTTEXT:
		case CUSTTEXT:
			if ((uint16_t)*c_property_pos + 2 > m_Incident.c_property_length)
				return false;
			i_len = ((uint16_t)m_Incident.s_property_list[*c_property_pos] << 8)
					| m_Incident.s_property_list[*c_property_pos + 1];
			*c_property_pos += 2;
			break;
		default:
			return false;
	}
	if (i_len > m_Incident.c_property_length - *c_property_pos)
		return false;

	switch (c_property_id)
	{
		case ELEMID:
			memcpy(m_Incident.s_elem_id, &m_Incident.s_property_list[*c_property_pos], i_len);
			break;
		case ELEMADDR:
			if (i_len >= sizeof(m_Incident.s_elem_addr))
				return false;
			m_Incident.c_elem_addr_len = i_len;
			memcpy(m_Incident.s_elem_addr, &m_Incident.s_property_list[*c_property_pos], i_len);
			m_Incident.s_elem_addr[i_len] = '\0';
			break;
		case ELEMCAT:
			memcpy(m_Incident.elem_cat.s_elem_cat, &m_Incident.s_property_list[*c_property_pos], i_len);
			break;
		case ELEMTEXT:
			c_copy_len = i_len < sizeof(m_Incident.s_elem_text) ? i_len : sizeof(m_Incident.s_elem_text) - 1;
			m_Incident.c_elem_text_len = c_copy_len;
			memcpy(m_Incident.s_elem_text, &m_Incident.s_property_list[*c_property_pos], c_copy_len);
			m_Incident.s_elem_text[c_copy_len] = '\0';
			break;
		case PLANNUM:
			break;
		case CHILDADDR:
			memcpy(m_Incident.child_addr.s_child_addr, &m_Incident.s_property_list[*c_property_pos], i_len);
			break;
		case EVTTEXT:
			c_copy_len = i_len < sizeof(m_Incident.s_event_text) ? i_len : sizeof(m_Incident.s_event_text) - 1;
			m_Incident.c_event_text_len = c_copy_len;
			memcpy(m_Incident.s_event_text, &m_Incident.s_property_list[*c_property_pos], c_copy_len);
			m_Incident.s_event_text[c_copy_len] = '\0';
			break;
		case CUSTTEXT:
			c_copy_len = i_len < sizeof(m_Incident.s_cust_text) ? i_len : sizeof(m_Incident.s_cust_text) - 1;
			m_Incident.c_cust_text_len = c_copy_len;
			memcpy(m_Incident.s_cust_text, &m_Incident.s_property_list[*c_property_pos], c_copy_len);
			m_Incident.s_cust_text[c_copy_len] = '\0';
			ProcessSonderzeichen(m_Incident.s_cust_text);
			break;
	}

	// Die naechste Property folgt hinter der vollstaendigen empfangenen Laenge.
	*c_property_pos += i_len;
	return true;
}


void ProcessSonderzeichen(unsigned char *s_text)//nach ANSI //SH170914 Trennung Groß-/Kleinbuchstaben
{
	unsigned char b_is_sonderzeichen = false;
	int16_t i = 0, k = 0;
	for (i = 0; i < strlen((char *)s_text); i++)
	{
		if (b_is_sonderzeichen)
    {
			if (s_text[i-1] == 0xc3)
			{
      	b_is_sonderzeichen = false;

       	if (s_text[i] == 0xa4 )				// ae
       	{
       		k--;
       		s_text[k] = 0xe4;						//
       	}
				else if(s_text[i] == 0x84)		// AE„
       	{
       		k--;
       		s_text[k] = 0xc4;						// „
       	}
       	else if(s_text[i] == 0xb6 )		// oe
       	{
         	k--;
         	s_text[k] = 0xf6;						//
       	}
				else if(s_text[i] == 0x96)		// OE–
       	{
         	k--;
         	s_text[k] = 0xd6;						// –
       	}
       	else if(s_text[i] == 0x9c )		// UEœ
       	{
       		k--;
       		s_text[k] = 0xdc;						// œ
        }
				else if(s_text[i] == 0xbc)		// ue
       	{
       		k--;
       		s_text[k] = 0xfc;						//
        }
				else if(s_text[i] == 0x9f)		// szŸ
       	{
       		k--;
       		s_text[k] = 0xdf;						// Ÿ
       	}
			}
			if(s_text[i-1] == 0xc2)
			{
				b_is_sonderzeichen = false;
       	if(s_text[i] == 0xa7) 
       	{
					k--;
         	s_text[k] = ' '; 
       	}		
			}// == 0xc2			
   	}//b_is_sonderzeichen == 1
		else
			s_text[k] = s_text[i];
		if (s_text[i] == 0xc3 || s_text[i] == 0xc2)
			b_is_sonderzeichen = true;

		k++;   
  }//for	
		
	for (; k < i; k++)
		s_text[k] = ' ';
	s_text[k] = '\0';
	return;
}


long GetTimeStamp(tmUnix_t fs20_time) {
	tm_t tm_t_time;
	GetDtFromUxTime(&fs20_time, &tm_t_time);
	UTC2local(&tm_t_time);
	return GetUxTimeFromDt(&tm_t_time);
}


void FS20_2_FAT(void)//Meldung erstellen
{
	//CommTxString(COM1, "\t\tFS20_2_Fat() LEvent, cState):");CommTxShort(COM1, m_Incident.event.l_event); CommTxChar(COM1, '_');CommTxChar(COM1, m_Incident.c_state);//
	printDbgLevelFormat(DebugBmzIfDebug, "FC20 New Event: l_event: 0x%02X, state: 0x%02X\n", m_Incident.event.l_event, m_Incident.c_state);

	switch (m_Incident.event.l_event)
	{
//-------------------------------------------------------------- ALARM	Manuell/automatisch
		case T_ALARM_FIRE_EXTRELEASED:
		case T_ALARM_FIRE_AUTOMATIC_OTHER:	
		case T_ALARM_FIRE_MANUAL:											
//		case 	T_ALARM_FIRE_WATERFLOW ://Löschanlage??
			switch(m_Incident.c_state)
			{						
				case T_UNACKED:
				case T_ACKED:
				case T_UNRESET:
					FS20Msg.cModus = SET_ALARM;
					Daten_2_Fat();
					FS20Msg.TimeStamp = GetTimeStamp((tmUnix_t)m_Incident.time.ll_time);
					MsgAdd(FS20Msg, sSrcBmz);
					break;
				case T_GONE:
					FS20Msg.cModus = RESET_ALARM;
					Daten_2_Fat();	
					MsgDelete(FS20Msg, sSrcBmz);
					break;							
			}			
			break;

//-------------------------------------------------------------- VORALARM
		case T_PREALARM_FIRE:
		case T_ALARM_FIRE_AUTOMATIC_FIRST: 
			switch (m_Incident.c_state)
			{
				case T_UNACKED:
				case T_ACKED:
				case T_UNRESET:
					FS20Msg.cModus = SET_VORALARM;
					Daten_2_Fat();
					FS20Msg.TimeStamp = GetTimeStamp((tmUnix_t)m_Incident.time.ll_time);
					MsgAdd(FS20Msg, sSrcBmz);
					break;
				case  T_GONE:
					FS20Msg.cModus = RESET_VORALARM;
					Daten_2_Fat();
					MsgDelete(FS20Msg, sSrcBmz);
					break;
			}
			break;			
//-------------------------------------------------------------- TEST MODUS REVISION																						
		case T_TEST_ACTIVATION_OTHER:								
			switch (m_Incident.c_state)
			{	
				case T_PRESENT:
					FS20Msg.cModus = SET_REVISION;
					Daten_2_Fat();
					FS20Msg.TimeStamp = GetTimeStamp((tmUnix_t)m_Incident.time.ll_time);
					MsgAdd(FS20Msg, sSrcBmz);
					break;	
												
				case T_GONE:
					FS20Msg.cModus = RESET_REVISION;
					Daten_2_Fat();	
					MsgDelete(FS20Msg, sSrcBmz);
					break;							
			}			
			break;
//-------------------------------------------------------------- STÖRUNG
		case T_FAULT_MAINS:		
		case T_FAULT_BATTERY:				
		case T_FAULT_EARTH:
		case T_FAULT_EMERGENCYPOWER:
			//CommTxString(COM1, " STOERUNG1");//
			switch (m_Incident.c_state)
			{
				case T_PRESENT:
				case T_UNACKED:
				case T_ACKED:
					FS20Msg.cModus = SET_SYSTEMSTOERUNG;			
					Daten_2_Fat();
					MsgAdd(FS20Msg, sSrcBmz);
					break;
				case T_GONE:
					FS20Msg.cModus = RESET_SYSTEMSTOERUNG;	
					Daten_2_Fat();	
					MsgDelete(FS20Msg, sSrcBmz);
					break;									
			}					
			break;									
		case T_FAULT_OTHER:	//= "Stoerung Subsystem" an unserer FC20: Stoerung SM3
//		case T_TECHNICAL_OTHER:				//tech. Msg z.B. Oeffnung/Schliessung FSD
		case T_TECHNICAL_PROGRAMMABLE:	//SH261110 VdS-Rack "Störung SM3" als "Technische Meldung"
		case T_TECHNICAL_PROGRAMMABLE2:	//SH261111 VdS-Rack Störung nicht speichernd hinzu
//		case T_TECHNICAL_SABOTAGE:		//TODO: Sabo FSD
			//CommTxString(COM1, " STOERUNG2");//
			switch (m_Incident.c_state)
			{		
				case T_UNACKED:
				case T_ACKED:
				case T_PRESENT://SH261111 bei "Stoe nicht speichernd"
					//CommTxString(COM1, " (UN)ACKED");//
					if (!memcmp(&m_Incident.s_elem_text[0], "Zone", 4) || !memcmp(&m_Incident.s_elem_text[0], "Gruppe", 6))
						FS20Msg.cModus = SET_STOERUNG;
					else
						FS20Msg.cModus = SET_SYSTEMSTOERUNG;									
					Daten_2_Fat();

					// Viele Systemstoerungen kommen ohne Melder. Deshalb Meldergruppe unterscheiden, damit nicht unterschiedliche
					// Systemstoerungen als eine gespeichert werden (keine Meldernummer und gleiche Meldergruppe)
					if (FS20Msg.cModus == SET_SYSTEMSTOERUNG && !strcmp(FS20Msg.szMelder, "000"))
						sprintf(&FS20Msg.szGruppe[2], "0%08X", m_Incident.elem_cat.i_elem_cat);
					//CommTxString(COM1, " cModus:");CommTxChar(COM1, FS20Msg.cModus);//
					MsgAdd(FS20Msg, sSrcBmz);
					break;
									
				case T_GONE:
					//CommTxString(COM1, " GONE");//
					if (!memcmp(&m_Incident.s_elem_text[0], "Zone", 4) || !memcmp(&m_Incident.s_elem_text[0], "Gruppe", 6))
						FS20Msg.cModus = RESET_STOERUNG;
					else
						FS20Msg.cModus = RESET_SYSTEMSTOERUNG;																	
					Daten_2_Fat();	
					// Viele Systemstoerungen kommen ohne Melder. Deshalb Meldergruppe unterscheiden, damit nicht unterschiedliche
					// Systemstoerungen als eine gespeichert werden (keine Meldernummer und gleiche Meldergruppe)

					//CommTxString(COM1, " cModus:");CommTxChar(COM1, FS20Msg.cModus);//
					if (FS20Msg.cModus == RESET_SYSTEMSTOERUNG && !strcmp(FS20Msg.szMelder, "000"))
						sprintf(&FS20Msg.szGruppe[2], "0%08X", m_Incident.elem_cat.i_elem_cat);
					MsgDelete(FS20Msg, sSrcBmz);
					break;																			
			}
			break;										
//-------------------------------------------------------------- ABSCHALTUNG
		case T_ISOL_OTHER:	
		case T_ISOL_TEMPORARY:
			switch (m_Incident.c_state)
			{					
				case T_PRESENT:
					if (!memcmp(&m_Incident.s_elem_text[0], "Zone", 4) || !memcmp(&m_Incident.s_elem_text[0], "Gruppe", 6))
						FS20Msg.cModus = SET_ABSCHALTUNG;
					else
					{
						printDbgLevel(DebugBmzIfDebug, "§ DBG2025", "keine Systemabschaltungen aus Msg");
						break;//SH260811 Abschaltung UE aus LED; gemeinsame Bereinigung ausfuehren
						FS20Msg.cModus = SET_SYSTEMABSCHALTUNG;
					}
					Daten_2_Fat();
					MsgAdd(FS20Msg, sSrcBmz);
					break;	
											
				case T_GONE:
					if (!memcmp(&m_Incident.s_elem_text[0], "Zone", 4) || !memcmp(&m_Incident.s_elem_text[0], "Gruppe", 6))
						FS20Msg.cModus = RESET_ABSCHALTUNG;
					else
					{
						printDbgLevel(DebugBmzIfDebug, "§ DBG2026", "keine Systemabschaltungen aus Msg");
						break;//SH260811 Abschaltung UE aus LED; gemeinsame Bereinigung ausfuehren
						//FS20Msg.cModus = RESET_SYSTEMABSCHALTUNG;
					}
					Daten_2_Fat();
					MsgDelete(FS20Msg, sSrcBmz);
					break;																																
			}			
			break;	

		case T_ISOL_SOUNDERRELATED:						
		case T_ISOL_FIRERELATED:	
			break;//SH260811 Abschaltung BFS/Akustik aus LED; gemeinsame Bereinigung ausfuehren
			/*
			switch (m_Incident.c_state)
			{					
				case T_PRESENT:
					FS20Msg.cModus = SET_SYSTEMABSCHALTUNG;	
					Daten_2_Fat();
					MsgAdd(FS20Msg, sSrcBmz);
					break;
									
				case T_GONE:
					FS20Msg.cModus = RESET_SYSTEMABSCHALTUNG;	
					Daten_2_Fat();
					MsgDelete(FS20Msg, sSrcBmz);
					break;	
			}
			*/
			break;							
						
		default:
			//T_ACTIV_OTHER = Element aktiviert(allg. Msg)
			printDbgLevelFormat(DebugBmzIfDebug, "               Event Not evaluated.\n");//Event, state schon Zeile vorher
			//CommTxString(COM1, " DEFAULT");
			break;
	}
	ClearText();
	InitMsg(&FS20Msg);
	memset(&m_Incident, 0, sizeof(struct M_INCIDENT));
}

/* SH260910 wieder raus: MsgUpdate ist nur Textupdate
void MsgAdd_FC20(MELDUNG_T NewMsg)//SH260817 erst pruefen ob Msg existiert: aendern/updaten oder neu erstellen
{

	//InitMsg(&FlexMsg);
	MELDUNG_T *SuchItem;

	SuchItem=SuchMsg(NewMsg, FirstMessage);//eigentlich alle in einer Liste -> nicht AnfangAlarm... setzen
	if( SuchItem != NULL )//gefunden
	{
		//CommTxString(COM1, "\tgefunden:");CommTxString(COM1,&SuchItem->szGruppe[6]);CommTxString(COM1,&SuchItem->szMelder[1]);CommTxChar(COM1, SuchItem->cModus);//
		SuchItem->cModus = NewMsg.cModus;//cModus in gefundenen Nachricht korr
		MsgUpDate(NewMsg, sSrcBmz);//Update Text1+2 aber nicht cModus
		//CommTxString(COM1, "\t  geaendert:");CommTxChar(COM1, SuchItem->cModus);//
	}

		/*Var2: Alte loeschen und neue erstellen: geht irgendwie nicht: Meldung kommt als MsgPut ueber UGISBUS doch wieder rein mit altem Text...
		CANMsg.cModus=SuchItem->cModus | DEL;
		MsgDelete(CANMsg, sSrcBmz);
		CANMsg.cModus = EventTable_new[EreignisNummer].cModus;
		MsgAdd(CANMsg, sSrcBmz);
		*/
/*
	else//neue Msg
	{
		//CommTxString(COM1, "\tnicht gefunden: erstellen:");CommTxString(COM1,&NewMsg.szGruppe[6]);CommTxString(COM1,&NewMsg.szMelder[1]);CommTxChar(COM1, NewMsg.cModus);//
		MsgAdd(NewMsg, sSrcBmz);
	}
}
*/
void ClearText(void)
{
	memset(&FS20Msg, 0, sizeof(struct MELDUNG));
	memset(&m_Incident, 0, sizeof(struct M_INCIDENT));
}

//----------------------------------------------------------------------------------------------------------------------------
void Daten_2_Fat(void)// Gr/Mel->szText1; ElemtentAdr->Gr/Mel
{
	int16_t i;
	//------------------------------------------------- MG/MD aus s_elem_addr
	if (m_Incident.c_elem_addr_len > 0x00)
		memcpy(&FS20Msg.szText1[0], &m_Incident.s_elem_addr[0], m_Incident.c_elem_addr_len);	

	//CommTxString(COM1, "\tDaten_2_Fat()");//

	fb20(FS20Msg.szText1);//SH250617
	memset(FS20Msg.szText2,0,sizeof(FS20Msg.szText2));memset(FS20Msg.szText3,0,sizeof(FS20Msg.szText3));//SH260817 init

	switch(FS20Msg.cModus)
	{
		case SET_ALARM:
		case RESET_ALARM:	
			FallsDin();
			ConvertElemaddr2MgMd();
			if (m_Incident.b_DIN == ISTDIN)		
			{
//----	Sabo FSD s_event_text auswerten	#CHK				
				if (!strncmp((char *)&m_Incident.s_event_text[0], "Sabotage-AL", 11))
					strncpy(&FS20Msg.szText1[9], "SABO FSD   ", 11);
				else
				{
					// MS220502: Anpassung SM4. cOptIf1: 0x08: Fuer FS20: Meldertyp nur in Text1
					if (sysconpro_config.MeldertypInText1())									//SH191022 Wenn Sonderfunktion8 aktiv
					{
						if (m_Incident.event.l_event == T_ALARM_FIRE_MANUAL)
							strncpy(&FS20Msg.szText1[9], "  HF-Melder", 11);	//SH190701 Sundersoftw.Augsburg Anzeige Automatischer Melder/Handmelder in 1.Zeile
						else
							strncpy(&FS20Msg.szText1[9], "aut. Melder", 11);	//SH190701 Sundersoftw.Augsburg Anzeige Automatischer Melder/Handmelder in 1.Zeile
					}
					else
						strncpy(&FS20Msg.szText1[9], s_feuer_12[currentLanguage], 11);
						//bei 8stellige MGr: Text1 leer
				}
			}
			break;
		case SET_VORALARM:
		case RESET_VORALARM:	
			FallsDin();
			ConvertElemaddr2MgMd();
			if(m_Incident.b_DIN == ISTDIN)		
				strncpy(&FS20Msg.szText1[9], s_voralarm_12[currentLanguage], 11);
			break;				
		case SET_REVISION:
		case RESET_REVISION:
			FallsDin();
			ConvertElemaddr2MgMd();
			if(m_Incident.b_DIN == ISTDIN)		
				strncpy(&FS20Msg.szText1[9], s_revision_12[currentLanguage], 11);
			break;	
		case SET_STOERUNG:
		case RESET_STOERUNG:
			FallsDin();			
			ConvertElemaddr2MgMd();		
			if(m_Incident.b_DIN == ISTDIN)
				strncpy(&FS20Msg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG), 11);
			break;
		case SET_ABSCHALTUNG:
		case RESET_ABSCHALTUNG:
			FallsDin();
			ConvertElemaddr2MgMd();
			if(m_Incident.b_DIN == ISTDIN)
				strncpy(&FS20Msg.szText1[9], get_s_abschaltung(LEN_12), 11);
			break;
		case SET_SYSTEMSTOERUNG:
		case RESET_SYSTEMSTOERUNG:
			ConvertElemaddr2MgMd();
			strcpy(FS20Msg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
			break;
		case SET_SYSTEMABSCHALTUNG:
		case RESET_SYSTEMABSCHALTUNG:
			ConvertElemaddr2MgMd();
			strcpy(FS20Msg.szText1, get_s_abschaltung(LEN_21));
			break;
		default:
			break;
	}	

	fb20(FS20Msg.szText1);

	if (m_Incident.c_cust_text_len > 0)
		ProcessSonderzeichen(m_Incident.s_cust_text);
	if (m_Incident.c_elem_text_len > 0)
		ProcessSonderzeichen(m_Incident.s_elem_text);
	if (m_Incident.c_event_text_len > 0)
		ProcessSonderzeichen(m_Incident.s_event_text);

	/*CommTxString(COM1, "\t CustText :");CommTxArr(COM1, m_Incident.s_cust_text, 41) ;//
	CommTxString(COM1, "\t ElemText :");CommTxArr(COM1, m_Incident.s_elem_text, 21) ;//
	CommTxString(COM1, "\t EventText:");CommTxArr(COM1, m_Incident.s_event_text, 41) ;//*/

//Text2 = cust_text oder element_text
	if (m_Incident.c_cust_text_len > 0)
	{
		//CommTxString(COM1, " cust_text=vorhanden");//
		// MS220502: Anpassung SM4, Betriebsart Muenchen Stadt
		if (sysconpro_config.BetriebsartMuenchenStadt())				//#CHK 020512 Muenchen
		{
			if (FS20Msg.cModus == SET_ALARM)
			{	
				memcpy(&FS20Msg.szText1[9], &m_Incident.s_cust_text[0], 11);
				if (m_Incident.c_cust_text_len < 11)
				{
					for (i = m_Incident.c_cust_text_len; i < 11; i++)
						FS20Msg.szText1[i + 9] = ' ';
					FS20Msg.szText1[20] = '\0';
				}				
				memcpy(&FS20Msg.szText2[0], &m_Incident.s_cust_text[11], 20);
				if (m_Incident.c_cust_text_len < 31)
				{
					for(i = m_Incident.c_cust_text_len - 11; i < 20; i++)
						FS20Msg.szText2[i] = ' ';
					FS20Msg.szText2[20] = '\0';
				}	
			}
			else
			{
				memcpy(&FS20Msg.szText2[0], &m_Incident.s_cust_text[0], 20);
				if (m_Incident.c_cust_text_len < 20)
				{
					for (i = m_Incident.c_cust_text_len; i < 20; i++)
						FS20Msg.szText2[i] = ' ';
					FS20Msg.szText2[20] = '\0';
				}				
			}
			fb20(FS20Msg.szText2);//SH260817)
		}
		else
		{
			//CommTxString(COM1, " szText2=cust_text");//
			memcpy(&FS20Msg.szText2[0], &m_Incident.s_cust_text[0], 20);//cust_Text in szText2
			fb20(FS20Msg.szText2);

			if( (FS20Msg.cModus == SET_SYSTEMSTOERUNG) || (m_Incident.c_cust_text_len < 25) ) //SH261125 Bei Systemstörung Custtext + Eventtext = "Netzteilüberwachung"+"Batteriestörung"
			{
				//CommTxString(COM1, " szText3=Event_text");//
				memcpy(&FS20Msg.szText3[0], m_Incident.s_event_text, 20);
				fb20(FS20Msg.szText3);
			}
			else if (m_Incident.c_cust_text_len > 20)//alle anderen - so wars(Rest von CustText)
			{
				//CommTxString(COM1, " szText3=Rest Cust_text");//
				memcpy(&FS20Msg.szText3[0], &m_Incident.s_cust_text[20], m_Incident.c_cust_text_len > 40 ? 20 : m_Incident.c_cust_text_len - 20);
				fb20(FS20Msg.szText3);	
			}
		}
	}
	else
	{
		//CommTxString(COM1, " kein cust_text: element_text->szText2");//
		switch(FS20Msg.cModus)
		{
			case SET_ALARM:
			case SET_STOERUNG:
			case SET_ABSCHALTUNG:
				fb20(FS20Msg.szText2);
				break;
			case SET_SYSTEMSTOERUNG:
			case SET_SYSTEMABSCHALTUNG:

				memcpy(&FS20Msg.szText2[0], &m_Incident.s_elem_text[0], m_Incident.c_elem_text_len > 20 ? 20 : m_Incident.c_elem_text_len);
				fb20(FS20Msg.szText2);
				break;				
			}			
	}

	//Text3 =event_text
	if (m_Incident.c_event_text_len > 0)
	{
		//CommTxString(COM1, "  event_text->szText3");//
		if (strlen(FS20Msg.szText3) > 0 && strlen(FS20Msg.szText3) <= 18)
			strncat(FS20Msg.szText3, ", ", 2);
		int8_t length_to_fill = 20 - strlen(FS20Msg.szText3);
		if (length_to_fill < 0)
			length_to_fill = 0;
		if (strlen((const char *)m_Incident.s_event_text) < length_to_fill)
			length_to_fill = strlen((const char *)m_Incident.s_event_text);
		memcpy(&FS20Msg.szText3[strlen(FS20Msg.szText3)], (const char *)m_Incident.s_event_text, length_to_fill);
		fb20(FS20Msg.szText3);
	}
		
	// MS220502: Anpassung SM4, Sondertext UE-Stoerung (Muenchen)
	if (sysconpro_config.SonderTextUEStoerungMuenchen())							//#CHK 170323 München
		if (FS20Msg.cModus == SET_SYSTEMSTOERUNG)		
			if (!strncmp(&FS20Msg.szText2[1], "E Brand", 7))
				strncpy(&FS20Msg.szText2[0], "BMZ defekt", 10);
				
	fb20(FS20Msg.szText2);
}

unsigned char IstDinFC20(void)
{
	unsigned char i = 0; 
	unsigned char c_slash_pos = 0;
	
	for (i = 0; i < m_Incident.c_elem_addr_len; i++)
	{
		if(m_Incident.s_elem_addr[i] == '/')	
		{
			c_slash_pos = i;
			break;
		}
	}		
	if ((c_slash_pos > 0 && c_slash_pos <= 5) || (c_slash_pos == 0 && m_Incident.c_elem_addr_len <= 5))
		return(true);
	else
		return(false);	
}

void FallsDin(void)// Gr/Mel -> Anfang szText1
{
	unsigned char i = 0; 
	unsigned char c_slash_pos = 0;
	unsigned char c_slash_ctr = 0;
	
	for (i = 0; i < m_Incident.c_elem_addr_len; i++)
	{
		if (m_Incident.s_elem_addr[i] == '/')		// falls mehrere / z.B. 1/2/2 -> Exit
		{
			if (++c_slash_ctr > 1) return;
			c_slash_pos = i;
		}
	}	
//nicht Format5_2(); -> auch Gr 8stellig!
	switch (c_slash_pos)
	{
		case 0:
			if(FS20Msg.cModus == SET_SYSTEMABSCHALTUNG || FS20Msg.cModus == RESET_SYSTEMABSCHALTUNG)	
				strncpy(&FS20Msg.szText1[0], "         ",9);
			if((!memcmp(&m_Incident.s_elem_text[0], "Gruppe", 6)) || (!memcmp(&m_Incident.s_elem_text[0], "Objekt", 6)))
			{
				if(m_Incident.c_elem_addr_len == 1)
				{
					strncpy(&FS20Msg.szText1[0], "    ", 4);
					strncpy(&FS20Msg.szText1[4], (char *)&m_Incident.s_elem_addr[0], 1);
				}		
				else if(m_Incident.c_elem_addr_len == 2)
				{
					strncpy(&FS20Msg.szText1[0], "   ", 3);
					strncpy(&FS20Msg.szText1[3], (char *)&m_Incident.s_elem_addr[0], 2);
				}									
				else if(m_Incident.c_elem_addr_len == 3)
				{
					strncpy(&FS20Msg.szText1[0], "  ", 2);
					strncpy(&FS20Msg.szText1[2], (char *)&m_Incident.s_elem_addr[0], 3);
				}									
				else if(m_Incident.c_elem_addr_len == 4)
				{
					strncpy(&FS20Msg.szText1[0], " ", 1);
					strncpy(&FS20Msg.szText1[1], (char *)&m_Incident.s_elem_addr[0], 4);
				}									
				else if(m_Incident.c_elem_addr_len == 5)
				{
					strncpy(&FS20Msg.szText1[0], (char *)&m_Incident.s_elem_addr[0], 5);
				}			
				if (m_Incident.child_addr.i_child_addr.high_low_child_addr.i_low)
				{
					strncpy(&FS20Msg.szText1[5], "/", 1);	
					itoa_2(m_Incident.child_addr.i_child_addr.high_low_child_addr.i_low, &FS20Msg.szText1[6]);
					strncpy(&FS20Msg.szText1[8], " ", 1);
					if(FS20Msg.szText1[6] == '0')
					{
						strncpy(&FS20Msg.szText1[6], &FS20Msg.szText1[7], 1);
						strncpy(&FS20Msg.szText1[7], "  ", 2);
					}				
				}									
			}
			else
			{
				if(m_Incident.c_elem_addr_len == 1)
				{
					strncpy(&FS20Msg.szText1[0], "    ", 4);
					strncpy(&FS20Msg.szText1[4], (char *)&m_Incident.s_elem_addr[0], 1);
				}		
				if(m_Incident.c_elem_addr_len == 2)
				{
					strncpy(&FS20Msg.szText1[0], "   ", 3);
					strncpy(&FS20Msg.szText1[3], (char *)&m_Incident.s_elem_addr[0], 2);
				}									
				if(m_Incident.c_elem_addr_len == 3)
				{
					strncpy(&FS20Msg.szText1[0], "  ", 2);
					strncpy(&FS20Msg.szText1[2], (char *)&m_Incident.s_elem_addr[0], 3);
				}									
				if(m_Incident.c_elem_addr_len == 4)
				{
					strncpy(&FS20Msg.szText1[0], " ", 1);
					strncpy(&FS20Msg.szText1[1], (char *)&m_Incident.s_elem_addr[0], 4);
				}									
				if(m_Incident.c_elem_addr_len == 5)
				{
					strncpy(&FS20Msg.szText1[0], (char *)&m_Incident.s_elem_addr[0], 5);
				}																						
			}
			break;
					
		case 1:
			strncpy(&FS20Msg.szText1[0], "    ", 4);
			strncpy(&FS20Msg.szText1[4], (char *)&m_Incident.s_elem_addr[0], 1);
			strncpy(&FS20Msg.szText1[5], "/", 1);
			if(m_Incident.c_elem_addr_len == 3)
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[2], 1);
			else	
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[2], 2);
			break;
		case 2:
			strncpy(&FS20Msg.szText1[0],"   ", 3);
			strncpy(&FS20Msg.szText1[3], (char *)&m_Incident.s_elem_addr[0], 2);
			strncpy(&FS20Msg.szText1[5], "/", 1);
			if(m_Incident.c_elem_addr_len == 4)			
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[3], 1);
			else
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[3], 2);					
			break;	
		case 3:
			strncpy(&FS20Msg.szText1[0], "  ", 2);
			strncpy(&FS20Msg.szText1[2], (char *)&m_Incident.s_elem_addr[0], 3);
			strncpy(&FS20Msg.szText1[5],"/",1);
			if(m_Incident.c_elem_addr_len == 5)
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[4], 1);
			else
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[4], 2);									
			break;
		case 4:
			strncpy(&FS20Msg.szText1[0], " ", 1);
			strncpy(&FS20Msg.szText1[1], (char *)&m_Incident.s_elem_addr[0], 4);
			strncpy(&FS20Msg.szText1[5], "/", 1);	
			if(m_Incident.c_elem_addr_len == 6)		
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[5], 1);
			else
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[5], 2);	
			break;
		case 5:
			strncpy(&FS20Msg.szText1[0], (char *)&m_Incident.s_elem_addr[0], 5);
			strncpy(&FS20Msg.szText1[5], "/", 1);	
			if(m_Incident.c_elem_addr_len == 7)
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[6], 1);
			else
				strncpy(&FS20Msg.szText1[6], (char *)&m_Incident.s_elem_addr[6], 2);
			break;
		default:
			break;
	}				
}

void ConvertElemaddr2MgMd(void)
{
	//erst s_elem_addr -> s_sz_MGFrei  dann  ueber CopyIdent2MgMd() in szGruppe

	unsigned char i = 0, c_first_slash_pos = 0, c_slash_ctr = 0;
	unsigned char c_detector_len;

	for (i = 0; i < m_Incident.c_elem_addr_len; i++)			// 0, 1, > 1
	{
		if (m_Incident.s_elem_addr[i] == '/')
		{		
			c_slash_ctr++;
			if (c_slash_ctr == 1)
				c_first_slash_pos = i;
		}
	}
	//CommTxString(COM1, "\tConvertElemaddr2MgMd() EvT:");CommTxString(COM1, (char *)m_Incident.s_event_text);//
	//CommTxString(COM1, "\t CT :"); CommTxString(COM1,(char *)m_Incident.s_cust_text);//
	//CommTxString(COM1, "\t ElT:"); CommTxString(COM1,(char *)m_Incident.s_elem_text);//
	if(c_slash_ctr != 1)
	{
		for(i = 0; i < 11 - m_Incident.c_elem_addr_len; i++)
			m_Incident.s_szMGFrei[i] = 0x30;
		strncpy(&m_Incident.s_szMGFrei[11 - m_Incident.c_elem_addr_len], (char *)&m_Incident.s_elem_addr[0], m_Incident.c_elem_addr_len);	
		strncpy(&m_Incident.s_szMGFrei[11], "\0", 1);
		switch(FS20Msg.cModus)
		{
			case SET_ALARM:
			case SET_STOERUNG:
			case SET_ABSCHALTUNG:
			case RESET_ALARM:
			case RESET_STOERUNG:
			case RESET_ABSCHALTUNG:
				if (m_Incident.child_addr.i_child_addr.high_low_child_addr.i_low)
				{
					strcpy(m_Incident.s_szMDFrei, "0");
					itoa_2(m_Incident.child_addr.i_child_addr.high_low_child_addr.i_low, &m_Incident.s_szMDFrei[1]);
				}
				break;
			case SET_SYSTEMSTOERUNG:
			case RESET_SYSTEMSTOERUNG:
				strncpy(&m_Incident.s_szMGFrei[0], "SS", 2);
				strcpy(m_Incident.s_szMDFrei, "000");
				break;
			case SET_SYSTEMABSCHALTUNG:	
			case RESET_SYSTEMABSCHALTUNG:
				//SH260811 alle bereits in FS20_2_FAT() abgefangen: Systemabsch nur aus LEDs vom FBF
				/*
				strncpy(&m_Incident.s_szMGFrei[0], "SA", 2);
				strcpy(m_Incident.s_szMDFrei, "000");
				//Absch. BFS
				if (!strcmp((char *)m_Incident.s_event_text, "Uni./Brandf.ste.AB")
						|| !strcmp((char *)m_Incident.s_event_text, "Fire rel.ctrls.OFF")
						|| !strcmp((char *)m_Incident.s_event_text, "Uni-/Brandf.steuer. AB"))//unsere FC20
				{
					//bei unserer FC20: "Uni-/Brandf.steuer. AB" = nicht hier?
					strncpy(&m_Incident.s_szMGFrei[6], "BRAST", 5);
					strncpy(&m_Incident.s_szMGFrei[11], "\0", 1);
				}
				//Absch. Akustik
				else if (!strcmp((char *)m_Incident.s_event_text, "Sounder AB") //unsere FC20
						|| !strcmp((char *)m_Incident.s_event_text, "Sounders OFF"))
				{
					//bei unserer FC20: 2x "Sounder AB" = hier nur eine Gr !
					//cust_text="Gebaeude" und "Zentralenobjekt"
					strncpy(&m_Incident.s_szMGFrei[6], "AKUST", 5);			
					strncpy(&m_Incident.s_szMGFrei[11], "\0", 1);
				}
				//Absch. UE
				else if (!strcmp((char *)&m_Incident.s_elem_text[2], "E Bra.")
						|| !strcmp((char *)m_Incident.s_elem_text, "RT fire"))
				{
					//s_event_text:"Abgeschaltet", s_cust_text: "Alarmierungssteuerungen "
					strncpy(&m_Incident.s_szMGFrei[6], "UEBRA", 5);
				}
				//Achtung
				else
				{
					//Achtung: hier sollte nix sein weil sonst hier alle gleiche MGr!!
				}
				 */
				break;
		}

		CopyIdent2MgMd();	//s_szMGFrei -> szGruppe, szMelder
		return;
	}
	else // c_slash_ctr == 1
	{
		for (i = 0; i < 11 - c_first_slash_pos; i++)
			m_Incident.s_szMGFrei[i] = 0x30;
		strncpy(&m_Incident.s_szMGFrei[11 - c_first_slash_pos], (char *)&m_Incident.s_elem_addr[0], c_first_slash_pos);
		strncpy(&m_Incident.s_szMGFrei[11], "\0", 1);

		c_detector_len = m_Incident.c_elem_addr_len - c_first_slash_pos - 1;
		memset(m_Incident.s_szMDFrei, '0', 3);
		memcpy(&m_Incident.s_szMDFrei[3 - c_detector_len],
				&m_Incident.s_elem_addr[c_first_slash_pos + 1], c_detector_len);
		m_Incident.s_szMDFrei[3] = '\0';
		switch(FS20Msg.cModus)
		{
			case SET_SYSTEMSTOERUNG:
			case RESET_SYSTEMSTOERUNG:
				strncpy(&m_Incident.s_szMGFrei[0],"SS",2);
				break;
			case SET_SYSTEMABSCHALTUNG:	
			case RESET_SYSTEMABSCHALTUNG:
				strncpy(&m_Incident.s_szMGFrei[0],"SA",2);
				break;
		}
				//------------	
		CopyIdent2MgMd();					
		return;
	}				
}

void CopyIdent2MgMd(void)
{
	strcpy(FS20Msg.szGruppe,m_Incident.s_szMGFrei);	
	strcpy(FS20Msg.szMelder,m_Incident.s_szMDFrei);
}


void ProcessBMZ_FC20(void)
{
	bool process_message;

	Set_cMyDevice();//SH260420 dass immer aktuell

	TimeToSendBmz();//SH260303 ausgelagert: noch etwas zu senden?

	// Empfangsstatus VOR dem Reset-Merker lesen: Spaeter empfangene Meldungen warten
	// bis zum naechsten Durchlauf, damit ein dazwischen empfangener SYNC zuerst wirkt.
	process_message = !to_process.is_done;
	if (to_process.sync_pending) {
		to_process.sync_pending = false;
		printDbgLevel(DebugAlways, "M_SYNC von FC20 erhalten. ", "Alle BMZ-Meldungen löschen");
		ZentralenReset();
	}

	//etwas auszuwerten -> to_process.is_done=true;
	if (process_message) {
		switch (to_process.pdu_type) {
			case INCIDENT:
				memcpy(&m_Incident.s_laenge[0],      &BacDataRx.s_body[4], 2);			  // 4-5
				memcpy(&m_Incident.s_id[0],	         &BacDataRx.s_body[6], 8);			  // 6-13
				memcpy(&m_Incident.c_state,          &BacDataRx.s_body[14], 1);			// 14
				memcpy(&m_Incident.time.s_time[0],   &BacDataRx.s_body[15], 8);			// 15-22
				m_Incident.time.ll_time /= 1000;    // ms nach s
				memcpy(&m_Incident.event.s_event[0], &BacDataRx.s_body[23], 4);			// 23-26

				m_Incident.c_property_length = BacDataRx.length.i_length - 21;
				memcpy(&m_Incident.s_property_list[0], &BacDataRx.s_body[27], m_Incident.c_property_length); // Liste kopieren

				if (ProcessPropertyList(m_Incident.c_property_length))
					FS20_2_FAT();
				else
				{
					printDbgLevel(DebugBmzIfWarning, "FC20 Meldung verworfen: ", "Property-Laenge oder Adresse ungueltig");
					ClearText();
					InitMsg(&FS20Msg);
				}
				to_process.is_done = true;//abgearbeitet
				break;
			case STATE:
				//if (cMyDevice == T_FBFDE || cMyDevice == T_FATFBFDE){//SH260303 FBF-LEDs immer auswerten!(z.B. SIT als Master)
					m_State.c_BMZ_element = BacDataRx.s_body[6];
					m_State.c_BMZ_state = BacDataRx.s_body[7];
					to_process.is_done = true;
					Process_M_State();
				//} else to_process.is_done = true;//nur abgehakt - nicht uebernommen
				break;
			case DEVINFO:
				to_process.is_done = true;
				AlarmReset(cMyAdr);
				StoerungReset(cMyAdr, bmzstoerReset);
				AbschaltungReset(cMyAdr);
				break;
			default:
				to_process.is_done = true;
				printDbgLevel(DebugBmzIfWarning, "Nachricht nicht verarbeitet: ", "Typ unbekannt");
				break;
		}
	}
	if (set_time.to_be_done) {
		SetTime(&set_time);
	}

	if (to_print.something) {
		switch (to_print.type) {
			case hex:
				printDbgLevelHex(to_print.level, to_print.text1, to_print.num);
				break;
			case dec:
				printDbgLevelInt(to_print.level, to_print.text1, to_print.num, 5);
				break;
			case str:
				printDbgLevel(to_print.level, to_print.text1, to_print.text2);
				break;
		}
		to_print.something = false;
	}
}

bool Process_M_Request(void)//zyklisch falls "Ruhe" zu senden: pruefen ob neue Taste an BMZ (anstatt "Ruhe")
{
	//return: false=keine neue Taste-> "Ruhe" senden; true: neue Taste wurde gesendet=nix "Ruhe" senden
	//SH260924 Letzte Taste zwischenspeichern und nochmals senden wenn Unterbrechung war
	static uint8_t LastButton[2]={0xFF,0xFF};//nur letzte gesendete Taste(SiemensFormat) zwischenspeichern falls Unterbrechung bei Uebertragung: erneut senden
	//ist Unterbrechung: komme nie hier an(keine Tasten abholen)

	//Schnittstelle war unterbrochen: nun wieder i.O: letzte Taste wiederholen
	if(TimeGap)
	{
		//CommTxString(COM1, "\tM_Request TimeGap:");CommTxChar(COM1, TimeGap);CommTxChar(COM1, LastButton[0]);//
		if(LastButton[0]!=0xFF)//Taste verpasst: letzte Taste nochmal senden außer: BMZr und UEpruef
		{
			//CommTxString(COM1, " OK");//
			Send_M_Request(LastButton[0], LastButton[1]);//jetzt senden
			LastButton[0]=0xFF;
			LastButton[1]=0xFF;
			m_Request.c_BMZ_element=0; //SH261028
			m_Request.c_BMZ_state=0;//SH261028
			return true;//SH261028 war false
		}
		//else CommTxString(COM1, " nee(war FF)");//
		TimeGap=0;
	}

	if (State_bacnet_initialised == T_STATE_RUNNING)//nur wenn Kommunikation grad laeuft
	{
		if (NewFBF4BMZ(&m_Request.c_FBF_element, &m_Request.c_FBF_state) && setTasterBytes(&m_Request))//neue Taste in Arr && Taste in "Siemens-Format" gewandelt
		{
			Send_M_Request(m_Request.c_BMZ_element, m_Request.c_BMZ_state);//jetzt senden
			//CommTxString(COM1, "\t FBFT_Sie");CommTxChar(COM1, m_Request.c_BMZ_element);CommTxChar(COM1, m_Request.c_BMZ_state);//
			//zwischenspeichern aber nicht BMZr und UEpruef
			if( ((m_Request.c_BMZ_element!= T_RTFIRE)&&(m_Request.c_BMZ_state!= TR_TEST))
				&&((m_Request.c_BMZ_element!= T_SYSTEM)&&(m_Request.c_BMZ_state!= TR_RESET)) )
			{
				LastButton[0]=m_Request.c_BMZ_element;//zwischenspeichern falls nun TimeGap und Taste fehlerhaft gesendet
				LastButton[1]=m_Request.c_BMZ_state;
			}

			m_Request.c_BMZ_element=0; //Element 0 gibts nicht SH241212
			m_Request.c_BMZ_state=0;//SH241212
			return true;//Taste wurde gesendet = keine "Ruhe" senden
		}
		else
			return false;//keine neue Taste: "Ruhe" senden
	}
	else//bin grad beim Neustart...
		return false;// "Ruhe" senden
}

// wird aufgerufen, wenn Telegramm interruptbasiert fertig empfangen wurde.
// Sollte nicht so lang dauern, da Aufruf im RX-Interrupthandler.
//Wenn relevant und auszuwerten: to_process.is_done = false;
void ReadTelegram(struct rx_buffer *rx_buf) {
	BacHeaderRx.c_frametype = rx_buf->bytes[frametype_idx];
	BacHeaderRx.c_destaddr  = rx_buf->bytes[dest_addr_idx];

	// geht mich nix an
	if ((BacHeaderRx.c_destaddr != c_bacnet_busaddr || BacHeaderRx.c_frametype > 0x81) && !(BacHeaderRx.c_destaddr == 0xFF && BacHeaderRx.c_frametype == 0x89)) {
		return;

	// aktuelle Zeit
	} else if (BacHeaderRx.c_destaddr == 0xFF && BacHeaderRx.c_frametype == 0x89) {
		memcpy(set_time.s_data, &rx_buf->bytes[data_start_idx + 3], 5);  //5Byte = ohne Sekunde
		set_time.to_be_done = true;
		//keine Antwort
		return;
	}

	//Checksum pruefen
	BacHeaderRx.c_bac_crc   = rx_buf->bytes[header_crc_idx];
	uint8_t c_header_chcksm = GetHeaderChecksum(frametype_idx, header_low_len_idx, rx_buf->bytes);
	if (c_header_chcksm != BacHeaderRx.c_bac_crc) {
		BacDataRx.c_msg_id    = rx_buf->bytes[msg_id_idx];
		SendSoon(confirm_negative);
		// &&& printASAP(DebugError, str, 0, "§ Eingehendes Telegramm ", "Headerchecksumme falsch");
		return;
	}
	//Checksum=OK:
	BacHeaderRx.c_srcaddr            = rx_buf->bytes[src_addr_idx];
	BacHeaderRx.length.c_length.high = rx_buf->bytes[header_high_len_idx];
	BacHeaderRx.length.c_length.low  = rx_buf->bytes[header_low_len_idx];

	// Data startet bei Idx 8
	// Keine Daten -> Ruheprotokoll
	if (BacHeaderRx.length.i_length == 0 && BacHeaderRx.c_frametype == 0x80 && BacHeaderRx.c_srcaddr == BMZ_ADDR && BacHeaderRx.c_destaddr == c_bacnet_busaddr)
	{
		// Wenn noch Daten/confirm... anstehen, keine Pollantwort sondern diese
		if (msg_to_send == nothing)
			SendSoon(bacnet_ruhe);//wenn noch nicht Initialisiert: INIT senden
		else
			SendSoon(msg_to_send);
		TimeOutTick = 0;
	}
	// Daten -> Verarbeiten und antworten
	else
	{
		if (!to_process.is_done) {
			//altes noch nicht fertig ausgewertet(weil seit letztem Datagramm noch keine ProcessBMZ() -> TODO: zwischenspeichern
			if (msg_to_send != devinfo)
			{
				SendSoon(confirm_negative);//SH260303 war confirm_positive -> negativ=wird hoff wiederholt? SH260303
				BacDataRx.c_msg_id = rx_buf->bytes[msg_id_idx];
			}
			else
				SendSoon(devinfo);//nochmal schicken...

			printASAP(DebugError, str, 0, "Eingehendes Telegramm ", "erhalten bevor vorheriges bearbeitet");//print as soon as possible
			return;// dieses Datagramm = verloren
		}

		BacDataRx.c_msg_info           = rx_buf->bytes[msg_info_idx];
		BacDataRx.c_PDU_type           = rx_buf->bytes[pdu_type_idx];
		BacDataRx.c_msg_id             = rx_buf->bytes[msg_id_idx];
		BacDataRx.length.c_length.high = rx_buf->bytes[data_high_len_idx];
		BacDataRx.length.c_length.low  = rx_buf->bytes[data_low_len_idx];
		BacDataRx.crc.c_crc.high       = rx_buf->bytes[rx_buf->idx - 2];
		BacDataRx.crc.c_crc.low        = rx_buf->bytes[rx_buf->idx - 1];
		memcpy(BacDataRx.s_body, &rx_buf->bytes[data_start_idx], BacHeaderRx.length.i_length);

		//innere checksum pruefen
		data_chcksm.i_chcksm = GetDataChecksum(data_start_idx, data_start_idx + BacHeaderRx.length.i_length - 1, rx_buf->bytes);
		if (data_chcksm.i_chcksm != BacDataRx.crc.i_crc) {
			SendSoon(confirm_negative);
			// &&& printASAP(DebugError, str, 0, "Eingehendes Telegramm ", "Datenchecksumme falsch");//SH250113kommtnachUhrsetzen
			return;
		}

		//Checksumme=OK:
		TimeOutTick = 0;

		switch ((PDU_t)BacDataRx.c_PDU_type) {
			case DEVINFO:
				if (BacDataRx.s_body[6] == T_TAG_GET && BacHeaderRx.c_destaddr == c_bacnet_busaddr) {
					SendSoon(devinfo);

					to_process.is_done = false;//...ist noch auszuwerten
					to_process.pdu_type = DEVINFO;
				}
				break;
			case SYNC:
				to_process.sync_pending = true;//Empfangsslot fuer die erste Folgemeldung frei lassen
				if (BacDataRx.c_msg_info & CONFIRMATION_EXPECTED) {
					SendSoon(confirm_positive);
				}
				break;
			case UGA:
			case REQUEST:
			case CONFIG:
			case UGACTRL:
				if (BacDataRx.c_msg_info & CONFIRMATION_EXPECTED) {
					SendSoon(confirm_positive);
				}
				break;
			case INCIDENT:
				// Fester Meldungsteil: 21 Byte; Property-Liste muss vollstaendig in den Puffer passen.
				if (BacHeaderRx.length.i_length < 27 || BacDataRx.length.i_length < 21
						|| BacDataRx.length.i_length > BacHeaderRx.length.i_length - 6
						|| BacDataRx.length.i_length - 21 > sizeof(m_Incident.s_property_list))
				{
					SendSoon(confirm_negative);
					break;
				}
				if (BacDataRx.c_msg_info & CONFIRMATION_EXPECTED) {
					SendSoon(confirm_positive);
				}
				to_process.is_done = false;
				to_process.pdu_type = INCIDENT;
				break;
			case STATE:
				if (BacDataRx.c_msg_info & CONFIRMATION_EXPECTED) {
					SendSoon(confirm_positive);
				}
				to_process.is_done = false;
				to_process.pdu_type = STATE;
				break;
			case CONFIRM:
				break;
			default:
				SendSoon(confirm_positive);

				printASAP(DebugBmzIfWarning, hex, BacDataRx.c_PDU_type, "Eingehendes Telegramm: Unbekannte PDU ", NULL);
				break;
		}
	}
} //ReadTelegram()

/** Achtung: Laeuft im Interrupt-Kontext */
void SendSoon(enum msg_to_send type) {
	msg_to_send = type;
	ReStartTimer(m_Timer_send);TimeTickSend=0;

}

//aufgerufen in ProcessBMZ() ob etwas zu senden und nach 60ms aus Timer: senden auch wenn noch nicht ausgewertet bevor zu spaet(unguenstig: !TimerInterrupt! )
void TimeToSendBmz(void)//SH260303 ausgelagert aus ProcessBMZ
{
	//Antwort sollte 5-75ms gesendet werden: wenn Antwort zu senden: startTimer m_Timer_send alle 10ms OnTimerSend()//TimeTick_send+=10
	//TimeToSend() wird immer in ProcessBMZ() aufgerufen und aus Timer falls nicht aus ProcessBMZ() = Notnagel !TimerInterrupt!
	//if (GetTimerState(m_Timer_send) == TIMER_STOPPED && GetTimerState(m_Timer_SendTimeout) == TIMER_RUNNING)// >5m...<75ms -> snden...
	if ( (TimeTickSend>=5) && (TimeTickSend<75) )// >5m...<75ms -> snden...
	{

		StoppTimer(m_Timer_send);TimeTickSend=0;//StoppTimer(m_Timer_SendTimeout);
		switch (msg_to_send)
		{
			case devinfo:
				Send_M_DevinfoInit();
				break;
			case confirm_positive:
				Send_M_Confirm(true);
				//CommTxChar(COM7, 'B');//
				break;
			case confirm_negative:
				Send_M_Confirm(false);
				//CommTxChar(COM7, 'C');//
				break;
			case ruhe://nie genutzt
			case bacnet_ruhe:
				ProcessBacnetRuhe();//wenn noch nicht Initialisiert: Send_M_DevinfoInit()
				//CommTxChar(COM7, 'D');//
				break;
			case nothing:
				// &&& printDbgLevel(DebugBmzIfWarning, "§ Sendetimer aufgerufen ", "aber nix zum Senden");
				break;
		}
		msg_to_send = nothing;
	}
	//else if (GetTimerState(m_Timer_SendTimeout) == TIMER_STOPPED && msg_to_send != nothing) {
	else if ((TimeTickSend>=75) && msg_to_send != nothing)//war zu spaet - eigentlich nie hier da in Timer abgefangen
	{
		// &&& printDbgLevel(DebugBmzIfWarning, "§ Telegramm senden. Timeout, aber noch Nachricht zu senden: ", (char *)s_msg_to_send[msg_to_send]);
		msg_to_send = nothing;
		//CommTxChar(COM7, 'Z');//
		StoppTimer(m_Timer_send);TimeTickSend=0;
	}
	//else: noch <10ms = noch warten mit senden


}

#endif//ifdef BMZ_
