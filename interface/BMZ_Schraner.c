/************************************************************************************
*  FILE        :BMZ_Schraner.c
*  DATE        :10.12.2025
*  DESCRIPTION : SchranerInterface
*  CPU TYPE    :RX63
*  Created		 : Samuel Henker
*  Rev.        :1.0
*  Copyright 2025 SCHRANER GmbH
*  SH260123 SchranerInterface unter eigenem Namen
*  SH260428 Wenn SM4 ohne FT = ESPA-Modul (BU_ESPA.c geloescht - obsolete)
*************************************************************************************/
//SchranerInterface unter "eigenem" Namen - als Brandmelde und Brandwarn(AkAb als AkStumm)
//??? als "alternatives Protokoll" TycoRedBus - nee: soll nicht offiziell! Wenn einer Tyco-FW imit anderen BMZ nutzt = selber Schuld!
#include "init.h"
#if defined(BMZ_Schraner) || defined(BWZ_Schraner) || defined(BMZ_UGIS)

#include "if_BMZ_SchranerInterface.h" //-> Standardprotokoll
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig


#pragma section DeviceInfo	// KENT_TAKT_FAT6_01cxx
		const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
		const unsigned char devFab[5]  ="SCHR ";		// 4..8   ID Hersteller
	#if defined(BMZ_Schraner)//SchranerInterface als Brandmeldezentale
		const unsigned char devBMZ[5]  ="SBMZ ";		// 9..13  ID Zentrale
	#elif defined(BWZ_Schraner)//SchranerInterface als Brandwarnzentrale(Teletek iRIS)
		const unsigned char devBMZ[5]  ="SBWZ ";		// 9..13  ID Zentrale
	#elif defined(BMZ_UGIS) || defined(BMZ_UGIS)//allgemein: Slave im UGISBus(leere Anpassung)
			//ESPA nun als separates Modul SH260521
			const unsigned char devBMZ[5] = "UGIS ";
	#else //#ifdef BWZ_Schraner = Brandwarn(Teletek iRIS)
		#error "die Zentrale gibts nicht"
	#endif
		const unsigned char devVer[1]  ="a";			  // 14..15 ID Interface Version
	#ifdef BMZ_UGIS
		const uint8_t LicenceBmzBit = 9;
	#elif defined(BMZ_Schraner)
		const uint8_t LicenceBmzBit = 19;
	#else
		const uint8_t LicenceBmzBit = 35;	//welches Lizenzbit?? auch SchranerInterface? (SBMZ, SBWZ separat?)
		#if BS_Version>5
			#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
		#endif
	#endif
#pragma section    



com_t COM_BMZ=COM0;

//Prototypen
#ifndef BMZ_UGIS
extern void InitSchranerInterface(void); //BMZ_SchranerInterface.c
extern void ProcessBmzSchraner(void); //BMZ_SchranerInterface.c
//extern void InitBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c
//extern void ProcessBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c
#endif


/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * vo der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
#if defined(BMZ_Schraner) || defined(BWZ_Schraner)//SchranerInterface als Brandwarnzentrale oder Brandmeldezentrale
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{//               "                  "
		strcpy(szBMZTyp,"SchranerIterf.Ad: ");
		itoa( deviceConfig->cBmzAdr,szTemp,10);//BMZ-Adr
		strcat(szBMZTyp,szTemp);
	}
	else
	{//               "                 "//18Zeichen +2Zeichen Adr.
		strcpy(szBMZTyp,"Schraner UGIS-Ad: ");
		itoa( deviceConfig->cUGISAdr,szTemp,10);  //UGISBus-Adr
		strcat(szBMZTyp,szTemp);                        
	}
#else//BMZ_UGIS
	//strcpy(szBMZTyp, "Schraner - UGIS-Intf");
#if !defined(deviceFBF_C) && !defined(deviceSIT_FT) && !defined(deviceSIT_WA) && !defined(deviceFAT_FT) && !defined(deviceFBT_FT) && !defined(deviceFBA_FT) && !defined(deviceFBF_FT) && !defined(deviceBWBT_FT)//SH260428 wenn nur SM4RM: = ESPA-Modul
	strcpy(szBMZTyp,"Schraner-ESPA Ad:");//ESPA-Modul
#else
	strcpy(szBMZTyp,"Schraner UGIS-Ad:");
#endif
	itoa( deviceConfig->cUGISAdr,szTemp,10);//UGISBus-Adr
	strcat(szBMZTyp,szTemp);
#endif
}

/****************InitBMZ***************************
 * Initialisierung-Routine der CTec-Zentrale
**************************************************/
void InitBMZ(void)
{
#if defined(BMZ_Schraner) || defined(BWZ_Schraner)//SchranerInterface als Brandwarnzentrale oder Brandmeldezentrale
	FBFAktiv = 1;
	InitCom(COM_BMZ,br9600,paNone,db8,sb1);  			// Schnittstelle initialisieren
	InitSchranerInterface(); //-> BMZ_SchranerInterface.c
//else BMZ_UGIS = leere Anpassung
#endif
	//BMZ-Schnittstelle immer deaktivieren: Lizenz sonstpassiert nix: leere Anpassung
	InitBMZInfo();
}

void ProcessBMZ(void)//SCI aufzeichnen
{
#if defined(BMZ_Schraner) || defined(BWZ_Schraner)//SchranerInterface als Brandwarnzentrale oder Brandmeldezentrale
	ProcessBmzSchraner(); //-> BMZ_SchranerInterface.c
#else//BMZ_UGIS = leere Anpassung
	return;//leere Anpassung
#endif
}


#endif//ifdef BMZ_
