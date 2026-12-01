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
* SH250630 Nach Start erst mal Gateway-LED blinken lassen solange Modem startet bis HB/Msg senden...
*
*
* Hinweise Lonid: LTE: URL-Befehl ohne Leerzeichen; CSQ bei LAN vordefinierten ohen Leerzeichen
*
*
*chkForUnplausibel() angelegt aber nicht in Betrieb / getestet(bei Brandenburg-Tdf bleiben immer wieder derartige Meldungen stehen...
*?Ausgabe "Heartbeat in sec:" im Trace - warum??(bei BC600 LXBC609c_181203.1244)
* ?Wenn HB-Zeit groß: Serverabgleich erst spät! -> Server stellt HB-Zeit runter??
* ?SM3 als Wählgerät "PBWAEL9a" oder immer in PBMOBI(bei kleinen Modul darf FBF nicht aktiviert?!): IN1 if(Text1=FEUER)->Meldungsliste AL / oder IN1-4=Alarm, IN5-8=Stö
************************************************************************/ 

ERROR: Neues Protokoll - erst von Dato freizugeben!#include "init.h"
SH260519 mit HB auch SM4-ID übermitteln hinzu? vorbereitet in BuildHttpHB()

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
#include "rtc.h"
#include "timeUTC.h"
#include "syscon.h"
#include "seriell.h"
#include "meldungen.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "checksum.h"
#include "strings.h"

// WA
#include "frontend.h"


// TODO +++
//com_t COM_mobileF = COM7;
//sci_hdl_t SCI_mobileF_handle = SCI_CH_7_handle;

typedef enum { conUnknown, conConnected, conSessionValid } cConnectionStatus_t;
cConnectionStatus_t connectionStatus;

char szSessionID[41];												 // Session ID wird vom Smartryx Server nach Login vergeben

/// globale Variablen
char szCurrentModem[21]        = "No_modem_selected";
uint8_t m_Timer_mobileF        = 0;          // Timer 500ms für HB
uint8_t m_Timer_mobileF_Err    = 0;          // Timer warten auf Antwort wenn zu Server gesendet
uint8_t m_Timer_WhereIs        = 0;          // Timer 1s für WhereIs Funktion
uint8_t Timer_WhereIsCount     = 0;          // Counter fuer 180 s

char szCSQ[10]                 = "LAN";      // Signalstärke auch mit HB übermitteln //SH180927
char s_module[11]              = {0};        // Modulname, der in DbgMobileF ausgegeben wird

uint8_t mobTstCmd = 0;				// Variable um im Testbetrieb Kommandos vom Server an den WEB Accessor auszuloesen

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

uint8_t m_Timer_ready_to_send_again  = 0xFF;
uint8_t m_Timer_config_reply_timeout = 0xFF;
uint8_t m_timer_GatewayBlink=0;//SH250630

char szHttpCmd[320]; 	// Command to the http server
char seesionId[20];		// SessionId kommt vom Server nach erfolgreicher Anmeldung

unsigned short sHB_Time            = STARTUP_POLL_TIME;
uint16_t sStoer_Time         = 0;
uint16_t rxErrCount          = 0;      // Zähler ausgefallene sec HB-Antwort SH180419 nun short
unsigned short timer_mobileF_count = 0;      // alle 500ms in Timer LAN hochgezählt -> HB-Time

bool shall_build_HB                = false;

#define S_DBG_MSG_ON_SEND_LEN      60
char s_dbg_msg_on_send[S_DBG_MSG_ON_SEND_LEN] = {0};    // Wird beim Senden einer Nachrich als Debug ausgegeben (z.B. HB oder Meldung xy) 

bool is_encryption                  = false;

bool readyToSendData = false;		// If hearbeat is successful then allow to send data


uint16_t mobAnz_ALL = 0;   // Anzahl gesamt
uint16_t mobAnz_AL = 0; 	 	// Anzahl Alarme
uint16_t mobAnz_TAL = 0; 	 	// Anzahl TechnAlarme SH230621
uint16_t mobAnz_ST = 0; 		// Anzahl Stoerungen
uint16_t mobAnz_AB = 0; 		// Anzahl Abschaltungen
uint16_t mobAnz_VA = 0; 		// Anzahl Voralarm	//SH230125
uint16_t mobAnz_REV = 0; 		// Anzahl Revisionsalarm 	//SH230125
uint16_t mobAnz_SST = 0; 		// Anzahl System Steuerungen
uint16_t mobAnz_SAB = 0; 		// Anzahl System Abschaltungen
uint16_t mobAnz_FST = 0; 		// Anzahl FAT Stoerungen
uint16_t mobAnz_BF = 0; 		// Anzahl Brandfall Steuerungen
uint16_t mobAnz_LA = 0; 		// Anzahl Loeschanlagen Steuerungen


#define mobCmdMax (uint8_t) 20
uint8_t mobCmdHead = 0;
uint8_t mobCmdTail = 0;
uint8_t modCmdActive = false;

struct mobCmdExtData {
		char szMobCmd[20];
		char szMobData[80];
		uint8_t mobErrCount;
};
struct mobCmdExtData mobCmdExtArr[mobCmdMax];

int mobilefHour = 0;				// Wird benutzt um einmal pro Stunde die Geraeteinformationen zu senden

/// Prototypen
void InitmobilefIf();                        // Programmstart Initialisieren

void SetMobileFStoerung();
void ClearMobileFStoerung();

void OnTimerMobileF();                       // alle 500ms
void OnTimerReadyToSend();
void OnTimerConfigReplyTimeout();
void OnTimerRecErr(void);
void OnTimerGatewayBlink(void);//SH250630 LED soll erst mal blinken

void BuildHttpHB(t_mobileF_device module);
void BuildHttpAddEvent(struct MELDUNG *Msg, t_mobileF_device module);
void BuildTail(char* dbgMsg);

char NewMsgInQueue();
void SendToServer(char *msg);

uint8_t MobileFAntwort(char* szReceiveData);

void SetCmd(char* szCmd);
void SetHBTime(short hbtime);
void CmdHbTime(char* szHbTime);

int ChkQueue(struct MELDUNG *Liste);         // Meldungslisten durchsuchen ob etwas zu senden
int ChkTempQueue(struct MELDUNG *Liste);
void chkForFail(struct MELDUNG *Liste);

char* delZero(char *szText, char *szReturn); // Remove leading 0
char* replaceSymbols(char *szText, char *szReturn, uint16_t lenReturn);

void chkForUnplausibel(struct MELDUNG *Liste); // TODO: Nicht verwendet

//==================================================================================================


com_t get_mobileF_COM() {
	return mobileF_device == TRB ? COM7 : COM11;
}
sci_hdl_t get_mobileF_handle() {
	return mobileF_device == TRB ? SCI_CH_7_handle : SCI_CH_11_handle;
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
char* replaceSymbols(char *szText, char *szReturn, uint16_t lenReturn) {
	unsigned char c;
	int i;
	int len = strlen(szText);
	int j = 0;
//	memset(szReturn,0,TEMP_LENGTH);
	memset(szReturn,0,lenReturn);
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

void DbgMobileF(t_DebugLevel level, char* VName, char* Value) {
// MS230330 TODO +++
	if (isDebugLevel(level)) { //SH bei GSMDEBUG wird alles ausgegeben
		if (strlen(VName) > 0) {
			CommTxString(COM_DBG, VName);
			CommTxString(COM_DBG, " ");
		}
		CommTxString(COM_DBG, s_module);
		CommTxString(COM_DBG, ": ");
		CommTxString(COM_DBG, Value);
//		CommTxString(COM_DBG, ".\n");
		CommTxString(COM_DBG, "\r\n");		//DM240507 SysconPro ist Windows und dort gilt CRLF als Zeilenende
	}
}

void StoppWhereIs() {
	SetLed(SUMMER,tSuOFF);
	FT_Set_LED( get_display(),  LED_HGB, tLED_OFF);
	KillTimer(&m_Timer_WhereIs);
}

void OnTimerWhereIs() {
	Timer_WhereIsCount++;
	if ((Timer_WhereIsCount % 2) == 0) {
		printDbgLevel(DebugExternIfInfo, "RES1593 WhereIs   SUMMER ", "tSuON");
		SetLed(SUMMER,tSuON);
		FT_Set_LED( get_display(),  LED_HGB, tLED_ON);
	} else {
		printDbgLevel(DebugExternIfInfo, "RES1594 WhereIs   SUMMER ", "tSuOFF");
		SetLed(SUMMER,tSuOFF);
		FT_Set_LED( get_display(),  LED_HGB, tLED_OFF);
	}
	if (Timer_WhereIsCount > 180) {
		StoppWhereIs();
	}
//printDbg("§ DBG7970 OnTimerWhereIs","xx");
}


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
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, enFATSTOERUNG));
  strcpy(ActMsg.szText2 ,(char *)s_mobilef_schnittstelle_21[currentLanguage]);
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
	strcpy(ActMsg.szMelder, (char *)s_melder_000);
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, enFATSTOERUNG));
  strcpy(ActMsg.szText2 ,(char *)s_mobilef_schnittstelle_21[currentLanguage]);
  MsgDelete(ActMsg, sSrcDevice);
	SetByte(&RelErrStatus, RelErrMobF, OFF);		// Error BIT fuer ESPA Stoerung setzen
	mobileFLanError = false;

	SysEvent2Flash("INF003 Keine mobileF-Stör.");
}

//DM240515
void countMobMessaages() {	// Ermitteln der Anzahl Meldungen fuer den HB
	MELDUNG_T *Hilf;
	mobAnz_ALL = 0;
	mobAnz_AL = 0;
	mobAnz_TAL = 0;
	mobAnz_ST = 0;
	mobAnz_AB = 0;
	mobAnz_VA = 0;
	mobAnz_REV = 0;
	mobAnz_SST = 0;
	mobAnz_SAB = 0;
	mobAnz_FST = 0;
	mobAnz_BF = 0;
	mobAnz_LA = 0;
	Hilf = FirstMessage;			//DM200630
	while (Hilf != NULL) {
		mobAnz_ALL++;
		switch(Hilf->cModus) {
			case SET_ALARM : 						mobAnz_AL++; 	break;
			case SET_STOERUNG :					mobAnz_ST++; 	break;
			case SET_SYSTEMSTOERUNG : 	mobAnz_SST++; break;
			case SET_FATSTOERUNG :			mobAnz_FST++; break;
			case SET_TECHALARM :				mobAnz_TAL++; break;
			case SET_ABSCHALTUNG :			mobAnz_AB++;  break;
			case SET_SYSTEMABSCHALTUNG: mobAnz_SAB++; break;
			case SET_BFSTEUERUNG :			mobAnz_BF++;  break;
			case SET_VORALARM :					mobAnz_VA++;  break;
			case SET_REVISION :					mobAnz_REV++; break;
		}
		Hilf = Hilf->next;
	}
}

void dbUpdate(uint8_t myModus) {	//Anstehende Meldungen erneut an den Smartryx Server senden
	MELDUNG_T *Hilf;
	Hilf = FirstMessage;
	printDbgLevelHex(DebugExternIfInfo, "DBG7600 Delete from WEB Accessor Modus ", myModus);
	while (Hilf != NULL) {
		SetByte(&Hilf->extStatus, extMsgMark2Send, ON);
		DbgMobileF(DebugExternIfInfo, "DBG7602 dbUpdate DB update Gr",Hilf->szGruppe);//debug SH
		Hilf = Hilf->next;
	}
}

void dbDelete(uint8_t myModus) {	//Meldungen vom WEB-Accessor loeschen
	MELDUNG_T *Hilf;
	printDbgLevelHex(DebugExternIfInfo, "DBG7603 Delete from WEB Accessor Modus ", myModus);
	Hilf = FirstMessage;
	while (Hilf != NULL) {
		if ((Hilf->cModus == myModus) || (RESET_MSGALL == myModus)) {
			DbgMobileF(DebugExternIfInfo, "DBG7605 dbDelete Delete from WEB Accessor Grp",Hilf->szGruppe);
			DeleteFromList(Hilf, &FirstMessage, &LastMessage);
		}
		Hilf = Hilf->next;
	}
}

void extCmdAdd(char* szCmd, char* szData) { // Neues Kommando in die Warteschlange stellen
	int tempHead;

	strcpy(mobCmdExtArr[mobCmdHead].szMobCmd, szCmd);
	strcpy(mobCmdExtArr[mobCmdHead].szMobData, szData);
	mobCmdExtArr[mobCmdTail].mobErrCount = 0;

	printDbgLevelInt(DebugExternIfInfo, "DBG78060 mobCmdHead ",mobCmdHead,3);
	printDbgLevel(DebugExternIfInfo,    "DBG78061 szMobCmd   ",mobCmdExtArr[mobCmdHead].szMobCmd);
	printDbgLevel(DebugExternIfInfo,    "DBG78062 szMobData  ",mobCmdExtArr[mobCmdHead].szMobData);

	tempHead = mobCmdHead;					// protect against buffer overrun
	if (tempHead < mobCmdMax - 1) {
		tempHead++;
	} else 	{
    tempHead = 0;
	}
	if (tempHead == mobCmdTail)
		printDbgLevel(DebugError, "ERR79064 ERROR extCmdBuffer Overflow ", mobCmdExtArr[mobCmdHead].szMobCmd);
	else
		mobCmdHead = tempHead;
}

void AddValue2CMD(char* szMsg, char* vName, long vValue) {
	char tmp[20];
	strcat(szMsg, vName);
	itoa(vValue, tmp, 10);
	strcat(szMsg, tmp);
}

void AddText2CMD(char* szMsg, char* vName, char* vValue) {
	char tmp[81];             // ACHTUNG 160 Zeichen wegen memset(szReturn,0,TEMP_LENGTH) in replaceSymbols
	char TextOBlanc[81];               // Texte ohne Blank
	strcat(szMsg,  vName);
	strcpy(TextOBlanc, vValue);
	trim(szMsg);
	strcat(szMsg, replaceSymbols(TextOBlanc, tmp, sizeof(tmp)));	//Text ersetzte Zeichen und ohne Blanc am Ende
}

void BuildDeviceInfoCmd() {
	char szTmp[80];
	char szTmpBuild[10] = "";
	memset(szTmp, 0, sizeof(szTmp));

	memset(szTmpBuild, 0, sizeof(szTmpBuild));
	memcpy(&szTmpBuild[0],&szBuild[6],4 );    // 2024	 szBuild ==> 16.05.2024 20:39
	memcpy(&szTmpBuild[4],&szBuild[3],2 );    // 05		 szBuild ==> 16.05.2024 20:39
	memcpy(&szTmpBuild[6],&szBuild[0],2 );    // 16		 szBuild ==> 16.05.2024 20:39

	AddText2CMD(szTmp, "&FW=", szAnpassung);
	AddText2CMD(szTmp, "&BUILD=", szTmpBuild);
	AddText2CMD(szTmp, "&MOD=", szCurrentModem);
	AddValue2CMD(szTmp, "&UGISADR=", deviceConfig->cUGISAdr);
	AddValue2CMD(szTmp, "&UGISANZ=", deviceConfig->cUGISAnz);

	extCmdAdd("DEVICEINFO", szTmp);
}

void BuildRevisonsCmdRequest(char* szState) {
	char szTmp[80];
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);

	memset(szTmp, 0, sizeof(szTmp));
	AddText2CMD(szTmp, "&STATUS=", szState);
	AddText2CMD(szTmp, "&REVKEY=", "KEYLOOK");
	AddText2CMD(szTmp, "&DURATION=", "1440");
	AddValue2CMD(szTmp, "&EVENTTIME=", unix_time);

	extCmdAdd("REVREQUEST", szTmp);
}

void BuildRevisonsStarted(char* szState) {
	char szTmp[80];
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);

	memset(szTmp, 0, sizeof(szTmp));
	AddText2CMD(szTmp, "&STATUS=", szState);
	AddValue2CMD(szTmp, "&EVENTTIME=", unix_time);
	extCmdAdd("REVSTATUS", szTmp);
}

void BuildInput(char* szInput) {
	char szTmp[80];
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);

	memset(szTmp, 0, sizeof(szTmp));
	AddText2CMD(szTmp, "&VALUE=", szInput);
	AddValue2CMD(szTmp, "&EVENTTIME=", unix_time);
	extCmdAdd("NEWINPUT", szTmp);
}

void BuildDeviceNewTimeCmd(tmUnix_t unix_time, char* mySource) {
	char szTmp[80];

	memset(szTmp, 0, sizeof(szTmp));
	AddValue2CMD(szTmp, "&NEWUXTIME=", unix_time);
	AddText2CMD(szTmp, "&SOURCE=", mySource);

	extCmdAdd("NEWTIME", szTmp);			// Uhr wurde gesetzt an Server senden
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildTail()
//						Nur bei seriell zu LAN Modul  nicht bei GSM
//						Im Tail muss der Host mitgeschickt werden	"HTTP/1.0	Host: smartryx-projekt.de"
//						(in ProzessGSM zyklisch aufgerufen)
//Aktualisierte Var:
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void BuildCmdTail() {
	strcat(szHttpCmd, " HTTP/1.0");
	strcat(szHttpCmd, "\r\n");
	strcat(szHttpCmd, "Host: ");
	strcat(szHttpCmd, mobilefConfig->sz_Server);
	strcat(szHttpCmd, "\r\n");
	strcat(szHttpCmd, "\r\n");
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildTail()
//						Nur bei seriell zu LAN Modul  nicht bei GSM
//						Im Tail muss der Host mitgeschickt werden	"HTTP/1.0	Host: smartryx-projekt.de"
//						(in ProzessGSM zyklisch aufgerufen)
//Aktualisierte Var:
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void BuildTail(char* dbgMsg) {

	// MS230412: Wird beim Senden angezeigt
	memset(s_dbg_msg_on_send, 0, S_DBG_MSG_ON_SEND_LEN);
	strcpy(s_dbg_msg_on_send, dbgMsg);


	BuildCmdTail();
	ReStartTimer(m_Timer_mobileF_Err);		//OnTimerErr SH180419
	if (rxErrCount == 0)
		rxErrCount = 1;			//wenn nicht Wiederholung

	// MS230208 hinzu
	setcFlagMobileF(MSG2SERVER_READY, SET_FLAG);
}

//**********************************************************************************************
//DM240515 IBM_CRC16 Checksumme aus CMD, UxTime und SessionID berechnen
void BuildCsString(char* szCs, char* szUxTime, char* szCmd) {
	uint16_t myCs;
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);
	char szFormat[5] = "%01d";					// 4 Byte Integer
	sprintf(szUxTime,szFormat,unix_time);			// DM230423 sprintf fuer die Umwandlung benutzen  1715776285
//	strcpy(szUxTime,"1715776285");
	char szCsString[40] = "";
	memset(szCsString, 0, sizeof(szCsString));
	strcat(szCsString, szCmd);
	strcat(szCsString, szSessionID);
	strcat(szCsString, szUxTime);

	myCs = GetIBM_CRC16((uint8_t *) &szCsString[0], 0,  strlen(szCsString));
	sprintf(szCs,szFormat,myCs);			// DM230423 sprintf fuer die Umwandlung benutzen

/*  printDbg("DB7604 *** BuildCsString  szCmd    ", szCmd);
  printDbg("DB7604 *** BuildCsString  szCmd    ", szSessionID);
  printDbg("DB7604 *** BuildCsString  szUxTime ", szUxTime);
  printDbg("DB7604 *** BuildCsString  szCS     ", szCs);
*/
}

//DM240515 Es wird immer der gleiche Header verwendet
void BuildCmdHead(char* myCmd) {
	char szUxTime[20];
	char szCMD[20];
  char szCS[10];

  strcpy(szCMD,myCmd);
  BuildCsString(szCS, szUxTime, szCMD);

	memset(szHttpCmd, 0, sizeof(szHttpCmd));
	strcat(szHttpCmd,"GET /fcpdb/sm4api.php?");
	AddText2CMD(szHttpCmd, "&CMD=", szCMD);
	AddText2CMD(szHttpCmd, "&KEYW=", mobilefConfig->sz_Project);
	AddText2CMD(szHttpCmd, "&SID=", szSessionID);
	AddText2CMD(szHttpCmd, "&UXTIME=", szUxTime);
	AddText2CMD(szHttpCmd, "&CS=", szCS);
	AddText2CMD(szHttpCmd, "&SM4ID=", mobilefConfig->sz_SM4ID);

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildHttpLogin()
//						LOGIN Kommando erstellen LAN/GSM
//
//Aktualisierte Var:
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void BuildHttpLogin(t_mobileF_device module) {
	if (module != LAN && module != LTE && module != TRB) {
		printDbgLevel(DebugError, "ERR7030 mobileF: BuildHttpLogin ", "Kein Modul vorhanden");
		return;
	}

	BuildCmdHead("LOGIN");
	AddText2CMD(szHttpCmd, "&USER=", mobilefConfig->sz_PrjUser);
	AddText2CMD(szHttpCmd, "&PASSWD=", mobilefConfig->sz_PrjPw);
	AddText2CMD(szHttpCmd, "&DEVICEID=", szDeviceId);
	BuildTail("LOGIN");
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
	char tmp[TEMP_LENGTH];
	TIFStatus IFStatus = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);  // In utils.c

	if (module != LAN && module != LTE && module != TRB) {
		printDbgLevel(DebugError, "mobileF: BuildHttpHB ", "Kann keinen Heartbeat ohne gültiges Modul erstellen");
		return;
	}

	countMobMessaages();
	BuildCmdHead("HEARTBEAT");
//	MsgAnz_ALL = 12;
	AddValue2CMD(szHttpCmd, "&msgALL=", mobAnz_ALL);			// gesamt Anzahl der Meldungen im Speicher
	AddValue2CMD(szHttpCmd, "&msgVAL=", mobAnz_VA);			// Voralarme
	AddValue2CMD(szHttpCmd, "&msgAL=",  mobAnz_AL);			// Alarme
	AddValue2CMD(szHttpCmd, "&msgST=",  mobAnz_ST);			// Stoerungen
	AddValue2CMD(szHttpCmd, "&msgBF=",   mobAnz_BF);			// Brandfall
	AddValue2CMD(szHttpCmd, "&msgAB=",   mobAnz_AB);			// Abschaltungen
	AddValue2CMD(szHttpCmd, "&msgSST=", mobAnz_SST);			// Systemstoerungen
	AddValue2CMD(szHttpCmd, "&msgSAB=", mobAnz_SAB);			// Systemabschaltungen
	AddValue2CMD(szHttpCmd, "&msgFST=", mobAnz_FST);  		// FAT Stoerungen
	AddValue2CMD(szHttpCmd, "&msgREV=", mobAnz_REV);			// Revisionen
	AddValue2CMD(szHttpCmd, "&msgTAL=", mobAnz_TAL);			// Technische Alarme
	AddValue2CMD(szHttpCmd, "&BMZSTATUS=", BmzIfStatus);	// BMZ Status DM250313 Parmeter zugefuegt 
	AddValue2CMD(szHttpCmd, "&DEVSTATUS=", IFStatus);			// Geraetstatus

	AddText2CMD(szHttpCmd, "&FW=", szAnpassung);		// Firmware Bezeichnung
	strcat(szHttpCmd, "_");
	strncat(szHttpCmd, &szBuild[8], 2);
	strncat(szHttpCmd, &szBuild[3], 2);
	strncat(szHttpCmd, &szBuild[0], 2);	//180328  Build Datum zufuegen

	AddText2CMD(szHttpCmd, "&MOD=", replaceSymbols(szCurrentModem, tmp, 40));
	//AddText2CMD(szHttpCmd, "&DEVID=", szDeviceId);			// Gerae-ID SH260519 TODO ??? szHttpCmd groß genug? Checksum mit darüber berechnen?

	if (mobTstCmd > 0) {
		AddValue2CMD(szHttpCmd, "&TSTCMD=", mobTstCmd);		// workaround um Kommandos vomServer an den WEB Accessor zu erzeugen
		mobTstCmd = 0;
	}

	BuildTail("HEARTBEAT");
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		BuildHttpAddEvent()
//						Nachricht an Server zusammenstellen (LAN= inkl. GET... bei Modem bei senden angefügt als POST)
//
//Aktualisierte Var:
//Version:	1.2		DM240516
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// /fcpdb/mobilefApi.php?CMD=ADDEVENT&Prj=Weinstr45&Grp=16&Mel=4&Stat=1&Txt1=Text1&Txt2=Text2
void BuildHttpAddEvent(struct MELDUNG *Msg, t_mobileF_device module) {
	if (LAN != module && LTE != module && TRB != module) {
		printDbgLevel(DebugError, "DBG7016 mobileF: BuildHttpAddEvent ", "Kann keine Nachricht ohne gültiges Modul erstellen");
		return;
	}

	char tmp[TEMP_LENGTH];
	char tmp2[12];                     // Gruppe/Melder ohne fuehrende Nullen aber mit blank

	BuildCmdHead("ADDEVENT");

	strcpy(tmp2, delZero(Msg->szGruppe, tmp));   AddText2CMD(szHttpCmd, "&Grp=", tmp2); // Gruppe ohne fuehrende Nullen
	strcpy(tmp2, delZero(Msg->szMelder, tmp));   AddText2CMD(szHttpCmd, "&Mel=", tmp2);	// Melder ohne fuehrende Nullen

//printDbgHex("DBG7000 ******** BuildHttpAddEvent cModus ",Msg->cModus);
	AddValue2CMD(szHttpCmd, "&Stat=", Msg->cModus);			// Status der Meldung
	strcpy(tmp ,Msg->szText1);   trimr(tmp);   AddText2CMD(szHttpCmd, "&Txt1=", tmp);
	strcpy(tmp ,Msg->szText2);   trimr(tmp);   AddText2CMD(szHttpCmd, "&Txt2=", tmp);
	strcpy(tmp ,Msg->szText3);   trimr(tmp);   AddText2CMD(szHttpCmd, "&Txt3=", tmp);
	AddValue2CMD(szHttpCmd, "&EVENTTIME=", Msg->TimeStamp);
	BuildTail("ADDEVENT");

	DbgMobileF(DebugExternIfInfo, "§ DBG7504",szHttpCmd);       // mit mobileF-Option - bei Modem Ausgabe CMD
	return;
}

void EndExtCmd() {
	if (modCmdActive == true) {						// Es ist eine externes Kommando gesendet wurden und qutiert worden
		modCmdActive = false;
		printDbgLevel(DebugExternIfInfo, "DBG7108 ********* EndExtCmd ", mobCmdExtArr[mobCmdTail].szMobCmd);
		if (mobCmdTail < mobCmdMax - 1) {
			mobCmdTail++;
		} else 	{
			mobCmdTail = 0;
		}
	}
}

void BuildHttpExtCmd(t_mobileF_device module) {
	if (LAN != module && LTE != module && TRB != module) {
		printDbgLevel(DebugError, "DBG7017 mobileF: BuildHttpExtCmd ", "Kann keine Nachricht ohne gültiges Modul erstellen");
		return;
	}

	mobCmdExtArr[mobCmdTail].mobErrCount++;
	if (mobCmdExtArr[mobCmdTail].mobErrCount > 4) {   // Nach dem 4. senden abbrechen
		printDbgLevel(DebugError, "ERR7240 ***************** Cancel Command ", mobCmdExtArr[mobCmdTail].szMobCmd);
		EndExtCmd();
		return;
	}

	BuildCmdHead(mobCmdExtArr[mobCmdTail].szMobCmd);
	strcat(szHttpCmd, mobCmdExtArr[mobCmdTail].szMobData);
	modCmdActive = true;
//	printDbg(   "DBG7842 ****** BuildHttpExtCmd ",szHttpCmd);
//	printDbgInt("DBG7844 ****** mobCmdTail      ",mobCmdTail,3);
//	printDbgInt("DBG7843 ****** mobErrCount     ",mobCmdExtArr[mobCmdTail].mobErrCount,3);
//	DbgMobileF(DebugExternIfInfo, "§ DBG7506",szHttpCmd);       // mit mobileF-Option - bei Modem Ausgabe CMD
	BuildTail(mobCmdExtArr[mobCmdTail].szMobCmd);
	return;
}

//Init Fuktionen#################################################################################
//DM240514
void InitmobilefIf()  {   // Programmstart Initialisieren aufgerufen ende InitmobilefInterface()

	memset(szSessionID, 0, sizeof(szSessionID));  //szSesionId leer
	connectionStatus = conUnknown;

	m_Timer_mobileF_Err = SetTimer(1000, OnTimerRecErr); //Timer 1s fuer Fehlererkennung ... 
	StoppTimer(m_Timer_mobileF_Err);                     // Restart wenn etwas an Server gesendet
	printDbgLevel(DebugError, "§ DBG5000 Set Timer ","m_Timer_mobileF_Err");
	printDbgLevel(DebugError, "§ DBG5001 Init Interface ","mobileF");
	ClearMobileFStoerung();

	m_Timer_mobileF = SetTimer(500, OnTimerMobileF);
	//FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_2HZ);//SH250630 geht hier noch nicht weil noch Lampentest
	switch (mobilefConfig->connectionType)
	{
		case mLAN:
			mobileF_device = LAN;
			sStoer_Time    = LAN_STOERTIME;
			strcpy(s_module, "LAN-Modul");
			m_Timer_ready_to_send_again  = SetTimer(LAN_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSend);
			m_Timer_config_reply_timeout = SetTimer(LAN_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
			StoppTimer(m_Timer_ready_to_send_again);
			StoppTimer(m_Timer_config_reply_timeout);
			// TODO +++ InitLAN();
			break;
		case mTRB255:
			mobileF_device = TRB;
			strcpy(s_module, "TRB-Modem");
			sStoer_Time = TRB_STOERTIME;
			m_Timer_ready_to_send_again  = SetTimer(TRB_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSend);
			// TODO +++ Kann vermutlich weg
			m_Timer_config_reply_timeout = SetTimer(TRB_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
			StoppTimer(m_Timer_ready_to_send_again);
			StoppTimer(m_Timer_config_reply_timeout);
      InitTRB();
			break;
		case mLTE:
			// "Hat FBF" fuer TRB missbrauchen
			mobileF_device = LTE;
			strcpy(s_module, "LTE-Modem");
			sStoer_Time    = LTE_STOERTIME;
			m_Timer_ready_to_send_again  = SetTimer(LTE_WAIT_UNTIL_NEXT_CMD, OnTimerReadyToSend);
			m_Timer_config_reply_timeout = SetTimer(LTE_REPLY_TIMEOUT, OnTimerConfigReplyTimeout);
			StoppTimer(m_Timer_config_reply_timeout);
			InitLTE();
			break;
		default:
			printDbgLevel(DebugError, "Fehler: mobileF ", "kein LTE, TRB oder LAN gewählt");
			strcpy(s_module, "No Module");
			//COM_mobileF = COM11;
			//SCI_mobileF_handle = SCI_CH_11_handle;
			mobileFInterface = t_IfConfError;
	}

	SetHBTime(STARTUP_POLL_TIME);
	printDbgLevelInt(DebugError, "§ Heartbeat-Time mobileF ", STARTUP_POLL_TIME, 3);

	// Bereit zum Senden
	setcFlagMobileF(READY_TO_SEND, SET_FLAG);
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
	printDbgLevel(DebugError, "DBG4008 sz_mobilefId ",mobilefConfig->sz_mobilefId);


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
	FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_2HZ);//SH260630 soll am Anfang blinken -> bis ersten HB: Send=OFF - Receive=ON
}

//**********************************************************************************************


//Allgemeine Fuktionen########################################################################################################
//**********************************************************************************************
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
void OnTimerMobileF()	//alle 500ms
{
	//unsigned short timer_mobileF_count //alle 500ms hochgezählt bis HB-Time | bei HB/Msg-senden=1

	timer_mobileF_count++; //überlauf 546min=32000sec
	if ((timer_mobileF_count > (sHB_Time * 3)) && (timer_mobileF_count > (3 * sStoer_Time)))
		timer_mobileF_count = 1; //SH181217 hinzu wenn 1,5fache HB-Zeit rum und kein HB ausgelöst(z.B.HB_Time verändert)


	//Lebenszeichen in Debug für jeden alle 60s
	if(((timer_mobileF_count % 120) == 0) && (sHB_Time - (timer_mobileF_count / 2) > 3))
		printDbgLevelInt(DebugExternIfInfo, "§ DBG4052 Heartbeat in sec:",sHB_Time-(timer_mobileF_count/2), 4);//SH181017

	// Meldungen verarbeiten?
	if (mobileFLanError)  {            //DM250310 Bei SToerung der Schnittstelle gehende Meldungen loeschen
//		ChkTempQueue(AnfangHistory);    //Meldungen in Temp löschen
	}

	if ((timer_mobileF_count % (sHB_Time *2)) == 0)
	{
		shall_build_HB      = true;	    // next processServer HB senden
		timer_mobileF_count = 1;        // HB-Time Neustart //SH181017
	}
}

//**********************************************************************************************
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:				SetCmd()
//						bei "Res1588" Button/Switchstellung extrahieren und umsetzen
//Return:			 void
//Version:				V1.0 DM130617
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SetCmd(char* szCmd)		//DM130617
{
	char sz_btn[4];
	char sz_sw[4];
	int nbtn;
	//extrahieren
	memcpy(&sz_btn[0], &szCmd[12], 3);//RES1588 BTN=000 SWI=000
	sz_btn[3] = 0;
	memcpy(&sz_sw[0], &szCmd[20], 3);
	sz_sw[3] = 0;
	//wandeln
	nbtn = atoibf(sz_btn, 10);
	
	//umsetzen
	if (nbtn != 0)  // Da ist eine Taste gedrueckt 
	{
		printDbgLevelInt(DebugExternIfInfo, "§ Set Button ", nbtn, 3);
		if ((nbtn & 0x01) == 0x01)	FBFTaste2Arr(T_OUT1, T_DOWN);
		if ((nbtn & 0x02) == 0x02)	FBFTaste2Arr(T_OUT2, T_DOWN);
		if ((nbtn & 0x04) == 0x04)	FBFTaste2Arr(T_OUT3, T_DOWN);
		if ((nbtn & 0x08) == 0x08)	FBFTaste2Arr(T_OUT4, T_DOWN);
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

void expireSessionId() {
	shall_build_HB      = true;	    // next processServer HB senden
	strcpy(szSessionID, "");				// Neuen LOGIN Process starten
	connectionStatus = conUnknown;
}
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		MobileFAntwort()
//						bei "Res..." Antwort von Server
//Return:			0=keine gültige Antwort | 1=gültige Antwort ausgeführt
//Version:		V1.0 SH180419 eine Funktion für alle(GSM/LAN/LTE)
//	DM240514	Ueberarbeitet
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
uint8_t MobileFAntwort(char* szReceiveData)	{
	unsigned int i=0;
	short hbtime;
	char *cmd_ptr = NULL;

	char szCmd[82] = "";
	char szTmp[82]  = "";
	char szMyName[82]  = "";
	char szMyValue[82]  = "";
																					// RES1514 HBTIME=20
  NextWord(szReceiveData, szCmd, ' ');		// RES1514
  NextWord(szReceiveData, szTmp, ' ');		// HBTIME=20
  if (strIn(szTmp, "=") > 0) {
  	NextWord(szTmp, szMyName, '=');				// HBTIME
  	NextWord(szTmp, szMyValue,'=');			  // 20
  } else {																// HTTP/1.1 200 OK
  	NextWord(szTmp, szMyName, ' ');				// 200
  	NextWord(szTmp, szMyValue,' ');			  // OK
  }

	if (pos(szCmd, "HTTP") == 0) {					// HTTP/1.1 200 OK
		if (pos(szMyName, "200") == 0) {
			printDbgLevel(DebugExternIfInfo, "DBG7104 Receive OK    RCode ", szMyName);
		} else {
			printDbgLevel(DebugError, "ERR7904 ********* Receive Error RCode ", szMyName);
			rxErrCount	= 18;  // Damit in function OnTimerRecErr der Timeout ausgeloest wird

		}
	}

	if (strstr(szCmd, "ERR9012")) {		// ERR9022 Invalid Session ID
		expireSessionId();
	}

	if (strstr(szCmd, "RES1010")) {					// Smartryx Server sendet neue Session ID
		strcpy(szSessionID, szMyValue);
		connectionStatus = conSessionValid;
		printDbgLevel(DebugExternIfInfo, "RES1010 Receive Session ID ", szSessionID);
	}

	if (strstr(szCmd, "RES1510")) {		// RES1510 SID expired   Session ID abgelaufen
		printDbgLevel(DebugExternIfInfo, "RES1510 Receive Session expired ", szMyValue);
		expireSessionId();
	}

	if (strstr(szCmd, "RES1514")) {		// RES1514 HBTIME=14
		hbtime = atoibf(szMyValue, 10);
		SetHBTime(hbtime);
		printDbgLevelInt(DebugExternIfInfo, "RES1514 Receive New Heartbeat Interval ", hbtime, 3);
	}

	if (strstr(szCmd, "RES1518")) {		// RES1518 Set new Clock
		tmUnix_t timestamp;
		timestamp = atoibf(szMyValue, 10);
		SetTimeFromBMZ(timestamp);
		printDbgLevelInt(DebugExternIfInfo, "RES1518 Set Clock to ", hbtime, 3);
	}

	if (strstr(szCmd, "RES1520")) {		// RES1520 Reboot device
		printDbgLevel(DebugExternIfWarning, "§ RES1520 ","RESTART Device");
		while (i <= 100) {  //DM170822 Endlosschleife damit Watchdog zuschlaegt
			i = i + 1;
			i = i - 1;
		}
	}

	if (strstr(szCmd, "RES1540")) {		// RES1540 Meldungen erneut zum Server senden
		uint8_t myStatus;
		myStatus = atoibf(szMyValue, 10);
		dbUpdate(myStatus);
		printDbgLevelHex(DebugExternIfInfo, "RES1540 Send MSG again Status ", myStatus);
	}

	if (strstr(szCmd, "RES1550")) {		// RES1550 Meldungen aus dem Speicher loeschen
		uint8_t myStatus;
		myStatus = atoibf(szMyValue, 10);
		dbDelete(myStatus);
		printDbgLevelHex(DebugExternIfInfo, "RES1550 Delete from WEB-Accessor Status ", myStatus);
	}

	if (strstr(szCmd, "RES1560")) {		// RES1560 Tasten an den WEB Acessor
		printDbgLevel(DebugExternIfInfo, "RES1560 Tasten an den WEB Accessor ", szMyValue);
	}

	if (strstr(szCmd, "RES1570")) {		// RES1570 Schalter an den WEB Acessor
		printDbgLevel(DebugExternIfInfo, "RES1570 Schalter an den WEB Accessor ", szMyValue);
	}

	if (strstr(szCmd, "RES1580")) {		// RES1580 RevisionsEnde in Minuten
		uint16_t myValue;
		myValue = atoibf(szMyValue, 10);
		printDbgLevelInt(DebugExternIfInfo, "RES1580 Revisions duration ", myValue, 2);
	}

	if (strstr(szCmd, "RES1581")) {		// RES1581 Revisions Id
		printDbgLevel(DebugExternIfInfo, "RES1581 Revisions ID ", szMyValue);
	}

	if (strstr(szCmd, "RES1582")) {		// RES1581 Revisions Anforderung
		uint16_t myValue;
		myValue = atoibf(szMyValue, 10);
		printDbgLevelHex(DebugExternIfInfo, "RES1581 Revisions Request ", myValue);
	}

	if (strstr(szCmd, "RES1590")) {		// RES1590 Signalisierung ein und ausschalten
		uint16_t myValue;
		myValue = atoibf(szMyValue, 10);
		printDbgLevelInt(DebugExternIfInfo, "RES1590 Signalisierung  Zustand ", myValue, 1);
	}

	if (strstr(szCmd, "RES1592")) {		// RES1592 WhereIs  ein und ausschalten
		uint16_t myValue;
		myValue = atoibf(szMyValue, 10);
		printDbgLevelInt(DebugExternIfInfo, "RES1592 WhereIs   Zustand ", myValue, 1);
		if (myValue == 1) {
			Timer_WhereIsCount = 0;
			m_Timer_WhereIs = SetTimer(1000, OnTimerWhereIs);
		}
	}



	if (strstr(szCmd, "RES1008")) {					// RES1008 HBOK Smartryx Server hat Heartbeat entgegengenommen
		readyToSendData = true;
	}

	if (strstr(szCmd, "RES1034")) {					// RES1034 ADD2DBOK  Smartryx Server hat die Meldung verarbeitet
		rxErrCount	= 1;
		StoppTimer(m_Timer_mobileF_Err);//OnTimerErr SH180419
		printDbgLevel(DebugExternIfInfo, "DBG7403 Meldung", "An Server gesendet");
//		msg_ok = true;
		SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, OFF);  //DM150423 Msg ist quitiert
		if ((AktDBMsg->cModus > SET_DEVSTOERUNG) && (devOperatingMode == opStandAlone)) {
			printDbgLevel(DebugExternIfInfo, "DBG7402 Meldung", "Loeschen erfolgreich");
			SetByte(&AktDBMsg->RedStatus, bMsgFree, ON);  							//DM230308 Loeschbit setzen
		}
		AktDBMsg = NULL;                			// Aktuelle Meldung durch
	}

	if (strstr(szCmd, "RES1042")) {					// RES1042 CMDOK Smartryx Server hat Kommando erfolgreich ausgefuehrt
		printDbgLevel(DebugExternIfInfo, "RES1042 CMDEOK", "");
		EndExtCmd();
	}

	if (strstr(szCmd, "RES1044")) {
		printDbgLevel(DebugExternIfInfo, "RES1044 CMDEND", ""); // Kommando abgearbeitet
		rxErrCount	= 0;
		StoppTimer(m_Timer_mobileF_Err);	// Erfolg -> Fehlertimer stoppen

		setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
		setcFlagMobileF(READY_TO_SEND, UNSET_FLAG);
		ReStartTimer(m_Timer_ready_to_send_again);
		// Servernachricht erfolgreich empfangen
		if (AktDBMsg) {
			SetByte(&AktDBMsg->extStatus, extMsgSendFailed, ON); 		//DM170822 Als Fehlerhaft markieren
			SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, OFF); // Senden mit Fehler beendet
			printDbgLevel(DebugError, "§ ERR7901  Fehler beim Empfangen ", AktDBMsg->szGruppe);
			AktDBMsg = NULL;
		}

	}

	if (mobileFLanError)
	{
		printDbgLevel(DebugExternIfWarning, "§ Clear ","mobileF Stoerung");
		ClearMobileFStoerung();
	}

	return(1);
//==============================================================================================================

	//Reveive Status for Buttons and switches
	cmd_ptr = strstr(mobF_rx_buffer, "RES1588");
	if (cmd_ptr)  //DM130617 Reveive Status for Buttons and switches
	{
		//SetCmd(mobF_rx_buffer);
		SetCmd(cmd_ptr);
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
			
	return 1; //gültige BD-Antwort = abgearbeitet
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
	//debug Wartezeit alle 5s anzeigen ab 10s
	if ((rxErrCount > 9) && (0 == (rxErrCount % 5))) {
		printDbgLevelInt(DebugExternIfWarning, "§ DBG7020 Auf erwartete Serverreaktion warten...", rxErrCount, 3);//für jeden wenn >5s
	}

	//rxErrCount hochzählen bis doppelt / bei HBOK/ADD2DBOK rückgesetzt
	if (rxErrCount)	
		rxErrCount++;
//printDbgInt("DBG7840 OnTimerRecErr rxErrCount", rxErrCount, 4);
	if (rxErrCount > 0xfff0)
		rxErrCount = 0xfeee;//Überlauf verhindern

	if (0 == (rxErrCount % 20))//nach 20sec keine Antwort änden
	{
		readyToSendData = false;  			// Keine weiteren Daten senden, erst auf Hearbeat warten
				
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
			DbgMobileF(DebugError, "Fehler beim Senden mit Gruppe", AktDBMsg->szGruppe);
			AktDBMsg = NULL;
		}	
		DbgMobileF(DebugError, "DBG7022 Timeout", "Warten auf Antwort aufgegeben");
		setcFlagMobileF(WAIT_FOR_CMDEND,   UNSET_FLAG);
		setcFlagMobileF(READY_TO_SEND, SET_FLAG);
		memset(mobF_rx_buffer, 0, MOBF_RX_BUFFER_SIZE);
	}

//	printDbgInt("DBG7080 mobileF01 rxErrCount  ",rxErrCount,4);
//	printDbgInt("DBG7081 mobileF01 sStoer_Time ",sStoer_Time,4);

	//Stoerung melden nach sStoer_Time 
	if (rxErrCount == sStoer_Time)	// 
	{
		printDbgLevel(DebugExternIfWarning, "§ DBG7023 mobileF01  ","Set MobileF-Stoerung");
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
int ChkQueue(struct MELDUNG *Liste)									// Meldungslisten durchsuchen ob etwas zu senden
{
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
				switch (prio_step) {
					case level1:
						if (   Hilf->cModus == SET_ALARM       || Hilf->cModus == RESET_ALARM
								|| Hilf->cModus == SET_BFSTEUERUNG || Hilf->cModus == RESET_BFSTEUERUNG
								|| Hilf->cModus == SET_VORALARM    || Hilf->cModus == RESET_VORALARM
								|| Hilf->cModus == SET_REVISION    || Hilf->cModus == RESET_REVISION) {
							use_meldung = true;
						}
						break;
					case level2:
						if (   Hilf->cModus == SET_STOERUNG       || Hilf->cModus == RESET_STOERUNG
								|| Hilf->cModus == SET_TECHALARM			|| Hilf->cModus == RESET_TECHALARM
								|| Hilf->cModus == SET_SYSTEMSTOERUNG || Hilf->cModus == RESET_SYSTEMSTOERUNG
								|| Hilf->cModus == SET_FATSTOERUNG    || Hilf->cModus == RESET_FATSTOERUNG) {
							use_meldung = true;
						}
						break;
					case level3:
						if (   Hilf->cModus == SET_ABSCHALTUNG       || Hilf->cModus == RESET_ABSCHALTUNG
								|| Hilf->cModus == SET_SYSTEMABSCHALTUNG || Hilf->cModus == RESET_SYSTEMABSCHALTUNG) {
							use_meldung = true;
						}
						break;
					default:
						use_meldung = true;
						break;
				}
				if (use_meldung) {
					AktDBMsg = Hilf;										// AktDBMsg Aktuelle Meldung die gesendet wird	
					SetByte(&AktDBMsg->extStatus, extMsgMark2Send, OFF);  // Sendemarkierung loeschen
					SetByte(&AktDBMsg->extStatus, extMsgIsInProcess, ON); // Bearbeiten Markierung setzen
					DbgMobileF(DebugExternIfInfo, "DBG7604 ChkQueue aktive Meldung Grp",Hilf->szGruppe);//debug SH
					return(true);
				}
			}
			Hilf = Hilf->next;
		}
		prio_step++;
	}

	return false;
}

/* DM150421 Meldungslisten durchsuchen 
*  Wenn Meldungen geloescht werden sollen, bevor Sie an die DB uebertragen wurden
*  wird die Loeschmeldung hier zwischengespeichert
*/
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ChkTempQueue() 
//						Nachricht löschen - gesendet an mobileF an mobileF
//						
//Aktualisierte Var:	
//Version:				V1.0 D.M.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
int ChkTempQueue(struct MELDUNG *Liste)		
{
	struct MELDUNG *Hilf;	
	Hilf = Liste;
	if (Hilf != NULL)
	{
		SetByte(&AktDBMsg->extStatus, extMsgMark2Send, OFF);  // Sendemarkierung loeschen
		MsgPut(*Hilf, sSrcSelf);
		DeleteFromList(AnfangHistory,&AnfangHistory,&EndeHistory);
		return(true);	
	}
	return(false);	
}

//***************************************************************************
// Meldungen in Liste die nicht gesendet werden konnten erneut zum senden markieren
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		chkForFail(struct MELDUNG *Liste)
//						Check missglückte Sendungen
//						In Prozess(NewMsgInQueue) zyklisch angetriggert wenn frei
//Aktualisierte Var: SetByte(RedStatus)-> bei next ChkQueue() senden	
//Version:				V1.0 DM
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++					  
void chkForFail(struct MELDUNG *Liste)			//DM170822  
{
	struct MELDUNG *Hilf;	

	Hilf = Liste;
	while (Hilf != NULL)
	{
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
			DbgMobileF(DebugExternIfInfo, "DBG7614 chkForUnplausibel loeschen aktive Meldung Grp",Hilf->szGruppe);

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
char NewMsgInQueue()
{
	if (AktDBMsg)
		return(false);														//gerade in Bearbeitung  FirstMessage
	if (ChkQueue(FirstMessage))	{
		DbgMobileF(DebugExternIfInfo, "DBG7040 NewMsgInQueue Message found",AktDBMsg->szGruppe);
		return(true);
	}
	chkForFail(FirstMessage);				//DM220323
	return(false);

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ReadFromServer()
//						Interpretiert vom Server empfangene Zeichen
//						
//Aktualisierte Var: mobF_rx_buffer, cFlagMobileF
//Version:		V1.0 M.S.
//Version:		V2.0 DMeyer
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ReadFromServer() {
	unsigned char c;
	while (SCI_SUCCESS == R_SCI_Receive(SCI_mobileF_handle, &c, 1)) {
		if (c > 0x1F) {			// ohne Steuerzeichen
			mobF_rx_buffer[strlen(mobF_rx_buffer)] = c;
		}
		if (c == '\n') {		// Linefeed
			if (strlen(mobF_rx_buffer) > 0) {
			printDbgLevel(DebugExternIfInfo, "Empfangen ", mobF_rx_buffer);
				MobileFAntwort(mobF_rx_buffer);
			}
			reset_rx_buffer();
		}

		if (mobF_rx_buffer[strlen(mobF_rx_buffer)] > MOBF_RX_BUFFER_SIZE ) {
			printDbgLevel(DebugError, "ERR9400 ReadFromServer Pufferüberlauf mobF_rx_buffer  ", mobF_rx_buffer);
			reset_rx_buffer();
		}
	}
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

	if (getcFlagMobileF(WAIT_FOR_CMDEND) == true) {		// nothing to do Command is active
		return;
	}

	if (getcFlagMobileF(MSG2SERVER_READY) == false) {	// No Command pending Create a new one
		if (shall_build_HB) 	{													// Expect next HB
			if (connectionStatus != conSessionValid) {
				BuildHttpLogin(mobileF_device);
			} else {
				BuildHttpHB(mobileF_device);
			}
			shall_build_HB = false;
		} else {
//			if (!mobileFLanError) {
		if (readyToSendData) {
				if (NewMsgInQueue()) {
					BuildHttpAddEvent(AktDBMsg, mobileF_device);
				} else if (mobCmdHead != mobCmdTail) {
					BuildHttpExtCmd(mobileF_device);
				}
			}
		}
	}

	// Eine Nachricht ist bereit, an den Server gesendet zu werden
	if (getcFlagMobileF(MSG2SERVER_READY) && getcFlagMobileF(READY_TO_SEND)) {
		SendToServer(szHttpCmd);
		printDbgLevel(DebugExternIfInfo, "Sende ", szHttpCmd);
		setcFlagMobileF(MSG2SERVER_READY, UNSET_FLAG);
	}
	if (current_time.tm_hour != mobilefHour) {
		mobilefHour = current_time.tm_hour;
		BuildDeviceInfoCmd();
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		SendToServer(char *)
//						sendet den Parameter an den Server, setzt WAIT_FOR_CMDEND
//						und startet OnTimerRecErr
//
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SendToServer(char *msg) {
	// TODO +++ raus
//	printDbgLevel(DebugExternIfInfo, "DBG7015 rx_buf: ", mobF_rx_buffer);

	if (devSIT_FT == get_keyboard()) {											//DM240508 LED kann nur angesteuert werden wenn es ein SIT ist
		FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_OFF);  // +++
	}
	printDbgLevel(DebugExternIfInfo, "§ DBG7016 Sende       ", s_dbg_msg_on_send);

	setcFlagMobileF(WAIT_FOR_CMDEND, SET_FLAG);		// RES1000 Server sendet CMDEND
	ReStartTimer(m_Timer_mobileF_Err);
	CommTxString(COM_mobileF, msg);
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
void OnTimerReadyToSend() {
	StoppTimer(m_Timer_ready_to_send_again);
//printDbg("§ DBG7970 OnTimerReadyToSend","xx");
	setcFlagMobileF(READY_TO_SEND, SET_FLAG);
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
