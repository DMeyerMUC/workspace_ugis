/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_D100.c                                            */
/*  DATE        :11.02.2008                                            */
/*  DESCRIPTION :Auswertung Siemens Schnittstelle Bacnet               */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             	     */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*	SH200723 Ver. "l" stTelFuerFat_D100() überarbeitet erst alte Msg löschen dann Absch erstellen*/
/*						MakeStandardMelder_D100() 9stellige MGr in Format 9/2 erstellt(nicht 11/2)
/*  SH211011 Abschaltung steuert AL+St hinzu(eigentlich bei Erstellen der Msg auch seit 200723 drin)
/*  SH220225 Ver."9m" Variablennamen geaendert, Test Revision=82 oder 81?       */
/*  SH250925-251013 Neuanpassung nach Protokollbeschreibung (kaum was übrig aus SM3 Ver. 9m_2508xx)
 * 	SH261016 in Syscon "Absch steuert AL/St weggefallen-als Funktion bei Sigma eingebaut vor MsgAdd
 * 	SH261029 "Neuer Standard" Text immer Zeile2-3
 */
/***********************************************************************/ 

/*TODO in SM4:
- pruefen ob Delay vor Antwort senden an BMZ noetig
- Wenn Datagramm nicht verstanden(keine gueltige ... -> kein debug, markiert mit ???
- einige Fehlermeldungen ohne debug(ungueltiges Datagrammende...) markiert mit ERR
-> noch ohne FBF-LED/Tasten weil kein SM4-KM
*/
#include "init.h"
#ifdef BMZ_Sigmasys

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BMZ_Sigmasys.h"
#include "hardware.h"
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "meldungen.h"
#include "control.h" //#define ALARM, BMZF, TBF... frueher BMZ_Profisys.h bzw. control.h bzw. bmz.h
#include "syscon.h"
#include "timeUTC.h"
#include "strings.h"
#include "display.h"
#include "anzeige.h"
#include "frontend.h"
//#include "control.h"//SET_... RESET_... getrennt

//-----------------------------------------------------------------------
com_t COM_BMZ = COM0;
unsigned char m_Timer_BMZ;	
uint16_t BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
uint16_t HB_TimeTick;	  	// Timer fuer die Alive Meldung
uint16_t TimeOutTick;			// Timer fuer Leitungsstoerung
unsigned char HB_send;				// true ==> Heartbeat senden
unsigned char m_Timer_BMZ;
const unsigned char sigb[]={0x02,0x06,0x04,0xbe,0x11,0x00,0x03,0xae};		
const unsigned char in[]={0x02,0x10,0x0e,0xbe,0x11,0x01,0x00,0x80,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x03,0x32};
unsigned char szDatagramm[255];//Datagrammlen max. 251Byte
uint8_t CountDatagramm;
uint8_t SCI_Start=1;//Init: bei ersten Empfangszeichen sigb[] senden
bool Flag_9Stellig=false;//Anzeige nach DIN: 5/2 (sonst Gr=9stellig)
struct MELDUNG D100Msg;

#pragma section DeviceInfo	//
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="SIEM ";		// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="SIGM ";		// 9..13  ID Zentrale ID Zentrale: Tyco RBus
const unsigned char devVer[1]  ="a";			  // 14..15 ID Interface Version (alte Gen = "l")
const uint8_t LicenceBmzBit = 18;			 			// 15     Bit in der Lizenzierung SH260727 Bit18
#pragma section

//Prototypen
static void IstTelFuerFat_D100(void);
static void Adr2GruppeMel( uint8_t *pAdr, uint8_t NrKreis);//Ard. aus Datagramm -> Msg.szGruppe und Msg.szMelder(bei nicht-Melderbezogen: fertige Gruppe+Adr)
static void TelText2Msg(char *TelText);//Format5_2 + ABSCHALTUNG + Text in Text1-3
static void ConvertTime(char *sTelTime, bool TimeStamp);
static void fnNummernKreis(char *szNummernKreis,uint8_t cNrKrs );//Bei Systemmeldungen(NrKreis != 0x11) tel_NrKreis -> fertige Gruppe in Pointer
void FbfTasten2BMZ(void);//z.Zt nur Summer ab aus FBF-Arr ausfuehren
bool CheckLogicSpecial(struct MELDUNG NewMsg);//return: true=Meldung erstelen | false=Meldung ignorieren SH261016

//-----------------------------------------------------------------------
void InitBMZInfo(void)	 			// Meldungen fuer Programmstart Initialisieren
{
	strcpy(szBMZTyp,"SIEMENS D100        ");
	//strcpy(szAnpassung,"????????"); 	// SASIGM1c
}
//-----------------------------------------------------------------------
void OnTimerBMZ(void)				// Timer jede Sekunde
{ 
	BMZ_TimeTick++;
	if (TimeOutTick < 25)			// Leitungsstoerung
			TimeOutTick++;

	if (TimeOutTick > 20)			// Leitungsstoerung
		LeitungsstoerungOn();
	else
		LeitungsstoerungOff();		
} 
//-----------------------------------------------------------------------
void InitBMZ(void)
{
	//NoAlOnOff=true;//Ab steuert AL SH261015 raus in letzten SysconPro entfallen
	//NoStOnOff=true;//Ab steuert St SH261015 raus in letzten SysconPro entfallen

	BMZ_TimeTick = 0;
	HB_TimeTick = 0;
	TimeOutTick = 0;
	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 		// Timer alle sec
	InitCom(COM_BMZ,br4800,paEven,db8,sb1);  				// Schnittstelle initialisieren		
	InitMsg(&D100Msg);	
	InitBMZInfo();
}
//-----------------------------------------------------------------------
void ProcessBMZ(void)
{
	/*Datagramm 02 len typ ident vers ...Nachricht... 03 cs
	 * Datagrammlaenge = len+2
	 * Checksum: nach 02 ...bis inkl. 03: CS^=c
	 */
	unsigned char c;
	static bool Aufzeichnung=false;//Aufzeichnung laeuft
	static char CS_Calc=0;//CS gerechnet

	/*
	DatagrLen			Datagrammlaenge
	Flag_Tel=1	Datagrammaufzeichnung in buffer[] laeuft
	Flag_len=1	Datagrammlaenge wurde uebermittelt -> abspeichern in
	Flag_CS		CS zu berechnen
	*/

	//Timeout Datagramm
	if( (TimeOutTick>1)&& Aufzeichnung)
	{
		//CommTxString(COM1, "\tERROR Data Timeout");//
		//Init:
		Aufzeichnung=false;
		CountDatagramm=0;
		CS_Calc=0;
	}

	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))	
	{ 
		TimeOutTick = 0;//LtgStoe BMZ jedes Zeichen

		if(Aufzeichnung)//erst nach 02 ...
		{
			//CommTxChar(COM1, c);//
			szDatagramm[CountDatagramm++]=c;

			//Datagr. voll
			if((CountDatagramm==(szDatagramm[0]+1)) //1.Byte nach 02 = len == voll
					&& (szDatagramm[CountDatagramm-2]==03) )//Ende: ...03 CS
			{
				//CommTxString(COM1, "\t\tDatagramm :");for(i=0;i<CountDatagramm;i++)CommTxChar(COM1, szDatagramm[i]);//
				if(CS_Calc==szDatagramm[CountDatagramm-1])//CS richtig?
				{
					//CommTxString(COM1, "\t CS=OK: send ACK");//
					CommTxChar(COM_BMZ,0x06);//send ACK

					if(szDatagramm[2]==0x2b && szDatagramm[3]==0xba && szDatagramm[4]==0x01)	 //Wiederanlauf empfangen 02 2D 2B BA 01 01 BB 3B...
					{
						//Byte9: Wiederanlaufgrund
						//CommTxString(COM1, "\t send in[]");//
						CommTxArr(COM_BMZ, (uint8_t *)in, sizeof(in));//send Antwort auf Anlaufdatagramm
						//CommTxString(COM1, "\t\t---ZENTRALENRESET---\t");//
						ZentralenReset();
						SCI_Start=0;//fertig
					}
					else
						IstTelFuerFat_D100();//auswerten
				}//CS richtig
				else//CS falsch
					CommTxChar(COM_BMZ,0x15);//send NAK

				//Init:
				Aufzeichnung=false;
				CountDatagramm=0;
				CS_Calc=0;
			}

			//CS nebenbei rechnen Datagr[1]...inkl 0x03) = nach 02 -> inkl 03
			CS_Calc^=c;//02... bereits in Arr bei start

			//ERROR:
			if( (CountDatagramm>254)//Ueberlauf
			|| (CountDatagramm>(szDatagramm[1]+2)) )//uebervoll (in Datagramm kann auch 03 kommen ohne Ende)
			{
				//CommTxString(COM1, "\tERROR Datagr");//
				Aufzeichnung=false;
				CountDatagramm=0;
				//CoutText=0;
				CS_Calc=0;
			}
		}//Aufzeichnung

		//keine Aufzeichnung aber...
		else if(SCI_Start==1) //erstes Zeichen von BMZ: Init[] senden
		{
			CommTxArr(COM_BMZ, (uint8_t *)in, sizeof(in));//send Antwort auf Anlaufdatagramm
			SCI_Start=2;
		}
		else if(c == 0x02)//Anfang Datagramm 0x02...
		{
			//CommTxString(COM1, "\t\tDatagrammstart:");CommTxChar(COM1, 0x02);//
			memset(szDatagramm,0,sizeof(szDatagramm));
			CountDatagramm = 0;//unnoetig
			CS_Calc=0;//unnoetig
			Aufzeichnung=true;
			//szDatagramm[CountDatagramm++]=c; nicht aufzeichnen sonst DatenByte in Peschreibung immer +1
		}
		else if(c==0x06)
			nop();//CommTxString(COM1, "\tACK empf");//
		else if(c==0x15)
			nop();//CommTxString(COM1, "\tERROR: NAK empf");//
		else if(c==0x05)//Poll
		{
			if(SCI_Start==2)//erster Poll
			{
				CommTxArr(COM_BMZ, (uint8_t *)sigb, sizeof(sigb));//
				SCI_Start=0;//fertig
			}
			else
			{
				//CommTxString(COM1, "\t0x05 RX->TX Ruhepolling");//
				TimeOutTick = 0;//LtgStoe BMZ
				CommTxChar(COM_BMZ,0x05);//Pollantwort alle ~300ms
			}
		}
		//else mitten im Datagramm eingeschaltet...
	}
	FbfTasten2BMZ();//z.zT nur Summerab auswerten: Tasten ueber KM-Modul
}
//-----------------------------------------------------------------------
void IstTelFuerFat_D100(void)
{	
	/*
	szDatagramm[8]	Ereignistelegrammart(11=Meldungstelegramm(AL/ST/Rev...), 13=Befehlsrückmeldung(Abschaltung/Zuschaltung), 14=Zustandstelegramm
	szDatagramm[9]	Kriterium/Befehlscode(0=Ruhe,1=Alarm, 2=Meldung,4=Vorwarnung,6=Rückstellen, 8=Stö,10=Voralarm,40=Wartungsanforderung,82=Inspektionsmeld)
	szDatagramm[28]	Nummernkreis (11=Meldegruppe, 20=??, 21=Raeumungsalarm, 22,23,27=AE, 31=UeE, 32=Alarmierung, 41=Kernziele(Loop?), 43=Netz/BAtt, 44=Leitung(Sigmanet?)
	*/
	//Word: 1.Byte=LOW; 2.Byte=H!!
	uint8_t i=0, j=0;
	Flag_9Stellig=false;//Anzeige 5/2
	InitMsg(&D100Msg);	
	strcpy(D100Msg.szGruppe,"00000000000");
	strcpy(D100Msg.szMelder, "000");
	//              02        szDatagramm[-1] Start nicht aufgezeichnet
	//uint8_t  tel_Len= 			szDatagramm[0];//TelegammLen
	//uint8_t  tel_Len= 			szDatagramm[1];//DatenLen(??) = TelegrammLen-2
	uint8_t  tel_Typ = 			szDatagramm[2];//Telegammtyp = 0xBA=GMA->FG
	uint8_t  tel_ID =				szDatagramm[3];//Telegrammidentifikation = 0x03 = Ereignistelegramm
	//uint8_t  tel_Version =	szDatagramm[4];//
	//uint8_t  tel_BearbInfo =szDatagramm[7];//Bearbeitungsinfo: B1=Ereign.aktuell anzeigen | B3=Beh.als Einzelelement
	uint8_t  tel_Art = 			szDatagramm[8];//Telegrammart = 0x11 = Meldungstelegramm | 0x14=Zustandstelegr. | 0x13=Befehlsrückm. positiv
	uint16_t tel_Kriterium= 0;//szDatagramm[9-10] Kriterium: Alarm, Stoe, Absch...
					 tel_Kriterium|=szDatagramm[10]<<8;//
					 tel_Kriterium|=szDatagramm[9];//
	//uint8_t  tel_Prio =		szDatagramm[21];// 00=hoechste Prio
	//uint8_t  tel_Zusatzinfo=szDatagramm[27];//B0=org.Adr.; B4=phys.Adr
	uint8_t  tel_NrKreis =  szDatagramm[28];//Block, Bereich, Gruppe...
	//uint8_t  tel_Adr =		szDatagramm[29-34];//Adresse 6Byte
	//uint8_t  tel_BearbInfo=szDatagramm[42];//Bearbeitungsinfo: B0=QuittPflicht, B1=quittiert, B2=Rueckstellpfl., B3=Sprechmelder, B4=Pulsmelder, B5=Zentralereign, B6=KunkurrierendeAnz., B7=privilegiertesereign
	//uint8_t  tel_ProjAdr =szDatagramm[49-54];//projektierte Adresse 6Byte
	uint16_t tel_KennungST =0;//szDatagramm[55-56]Kennung Sonderteile: B0=fteierText, B1=Text1-3, B2=DatZeit, B3=Klartext, B6=EreignAdr2
					 tel_KennungST =szDatagramm[56]<<8;
					 tel_KennungST|=szDatagramm[55];
	char tel_szText[40];
	char tel_DatumZeit[7];//="250201123059";//01.02.2025 12:30:59
	unsigned char *pStartSonderteil=NULL;
	//char szNummernKreis[7]="000000";



	//BMZ->FAT und Ereignistelegramm
	if(tel_Typ != 0xBA)//szDatagramm[2]
	{
		//CommTxString(COM1, "\t ???unklarer Typ:");CommTxChar(COM1, tel_Typ);//
		return;
	}
	if(tel_ID==01)//Wiederanlaufaufforderung
	{
		/*   00 01 02 03 04  05 06  07      08       09    10 11 12 13
		* 02 2D 2B BA 01 01  BB 3B  51      03       02    03 20 02 01 07 00 02 02 BB BB BB BB 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 0F 00 00 03 47
		*          Ty ID Ver BredNr NrKreis Befugnis Grund
			Weideralaufgrund:
			00 gehende Stoe
			01 Datenverlust in GMA
			02Datenverlust nach Stoe
			03Aenderung Zustaendigkeit
			04 Neustart GMA
		*/
		return;
	}
	if(tel_ID==0xC2)
	{
		/*unklar kommt zyklisch 1min
		* 02 0A 08 C2 00 01 00 00 40 01 03 83
		*          Ty ID Ver
		*/
		return;
	}
	if(tel_ID != 0x03)//szDatagramm[3]
	{
		//CommTxString(COM1, "\t ???unkklare ID:");CommTxChar(COM1, tel_ID);//
		return;
	}
		//Debug:
		//CommTxString(COM1, "\t   Typ :");CommTxChar(COM1, tel_Typ);//
		//CommTxString(COM1, "\t   ID  :");CommTxChar(COM1, tel_ID);//
		//CommTxString(COM1, "\t   Art :");CommTxChar(COM1, tel_Art);//
		//CommTxString(COM1, "\t   Krit:");CommTxShort(COM1, tel_Kriterium);//
		//CommTxString(COM1, "\t   NrKr:");CommTxChar(COM1, tel_NrKreis);//
		//CommTxString(COM1, "\t   KeST:");CommTxShort(COM1, tel_KennungST);//
		//CommTxString(COM1, "\t   Adr:");for(i=29;i<35;i++)CommTxChar(COM1, szDatagramm[i]);//
		//CommTxString(COM1, "\t   Typ:");CommTxChar(COM1, tel_Typ);//
		//CommTxString(COM1, "\t   Typ:");CommTxChar(COM1, tel_Typ);//


	//Telegrammart -> set cModus
	//szDatagramm[8] = 0x11 = Meldungstelegr.
	if(tel_Art==0x11)
	{
		//CommTxString(COM1, "\t 0x11 Meldungstelegramm");//CommTxChar(COM1, tel_NrKreis);//
		switch(tel_Kriterium)//szDatagramm[9-10]
		{
			case 0x0000: D100Msg.cModus = RESET_MSGALL; break;	//Ruhe
			case 0x0001: D100Msg.cModus = SET_ALARM; break;	//Alarm
			case 0x0002: D100Msg.cModus = SET_TECHALARM; break;	//Meldung
			case 0x0004: D100Msg.cModus = SET_VORALARM; break;	//
			case 0x0008: D100Msg.cModus = SET_STOERUNG; break;	//
			case 0x0010: D100Msg.cModus = SET_VORALARM; break;	//
			//case 0x0040: D100Msg.cModus = SET_; break;	//Wartungsanforderung
			case 0x0082: D100Msg.cModus = SET_REVISION; break;	//Inspektion
			//case 0x0802: D100Msg.cModus = SET_; break;	//Meldung System
			case 0x0808: D100Msg.cModus = SET_SYSTEMSTOERUNG; break;	//Stoerung System
			default: //CommTxString(COM1, "\t ???Meldung E/A unkklare Kriterium:");CommTxShort(COM1, tel_Kriterium);//
							D100Msg.cModus = RESET_MSGALL;//Info-Meldeung
							return;//vorerst nicht bearbeiten / keine Msg erstellen
							break;
		}
	}
	//szDatagramm[8] = 0x13 = Befehlsrückm. positiv
	else if(tel_Art==0x13)
	{
		//CommTxString(COM1, "\t 0x13 Befehlsrm-pos.(Absch/Zusch)");//
		if(tel_NrKreis == 0x11)//Meldegruppenbezogen
		{
			if(tel_Kriterium == 0x0001)	D100Msg.cModus = SET_ABSCHALTUNG;
			else												D100Msg.cModus = RESET_ABSCHALTUNG;
		}
		else//Systemmeldung
		{
			if(tel_Kriterium == 0x008b)
			{
				//CommTxString(COM1, "return - Summer aus von BMZ");//
				FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle 
				summer_pressed();//lokal 
				return;//keine Msg erstellen
			}
			if(tel_Kriterium == 0x0013)
			{
				if( (tel_NrKreis==0x41) && (tel_Kriterium==0x0013) )//Kernziele
				{
					//CommTxString(COM1, "\treturn - SET UHRZEIT");//
					ConvertTime(tel_DatumZeit, false);
					return;//keine Msg erstellen
				}
			}
			if(tel_Kriterium == 0x0001)	D100Msg.cModus = SET_SYSTEMABSCHALTUNG;
			else												D100Msg.cModus = RESET_SYSTEMABSCHALTUNG;
		}
	}
	//szDatagramm[8] = 0x14 = Zustandstelegr.
	else if(tel_Art==0x14)
	{
		//CommTxString(COM1, "\t 0x14 Zustandstelegr(BFS)");//
		//if(tel_Kriterium & 0x0002) = nicht ausgeloest | ==00 = Ansteuereinfl. zurueckgenommen
		if(tel_Kriterium & 0x0001)		D100Msg.cModus = SET_BFSTEUERUNG;
		else if(tel_Kriterium &0x0003 == 0)D100Msg.cModus = RESET_BFSTEUERUNG;//AE zurueckgenommen
		else return;//nix auswerten/erstellen
	}
	else//Unklares Telegramm
	{
		//CommTxString(COM1, "\t ???unkklare Telegrammart:");CommTxChar(COM1, tel_Art);//
		return;
	}




	//Kennung Sonderteile: tel_KennungST = je 1Bit fuer folgende Infos: Texte, Uhrzeit
	memset(tel_szText,0,sizeof(tel_szText));//max. 40Zeichen
	pStartSonderteil = &szDatagramm[57];
	if(tel_KennungST&0x01)//20Byte freier Text(Freier Text ODER Klartext)
	{
		//CommTxString(COM1, "FT20, ");//
		memcpy(tel_szText,pStartSonderteil, 20 );	tel_szText[20]=0;
		pStartSonderteil += 20;
	}
	if(tel_KennungST&0x02)//27Byte Text1(9Byte), Text2(9Byte), Text3(8Byte) +\0 (zwischen Textteilen kein Trennzeichen)
	{
		//CommTxString(COM1, "Text1,Text2,Text3, ");//
		if((tel_KennungST&0x01)==0)//FreierText wichtiger
			{memcpy(tel_szText,  pStartSonderteil, 27 );	tel_szText[27]=0;}
		//-> Leerzeichen raus, Aufteilen in Text1-3 spaeter selber
		pStartSonderteil += 27;
	}
	if(tel_KennungST&0x04)//DatumZeit 6Byte: jjmmtthhmmss
	{
		//CommTxString(COM1, "DatumZeit, ");//
		//tel_DatumZeit ={25,02,01,12,30,59,0};//jjmmtthhmmss: 01.02.2025 12:30:59
		memcpy(tel_DatumZeit,pStartSonderteil, 6 ); tel_DatumZeit[6]=0;
		pStartSonderteil += 6;
	}
	if(tel_KennungST&0x08)//38Byte Klartext
	{
		//CommTxString(COM1, "KT38-if(FT20)ueberschreiben, ");//
		memcpy(tel_szText,pStartSonderteil, 38 );
		pStartSonderteil += 38;
	}
	//CommTxString(COM1, "\t MsgText1:");CommTxString(COM1, tel_szText);//
	//doppelte Leerzeichen raus
	uint8_t TextLen=strlen(tel_szText);
	if(TextLen)
	{
		j=0;//Zaehler Zeichen was geschrieben wird
		for(i=0;i<TextLen;i++)//Zaehler stumpf durch Arr
		{
			tel_szText[j]=tel_szText[i];
			j++;
			if((j>1) &&  (tel_szText[j-2]==' ') && (tel_szText[j-1]==' '))
				j--;//letztes war auch schon Leerzeichen: dieses bei next ueberschreiben
		}
		if(tel_szText[j-1]==' ')
			tel_szText[j-1]=0;
		else tel_szText[j]=0;
	}
	//CommTxString(COM1, "\t MsgText:");CommTxString(COM1, tel_szText);//
	//CommTxString(COM1, "\t MsgDatumZeit:");CommTxString(COM1, tel_DatumZeit);//
	ConvertTime(tel_DatumZeit, true);//DatumZeit in Timestamp der Msg

	//Meldung fertig machen
	Adr2GruppeMel(&szDatagramm[29], tel_NrKreis);//Adr-> szGruppe; bei Systemmeldung: fnNummernKreis():NrKreis -> Systemmeldegr
	TelText2Msg(tel_szText);//je nach Gruppenlaenge und MsgArt "ABSCHALTUNG" oder Text in T1,2,3 hinzu

	//CommTxString(COM1, "\t cMods:");CommTxChar(COM1, D100Msg.cModus);//
	//CommTxString(COM1, "\t szGru:");CommTxString(COM1, D100Msg.szGruppe);//
	//CommTxString(COM1, "\t szMel:");CommTxString(COM1, D100Msg.szMelder);//
	//CommTxString(COM1, "\t Text1:");CommTxString(COM1, D100Msg.szText1);//
	//CommTxString(COM1, "\t Text2:");CommTxString(COM1, D100Msg.szText2);//

	if( (D100Msg.cModus &0xF0)==ADD  )
		if(CheckLogicSpecial(D100Msg))//SH261016
			MsgAdd(D100Msg, sSrcBmz);
	else
		MsgDelete(D100Msg, sSrcBmz);
}  
//--------------------------------------------- Datum Uhrzeit Auswertung
void ConvertTime(char *sTelTime, bool TimeStamp)
{
	char sUhr[3];
	char sTimeD100[7];
	char szBmzTime[20] = "01.01.1970 00:00:00";
	tmUnix_t uxTimestamp=0;
	strncpy(sTimeD100,sTelTime,6);


	if(sTimeD100[2] >9)
		itoa(sTimeD100[2],sUhr,16);							// Tag
	else
		itoa_0(sTimeD100[2],sUhr,2);	
	strncpy(&szBmzTime[0],sUhr,2);
				
	if(sTimeD100[1] >9)
		itoa(sTimeD100[1],sUhr,16);							// Monat
	else
		itoa_0(sTimeD100[1],sUhr,2);						
	strncpy(&szBmzTime[3],sUhr,2);
				
	if(sTimeD100[0] >9)
		itoa(sTimeD100[0],sUhr,16);							// Jahr
	else
		itoa_0(sTimeD100[0],sUhr,2);
	strncpy(&szBmzTime[6],"20",2);//Jahr tausend hundert fix
	strncpy(&szBmzTime[8],sUhr,2);

	if(sTimeD100[3] >9)
		itoa(sTimeD100[3],sUhr,16);							// Stunde
	else
		itoa_0(sTimeD100[3],sUhr,2);					
	strncpy(&szBmzTime[11],sUhr,2);

	if(sTimeD100[4] >9)
		itoa(sTimeD100[4],sUhr,16);							// Minute
	else
		itoa_0(sTimeD100[4],sUhr,2);					
	strncpy(&szBmzTime[14],sUhr,2);
					
	//Timestamp:
	if(TimeStamp)
		D100Msg.TimeStamp = GetUxTimeFromStr(szBmzTime);
	else//Uhr stellen:
	{
		//CommTxString(COM1,"\t UhrStellen:");CommTxString(COM1,szBmzTime);//
		uxTimestamp = GetUxTimeFromStr(szBmzTime);
		SetTimeFromBMZ(uxTimestamp);
	}
	//CommTxString(COM1,"\tUhrzeitAusDatagr:");CommTxString(COM1,szBmzTime);//
}


void Adr2GruppeMel( uint8_t *pAdr, uint8_t NrKreis)//Ard. aus Datagramm -> Msg.szGruppe und Msg.szMelder(bei nicht-Melderbezogen: fertige Gruppe+Adr)
{
	//Adr hex: "01 23 45 67 89 01" -> 123456789/1  |  "06 BB BB BB BB 02" -> 6/2
	//Bei Systemmeldungen manchmal: 010000000000 -> ASCII "100" in szGruppe. Koennte auch ASCII "1" gemeint?? aber
	//was kommt bei Gruppe= 1000?? "000"= in Adr"00 0_??
	char szGrp[10], szGNrKr[7];
	int8_t i,j;

	//Init
	strcpy(szGrp, "000000000");//9stellig +\0
	strcpy(D100Msg.szMelder, "000");
	strcpy(D100Msg.szGruppe, "00000000000");
	//CommTxString(COM1, "\t Adr2GruppeMel() Adr:");CommTxArr(COM1, pAdr,6);//

	//Adr -> szGrp[] -> szGruppe[]
	j=0;//Counter szGrp[]
	for(i=0;i<5;i++) //halbe Bytes separieren -> ASCII
	{
		if(i)//geht erst mit L-Bits von Adr[0] los
			szGrp[j++] |= (pAdr[i]>>4);//H-Bits
		szGrp[j++] |= (pAdr[i]&0x0F);//L-Bits
	}
	//CommTxString(COM1, "\t  szGrp:");CommTxArr(COM1, (uint8_t*)szGrp, 10);//

	for(j=0; j<9; j++)//wieviele Stellen vorhanden?(max. 9Stellig -> kein 0x3B)
		if(szGrp[j]==0x3B)break;//"B" == nicht genutzte Stellen hinten in Adr.
	//CommTxString(COM1, "\t  Anz.Stellen:");CommTxChar(COM1, j);//

	if(NrKreis!=0x11)//Systemmeldungen - keine gueltige MGr (nur Adr)
	{
		fnNummernKreis(szGNrKr,NrKreis );//fertige Gruppe in Msg.szGruppe[2-8]
		strncpy(&D100Msg.szGruppe[2], szGNrKr,6);//szGruppe="00xxxxxx000
		if(j>3)j=3;//max. 3Stellen der Adr -> hinten in szGruppe
		//CommTxString(COM1, "\t  nicht Melderbezogen |= Gruppe:");CommTxString(COM1, D100Msg.szGruppe);//
	}
	else//Meldegruppenbezogen
	{
		if(j>6)Flag_9Stellig=true;
		//gesamte MGr-> szGruppe
	}
	strncpy(&D100Msg.szGruppe[11-j], szGrp, j);//in hinteren Teil szGruppe[] kopieren je nach Stellen
	//CommTxString(COM1, "\t  szGruppe:");CommTxString(COM1, D100Msg.szGruppe);//

	//Meldernummer
	D100Msg.szMelder[1] |= (pAdr[5]>>8);//H-Bits
	D100Msg.szMelder[2] |= (pAdr[5]&0x0F);//H-Bits
}

void TelText2Msg(char *TelText)//Format5_2 + ABSCHALTUNG + Text in Text1-3
{
	char *pStandardText=NULL;//Pointer wo "ABSCHALTUNG" los geht
	uint8_t T1_frei=0;//noch verbleibende Zeichen in Text1
	uint8_t i=0, CntGr=0, CntMel=0;
	//CommTxString(COM1, "\t TelText2Msg() ");//CommTxArr(COM1, pAdr,6);//

	//Gr/Mel Anfang Text1
	if(Flag_9Stellig)
	{
		for(i=0;i<12;i++)//Stellen zaehlen
			if(D100Msg.szGruppe[i] != '0') break;
		CntGr=12-i;//inkl \0
		strncpy(D100Msg.szText1,&D100Msg.szGruppe[i],CntGr);//wirkl Anzahl stellen in Text1 inkl \0

		for(i=0;i<4;i++)//Stellen zaehlen Melder
			if(D100Msg.szMelder[i] != '0') break;
		CntMel=4-i;//inkl \0

		u_GetMelder(&D100Msg, CntMel-1, CntGr-1);		// Einfuegen Trennzeichen und Melder in Text1 SH240116 len2->3stellig
		fb20(D100Msg.szText1);
		//D100Msg.szText1[13] = '\0';//"123456789/12_" = 13Zeichen
		D100Msg.szText1[CntGr+CntMel] = '\0';
		pStandardText=&D100Msg.szText1[CntGr+CntMel];
		T1_frei=20-CntGr-CntMel;
	}
	else//Gr 5stellig = standard
	{
		Format5_2(&D100Msg);
		fb20(D100Msg.szText1);
		D100Msg.szText1[9] = '\0';
		pStandardText=&D100Msg.szText1[9];
		T1_frei=11;
		//CommTxString(COM1, "\t  5stellig szText1 o.Text:");CommTxString(COM1, D100Msg.szText1);//
	}

	//P&P Text1
	if(D100Msg.cModus==RESET_MSGALL)//0x70
		strncpy(pStandardText, "Ruhe      ", T1_frei);//TODO weiss nicht was vorher war - erst mal nur deutsch
	else//SET_=0x4_ oder RESET_=0x6_
		switch (D100Msg.cModus & 0x4f)  //auch beim Reset wega ESPA, Drucker und CoKG
		{
			case SET_ALARM:
							fb20(D100Msg.szText1);//erste Zeile vorerst leer
							break;
			case SET_REVISION:
							strncpy(pStandardText, (char *)s_revision_12[currentLanguage], T1_frei);
							break;
			case SET_BFSTEUERUNG:
							strcpy(pStandardText,get_s_bfsteuerung_12());
							break;
			case SET_TECHALARM:
							strncpy(pStandardText, (char *)s_techalarm_12[currentLanguage], T1_frei);
							break;
			case SET_VORALARM:
							strncpy(pStandardText, (char *)s_voralarm_12[currentLanguage], T1_frei);
							break;
			case SET_STOERUNG:
							strncpy(pStandardText,get_s_stoerung(LEN_12, BMZSTOERUNG), T1_frei);
							break;
			case SET_ABSCHALTUNG:
							strncpy(pStandardText, get_s_abschaltung(LEN_12), T1_frei);
							break;
		}//switch
	D100Msg.szText1[20]=0;
	//CommTxString(COM1, "\t\tText:");CommTxString(COM1, TelText);//
	//CommTxString(COM1, "\tTxtLen:");CommTxChar(COM1,strlen(TelText));//

	//weitere Texte
	//if(sysconpro_config.TexteNurInZeile2())//Nur Zeile2 Text SH261029 immer nach "Neuer Standard"
	{
		strncpy(D100Msg.szText2, TelText, 20);
		if(strlen(TelText)>20)strncpy(D100Msg.szText3, &TelText[20], 20);
	}
	/*else//alle Zeilen SH261029 raus "Neuer Standard"
	{
		if(D100Msg.cModus==SET_ALARM)
		{
			strncpy(pStandardText, TelText, T1_frei);
			if(strlen(TelText)>T1_frei)strncpy(D100Msg.szText2, &TelText[T1_frei], 20);
			if(strlen(TelText)>(T1_frei+20))strncpy(D100Msg.szText3, &TelText[20+T1_frei], 20);
		}
		else
		{
			strncpy(D100Msg.szText2, TelText, 20);
			if(strlen(TelText)>20)strncpy(D100Msg.szText3, &TelText[20], 20);
		}
	}//else
	*/
	fb20(D100Msg.szText1);
	fb20(D100Msg.szText2);
	fb20(D100Msg.szText3);


}

void fnNummernKreis(char *szNummernKreis,uint8_t cNrKrs )//Bei Systemmeldungen(NrKreis != 0x11) tel_NrKreis -> als 6stelliger Text fuer szGruppe
{
		switch(cNrKrs)//szDatagramm[28]
		{
			case 0x05:strcpy(szNummernKreis, "0Block"); break;
			case 0x06:strcpy(szNummernKreis, "Bereic"); break;
			case 0x07:strcpy(szNummernKreis, "0Objkt");	break;
			case 0x11:break;//Meldegr. -> darf nicht hier ankommen!!
			case 0x20:strcpy(szNummernKreis, "BRANDF");break;//Brandfallsteuerung - nicht in Protokollbeschr!!
			case 0x21:strcpy(szNummernKreis, "Alarmi"); break;//Raeumungsalarm = auch Akustik??
			case 0x22:strcpy(szNummernKreis, "Stgein"); break;//Steuereinrichtung
			case 0x23:strcpy(szNummernKreis, "MgrStg"); break;//Meldergruppensteuerung
			case 0x24:strcpy(szNummernKreis, "Eingae"); break;//Ueberwachungseingaenge
		 	case 0x25:strcpy(szNummernKreis, "VdsZae"); break;//VDS-Zaehler
			case 0x26:strcpy(szNummernKreis, "DinZae"); break;//DIN-Zaehler
			case 0x27:strcpy(szNummernKreis, "StgAsg"); break;//sonst. Ausgaenge fuer STEU
			case 0x31:strcpy(szNummernKreis, "0AUEEH"); break; //Uebertragungseinr.
			case 0x32:strcpy(szNummernKreis, "0AKKUS"); break;//Alarmierung = Akustik
			case 0x41:strcpy(szNummernKreis, "KernZi");break;//Kernziele
								//if(tel_Kriterium==0x0013) -> bereits Uhr gestellt und abgebrochen
			case 0x42:strcpy(szNummernKreis, "Tuerko"); break;//KERZ/Tuerkontakt
			case 0x43:strcpy(szNummernKreis, "NezBat"); break;//KERZ/Stromversorgung(Netz/Batt)
			case 0x44:strcpy(szNummernKreis, "Leitng"); break;//KERZ: Leitung
			case 0x45:strcpy(szNummernKreis, "0DCF77"); break;//KERZ: DCF77-Eingang
			case 0x46:strcpy(szNummernKreis, "00SOC2"); break;//KERZ: SOC2(Doppel-SOC)
			case 0x50:strcpy(szNummernKreis, "Bedien"); break;//Bedienfeld
			case 0x51:strcpy(szNummernKreis, "0000BF"); break;//projektiertes BF
			case 0x54:strcpy(szNummernKreis, "GmaMan"); break;//GMA-Manager
			case 0x55:strcpy(szNummernKreis, "000FBF"); break;//Feuerwehr_BF
			case 0x56:strcpy(szNummernKreis, "Bedien"); break;//Bedieneingang
			case 0x59:strcpy(szNummernKreis, "000FSD"); break;//FSD
			case 0x63:strcpy(szNummernKreis, "Printr"); break;//Protokolldrucker
			case 0x81:strcpy(szNummernKreis, "VersGe"); break;//Versorgungsgeraet
			default: //CommTxString(COM1, "\t??? unkklarer Nummernkreis:");CommTxChar(COM1, cNrKrs);//
								return;
								break;
		}
}

void FbfTasten2BMZ(void)
{
	uint8_t OutElement;
	uint8_t OutState;

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
			//Sigmasys: FBF parallel = KM-Modul noetig
			
			//case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			//case Taste_Brandfall:										// BFS
			//case Taste_BMZ_Rueck:							// T_SYSTEM
			//case Taste_UE_Ab:
			//case Taste_UE_Pruefen:
			case Taste_Summer_Ab: summer_pressed(); break;
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}
}

bool CheckLogicSpecial(MELDUNG_T NewMsg)//return: true=Meldung erstelen | false=Meldung ignorieren
{
	extern int MsgExists(struct MELDUNG MyMsg, unsigned char MsgMode);  // Pruefen ob Meldung schon existiert meldungen.c
	//SH261016 ehemals Checkbox in Syscon: Abschaltung steuert Stoerung und Alarme
	if(NewMsg.cModus == SET_ABSCHALTUNG)
	{
		if ( MsgExists(NewMsg,SET_ALARM))				// Vorhandene Alarme loeschen
		{
			DbgMeldung("DBG2020 ","Alarm loeschen weil Abschaltung");
			//DeleteAlarm(NewMsg,FirstMessage);
			MsgDelete(NewMsg, sSrcBmz);// Meldung wird gelöscht egal welcher cModus
			return true;//AL geloescht: nun Absch erstellen
		}
		if( MsgExists(NewMsg,SET_STOERUNG))		// Vorhandene Stoerungen loeschen
		{
			DbgMeldung("DBG2021  ","Stoerung loeschen weil Abschaltung");
			//DeleteStoerung(NewMsg,FirstMessage);
			MsgDelete(NewMsg, sSrcBmz);// Meldung wird gelöscht egal welcher cModus
			return true;//AL geloescht: nun Absch erstellen
		}
	}

	if((NewMsg.cModus == SET_ALARM) || (NewMsg.cModus == SET_VORALARM) || (NewMsg.cModus == SET_REVISION))//SH230203 Rev hinzu
	{
		if(MsgExists(NewMsg,SET_ABSCHALTUNG))
		{
			DbgMeldung("DBG2022  ","Kein Alarm weil Abschaltung");
			return false;
		}
	}

	if(NewMsg.cModus == SET_STOERUNG)
	{
		if(MsgExists(NewMsg,SET_ABSCHALTUNG) )
		{
			DbgMeldung("DBG2023  ","Keine Stoerung weil Abschaltung");
			return false;
		}
	}
	return true;
}


#endif//ifdef BMZ_
