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
//Teletek iRIS/Simpo: vorerst als BWA ueber Sonax verkauft (haben Ambitionen als BMA einzufuehren...) -> Akustik nur Taster als stumm schalten

//Teletek MAG hat keine FAT-Schnittstelle
/*Teletek Simpo als Hertek Expera:
 *Lt. Teletek Zusammenarbeit mit Hertek beendet = Zentrale hat uralten FW-Stand - gibts nicht mehr.
 *viele Fehler in Anpassung durch Teletek:(teilweise 240405 eleminiert)
 *nicht automatisch Gr/Mel in Text1: behoben
 *Umlaute falsch umgesetzt(Steuerzeichen!!) Datagrammabbrüche: behoben
 *FBF-Tasten: LEDs werden angesteuert aber keine Ms: behoben
 *Abschaltungen ueber Menu der BMZ: Msg erzeugt aber keine LEDs FBF: behoben
 *Taste "Akustik ab" nicht präventiv - nur aktive Sounder stumm bis next AL: hier nicht behebbar
 *stumm geschaltete Sounder (von BMZ) von FBF wieder reaktivierbar: hier nicht behebbar
 *Verriegelung wenn beide abgeschaltet und einer zuschaltet: LED am FBF geht kurz aus und wieder an
 *Bei Voralarm Handmelder 1/5: kommt als Alarm aber in next HB ist Bit fuer Alarme=0 -> sofort geloescht
 *Gruppenabschaltungen: MGR=SZONE; Modus=SYSTEMABSCHALTUNG;  sofern verfuegbar mit Gruppentext aber keine Gruppennummer -> an FAT nur "   ABSCHALTUNG"
 *LED "BMZr" wird von BMZ nie ausgeschaltet -> schalte in 15min aus wenn statusbit=0

==> BWA->gibt nurr "BF": LED Betrieb, BMZr und in Taste Akustik: gehtnurz an wenn stumm geschaltet; Tasten: BMZr, Akustik stumm
*/
#include "init.h"
#ifdef BMZ_Teletek


#include "if_BMZ_SchranerInterface.h" //-> Standardprotokoll
#include "utils.h"//syscon_config
#include "moduldata.h"//FBFAktiv
#include "syscon.h"//deviceConfig


#pragma section DeviceInfo	// bisher: TELT_IRIS_FAT6
	const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="TELT ";		// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="IRIS ";		// 9..13  ID Zentrale
	const unsigned char devVer[1]  ="a";			  // 14..15 ID Interface Version
	const uint8_t LicenceBmzBit = 12;			 			// 15     Bit in der Lizenzierung
	#pragma section 

#if !defined(BMZ_Teletek)
	#error "ERROR falsche BMZ in init.h"	                // SH230202 Fehler beim compilieren erzeugen
#endif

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
		strcpy(szBMZTyp,"Teletek iRIS4       ");
	}
	else
	{//               "                 "//18Zeichen +2Zeichen Adr.
		strcpy(szBMZTyp,"Teletek UGIS-Adr:");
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

	//SchranerInterface
	{
		InitCom(COM_BMZ,br9600,paNone,db8,sb1);  			// Schnittstelle initialisieren
		InitSchranerInterface(); //-> BMZ_SchranerInterface.c
	}
	InitBMZInfo();
}

void ProcessBMZ(void)//SCI aufzeichnen
{
	//SchranerInterface
	ProcessBmzSchraner(); //-> BMZ_SchranerInterface.c
}

#endif//ifdef BMZ_
