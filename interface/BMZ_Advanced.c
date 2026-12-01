/************************************************************************************
*  FILE        :BMZ_Hertek.c*
*  DATE        :10.12.2025
*  DESCRIPTION : Hertek: IFAM-IHD oder Schraner-Redbus-Protokoll
*  CPU TYPE    :RX63
*  Created		 : Samuel Henker
*  Rev.        :1.0
*  Copyright 2025 SCHRANER GmbH
*  SH251210 Ver."a" erste Variante -> BMZ_IHD_ICX oder BMZ_SchranerInterface.c
*  SH251222-260120 Version e = Schraner Version "d" + IFAM Version "a"
*************************************************************************************/

#include "init.h"
#ifdef BMZ_Advanced
#include "if_BMZ_SchranerInterface.h" //-> Standardprotokoll
#include "if_BMZ_IHD_ICX.h" 					//-> Alternatives Protokoll
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig

com_t COM_BMZ=COM0;

#pragma section DeviceInfo									// 16 Byte Protokoll Informationen
const unsigned char devProt[4] ="PRO ";	  		// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="HERT ";			// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="PENT ";			// 9..13  ID Zentrale
const unsigned char devVer[1]  ="e";			  	// 14		  ID Interface Version
const uint8_t LicenceBmzBit    = 15;		 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

//Prototypen
extern void InitSchranerInterface(void); //BMZ_SchranerInterface.c
extern void ProcessBmzSchraner(void); //BMZ_SchranerInterface.c
extern void InitBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c
extern void ProcessBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c

/*Hertek Penta seit 2025(?) IFAM IHD und SchranerInterface
 *
 * IHD: *Taste "AkustikAb" als Taster -> muss 2x gedrueckt werden
 * 			*CRC16immer falsch weil "ETX" vor Checksum fehlt
 * 			-> nur SchranerInterface zu nutzen!
 *
 */


//-----------------------------------------------------------------------------------------------------
/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * vo der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{
		if(sysconpro_config.AlternativesProtokoll()){
			strcpy(szBMZTyp,"Hertek Protokoll    ");//letzten 3Zeichen fuer IHD/ICX
			//CommTxString(COM1, "\r\rHertek IHD-Protokoll\r\r");//
		}
		else{
			strcpy(szBMZTyp,"Hertek SchranerIntrf");
			//CommTxString(COM1, "\r\rHertek Schraner-Protokoll\r\r");//
		}
	}
	else
	{
		strcpy(szBMZTyp,"Hertek UGIS-Adr:");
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

	if(sysconpro_config.AlternativesProtokoll())//IFAM IHD
	{
		InitCom(COM_BMZ,br19200,paNone,db8,sb1);  			// Schnittstelle initialisieren
		//DetFlag = FIRSTSTART | PROT_UNKNOWN;//FirstStart, IHD oder ICX unsicher -> automatische Erkennung
		DetFlag = FIRSTSTART ;//| IHD;					//nur IHD mit FirstStart = Versionsauskunft als erste Pollantwort
		DetFlag |= IHD;
		//DetFlag &= ~PROT_UNKNOWN;//nicht unbekannt
		InitBMZ_IHD_ICX();//BMZ_IHD_ICX.c (ehem. DC3500)
	}
	else//SchranerInterface
	{
		InitCom(COM_BMZ,br9600,paNone,db8,sb1);  			// Schnittstelle initialisieren
		InitSchranerInterface(); //-> BMZ_SchranerInterface.c
	}
	InitBMZInfo();
}


void ProcessBMZ(void)//SCI aufzeichnen
{
	if(sysconpro_config.AlternativesProtokoll())//IFAM IHD
	{
		ProcessBMZ_IHD_ICX();// (ehem. DC3500) IHD=fix=in Init passiert
	}
	else//SchranerInterface
	{
		ProcessBmzSchraner(); //-> BMZ_SchranerInterface.c
	}
}


#endif//ifdef BMZ_
