/************************************************************************************
*                                                                     							*
*  FILE        :BMZ_Protec.c                                          							*
*  DATE        :05.10.2017                                            							*
*  DESCRIPTION :Avalon / Protec                                       							*
*  CPU TYPE    :H8/3052BF                                             							*
*  Created			:Ch.K.                                                 							*
*  Rev.        :1.0                                             			 							*		 
*  Copyright 2017 SCHRANER GmbH                                       							*
*                                                                     							*
* SH191024 COM0 ueberall durch COM_E ersetzt, kommentare              							*
* SH191024	ÜEab/an/test hinzu nach alten protokoll                    							*
* SH191028 Version z: Wenn ich "IQSF"(ÜE prüf, ÜEab) sende nicht auf ACK warten da noch nicht in BMZ-FW ?!       
* SH221014 Version z: anderen String bei ÜE ab/an/test: SendUeE()->SendRTfire()  		*
* SH221025 Version x: OPtional BMZNr/LoopNr anstatt zone in szGruppe[]							*
* SH221026  Funktion SendAckNak(), ProcessST() umgenannt ProcessSend()							*
*           sepr[] umbenannt in SendBuffer[]                                        *
*	SH230215	Variablen umbenannt... Tasten wiederholen/timeout												*
* SH230302  alles alte Protec-Strings senden"#00..."                   							*
* SH240221 Version f: Kombi aus z und x: anderen Befehl UE ab/an/test; 							*
* 					Gr/Mel <-> BMZ/Adr; alle Tasten auf ACK warten													*
* SH240308 Neue Version a an SM4: Empfangsroutine umgevbaut, 												*
* 					Jede Taste hat festen Platz in SendeBuffer->erneut senden moeglich			*
* SH240320 Version b nun mit GTW3-Ersatz(UBout mit mit Relais)											*
* SH240610 MakeStandardMelder_Protec() Auswertung DIP1 deaktiviert, 								*
* 					panel/loop ohne Nullen drin																							*
* SH250325 Vers."c" Beruecksichtigung Raster auf FBF vs. Abschaltung ueber Menu der BMZ
* SH250325 Abschaltung FBF Tasten vs. Menu																					*
* SH250522 Text bei AL auch nur in Zeile2+3																					*
* SH250530 Punkt statt Trennstrich eingefuegt zwischen BMZ und Loop-Nummer					*
* SH250617 loop und bmz warn verdreht und loop nicht letzten beiden stellen war: 01/00/01
* SH261022 Anzeige"Neuer Standard" nur noch Text in Zeile2-3												*
* SH261120 ProcessVerriegelungFBF() separiert hinzu																	*
*
* verzoegertes ACK senden einbauen?###TODO
*************************************************************************************/
//UeE ab : mit ACK bestaetigt aber keine Reaktion von GTW3
//UeE pruefen: ACK betstaetigt aber keine Reaktion am GTW3
//manchmal(?) bei Feuermeldung kein Gr/Mel in Text1 und Meldung 000 ... beobachtet  bei SM4 als Master mit 3SIT
//bei RESET kein Herst/BMZ in Display
//UeE ab und pruefen werden auch an BMZ(GTW) gesendet aber keine Msg von BMZ/GTW -> bei neu ohne GTW: Msg erzeugen und LEDs acalten?
//Intelligenz der LEDs noch nicht vorhanden: ÜEausgel wird angesteuert bei AL - unabh ob abgeschaltet...

/*Sonderversionen sendstring
Taste		Vers."e"			Vers."z"
Ak ab	SendSounder()
ÜE		SendUeE()			SendRTfire
BFS		SendBrandfall
Rücks	"#z*" keine Antwort warten(direkt bei Taste senden)

Schnittstelle:
Poll alle 5sec -> send ACK
*/
#include "init.h"
#ifdef BMZ_Protec

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "BMZ_Interface.h"
#include "BMZ_Protec.h"
#include "if_BmzOutput.h"//SH240320 Empfangenes Datagramm senden
//device_hw
#include "hardware.h"

//shared
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "meldungen.h"
//#include "control.h" //#define ALARM, BMZF, TBF... frueher BMZ_Profisys.h bzw. control.h bzw. bmz.h
#include "syscon.h"
#include "timeUTC.h"
#include "strings.h"
#include "display.h"
#include "anzeige.h"
#include "frontend.h"
#include "control.h"//SET_... RESET_... getrennt

/*if_BmzOutput.c:
//Tasten vs. Menu BMZ -> Bits in MenuVsButtonFbf SH250325
#define ButtonFBF_AK 	0x01 //-> if_BmzOutput.c
#define MenuBMZ_AK 		0x02 //-> BMZ_... .c
#define ButtonFBF_UE 	0x04 //-> if_BmzOutput.c
#define MenuBMZ_UE 		0x08 //-> BMZ_... .c
#define ButtonFBF_BFS	0x10 //-> if_BmzOutput.c
#define MenuBMZ_BFS		0x20 //-> BMZ_... .c
uint8_t MenuVsButton=0;	//Verriegelung bzw. FBF-Tasten vs. Menu BMZ
*/
//Variablen
com_t COM_BMZ=COM0;
unsigned char m_Timer_BMZ;	
unsigned int BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
unsigned int HB_TimeTick;	  	// Timer fuer die Alive Meldung
unsigned int TimeOutTick;			// Timer fuer Leitungsstoerung
unsigned char m_Timer_BMZ;
unsigned char m_Timer_Reset;
unsigned char m_Timer_Update;
unsigned char m_Timer_Accept;
unsigned char m_Timer_SendTimeout;//SH230213
//unsigned char cs1=0, cs2=0;//SH191024 alte CRC berechnung

int TextCnt=0;  								//counter Protec.text
uint8_t BufferBMZ[BUFFERSIZE]; 	//Empfangsbuffer		(war 512)
uint8_t BufferCnt=0;								//Counter Empfangsbuffer[]
tel_t SendBuffer[6];						//Sendebuffer Struktur

unsigned char AufzeichnungBMZ=false;//Aufzeichnung Datagramm von BMZ aktiv/inaktiv
unsigned char tdcount=0;				//Counter Protec.td_xx
unsigned char atext=0;					//Ein Flag??
unsigned char acsum=0;					// Checksumme nach Textende
unsigned char LtgStoerungBMZ =false;//
unsigned char SendFlag=0;				//Sendeflag: 0=etwas zu senden| 1=gesendet(busy - warten auf ACK)
uint8_t cFirstStart=1;
struct MELDUNG ProtecMsg;
struct AnalyseProtec Protec;							//Datagrammanalyse strukturvon Protec siehe header

unsigned char Sounder[24]		="#10800000000000000000*";		// 22	
unsigned char Brandfall[24]	="#10810000000000000000*";		// 22	
unsigned char RTfire[22]		="#10FC0000000000000000*";		// 22	SH221014 hinzu ÜUeE ab/an/test
//unsigned char IQS[12]={'>','I','Q','S','F',0x30,0x30,0x30,0x00,0x00,0x0d,0x00};			// UeE ab/an/test nach alten Protokoll
	/* Sendstrings:                   o eee ppp ll aaa zzzzz  CS
	//  count10                     0              1           2
	//  count1                      0 1 234 567 89 012 34567 890
	//unsigned char Sounder[24]		="# 1 080 000 00 000 00000 000*";		// SendSounder()
	//unsigned char Brandfall[24]	="# 1 081 000 00 000 00000 000*";		// SendBrandfall()
	//                              # 0 081 000 00 000 00000 000*
	//unsigned char RTfire[22]		="# 1 0FC 000 00 000 00000 090*";		//off	SendRTfire()
	//                              # 0 0FC 000 00 000 00000 089*			//on
	//                              # 1 0FD 000 00 000 00000 091*			//test
	//SendUeE() 									 ">IQSF..."
	//BMZ ruecksetzen								#Z*																// Taste BMZr direkt
	//request to Silence panel			#X*																// SendSilence() bei Taste AkAb
	//request to send Update of Msg	#E*																// OnTimerUpdate()
	//request to accept all Msg			#W*																// OnTimerAccept() //BMZ alle Meldungen bestaetigen
	//request to Evacuae						#Y*																//nicht genutzt
*/



static void ProcessSend(void);//Sendstring senden
static void EventCodeAuswert(void);
static void MakeStandardMelder_Protec(void);//Gr/Mel + Text hinzu
//static void AlarmText(void);//SH261022 raus: Anzeige "Neuer Standard"
static void NurText23(void);
static void ProtecTime(void);
//static void SystemMeldungen(void);
static void AckEmpfangen(void);//AC von BMZ empfangen -> als erfolgreich gesendet markieren

static void FbfTasten2Protec(void);
//void Led2Fbf(unsigned char Process, unsigned char Element, unsigned char State); SM4 direkt

void SendSilence(void);
//void SendUeE(ProtZus_t z);	//SH230302 raus
void SendRTfire(ProtZus_t z);	//SH230302 nach mail vom 1.3. wieder aktuell
void SendSounder(ProtZus_t z);
void SendBrandfall(ProtZus_t z);
static void SendAckNak(unsigned char ack);//1=ACK(!) oder 0=NAK(?) senden SH221026

static void ResetFbfLed(void);
static void Init_SendBuffer(void);
static void ResetBuffer(void);
static void Uni2Ascii(void);
static unsigned char csrechnen(void);
//static void hex_2as(unsigned char h);//SH191024 hinzu

//void ProtecDebugHex(void);//ungenutzt
static void ProtecDebug(void);//Ausgabe Empfangsstring Msg und Parameter
static void OnTimerBMZ(void);				 				// Timer jede Sekunde
static void OnTimerUpdate(void);
static void OnTimerAccept(void);
static void OnTimerSendTimeout(void);//SH230213 Taste gesendet und kein ACK erhalten
void fnFirstStart(void);//SH240308 auf erstes Poll nicht antworten - alles loeschen
extern void ProcessVerriegelungFBF(void);//SH261120 Alle BMZ die Verriegelung der FBF-Tasten nicht selber koennen

#pragma section DeviceInfo	//
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="PROT ";		// 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="AT65 ";		// 9..13  ID Zentrale ID Zentrale: Tyco RBus
const unsigned char devVer[1]  ="c";			  // 14..15 ID Interface Version (alte Gen = "l")
const uint8_t LicenceBmzBit = 0;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section


//#define PROTECTRACE 1 //detailierte Debugausgaben(SH231201 auf "0" gesetzt und compiliert zum Testen ESPA)



//-----------------------------------------------------------------------------------------------------
void InitBMZInfo(void)	 						
{									 
	//strcpy(szBMZTyp,"Protec / Avalon     ");

	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())//SH230710 korr
	{
		strcpy(szBMZTyp,"Protec      ");
		//itoa( deviceConfig->cBmzAdr,szTemp,10);//SH220627
		//strcat(szBMZTyp,szTemp);//und Adresse SH230301
	}
	else
	{
		strcpy(szBMZTyp,"Protec UGIS-Adr:");
		itoa( deviceConfig->cUGISAdr,szTemp,10);//SH220627
		strcat(szBMZTyp,szTemp);//und Adresse SH230301
	}
}

void InitBMZ(void)									
{
	BMZ_TimeTick = 0;
	HB_TimeTick = 0;
	TimeOutTick = 0;
	COM_BMZ = COM0;
 	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 			// Timer alle sec
	m_Timer_Update = SetTimer(5000, OnTimerUpdate);	// nach 5s update anfordern
	m_Timer_Accept = SetTimer(2000, OnTimerAccept);	// nach 2s accept senden //accept all current events
	StoppTimer(m_Timer_Accept);
	
	m_Timer_SendTimeout = SetTimer(2000, OnTimerSendTimeout);	// Timeout Taste gesendet SH230213 ('!' dauert max 1sec ProtBeschr S.10)
	StoppTimer(m_Timer_SendTimeout);
	
	FBFAktiv = 1;
	
	InitCom(COM_BMZ,br19200,paNone,db8,sb1);  				// Schnittstelle initialisieren
	LtgStoerungBMZ  = false;
	InitMsg(&ProtecMsg); 	
	Init_SendBuffer();
	ResetBuffer();
	MenuVsButton &= ~MenuBMZ_UE;//SH250325
	MenuVsButton &= ~MenuBMZ_AK;//SH250325
	MenuVsButton &= ~MenuBMZ_BFS;//SH250325
}

//-----------------------------------------------------------------------------------------------------------------------------------
void ProcessSend(void)//Sendebuffer senden an BMZ
{
	int i;
	/*
	#X*	Silence panel
	#Z*	Reset BMZ
	#E*	OnTimerUpdate()
	#W*	update OnTimerAccept
	IQS[]	UeE ab/an/test
	Sounder[]	Akustik ab/an
	Brandfall[]	BFS ab/an
	*/
	
	if(SendFlag == 0)//frei
		for(i=0;i<6;i++)//etwas zu senden?
		{
			if(SendBuffer[i].used==P_TOSEND) //das Datagramm zu senden
			{
				//senden
				CommTxString(COM_BMZ, (char *)SendBuffer[i].datagr);//
				SendBuffer[i].used = P_ACTIV;
				SendFlag = 1; //gesendet ->wenn ACK Sendflag=0und used=0; Timer: wenn Timer nur Sendflag=0(used noch aktiv = widerholen) (Wiederholungszähler einbauen
				ReStartTimer(m_Timer_SendTimeout);//immer auf ACK warten -> OnTimerSendTimeout()
				//CommTxString(COM1, "\tsnd: ");CommTxChar(COM1, i);CommTxString(COM1, (char *)SendBuffer[i].datagr);//
				
				//ueber GTW3 empfange immer ACK				
				//noch nicht in BMZ-FW kommt noch kein ACK 
				/*if( (strstr((char *)SendBuffer[i].datagr, "IQSF")) //SendUeE() = Version "e"	->SH230302 raus
					||(strstr((char *)SendBuffer[i].datagr, "#10FC"))	//SendRTfire() = Version "z"	SH230302 BMZ(GTW3) sendet immer ACK
					||(strstr((char *)SendBuffer[i].datagr, "#00FC"))	//SendRTfire() = Version "z"
					||(strstr((char *)SendBuffer[i].datagr, "#10FD"))	//SendRTfire() = Version "z"
					)
					{
						if(PROTECTRACE)CommTxString(COM1, "\n  no answer expected");
						SendBuffer[i].used = 0; //keine Antwort warten
						StoppTimer(m_Timer_SendTimeout);
						SendFlag = 0;//SH191028 da noch nicht in BMZ-FW kommt noch kein ACK Ver. "z"
					}
					*/

				return;	
			}
			if(SendBuffer[i].used==P_ACTIV)  //das Datagramm vergessen auf ACK zu warten??(hier nur wenn SendFlag==0==frei)
			{
				//senden
				CommTxString(COM_BMZ, (char *)SendBuffer[i].datagr);//
				SendBuffer[i].used = P_ACTIV;
				SendFlag = 1; //gesendet ->wenn ACK Sendflag=0und used=0; Timer: wenn Timer nur Sendflag=0(used noch aktiv = widerholen) (Wiederholungszähler einbauen
				ReStartTimer(m_Timer_SendTimeout);//immer auf ACK warten
				//CommTxString(COM1, "\tsend vergessen: ");CommTxString(COM1, (char *)SendBuffer[i].datagr);//
				//if "#E*"(Update) .used=FREE; SendFlag=0 //auf Updateanforderung kein ACK?
				return;
			}
			//for(...) irgend welche sachen doppelt oder Taste nun wieder andersrum?

		}//for
}

void ProcessBMZ(void)
{
	unsigned char c;
	
	ProcessVerriegelungFBF();//SH261120
	FbfTasten2Protec();	//TasteFBF -> BefehlBMZ
	ProcessSend();			//etwas zu senden?
	//if(MenuVsButton_old != MenuVsButton) siehe if_BmzOutput.c LEDs FBF erst schalten wenn Taste-FBF==aus und Menu-BMZ==aus SH250325
	
	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))
	{

			if(!AufzeichnungBMZ)//SH230213 nur wenn grad keine Aufzeichnung! sonst Fehler wenn in Text Zeichen: !?...
			{
				if(c == '!')			// 0x21="!" beim Reinsenden warten auf ack
				{
					//CommTxString(COM1, "\trec: ACK ");//;CommTxChar(COM1, c);
					AckEmpfangen();//SendFlag=0;//zu senden - überhaupt was im Sendebuffer?
					return;
				}
				if(c == '?')		
				{
					//CommTxString(COM1, "\trec NAK");//CommTxChar(COM1, c);
					OnTimerSendTimeout();//SH230213 NAK von BMZ
					return;//keine cs rechnen etc
				}
				//Datagrammstart
				if(c=='#' && !AufzeichnungBMZ)									// Start Frame
				{
					BufferCnt=0;
					memset( &Protec,0,sizeof( struct AnalyseProtec));
					AufzeichnungBMZ=true;//Aufzeichnung start
					BufferBMZ[BufferCnt++]=c;//eigentlich nur ersten 20Zeichen ausreichend aber CS-Berechnung bzw. Stelle der CS
				
				return;//mit naechstem Zeichen weiter...
				}
				//else: mitten im Datagramm eingeschaltet?!
			}//!Aufzeichnung
			
			if(AufzeichnungBMZ)//Aufzeichnung gestartet(bei '*')
			{
				//Buffer hinzu
				if(BufferCnt<BUFFERSIZE) BufferBMZ[BufferCnt++]=c;//nur ersten 20Zeichen ausgewertet - anderes gleich in .text oder .tilde aber noetig zum CS rechnen


				//nur Poll
				if(BufferCnt == 2 && c == '*')					// nur Heartbeat
				{
					if(cFirstStart){fnFirstStart(); cFirstStart=0;return;}//erstes Poll nur alles leeren
					TimeOutTick = 0;
					//CommTxString(COM1, "\t\trec Poll");//
					SendAckNak(1);//CommTxChar(COM_BMZ, '!');	//HB-Antwort senden
					ResetBuffer();
					return;//kein CS...
				}

				//Checksum
				if(acsum == 3)	{ Protec.csum[2] = c; acsum=0; Protec.tchar[3] = '\0'; Protec.csumchar=atoibf(Protec.csum,10); }
				if(acsum == 2)	{ Protec.csum[1] = c; acsum++; }
				if(acsum == 1)  { Protec.csum[0] = c; acsum++; }

				//Texte
				if(atext == 0xff && Protec.Inttchar > 0)				// text hier auswerten
				{
					Protec.text[TextCnt++] = c;
					Protec.Inttchar--;
					if(Protec.Inttchar == 0)
					{
						TextCnt=0; atext=0;
						Protec.Inttchar=atoibf(Protec.tchar,10);
						Protec.Inttchar =  Protec.Inttchar * 2;
						Uni2Ascii();
						Protec.Inttchar=atoibf(Protec.tchar,10);
						atext=0;
						acsum=1; 																// Checksumme nach Textende
					}
				}

				if(atext == 3)	{ Protec.tchar[2] = c; atext=0xff; Protec.tchar[3] = '\0'; Protec.Inttchar=atoibf(Protec.tchar,10);
													Protec.Inttchar =  Protec.Inttchar * 2; }
				if(atext == 2)	{ Protec.tchar[1] = c; atext++; }
				if(atext == 1)	{ Protec.tchar[0] = c; atext++; }

				//Tilde
				if(tdcount < 16)
					switch(Protec.tilde)
					{
						case 1: Protec.td_01[tdcount++] = c;	break;// 1 * ~	//UNIX-time
						case 2: Protec.td_02[tdcount++] = c;	break;// 2 * ~	//ungenutzt
						case 3: Protec.td_03[tdcount++] = c;	break;// 3 * ~	//ungenutzt
						case 4: Protec.td_04[tdcount++] = c;	break;// 4 * ~	//ungenutzt
						case 5: Protec.td_05[tdcount++] = c;	break;// 5 * ~	//ungenutzt
						case 6: Protec.td_06[tdcount++] = c;	break;// 6 * ~	//ungenutzt
						case 7: Protec.td_07[tdcount++] = c;	break;// 7 * ~	//ungenutzt
						case 8: Protec.td_08[tdcount++] = c;	break;// 8 * ~	//ungenutzt
						case 9: Protec.td_09[tdcount++] = c;	break;// 9 * ~	//ungenutzt
						case 10: Protec.td_10[tdcount++] = c;	break;// 10 * ~	//ungenutzt
						default: break; //nix Tilde -> evtl Text oder ??
					}

				//neue Tilde oder neuer Text SH240308 alle ++ weil schin in Buffer und BufferCnt++ ganz oben
				if(BufferCnt == 19  || BufferCnt == 36  || BufferCnt == 53  || BufferCnt == 70  || BufferCnt == 87 ||
				   BufferCnt == 104 || BufferCnt == 121 || BufferCnt == 138 || BufferCnt == 155 || BufferCnt == 172)
				{

					//neue Tilde
					if(c =='~')
					{
						Protec.tilde ++;
						tdcount=0;
					}

					//neuer Text
					if(c == 'U')		// jetzt text
						atext=1;
					else//c != 'U' 	// jetzt Checksume weil kein text
					{
						acsum=1;	Protec.csum[0] = c; acsum++;
					}
				}

				//Datagrammende
				if(c=='*' && AufzeichnungBMZ)								// end Frame
				{
					AufzeichnungBMZ = false;										//Aufzeichnung ende
					//nur Poll: schon oben in if(Aufzeichnung) rausgefallen
					//CommTxString(COM1, "\t\t<rec :");for(char i=0;i<BufferCnt;i++)CommTxChar(COM1, BufferBMZ[i]);//
					//CommTxString(COM1, "\tCS Datagr:");for(i=0;i<4;i++)CommTxChar(COM1, Protec.csum[i]);//

					//sende Buffer an UE
					SendBmzAnUa(BufferBMZ, BufferCnt);//SH240320

					if(csrechnen())										// CS vergleichen wenn OK dann
					{
						EventCodeAuswert();					// ist Telegram für FAT function(if(PRORECTRACE) auch ausgabe)
						SendAckNak(1);//CommTxChar(COM_BMZ, '!');						//ACK senden
					}
					else															//CS falsch
						SendAckNak(0);//CommTxChar(COM_BMZ, '?');		//senden
					ResetBuffer();
				}
		}//AufzeichnungBMZ
	}//if(SCI_SUCCESS


}

void EventCodeAuswert(void)//EventCode auswerten SH230215 viele if() -> switch case
{	
	unsigned char cEvCode=0;
	//uint8_t i=0;//ausgabe

	//Infos aus Datagramm
	Protec.set = BufferBMZ[1];// SET/RESET Msg
	memcpy(&Protec.event[0], &BufferBMZ[2],3);	Protec.event[3] = '\0';
	memcpy(&Protec.panel[0], &BufferBMZ[5],3);	Protec.panel[3] = '\0';
	memcpy(&Protec.loop[0],  &BufferBMZ[8],2);	Protec.loop[2]  = '\0';
	memcpy(&Protec.adress[0],&BufferBMZ[10],3);	Protec.adress[3] = '\0';
	memcpy(&Protec.zone[0], &BufferBMZ[13],5);	Protec.zone[5] = '\0';
	//CommTxString(COM1, "\t\t Eventcode:");CommTxString(COM1, Protec.event);CommTxChar(COM1, ' ');CommTxChar(COM1, Protec.set);//

	//Arbeitsvorbereitung
	InitMsg(&ProtecMsg);
	ProtecTime();										// Zeit -> Timestamp der Msg und Protec.timeascii
	cEvCode=atoibf(Protec.event,10);
	ProtecMsg.cModus  = NOTHING;
	ProtecDebug();//

	switch(cEvCode)//in hex!
	{

//Melder ATL/ST/AB...
	case 0://Alarm
						ProtecMsg.cModus = ALARM;//vorbelegt wegen Text
						MakeStandardMelder_Protec();
						if(Protec.set =='1')	
						{
							FBFLed2Arr(LED_UE_Ausg, tLED_ON);
							FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
						}
						else
						{
							FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
							FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);//nach 15min
						}					
						break;
		case 1:	//Stoerung Melder
						ProtecMsg.cModus = STOERUNG;//vorbelegt wegen Text
						MakeStandardMelder_Protec();
						break;	
		case 23://Abschaltung Melder
						ProtecMsg.cModus = ABSCHALTUNG;//vorbelegt wegen Text
						MakeStandardMelder_Protec();
						break;
		case 27://Voralarm
						ProtecMsg.cModus = VORALARM;//vorbelegt wegen Text
						MakeStandardMelder_Protec();
						break;
		case 31://Abschaltung Gruppe/Zone
						ProtecMsg.cModus = ABSCHALTUNG;//vorbelegt wegen Text
						MakeStandardMelder_Protec();
						break;
	//case 72://"isolate group" group != zone!!!! (MGr=Zone=EvCode31

//Systemstoerungen
		case 3://Stoerung Loop
		case 10://Loopkarte
		case 11://Überstrom Loop
						strcpy(ProtecMsg.szGruppe, (char *)s_gruppe_stoerung_loop);
						strcpy(ProtecMsg.szMelder, Protec.event);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2,(char *)s_loop[currentLanguage]);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;
		case 4://Stoerung Alarm
						strcpy(ProtecMsg.szGruppe, "000000SSAF0");
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						if(!strncmp(Protec.loop,"00",2))
							if(!strncmp(Protec.zone,"00000",5))
								strncpy(&ProtecMsg.szGruppe[10], &Protec.adress[2],1);	
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2,"POPLACH             ");
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;
		case 5://Stoerung Power
						strcpy(ProtecMsg.szGruppe, (char *)s_gruppe_stoerung_spannungsversorgung);
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2,(char *)s_spannungsversorgung[currentLanguage]);//Energieversorgung
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;
		case 6://Erdschluss
						strcpy(ProtecMsg.szGruppe, (char *)s_gruppe_stoerung_erde);
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2, get_s_erdschluss());//Erdleitung
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;		
		case 7://Stoerung Batterie
						strcpy(ProtecMsg.szGruppe, (char *)s_gruppe_stoerung_batterie);
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2,(char *)s_batterie[currentLanguage]);
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;						
		case 8://Stoerung System
		case 12:///RAM Cheksum
		case 14://ROM Cheksum
		case 49://Missing Board
		case 50://Stoerung IO-Board
		case 51://Stoerung IO-Board proc
		case 52://Speicher
		case 53://Uhr
		case 54://Drucker
		case 55://Display
		case 56://EEPROM
						strcpy(ProtecMsg.szGruppe, get_s_gruppe_stoerung_system(0));
						strcpy(ProtecMsg.szMelder, Protec.event);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(ProtecMsg.szText2,"SYSTEM              ");
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;				
		case 29://Stoerung RS232(BMZ<->GTW3 bzw. SM3)
						strcpy(ProtecMsg.szGruppe, get_s_gruppe_stoerung_com(0));
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));//Versagen
						strcpy(ProtecMsg.szText2, (char *)s_schnittstelle[currentLanguage]);//Schnittstelle laut Google
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;
		case 62://Stoerung UeE
						strcpy(ProtecMsg.szGruppe, get_s_gruppe_stoerung_uee(0));
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));//Versagen
						strcpy(ProtecMsg.szText2,get_s_uebertragungseinheit(-1));
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus = SYSTEMSTOERUNG;
						break;
	//case 84://Stoerung  "Fire protection output" != BFS(EvCode70)

//Systemabschaltungen		=> auch FBF-LEDs schalten
		case 17: //Silence 0x11
						//SetLed(SUMMER, tSuOFF);//
						FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle SH250821
						summer_pressed();//lokal SH250821
						return; //nix Msg add/del
						break;
		case 18://Panel RESET	//SH231201
						//CommTxString(COM1, "\t ERZEUGT LEERE MSG?!");//
						AlarmReset(cMyAdr);
						VoralarmReset(cMyAdr);
						return;//fertig - keine spez. Msg set/reset
						//Werden trotzdem alle Meldungen einzeln rueckgesetzt
						break;
		case 34://Absch. Akustik
						//CommTxString(COM1, " ->CMD=AkAb");//
						strcpy(ProtecMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik);
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_abschaltung(LEN_21));
						strcpy(ProtecMsg.szText2,"POPLACH             ");//Alarm
						ProtecMsg.cModus  = SYSTEMABSCHALTUNG;
						if(Protec.set =='1')
							MenuVsButton |= MenuBMZ_AK;//FBFLed2Arr(LED_Akustik, tLED_ON);
						else
							MenuVsButton &= ~MenuBMZ_AK;//FBFLed2Arr(LED_Akustik, tLED_OFF);
						break;					
		case 41://Abschaltung Summer
						//CommTxString(COM1, " ->CMD=SuAb");//
						strcpy(ProtecMsg.szGruppe, "000000SABUZ");
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_abschaltung(LEN_21));
						strcpy(ProtecMsg.szText2,"BZUCAK              ");//Summer
						ProtecMsg.cModus  = SYSTEMABSCHALTUNG;
						//SetLed(SUMMER, tSuOFF);//local
						FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle SH250821
						summer_pressed();//lokal SH250821
						FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//an alle im UGIS-Bus
						break;				
		//case 43://UeE eingeschaltet														
		case 66://Absch. UeE von BMZ
						//CommTxString(COM1, " ->CMD=UeAb");//
						strcpy(ProtecMsg.szGruppe, get_s_gruppe_abschaltung_uee(0));//AUEE0
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_abschaltung(LEN_21));
						strcpy(ProtecMsg.szText2,get_s_uebertragungseinheit(-1));
						fb20(ProtecMsg.szText2);
						ProtecMsg.cModus  = SYSTEMABSCHALTUNG;
						if(Protec.set =='1')
							MenuVsButton |= MenuBMZ_UE;//FBFLed2Arr(LED_UE_Ab, tLED_ON);
						else
							MenuVsButton &= ~MenuBMZ_UE;//FBFLed2Arr(LED_UE_Ab, tLED_OFF);
						break;				
		case 70://Absch BFS "Control OVPs"
						//CommTxString(COM1, " ->CMD=BfsAb");//
						strcpy(ProtecMsg.szGruppe, "000000SABRF");
						strcpy(ProtecMsg.szMelder, (char *)s_melder_000);
						strcpy(ProtecMsg.szText1,get_s_abschaltung(LEN_21));
						strcpy(ProtecMsg.szText2,"POZARNI ZARIZENI    ");//Beobachtungsgerte
						ProtecMsg.cModus  = SYSTEMABSCHALTUNG;
						if(Protec.set =='1')
							MenuVsButton |= MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfall, tLED_ON);
						else
							MenuVsButton &= ~MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfall, tLED_OFF);
						break;

//Nicht ausgewertet
		case 83://abgeschaltet "Fire protection output" != BFS(EvCode70)
		case 172://kommt bei Absch Akustik(manchmal) mit
		case 182://kommt nach BMZr
		case 89: //Event data Gruppentext von feuermeldung	oder Neustart BMZ
						printDbgLevel(DebugError, "§ nicht ausgewerteter Eventcode:",Protec.event);
						if(Protec.set)
							printDbgLevel(DebugError, "                                  Set/Reset:","SET");
						else
							printDbgLevel(DebugError, "                                  Set/Reset:","RESET");
						//CommTxString(COM1, "\tNeustart?:");CommTxChar(COM1, strncmp(Protec.zone, "00000",5));CommTxChar(COM1,strncmp(Protec.loop, "00",2));CommTxChar(COM1,strncmp(Protec.adress, "000",3) );//
						//CommTxString(COM1, "\tNeustart?:"); for(i=0;i<50;i++)CommTxChar(COM1, BufferBMZ[i]);

						/* kommt bei jedem "BMZr" nicht noetig kommt auch noch EvCode 18
						if( (strncmp(Protec.zone, "00000",5)==0) && (strncmp(Protec.loop, "00",2)==0) && (strncmp(Protec.adress, "000",3)==0) )
						{
							//CommTxString(COM1, "\t ZENTRALENRESET - alles loeschen");//
							ZentralenReset();// +Panel-Bezeichnung = BMZ hat neu gestartet - oder nach BMZr -> Absch+Stö bleiben!

							AlarmReset(cMyAdr);
							//StoerungReset(cMyAdr, bmzstoerReset);
							//AbschaltungReset(cMyAdr);
							BrandfallReset(cMyAdr)	;
							VoralarmReset(cMyAdr);//SH230203 hinzu
							RevisionReset(cMyAdr);//SH230203 hinzu
							TalReset(cMyAdr);//SH230721 hinzu

							ResetFbfLed();
							ResetBuffer();
							SendFlag =0;//frei
							for(char i=0;i<6;i++)
								if(memcmp(SendBuffer[i].datagr,"#10",3)==0 )
									SendBuffer[i].used=P_TOSEND;//alle Tasten nochmal senden ausser BMZr
						}
						//else CommTxString(COM1, "\t Gruppentext von Feuermeldung");//
						//ProtecDebug();
						 */
						return;//fertig - keine spez. Msg set/reset
						break;				

		default: 
						//CommTxString(COM1, "\tnot evaluated Eventcode:");CommTxString(COM1, Protec.event);//
						printDbgLevel(DebugError, "§ unklarer Eventcode:",Protec.event);//SH231201
						return;//nix SET_.../RESET_...
						break;
	}


	if( (ProtecMsg.szGruppe[0]==0) && (0==ProtecMsg.szMelder[0]) ) return;//leer -> nix set/reset

	if(Protec.set =='1')
	{
		ProtecMsg.cModus |= ADD;
		MsgAdd(ProtecMsg, sSrcBmz);
	}
	else
	{
		ProtecMsg.cModus |= DEL;
		MsgDelete(ProtecMsg, sSrcBmz);
	}

	//memset AnalyseProtec bei next Datagrammstart
}

void MakeStandardMelder_Protec(void) 							// MG/MD 12345/123      
{	
	//uint8_t i=0;//
	
	strncpy(ProtecMsg.szGruppe,"000000",6);

	if(sysconpro_config.GruppeAlsBMZRingAnstattZone())// "Gruppe als BMZ/Ring anstatt Zone"
	{//SH250617 loop und bmz warn verdreht und loop nicht letzten beiden stellen -> 01/00/01
		//Panel 2stellig
		memcpy(&ProtecMsg.szGruppe[5],Protec.panel,3);	//panel[4]; voran(alle 3stellen - falls Nullen spaeter raus,
		//Trennzeichen
		if(sysconpro_config.PunktStattTrennstrich()) 	ProtecMsg.szGruppe[8]='.';	//"000000000/X" oder "00000000/XX" SH250530
		else														 							ProtecMsg.szGruppe[8]='/';	//"000000000/X" oder "00000000/XX"
		//Loop 2stellig
		memcpy(&ProtecMsg.szGruppe[9],Protec.loop,2);	//loop[3]; nur 2stellig
		ProtecMsg.szGruppe[11]=0;
		//Adress 3stellig: unten
		/*
		strncpy(&ProtecMsg.szGruppe[6],Protec.loop,2);	//"000000000XX"
		/*
		i=10;//Zaehler in szGruppe
		if(Protec.loop[0]=='0')										//einstellig?
			ProtecMsg.szGruppe[i--]=Protec.loop[1]; //"0000000000X"
		//else 																			//zweistellig
		{
			strncpy(&ProtecMsg.szGruppe[9],Protec.loop,2);	//"000000000XX"
			i-=2;
		}
		*/
		//CommTxString(COM1, "\t BMZ/loop/adr:");//
	}
	else//Gr=zone; Melder=adresse
	{
		strcat(ProtecMsg.szGruppe,Protec.zone);		//zone[6];
		//CommTxString(COM1, "\t Gr/Adr");//
	}
	strcpy(ProtecMsg.szMelder,Protec.adress); //adress[4];

	//strcpy(ProtecMsg.szMelder,"003");//
	//strcpy(ProtecMsg.szGruppe,"000000001/2");//
	//CommTxString(COM1, "\tszGruppe:");for(char i=0;i<12;i++)CommTxChar(COM1, ProtecMsg.szGruppe[i]);//
	//CommTxString(COM1, "\tszMelder:");for(char j=0;j<4;j++)CommTxChar(COM1, ProtecMsg.szMelder[j]);//
	Format5_2(&ProtecMsg);//SH240308
	//CommTxString(COM1, "\tszText1:");CommTxString(COM1, ProtecMsg.szText1);//
	fb20(ProtecMsg.szText1);//falls schon ein \0
	switch(ProtecMsg.cModus)
	{
		case  ALARM				: strcpy(&ProtecMsg.szText1[9], s_feuer_12[currentLanguage]);//FEUER
												NurText23();
												/*SH261022 Anzeige "neuer Standard"
												if(sysconpro_config.TexteNurInZeile2())//Nur Zeile2 Text SH250522
												{
													strcpy(&ProtecMsg.szText1[9], s_feuer_12[currentLanguage]);//FEUER
													NurText23();
												}
												else
													AlarmText();
												*/
												break;

		case	VORALARM		:	strncpy(&ProtecMsg.szText1[9], (char *)s_voralarm_12[currentLanguage],11);
												NurText23();		break;
		case	STOERUNG		:	strncpy(&ProtecMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);
												NurText23();		break;
		case	ABSCHALTUNG	:	strncpy(&ProtecMsg.szText1[9],get_s_abschaltung(LEN_12),11);
												NurText23(); 		break;
		default						:	break;
	}
	fb20(ProtecMsg.szText1);
	fb20(ProtecMsg.szText2);
	fb20(ProtecMsg.szText3);
	
}  
/* SH261022 Anzeige "neuer Standard"
void AlarmText(void)//Text in szText123
{
	char i=0;
	//CommTxString(COM1, "\n  TEXT       :");	for (i=0;i<Protec.Inttchar;i++) CommTxChar(COM1, Protec.textascii[i]); //"der gaanz lange Text von BMZ..."

	for(i=0;i<Protec.Inttchar;i++)
	{
		if(i<11)//Text1[10...20]=11Zeichen
			ProtecMsg.szText1[i+9] = Protec.textascii[i];//9...19
		else if(i<31)//Text2 = 20 zeichen
			ProtecMsg.szText2[i-11] = Protec.textascii[i];//20..39
		else if(i<51)
			ProtecMsg.szText3[i-31] = Protec.textascii[i];
	}
}
*/
void NurText23(void)
{
	char i=0;
	for(i=0;i<Protec.Inttchar;i++)
	{
		if(i<20)//Text2 = 20 zeichen
			ProtecMsg.szText2[i] = Protec.textascii[i];//20..39
		else if(i<40)
			ProtecMsg.szText3[i-20] = Protec.textascii[i];
	}
/*
	CommTxString(COM1, "\n\n");CommTxString(COM1, Protec.textascii);//
	CommTxString(COM1, "\n      12345678901234567890");//
	CommTxString(COM1, "\nText1:");CommTxString(COM1, ProtecMsg.szText1);//
	CommTxString(COM1, "\nText2:");CommTxString(COM1, ProtecMsg.szText2);//
	CommTxString(COM1, "\nText3:");CommTxString(COM1, ProtecMsg.szText3);//
*/

}

void ProtecTime(void)//Zeit aus Datagramm extrahieren und an Msg fuer History
{
	int i;
	unsigned char h=0;
	unsigned long t=0;//Unix-Zeit in hex
	//char sTime[17];//=Protec.time = Dat/Zeit als String wie auf Display "02.03.24 14:26:59"

	//if(!strncmp((char *)&Protec.td_01[1], "        ",7))
	if(!strncmp((char *)&Protec.td_01[3], "        ",4))//SH240308 auch Meldung
		{				
			strncpy(Protec.timeascii,(char *)&Protec.td_01[8],8); 	//unix-time in hex von BMZ
			Protec.timeascii[8]=0;//ende
			for(i=0;i<8;i++)
				{
					h = Protec.timeascii[i];
					if (h >= '0' && h <= '9') h = h - '0';
        	else 
						if (h >= 'a' && h <='f') h = h - 'a' + 10;
        		else 
							if (h >= 'A' && h <='F') h = h - 'A' + 10;  
								t = (t << 4) | (h & 0xF);  
				}								
			//itoa(t,Protec.timeascii,16);alt
			t= atoibf( Protec.timeascii, 16);
			ProtecMsg.TimeStamp = t;
			//CommTxString(COM1, "\t  Protec.time     :");for(i=0;i<20;i++)CommTxChar(COM1, Protec.time[i]);//leer
			//CommTxString(COM1, "\t  Protec.timeascii:");for(i=0;i<20;i++)CommTxChar(COM1, Protec.timeascii[i]);//unix in hex als Zeichenkette "65DF543F\0\0\0..."
			//CommTxString(COM1, "\t  Z914 sTime      :");for(i=0;i<20;i++)CommTxChar(COM1, sTime[i]);//quatsch drin
			//CommTxString(COM1, "\t  t=              :");CommTxChar(COM1, (unsigned char)(t>>24)); CommTxChar(COM1, (unsigned char)(t>>16));CommTxChar(COM1, (unsigned char)(t>>8));CommTxChar(COM1, t);//
			//SetTimeFromBMZ(t); //SM4-Uhr stellen -> nicht bei Msg(koennte aelter sein?) - nur wenn Zeitupdate kommt
		}								
}
void AckEmpfangen(void)//AC von BMZ empfangen -> als erfolgreich gesendet markieren SH230213
{
	unsigned char i=0;
	
	//CommTxString(COM1, "\n  ACK received");//
	
	for(i=0;i<6;i++)
		if(SendBuffer[i].used==P_ACTIV)
		{
			//CommTxString(COM1, " ->gesendetDatagr OK:");CommTxChar(COM1, i);//
			SendBuffer[i].used=P_FREE;//erfolgreich gesendet
			SendBuffer[i].RepeatCount=0;
			memset(SendBuffer[i].datagr,0,24);//SH250528
			SendFlag=0;
			StoppTimer(m_Timer_SendTimeout);
#ifdef PROTECTRACE
			{CommTxString(COM1, "->SendBuffer[i] OK:");CommTxChar(COM1, i+0x30);CommTxChar(COM1, '\n');}
#endif
			return;//nicht nach weiteren zu sendenden schauen
		}
	//if(i==6)CommTxString(COM1, " ->KEIN DATAGR gesendet??");CommTxChar(COM1, i);//
}

//FBF///////////////////////////////////////////////////////////////////////////////////////
void FbfTasten2Protec(void)		//FBF Tasten zur Protec senden
{
	uint8_t OutElement;
	uint8_t OutState;
	//uint8_t FBF_ButtonState=0;//Bits: 1=BFS, 2=UEab, 3=UEpruef, 5=BMZr, 6=AKab,


	if (true == NewFBF4BMZ(&OutElement, &OutState))
		{
			switch (OutElement)
			{
			case Taste_Akustik:		//CommTxString(COM1, "\tAkustik ");//
														if (OutState == T_DOWN)
														{
															SendSounder(SOFF);
															SendSilence();

															//ReStartTimer(m_Timer_Accept);
														}

														//Akustik einschalten
														if (OutState == T_UP)
															SendSounder(SON);
													break;
			case Taste_Summer_Ab:		//SIT
													if (OutState == T_DOWN)
														summer_pressed(); //SH250821 nur lokal
													break;
			/*case Taste_Alarmierung_Ab:			// Sirene Austria
													if (OutState == T_DOWN)
														FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
													if (OutState == T_UP)
														FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
													break;
			*/
			case Taste_BMZ_Rueck:							// T_SYSTEM
													if (OutState == T_DOWN)
														CommTxString(COM_BMZ, "#Z*");											// BMZ RESET		sofort senden
													break;
			//FBF Deutschland
			case Taste_UE_Ab:		//CommTxString(COM1, "\tUeE ");//
													if (OutState == T_DOWN)
													{
														//CommTxString(COM1, "abschalten ");//
														//SendUeE(SOFF);//SH230302 raus
														SendRTfire(SOFF);//SH230302 version z
														//UE_ABGESCHALTET=1;
													}
													if (OutState == T_UP)
													{
														//CommTxString(COM1, "einschalten ");//
														//SendUeE(SON);//SH230302 raus
														SendRTfire(SON);//SH230302 version z
														//UE_ABGESCHALTET=0;
													}
													break;
			case Taste_Brandfall://CommTxString(COM1, "\tBFS ");//
													if (OutState == T_DOWN)
														SendBrandfall(SOFF);
													else
														SendBrandfall(SON);
													break;
			case Taste_UE_Pruefen:
													if (OutState == T_DOWN)
													{
														//CommTxString(COM1,"\tÜEpruef down");//
														//SendUeE(SAKT);//SH230302 raus
														SendRTfire(SAKT);//SH230302 version z
														/*switch(UEP)
														{
															case false	:
																					if(!UEP_BLOCK)
																					{
																						m_Timer_Uep = SetTimer(2000, OnTimerUep);
																						UEP_BLOCK = true;
																						UEP = true;
																					}
																					break;
															case true	:
																					if(!UEP_BLOCK)
																						UEP = false;
																					break;
														}*/
													}
													else
													{
														//CommTxString(COM1,"\tÜEpruef up");//
														//SendUeE(SAKT);//SH230302 raus
														SendRTfire(SAKT);//SH230302 version z

													}
													break;
			default:
													//CommTxString(COM1,"\tunklare FBF-Taste:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
													break;
			}//switch
		}//if
}
//--------------------------------------------------------------------------------------

void SendSilence(void)//Summer ab - mit bei Taste Akustik ab
{
	SendBuffer[P_SILENCE].used = P_TOSEND;
	memset(SendBuffer[P_SILENCE].datagr,0,24);//SH250528
	strcpy((char *)SendBuffer[P_SILENCE].datagr, "#X*");//#X*

	//int i;
	/*
	for(i=0;i<6;i++)  
	{
		if(SendBuffer[i].used==P_FREE)
		{ 
			SendBuffer[i].used = P_TOSEND;
			strcpy((char *)SendBuffer[i].datagr, "#X*");//#X*
			return;		
		}	
	}
	*/
}
//--------------------------------------------------------------------------------------
/*
void SendUeE(ProtZus_t z)//SH230302 wieder raus
{
	//Sounder[24]		="#10800000000000000000*";
	//                        0   1   2   3   4   5    6    7    8    9    
	//unsigned char IQS[12]={'>','I','Q','S','F',0x30,0x30,0x30,0x00,0x00,0x0d,0x00};	
	//                                           Proz	Elm	 Stat  CS1  CS2
	
	//unsigned long CS1=0;
	//char csc[4];
	int i, c;
	unsigned char CS;
	
	
	IQS[5] = '1';//Process
	IQS[6] = '2';//T_RTFIRE
	
	if(z == SOFF)
		IQS[7] = '0';//TR_OFF
	if(z == SON)
		IQS[7] = '1';//TR_ON
	if(z == SAKT)
		IQS[7] = '2';//TR_TEST
		
		
/* aktuelle CRC-Berechnung			
	for(i=1;i<8;i++)
		CS1 = CS1 + Sounder[i];
	CS1 = CS1 % 256;
	c=itoa(CS1, csc, 10);//(Wert, Text, Base)return: anz Stellen

	switch(c)//Anz Stellen
		{	
			case	1		:	strncpy((char *) &IQS[9],&csc[0],1);	break;
			case	2		:	strncpy((char *) &IQS[8],&csc[0],2);	break;
			//case	3		:	strncpy((char *) &IQS[8],&csc[0],3);	break;//3stellig darfs nich gebn?!
		}
*/
/*
	//alte CRC-Berechnung:
	for(i=1;i<8;i++) 
	   CS=CS + IQS[i];
	hex_2as(CS);//hex to ascii
	IQS[8]=cs1;
	IQS[9]=cs2; 	

	//in SendBuffer
	for(i=0;i<6;i++)  
	{
		if(!SendBuffer[i].used)
		{ 
			SendBuffer[i].used = 1;//hier etwas zu senden drin
			strcpy((char *)SendBuffer[i].datagr, (char *)IQS);	//Sendstring
			return;		
		}	
	}
}
*/
//--------------------------------------------------------------------------------------
void SendRTfire(ProtZus_t z)//SH230302 wieder genutzt
{

	//                                o eee ppp ll aaa zzzzz  CS
	//unsigned char RTfire[22]		="# 1 0FC 000 00 000 00000 090*";		//off
	//                              # 0 0FC 000 00 000 00000 089*			//on
	//                              # 1 0FD 000 00 000 00000 091*			//test
	//  count1                      0 1 234 567 89 012 34567 890
	//  count10                     0              1           2
	//Untersch                        |   |                   ||

	unsigned long CS1=0;
	char csc[4], SendPlace;
	int i, c;
	//CommTxString(COM1, "\tSendUE:");CommTxChar(COM1, z);//
	//Mail vom 10.10.2022
	if(z == SOFF)
	{
		SendPlace=P_RTOFF;
		RTfire[1] = '1';
		RTfire[4] = 'C';
		//RTfire[19]= '9';
		//RTfire[20]= '0';
	}
	if(z == SON)
	{
		SendPlace=P_RTOFF;
		RTfire[1] = '0';
		RTfire[4] = 'C';
		//RTfire[19]= '8';
		//RTfire[20]= '9';
	}
	if(z == SAKT)//pruefen
	{
		SendPlace=P_RTTEST;
		RTfire[1] = '1';
		RTfire[4] = 'D';
		//RTfire[19]= '9';//CS
		//RTfire[20]= '1';//CS
	}		
	
	//CS Berechnung
	for(i=1;i<18;i++)
		CS1 = CS1 + RTfire[i];
	CS1 = CS1 % 256;
	c=itoa(CS1, csc, 10);

	switch(c)
		{	
			case	1		:	strncpy((char *) &RTfire[20],&csc[0],1);	break;
			case	2		:	strncpy((char *) &RTfire[19],&csc[0],2);	break;
			case	3		:	strncpy((char *) &RTfire[18],&csc[0],3);	break;
		}
		

	SendBuffer[SendPlace].used = P_TOSEND;
	memset(SendBuffer[SendPlace].datagr,0,24);//SH250528
	strcpy((char *)SendBuffer[SendPlace].datagr, (char *)RTfire);
}

void SendSounder(ProtZus_t z)
{
// SounderOff[23]="#10800010000000000ccc*";
	unsigned long CS1=0;
	char csc[4];
	int i;
	short lenCS;//laenge cheksum
	//CommTxString(COM1, "\tSendSounder:");CommTxChar(COM1, z);//
	
	if(z == SOFF)
		Sounder[1] = '1';
	if(z == SON)
		Sounder[1] = '0';
	
	//Checksum berechnen	
	for(i=1;i<18;i++)
		CS1 = CS1 + Sounder[i];
	CS1 = CS1 % 256;
	lenCS=itoa(CS1, csc, 10);
	switch(lenCS)
	{	
		case	1		:	strncpy((char *) &Sounder[20],&csc[0],1);	break;
		case	2		:	strncpy((char *) &Sounder[19],&csc[0],2);	break;
		case	3		:	strncpy((char *) &Sounder[18],&csc[0],3);	break;
	}
	
	SendBuffer[P_SOUNDER].used = P_TOSEND;
	memset(SendBuffer[P_SOUNDER].datagr,0,24);//SH250528
	strcpy((char *)SendBuffer[P_SOUNDER].datagr, (char *)Sounder);
}

void SendBrandfall(ProtZus_t z)
{
// Brandfall[23]="#10810000000000000000*";
	unsigned long CS1=0;
	char csc[4];
	int i; 
	short lenCS;
	//CommTxString(COM1, "\tSendBFS");CommTxChar(COM1, z);//
	if(z == SOFF)
		Brandfall[1] = '1';
	if(z == SON)
		Brandfall[1] = '0';
		
	//Cheksumme berechnen
	for(i=1;i<18;i++)
		CS1 = CS1 + Brandfall[i];
	CS1 = CS1 % 256;
	lenCS=itoa(CS1, csc, 10);
	switch(lenCS)//Anzahl Stellen
	{	
		case	1		:	strncpy((char *) &Brandfall[20],&csc[0],1);	break;
		case	2		:	strncpy((char *) &Brandfall[19],&csc[0],2);	break;
		case	3		:	strncpy((char *) &Brandfall[18],&csc[0],3);	break;
	}

	SendBuffer[P_BFS].used = P_TOSEND;
	memset(SendBuffer[P_BFS].datagr,0,24);//SH250528
	strcpy((char *)SendBuffer[P_BFS].datagr, (char *)Brandfall);
}

void SendAckNak(unsigned char ack)//1=ACK(!) oder 0=NAK(?) senden SH221026
{
	if(ack)
	{
		CommTxChar(COM_BMZ, '!');
		//CommTxString(COM1, "\tsnd ACK");//
	}
	else
	{
		CommTxChar(COM_BMZ, '?');//z.B. CS falsch
		//CommTxString(COM1, "\tsnd NAK\n");//
	}
	//SendFlag=0;//koennte auch nochmal eine Taste senden wenn noetig //SH nicht=0 sonst sofort Taste
	if(SendFlag)OnTimerSendTimeout();//angepollt wenn noch warten auf Antwort? -> OnTimerSendTimeout() aufrufen = als wenn zu lange gewartet
}	





//Tools/////////////////////////////////////////////////////////////////////////////////////
void ResetFbfLed(void)
{
	FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
	FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF );//nach 15min aus weil kommt auch wenn man von BMZ rueckstellt
	//FBFLed2Arr(LED_BMZ_Rueck, tLED_RESET_NO_TIMER );//sofort aus
	FBFLed2Arr(LED_UE_Ab, tLED_OFF);
	//FBFLed2Arr(LED_Brandfall, tLED_OFF);
}

void Init_SendBuffer(void)
{
	unsigned char i=0;

	SendFlag=0;
	StoppTimer(m_Timer_SendTimeout);
	for(i=0;i<6;i++)
		memset(&SendBuffer[i],0,sizeof(tel_t));//alles wieder frei

}

void ResetBuffer(void)
{
	BufferCnt=0; 
	memset(BufferBMZ, 0, sizeof(BufferBMZ));
	AufzeichnungBMZ = false; //Aufzeichnung inaktiv
	tdcount=0, 
	atext=0, 
	acsum=0;
	TextCnt=0;
	//InitMsg(&ProtecMsg); 	//memset( &Protec,0,sizeof( struct sMsg));
}
/*
//aus alten Protokoll übernommen
void hex_2as(unsigned char h)
{
 	unsigned char var;
 	var = h;
 	var &= 0xf0;
 	var = var >> 4;
 	if(var >= 0x00 && var <= 0x09)
 		cs1 = var + 0x30;
 	else
 		cs1 = var+0x37; 		
 	var = h;
 	var &= 0x0f;
 	if(var >= 0x00 && var <= 0x09)
 		cs2 = var+0x30;
 	else
 		cs2 = var+0x37; 		 	 	
}
*/
unsigned char csrechnen(void)
{
	int i;
	unsigned long CS1=0;
	//ganzes Datagramm bis auf erstes Zeichen"#" und letzten 3 Zeichen "cs cs cs *"
	for(i=1;i<BufferCnt-4;i++)
		CS1 = CS1 + BufferBMZ[i];
	CS1 = CS1 % 256;	
	//CommTxString(COM1, "\t\tDatagr :");	for(i=0;i<BufferCnt;i++)	CommTxChar(COM1, BufferBMZ[i]);//
	//CommTxString(COM1, "\tcsum   :");	CommTxArr(COM1, (uint8_t*)Protec.csum,4);//
	//CommTxString(COM1, "\tCS calc:");	for(i=1;i<BufferCnt-4;i++)	CommTxChar(COM1, BufferBMZ[i]);//
	//CommTxString(COM1, "\tCS soll:");CommTxChar(COM1, CS1);//
	//CommTxString(COM1, "\tCS ist :");CommTxChar(COM1,Protec.csumchar);//
	if(CS1 == Protec.csumchar)
		return 1;
	else
		return 0;
}

void Uni2Ascii(void)
{
	int i=0,j=0;

	for(i=0;i<Protec.Inttchar;i++)
		{
			if(Protec.text[i]== 0x00)
				{
					i++;
					switch(Protec.text[i])
						{
							case	0xc1	:		Protec.textascii[j++]= 0x41;		break;
							case	0xe1	:		Protec.textascii[j++]= 0x61;		break;
							case	0xc9	:		Protec.textascii[j++]= 0x45;		break; // 0x45
							case	0xe9	:		Protec.textascii[j++]= 0x65;		break; // 0x65
							case	0xcd	:		Protec.textascii[j++]= 0x49;		break;
							case	0xed	:		Protec.textascii[j++]= 0x69;		break;
							case	0xd3	:		Protec.textascii[j++]= 0x4f;		break;
							case	0xf3	:		Protec.textascii[j++]= 0x6f;		break;
							case	0xda	:		Protec.textascii[j++]= 0x55;		break;
							case	0xfa	:		Protec.textascii[j++]= 0x75;		break;
							case	0xdd	:		Protec.textascii[j++]= 0x59;		break;
							case	0xfd	:		Protec.textascii[j++]= 0x79;		break;
							
							default	:	Protec.textascii[j++]=Protec.text[i];	break;
						}
				}
			if(Protec.text[i]== 0x01)												// Sonderzeichen machen !!!!
				{
					i++;
					switch(Protec.text[i])
						{
							case	0x0c	:		Protec.textascii[j++]= 0x43;		break;
							case	0x0d	:		Protec.textascii[j++]= 0x63;		break;
							case	0x0e	:		Protec.textascii[j++]= 0x44;		break;
							case	0x0f	:		Protec.textascii[j++]= 0x64;		break;
							case	0x1a	:		Protec.textascii[j++]= 0x45;		break; //0x45
							case	0x1b	:		Protec.textascii[j++]= 0x65;		break; //0x65		
							case	0x47	:		Protec.textascii[j++]= 0x4e;		break;
							case	0x48	:		Protec.textascii[j++]= 0x6e;		break;		
							case	0x58	:		Protec.textascii[j++]= 0x52;		break;
							case	0x59	:		Protec.textascii[j++]= 0x72;		break;									
							case	0x60	:		Protec.textascii[j++]= 0x53;		break;
							case	0x61	:		Protec.textascii[j++]= 0x73;		break;	
							case	0x64	:		Protec.textascii[j++]= 0x54;		break;
							case	0x65	:		Protec.textascii[j++]= 0x74;		break;			
							case	0x6e	:		Protec.textascii[j++]= 0x55;		break;
							case	0x6f	:		Protec.textascii[j++]= 0x75;		break;		
							case	0x7d	:		Protec.textascii[j++]= 0x5a;		break;
							case	0x7e	:		Protec.textascii[j++]= 0x7a;		break;		
																																								
							default	:	Protec.textascii[j++]=Protec.text[i];	break;
						}					
				}	
		}
}


void ProtecDebug(void)//Ausgabe struct sMsg Protec if(PROTECTRACE)
{
#ifdef PROTECTRACE
	int i;

	CommTxString(COM1, "\n<receive:\n  "); for(i=0;i<BufferCnt;i++)CommTxChar(COM1, BufferBMZ[i]);//SH221025	
	CommTxString(COM1, "\n  SET / RESET:"); CommTxChar(COM1, Protec.set);		
	CommTxString(COM1, "\n  EVENT      :"); CommTxString(COM1, Protec.event);	
	CommTxString(COM1, "\n  PANEL      :"); CommTxString(COM1, Protec.panel);		
	CommTxString(COM1, "\n  LOOP       :"); CommTxString(COM1, Protec.loop);	
	CommTxString(COM1, "\n  ADRESS     :"); CommTxString(COM1, Protec.adress);
	CommTxString(COM1, "\n  ZONE       :"); CommTxString(COM1, Protec.zone);	
	CommTxString(COM1, "\n  TILDE 1    :"); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_01[i]);
	CommTxString(COM1, "\n  TILDE 2    :"); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_02[i]); 					
	CommTxString(COM1, "\n  TILDE 3    :"); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_03[i]); 	
	CommTxString(COM1, "\n  TILDE 4    :"); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_04[i]); 

	//CommTxString(COM1, "\nTILDE 5     "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_05[i]);
	//CommTxString(COM1, "\nTILDE 6     "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_06[i]);
	//CommTxString(COM1, "\nTILDE 7     "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_07[i]);
	//CommTxString(COM1, "\nTILDE 8     "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_08[i]);
	//CommTxString(COM1, "\nTILDE 9     "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_09[i]);
	//CommTxString(COM1, "\nTILDE 10    "); for (i=0;i<16;i++) CommTxChar(COM1, Protec.td_10[i]);

	CommTxString(COM1, "\n  Count B    :"); CommTxString(COM1, Protec.tchar);		
	CommTxString(COM1, "\n  TEXT       :");	for (i=0;i<Protec.Inttchar;i++) CommTxChar(COM1, Protec.textascii[i]); 
	CommTxString(COM1, "\n  CS         :"); CommTxString(COM1, Protec.csum);			
	CommTxString(COM1, "\n  Time ascii :"); CommTxString(COM1, Protec.timeascii); //UTC als ASCII-Zeichenkette
	//CommTxString(COM1, "\n  Time       :");	CommTxString(COM1, Protec.time);
	
	CommTxString(COM1, "\n  Gr         :"); CommTxString(COM1,ProtecMsg.szGruppe);
	CommTxString(COM1, "\n  Mel        :"); CommTxString(COM1,ProtecMsg.szMelder); 	
	CommTxString(COM1, "\n  Text1      :"); CommTxString(COM1,ProtecMsg.szText1); 	
	CommTxString(COM1, "\n  Text2      :"); CommTxString(COM1,ProtecMsg.szText2); 	
	//CommTxString(COM1, "\n");	
#endif
}


//Timer////////////////////////////////////////////////////////////////////////////////
void OnTimerUpdate(void)//Msg Update von BMZ anfordern
{
	int i;
	
	StoppTimer(m_Timer_Update);	//Timer 5sec nach Init aufgerufen. Spaeter alle 15min(?) in OnTimerBmz	
#ifdef PROTECTRACE
	CommTxString(COM1, "\n#OnTimerUpdate");
#endif
	//In SendBuffer
	for(i=0;i<6;i++)  
	{
		if(SendBuffer[i].used==P_FREE)
		{ 
			SendBuffer[i].used = P_TOSEND;
			memset(SendBuffer[i].datagr,0,24);//SH250528
			strcpy((char *)SendBuffer[i].datagr, "#E*");	
			return;		
		}	
	}		
	
}

void OnTimerAccept(void)
{
	int i;
	
	StoppTimer(m_Timer_Accept);			
#ifdef PROTECTRACE
	CommTxString(COM1, "\n#OnTimerAccept");
#endif
	//In SendBuffer
	for(i=0;i<6;i++)  
	{
		if(SendBuffer[i].used==P_FREE)
		{ 
			SendBuffer[i].used = P_TOSEND;
			memset(SendBuffer[i].datagr,0,24);//SH250528
			strcpy((char *)SendBuffer[i].datagr, "#W*");	
			return;		
		}	
	}	
	
}

void OnTimerSendTimeout(void)//SH230213 
{
	unsigned char i=0;
	
	//CommTxString(COM1, "\tTimeout(Poll) SendCommand");//
	StoppTimer(m_Timer_SendTimeout);//bei erneuten senden wieder gestartet
	
	if(LtgStoerungBMZ ) 
	{
		//CommTxString(COM1, " no repeat cause of no Connection to panel");//
		return;//aufheben - geht eh grad nix
	}
	

	for(i=0;i<6;i++)
		if(SendBuffer[i].used==P_ACTIV)//darauf noch kein ACK empfangen
		{
			if(SendBuffer[i].RepeatCount < MAXREPEAT-1 )
			{
				//nochmal snden
				SendBuffer[i].used=P_TOSEND;
				SendBuffer[i].RepeatCount++;
				SendFlag=0;//wieder frei -> nochmal senden
				//CommTxString(COM1,"->nochmal:");CommTxChar(COM1, i);CommTxChar(COM1, SendBuffer[i].RepeatCount);//
			}
			else//max Wiederholungen erreicht = geht nicht
			{
				//CommTxString(COM1, "->abort: 5x no answer");CommTxChar(COM1, i);//
				SendBuffer[i].used=P_FREE;//erfolgreich gesendet
				SendBuffer[i].RepeatCount=0;
				//memset(&SendBuffer[i],0,sizeof(tel_t));//falls nach neustart nochmal senden?
				SendFlag =0;
			}
			return;//nicht nach weiteren zu sendenden schauen
		}
		else SendFlag =0;//SH250325 wenn nicht auf Antwort warten worauf dann?
}

void OnTimerBMZ(void)				 // Timer jede Sekunde
{ 
	//static unsigned char ZyklUpdateAnfordern=0;
	
	BMZ_TimeTick++;
	if (TimeOutTick < 35)			 // Leitungsstoerung
		TimeOutTick++;

	if (TimeOutTick > 30)			 // Leitungsstoerung
	{
		LeitungsstoerungOn();
		LtgStoerungBMZ  = true;
	}		
	else
	{
		LeitungsstoerungOff();
		if(LtgStoerungBMZ )
		{	
			ReStartTimer(m_Timer_Update);//in 5sec Update von BMZ anfordern
			LtgStoerungBMZ  = false;
			ZentralenReset();
			ResetFbfLed();
		}				
	}
/* wenn mehrmals in Monat BMZ generiert Fehler! Protokollbeschr. S.10	
	//Meldungen von BMZ holen(update) alle 15min -> nur "verpasste" Msg werden erstellt - keine nicht aktuellen geloescht! TODO
	ZyklUpdateAnfordern++;
	if(ZyklUpdateAnfordern>(15*60) )
	{
		OnTimerUpdate();//Update Meldungen von BMZ anfordern
		ZyklUpdateAnfordern=0;
	}
*/	
}

void fnFirstStart(void)//SH240308 auf erstes Poll nicht antworten - alles loeschen
{

	SendFlag=0;
	StoppTimer(m_Timer_SendTimeout);

	Init_SendBuffer();  //Empfangsbuffer leeren
	ResetBuffer();//Sendebuffer leeren
}
//*******************************************************************************************************************************************************
//Funktionen Ausgabe an COM7 SH240320


#endif//ifdef BMZ_
