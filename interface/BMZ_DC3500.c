/************************************************************************************
*  FILE        :BMZ_DC3500.c
*  DATE        :10.12.2025
*  DESCRIPTION : IFAM-IHD oder ICX Protokoll
*  CPU TYPE    :RX63
*  Created		 : Samuel Henker
*  Rev.        :1.0
*  Copyright 2025 SCHRANER GmbH
*  SH251210-260120 Ver."a" erste Variante aber nun eigentliche Kommunikation in IFAM_IHD_ICX.c(ehem. DC3500.c
*************************************************************************************/
#include "init.h"
#ifdef BMZ_DC3500
//#include "BMZ_SchranerInterface.h"
#include "if_BMZ_IHD_ICX.h"
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig


#pragma section DeviceInfo									// 16 Byte Protokoll Informationen
const unsigned char devProt[4] ="PRO ";	  		// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="DETE ";			// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="DC35 ";			// 9..13  ID Zentrale
const unsigned char devVer[1]  ="b";			  	// 14		  ID Interface Version
//const unsigned char devVer[1]  ="z";//SH260129 test Uhrsync? viele CommTx in if_BMZ_IHD_ICX.c
const uint8_t LicenceBmzBit    = 7;		 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

com_t COM_BMZ=COM0;

//BMZ pollt alle 35sec wenn keine Verbindung
//in Betrieb: Polling alle 1sec
//Bei Start: abwechseld Poll IHD und ICX - dazwischen Pause -> kann bis zu 2min dauern bis sich "gefunden" haben
//Pollt im Betrieb alle 30sec auch andere Adressen(2-5) durch(alle 2-5sec nächste Adr)
//Pollt am Anfang auch IHD aber wenn Antwort in IHD: laeuft nicht los => nur ICX (alte FW bis ?? war nur IHD = abwaertskompatibel zu alte BMZ-FW)
//SummerAb kommt nicht von BMZ und BMZ ignoriert Befehl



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
		strcpy(szBMZTyp,"Detectomat DC3500   ");//letzten 3Zeichen frei fuer IHD/ICX
	}
	else
	{
		strcpy(szBMZTyp,"DC3500 UGIS-Adr:");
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
	InitCom(COM_BMZ, br57600, paNone, db8, sb1);
	DetFlag = FIRSTSTART ;//| PROT_UNKNOWN;//FirstStart, IHD oder ICX unsicher -> automatische Erkennung(eigentlich ICX ab Ver. 2.1??)
	DetFlag |= PROT_UNKNOWN;
	InitBMZ_IHD_ICX();

	InitBMZInfo();
}


void ProcessBMZ(void)//SCI aufzeichnen
{
		ProcessBMZ_IHD_ICX();// (ehem. DC3500) IHD=fix=in Init passiert
}

#endif//ifdef BMZ_
