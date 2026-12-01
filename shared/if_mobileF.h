/***********************************************************************/
/*                                                                     */
/*  FILE        : if_mobileF.h     		                	               */
/*  DATE        : 20.06.2011                                           */
/*  DESCRIPTION : SM4 mobileF Koppelung ueber COM0      				       */
/*                a) Koppelung ueber WUT COM server 58631              */
/*                b) Koppelung ueber GSM modul CT63 Terminal           */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 3.0                                            			 */		 
/*                                                                     */
/*  SH221128 nur noch allgemeine mobileF-Funktionen LTE/LAN ausgelagert*/
/*                                                                     */
/*                                                                     */
/*                                                                     */
/*  Copyright 2011 SCHRANER GmbH                                       */
/*                                                                     */
/*                                                                     */
/***********************************************************************/ 
#ifndef IF_MOBILEF_H
#define IF_MOBILEF_H

#include "utils.h"
#include "timeUTC.h"

// #define  MOBILEF_VERSION "01"	 // Version implementiert
#define  MOBILEF_VERSION        "02"	 // Version implementiert

#define LAN_REPLY_TIMEOUT 			5000
#define LTE_REPLY_TIMEOUT 			3000
#define TRB_REPLY_TIMEOUT 			5000

#define LAN_WAIT_UNTIL_NEXT_CMD 100
#define LTE_WAIT_UNTIL_NEXT_CMD 1000
#define TRB_WAIT_UNTIL_NEXT_CMD 1000


#define LAN_WAIT_BETWEEN_RX_TX  200       // nach Empfang von Server warten bis Senden
#define LTE_WAIT_BETWEEN_RX_TX  4000      // nach Empfang von Server warten bis Senden
#define TRB_WAIT_BETWEEN_RX_TX	1000			// MS240829: War 2000

#define STARTUP_POLL_TIME       15
#define LAN_POLL_TIME           10        // sec Pollzeit LAN
#define LAN_STOERTIME	          240       // sec LAN (Vielfaches von Pollzeit)zeigt "mobileF-Schnittstellenstoerung"
#define LTE_POLL_TIME           10        // sec Pollzeit Digi-XBee3 (NB-IoT)
#define LTE_STOERTIME           300       // sec LTE (Vielfaches von Pollzeit)zeigt "mobileF-Schnittstellenstoerung"
#define TRB_POLL_TIME 					10
#define TRB_STOERTIME 					240

#define TEMP_LENGTH             160

// defines noetig, da der handle nicht im Header
// deklariert und anschliessend geaendert werden kann
// (Compilerfehler)
#define COM_mobileF (get_mobileF_COM())
#define SCI_mobileF_handle (get_mobileF_handle())
com_t get_mobileF_COM();
sci_hdl_t get_mobileF_handle();

#define MOBF_RX_BUFFER_SIZE          514	      // Groesser, da fuer die LAN-Konfig teilweise lange Antworten kommen
// LTE-spezifisch
typedef uint8_t t_lte_err_state;
extern t_lte_err_state lte_err_state;
enum lte_err_states {
	OK             = 0x00,
	NOT_REGISTERED = 0x01,
	NO_SIGNAL      = 0x02,
};

//globale Variablen
extern uint8_t m_Timer_ready_to_send_again;
extern uint8_t m_Timer_config_reply_timeout;

extern char szCurrentModem[21]; 
extern uint8_t m_Timer_mobileF;           //Timer 500ms f�r HB
extern uint8_t m_Timer_mobileF_Err;				//Timer warten auf Antwort wenn zu Server gesendet
extern uint8_t m_Timer_WhereIs;          // Counter fuer 180 s SH240605 raus weil erst in neuen

extern char szCSQ[10]; 										// Signalst�rke auch mit HB �bermitteln //SH180927
extern bool is_encryption;                // ist die Kommunikation verschl�sselt?
extern char s_module[11];                 // Modulname, der in DbgMobileF ausgegeben wird

extern uint8_t mobTstCmd;				// Variable um im Testbetrieb Kommandos vom Server an den WEB Accessor auszuloesen

enum MOBILEF_FLAGS {
	TCP_MODE                = 0x01,   // Bit 0
	CONFIG_STILL_RUNNING    = 0x02,   // Bit 1
	MSG2SERVER_READY        = 0x04,   // Bit 2		Message is ready to send BuildTail()
	WAIT_FOR_CMDEND         = 0x08,   // Bit 3		Wait for completion of current command
	READY_TO_SEND			      = 0x10,   // Bit 4		Next Command can be send OnTimerReadyToSend()
	WAIT_FOR_REPLY          = 0x08,   // Bit 3//SH240605 old - kann dann raus
	READY_TO_SEND_AGAIN     = 0x10,   // Bit 4//SH240605 old - kann dann raus
	IS_REBOOTING            = 0x20,   // Bit 5
	IS_CONFIG_REPLY_TIMEOUT = 0x40,   // Bit 6
	// nicht in Verwendung            // Bit 7
};


// Allgemeine Prototypen
extern void InitmobilefInterface();              // Programmstart Initialisieren Smartryx
extern void ProcessmobileFInterface();           // mobileF Daten senden Smartryx
extern void extCmdAdd(char* szCmd, char* szData); // Neues Kommando in die Warteschlange stellen
extern void BuildDeviceInfoCmd();
extern void BuildDeviceRequestRevisonsCmd(char* szState); 											//Revisions Anforderung an den Server senden
extern void BuildDeviceNewTimeCmd(tmUnix_t unix_time, char* mySource);	//Setzen der Uhrzeit melden
extern void StoppWhereIs();
extern void BuildRevisonsCmdRequest(char* szState);
extern void BuildRevisonsStarted(char* szState);
extern void BuildInput(char* szInput);


void InitLAN(void);
void ProcessLAN(void);
void InitLTE(void);
void ProcessLTE(void);
void InitTRB(void);
void ProcessTRB(void);

void DbgMobileF(t_DebugLevel level, char* VName, char* Value);

void ProcessServer();
void ReadFromServer();


// Puffer fuer empfangene Zeichen
extern char mobF_rx_buffer[MOBF_RX_BUFFER_SIZE];
void reset_rx_buffer();
extern int mobF_rx_buffer_idx;

#define SET_FLAG true
#define UNSET_FLAG false
// setzt flag auf do_set
void setcFlagMobileF(enum MOBILEF_FLAGS flag, bool do_set);
// gibt Zustand von flag zurueck
bool getcFlagMobileF(enum MOBILEF_FLAGS flag);



#endif








