/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_Redbus.h                                          */
/*  DATE        :11.01.2017                                            */
/*  DESCRIPTION :Auswertung Redbus Protokoll                           */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:D.Meyer                                               */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2016 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/ 

#ifndef _BMZ_SCHRANERINMTERFACE_H_
#define _BMZ_SCHRANERINTERFACE_H_
#include "stdint.h"

#define RTimeout  (unsigned char) 20	// 20 Sekunden Timeout
#define LED_Stoer_RedB  LED_PDIAG4		// Stoerung BMZ		//DM????
#define DEV_ErrChBmz	(unsigned char) 0x01	// Chanel 1 Error

//SH231108 aus alten redbus.h
#define T_BMZ	 		(unsigned char) 0x30	// char 0  BMZ_RedBus ->  Geraet BMZ    //DM231005 entfernen
#define U_FAT	 		(unsigned char) 0x31
#define U_FATFBF	(unsigned char) 0x32
#define U_SM3			(unsigned char) 0x33
#define U_IO			(unsigned char) 0x34
#define U_FBFB		(unsigned char) 0x35
#define U_FMRUAT	(unsigned char) 0x36
#define U_SIT			(unsigned char) 0x37
//Alter Redbus LEDs
#define	T_EXTING							0x00	//Loeschanlage
#define	T_FIRECTRL						0x01	//BFS
#define	T_RTFIRE							0x02	//UeE ab/ausgeloest
#define	T_SOUNDER							0x03	//Akustik
#define	T_SYSTEM							0x04	//BMZ rueckstellen
#define T_OUT1								0x05
#define T_OUT2								0x06
#define T_OUT3								0x07
#define T_OUT4								0x08
#define T_OUT5								0x09
#define T_OUT6								0x0a
#define T_OUT7								0x0b
#define T_OUT8								0x0c
//Alter RedBus Zustaende
#define	T_ACTIVE							0x00
#define	T_INACTIVE						0x01
#define	T_OFF									0x02
#define	T_ON									0x03
#define	T_ALARM								0x04
#define	T_RESET								0x05
#define T_RESET_NO_TIMER			0x08
//---------------------------------------------------------- Button-State FBF (von FBF Zur BMZ
#define TR_OFF								0x00
#define TR_ON									0x01
#define TR_TEST								0x02
#define TR_RESET							0x03
#define TR_SILENCEALARMDEVICE	0x04
#define TR_SILENCEBUZZER			0x05
#define TR_ACKNOWLEDGE				0x06
#define TR_TEST_OFF						0x07//SH200916 hinzu nötig?!

typedef struct	{//wie in UGISBus.h SH241023
	uint32_t cmdTarget;			  // Device fuer die Konfigdaten
	uint8_t  cmd2Execute;		  // Kommando das im Bus ausgefuehrt werden soll
	uint8_t  cmdSub;   		    // UnterKommando
	uint8_t  idxBlock;					// Block Nummer wenn es mehrere Bloecke gibt LZ, ESPA, ...
	uint8_t  szCmdData[255];		// Daten die ueber den Bus gesendet werden
	uint8_t  szCmdDataLen;			// Daten die ueber den Bus gesendet werden
} SchranerCmd_t;

extern uint8_t m_timer_BMZrLos;//if_BMZ_SchranerInterface.c
extern uint8_t SendBMZrLos;//auch in TycoRedbus.c

//extern void InitBMZ();				// Programmstart Initialisieren
//extern void InitBMZInfo();		// Laden der BMZ Informationen nur fuer Anzeige
//extern void ProcessBMZ();			// BMZ Daten auswerten

void InitSchranerInterface(void);//= InitBMZ()
void ProcessBmzSchraner(void);//= ProcessBMZ()
//InitBMZInfo(), pragma section... -> in jew. Anpassung!
extern void OnTimerBMZrLos(void);//if_BMZ_SchranerInterface.c
#endif
