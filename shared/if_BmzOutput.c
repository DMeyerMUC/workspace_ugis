/******************************************************************************************
*                                                                     										*
*  FILE        :if_BmzOutput.c                                        										*
*  DATE        :20.03.2024                                            										*
*  DESCRIPTION :UBout als Output-Relais missbraucht(UeE in CZ) und BMZ-Protokoll an COM7	*
*  CPU TYPE    :Renesas RX63                                                      				*
*  Created		  :S.Henker                                              										*
*  Rev.        :1.0                                                   										*
*  Copyright 2024 SCHRANER GmbH                                       										*
*                                                                     										*
*  DATE        : 19.03.2024 SM4                                       										*
* 																																												*
* In CZ benoetigt UeE auch Daten der BMZ als BMZ-Protokoll oder ESPA(konfigurierbar).     *
* UeEs haben wohl Protocolle aller BMZ integriert und neuerdings auch ESPA                *
* Vorerst nur Protec und C-TEC. 																													*
* Des weiteren 2 Relais noetig(UeE ab und UeE pruefen): 																	*
* 				UBout missbraucht da keine Redundanz netig						      										*
* SH250325 Beruecksichtigung Raster auf FBF vs. Abschaltung ueber Menu der BMZ						*
* SH250604 evtl.Poll nur senden wenn auch BmzAnUa in Syscon konfiguriert,                 *
*          Keine Msg erstellen bei Abschaltung UeE sonst verschwinden bei Zuschaltung bei AL alle Msg inkl. AL!*
* SH250917 Wartungsmodus: nur Idle																												*
* SH261112 CTec getrennt: BMZ_CTec = UGIS-RM und BMZ_CTec_CZ = SMSR mit dieser Relaisstg.	*
* SH261120 Verriegelung Tasten(auch UGIS-RM, FBT, FBF) 																		*
* 				 separiert von Ansteuerung Relais und BMZ-Forward(SMSR)													*
* 																																												*
* 																																												*
* 																																												*
******************************************************************************************/

/* in Anpassung einzufuegen:
 * #include "if_BmzOutput.h"
 * jedes Empfangenes Datagramm senden: SendBmzAnUa(BufferBMZ,nachrichtLen);
 * anstatt FBFLed2Arr(LED_Akustik, tLED_ON); => MenuVsButton |= MenuBMZ_AK;// = Falls BMZ nicht unterscheidet ob FBF-Fkt über Menu der bMZ abgeschaltet oder vom FBF = Taste eingerastet
 *	hier in Datei mit #ifdef BMZ_...:
 *	 		InitBmzAnUa() Initialisierung COM7 mit gleichen Parametern wie BMZ
 *	 		OnTimerBmzAnUa() Ruhepolling senden nachbilden(alle 5sec ausreichend??): PollTick=0;
 *	 		Empfang Pollantwort überwachen: BmzAnUaTick=0;		ReStartTimer(m_Timer_BmzAnUa);
 *	=>Kommunikation ueber ESPA-Schnittstelle(COM7 -> LED65: blinkt=OK|ON=keine Antwort|OFF=nicht konfiguriert in SysconPro
 */

//Abzuklaehren: Sendet UE auch DAtagramme an BMZ? wie lang könnten die sein?
//Derzeit 5x Wiederholung DAtagramm von BMZ Datagrammen falls UE nicht/mit NAK antwortet; nur 1Datagramm
//Relais derzeit normal(nicht invers) angesteuert -> invers nötig??
//Derzeit Ansteuerung der UBout nur am Master - Slaves nicht(->UGIS-System mit versch. BMZ  nicht moeglich)
//#define UBoutAsOutput
//									-> Modul heißt anders(Vertriebsartikel)
//									->in sm4.c 	setupCurrentMeasuring(); 									-> InitBmzAnUa();
//															checkOutputCurrentsAndResetIfNecessary(); -> ProcessBmzAnUa();
//									-> Konfigurierbar in Syscon: aus COM7: ESPA oder BMZ-Protokoll: if (deviceConfig->cExtDevice & 0x08)//ehem.Netaccessor
//Wenn auch für Webacc der "alles" auch an Dato -> hier einbauen(wie ueber Modem/Apache an Server? -> in jeder Anpassung einbauen wenn vollst. Datagramm(außer Poll/Ack...)

/*C-TEC-Kommunikation
 * SM4 sendet an BMZ alle 10sec "Verbindung halten" -> BMZ antwortet mit ACK
 * Msg werden an SM4 gesendet aber nicht bestaetigt.
 * SM4 sendet TAsten an BMZ bei Bedarf -> ACK von BMZ
 */


#include "init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hardware.h"
#include "if_BmzOutput.h"
#include "rtc.h"
#ifndef deviceFAT6
#include "measurements/output_current.h"// UBout als Relais missbraucht
#endif
#include "moduldata.h"//FBF-Tasten
#include "strings.h"
#include "utils.h"
#if defined(BMZ_CTec_CZ) || defined(BMZ_CTec)
	#include "BMZ_CTec.h"
#endif
#ifdef BMZ_Protec
	#include "BMZ_Protec.h"
#endif

//shared
#include "flashprog.h"
#include "timer.h"
#include "utils.h"
#include "meldungen.h"
#include "syscon.h"

//Tasten vs. Menu BMZ -> Bits in MenuVsButtonFbf in if_BmzOutput.h SH250325
//#define ButtonFBF_AK 	0x01 //-> if_BmzOutput.c
//#define MenuBMZ_AK 		0x02 //-> BMZ_... .c
//#define ButtonFBF_UE 	0x04 //-> if_BmzOutput.c
//#define MenuBMZ_UE 		0x08 //-> BMZ_... .c
//#define ButtonFBF_BFS	0x10 //-> if_BmzOutput.c
//#define MenuBMZ_BFS		0x20 //-> BMZ_... .c
//uint8_t MenuVsButton=0;	//Verriegelung bzw. FBF-Tasten vs. Menu BMZ


#ifndef UBoutAsOutput//SH261120 wenn UGIS-RM/FAT/FBF... (nicht SMSR) leere Funktionen fuer Anpassung
void SendBmzAnUa(uint8_t *BufferBMZ, uint8_t BufferCnt)//aufgerufen wenn vollstaendiges Datagramm empfangen
{
	//BMZ-Forward = empfangenes Senden an COM7 wenn Konfiguriert(aber nur SMSR)
	nop();
}
#endif


#if defined(BMZ_Protec) || defined(BMZ_CTec_CZ) || defined(BMZ_CTec)//SH261120 alle BMZ die Verriegelung der Tasten nicht selber koennen

uint8_t MenuVsButton=0;	//Verriegelung bzw. FBF-Tasten vs. Menu BMZ -> in ProcessXXX nachbilden!!
static uint8_t MenuVsButton_old=0;

void ProcessVerriegelungFBF(void)//wenn Zentrale es nicht kann: FBF höhere Prio als Menu-BMZ: wenn von FBF abgeschaltet = gerastet= nicht von BMZ zuschalten
{
	//Wenn Zentrale Verriegelung der Tasten/Menu-Befhle nicht kann: In Anpassung bei Empfang FBF-LED/Msg nicht LED schalten sondern nurBit setzen/loeschen: MenuVsButton |= MenuBMZ_xxx;(...&=~...)
	//Funktionsaufruf in ProcessBMZ() der jeweiligen Anpassung
	//SH261120 Verriegelung Tasten separiert bisher mit in ProcessBmzAnUa() nun separieren: bei UGIS-RM/FBT/FBF...(evtl auch andere zukuenftige Zentralen die Verriegelung nicht koennen?!)
	/*TODO: Wenn z.B. Akustik aus Menu abgeschaltet kann über FBF zugeschaltet werden.
	 * ->wenn change = MenuBMZ_xxx gekommen ohne dass Taste gedrueckt = Befehl nur aus Menu BMZ ->
	*/
	//static uint8_t MenuVsButton_old=0;
	uint8_t i=0;
	uint8_t change=0;//Aenderung

	//LEDs FBF erst schalten wenn Taste-FBF==aus UND Menu-BMZ==aus bzw. Wenn Taste noch gedrueckt aber Menu eingeschaltet-> wieder Abschaltung senden SH250325
	if(MenuVsButton_old != MenuVsButton)
	{
		//CommTxString(COM1, "\t3.MenuVsButton oben old:");CommTxChar(COM1, MenuVsButton_old);//
		change = MenuVsButton_old ^MenuVsButton;
		//CommTxString(COM1, " change:");CommTxChar(COM1, change);//
		//MenuBMZ_xxx direkt in Anpassung gesetzt
		if(change & MenuBMZ_AK)
		{
											//LED schalten wenn Menu_BMZ (oder Taste ausgefuehrt=wo anders)
											if((MenuVsButton&MenuBMZ_AK)==0)		//Msg von BMZ gegangen
											{
												if(MenuVsButton&ButtonFBF_AK)//Verriegelung: Msg gegangen aber Taste getrueckt
												{
													//CommTxString(COM1, " SendSounder nochmal weil Taste");//
	#ifdef BMZ_Protec
													SendSounder(SOFF);
													SendSilence();
	#elif defined(BMZ_CTec_CZ) || defined(BMZ_CTec)
													CTec_SendFBF(CTec_AkAb);//Befehl Tastendruck Akustik ab an BMZ gesendet
	#else
												diese BMZ gibts noch nicht: Befehl einbauen dass Tastendruck an BMZ gesendet
	#endif
												}
												else FBFLed2Arr(LED_Akustik, tLED_OFF);//spricht nix dagegen
											}
											else//Msg von BMZ gekommen(egal wer verantwortlich)
												FBFLed2Arr(LED_Akustik, tLED_ON);
											MenuVsButton_old ^= MenuBMZ_AK;//Bit in _old drehen -> wie in MenuVsButton = abgearbeitet
		}

		if(change &MenuBMZ_UE)
		{
											if((MenuVsButton&MenuBMZ_UE)==0)		//Msg von BMZ gegangen
											{
												if(MenuVsButton&ButtonFBF_UE)//Verriegelung:Taste noch gedrueckt
												{
#ifdef BMZ_Protec
														//CommTxString(COM1, " SendUE nochmal");//
														//SendUeE(SOFF);//SH230302 raus
														SendRTfire(SOFF);//SH230302 version z
#elif defined(BMZ_CTec_CZ) || defined(BMZ_CTec)
														//Befehl UE an BMZ gibts nicht bei CTec kann nicht senden
#else
														ERROR: diese BMZ gibts noch nicht: Befehl einbauen dass Tastendruck an BMZ gesendet
#endif
												}
												else FBFLed2Arr(LED_UE_Ab, tLED_OFF);//spricht nix dagegen
											}
											else//Msg von BMZ gekommen
												FBFLed2Arr(LED_UE_Ab, tLED_ON);
											MenuVsButton_old ^= MenuBMZ_UE;//Bit in _old drehen
		}

		if(change &MenuBMZ_BFS)
		{
											if((MenuVsButton&MenuBMZ_BFS)==0)				//Msg von BMZ gegangen
											{
												if(MenuVsButton&ButtonFBF_BFS)//Taste noch gedrueckt
												{
#ifdef BMZ_Protec
													SendBrandfall(SOFF);
#elif defined(BMZ_CTec_CZ) || defined(BMZ_CTec)
													CTec_SendFBF(CTec_BfsAb);//Befehl Tastendruck BrandfallAb an BMZ gesendet
#else
													Error: diese BMZ gibts noch nicht: Befehl einbauen dass Tastendruck an BMZ gesendet
#endif
												}
												else FBFLed2Arr(LED_Brandfall, tLED_OFF);//spricht nix dagegen
											}
											else FBFLed2Arr(LED_Brandfall, tLED_ON);//Msg von BMZ gekommen
											MenuVsButton_old ^= MenuBMZ_BFS;//Bit in _old drehen -> wie in MenuVsButton = abgearbeitet
		}

#ifndef UBoutAsOutput//kein SMSR(FBT, FBF = ohne Relais bzw. als UGIS-RM)		nie ProcessBmzAnUa()
		if(change &ButtonFBF_BFS)		MenuVsButton_old ^= ButtonFBF_BFS;//Taste geaendert: Bit in _old drehen -> wie in MenuVsButton = abgearbeitet
		if(change &ButtonFBF_AK)		MenuVsButton_old ^= ButtonFBF_AK;
		if(change &ButtonFBF_UE)		MenuVsButton_old ^= ButtonFBF_UE;
#endif
		//CommTxString(COM1, " End:");CommTxChar(COM1, MenuVsButton_old); CommTxString(COM1, " Soll:");CommTxChar(COM1, MenuVsButton);//
	}//if(MenuVsButton_old != MenuVsButton)

	//Tasten aus array "abhören" um MenuVsButton zu aktualisieren (nur mithören falls auch an BMZ uebertragen werden soll)
	for (i=0; i<10; i++)
	{
		if (ArrFBFData[i].FBFOutProcess & BMZ_Local)
		{
			//CommTxString(COM1, "\t\t1.Taste mopsen oben:");CommTxChar(COM1,ArrFBFData[i].FBFOutElement );//
			//CommTxString(COM1, " old:");CommTxChar(COM1, MenuVsButton_old); //
			//UeE ab/an
			if(ArrFBFData[i].FBFOutElement == Taste_UE_Ab)
			{
				if(ArrFBFData[i].FBFOutState==T_DOWN)//UeE ab
					MenuVsButton |= ButtonFBF_UE;
				else//UeE an
					MenuVsButton &= ~ButtonFBF_UE;
			}//UEab

			//UeE pruefen: nur LED schalten wenn Relais geschaltet wird: unten

			//SH250325 auch andere Tasten als Status -> wenn Zuschaltung von MenuBMZ aber Taste gerastet: nochmal Abschaltung schicken
			//BFS ab
			if(ArrFBFData[i].FBFOutElement == Taste_Brandfall)
			{
				if(ArrFBFData[i].FBFOutState==T_DOWN)
					MenuVsButton |= ButtonFBF_BFS;
				else
					MenuVsButton &= ~ButtonFBF_BFS;
			}

			//Akustik ab
			if(ArrFBFData[i].FBFOutElement == Taste_Akustik)
			{
				if(ArrFBFData[i].FBFOutState==T_DOWN)//UeE ab
					MenuVsButton |= ButtonFBF_AK;
				else
					MenuVsButton &= ~ButtonFBF_AK;
			}
			//BMZr, Summer irrelevant
			//CommTxString(COM1, " new:");CommTxChar(COM1, MenuVsButton);
		}//if ArrFBFData[i].FBFOutProcess
	}//for
}
#endif

//BUout als Relais Modul aktiv nur bei SMSR
//#if defined(BMZ_Protec) || defined(BMZ_CTec_CZ)//SH261112 nur CZ
#ifdef UBoutAsOutput//SH261120 ab hier SMSR mit Relais und Ausgabe an COM2 moeglich


//globale Variablen
static uint8_t BmzAnUaError = false;// BMZ aus ESPA-Schittstelle
static uint8_t m_Timer_BmzAnUa=0;//Ueberwachung Schnittstelle Timer 5sec
static uint8_t BmzAnUaTick=0;//Counter LtgStoerung
static uint8_t PollTick=0; //Counter Poll
static uint8_t SendBuffer[200];//Sicherung falls keine Antwort/NAK von UE
static uint8_t SendBufferCnt=0;//Couter SendBuffer
static uint8_t SendCount=0;//Counter Sendeversuche falls keine Antwort/NAK von UE
//struct MELDUNG BmzMsg;

#if defined(BMZ_CTec_CZ)
	static uint8_t cSequenz=0;//Msg-Sequenz
	uint8_t CTecBuffer[85];// CTecBufferCnt=0;//SendBuffer
	static uint8_t DataLen=0;
	//static uint8_t WaitForAck=false;//keine Endlosschleife bei C-TEC: senden und empfang alle 10sec "ACK"
	static bool EnqToSend=false;//Flag
#endif

//Prototypen
static void OnTimerBmzAnUa(void);// Send Poll an UA alle 5sec, Ueberwachen
static void ResetSendBuffer(void);
static void SetBmzOutStoerung();//
static void ClearBmzOutStoerung();//
#if defined(BMZ_CTec_CZ)
	uint16_t CtecCsRechnen(uint8_t  Buffer[]);
	void CTecDatumZeit(char* CTecTime);
#endif

void InitBmzAnUa(void)
{

	if (sysconpro_config.ExternesProtokollForwardBMZ())//in Syscon aktiviert
	{
		m_Timer_BmzAnUa = SetTimer(1000, OnTimerBmzAnUa);	// Ruhekommunikation SM4->UA mit Protec-rotokoll
		ReStartTimer(m_Timer_BmzAnUa);										//laeuft immer
#ifdef BMZ_Protec
		InitCom(COM7,br19200,paNone,db8,sb1);  						// Schnittstelle initialisieren wie BMZ!
#elif defined(BMZ_CTec_CZ)
		InitCom(COM7,br57600,paNone,db8,sb1);
		EnqToSend=false;//Flag ENQ senden alle 2sec
#else
		diese BMZ gibts noch nicht: Init wie BMZ-Schnittstelle
#endif
		setOutput1(OFF);// Relais ÜE test
		setOutput2(OFF);// Relais ÜE ab
		MenuVsButton =0;//Taste FBF SH250325

//CommTxString(COM1, "\t\tInit BmzAnUa**********");//
	}
}

void ProcessBmzAnUa(void)//ESPA-Schnittstelle überwachen auf Pollantwort, Tasten/LEDs steuern
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;
	uint8_t c=0;
	uint8_t i=0;
	//static uint8_t MenuVsButton_old=0;
	uint8_t change=0;//Aenderung

#if defined(BMZ_CTec_CZ)
		static char RecBuffer[254], RecCounter=0;//max. DAtagrammlaenege C-TEC(eigentlich nur laenge von VerbindungHalten)
		static uint8_t record=false;
		typedef union{
			uint16_t iWert;
			uint8_t StrWert[2];
		} IntOrStr;
		IntOrStr cs;
		IntOrStr len;
		static uint16_t recLen;
		char stemp[20];
		//struct MELDUNG BmzMsg;
		//BMZ sendet am Anfang ",PT:020,HS:ENQ,"-> ACK antworten; dann alle 10sec ACK senden-> BMZ muss mit ACK antworten
#endif

		//SH261120 Arr wird nur oben immer abgehört: hier MenuVsButton&ButtonFBF_xxx auswerten
		//LEDs FBF erst schalten wenn Taste-FBF==aus UND Menu-BMZ==aus bzw. Wenn Taste noch gedrueckt aber Menu eingeschaltet-> wieder Abschaltung senden SH250325
		if(MenuVsButton_old != MenuVsButton)
		{
			//CommTxString(COM1, "\t2.MenuVsButton unten old:");CommTxChar(COM1, MenuVsButton_old);//
			change = MenuVsButton_old ^MenuVsButton;
			//CommTxString(COM1, " change:");CommTxChar(COM1, change);//
			if(change & ButtonFBF_AK)	MenuVsButton_old ^= ButtonFBF_AK;//abgearbeitet(nix schalten. an BMZ gesendet. Nur Verriegelung(oben)
			if(change & ButtonFBF_BFS)MenuVsButton_old ^= ButtonFBF_BFS;//abgearbeitet(nix schalten. an BMZ gesendet. Nur Verriegelung(oben)
			if(change & ButtonFBF_UE)//Taste UEab sich geaendert: Relais schalten
			{
												if(MenuVsButton&ButtonFBF_UE)//Taste gedrueckt
												{
													if( !getOutput1() ) //auch nicht Taste gedrueckt und nicht Msg empfanegn dass aus SH250325
													{
														setOutput2(OFF);//UE-ansteurrung
														setOutput1(ON);//Relais ÜE pruefen wenn bisher aus und nicht abgeschaltet
														FBFLed2Arr(LED_UE_Ab, tLED_ON);
														//CommTxString(COM1, "\tRelais1 UE test");//
													}
												}
												else//Taste losgelassen
												{
													//CommTxString(COM1, "los aus Arr Relais2 UE test up");//
													if(getOutput1())//SH250731 is_Output1/2 ersetzt da unzuverlaessig
													{
														setOutput1(OFF);
														FBFLed2Arr(LED_UE_Ab, tLED_OFF);
														//CommTxString(COM1, "Relais1 UE ruhe");//
													}
													//else CommTxString(COM1, " ERR2");//
												}
												MenuVsButton_old ^= ButtonFBF_UE;//Bit in _old drehen -> wie in MenuVsButton = abgearbeitet
			}
			//CommTxString(COM1, " End:");CommTxChar(COM1, MenuVsButton_old); CommTxString(COM1, " Soll:");CommTxChar(COM1, MenuVsButton);//
		}//if(MenuVsButton_old != MenuVsButton)

		//SH261120 Taste UEpruefen geht nur ueber nochmal Arr abhoeren weil nicht in MenuVsButton
		for (i=0; i<10; i++)
		{
			if (ArrFBFData[i].FBFOutProcess & BMZ_Local)
				if(ArrFBFData[i].FBFOutElement == Taste_UE_Pruefen)
				{
					//CommTxString(COM1, "\tTaste UEpruef mopsen unten:");CommTxChar(COM1,ArrFBFData[i].FBFOutState+0x30); //
					if(ArrFBFData[i].FBFOutState==T_DOWN)//UeE pruefen gedrueckt
					{
						if( !getOutput1() && !getOutput2()) //auch nicht Taste gedrueckt und nicht Msg empfanegn dass aus SH250325
						{
							setOutput2(ON);//Relais ÜE pruefen wenn bisher aus und nicht abgeschaltet
							FBFLed2Arr(LED_UE_Ausg, tLED_ON);
							//CommTxString(COM1, "\tRelais1 UE test");//
						}
						//else CommTxString(COM1, " ERR1");//
					}
					else//T_UP=UeE pruefen losgelassen
					{
						//CommTxString(COM1, "los aus Arr Relais2 UE test up");//
						if(getOutput2())//SH250731 is_Output1/2 ersetzt da unzuverlaessig
						{
							setOutput2(OFF);
							FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
							//CommTxString(COM1, "Relais1 UE ruhe");//
						}
						//else CommTxString(COM1, " ERR2");//
					}
					//FBFOutProcess koennte als abgearbeitet aber passiert in Anpassung BMZ wenn Tasten abgeholt
				}//UeE pruefen
		}//for

	//COM7 Zeichen abholen = Kommunikation zu BMZ nachbilden
	if(sysconpro_config.ExternesProtokollForwardBMZ())//Forward konfiguriert?
	{
		if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_7_handle, &c, 1))
		{
#ifdef BMZ_Protec//Polantwort empfangen(Bmz sendet Poll alle 1sec)
			switch(c)
			{
				case '!':	// ACK/Pollantwort
									BmzAnUaTick=0;
									PollTick=0;
									ResetSendBuffer();
									BmzAnUaTick=0;//ReStartTimer(m_Timer_BmzAnUa);
									//CommTxString(COM1, "\t Pollantwort/ACK COM7");//
									break;
				case '?':	//NAK
									//CommTxString(COM1, "\trec NAK## COM7");//CommTxChar(COM1, c);
									//OnTimerSendTimeout();//SH230213 gibts NAK von BMZ??
									break;
				case '#':	//Datagrammanfang... moeglich?
									//CommTxString(COM1, "\trec von COM7:#");
									break;
				case '*':	//Datagrammende... moeglich?
									//CommTxString(COM1, "*\tDatagrammende von COM7 ->ACK");
									CommTxChar(COM7, '!');//ACK senden
									break;
				default:
									//CommTxChar(COM1, c);// ...Datagramm von UA
									break;
			}
	#elif defined(BMZ_CTec_CZ)

			//laufende Aufzeichnung
			if (true == record)
			{
				RecBuffer[RecCounter++] = c;

				// len rechnen
				if(RecCounter == 5)
				{
					len.StrWert[0]=RecBuffer[2];
					len.StrWert[1]=RecBuffer[3];
					recLen = (len.StrWert[0]<<8 | len.StrWert[1]) + 8;
					//CommTxString(COM1, "Len2=");CommTxShort(COM1, recLen);//
				}
				//Datagamm.len = voll:
				if (RecCounter == recLen)// ohne (0x04 == c)) - koennte auch chk oder Seq sein
				{
					//Fehler Datagrammende
					if(RecBuffer[RecCounter-1]!=0x04)
					{
						//CommTxString(COM1, "\tCOM7 ERROR kein Datagrammende");//for(char i=RecCounter-5;i<RecCounter;i++)CommTxChar(COM1, RecBuffer[i]);//
						//Init Empfangsbuffer
						record=false;
						RecCounter=0;
						memset(RecBuffer,0,sizeof(RecBuffer));
						//BmzAnUaTick=0;
						return;
					}
					//Auswerten(teilweise Antworten):
					//CommTxString(COM1, "\tCOM7 Auswerten:");//CommTxArr(COM1,(uint8_t*)RecBuffer,RecCounter);//

					//ACK (auf ENQ?)
					if(strstr(&RecBuffer[3], ",PT:020,HS:ACK,"))
					{
						//CommTxString(COM1, "\tCOM7 ACK empfangen(nix antworten)");//
					}
						//ENQ (gibts nicht - muss ich snden)
					else if(strstr(&RecBuffer[5], "PT:020,HS:ENQ,")) //bei ersten start)
					{
						//CommTxString(COM1, "\tENQ empfangen - muss ich senden nix antworten");//
					}
					//empfang "CT:400" alle 10sec oder andere Msg von UA
					else  //andere Msg von UeE? -> ACK antworten
					{
						if(strstr(&RecBuffer[5], "PT:010,CT:400"))//"<1><1><\0><1E>PD:SM 4,PN:001,,PT:010,CT:400,<CS><4>"
						{
							//RestartTimer siehe unten
							BmzAnUaTick=0;
							//CommTxString(COM1, "\tCOM7 CT:400 empfangen(alle 10sec?)->ACK");//
						}
						else
						{
							//CommTxString(COM1, " Unbekanntes Datagramm von UA->ACK");//
							//Antwort von UA auch bei Wartungsmodus. ÜE->BMZ:
							CommTxArr(COM0, (uint8_t*)RecBuffer,	(uint16_t)(RecBuffer[3]+8) );  //an BMZ weiterleiten(COM0)
							//mit Sequenznummer von BMZ!!
						}

						//ACK an UA:
						cSequenz=RecBuffer[4];							//ACK auf letztes Datagramm(dieses CT:400)
						//"<1><1><0>LAPD:Panel 1,PN:001,TM:01/08/13 11:56:00,PT:020,HS:ACK," +CS +<4> "L"=Len "PD...<4>"
						memset(CTecBuffer,0,60);
						CTecBuffer[0]=1;	CTecBuffer[1]=1;	//Datagrammstart, ASCII
						CTecBuffer[2]=0;	CTecBuffer[3]=0;	//Len 0x41="A"
						CTecBuffer[4]=cSequenz;							//Seq
						strcpy(&(char)CTecBuffer[5],  "PD:Schraner,PN:001,TM:\0");//PanelDescription, PanelNumber,
						CTecDatumZeit(stemp);//akt Zeit->stemp
						strcat(&(char)CTecBuffer[6], stemp);//akt. Zeit
						strcat(&(char)CTecBuffer[6],",PT:020,HS:ACK," );//PacketType, HandshakeField
						DataLen=strlen(&(char)CTecBuffer[5]);
						CTecBuffer[3]=DataLen;
						//CommTxString(COM1, "\tDataLen=");CommTxChar(COM1, DataLen);//"5"=0x35=53
						cs.iWert = CtecCsRechnen((uint8_t*)CTecBuffer);		//checksum "01 01 ... HS:ACK,"
						CTecBuffer[DataLen+5]=cs.StrWert[0];						//CS1
						CTecBuffer[DataLen+6]=cs.StrWert[1];						//CS2
						CTecBuffer[DataLen+7]=0x04;										//Datagrammende

						//senden: len = DataLen +Start+CS+"04" = DataLen+8
						//SendBmzAnUa(CTecBuffer, DataLen+8); //SH250917 raus weil aucvh in Wartungsmodus
						//SH250917 nicht "SendBmzAnUa(CTecBuffer, DataLen+8);" weil auch in Wartungsmodus!!
						for(i=0;i<(DataLen+8);i++)CommTxChar(COM7, CTecBuffer[i]);//Komplettes Datagramm direkt an UA
						ReStartTimer(m_Timer_BmzAnUa);//next Poll erst in 5sec
						ResetSendBuffer();

						cSequenz++;
					}

					//LtgStoerung Neustart
					BmzAnUaTick=0;//bin angepollt worden
					PollTick=0;

					//Init Empfangsbuffer
					record=false;
					RecCounter=0;
					memset(RecBuffer,0,sizeof(RecBuffer));
					ReStartTimer(m_Timer_BmzAnUa);

				}

				//Fehler:
				if(RecCounter==3)
					if(RecBuffer[0]!=0x01 || RecBuffer[1]!=0x01 || RecBuffer[2]!=0x00)//geht immer mit "0x01 0x01 0x00..." los
				{
					//CommTxString(COM1, "\tCOM7 ERROR falscher Anfang");//###
					//Init Empfangsbuffer
					record=false;
					RecCounter=0;
					memset(RecBuffer,0,sizeof(RecBuffer));
					ReStartTimer(m_Timer_BmzAnUa);
					return;
				}
	/*			if(RecCounter>5 && RecBuffer[RecCounter-3]==0x01 && RecBuffer[RecCounter-2]==0x01 && RecBuffer[RecCounter-1]==0x00)//weiterer Neuanfang gefunden
				{
					CommTxString(COM1, "\tERROR Neuanfang:");for(char i=0;i<RecCounter;i++)CommTxChar(COM1, RecBuffer[i]);//
					//Init Empfangsbuffer
					record=false;
					RecCounter=0;
					memset(RecBuffer,0,sizeof(RecBuffer));
					ReStartTimer(m_Timer_BmzAnUa);
					//RecBuffer[0]=0x01;
					//RecBuffer[1]=0x01;
					//RecBuffer[2]=0x00;
					//RecCounter=3;
					//record=true;
					return;
				}
				*/

				if(RecCounter>254)//Überlauf
				{
					//CommTxString(COM1, "\tCOM7 ERROR Bufferueberlauf");//als debug!
					//Init Empfangsbuffer
					record=false;
					RecCounter=0;
					memset(RecBuffer,0,sizeof(RecBuffer));
					ReStartTimer(m_Timer_BmzAnUa);
					return;
				}
			}//record

			//Anfang suchen
			else if(0x01==c )//&& RecCounter==0)//Datagrammanfang: 0x01 0x01 0x00 'L'<LaufendeNummer> "PD:Panel 1..."
			{
				RecBuffer[RecCounter] = c;//RecBuffer[0]
				RecCounter=1;
				record = true;
			}
			//CommTxChar(COM1, '\t');CommTxChar(COM1, c);//
			//else: keine Aufzeichnung und noch kein Datagrammstart erkannt
#else
			diese BMZ gibts noch nicht: Empfang von UA nachbilden wie BMZ
			Bei Pollantwort: BmzAnUaTick=0;
#endif
		}//SCI_SUCCESS

//wenn nix empfangen: Poll senden wie BMZ
#if defined(BMZ_CTec_CZ)
		//SH250604 auch nur wenn syscon&BMZUA
		else if(EnqToSend && record==false)//wenn grad kein Zeichen Empfangen, nicht im Timer senden
		{
			EnqToSend=false;//erst in 2sec wieder
			//ENQ senden alle 2sec
			//CommTxString(COM1, "\tENQ senden");//
			memset(CTecBuffer,0,60);
			CTecBuffer[0]=1;	CTecBuffer[1]=1;	//Datagrammstart, ASCII
			CTecBuffer[2]=0;	CTecBuffer[3]=0;	//Len 0x4C="L"
			CTecBuffer[4]=cSequenz;							//Seq
			//strcpy(&(char)CTecBuffer[5],"PD:Panel 1,PN:001,TM:03/04/24 08:56:48,PT:020,HS:ENQ,AE:000,001,001,PR:3.20," );//76Zeichen
			strcpy(&(char)CTecBuffer[5],  "PD:Schraner,PN:001,TM:\0");//PanelDescription, PanelNumber,
			CTecDatumZeit(stemp);								//aktuelle Zeit in stemp
			strcat(&(char)CTecBuffer[6], stemp);
			strcat(&(char)CTecBuffer[6],",PT:020,HS:ENQ,AE:000,001,001,PR:3.22," );//PacketType, HandshakeField, ActionEnables, ProtocolRevision
			DataLen=strlen(&(char)CTecBuffer[5]);
			CTecBuffer[3]=DataLen;
			cs.iWert = CtecCsRechnen((uint8_t*)CTecBuffer);		//checksum "01 01 ... HS:ACK,"
			CTecBuffer[DataLen+5]=cs.StrWert[0];						//CS1
			CTecBuffer[DataLen+6]=cs.StrWert[1];						//CS2
			CTecBuffer[DataLen+7]=0x04;										//Datagrammende
			cSequenz++;
			PollTick=0;

			//unabhaengig senden von Msg da kein ACK erwartet:
			//CommTxString(COM1, "\tCOM7 Send ENQ:");CommTxArr(COM1,CTecBuffer,  DataLen+8);//
			CommTxArr(COM7,CTecBuffer,  DataLen+8);//Komplettes Datagramm an UA auch im Wartungsmodus
			//Ruhekommunikation auch bei Wartungsmodus
		}
#endif
	}//SH250604 if syscon&BmzAnUA
}


void SetBmzOutStoerung()
{
	struct MELDUNG ActMsg;
	//CommTxString(COM1, "\t+++ERROR Schnittstelle+++");//
	SetLed(LED_DIAG_ESPA_GE,tLED_ON);
	InitMsg(&ActMsg);
	ActMsg.cModus = SET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,"000000SBMUA");
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
	strcpy(ActMsg.szText2, get_s_schnittstelle_bmz_uee_21());
	MsgAdd(ActMsg, sSrcDevice);
	SetByte(&RelErrStatus, RelErrESPA, ON);		// Error BIT fuer ESPA Stoerung setzen
	BmzAnUaError = true;

	//CommTxString(COM1, "\tText2:");CommTxString(COM1, ActMsg.szText2);//
	//CommTxString(COM1, "\tget_s:");CommTxString(COM1, get_s_schnittstelle_bmz_uee_21());//
}

void ClearBmzOutStoerung()
{
	struct MELDUNG ActMsg;
	//CommTxString(COM1, "\t+++Schnittstelle OK+++");//
	SetLed(LED_DIAG_ESPA_GE,tBLINK);
	InitMsg(&ActMsg);
	ActMsg.cModus = RESET_FATSTOERUNG;
	strcpy(ActMsg.szGruppe,"000000SBMUA");
	strcpy(ActMsg.szMelder,(char *)s_melder_000);
	strcpy(ActMsg.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
	strcpy(ActMsg.szText2, get_s_schnittstelle_bmz_uee_21());
  MsgDelete(ActMsg, sSrcDevice);
	SetByte(&RelErrStatus, RelErrESPA, OFF);		// Error BIT fuer ESPA Stoerung setzen
	BmzAnUaError = false;
}

void OnTimerBmzAnUa(void)//Send Poll an UA jede sec, Ueberwachen
{
	ReStartTimer(m_Timer_BmzAnUa);
	PollTick++;//immer weiter zaehlen
	//Send Poll an UA alle 5sec
	//CommTxString(COM1, "\tOnTimerBmzAnUa:");//CommTxChar(COM1, BmzAnUaTick);CommTxChar(COM1, SendBufferCnt);//
	//bei Wartungsmodus: nur Poll an ÜE und Antwort überwachen

//erst mal schauen ob nochwas zu senden
	if(SendCount>5)//max 5x wiederholt
		ResetSendBuffer();

	if(SendBufferCnt && (PollTick) && (PollTick%5==0) )//alle 5sec Wiederholung bis ACK
	{
		//CommTxString(COM1, " (\t altes senden)");//
		SendBmzAnUa(SendBuffer, SendBufferCnt);//wird in Wartungsmodus dort abgebrochen
		SendCount++;
		PollTick=0;//reicht fuer diesmal
	}
//Polling je nach BMZ
#ifdef BMZ_Protec
	else if( (PollTick) && (PollTick%5==0) )//alle 5sec
	{
		//auch Wartungsmodus
		CommTxString(COM7, "#*");//schlecht: hier senden im Timer! (nur 2Zeichen)
		PollTick=0;
	}
#elif defined(BMZ_CTec_CZ)//eigentlich alle 2sec!
		//BMZ sendet alle 2sec "ENQ" -> wird weitergeleitet an UA -> keine Antwort erforderlich(evtl. Tasten etc.)
		//Gegenstelle sollte alle <10sec "CT400" senden -> ACK antworten
		//jede Msg ist mit ACK zu bestätigen
	else if( (PollTick) && (PollTick%2==0) )//alle 2sec
	{
		//wird in ProcessBmzAnUa() gedirekt gesendet - auch Wartungsmodus!###
		EnqToSend=true;//nicht im Timer senden: next ProcessBmz()
	}
#else
		BMZ nicht unterstuetzt: Ruhepolling senden nicht ueber SendBmzAnUa()
		->direkt hier oder direkt in ProcessBmzAnUa() dass auch im Wartungsmodus
#endif

	//Ueberwachen KOmmunikation zu UE(Pollantworten)
	if(BmzAnUaTick<50)BmzAnUaTick++;
		if( (BmzAnUaTick>30) && (BmzAnUaError==false) )//nach 30Sec
		SetBmzOutStoerung();
	else if( (BmzAnUaTick<30) && (BmzAnUaError==true) )
		ClearBmzOutStoerung();


}

void SendBmzAnUa(uint8_t *Buffer, uint8_t BufferCnt)//aufgerufen wenn vollstaendiges Datagramm empfangen und in Syscon aktiviert
{
	uint8_t i=0;

	if(!sysconpro_config.ExternesProtokollForwardBMZ()) return;//nicht konfiguriert

	if(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus) //SH250917
	{
		//Bei Wartungsmodus nur Ruhekommunikation - keine Meldungen an UE
		//Protec Ruhekommunikation: Poll direkt im Timer gesendet
		//Bei CTec:  "ENQ" immer direkt in Timer->ProcessBmzAnUa(); UA muesste immer "CT:400" senden -> SM4 muss mit ACK bestaetigen: direkt bei Empfang
		ResetSendBuffer();//als ob gesendet
		return;
	}

	//senden
	//CommTxString(COM1, "\tsend BmzAnUa:");for(i=0;i<BufferCnt;i++)CommTxChar(COM1, Buffer[i]);//
	for(i=0;i<BufferCnt;i++)CommTxChar(COM7, Buffer[i]);//Komplettes Datagramm an UA
	ReStartTimer(m_Timer_BmzAnUa);//next Poll erst in 5sec

	//Sichern falls NAK/keine Antwort(derzeit nur 1String)
	if(SendCount==0)//noch warten auf ACK von letzten
	{
		for(i=0;i<BufferCnt;i++) SendBuffer[i] = Buffer[i];
		SendBufferCnt=BufferCnt;
	}
	//Kein Refresh Msg(Msg werden nur gesendet wenn von BMZ - nie wiederholt
#if defined(BMZ_CTec_CZ)
	cSequenz=Buffer[4];//synchron mit BMZ - falls von BMZ
	ResetSendBuffer();//C-TEC gibt kein ACK auf Msg
#endif
}

void ResetSendBuffer(void)
{
	SendCount=0;
	SendBufferCnt=0;
	memset(SendBuffer, 0, SendBufferCnt);
}


//Spezielle Zusatzfunktionen
#ifdef BMZ_Protec
	//keine Zusatzfunktionen
#elif defined(BMZ_CTec_CZ)
	uint16_t CtecCsRechnen(uint8_t  Buffer[])
	{
		uint16_t sum=0;
		//uint8_t len=Buffer[4];
		//CommTxString(COM1, "\t  CSrechnen:"); //
		for(uint8_t i=0;i<Buffer[3]+5;i++)
		{
			//CommTxChar(COM1, Buffer[i]);//
			sum += Buffer[i];
		}
		return sum;
	}

	void CTecDatumZeit(char* CTecTime)//DatumZeit wandeln in CTec-Format
	{
		uint8_t i=0;
		memset(CTecTime,0,18);//init
		ReadTimeRTC();											// -> akuell in szRtcTime[]
		strncpy(CTecTime,szRtcTime, 20);//"10.09.2018 13:35:00" =19Zeichen
		//char CTecTime[25];              "03/04/24 08:56.48"   =17Teichen, '.'-> '/:'
		//CommTxString(COM1, "\t Aktuelle szRtcTime:");CommTxString(COM1, szRtcTime);//

		//CommTxString(COM1, "\t Aktuelle CTecTime :...");//
		for(i=0;i<17;i++)//nicht 20 sonst i+3=23!!
		{
			if(CTecTime[i] == '.' || CTecTime[i] == ':')
				CTecTime[i]='/';
			if(i==6||i==7)//"20..." aus Jahreszahl raus
				CTecTime[i]=CTecTime[i+2];
			if(i>7)
			{
				if(CTecTime[i+3] =='.') CTecTime[i]=':';//...16:30.54
				else	CTecTime[i]=CTecTime[i+3];
				//CommTxChar(COM1, CTecTime[i]);//
			}
		}
		CTecTime[i]=0;//Stringende [17]
		//CommTxString(COM1, "\t Aktuelle CTecTime :");CommTxChar(COM1, i);CommTxString(COM1, CTecTime);//
	}
#else
		BMZ nicht unterstuetzt: Zusatzfunktionen(CS rechnen...)
#endif



#endif //Modul aktiv ur bei implementierten Anpassungen: Protec, C-Tec fuer CZ
