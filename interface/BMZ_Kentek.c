/************************************************************************************
*  FILE        :BMZ_Kentek.c
*  DATE        :10.12.2025
*  DESCRIPTION : SchranerInterface
*  CPU TYPE    :RX63
*  Created		 : Samuel Henker
*  Rev.        :1.0
*  Copyright 2025 SCHRANER GmbH
*  SH260123 SchranerInterface unter eigenem Namen
*************************************************************************************/

#include "init.h"
#ifdef BMZ_Kentec

#include "if_BMZ_SchranerInterface.h" //-> Standardprotokoll
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig

#pragma section DeviceInfo	// KENT_TAKT_FAT6_01cxx
	const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="KENT ";		// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="TAKT ";		// 9..13  ID Zentrale
	const unsigned char devVer[1]  ="a";			  // 14..15 ID Interface Version
	const uint8_t LicenceBmzBit = 35;			 			// 15     Bit in der Lizenzierung
	#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif
#pragma section

com_t COM_BMZ=COM0;

//Prototypen
extern void InitSchranerInterface(void); //BMZ_SchranerInterface.c
extern void ProcessBmzSchraner(void); //BMZ_SchranerInterface.c
//extern void InitBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c
//extern void ProcessBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c


/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * vo der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{//               "                    "
		strcpy(szBMZTyp,"Kentek Taktis       ");
	}
	else
	{//               "                 "//18Zeichen +2Zeichen Adr.
		strcpy(szBMZTyp,"Kentek UGIS-Adr:");
		itoa( deviceConfig->cUGISAdr,szTemp,10);         
		strcat(szBMZTyp,szTemp);                        
	}
}

/****************InitBMZ***************************
 * Initialisierung-Routine der CTec-Zentrale
**************************************************/
void InitBMZ(void)
{
	FBFAktiv = 1;

	//nur SchranerInterface
	InitCom(COM_BMZ,br9600,paNone,db8,sb1);  			// Schnittstelle initialisieren
	InitSchranerInterface(); //-> BMZ_SchranerInterface.c
	InitBMZInfo();
}

void ProcessBMZ(void)//SCI aufzeichnen
{
	//SchranerInterface
	ProcessBmzSchraner(); //-> BMZ_SchranerInterface.c
}

#endif//ifdef BMZ_
