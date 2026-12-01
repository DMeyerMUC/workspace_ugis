	/************************************************************************
*                                                                       *
*  FILE        : if_mobileF.c  mit LTE                	                *
*  DATE        : 20.06.2011                                             *
*  DESCRIPTION : SM3 mobileF Koppelung ueber COM0      				          *
*                a) Koppelung ueber WUT COM server 58631                *
*                b) Koppelung ueber GSM modul CT63 Terminal             *
*  CPU TYPE    : H8S/2378F                                              *
*  Created		 	: D.Meyer                                               *
*  Rev.        : 3.0 SH                                           			*		 
*                                                                       *
*  Copyright 2011 SCHRANER GmbH                                         *
*                                                                       *
*  GSM Documentation CT63_AT_commands.pdf 														  *
*	                                                                      *
*  DM120613 Handle +CME ERROR: operation of service temporary not 		  
*					 allowed																									    
*	DM120613  Reset of the device																		      
*	DM120717  Syscon Debug von mobileF Schnittstelle									    		
*	DM130617 Reveive Status for Buttons and switches						 			    
* DM150421 Warum an dieser Stelle ClearMobileFStoerung						      
* DM150423 Loeschbit setzen																							
*	DM150428 mobileFLanError statt LANError                               
*					 Wenn keine Verbindung zur DB anders loeschen									
*	SH160212 BuildHttpMsg Blank entfernen in Gruppe/Melder 		Z.390				
* SH160310 Read_LAN() und Reag_GSM() Pusserüberlauf verhindert sz_RecStr
* 				 Neu replaceSymbol anstatt replaceBlank() und replaceUmlaut() 
* 				 ersetzt in BuildHttp()																			  
* SH160311 OnTimerLAN/GSM()	Poll- und Störmeldezeit als define  			  
* SH160323 sz_GSM_cmd[] und szHttpCmd[] größer: 255->320							  
* SH160812 GSM bei HB-Time==12 = MaxSpeed für Schaltfunktionen = HB ohne Zwischenpause 
* SH161117 GSM überarbeitet CT63 und CT63NG						 								  
* SH161208 GSM_Step-> GSM_SubStep / An Server nun POST(nicht mehr GET)  
* DM170215 DB fordert Update an																					
*	DM170215 Korrektur Type definition																		
*	SH170301 BuildHttpMsg() begrenzt			  															
* SH170301 ser_Read_GSM() und ProzessGsm() AT^SICS aufgeteilt					  
* SH170301 Version f																	 								  
* SH170406 Bei LAN Delay nach Empfand vor senden												
* DM170822 bMobileFFail eingefuegt damit Programm nicht auf einer 			
*					 Meldung haengenbleibt 																		    
* DM170822 DB fordert Neustart																				  
*																											 								  
* HB-Zeit: 			OnTimerLan() Z1026 "if ((timer_mobileF_count %..."           
* mobF-SStörung 	nach 5x HBOK-Ausfall																	
*																																				
* Version: d: TimerGSM überarbeitet(Hardwarereset zu oft!!							
*						ReadLan() und ReadGSM() ERR0032 No such Projekt hinzu				
* SH171107 BuildHttpMsg() nun Gruppe(tmp2) auch 11-Stellig																																				
* SH171222 Funktionsreihenfolge geändert/ sortiert, LTE hinzu																										 								  
* 		*nach Konfig senden AT+R=Reset? wenn Modem"neu" geht erst nach Neustart. = nach jedem Reset vom SM3 mach Modem noch einen Reset?!		
* 		*Änderungen von Dieter(30.1.18) bei GSM in diese Datei einfügen																								 								  
* DM180129 Version i: at^sisw=0,xxx  mehr als 127 Zeichen durch Verwendung ^SISW		
*					 CT63_AT_commands.pdf 10.8 AT^SISW Internet Service Write Data
* SH180219 ProzessGSM()immer komplette Konfig in Modem senden, ser_Read_GSM() bei Empfang "ERROR auch Hardwarereset	
* SH180321 AlleMeldungenLoeschen() anstelle ZentralenReset() hinzu weil nicht funktioniert; mobileFLanError berichtigt
* SH180328 bei CTp63NG am Anfang Schmutz = "tmp" zum zerstoeren am Anfang, FW/Modemversion hinzu bei HB(auslesen bei Init Modem)
*          sende HB als Debug mit Projektnamen, Server			
* SH180416 G781 auch als LAN				
* SH180419 Pollzeit und Stoermeldezeit variabel von Server zu setzen, SetHbTime() CmdHbTime() hinzu																			 								  
* SH180607 TimerMR nur SetTimer() wenn noch nicht gibt	
* SH180615 LTE Überarbeitung Befehle
* SH180625 Modem nur an SM3 möglich	-> nur bei #ifdef SM3	(InitGSM() und ProcessGSM() bei SIT leer, andere GSM-Funktionen komplett raus, DmdGSM() auch von LTE genutzt)																	 							
* SH180628 Stö.mobileF=STOERUNG(war FATSTOERUNG); Wenn BMZ-Reset HB"0" an Server sofort; wenn keine HB-Zeit von Server
* SH180629 GSM: rxErrCount bei RESET kurz vor Störtime(wenn noch nie was 
* SH180927 Ver.k Empfang-Modem bei HB mit übermitteln
* SH181017 timer_mobileF_count(LAN) uInt-> uShort, bei HB=1, 
*						in Timer_LAN() TimterCMD_LAN begrenzung 250->0xf000 erweitert sonst kein HB>120s möglich
*						sStoerTime=240 (fest: wenn HB-Err->HBTime=20s-> alle 20s und nach 240s Störung melden)
*						"Heartbeat in xx sec" hinzu
* SH181026 Debugausgabe AlleMeldungenLoeschen();Derzeit Pollzeit Start/nach keine Antwort =20/30sec -> in Init() auf LAN_POLL_TIME / GSM_POLL_TIME 
* SH181122 bei GSM/PBMOBI OnTimerGSM() Störung melden wenn SIM fehlt/defekt hinzu
* SH181217 Plausibilitätskontrolle HB-Zeit verändern(max. 900s), LTE alle 3HB nur 1x Empfang auslesen
* SH190305 Recive Error von Server wieder in Betrieb
* SH190705 Umschaltung LAN 19200/115200bps OnTimerLan() ->bei verifizierung siehe cYXSerSpeed(nur Umschaltung solange noch nie etwas von Server empfangen)
* SH190905 "warten..." nur bei debugLevel
* Hinweise Lonid: LTE: URL-Befehl ohne Leerzeichen; CSQ bei LAN vordefinierten ohen Leerzeichen
*
*
*chkForUnplausibel() angelegt aber nicht in Betrieb / getestet(bei Brandenburg-Tdf bleiben immer wieder derartige Meldungen stehen...
*?Ausgabe "Heartbeat in sec:" im Trace - warum??(bei BC600 LXBC609c_181203.1244)
* ?Wenn HB-Zeit groß: Serverabgleich erst spät! -> Server stellt HB-Zeit runter??
* ?SM3 als Wählgerät "PBWAEL9a" oder immer in PBMOBI(bei kleinen Modul darf FBF nicht aktiviert?!): IN1 if(Text1=FEUER)->Meldungsliste AL / oder IN1-4=Alarm, IN5-8=Stö
*
* MS241115 Berechnung des zu sendenden Status (01, 02, 04, 08, 16) angepasst wegen hinzufuegen von Technischen Alarmen und darauffolgendes Fehler finden (Anzahl Meldungen im Heartbeat pro Kategorie <-> Anzahl gesendeter Meldungen pro Kategorie)
* 				 Jetzt Meldungen so senden, wie sie in CountMessages gezaehlt werden.
* SH250630 Nach Start erst mal Gateway-LED blinken lassen solange Modem startet bis HB/Msg senden...
* SH250718 Gebug etwas verkuerzt, HB-Debug mit Ausgabe der Anz AL/ST/...
* SH260624 Schaltfunktionen hinzu (mit SIO8)
*
************************************************************************/ 

#include "init.h"

#ifdef deviceFAT6//SH240118 wie ESPA(gleiche LED weil nie ESPA und mobileF)
	#define LED_mobileF LED_DIAG4
#elif defined(deviceSM4) || defined(deviceSM4_1a)
	#define LED_mobileF LED_DIAG_ESPA_GE
#endif

#ifdef deviceFAT6

#else


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//device_hw
#include "hardware.h"
#include "seriell.h"

#include "measurements/sm4_pin_config.h"

//interface
#include "if_mobileF.h"

// shared
#include "anzeige.h"
#include "timer.h"
#include "syscon.h"
#include "seriell.h"
#include "meldungen.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "checksum.h"//SH240605hinzu
#include "rtc.h"
#include "strings.h"

// WA
#include "frontend.h"


// TODO +++
//com_t COM_mobileF = COM7;
//sci_hdl_t SCI_mobileF_handle = SCI_CH_7_handle;


/// globale Variablen
char szCurrentModem[21]        = "No_modem_name_chosen";
uint8_t m_Timer_mobileF        = 0;          // Timer 500ms für HB
uint8_t m_Timer_mobileF_Err    = 0;          // Timer warten auf Antwort wenn zu Server gesendet
uint8_t m_Timer_WhereIs        = 0;          // SH240605 erst in _new - nur dass ruhig

char szCSQ[10]                 = "LAN";      // Signalstärke auch mit HB übermitteln //SH180927

char s_module[11]              = {0};        // Modulname, der in DbgMobileF ausgegeben wird

char mobF_rx_buffer[MOBF_RX_BUFFER_SIZE] = {0};        // Puffer fuer empfangene Zeichen
int mobF_rx_buffer_idx              = 0;          // Index in Puffer

/// lokale Variablen
typedef enum {
	NONE,
	LAN,
	LTE,
	TRB,
} t_mobileF_device;
t_mobileF_device mobileF_device = NONE;      // Welches Geraet bin ich?
unsigned char cFlagMobileF      = 0;         // Bedeutung siehe Header

const char * const s_MOBILEF_FLAGS[] = {
		[TCP_MODE] 								= "TCP mode",
		[CONFIG_STILL_RUNNING] 		= "conf ongoing",
		[MSG2SERVER_READY] 				= "msg2server ready",
		[WAIT_FOR_CMDEND] 				= "wait4cmdend",
		[READY_TO_SEND] 					= "ready2send",
		[WAIT_FOR_REPLY] 					= "wait4reply",
		[READY_TO_SEND_AGAIN] 		= "ready2sendagain",
		[IS_REBOOTING] 						= "rebooting",
		[IS_CONFIG_REPLY_TIMEOUT] = "conf reply timeout",
};

uint8_t m_Timer_ready_to_send_again  = 0xFF;
uint8_t m_Timer_config_reply_timeout = 0xFF;
uint8_t m_timer_GatewayBlink=0;//SH250630
char szHttpCmd[320];                         // Command to the http server
unsigned short sHB_Time            = STARTUP_POLL_TIME;
unsigned short sStoer_Time         = 0;
unsigned short rxErrCount          = 0;      // Zähler ausgefallene sec HB-Antwort SH180419 nun short
unsigned char HB_ok_ctr            = 0;      // zählt HBOK... 
unsigned short timer_mobileF_count = 0;      // alle 500ms in Timer LAN hochgezählt -> HB-Time

bool shall_build_HB                = false;

#define S_DBG_MSG_ON_SEND_LEN      60
char s_dbg_msg_on_send[S_DBG_MSG_ON_SEND_LEN] = {0};    // Wird beim Senden einer Nachrich als Debug ausgegeben (z.B. HB oder Meldung xy) 

bool is_encryption                  = false;

/// Prototypen
void InitmobilefIf();                        // Programmstart Initialisieren

void SetMobileFStoerung();
void ClearMobileFStoerung();

void OnTimerMobileF();                       // alle 500ms
void OnTimerReadyToSendAgain();
void OnTimerConfigReplyTimeout();
void OnTimerRecErr(void);

void BuildHttpHB(t_mobileF_device module);
void BuildHttpMsg(struct MELDUNG *Msg, t_mobileF_device module);
void BuildTail();

uint8_t isNewMsgInQueue();
void SendToServer(char *msg);

unsigned char MobileFAntwort(char* szHbTime);

void SetCmd(char* szCmd);
void SetHBTime(short hbtime);
void CmdHbTime(char* szHbTime);

uint8_t ChkQueue(struct MELDUNG *Liste);      // Meldungslisten durchsuchen ob etwas zu senden
void DBUpdate(struct MELDUNG *Liste);        // Meldungslisten durchsuchen
void chkForFail(struct MELDUNG *Liste);


static void AlleMeldungenLoeschen(void);     // SH180221 wie Zentralenreset aber in UGISBus schneller - nur gültig in mobileF.c

char* delZero(char *szText, char *szReturn); // Remove leading 0
char* replaceSymbols(char *szText, char *szReturn);

void chkForUnplausibel(struct MELDUNG *Liste); // TODO: Nicht verwendet
void OnTimerGatewayBlink(void);//SH250630 LED soll erst mal blinken																																	 
//==================================================================================================


void StoppWhereIs() {}//SH240605 erst im neuen
void BuildDeviceNewTimeCmd(tmUnix_t unix_time, char* mySource) {}//SH240605 erst im neuen

com_t get_mobileF_COM() {
	return mobileF_device == TRB ? COM7 : COM11;
}
sci_hdl_t get_mobileF_handle() {
	return mobileF_device == TRB ? SCI_CH_7_handle : SCI_CH_11_handle;
}


void DbgMobileF(t_DebugLevel level, char* VName, char* Value) {
// MS230330 TODO +++
	if (isDebugLevel(level)) { //SH bei GSMDEBUG wird alles ausgegeben
		CommTxString(COM_DBG, s_module);
		CommTxString(COM_DBG, ": ");
		if (strlen(VName) > 0) {
			CommTxString(COM_DBG, VName);
			CommTxString(COM_DBG, ". ");
		}
		CommTxString(COM_DBG, Value);
		CommTxString(COM_DBG, ".\n");
	}
}
//**********************************************************************************************

void SetMobileFStoerung()
{
	struct MELDUNG ActMsg;
	// TODO: LED definieren oder raus
  #ifdef LED_mobileF
		SetLed(LED_mobileF,tLED_ON);
	#endif
	InitMsg(&ActMsg);
	ActMsg.cModus = SET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,(char *)s_gruppe_stoerung_mobilef);
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
  strncpy(ActMsg.szText2 ,s_mobilef_schnittstelle_21[currentLanguage], 20);
  strcpy(ActMsg.szText3, szRtcTime);
	MsgAdd(ActMsg, sSrcDevice);
	SetByte(&RelErrStatus, RelErrMobF, ON);		// Error BIT fuer ESPA Stoerung setzen
	mobileFLanError = true;

	SysEvent2Flash("ERR004 mobileF-Störung");
}
//**********************************************************************************************

void ClearMobileFStoerung()
{
	struct MELDUNG ActMsg;
	// TODO: LED definieren oder raus
  #ifdef LED_mobileF
		SetLed(LED_mobileF,tBLINK);
	#endif
	InitMsg(&ActMsg);
	ActMsg.cModus = RESET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,(char *)s_gruppe_stoerung_mobilef);
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
  strncpy(ActMsg.szText2 ,s_mobilef_schnittstelle_21[currentLanguage], 20);
  SetByte(&RelErrStatus, RelErrMobF, OFF);		// Error BIT fuer ESPA Stoerung setzen
	mobileFLanError = false;
  MsgDelete(ActMsg, sSrcDevice);

	SysEvent2Flash("INF003 Keine mobileF-Stör.");
}
//**********************************************************************************************


//Init Fuktionen***********************************************************************************************

void InitmobilefIf()     // Programmstart Initialisieren aufgerufen ende InitmobilefInterface()
{
	m_Timer_mobileF_Err = SetTimer(1000, OnTimerRecErr); //Timer 1s fuer Fehlererkennung ... 
	StoppTimer(m_Timer_mobileF_Err);                     // Restart wenn etwas an Server gesendet
	printDbgLevel(DebugAlways, "§ DBG5000 Set Timer      ","m_Timer_mobileF_Err");
	printDbgLevel(DebugAlways, "§ DBG5001 Init Interface ","mobileF");
	ClearMobileFStoerung();

	//FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_2HZ);//SH250630 geht hier noch nicht weil noch Lampentest
	m_Timer_mobileF = SetTimer(500, OnTimerMobileF);

	switch (mobilefConfig->connectionType)//z.Zt in SysconPro: Keine, Teltonika, LTE-M
	{
			/* LAN gibts nicht mehr im SysconPro -> default
		case mLAN:
			mobileF_device = LAN;
			sStoer_Time    = LAN_STOERTIME;
			strcpy(s_module, "LAN-Modul");
			m_Timer_ready_to_send_again  = SetTimer(LAN_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSendAgain);
			m_Timer_config_reply_timeout = SetTimer(LAN_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
			StoppTimer(m_Timer_ready_to_send_again);
			StoppTimer(m_Timer_config_reply_timeout);
			// TODO +++ InitLAN();
			break;
			*/
		case mTRB255:
				//CommTxString(COM1, "\t->Init TRB...\t");//																
				mobileF_device = TRB;
				strcpy(s_module, "TRB-Modem");
				sStoer_Time = TRB_STOERTIME;
				m_Timer_ready_to_send_again  = SetTimer(TRB_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSendAgain);
				// TODO +++ Kann vermutlich weg
				m_Timer_config_reply_timeout = SetTimer(TRB_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
				StoppTimer(m_Timer_ready_to_send_again);
				StoppTimer(m_Timer_config_reply_timeout);
        InitTRB();
        break;
		case mLTE:
				//CommTxString(COM1, "\t->Init LTE...\t");//																				
				mobileF_device = LTE;
				strcpy(s_module, "LTE-Modem");
				sStoer_Time = LTE_STOERTIME;
				m_Timer_ready_to_send_again  = SetTimer(LTE_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSendAgain);
				m_Timer_config_reply_timeout = SetTimer(LTE_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
				StoppTimer(m_Timer_config_reply_timeout);
				InitLTE();
			break;
		default:
			//CommTxString(COM1, "\tERR NO MODEM ->t_IfConfError\t");//																												
			printDbgLevel(DebugError, "Fehler: mobileF ", "kein LTE oder LAN gewählt");
			strcpy(s_module, "No Module");
			mobileFInterface = t_IfConfError;
	}

	//CommTxString(COM1, "\nInit Module:");CommTxChar(COM1, mobilefConfig->connectionType);//

	SetHBTime(STARTUP_POLL_TIME);
	printDbgLevelInt(DebugAlways, "§ Heartbeat-Time mobileF ", STARTUP_POLL_TIME, 3);

	// Bereit zum Senden
	setcFlagMobileF(READY_TO_SEND_AGAIN, SET_FLAG);
}

void InitmobilefInterface() 				// Pruefen ob mobileF Interface aktiv ist und gegebenenfals starten; aufgerufen in main
{
	uint16_t myCs = 0;

	if (sysconpro_config.ExternesProtokollWebAccessor()) {  //mobileF in Konfig aktiv
		mobileFInterface = t_IfYes;			// Konfiguration Aktiv ueber SysconPro   andere Moeglichkeit BU_mobileF.c
	}

	if (mobilefConfig->connectionType == mTST) {		//DM251014
		mobileFInterface = t_IfNo;
		printDbgLevel(DebugError, "ERR2003 mobileF Konfiguration ", "Kein Gerät ausgewählt");
	}

	if (t_IfNo == mobileFInterface) 		// Interface ist nicht Aktiv
	{
		printDbgLevel(DebugExternIfWarning, "INF4201 mobileF Interface  ", "Nicht Aktiv");
		R_GPIO_PinWrite(LTE_LAN_nRESET, GPIO_LEVEL_LOW);		// LTE-/LAN-Modul aus. LAN-Modul wird sonst unnoetig warm.
		return;
	}
	printDbgLevel(DebugAlways, "DBG4008 sz_mobilefId ",mobilefConfig->sz_mobilefId);


	if (strlen(mobilefConfig->sz_mobilefId) != 9) {
		mobileFInterface = t_IfConfError;
		printDbgLevel(DebugError, "ERR2004 mobileF ", "mobileF nicht konfiguriert");
		return;
	}

	if (pos(mobilefConfig->sz_mobilefId, "mobileF") != 0) {
		mobileFInterface = t_IfConfError;
		printDbgLevel(DebugError, "ERR2005 mobileF ", "mobileF nicht konfiguriert");
		return;
	}

	myCs = GetIBM_CRC16((uint8_t *) &mobilefConfig->sz_mobilefId[0], 0,  sizeof(mobilef_t) - 2);
	if (myCs != mobilefConfig->CSmobileF)  {
		mobileFInterface = t_IfConfError;
		printDbgLevel(DebugError, "ERR2006 mobileF ", "Checksummenfehler mobileF nicht konfiguriert");
		return;
	}

	if (strlen(mobilefConfig->sz_SM4ID) == 0) {			//DM251014
		mobileFInterface = t_IfConfError;
		printDbgLevel(DebugError, "ERR2007 mobileF ", "SM4ID nicht konfiguriert");
		return;
	}

	if (strlen(mobilefConfig->sz_Project) < 4) {			//DM251106  sz_Project ist richtig
		mobileFInterface = t_IfConfError;
		printDbgLevel(DebugError, "ERR2008 mobileF ", "Projektname nicht konfiguriert");
		return;
	}

#ifdef RTraceSM4Activ
	printDbgLevel(DebugExternIfWarning, "WRN4008 ***** ACHTUNG","UGISBusTRACE ist Activ ");
	printDbgLevel(DebugExternIfWarning, "WRN4009 ACHTUNG","mobileF Interface nicht Activ  ");
	return;
#endif
#ifdef RTraceSM3Activ
	printDbgLevel(DebugExternIfWarning, "WRN4008 ***** ACHTUNG","BMZ UGISBusTRACE ist Activ ");
	printDbgLevel(DebugExternIfWarning, "WRN4009 ACHTUNG","mobileF Interface nicht Activ  ");
	return;
#endif

	m_timer_GatewayBlink=SetTimer(10*1000, OnTimerGatewayBlink);//SH250630																																		 
	printDbgLevel(DebugAlways, "DBG2201  Start mobileF Version", MOBILEF_VERSION);
	mobileFInterface = t_IfRunning;
	InitmobilefIf();
}

void OnTimerGatewayBlink(void)//SH250630
{
	StoppTimer(m_timer_GatewayBlink);
	KillTimer(&m_timer_GatewayBlink);
	//CommTxString(COM1, "\t->Timer: BLINK ONt");//
	FT_Set_LED(devWA_FT, LED_SIT_Gateway, tLED_2HZ);//SH260630 soll am Anfang blinken -> bis ersten HB: Send=OFF - Receive=ON
}
//**********************************************************************************************


//Allgemeine Fuktionen**********************************************************************************************
void ProcessmobileFInterface() 			// in Main aufgerufen
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	if (t_IfNo == mobileFInterface)
		return; 

	// Wenn Interface nicht aktiv nix tun (ausser LTE konfiguriert noch)
	if (t_IfRunning != mobileFInterface) {
		if (LAN == mobileF_device || TRB == mobileF_device)
			return;
		else if ((LTE == mobileF_device) && !getcFlagMobileF(CONFIG_STILL_RUNNING)) 
			return;
	}

	// Bereit fuer HB
	if (shall_build_HB && !getcFlagMobileF(WAIT_FOR_REPLY) && !getcFlagMobileF(MSG2SERVER_READY))
	{
		BuildHttpHB(mobileF_device);
		shall_build_HB = false;
	}

	if (mobileF_device == LTE) {
		ProcessLTE();
	} else if (mobileF_device == TRB) {
		ProcessTRB();
	} else if (mobileF_device == LAN) {
		// TODO +++ProcessLAN();
	} 
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				OnTimerMobileF()
//						alle 500ms aufgerufen
//Return:			 void
//Version:				V1
//SH180419 #define LAN_POLL_TIME -> sHB_Time(variabel von Server)
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerMobileF()	//alle 500ms, aber erst nachdem Modem gestartet
{
	//unsigned short timer_mobileF_count //alle 500ms hochgezählt bis HB-Time | bei HB/Msg-senden=1

	timer_mobileF_count++; //überlauf 546min=32000sec
	if ((timer_mobileF_count > (sHB_Time * 3)) && (timer_mobileF_count > (3 * sStoer_Time)))
		timer_mobileF_count = 1; //SH181217 hinzu wenn 1,5fache HB-Zeit rum und kein HB ausgelöst(z.B.HB_Time verändert)

	//Lebenszeichen in Debug für jeden alle 30s
	if(((timer_mobileF_count % 60) == 0) && (sHB_Time - (timer_mobileF_count / 2) > 3))
		printDbgLevelInt(DebugExternIfInfo, "§ DBG4052 Heartbeat in sec:",sHB_Time-(timer_mobileF_count/2),4);//SH181017

	if ((timer_mobileF_count % (sHB_Time *2)) == 0)
	{
		shall_build_HB      = true;	    // next processServer HB senden
		timer_mobileF_count = 1;        // HB-Time Neustart //SH181017
	}
	//CommTxString(COM1, "\tTimer State:");CommTxChar(COM1, cFlagMobileF);//																																			 
}

//**********************************************************************************************
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				SetCmd()
//						bei "Res1588" Button/Switchstellung extrahieren und umsetzen
//Return:			 void
//Version:				V2.0 SH260624 mit Schltern(kompatibel mit alten SIO8)
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SetCmd(char* szCmd)		//DM130617
{
	//Relais: DOWN=aus; UP=on;
	int8_t i=0;
	char sz_btn[4];
	char sz_sw[4];
	short iNewButton, NewSwitch, ChangeSwitch, tmp;
	static unsigned short cmdCurentSwState = 0xAFFE;//Init: alle =ON

	//extrahieren
	memcpy(&sz_btn[0], &szCmd[12], 3);//RES1588 BTN=000 SWI=000
	sz_btn[3] = 0;
	memcpy(&sz_sw[0], &szCmd[20], 3);
	sz_sw[3] = 0;

	//CommTxString(COM1, "\t\tSetCmd btn:");CommTxString(COM1, sz_btn);CommTxString(COM1, " sw:");CommTxString(COM1, sz_sw);//
	printDbgLevel(DebugExternIfDebug,            "§ receive sz_btn:", sz_btn);
	printDbgLevel(DebugExternIfDebug, "                      sz_sw:", sz_sw);
	//                           § = "10:44:35.886"



	//Taster
	iNewButton = atoibf(sz_btn, 10);//wandeln
	if (iNewButton != 0)  // Da ist eine Taste gedrueckt
	{
		printDbgLevelInt(DebugExternIfInfo, "              Set Button ", iNewButton, 3);
		// DOWN=aus; UP=on; Timer dass Taster wieder aus nach 3sec ist in SIO8
		if ((iNewButton & 0x01) == 0x01)	FBFTaste2Arr(T_OUT1, T_UP); 	//T_OUT1 = unterstes Relais = Taster1 (Timer in SM3?)
		if ((iNewButton & 0x02) == 0x02)	FBFTaste2Arr(T_OUT2, T_UP); 	//T_OUT2 = 2.Relais von unten = Taster2
		if ((iNewButton & 0x04) == 0x04)	FBFTaste2Arr(T_OUT3, T_UP); 	//T_OUT3 = 3.Relais von unten = Taster3
		if ((iNewButton & 0x08) == 0x08)	FBFTaste2Arr(T_OUT4, T_UP); 	//T_OUT4 = 4.Relais von unten = Taster4
		//TODO erweitern falls mehr Buttons
		if (iNewButton > 0x0F) printDbgLevelFormat(DebugExternIfWarning, "              WRN0065 unknown mobileF-Button: 0x%x",(iNewButton&0xFFF0));//oder zukuenftig
		//ReStartTimer(m_timer_mobileFButton_Reset);// unnoetig: Timer Taster loslassen in SIO8
	}	

	//SH260619 Schalter hinzu:
	NewSwitch = atoibf(sz_sw, 10); //wandeln T_OUT1 = 0x05 -> Bit0 in NewSwitch
	if (cmdCurentSwState != NewSwitch)//etwas anders
	{
		//CommTxString(COM1, "\t NewSwitch=:");CommTxShort(COM1,NewSwitch );//
		printDbgLevelInt(DebugExternIfInfo, "              Set Switches ",NewSwitch,3);
		ChangeSwitch = cmdCurentSwState ^ NewSwitch;//diese haben sich geaendert
		if(cmdCurentSwState==0xAFFE)ChangeSwitch=0x0007;//nach init: haben sich alle geändert TODO: wenn noetig erweitern - derzeit nur 4Schalter
		//CommTxString(COM1, "\t geaendert:");CommTxShort(COM1,ChangeSwitch );//

		for(i=0;i<16;i++)//geaenderte Bits einzeln
		{
			tmp=0x01<<i;//dieses Bit Betrachten
			if(ChangeSwitch & tmp)//erstes Bit hat sich geaendert
			{
				//CommTxString(COM1, "\t Bit hat sich geaendert:");CommTxChar(COM1,i+1 );CommTxChar(COM1,tmp );//
				switch(i+1)//Ausgangsnummer hat sich geaendert
				{
					//UP = ON / DOWN=OFF
					case 1: if(NewSwitch & tmp) FBFTaste2Arr(T_OUT5,T_UP); //T_OUT5 = Schalter1
				 		 	 	 	else FBFTaste2Arr(T_OUT5,T_DOWN);
				 	 	 	 	 	break;
				 	case 2: if(NewSwitch & tmp) FBFTaste2Arr(T_OUT6,T_UP); //T_OUT6 = Schalter2
				 	 	 	 	 	else FBFTaste2Arr(T_OUT6,T_DOWN);
				 	 	 	 	 	break;
				 	case 3: if(NewSwitch & tmp) FBFTaste2Arr(T_OUT7,T_UP); //T_OUT7 = Schalter3
				 	 	 	 	 	else FBFTaste2Arr(T_OUT7,T_DOWN);
				 	 	 	 	 	break;
				 	case 4: if(NewSwitch & tmp) FBFTaste2Arr(T_OUT8,T_UP); //T_OUT8 = Schalter4
				 	 	 	 	 	else FBFTaste2Arr(T_OUT8,T_DOWN);
				 	 	 	 	 	break;
				 	//5...15 Zukuenftige Ausgaenge?
				 	default: printDbgLevelFormat(DebugExternIfWarning, "              WRN0066 unknown mobileF-Switch: %i",(i+1));//oder zukuenftig
				}
			}
		}
		cmdCurentSwState = NewSwitch;
	}

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				CmdHbTime()
//						bei "Res0024" HB-Zeit verändern
//Return:			 void
//Version:				V1.0 SH
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void CmdHbTime(char* szHbTime)		//
{
	char sz_Time[5] = {0};  //Zeit in sec 4stellig
	short hbtime;     //Zeit in hex
	char i = 0;       //temp
	
	//extrahieren
	i = 0;
	while (i < 4 && szHbTime[i+15] != ' ') {
		sz_Time[i] = szHbTime[i+15];
		i++;
	}
	//memcpy(&sz_Time[0], &szHbTime[15], 4);              //RES0024 HBTIME=0030 siehe mobilefApi.php
	sz_Time[4] = 0;                                   //Textende

	//plausibel? //SH181017
	for(i = 0; i < 5; i++)
	{
		if((sz_Time[i] < 0x29) || (sz_Time[i] > 0x39))  //keine Zahlen
			if (sz_Time[i] == 0) 
				i = 5;                                      //Textende z.B. nur 2stellig
			else 
				return;                                     //keine Zahl = nix ändern
	}
	
	//wandeln
	hbtime = atoibf(sz_Time, 10);
	
	//setzen
	if (hbtime != sHB_Time)                           // HBzeit geändert
		SetHBTime(hbtime);
	
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				SetHbTime()
//						 HB-Zeit und Stoermeldezeit verändern
//Return:			 void
//Version:				V1.0 SH
//SH181017 Störzeit sollte fest 240s(wenn HB Err-> alle 20s versuchen und nach 240s melden)
//SH181217 überarbeitung plausibilität, bei HB-Time setzen->reset Zähler
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SetHBTime(short hbtime)
{
	if (hbtime < 901) 
	{
		unsigned short old_sHB_Time = sHB_Time;
		// LAN/LTE nicht unter 5sec
		if (LAN == mobileF_device) {
			sHB_Time    = hbtime > 5  ? hbtime : 5;
			sStoer_Time = LAN_STOERTIME;
		} else if (TRB == mobileF_device) {
			sHB_Time    = hbtime > 12 ? hbtime : 12;
			sStoer_Time = TRB_STOERTIME;
		} else if (LTE == mobileF_device) {
			sHB_Time    = hbtime > 12 ? hbtime : 12;
			sStoer_Time = LTE_STOERTIME;
		}	
		//übernehmen
		// Debug-Ausgabe nur bei Aenderung
		if (old_sHB_Time != sHB_Time)
			printDbgLevelInt(DebugExternIfInfo, "§ DBG7024 Set Heartbeat-Time: ", sHB_Time, 4);
		timer_mobileF_count = 2;                              // HB-Time Neustart LAN/LTE 	//SH181217
	}
	else
	{
		printDbgLevelInt(DebugExternIfWarning, "HB-Time nicht gesetzt, da zu hoch ", hbtime, 4);
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				MobileFAntwort()
//						bei "Res..." Antwort von Server
//Return:			 0=keine gültige Antwort | 1=gültige Antwort ausgeführt
//Version:				V1.0 SH180419 eine Funktion für alle(GSM/LAN/LTE)
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
unsigned char MobileFAntwort(char* szHbTime)		//
{

	// MS240829: Hierher verschoben, nicht in eine Bedingung. Diese Funktion wird nur aufgerufen, wenn eine
	// vollstaendige Nachricht empfangen wurde. Deshalb darf in jedem Fall wieder eine Nachricht gesendet werden.
	setcFlagMobileF(WAIT_FOR_REPLY, UNSET_FLAG);
	// warten bis wieder gesendet wird
	setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
	ReStartTimer(m_Timer_ready_to_send_again);

	bool msg_ok = false;
	unsigned int i=0;

	char *cmd_ptr = NULL;

	//Reveive Status for Buttons and switches
	cmd_ptr = strstr(mobF_rx_buffer, "RES1588");
	if (cmd_ptr)  //DM130617 Reveive Status for Buttons and switches
	{
		//SetCmd(mobF_rx_buffer);
		SetCmd(cmd_ptr);
	}
			
	//SH180419 HB-Zeit verändern
	cmd_ptr = strstr(mobF_rx_buffer, "RES0024");
	if (cmd_ptr)
	{
		if (HB_ok_ctr > 5)
			CmdHbTime(cmd_ptr);
			//CmdHbTime(mobF_rx_buffer);//nur wenn letzten OK
		if (HB_ok_ctr == 5)
			HB_ok_ctr = 6;// == 6 überspringen wird auf Standard gesetzt = Kommt keine Zeit von Server
	}

	//ERR0032 52.28.119.173 No such project in database >Dummfug<	
	if (strstr(mobF_rx_buffer, "ERR00"))
	{
		printDbgLevel(DebugError, "§ RES ERR ","");
		printDbgLevel(DebugError, "              ",mobF_rx_buffer);
	}

	//RES0044 Frame Error -> wenn verschlüsselt und FrameNr nicht stimmt. Bei ersten HB=normal
	if (strstr(mobF_rx_buffer,"RES0044"))
	{
		printDbgLevel(DebugExternIfWarning, "§ RES     ","Information");
		printDbgLevel(DebugExternIfWarning, "              ",mobF_rx_buffer);
	}
			
	//data between web connector and db is inconsistent
	if (strstr(mobF_rx_buffer,"RES0070"))   //DM170215 DB fordert Update an
	{
		printDbgLevel(DebugExternIfInfo, "§ RES0070 ","Request Update");
		DBUpdate(FirstMessage);
		msg_ok = true;
	}

	//Command from DB to Clear all messages
	if (strstr(mobF_rx_buffer, "RES0096"))
	{
		printDbgLevel(DebugExternIfInfo, "§ RES0096 ","Req Init");
		AlleMeldungenLoeschen(); //SH180321 =Alle Meldungen loeschen
		cmdInitA = true;         // Modul sendet an Master Update Aufforderung
		msg_ok = true;
	}

	//Command from DB to Restart Module
	if (strstr(mobF_rx_buffer, "RES0098"))
	{
		printDbgLevel(DebugExternIfWarning, "§ RES0098 ","RESTART Module");
		//DM170822 Endlosschleife damit Watchdog zuschlaegt
		while (i <= 100) {
			i = i + 1;
			i = i - 1;
		}
	}

	//HBOK
	if (strstr(mobF_rx_buffer, "RES0068"))
	{
		DbgMobileF(DebugExternIfInfo, "", "Heartbeat OK");
		timer_mobileF_count = 0;				// +++ TODO
		
		msg_ok = true;
		rxErrCount	= 0;
		StoppTimer(m_Timer_mobileF_Err);	// Erfolg -> Fehlertimer stoppen
		if (HB_ok_ctr < 99)
			HB_ok_ctr++; //SH180419
		
		//wenn keine HB-Zeit von Server gesendet - auf Standard setzen(wenn gesendet wird "6" übersprungen. SH180525
		if(6 == HB_ok_ctr)
		{
			if (mobileF_device == mLTE)
				SetHBTime(LTE_POLL_TIME);
			else if (mobileF_device == mLAN)
				SetHBTime(LAN_POLL_TIME);
			else
				SetHBTime(TRB_POLL_TIME);
			printDbgLevelInt(DebugExternIfInfo, "§ keine spez. HB-Time -> std:", sHB_Time, 3);//debug
		}
		if (mobileFLanError)
		{
			printDbgLevel(DebugExternIfWarning, "§ Clear ","mobileF Stoerung");
			ClearMobileFStoerung();				
		}
	}

	//ADD2DBOK
	if (strIn(mobF_rx_buffer, "RES1034"))	{		// ADD or Update to Database OK
		rxErrCount	= 0;
		StoppTimer(m_Timer_mobileF_Err);//OnTimerErr SH180419
		DbgMobileF(DebugExternIfInfo, "Meldung gesendet:", &AktDBMsg->szGruppe[7]);
		msg_ok = true;
		SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, OFF);  //DM150423 Msg ist quitiert
//printDbgFormat("DBG5054 **** MobileFAntwort Gruppe %s  cModus 0x%02X,  Geraet  0x%02X\n", AktDBMsg->szGruppe,  AktDBMsg->cModus, devOperatingMode);
//if ((AktDBMsg->cModus > SET_END) && (devOperatingMode == opStandAlone)) {
	if (AktDBMsg->cModus > SET_END) {
			DbgMobileF(DebugExternIfInfo, "Meldung Loeschen gesendet:",&AktDBMsg->szGruppe[7]);
			SetByte(&AktDBMsg->extStatus, extMsgReady2Delete, ON);  							// Loeschbit setzen
//printDbgFormat("DBG5055 **** MobileFAntwort Gruppe %s  cModus 0x%02X,  extStatus  0x%02X\n", AktDBMsg->szGruppe,  AktDBMsg->cModus, AktDBMsg->extStatus);
		}
		AktDBMsg = NULL;                // Aktuelle Meldung durch
	}
	//CMDEND
	if (strIn(mobF_rx_buffer, "RES0022"))
	{
		// Servernachricht erfolgreich empfangen
		if (!msg_ok) {
			// Eigentlich haette eine vollstaendige Antwort auf AktDBMsg kommen sollen
			if (AktDBMsg) {
				SetByte(&AktDBMsg->extStatus, extMsgSendFailed, ON); 		//DM170822 Als Fehlerhaft markieren
				SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, OFF); // Senden mit Fehler beendet
				printDbgLevel(DebugError, "§ mobileF01  Fehler beim Empfangen ", AktDBMsg->szGruppe);
				AktDBMsg = NULL;
			}

			DbgMobileF(DebugError, "ERR: CMD END, aber Nachricht nicht okay", mobF_rx_buffer);
			return 0;
		}
	}
	
	return 1; //gültige BD-Antwort = abgearbeitet
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				delZero
//						fuehrende Nullen aus Text entfernen
//Return:			 bearbeiteter Text
//Version:				V1.0 
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
char* delZero(char *szText, char *szReturn) 		// Remove leading 0 
{
	int i = 0;
	int len = strlen(szText) - 1;              // at least one 0 will keep
	memset(szReturn, 0, TEMP_LENGTH);
	while ((szText[i] == '0') && (i < len))
		i++;
	memcpy(&szReturn[0], &szText[i], strlen(szText) - i);
	
	return szReturn;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				replaceSymbol
//						(bisher replaceUmlaut() und replaceBlank())
//						Nur darstellbare Zeichen bleiben: a-Z, A-Z, 0-9
//						Alle anderen durch %hex oder Blank(%20)
//Return:			 Zeichen die nicht ersetzt wurden
//Version:				V1.0 S.H. 11.3.2016
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
char* replaceSymbols(char *szText, char *szReturn) 		
{
	unsigned char c;
	int i;
	int len = strlen(szText);
	int j = 0;
	memset(szReturn,0,TEMP_LENGTH) ;

	for (i=0; i<len; i++)
	{
		c = szText[i];
		switch(c)											//SH160311 Liste überarbeitet
			{
				
				case 0x0b : strcat(szReturn,"%20"); j = j + 3; break; // Tab
				case ' ' : strcat(szReturn,"%20"); j = j + 3; break;  // Blank
				
				//neue Zeichen 																									SH160308		
				case '!' : strcat(szReturn,"%21"); j = j + 3; break;  // !
				case 0x22 : strcat(szReturn,"%22"); j = j + 3; break; // "
				case '#' : strcat(szReturn,"%23"); j = j + 3; break;  // #
				//case '%' : strcat(szReturn,"%25"); j = j + 3; break;  // % als Blank = zu gefaehrlich
				//case '&' : strcat(szReturn,"%26"); j = j + 3; break;  // & als Blank = ging nicht
				case 0x27 : strcat(szReturn,"%27"); j = j + 3; break; // '
				case 0x28: strcat(szReturn,"%28"); j = j + 3; break;  // (
				case 0x29 : strcat(szReturn,"%29"); j = j + 3; break; // )	
				case 0x2a : strcat(szReturn,"%2A"); j = j + 3; break; // *
				case 0x2b : strcat(szReturn,"%2B"); j = j + 3; break; // +
				case 0x2c : strcat(szReturn,"%2C"); j = j + 3; break; // ,
				case 0x2d : strcat(szReturn,"%2D"); j = j + 3; break; // -  geht eigentlich
				case 0x2e : strcat(szReturn,"%2E"); j = j + 3; break; // .
				case 0x2f : strcat(szReturn,"%2F"); j = j + 3; break; // /
				case ':' : strcat(szReturn,"%3A"); j = j + 3; break;  // :  bisher als 0x20
				case ';' : strcat(szReturn,"%3B"); j = j + 3; break;  // ;
				case '<' : strcat(szReturn,"%3C"); j = j + 3; break;  // <
				case '=' : strcat(szReturn,"%3D"); j = j + 3; break;  // =
				case '>' : strcat(szReturn,"%3E"); j = j + 3; break;  // >
				case '?' : strcat(szReturn,"%3F"); j = j + 3; break;  // ?
				case 0x5b : strcat(szReturn,"%5B"); j = j + 3; break; // [
				case 0x5d : strcat(szReturn,"%5D"); j = j + 3; break; // ]
				case 0x5f : strcat(szReturn,"%5F"); j = j + 3; break; // _  geht eigentlich
				case 0x7b : strcat(szReturn,"%7B"); j = j + 3; break; // {
				case 0x7d : strcat(szReturn,"%7D"); j = j + 3; break; // }
				case 0x7e : strcat(szReturn,"%7E"); j = j + 3; break; // ~
				//
				case 0x8e : strcat(szReturn,"%C4"); j = j + 3; break;	// Ä
				case 0x99 : strcat(szReturn,"%D6"); j = j + 3; break; // Ö
				case 0x9a : strcat(szReturn,"%DC"); j = j + 3; break; // Ü
				case 0x84 : strcat(szReturn,"%E4"); j = j + 3; break;	// ä
				case 0x94 : strcat(szReturn,"%F6"); j = j + 3; break; // ö
				case 0x81 : strcat(szReturn,"%FC"); j = j + 3; break; // ü
				case 0xe1 : strcat(szReturn,"%DF"); j = j + 3; break; // ß
				//nochmal normale ANSI
				case 0xc4 : strcat(szReturn,"%C4"); j = j + 3; break;	// Ä
				case 0xd6 : strcat(szReturn,"%D6"); j = j + 3; break; // Ö
				case 0xdc : strcat(szReturn,"%DC"); j = j + 3; break; // Ü
				case 0xe4 : strcat(szReturn,"%E4"); j = j + 3; break;	// ä
				case 0xf6 : strcat(szReturn,"%F6"); j = j + 3; break; // ö
				case 0xfc : strcat(szReturn,"%FC"); j = j + 3; break; // ü
				case 0xdf : strcat(szReturn,"%DF"); j = j + 3; break; // ß
				case 0xfe	: strcat(szReturn,"%20"); j = j + 3; break;	// notifier 0xFE
				
				//default nicht alle übernehmen
				default : //normale Buchstaben und nicht darstellbare Zeichen
						if( (c>0x2f && c<0x3a) //0-9
							||(c>0x40 && c<0x5b) //A-Z
							||(c>0x60 && c<0x7b)//a-z
								 ){szReturn[j] = szText[i]; j++; }
						else  {strcat(szReturn,"%20"); j = j + 3;}//nicht darstellbar - durch Blank ersetzen
						break;
			}//switch		
		
	}//for
	return szReturn;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildTail() 
//						Nur bei seriell zu LAN Modul  nicht bei GSM 
//						Im Tail muss der Host mitgeschickt werden	"HTTP/1.0	Host: smartryx-projekt.de"
//						(in ProzessGSM zyklisch aufgerufen)
//Aktualisierte Var:	
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void BuildTail()
{
	strcat(szHttpCmd, " HTTP/1.0");
	strcat(szHttpCmd, "\r\n");						
	strcat(szHttpCmd, "Host: ");
	strcat(szHttpCmd, mobilefConfig->sz_Server);
	strcat(szHttpCmd, "\r\n");
	strcat(szHttpCmd, "\r\n");
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildHttpHB() 
//						Heartbeat zusammenstellen LAN/GSM
//						
//Aktualisierte Var:	
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void BuildHttpHB(t_mobileF_device module)//SH 161206 neu
{
	TIFStatus IFStatus = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);  // In utils.c

	if (module != LAN && module != LTE && module != TRB) {
		//CommTxString(COM1, "\nmobileF aktuelles Modul:");CommTxChar(COM1, module);//
		printDbgLevel(DebugError, "mobileF: BuildHttpHB ", "Kein Heartbeat: ungültiges Modul");
		return;
	}

	char tmp[TEMP_LENGTH];

	// MS230208 hinzu
	if (getcFlagMobileF(MSG2SERVER_READY)) {
		printDbgLevel(DebugExternIfInfo, s_module, "Kein Heartbeat, da noch Nachricht zu senden.");
		return;
	} else if (getcFlagMobileF(WAIT_FOR_REPLY)) {
		printDbgLevel(DebugExternIfWarning, s_module, "Kein Heartbeat, da noch warten auf Antwort.");
		return;
	}

	memset(szHttpCmd, 0, sizeof(szHttpCmd));
	strcat(szHttpCmd,"GET /fcpdb/datahandle.php?");

//	strcat(szHttpCmd, "CMD=HEARTBEAT&Prj=");	//SH180328 hinzu: tmp kann bei CT63NG zerstoert werden
	strcat(szHttpCmd, "CMD=HEARTBEATN&Prj=");		//
	strcat(szHttpCmd, mobilefConfig->sz_Project);
	strcat(szHttpCmd, "&SM4PW=");
	if (is_encryption)
		strcat(szHttpCmd, mobilefConfig->sz_PrjPw);
	strcat(szHttpCmd, "&SM3ID=");
	strcat(szHttpCmd, mobilefConfig->sz_SM4ID);
	strcat(szHttpCmd, "&AL=");
	itoa(MsgAnz_AL + MsgAnz_VA, tmp, 10);
	strcat(szHttpCmd, tmp);
	strcat(szHttpCmd, "&ST=");
	itoa(MsgAnz_ST, tmp, 10);
	strcat(szHttpCmd, tmp);
	strcat(szHttpCmd, "&AB=");
	itoa(MsgAnz_AB, tmp, 10);
	strcat(szHttpCmd, tmp);
	strcat(szHttpCmd, "&BF=");
	itoa(MsgAnz_BF, tmp, 10);
	strcat(szHttpCmd, tmp);

	//DM250220 BMZ Status mit uebermitteln
	strcat(szHttpCmd, "&BMZSTATUS=");					//  Bitweise Kodierung
//printDbgHex("DBG7002 ******** BuildHttpHB BmzIfStatus ",BmzIfStatus);			//DM250220 Erweiterung BMZ Probleme im HB an den smartryx Server
	itoa(BmzIfStatus, tmp, 10);
	strcat(szHttpCmd, tmp);
	strcat(szHttpCmd, "&DEVSTATUS=");		//  Bitweise Kodierung								//DM250220 Erweiterung Geraete Probleme Probleme im HB an den smartryx Server
	char szFormat[5] = "%1d";						//
	sprintf(tmp,szFormat,IFStatus);			// DM230423 sprintf fuer die Umwandlung benutzen
//	printDbg(   "DBG7004 ******** BuildHttpHB IFStatus ",tmp);
	strcat(szHttpCmd, tmp);
	
	//SH180328 hinzu Firmwareversion und Modemversion hinzu
	strcat(szHttpCmd, "&FW=");
	strcat(szHttpCmd, szAnpassung);		//PBMOBI9i
	strcat(szHttpCmd, "_");
	strncat(szHttpCmd, &szBuild[8], 2);
	strncat(szHttpCmd, &szBuild[3], 2);
	strncat(szHttpCmd, &szBuild[0], 2);	//180328
	strcat(szHttpCmd, "&MOD=");
	strcat(szHttpCmd, replaceSymbols(szCurrentModem, tmp));	//für Moxa/WUT / BGS2-Rev03.001 / ...
	if (module == LTE) {
		strcat(szHttpCmd, "&CSQ=");				//SH180927 hinzu
		strcat(szHttpCmd, replaceSymbols(szCSQ, tmp));		//SH180927 hinzu Empfangsstärke
	}
	/*SH260519 Wunsch Malte - PSt=nein: ID uebertragen
	 strcat(szHttpCmd, "&ID=");
		strcat(szHttpCmd, szDeviceId);	hinzu? szHttpCmd gross genug?
	 */

	// MS230412: Wird beim Senden angezeigt
	memset(s_dbg_msg_on_send, 0, S_DBG_MSG_ON_SEND_LEN);
	strcpy(s_dbg_msg_on_send, "Heartbeat:");
	strcat(s_dbg_msg_on_send, " Al");//SH250718
	itoa(MsgAnz_AL + MsgAnz_VA, tmp, 10);
	strcat(s_dbg_msg_on_send, tmp);
	strcat(s_dbg_msg_on_send, ",St");
	itoa(MsgAnz_ST, tmp, 10);
	strcat(s_dbg_msg_on_send, tmp);
	strcat(s_dbg_msg_on_send, ",Ab");
	itoa(MsgAnz_AB, tmp, 10);
	strcat(s_dbg_msg_on_send, tmp);
	strcat(s_dbg_msg_on_send, ",Bf");
	itoa(MsgAnz_BF, tmp, 10);
	strcat(s_dbg_msg_on_send, tmp);
		
	BuildTail();
	ReStartTimer(m_Timer_mobileF_Err);		//OnTimerErr SH180419
	if (rxErrCount == 0) 
		rxErrCount = 1;			//wenn nicht Wiederholung

	// MS230208 hinzu
	setcFlagMobileF(MSG2SERVER_READY, SET_FLAG);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildHttpMsg() 
//						Nachricht an Server zusammenstellen (LAN= inkl. GET... bei Modem bei senden angefügt als POST)
//						
//Aktualisierte Var:	
//Version:				V2.1 S.H.
//SH170301 fb20() raus, Begrenzung 230Zeichen Gesamtstringlänge für Modem
//SH171107 nun Gruppe(tmp2) 12-Stzellig!
//SH180328 Sicherheitsbegrenzung Array szHttpCmd, Debugausgabe mit Text1+text2
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// /fcpdb/mobilefApi.php?CMD=ADDEVENT&Prj=Weinstr45&Grp=16&Mel=4&Stat=1&Txt1=Text1&Txt2=Text2
void BuildHttpMsg(struct MELDUNG *Msg, t_mobileF_device module)//SH161206 Modem CZ63NG Texte ohne Leerzeichen am Ende
{
	if (LAN != module && LTE != module && TRB != module) {
		printDbgLevel(DebugError, "mobileF: BuildHttpMsg ", "Keine Nachricht: ungültiges Modul");
		return;
	}
	char myHttpCmd[320];    					// Command to the http server
	char tmp[TEMP_LENGTH];
	char tmp2[12];                    // Gruppe/Melder ohne fuehrende Nullen aber mit blank
	char szStatus[3] = "0";						// cModus der Meldung vorbelegt mit 0 fuer Ruhe (gehende Meldung)

	//global: HttpCmd[320] 
	char TextOBlanc[21];              // Texte ohne Blanc
	char *pText = 0;                  // Pointer durch Text

	switch(Msg->cModus)
	{
		case SET_ALARM :
		case SET_VORALARM :
			strcpy(szStatus, "01");
			break;
		case SET_STOERUNG :
		case SET_SYSTEMSTOERUNG :
		case SET_FATSTOERUNG :	//SH161207 hinzu
			strcpy(szStatus, "02");
			break;
		case SET_ABSCHALTUNG :
		case SET_SYSTEMABSCHALTUNG :
			strcpy(szStatus, "04");
			break;
	 	case SET_BFSTEUERUNG :
			strcpy(szStatus, "08");
			break;
		case SET_REVISION :
			strcpy(szStatus, "16");
		break;
	}


	// TODO +++ Kann myHttpCmd nicht weg?
	memset(myHttpCmd, 0, sizeof(myHttpCmd));
	memset(szHttpCmd, 0, sizeof(szHttpCmd));

	//szHttpCmd[320] = max 320 Zeichen!
	strcat(szHttpCmd,"GET /fcpdb/datahandle.php?");
	
	strcat(myHttpCmd, "CMD=ADDEVENT&Prj=");
	strcat(myHttpCmd, mobilefConfig->sz_Project);
	strcat(myHttpCmd, "&SM4PW=");
	if (is_encryption)
		strcat(myHttpCmd, mobilefConfig->sz_PrjPw);
	strcat(myHttpCmd, "&SM3ID=");
	strcat(myHttpCmd, mobilefConfig->sz_SM4ID);

	//Gruppe
	strcat(myHttpCmd, "&Grp=");
	strcpy(tmp2,      delZero(Msg->szGruppe, tmp));    // ohne fuehrende Nullen aber mit Blank
	strcat(myHttpCmd, replaceSymbols(tmp2, tmp));      // ohne Blank

	//Melder
	strcat(myHttpCmd, "&Mel=");
	strcpy(tmp2,      delZero(Msg->szMelder, tmp));    // ohne fuehrende Nullen aber mit Blank
	strcat(myHttpCmd, replaceSymbols(tmp2, tmp));      // ohne Blank

	//Status
	strcat(myHttpCmd, "&Stat=");
	strcat(myHttpCmd, szStatus);

	//Text1                                  // SH161206 ohne Lehrzeichen am Ende der Texte
	strcat(myHttpCmd,  "&Txt1=");
	strcpy(TextOBlanc, Msg->szText1);        // Tex1 in temp
	pText = &TextOBlanc[19];                 // Pointer an Ende
	while (*pText == ' ')
		pText--;                               // letzes Zeichen finden
	*(pText + 1) = '\0';                     // Textende
	strcat(myHttpCmd, replaceSymbols(TextOBlanc, tmp));//Text1 ersetzte Zeichen und ohne Blanc am Ende

	//Text2
	strcat(myHttpCmd,  "&Txt2=");
	strcpy(TextOBlanc, Msg->szText2);        // Text2 in temp
	pText =& TextOBlanc[19];                 // Pointer an Ende
	while (*pText == ' ')
		pText--;                               // letzes Zeichen finden
	*(pText + 1) = '\0';                     // Textende
	strcat(myHttpCmd, replaceSymbols(TextOBlanc, tmp));//Text ersetzte Zeichen und ohne Blanc am Ende

	//Text3 
	if(strlen(myHttpCmd) < 280)              // SH180328 Sicherheit <320
	{
		strcat(myHttpCmd,  "&Txt3=");
		strcpy(TextOBlanc, Msg->szText3);      // Text2 in temp
		pText = &TextOBlanc[19];               // Pointer an Ende
		while (*pText == ' ')
			pText--;                             // letzes Zeichen finden
		*(pText + 1) = '\0';                   // Textende
		strcat(myHttpCmd, replaceSymbols(TextOBlanc, tmp));//Text ersetzte Zeichen und ohne Blanc am Ende
	}

	// MS230412: Wird beim Senden angezeigt
	memset(s_dbg_msg_on_send, 0, S_DBG_MSG_ON_SEND_LEN);
	//strcpy(s_dbg_msg_on_send, "Mldg:");

	//Text1                                  // SH161206 ohne Lehrzeichen am Ende der Texte
	strcpy(TextOBlanc, Msg->szText1);        // Text2 in temp
	pText =& TextOBlanc[19];                 // Pointer an Ende
	while (*pText == ' ') 
		pText--;                               // letzes Zeichen finden
	*(pText + 1) = ' ';
	*(pText + 2) = '\0';                     // Textende
	if (strlen(s_dbg_msg_on_send) + strlen(TextOBlanc) < S_DBG_MSG_ON_SEND_LEN)
		strcat(s_dbg_msg_on_send, TextOBlanc);   // Text ersetzte Zeichen und ohne Blanc am Ende

	//Text2
	strcpy(TextOBlanc, Msg->szText2);        // Text2 in temp
	pText =& TextOBlanc[19];                 // Pointer an Ende
	while (*pText == ' ')
		pText--;                               // letzes Zeichen finden
	*(pText + 1) = '\0';                     // Textende
	if (strlen(s_dbg_msg_on_send) + strlen(TextOBlanc) < S_DBG_MSG_ON_SEND_LEN)
		strcat(s_dbg_msg_on_send, TextOBlanc);   // Text ersetzte Zeichen und ohne Blanc am Ende


	strcat(szHttpCmd, myHttpCmd);

	BuildTail();

	//CommTxChar(COM1, '\n');//
	//CommTxString(COM1, myHttpCmd);// TODO Ausgabe der Zeile ans Modem

	ReStartTimer(m_Timer_mobileF_Err);       // OnTimerErr SH180419
	if (0 == rxErrCount)
		rxErrCount = 1;                        // wenn nicht wiederholung

	// MS230208 hinzu
	if (getcFlagMobileF(MSG2SERVER_READY))
		DbgMobileF(DebugExternIfInfo, "", "Heartbeat mit Msg überschrieben: zu Senden");
	else 
		setcFlagMobileF(MSG2SERVER_READY, SET_FLAG);
}




//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerRecErr() 
//						Timer Start: snden zu Server -> jede sec angetriggert
//						Timer Stop: wenn HBOK/ADD2DBOK
//Aktualisierte Var:	Timeout Serverantwort (Timeout CMD_GSM in mobileF-Timer)
//Version:				V1.0 SH180419
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerRecErr(void)
{
	// TODO: Debug-Ausgabe raus aus Interrupt?
	//debug Wartezeit alle 5s anzeigen ab 10s
	if ((rxErrCount > 9) && (0 == (rxErrCount % 5))) {
		printDbgLevelInt(DebugExternIfWarning, "DBG8504 Auf Server warten sec:", rxErrCount, 3);//für jeden wenn >5s
	}

	//rxErrCount hochzählen bis doppelt / bei HBOK/ADD2DBOK rückgesetzt
	if (rxErrCount)	
		rxErrCount++;
	if (rxErrCount > 0xfff0)
		rxErrCount = 0xfeee;//Überlauf verhindern

	if (0 == (rxErrCount % 20))//nach 20sec keine Antwort änden
	{
		HB_ok_ctr = 0;
				
		//SH181026 Polltime auf Standard stellen- war fest 20sec
		if (LAN == mobileF_device && LAN_POLL_TIME != sHB_Time)       // durch Server geändert
			SetHBTime(LAN_POLL_TIME);
		else if (LTE == mobileF_device && LTE_POLL_TIME != sHB_Time)  // durch Server geändert
			SetHBTime(LTE_POLL_TIME);
		else if (TRB == mobileF_device && TRB_POLL_TIME != sHB_Time)// durch Server geändert
			SetHBTime(TRB_POLL_TIME);

		//Meldung nicht quittiert -> übrig lassen -> wenn freizeit nochmal probiern
		if (AktDBMsg)                    // fcpdb hat die Meldung nicht quittiert	
		{
			SetByte(&AktDBMsg->extStatus, extMsgSendFailed,  ON);    // Als Fehlerhaft markieren
			SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, OFF);   // Senden mit Fehler beendet
			DbgMobileF(DebugError, "Fehler beim Senden Gruppe:", &AktDBMsg->szGruppe[7]);
			AktDBMsg = NULL;
		}	
		DbgMobileF(DebugError, "ERR:Timeout:", "Warten aufgegeben");
		setcFlagMobileF(WAIT_FOR_REPLY,      UNSET_FLAG);
		setcFlagMobileF(READY_TO_SEND_AGAIN, SET_FLAG);
		memset(mobF_rx_buffer, 0, MOBF_RX_BUFFER_SIZE);
	}
		
	//Stoerung melden nach sStoer_Time 
	if (rxErrCount == sStoer_Time)	// 
	{
		printDbgLevel(DebugExternIfWarning, "§ mobileF01  ","Set MobileF-Stoerung");
		SetMobileFStoerung();
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ChkQueue(*Liste) 
//						Nachricht in Liste die zu senden?
//						
//Aktualisierte Var:	
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
uint8_t ChkQueue(struct MELDUNG *Liste) {									// Meldungslisten durchsuchen ob etwas zu senden
	struct MELDUNG *Hilf;	
	bool use_meldung = false;

	enum PRIO {
		// level0,   // prio 
		level1,      // alarm, bf-strg, voralarm, revision
		level2,      // stoerung, systemstoerung, fatstoerung
		level3,      // abschaltung, systemabschaltung
		plebs,
	} prio_step = level1;

	while (prio_step <= plebs) {
		Hilf = Liste;

		while (Hilf != NULL) {
			if (Hilf->extStatus & extMsgMark2Send) {
//				printDbgFormat("DBG5045 ****A ChkQueue Gruppe %s  cModus 0x%02X,  prio_step  0x%02X\n", Hilf->szGruppe,  Hilf->cModus, prio_step);
				switch (prio_step) {
					case level1:
						// Alarme: immer senden und Status 01
						if (   (Hilf->cModus == SET_ALARM)       || (Hilf->cModus == RESET_ALARM)
								|| (Hilf->cModus == SET_VORALARM)    || (Hilf->cModus == RESET_VORALARM)
								|| (((Hilf->cModus == SET_TECHALARM) || (Hilf->cModus == RESET_TECHALARM)) && sysconpro_config.TechnischeAlarmeAlsAlarme())
								|| (Hilf->cModus == SET_REVISION)  	 || (Hilf->cModus == RESET_REVISION)
								|| (Hilf->cModus == SET_BFSTEUERUNG) || (Hilf->cModus == RESET_BFSTEUERUNG)) {
							use_meldung = true;
							}
						break;
					case level2:
						// Stoerungen, Systemstoerungen, Fatstoerungen: immer senden und Status 02
						if (   (Hilf->cModus == SET_STOERUNG) 			|| (Hilf->cModus == RESET_STOERUNG)
								|| (Hilf->cModus == SET_SYSTEMSTOERUNG)	|| (Hilf->cModus == RESET_SYSTEMSTOERUNG)
								|| (((Hilf->cModus == SET_TECHALARM)    || (Hilf->cModus == RESET_TECHALARM)) && !sysconpro_config.TechnischeAlarmeAlsAlarme())
								|| (Hilf->cModus == SET_FATSTOERUNG)		|| (Hilf->cModus == RESET_FATSTOERUNG)) {
							use_meldung = true;
						}
						break;
					case level3:
						// Abschaltungen, Systemabschaltungen: immer senden und Status 04
						if (	 (Hilf->cModus == SET_ABSCHALTUNG)       || (Hilf->cModus == RESET_ABSCHALTUNG)
								|| (Hilf->cModus == SET_SYSTEMABSCHALTUNG) || (Hilf->cModus == RESET_SYSTEMABSCHALTUNG)) {
							use_meldung = true;
						}
						break;
					default:
						use_meldung = true;
						break;
				}
				if (use_meldung) {
					AktDBMsg = Hilf;																			// AktDBMsg Aktuelle Meldung die gesendet wird
					SetByte(&AktDBMsg->extStatus, extMsgMark2Send, OFF);  // Sendemarkierung loeschen
					SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, ON); // Bearbeiten Markierung setzen
//printDbgFormat("DBG5045 **** ChkQueue Gruppe %s  cModus 0x%02X,  extStatus  0x%02X\n", AktDBMsg->szGruppe,  AktDBMsg->cModus, AktDBMsg->extStatus);
					return(true);
				}
			}
			Hilf = Hilf->next;
		}
		prio_step++;
	}
	return false;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		DBUpdate() 
//						Alle Meldungen neu senden
//						
//Aktualisierte Var:	
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void DBUpdate(struct MELDUNG *Liste) {
	struct MELDUNG *Hilf;	

	Hilf = Liste;
	while (Hilf != NULL) {
		SetByte(&Hilf->extStatus, extMsgMark2Send, ON);
		DbgMobileF(DebugExternIfInfo, "SH001 DB update Gr",&Hilf->szGruppe[5]);//debug SH
		Hilf = Hilf->next;	
	}	
	return;
}


//***************************************************************************
// Meldungen in Liste die nicht gesendet werden konnten erneut zum senden markieren
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		chkForFail(struct MELDUNG *Liste)
//						Check missglückte Sendungen
//						In Prozess(NewMsgInQueue) zyklisch angetriggert wenn frei
//Aktualisierte Var: SetByte(extStatus)-> bei next ChkQueue() senden
//Version:				V1.0 DM
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++					  
void chkForFail(struct MELDUNG *Liste)	{		//DM170822
	struct MELDUNG *Hilf;	

	Hilf = Liste;
	while (Hilf != NULL) 	{
		if (Hilf->extStatus & extMsgSendFailed) 		{
			printDbgLevel(DebugExternIfWarning, "DBG5400 Markieren erneut senden ",Hilf->szGruppe);
			SetByte(&Hilf->extStatus, extMsgMark2Send, ON);
			SetByte(&Hilf->extStatus, extMsgSendFailed, OFF);
		}	
		Hilf = Hilf->next;	
	}	
	return;
}
//**********************************************************************************************






//***************************************************************************
// unplausible Meldungen in Liste suchen und löschen 
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		chkForUnplausibel(struct MELDUNG *Liste)
//						Check unplausible Meldungen / Torso
//						In ???? zyklisch 
//Aktualisierte Var: 	
//Version:				V1.0 SH190710-----NOCH PROTOTYP UNGEPRÜFT------
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++					  
void chkForUnplausibel(struct MELDUNG *Liste)			  
{
	struct MELDUNG *Hilf;	
	unsigned char GrNULL=0, MelNULL=0, StatNULL=0;
	char *ptr=0;

	Hilf = Liste;
	while (Hilf != NULL)
	{
		//Gruppe:
		ptr=Hilf->szGruppe;//auf erstes Zeichen in Gr
		while(*ptr !=0)//bis Textende
		{
			if((*ptr != 0x30) && (*ptr != 0x20))GrNULL=1;//ein Zeichen gefunden da nicht '0' oder blanc
			ptr++;
		}//->Gr enthält nur blanc oder '0'
		
		//Melder:
		ptr=Hilf->szMelder;//auf erstes Zeichen in Gr
		while(*ptr !=0)//bis Textende
		{
			if((*ptr != 0x30) && (*ptr != 0x20))MelNULL=1;//ein Zeichen gefunden da nicht '0' oder blanc
			ptr++;
		}//->Melder enthält nur blanc oder '0'
		
		//szStatus / cModus: 
		if( (Hilf->cModus<0x40) || (Hilf->cModus>0x6a) || ((Hilf->cModus>0x4a) && (Hilf->cModus<0x60)) )
			StatNULL = 1;//->Stat enthält nur blanc oder '0'
		
		//Meldung löschen?
		if(((GrNULL) && (MelNULL)) || (StatNULL) )//Gr && Melder==NULL oder Status==ungültig ->Meldung löschen
		{
			//Meldung löschen
			SetByte(&Hilf->extStatus, extMsgMark2Send, OFF); 	  // ON  => zum senden an DB markieren
			SetByte(&Hilf->extStatus, extMsgIsInProcess, OFF); 	// OFF =>
			SetByte(&Hilf->extStatus, extMsgReady2Delete, ON); 	// ON  => Meldung kann geloescht werden

			MsgDelete(*Hilf, sSrcSelf);
			
			//Anz-- oder anschließend übrige Meldungen zählen
		}
		
		Hilf = Hilf->next;	//nächste Meldung prüfen
	}	
	return;
}
//**********************************************************************************************

//listen durchsuchen ob neue Msg in Listen zu senden
//aufgerufen in ProcessLAN
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		NewMsgInQueue() 
//						Check ob etwas zu senden
//						In Prozess zyklisch angetriggert wenn frei
//Aktualisierte Var:	
//Version:				V1.0 DM
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++																					  
uint8_t isNewMsgInQueue() {
	if (AktDBMsg)
		return(false);														//gerade in Bearbeitung  FirstMessage
	if (ChkQueue(FirstMessage))	{
		DbgMobileF(DebugExternIfInfo, "DBG7040 NewMsgInQueue Message found:",&AktDBMsg->szGruppe[7]);
		return(true);
	}
	chkForFail(FirstMessage);				//DM220323
	return(false);

}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		AlleMeldungenLoeschen(void) 
//						wie Zentralenreset aber in UGISBus schneller - nur gültig in mobileF.c
//						
//Aktualisierte Var:	
//Version:				V1.0 S.H.
//181026SH Debugausgabe bei HB0,0,0 an Server
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
static void AlleMeldungenLoeschen(void)//SH180221 wie Zentralenreset aber in UGISBus schneller - nur gültig in mobileF.c
{
//  ZentralenReset();			// Meldungen werden eonzeln geschickt
  deleteAllMsgDirect();		// Zuruecksetzen durch 0 im Heartbeat
  CountMessages();		// Nachrichtenzaehlvariablen zuruecksetzen

	BuildHttpHB(mobileF_device);
	printDbgLevel(DebugExternIfWarning, "§ Send: Clear all Msg","");//für jeden //SH181026
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ProcessServer()
//						wird regelmaessig in ProcessLAN/ProcessLTE aufgerufen
//						kuemmert sich um das Versenden und Empfangen von
//						Nachrichten an den / vom Server
//						
//Aktualisierte Var: cFlagMobileF	
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ProcessServer() {
	ReadFromServer();

	if (!getcFlagMobileF(WAIT_FOR_REPLY) && !mobileFLanError && getcFlagMobileF(READY_TO_SEND_AGAIN) && isNewMsgInQueue()) {
		BuildHttpMsg(AktDBMsg, mobileF_device);
	}

	// Eine Nachricht ist bereit, an den Server gesendet zu werden
	if (!getcFlagMobileF(WAIT_FOR_REPLY) && getcFlagMobileF(MSG2SERVER_READY) && getcFlagMobileF(READY_TO_SEND_AGAIN)) {
		SendToServer(szHttpCmd);
		setcFlagMobileF(MSG2SERVER_READY, UNSET_FLAG);
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		SendToServer(char *)
//						sendet den Parameter an den Server, setzt WAIT_FOR_REPLY
//						und startet OnTimerRecErr
//						
//Aktualisierte Var: cFlagMobileF	
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SendToServer(char *msg) {

	// LED immer an, ausser wenn Nachricht auf dem Weg ist
	if((myDevice == devWA_FT) ) {				// Wenns kein SIT oder WEB Accessor ist, dann gibt es die LED nicht
		FT_Set_LED(myDevice, LED_SIT_Gateway, tLED_OFF);
		//CommTxString(COM1, "\tSend mobileF(Gateway=OFF)");//																										
	}
	printDbgLevel(DebugExternIfInfo, "§ Sende Msg:", s_dbg_msg_on_send);//"Heartbeat: Al0,St1,Ab0,Bf0"

	setcFlagMobileF(WAIT_FOR_REPLY, SET_FLAG);
	ReStartTimer(m_Timer_mobileF_Err);
	CommTxString(COM_mobileF, msg);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ReadFromServer()
//						Interpretiert vom Server empfangene Zeichen
//						
//Aktualisierte Var: mobF_rx_buffer, cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ReadFromServer() {
	unsigned char c;
	while (SCI_SUCCESS == R_SCI_Receive(SCI_mobileF_handle, &c, 1)) {
		if (c == '\n') {	// Linefeed
			mobF_rx_buffer[strlen(mobF_rx_buffer)] = ' ';		// Leerzeichen rein, um spaeter cmds trennen zu koennen
			if (mobileF_device == LAN)
				if (mobF_rx_buffer[0] == '\0')
					mobF_rx_buffer[0] = ' ';

			if (mobileF_device == LTE && (lte_err_state & NOT_REGISTERED)) {
				lte_err_state &= ~NOT_REGISTERED;
			} 
			if (mobileF_device == LTE && (lte_err_state & NO_SIGNAL)) {
				lte_err_state &= ~NO_SIGNAL;
			}

			if (strstr(mobF_rx_buffer, "Bad Request")) {
				setcFlagMobileF(WAIT_FOR_REPLY, UNSET_FLAG);
				setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
				ReStartTimer(m_Timer_ready_to_send_again);
				printDbgLevel(DebugError, s_module , mobF_rx_buffer);
				reset_rx_buffer();
			} else if (strstr(mobF_rx_buffer, "ERR9022")) {
				setcFlagMobileF(WAIT_FOR_REPLY, UNSET_FLAG);
				setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
				ReStartTimer(m_Timer_ready_to_send_again);
				printDbgLevel(DebugError, s_module, mobF_rx_buffer);
				reset_rx_buffer();
			} else if ((strstr(mobF_rx_buffer, "CMD END"))) {
				if((myDevice == devWA_FT) ) {				// Wenns kein SIT oder WEB Accessor ist, dann gibt es die LED nicht
					FT_Set_LED(devWA_FT, LED_SIT_Gateway, tLED_ON);  // +++
					//CommTxString(COM1, "\tRead mobileF(Gateway=ON)");//																								
				}
				MobileFAntwort(mobF_rx_buffer);
				reset_rx_buffer();
				// TODO +++memset(mobF_rx_buffer, 0, sizeof(mobF_rx_buffer));
			} else if (strstr(mobF_rx_buffer, "</html>")) {
				printDbgLevel(DebugError, "LAN-Modul: unerwartete Nachricht vom Server", mobF_rx_buffer);
				reset_rx_buffer();
			}
		} else if (c > 0x1F) {
			mobF_rx_buffer[strlen(mobF_rx_buffer)] = c;
			if (strlen(mobF_rx_buffer) >= (MOBF_RX_BUFFER_SIZE - 1)) {
				setcFlagMobileF(WAIT_FOR_REPLY, UNSET_FLAG);
				setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
				ReStartTimer(m_Timer_ready_to_send_again);
				printDbgLevel(DebugError, s_module, "Empfangspufferüberlauf des Serverpuffers. Verwerfen des Inhalts");
				reset_rx_buffer();
			}
		}
	}
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerConfigReplyTimeout()
//						setzt cFlagMobileF, sodass gesehen wird, dass das Modul
//						zu lange nicht auf eine Konfig-Nachricht geantwortet hat
//						
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerConfigReplyTimeout() {
	setcFlagMobileF(IS_CONFIG_REPLY_TIMEOUT, SET_FLAG);
	StoppTimer(m_Timer_config_reply_timeout);
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerReadyToSendAgain()
//						setzt cFlagMobileF, sodass gesehen wird, dass die
//						naechste Nachricht gesendet werden kann
//						
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerReadyToSendAgain() {
	StoppTimer(m_Timer_ready_to_send_again);
	setcFlagMobileF(READY_TO_SEND_AGAIN, SET_FLAG);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		reset_rx_buffer()
//						setzt rx_buffer und rx_buffer_idx zurueck
//						
//Aktualisierte Var: mobF_rx_buffer, mobF_rx_buffer_idx
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void reset_rx_buffer() {
	mobF_rx_buffer_idx = 0;
	memset(mobF_rx_buffer, 0, MOBF_RX_BUFFER_SIZE);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		setcFlagMobileF(enum MOBILEF_FLAGS, bool)
//						setzt oder entfernt das Flag in cFlagMobileF
//						und kuemmert sich um damit zusammenhaengende
//						Aktionen (z.B. Timerfrequenz bei TCP_MODE <-> Konfig-Modus)
//						
//Aktualisierte Var: v.a. cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void setcFlagMobileF(enum MOBILEF_FLAGS flag, bool do_set) {
#ifdef DEBUG_CFLAG_MOBILE_F
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "setcFlagMobileF: %s: %s", s_MOBILEF_FLAGS[flag], do_set ? "SET" : "UNSET");
	printDbgLevel(DebugExternIfInfo, dbg_msg, "");
#endif
	if (do_set) {
		cFlagMobileF |= flag;
	} else {
		cFlagMobileF &= ~flag;
	}

	// Bei Wechsel Konfig-Modus <-> Serverkommunikation Timer fuer Wartezeit zwischen RX <-> TX anpassen
	if (TCP_MODE == flag) {
		bool was_running = GetTimerState(m_Timer_ready_to_send_again);
		if (do_set) {
			if (LAN == mobileF_device) {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, LAN_WAIT_BETWEEN_RX_TX);
			} else if (LTE == mobileF_device) {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, LTE_WAIT_BETWEEN_RX_TX);
			} else {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, TRB_WAIT_BETWEEN_RX_TX);
			}
		} else {
			if (LAN == mobileF_device) {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, LAN_WAIT_UNTIL_NEXT_CMD);
			} else if(LTE == mobileF_device) {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, LTE_WAIT_UNTIL_NEXT_CMD);
			} else {
				ResetTimerNewEndTime(m_Timer_ready_to_send_again, TRB_WAIT_UNTIL_NEXT_CMD);
			}
		}
		StoppTimer(m_Timer_ready_to_send_again);
		if (was_running)
			ReStartTimer(m_Timer_ready_to_send_again);
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		getcFlagMobileF(enum MOBILEF_FLAGS)
//						gibt den Zustand der Flag in cFlagMobileF zurueck
//						
//Aktualisierte Var: 
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
bool getcFlagMobileF(enum MOBILEF_FLAGS flag) {
	return (cFlagMobileF & flag);
}


#endif
