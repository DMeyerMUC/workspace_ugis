/***********************************************************************/
/*                                                                     */
/*  FILE        : memory.c           	                               	 */
/*  DATE        : 19.09.2022                                           */
/*  DESCRIPTION : Pruefen des Flash Speichers auf konsistenz           */
/*  CPU TYPE    : RX63N 1 MB  Flash Speicher                           */
/*  Created			: D.Meyer                                              */
/*  Rev.        : 1.2                                            	     */
/*  Copyright 2022 SCHRANER GmbH                                       */
/*                                                                     */
/*                                                                     */
/*                                                                     */
/***********************************************************************/ 

/* Speichernutzung   siehe Speicher_ROM_256.xlsx
 * 00F0 0000  --  00F3 FFFF  256 KByte Speicher Programm
 * 00F4 0000  --  00FB 7FFF  480 KByte Speicher Texte
 * 00FB 8000  --  00FF 7FFF  256 KByte Zwischenspeicher fuer Firmware Update
 * 00FF 8000  --  00FF DFFF   24 KByte unbenutzt
 * 00FF E000  --  00FF FFFF    8 KByte Interrupt Tabellen
 *
 * Schreib und Leseadressen sind nicht identisch
 * Lesen immer mit fuehrendem FF
 * Block 0 	schreiben 	00FF F000
 * Block 0 	lesen			  FFFF F000
 *
 */

//------ Includes   -----------------------------------------------------------
//#include <stdio.h>
//#include <stdlib.h>
#include <string.h>

// shared
#include "seriell.h"      
#include "utils.h"
#include "checksum.h"
#include "meldungen.h"
#include "syscon.h"			// SysEvent2Flash
#include "strings.h"

//------ Variable   -----------------------------------------------------------

uint32_t iMaxMem = 0xFFFFFFFF;								// 1024 KByte   Groeße des Flashspeichers
uint32_t PtrMem  = 0xFFF00000; 	// Zeiger auf Speicher Platz Start
//unsigned char *PtrMem = (unsigned char *)(0xFFF00000); 	// Zeiger auf Speicher Platz Start
unsigned char checksum;												// aktuelle Checksumme
unsigned char checksumvgl;										// Vergleichs Checksumme
uint8_t csErrOut = false;

//------ Proceduren -----------------------------------------------------------

// buf[i] = *((uint8_t *)(firm1 + i));


void InitMemCheck()		// Vergleichs Checksumme bilden
{
	uint8_t myValue;
	PtrMem  = 0xFFF00000;		// Start Adresse 00F0 0000   ==> beim Lesen FFF0 0000
	checksumvgl = 0;

	printDbgLevel(DebugError, "§ DBG7459 InitMemCheck ","Start");
	while (PtrMem < iMaxMem) {
		myValue = *((uint8_t *)(PtrMem));
		checksumvgl = checksumvgl ^ myValue;
//		checksumvgl = checksumvgl ^ *PtrMem++;
//		if (PtrMem == 0xFFF2FF00) { printDbgHex("§ MemVal 1 ",myValue); } //0002FF00H ==> PRO ==> Speicher fuer Firmware Name
//		if (PtrMem == 0xFFF2FF01) { printDbgHex("§ MemVal 2 ",myValue); }
//		if (PtrMem == 0xFFF2FF02) { printDbgHex("§ MemVal 3 ",myValue); }
		PtrMem++;
	}

	printDbgLevelHex(DebugError, "§ DBG7460 InitMemCheck SOLL CS  ",checksumvgl);
	PtrMem  = 0xFFF00000;		// Start Adresse 00F0 0000   ==> beim Lesen FFF0 0000
	checksum = 0;
}

void ProcessMemCheck()		// Speicher pruefen
{
	uint8_t myValue;
	struct MELDUNG MsgStoer;

	if ((long) PtrMem < iMaxMem)
	{
//		checksum = checksum ^ *PtrMem++;
		myValue = *((uint8_t *)(PtrMem));
		PtrMem++;
		checksum = checksum ^ myValue;
	}
	else
	{
//		printDbgHex("§ DBG7462 SOLL CS  ",checksumvgl);
//		printDbgHex("§ DBG7464 IST  CS  ",checksum);
 		if( (checksum != checksumvgl) && (flashAction == actNothing) )//SH251013 nicht bei FW-Update erzeugen
		{
 			printDbgLevel(DebugError, "§ ERR002 Checksumme Memory  ","************");
 			if (csErrOut == false)
 			{
 				csErrOut = true;
 				InitMsg(&MsgStoer);
 				strcpy(MsgStoer.szGruppe,(char *)s_gruppe_stoerung_flash);
 				strcpy(MsgStoer.szMelder, (char *)s_melder_000);
 				MsgStoer.cModus = SET_FATSTOERUNG;
 				strcpy(MsgStoer.szText1,get_s_stoerung(LEN_21, enFATSTOERUNG));
 				strcpy(MsgStoer.szText2, (char *)s_flash_speicher[currentLanguage]);
 				fb20(MsgStoer.szText2);
 				MsgAdd(MsgStoer, sSrcDevice);

 				SysEvent2Flash("ERR002 Checksumme Memory");
 			}
		}
 		else
		{
/* 			if (csErrOut == true) => loeschen: HW-RESET
 			{
 				InitMsg(&MsgStoer);
 				strcpy(MsgStoer.szGruppe,"000000SFLAS");
 				strcpy(MsgStoer.szMelder,"000");
 				MsgStoer.cModus = RESET_FATSTOERUNG;
 				strcpy(MsgStoer.szText1,"           STÖRUNG");
 				strcpy(MsgStoer.szText2,"FLASH Speicher");
 				fb20(MsgStoer.szText2);
 				MsgDelete(MsgStoer, sSrcDevice);

 				SysEvent2Flash("INF001 Checksumme Memory OK");
 			}
			csErrOut = false;
*/
		}
 		checksum = 0;
 		PtrMem = 0xFFF00000;		// Start Adresse 00F0 0000   ==> beim Lesen FFF0 0000
	}
}
