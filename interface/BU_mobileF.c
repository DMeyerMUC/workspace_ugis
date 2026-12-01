/*************************************************************************/
/*                                                                       */
/*  FILE        : BU_mobileF.c  mit LTE                	                 */
/*  DATE        : 20.06.2011                                             */
/*  DESCRIPTION : SM3 mobileF Koppelung ueber COM0      				         */
/*                a) Koppelung ueber WUT COM server 58631                */
/*                b) Koppelung ueber GSM modul CT63 Terminal             */
/*  CPU TYPE    : H8S/2378F                                              */
/*  Created		 	: D.Meyer                                                */
/*  Rev.        : 3.0 SH                                           			 */
/*                                                                       */
/*  Copyright 2011 SCHRANER GmbH                                         */
/*                                                                       */
/*	                                                                     */
/*************************************************************************/

#include "string.h"
#include "init.h"
#include "BU_mobileF.h"

#pragma section DeviceInfo
// 16 Byte Protokoll Informationen
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="SCHR ";		// 4..8   ID Hersteller  Schraner
const unsigned char devBMZ[5]  ="MOBI ";		// 9..13  ID Zentrale    mobileF
const unsigned char devVer[1]  ="a";			  // 14..15 ID Interface Version
#pragma section

void InitBMZ()				// Programmstart Initialisieren
{
}

void InitBMZInfo()	   // Laden der Informationen nur fuer Anzeige
{
	strcpy(szBMZTyp,"mobileF Interface   ");
	mobileFInterface = t_IfYes;
}

void ProcessBMZ() 			//
{
}
