/**********************************************************************
*
*  FILE        :BMZ_TycoExpert.c
*  DATE        :03.06.2024
*  DESCRIPTION :Auswertung Tyco Protokoll (seriell an COM1-3 Protokoll fuer Fremdgeraete)
*  CPU TYPE    :Renesas RX
*  Created		 :S.H.
*  Rev.        :1.0
*  Copyright 2024 SCHRANER GmbH
*
*
* DM100410 MG Einschaltung hat nicht funktioniert Einzel_BMZ_01.ts
*	SH150417 Leerzeichen aus Gruppe, Sysmldg "S" an 6.Stelle in Gruppe
*	         MakeSystemEinzelBmz(), MakeSystemLogicalZone(), MakeMelderFilenet()
*	CK18     Überarbeitet Tyco Profile
*	SH240603 SM4 Version a beruht auf SM3 Version "n" bis 240529
*	SH240822 Komplett überarbeitet
* SH221128 Ver."b" Einzelmelderidentifizierung Abschaltungen hinzu, GrMeldung loescht nicht Einzelmeldung
* SH241204 Wenn MsgAdd schief geht -> Update (Wenn einzelmsg noch nicht geloescht aber GruppenMsg kommt)
* SH241218 nachgebessert
***********************************************************************/
//BMZ benoetigt RTS(5-12V) sonst sendet nix -> SM4 geht RTS nicht!(unklar warum) -> Pin1 orangener Klemmblock nutzen
//Antwort an BMZ: nur wenn 0xFF empfangen -> 0xFF senden (sonst keine Antworten)
//"HEARTBEAT" bei Profile alle 36sec (bei Expert alle 55sec???)
//auch BMZ_TycoRedbus.c muss aktiv sein!
//Der Text "MGR teilw. abgesch." Kommt genauso von der Tyco(RS232 COM1/2/3) mit der Gruppennnummer aber ohne Meldernummer!
//Abschaltungen Einzelmelder kommen nur einmalig - nach Rückstellen kommt nur noch "Mgr. teilweise abgeschaltet"
//TycoMsg.arUSE[0]='G'; als Marker Gruppenabschaltung unvollstaendig eingebaut(dass GruppenMeldung nicht Einzelmeldung ueberschreibt)
//TODO: andere Sprachen unvollstaendig -> einmal Texte in untersch. Sprachen definieren -> vergleich mit Text oben = weniger Speicher(Stack)!
/*
CAT
0	Res. Störung/BFS/Alarmierung/0CLEARING=BFS_zu
1
2
3	Abschaltung / 3CLEARING / ÜE-FBF
4	Störung
5
6	Voralarm
7
8	Alarm
Einzelmelder nur CAT4,6,8,0CLEARING / Daten[31]== "-"
*/

/*SM4:
BMZ_TycoExpert.c + BMZ_TycoRedbus.c
-----------------------------------
Auswahl nach Schnittstelle:
if(COM0=RS232) 		-> BMZ_TycoExpert.c	-> BMZ COM1/2/3 = altes Fremdgeräteprotokoll FIM TycoExpert an COM0
else(COM0=RS485HD)-> BMZ_TycoRedbus.c -> FBI800(redundant) an COM0+COM2
Umlaute sind nicht ANSI!!

Verdrahtung RS232(COM0)
-----------------------
8 GND	ws/or
7
6
5
4 TX	ws/gn
3
2 RX	or
1	+5V	bl

Verdrahtung FBI800 2xRS485HD(COM0+COM2)
---------------------------------------
      an FBI      an SM3(RedBus)
8
7 B2	ws/gn				B2
6 A2	bl					A2	(gekreuzt A-B wie FBF-D)
5 B0	ws/or				B1
4 A0	or					A1
3
2
1
(COM2 hat fixe Terminierung; bei COM0 in SysconPro zu aktivieren sonst "Unterbrechung Redbus links")
*/
#include "init.h"
#ifdef BMZ_TycoProfile

#include <string.h>
#include <UGISbus.h>
#include "strings.h"//SH240819 uebersetzungen
#include "timer.h"
#include "seriell.h"
#include "utils.h"
#include "anzeige.h"
#include "frontend.h"
#include "moduldata.h"
#include "flashprog.h"
#include "BMZ_Interface.h"		// MS220421
#include "meldungen.h"
#include "BMZ_TycoExpert.h"
#include "timeUTC.h"
#include "rtc.h"


//Variablen
struct MELDUNG TycoMsg;
char szBuffer[200]; //2x 81Zeichen
//char szBuffer_NOR[540];//540
uint8_t CountBuffer=0;//Count DATA
uint8_t cZeileBuffer=0;//Meldung = CAT+2Zeilen -> beide in Buffer -> auswerten

unsigned int AnzByteTel;
unsigned char cCAT;
unsigned char BMZART = 0xff;
char BMZ_Sprache[3] = "DE";
//unsigned int BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
unsigned int TimeOutTick;
unsigned char m_Timer_BMZ;
//unsigned char iende;					//in SM4 dann hier weil nicht mehr in meldungen.c
uint8_t AnzeigeTycoModus=false; //bei SM3: DIP1=ON-> Anzeige TycoModus(Filenet??) OFF->nach DIN14662
unsigned char iende,cAnfangB;   //bei SM3 in Meldungen.c aber nur in Expert genutzt.
com_t COM_BMZ=COM0;							//hier als RS232
struct STANDARDCOMP      				// Struktur zum Vergleich einer Standardmeldung(SM3 in meldung.c)
	{
	 	char cReserve;
	 	unsigned char cModus;
	 	char szGruppe[6];         //5
	 	char szMelder[3];         //2
	 	char szText1[11];
	 	char szText2[20];
	};
struct FREIERCOMP        // Struktur zum Vergleich einer Freien Meldung
	{
	 	char cReserve;
	 	unsigned char cModus;
	 	char szGruppe[11];
	 	char szMelder[3];
	 	char szText1[20];
	 	char szText2[20];
	};


struct STANDARDCOMP StandardComp; 	// Für den Vergleich einer Standardmeldung
struct FREIERCOMP FreierComp;     	// Für den Vergleich einer freien Meldung
enum TycoSciTyp { TycoCOM1, TycoFBI}TycoSchnittstellentyp;


//in BMZ_TycoRedbus.c
extern void InitTyBMZInfo(void);
extern void InitTyRedBus(void);
extern void ProcessTyRedBus(void);
//Prototypen
void InitBMZInfo_Expert();
void InitBMZ_Expert();
void ProcessBMZ_Expert();
void AuswertungCAT(void);
void ErkennungLandArt(void);
void MakeMelderEinzelBmz(void);
void MakeSystemEinzelBmz(void);
void MakeMelderLogicalZone(void);
void MakeSystemLogicalZone(void);
void MakeMelderFilenet(void);
void MakeSystemFilenet(void);
void MakeMelderFilenet_tyco(void);
void FormatMeldung_ZxExpert_FR(void);
//void Ohne0MG(void);
int CheckMGr(void);
//void Ohne0Melder(void);
void TextAusDatagr(void);
void ZeitAusDatagr(void);
void OnTimerBMZ(void);
void ReplaceUmlautTyco(char *pCharOut,char *pCharIn, uint8_t Count);//Umlaute bei TycoAExpert nicht ANSI //SH240603
void ResetBuffer(void);
void FbfTasten2BMZ(void);//SH250821 z.Zt. nur Summer ab lokal -> KM-Modul

#pragma section DeviceInfo	//
const unsigned char devProt[4] 	= "PRO ";
const unsigned char devFab[5] 	= "TYCO ";
const unsigned char devBMZ[5] 	= "PROF ";
const unsigned char devVer[1] 	= "b";		//Version a beruht auf Version "n" bis 240529
const uint8_t LicenceBmzBit     = 14;			 			// 15      Bit in der Lizenzierung
#pragma section



// ~f neu: "Befehl Abschaltung/Einschaltung" ergänzt


void InitBMZ(void)
{
	//CommTxString(COM1, "\t\tInitBmz()");//
	if(deviceConfig->cBmzIfDef==0x02)//an FBI800 -> alter RedBus ->BMZ_TycoRedbus.c
	{
		TycoSchnittstellentyp=TycoFBI;
		InitTyRedBus();
	}
	else//an COM1/2/3 -> mit Redundanzmodul wie alte Expert
	{
		TycoSchnittstellentyp=TycoCOM1;
		InitBMZ_Expert();
	}
	InitBMZInfo();
}
void InitBMZInfo(void)
{
	//CommTxString(COM1, "\t\tInitBmzInfo()");//
	if(deviceConfig->cBmzIfDef==0x02)//an FBI800 -> alter RedBus ->BMZ_TycoRedbus.c
	{
		TycoSchnittstellentyp=TycoFBI;
		InitTyBMZInfo();
	}
	else//an COM1/2/3 -> mit Redundanzmodul wie alte Expert
	{
		TycoSchnittstellentyp=TycoCOM1;
		InitBMZInfo_Expert();
	}
}

void ProcessBMZ(void)
{
	//R_GPIO_PinWrite(GPIO_PORT_2_PIN_3, GPIO_LEVEL_HIGH);	//RTS0 / DZ
	//R_GPIO_PinWrite(BMZ_1_RTS, GPIO_LEVEL_HIGH); //include "sm4_pin_config.h"
	if(TycoSchnittstellentyp==TycoFBI)
		ProcessTyRedBus();
	else
		ProcessBMZ_Expert();
}
//--------------------------------------------------alter Tyco Expert-Teil



void InitBMZInfo_Expert()	 					// Meldungen fuer Programmstart Initialisieren
{
	strcpy(szBMZTyp,"TYCO Fremdgeräteprot");
	//strcpy(szAnpassung,"????????"); raus sonst nur ? in Displayanzeige statt FW
	printDbgLevel(DebugAlways, "TycoProfile ", "nicht red. COM1/2/3");
	//CommTxString(COM1, "\t\tTycoProfile nicht red. COM1/2/3");//
}

void InitBMZ_Expert()									// Programmstart Initialisieren
{
	//BMZ_TimeTick = 0;
	TimeOutTick = 0;//jede sec ++ -> jedes Zeichen =0
	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 
  InitCom(COM_BMZ,br9600,paNone,db8,sb1);

  //TODO Syscon-Option:
  if(sysconpro_config.GruppeAlsBMZRingAnstattZone())
  	AnzeigeTycoModus=true; //bei SM3: DIP1=ON-> Anzeige TycoModus(Filenet??) OFF->nach DIN14662
  else
  	AnzeigeTycoModus=false;
}

void ProcessBMZ_Expert()
{
	unsigned char c;

	uint8_t i;//
	
	FbfTasten2BMZ();//SH250821 z.Zt. nur Summer ab lokal -> KM-Modul

	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))
	{
		if(c != 0xFF)
		{
			szBuffer[CountBuffer++]=c;//alle Daten ausser 0xFF
			TimeOutTick = 0;//jede sec++

//CommTxChar(COM1, c);//Trace

			//Zeilenende: "...\r\n"
			if(c=='\n' && szBuffer[CountBuffer-2]=='\r')
			{
				//"HEARTBEAT\r\n"
				if( !strncmp(szBuffer,"HEARTBEAT\n\r",4))
				{
					//CommTxString(COM1, "\tHB gefunden");//
					ResetBuffer();
					//cCAT=0xff; auch mal zwischen Zeilen oder nach CAT???
					return;
				}


				else if(!strncmp(szBuffer,"CAT 0 CLEARING\r\n",3))//Meldung: 1.CAT -> 2+3.Zeile Msg
				{
					//CommTxString(COM1, "\tCat gefunden:");CommTxChar(COM1, szBuffer[4]);//
					switch(szBuffer[4])//CAT
	 				{
	 				 	case '0' :	cCAT=CAT0;
	 				 							if(!strncmp(&szBuffer[6],"CLEARING",8))
	 				 								cCAT=CAT0CLEARING;
	 				 							if(!strncmp(&szBuffer[6],"RESET",5))
	 				 								cCAT=CAT0RESET;
	 				 							if(!strncmp(&szBuffer[6],"RESTART",7))
	 				 								cCAT=CAT0RESTART;
	 				 							break;
	 				 	case '1' :	cCAT=CAT1;
	 				 							break;
	 				 	case '2' :	cCAT=CAT2;
	 				 							break;
	 				 	case '3' :	cCAT=CAT3;
					//printDbgLevel(DebugBmzIfInfo, "CAT3","");
	 				 							if(!strncmp(&szBuffer[6],"CLEARING",8))
												{
					//printDbgLevel(DebugBmzIfInfo, "CAT3CLEARING","");
	 				 								cCAT=CAT3CLEARING;
												}
	 				 							break;
	 				 	case '4' :	cCAT=CAT4;
 												break;
						case '5' :	cCAT=CAT5;
	 				 							break;
						case '6' :	cCAT=CAT6;
	 				 							break;
						case '7' :	cCAT=CAT7;
					 							break;
						case '8' :	cCAT=CAT8;//Alarm
					 							break;
						default  :  cCAT=0xff;
												if (isDebugLevel(DebugBmzIfWarning))
													{CommTxString(COM1, "\r\nCat unklar:");for(i=0;i<10;i++)CommTxChar(COM1, szBuffer[i]);}
												break;
					}
					cZeileBuffer=0;//nun folgen 2Zeilen Msg
					ResetBuffer();//cCAT_n erhalten -> 2Zeilen Msg -> auswerten
					return;
				}//"CAT..."

				else if(cCAT!=0xFF)//CAT schon empfangen -> nun Msg: 2Zeilen je 79Zeichen + \r\n = 81Zeichen
				{
					//2Zeilen je 79Zeichen + \r\n = 81Zeichen:
					//Drucker ONLINE      Mgr  000    COM1    DIG.IP              03:03:41  29-Jan-04<CR><LF>
					//                                        System MGR          Drucker Offline    <CR><LF>
					cZeileBuffer++;//2Zeilen = Msg
					if(cZeileBuffer>=2)
					{
						//CommTxString(COM1, "\tDatagrammende ->auswerten...");//
						AuswertungCAT();
						ResetBuffer();
						cCAT=0xff;
					}
					return;
				}


				else//ERR: Zeilenende aber kein cCAT und kein HB
				{
							//CommTxString(COM1, "\tERROR Datagramm:");CommTxChar(COM1, cCAT);CommTxString(COM1, szBuffer);//
							printDbgLevel(DebugBmzIfWarning, "DatagrammERR" , " no CAT");
							ResetBuffer();
							cCAT=0xff;
				}
			}//Zeilenende

		}// !=0xFF
		else//c==0xFF
		{
			//CommTxString(COM1, "\tFF senden");//
			printDbgLevel(DebugBmzIfInfo, "Sende:" , " 0xFF");
			CommTxChar(COM_BMZ,0xff);
    }

		if(CountBuffer>=200)
		{
			//CommTxString(COM1, "\tERROR Buffer ueberlauf");//
			printDbgLevel(DebugError, "DatagrammERR"," Buffer Ueberlauf" );
			ResetBuffer();
		}
//-------------------------------------------------- END ZxExpert
	}//SUCCESS
}

void FbfTasten2BMZ(void)//SH250821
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
			case Taste_Summer_Ab:
											//if (sysconpro_config.SummerAbZurBMZSenden() )
												//Befehl an BMZ
											summer_pressed(); //SH250821 lokal
											break;
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}
}
void ResetBuffer(void)
{
	memset(szBuffer,0,sizeof(szBuffer));//SH211028 anstatt for
	CountBuffer=0;
	cZeileBuffer=0;
}

void AuswertungCAT(void)
{
	//CommTxString(COM1, "\t Cat auswerten:");CommTxChar(COM1, szBuffer[4]);//
	InitMsg(&TycoMsg);//SH241128 nur hier

	switch(cCAT)
		{
		 	case	CAT0					:	ErkennungLandArt();			//Systemabschaltungen: FBF-Befehle
		 												break;
		 	case	CAT0CLEARING	:	ErkennungLandArt();			//Reset Stoerungen / Systemabschaltungen
		 												break;
		 	case	CAT0RESET			:	ZentralenReset();       // alle Ereignisse löschen
		 												break;
		 	case	CAT0RESTART		:	ZentralenReset();       // alle Ereignisse löschen
		 												break;
		 	case	CAT3					:	ErkennungLandArt();			//Abschaltungen
		 												break;	
		 	case	CAT3CLEARING	:	ErkennungLandArt();			//Reset Abschaltungen
		 												break;			 													 		
		 	case	CAT4					:	ErkennungLandArt();			//Störungen
		 												break;	
		 	case	CAT6					:	ErkennungLandArt();			//Voralarm
		 												break;															
		 	case	CAT8					:	ErkennungLandArt();			//Alarm
		 												break;	
		 	default							: return;													 														 																								 														 											 									
		}
}

void ErkennungLandArt(void)
{
	//Ländererkennung
  if (!strncmp(&szBuffer[20],"Skup",4))
    currentLanguage=CZ;//strcpy(BMZ_Sprache, "CZ");//SH240822
  else if (!strncmp(&szBuffer[20],"Zone",4))
  	currentLanguage=FR;//strcpy(BMZ_Sprache, "FR");
	else if( !strncmp(&szBuffer[20],"Mgr",3))
		currentLanguage=DE;//strcpy(BMZ_Sprache, "DE");
	else currentLanguage=NO_LANG;//unbekannte sparache -> default

  //CommTxString(COM1, "\t ErkenneungLandArt:");CommTxChar(COM1, cCAT);CommTxChar(COM1, currentLanguage);//
	//Logical Zone
	if( strncmp(&szBuffer[28],"   ",3) && szBuffer[27]!='.' 	&& currentLanguage != 0xFF)
	{
		BMZART=LOZONE;
		//CommTxString(COM1, "\t  ->LogZone");//
		//printDbgLevel(DebugBmzIfInfo, "LOZONE","");
		if(szBuffer[30]=='-')
			MakeMelderLogicalZone();
		else
			MakeSystemLogicalZone();
	}

	//FILENET
	else if(szBuffer[27]=='.'                                && currentLanguage != 0xFF)
	{
		//printDbgLevel(DebugBmzIfInfo, "FILENET","");
		//CommTxString(COM1, "\t  ->Filenet");//
		BMZART=FILENET;
		if(szBuffer[31]=='-')
		{
			if(!AnzeigeTycoModus)
		  	MakeMelderFilenet();
		  else
		  	MakeMelderFilenet_tyco();
		}
		else
		{
      if(!AnzeigeTycoModus)
      	MakeSystemFilenet();
		  else
		  	MakeSystemFilenet();
		}
	}

	//Einzel BMZ
	else if( !strncmp(&szBuffer[28],"   ",3)  							&& currentLanguage != 0xFF)
	{
		//printDbgLevel(DebugBmzIfInfo, "BMZ","");
		//CommTxString(COM1, "\t  ->Einzelzentr.");
		BMZART=ONEBMZ;
		if(szBuffer[31]=='-')
			MakeMelderEinzelBmz();
		else
			MakeSystemEinzelBmz();
	}

	//ERROR
	else
	{
		//CommTxString(COM1, "\t ERROR kein Land bzw. keine Art erkannt:");CommTxChar(COM1, currentLanguage);//
		printDbgLevel(DebugError, "ERROR kein Land bzw. keine Art erkannt",0);
	}


}

void MakeMelderEinzelBmz(void)
{
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));
	strncpy(TycoMsg.szGruppe,"00000000",8);
	//TycoMsg.szGruppe[8]='\0';
	strncat(TycoMsg.szGruppe,&szBuffer[25],3);
	TycoMsg.szMelder[0]=szBuffer[32];
	TycoMsg.szMelder[1]=szBuffer[33];
	TycoMsg.szMelder[2]=szBuffer[34];
	TycoMsg.szMelder[3]=0;
	//CommTxString(COM1, "\tMelderEinzelBMZ erkannt:");CommTxString(COM1, Tyco_Parse.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, Tyco_Parse.szMelder);//

	if(cCAT==CAT3) //SH241128 hinzu CAT3
		{
			//CommTxString(COM1, " - AbschEinzelMelder:)");//
			TycoMsg.cModus=SET_ABSCHALTUNG;
			FormatMeldung_ZxExpert_FR();
		}
	else if(cCAT==CAT3CLEARING)//CAT3CLEARING SH241128 hinzu
		{
			//CommTxString(COM1, " - ZuschEinzelMelder:)");//
			TycoMsg.cModus=RESET_ABSCHALTUNG;
			MsgDelete(TycoMsg, sSrcBmz);
		}


	if(cCAT==CAT6)
		{
			TycoMsg.cModus=SET_VORALARM;
			FormatMeldung_ZxExpert_FR();
		}
	if(cCAT==CAT8)
		{
		 	TycoMsg.cModus=SET_ALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT4)
		{
		 	TycoMsg.cModus=SET_STOERUNG;
		 	FormatMeldung_ZxExpert_FR();		
		}	    
	if(cCAT==CAT0CLEARING)
		{
		 	TycoMsg.cModus=RESET_STOERUNG;
		 	MsgDelete(TycoMsg, sSrcBmz);
		}	                   
}

//BMZ=Einzelzentrale     
void MakeSystemEinzelBmz(void)//deutsch|tschechisch|englisch
{                                     
	
	//Komplett überarbeitet SH210514
	//R037= FIC-Signal Eingang
	//1S09= 
	//B099=Manueller Datenpunkt
	//S014=RMS ÜE Eingang
	unsigned char i=0;//Zähler
	MELDUNG_T *SuchItem=NULL;
	//unsigned char teststring[]="123456789abcdefghijkl";
	//unsigned char *pDaten=0;
	//InitMsg(&TycoMsg);
	strncpy(TycoMsg.szGruppe,"00000000000",11);//Init
	strcpy(TycoMsg.szMelder,(char *)s_melder_000);//Init

	//CAT0 = FBF von FBF
	if((cCAT==CAT0) || (cCAT==CAT0CLEARING) ) 
	{
		printDbgLevel(DebugBmzIfInfo,"CAT0","EinzelBMZ");
		
		//evtl. Systemstörungen löschen(CAT4)
		if(!strncmp(&szBuffer[25],(char *)s_melder_000,3))//Melder==000
		{
			//R009=Erdschluss, R010=Batterie, R012=LadungBatt
			strncpy(&TycoMsg.szGruppe[1],&szBuffer[35],4);//SH150417 nur "R009" übernehmen		anstelle SH150417
			TycoMsg.szGruppe[0]='S';//strncpy(&TycoMsg.szGruppe[0],"S",1);
		}                 
		else strncpy(&TycoMsg.szGruppe[8],&szBuffer[25],3);
		
		TycoMsg.szGruppe[0]='S';//strncpy(&TycoMsg.szGruppe[0],"S",1);
		for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
		TycoMsg.cModus=RESET_SYSTEMSTOERUNG;
		MsgDelete(TycoMsg, sSrcBmz);


		//relevante Abschaltung erstellen/loeschen
		if( !strncmp(&szBuffer[0],"Brandfallstrgn.",15) || !strncmp(&szBuffer[0],"Alarmierung",11)  || !strncmp(&szBuffer[0],"ALARMWEITERL.",13)
			||!strncmp(&szBuffer[0],"Pozarni ovlad.",14)  || !strncmp(&szBuffer[0],"Popl. vystup",11) || !strncmp(&szBuffer[0],"ZPPP Vypnuti z OPPO",11) )//tschechisch
		{
			strncpy(&TycoMsg.szGruppe[1],&szBuffer[25],3);
			strncpy(&TycoMsg.szGruppe[4],&szBuffer[32],7);
			TycoMsg.szGruppe[0]='A';
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			if(cCAT==CAT0)
			{
				TycoMsg.cModus=SET_SYSTEMABSCHALTUNG;
				FormatMeldung_ZxExpert_FR();	
			}
			else//CAT0CLEARING 
			{
				TycoMsg.cModus=RESET_SYSTEMABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);
			}
		}
	}
	




	//CAT3 Abschaltungen MGr / FBF von BMZ
	if((cCAT==CAT3) || (cCAT==CAT3CLEARING) ) 
	{
		printDbgLevel(DebugBmzIfInfo,"CAT3","EinzelBMZ");

		//Systemabschaltungen
		if( (szBuffer[1]=='E') || (!strncmp(&szBuffer[0],"ZPPP",4)) )
		{
			if(cCAT==CAT3)
				TycoMsg.cModus=SET_SYSTEMABSCHALTUNG;
			else//CAT3CLEARING
				TycoMsg.cModus=RESET_SYSTEMABSCHALTUNG;

			//ÜE FBF:
			//(!strncmp(&szBuffer[1],"E Abschaltung FBF",17)) || (!strncmp(&szBuffer[0],"ZPPP Vypnuti z OPPO",19))
			//(!strncmp(&szBuffer[1],"E Einschaltung FBF",18) ))|| !strncmp(&szBuffer[0],"ZPPP Zapnuti z OPPO",19)))
			//ÜE BMZ
			//(!strncmp(&szBuffer[1],"E Absch. Zentrale",17) ))//|| !strncmp(&szBuffer[0],"ZPPP Vypnuti z ustr",19)))
			//(!strncmp(&szBuffer[1],"E Einsch. Zentrale",18) ))//|| !strncmp(&szBuffer[0],"ZPPP Zapnuti z ustr",19)))
			strncpy(&TycoMsg.szGruppe[1],&szBuffer[25],3);
			strncpy(&TycoMsg.szGruppe[4],&szBuffer[32],7);
			TycoMsg.szGruppe[0]='A';
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen

			if(cCAT==CAT3) 
				FormatMeldung_ZxExpert_FR();
			else			
				MsgDelete(TycoMsg, sSrcBmz);
		}
		//Meldegruppe Abschaltung
		else
		{
			//Abschaltung:
			//!strncmp(&szBuffer[0],"MGR abgeschaltet",16) || !strncmp(&szBuffer[0],"Befehl Abschaltung",18)
			//!strncmp(&szBuffer[0],"Skupina vypnuta",15) || !strncmp(&szBuffer[0],"Zone hors-service",17)))
			//Einschaltung
			//strIn(szBuffer,"MGR eingeschaltet") || !strncmp(&szBuffer[0],"Befehl Einschaltung",19)
			//!strncmp(&szBuffer[0],"Skupina zapnuta",15) || !strncmp(&szBuffer[0],"Cde remise ES",13)))

			if(cCAT==CAT3)
				TycoMsg.cModus=SET_ABSCHALTUNG;
			else//CAT3CLEARING
				TycoMsg.cModus=RESET_ABSCHALTUNG;
			
			strncpy(&TycoMsg.szGruppe[8],&szBuffer[25],3);
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen

			//Gruppenmeldung? SH241128 ueberarbeitet
			if(!strncmp(&szBuffer[0],"MGR teilw. abgesch.",19) )//Gruppenmeldung
			{
				//CommTxString(COM1, "\tSeparate Gruppenabschaltung1: nix ueberschreiben!");//
				TycoMsg.arUSE[0]='G'; //einen Marker setzen dass Gr normal geloescht kann-> unten auswerten//SH241128 TODO
				SuchItem=SuchMsg(TycoMsg, FirstMessage);//eigentlich alle in einer Liste -> nicht AnfangAlarm... setzen
				if (SuchItem != NULL)
				{
					//CommTxString(COM1, "EinelMeldung gibts: return");//CommTxString(COM1, TycoMsg.szText1);//
					//SH241218 neu:
					if((cCAT==CAT3) && (SuchItem->cModus==SET_ABSCHALTUNG) )
					{
						//CommTxString(COM1, "   EinelMeldung gibts - nix tun");//
						return;//Einzelmeldung nicht ueberschreiben
					}
					else if((cCAT==CAT3) && (SuchItem->cModus==RESET_ABSCHALTUNG) )//Löschmeldung noch nicht im RedBus verteilt
					{
						//CommTxString(COM1, " Loeschmeldung noch unterwegs... ->Update");//
						FormatMeldung_ZxExpert_FR();//weiter
					}
					else
					{
						//CommTxString(COM1, "   Gruppenmeldung loeschen");//
						MsgDelete(TycoMsg, sSrcBmz);// Gruppenmeldung auch loeschen
					}


					/*SH241218 alt
					if(cCAT==CAT3)return;//Einzelmeldung nicht ueberschreiben
					else MsgDelete(TycoMsg, sSrcBmz);// Gruppenmeldung auch loeschen
					*/
				}
				else
				{
					//CommTxString(COM1, "GrMeldung neu:");CommTxString(COM1, TycoMsg.szText1);CommTxString(COM1, TycoMsg.szText2);//
					FormatMeldung_ZxExpert_FR();
				}
			}
			else//Einzelmeldung
			{
				if(cCAT==CAT3)
					FormatMeldung_ZxExpert_FR();
				else//CAT3CLEARING
					MsgDelete(TycoMsg, sSrcBmz);
			}
		}
	}

	//SYSTEM Störungen setzen Gr soll "000000SR0XY"
	if(cCAT==CAT4)
	{               
		printDbgLevel(DebugBmzIfInfo,"CAT4","EinzelBMZ");
		if(!strncmp(&szBuffer[25],"000",3))//Melder==000
		{
			//R009=Erdschluss, R010=Batterie, R012=LadungBatt
			//Gruppe
			//strncat(TycoMsg.szGruppe,&szBuffer[25],3);//"000"	weil if("000")				auskomment SH150417
			//strncat(TycoMsg.szGruppe,&szBuffer[32],7);//bei erdschluss"   R009" LEERZEICHEN=Problem in HTML!!	auskomment SH150417
			strncpy(&TycoMsg.szGruppe[1],&szBuffer[35],4);//SH150417 nur "Roo9" übernehmen		anstelle SH150417
			TycoMsg.szGruppe[0]='S';//strncpy(&TycoMsg.szGruppe[0],"S",1);
		}                 
		else strncpy(&TycoMsg.szGruppe[8],&szBuffer[25],3);
		
		TycoMsg.szGruppe[0]='S';//strncpy(&TycoMsg.szGruppe[0],"S",1);
		for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
		TycoMsg.cModus=SET_SYSTEMSTOERUNG;
		FormatMeldung_ZxExpert_FR();
	}  

	//Feuer Alarm Element nicht in Ringleitung
	if(cCAT==CAT8 && ( !strncmp(&szBuffer[20],"Mgr",3) || !strncmp(&szBuffer[20],"Zone",4) || !strncmp(&szBuffer[20],"Skup",4) ) )//SH240603 war nur "|" und nach && keine Klammer
	{  
		printDbgLevel(DebugBmzIfInfo,"CAT8","EinzelBMZ");
		TycoMsg.cModus=SET_ALARM;
		if(!strncmp(&szBuffer[25],"000",3))
		{
			strncpy(&TycoMsg.szGruppe[4],&szBuffer[32],7);
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();
    }
		else
		{            				
			strncpy(&TycoMsg.szGruppe[8],&szBuffer[25],3);
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();									   				
		}
	}

}


void MakeMelderLogicalZone(void)
{
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));
	strncpy(TycoMsg.szGruppe,"000000",6);
	//TycoMsg.szGruppe[6]='\0';
	strncat(TycoMsg.szGruppe,&szBuffer[25],5);
	TycoMsg.szMelder[0]=szBuffer[31];
	TycoMsg.szMelder[1]=szBuffer[32];
	TycoMsg.szMelder[2]=szBuffer[33];
	
	//CommTxString(COM1, "\tMelderLogicalZone erkannt:");CommTxString(COM1, Tyco_Parse.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, Tyco_Parse.szMelder);//

	//hinzu cat3 SH241128
	if(cCAT==CAT3)
	{
		//CommTxString(COM1, " - AbschEinzelMelder???");//
		TycoMsg.cModus=SET_ABSCHALTUNG;
		FormatMeldung_ZxExpert_FR();
	}
	else if(cCAT==CAT3CLEARING)//CAT3CLEARING SH241128 hinzu
	{
		//CommTxString(COM1, " - ZuschEinzelMelder???");//
		TycoMsg.cModus=RESET_ABSCHALTUNG;
		MsgDelete(TycoMsg, sSrcBmz);
	}

	if(cCAT==CAT6)
		{
		 	TycoMsg.cModus=SET_VORALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT8)
		{
		 	TycoMsg.cModus=SET_ALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT4)
		{
		 	TycoMsg.cModus=SET_STOERUNG;
		 	FormatMeldung_ZxExpert_FR();		
		}	    
	if(cCAT==CAT0CLEARING)
		{
		 	TycoMsg.cModus=RESET_STOERUNG;
		 	MsgDelete(TycoMsg, sSrcBmz);
		}	                   
}   

//BMZ ist Logical Zone
void MakeSystemLogicalZone(void)
{    
	MELDUNG_T *SuchItem=NULL;
//SH210518 neu zum Platz sparen
	unsigned char i=0;//Zähler
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));

	//InitMsg(&TycoMsg);
	//Feuer Alarm  Element nicht in Ringleitung
	if((cCAT==CAT0CLEARING) || (cCAT==CAT0) )
	{
		//CommTxString(COM1, "\n\rCAT0");//
		//Systemstörungen loeschen
		if(cCAT==CAT0CLEARING)
		{
			TycoMsg.cModus=RESET_SYSTEMSTOERUNG;
			if(!strncmp(&szBuffer[27],"000",3))
			{	
				//TycoMsg.szGruppe[0]='\0';
				strncpy(TycoMsg.szGruppe,&szBuffer[25],5);
				strncat(TycoMsg.szGruppe,&szBuffer[32],6);
			}
			else
			{
				strncpy(TycoMsg.szGruppe,"000000",6);
				//TycoMsg.szGruppe[6]='\0';
				strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			}
			TycoMsg.szGruppe[0]='S';
			strncpy(TycoMsg.szMelder,"000",3);

			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			MsgDelete(TycoMsg, sSrcBmz);//			AbschaltungReset();
		}
		
		if( !strncmp(&szBuffer[0],"Brandfallstrgn.",14) || !strncmp(&szBuffer[0],"Pozarni ovlad.",13)//Brandfallsteuerungen FBF
			|| !strncmp(&szBuffer[0],"Alarmierung",11)  || !strncmp(&szBuffer[0],"Popl. vystup",12)	//Akustik FBF,
			|| !strncmp(&szBuffer[0],"ALARMWEITERL.",12)|| !strncmp(&szBuffer[0],"ZPPP",4))			//ÜE
		{
			TycoMsg.cModus=SET_SYSTEMABSCHALTUNG;
			//TycoMsg.szGruppe[0]='\0';
			strncpy(TycoMsg.szGruppe,&szBuffer[25],5);
			strncat(TycoMsg.szGruppe,&szBuffer[32],6);
			TycoMsg.szGruppe[0]='A';
			strncpy(TycoMsg.szMelder,"000",3);
			if(cCAT==CAT0)
				FormatMeldung_ZxExpert_FR();	
			else //cCAT==CAT0CLEARING 
			{
				TycoMsg.cModus=RESET_SYSTEMABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);//
			}
		}
	}//CAT0

	if((cCAT==CAT3CLEARING) || (cCAT==CAT3) )
	{
		//CommTxString(COM1, "\n\rCAT3");//
		if( !strncmp(&szBuffer[0],"MGR ",4) || !strncmp(&szBuffer[0],"Befehl ",7) || !strncmp(&szBuffer[0],"Skupina ",8) || !strncmp(&szBuffer[0],"Zone ",5)
			|| !strncmp(&szBuffer[0],"Cast skup.",9) || !strncmp(&szBuffer[0],"Cde remise ES",10))
		{

			strncpy(TycoMsg.szGruppe,"000000",6);
			//TycoMsg.szGruppe[6]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			strncpy(TycoMsg.szMelder,"000",3);

			if(cCAT==CAT3)
			{
				TycoMsg.cModus=SET_ABSCHALTUNG;
				if(!strncmp(&szBuffer[0],"MGR teilw. abgesch.",19) )//SH241128 hinzu
				{
					//CommTxString(COM1, "\tSeparate Gruppenabschaltung1: nix ueberschreiben!");//
					TycoMsg.arUSE[0]='G'; //einen Marker setzen dass Gr normal geloescht kann-> unten auswerten//SH241128 TODO
					SuchItem=SuchMsg(TycoMsg, FirstMessage);//eigentlich alle in einer Liste -> nicht AnfangAlarm... setzen
					if (SuchItem != NULL)
					{
						//CommTxString(COM1, "EinelMeldung gibts: return");//CommTxString(COM1, TycoMsg.szText1);//
						if(SuchItem->cModus==SET_ABSCHALTUNG) //SH241218
						{
							//CommTxString(COM1, "   EinelMeldung gibts - nix tun");//
							return;//Einzelmeldung nicht ueberschreiben
						}
						else if((cCAT==CAT3) && (SuchItem->cModus==RESET_ABSCHALTUNG) )//Löschmeldung noch nicht im RedBus verteilt SH241218
						{
							//CommTxString(COM1, " Loeschmeldung noch unterwegs... ->Update");//
							FormatMeldung_ZxExpert_FR();//weiter
						}


						//return;//Einzelmeldung nicht ueberschreiben SH241218 war allgem nun raus
					}
					else
					{
						//CommTxString(COM1, "GrMeldung neu:");CommTxString(COM1, TycoMsg.szText1);CommTxString(COM1, TycoMsg.szText2);//
						FormatMeldung_ZxExpert_FR();
					}
				}
				else//Einzelmeldung
					FormatMeldung_ZxExpert_FR();
			}
			else //cCAT==CAT3CLEARING 
			{
				TycoMsg.cModus=RESET_ABSCHALTUNG;//aendern
				MsgDelete(TycoMsg, sSrcBmz);//
			}	
		}
		else if( szBuffer[1]=='E' || !strncmp(&szBuffer[0],"ZPPP ",4))
		{
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			strncat(TycoMsg.szGruppe,&szBuffer[32],6);
			TycoMsg.szGruppe[0]='A';
			strncpy(TycoMsg.szMelder,"000",3);

			if(cCAT==CAT3)
			{
				TycoMsg.cModus=SET_SYSTEMABSCHALTUNG;
				FormatMeldung_ZxExpert_FR();	
			}
			else //cCAT==CAT3CLEARING 
			{
				TycoMsg.cModus=RESET_SYSTEMABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);//
			}	
		}
	}

	//SYSTEM Störungen setzen
	if(cCAT==CAT4) 
	{               
		//R009=Erdschluss, R010=Batterie, R012=LadungBatt
		if(!strncmp(&szBuffer[27],"000",3))
		{
			TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			strncat(TycoMsg.szGruppe,&szBuffer[32],6);
			TycoMsg.szGruppe[0]='S';
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_SYSTEMSTOERUNG;
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();							
		}
		else
		{
		 	strncpy(TycoMsg.szGruppe,"000000",6);
		 	//TycoMsg.szGruppe[6]='\0';
		 	strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			TycoMsg.szGruppe[0]='S';
		 	strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_SYSTEMSTOERUNG;
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();							
		}		
	}  
	//Alarm
	if(cCAT==CAT8 && (!strncmp(&szBuffer[20],"Mgr",3) || !strncmp(&szBuffer[20],"Skup",4)))
	{  
		//CommTxString(COM1, "\n\rCAT8");//
		if(!strncmp(&szBuffer[27],"000",3))
		{                  
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			strncat(TycoMsg.szGruppe,&szBuffer[32],6);
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_ALARM;
			FormatMeldung_ZxExpert_FR();							
		}
		else
		{
			strncpy(TycoMsg.szGruppe,"000000",6);
			//TycoMsg.szGruppe[6]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],5);
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_ALARM;
			FormatMeldung_ZxExpert_FR();							
		}
	}

		
}




void MakeMelderFilenet(void)
{  
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));
	strncpy(TycoMsg.szGruppe,"000000",6);
	//TycoMsg.szGruppe[6]='\0';
	strncat(TycoMsg.szGruppe,&szBuffer[25],2);
	//TycoMsg.szGruppe[8]='\0';
  strncat(TycoMsg.szGruppe,&szBuffer[28],3);
  TycoMsg.szMelder[0]=szBuffer[32];
	TycoMsg.szMelder[1]=szBuffer[33];
	TycoMsg.szMelder[2]=szBuffer[34];
	
	//CommTxString(COM1, "\n\rfilenet");//
	//CommTxString(COM1, "\tMelderFilenet erkannt:");CommTxString(COM1, Tyco_Parse.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, Tyco_Parse.szMelder);//

	//hinzu cat3 SH241128
	if(cCAT==CAT3)
	{
		//CommTxString(COM1, " - AbschEinzelMelder???");//
		TycoMsg.cModus=SET_ABSCHALTUNG;
		FormatMeldung_ZxExpert_FR();
	}
	else if(cCAT==CAT3CLEARING)//CAT3CLEARING SH241128 hinzu ungetestet
	{
		//CommTxString(COM1, " - ZuschEinzelMelder???");//
		TycoMsg.cModus=RESET_ABSCHALTUNG;
		MsgDelete(TycoMsg, sSrcBmz);
	}

	if(cCAT==CAT6)
		{
		 	TycoMsg.cModus=SET_VORALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT8)
		{
			TycoMsg.cModus=SET_ALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT4)
		{
		 	TycoMsg.cModus=SET_STOERUNG;
		 	FormatMeldung_ZxExpert_FR();		
		}	    
	if(cCAT==CAT0CLEARING)
		{
			TycoMsg.cModus=RESET_STOERUNG;
		 	MsgDelete(TycoMsg, sSrcBmz);
		}	                   
}




void MakeSystemFilenet(void)
{     
	unsigned char i=0;//Zähler
	MELDUNG_T *SuchItem=NULL;
	//CommTxString(COM1, "\n\rSystemFilenet:");//
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));
	//CAT0
	if(cCAT==CAT0 || cCAT==CAT0CLEARING )
	{	
		//SYSTEM Störungen löschen	
		if(cCAT==CAT0CLEARING)
		{ 
			//CommTxString(COM1, "CAT0clearing");//
			if(!strncmp(&szBuffer[28],"000",3))
			{		
				TycoMsg.szGruppe[0]='\0';
				strncat(TycoMsg.szGruppe,&szBuffer[25],2);
				strncat(TycoMsg.szGruppe,&szBuffer[28],3);
				strncat(TycoMsg.szGruppe,&szBuffer[33],6);
				TycoMsg.szGruppe[0]='S';
				strncpy(TycoMsg.szMelder,"000",3);
				TycoMsg.cModus=RESET_SYSTEMSTOERUNG;
				for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
				MsgDelete(TycoMsg, sSrcBmz);//			AbschaltungReset();
			}
			else
			{
				strncpy(TycoMsg.szGruppe,"000000",6);
				//TycoMsg.szGruppe[6]='\0';
				strncat(TycoMsg.szGruppe,&szBuffer[25],2);
				//TycoMsg.szGruppe[8]='\0';
				strncat(TycoMsg.szGruppe,&szBuffer[28],3);
				TycoMsg.szGruppe[0]='S';
				strncpy(TycoMsg.szMelder,"000",3);
				TycoMsg.cModus=RESET_SYSTEMSTOERUNG;
				for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
				MsgDelete(TycoMsg, sSrcBmz);//			AbschaltungReset();
			}					
		}	
	
		//Abschaltung FBF //SH181211 zusammengefasst
		if(    !strncmp(&szBuffer[0],"Brandfallstrgn.",14)|| !strncmp(&szBuffer[0],"Pozarni ovlad.",13)	//Abschaltung Breandfallsteuerungen FBF
			|| !strncmp(&szBuffer[0],"Alarmierung",11)    || !strncmp(&szBuffer[0],"Popl. vystup ",12)	//Abschaltung Akustik FBF / BMZ Taste
			|| !strncmp(&szBuffer[0],"ALARMWEITERL.",12)  || !strncmp(&szBuffer[0],"ZPPP ",4))			// neu Profile ÜE FBF
		{                    			
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncat(TycoMsg.szGruppe,&szBuffer[33],6);
			TycoMsg.szGruppe[0]='A';
			strncpy(TycoMsg.szMelder,"000",3);
			if(cCAT==CAT0)
			{
				TycoMsg.cModus=SET_ABSCHALTUNG;
				FormatMeldung_ZxExpert_FR();	
			}
			else //cCAT==CAT0CLEARING 
			{
				TycoMsg.cModus=RESET_ABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);//
			}	
		}
	}
	
	//CAT3
	if(cCAT==CAT3 || cCAT==CAT3CLEARING )
	{
		//CommTxString(COM1, "CAT3");//
		if( szBuffer[1]=='E' || !strncmp(&szBuffer[0],"ZPPP",4) )//Abschaltung FBF
		{                    			
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncat(TycoMsg.szGruppe,&szBuffer[33],6);
			TycoMsg.szGruppe[0]='A';
			strncpy(TycoMsg.szMelder,"000",3);
			if(cCAT==CAT3)
			{
				TycoMsg.cModus=SET_ABSCHALTUNG;
				FormatMeldung_ZxExpert_FR();	
			}
			else //cCAT==CAT3CLEARING 
			{
				TycoMsg.cModus=RESET_ABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);//
			}	
		}
		//Abschaltung MG
		if( !strncmp(&szBuffer[0],"MGR ",16) || !strncmp(&szBuffer[0],"Befehl ",18) || !strncmp(&szBuffer[0],"Skupina vypnuta",15) || !strncmp(&szBuffer[0],"Cast skup. Vypnuta",18)|| !strncmp(&szBuffer[0],"Zone ",17) )
		{ 
			strncpy(TycoMsg.szGruppe,"000000",6);
			//TycoMsg.szGruppe[6]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncpy(TycoMsg.szMelder,"000",3);

			if(cCAT==CAT3)
			{
				TycoMsg.cModus=SET_ABSCHALTUNG;
				//Gruppenmeldung?
				if(!strncmp(&szBuffer[0],"MGR teilw. abgesch.",19) )//Gruppenmeldung
				{
					//CommTxString(COM1, "\tSeparate Gruppenabschaltung1: nix ueberschreiben!");//
					TycoMsg.arUSE[0]='G'; //einen Marker setzen dass Gr normal geloescht kann-> unten auswerten//SH241128 TODO
					SuchItem=SuchMsg(TycoMsg, FirstMessage);//eigentlich alle in einer Liste -> nicht AnfangAlarm... setzen
					if (SuchItem != NULL)
					{
						//CommTxString(COM1, "EinelMeldung gibts: return");//CommTxString(COM1, TycoMsg.szText1);//
						if(SuchItem->cModus==SET_ABSCHALTUNG)
						{
							//CommTxString(COM1, "   EinelMeldung gibts - nix tun");//
							return;//Einzelmeldung nicht ueberschreiben
						}
						else if(SuchItem->cModus==RESET_ABSCHALTUNG)//Löschmeldung noch nicht im RedBus verteilt
						{
							//CommTxString(COM1, " Loeschmeldung noch unterwegs... ->Update");//
							FormatMeldung_ZxExpert_FR();//weiter
						}
						//return;//Einzelmeldung nicht ueberschreiben //SH241218 allgem raus
					}
					else
					{
						//CommTxString(COM1, "GrMeldung neu:");CommTxString(COM1, TycoMsg.szText1);CommTxString(COM1, TycoMsg.szText2);//
						FormatMeldung_ZxExpert_FR();
					}
				}
				else//Einzelmeldung
					FormatMeldung_ZxExpert_FR();
			}
			else //cCAT==CAT3CLEARING 
			{
				TycoMsg.cModus=RESET_ABSCHALTUNG;
				MsgDelete(TycoMsg, sSrcBmz);//
			}	
		}
	}
	
	//SYSTEM Störungen setzen
	if(cCAT==CAT4)
	{         
		if(!strncmp(&szBuffer[28],"000",3))
		{
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncat(TycoMsg.szGruppe,&szBuffer[33],6);
			TycoMsg.szGruppe[0]='S';
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_SYSTEMSTOERUNG;
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();
		}
		else
		{
			strncpy(TycoMsg.szGruppe,"000000",6);
			//TycoMsg.szGruppe[6]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			//TycoMsg.szGruppe[8]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			TycoMsg.szGruppe[0]='S';
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_SYSTEMSTOERUNG;
			for(i=0;i<=11;i++)if(TycoMsg.szGruppe[i]==0x20)TycoMsg.szGruppe[i]=0x30;//SH20150417 falls Leerzeichen in Gruppe durch 0 ersetzen
			FormatMeldung_ZxExpert_FR();
		}		
	}  
	
	//Feuer Alarm  Element nicht in Ringleitung
	if(cCAT==CAT8 && (!strncmp(&szBuffer[20],"Mgr",3)))// || !strncmp(&szBuffer[20],"Skup",4)))
	{
	 	//CommTxString(COM1, "CAT8");//
		if(!strncmp(&szBuffer[28],"000",3))
 		{
			//TycoMsg.szGruppe[0]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncat(TycoMsg.szGruppe,&szBuffer[33],6);
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_ALARM;
			FormatMeldung_ZxExpert_FR();
		}         
	 	else
 		{
			strncpy(TycoMsg.szGruppe,"000000",6);
			//TycoMsg.szGruppe[6]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[25],2);
			//TycoMsg.szGruppe[8]='\0';
			strncat(TycoMsg.szGruppe,&szBuffer[28],3);
			strncpy(TycoMsg.szMelder,"000",3);
			TycoMsg.cModus=SET_ALARM;
			FormatMeldung_ZxExpert_FR();
		}
	}
}



void MakeMelderFilenet_tyco(void)
{
	memset(TycoMsg.szGruppe,0,sizeof(TycoMsg.szGruppe));
	memset(TycoMsg.szMelder,0,sizeof(TycoMsg.szMelder));
	strncpy(TycoMsg.szGruppe,"000000",6);
	//TycoMsg.szGruppe[6]='\0';
	
	strncat(TycoMsg.szGruppe,&szBuffer[25],2);
	strncat(TycoMsg.szGruppe,&szBuffer[28],3);
				
  TycoMsg.szMelder[0]=szBuffer[32];
	TycoMsg.szMelder[1]=szBuffer[33];
	TycoMsg.szMelder[2]=szBuffer[34];
  //CommTxString(COM1, "\n\rMelderFilenet:");//
	
	if(cCAT==CAT8)
		{
			TycoMsg.cModus=SET_ALARM;
		 	FormatMeldung_ZxExpert_FR();
		}  
	if(cCAT==CAT4)
		{
		 	TycoMsg.cModus=SET_STOERUNG;
		 	FormatMeldung_ZxExpert_FR();		
		}	    
	if(cCAT==CAT0CLEARING)
		{
		 	TycoMsg.cModus=RESET_STOERUNG;
		 	MsgDelete(TycoMsg, sSrcBmz);
		}	                   
} 

//=Meldung in TycoMsg +Text1 -> AddMsg
void FormatMeldung_ZxExpert_FR(void)
{
	memset(TycoMsg.szText1,0,sizeof(TycoMsg.szText1));
	memset(TycoMsg.szText2,0,sizeof(TycoMsg.szText2));
	memset(TycoMsg.szText3,0,sizeof(TycoMsg.szText3));
	memset(FreierComp.szGruppe,0,sizeof(FreierComp.szGruppe));
	memset(FreierComp.szMelder,0,sizeof(FreierComp.szMelder));
  ZeitAusDatagr();
	//TycoMsg.szText1[0] = '\0';
	//TycoMsg.szText2[0] = '\0';
	strncpy(FreierComp.szGruppe,TycoMsg.szGruppe,11);
 	strncpy(FreierComp.szMelder,TycoMsg.szMelder,3);
//	if( GetJumper() & JP15)                             // TYCO MODUS
	 
  if(AnzeigeTycoModus)                             // TYCO MODUS
	{
		if(CheckMGr())//nur Zahlen, oder Punkt
		{
			if( (BMZART==ONEBMZ) || (BMZART==LOZONE) || (BMZART==FILENET) )
				Format5_2(&TycoMsg);//SH240822
 			BMZART=0xff;
  	}
	 	else
 		{
 			//fb20(TycoMsg.szText1);// immer
 		}
	}
	else     // !JP11 - Standard Anzeige nach DIN -----------------------------------------------------------------
	{
		//CommTxString(COM1, "\r--P&P-Text--\r");//debug
		if(CheckMGr())//nur Zahlen oder Punkt
			Format5_2(&TycoMsg);//SH240822
 		else
 		{
 	 		//strncat(TycoMsg.szText1,"          ",10);
 		}
	}	 	
 TextAusDatagr();
  if(false==MsgAdd(TycoMsg, sSrcBmz) )//SH241204
  	MsgUpDate(TycoMsg, sSrcBmz);
}


int CheckMGr(void)
{
	uint8_t i;
	for(i=0;i<11;i++)
	{
		if(TycoMsg.szGruppe[i] != '.')																						//kein Punkt
			if(((TycoMsg.szGruppe[i] >= 0x41) &&  (TycoMsg.szGruppe[i] <= 0x5A)) ||	//Grossbuchstaben
				((TycoMsg.szGruppe[i] >= 0x61) &&  (TycoMsg.szGruppe[i] <= 0x7A))		||//Kleinbuchstaben
				((TycoMsg.szGruppe[i] == 0x20)) )																			//Leerzeichen
	 				return(0);
	}
	return(1); //nur Zahlen, Steuerzeichen oder Punkt drin
}

//Text1 und Text2 füllen aus Tel oder speziell
void TextAusDatagr(void)//SH240822 anders als SM3
{
	//Bsp Zeile2:         Meldertext?         Gruppentext         Meldertext
	//0000000000111111111122222222223333333333444444444455555555556666666666777777777
	//0123456789012345678901234567890123456789012345678901234567890123456789012345678
	//                                        Meldergruppe 02     Hand_rechts_abcdef
	//                    BHKW                BHKW Leitstand      Leitstand
	//Gruppentext:Zeile2[40...59] => szBuffer[121...140?]	20Zeichen => Zeile2
	//Meldertext: Zeile2[60...78		=> szBuffer[141...159]	19Zeichen	 => Zeile3
	//Meldertext?:Zeile2[20...39		=> szBuffer[101...120]	19Zeichen	 => ungenutzt
	char szGruppenText[21];
	 //char szMelderText1[21];
	char szMelderText2[21];
	memset(szGruppenText,0,sizeof(szGruppenText));
	//memset(szMelderText1,0,sizeof(szMelderText1));//
	memset(szMelderText2,0,sizeof(szMelderText2));

	ReplaceUmlautTyco(szGruppenText, &szBuffer[121],20);//[121...
	ReplaceUmlautTyco(szMelderText2, &szBuffer[141],19);//[141...
	//ReplaceUmlautTyco(szMelderText1, &szBuffer[101],20);//[101...

	//CommTxString(COM1, "\tTexteAusTel:");//
	//CommTxChar(COM1, '\t');CommTxString(COM1, szGruppenText);//
	//CommTxChar(COM1, '\t');CommTxString(COM1, szMelderText1);//
	//CommTxChar(COM1, '\t');CommTxString(COM1, szMelderText2);//

	fb20(TycoMsg.szText1);//egal ob Melder 1-3stellig
 	switch(TycoMsg.cModus)
  {
   		case SET_ALARM		:
   		case SET_VORALARM :
   		case SET_TECHALARM:
   												if(TycoMsg.cModus==SET_ALARM)strncat(&TycoMsg.szText1[9],s_feuer_12[currentLanguage],11);
   												if(TycoMsg.cModus==SET_VORALARM)strncat(&TycoMsg.szText1[9],s_voralarm_12[currentLanguage],11);
   												if(TycoMsg.cModus==SET_TECHALARM)strncat(&TycoMsg.szText1[9],s_techalarm_12[currentLanguage],11);
   												TycoMsg.szText1[20]=0;
													strncpy(TycoMsg.szText2, szGruppenText,20);//Gruppentext
													strncpy(TycoMsg.szText3, szMelderText2,20);//Meldertext
   	                     	break;
   	  case SET_STOERUNG	:	
   	  case SET_SYSTEMSTOERUNG			:	
   	  										strncat(&TycoMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);     // 9
    	                    TycoMsg.szText1[20]=0;
													strncpy(TycoMsg.szText2, szGruppenText,20);//Gruppentext
													strncpy(TycoMsg.szText3, szMelderText2,20);//Meldertext
    	                    /*
    	                    if(!strncmp(TycoMsg.szGruppe,"000000KANAA",11))
		 												if(!strncmp(TycoMsg.szMelder,"000",3))
		 														{
		 														 	//TycoMsg.szText2[0]='\0';
		 														 	strncpy(TycoMsg.szText2,"Kanal 1             ",20);
		 													 	}         	       
   	            					if(!strncmp(TycoMsg.szGruppe,"000000KANAB",11))
		 													if(!strncmp(TycoMsg.szMelder,"000",3))
		 														{
		 														 	//TycoMsg.szText2[0]='\0';
		 														 	strncpy(TycoMsg.szText2,"Kanal 2             ",20);
		 													 	}
		 											*/
   	                     	break;
			case SET_ABSCHALTUNG	:	
			case SET_SYSTEMABSCHALTUNG	:	
													strncpy(&TycoMsg.szText1[9],get_s_abschaltung(LEN_12),11);
													TycoMsg.szText1[20]=0;
													if((!strncmp(&szBuffer[0],"MGR teilw. abgesch.",19))|| (!strncmp(&szBuffer[0],"Cast skup. Vypnuta",18))|| (!strncmp(&szBuffer[0],"Zone part. HS",13)) )//TODO FR
													{
														ReplaceUmlautTyco(TycoMsg.szText2, &szBuffer[0],20);//Zeile2 "Mgr teilweise abgeschaltet"
														TycoMsg.szText2[20]=0;
														strncpy(TycoMsg.szText3, szGruppenText,20);//Gruppentext
													}
													else
													{
														strncpy(TycoMsg.szText2, szGruppenText,20);//Gruppentext
														strncpy(TycoMsg.szText3, szMelderText2,20);//Meldertext
													}
			                    break;
     	default						:
     											//CommTxString(COM1, "\tcModus?? RESET_...?");//
     											printDbgLevelInt(DebugBmzIfWarning, "ERR Meldung Modus Unbekannt:", TycoMsg.cModus, 3);
     											//strncat(TycoMsg.szText1,"         ",10);
     											//strncpy(TycoMsg.szText2,"                    ",20);
     											break;
  }
 	//CommTxString(COM1, "\tTxt1     :");for(i=0;i<20;i++)CommTxChar(COM1, TycoMsg.szText1[i]);//
	//CommTxString(COM1, "\tTxt2     :");for(i=0;i<20;i++)CommTxChar(COM1, TycoMsg.szText2[i]);//
	//CommTxString(COM1, "\tTxt3     :");for(i=0;i<20;i++)CommTxChar(COM1, TycoMsg.szText3[i]);//

	fb20(TycoMsg.szText1);//sinnlos
 	fb20(TycoMsg.szText2);
 	fb20(TycoMsg.szText3);
}

//--------------------------------------------
void OnTimerBMZ(void)//alle 1sec
{
	//BMZ_TimeTick++;

	if (TimeOutTick < 135)			// Leitungsstoerung
			TimeOutTick++;					//bei jedem enpf. Zeichen: =0

	if( (TimeOutTick > 15) && CountBuffer)				//Timeout Datagramm(5sec immer noch gelegentlich hätte ausgewertet koennen)
	{
		//CommTxString(COM1, "\tTIMEOUT Datagramm :");CommTxChar(COM1, cCAT);CommTxString(COM1, szBuffer);//
		printDbgLevel(DebugError, "TIMEOUT Datagramm :",szBuffer);
		ResetBuffer();
		cCAT=0xff;

	}

	if (TimeOutTick > 130)			// Leitungsstoerung nach 130s
		LeitungsstoerungOn();		//nur einmalig in LeitungsstoerungOn()
	else
		LeitungsstoerungOff();		
} 	
//-------------------------------------------- Zeit aus Telegramm extrahieren
void ZeitAusDatagr(void)
{
  char offset = 0;
  TycoMsg.TimeStamp = 0;
  //strcpy(TycoMsg.szText3, "01.01.1970 00:00");
  char szBmzTime[17] = "01.01.1970 00:00";
  if (szBuffer[63] == ':') offset = 1;

  if ((szBuffer[62+offset] == ':') && (szBuffer[65+offset] == ':') && (szBuffer[72+offset] == '-') && (szBuffer[76+offset] == '-'))
  {
    szBmzTime[0] = szBuffer[70+offset];
    szBmzTime[1] = szBuffer[71+offset];
    //Tyco_Parse.szText3[2] = '.';
    /*if      (!strncmp(&szBuffer[73+offset], "Jan",3))
    { strncpy(&szBmzTime[3], "01.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Feb",3))
    { strncpy(&szBmzTime[3], "02.20", 5); }
    else if (szBuffer[73+offset] == 'M' && szBuffer[75+offset] == 'r')
    { strncpy(&szBmzTime[3], "03.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Apr",3))
    { strncpy(&szBmzTime[3], "04.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Mai",3))
    { strncpy(&szBmzTime[3], "05.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Jun",3))
    { strncpy(&szBmzTime[3], "06.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Jul",3))
    { strncpy(&szBmzTime[3], "07.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Aug",3))
    { strncpy(&szBmzTime[3], "08.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Sep",3))
    { strncpy(&szBmzTime[3], "09.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Okt",3))
    { strncpy(&szBmzTime[3], "10.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Nov",3))
    { strncpy(&szBmzTime[3], "11.20", 5); }
    else if (!strncmp(&szBuffer[73+offset], "Dez",3))
    { strncpy(&szBmzTime[3], "12.20", 5); }
    else { szBmzTime[0] = 0; return;}
    */
    //SH241128 neu: TODO andere Sprachen?
   	if      (!strncmp(&szBuffer[73+offset], "Jan",3))strcpy(&szBmzTime[3], "01");
    else if (!strncmp(&szBuffer[73+offset], "Feb",3))strcpy(&szBmzTime[3], "02");
    else if (szBuffer[73+offset] == 'M' && szBuffer[75+offset] == 'r')strcpy(&szBmzTime[3], "03");//Mär
    else if (!strncmp(&szBuffer[73+offset], "Apr",3))strcpy(&szBmzTime[3], "04");
    else if (!strncmp(&szBuffer[73+offset], "Mai",3))strcpy(&szBmzTime[3], "05");
    else if (!strncmp(&szBuffer[73+offset], "Jun",3))strcpy(&szBmzTime[3], "06");
    else if (!strncmp(&szBuffer[73+offset], "Jul",3))strcpy(&szBmzTime[3], "07");
    else if (!strncmp(&szBuffer[73+offset], "Aug",3))strcpy(&szBmzTime[3], "08");
    else if (!strncmp(&szBuffer[73+offset], "Sep",3))strcpy(&szBmzTime[3], "09");
    else if (!strncmp(&szBuffer[73+offset], "Okt",3))strcpy(&szBmzTime[3], "10");
    else if (!strncmp(&szBuffer[73+offset], "Nov",3))strcpy(&szBmzTime[3], "11");
    else if (!strncmp(&szBuffer[73+offset], "Dez",3))strcpy(&szBmzTime[3], "12");
    else 		{ szBmzTime[0] = 0; return;}//err kein Monat gefunden
   	strcpy(&szBmzTime[5], ".20");//Jahr  Tausend+Hundert
    szBmzTime[8] = szBuffer[77+offset];//Jahr Zehn
    szBmzTime[9] = szBuffer[78+offset];//Jahr Eins
    strncpy(&szBmzTime[11], &szBuffer[60+offset], 5);//Uhrzeit
    //TycoMsg.TimeStamp=SetFatTime(szBmzTime);
    // normale Meldung
    TycoMsg.TimeStamp = GetUxTimeFromStr(szBmzTime);//Msg in Pipeline
    /* reines Zeittelegramm: Zeit uebermitteln
    {
    	tmUnix_t uxTimestamp = GetUxTimeFromStr(szBmzTime);
    	SetTimeFromBMZ(uxTimestamp);
    }
    */

   }
}
/* SH260515 bereits in if_BMZ_AlterRedbus.c
//---------------------------------------------------------------------
void ReplaceUmlautTyco(char *pCharOut,char *pCharIn, uint8_t Count)//Umlaute bei TycoAExpert nicht ANSI //SH240603
{
	unsigned char i=0;

	//CommTxChar(COM1, '\t');//
	for(i=0;i<Count ;i++)
	{
		//CommTxChar(COM1, *pCharIn);//
		switch(	*pCharIn)
		{
			//orginal in Datagramm
			case 0x84: 	//SH250225 wenn schon richtig
			case 0xE4:	*pCharOut=0xE4;	break;//ae=E4
			case 0x94:
			case 0xF6:	*pCharOut=0xF6;	break;//oe=0xF6
			case 0xFC:
			case 0x81: 	*pCharOut=0xFC;	break;//ue=0xFC
			case 0xDF:
			case 0xe1: 	*pCharOut=0xDF;	break;//sz=0xDF
			case 0xC4:
			case 0x8E: 	*pCharOut=0xC4;	break;//AE=0xC4
			case 0xD6:
			case 0x99: 	*pCharOut=0xD6;	break;//OE=0xD6
			case 0xDC:
			case 0x9A: 	*pCharOut=0xDC;	break;//UE=0xDC
			default: 		if((*pCharIn > 0x7F) || (*pCharIn < 0x20) )  *pCharOut=0x20;//nicht darstellbare Zeichen auch franzoesisch/CZ/... TODO
							 	 	else *pCharOut=*pCharIn;//alle anderen Zeichen lassen
		}
		pCharIn++;pCharOut++;
	}
}
*/
/*TODO Sammeltext in untersch Sprachen:
(!strncmp(&DATEN[0],"ÜE Abschaltung FBF",17) || !strncmp(&DATEN[0],"ZPPP Vypnuti z OPPO",19)))		//Abschaltung ÜE FBF
(!strncmp(&DATEN[0],"ÜE Einschaltung FBF",18) || !strncmp(&DATEN[0],"ZPPP Zapnuti z OPPO",19)))		//Zuschaltung ÜE FBF

(!strncmp(&DATEN[0],"ALARMWEITERL. AUS ",18)                                                  		// neu Profile ÜE FBF
(!strncmp(&DATEN[0],"ALARMWEITERL. EIN ",18)                                                   		// neu Profile Zuschaltung ÜE FBF

(!strncmp(&DATEN[0],"ÜE Absch. Zentrale",17) || !strncmp(&DATEN[0],"ZPPP Vypnuti z ustr",19)))		//Abschaltung ÜE Zentrale
(!strncmp(&DATEN[0],"ÜE Einsch. Zentrale",18) || !strncmp(&DATEN[0],"ZPPP Zapnuti z ustr",19)))		//Zuschaltung ÜE Zentrale

(!strncmp(&DATEN[0],"Brandfallstrgn. ab",18) ))//|| !strncmp(&DATEN[0],"Pozarni ovlad. VYP",18)))	//Abschaltung Brandfallsteuerungen FBF
(!strncmp(&DATEN[0],"Brandfallstrgn. ein",19) ))//|| !strncmp(&DATEN[0],"Pozarni ovlad. ZAP",18)))//Zuschaltung Brandfallsteuerungen FBF

(!strncmp(&DATEN[0],"Alarmierung AUS",15) ))//|| !strncmp(&DATEN[0],"Popl. vystup Vypnut",19))) 	//Abschaltung Akustik FBF
(!strncmp(&DATEN[0],"Alarmierung EIN",15) ))//|| !strncmp(&DATEN[0],"Popl. vystup Zapnut",19)))		//Zuschaltung Akustik FBF

(!strncmp(&DATEN[20],"Mgr",3)  ) || !strncmp(&DATEN[20],"Zone",4) ))|| !strncmp(&DATEN[20],"Skup",4)))

(strncmp(&DATEN[0],"MGR abgeschaltet",16) || !strncmp(&DATEN[0],"Befehl Abschaltung",18)
	||!strncmp(&DATEN[0],"Skupina vypnuta",15) || !strncmp(&DATEN[0],"Zone hors-service",17)))

(strIn(DATEN,"MGR eingeschaltet") || !strncmp(&DATEN[0],"Befehl Einschaltung",19)
	||!strncmp(&DATEN[0],"Skupina zapnuta",15) || !strncmp(&DATEN[0],"Cde remise ES",13)))

(!strncmp(&DATEN[0],"MGR teilw. abgesch.",19) ))
	|| !strncmp(&DATEN[0],"Cast skup. Vypnuta",18)	|| !strncmp(&DATEN[0],"Zone part. HS",13)))
*/


#endif//ifdef BMZ_
