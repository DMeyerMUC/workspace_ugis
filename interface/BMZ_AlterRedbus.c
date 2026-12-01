/************************************************************************************
*  FILE        :BMZ_AlterRedbus.c
*  DATE        :13.05.2026
*  DESCRIPTION : Schraner alter Redbus redundant
*  CPU TYPE    :RX63
*  Created		 : Samuel Henker
*  Rev.        :1.0
*  Copyright 2025 SCHRANER GmbH
*
*	SH260624 nun separate Redbus-Adresse cRedBAdr(nicht mehr cUGISAdr): ab SysconPro 1.4.7.95!!!
*************************************************************************************/
#include "init.h"
#ifdef BMZ_AlterRedBus

#include "if_BMZ_AlterRedbus.h" //-> Standardprotokoll
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig
#include "if_BMZ_SchranerInterface.h"
#include "timer.h"

// Slave im alten Schraner RedBus SH260414
//SH260414 darf nun doch PSt 260401: aber nicht weiterer UGISBus sonst Chaos(wenn mehrere neue Ger in alten BredBus: alle diese Anpassung
//kann keine Msg in alten RedBus senden - nur FBF-Befehle!!
//UGISBus deaktivieren dass keine UGISBus-Slaves am RedBusSlave = ErklärungsChaos der Adressen
//Doku: kann keine Msg in alten RedBus senden - nur FBF-Befehle!!
//in Softwarerevision.xls anlegen: OK

#pragma section DeviceInfo	//
const unsigned char devProt[4] 	= "PRO ";
const unsigned char devFab[5] 	= "SCHR ";
const unsigned char devBMZ[5] 	= "REDB ";
const unsigned char devVer[1] 	= "b";		//Version a beruht auf Version "n" bis 240529
const uint8_t LicenceBmzBit     = 17;			//
#pragma section

com_t COM_BMZ=COM0;

void InitAlterRedbusInfo()	 					// Meldungen fuer Programmstart Initialisieren
{
	char szTemp[4];
	strcpy(szBMZTyp, "  Adr. im RedBus:");
//#if defined(BMZ_AlterRedBus)
	itoa( deviceConfig->cRedBAdr,szTemp,10);//SH260624 war: deviceConfig->cUGISAdr
/*#else gibt kein else?!
	itoa( deviceConfig->cBmzAdr,szTemp,10);
#endif */
	strcat(szBMZTyp,szTemp);
	//strcpy(szAnpassung,"????????"); raus sonst nur ? in Displayanzeige statt FW
}

void InitAlterRedbus(void)
{
	extern uint8_t InitRedBus_LedBlink;//UGISbus.c
	//Sonderoptionen
	TyUeTestUmschalt = sysconpro_config.AKabAlsTaster();// = urspruenglich RedBus: gleicher Befehl ON/OFF
	TyImmerAlsFATFBF = sysconpro_config.AlsAlternativesGeraetAusgeben();
	// ??? = sysconpro_config.AlternativesProtokoll(); reserviert: Umschaltung UGISBus/RedBus??

	//CommTxString(COM1, "\t\tInitBmz() a la RedBus");//
	m_timer_BMZrLos = SetTimer(3000, OnTimerBMZrLos);
	StoppTimer(m_timer_BMZrLos);
	InitTyRedBus();//
	InitAlterRedbusInfo();//InitBMZInfo();
	SendBMZrLos=false;
	if(sysconpro_config.UGISBusAktiv())
		optUGISBusActive = false;//RedBus anstatt UGISBus
}
void InitBMZ()
{
	nop();//InitAlterRedbus(); nur proForma
}
void InitBMZInfo()
{
	InitAlterRedbusInfo(); //nur proForma
}

void ProcessBMZ()
{
	nop();//ProcessTyRedBus(); in ProcessRedBus im UGISBus aufgerufen
}
#endif//ifdef BMZ_
