/**********************************************************************/
/*                                                                   	*/
/*  FILE        :redbus.h                                            	*/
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
/*	SH200520 ifdef BMZ_TycoProfile hinzu	                                                               	*/
/*                                                                   	*/
/**********************************************************************/      
#include "stdint.h"//uint8_t

#ifndef _REDBUS_H_
#define _REDBUS_H_

// ------------  Definitionen nur fur FAT
#define RxE			(unsigned char) 0x00
#define TxE			(unsigned char) 0x01

//#define RedBus1	(unsigned char) 0x02	// Redundantbus Schnittstelle 1
//#define RedBus2	(unsigned char) 0x03	// Redundantbus Schnittstelle 2

#define RedTimeoutF (unsigned char) 110		// 110 * 10 ms ==> ca 1100 msec Timeout

// ------------  Definitionen fuer alle

#define deviceAnzPort P1.PORT.BYTE		// Busadresse Dip JP3

//#define UgisCom1	(unsigned char) COM0	// Redundantbus Schnittstelle 2
//#define UgisCom2	(unsigned char) 0x03	// Redundantbus Schnittstelle 1
// ------------ Geraet
#define U_FAT	 		(unsigned char) 0x31
#define U_FATFBF	(unsigned char) 0x32
#define U_SM3			(unsigned char) 0x33	//auch SM4-RM / ESPA-Module
#define U_IO			(unsigned char) 0x34
#define U_FBFB		(unsigned char) 0x35	// auch FBF-C
#define U_FMRUAT	(unsigned char) 0x36	//SIT @ Bosch
#define U_SIT			(unsigned char) 0x37	//auch Webacc
#define U_FBF			(unsigned char) 0x38	//SH260508
#define U_FBA			(unsigned char) 0x39	//SH260508

// ------------ Datenart
#define T_INIT	 	(unsigned char) 0x41  // char A (not used -> bStatIni?)
#define T_RUHE	 	(unsigned char) 0x42	// char B 
#define T_ERROR	 	(unsigned char) 0x43	// char C (not used)
#define T_REQUEST (unsigned char) 0x44	// char D (not used)
#define T_DATA	 	(unsigned char) 0x45	// char E
#define T_BMT	 		(unsigned char) 0x46	// char F (not used)
#define T_ACK	 		(unsigned char) 0x47	// char G
#define T_NAK	 		(unsigned char) 0x48	// char H (not used)
#define T_HB	 		(unsigned char) 0x49	// char I
#define T_KText	 	(unsigned char) 0x50	// char E
//#define T_FBF   	(unsigned char) 0x51	// char K
#define T_FBFCMD	(unsigned char) 0x51	// char K	 // ##DM_FBF
#define T_UPDATE 	(unsigned char) 0x52	// char L
#define T_FBFSTAT	(unsigned char) 0x53	// char M  // ##DM_FBF

#define T_Master	(unsigned char) 0x20	// char blank
#define T_Slave	 	(unsigned char) 0x30	// char 0
#define b_REDA   	(unsigned char) 0x40  // DM100608 Bit fuer Kein Redundantbetrieb

//Status-Bits//SH261009 hinzu weil nicht mehr in meldungen.h
#define bStatMaster 0x10 // Bit SM3 Module wird zum Master
#define bStatInit   0x40 // Bit Anforderung von FAT an SM3 Initialisierung
#define bStatBMZ    0x80 // Bit fuer Geraet hat FATSTOERUNG (z.B. ESPA, FBF, FT...)
#define bStatBMZErr 0x01 // Bit fuer Status Geraet hat BMZ-Schnittstellenstoerung
#define bStatAL			0x02 // Bit fuer Status Alarme vorhanden
#define bStatST			0x04 // Bit fuer Status Stoerungen vorhanden
#define bStatAB			0x08 // Bit fuer Status Abschaltungen vorhanden
#define bStatBF   	0x01 // Bit fuer Status Brandfallsteuerung


#ifdef BMZ_TycoProfile		// NickP: start of additional code block SH200520 als Profile hinzu
	#define T_BackLightON 	((unsigned char) 0x80)		// NickP: bitmask to set if backlight is currently powered on
	#define T_BackLightOFF 	((unsigned char) 0x00)		// NickP: bitmask to set if backlight is currently powered off 
	#define T_MajorVersion  ((unsigned char) 0x02)		// NickP: "2" ==> 1.x major version number (previously was 0.x version number)
#endif						// NickP: end of additional code block


#define DEV_OK			(unsigned char) 0x00	// Status der Schnittstelle
#define DEV_ErrCh1	(unsigned char) 0x01	// Chanel 1 Error
#define DEV_ErrCh2	(unsigned char) 0x02	// Chanel 2 Error
#define DEV_COM_Err	(unsigned char) 0x04	// Both Chanel Error
#define DEV_Error		(unsigned char) 0x10	// Unit is on Error

#define RedTimeout  (unsigned char) 30		// 30 Sekunden Timeout - nachdem es FBI/SM3 erkannt hat(20sec)###

//#define MaxDevice   (unsigned char) 0x0F	// Maximal 16 Geräte
#define MaxDevice   (unsigned char) 0x21	// Maximal 32 Geräte + 1 leer
#define NoDevice    (unsigned char) 0xFF	// Kein Geraet


/*
//externe Variablen/Funktionen
extern uint8_t m_timer_BMZrLos;//if_BMZ_SchranerInterface.c
extern void OnTimerBMZrLos(void);//if_BMZ_SchranerInterface.c
*/
extern void InitTyRedBus(void);
extern void ProcessTyRedBus(void);				// Hauptroutine
extern uint8_t TyUeTestUmschalt;// sysconpro_config.AKabAlsTaster();// 1 = urspruenglich RedBus: gleicher Befehl fuer ON/OFF
extern uint8_t TyImmerAlsFATFBF;//sysconpro_config.AlsAlternativesGeraetAusgeben();
// ??? = sysconpro_config.AlternativesProtokoll(); reserviert: Umschaltung UGISBus/RedBus??

#endif

