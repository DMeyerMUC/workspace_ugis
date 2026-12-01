/*****************************************************************************************************
*                                                                     
*  FILE        :BMZ_UTC_2X.c                                           
*  DATE        :05.03.2026                                            
*  DESCRIPTION :Auswertung UTC2x IHD an RS485HD                     
*  CPU TYPE    :unabhängig                                            
*  Created			:S.H.                        
*  Rev.        :1.0                                             			
*  Copyright .2026 SCHRANER GmbH
*
*  SH260109-260120 Version "a" nun in if_BMZ_IHD_ICX
******************************************************************************************************/
/*Aritech UTC 2X
 *IFAM IHD
 RS484HD 19200bps 8n1
*/
#include "init.h"
#ifdef BMZ_UTC_2X
//#include "BMZ_SchranerInterface.h"
#include "if_BMZ_IHD_ICX.h"
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig


#pragma section DeviceInfo	// auch als PAnasonic EBL512
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "UTC_ ";
	const unsigned char devBMZ[5] 	= "2X__ ";
	const unsigned char devVer[1] 	= "a";
	const uint8_t LicenceBmzBit 		= 35;			 			//  Bit in der Lizenzierung
	#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif
#pragma section


com_t COM_BMZ=COM0;

/*BMZ pollt alle ??sec
 * *Konfig BMZ: Regionale Option:VdS2540, PIB-Gerät:IFAM:JA, Erweiterte Einstellungen:GIB:Voll (Siehe IFAM-Doku??)
 *
 *nur angelegt - Noch ungetestet!!!###
 *Vorgegebener Spannungsausgang an BMZ schaltet erst Spannung nach Hochlauf BMZ
 *waehrend Hochlauf BMZ kommt viel Datenmüll!! bis BMZ eigene Schnittstelle initialisiert
 *Zeit Polling?
 *MsgUpdate?
 *alle Meldungsarten?
 *Systemmeldungen?
 *FBF auch Meldung oder nur LED-Zustand?
 *Unterscheidet nicht ob Funktion von FBF oder Menu-BMZ ausgelöst
 *BMZ kann nicht mehrere Tasten auf einmal bearbeiten!
 *FBF Löschanlage? ÜE-Funktionen?
 *Uhrzeitupdate??
 *Msg mit Uhrzeit? Format?
*/

/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * von der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())
	{
		printDbgLevelInt(DebugBmzIfInfo, "UTC 2X cBmzAdr:  ", deviceConfig->cBmzAdr, 2);//17Zeichen
		strcpy(szBMZTyp,"UTC/Aritech 2X       ");//letzten 3Zeichen frei fuer IHD/ICX
	}
	else
	{
		strcpy(szBMZTyp,"UTC 2X UGIS-Adr:");//16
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
	DetFlag |= IHD;
	InitBMZ_IHD_ICX();

	InitBMZInfo();
}


void ProcessBMZ(void)//SCI aufzeichnen
{
		ProcessBMZ_IHD_ICX();// IHD=fix=in Init passiert
}

#endif//ifdef BMZ_
