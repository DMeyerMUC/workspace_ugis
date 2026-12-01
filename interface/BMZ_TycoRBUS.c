/******************************************************************************************************************
*                                                                       
 *  FILE        :BMZ_TycoRBUS.c
*  DATE        :04.11.2013                                              
*  DESCRIPTION :Auswertung Tyco Protokoll auf RBUS                      
*  CPU TYPE    :H8/3052BF u. 2368                                       
*  Created     :Ch.K.                                                   
*  Rev.        :1.0                                                     
*  Copyright 2008,2009 SCHRANER GmbH                                    
*                                                                       
*  Überarbeitung Ver.e: Zeile 130 ifdef FBF-B eingefügt sonst keine Komm
*                     Zeile 619-655, 1195-1242                          
*                     bei FBF-B und SIT wenn Netzwerkzentrale:          
*                     <Zentr>/<MGr>/<Meld>                              
*                     -> bei SIT mit Zusatztext MGr. auffüllen  				 
*                                                                       
*                                                                       
*  MeldungSuchen(void) Wenn Sonderfunktion5 (Syscon) <Zentr>.<MGr>/<Meld>
*							sonst  <Zentr>/<MGr>/<Meld>   													 
*	Z.1674 OnTimerDelay(void) und ResetTimerDelay() Timer auskommentiert
*
* SH20150410 Sirene ab: BMZ toggelt aber FBF-B nicht: nach senden Taste->BMZ: bei nächsten Poll Tastendruck lösen->BMZ (Z.361 BMZKomm()
* SH151106 muss doch TEB heissen anstatt TER?! geändert
* SH151125 Version f: Auswerung if(Länge==Count) nicht count>Länge, Fehlerausschluss: Polls in Aufzeichnung(BMZ_Komm); TAT-Teit von 3ms->4ms
* SH160829 TAT_Timer() auch TM5_Timer ausschalten, BMZ_Komm() Timer immer erst starten wenn Telegramm für mich und korrekt, InitBMZ bei TM5 auch TM5_Timer() aufrufen
*          nach 3vergeblichen Pollversuchen aus vermeindlichen Aufzeichnung-Tel flüchten
* SH160913 Poll während Aufzeichnung: nicht weniger als 4 -> FBF-B an Testanlage Melder 14/20/22 geht nicht richtig
*          Version "g"
*	SH170508 Trace[] raus, TyLow[] TCntTL und Wastearray begrenzen
* SH170601 "Auswerten" raus ersetzt: Tyco.RBF; Fehlerbehandlung in BMZ_Komm()-> Version h
* SH171011 Version i: JP14(DIP4) einstellen 4/5ms TAT; Auswerten erst wenn beide Teile bei 2Teiligen Meldungen 'E'... BMZ2High(), ProzessBMZ()
* SH181127 Ver.j: vor Anlauf 5sec prüfen ob Adresse doppelt(5sec nachdem 1.Zeichen Empfangen)  
* SH190510 Ver.k: TycoParse() Vorbelegung Texte nur Blanc sonst evtl. Zeichen noch drin  (Änderung fat5.c "ABSCHALTUNG"; OnTimerInitBMZ() "Adresse OK" nur 5sec anzeigen; "STG..." anzeigen bei 2x Taste AL(fat5.c)                                                       
* SH190701 Löschanlage + BFS LED-Ansteuerung hinzu(zus. Änderung in fat5.c)
* SH190716 if(TRACE) außer Ruhepolling RX+TX senden
* SH191106 immer mit Ax antworten
* SH191126 Löschen mit for()->memset, BOM bis Auswertung OK(keine Protokollbeschreibung), Trace Ausgabe BOP/BOM, Lö/BFS-LED OK wenn erwartetes Datagramm
*	SH191206 Ver. "l" Fertig LED Lö(FBF-B) steuerung über BMZ, LED BFS steuerung wie gehabt über Liste. UpdateFbfLed() hinzu, BOM-Auswertung berichtigt
* SH220309 Tasten sichern wenn Tyco.TBF==1 und senden wenn frei
* SH220603 ESPAstoerung aus RelErrStatus senden, LEDAlarmierung+BattStör+NTStör+LadeStör von BMZ auswerten
* SH220607 FLED_... -> tLED_...
* SH220817 Nur 1 Timer fuer TAT/TM5/BMZ; periodische Meldungen(Zeit stellen nach BMZ, AL-Zaehler, Batt/NT/Ladestoerung hinzu. Abarbeitung geordnet
* SH220921 Ver."b" Nach Lampentest auch in Stoerebene, Display FBF-C nur 4Zeilig, FBF-C letzte Alarm bei Taste Alarm... auch MS2209xx (Zulasssung ÖNorm nun OK?!)
* SH221108 Kritik Tyco: F00 antworten zu schnell! -> immer TAT abwarten. Flags auch aendern wenn ==1(war"if(TX_Flag==0)"-> "if(...<2)"
* SH221114 Ver."c" Antwort immer erst nach TAT(bei TM5 nochmal senden(eigentlich schon zu spät!),
* 					TX_Flag immer setzen vor TimerRestart, SCI-Timer nur starten wenn an mich=Antwort zu senden, ACK(POK) von BMZ nur auswerten wenn grad keine Aufzeichnung!
* SH230109 Ver.d: Timer 2ms -> Antwort in TAT(2-4ms) und TM5(4-6ms), nicht in ProcessBMZ() wenn TAT rum. Fehlerbehandlung Aufzeichnung schon nach 1Byte wenn moeglich
* SH230124 Ruhetext anzeigen nur vom BS gesteuert!
* SH230227 Ver.d bleibt(nun 02d00): 3ms-Timer(sonst Komm zu FT ganz schlecht) Antwort auch <3ms moeglich mit delay 500us(ohne Delay unt Antwort3...6ms geht schlecht da BMZ wohl eher pollt)
* SH230228 Version z = SendBefehlInTyOut() VERSIONREPLY Modul meldet sich als FBF-B
* SH230309 Version e: Timer läuft nicht immer - nur 5ms-TM5-Timer und 30sec Leitungsstoerung
* DM230812 Alarmzaehler erfassen hinzu
**********************************************************************************************************************/
//Profile sendet PanelRequest 30sec nach RBus läuft(Antwwort von FBF) bzw. dann alle 5min. Meldungen kommen erst nach PanelRequest!(auch wenn RBus schon vorher läuft)
//jede Minute sendet BMZ Allgemeine Infos(Uhrzeit, Alarmzähler)
//BMZ pollt auch "unbelegte" Adressen alle ca. 14sec an -> keine Leitungsstörung an Schraner-Modul wenn an BMZ unbekannte Adr. eingestellt!

//Ruheebene: Uhrzeit+3Zeilen Ruhetext
//Abschaltungen nicht erste und letzte sondern erste und zweite angezeigt
//Voralarme und Feueralarme im Datagramm nicht zu unterscheiden! (beide CAT=0x38=3=Feuer)
//Inspektionsalarme werden nicht ausgegeben(nur im internen Ereignisspeicher
//TAL gibts in Austria nicht

/*Umlaute Tyco: ASCII CP850
ä=0x84
Ä=0x8e
ö=0x94
Ö=0x99
ü=0x81
Ü=0x9a
ß=0xe1*/
//MeldungSuchen() Text(Umlaute) konvertieren nach ISO8859-1 bei MsgAdd oder schon in TyHigh[]?

/*
 * Aenderungen SM4:
 * pragma section DeviceInfo
 * "FatHeader.cBMZAdr" -> "deviceConfig->cBmzAdr"
 * COM0_HDRE
 * if(TRACE) -> if(traceLevel == TraceBMZ)
 * HDTE/HDRE raus da in seriell geregelt
 * struct status Flag -> struct statusFlag Flag;
 * COM_BMZ unsigned char -> com_t
 * In InitBMZ() auch InitBMZInfo() aufrufen oder Anpassungsname auch kopiern
 * SET / RESET -> tSET / tRESET
 * T_ACTIVE / T_INACTIVE -> TR_ON / TR_OFF (LED Löschanlage)
 * als BMZ2: COM2 statt COM4F
 * Auswahl BMZ-Schnittstelle: JP11 in Syscon
 * MsgAdd() / DeleteMsg() nun 2.Parameter
 * SH220513 (deviceConfig->szErweiterungen[1] & 0x10) -> if(deviceConfig->cOptIf1 & 0x02)  Punkt anstatt / als Trennzeichen
 * SH221013  if(deviceConfig->cOptIf1 & 0x10,20)  log.Mgr bzw. E-Stör anzeigen
 * SH220803 Empfang TycoRBus aus Interrupt
 * SH231130 Anzeige nach Format5_2() und in SIT "MGr/Mel ALARM" bei Feuer
 *
 *
 * TODO wenn LogicalZone MGr nicht trennen in BmzNr(2) und MGR(3) sondern 5stellig MGr
 * Todo: COM2 oder Com0 nutzbar als COM_BMZ
 */
//BFS: S=Ausgang; R=Relais; L=Steuerlinie??? siehe NSC Systemmeldung() bzw. fbf_C.c: MeldungSpecialAnzeigeAustria()
#include "init.h"
#ifdef BMZ_TycoRBUS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "BMZ_Interface.h"
#include "BMZ_TycoRBUS.h"

//device_hw
#include "hardware.h"

//shared
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "strings.h"
#include "moduldata.h"
#include "meldungen.h"
//#include "control.h" //#define ALARM, BMZF, TBF... frueher BMZ_Profisys.h bzw. control.h bzw. bmz.h
#include "syscon.h"
#include "timeUTC.h"
#include "display.h"
#include "anzeige.h"
#include "frontend.h"


//---------------------- globale Variablen
unsigned char tmr_Delay;                                                //Ersatz für Zeitbasis mit altem OS
uint8_t tmr_Leitungsstoerung;
uint8_t tmr_TM5;
uint8_t JetztSenden=false;																							//Flag dass in ProcessBMZ zu senden

unsigned char tmr_InitBMZ;																							//Timer nach start um zu prüfen ob Adresse doppelt vergeben //SH181127
unsigned char buf_Aku;                                                  //Akustik ab "last state"
unsigned char buf_EIR0;                                                 //Puffer aufgelaufene Frame/Overflow/Parity-error
com_t COM_BMZ=COM0;																												//BMT-Com je nach JP11 Com4 oder COM0

//unsigned char tmr_LEITUNGSSTOERUNG = 0xff;                            //normal: unbelegter Timer
struct MELDUNG BMZ_Meld;
//char DebugString[10];

struct statusFlag Flag;                                                 //Flags Betriebszustand
volatile struct TFlags Tyco;                                            //Kommunikationsstatus
struct TCount TCnt;                                                     //Index auf Puffer
char TKhold;                                                            //Key hold: disguising while delay
char T_NTX;                                                             //noTX: Fehlerzähler für TX-Abbruch
unsigned char TPseudo;                                                  //Pseudopunkte 1-8
//unsigned char TReal;                                                    //Output-Realpunkt 1-8 (9-24 nicht vorhanden im FBF-B)
//unsigned char TPM1;                                                     //Output-PulseMode1
//unsigned char TPM2;                                                     //Output-PulseMode2
unsigned char TPP1;                                                     //Output-PulsePattern1
unsigned char TPP2;                                                     //Output-PulsePattern2
unsigned char TySQtime;                                                 //Countdowntimer 1min für BOM
unsigned char TyOut[16];                                                //Sendepuffer komplettes Packet
unsigned char TyLow[43];                                                //Eingangspuffer low level-Ebene (gibt kein Tel>40 -> wird gelöscht)
unsigned char TyHigh[64];                                               //Eingangspuffer high level-Ebene
unsigned char cR_NodeAdr;                                               //Node Adresse am RBUS
const unsigned char TyInd[]={0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80};	//Maske für BOM-Adresse
volatile unsigned char TX_Flag=0xFF;																		//Flag was zu senden: 0=Ruhe, 1=Poll(F00), 2=POK, 3=TyOut-Antwort, 4=nach TAT ERR senden, 0xdf=warte auf 1.Zeichen, 0xef=Adressprüfung läuft, 0xff=Adresse doppelt: Klappe halten
volatile unsigned char PollFlag = 1;																		//0: Telegrammaufzeichnung läuft gerade

unsigned char WCnt=0;																										//Zähler in wastearray (Ziel für Telegramme während laufender Auswertung)
unsigned char TastenBuffer[MaxTastenBuffer];														//Tasten die nicht gesendet werden konnten weil Tyco.TBF==1
int Meldung_inBMZ[5];


#ifdef BMZ_TycoRBUS //SH211008 gleiche Anpassung aber getrennter Name
	#pragma section DeviceInfo	//
	const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="TYCO ";		// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="RBUS ";		// 9..13  ID Zentrale ID Zentrale: Tyco RBus
	const unsigned char devVer[1]  ="e";			  // 14..15 ID Interface Version (alte Gen = "l")
	const uint8_t LicenceBmzBit    = 11;			 			// 15 Bit in der Lizenzierung
	#pragma section
#endif
//7b  Formatierung für Plug&Play ermöglicht
//7c  Meldertexte reaktiviert
//-----------------------------------

//Prototypen
//static void OnTimerBmzSciAbholen(void); nun Interrupt SH220803
void BMZ_Komm(unsigned char cZeichen);//eigener Versuch
static void SendBefehlInTyOut(char cmd);    						//Befehle an BMZ senden = FBF-Befehl in TyOut[]
static void TAT_Timer (void);								//TyOut[0] setzen und senden an COM_BMZ
static void TM5_Timer (void);								//zu spät=senden abbrechen

//static void SCI_Timer(void);								//ein Timer als Zeitbasis TAT und TM5
static void SCI_Timer_Restart(void);// = RestartTimer(): busy&Pollme, pollme, BOPme
static void SCI_Timer_Stop(void);// = StoppTimer():
//-------------------------
static void BMZ2High(void);
static void BMZ_BOM(void);
static void AuswertTyHigh(void);
static void BMZ_chksum(void);
static void MeldungSuchen(void);      //hier P&P vorbereiten
static unsigned char Adr2Hex(char adr);
static void FbfTaste2Bmz(void);
//static void SetMsgAusBit(uint8_t Byte2,char myMode);//Msg erstellen/loeschen aus Bit(Byte2=RealPoint9-16) => nie genutzt in BMZ
//--------------------------
static void InitProcessBMZ(unsigned char RX_char);//Während Init bei jedem empfangenen Zeichen zur Adressprüfung
static void OnTimerInitBMZ(void); //Timer: Adressprüfung beendet
//static void UpdateFbfLed(unsigned char cLed, unsigned char cSet);//LEDs schalten - auch über RedBus übermittelt SH191202
void RestoreTasten(void);//Tasten die zwischengespeichert weil Tyco.TBF==1
void StoerungAusByte(uint8_t cByte);//Weitere Stoerbits aus Type E9 siehe 4.Periodical Transmission
static void OnTimerLeitungsstoerung(void);
void ReplaceUmlautTycoRBus(char *pCharOut,char *pCharIn, uint8_t Count);//Umlaute BMZ-> ANSI



//TIMER=======================================================================================================================================================
static void SCI_Timer_Restart(void)// = RestartTimer() bei PollMe oder jedes Zeichen Datagramm an mich
{
	JetztSenden=true;//bereit zum senden
	ReStartTimer(tmr_TM5);
	//CommTxString(COM1, "\trestart OnTimerLeitungsstoerung");//
	ReStartTimer(tmr_Leitungsstoerung);
	if(Flag.SComm)
	{
		LeitungsstoerungOff();//"Leitungsstoerung BMZ" loeschen
	  //StandardAlarmAnzeige();
	}

}
static void SCI_Timer_Stop(void)// = StoppTimer()
{
	JetztSenden=false;//
	StoppTimer(tmr_TM5);
	//TX_Flag und Tyco.TBF bleibt = etwas zu senden -> nach next Poll

	if(Tyco.TBF)TX_Flag=3;//SH221114

}

static void OnTimerLeitungsstoerung(void)//nach 30sec (tmr_Leitungsstoerung)
{
	//CommTxString(COM1, "\tOnTimerLeitungsstoerung erkannt!");//
	if(Flag.SComm==0) LeitungsstoerungOn();//keine Komm mehr "Leitungsstoerung BMZ"
	Flag.SComm = 1;

	//in SCI_Restart() Timer_Leitungsstoerung restart und wenn(Flag) Leitungsstoerung loeschen

}


//INIT========================================================================================================================================================
/********************************************************************
*      	Name:				InitBMZInfo																			*
*				Funktion:		Meldungen fuer Programmstart Initialisieren     *
*				Version:																										*
*				Bearbeiter:																									*
********************************************************************/
void InitBMZInfo()	//SH230301 erweitert
{
	char szTemp[4];
	strcpy(szBMZTyp,"TYCO");//

	if(sysconpro_config.BMZSchnittstelleAktiv())//Bit0=BMZ Schnittstelle aktiv
	{
		strcat(szBMZTyp," RBus Adr:");//
		itoa( deviceConfig->cBmzAdr,szTemp,10);//SH220627
		strcat(szBMZTyp,szTemp);//und Adresse SH230301
	}
	else strcat(szBMZTyp," RBus");//
}

/********************************************************************
*      	Name:				InitBMZ																					*
*				Funktion:		Initialisierung der BMZ     										*
*				Version:																										*
*				Bearbeiter:																									*
********************************************************************/
void InitBMZ()									// Programmstart Initialisieren
{
  //unsigned char i=0;
	InitBMZInfo();
	
	//Tyco.TBF  = 0;	//Init: 1=TransmitBuffer full == etwas zu senden( etwas in TyOut)
  Tyco.RBF  = 0;	//1= recivebuffer full == "auswerten"
  //Tyco.TXE  = 0;	//Transmit Error
  Tyco.ADM  = 0;	//Adress Match
  Tyco.SQL  = 1;	//Sequence lost
  //Tyco.MCB  = 0;	//Multicast byte
  Tyco.TEB  = 1;  // Status "Reset gedrückt"
  TCnt.TO   = 0;	//
  TCnt.TL   = 0;	//TyLow-Counter
  TCnt.TH   = 0;	//
  Flag.SComm= 0;	//Leitungsstoerung BMZ
  T_NTX     = 0;
  //CommTxString(COM1, "\tSync245");//
  SendBefehlInTyOut(BMZ_SYNC);

  InitCom(COM0,br19200,paNone,db8,sb1);//benutzt als COM_BMZ
  //InitCom(COM2,br19200,paNone,db8,sb1);//SH220103 BMZ2=COM2(bisher COM4)
  //EN_0_DR(tRECEIVE);

	TX_Flag=0xdf;															//warten auf erstes Zeichen -> dann Adressprüfung	//SH181127 hinzu

	tmr_TM5 = SetTimer(5, TM5_Timer);					//SH230309
	StoppTimer(tmr_TM5);//

	tmr_Leitungsstoerung=SetTimer(30000, OnTimerLeitungsstoerung);//30000=30sec SH230308
	ReStartTimer(tmr_Leitungsstoerung);
/*
	for(i=0;i<0xff;i++)Trace[i]=0;//trace-Array leeren (füllen bei Rx-Interrupt / senden wenn Zeit ist ##TODO
	RxTrace=0;
	TxTrace=0;
*/

	cR_NodeAdr = deviceConfig->cBmzAdr;//Unterscheidung SIT/FBF-C in flashprg.c

}

/********************************************************************
*      	Name:				InitProcessBMZ
*				Funktion:		nach Reset vorerstprüfen ob Adresse doppelt vorhanden(5sec Ansprung bei jedem empfangenen Zeichen)
*				Version:		1.0
*				Bearbeiter:	S.H.	27.11.2018
*
*				Überarbeitung:
*
********************************************************************/
void InitProcessBMZ(unsigned char RX_char)
{
	/*zbB. Adresse 5:
		Poll von BMZ: 		0x75
		Antw. von Modul: 	0x85 | 0x95 | 0xa5 | 0xb5 =da antwortet jemand anderes!
	*/

	//während prüfen: TX_Flag=0xef
	static unsigned char RX_Buf[4]={0,0,0,0};//Buffer letzte 3 Zeichen -> darf nie
	static unsigned char Buf_cnt=0;//Zähler in Buffer
	unsigned char i=0;//Poll_me=POL|cR_NodeAdr POK_me=F00|cR_NodeAdr;

	//Wenn Fehler erkannt = Klappe halten/nix tun
	if(TX_Flag==0xff)return;

	//alle Zeichen in Buffer
	RX_Buf[Buf_cnt]=RX_char; Buf_cnt++;
	if(Buf_cnt>3)Buf_cnt=0;//Ringbuffer  //DM220808 Der Fehler liegt hier Es gibt nur RX_Buf[0] .. RX_Buf[3]

	//Wenn Poll me && POK_me -> jemand anders antwortet=Adresse doppelt -> TX_Flag=0xff,

	for(i=0;i<4;i++)
	{
		if(RX_Buf[i] == (POL|cR_NodeAdr))//Poll_me
	 		if( (i<3 && (RX_Buf[i+1]==(F00|cR_NodeAdr))) || (i==3 && (RX_Buf[0]==(F00|cR_NodeAdr)))	)//folgendes Zeichen POll_me_OK
			{
				TX_Flag=0xff;//Adresse doppelt
				//CommTxString(COM1, "\t Klappe halten");//
			}
	}
}

/********************************************************************
*      	Name:				InitProcessBMZ
*				Funktion:		nach 5sec prüfen ob Adresse in RBus bereits vorhanden
*				Version:		1.0
*				Bearbeiter:	S.H.	27.11.2018
*
*				Überarbeitung:
*				SH190510 "RBus Adresse OK" nur 5sec anzeigen
********************************************************************/
void OnTimerInitBMZ(void)
{
	//nach 5sec: ff=Adresse war doppelt | ef=adresse war nicht doppelt
	//prüfen Adresse war doppelt->Fehlermeldung Display und Klappe halten
	//Adresse wird bei MX alle 1,06sec angepollt wenn nicht antwortet, wenn antworet alle 0,02sec

	//anderer hat auf diese Adresse geantwortet
	if(TX_Flag==0xff)
	{
		special_state(special_generic);													// beliebige Display-Anzeige aktivieren
		DispString(firstline() + 1, 0, "RBus-Adresse doppelt");	// Anzeigen in Display: Adresse doppelt
		stopp_special_generic(5000);														// nach 5s wieder normale Display-Anzeige
		Flag.SComm = 1;
  	LeitungsstoerungOn();//keine Komm mehr "Leitungsstoerung BMZ"
		//OnTimerBMZ() stoppen sonst auch Leitungsstörung
		StoppTimer(tmr_InitBMZ);//Prüfung Ende -> Normalbetrieb oder Stillstand //SH190510 hinzu
	}

	//Adresse war nicht doppelt SH190510 hinzu
	else if(TX_Flag == 0xef)
	{
		if(Tyco.TBF)TX_Flag=3;//SH221114
		else TX_Flag=0;//ab jetzt normalbetrieb -> TX_Flag in Normalbereich
		Tyco.RBF=0;
		//Tyco.TBF=0; //Init
		PollFlag=1;
		//TimerFlag=0;//kein Timer laeuft
		SCI_Timer_Stop();
		special_state(special_generic);												// beliebige Display-Anzeige aktivieren
		DispString(firstline() + 1, 0, "RBus-Adresse OK");		// Anzeigen in Display: Adresse OK
		stopp_special_generic(5000);													// nach 5s wieder normale Display-Anzeige
		ReStartTimer(tmr_InitBMZ);

	}

	//normalbetrieb(warten auf 1 Zeichen kann nicht sein da Timer erst bei ersten Zeichen gestartet)
	else if(TX_Flag <= 0xdf)
	{
		//test nochmel SH221114:
		if(Tyco.TBF)TX_Flag=3;//SH221114
		else TX_Flag=0;//ab jetzt normalbetrieb -> TX_Flag in Normalbereich
		Tyco.RBF=0;
		PollFlag=1;
		//TimerFlag=0;//kein Timer laeuft

		//CommTxString(COM1, "\tWiso hier1?");//letztes mal bei Adresspruefung
		StoppTimer(tmr_InitBMZ);//Prüfung Ende -> Normalbetrieb oder Stillstand
	}
}


//TIMER========================================================================================================================================================

/********************************************************************
*      	Name:				TAT-Timer																  			*
*				Funktion:		Kommunikation BMZ überwachen; 							    *
*										TAT abgelaufen-> TyOut senden										*
*										Antwort = 0,5ms ... 6ms													*
*										Muss <TM5(6ms) sein!!(dann wird nächster angesprochen)*
*				Bearbeiter:		S.H.																					*
*				Überarbeitung: 																							*
*																																		*
********************************************************************/
void TAT_Timer (void)
{
	//aufgerufen nach TAT und in ProcessBMZ() wenn TAT bereits bgelaufen
	unsigned int i=0;
	if(TX_Flag<2)
		if(Tyco.TBF) TX_Flag=3;//SH221114 nochmal prüfen ob Antwort anstelle Pollantwort senden

	//if(TimerFlag != 2) CommTxChar(COM1, '?');// wiso hier? 2=nachsenden, 0=gestoppt

	switch(TX_Flag)
		{
			case 0:	//wiso hier?
							//CommTxChar(COM1, '?');	//
							return;//= kein Timer stop,TX_Flag bleibt 0 ... läuft bis TM5 = Flg setzen und in ProcessBMZ() senden?

			case 1: //Poll-Antwort F00/F01--------------------------------------------------------------------93
							if(Tyco.RBF)//bin grad mit auswerten beschäftigt
							{
								CommTxChar(COM_BMZ, F01 | cR_NodeAdr );
//								if(TRACE)CommTxChar(COM1, F01 | cR_NodeAdr );	//mit "gerade besetzt" antworten
								//CommTxChar(COM4, F01 | cR_NodeAdr );				//debug
							}
							else//normale Pollantwort
							{
								CommTxChar(COM_BMZ, F00 | cR_NodeAdr );					//mit"bereit" antworten
//								if(TRACE)CommTxChar(COM1, F00 | cR_NodeAdr );
							}
							break;
			case 2://POK = ACK senden
							//Tyco.ECH  = 1;													//-----------------------------------------------D3
							CommTxChar(COM_BMZ, (POK | cR_NodeAdr));  //POK
//							if(TRACE)CommTxChar(COM1, POK | cR_NodeAdr );
							//CommTxChar(COM4, (POK | cR_NodeAdr));  //debug
							break;

			case 3://TyOut senden
							TyOut[0] = 0xA0  +  cR_NodeAdr;  														 //----------------------------A3...
							for(i = 0; i <= (TyOut[1]+1); i++)CommTxChar(COM_BMZ, TyOut[i]);
						//for(i = 0; i <= (TyOut[1]+1); i++)CommTxChar(COM4, TyOut[i]);//debug
							Tyco.TBF=0;//jetzt gesendet!! SH220815
							break;
			case 4: //ERR senden weil Cheksum falsch----------------------------------------------------------23
							CommTxChar(COM_BMZ,	(ERR | cR_NodeAdr));
//							if (TRACE)CommTxChar(COM1, (ERR | cR_NodeAdr));
							memset(TyLow,0,10);									//löschen
							TCnt.TL   = 0;
							break;

			default://noch Init: 0xdf/ef/ff
							//
							//CommTxChar(COM1, '=');//
							break;
		}

	if(Tyco.TBF)TX_Flag=3;//SH221114
	else TX_Flag=0;//gesendet
	//Tyco.TBF bleibt!! SH220815
	//TimerFlag=0;
//CommTxChar(COM1, '#');//
	SCI_Timer_Stop();//SH220805 TAT+TM5 wenn TX_Flag wird bei next poll gesendet


}

/********************************************************************
*      	Name:				TM5-Timer																  			*
*				Funktion:		Kommunikation BMZ überwachen; TM5=6ms				    *
*				Version:																										*
*				Bearbeiter:		S.H.																					*
*				Überarbeitung: 		SH220805																					*
*																																		*
********************************************************************/
void TM5_Timer (void)//jegliches senden einer Antwort zu spät - reinquatschgefahr
{
	//CommTxChar(COM1, 0x58);//CommTxChar(COM1, TimerCounterSCI);CommTxChar(COM1, TimerFlag);//
	//TAT_Timer();///Antwort erzwingen: sendet Antworten 2x direkt hintereinander!!

	switch(TX_Flag)//nur 1Byte-Antwort
			{
				case 0:	//wiso hier?
								return;//= nur Timer stop,
								break;
				case 1: //Poll-Antwort F00/F01--------------------------------------------------------------------93
								if(Tyco.RBF)//bin grad mit auswerten beschäftigt
									CommTxChar(COM_BMZ, F01 | cR_NodeAdr );
								else//normale Pollantwort
									CommTxChar(COM_BMZ, F00 | cR_NodeAdr );					//mit"bereit" antworten
								break;
				case 2://POK = ACK senden
								CommTxChar(COM_BMZ, (POK | cR_NodeAdr));  //POK
								break;
				case 4: //ERR senden weil Cheksum falsch----------------------------------------------------------23
								CommTxChar(COM_BMZ,	(ERR | cR_NodeAdr));
								memset(TyLow,0,10);									//löschen
								TCnt.TL   = 0;
								break;
				default: break;//Taste senden bei next Poll
			}

	if(Tyco.TBF)TX_Flag=3;//SH221114
		else TX_Flag=0;//gesendet

	//if(PollFlag==0)
	//	{memset(TyLow,0,10); TCnt.TL=0; PollFlag=1;}			//wenn Aufzeichnung Pause zu groß (folgendes gehört nicht mehr dazu)
 	SCI_Timer_Stop();//SH220805
}





//PROCESS========================================================================================================================================================

/********************************************************************
*      	Name:				ProcessBMZ																			
*				Funktion:		zyklisch aufgerufen in while(1)							    
*				Version:																										
*				Bearbeiter:		Chr. R.																				
*				Überarbeitung: S.H. 3.12.2013																
*									BMZ_Komm() anstatt BMZ2FBFB()											
*									Sirenen aus durch langen Druck"Summer ab" auskommentiert 
*																																		
********************************************************************/
void ProcessBMZ(void) 
{
	//unsigned char i=0;
	static unsigned char OldEspaStoer=0xFF;

	//prüfen ob ESPA gestört SH221006 korr (IFStatus -> RelErrStatus)
	if (OldEspaStoer != (RelErrStatus & RelErrESPA) )//0x08
	{
		//TODO erst mal auch anderes SM3 gestoert - explizit ESPASTOER als IfStatus hinzu
		//SetByte(&RelErrStatus, RelErrESPA, ON);
		//if (RelErrStatus & RelErrESPA)

		if (RelErrStatus & RelErrESPA)
			SendBefehlInTyOut(ESPASTOER);
		else//wieder OK
			SendBefehlInTyOut(~ESPASTOER);

		OldEspaStoer = (RelErrStatus & RelErrESPA);//abgearbeitet
	}


	//Abholen COM0 in 2ms-Zimer(oder SCI-Interrupt?)
 	//Prüfung ob Adresse doppelt läuft/Adresse=doppelt	//SH181127 hinzu
	if(TX_Flag>=0xdf)
	{
		//InitProcessBMZ();	//angesprungen bei jedem empf Zeichen: prüfen ob Adresse doppelt
		return;						//sonst nix auswerten
	}
 
 	//wenn komplettes Telegramm in Buffer erstmal auswerten (BOM oder BOP)
 	if(Tyco.RBF) 
	{
/* MS230906: Trace jetzt in Sende-/Emfpangsroutinen
 		if(traceLevel == TraceBMZ)//if(TRACE)
		{
			if((TyLow[0] & 0xf0) == BOM)for(i=0;i<(TyLow[3] +4);i++)CommTxChar(COM1,TyLow[i]);//Trace BOM außer Ruhepolling 	SH191126
			else 												for(i=0;i<(TyLow[1] +2);i++)CommTxChar(COM1,TyLow[i]);//Trace BOP außer Ruhepolling 	SH191126
		}
*/
		//for(i=0;i<4;i++)WasteArray[i]=0;	//Wastearray leeren
		WCnt   = 0;												//Wastearraycounter
		//empfangenes auswerten/reagieren
		if((TyLow[0] & 0xf0) == BOP) BMZ2High(); //BOP-Datagramm? ->auswerten
		else if((TyLow[0] & 0xf0) == BOM)
		{
			BMZ_BOM();//Multicast-Datagramm? ->Auswertung: auch an mich? Cheksum i.O.? => BMZ2High2()
			//Tyco.TBF=0; //bei BOM nix antworten -falls was zu sagen: später
			//CommTxString(COM1, "BOM");//
		}
		if(Tyco.RBF)AuswertTyHigh(); //  SH230224 auswerten texte aus Datagramm erst wenn ganz komplett(bei 2Teilen Tyco.RBF in BMZ2High() wieder gelöscht)
		
		//bereit für nächstes
		memset(TyLow,0,10);				//abgearbeitet -> löschen
		TCnt.TL   = 0;										//TyLow-Counter
		PollFlag=1;												//bereit für nächstes
		Tyco.RBF=0;											//bereit für nächstes
		//Timer abwarten mit senden
	}
  if (FBFAktiv)
  	FbfTaste2Bmz();

  if(JetztSenden)	{delay_us(500); TAT_Timer(); }//senden mit 0,5ms delay falls sofort
}


///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/******************************************************************************************************
*      	Name:					BMZ_Komm																		    																
*				Funktion:			erfassen der BMZ-Datagramme, Interrupt wenn zeichen empfangen	(COM0 oder COM4)  
*				Version:			1.0																																							
*				Bearbeiter:		S.H.	3.12.2013																																	
*				Überarbeitung:S.H.  25.11.2015 if(Länge==Anzahl anstatt if(Länge>Anzahl) in Aufzeichnung Telegramm
*				Überarbeitung S.H.  1.6.2017 Fehlerbehandlung - speciell Überlauf sowie Tyco.RBF=0(vorher ewig in Aufzeichnung geblieben)
*																																																			
*******************************************************************************************************/
void BMZ_Komm(unsigned char cZeichen)//dieses Zeichen Empfangen
{
	unsigned char chksum, i;// cZeichen, COM_BMZ;
	unsigned char fehler=0;// ausversehen in Aufzeichnung geraten 
	//static unsigned char PollFlag = 0;//wenn nicht: Telegrammaufzeichnung läuft gerade
	//unsigned char Auswerten=0;		//Flag dass komplettes Telegramm in Puffer welches bearbeitet werden muss
	//static unsigned char WCnt=0;//  Zähler in wastearray
	static unsigned char WasteArray[40];			//Array für Aufzeichnung während Auswertung

	TPseudo    &= ~0x80; //------------------------------------------------------------------------------ChrR

	/*START*/
	//Prüfung ob Adresse doppelt läuft/Adresse=doppelt	//SH181127 hinzu
	if(TX_Flag>=0xef)
	{
		InitProcessBMZ(cZeichen);	//noch prüfen ob Adresse doppelt
		return;						//sonst nix auswerten
	}
	//das ist das erste Zeichen -> Adressprüfung starten	//SH181127 hinzu
 	if(TX_Flag>=0xdf)
	{
		tmr_InitBMZ= SetTimer(5000, OnTimerInitBMZ);//5sec prüfen ob Adresse in RBus doppelt vorhanden
		ReStartTimer(tmr_InitBMZ);
		TX_Flag=0xef;//nun Adressprüfung
		return;						//sonst nix auswerten
	}
	

 	/*BETRIEB*/
	//POK von Zentrale = hat mich verstanden
 	if(PollFlag)//SH221114 keine laufende Aufzeichnung
	if(((cZeichen	& 0xf0)==POK) && ((cZeichen	& 0x0f)==cR_NodeAdr)	) 			//BMZ mein telegramm verstanden
	{
		memset(TyOut,0,4);//SH191126 als memset //for(i=0;i<4;i++)TyOut[i]=0;//löschen 
		PollFlag=0;
		TCnt.TL = 0;                                //Abgearbeitet -> Zähler zurücksetzen   
		//Tyco.ECH= 0;                                //Stabilize: Echo 'verhallt'----------------------------ChrR
		Tyco.RBF =0;               									//Recivebuffer wieder leer
		return;
	}

	/*BUSY*/ 					//komplettes Datagramm in TyLow derzeit in Auswertung
	if(Tyco.RBF)
	{
//CommTxChar(COM1, cZeichen);//  springt noch manchmal rein?!
		//Polling
		if(((cZeichen	& 0xf0)==POL) || ((cZeichen	& 0xf0)==FLG)	) 			//Angepollt oder mit Telegramm angesprochen
		{
			//Poll me
			if(((cZeichen & 0x0f) == cR_NodeAdr))       									//oder mit Telegramm angesprochen
			{
				if(TX_Flag==0)TX_Flag=1;//busy senden SH221114
				SCI_Timer_Restart();//TAT und TM5	und BMZ		 SH220805

				//TAT_Timer();//ohne Timer zwischendurch antworten -SH221114 darf nicht zwischendurch! muss 4ms warten!
				if(Flag.SComm == 1)															// Flag kein Leitungsbruch / Kommunikation
				{
					Flag.SComm =0;
					LeitungsstoerungOff();
					//CommTxString(COM1, "\tLeitungsstoerung behoben1");//
					//nicht nur SIT - in neuen Norm nix gefunden dass stehen bleiben muss SH220428
				}
			}
		}
		//Telegrammanfang:
		if		 ((cZeichen & 0xf0) == BOP) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
		else if((cZeichen & 0xf0) == BOM) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
		else if((cZeichen & 0xf0) == F10) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
		else if((cZeichen & 0xf0) == F11) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
		//else: von anderen: ERR, F00, F01, POK oder an andere: FLG, POL
		
		//Telegramm an/von Anderen aufzeichenen und löschen (kein Pollantwort falls Poll-me mit drin = reinquatscchen)
		if(PollFlag==0)
		{
			WasteArray[WCnt] = cZeichen;//Zeichen in "Muell" anhaengen
			if(WCnt<39)WCnt++;					  		//SH170508 begrenzt
			if(WCnt>=39)
			{
				memset(WasteArray,0,4);//SH191126 als memset //for(i=0;i<4;i++)WasteArray[i]=0;
				WCnt   = 0;
				PollFlag=1;//wieder Pollen
				//Tyco.RBF=0;//nun sollte doch fertig sein?!
			}
			//BOP
			if((WasteArray[0] & 0xf0) == BOP)
			{
				//vollständiges Telegramm
				if ((WCnt > (WasteArray[1]+1)) || WCnt==39)//SH170508 oder voll hinzu
				{	
					//CommTxChar(COM1, 0x09); for(i=0;i<WCnt;i++)CommTxChar(COM1, WasteArray[i]);//
					memset(WasteArray,0,4);//SH191126 als memset //for(i=0;i<4;i++)WasteArray[i]=0;
					WCnt   = 0;
					PollFlag=1;//wieder Pollen
					//Tyco.RBF=0;//nun sollte doch fertig sein?!
				}
			}
					
			//F10 oder F11 von anderen = komplett aufzeichnen und löschen
			else if(((WasteArray[0] & 0xf0) == F10) || ((WasteArray[0] & 0xf0) == F11)) 
			{
				if (WCnt > (WasteArray[1]+1))//komplett 
				{	
					PollFlag=1;//wieder Pollen
					//vollständig aber interessiert mich nich -> löschen
					memset(WasteArray,0,8);//SH191126 als memset //for(i=0;i<8;i++)WasteArray[i]=0;
					WCnt   = 0;
				}
			}
			//wenn Multicast: aufzeichnen und später auswerten TODO
		}//PollFlag==0
	}//BUSY


	/*FREI*/  //grad keine laufende Auswertung - warten auf	next Poll/Telegramm
	else//Tyco.RBF==0
	{
		//keine laufende Telegrammaufzeichnung: Zeichen
		if(PollFlag)
		{
			//Polling
			if(((cZeichen	& 0xf0)==POL) || ((cZeichen	& 0xf0)==FLG)	) 			//Angepollt oder mit Telegramm angesprochen
			{
				//Poll me
				if(((cZeichen & 0x0f) == cR_NodeAdr))       									//oder mit Telegramm angesprochen   
				{
					SCI_Timer_Restart();//TAT und TM5	und BMZ		 SH221114 erst nach TX_FLAG setzen
					//PMZ pollt auch unkonfigurierte Adressen alle ca. 14sec an! -> keine LtgStoe an Schraner-Modul //SH241115

					if(Flag.SComm == 1)															// Flag kein Leitungsbruch / Kommunikation
					{
						Flag.SComm =0;
						LeitungsstoerungOff();
						//CommTxString(COM1, "\tLeitungsstoerung behoben2");//
						//nicht nur SIT - in neuen Norm nix gefunden dass stehen bleiben muss SH220428
					}
					//Etwas senden?
					if(TX_Flag<2) //nicht noch ACK/NAK zu senden SH221108 auch wenn schon 1(f00 antworten) aendern
					{
						if(Tyco.TBF)
							TX_Flag=3;//TyOut senden
						else//eigentlich nix zu senden (!TBF & !TX_Flag)
						{
							TX_Flag=1;//wenn TAT abgelaufen F00/F01 senden
							//Tastendruck wurde bei letzten Poll gesendet - wieder loesn
							if		 (Tyco.TES){	SendBefehlInTyOut(~SIRENE);}//wenn Sirene abgeschaltet  -> Taste freigeben und senden(nicht ewig gedrückt)
							else if(Tyco.TEA){	SendBefehlInTyOut(~AKUSTIK);}//CommTxString(COM1, " Aku");}//Taste Akustik(Summer BMZ)
							else if(Tyco.TEB){	SendBefehlInTyOut(~BMZRESET);}//CommTxString(COM1, " Bmr");}//Taste BMZ-Rück			//SH151106 muss doch TEB heissen und nicht TER!
							else if(Tyco.TBF2) 	RestoreTasten();
							//bei uebernächsten TAT senden(diesmal Poll - dann TBF gesetzt-> senden)
						}
					}//TX_Flag
					//else: noch was zu senden (TX_Flag ==2/4 = ACK/NAK senden)
				}//Poll me
				else //Poll other oder von anderen:  POK, FLG, ERR, F00, F01
				{
					SCI_Timer_Stop();//TAT und TM5 SH220805
					//Tyco.TBF und TX_Flag bleibt
					TCnt.TL=0;

				}
			}//Poll
			
			else//Datagrammanfang
			{
			     if((cZeichen & 0xf0) == BOP) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
			else if((cZeichen & 0xf0) == BOM) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
			else if((cZeichen & 0xf0) == F10) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
			else if((cZeichen & 0xf0) == F11) PollFlag=0; 			//nicht mehr Pollen möglich bis Telegrammende
			//else: von anderen: ERR, F00, F01, POK oder an andere: FLG, POL
			}
		}//PollFlag==1
	
		//Telegrammaufzeichnung laeuft / Pollen deaktiviert (auch Datagramme an andere)
		if (PollFlag==0) 
		{
			//CommTxChar(COM1, cZeichen);
			TyLow[TCnt.TL] = cZeichen;				//Zeichen anhängen
			if(TCnt.TL<42)TCnt.TL++;					//SH170508 begrenzt
			if(TCnt.TL>=42)										//Ueberlauf
			{
				TCnt.TL=0;
				PollFlag=1;//Fehler Ueberlauf -> raus
			}

			//BOP
			if((TyLow[0] & 0xf0) == BOP)// "Ex..."
			{
				//vollständiges Telegramm
				if ((TCnt.TL == (TyLow[1]+2)) || TCnt.TL==42)//				//SH151124 nur richtige Länge SH170508 oder voll hinzu
				{	
					PollFlag=1;//wieder Pollen antworten
					//an mich
					if(((TyLow[0] & 0x0f) == cR_NodeAdr) )
					{
						SCI_Timer_Restart();//TAT und TM5	und BMZ		 SH221114 erst nachdem TX_Flag gesetzt
						chksum    = 0;
						for (i = 1; i <= TyLow[1]; i++)
							chksum -= TyLow[i];
						//Cheksum i.O.?
						if ((chksum == TyLow[TyLow[1] +1]) )//&& (buf_EIR0 == 0))     										//Cheksum && keine Übertragungsfehler
						{
							if(TX_Flag<2)TX_Flag=2;//nach TAT ACK(POK) senden SH221114
							//TAT_Timer();//SH220811 sofort bevor abgearbeitet und evtl TX_Flag umgestellt - erst mal raus?!
							Tyco.RBF=1;//Auswertung in nächsten ProcessBMZ()
						}
					
						//cheksum falsch
						else
						{
							memset(TyLow,0,8);//SH191126 als memset //for(i=0;i<8;i++)TyLow[i]=0;//löschen
							TCnt.TL   = 0;
							TX_Flag=4;//nach TAT ERR senden
							Tyco.RBF=0;
							PollFlag=1;//wieder Pollen antworten
						}
					}//an mich
				
					//nicht an mich
					else
					{
						memset(TyLow,0,8);//SH191126 als memset //for(i=0;i<8;i++)TyLow[i]=0;//löschen
						TCnt.TL   = 0;
						PollFlag=1;//wieder Pollen antworten
						//Zwischendurch wird niemand angesprochen:
						SCI_Timer_Stop();//TAT und TM5 SH220805 falls lief
						Tyco.RBF=0;
					}
				}//vollständig
				//else: nur anhaengen
			}//BOP
			
			//BOM
			else if((TyLow[0]& 0xf0) == BOM)//"11..." bis "1F..." fortlaufende Sequenznummer
			{
				if ((TCnt.TL == (TyLow[3] + 4))|| TCnt.TL==42)      //Size of Packet zzgl. BOM, Mcast1, Mcast2 und Checksumme ->vollständig = auswerten
       	{		
					//ReStartTimer(tmr_TAT);//AT abwarten bis Antwort //SH160826 verlagert
					//ReStartTimer(tmr_TM5);//wenn TM5 abgelaufen jegliche Antwort zu spät  //SH160826 verlagert
					//Timer starten??? da nicht antworten! SH191126 raus
					PollFlag=1;//wieder Pollen antworten
					Tyco.RBF=1;//Auswertung in nächsten ProcessBMZ()
					SCI_Timer_Stop();//TAT und TM5 SH220805
					//Cheksum erst in BMZ_BOM()
					
				}
			}
			
			//F10 oder F11 von anderen = komplett aufzeichnen und löschen
			else if(((TyLow[0] & 0xf0) == F10) || ((TyLow[0] & 0xf0) == F11)) //(sonst Risiko dass Poll-me mit drin = reinquatscchen)
			{
				if (TCnt.TL > (TyLow[1]+1))//komplett
				{	
					PollFlag=1;//wieder Pollen antworten
					Tyco.RBF=0;//nix Auswertung
					SCI_Timer_Stop();//TAT und TM5 SH220805
					//vollständig aber interessiert mich nich -> löschen
					memset(TyLow,0,8);//SH191126 als memset //for(i=0;i<8;i++)TyLow[i]=0;
					TCnt.TL   = 0;
				}
			}

			//Fehler-----------------------------------------------------------------SH230109 Fehler die nach einem Zeichen feststellbar sofort beheben
			//gelegentlich laufende Numme"0x40 ... 0x4f"
			if((TyLow[0] & 0xf0) == 0x40) 														fehler=2;
			//kein gültiger Anfang - warum aufzeichnen?? wie hergekommen?
			if(	(TyLow[0]  != 0) && (																							//nix drin = noch leer
					((TyLow[0] & 0xf0) != BOP) &&	 																 		//Telegramm(Ex...)
					((TyLow[0] & 0xf0) != BOM) &&																			//Multicast	(1x...)
					((TyLow[0] & 0xf0) != F10) &&																			//Antwort von anderem Modul( Ax...)->BMZ = aufzeichnen und löschen
					((TyLow[0] & 0xf0) != F11) ) 																			//Antwort von anderem Modul (Bx...) ->BMZ = aufzeichnen und löschen
					)																											fehler=5;


			if(TCnt.TL>2)//aufzeichnung läuft/gestartet... pruefen auf Fehler:
			{
				//Überlauf
				if(TCnt.TL>40) 																					fehler=1;			//Überlauf
				//fehlerhaftes Telegramm
				else if((( TyLow[0] & 0xf0) == BOM) && (TyLow[3] > 40))	fehler=6;		//so lange Telegramme gibts nicht
				else if((( TyLow[0] & 0xf0) == BOP) && (TyLow[1] > 38))	fehler=7;		//so lange Telegramme gibts nicht
				//was verpasst? - Pollt mich da jemand während vermeintlichen Aufzeichnung??		//SH151125
				else if(((cZeichen	& 0xf0)==POL) && ((cZeichen & 0x0f) == cR_NodeAdr) && TCnt.TL>3)	//Poll -auch wenn gerade Aufzeichnung
					if (( TyLow[TCnt.TL-1] == cZeichen ) && ( TyLow[TCnt.TL-2] == cZeichen )&& ( TyLow[TCnt.TL-3] == cZeichen )  ) //die letzten Zeichen auch schon Poll-me
																																fehler=8;			//kann nicht sein
			}
			//Fehlerbehandlung
			if(fehler)//löschen, wieder Pollen möglich //SH170601
			{
				//CommTxChar(COM1, 0xEE);CommTxChar(COM1, fehler);CommTxChar(COM1, TyLow[0]);CommTxChar(COM1, TyLow[1]);CommTxChar(COM1, TyLow[2]);//
				PollFlag=1;//wieder Pollen antworten
				Tyco.RBF=0;//nix Auswertung
				SCI_Timer_Stop();//TAT und TM5 SH220805
				memset(TyLow,0,10);
				TCnt.TL=0;
			}

			//else: noch unvollständiges Diagramm = nur anhängen
		}//PollFlag==0 aufzeichnen
		//else: Telegramm aber Start verpasst oder else von oben: von anderen: ERR, F00, F01, POK oder an andere: FLG, POL
	}//else (Ty.RBF==1)
}//

//////////////////////////////////////////////////////////////////////////////////////////////////////////////
/**************************************************************************************
*      	Name:				BMZ_BOM																				
*				Funktion:		Auswertung BOM-Telegramm = Rundmail
*										Aufgerufen in ProcessBMZ() wenn BOM und komplett					    
*				Version:																										
*																																		
***************************************************************************************/
void BMZ_BOM(void)
{
	unsigned int i=0;
	unsigned char chksum=0;
	/*
	if (TRACE == 0)//Testausgabe sofern nicht alles mitschneiden
	{
		CommTxString(COM1," **********************************BOM-Telegramm:");
		for(i=0; i<=(TyLow[3]+3); i++) CommTxChar(COM1,TyLow[i]);
		CommTxString(COM1,":Telegramm*********************** ");
	}
	*/
  //Beginn of Multicast
 
	
	//CommTxChar(COM1, 0x55);//debug test finde BOM: OK         
  Tyco.ADM  = 0;                                              //(noch) keine Adreßübereinstimmung
  if (cR_NodeAdr & 0x08)                                     //bit3
  {
		if (TyInd[cR_NodeAdr & 7] & TyLow[2]) Tyco.ADM = 1;      //MulticastByte2 Bit 0-7 für Adreßbereich 8-15
  }
	else 
	{
		if (TyInd[cR_NodeAdr & 7] & TyLow[1]) Tyco.ADM = 1;      //MulticastByte1 Bit 0-7 für Adreßbereich 0-7
  }
	//Tyco.ADM = 1;  //debug test: alles an mich 
 
	if (Tyco.ADM)                                               //eigene Adresse?
  {
		//CommTxChar(COM1, 0xAA);//debug test an mich:OK  
    chksum    = 0;
    for (i = 1; i <= TyLow[3]+2; i++)													// chksum = von Mcast1 bis Ende(vor CRC)
      chksum -= TyLow[i];
    if (chksum == TyLow[TyLow[3] +3])                         //Cheksumme richtig?
    {
			//CommTxChar(COM1, 0xBB);//debug test Cheksum:OK  
      //if (TRACE == 0)CommTxString(COM1, " ++++++BOM for me++++++ ");//Testausgabe bei BOM für mich && chksum i.O.
			BMZ2High();//auswerten (Sequenz missachtet -> wird eventuell doppelt ausgewertet -> falsches POK/ERR geantwortet ;)
			
	/*	auskommentiert am 15.1.2014
			TPseudo &= ~2;                                          //bit1 = Punkt7 MCError löschen
      if ((TySQtime  == 0) ||                                 //BOMtimeout abgelaufen = neue Sequenz oder
          ((Tyco.SQL  == 1) &&                                 //außer Sequenz jedoch
          ((TPseudo & 2) == 0))                               //OHNE Sequenzfehler!
				 )
//    if ((TyLow[0] & 0x0f) == 0)                           //Sequenznummer 
      {
        Tyco.SQL= 0;                                          //"in Sequenz"
        Tyco.SQC= TyLow[0] & 0x0f;                            //aktuelle Sequenznummer übernehmen
//      TySQtime= 60;                                       //60 sec für BOMtimeout
        TySQtime= 240;                                        //240 Viertel-sec für BOMtimeout
        TCnt.TH = 0;                                          //erstes Packet = Index rückstellen
        BMZ2High();
      }
      else
      {
        if (Tyco.SQL == 0)                                    //in Sequenz?
        {                                  
          if ((TyLow[0] & 0x0f) == ((Tyco.SQC +1) & 0x0f))    //nächstes Packet?
          {
            Tyco.SQC++;
//          TySQtime= 60;                                   //60 sec für BOMtimeout
            TySQtime= 240;                                    //240 Viertel-sec für BOMtimeout
            BMZ2High();                                       //zur High-Level-Auswertung
          }
					else                    
					{
						 if ((TyLow[0] & 0x0f) != Tyco.SQC)                //keine Wiederholung?
						 {
							Tyco.SQL = 1;                                   //SeQuence Lost                                   
							TPseudo |= 2;                                   //bit1 = Punkt7 MCError setzen
						 }
					}
        }
      }
	*/
    }
    else  //Cheksumme falsch
   	{
			TPseudo |= 2;                                           //bit1 = Punkt7 MCError setzen
			//CommTxChar(COM1, chksum);//debug test 
		}
   
  }
  else //nicht für mich
 	Tyco.SQL  = 1;                                            //wenn nicht adressiert, dann wohl nicht in Sequenz
 
						
	
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////
/**************************************************************************************
*      	Name:				BMZ2High
*				Funktion:		Auswertung BMZ-Telegramm + Antwort / TyHight[] zusammenstellen
*										Aufgerufen in ProcessBMZ() wenn BOP und komplett					    
*				Version:																										
*				Bearbeiter:		S.H. 3.12.2013																
*				Überarbeitung: SH171011 2Teilige Meldungen erst abarbeiten wenn komplett																							
*																																		
***************************************************************************************/
void BMZ2High(void)
{
	unsigned char i,j;
  char szDateTime[20]="01.01.2020 01:02:03";
  char szTmp[5]={0,0,0,0,0};
  unsigned short sJahr=0;
	unsigned char offset = 2;
	static unsigned char SendCounter=0;//### raus wenn RedBus-Befehle in Stack(sonst Uhr und ALZ gleichzeitig
	//
  if ((TyLow[0] & 0xf0) == BOM) 
	{
		offset = 4;//zzgl. 2 Multicast-Bytes
		//CommTxString(COM1, "\rBOM\r");//debug
		//if (TRACE == 0)CommTxString(COM1, " ++++++Auswertung BOM++++++ ");//Testausgabe bei BOM 
	}
	//else CommTxString(COM1, "\tBMZ2High Typ:");CommTxChar(COM1, TyLow[offset]);//
	
//<Ex> <Size> <Type> <Task> ...Data... <CRC>		
	switch (TyLow[offset])//Type = [2]
  {
	//Data Transport
	//case 0x26: //BOM - bei Aufzeichnung: Typ=0x26, Task=0x00 -> keine Protokollbeschreibung.
	case 0x27:                                                          
			      if (TyLow[offset +1] == 0x0b)                                     //Report-Manager Task?
			      {
			        //Einteilige Meldung 'C'
							if ((TyLow[offset +4] == 'C') && (TCnt.TH == 0))                //'C'=0x43 an PID-Position und kein High-Level-Puffer
			        {                                                               //Counter direkt aus LowLevelBuffer abarbeiten
								//CommTxChar(COM1, 0x0d);
								//for(j=0;j<42;j++)CommTxChar(COM1, TyLow[j]);//Debug	
								//CommTxChar(COM1, 0x0d);
			          if(TyLow[offset +2] == 0x02)                                  //STX?
			            if(TyLow[offset +11] == 0x03)                               //ETX?
			            {
			              i = 0;
			              if((TyLow[offset +5] == 'A') && (TyLow[offset +6] == 'L')) i = 1;//'A'=0x41, 'L'=0x4c = Alarm
			              if((TyLow[offset +5] == 'I') && (TyLow[offset +6] == 'S')) i = 4;//'I'=0x49, 'S'=0x53 = Abschaltung
			              if((TyLow[offset +5] == 'F') && (TyLow[offset +6] == 'L')) i = 2;//'F'=0x46, 'L'=0x4c = Stoerung
			              if((TyLow[offset +5] == 'C') && (TyLow[offset +6] == 'T')) i = 3;//'C'=0x43, 'T'=0x54 = Brandfall
			              Meldung_inBMZ[i] = 0;
			              for (j = offset +7; j <= offset +10; j++)
			              {
			                if ((TyLow[j] & 0xf0) == 0x30)                          //Ziffer?
			                {
			                  Meldung_inBMZ[i] = Meldung_inBMZ[i] * 10 + (TyLow[j] & 0x0f);
			                }
			                else
			                {
			                  Meldung_inBMZ[i] = 0;
			                  break;
			                }
			              }//for
			            }//if ETX
			         //Tyco.RBF=1; ??fehlt?? war nich drin oder nicht noetig?? -> muss Meldung_inBMZ[] auswerten
			        }
							//Zweiteilige Meldung 'E'=0x45
			        else             																						    //nicht 'C' = größeres Datagramm in mehreren Teilen
			        {
								//CommTxString(COM1, "\rTyLow - TyHigh:");//debug
								//CommTxChar(COM1, 0x0d);
								//for(j=0;j<42;j++)CommTxChar(COM1, TyLow[j]);//Debug	
								//CommTxChar(COM1, 0x0d);
								//for(j=0;j<63;j++)CommTxChar(COM1, TyHigh[j]);//Debug	
								//CommTxChar(COM1, 0x0d);CommTxChar(COM1, 0x0d);					

			 					//Hälften zusammenfügen
			          if(TyLow[offset +2] == 0x02) //1. Hälfte
								{
									TCnt.TH = 0;                     //STX -> Anfang TyHigh - ohne ETX noch nicht auswerten
									for (i = offset +2; i < TCnt.TL -1; i++)                      //TCnt.TL zeigt hinter(!) letztes Byte (chksum)
				          {
				            TyHigh[TCnt.TH] = TyLow[i];                                 //Daten kopieren TyLow->TyHigh
				            if (TCnt.TH < 63) TCnt.TH++;                                //Überlauf verhindern
									}
									Tyco.RBF  = 0; 																				//TyLow erst mal abgearbeitet - ob auswerten entschieden wenn voll
								}
								else //2. Hälfte
								{
									for (i = offset +2; i < TCnt.TL -1; i++)                      //TCnt.TL zeigt hinter(!) letztes Byte (chksum)
				          {
				            TyHigh[TCnt.TH] = TyLow[i];                                 //Daten kopieren TyLow->TyHigh
				            if (TCnt.TH < 63) TCnt.TH++;                                //Überlauf verhindern
									}
								 	Tyco.RBF  = 0; 																				//TyLow erst mal abgearbeitet - ob ausweten entschieden wenn voll
									//for(j=0;j<63;j++)CommTxChar(COM1, TyHigh[j]);//Debug	TyHigh[]
								}
					
								//Kontrolle ob TyHigh vollständig
								if((TyHigh[2] == 'E') && (TCnt.TH >= 58))                    //'E'=0x45 = 'E'vent und vollständige Länge?
			          {
									if(TyHigh[57] == 0x03) // 																//ETX an korrekter Stelle? =2.Teil auch da.
			            {
										j = 0;
			              for (i = 0; i <= 54; i++)
			                j ^= TyHigh[i];                                         //CSM-Wert ermitteln
			              if (TyHigh[55] == Adr2Hex(j >>4))                         //High-Nibble ASCII-Darstellung korrekt?
			              if (TyHigh[56] == Adr2Hex(j))  														//Low -Nibble ASCII-Darstellung korrekt?
										{                         
			                Tyco.RBF  = 1;                                        //Datagramm wirklich voll -> Parse ausführen
											//if (TRACE == 0)CommTxString(COM1, "         Recivebuffer full       ");//Testausgabe sofern nicht alles mitschneiden
										}
			            }//else: kein ETX
			          }//else 'E' ist da aber nur 1.Teil drin(34Zeichen)
			        }//else                                                         //Ende nicht 'C' / größeres Datagramm
			      }                                                                 //Ende Report-Manager Task
    break;
		
		//Switch Output ON <Ex 07 42 06 00 ...>
		case 0x42:                                                          
				      if (TyLow[offset +1] == 0x06)                                     //Task=Digital-IO 
				      {
								if (TyLow[offset +2] == 0x00)                                   //Real-Point=0
				        {

								  /*TReal |= TyLow[offset +3];                                  //1-bits in TReal setzen
				          TPM1  &= ~TyLow[offset +3];                                   //1-bits in PulseMode1 löschen
				          TPM2  &= ~TyLow[offset +3];                                   //1-bits in PulseMode2 löschen 
									m_LED_Loesch = (TReal & 1) * 50 + (TPM1 & 1) * 25;            //bit0 = Punkt 8 = Löscheinrichtungs-LED vom Panel direkt gesteuert
									*/
									//Loeschanlage ausgel
									if(TyLow[offset +3] & 0x01)
									{
										//CommTxString(COM1, "\t untere gn LED SET Loeschanlage");//
										FBFLed2Arr(LED_LoeschAnlage,tLED_ON);//LEDs schalten - auch über RedBus übermittelt SH191202 //0x02
									}
									//Alarmierung-LED FBF-C(FBF-B nie genutzt:Brandfallsteuerung obere gn LED)
									if(TyLow[offset +3] & 0x02) //SH20603
									{
										//CommTxString(COM1, "\t  SET Alarmierung aktiv");//
										FBFLed2Arr(LED_Alarmierung,tLED_ON);//LED ueber Array(auch RedBus)
									}

									//in FBF-C raus hier:Batt/Netzt/Ladegertestoerung
									//if(TyLow[offset +4])
									//	SetMsgAusBit(TyLow[offset +4], SET_STOERUNG);
				        }
				        else
				          TPseudo = 0;                                                  //Status bei allen sonstigen Schreibversuchen ablöschen
				      }
				      Tyco.RBF  = 0;
    break;
		
		//Switch Output OFF <Ex 07 43 06 00 ...>
		case 0x43:
							//CommTxString(COM1, "\tOut:");CommTxChar(COM1,TyLow[offset +1] );CommTxChar(COM1,TyLow[offset +2] );CommTxChar(COM1,TyLow[offset +3] );//###
				      if (TyLow[offset +1] == 0x06)                                     //Task=Digital-IO 
				      {
				        if (TyLow[offset +2] == 00)                                     //Real-Point=0
				        {
				          /*TReal &= ~TyLow[offset +3];                                 //1-bits in TReal löschen
				          TPM1  &= ~TyLow[offset +3];                                   //1-bits in PulseMode1 löschen
				          TPM2  &= ~TyLow[offset +3];                                   //1-bits in PulseMode2 löschen 
									m_LED_Loesch = (TReal & 1) * 50 + (TPM1 & 1) * 25;            //bit0 = Punkt 8 = Löscheinrichtungs-LED wird von Panel direkt gesteuert
									*/
									//Loeschanlage ausgel
				        	if(TyLow[offset +3] & 0x01)
									{
										//CommTxString(COM1, "\t untere gn LED RESET Loeschanlage");//
										FBFLed2Arr(LED_LoeschAnlage,tLED_OFF);//LEDs schalten - auch über RedBus übermittelt SH191202 //0x02
									}
									//Alarmierung-LED FBF-C(FBF-B nie genutzt:Brandfallsteuerung obere gn LED)
									if(TyLow[offset +3] & 0x02) //SH20603
									{
										//CommTxString(COM1, "\t Alarmierung inaktiv");//
										//FT_Set_LED( devFBF_C,	LED_FBFC_AlOnOff, tLED_OFF);	//LED direkt
										FBFLed2Arr(LED_Alarmierung,tLED_OFF);//LED ueber Array(auch RedBus)
									}
									//FBF-C raus hier: Batt/Netzt/Ladegertestoerung
									//if(TyLow[offset +4])
									//	SetMsgAusBit(TyLow[offset +4], RESET_STOERUNG);
				        }
				        else
				          TPseudo = 0;                                                  //Status bei allen sonstigen Schreibversuchen ablöschen
				      }
				      Tyco.RBF  = 0;
    break;
		
		//Switch Output PulseMode1 <Ex 07 44 06 00...>
		case 0x44:                                                          
							//CommTxString(COM1, "\t->Switch Output Pulse mode");//
							if (TyLow[offset +1] == 0x06)                                     //Task=Digital-IO
				      {
				        if (TyLow[offset +2] == 00)                                     //Real-Point=0
				        {
				          /*TReal &= ~TyLow[offset +3];                                 //1-bits in TReal löschen
				          TPM1  |= TyLow[offset +3];                                    //1-bits in PulseMode1 setzen
				          TPM2  &= ~TyLow[offset +3];                                   //1-bits in PulseMode2 löschen
				          m_LED_Loesch = (TReal & 1) * 50 + (TPM1 & 1) * 25;            //bit0 = Punkt 8 = Löscheinrichtungs-LED wird
									*/                                                                         //vom Panel direkt gesteuert
//									if(TyLow[offset +3] & 0x01) SetLed(LED_LOESCH, BLINK);				//SH190701 test
//									if(TyLow[offset +3] & 0x02) SetLed(LED_BFS, BLINK);						//SH190701 test
				        }
				        else
				          TPseudo = 0;                                                  //Status bei allen sonstigen Schreibversuchen ablöschen
				      }
				      Tyco.RBF  = 0;
    break;
		
		//Switch Output PulseMode2 <Ex 07 45 06 00...>
    case 0x45:                                                          
    					//CommTxString(COM1, "\t->Switch Output PulseMode2");//
    					if (TyLow[offset +1] == 0x06)                                     //Task=Digital-IO
				      {
				        if (TyLow[offset +2] == 00)                                      //Real-Point=0
				        {
				          /*
									TReal &= ~TyLow[offset +3];                                   //1-bits in TReal löschen
				          TPM1  &= ~TyLow[offset +3];                                   //1-bits in PulseMode1 löschen
				          TPM2  |= TyLow[offset +3];                                    //1-bits in PulseMode2 setzen
				          m_LED_Loesch = (TReal & 1) * 50 + (TPM1 & 1) * 25;            //bit0 = Punkt 8 = Löscheinrichtungs-LED wird
									*/
//									if(TyLow[offset +3] & 0x01) SetLed(LED_LOESCH, BLINK);				//SH190701 test
//									if(TyLow[offset +3] & 0x02) SetLed(LED_BFS, BLINK);						//SH190701 test
				       	}
				        else
				          TPseudo = 0;                                                  //Status bei allen sonstigen Schreibversuchen ablöschen
				      }
				      Tyco.RBF  = 0;
    break;
		
		//Set PulseMode Pattern
		case 0x46:                                                          
				      if (TyLow[offset +1] == 0x06)                                     //Digital-IO Task?
				      {
				        TPP1  = TyLow[offset +2];                                       //PulsePattern1 übernehmen
				        TPP2  = TyLow[offset +3];                                       //PulsePattern2 übernehmen
				      }
				      Tyco.RBF  = 0;
    break;
		
		//Input Configuration
		case 0x47:                                                          
							//CommTxString(COM1, "\t->InputConf");//
							switch (TyLow[offset+2]) //4                                      //Real oder Pseudo?
				      {
				        //Input states real
								case 0x00:
									SendBefehlInTyOut(INPUTCONF00);
				        break;                                                          //Realpoint Ende
        
								case 0x01: //pseudo                                                     //Pseudo
									SendBefehlInTyOut(INPUTCONF01);
				 	       break;
 							}
 							Tyco.RBF  = 0;
    break;
		//Panel Reset Request
		case 0x62:                                                          
//							CommTxString(COM1, "\tSync rec");//
							SendBefehlInTyOut(BMZ_SYNC);                                                //dann erst dem Panel antworten
							Tyco.RBF  = 0;
    break;

		//Panel Version Request (Versionsdetails)
    case 0x7A:
    					//CommTxString(COM1, "\t->Version request");//
    					SendBefehlInTyOut(VERSIONREPLY);
							Tyco.RBF  = 0;
	  break;
	  //Periodical Transmission alle 1min "E4 0E E9 0B 19 ..."
    case 0xE9: //General Packet Frame Overview siehe 4.Periodical Transmission
    					//CommTxString(COM1, "\t->Periodic transmission");//
    					if (TyLow[offset +1] == 0x0B)                                     //Task=Originating Task to MX Panel(report Manager)
    						if(TyLow[offset +2] == 0x19)																		//Sub Packet Identifier
    					{

    							//Aktuelle Zeit szDateTime[17]="01.01.1990 00:00:00\0";
    							itoa_2(TyLow[offset +3],szTmp);	strncpy(&szDateTime[0],szTmp,2); szDateTime[2]='.';//Tag
    							memset(szTmp,0,3);
    							itoa_2(TyLow[offset +4],szTmp); strncpy(&szDateTime[3],szTmp,2); szDateTime[5]='.';//Monat
    							memset(szTmp,0,3);
    							sJahr |= (TyLow[offset +5]<<8);	sJahr |= TyLow[offset +6];//MSB +LSB
    							itoa_0(sJahr,szTmp,4); strncpy(&szDateTime[6],szTmp,4);//Jahr 07E5=2021
    							memset(szTmp,0,3);
    							itoa_2(TyLow[offset +7],szTmp); strncpy(&szDateTime[11],szTmp,2); szDateTime[13]=':';//Std
    							memset(szTmp,0,3);
    							itoa_2(TyLow[offset +8],szTmp); strncpy(&szDateTime[14],szTmp,2); //szDateTime[16]=0;//Min
    							memset(szTmp,0,3);
    							//CommTxString(COM1, "\tDatumZeit + ALZ von Tyco(1):");CommTxString(COM1, szDateTime);//###
    							tmUnix_t unix_time = GetUxTimeFromStr(szDateTime);
    							if(SendCounter==1)
    								SetTimeFromBMZ(unix_time);
																																		 
						
    							//Alarmzaehler -> uint32_t Total_AL = 0; meldungen.c
    							BMZ_AL_COUNT=0;
    							BMZ_AL_COUNT |= (TyLow[offset +9]<<8);//Alarmzaehler MSB
    							BMZ_AL_COUNT |= TyLow[offset +10];//Alarmzaehler LSB
    							if(SendCounter==0)
    								addBmzAlCounter2Ugis(BMZ_AL_COUNT); // DM230812 muss ueber REDBUS geschickt werden ###Red<-> Ugis?

    							//CommTxString(COM1, "\tALZaehler:");CommTxChar(COM1, (unsigned char)BMZ_AL_COUNT);//
    							//TyLow[offset +11] Reserved
    							//CommTxString(COM1, "\tZeit/ALZaehler/Stoerbyte");//
    							//weitere Stoerungen TyLow[offset +12]: Bit0=BattStoe | Bit1=Netzstoerung | Bit2=Ladeteil | Bit3...7=0
    							StoerungAusByte(TyLow[offset +12]);

   								if(SendCounter==1)	SendCounter=0;//###raus wenn RedBus-Befehle in Stack - solange nur ALZ oder(!) Uhr senden in RedBus
									else 								SendCounter=1;

    					}
    					Tyco.RBF  = 0;
    					break;
		default:
							//CommTxString(COM1, "\t->##default Type:");CommTxChar(COM1, TyLow[offset]);//
							//49
							//7b Version Reply
							//E9 ?? kam nach Sync
							Tyco.RBF  = 0;
		break;
		
	}//switch 
}

void StoerungAusByte(uint8_t cByte)//Weitere Stoerbits aus Type E9: siehe "4.Periodical Transmission"
{
	//Bit0=BattStoe | Bit1=Netzstoerung | Bit2=Ladeteil | Bit3...7=0	//SH220811 hinzu
	static uint8_t cByteOld=0;//alter status
	uint8_t changes=0;//Aenderungen

	cByte &= ~0xF8;//Bit3...7=0 lt. Protokollbeschreibung(Reserve) -> nicht ausgerwertet

	if(!sysconpro_config.StromMeldungenAnzeigen())//cOptIf1 & 0x20 Meldungen SH231130 war "unterdrücken" angedacht
	{
		//CommTxString(COM1, "\t keine Batteriestoerung, Energiestoerung anzeigen");//
		cByteOld=cByte;
		return;
	}
	//CommTxString(COM1, "\t StoerungAusByte:");//
	while(cByte != cByteOld)
	{
		changes=cByte^cByteOld;
		//CommTxString(COM1, "\t Meldung aus Byte ->:");CommTxChar(COM1, cByteOld);CommTxChar(COM1, cByte);//
		InitMsg(&BMZ_Meld);
		strcpy(BMZ_Meld.szMelder, (char *)s_melder_000);
		strcpy(BMZ_Meld.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));//SH241115
		strcpy(BMZ_Meld.szText2, (char *)s_sammelstoerung[currentLanguage]);//SH241115
		//strcpy(BMZ_Meld.szText1,"Zentralenstörung    ");

		// Bit0=BattStoerung
		if( 0x01 & changes)
		{
			//CommTxString(COM1, " Batterie");//
			strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_batterie);
			strcpy(BMZ_Meld.szText2, (char *)s_batterie[currentLanguage]);
			if(cByte&0x01)//Batt def
			{
				BMZ_Meld.cModus=SET_STOERUNG;
				//CommTxString(COM1, " Batterie gestoert");//
				cByteOld |= 0x01;//Bit abgearbeitet
			}
			else
			{
				BMZ_Meld.cModus=RESET_STOERUNG;
				//CommTxString(COM1, " Batterie wieder OK");//
				cByteOld &= ~0x01;//Bit abgearbeitet
			}
		}
		// Bit1=Netzstoerung
		else if( 0x02 & changes)
		{
			//CommTxString(COM1, " Netz");//
			strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_netz);
			strcpy(BMZ_Meld.szText2,(char *)s_netz[currentLanguage]);
			if(cByte&0x02)//Netzt weg
			{
				BMZ_Meld.cModus=SET_STOERUNG;
				//CommTxString(COM1, " Netz ist weg");//
				cByteOld |= 0x02;//Bit abgearbeitet
			}
			else
			{
				BMZ_Meld.cModus=RESET_STOERUNG;
				//CommTxString(COM1, " Netz ist wieder da");//
				cByteOld &= ~0x02;//Bit abgearbeitet
			}
		}
		// Bit2=Ladeteil Stoerung
		else if( 0x04 & changes)
		{
			//CommTxString(COM1, " Ladung");//
			strcpy(BMZ_Meld.szGruppe, "000000SLADE");
			//strcpy(BMZ_Meld.szGruppe, s_gruppe_stoerung_spannungsversorgung);
			//strcpy(BMZ_Meld.szText2,"Ladungsausfall");
			strcpy(BMZ_Meld.szText2, (char *)s_allgemein_netzteil[currentLanguage]);//SH241115

			if(cByte&0x04)//Ladung aus
			{
				BMZ_Meld.cModus=SET_STOERUNG;
				//CommTxString(COM1, " Ladeteil defekt");//
				cByteOld |= 0x04;//Bit abgearbeitet
			}
			else
			{
				BMZ_Meld.cModus=RESET_STOERUNG;
				//CommTxString(COM1, " Ladeteil wieder OK");//
				cByteOld &= ~0x04;//Bit abgearbeitet
			}
		}
		//else: Bit3...7 nix da weil am Anfang rausgefiltert

		if(BMZ_Meld.cModus==SET_STOERUNG)	MsgAdd(BMZ_Meld, sSrcBmz);
		else 															MsgDelete(BMZ_Meld, sSrcBmz);
	}
}
/*******************************************************************
*      	Name:				AuswertTyHigh
*				Funktion:		TyHigh auswerten wenn Recivebuffer voll     		
*				Version:																										
*				Bearbeiter:		Chr. R.																				
*				Überarbeitung: S.H. 2.12.13																	
*				SH190510 Vorbelegung Texte nur Blank: Fehler mysteriöses "t" bei Österr. Anpassung
********************************************************************/
void AuswertTyHigh(void)
{
  unsigned char i;
	Tyco.SQL  = 1;                                        //Telegram vollständig und korrekt -> leave sequence

	InitMsg(&BMZ_Meld);//SH220816

	/*Vorbereitung*/
	strcpy(BMZ_Meld.szGruppe, "00000000000");
	strcpy(BMZ_Meld.szMelder, (char *)s_melder_000);
	//strcpy(BMZ_Meld.szLZ, "   ");                       //Österreich: opt.Zusatzinfo bei BFSteuerung
  BMZ_Meld.arUSE[2]    = 0x20;                          // Österreich: ' ' Zusatzinfo bei BFSteuerung
	strcpy(BMZ_Meld.szText1, "                    ");   	//Deutschland: Zeile1 zur Aufbereitung bereitstellen //SH190510 vorbelegen mit blank(nicht "Text1"
	strcpy(BMZ_Meld.szText2, "                    "); 
	strcpy(BMZ_Meld.szText3, "                    "); 

	/*LZO Zentralennummer und Meldegruppe 6-10*/
	for (i = 0; i < 5; i++)                               //Gruppe respektive LZO übernehmen (log. Gruppe[5] oder BMZ-Nr[2] und MGr[3])
		BMZ_Meld.szGruppe[6+i] = TyHigh[6+i];
	BMZ_Meld.szGruppe[11]=0;
	
	/*LPA Meldernummer 11-13*/
	for (i = 0; i < 3; i++)                               //Melder respektive LPA übernehmen
    BMZ_Meld.szMelder[i] = TyHigh[11+i];
	BMZ_Meld.szMelder[3] = 0;
  
	/*PHZ Adresse 14-16 (001...240)*/

	//GetLinie5(BMZ_Meld);	          										//Plug&Play vorbereiten
	//GetMelder5_2(BMZ_Meld);

	/*Zusatztexte*/
	//Text1 nur SIT Gruppentext Z.1694
		for (i = 0; i < 19; i++)                            //Texte übernehmen
		{
			ReplaceUmlautTycoRBus(&BMZ_Meld.szText3[i], &(char)TyHigh[17+i],1);//SH241115 Gruppentext "Meldegruppe"
			ReplaceUmlautTycoRBus(&BMZ_Meld.szText2[i], &(char)TyHigh[36+i],1);//SH241115 Meldertext "HM öben links   "
			//BMZ_Meld.szText3[i] = TyHigh[17+i];               //3  Gruppentext "Meldegruppe"
			//BMZ_Meld.szText2[i] = TyHigh[36+i];               //2  Meldertext "HM öben links   "
		}	
	/*
	CommTxString(COM1, "\tMeldung  : ");CommTxString(COM1,BMZ_Meld.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1,BMZ_Meld.szMelder);//
	CommTxString(COM1, "\tEventtext:");for(j=0;j<19;j++)CommTxChar(COM1, TyHigh[17+j]);
	CommTxString(COM1, "\tPointtext:");for(j=0;j<19;j++)CommTxChar(COM1, TyHigh[36+j]);
	CommTxString(COM1, "\tszText1  : ");for(j=0;j<19;j++)CommTxChar(COM1, BMZ_Meld.szText1[j]);//Debug "Text1"
	CommTxString(COM1, "\tszText2  : ");for(j=0;j<19;j++)CommTxChar(COM1, BMZ_Meld.szText2[j]);//Debug "Abschaltung MGR"
	CommTxString(COM1, "\tszText3  : ");for(j=0;j<19;j++)CommTxChar(COM1, BMZ_Meld.szText3[j]);//Debug "Meldergruppe 01"
	CommTxString(COM1, "-----------------\t");//debug
	 */

	fb20(BMZ_Meld.szText2);   														//fill Blank von 19 auf interne 20 Zeichen erweitern
  fb20(BMZ_Meld.szText3);   														//fill Blank terminieren
	
	//[4-5] Special Identifier IDT
  if((TyHigh[4] == 'R') && (TyHigh[5] == 'S'))         //Panel restart
  	ZentralenReset();//SH220818
	else if((TyHigh[4] == 'R') && (TyHigh[5] == 'E'))    //Panel reset -> alles auf Anfang
		ZentralenReset();
	else
	{
		//CommTxString(COM1, "\tswitch CAT TyHigh[3]:");CommTxChar(COM1, TyHigh[
		switch (TyHigh[3])                               	     //CAT
			{
				//Information
				case '0':
					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //SET
					{
						BMZ_Meld.cModus = SET_BFSTEUERUNG;
						MeldungSuchen();
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))     //Clearing
					{
						BMZ_Meld.cModus = RESET_BFSTEUERUNG;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
					if ((TyHigh[4] == 'U') && (TyHigh[5] == 'C'))     //BFSteuerung, "unmonitored control"
					{
						BMZ_Meld.arUSE[2]    = 0x6e;                     // Österreich: 'n' Zusatzinfo bei BFSteuerung
						BMZ_Meld.cModus     = SET_BFSTEUERUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'M') && (TyHigh[5] == 'C'))     //BFSteuerung, "monitored control"
					{
						BMZ_Meld.arUSE[2]    = 0x7f;                     // Österreich: BFSteuerung Steuerzeichen für 'ü'
						BMZ_Meld.cModus     = SET_BFSTEUERUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
				break;

				//case '1': //Warning
				//case '2': //Test Mode

				//Isolate/Abschaltung
				case '3':
					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //"  " setzen
					{
						BMZ_Meld.cModus = SET_ABSCHALTUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))     //"CL" löschen
					{
						BMZ_Meld.cModus = RESET_ABSCHALTUNG;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
				break;

				//Stoerung
				case '4':
				//CommTxString(COM1, "\tSET/RE Stoerung: ");//
				//CommTxString(COM1, BMZ_Meld.szGruppe);CommTxChar(COM1, '/');//
				//CommTxString(COM1, BMZ_Meld.szMelder);//

					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //"  " setzen
					{
						BMZ_Meld.cModus = SET_STOERUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))     //"CL" löschen
					{
						BMZ_Meld.cModus = RESET_STOERUNG;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
				break;

				//case '5': //Supervisory
				//case '6': //Pre-alarm
				//case '7': //Gas Alert

				//Alarm
				case '8':
					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //"  " setzen
					{
						BMZ_Meld.cModus = SET_ALARM;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))     //"CL" löschen
					{
						BMZ_Meld.cModus = RESET_ALARM;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
				break;

				//Brandfallstg
				case '9':
					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //BFSteuerung, "monitored control"
					{
						BMZ_Meld.arUSE[2]    = 0x7f;                     // Österreich: BFSteuerung Steuerzeichen für 'ü'
						BMZ_Meld.cModus     = SET_BFSTEUERUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))
					{
						BMZ_Meld.cModus = RESET_BFSTEUERUNG;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
				break;

				case 'A':
					if ((TyHigh[4] == ' ') && (TyHigh[5] == ' '))     //BFSteuerung, "unmonitored control"
					{
						BMZ_Meld.arUSE[2]    = 0x6e;                     // Österreich: 'n' Zusatzinfo bei BFSteuerung
						BMZ_Meld.cModus     = SET_BFSTEUERUNG;
						MeldungSuchen();
						//MsgAdd(BMZ_Meld);
					}
					if ((TyHigh[4] == 'C') && (TyHigh[5] == 'L'))
					{
						BMZ_Meld.cModus = RESET_BFSTEUERUNG;
						MsgDelete(BMZ_Meld, sSrcBmz);
					}
				break;

				default: //SH220114
					//CommTxString(COM1, "\tUNKLAR CAT,IDT:");CommTxChar(COM1, TyHigh[3]);CommTxChar(COM1, TyHigh[4]);CommTxChar(COM1, TyHigh[5]);//
				break;
			}//switch
		}//else
  
	TCnt.TH = 0;                                                          //Puffer nach Bearbeitung löschen
  Tyco.RBF  = 0;                                                        //Receive Buffer wieder freigeben

	
}
//---------------------------------------------------------------------------------------
void RestoreTasten(void)//Tasten die zwischengespeichert weil Tyco.TBF==1	//SH220309
{
	uint8_t i=0;

	for(i=0;i<MaxTastenBuffer;i++)
  {
  	if(TastenBuffer[i]!=0)//belegt
  	{
  		//CommTxString(COM1, " RT1");//
  		SendBefehlInTyOut(TastenBuffer[i]);																				//demnaechst senden
  		//CommTxString(COM1, "\t rueckgesichert:");CommTxChar(COM1, TastenBuffer[i]);//debug
  		TastenBuffer[i]=0;																												//wieder frei
  		return;																																		//raus - erst mal das senden
  	}
  }
	Tyco.TBF2=0;//war nix drin
	//Tyco.TBF=0;
//CommTxString(COM1, " RT0");//
}

//---------------------------------------------------------------------------------------
/********************************************************************
*      	Name:				SendBefehlInTyOut	(frueher BMZ_cmd())						*
*				Funktion:		Befehle an BMZ absetzen(FBF-Tasten, BMZ_SYNC)	  *
*				Version:																										*
*				Bearbeiter:		Chr. R.																				*
*				Überarbeitung: 	SH220119 sase ~SIRENE versteht compiler falsch ersetzt 0xEF*
*																																		*
********************************************************************/
void SendBefehlInTyOut(char cmd)//SH220114 umbenannt
{
    char i;
    //char Wert[3], cVer[11];
    //CommTxString(COM1, "\tSendBefehlInTyOut() Taste in TyOut:");CommTxChar(COM1, cmd);//debug

    //sichern wenn grad besetzt //SH220309
    if(Tyco.TBF)
    {
    	for(i=0;i<MaxTastenBuffer;i++)
    	{
    		if(TastenBuffer[i]==0)//frei
    		{
    			TastenBuffer[i]=cmd;
    			Tyco.TBF2=1;
    			//CommTxString(COM1, " TZ:");//CommTxChar(COM1, cmd);//
    			return;
    		}
    	}
    }

    switch (cmd)
    {
    //------------------------------------------------------------------- Sirenen ab
      case SIRENE: //=Hupen aus/an - toggelt mit BMZ
									Tyco.TES              = 1;
									TKhold                = 12;                                     //12*240ms virt.Massenträgheit
									//CommTxString(COM1, "\t Si");//
									TyOut[1]            = 0x05;//size
									TyOut[2]            = 0x25;//typ
									TyOut[3]            = 0x06;//task
									TyOut[4]            = 0x00;//PointTyp                         //Real
									TyOut[5]            = 0x81;//Databytes                        //"setzen Point 1"
									BMZ_chksum();							 //chksum: TBF=1
									break;
 				//------------------------------------------------------------------- Sirenen ab lösen
      case 0xEF://~SIRENE:
									//CommTxString(COM1, "\t !Si");//
      						Tyco.TES              = 0;
      						TKhold                = 12;
									TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x01;                                   //"löschen Point 1"
									BMZ_chksum();//->TBF=1
									break;
    //------------------------------------------------------------------- Akustik ab(Summer BMZ aus)
      case AKUSTIK:
									Tyco.TEA              = 1;
									TKhold                = 12;
									//CommTxString(COM1, "\tSA0");// wird gesendet
									TyOut[1]            = 0x05;//size
									TyOut[2]            = 0x25;//typ
									TyOut[3]            = 0x06;//task
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x82;                                   //"setzen Point 2" = Akustik ab(Summer BMZ)
									BMZ_chksum();							 //chksum
									break;
      case 0xDF://~AKUSTIK: = Summer BMZ
									//CommTxString(COM1, "\tSA1");//
      						Tyco.TEA              = 0;
      						TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x02;                                   //"löschen Point 2"
									BMZ_chksum();
									break;
    //------------------------------------------------------------------- BMZ Rückstellen
      case BMZRESET:
									Tyco.TEB              = 1;
									TKhold                = 12;
									//CommTxString(COM1, "\tBR0");//
									TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x83;                                   //"setzen Point 3"
									BMZ_chksum();
									break;
      case 0xCF://~BMZRESET:
									//CommTxString(COM1, "\tBR1");//
      						Tyco.TEB              = 0;
      						TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x03;                                   //"löschen Point 3"
									BMZ_chksum();
									break;
    //------------------------------------------------------------------- ESPA Stoerung an BMZ SH220603
      case ESPASTOER:
									//Tyco.TEB              = 1;
									TKhold                = 12;
									//CommTxString(COM1, "\tBR0");//
									TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x85;                                   //"setzen Point 5"
									BMZ_chksum();
									break;
      case 0x9F://~ESPASTOER:
									//CommTxString(COM1, "\tBR1");//
									TyOut[1]            = 0x05;
									TyOut[2]            = 0x25;
									TyOut[3]            = 0x06;
									TyOut[4]            = 0x00;                                   //Real
									TyOut[5]            = 0x05;                                   //"löschen Point 5"
									BMZ_chksum();
									break;
    //------------------------------------------------------------------- Reset Reply senden nach RESET
      case BMZ_SYNC:
									TyOut[1]  = 0x03;                                               //Size FBP-A Reset Reply
									TyOut[2]  = 0x63;                                               //Type
									TyOut[3]  = 0x00;                                               //Task
									BMZ_chksum();
									break;
      case INPUTCONF00://SH220810
									TyOut[1]  = 0x07;																						//Size
									TyOut[2]  = 0x49;																						//Type
									TyOut[3]  = 0x06;																						//Task
									TyOut[4]  = 0x00;																						//
									//TyOut[5]	= 0x00;//																				//1=in	SH220311 wieder richtig
									//TyOut[5]  = TyLow[offset+3] &                             //Maske f. abgefragte Punkte SH220810 -> einfach alle schicken
									TyOut[5]=	(Tyco.TES * 0x80 +                                //Sounder  = Button1 = bit7
											 	 	 	 Tyco.TEA * 0x40 +                                //buzzer   = Button2 = bit6
														 Tyco.TEB * 0x20);    	                          //BMZreset = Button3 = bit5
									TyOut[6]  = 0x00;
									TyOut[7]  = 0x00;
      						BMZ_chksum();
      						break;

      case INPUTCONF01://SH220810
									TyOut[1]  = 0x05;																						//Size
									TyOut[2]  = 0x49;																						//Type
									TyOut[3]  = 0x06;																						//Task
									TyOut[4]  = 0x01;
									TyOut[5]  = 0x00;
									//TyOut[5]  = TyLow[offset+3] & TPseudo;//--------ChrR
									BMZ_chksum();
									break;

      case VERSIONREPLY://SH220810
									TyOut[1]  = 0x0b;										//Size
									TyOut[2]  = 0x7b;										//Type
									TyOut[3]  = 0x09;										//Task

/* wiso geht das nicht:(in TyOut is quatsch - wenn ich gleichen Quelltext in anzeige.c ausführe gehts?!?!
									//CommTxString(COM1, "\tBuild:");CommTxString(COM1, szBuild);//"01.01.1990 00:00\0"
									//CommTxString(COM1,"\tanTyco::");
      		      	strncpy(Wert,&szBuild[0],2 );//Tag
     		      		TyOut[4]=atoibf(Wert, 10);//day 0x01-0x1f
     		      		CommTxChar(COM1, TyOut[4]);
      		      	strncpy(Wert,&szBuild[3],2 );//TMon
      		      	TyOut[5]=atoibf(Wert, 10);//Month 0x01-0x0c
      		      	CommTxChar(COM1, TyOut[5]);
      		      	strncpy(Wert,&szBuild[6],2 );//Jahr 1ker
      		      	TyOut[6]=atoibf(Wert, 10);//Jahr Tausender und Hunderter in dec
      		      	CommTxChar(COM1, TyOut[6]);
      		      	strncpy(Wert,&szBuild[8],2 );//Jahr 10er
      		      	TyOut[7]=atoibf(Wert, 10);//Jahr Zehner und Einer in dec
      		      	CommTxChar(COM1, TyOut[7]);
      		      	//CommTxString(COM1, "\tszAnpassung:");CommTxString(COM1, szAnpassung);//"TYCO_RBUS_FBFC_01a00"
      		      	strncpy(Wert,&szAnpassung[15],2 );//BS: 01
      		      	TyOut[8]=atoibf(Wert, 10);// Firmware XX.		//0x02
      		      	CommTxChar(COM1, TyOut[8]);
      		      	TyOut[9]=szAnpassung[17];//Revision .XX (Anpassungsvers.) 'a'=0x61
      		      	CommTxChar(COM1, TyOut[9]); TODO
*/
									TyOut[4]=0x0B;//11.
									TyOut[5]=0x08;//8.
									TyOut[6]=0x14;//20
									TyOut[7]=0x16;//22
									TyOut[8]=0x01;//01
									TyOut[9]=0x61;//a
									//CommTxString(COM1,"\tVer an Tyco:");for(i=4;i<10;i++)CommTxChar(COM1, TyOut[i]);//
									//CommTxString(COM7, "\t1Option:");CommTxChar(COM7, deviceConfig->cFbfPara1);//
									if(sysconpro_config.AlsAlternativesGeraetAusgeben())//DM230406		// Geraet wie FBF-D
										TyOut[10] = 0x11;										//0x11=FBF-B//SH230228 Version "z" meldet sich als FBF-B
									else
										TyOut[10] = 0x16;										//0x11=FBF-B  | 0x16=FBF-C
									TyOut[11] = 0x01;										//fix: Comptibiliy
									BMZ_chksum(); 											//->TBF=1
									break;



				default:
									//CommTxString(COM1, "\t###Unklare Antwort senden:");CommTxChar(COM1, cmd);//SH220114 hinzu
				break;
    }

}

void MeldungSuchen(void)      //hier P&P vorbereiten
{
  int i,j; 
  //unsigned char bNull = 1, bAlpha = 0;
/*  if(!Systemmeldung())        //ggfs.Standardtexte versorgen
  BMZ_Meld.cModus |= ADD;
  if(1)        //ggfs.Standardtexte versorgen
  {                           //Text1 um Gruppe/Melder ergänzen
    if((BMZ_Meld.szGruppe[0] == '0') &&                             // quasi "DIN"
      ((BMZ_Meld.cModus < SET_SYSTEMSTOERUNG) || (IsJumper(JP14))))     // Standard oder Systemgruppen
    {
      for(i=0; i<5; i++)
      {
        if(BMZ_Meld.szGruppe[i+6] != '0') bNull = 0;
        if(bNull)
          BMZ_Meld.szText1[i] = ' ';
        else
        {        
          if((isalpha(BMZ_Meld.szGruppe[i+6]) || bAlpha))// && (!IsJumper(JP14)))
          {
            BMZ_Meld.szText1[i]=' ';
            bAlpha = 1;
          }
          else
            BMZ_Meld.szText1[i] = BMZ_Meld.szGruppe[i+6];  
        }       
      }
      BMZ_Meld.szText1[5] = '/';         

      if(BMZ_Meld.szMelder[0] != '0')           
      {                                                     //3-stellig
        BMZ_Meld.szText1[6] = BMZ_Meld.szMelder[0];
        BMZ_Meld.szText1[7] = BMZ_Meld.szMelder[1];
        BMZ_Meld.szText1[8] = BMZ_Meld.szMelder[2];   
        BMZ_Meld.szText1[9] = ' ';  
      }
      else
      {
        if(BMZ_Meld.szMelder[1] != '0')           
        {                                                   //2-stellig
          BMZ_Meld.szText1[6] = BMZ_Meld.szMelder[1];
          BMZ_Meld.szText1[7] = BMZ_Meld.szMelder[2];
        }          
        else                
        {
          if(BMZ_Meld.szMelder[2] != '0')                   //1-stellig
            BMZ_Meld.szText1[6] = BMZ_Meld.szMelder[2];
          else
          {                                                 //ohne Melder
            BMZ_Meld.szText1[5] = ' ';         
            BMZ_Meld.szText1[6] = ' ';         
          }            
          BMZ_Meld.szText1[7] = ' ';         
        }
        BMZ_Meld.szText1[8] = ' ';       
      }
    }
  }
	*/

/*
//####MGr in Text1 manuell: bisher immer mit führenden Nullen: FBFC"1.A 010/003    " |SIT"010/001    " 	("14/020/022    ")
 // Problem SIT: bei 5stelligen MGr"01004" wird erste Null imer abgeschnitten, Einstellungen mit/ohne fuehrende Nullen nur in Format5_2 aktiv
//wenn FBF-B Text1= "A <ZentrNr>/<MGr>/<Meld> " Specialversion: "A <ZentrNr>.<MGr>/<Meld> "
	i=0;//Zähler in Gruppe / Melder-Array
	j=0;//Zähler in Text1-Array

	while(BMZ_Meld.szGruppe[i] == 0x30)//führende Nullen Zentralennummer entfernen
	{
		i++;
		if(i>10)break;//SH220817 hinzu Abbruch!! (bisher wohl bei [11]='\0' abgebrochen
	}

	if(0==(deviceConfig->cOptIf1 & 0x10) )// "Tyco logische Mgr anstatt Netzwerk" Gr >3Stellig
	{
		//CommTxString(COM1, "\t LOGISCHE MGR = FS20 Typ T1");//
		//Zentralennummer
		if(i<8) 																								//wenn Netzwerkzentrale Zentralennummer voranstellen
		{
			i=6;																									//Stelle 6-7 = Zentralennummer
			strncpy(&BMZ_Meld.szText1[j],&BMZ_Meld.szGruppe[i],2);//Zentralennummer
			j+=2;i+=2;
			if(deviceConfig->cOptIf1 & 0x02) BMZ_Meld.szText1[j] = 0x2e;	// "." als Trennzeichen Zwischen Zentralennummer und Gruppennnummer //SH220513
			else														 BMZ_Meld.szText1[j] = 0x2f;	// "/" als Trennzeichen Zwischen Zentralennummer und Gruppennnummer

			j++;
			//while(BMZ_Meld.szGruppe[i]==0x30) i++;							//führende Nullen der Meldegruppe entfernen
		}
		else i=8;																								//wenn Einzelzentrale führende Nullen der Meldegruppe belassen
	}
	//else CommTxString(COM1, "\t NETZWEKZENTRALE != FS20 Typ in T1");//  kommen alle in MGr ohne "/" nach BMZ-Nr (Austria haben kein Format5/2->gleich anfangen)
	//Meldegruppe
	while (i<11)																						//Meldegruppe
	{
		BMZ_Meld.szText1[j] = BMZ_Meld.szGruppe[i];						//Restlichen Zahlen der Meldegruppe
		i++;j++;
	}
	
	//Meldernummer	
	i=0;
	while(BMZ_Meld.szMelder[i]==0x30) i++;								//führende Nullen Meldernummer entfernen

	if(i>=3)j++;// Melder 000 -> nur Zentralennummer und Gruppennummer anzeigen                                       ++Neu S.H. Wunsch Hr.Stuefer 07.03.2014++
	
	else //Meldernummer existiert -> mit führenden Nullen anzeigen	
	{
		i=0;																										//wieder 0 dass führende Nullen angezeigt
		BMZ_Meld.szText1[j] = 0x2f;															// "/"
		j++;
		while (i<4)																							//Restlichen Zahlen der Meldernummer
		{
			BMZ_Meld.szText1[j] = BMZ_Meld.szMelder[i];						//Melder
			i++;j++;
		}
	}
	BMZ_Meld.szText1[j] = 0;																//Abschluss String

  //strcpy(BMZ_Meld.szGruppe, "00000012345");
	//strcpy(BMZ_Meld.szMelder, "089");
*/


  Format5_2(&BMZ_Meld);//SH231130

  //Trennstrich/Punkt bzw. log.MGr auswerten --> in format5_2 integrieren?! TODO
	//CommTxString(COM1, "\t\tText11:");CommTxString(COM1, BMZ_Meld.szText1);//
	//CommTxString(COM1, "\t  szTxtFormat:");for(i=0;i<8;i++)CommTxChar(COM1, deviceConfig->szTxtFormat[i]);//
  //Logische MGr bzw. Trennzeichen SH231130
	if(!sysconpro_config.GruppeAlsBMZRingAnstattZone())// "Tyco logische Mgr anstatt Netzwerk" Gr >3Stellig
	{
		//CommTxString(COM1, "\t LOGISCHE MGR:");// "Gr=0000014020 -> "14.020"

		//if(!strcmp(BMZ_Meld.szMelder, "000"))//Nur wenn Melder != "000" sonst steht "12345     STÖRUNG"
		for(i=0;i<9;i++)//Trennstrich Gr->Melder finden
		{
			//CommTxChar(COM1,BMZ_Meld.szText1[i]);//
			if((BMZ_Meld.szText1[i] =='/') || (BMZ_Meld.szText1[i] ==' ') )break;
		}
		if(i)//i==0: rechtsbuendig nach DIN z.B. "   12/3  Buero" -> keine Netzwerkzentrale
		{
			//if(i==0)i=5;
			//CommTxString(COM1, "\t Trennstrich/Leerz:");CommTxChar(COM1, i);//

			if((BMZ_Meld.szText1[i] ==' ') && (BMZ_Meld.szText1[i+1] ==' '))//2Leerzeichen(kein Text): nur Punkt vor letzten beiden Ziffern
				j=i;
			else //suchen ob irgendwo 2Leerzeichen: braucht das letzte Zeichen nicht loeschen beim hinterschieben
				{
					for(j=i;j<20;j++)
						if((BMZ_Meld.szText1[j] ==' ') && (BMZ_Meld.szText1[j-1] ==' ')) break;
					//if(j==20)j=20;//nix gefunden
					//CommTxString(COM1, "\t 2Leerz?:");CommTxChar(COM1, j);//
				}
			for(;(j+3)>i;j--)
				BMZ_Meld.szText1[j]=BMZ_Meld.szText1[j-1];//folgenden Text ein Zeichen nach hinten rutschen(letztes loeschen)
			if(sysconpro_config.PunktStattTrennstrich()) 	BMZ_Meld.szText1[j] = '.';	// "." als Trennzeichen Zwischen Zentralennummer und Gruppennnummer //SH220513
			else														 							BMZ_Meld.szText1[j] = '/';	// "/" als Trennzeichen Zwischen Zentralennummer und Gruppennnummer
			//CommTxString(COM1, "\tText12:");CommTxString(COM1, BMZ_Meld.szText1);//
		}
	}




/*
#ifdef deviceSIT_FT		//wenn SIT restliche Zeichen der 1.Zeile mit Gruppentext auffüllen
	//alte Version
	//GetLinie5(&BMZ_Meld);//Meldegruppe ohne Nullen an Stelle
	//GetMelder5_2(&BMZ_Meld);//Meldernummer an Stelle

	//----------------------------
	BMZ_Meld.szText1[j-1]	= 0x20;							//letzte '\0' überschreiben mit Leerzeichen
	
	for(i=0;j<20;i++)												//restlichen Zeichen mit Gruppentext auffüllen (CHK: for(i=0;i<11;i++))
	{
		BMZ_Meld.szText1[j]	= TyHigh[17+i];
		j++;
	} 
	BMZ_Meld.szText1[20]	= '\0';	
#endif
*/


#if defined(deviceSIT_FT) || defined(deviceSIT_WA)
  switch(BMZ_Meld.cModus)
  { 
    case SET_ALARM:             strncpy(&BMZ_Meld.szText1[9], (char *)s_feuer_12[currentLanguage],11); break;//SH231130 gewuenscht
    case SET_STOERUNG:          strncpy(&BMZ_Meld.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11); break;
    case SET_ABSCHALTUNG:      	strncpy(&BMZ_Meld.szText1[9],get_s_abschaltung(LEN_12),11); break;
    case SET_SYSTEMSTOERUNG:    strncpy(&BMZ_Meld.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11); break;
    case SET_SYSTEMABSCHALTUNG: strncpy(&BMZ_Meld.szText1[9],get_s_abschaltung(LEN_12),11); break;
  }
#endif//FBF-C besondere Anzeige "1.A 12/3..."
	fb20(BMZ_Meld.szText1);//SH231130


 MsgAdd(BMZ_Meld, sSrcBmz);
}
 
/********************************************************************
*      	Name:				ParseTime																				*
*				Funktion:		Zeit aus Telegramm extrahieren VORBEREITET	    *
*				Version:																										*
*				Bearbeiter:		Chr. R.																				*
*				Überarbeitung: 																							*
*																																		*
********************************************************************/
/*void ParseTime(void)
{
  char offset = 0;
  Tyco_Parse.TimeStamp = 0;
  strcpy(Tyco_Parse.szText3, "01.01.1970 00:00");
  if (DATEN[63] == ':') offset = 1;

  if ((DATEN[62+offset] == ':') && (DATEN[65+offset] == ':') &&
      (DATEN[72+offset] == '-') && (DATEN[76+offset] == '-'))
  {
    Tyco_Parse.szText3[0] = DATEN[70+offset];
    Tyco_Parse.szText3[1] = DATEN[71+offset];
    if      (!strncmp(&DATEN[73+offset], "Jan",3))
    { strncpy(&Tyco_Parse.szText3[3], "01.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Feb",3))
    { strncpy(&Tyco_Parse.szText3[3], "02.20", 5); }
    else if (DATEN[73+offset] == 'M' && DATEN[75+offset] == 'r')
    { strncpy(&Tyco_Parse.szText3[3], "03.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Apr",3))
    { strncpy(&Tyco_Parse.szText3[3], "04.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Mai",3))
    { strncpy(&Tyco_Parse.szText3[3], "05.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Jun",3))
    { strncpy(&Tyco_Parse.szText3[3], "06.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Jul",3))
    { strncpy(&Tyco_Parse.szText3[3], "07.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Aug",3))
    { strncpy(&Tyco_Parse.szText3[3], "08.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Sep",3))
    { strncpy(&Tyco_Parse.szText3[3], "09.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Okt",3))
    { strncpy(&Tyco_Parse.szText3[3], "10.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Nov",3))
    { strncpy(&Tyco_Parse.szText3[3], "11.20", 5); }
    else if (!strncmp(&DATEN[73+offset], "Dez",3))
    { strncpy(&Tyco_Parse.szText3[3], "12.20", 5); }
    else { Tyco_Parse.szText3[0] = 0; return;}
    Tyco_Parse.szText3[8] = DATEN[77+offset];
    Tyco_Parse.szText3[9] = DATEN[78+offset];
    strncpy(&Tyco_Parse.szText3[11], &DATEN[60+offset], 5);
    Tyco_Parse.TimeStamp=GetUxTimeFromStr(Tyco_Parse.szText3);
    Tyco_Parse.szText3[0] = 0;
  }
}
*/

/********************************************************************
*      	Name:				FbfTaste2Bmz																			*
*				Funktion:		FBF-Tasten im Master aus Array an BMZ			    *
*				Version:																										*
*				Bearbeiter:		Chr. R.																				*
*				Überarbeitung: 																							*
*																																		*
********************************************************************/
void FbfTaste2Bmz(void)
{
  //char i;
	uint8_t OutElement;
	uint8_t OutState;

/*
  for(i=0;i<6;i++)
  {			
    if (ArrFBFData[i].FBFOutProcess)		
    {

    	switch(ArrFBFData[i].FBFOutElement)
			{
				case Taste_BMZ_Rueck:				// T_SYSTEM
										if (ArrFBFData[i].FBFOutState == T_DOWN)				// TR_RESET
											SendBefehlInTyOut(BMZRESET);
										ArrFBFData[i].FBFOutProcess = false;
										//CommTxString(COM1, "\tBR");//
										break;
				case Taste_Akustik:			//FBF-C nur Summer-BMZ
				case Taste_Summer_Ab:		//SIT
										if (ArrFBFData[i].FBFOutState == T_DOWN)					// TR_ON
											SendBefehlInTyOut(AKUSTIK);
										ArrFBFData[i].FBFOutProcess = false;
										//CommTxString(COM1, "\tSA");//
										break;

				case Taste_Alarmierung_Ab:			// Sirene
										if (ArrFBFData[i].FBFOutState == T_DOWN)				// TR_OFF
											SendBefehlInTyOut(SIRENE); //toggelt mit BMZ -> BMZ schaltet um und schickt neuen LED-Zustand
										ArrFBFData[i].FBFOutProcess = false;
										//CommTxString(COM1, "\tAA");//
										break;
				default:
							//CommTxString(COM1,"\tunklare FBF-Taste:");//
							//CommTxChar(COM1,ArrFBFData[i].FBFOutElement);	//
							//CommTxChar(COM1,ArrFBFData[i].FBFOutState);//oder TR_ON //
							ArrFBFData[i].FBFOutProcess = false;
				break;
      }//switch
		}//if process
	}//for
*/

	if (true == NewFBF4BMZ(&OutElement, &OutState))//SH250821 diese Funktion nutzen da ganzes Array 0...10 durchsucht
	{
		switch(OutElement)
		{
			case Taste_BMZ_Rueck:				// T_SYSTEM
												if (OutState == T_DOWN)				// TR_RESET
													SendBefehlInTyOut(BMZRESET);
												//CommTxString(COM1, "\tBR");//
												break;
			case Taste_Akustik:			//FBF-C nur Summer-BMZ
			case Taste_Summer_Ab:		//SIT
												if (OutState == T_DOWN)					// TR_ON
												{
													//if (sysconpro_config.SummerAbZurBMZSenden() ) Austria immer
													SendBefehlInTyOut(AKUSTIK);
													summer_pressed(); //SH250821 lokal
												}
												//CommTxString(COM1, "\tSA");//
												break;
			case Taste_Alarmierung_Ab:			// Sirene (bei SIT Taste>5sec wenn konfiguriert)
												if (OutState == T_DOWN)				// TR_OFF
													SendBefehlInTyOut(SIRENE); //toggelt mit BMZ -> BMZ schaltet um und schickt neuen LED-Zustand
												//CommTxString(COM1, "\tAA");//
												break;
			//case Taste_Brandfall:					//gibts nicht in Austria
			//case Taste_BMZ_Rueck:					//gibts nicht in Austria
			//case Taste_UE_Ab:							//gibts nicht in Austria
			//case Taste_UE_Pruefen:				//gibts nicht in Austria
			default:
												//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);
												break;
    }//switch
	}


}



//HILFSROUTINEN========================================================================================================================================================
//---------------------------------------------------------------------- Prüfsumme an Ausgangspuffer anhängen
/********************************************************************
*      	Name:				BMZ_chksum																			*
*				Funktion:		Cheksumme berechnen															*
										und an Schluss Antwortdatagramm stellen			    *
*				Version:																										*
*				Bearbeiter:		Chr. R.																				*
*				Überarbeitung: 																							*
*																																		*
********************************************************************/
void BMZ_chksum(void)
{
  unsigned char i,chksum;

  if(TyOut[1]<2)//len   SH220309 leeres Datagramm?
  {
  	//CommTxString(COM1, "##ELD"); //###
  	Tyco.TBF = 0;
  	return;
  }

  chksum = 0;
  for (i = 1; i <= TyOut[1]; i++)
    chksum -= TyOut[i];
  TyOut[i] = chksum;

  Tyco.TBF = 1;//cheksum fertig
  //CommTxString(COM1, " CS");//
}

/********************************************************************
*      	Name:				Adr2Hex																					*
*				Funktion:		hex -> ASCII																    *
*				Version:																										*
*				Bearbeiter:		Chr. R.																				*
*				Überarbeitung: 																							*
*																																		*
********************************************************************/
unsigned char Adr2Hex(char adr)
{
  // low-nibble als hexadezimale ASCII-Ziffer
	unsigned char cByte;
  cByte = (adr & 0x0f) | 0x30;
  if (cByte > 0x39) cByte += 7;
  return (cByte);
}

void ReplaceUmlautTycoRBus(char *pCharOut,char *pCharIn, uint8_t Count)//Umlaute BMZ-> ANSI
{
	/*Umlaute Tyco(wie Notifier): ASCII CP850
	ä=0x84
	Ä=0x8e
	ö=0x94
	Ö=0x99
	ü=0x81
	Ü=0x9a
	ß=0xe1*/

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
			//case 0xF5: 	*pCharOut=0xA7;	break;//Paragraph ?
			//case 0x24: 	*pCharOut=0x;	break;//Dollar ?
			case 0xA8: 	*pCharOut=0xBF;	break;//Fragezeichen Kopfstand
			default: if((*pCharIn > 0x7F) || (*pCharIn < 0x20) )  *pCharOut=0x20;//nicht darstellbare Zeichen auch franzoesisch/CZ/... TODO
							 else *pCharOut=*pCharIn;//alle anderen Zeichen lassen
		}
		pCharIn++;pCharOut++;
	}
}



#endif//ifdef BMZ_
