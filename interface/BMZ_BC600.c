/**********************************************************************
*                                                                     *
*  FILE        :BMZ_BC600.c                                           *
*  DATE        :20.11.2024                                            *
*  DESCRIPTION :Auswertung LST BC600										              *
*  CPU TYPE    :RX63N                                                 *
*  Created			:S.H.                                                 *
*  Rev.        :a (beruht auf SM3 Vers."f" <Nov2024                   *
*  Copyright 2024 SCHRANER GmbH                                       *
*                                                                     *
* SH241120 Erstanpassung (übernommen von SM3 Vers. 9f)                *
* SH261028 Anzeige "neuer Standard" Text immer nur Zeile2-3           *
*                                                                     *
***********************************************************************/
//alle Meldungen löschen bei BMZrueck OK? auch Störungen/Abschaltungen?
//kommt aktuelle Uhrzeit?? -> uhr stellen
//Derzeit nur SIT/FAT/Webacc - FBF-Befehle parallel = benoetigen noch IO-Karte am SM4 TODO
#include "init.h"
#ifdef  BMZ_BC600

#include "BMZ_BC600.h"
#include <string.h>
#include <stdio.h>
#include "stdlib.h"//atoi()
#include "timer.h"
#include "seriell.h"
#include "utils.h"
#include "anzeige.h"
#include "frontend.h"
#include "moduldata.h"
#include "flashprog.h"
#include "BMZ_Interface.h"		// MS220421
#include "meldungen.h"//sSrcBmz
#include "timeUTC.h"
#include "rtc.h"
#include "UGISbus.h"
#include "strings.h"
#include "meldungen.h"
#include "control.h"//ADD, DEL, ALARM... einzeln
//-----------------------------------------------------------------------
com_t COM_BMZ;
unsigned char m_Timer_BMZ;	
uint16_t BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
uint16_t HB_TimeTick;	  	// Timer fuer die Alive Meldung
uint16_t TimeOutTick;			// Timer fuer Leitungsstoerung
unsigned char HB_send;				// true ==> Heartbeat senden
unsigned char m_Timer_BMZ;
unsigned char m_Timer_Dr;
//-----------------------------------------------------------------------
uint16_t m_nCountTelegramm;
uint16_t m_nCoutText;
char m_szTelegramm[MAX_BUF];//1024 Zeichen (bisher max. 3x81Zeichen)
//char m_szTextBuffer[120];
char szGruppenText[40];
char szMelderText[40];
unsigned char stx=0;
char szBmzTime[17] = "01.01.1970 00:00";
//-----------------------------------------------------------------------
struct MELDUNG MepMsg;		

#ifdef SMARTRYX_IO
	#pragma section DeviceInfo	// Esser FFlex
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "LST_ ";
	const unsigned char devBMZ[5] 	= "BCIO ";
	const unsigned char devVer[1] 	= "a";
	const uint8_t LicenceBmzBit		  = 13;			 	// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#pragma section
#else
	#pragma section DeviceInfo	// Esser FFlex
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "LST_ ";
	const unsigned char devBMZ[5] 	= "BC60 ";
	const unsigned char devVer[1] 	= "a";			//SH240926 beruht auf Vers. "l" im SM3
	const uint8_t LicenceBmzBit		  = 13;			 	// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#pragma section
#endif
//const unsigned char IdVer[3] ="e";			// MautnerMarkhof siehe mobileF.c: SH200622
//const unsigned char IdVer[3] ="y";			// Elektro-Voigt Sonderfirmware Sägewerke TAL als AL: siehe ProcessTAL()

//Prototypen
void InitBMZInfo(void);	 	 // Meldungen fuer Programmstart Initialisieren
void InitBMZ(void);												// Programmstart Initialisieren
void ProcessBMZ(void); //Empfang inkl. Umlaute
//void OnTimerBMZ(void);	//Leitungsstoerung 25sec - SCI nicht ueberwacht!!
void FbfTasten2BMZ(void);//FBF-Tasten z.Zt nur Summer ab - andere ueber KM-Modul
void ProcessMeldung(void);
/*
void ProcessFeueralarm(void);
void ProcessTAL(void);//SH221017
void ProcessTAL_Reset(void);//SH221017
void ProcessRevisionalarm(void);
void ProcessRevisionalarm_Reset(void);
void ProcessStoerung(void);
void ProcessStoerungReset(void);
void ProcessStoerungReset(void);
void ProcessAbschaltung_AB(void);
void ProcessAbschaltung_ZU(void);
void ProcessStoerungLoop(void);
void ProcessStoerungLoopReset(void);
void ProcessEnergiestoerung_Bat_Set(void);
void ProcessEnergiestoerung_Bat_Reset(void);
void ProcessEnergiestoerung_Net_Set(void);
void ProcessEnergiestoerung_Net_Reset(void);
void ProcessEnergiestoerung_Erde_Set(void);
void ProcessEnergiestoerung_Erde_Reset(void);
void ProcessStoerungUE(void);
void ProcessUEE_AB(void);
void ProcessUEE_ZU(void);
void ProcessAkustik_AB(void);
void ProcessAkustik_ZU(void);
void ProcessBrandfall_AB(void);
void ProcessBrandfall_ZU(void);
*/
void ProcessSystemmeldung(void);//Gr/Mel Text2
void GetMgMd(void);//Gr[28-32]/Mel[34-36]
void ReadUhrZeit(void);
void GetTextBC600(void);//Mastertext und Slavetext
void ReplaceUmlautBC600(char *pCharOut,char *pCharIn, uint8_t Count);//Umlaute BMZ-> ANSI

//-----------------------------------------------------------------------
void InitBMZInfo(void)	 	 // Meldungen fuer Programmstart Initialisieren
{
//----------------"                    "	
	strcpy(szBMZTyp,"MEP/LST BC600       ");
	//strcpy(szAnpassung,"????????");
}
void InitBMZ(void)												// Programmstart Initialisieren
{
	//int i;
	
	BMZ_TimeTick = 0;
	HB_TimeTick = 0;
	TimeOutTick = 0;
	m_Timer_Dr = 0;
	COM_BMZ = COM0;
// m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 				// Timer alle sec
	InitCom(COM_BMZ,br9600,paNone,db8,sb1);							// geändert 08.12.2009 #CHK  4800

	stx=0;
	m_nCountTelegramm = 0;
	m_nCoutText = 0;
	
	InitMsg(&MepMsg);	
	InitBMZInfo();
}
//-----------------------------------------------------------------------
void ProcessBMZ(void) //Empfang inkl. Umlaute
{   
	char c;
	//uint16_t i;

	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle , &(uint8_t)c , 1))
	{
		if(stx)
		{
			//CommTxChar(COM1, c);//
			m_szTelegramm[m_nCountTelegramm++]=c;
			if(m_szTelegramm[m_nCountTelegramm-2]=='\n')//Zeilenende1 ...\n (2.Zeile = Text)
				if(m_szTelegramm[m_nCountTelegramm-1]=='\n')//Datagrammende ...2x'\n'
				{
					 //CommTxString(COM1, "#Ende2");//
					 ProcessMeldung();
					 stx=0;
					 m_nCountTelegramm=0;
					 m_nCoutText=0;
				}
		}
		if(c == 0x0f)//Anfang Datagramm 0x0F...
		{
			//CommTxString(COM1, "\t\tDatagramm:");//
			memset(m_szTelegramm,0,sizeof(m_szTelegramm));//SH241121
			m_nCountTelegramm = 0;
			stx=1;
		}
	}
	FbfTasten2BMZ();//z.zT nur Summerab auswerten: Tasten ueber KM-Modul
}
/* Schnittstelle nicht ueberwacht
//-----------------------------------------------------------------------
void OnTimerBMZ(void)																// Timer jede Sekunde -> Leitungsstoerung 25sec
{ 
	BMZ_TimeTick++;
	if (TimeOutTick < 25)															// Leitungsstoerung
			TimeOutTick++;
	
	if (TimeOutTick > 20)															// Leitungsstoerung
		LeitungsstoerungOn();
	else
		LeitungsstoerungOff();		
} 
*/
//-----------------------------------------------------------------------
void FbfTasten2BMZ(void)
{
	uint8_t OutElement;
	uint8_t OutState;

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
			//case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			//case Taste_Brandfall:										// BFS
			//case Taste_BMZ_Rueck:							// T_SYSTEM
			//case Taste_UE_Ab:
			//case Taste_UE_Pruefen:
			case Taste_Summer_Ab: summer_pressed(); break;//SH250821
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}
}

void ProcessMeldung(void)
{    
	//unsigned char i=0;
	InitMsg(&MepMsg);	
	//Meldung: 2x80Zeichen + 2x'\n'
	ReadUhrZeit();
//CommTxString(COM1, "\t\tBIN WIEDER ZURUECK\t\t");//###

	//Meldungen: RESET-Meldung immer " E." mit Leerzeichen!! oder "Einschaltung"
	//Alarm
	if(!strncmp(&m_szTelegramm[42],"Brandalarm - ",13))															//Alarm MG/MD
		MepMsg.cModus=ALARM;//ProcessFeueralarm();

	//TAL
	if(!strncmp(&m_szTelegramm[42],"Technische Meldung",18))												//SH221017
		MepMsg.cModus=TECHALARM;//ProcessTAL();
	if(!strncmp(&m_szTelegramm[42]," E. Technische Meldung",20))									//Reset TAL(bei Knopf frei geben)
		MepMsg.cModus=TECHALARM;//ProcessTAL_Reset();

	//Revision //Umlaute anders!!
	if(!strncmp(&m_szTelegramm[42],"Pr\x81falarm - Brandmelder",22))																					// SET_REVISION
			MepMsg.cModus=REVISION;//ProcessRevisionalarm();
	if(!strncmp(&m_szTelegramm[42]," E. Pr\x81falarm - Brandmelder",26))
			MepMsg.cModus=REVISION;//ProcessRevisionalarm();														// RESET_REVISION
	

	//Störung SH241122 Umlaute anders!!
	if( (!strncmp(&m_szTelegramm[42],"St\x94rung - Brandmelder",21)) ||								// Störung MG/MD
			(!strncmp(&m_szTelegramm[42],"St\x94rungsalarm",13)) )													//Stoeralarm Vers."y"	SH221017
		MepMsg.cModus=STOERUNG;//ProcessStoerung();
	if( (!strncmp(&m_szTelegramm[43],"E. St\x94rung - Brandmelder",24)) ||							// Störung MG/MD Reset
			(!strncmp(&m_szTelegramm[43],"E. St\x94rungsalarm",16)) )											//Reset gesondert? Vers."y"	SH221017
		MepMsg.cModus=STOERUNG;//ProcessStoerungReset();

	//Ab- Einschaltung Melder/Gruppe
	if( (!strncmp(&m_szTelegramm[42],"Abschaltung - Brandmeldergruppe",24)) ||			// Abschaltung MG/MD //SH191113
			(!strncmp(&m_szTelegramm[42],"Abschaltung - Brandal.",22)) ||								//SH221017
			(!strncmp(&m_szTelegramm[42],"Abschaltung - St\x94rungsmeldergruppe",22)) ||		//SH221017
			(!strncmp(&m_szTelegramm[42],"Abschaltung - Tech. Meldergruppe",22)) )			//SH221017
		MepMsg.cModus=ABSCHALTUNG;//ProcessAbschaltung_AB();	//Absch Einzelmelder "Abschaltung - Brandmelder" -> nur 24Zeichen vergl(nicht 31)//hinzu SH191113
	if( (!strncmp(&m_szTelegramm[43],"Einschaltung - Brandmeldergruppe",24)) ||			//<Einschaltung Brandmelder = Einzelmelderzuschaltung	//SH191113 nur 24 statt 32 Zeichen vergleichen
			(!strncmp(&m_szTelegramm[43],"Einschaltung - Brandal.",22)) ||							//SH221017
			(!strncmp(&m_szTelegramm[43],"Einschaltung - St\x94rungsmeldergr.",28)) ||			//SH221017
			(!strncmp(&m_szTelegramm[43],"Einschaltung - Tech. Meldergruppe",28)) )			//SH221017
		MepMsg.cModus=ABSCHALTUNG;//ProcessAbschaltung_ZU();
		
	//Zentrale Reset //
	if( (!strncmp(&m_szTelegramm[42],"R\x81ckstellung BMZ",16)) ||											// Reset Alarm, Störung
			(!strncmp(&m_szTelegramm[42],"Neustart BMZ",12)) ||													//SH221017
			(!strncmp(&m_szTelegramm[42],"BMZ Ruhezustand",15)) ||											//SH221017
			(!strncmp(&m_szTelegramm[42],"Parsoft: Parameterupdate durchgef.",33)) )		//SH221017
		{
			AlarmReset(cMyAdr);
			StoerungReset(cMyAdr, bmzstoerReset);
		}

	//Zentralenstörungen
	if(!strncmp(&m_szTelegramm[42],"St\x94rung - Loop",14))														// Loop Set
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessStoerungLoop();
	if(!strncmp(&m_szTelegramm[43],"E. St\x94rung - Loop",17))													// Lop Reset
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessStoerungLoopReset();

	if(!strncmp(&m_szTelegramm[42],"Energiest\x94r. - Batterie",23))										// Batterie Set
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Bat_Set();
	if(!strncmp(&m_szTelegramm[43],"E. Energiest\x94r. - Batterie",26))								// Batterie Reset
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Bat_Reset();

	if(!strncmp(&m_szTelegramm[42],"Energiest\x94rung - Netzspannung",29))							// Netz Set
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Net_Set();
	if(!strncmp(&m_szTelegramm[43],"E. Energiest\x94rung - Netzspannung",32))					// Netz Reset
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Net_Reset();

	if( (!strncmp(&m_szTelegramm[42],"Energiest\x94rung - Erdschluss",27))	||					//Erdschluss Set
		(!strncmp(&m_szTelegramm[42],"Erdschluss",10)) )															//SH221017 etwas anders	
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Erde_Set();
	if( (!strncmp(&m_szTelegramm[43],"E. Energiest\x94rung - Erdschluss",30)) ||				// Erdschluss Reset
		(!strncmp(&m_szTelegramm[43],"E. Erdschluss",13))	)														// SH221017 etwas anders
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessEnergiestoerung_Erde_Reset();

	if(!strncmp(&m_szTelegramm[42],"Leitungsst\x94r. - \x9abertrag.einr. Brand",36))			// Stoerung ÜE
		MepMsg.cModus=SYSTEMSTOERUNG;//ProcessStoerungUE();

	//Ab- Einschalten FBF			
	if(!strncmp(&m_szTelegramm[42],"Abschaltung - \x9abertrag.einr. Brand",34))				// ÜE BF
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessUEE_AB();
	if(!strncmp(&m_szTelegramm[43],"Einschaltung - \x9abertrag.einr. Brand",35))
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessUEE_ZU();

	if(!strncmp(&m_szTelegramm[42],"Abschaltung in Berecht. - \x9aE Brand",34))				// ÜE BMZ
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessUEE_AB();
	if(!strncmp(&m_szTelegramm[43],"Einschaltung in Berecht. - \x9aE Brand",35))
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessUEE_ZU();

	if(!strncmp(&m_szTelegramm[42],"Abschaltung - Alarmierungseinricht.",35))				// Akustik
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessAkustik_AB();
	if(!strncmp(&m_szTelegramm[43],"Einschaltung - Alarmierungseinricht.",36))
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessAkustik_ZU();

	if(!strncmp(&m_szTelegramm[42],"Abschaltung - Steuerung",23))										// Brandfall
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessBrandfall_AB();
	if(!strncmp(&m_szTelegramm[43],"Einschaltung - Steuerung",24))
		MepMsg.cModus=SYSTEMABSCHALTUNG;//ProcessBrandfall_ZU();

	//CommTxString(COM1, "\tcModus1:");CommTxChar(COM1, MepMsg.cModus);//
	if(MepMsg.cModus==0)
	{
		printDbgLevel(DebugBmzIfWarning,"Unbekannte Meldung:", m_szTelegramm);
		return;//Unbekannte Meldung
	}

	fb20(MepMsg.szText1);
	switch(MepMsg.cModus)
	{
		case ALARM:
		case TECHALARM:
		case STOERUNG:
		case REVISION:
		case ABSCHALTUNG:
										GetMgMd();//Gr+Mel aus Datagr
										Format5_2(&MepMsg);//SH241120
										GetTextBC600();
										break;
		case SYSTEMSTOERUNG:
		case SYSTEMABSCHALTUNG:
										ProcessSystemmeldung();//Gr/Mel Text2
	}

	switch(MepMsg.cModus)
		{
			case STOERUNG			: 		strcpy(&MepMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG)); break;
			case ABSCHALTUNG		: 	strcpy(&MepMsg.szText1[9],get_s_abschaltung(LEN_12)); break;
			case SYSTEMSTOERUNG		:	strcpy(&MepMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG)); break;
			case SYSTEMABSCHALTUNG: strcpy(&MepMsg.szText1[9],get_s_abschaltung(LEN_12)); break;
			case REVISION				: 	strcpy(&MepMsg.szText1[9],(char *)s_revision_12[currentLanguage]); break;
			case BFSTEUERUNG		: 	strcpy(&MepMsg.szText1[9],get_s_bfsteuerung_12()); break;
		}

	//CommTxString(COM1, "\tcModus1  :");CommTxChar(COM1, MepMsg.cModus);//
	//CommTxString(COM1, "\tMelder   :");CommTxString(COM1, MepMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, MepMsg.szMelder);//
	//CommTxString(COM1, "\tText1    :");for(i=0;i<20;i++)CommTxChar(COM1, MepMsg.szText1[i]);
	//CommTxString(COM1, "\tText2    :");for(i=0;i<20;i++)CommTxChar(COM1, MepMsg.szText2[i]);
	//CommTxString(COM1, "\tText3    :");for(i=0;i<20;i++)CommTxChar(COM1, MepMsg.szText3[i]);


	fb20(MepMsg.szText2);
	fb20(MepMsg.szText3);
	if(!strncmp(&m_szTelegramm[43],"Einschaltung",12) || !strncmp(&m_szTelegramm[43],"E. ",3) )
	{
		MepMsg.cModus |= DEL;
		MsgDelete(MepMsg, sSrcBmz);
	}
	else
	{
		MepMsg.cModus |= ADD;
		MsgAdd(MepMsg, sSrcBmz);
	}

}

void ProcessSystemmeldung(void)//Gr/Mel Text2
{
	if(strstr(&m_szTelegramm[42],"Loop"))
	{
		strcpy(MepMsg.szGruppe,"000000SLOOP");
		strcpy(MepMsg.szMelder,"000");
		strncpy(MepMsg.szText2,&m_szTelegramm[42],17);
	}
	if(strstr(&m_szTelegramm[42],"Batterie"))
	{
		strcpy(MepMsg.szGruppe,"000000SBATT");
		strcpy(MepMsg.szMelder,"000");
		strncpy(MepMsg.szText2,&m_szTelegramm[42],20);
	}
	if(strstr(&m_szTelegramm[42],"Netzspannung"))
	{
		strcpy(MepMsg.szGruppe,"000000SNETZ");
		strcpy(MepMsg.szMelder,"000");
		strcpy(MepMsg.szText2,"Netzspannung");
	}
	if(strstr(&m_szTelegramm[42],"Erdschluss"))
	{
		strcpy(MepMsg.szGruppe,"000000SERDS");
		strcpy(MepMsg.szMelder,"000");
		strncpy(MepMsg.szText2,&m_szTelegramm[42],20);
	}
	if(strstr(&m_szTelegramm[42],"Übertrag.einr.") || strstr(&m_szTelegramm[42],"ÜE Brand"))//UeE
	{
		strcpy(MepMsg.szGruppe,"000000SSUEE");
		strcpy(MepMsg.szMelder,"000");
		strncpy(MepMsg.szText2,&m_szTelegramm[56],20);
	}
	if(strstr(&m_szTelegramm[42],"Alarmierungseinricht"))//Akustik
	{
		strcpy(MepMsg.szGruppe,"000000AAKUS");
		strcpy(MepMsg.szMelder,"000");
		strncpy(MepMsg.szText2,&m_szTelegramm[56],20);
	}
	if(strstr(&m_szTelegramm[42],"Steuerung"))//BFS
	{
		strcpy(MepMsg.szGruppe,"000000ABRAN");
		strcpy(MepMsg.szMelder,"000");
		strcpy(MepMsg.szText2,"Brandfallsteuerung");
	}
 //UeE-Nummer etc hinzufuegen
}

/*

//----------------------------------------------------------------Process...
void ProcessFeueralarm(void)
{       	 
	//CommTxString(COM1, "\tProcess AL");//
	GetMgMd();//OK
	Format5_2(&MepMsg);//SH241120
	fb20(MepMsg.szText1);
	fb20(MepMsg.szText2);
	strncpy(&MepMsg.szText1[9],"Feuer      ",11);
	MepMsg.cModus = SET_ALARM;	 

	GetTextBC600();
	MsgAdd(MepMsg, sSrcBmz);
}  
void ProcessTAL(void)//SH221017
{       	 
	//CommTxString(COM1, "\tProcess TAL");//
	GetMgMd();//OK
	Format5_2(&MepMsg);//SH241120
	fb20(MepMsg.szText1);
	fb20(MepMsg.szText2);
	strncpy(&MepMsg.szText1[9],"Feuer      ",11);
	//MepMsg.cModus = SET_ALARM;										//SH221017 Sonderfirmware "y"	 
	MepMsg.cModus = SET_TECHALARM;							//SH221017 normal
	ReadUhrZeit();
	GetTextBC600();
	MsgAdd(MepMsg, sSrcBmz);
} 
void ProcessTAL_Reset(void)
{
	 //CommTxString(COM1, "\tProcessTAL_Reset");//
	 GetMgMd();
	 //MepMsg.cModus = RESET_ALARM;								//SH221017 Sonderfirmware "y" sonst RESET_TECHALARM
	 MepMsg.cModus = RESET_TECHALARM;					//SH221017 normal
	 MsgDelete(MepMsg, sSrcBmz);
}

void ProcessRevisionalarm(void)
{       	 
	GetMgMd();
	Format5_2(&MepMsg);//SH241120
	fb20(MepMsg.szText1);
	fb20(MepMsg.szText2);
	strncpy(&MepMsg.szText1[9],"Revision   ",11);
	MepMsg.cModus = SET_REVISION;	 
	ReadUhrZeit();
	GetTextBC600();
	MsgAdd(MepMsg, sSrcBmz);
}  

void ProcessRevisionalarm_Reset(void)
{
	 GetMgMd();
	 MepMsg.cModus = RESET_REVISION;
	 MsgDelete(MepMsg, sSrcBmz);
}

void ProcessStoerung(void)
{  
	GetMgMd();
	Format5_2(&MepMsg);//SH241120
	fb20(MepMsg.szText1);
	fb20(MepMsg.szText2);	strncpy(&MepMsg.szText1[9],"Störung    ",11);
	MepMsg.cModus = SET_STOERUNG;
	ReadUhrZeit();//SH241120
	GetTextBC600();
	MsgAdd(MepMsg, sSrcBmz);
}

void ProcessStoerungReset(void)
{
	 GetMgMd();
	 Format5_2(&MepMsg);//SH241120
	 fb20(MepMsg.szText1);
	 fb20(MepMsg.szText2);	 strncpy(&MepMsg.szText1[9],"Störung    ",11);
	 MepMsg.cModus = RESET_STOERUNG;
	 MsgDelete(MepMsg, sSrcBmz);
}

void ProcessAbschaltung_AB(void)
{
	GetMgMd();
	Format5_2(&MepMsg);//SH241120
	fb20(MepMsg.szText1);
	fb20(MepMsg.szText2);	strncpy(&MepMsg.szText1[9],"Abschaltung",11);
	MepMsg.cModus = SET_ABSCHALTUNG;
	ReadUhrZeit();//SH241120
	GetTextBC600();
	//DbgInterface(&MepMsg, "Abschaltung");//
	MsgAdd(MepMsg, sSrcBmz);
}

void ProcessAbschaltung_ZU(void)
{
	 GetMgMd();
	 Format5_2(&MepMsg);//SH241120
	 fb20(MepMsg.szText1);
	 fb20(MepMsg.szText2);
	 strncpy(&MepMsg.szText1[9],"Abschaltung",11);
	 MepMsg.cModus = RESET_ABSCHALTUNG;
	 MsgDelete(MepMsg, sSrcBmz);
}

void ProcessStoerungLoop(void)
{
	MepMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SLOOP");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"LOOP                ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
} 

void ProcessStoerungLoopReset(void)
{
	MepMsg.cModus = RESET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SLOOP");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"LOOP                ");	
	MsgDelete(MepMsg, sSrcBmz);
}

void ProcessEnergiestoerung_Bat_Set(void)
{
	MepMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SBATT");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Batterie            ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}             

void ProcessEnergiestoerung_Bat_Reset(void)
{
	MepMsg.cModus = RESET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SBATT");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Batterie            ");	
	MsgDelete(MepMsg, sSrcBmz);
}             

void ProcessEnergiestoerung_Net_Set(void)
{
	MepMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SNETZ");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Netzspannung        ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}             

void ProcessEnergiestoerung_Net_Reset(void)
{
	MepMsg.cModus = RESET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SNETZ");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Netzspanung         ");	
	MsgDelete(MepMsg, sSrcBmz);
}             

void ProcessEnergiestoerung_Erde_Set(void)
{
	MepMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SERDS");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Erdschluss          ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}             

void ProcessEnergiestoerung_Erde_Reset(void)
{
	MepMsg.cModus = RESET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SERDS");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"Erdschluss          ");	
	MsgDelete(MepMsg, sSrcBmz);
}             

void ProcessStoerungUE(void)
{
	MepMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(MepMsg.szGruppe,"000000SSUEE");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Störung    ");
	strcpy(MepMsg.szText2,"ÜE                  ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}

void ProcessUEE_AB(void)
{	
	MepMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000ABUEE");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"ÜE                  ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
} 

void ProcessUEE_ZU(void)
{	
	MepMsg.cModus = RESET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000ABUEE");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"ÜE                  ");	
	MsgDelete(MepMsg, sSrcBmz);
} 

void ProcessAkustik_AB(void)
{
	MepMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000AAKUS");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"Akustik             ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}

void ProcessAkustik_ZU(void)
{
	MepMsg.cModus = RESET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000AAKUS");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"Akustik             ");	
	MsgDelete(MepMsg, sSrcBmz);
}

void ProcessBrandfall_AB(void)
{
	MepMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000ABRAN");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"Brandfall           ");	
	//ReadUhrZeit();//SH241120
	MsgAdd(MepMsg, sSrcBmz);
}

void ProcessBrandfall_ZU(void)
{
	MepMsg.cModus = RESET_SYSTEMABSCHALTUNG;
	strcpy(MepMsg.szGruppe,"000000ABRAN");
	strcpy(MepMsg.szMelder,"000");
	strcpy(MepMsg.szText1,"         Abschaltung");
	strcpy(MepMsg.szText2,"Brandfall           ");	
	MsgDelete(MepMsg, sSrcBmz);
}

*/
//-----------------------------------------------------------Hilfsfunktionen
void GetMgMd(void)//Gr[28-32]/Mel[34-36]
{
	uint16_t i;
	char szGruppe[6], szMelder[4];
	
	strncpy(szGruppe,&m_szTelegramm[28],5);
	for(i=0;i<5;i++)
		if(szGruppe[i] == 0x20)
			szGruppe[i]=0x30;				
	strncpy(MepMsg.szGruppe,"000000",6);
  MepMsg.szGruppe[6]='\0';
  strncat(MepMsg.szGruppe,szGruppe,5);						

	strncpy(szMelder,&m_szTelegramm[34],3);
	for(i=0;i<3;i++)
		if(szMelder[i] == 0x20)//blanc->"0"
			szMelder[i]=0x30;		
	strncpy(MepMsg.szMelder,szMelder,3);				
}

void	ReadUhrZeit(void)		
{
	//                    01234567890123456789012345
	char szBmzTime[20] = "01.01.1970 00:00:00";
	//Von BC600:         "2377 05.06.18    11:55:08 ..."
	//tmUnix_t uxTimestamp=0;

	szBmzTime[0]='\0';	
	strncpy(szBmzTime,&m_szTelegramm[5],6);//Tag+Monat
	strcpy(&szBmzTime[6],"20");	//Jar Hunder+Tausend=fix
	strncpy(&szBmzTime[8],&m_szTelegramm[11],2);//Jahr Zehn+Einer
	szBmzTime[10]=' ';
	strncpy(&szBmzTime[11],&m_szTelegramm[17],8);//Uhrzeit
	szBmzTime[19]='\0';

		//Timestamp:
	MepMsg.TimeStamp = GetUxTimeFromStr(szBmzTime);
	/*
	Uhr stellen:
	uxTimestamp = GetUxTimeFromStr(szBmzTime);
	SetTimeFromBMZ(uxTimestamp);
	*/
	}

// m_szTextBuffer		Text Buffer
// m_nCoutText			Anzahl Zeichen

void GetTextBC600(void)
{
	//SH220930 Kann je Melder 2Texte vergeben.Soll: Mastertext in Text1[11]; Slavetext in Text2[20]
  //m_szTextBuffer bei Empfang "STX"
	
 int i;
   
//Text aus Datagramm
 	i=0;
 	while ((m_szTelegramm[i] != '\n') && (i < m_nCountTelegramm-1))	i++;//Meldertextanfang: '\n' suchen
 	//kein Text
 	if(i >= m_nCountTelegramm-2)
 	{
 		CommTxString(COM1, "\tKEIN TEXT");//
 		m_nCoutText = 0;
 	}
 	//else if((i >= m_nCountTelegramm-2)			//nur Gruppentext
 	else// mit Gruppentext (+Meldertext)
 	{
 		//Meldertext:"\n     MeinText..." 5Leerzeichen + max. 65Zeichen??
 		m_nCoutText = m_nCountTelegramm-3-i;
 		//if(m_nCoutText>43)//gibt auch Meldertext
 			//strncpy(szMelderText,&m_szTelegramm[i+43],20);
 		//strncpy(&m_szTextBuffer[m_nCountTelegramm-3-i],"\0",1);

 		//ReplaceUmlautBC600(m_szTextBuffer,m_szTextBuffer, m_nCoutText);//Umlaute BMZ-> ANSI
 		memset(szGruppenText,0,sizeof(szGruppenText));
 		memset(szMelderText,0,sizeof(szMelderText));
 		ReplaceUmlautBC600(szGruppenText,&m_szTelegramm[6+i],37);//Umlaute BMZ-> ANSI
 		ReplaceUmlautBC600(szMelderText,&m_szTelegramm[43+i], m_nCoutText-42);//Umlaute BMZ-> ANSI

 		//CommTxString(COM1, "\tszGruppen:");CommTxString(COM1, szGruppenText);//
 		//CommTxString(COM1, "\tszMeldert:");CommTxString(COM1, szMelderText);//
 		//CommTxString(COM1, "\t _nCoutTxt:");CommTxChar(COM1, m_nCoutText);//
 	}

 	//                    "    |Gruppentext....                     |Meldertext...
 	//strcpy(m_szTextBuffer,"     Mein langer Gruppentext              Meldertext hier123456789");
 	//CommTxString(COM1, "\tTexte    :");CommTxString(COM1, m_szTextBuffer);//
 	//CommTxString(COM1, "\tDatagr:");for(i=0;i<m_nCountTelegramm;i++)CommTxChar(COM1,m_szTelegramm[i]); //Debug



//Tegxte in Meldung
	if(m_nCoutText == 0)return;//kein Text
	else if (!strncmp(&m_szTelegramm[42],"Abschaltung - Brandmeldergruppe",30))	strncpy(MepMsg.szText2, szGruppenText,20);//SH241120 nur Gruppentext
	else //if(sysconpro_config.TexteNurInZeile2()) SH261028 immer: "neuer Standard"
	{	
		//CommTxString(COM1, " Text nur2");//
		strcpy(MepMsg.szText2,szMelderText);
		MepMsg.szText2[20]=0;
		strncpy(MepMsg.szText3, szGruppenText,20);
		MepMsg.szText3[20]=0;
	}
	/*SH261028 raus "neuer Standard"
	else
	{
		//CommTxString(COM1, " Text 1+2+3");//
		//Meldertext -> Text1+2
		if(MepMsg.cModus==ALARM)
		{
			strncpy(&MepMsg.szText1[9], szMelderText,11);
			strncpy(MepMsg.szText2, &szMelderText[11],20);//Rest in Zeile2
		}
		else
			strncpy(MepMsg.szText2, szMelderText,20);
		strncpy(MepMsg.szText3, szGruppenText,20);
	}		
	*/
}

void ReplaceUmlautBC600(char *pCharOut,char *pCharIn, uint8_t Count)//Umlaute BMZ-> ANSI
{
	//wie Notifier/Telenot
	unsigned char i=0;
	//CommTxString(COM1, "\tText to replace:");//
	for(i=0;i<Count ;i++)
	{
		//CommTxChar(COM1, *pCharIn);//
		switch(	*pCharIn)
		{
			case 0x84: 	*pCharOut=0xE4;	break;//ae=E4
			case 0x8E: 	*pCharOut=0xC4;	break;//AE=C4
			case 0x94: 	*pCharOut=0xF6;	break;//oe=0xF6
			case 0x99: 	*pCharOut=0xD6;	break;//OE=0xD6
			case 0x81: 	*pCharOut=0xFC;	break;//ue=0xFC
			case 0x9A: 	*pCharOut=0xDC;	break;//UE=0xDC
			case 0xE1: 	*pCharOut=0xDF;	break;//sz=0xDF
			//case 0xF5: 	*pCharOut=0xA7;	break;//Paragraph
			//case 0x24: 	*pCharOut=0x;	break;//Dollar
			//case 0xA8: 	*pCharOut=0xBF;	break;//Fragezeichen Kopfstand
			default: if((*pCharIn > 0x7F) || (*pCharIn < 0x20) )  *pCharOut=0x20;//nicht darstellbare Zeichen auch franzoesisch/CZ/... TODO
							 else *pCharOut=*pCharIn;//alle anderen Zeichen lassen
		}
		pCharIn++;pCharOut++;
	}
}

#endif//ifdef BMZ_

