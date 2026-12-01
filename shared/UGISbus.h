/**********************************************************************/
/*                                                                   	*/
/*  FILE        :UGISbus.h                                         	*/
/*  DATE        :Thu, Nov 15, 2007                                   	*/
/*  DESCRIPTION :Redundant Bus Definitionen                          	*/
/*  CPU TYPE    :H8S/2368F                                           	*/
/*  Created		:Dieter Meyer                                     	   	*/
/*  Rev.        :1.0                                       				 		*/		 
/*  Copyright 2007 SCHRANER GmbH                                      */
/*                                                                   	*/
/*                                                                    */
/*  20.10.08 Var  MaxDevice hochgesetzt                               */
/*  28.03.09 ##DM_FBF T_FBF in T_FBFCMD und T_FBFSTAT gesplittet      */
/*  18.04.09 Frueher REDSM3.H in Share_SM3_SIT                      	*/
/*  DM100722 TargetAddresses global verfuebar machen									*/
/*	SH240822 umgenannt UGISbus.h/c                                   	*/
/*                                                                   	*/
/**********************************************************************/      
#ifndef UGISBUS_H
#define UGISBUS_H

#include "stdint.h"


// ------------  Definitionen nur fur FAT
#define RxE			(unsigned char) 0x00
#define TxE			(unsigned char) 0x01

#define UgisCom1	COM4	// SCI_CH4 Redundantbus Schnittstelle A
#define UgisCom2	COM5	// SCI_CH5 Redundantbus Schnittstelle B

//#define UgisTimeoutF (unsigned char) 110		// 110 * 10 ms ==> ca 1100 msec Timeout

// ------------ Geraet
/* DM231006 obsolet
#define T_BMZ	 		(unsigned char) 0x30	// char 0  BMZ_UGISBus ->  Geraet BMZ    //DM231005 entfernen
#define U_FAT	 		(unsigned char) 0x31
#define U_FATFBF	(unsigned char) 0x32
#define U_SM3			(unsigned char) 0x33
#define U_IO			(unsigned char) 0x34
#define U_FBFB		(unsigned char) 0x35
#define U_FMRUAT	(unsigned char) 0x36
#define U_SIT			(unsigned char) 0x37
*/
// ------------ Datenart(Token)
#define T_IDLE	 	(unsigned char) 0x00 	// char 0		// DM260317 update documentation
#define T_INIT	 	(unsigned char) 0x41 	// char A   // reserved unused
#define T_RUHE	 	(unsigned char) 0x42	// char B		// Reset all messages initiated by SysconPro
#define T_ERROR	 	(unsigned char) 0x43	// char C		// reserved unused
#define T_REQUEST (unsigned char) 0x44	// char D		// reserved unused
#define T_DATA	 	(unsigned char) 0x45	// char E		// Master sends new data
#define T_BMT	 		(unsigned char) 0x46	// char F		// reserved unused
#define T_ACK	 		(unsigned char) 0x47	// char G		// Slave confirm telegram
#define T_NAK	 		(unsigned char) 0x48	// char H		// Slave reject telegram
#define T_HB	 		(unsigned char) 0x49	// char I		// Master sends heartbeat
#define T_RText	 	(unsigned char) 0x50	// char E   // Master sends customer text for retirement display
#define T_FBFCMD	(unsigned char) 0x51	// char K	  // Slave sends FBF cmd to BMZ via UGIS bus (Buttons)
#define T_UPDATE 	(unsigned char) 0x52	// char L		// Master send Textupdate for existing message
#define T_FBFSTAT	(unsigned char) 0x53	// char M   // Master send FBF Status FBF via UGIS bus (LED)
#define T_SETTIME	(unsigned char) 0x54	// char N   // set RTC time via UGIS bus
#define T_COUNTER	(unsigned char) 0x55	// char O   // distribute AlarmCounter in UGIS bus
#define T_Licence (unsigned char) 0x59	// char Y		// reserved unused
#define T_REBOOT 	(unsigned char) 0x73 	// char s 	// reboot device via UGIS bus
#define T_DEVCMD 	(unsigned char) 0x75 	// char u   // Command to device via UGIS bus

//#define T_SETRTC 	  		(unsigned char) 0x61  // char a  // obsolete RTC Clock setzen ersetzt durch T_SETTIME
#define T_CONFREAD  		(unsigned char) 0x62  // char b   // SysconPro request Read configuration data from device
#define T_CONFWRITE 		(unsigned char) 0x63  // char c   // SysconPro send configuration data to device
#define T_CONFTRANSMIT  (unsigned char) 0x64  // char d   // Transmit configuration data to SysconPro via UGISBus
#define T_CONFRESULT 	  (unsigned char) 0x65  // char e   // Transmit FlashResult Ack  to SysconPro via UGISBus


//DM230124  Interne Kommandos ueber den UGISBus schicken
#define T_CMD2UGIS		 		(unsigned char) 0x66  // char f  // Benutzer Befehl ueber den Bus schicken
#define T_CMDRETURN	 		(unsigned char) 0x67  // char g  // Slave sends cmd to master

// Subcommands Intern
#define T_SubCmdTest		 		(unsigned char) 0x54  // char T ==>  nur ein Demo Command
#define T_SubCmdHakenSpannungsueberwachung (unsigned char) 0x55		// U ==> Haken Spannungsueberwachung abfragen und senden
#define T_SubCmdSpannungZuGering (unsigned char) 0x56							// V ==> Bei einem Slave war Spannung zu gering -> keinen Kanal mehr aus
#define T_SubCmdMesswertSchleichenderDrahtbruchKanal1 (unsigned char) 0x57
#define T_SubCmdMesswertSchleichenderDrahtbruchKanal2 (unsigned char) 0x58
#define T_SubCmdStartDrahtbruch (unsigned char) 0x59

// Subcommand for Configuration
#define T_PosSubCmd	  	    (unsigned char) 0x08 	// Position Sub Command

#define T_ConfIDLE	  	    (unsigned char) 0x30 	// char 0
#define T_ConfReadDevInfo	 	(unsigned char) 0x41 	// char A ==> Geraete Informationen
#define T_ConfReadConfig	 	(unsigned char) 0x42 	// char B ==> Geraete Konfiguration lesen
#define T_ConfWriteConfig	 	(unsigned char) 0x62 	// char b ==> Geraete Konfiguration schreiben
#define T_ConfReadRText 	 	(unsigned char) 0x43 	// char C ==> Geraete KundenText lesen
#define T_ConfWriteRText	 	(unsigned char) 0x63 	// char c ==> Geraete KundenText schreiben
#define T_ConfReadLZ		 	 	(unsigned char) 0x44 	// char C ==> Geraete LZ lesen
#define T_ConfWriteLZ			 	(unsigned char) 0x64 	// char c ==> Geraete LZ schreiben
#define T_ConfReadVRange		(unsigned char) 0x4D 	// char M ==> Geraete Anzeigebereiche lesen
#define T_ConfWriteVRange 	(unsigned char) 0x6D 	// char m ==> Geraete Anzeigebereiche schreiben
#define T_ConfReadMobilef		(unsigned char) 0x4E 	// char N ==> Geraete web accessor lesen
#define T_ConfWriteMobilef 	(unsigned char) 0x6E 	// char n ==> Geraete web accessor schreiben
#define T_ConfReadEspa			(unsigned char) 0x4F 	// char O ==> Geraete ESPA lesen
#define T_ConfWriteEspa		 	(unsigned char) 0x6F 	// char o ==> Geraete ESPA schreiben
#define T_ConfReadPrjInfo	 	(unsigned char) 0x52 	// char R ==> Geraete KundenText lesen
#define T_ConfWritePrjInfo 	(unsigned char) 0x72 	// char r ==> Geraete KundenText schreiben
#define T_ConfReadBlueUsr 	(unsigned char) 0x55 	// char U ==> Geraete Bluetooth Benutzer lesen
#define T_ConfWriteBlueUsr 	(unsigned char) 0x75 	// char u ==> Geraete Bluetooth Benutzer schreiben
#define T_ConfReadLicence	 	(unsigned char) 0x59 	// char Y ==> Geraete Lizenz lesen
#define T_ConfWriteLicence 	(unsigned char) 0x79 	// char y ==> Geraete Lizenz schreiben

// T_CounterXX ==> Subcommand von T_COUNTER
#define T_CounterAL	(unsigned char) 0x41  // char A ==>  DM230807 BMZ_AL_COUNT   Alarmzaehler der BMZ im UGISBus verteilen

// Inhalt von Variable Status
#define bStatBMZErr (unsigned char) 0x01 // Bit fuer Status Geraet hat BMZ-Schnittstellenstoerung
#define bStatPwrA 	(unsigned char) 0x02
#define bStatPwrB 	(unsigned char) 0x04
#define bStatMaster (unsigned char) 0x10 // Bit SM3 Module wird zum Master
#define bStatInit   (unsigned char) 0x40 // Bit Anforderung von FAT an SM3 Initialisierung
#define bStatBMZ    (unsigned char) 0x80 // Bit fuer Geraet hat FATSTOERUNG (z.B. ESPA, FBF, FT...)

// Inhalt von Variable Status2
#define T_Slave	 	(unsigned char) 0x10 // BIT 4  0x10 DM250604
#define T_Master	(unsigned char) 0x20 // BIT 5  0x20
#define b_UGISA   	(unsigned char) 0x40 // BIT 6  0x40  DM100608 Bit fuer Kein Redundantbetrieb

#define DEV_OK			(unsigned char) 0x00	// Status der Schnittstelle
#define DEV_ErrCh1	(unsigned char) 0x01	// Chanel 1 Error
#define DEV_ErrCh2	(unsigned char) 0x02	// Chanel 2 Error
#define DEV_TimeOutCh1	(unsigned char) 0x04	// Chanel 1 Timeout
#define DEV_TimeOutCh2	(unsigned char) 0x08	// Chanel 2 Timeout
#define DEV_Error		(unsigned char) 0x10	// Unit is on Error

#define MaxDeviceAnz   (unsigned char) 0x21	// Maximal 32 Geräte + 1 leer
#define NoDevice    (unsigned char) 0xFF		// Kein Geraet

#define Cmd2SendArrMax 10

typedef struct	{
	uint8_t cFrameNr;
	uint8_t cToken;
	uint8_t cDevSource;
	uint8_t cDevTarget;
	uint8_t cDevTyp;
	uint8_t cDevModel;     // Geraete Type FAT6, FAFB, ....
//	uint8_t cDevCmd;
	uint8_t cDevSubCmd;
	} UgisMsgData_t;

extern UgisMsgData_t UgisRxData;  // DatenSatz aus empfangenen Telegramm


typedef struct	{//SH250210 devAnz_... uint8_t -> uint16_t
		uint8_t devAddress;	// Adresse des Geraets
		uint8_t devModel;		// Geraete Typ
		uint8_t State;	 	  // Geraete Status
		uint8_t StateOld;	  // Geraete Status
		uint8_t Ch1_Time;	  // Sekunden seit letztem Empfang auf Kanal A
		uint8_t Ch2_Time;	  // Sekunden seit letztem Empfang auf Kanal B
		uint16_t devAnz_AL;
		uint16_t devAnz_ST;
		uint16_t devAnz_AB;
		uint16_t devAnz_BF;
		uint16_t devAnz_VA;				//SH230203 hinzu
		uint16_t devAnz_REV;				//SH230203 hinzu
		uint16_t devAnz_TAL;				//SH230621
		uint16_t devAnz_ELSE;
 	} devData_t;

extern devData_t deviceArr[MaxDeviceAnz];
extern devData_t *myDeviceDataRec;
extern int8_t deviceAnz;			// Anzahl der Geraete im UGISBus
extern int8_t cMyAdr;					// Adresse des Geraets
extern int8_t cMyTestVar;			// DM230120

typedef struct	{
	uint32_t cmdTarget;			  // Device fuer die Konfigdaten
	uint8_t  cmd2Execute;		  // Kommando das im Bus ausgefuehrt werden soll
	uint8_t  cmdSub;   		    // UnterKommando
	uint8_t  idxBlock;					// Block Nummer wenn es mehrere Bloecke gibt LZ, ESPA, ...
	uint8_t  szCmdData[255];		// Daten die ueber den Bus gesendet werden
	uint8_t  szCmdDataLen;			// Daten die ueber den Bus gesendet werden
} ugisCmd_t;

//extern ugisCmd_t ugisCmd2Send;		// DM231016 Only Local contains current CMD for the UGIS bus
extern ugisCmd_t ugisCmdAnswer;		// sendDeviceData()  Antwort auf ein UGISBus Telegramm
extern ugisCmd_t ugisReturnCmd;		// sendDeviceData()  Slave sendet statt eines ACK ein Kommando zurueck
extern ugisCmd_t ugisCmd2SendArr[Cmd2SendArrMax];
extern uint8_t ugisCmd2SendHead;
extern uint8_t ugisCmd2SendTail;
extern ugisCmd_t *pugisCmd2Send;     	// Zeiger auf das zu sendende Kommando

extern unsigned char UGISBusActiv;   	// JP15 BMZ oder UGISBus
																				 //DM100722 TargetAddresses global verfuebar machen
extern uint32_t TargetAddresses;  // BIT Muster für die ZielAdressen max 32 Geraete wird im Init gesetzt

extern uint8_t SendDelayTime;     //  Delay Time after receiving data before send

extern uint8_t cmdInitA; // true  beim Start == Initialisierung anfordern Kanal A
extern uint8_t cmdInitB; // true  beim Start == Initialisierung anfordern Kanal B
extern uint8_t cmdInitHBCount;	// Zaehler wird bei jedem HB erhoeht bei 10 wird cmdInit auf true gesetzt
extern uint8_t StartDelay;
extern uint8_t SM4_DevTyp; 			// Adresse 1 ==> Haupt Master

extern unsigned char cSingleUGISBusA;

extern uint8_t NextBMZ(unsigned long val);
extern void add2UgisCmdArr(ugisCmd_t *myUgisCmd);	// new command to recCmd Array
extern void addUgisReturnCmd(int8_t mySubCmd, char* myUsrParam); 					// Slave sendet CMD statt ACK zurueck
extern void initUgisCmdAdr(ugisCmd_t *myUgisCmd, uint32_t myTargets);  		//  Zieladressen BIT weise kodiert
extern void initUgisCmdSingleAdr(ugisCmd_t *myUgisCmd, int8_t myTarget);		//  Einzelne Zieladresse Gerätenummer
extern void addUgisUserCmd(int8_t myTargetDev, int8_t mySubCmd, char* myUsrParam);
extern void addBmzAlCounter2Ugis(uint32_t myBMZ_AL_COUNTER);		//DM230807 BMZ_AlarmCounter im UGISBus verteilen
extern void ExecRuheAnfordern(void); //DM261015 Ruhemeldung ueber den UGIS-Bus verteilen
extern void InitUGISBus(void);
extern void ProcessUGISBus(void);
extern void Msg_AddBMZ(struct MELDUNG *UgisMsg, char Token); 	// Neue Nachricht in Warteschlange
extern void Debug_ErrMsg(uint8_t MsgTyp);	// Fehlermeldungen ausgeben aufgerufen von syscon.c
extern void testxxx();

#endif
