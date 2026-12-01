/***********************************************************************/
/*                                                                     */
/*  FILE        : if_espa.h                                            */
/*  DATE        : 19.10.2007                                           */
/*  DESCRIPTION : ESPA Schnittstelle                                   */
/*  CPU TYPE    :                                                      */
/*  Created		:D.Meyer        	                                       */
/*  Rev.        :1.0                                                   */
/*  Copyright 2007 SCHRANER GmbH                                       */
/*                                                                     */
/*  07.03.2009  ##DM_REGEL1  wegen Regelanzahl groesser 255      			 */
/*  DM091109  BeepCode fuer ESPA																			 */
/*	DM091111 SM3 ESPA Slave eingefuegt																 */
/*	DM210605 ESPA Port Nummer COM0 oder COM7													 */
/*  DM210628 ESPA Port COM0  RS232, RS485 Halb und RS485 Vollduplex    */
/*  DM210629 Cancel Befehl fuer ESPA Monitor Schnittstelle COM1				 */
/* 		          	                                                     */
/*	                                                                   */
/***********************************************************************/

#ifndef IF_ESPA_H_
#define IF_ESPA_H_

#define  ESPA_VERSION "01"			//   Version des ESPA Interfaces

#define  SOH	01   	/* STRG + A */
#define  STX	02	 	/* STRG + B */
#define  ETX	03   	/* STRG + C */
#define  EOT	04   	/* STRG + D */
#define  ENQ	05   	/* STRG + E */
#define  ACK	06   	/* STRG + F */
#define  LF		10   	/* 0AH Linefeed    	*/
#define  RET	13   	/* 0DH Return      	*/
#define  NAK	21   	/* 15H , STRG + U 	*/
#define  CTRLZ	26  /* 1AH , STRG + Z		*/
#define  US		31    /* 1FH , STRG + _		*/
#define  RS		30   	/* 1EH , STRG + ^		*/
#define  CAN  24    /* 18H , STRG + X   DM210629 Cancel Befehl fuer ESPA Monitor Schnittstelle COM1 */

#define  GeraetESPA 0
#define  GeraetGSM  1

extern com_t COM_ESPA;   // ESPA GSM Schnittstelle
extern bool EspaMonitorTstActive;

extern int		ESPA_Geraet;
extern unsigned int ESPA_TimeTick;
//extern unsigned char EspaActiv;

struct s_ESPA							// 7932 Byte Speicher
	{
		char sz_EspaId[7];  // ESPAxx Kennung das Espa Daten versorgt 5+6. Byte EspaVersion
		char ePort;					// DM210605 ESPA Port Nummer COM0 oder COM7
		char eBaudRate;			// Baudrate fuer ESPA GSM Protokoll
		char eParity;	  		// Parity, fuer ESPA GSM Protokoll
		char eDataBits;			// Datenbits,  fuer ESPA GSM Protokoll
		char eStopbits;			// StopBits fuer ESPA GSM Protokoll
		char cProtDef;			// Protokoll definition  0x80 ==>  Header senden
		char eHwPort;			  // DM210628 ESPA Port COM0  Auswahl RS232, RS485 Halb und RS485 Vollduplex
		char dummyA[2];			//

		char sz_PIN[5];     // Byte 16  4 stellige PIN fuer GSM Modem
		char dummyB[11];		//

	  short RegelAnz;			// Byte 32   Anzahl der Regeln
		char GruppenAnz;
		char PagerAnz;
//		char dummy[14];			//
		char dummy[16];			//
		struct 
			{
				char szHead[21];	
			} HeaderArr[8];				//DM160912 8 verschieden Header Texte   // 168 byte Speicher
	};

struct s_IdxArr
	{
		short IdxArr[400];
	};

struct s_Regel
	{
		unsigned char cMSGTyp; 		// Meldungsart AL, ST, AB, Ruhe
		unsigned char cMSGSysTyp; // Meldungsart SysSt, SysAb Ruhe
		unsigned char cBeepCode; 	// DM091109 Beep Code 
		char szRegel[15];	
		char szGrpStart[12];
		char szGrpEnde[12];
		char szNewText[51];
		char bGArr[11];        // 10 Pager 1 ..200 => Pager 201 .. 250 => Gruppe
	};				

struct s_Grp
	{
	  char szGruppe[15];
  	char bPArr[11];        	// 10 Pager pro Gruppe
			
	};		
	
struct s_Pager 
	{
		char szPgName[15];  // Pagername
 		char szPgNum[15];	// Pager Nummer
	};	
	
extern struct s_ESPA *ESPA;
extern struct s_IdxArr *ESPAIDX;
extern struct s_Regel Regel;
extern struct s_Grp Gruppe;
extern struct s_Pager Pager;

extern void InitPagerInterface();					// Initialisieren GSM oder ESPA Interface
extern void ProcessPagerInterface();			// Nachricht auf Pager ausgeben GSM oder ESPA
extern void InitPagerSimulation();				// COM1 ==> SysconPro Schnittstelle

//void pg_ESPA_add(unsigned char cMsgType, char* sz_Grp, char* sz_PG_MSG);	// Neue Nachricht in Warteschlange
void ESPA_Get_Master(void);
void pg_ESPA_add(unsigned char cMsgType, char* sz_Grp);	// Neue Nachricht in Warteschlange
//void pg_debug();
//void pg_ESPA_Start();							// ESPA mit 20 sec Verzögerung starten

#endif
