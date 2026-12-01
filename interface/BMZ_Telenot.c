/*****************************************************************************************************
*                                                                     
*  FILE        :Panasonic.c                                           
*  DATE        :26.04.2011                                            
*  DESCRIPTION :Auswertung Panasonic EBL512 RS485                     
*  CPU TYPE    :unabhängig                                            
*  Created			:S.H. in Anlehnung Hertek                             
*  Rev.        :1.0                                             			
*  Copyright Sept.2014 SCHRANER GmbH
*
*  SH241011 Erstanpassung SM4 auf Basis SM3: 240112 Version"i"
*  SH241014 Zeitsync Uhrzeit, TAL separiert+Text hinzu
*  SH260109-260120 Version "b" nun in if_BMZ_IHD_ICX
******************************************************************************************************/
/*Hifier 4000
 *Eigentlich sollte IHD und ICX
 * "deutsches FAT" = IHD = sehr verbastelt: nicht zu empfehlen!
 * "IFAM4000" = HD = empfehlenswert!
 * (sind beide IHD?! Konnte an FW 3.9.0beta kein ICX aufzeichnen
*/
#include "init.h"
#ifdef BMZ_Telenot
//#include "BMZ_SchranerInterface.h"
#include "if_BMZ_IHD_ICX.h"
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig


#pragma section DeviceInfo	// auch als PAnasonic EBL512
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "TELN ";
	const unsigned char devBMZ[5] 	= "HI40 ";
	const unsigned char devVer[1] 	= "b";
	const uint8_t LicenceBmzBit 		= 35;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif
#pragma section

#ifndef  BMZ_Telenot
	#error "ERROR falsche BMZ in init.h"	//SH230202 Fehler beim compilieren erzeugen
#endif

com_t COM_BMZ=COM0;

//BMZ pollt alle 35sec wenn keine Verbindung
//in Betrieb: Polling alle 1sec
//"deutsches FAT" = IHD = verbastelt  (Akustik ab als Taster!!) ok
//"IFAM4000"			= IHD = empfehlenswert! (AkustikAb normal als Raster)


/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * von der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{
		printDbgLevelInt(DebugBmzIfInfo, "BMZ3001 cBmzAdr  ", deviceConfig->cBmzAdr, 2);
		strcpy(szBMZTyp,"Telenot Hi4000      ");//letzten 3Zeichen frei fuer IHD/ICX
	}
	else
	{
		strcpy(szBMZTyp,"Hifire UGIS-Adr:");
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
	InitCom(COM_BMZ,br19200,paNone,db8,sb1);
	//DetFlag = FIRSTSTART | IHD;	//nur IHD
	DetFlag = FIRSTSTART ;//|PROT_UNKNOWN;//FirstStart, IHD oder ICX unsicher -> automatische Erkennung(eigentlich ICX)
	DetFlag |= PROT_UNKNOWN;
	InitBMZ_IHD_ICX();

	InitBMZInfo();
}


void ProcessBMZ(void)//SCI aufzeichnen
{
		ProcessBMZ_IHD_ICX();// (ehem. DC3500) IHD=fix=in Init passiert
}

#endif//ifdef BMZ_
