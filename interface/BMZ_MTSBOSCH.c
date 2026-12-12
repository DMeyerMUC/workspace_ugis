/************************************************************************
*                                                                      	*
*  FILE        :bmz_MTBOSCH.c                                          	*
*  DATE        :Tue, Mar 21, 2006                                      	*
*  DESCRIPTION :BMZ-Anpassung f. FBF-Österreich                       	*
*  CPU TYPE    :H8S/2368F                                             	*
*  Created     :chr                                                   	*
*  Rev.        :1.0                                                   	*
*  Copyright 2002, 2006 SCHRANER GmbH                                 	*
*                                                                     	*
* 28.05.2009   D.Meyer Überarbeitet                                   	*
* 19.06.2009   D.Meyer ##Weg1 Code entfernt                           	*
* 090713  Bei Abschaltung Al loeschen                                 	*
* 090714  Bei Adresssperre Störungen loeschen                        		*
* DM101120 Neu Zentralen RESET 								       										*	
* CK1902		 Ver. "p" Anzeige MGr bei Stö/Absch                    			*
*	Ver. "o" für FBF vergeben																							*
* CK190508  Ver. "z" MakeStandardMelder_BoschEaps()aus Melder 0 -> 1		*
*	SH191001	Ver. q automatisch kleines SM3 "FBF aktiv" ignoriern		 		*
*	CK190226 Ver"r" "#CHK" "V 2.17.1.1" = FBF-Befehler seriell an BMZ????	*
*	SH200103 FBFAktiv in Ini() aktiviert, "Com0" "0" ersetzt durch "ComE"	*
* SH220315 mit seriellen FBF - noch nicht ganz fertig?!									*
* MS220817 Voralarme werden bearbeitet																	*
*	DM221009 doch einzelreset fuer jede MSG Art														*
*	MS230509: FAT Timestamp, wenn keine gueltige Uhrzeit aus Telegramm	  *
*	DM230728 Doku Functionality FAT.doc und 															*
*					Telegrammdefinitionen der Meldetechnikschnittstellen (MTS).doc*
*	DM230913 Warnung wenn unbekannte LZ vorkommt									    		*
*	SH240807 Texte 3Zeilig
*	SH250311 Ver"b" FBF-Tasten waren nur FBF-C nach alten Shema-> geändert
*	SH250519 BMZr loslassen senden nach Timer
*	SH260126 Bosch_Meld -> Bosch_Meld umbenannt
*	SH261029 "Neuer Standard" = Texte nur Zeile2-3
*	  																																		*
*************************************************************************/
//Empfang: BMZ_GetCom():c->dummy[dd++] ->BMZ2FBFB(): umkopiern dummy[dd]->DATEN[j] ->Auswertung: IstTelFuerFat_BoschEaps()
//Zeile				273														394										
//FBFAktiv nie aktiviert?!->ProzessBMZ keine FBF-Befehle?!
//CommTx(0,xxx) ändern  CommTx(ComE,xxx
//DM220104 BMZ Adresse 2 = FPA Mode (nicht mehr DIP!!)
//DM240404 Gruppen und Meldernummer fehlten

//#error BMZrueck loslassen nach Timer senden: nicht Tasete=TUP

/*FPA_Mode: frueher ueber  DIP1:
 * Bei FBF-B wurde ueber DIP1 ausgewahlt: ON= BZ500/UEZ2000, UGM  |  OFF=FPA
 * Bei FAT mit/ohne FBF: immer OFF = FPA
 * -> Sirenensteuerung und BMZr anders
*/
#include "init.h"
#ifdef  BMZ_BOSCH

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BMZ_MTSBOSCH.h"
#include "BMZ_Interface.h"
//device_hw
#include "hardware.h"
//shared
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "moduldata.h"
#include "meldungen.h"
#include "control.h"
#include "syscon.h"
#include "anzeige.h"
#include "strings.h"

#include "timeUTC.h"
#include "r_rtc_rx_if.h"


#ifndef  BMZ_BOSCH
	#error "ERROR falsche BMZ in init.h"	//SH230202 Fehler beim compilieren erzeugen
#endif
#ifdef deviceFBF_C
	#error Das geht so noch nicht - wenn benoetigt FBF-Tasten nach alter Variante(Process_FBF_Key_old) oder neuer senden?? wie "Alarmierung stumm" umschalten?
#endif
struct BMZ_HILF                               // unverkettete Hilfs-Struktur für die Speicherung einer Meldung
{                                           // inkl aller BOSCH-Spezialitäten
	char szGruppeZwei[12];
	char szMelderAnzahl[4];
	char szMelderZwei[4];  // block
};

//#define bMsgRequest 1  												// Bit wenn noch kein Textupdate erfolgt ist

#pragma section DeviceInfo									// 16 Byte Protokoll Informationen
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="BOSC ";		// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="EAPS ";		// 9..13  ID Zentrale
//const unsigned char devVer[1]  ="b";			// 14..15 ID Interface Version
const unsigned char devVer[1]  ="b";			  // 14     ID Interface Version
const uint8_t LicenceBmzBit = 3;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

//volatile struct MELDUNG *AktUpDateMsg;  			// Zeiger auf aktuelle Meldung zu der Update Informationen angefordert werden
struct MELDUNG *AktUpDateMsg;  			// Zeiger auf aktuelle Meldung zu der Update Informationen angefordert werden
unsigned char FPA_Mode = 1;    								// Markierung fuer FBF Befehle speziell die Sierene Steuerung
com_t COM_BMZ = COM0;														//SH191219 ersetzt in sende/Empfangsroutinen "0", COM0...
char DATEN[256];
char dummy[256];
char prev_c; 
struct BMZF BmzF;														//.SRQ=Senden frei; .TBF=Transmitbuffer full; .RBF=Receivebuffer full
struct BMZ_HILF Hilf_Block;
uint8_t m_TimerBMZ = 0;                    	// Timeout für BMZ
uint8_t m_TimerBmzErr = 0;                 	// neu: SW-Nachbau "Leitungstod"
uint8_t m_TimerSRQ = 0;                    	// Timeout für ausstehende Textupdates
uint8_t tmr_TasteFrei;//SH250519 Taste losgelassen senden
//unsigned char tmr_CLK = 0xff;              	// Timeout für gültige (last known) Zeit
unsigned int limits[8][2];                   	// Grenzen für Steuerungsfilter
struct MELDUNG Bosch_Meld;
unsigned char CsTel,dd; 											//StartCsTel,ii,CsAus,
unsigned char Schnittstelle=0;  							//uez_s2=0,Schnittstelle1=0,uez_s1=0,up2=0,frei_r=0,up1=0,frei=0
//unsigned char send;								            			local										//laufende Aufzeichnung Datagramm lowLevel
unsigned char bc,send_bc,nak; 								//Anz_Bytes,anlauf

unsigned char FBFNewState;									//neuer LED-Status von BMZ
unsigned char FBFOldState=0xFF;							//bisheriger LED-Status von BMZ //SH250312 init= alle an
unsigned char FBF_Leds;												//LED-Zustand aus Datagramm von BMZ extrahiert
//unsigned char FBF_State;										//nie genutzt
unsigned char SENDFBF=0;                      // 1:FBF-Taste an Bosch zu senden | 0:keine neue Taste an Bosch
unsigned char SendFbfFrame1[]={0x02,0x34,0x36,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x38,0x03,0x08,0x00};
unsigned char SendFbfFrame2[7]={0x46,0x00,0x00,0x00,0x00,0x00,0x00};

// Mailboxen f. Textanforderung
unsigned char embx = 30;                      // nach senden: erase mbx
unsigned char tmbx[10];       								// Mailbox: FBF commands an BMZ
//unsigned char mbx[20][11];                  // 20 MBX im RAM zur Textanforderung
unsigned char SendStr[11];
//send Datagramme
unsigned char mkey01[] = {0x01,0x2d};                             								// Länge 01: Akustik MZ220503 Summer
unsigned char mkey02[] = {0x08,0x37,0x02,0x00,0x01,0x00,0x00,0x00,0x00}; 					//01=ein silence Sirenen Österreich
unsigned char mkey03[] = {0x08,0x37,0x02,0x00,0x02,0x00,0x00,0x00,0x00}; 					//02=aus zuschalt Sirenen
unsigned char mkey04[] = {0x08,0x37,0x02,0x00,0x03,0x00,0x00,0x00,0x00}; 					//03=Toggle Sirenen
unsigned char mkey05[] = {0x0a,0x0d,0x00,0x00,0x04,0x00,0x00,0x00,0x00,0x00,0x01};// Länge 10: BMZ-Rückstellen "UGM-Vers." Teil1
unsigned char mkey06[] = {0x0a,0x1f,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x01};
unsigned char mkey07[] = {0x01,0x2f};                             								// Länge 01: BMZ-Rückstellen "UGM-Vers." Teil2, eigent ÜE rück
struct statusFlag Flag;                                                       		// Flags Betriebszustand

//const unsigned char mkey08[] = {};
/*Vorbereiten der Bereichsgrenzen für Steuerungsfilterung
extern const unsigned char Bereich05[]; // Steuerelemente
extern const unsigned char Bereich07[]; // Übertragungseinrichtung
extern const unsigned char Bereich08[]; // Löschanlage
extern const unsigned char Bereich09[]; // Signalgeber
extern const unsigned char Bereich11[]; // HVAC
extern const unsigned char Bereich21[]; // Akkumulatoren
extern const unsigned char Bereich22[]; // Versorgungsspannung
extern const unsigned char Bereich24[]; // Erde
*/


//Prototypen
//extern unsigned int b_daten_2(char *s);			// {0x34, 0x38} -> 48=0x30 utils.c
//extern unsigned int b_daten_4(char *s);						// {0x34, 0x38, 37, 36} -> 4876=0x130C ?? utils.c
void OnTimerSRQ(void);										//Textanfrage ueberwachen m_TimerSRQ alle 60s
void OnTimerBMZ(void);										//BMZ Schnittstelle überwachen: m_TimerBMZ 25sec RESET bei jedem empfangenen Zeichen
void onTimerBmzErr(void);									//200ms nach OnTimerBMZ    alt BMZ_Timer() tmr_DIE
void InitBMZInfo();	 											// Meldungen fuer Programmstart Initialisieren
void BMZ_GetCom(char c);                  //Empfangenes Zeichen von BMZ
void ResetEaps(void);
void IstTelFuerFat_BoschEaps(void);
void FormatMeldung_BoschEaps(void);
void FormatMeldung_BoschEaps_up(void);			//Update?
void FormatMeldung_BoschEaps_block(void);  	//Blocktelegramm auswerten
void MakeStandardBlock(void);
void MakeStandardMelder_BoschEaps(void);		//DATEN[]-> szGruppe/szMelder
void MeldungSuchen_up(void);
void TextUpdate(struct MELDUNG *s);
int  ChkForMsg2Update();										// Meldungslisten durchsuchen wegen Textanforderung
void CreateUpDateMsg(void);									//Textupdate sendstr zusammenstellen
void ParseTime(void);												//Zeit aus Telegramm extrahieren
void SetTimeByTelegram();
void sende_up(void);												//Updatestring (senden)
void BoschTxChar (com_t com,unsigned char c);			//Einzelzeichen an Bosch senden
void BoschTxString(com_t com,unsigned char *str); //String an Bosch senden
void CheckTel(void);//							       	//dummy[dd]->c->DATEN[] kopiern bisher BMZ2FBFB()

//LEDs von BMZ
void Fbf_Led(void);													//IstTelFuerFat_BoschEaps() LED-Zust -> Variable FBF_Leds
void Fbf_Led_Loeschanlage(void);						//IstTelFuerFat_BoschEaps() Loeschanl-LED-Zust -> hinzu Variable FBF_Leds
void Set_FBF_Led(unsigned char cFBF);//in ProzessFAT() zyklisch empfangene FBF_Leds -> ArrFBFIn

//Tasten an BMZ:
void Process_FBF_Key_old(void);							//Tasten aus ArrFBF ->BMZ_cmd() ->senden an BMZ //frueher Process_M_Request()
void Process_FBF_Key_new(void);							//Tasten aus ArrFBF -> SendFbfFrame2[5] jeweiliges Bit
void BMZ_cmd(unsigned char cmd);						//FBF-Taste->Mailbox tmbx[] und an BMZ
void Send2FbfBosch(void);										//neue FBF-Taste SendFbfFrame2 an Bosch zu senden
void Send2FbfBosch_empty(void);							//keine neue Taste an Bosch zu senden(Mailbox)
void OnTimerTasteFrei(void);										//Taste BMZr und Summer ab losgelassen senden //SH250519





#ifndef  BMZ_BOSCH
COM_BMZ="ERROR falsche BMZ in init.h";	//SH230202 Fehler beim compilieren erzeugen
#endif



void OnTimerSRQ(void)//Textanfrage ueberwachen m_TimerSRQ alle 60s
{
  //TODO: Timer gesetzt in Init aber nie ReStart oder Stopp
  BmzF.SRQ = 1;                                                						// nächsten Textrequest erlauben (wg. Timeout)
}

void OnTimerBMZ(void)//BMZ Schnittstelle überwachen: m_TimerBMZ 25sec RESET bei jedem empfangenen Zeichen
{
	//alt: tmr_BMZ -> OnTimerBMZ
	if (m_TimerBmzErr == 0) m_TimerBmzErr=SetTimer(200, onTimerBmzErr);  // in 200ms Leitungsstoerung setzen und diesen Timer loeschen (alt tmt_DIE -> BMZ_Timer()
  Flag.SCBMZ  = 1;               			                                  // BMZ-Check aktivieren
  BoschTxChar(COM_BMZ,0x05);                                               // BMZ-Check: Ruhe-Tel.initialisieren
}

void onTimerBmzErr(void)//200ms nach OnTimerBMZ    alt BMZ_Timer() tmr_DIE
{
                                                                      // Bei aktivem Check 200ms verstrichen!
  Flag.SComm  = 1;                                                    // dann Störung setzen
  Flag.SCBMZ  = 0;                                                    // überflüssige Checks vermeiden
  LeitungsstoerungOn();
  KillTimer(&m_TimerBmzErr);
  /*
  #ifdef FBF
		B1=0x3f;//alte peripherie.c 7Segmentanzeige
	#endif
	*/
//  printDbgLevelInt(DebugBmzIfError, "§ ERR3002 onTimerBmzErr",m_TimerBmzErr,3);
}

//---------------------------------------------------------------------------------------------------------------------------------------
void InitBMZInfo()	 							// Meldungen fuer Programmstart Initialisieren
{
	//printDbgLevelInt(DebugBmzIfInfo, "BMZ3001 cBmzAdr  ", deviceConfig->cBmzAdr, 2);
	FPA_Mode = true;//SH260324 bei FAT mit/ohne FBF
	//FPA_Mode = sysconpro_config.???(); Noetig bei FBF-C? siehe oben
	//printDbgLevelInt(DebugBmzIfInfo, "BMZ3002 FPA_Mode ", FPA_Mode, 2);

	if (FPA_Mode)
		strcpy(szBMZTyp,"BOSCH FPA-Mode(FBF) ");
	else
		strcpy(szBMZTyp,"BOSCH     BZ/UGM/UEZ");
}


void InitBMZ(void)
{
	InitBMZInfo();
	FBFAktiv = true;//SH200103 hinzu?? 
	COM_BMZ = COM0;//SH220124
  BmzF.SRQ  = 1;              // senden freigeben,
  /* Vorbereiten der Bereichsgrenzen für Steuerungsfilterung

  if (Bereich05[22])                                                    // Eintrag für "Steuergruppe" vorhanden?
  if (Bereich08[22])                                                    // Eintrag für "Löschanlage" vorhanden?
  if (Bereich11[22])                                                   	// Eintrag für "HVAC" vorhanden?
  if (Bereich09[22])                                                    // Eintrag für "ext.Sirenen" vorhanden?
	Bereich07 // ÜE
	Bereich21 // Batterie
	Bereich22 // Versorgungsspannung
	Bereich24 // Erde
   */

	if (m_TimerBMZ == 0) m_TimerBMZ = SetTimer(25000, OnTimerBMZ);
	if (m_TimerSRQ == 0) m_TimerSRQ = SetTimer(60000, OnTimerSRQ);                                // 60sec auf Textupdates warten

	printDbgLevelInt(DebugBmzIfInfo, "BMZ3003 m_TimerBMZ ", m_TimerBMZ, 3);
//  dbgInit = 1;   //##TODO
  InitCom(COM_BMZ, br9600, paEven, db7, sb1);
}
void ProcessBMZ(void)
{
	//Process_FBF_Key_old();//Tasten aus ArrFBF ->BMZ_cmd() ->senden an BMZ
	Process_FBF_Key_new();//Tasten aus ArrFBF -> SendFbfFrame2[5] jeweiliges Bit
	//Process_M_State(FBF_Leds);//Set_FBF_Led(FBF_Leds);		// empfangene FBF_Leds -> ArrFBFIn //SH250311 nur bei Bedarf

	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c0, 1))
  	BMZ_GetCom(c0);
}

// BMZ COM-Auswertung----------------------------------------------------------------------
void BMZ_GetCom(char c)
{
  char i,b;
  int wait;                             																
  static unsigned char send=0;//laufende Aufzeichnung

  if(Flag.SComm)                                                        // aufgelaufene Kommunikationsstörung
  {
   	Flag.SComm=0;
    Flag.Sirene=0;
   	LeitungsstoerungOff();
		ZentralenReset();
   	ResetEaps();
  }
  ResetTimer(m_TimerBMZ);
//---------------------    Sendewunsch ermitteln
  BmzF.SBF = 0; 
  for (i = 0; i<10; i++) 
  {
		if(tmbx[i])
		{
			BmzF.SBF = 1;                     															// "Mailboxen" 0-9 => (Tasten-)Kommandos
		}
	}
//----------------------   update Zusatzinfo und Handshake
  //NAK
  if(c==0x15)                                                         // NAK
  {
    BmzF.SRQ  = 1;  
		for(wait=0;wait<2000;wait++);  																		// nach NAK wait
		BoschTxChar(COM_BMZ,0x04);																						// senden freigeben, wg. "gescheitert"
  }
  //ACK1
  if(c==0x31 && prev_c == 0x10)                                      	// ACK1 = Empfang ok
 	{
   	if (embx < 10)
	 		tmbx[embx] = 0;                                    							// zugehörige Mailbox freigeben
   	BoschTxChar(COM_BMZ,0x04);                                        // EOT zum Abschluß
 	}
  //ACK0
  if(c==0x30 && prev_c == 0x10)                                       // ACK0 = empfangsbereit nach ENQ
 	{
 		Flag.SCBMZ  = 0;                                                  // "BMZ-Check" erfolgreich
   	if (BmzF.SBF || SENDFBF)      																		// FBF Kommando an Bosch senden
   	{
			if(SENDFBF)//neue Taste an Bosch
			{
				Send2FbfBosch();
			}
			else//keine neue Taste
			{
   			Send2FbfBosch_empty();   		}
   	}
		else 
			if ((PlugPlayActiv&0x01) && BmzF.TBF && BmzF.SRQ)
   			sende_up();
 			else
   			BoschTxChar(COM_BMZ,0x04);                                       // EOT zum Abschluß/Abbruch
 	}
  //Poll??
  if(c==0x04 && prev_c != 0x03)
	{
		if ((PlugPlayActiv&0x01) && BmzF.SRQ)
			b = ChkForMsg2Update();
		if (b || BmzF.SBF || SENDFBF)
			BoschTxChar(COM_BMZ,0x05);                                         // ENQ = ich will was!
	}
  //Poll??
  if((c==0x05 || c==0x06 || c==0x07 || c==0x08 || c==0x09)            // mögliche ENQs
     && (prev_c != 0x03))                                             // nicht als Prüfsumme
	{
   	if ((c==0x05) && Flag.SCbusy)                                     // Standard ENQ und FBF-B busy
 		{
			// printDbgLevel(DebugBmzIfInfo, "FAT BUSY","");
   		BoschTxChar(COM_BMZ,0x15);                                         // NAK = Empfänger-Puffer voll
 		}
   	else
 		{
   		BoschTxChar(COM_BMZ,0x10);                                         // ACK0 = empfangsbereit
   		BoschTxChar(COM_BMZ,0x30);
 		}
	}

  //Datenaufzeichnung lowlevel laeuft
  if(send==1)                                                       // laufendes Telegramm
 	{
  	bc = bc ^ c;                                                    // Prüfsumme mitrechnen
  	nak=0;                                             							// zum Auswerten in Puffer
  	dummy[dd++] = c;
 	}
	//STX = Start Aufzeichnung?
	if(c==0x02)                                                       // mögliches STX
   	if(prev_c==0x05 || prev_c==0x06 || prev_c==0x07 ||              // davor: ENQ oder fehlerhafte Prüfsumme
     	prev_c==0x08 || prev_c==0x09 || nak==1) 											// nak ???? 0x15
    	{                                                   						// zum Auswerten in Puffer
    		dummy[dd++] = c;
      	send=1;                                                       // laufendes Tel.starten
      	nak=0;
      	// printDbgLevel(DebugBmzIfInfo, "A-","§");
   	 	}	 
  //Pruefsumme
  if(send_bc==1 && prev_c==0x03)                                    // Pos.Prüfsumme
 	{                                                									// zum Auswerten in Puffer
  	dummy[dd++] = c;
  	if((bc!=c))
 		{
  		BoschTxChar(COM_BMZ,0x15);                                       // -> NAK!
  		nak=1;                                                        // merken
 		}
  	else
 		{
  		BoschTxChar(COM_BMZ,0x10);                                       // ACK1
  		BoschTxChar(COM_BMZ,0x31);
 		}
	  CheckTel();                                                     // Auswerten bei Tel-Ende
   	send_bc=0;                                                      // nächste Auswertung "scharfschalten"
   	bc=0;
 	}
 	//ETX = Ende Aufzeichnung
  if(c==0x03 && prev_c != 0x03)                                     // ETX, nicht Prüfsumme
 	{
  	send_bc=1;
  	send=0;
 	}
  prev_c = c; 	// ii++;
}

//----------------------------------------------------------------------
void CreateUpDateMsg(void)//Textupdate sendstr zusammenstellen
{
	unsigned int Li;
	unsigned char Me;
	Li = atoibf(AktUpDateMsg->szGruppe, 10);
//	printDbgLevel(DebugBmzIfInfo, "DBG8400 szGrp",AktUpDateMsg->szGruppe);
	Li = Li - iMsgOffset;																								 // DM220114 Bei der Textanforderung muss der Offset wieder abgezogen werden
//	printDbgLevelInt(DebugBmzIfInfo, "DBG8401 szGrp",Li,4);
	Me = atoibf(AktUpDateMsg->szMelder, 10);
	// printDbgLevelInt(DebugBmzIfInfo, "Li",Li,5 );
	SendStr[0]  = 0x0a;                                                  // Telegrammlänge 10
  SendStr[1]  = 0x6e;                                                  // Telegrammtyp 6e = Zusatzinfo anfordern
  SendStr[2]  = Li % 256;																							 // Linienadresse
  SendStr[3]  = Li / 256;
  SendStr[4]  = AktUpDateMsg->arUSE[1];                   						 // Linienzustand
  SendStr[5]  = 0x00;                                                  // Absender Schnittstelle
  SendStr[6]  = 0x00;                                                  // Absender
  //  SendStr[7]  = (DATEN[13] <<4) | (DATEN[14] & 0x0f);                // Unteradresse
  SendStr[7]  = Me;  											               							 // Unteradresse
  SendStr[8]  = 0x00;                                                  // frei
  SendStr[9]  = 0x00;                                                  // Bedienplatznummer
  SendStr[10] = 0x00;                                                  // Textart 0x00 Melder, 0x10 Einzellinie
}

void Send2FbfBosch_empty(void)//keine neue Taste an Bosch zu senden
{
	char i;
	//CommTxString(COM1, "\tSend2FbfBosch_empty() neu leere Taste??");//
  i = 0;
  while ((tmbx[i] == 0) && (i < 11)) i++;  // Ermitteln ob ein FBF CMD vorliegt
  embx = i;
	if (i < 11)
	{
		//printDbgLevelInt(DebugBmzIfInfo, "1BMZ no FBF:",i,2);
		switch (i)
    {
      case 0:
      	BoschTxString(COM_BMZ, mkey01);
      	break;//Akustik
      case 1:
      	BoschTxString(COM_BMZ, mkey02);
      	break;//silence Sirenen
      case 2:
      	BoschTxString(COM_BMZ, mkey03);
      	break;//zuschalt Sirenen
      case 3:
      	BoschTxString(COM_BMZ, mkey04);
      	break;//Toggle Sirenen
      case 4:
      	BoschTxString(COM_BMZ, mkey05);
      	break;//BMZ-Rückstellen "UGM-Vers." Teil1
      case 5:
      	BoschTxString(COM_BMZ, mkey06);
      	tmbx[6] = 1;
      	break;
      case 6:
      	BoschTxString(COM_BMZ, mkey07);
      	break;//BMZ-Rückstellen "UGM-Vers." Teil2, eigent ÜE rück
    }
	}
}
//--------------------------------------------------------------------------
void sende_up(void)//Update sendstring senden
{
  BmzF.SRQ = 0;         // nächsten Textrequest sperren
// printDbgLevel(DebugBmzIfInfo, "BMZ UPMSG  ",AktUpDateMsg->szGruppe);
	SetByte(&AktUpDateMsg->arUSE[0], bMsgRequest, OFF); // 090604
	CreateUpDateMsg();
  BoschTxString(COM_BMZ, SendStr);
}

int SearchForMsg2Update(struct MELDUNG *Liste)	// Meldungslisten durchsuchen wegen Textanforderung
{
	struct MELDUNG *Hilf;

	Hilf = Liste;
	while (Hilf != NULL)
	{
		if (Hilf->arUSE[0] & bMsgRequest)		  			// Meldung noch ohne Text
		{
			AktUpDateMsg = Hilf;
			return(true);
		}
		Hilf = Hilf->next;
	}
	return(false);
}

int ChkForMsg2Update()	// Meldungslisten durchsuchen wegen Textanforderung
{
	AktUpDateMsg = NULL;
	BmzF.TBF = 1;

	if (SearchForMsg2Update(FirstMessage))
		return(true);

	BmzF.TBF = 0;
	return(false);
}

//---------------------------------------------------------------------- Telegramm von der BMZ?
void CheckTel(void)//dummy[dd]->c->DATEN[] kopiern
{      
  unsigned char c,i=0,j=0;
  //CommTxString(COM1, "\tCheckTel() ");//
  while (j<dd)
  {
    c=dummy[j];
    ResetTimer(m_TimerBMZ);                          // neue Gnadenfrist

    if ((nak) || (dd == 255))                        // lowlevel error oder Pufferüberlauf
      ResetEaps();                                   // Auswertungspuffer freigeben

    if(BmzF.RBF)                                     // Daten auswerten
    {
      if(CsTel==c)                                   // Prüfsumme ok?
      {      
        Schnittstelle=1;
				// printDbgLevel(DebugBmzIfInfo, "I0","§");
        IstTelFuerFat_BoschEaps();                   // und auswerten
        Schnittstelle=0;
      }
      ResetEaps();                                   // Auswertungspuffer freigeben
    }
    else                                             // laufender Datenstrom
    {
      if (BmzF.daten && (c!=0x02))						       // laufendes Telegramm (ohne 02 falls Abbruch)
      {                                              // aber mit 03 f.Auswertung!
        CsTel = CsTel ^ c;                           // Prüfsumme mitrechnen 
        DATEN[i++]=c;                                // Daten puffern
      }	      	
      if(!BmzF.daten && (c==0x02))                   // potentiellen STX gefunden
      {
        BmzF.daten =1;                               // Datenübernahme starten
        DATEN[i++]=c;                                // Datum puffern
      }	      	
      if (BmzF.daten && (c==0x03))						       // ETX im laufenden Telegramm
      {
        BmzF.daten =0;                               // Datenübernahme beenden
        BmzF.RBF   =1;                               // Datenauswertung starten
      }
    }
    j++;
  }  
}

//---------------------------------------------------------------------- Kommando an BMZ absetzen
void BMZ_cmd(unsigned char cmd)//FBF-Taste->Mailbox tmbx[] und an BMZ (alt)
{
  switch (cmd)
  {
   //------------------------------------------------------------------- Sirenen ab
   case SIRENE:		if (FPA_Mode)
				         	 tmbx[1] = 1;		// FPA Sirenen ausschalten
									else		//FBF-C an BC500/UEZ2000/UGM??
					      	  tmbx[3] = 1;		// Sirenen Togeln
  							 	break;
   //------------------------------------------------------------------- Akustik ab
   case AKUSTIK: 	tmbx[0] = 1;
  								break;
    //------------------------------------------------------------------- BMZ Rückstellen
   case BMZRESET:	Flag.Sirene=0;
   	 	 	 	 	 	 	 	//CommTxString(COM1, "\tBMZr ueber tmx?! nicht loslassen senden? ");//
									if (FPA_Mode)
									{
					          tmbx[4] = 1;		// FPA BMZ Rückstellen
					        }
									else	//FBF-C an BC500/UEZ2000/UGM??
									{
					          tmbx[5] = 1;		// BZ500, UEZ, UGM  BMZ Rückstellen
					          //SH250519 nicht BMZr loslassen senden mit Timer??
					        }
   								break;
    //------------------------------------------------------------------- Sync Anfrage?
    //------------------------------------------------------------------- Systemstörung
    //------------------------------------------------------------------- Sirenen zu
   case 0x97:			if (FPA_Mode)
					        {
					        	tmbx[2] = 1;		// FPA Sirenen Einschalten
					        }
									else	//FBF-C an BC500/UEZ2000/UGM??
									{
					          tmbx[3] = 1;  	// Sirenen Togeln
									}
   								break;

   default:   		break;
  }
}

void SetTimeByTelegram() {
	char s_time[] = {"xx.xx.20xx xx:xx"};
	unsigned int i_buf = 0;
	char s_buf[3] = {0};

	// Stunde
	i_buf = (DATEN[3] - '0') * 10 + (DATEN[4] - '0');
	if (i_buf > 23)
		return;//ungueltig
	itoa_2(i_buf, s_buf);
	strncpy(&s_time[11], s_buf, 2);

	// Minute
	i_buf = (DATEN[5] - '0') * 10 + (DATEN[6] - '0');
	if (i_buf > 50)
		return;//ungueltig
	itoa_2(i_buf, s_buf);
	strncpy(&s_time[14], s_buf, 2);
	
	// Tag
	i_buf = (DATEN[7] - '0') * 10 + (DATEN[8] - '0');
	if (i_buf > 31)
		return;//ungueltig
	itoa_2(i_buf, s_buf);
	strncpy(&s_time[0], s_buf, 2);

	// Monat
	i_buf = (DATEN[9] - '0') * 10 + (DATEN[10] - '0');
	if (i_buf > 12)
		return;//ungueltig
	itoa_2(i_buf, s_buf);
	strncpy(&s_time[3], s_buf, 2);	

	// Jahr
	i_buf = (DATEN[13] - '0') * 10 + (DATEN[14] - '0');
	itoa_2(i_buf, s_buf);
	strncpy(&s_time[8], s_buf, 2);


	tmUnix_t uxTimestamp = GetUxTimeFromStr(s_time);
	printDbgLevel(DebugBmzIfInfo, "DBG5601 SetTimeByTelegram 11H Set time Date  ", s_time);
	SetTimeFromBMZ(uxTimestamp);      // wird in rtc.h entschieden ob die Uhrzeit genutzt wird (je nach Syscon-Option)
}



void ResetEaps(void)
{	
	CsTel=0;dd=0;BmzF.daten = 0; BmzF.RBF = 0; // AnzByteTel=0;StartCsTel=0;CsAus=0;
}             

//Auswerten Datagramm					  
void IstTelFuerFat_BoschEaps(void)         					                    	// auswerten Telegramm
{
  unsigned char i;

	InitMsg(&Bosch_Meld);
  if(DATEN[1]==0x30 || DATEN[1]==0x34)                                  	// 01,02,03,04;42,44 (41,43 weiter unten)
    if(DATEN[2]==0x34 || DATEN[2]==0x32)
   	{                 
     	MakeStandardBlock();
     	// Anm.:letzte bekannte Zeit nachführen
     	if(DATEN[1]==0x34) 
				ParseTime();
      FormatMeldung_BoschEaps();
   	}
			
  if(DATEN[1]==0x30)
    if(DATEN[2]==0x31 || DATEN[2]==0x33)
   	{
     	MakeStandardBlock();
     	FormatMeldung_BoschEaps();
   	}
																			//	DM101120 Neu Zentralen RESET
																			// 	Info Hr. Walz
																			// 	Functionality UEGMA.doc  page 11
																			//	37H/16H	FPA5000 ?	Reset state store		UeGMA unsets all states
																			//																		  	send after power on
																			// 	Send after the restoration of a troubled interface
//37 16 Zentralenreset
  if ((DATEN[1]==0x33) && (DATEN[2]==0x37) && (DATEN[3]==0x31) && (DATEN[4]==0x36)) 
  {
		ZentralenReset();
	}	
									        	
	// 7d auswerten Zusazinfo						   
  if ((DATEN[1]==0x37) && (DATEN[2]==0x3d))       
  {
  	FormatMeldung_BoschEaps_up();
   	for (i = 21; i; i++) DATEN[i] = 0;          // Puffer aufräumen
   	BmzF.SRQ = 1;                               // Textrequest freigeben
	}

	//Blocktelegramm		(43, 41)			
  if(DATEN[1]==0x34)                              // auswerten Blocktelegramm
    if(	DATEN[2]==0x33 || DATEN[2]==0x31)
    {					
     	MakeStandardBlock();                      // Adressen bestimmen
      FormatMeldung_BoschEaps_block();          // Blockauswertung
    }
		
	if(DATEN[1]==0x34 && DATEN[2]==0x37)						// FBF FPA V 2.17.1.1
	{																							// auch UGM 2040
		Fbf_Led();//Zustand in FBF_Leds

	}	
		
	if(DATEN[1]==0x31 && DATEN[2]==0x3b)						// LED Löschanlage
	{																							// FPA V 2.17.1.1
		Fbf_Led_Loeschanlage();											// auch UGM 2040
	}	

	// MS230510: Zeit von Zentrale nutzen
	// DM230728 Doku Functionality FAT.doc und Telegrammdefinitionen der Meldetechnikschnittstellen (MTS).doc
	if (DATEN[1] == 0x31 && DATEN[2] == 0x31) {   // Jede Stunde oder wenn Datum Uhrzeit sich aendert
		SetTimeByTelegram();
	}
} 

//Meldung erstellen nach LZ	Update?
void FormatMeldung_BoschEaps_up(void)
{
 	char LZB[2];
 	unsigned int iLZB;
// LZ 'rechnen'
  LZB[0]=DATEN[7];  // LZ Kennung byte 1                                                   	
  LZB[1]=DATEN[8];// LZ Kennung byte 2
  iLZB=b_daten_2(LZB);   


//	Bosch_Meld.arUSE[1] = DATEN[7];		// LZ Kennung byte 1
//	Bosch_Meld.arUSE[2] = DATEN[8];		// LZ Kennung byte 2
//  printDbgLevelHex(DebugBmzIfInfo, "DBG7400 LZ ",iLZB);
//  printDbgLevelHex(DebugBmzIfInfo, "DBG7401 ARR ",LzDef[iLZB]);
//  printDbgLevelInt(DebugBmzIfInfo, "DBG8602 BOSCH LZ empfangen:",iLZB,3);//SH220127
  switch(LzDef[iLZB])
  {
    case 0          : printDbgLevelInt(DebugError, "WRN1001 unbekannte LZ nicht ausgewertet ", iLZB, 3); //DM230913 Warning Immer ausgeben
											break;

    case FEUER_LZ   : Bosch_Meld.cModus = SET_ALARM;
                      MakeStandardMelder_BoschEaps();	//DATEN[]-> szGruppe/szMelder
                      MeldungSuchen_up();
									    break; 

		// MS220817: Voralarm eingefuegt
		case VORALARM_LZ: Bosch_Meld.cModus = SET_VORALARM;
											MakeStandardMelder_BoschEaps();
                      MeldungSuchen_up();
									    break;

    case REVISION_LZ: Bosch_Meld.cModus = SET_REVISION;
                      MakeStandardMelder_BoschEaps();	
                      MeldungSuchen_up();
									    break; 	

    case STOER_LZ :   Bosch_Meld.cModus = SET_STOERUNG;
                      MakeStandardMelder_BoschEaps();	    
                      MeldungSuchen_up();  								
    									break; 

    case ABSCH_LZ :   Bosch_Meld.cModus = SET_ABSCHALTUNG;
                      MakeStandardMelder_BoschEaps();	
                      MeldungSuchen_up();   								
    									break; 

    case BFS_LZ :     Bosch_Meld.cModus = SET_BFSTEUERUNG;
                      MakeStandardMelder_BoschEaps();
                      MeldungSuchen_up();
									    break;

    case SSPER_LZ :   Bosch_Meld.cModus = SET_SYSTEMSTOERUNG;
                      MakeStandardMelder_BoschEaps();	       									     	
                      MeldungSuchen_up();
									    break;                								  	

    case SAPER_LZ :   Bosch_Meld.cModus = SET_SYSTEMABSCHALTUNG;
                      MakeStandardMelder_BoschEaps();	         	   					        								      															     	
                      MeldungSuchen_up();
									    break;
  }      							           
}      
//------------------------------------------
void MsgEapsAdd(unsigned char mycModus) {		//DM230105 Erste Meldung ohne Text von BMZ Deshalb Standard Text erzeugen
	Bosch_Meld.cModus = mycModus;
  MakeStandardMelder_BoschEaps();//DATEN[]-> szGruppe/szMelder

  //printDbgLevel(DebugBmzIfInfo, "DBG2020 szText1a ***************** ",Bosch_Meld.szText1);
	Format5_2(&Bosch_Meld);//GetLinie5(&Bosch_Meld);
	//printDbgLevel(DebugBmzIfInfo, "DBG2020 szText1b ",Bosch_Meld.szText1);
	//u_GetMelder(&Bosch_Meld,3,5);
	if ((mycModus == SET_STOERUNG) || (mycModus == SET_SYSTEMSTOERUNG))
		strcpy(&Bosch_Meld.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG)); //DM240404 Gruppen und Meldernummer fehlten
	else if ((mycModus == SET_ABSCHALTUNG) || (mycModus == SET_SYSTEMABSCHALTUNG))
		strcpy(&Bosch_Meld.szText1[9], get_s_abschaltung(LEN_12)); //DM240404 Gruppen und Meldernummer fehlten
	else if (mycModus == SET_VORALARM)
		strcpy(&Bosch_Meld.szText1[9], (char *)s_voralarm_12[currentLanguage]);
	else if (mycModus == SET_ALARM)
		strcpy(&Bosch_Meld.szText1[9], (char *)s_feuer_12[currentLanguage]);
	else if (mycModus == SET_REVISION)
		strcpy(&Bosch_Meld.szText1[9], (char *)s_revision_12[currentLanguage]);
	//CommTxString(COM1, "\tMsgEapsAdd2:");for(char i=0;i<20;i++)CommTxChar(COM1, Bosch_Meld.szText1[i]);//
	MsgAdd(Bosch_Meld, sSrcBmz);
}

// Meldung erstellen nach LZ
void FormatMeldung_BoschEaps(void)
{
 	char LZB[2];
 	unsigned int iLZB;//hilf;
 	
	LZB[0]=DATEN[7];                                                      // LZ 'rechnen'
  LZB[1]=DATEN[8];
  iLZB=b_daten_2(LZB);

	Bosch_Meld.arUSE[0] = bMsgRequest;					// Markierung fuer Text UpDate
	Bosch_Meld.arUSE[1] = iLZB;									// LZ Kennung

	Bosch_Meld.cDStatus = bMsgIncomplete; 			//##DM100506

  strcpy(Bosch_Meld.szText2, "                    "); //noch kein Text an diesem Punkt
//  printDbgLevelInt(DebugBmzIfInfo, "DBG8602 BOSCH LZ empfangen:",iLZB,3);//SH220127

	// MS230509: Timestamp bei jeder Meldung hinzu
	if (Bosch_Meld.TimeStamp == 0)
		Bosch_Meld.TimeStamp = GetUxTimeFromDt(&current_time);

//  printDbgLevelInt(DebugBmzIfInfo, "DBG8602 FormatMeldung_BoschEaps *********** TimeStamp ", Bosch_Meld.TimeStamp, 10);	//DM240516

  switch(LzDef[iLZB])
  {
    case 0          : printDbgLevelInt(DebugError, "WRN1002 unbekannte LZ nicht ausgewertet ", iLZB, 3); //DM230913 Warning Immer ausgeben
											break;
   		
    case FEUER_LZ   : MsgEapsAdd(SET_ALARM);
    									break;

			// MS220817: Voralarm eingefuegt
		case VORALARM_LZ: MsgEapsAdd(SET_VORALARM);
											break;
		
    case REVISION_LZ: MsgEapsAdd(SET_REVISION);
									    break; 
	
    case STOER_LZ :   MsgEapsAdd(SET_STOERUNG);
									    break; 

    case ABSCH_LZ :   MsgEapsAdd(SET_ABSCHALTUNG);
									    break; 
											
    case BFS_LZ :   	MsgEapsAdd(SET_BFSTEUERUNG);
									    break; 

   case REVIRUHE_LZ:	MakeStandardMelder_BoschEaps();
                      Bosch_Meld.cModus=RESET_REVISION;
                      MsgDelete(Bosch_Meld, sSrcBmz);
											break;						

    case RUHE_LZ  :   MakeStandardMelder_BoschEaps(); 
    									Bosch_Meld.cModus = RESET_MSGALL;  //DM230731 Zentrales zuruecksetzen
    									MsgDelete(Bosch_Meld, sSrcBmz);
/*                      Bosch_Meld.cModus=RESET_ALARM;
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus=RESET_STOERUNG;		//DM221009 doch einzelreset fuer jede MSG Art
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus=RESET_ABSCHALTUNG;
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus = RESET_BFSTEUERUNG;
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus=RESET_VORALARM;
                      MsgDelete(Bosch_Meld, sSrcBmz);
*/									    break;
							  	
    case SSPER_LZ :   MsgEapsAdd(SET_SYSTEMSTOERUNG);
    									break;             

    case SAPER_LZ :   MsgEapsAdd(SET_SYSTEMABSCHALTUNG);
    									break;

    case SRUHE_LZ :   MakeStandardMelder_BoschEaps();    	   								 	
											Bosch_Meld.cModus = RESET_MSGALL;  //DM230731 Zentrales zuruecksetzen
											MsgDelete(Bosch_Meld, sSrcBmz);
/*										Bosch_Meld.cModus=RESET_STOERUNG;
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus=RESET_ABSCHALTUNG;	//DM221009 doch einzelreset fuer jede MSG Art
                      MsgDelete(Bosch_Meld, sSrcBmz);
                      Bosch_Meld.cModus = RESET_BFSTEUERUNG;
                      MsgDelete(Bosch_Meld, sSrcBmz);
    									bfound = true;
 */
											break;
  }
}

//------------------------------------------   Für Blocktelegramm

void MakeStandardBlock(void)
{
   unsigned int p1;//p2;
   char szZahl[6];//linie_b[4];
   //char LZB[3];
 	 //unsigned int iLZB;
    
/*
   if(DATEN[1]==0x34)
			if(	DATEN[2]==0x33 || DATEN[2]==0x31)       
      	Bosch_Meld.cBlock=1;
      else
      	Bosch_Meld.cBlock=0;
*/
   
/* LZ wird nochmal bestimmt bei "Format Meldung"
   LZB[0]=DATEN[7];                 // LZ aus Telegramm
   LZB[1]=DATEN[8];
   iLZB=b_daten_2(LZB);
   LZB[2]='\0';
   itoa_2(iLZB,LZB);
//   strncpy(Bosch_Meld.szLZ,LZB,3);
*/
    
   szZahl[0]=DATEN[5];            	// erste Linie
   szZahl[1]=DATEN[6];
   szZahl[2]=DATEN[3];
   szZahl[3]=DATEN[4];
//   DispDbg(szZahl);
   p1=b_daten_4(szZahl);
/*
  linie_b[0] = Adr2Hex(p1 >> 12);
  linie_b[1] = Adr2Hex(p1 >> 8);
  linie_b[2] = Adr2Hex(p1 >> 4);
  linie_b[3] = Adr2Hex(p1);
  DispDbg(linie_b);
*/
//   itoa_5(p1,szZahl);
	 itoa_0(p1,szZahl,5);
//   DispDbg(szZahl);
   strncpy(Bosch_Meld.szGruppe,"000000",6);
   Bosch_Meld.szGruppe[6]='\0';
   strncat(Bosch_Meld.szGruppe,szZahl,5);
   
// kein Block mangels OS-Unterstützung
   szZahl[0]=DATEN[21];            // letzte Linie
   szZahl[1]=DATEN[22];
   szZahl[2]=DATEN[19];
   szZahl[3]=DATEN[20];
   p1=b_daten_4(szZahl);
//   itoa_5(p1,szZahl);
	 itoa_0(p1,szZahl,5);
   strncpy(Hilf_Block.szGruppeZwei,"000000",6);
   Hilf_Block.szGruppeZwei[6]='\0';
   strncat(Hilf_Block.szGruppeZwei,szZahl,5);     
   
   szZahl[0]=DATEN[13];            // erster Melder 
   szZahl[1]=DATEN[14];
   p1=b_daten_2(szZahl);
   itoa_2(p1,szZahl); 
   Bosch_Meld.szMelder[0]=0x30;
   strncpy(&Bosch_Meld.szMelder[1],szZahl,2);
   
// kein Block mangels OS-Unterstützung
   szZahl[0]=DATEN[17];            // anzahl Melder 
   szZahl[1]=DATEN[18];
   p1=b_daten_2(szZahl);
   itoa_2(p1,szZahl); 
   Hilf_Block.szMelderAnzahl[0]=0x30;
   strncpy(&Hilf_Block.szMelderAnzahl[1],szZahl,2);    
   
// kein Block mangels OS-Unterstützung
   szZahl[0]=DATEN[23];            // letzter Melder 
   szZahl[1]=DATEN[24];
   p1=b_daten_2(szZahl);
   itoa_2(p1,szZahl); 
   Hilf_Block.szMelderZwei[0]=0x30;
   strncpy(&Hilf_Block.szMelderZwei[1],szZahl,2);
//                 
}

//------------------------------------------
void MakeStandardMelder_BoschEaps(void)//DATEN[]-> szGruppe/szMelder
{
   unsigned int p1,p2;//i;
   char szZahl[6];//linie_b[4];

   //Gruppe
   szZahl[0]=DATEN[5];            // Linie
   szZahl[1]=DATEN[6];
   szZahl[2]=DATEN[3];
   szZahl[3]=DATEN[4];
   p1=b_daten_4(szZahl);
   //itoa_5(p1,szZahl);
	 itoa_0(p1,szZahl,5);
	 //RED_dbg(szZahl);
   strncpy(Bosch_Meld.szGruppe,"000000",6);
   Bosch_Meld.szGruppe[6]='\0';
   strncat(Bosch_Meld.szGruppe,szZahl,5);
   //if((Bosch_Meld.cModus & SYSTEMSTOERUNG)==SYSTEMSTOERUNG) Bosch_Meld.szGruppe[5]='S';//SH250311 Buchstabe in Gr = nicht angezeigt
   //if((Bosch_Meld.cModus & SYSTEMABSCHALTUNG)==SYSTEMABSCHALTUNG) Bosch_Meld.szGruppe[5]='A';//SH250311 Buchstabe in Gr = nicht angezeigt
   
   //Melder
   szZahl[0]=DATEN[13];
   szZahl[1]=DATEN[14];
   p2=b_daten_2(szZahl);
  /*
	if(p2==0)					//  CK190508 aus Melder 0 -> Melder 1 Ver. z
		p2=1;
  */
   itoa_2(p2,szZahl); 
   Bosch_Meld.szMelder[0]=0x30;
   strncpy(&Bosch_Meld.szMelder[1],szZahl,2);

   Format5_2(&Bosch_Meld);//SH250211 sonst erst mal szText1 leer
   //-> Text1 nur Gr/Mel
   //CommTxString(COM1, "\tMakeStandard1:");for(char i=0;i<20;i++)CommTxChar(COM1, Bosch_Meld.szText1[i]);//
}        

void FormatMeldung_BoschEaps_block(void)
{
	unsigned int nb1,nb2,MD;
	long ber, hilf; 
	unsigned char MD1,MD2,MD3,MD4,MH;
	char szZahl[4],szLinie[6];
	szZahl[3]='\0';
	szLinie[5]='\0';       

//printDbgLevel(DebugBmzIfInfo, "B0","§");
	if(!strcmp(Bosch_Meld.szGruppe,Hilf_Block.szGruppeZwei))    // beide MG gleich, dann
	{                                                         // Block für Melder
 		nb1=atoi(Bosch_Meld.szMelder);
		nb2=atoi(Hilf_Block.szMelderZwei);
    if((nb1>nb2) && (nb2 != 0))                             // nb2 gesetzt, aber kleiner Start
    {
      hilf  = nb1;                                          // dann tauschen
      nb1   = nb2;
      nb2   = hilf;
    }
		
		for(ber=nb1;ber<=nb2;ber++)                             // über Bereich laufen
		{
		  itoa_3(ber,szZahl);                                   // aktueller Melder
		  strncpy(Bosch_Meld.szMelder,szZahl,4);                  // als ASCII
		  //------------------------ Codieren für Bosch ------------- 
      MD1= (unsigned char)ber;                              // Codieren f.Updates
		  MD1 &= 0xf0;
		  MD1= MD1 >> 4;
		  MD2= (unsigned char)ber;
		  MD2 &= 0x0f;
		  DATEN[13]= MD1 + 0x30;
		  DATEN[14]= MD2 + 0x30;

      FormatMeldung_BoschEaps();                            // auswerten
    }
  } //Ende Block für Melder
  else  // Block für Gruppen
  {
		if(!strcmp(Bosch_Meld.szMelder,Hilf_Block.szMelderZwei)) 	// beide Melder gleich (implizite Voraussetzung f.korrekten Bereich!)
    {
 			nb1=atoi(Bosch_Meld.szGruppe);
			nb2=atoi(Hilf_Block.szGruppeZwei);
      if((nb1>nb2) && (nb2 != 0))                           // nb2 gesetzt, aber kleiner Start
      {
        hilf  = nb1;                                        // dann tauschen
        nb1   = nb2;
        nb2   = hilf;
      }
		
			for(ber=nb1;ber<=nb2;ber++)                           // über Bereich laufen                                    
			{
//			 	itoa_5(ber,szLinie);                              // aktuelle Gruppe
				itoa_0(ber,szLinie,5);
			 	strncpy(Bosch_Meld.szGruppe,"000000",6);              // als ASCII
	 			Bosch_Meld.szGruppe[6]='\0';
	 			strncat(Bosch_Meld.szGruppe,szLinie,5);
		    //------------------------ Codieren für Bosch ------------- 
        MD= (unsigned int)ber;                              // Codieren f.Updates
        
        MD &=0xff00;
        MD = MD >> 8;
        MH = (unsigned char) MD;
        MD1 = MH;
        MD1 &= 0xf0;
        MD1 = MD1 >> 4;       		// z1
        MD2 = MH;
        MD2 &= 0x0f;           		// z2
        MD= (unsigned char)ber; 
        MD &= 0x00ff;
        MH = (unsigned char) MD;
        MD3 = MH;
        MD3 &= 0xf0;
        MD3 = MD3 >> 4;						// z3
        MD4 = MH;
        MD4 &= 0x0f;							// z4
        
        MD1 = MD1 + 0x30;
        MD2 = MD2 + 0x30;
        MD3 = MD3 + 0x30;
        MD4 = MD4 + 0x30;

		  	DATEN[3]=MD3;
		  	DATEN[4]=MD4;
		  	DATEN[5]=MD1;
		  	DATEN[6]=MD2; 				  					  			    

        FormatMeldung_BoschEaps();                          // auswerten
      }//for
    }//Melde gleich
  }//else
}

//--------------------------------------------------------------------------     
void BoschTxChar (com_t com,unsigned char c)
{

  CommTxChar(com, c);                                       // zur BMZ
} 

//--------------------------------------------------------------------------     
void BoschTxString(com_t com,unsigned char *str)
{
  unsigned char bcc, i;
  BoschTxChar(com, 0x02);                                   // STX
  bcc = 0x00;
  for (i = 1; i <= str[0]; i++)
  {
    bcc ^= (str[i] >>4) ^ (str[i] & 0x0f);
    BoschTxChar(com, (str[i] >>4)    | 0x30);
    BoschTxChar(com, (str[i] & 0x0f) | 0x30);
  }
  BoschTxChar(com, 0x03); bcc^= 0x03;                       // ETX
  BoschTxChar(com, bcc);                                    // BCC
} 

//************************************************************** BOSCH: Meldungshandling
void MeldungSuchen_up(void)                                             // für BOSCH Update von bestehendem Text
{	
	//int i;
  TextUpdate(&Bosch_Meld);  // Text holen
/*
	printDbgLevel(DebugBmzIfInfo, "BFS41","§");
	printDbgLevel(DebugBmzIfInfo, "Grp",Bosch_Meld.szGruppe);
	printDbgLevel(DebugBmzIfInfo, "Me",Bosch_Meld.szMelder);
	printDbgLevelInt(DebugBmzIfInfo, "Mod",Bosch_Meld.cModus,3);
	printDbgLevel(DebugBmzIfInfo, "T1",Bosch_Meld.szText1);
	printDbgLevel(DebugBmzIfInfo, "T2",Bosch_Meld.szText2);
	printDbgLevel(DebugBmzIfInfo, "T3",Bosch_Meld.szText3);
*/
	Bosch_Meld.cDStatus = 0;
	Bosch_Meld.msgSource = sSrcBmz;
	//CommTxString(COM1, "\tMeldungSuchen_up:");for(char i=0;i<20;i++)CommTxChar(COM1, Bosch_Meld.szText1[i]);//
	MsgUpDate(Bosch_Meld, sSrcBmz);   // Text verbreiten
}

//----------------------------------------
void TextUpdate(struct MELDUNG *s)
{ 
  int i,j;
  char szU[2];
  char TextU[51];//SH240807 1Zeichen mehr=sicher Terminiert
  char Anzahl;

  szU[0]=DATEN[21];                                                     // LZ rechnen 21/22 = Gesamtlänge Telegramm
  szU[1]=DATEN[22];
  Anzahl=b_daten_2(szU);
  Anzahl=Anzahl - 0x0b;                                                 // 0B = Byte0 Datenteil                   
	//CommTxString(COM1, "\tTextUpDate1:");for(char i=0;i<20;i++)CommTxChar(COM1, s->szText1[i]);//

  //for(i=0;i<50;i++)                                                     // temp.String vorbereiten NOTA:unterminiert
    //TextU[i]=' ';
  memset(TextU,0,sizeof(TextU));//SH240807 terminiert
  for(i=0;i<20;i++) {                                                  	// Ziel Strings vorbereiten
    //s->szText1[i]=' ';                                                // A -> beide Texte, D -> nur Text2
    s->szText2[i]=' '; }
  s->szText2[20] =0x00;
  //TextU[39]      =0x00;

	j=0;
	//for(i=0;i<(Anzahl*2-3);i++)//DESCHD: while (DATEN[23+i] != 0x03) zus i++!
  i=0;
  while((DATEN[23+i] != 0x03) && (DATEN[24+i] != 0x03) && (j < 50))
  {
    szU[0]=DATEN[23+i];                                                 // 0B * 2 + STX = 23 Pos. 1.High-Nibble
    szU[1]=DATEN[24+i];

    TextU[j]=b_daten_2(szU);

    i++;j++;  i++;
//    if (j > 39) break;                                                // 244 mögliche Zeichen! Überlauf vermeiden
  }                                                                     // typisch: 32 Zeichen im Textfeld auf 5000er
  if(j < 50) TextU[j] = 0x00;                                           // Ende mit Terminator markieren

//  if (RH_Geraet == '5') {                                             // öster.FBF-B?
  if (szAnpassung[1] == 'D')
  {                                          // öster.FBF-B?
		// ab hier österreichische Variante
		unsigned char Last_Space, k;                                          // 'Schleppzeiger' Anf.letztes/umgebrochenes Wort
		struct
		{
				unsigned char SPC:1;                                              // Space (ignore multiple)
				unsigned char EL2:1;                                              // End of Line 2
				unsigned char EL1:1;                                              // End of Line 1
		} InFl;                                                       // Innere Flags
		//Init
		InFl.SPC    = 1;
		InFl.EL2    = 0;
		InFl.EL1    = 0;
		Last_Space  = 0;
		j = 0; k = 0;
		//Auswerten
		for (i=0; i < 50; i++)                                                // genau 1x über ganzen Puffer
		{
			if (!InFl.EL2)                                                      // bis inkl. Zeile 2 fertig
			{
				if (InFl.EL1)                                                     // Zeile 1 fertig = in Zeile 2
				{
					if (TextU[i] == 0x00)                                           // EOT?
					{
						s->szText2[k]     = 0x00;                                     // Zeile 2 terminieren
						InFl.EL2          = 1;                                        // alles fertig
					}
					else                                                            // laufender Text
					{
						if ((0x00 < TextU[i]) && (TextU[i] <= 0x20))                  // Steuerzeichen oder Space
						{
							if (!InFl.SPC)                                              // erstes Space
							{
								InFl.SPC      = 1;                                        // Wiederholung sperren
								s->szText2[k] = 0x20;                                     // EIN Leerzeichen schreiben
								k++;                                                      // nächste Schreibposition
							}
						}
						else                                                          // druckbares Zeichen
						{
							s->szText2[k]   = TextU[i];                                 // übernehmen
							s->szText2[k+1] = 0x00;                                     // und terminieren
							InFl.SPC        = 0;                                        // ist kein Space
							k++;                                                        // nächste Schreibpositionen
						}
						if (k == 20)                                                  // Zeilenende erreicht?
						{
							InFl.EL2 = 1;                                               // merken
							s->szText1[k]   = 0x00;                                     // terminieren
						}
					}
				}
				else                                                              // noch in Zeile 1
				{
					if (TextU[i] == 0x00)                                           // EOT?
					{
						s->szText1[j]     = 0x00;                                     // Zeile 1 terminieren
						k                 = 0;                                        // Index Zeile 2 rücksetzen
						s->szText2[k]     = 0x00;                                     // auf Leerstring rückstellen
						InFl.EL2          = 1;                                        // alles fertig
					}
					else                                                            // laufender Text
					{
						if ((0x00 < TextU[i]) && (TextU[i] <= 0x20))                  // Steuerzeichen oder Space
						{
							if (!InFl.SPC)                                              // erstes Space
							{
								InFl.SPC      = 1;                                        // Wiederholung sperren
								s->szText1[j] = 0x20;                                     // EIN Leerzeichen schreiben
								Last_Space    = j;                                        // Position merken
								k             = 0;                                        // Index Zeile 2 rücksetzen
								s->szText2[k] = 0x00;                                     // auf Leerstring rückstellen
								j++;                                                      // nächste Schreibposition
							}
						}
						else                                                          // druckbares Zeichen
						{
							s->szText1[j]   = TextU[i];                                 // übernehmen
							s->szText2[k]   = TextU[i];                                 // Zeilenumbruch vorbereiten
							s->szText2[k+1] = 0x00;                                     // und terminieren
							InFl.SPC        = 0;                                        // ist kein Space
							j++; k++;                                                   // nächste Schreibpositionen
						}
						if (j == 20)                                                  // Zeilenende erreicht?
						{
							InFl.EL1 = 1;                                               // merken
							s->szText1[j]   = 0x00;                                     // terminieren
							//DM: if ((TextU[i+1] <= 0x20)          // Steuerzeichen oder Space = Umbr.überflüssig
		//           if( ((0x00 <= TextU[i+1]) && (TextU[i+1] <= 0x20))          // Steuerzeichen oder Space = Umbr.überflüssig
							if( (TextU[i+1] <= 0x20)          // Steuerzeichen oder Space = Umbr.überflüssig
								|| (InFl.SPC   == 1)                                      // letztes Z.umbruchgeeignet
								|| (Last_Space == 0) )                                     // Umbruch unmöglich
							{
								k             = 0;                                        // Index Zeile 2 rücksetzen
								s->szText2[k] = 0x00;                                     // auf Leerstring rückstellen
								InFl.SPC      = 1;                                        // führende Leerzeichen ignorieren
							}
							else                                                        // erforderlicher Umbruch
							{
								for (j = Last_Space; j < 20; j++)                         // ab letztem Leerz. in Zeile 1
									s->szText1[j] = 0x20;                                   // Textfragment löschen
							}
						}
					}
				}
			}
		}
		while (strlen(s->szText1) < 20) strcat(s->szText1, " ");
		while (strlen(s->szText2) < 20) strcat(s->szText2, " ");
  }
  else
  {                                                             // deutsch und 'international'
  	// ab hier deutsche Variante
  	//Neu 3Zeilig, Umlaute korr SH240807
  	//SH250312 erste Zeile war bei Systemstoerungen nur GrNr sonst leer

  	Format5_2(s);//GetLinie5(&Bosch_Meld);GetMelder5_2(s);	//SH250312
  	switch (s->cModus & 0x4f)  //auch beim Reset wega ESPA, Drucker und CoKG
  	{
  			case SET_ALARM:
  							strcpy(&s->szText1[9], (char *)s_feuer_12[currentLanguage]);
  							break;
  			case SET_REVISION:
  							strcpy(&s->szText1[9], (char *)s_revision_12[currentLanguage]);
  							break;
  			case SET_VORALARM:
  							strcpy(&s->szText1[9], (char *)s_voralarm_12[currentLanguage]);
  							break;
  			case SET_STOERUNG:
  			case SET_SYSTEMSTOERUNG:	//SH250312
  							strcpy(&s->szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG));
  							break;
  			case SET_ABSCHALTUNG:
  			case SET_SYSTEMABSCHALTUNG:	//SH250312
  							strcpy(&s->szText1[9], get_s_abschaltung(LEN_12));
  							break;
  	}//switch

  	//weitere Texte
  		if (/*sysconpro_config.TexteNurInZeile2() || */!sysconpro_config.BetriebsartMuenchenStadt())//Nur Zeile2 Text || nicht Muenchen Stadt) //SH261029 "Neue Anzeigeformat" nur Z2-3
  		{
  			strncpy(s->szText2, TextU, 20);
  			if(strlen(TextU)>20)strncpy(s->szText3, &TextU[20], 20);
  		}
  		else//alle Zeilen: BetriebsartMuenchenStadt
  		{
  			if(s->cModus==SET_ALARM)
  			{
  				strncpy(&s->szText1[9], TextU, 11);
  				if(strlen(TextU)>11)strncpy(s->szText2, &TextU[11], 20);
  				if(strlen(TextU)>31)strncpy(s->szText3, &TextU[31], 20);
  			}
  			else
  			{
  				strncpy(s->szText2, TextU, 20);
  				if(strlen(TextU)>20)strncpy(s->szText3, &TextU[20], 20);
  			}
  		}//else
  		fb20(s->szText1);
  		fb20(s->szText2);
  		fb20(s->szText3);
  		 //CommTxString(COM1, "\tTextUpDate2:");for(char i=0;i<20;i++)CommTxChar(COM1, s->szText1[i]);//
  }// ende deutsch
}


void ParseTime(void)//Zeit aus Telegramm extrahieren
{
	char fl_time = 0,i;
	char Puffer[] = {"01.01.1970 00:00"};
  Bosch_Meld.TimeStamp = 0;

  for(i=19;i<31;i++)  //"Zeitfeld" prüfen
  {
    if(DATEN[i] != 0x30)
    {
      if(DATEN[i] > 0x39) //nicht BCD
      {
        fl_time = 0; //ohne Zeit abbrechen
        i = 0x20;
      }
      else
      {
        switch(i) //stellenabhängiger Wertebereich
        {
          case 19: //10er Sekunden
          case 21: //10er Minuten
						if(DATEN[i] > 0x35)
						{
							fl_time = 0; //ohne Zeit abbrechen
							i = 0x20;
						}
						else
						{
							fl_time = 1; //könnte gültige Zeit werden
						}
          break;

          case 23: //max 23 Uhr
						if((DATEN[i] & 0x0f) * 10 + (DATEN[i+1] & 0x0f) > 23)
						{
							fl_time = 0; //ohne Zeit abbrechen
							i = 0x20;
						}
						else
						{
							fl_time = 1; //könnte gültige Zeit werden
						}
          break;

          case 25: //max 31 Tage
						if((DATEN[i] & 0x0f) * 10 + (DATEN[i+1] & 0x0f) > 31)
						{
							fl_time = 0; //ohne Zeit abbrechen
							i = 0x20;
						}
						else
						{
							fl_time = 1; //könnte gültige Zeit werden
						}
          break;

          case 27: //max 12 Monate
						if((DATEN[i] & 0x0f) * 10 + (DATEN[i+1] & 0x0f) > 12)
						{
							fl_time = 0; //ohne Zeit abbrechen
							i = 0x20;
						}
						else
						{
							fl_time = 1; //könnte gültige Zeit werden
						}
          break;

          default:
          	fl_time = 1; //könnte gültige Zeit werden
          break;
        }
      }
    }
  }
  if(fl_time)
  {
  	Puffer[0]   = DATEN[25];
    Puffer[1]   = DATEN[26];
    Puffer[3]   = DATEN[27];
    Puffer[4]   = DATEN[28];
    Puffer[6]   = '2';
    Puffer[7]   = '0';
    Puffer[8]   = DATEN[29];
    Puffer[9]   = DATEN[30];

    Puffer[11]  = DATEN[23];
    Puffer[12]  = DATEN[24];
    Puffer[14]  = DATEN[21];
    Puffer[15]  = DATEN[22];
    Bosch_Meld.TimeStamp=GetUxTimeFromStr(Puffer);
  } else {
		Bosch_Meld.TimeStamp = GetUxTimeFromDt(&current_time);
	}
}
//------------------------------------------------------------------------------
//------------------------------------------------ FBF ab Version FPA 2.17.1.1 / UGM 2040 2017

void Fbf_Led(void)//#CHK wenn in IstTelFuerFat_BoschEaps() von BMZ erkannt
{
 	char sFBF[2];
 	unsigned int iFBF;
 	
	sFBF[0]=DATEN[11];     
  sFBF[1]=DATEN[12];
  iFBF=b_daten_2(sFBF);
  //printDbgLevelHex(DebugBmzIfInfo, "1. LEDs empfangen", FBF_Leds);//
  //CommTxString(COM1, "\tOK LED1 von BMZ:");CommTxChar(COM1, iFBF);//
	FBF_Leds=(unsigned char) iFBF;
	Set_FBF_Led(FBF_Leds);//SH250311
}

void Fbf_Led_Loeschanlage(void)//#CHK	wenn in IstTelFuerFat_BoschEaps() erkannt			// nicht getestet !!!!
{
 	char sFBF[2];
 	unsigned int iFBF;
	
	sFBF[0]=DATEN[7];     
  sFBF[1]=DATEN[8];
	iFBF=b_daten_2(sFBF);
	if(iFBF == 0x01)
		FBF_Leds |= 0x20;
	if(iFBF == 0x02)
		FBF_Leds &= ~0x20;		
	Set_FBF_Led(FBF_Leds);//SH250311
	//CommTxString(COM1, "\tLED_Loe von BMZ:");CommTxChar(COM1, iFBF);//
}

void Set_FBF_Led(unsigned char cFBF)// in ProzessFAT() zyklisch empfangene FBF_Leds -> ArrFBFIn
{

	FBFNewState = cFBF;		//LED zustände
	
	if(FBFNewState != FBFOldState)
	{
		//CommTxString(COM1, "\tLED von BMZ:");CommTxChar(COM1, FBFOldState);CommTxChar(COM1, cFBF);//

		// printDbgLevel(DebugBmzIfInfo, "2. Process_M_State neue LED",0);//SH debug
		// ÜE Ab
		if((FBFNewState & 0x08) && !(FBFOldState & 0x08))
		{
			//CommTxString(COM1, " Ue ab ON");//
			FBFLed2Arr(LED_UE_Ab, tLED_ON);//(T_RTFIRE, TR_OFF);//LEDs an FBF
			FBFOldState |= 0x08;
			//return;
		}
		if(!(FBFNewState & 0x08) && (FBFOldState & 0x08))
		{
			//CommTxString(COM1, " Ue ab OFF");//
			FBFLed2Arr(LED_UE_Ab, tLED_OFF);//( T_RTFIRE, TR_ON);
			FBFOldState &= ~0x08;
			//return;
		}

		// Akustik Ab
		if((FBFNewState & 0x02) && !(FBFOldState & 0x02))
		{
			//CommTxString(COM1, " Ak ab ON");//
			FBFLed2Arr(LED_Akustik, tLED_ON);//(T_SOUNDER, TR_OFF);
			FBFOldState |= 0x02;
			//return;
		}

		if(!(FBFNewState & 0x02) && (FBFOldState & 0x02))
		{
			//CommTxString(COM1, " Ak ab OFF");//
			FBFLed2Arr(LED_Akustik, tLED_OFF);//( T_SOUNDER, TR_ON);
			FBFOldState &= ~0x02;
			//return;
		}

		// Brandfall Ab
		if((FBFNewState & 0x01) && !(FBFOldState & 0x01))
		{
			//CommTxString(COM1, " BFS ab ON");//
			FBFLed2Arr(LED_Brandfall, tLED_ON);//( T_FIRECTRL, TR_OFF);
			FBFOldState |= 0x01;
			//return;
		}
		if(!(FBFNewState & 0x01) && (FBFOldState & 0x01))
		{
			//CommTxString(COM1, " BFS ab OFF");//
			FBFLed2Arr(LED_Brandfall, tLED_OFF);//( T_FIRECTRL, TR_ON);
			FBFOldState &= ~0x01;
			//return;
		}

		// ÜE Ausgelöst
		if((FBFNewState & 0x10) && !(FBFOldState & 0x10))
		{
			//CommTxString(COM1, " Ue ausg ON");//
			FBFLed2Arr(LED_UE_Ausg, tLED_ON);//( T_RTFIRE, T_ACTIVE);
			FBFOldState |= 0x10;
			//return;
		}
		if(!(FBFNewState & 0x10) && (FBFOldState & 0x10))
		{
			//CommTxString(COM1, " Ue ausg OFF");//
			FBFLed2Arr(LED_UE_Ausg, tLED_OFF);//( T_RTFIRE, T_INACTIVE);
			FBFOldState &= ~0x10;
			//return;
		}

		// BMZ Rückstellen
		if((FBFNewState & 0x04) && !(FBFOldState & 0x04))
		{
			//CommTxString(COM1, " BMZr ON");//
			FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);//( T_SYSTEM, T_ALARM);
			FBFOldState |= 0x04;
			//return;
		}
		if(!(FBFNewState & 0x04) && (FBFOldState & 0x04))
		{
			//CommTxString(COM1, " BMZr OFF");//
			FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);//( T_SYSTEM, T_RESET);
			FBFOldState &= ~0x04;
			//return;
		}

		// Löschanlage aktiv
		if((FBFNewState & 0x20) && !(FBFOldState & 0x20))
		{																									// Frame 1BH nicht getestet !!!!
			//CommTxString(COM1, " Loe ON");//
			FBFLed2Arr(LED_LoeschAnlage, tLED_ON);//( T_EXTING, T_ACTIVE);
			FBFOldState |= 0x20;
			//return;
		}
		if(!(FBFNewState & 0x20) && (FBFOldState & 0x20))
		{
			//CommTxString(COM1, " Loe OFF");//
			FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);//( T_EXTING, T_INACTIVE);
			FBFOldState &= ~0x20;
			//return;
		}
	}
}
/* in moduldata.c FBFLed2Arr()
void Send2Fbf(unsigned char Process, unsigned char Element, unsigned char State)// LEDs -> ArrFBF
{
	int i;
	
	//printDbgLevel(DebugBmzIfInfo, "3. LED an FBF",0);//debug SH
	
	for(i=0;i<6;i++)  
		{
			if(!ArrFBFData[i].FBFInProcess)
				{ 
					ArrFBFData[i].FBFInProcess = Process;
					ArrFBFData[i].FBFInElement = Element;
					ArrFBFData[i].FBFInState = State;				
					return;		
				}	
		}
}
*/
void BoschTxFbf(com_t com,unsigned char *str)//#CHK senden an Bosch
{
  unsigned char bcc, i;
	
  BoschTxChar(com, 0x02);                                               // STX
  bcc = 0x00;
  for (i = 0; i < 6; i++)
  {
    bcc ^= (str[i] >>4) ^ (str[i] & 0x0f);
    BoschTxChar(com, (str[i] >>4)    | 0x30);
    BoschTxChar(com, (str[i] & 0x0f) | 0x30);
  }
  BoschTxChar(com, 0x03); bcc^= 0x03;                                   // ETX
  BoschTxChar(com, bcc);                                                // BCC
} 

void Send2FbfBosch(void)//neue FBF-Taste an Bosch zu senden //neue Variante FAT/FBF/SM4 (alt: FBF-B und SIT war anders)
{
	//CommTxString(COM1, "\tSend2FbfBosch() neu:");CommTxChar(COM1, SendFbfFrame2[5]);//
	BoschTxFbf(COM_BMZ,SendFbfFrame2);

	//printDbgLevel(DebugFrontendIfInfo, "Send2FBFBosch Taste",0);//
	if(SendFbfFrame2[5]&0x24)	//SH250519 Taste geloest senden
	{
		//CommTxString(COM1, "\t  ->zu loesen");//
		SendFbfFrame2[5] &= ~0x04;				// RESET BIT zurücksetzen
		SendFbfFrame2[5] &= ~0x20;				// Summer aus BIT zurücksetzen
		tmr_TasteFrei = SetTimer(200, OnTimerTasteFrei);//SH250519
	}
	SENDFBF=0;		//gesendet
}

void OnTimerTasteFrei(void)//SH250519 Taste BMZr und Summer aus wieder loslassen senden
{
	//CommTxString(COM1, "\t Sende Taste losgelassen in Timer");//
	//auch wenn schon anderer Tastendruck drin(anderes Bit)
	StoppTimer(tmr_TasteFrei);
	KillTimer(&tmr_TasteFrei);
	SendFbfFrame2[5] &= ~0x04;				// RESET BIT zurücksetzen	
	SendFbfFrame2[5] &= ~0x20;				// Summer aus BIT zurücksetzen	
	SENDFBF=1;
}

//------------------------------------------------------------------------------
void Process_FBF_Key_old(void)//Tasten aus ArrFBF ->BMZ_cmd() ->senden an BMZ //frueher Process_M_Request()
{
	//alte variante: FBF-B und SIT war anders)
	uint8_t OutElement;
	uint8_t OutState;
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//CommTxString(COM1, "\t\tBosch Process_FBF_Key_old() aus Arr FBF-Taste old: ");// alt SIT/FBF-B
		switch (OutElement)
		{
			/* gibts FBF-C nicht:
			case Taste_Brandfall:
													//CommTxString(COM1, "BFS ");//
													if (OutState == T_DOWN)
														//CommTxString(COM1, "DOWN was tun");
													else
														//{CommTxString(COM1, "UP was tun");}//
													break;
			case Taste_UE_Ab:
													//CommTxString(COM1, "UEab ");//
													if (OutState == T_DOWN)	{
														//{CommTxString(COM1, "DOWN was tun");}//
														//UE_ABGESCHALTET = 1;
													} else {
														{CommTxString(COM1, "UP was tun");}//
														//UE_ABGESCHALTET = 0;
													}
													break;
			case Taste_UE_Pruefen:
													//CommTxString(COM1, "UEpruef ");//
													if (OutState == T_DOWN)
														{CommTxString(COM1, "DOWN was tun");}//
													else
														{CommTxString(COM1, "UP was tun");}//
													//alt: umschalten
													//if (!UE_ABGESCHALTET) {
													//if (UEP)
														//FBF_State &= ~0x04; //CommTxString(COM1, "UP was tun");}//
													//else
														//FBF_State |= 0x04; //CommTxString(COM1, "DOWN was tun");}//
													UEP = !UEP;
													//}
													break;
			*/
			case Taste_Akustik:
													//CommTxString(COM1, "Akustik(Austria Summer) ");//
													if (OutState == T_DOWN)
														BMZ_cmd(AKUSTIK);//CommTxString(COM1, "DOWN");}//
													//else
														//CommTxString(COM1, "UP was tun?");//
													break;
			case Taste_Alarmierung_Ab:
													//CommTxString(COM1, "Alarmierung Austria=Sirenen) ");//
													if (OutState == T_DOWN)
														BMZ_cmd(0x97);//CommTxString(COM1, "DOWN");}// CMD 97?!
													//else
														//CommTxString(COM1, "UP was tun?");//
													break;

			case Taste_BMZ_Rueck://OK
													if (OutState == T_DOWN)
													{
														//CommTxString(COM1, "BMZr DOWN ");//
														BMZ_cmd(BMZRESET);
													}
													//else CommTxString(COM1, "BMZr los=nix tun?");//
													break;
			case Taste_Summer_Ab:
													if (OutState == T_DOWN)
													{
														if (sysconpro_config.SummerAbZurBMZSenden() ) BMZ_cmd(AKUSTIK);//CommTxString(COM1, "SummerAb DOWN(Austria: Akustik) ");}//
														summer_pressed(); //SH250821 lokal
													}
													//else CommTxString(COM1, "Summer los=nix tun?");//
													break;
			default							:
													//CommTxString(COM1, );CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//
													printDbgLevelInt(DebugBmzIfInfo, "FBF_Key_old Unbekannte Taste:", OutElement, 2);
													break;
		}//switch
	}//if
}

void Process_FBF_Key_new(void)//Tasten aus ArrFBF ->BMZ_cmd() ->senden an BMZ //frueher Process_M_Request()
{
	uint8_t OutElement;
	uint8_t OutState;
	if(SENDFBF) return;//letzte Taste noch zu senden

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//CommTxString(COM1, "\t\tBosch Process_FBF_Key_new() FBF-Taste: ");//
		switch (OutElement)
		{
			case Taste_Brandfall:
													//CommTxString(COM1, "BFS ");//
													if (OutState == T_DOWN){
														//CommTxString(COM1, "DOWN");//
														SendFbfFrame2[5] |= 0x01;
													}else{
														//CommTxString(COM1, "UP");//
														SendFbfFrame2[5] &= ~0x01;
													}
													SENDFBF=1;//FBF-Taste senden
													break;
			case Taste_UE_Ab:
													//CommTxString(COM1, "UEab ");//
													if (OutState == T_DOWN)	{
														//CommTxString(COM1, "DOWN");//
														SendFbfFrame2[5] |= 0x08;
														//UE_ABGESCHALTET = 1;
													} else {
														//CommTxString(COM1, "UP ");//
														SendFbfFrame2[5] &= ~0x08;
														//UE_ABGESCHALTET = 0;
													}
													SENDFBF=1;//FBF-Taste senden
													break;
			case Taste_UE_Pruefen:
													//CommTxString(COM1, "UEpruef ");//
													if (OutState == T_DOWN){
														//CommTxString(COM1, "DOWN ");//
														SendFbfFrame2[5] |= 0x10;
													}else{
														//CommTxString(COM1, "UP");//
														SendFbfFrame2[5] &= ~0x10;
													/*alt: umschalten
													if (!UE_ABGESCHALTET) {
														if (UEP)
															FBF_State &= ~0x04; //CommTxString(COM1, "UP was tun");}//
														else
															FBF_State |= 0x04; //CommTxString(COM1, "DOWN was tun");}//
														UEP = !UEP;
													}
													*/
													}
													SENDFBF=1;//FBF-Taste senden
													break;
			case Taste_Akustik:
													//CommTxString(COM1, "Akustik(Austria Summer??) ");//
													if (OutState == T_DOWN){
														SendFbfFrame2[5] |= 0x02;//BMZ_cmd(AKUSTIK);
														//CommTxString(COM1, "DOWN");//
													}else{
														//CommTxString(COM1, "UP");//
														SendFbfFrame2[5] &= ~0x02;
													}
													SENDFBF=1;//FBF-Taste senden
													break;
			case Taste_Alarmierung_Ab:
													//CommTxString(COM1, "Alarmierung Austria=Sirenen??) ");// bleibt nach alten Shema? oder gibts Bit?
													if (OutState == T_DOWN){
														BMZ_cmd(0x97);//altes shema CMD 97?!
														//CommTxString(COM1, "DOWN");//
													}
													//else CommTxString(COM1, "UP was tun");//

													SENDFBF=1;//FBF-Taste senden
													break;

			case Taste_BMZ_Rueck://OK
													if (OutState == T_DOWN){
														//CommTxString(COM1, "BMZr DOWN ");//
														SendFbfFrame2[5] |= 0x04;//BMZ_cmd(BMZRESET);	wieder lösen nach senden
														//BoschTxChar(ComE,0x05);//sofort senden	??
													}
													else
													{
														OnTimerTasteFrei();//SH250519
														//CommTxString(COM1, "BMZr los=Sofort OnTimer ");//
													}
													SENDFBF=1;//FBF-Taste senden
													break;
			case Taste_Summer_Ab:
													if (OutState == T_DOWN)
													{
														//BMZ_cmd(AKUSTIK);
														//CommTxString(COM1, "SummerAb DOWN(Austria: Akustik??) ");//
														if (sysconpro_config.SummerAbZurBMZSenden() ) SendFbfFrame2[5] |= 0x20;//wieder lösen nach senden
														summer_pressed(); //SH250821 lokal
													}
													//else	CommTxString(COM1, "Summer los=nix tun ");//
													SENDFBF=1;//FBF-Taste senden
													break;
			default							:
													//CommTxString(COM1, "Unbekannte Taste:");CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//
													printDbgLevelInt(DebugBmzIfInfo, "FBF_Key_new Unbekannte Taste:", OutElement, 2);
													break;
		}//switch
	}//if
}

#endif





































