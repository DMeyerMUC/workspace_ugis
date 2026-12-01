/************************************************************************************
*
*  FILE        :BMZ_C-TEC.c
*  DATE        :22.03.2024
*  DESCRIPTION :Avalon / C-TEC ZFP
*  CPU TYPE    :RX63
*  Created		 :Adel Nassar
*  Rev.        :1.0
*  Copyright 2024 SCHRANER GmbH
*  SH250411 Ver."b" umgebaut, MenuVsButton statt SetLed(), Tasten aus Arr senden und wiederholen wenn kein ACK,
*           ACK abwarten bevor neues senden, nicht senden wenn Empfang; Wenn Taste noch gedrueckt aber Zuschalt von BMZ: wieder abschalten
*  SH25052
*  SH250530 "Bmz/Loop/Adr" statt Zone/GerNummer und Punkt statt Trennstrich
*  SH250605 Bei ET=1(Device in Ruhe) alle Stoerungen loeschen und Update anfordern
*  SH260330 Vers. "c" nun nur mit SuperGroups
*  MS260506 Zentralenreset ohne Abschaltungen. Gruppenabschaltungen und -einschaltungen
*  SH261028 Anzeige"neuer Standard" Text immer nur in Zeile2-3
*  SH261120 ProcessVerriegelungFBF() separiert hinzu
*************************************************************************************/
//Netzstoerung geht nicht mehr weg wenn wieder da.

//nicht offiziell! mit Supergroups!
#include "init.h"
#if defined(BMZ_CTec) || defined(BMZ_CTec_CZ)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "BMZ_CTec.h"
#include "if_BmzOutput.h"//SH240320 Empfangenes Datagramm senden
//device_hw
#include "hardware.h"

//shared
#include "flashprog.h"
#include "rtc.h"
#include "fbf.h"
#include "timer.h"
#include "utils.h"
#include "moduldata.h"
#include "meldungen.h"
//#include "control.h" //#define ALARM, BMZF, TBF... frueher BMZ_Profisys.h bzw. control.h bzw. bmz.h
#include "syscon.h"
#include "timeUTC.h"
#include "strings.h"
#include "display.h"
#include "anzeige.h"
#include "frontend.h"
#include "UGISbus.h"
#include "BMZ_CTec.h"
//defines
#define BUFFERSIZE 256//
#define MAXREPEAT 5 //Wiederholungen Befehl senden

typedef union{
	uint16_t iWert;
	uint8_t StrWert[2];
} IntOrStr;

/*ist das gleiche:
typedef union{
	uint16_t iWert;
	uint8_t StrWert[2];
} DataLen;
*/
typedef struct      //603Byte
	{
		char 	ctPanelName[21];		// PD: Panel Description(Name)
		char 	ctPanelNumer[4];		// PN: Panel Number
		char	ctDatumZeitStr[18];	// TM: Datum&Zeit der Zentrale
		char 	ctPacketTyp[4];			// PT: Type of Packet
		char 	ctLoop[4];					// LP: Loop
		char 	ctDevNumber[4]; 		// DN: Device Nummer
		char 	ctSubAdd[4];				// SA: SubAdress
		char 	ctGerTyp[5];				// DT: Gerät Typ
		char 	ctZoneNummer[4]; 		// ZN: Zone Nummer
		char 	ctGroupNummer[4];  	// GP: Group Nummer
		char 	ctGroupDescription[20];//GD: "Akustik        " bei Steuergruppe
		char	ctZoneDescription[20]; 		// ZN: Zone Description(Name)
		char	ctDeviceDescription[25]; 			// DD: device Description(Gerät Name)
		char 	ctSensorTyp[4]; 		// ST: Sensor Type
		char 	ctAnalogV[5]; 			// AV: Analog Value
		char 	ctEventTyp[4];			// ET: Event Typ
		char 	ctFaultCode[4];			// FC: Fault Code
		char 	ctHandshakeField[4];// HS: Handshake Field
		char  ctProtocolVersion[5];//PR: Protocol Version "3.20"
		char 	cttilde;
		char 	cts_time[21];
		char	cttimeascii[20];
		IntOrStr cs;
		char messageChecksum[2];
	} AnalyseCtec;

typedef enum
{
	SCOFF = 0,
	SCON  = 1,
	SCAKT = 2
} CTZus_t;
typedef enum
{
	P_FREE	= 0,
	P_TOSEND= 1,
	P_ACTIV	= 2
}SendState_t;
typedef enum//SH240301 Platz im Sendebuffer SendBuffer[]
{
	P_SILENCE	= 0,
	P_RTOFF		= 1,
	P_RTTEST	= 2,
	P_SOUNDER	= 3,
	P_BFS			= 4
}Send_t;

typedef struct
{
	uint8_t bytes[61];//max 57 Bytes bei SendAck
	uint8_t count;//Bytes dieser Befehl
	enum
	{
		Idx_free = 0,
		ToSend = 1,
		WaitForAck = 2
	}state;
	uint8_t RepeatCount;
}SendCommands_t;


//Variablen
SendCommands_t SendCommands[8];
uint8_t sendTimeTick=0;//laeuft wenn gesendet und warten auf ACK

// ****Timer**** \\*/
com_t COM_BMZ=COM0;
uint8_t m_Timer_Sekunde=0;
uint8_t TimeTickLetungsstoerung=0; //global bei jedem empfangenem ENQ=0
uint8_t BufferBMZ[BUFFERSIZE]; 	                //Empfangsbuffer	(war 512)
uint8_t BufferCnt=0;						//Counter Empfangsbuffer[]
uint8_t messageSequence;				//Sequenz-Nummer
uint8_t AufzeichnungBMZ=false;                  //Aufzeichnung Datagramm von BMZ aktiv/inaktiv
uint16_t nachrichtLen;
uint8_t SendPresence=false;//alle 5sec=true -> Send PresenceCommand in ProcessBMZ()
struct MELDUNG CTecMsg;
AnalyseCtec CTec;							    //Datagrammanalyse strukturvon Protec siehe header
uint8_t UpdateRequest;

//Prototypen
static void OnTimerSekunde(void);//alle 1sec
static void SendAck(void);
void CTec_SendFBF(uint16_t CT2CTec);//in if_BmzOutput benoetigt
static void SendUpdateRequest(void);
static void SendPrecenceCommand(void);
static void CommandToSend(char* buffer, uint8_t count);
static uint8_t PT_Auswerten(uint8_t *nachricht);//PT(PacketType)auswerten, Msg weiterleiten(?), Antwort an BMZ
static void NachrichtErkennen(uint8_t *Message);//Msg-Teile -> CTec-Struktur
static uint8_t FbfTasten2CTec(void);//Taste aus array -> CTec_SendFBF(...)
static void BMZ2FAT(void);
static void BMZgetText(void);//Text1+2+3 hinzu
static void CTecTime(uint8_t TimeFromMsg);//Zeit aus Msg oder aus ENQ=aktuelle Zeit
void ResetBuffer();
uint16_t csrechnen(char Buffer[], uint8_t Cnt);
//static int8_t Systemmeldung(void); direkt bei Auswertung ET
extern void ProcessVerriegelungFBF(void);//Alle BMZ die Verriegelung der FBF-Tasten nicht selber koennen

#pragma section DeviceInfo	                  //
const unsigned char devProt[4] ="PRO ";	      // 0..3   Kennung Geraete Information
const unsigned char devFab[5]  ="CTEC ";	    // 4..8   ID Hersteller
const unsigned char devBMZ[5]  ="CAST ";	    // 9..13  ID Zentrale ID Zentrale: Tyco RBus
const unsigned char devVer[1]  ="c";			    // 14		  ID Interface Version (alte Gen = "l")
//const unsigned char devVer[1]  ="z";			    // SH250917 test Supergroup
const uint8_t LicenceBmzBit 	= 2;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

//-----------------------------------------------------------------------------------------------------
/**************InitBMZInfo*************************
 * diese Funktion initialisiert die Inormationen
 * vo der Zentrale auf dem SM4
**************************************************/
void InitBMZInfo(void)
{
	char szTemp[4];
	if(sysconpro_config.BMZSchnittstelleAktiv())
		strcpy(szBMZTyp,"C-TEC CAST ZFP    ");
	else
	{
		strcpy(szBMZTyp,"C-TEC UGIS-Adr:");
		itoa( deviceConfig->cUGISAdr,szTemp,10);         // SH220627
		strcat(szBMZTyp,szTemp);                        // und Adresse SH230301
	}
}

/****************InitBMZ***************************
 * Initialisierung-Routine der CTec-Zentrale
**************************************************/
void InitBMZ(void)
{
	// Werte initialisieren
	messageSequence = 0x01;						        // Anfangwert von NachrichtenSequence
	BufferCnt=0;										// Buffer ZählerWert
	UpdateRequest = true;										//bei ersten Poll und nach LtgStoerung GeneralStatus senden
	nachrichtLen=0;//6;     								// erste Länge der Nachricht
	FBFAktiv = 1;
	InitCom(COM_BMZ,br57600,paNone,db8,sb1);  			// Schnittstelle initialisieren
	InitMsg(&CTecMsg);									// initialisieren CTecMsg
	InitBMZInfo();
	ResetBuffer();										// initialisiert Buffer
	m_Timer_Sekunde=SetTimer(1000, OnTimerSekunde);//SH250411 nur ein Timer
	TimeTickLetungsstoerung=0;
	SendPresence=false;
	sendTimeTick=0;
}
//-----------------------------------------------------------------------------------------------------
////////////////////*****Timer*****////////////////////

void OnTimerSekunde(void)//alle 1sec
{
	uint8_t i=0;
	static uint8_t CTec_LeitungsStoerung=0;
	static uint16_t SecTimeTick=0;//laeuft immer -> ueberlauf -> andere vielfaches von 255!
	//static uint8_t TimeTickLetungsstoerung=0; -> global bei jedem empfangenem ENQ=0
	SecTimeTick++;

	//Leitungsstoerung BMZ:
	if(TimeTickLetungsstoerung<90)TimeTickLetungsstoerung++;//kein ueberlauf
	if( (TimeTickLetungsstoerung>80) && (!CTec_LeitungsStoerung) )//nur einmal setzen
  {
		//CommTxString(COM1, "\tLeitungsstoerungON");//
  	CTec_LeitungsStoerung=true;
    LeitungsstoerungOn();
  }
	else if( (TimeTickLetungsstoerung<15) && (CTec_LeitungsStoerung) )//einmal ruecksetzen
  {
    //CommTxString(COM1, "\tLeitungsstoerungOFF");//
    LeitungsstoerungOff();
    CTec_LeitungsStoerung =false;
    ResetBuffer();
    UpdateRequest = true;//nochmal GeneralStatus senden
  }

	//OnTimerSendPresence
	if((SecTimeTick % 5)==0)//alle 5sec
		SendPresence = true;//VerbindungHalten
	if((SecTimeTick % 600)==0)//alle 10min
		UpdateRequest = true;//Alle Meldungen anfordern = Update

	//Timeout auf ACK warten
	if(CTec_LeitungsStoerung)return; //nix senden, Timeout Commands nicht hochzaehlen
	if(sendTimeTick) sendTimeTick++;
	if(sendTimeTick>3)//nach 2sec sollte ACK da sein -> nochmal senden
		for(i=0;i<8;i++)
			if(SendCommands[i].state == WaitForAck)//noch auf ACK warten
			{
				if(SendCommands[i].RepeatCount <= MAXREPEAT)
				{
					//CommTxString(COM1, "\tTimeout ACK:");CommTxChar(COM1, i+0x30);//
					SendCommands[i].state = ToSend;
					if(i==0)
					{
						//CommTxString(COM1, " PresenceCommand hat nicht geklappt");//
						for(char j=1;j<8;j++)
							if(SendCommands[j].RepeatCount>0)//wurde schon mal gesendet(erfolglos)
							{
								SendCommands[j].RepeatCount=1;//zurueck auf los
								//CommTxString(COM1, " Cmd repeat:");CommTxChar(COM1, j+0x30);//
							}
					}
				}
				else//Max ueberschritten: Abbruch
				{
					//CommTxString(COM1, "\tERROR Abbruch Senden Command:");CommTxChar(COM1, i+0x30);//
					memset(&SendCommands[i],0,sizeof(SendCommands_t));
					SendCommands[i].state = Idx_free;//unnoetig weil 0=Idx_free
					sendTimeTick=0;//Stop
				}
			}



}

void ProcessBMZ(void)//SCI aufzeichnen
{
	unsigned char c;
	uint8_t i=0;
	IntOrStr len;
	// AufzeichnungBMZ=0; global
	ProcessVerriegelungFBF();//SH261120

	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))//COM_BMZ
	{
		//TimeOutTick=0;//keine LtgStoerung
		//laufende Aufzeichnung
		if (true == AufzeichnungBMZ)
		{
			BufferBMZ[BufferCnt++] = c;
			if(BufferCnt == 5)   // Ob die 5. Bit erreicht wurde=>rechnen die Länge
			{
				len.StrWert[0]=BufferBMZ[2];
				len.StrWert[1]=BufferBMZ[3];
				nachrichtLen = (len.StrWert[0]<<8 | len.StrWert[1]) + 8;
			}
			//Datagrammende erkannt: "...PR:3.20, 0x12 <CS> 0x04"
			if (BufferCnt == nachrichtLen)// ohne (0x04 == c)) - koennte auch chk oder Seq sein
			{
				if(BufferBMZ[BufferCnt-1]!=0x04)
				{
					//CommTxString(COM1, "\tERROR kein Datagrammende:...");for(char i=BufferCnt-5;i<BufferCnt;i++)CommTxChar(COM1, BufferBMZ[i]);//
					ResetBuffer();
					return;
				}
				NachrichtErkennen(BufferBMZ);//Msg-teile erkennen
				if(PT_Auswerten(BufferBMZ))//PT erkennen, Antwort zu senden
					BMZ2FAT();//weiter auswerten, Msg erstellen...
				ResetBuffer();
			}

			//Fehler:
			if(BufferCnt==3)
				if(BufferBMZ[0]!=0x01 || BufferBMZ[1]!=0x01 || BufferBMZ[2]!=0x00)//geht immer mit "0x01 0x01 0x00..." los
			{
				//CommTxString(COM1, "\tERROR falscher Anfang");//
				ResetBuffer();
				return;
			}
/*			if(BufferCnt>5 && BufferBMZ[BufferCnt-3]==0x01 && BufferBMZ[BufferCnt-2]==0x01 && BufferBMZ[BufferCnt-1]==0x00)//weiterer Neuanfang gefunden
			{
				//CommTxString(COM1, "\tERROR Neuanfang:");for(char i=0;i<BufferCnt;i++)CommTxChar(COM1, BufferBMZ[i]);//
				ResetBuffer();
				//BufferBMZ[0]=0x01;
				//BufferBMZ[1]=0x01;
				//BufferBMZ[2]=0x00;
				//BufferCnt=3;
				//AufzeichnungBMZ=true;
				return;
			}
			*/
			if(BufferCnt>254)//Überlauf
			{
				//CommTxString(COM1, "\tERROR Bufferueberlauf");//
				ResetBuffer();
				return;
			}
		}
		//Anfang suchen
		else if(0x01==c )//&& BufferCnt==0)//Datagrammanfang: 0x01 0x01 0x00 'L'<LaufendeNummer> "PD:Panel 1..."
		{
			BufferBMZ[BufferCnt] = c;//BufferBMZ[0]
			BufferCnt++;
			AufzeichnungBMZ = true;
		}
		//else: keine Aufzeichnung und noch kein Datagrammstart erkannt
	}

	//Senden?
	if(AufzeichnungBMZ==false)
	{
		FbfTasten2CTec();//Check FBF-Tasten -> SendCommands[]
		if(SendPresence==true) SendPrecenceCommand();//-> SendCommands

		//Check: noch warten auf ACK: nix neues
		for(i=0;i<8;i++)
			if(SendCommands[i].state==WaitForAck)
			{
				//CommTxString(COM1,"\t...warten auf ACK:");//
				return;//nix weiter pruefen/senden
			}
		//Check: etwas zu senden
		for(i=0;i<8;i++)
		{
			if(SendCommands[i].state==ToSend)
			{
				//CommTxString(COM1,"\tSendCommand.bytes:");//
				for(uint8_t j=0;j<(SendCommands[i].count);j++)
				{
					//CommTxChar(COM1, SendCommands[i].bytes[j]);//
					CommTxChar(COM_BMZ, SendCommands[i].bytes[j]);
				}
				SendCommands[i].RepeatCount++;
				SendCommands[i].state=WaitForAck;
				sendTimeTick=1;//erste Wiederholung in >2sec
				return;//nur eins senden
			}
		}
	}
}// BMZProcess

void ResetBuffer(void)
{
	BufferCnt=0;										// Buffer Count initilsieren
	memset(BufferBMZ,0, sizeof(BufferBMZ));				// BufferBMZ-Werte zu 0 setzen SH250411
	memset(&CTec,0,sizeof(CTec) );//AnalyseCtec CTec SH250411
	AufzeichnungBMZ = false; 							// Aufzeichnung inaktiv
	nachrichtLen = 0;//6;								    // initialisieren der Länge der Nachricht
}

void SendAck(void)
{
	char Buffer2BMZ[60];
	memset(Buffer2BMZ,0, 60);//SH250411 Parameter2-3 waren verdreht
	//CommTxString(COM1, "\tSend Ack:");//
	//uint8_t acknoNachricht[49]="PD:SM4,PN:001,TM:13/05/24 13:45:20,PT:020,HS:ACK,";//49Zeichen
	Buffer2BMZ[0]   = 0x01;
	Buffer2BMZ[1]   = 0x01;
	Buffer2BMZ[2]   = 0x00;
	Buffer2BMZ[3]   = 0x31;
	Buffer2BMZ[4]   = messageSequence;// BufferBMZ[4]; SH250411
	//strcat(&Buffer2BMZ[5], "PD:SM4,PN:001,TM:13/05/24 13:45:20,PT:020,HS:ACK,");//Buffer2BMZ[5...53] =49Zeichen SH250411
	strcpy(&Buffer2BMZ[5], "PD:SM4,PN:001,TM:");//Buffer2BMZ[5...21] =49ZeichenSH250411

	//CTec.cttimeascii = 02.04.2025 15:43:44
	//CTec.ctDatumZeitStr = 02/04/25 15:43:44
	//strcat(&Buffer2BMZ[22], "13/05/24 13:45:20,");//[22...39] fixe Zeit
	strcat(&Buffer2BMZ[22], CTec.ctDatumZeitStr);//[22...38] Zeit aus letzten Datagr
	strcpy(&Buffer2BMZ[39], ",PT:020,HS:ACK,");//Buffer2BMZ[39...53]

	//senden
	//CommandToSend(Buffer2BMZ,57); => sofort senden ohne evtl wiederholen
	//CommTxString(COM1,"\tACK sofort Senden:");//
	//CS rechnen und anhaengen
	CTec.cs.iWert=csrechnen(Buffer2BMZ,57);
	Buffer2BMZ[57-3]=CTec.cs.StrWert[0];
	Buffer2BMZ[57-2]=CTec.cs.StrWert[1];
	Buffer2BMZ[57-1]=0x04;//EOT
	//senden:
	for(uint8_t i=0;i<57;i++)
	{
		//CommTxChar(COM1, Buffer2BMZ[i]);//
		CommTxChar(COM_BMZ, Buffer2BMZ[i]);
	}


}
/**************SendPrecenceCommand********************
 * das SM4 schickt jede 10 Sekunden nach
 * VerbindungAufbau eine verbindungHaltenNAchricht
**************************************************/
void SendPrecenceCommand(void)
{
	//PT010=ControlMessage, CT400=Presence command zu senden alle <10sec
	char BufferVH[40];
	memset(BufferVH, 0,40);
	//uint8_t haltenNachricht[30]="PD:SM 4,PN:001,,PT:010,CT:400,";

	if(UpdateRequest )//Nur einmalig nach RESET oder nach Leitungsstoerung behoben
	{
		//CommTxString(COM1, "\tSend: SendUpdateRequest");//
		SendUpdateRequest();
		UpdateRequest = false;
		SendPresence=false;//erst in 5sec wieder
		return;
	}
	//CommTxString(COM1, "\t\tSend: SendPrecenceCommand");//

	BufferVH[0] =0x01;
	BufferVH[1] =0x01;
	BufferVH[2] =0x00;
	BufferVH[3] =0x1E;
	BufferVH[4]=++messageSequence;
	strcat(&BufferVH[5], "PD:SM 4,PN:001,,PT:010,CT:400,");//[5...34]

	//CommandToSend(BufferVH, 38); SH250411 Senden als Prio direkt auf [0]
	//CS rechnen und anhaengen
	CTec.cs.iWert=csrechnen(BufferVH,38);
	BufferVH[38-3]=CTec.cs.StrWert[0];
	BufferVH[38-2]=CTec.cs.StrWert[1];
	BufferVH[38-1]=0x04;//EOT

	memcpy(SendCommands[0].bytes,BufferVH, 38);
	SendCommands[0].count=38;
	SendCommands[0].state=ToSend;
	SendCommands[0].RepeatCount=0;
	//CommTxString(COM1, "\t PresenceCommandToSend eingefuegt:");CommTxChar(COM1, 0x30);//

	SendPresence=false;//erst in 5sec wieder
}

void SendUpdateRequest(void)//nur einmalig nach Start: request General Status
{
	//PT10=Control message, CT500=Request Overall status
	//uint8_t befMessage[30]="PD:SM 4,PN:001,,PT:010,CT:500,";
	char BufferBef[38];
	memset(BufferBef,0,38);

	BufferBef[0] =0x01;//SOH
	BufferBef[1] =0x01;//ASCII
	BufferBef[2] =0x00;//len
	BufferBef[3] =0x1E;//len
	BufferBef[4]= ++messageSequence ;//
	strcat(&BufferBef[5], "PD:SM 4,PN:001,,PT:010,CT:500,");//[5...34]
	//CommTxString(COM1, "\tSend: GeneralStatus");//
	CommandToSend(BufferBef,38);
}

void CTec_SendFBF(uint16_t CT2CTec)
{
	//CT2CTec=XXY -> CT=0XX; GP=00Y außer BMZr: CT=XXY
	//uint8_t befMessage[37]="PD:SM 4,PN:001,,PT:010,CT:101,GP:002,";//5...41
	char BufferBef[50];
	memset(BufferBef,0,50);

	BufferBef[0] =0x01;//SOH
	BufferBef[1] =0x01;//ASCII
	BufferBef[2] =0x00;//len
	BufferBef[3] =0x25;//len erst mal fuer Akustik und BFS
	BufferBef[4]= ++messageSequence;// SH250411

	//for(uint8_t i=5;i<42;i++)BufferBef[i]=befMessage[i-5];
	strcpy(&BufferBef[5],"PD:SM 4,PN:001,,PT:010,");//BufferBef[5...27]
	//BufferBef[28...41]//Akustik und BFS

	switch(CT2CTec)
	{
		case 422://Akustik ab
						//strcat(&BufferBef[20],"CT:042,GP:002,");//normale Ou
						//strcat(&BufferBef[20],"CT:042,GP:642,");//SH250919 Test SuperGroup ==> OutputGroup130 aus und Hupen aktiviert
						strcat(&BufferBef[20],"CT:042,GP:641,");//SH250919 SuperGroup ==> OutputGroup129 aus und Hupen aktiviert
						//CommTxString(COM1, "\tSend: Akustik ab");//
						break;
		case 432://Akustik an
						//strcat(&BufferBef[20],"CT:043,GP:002,");
						//strcat(&BufferBef[20],"CT:043,GP:642,");//SH250919 Test SuperGroup ==> OutputGroup130 ein und Hupen wieder deaktiviert
						strcat(&BufferBef[20],"CT:043,GP:641,");//SH250919 SuperGroup ==> OutputGroup129 ein und Hupen wieder deaktiviert
						//CommTxString(COM1, "\tSend: Akustik an");//
						break;
		case 423://BFS ab
						//strcat(&BufferBef[20],"CT:042,GP:003,");//[28...41]
						strcat(&BufferBef[20],"CT:042,GP:642,");//SH250919 SuperGroup ==> OutputGroup131 aus und Hupen aktiviert
						//CommTxString(COM1, "\tSend: BFSab");//
						break;
		case 433://BFS an
						//strcat(&BufferBef[20],"CT:043,GP:003,");
						strcat(&BufferBef[20],"CT:043,GP:642,");//SH250919 SuperGroup ==> OutputGroup131 ein und Hupen wieder deaktiviert
						//CommTxString(COM1, "\tSend: BFSan");//
						break;
		//bei kuerzer: BufferBef[28...34] BMZr und nie genutzt
		case 102://BMZruecksetzen
						//CommTxString(COM1, "\tSend: BMZr");//
						strcat(&BufferBef[20],"CT:102,");
						break;
		default:
						printDbgLevelInt(DebugError, "CtErr1 SendFBF: unklarer Befehl",CT2CTec,3);
						//CommTxString(COM1, "\tERROR unklarer FBF-Befehl");//
						break;
	}
	//len definieren -> senden
	if(CT2CTec <400)//100, 101, 102 BufferBef[35...37]
	{
		BufferBef[3] =0x1E;//len kuerzer BMZr
		CommandToSend(BufferBef,38);
	}
	else//422, 432, 423, 433 BufferBef[42...44]
	{
		BufferBef[3] =0x25;//len fuer Akustik und BFS
		CommandToSend(BufferBef,45);
	}
}

void CommandToSend(char* buffer, uint8_t count)//Befehle senden(ausser ACK=sofort)
{
	uint8_t i=0;

	//CS hier rechnen SH250411
	//Max. Buffersize: 57 bei SendAck
	//CS rechnen und anhaengen
	CTec.cs.iWert=csrechnen(buffer,count);
	buffer[count-3]=CTec.cs.StrWert[0];
	buffer[count-2]=CTec.cs.StrWert[1];
	buffer[count-1]=0x04;//EOT

	//gibts schon?(noch zu senden)
	for(i=0;i<8;i++)
		if(0==memcmp(&SendCommands[i].bytes[5], &buffer[5],count-5-3)//gibts schon? (erste 5Bytes: Start: immer gleich und Seq: egal, letzten 3Byte:CS-EOT egal)
				&& SendCommands[i].state)//state:ToSend oder WaitForAck - eigentlich sinnlos da memset 0 wenn abgearbeitet.
		{
			//CommTxString(COM1, "\tERROR CommandToSend gibts schon");//
			return;
		}

	//einfuegen in freien zu senden
	for(i=1;i<8;i++)//Tasten etc [1...7]; [0]=Prio=PresenceCommand
		if(SendCommands[i].state==0)//freier Platz
		{
			//CommTxString(COM1, "\t CommandToSend eingefuegt:");CommTxChar(COM1, i+0x30);//
			memcpy(SendCommands[i].bytes,buffer,count);
			SendCommands[i].count=count;
			SendCommands[i].state=ToSend;
			SendCommands[i].RepeatCount=0;
			return;
		}
	if(i==8) printDbgLevel(DebugBmzIfWarning, "CTecErr2 CommandToSend: ", "Sendbuffer full");
	//if(i==8) CommTxString(COM1, "\tERROR SendBuffer full");//

}

uint16_t csrechnen(char Buffer[], uint8_t Cnt)
{
	uint16_t sum=0;
	for(uint8_t i=0;i<Cnt-3;i++)
	{
		sum += Buffer[i];
	}
	return sum;
}

uint8_t PT_Auswerten(uint8_t *nachricht)//PT(PacketType)auswerten, Msg weiterleiten(?), Antwort an BMZ
{
	uint8_t ReturnValue=false;//Msg weiter auszuwerten?
	uint8_t i=0;

	//SH250411 muss immer erkannt werden. PT_Auswerten ohnehin nur einmal aufgerufen
	messageSequence=nachricht[4];
	//CommTxString(COM1, "\t Seq:");CommTxChar(COM1, messageSequence);//

		uint16_t PT =atoibf(CTec.ctPacketTyp,10);
		switch (PT)										// type of Packet
		{

			case 0://0 Event Packet
			case 5://5 Fault Event
			case 10://10 Control Packets
			case 14://14 Loop Device State Packets
							SendAck();
							SendBmzAnUa(nachricht,nachrichtLen);    //SH240619 alles empfangene senden
							ReturnValue=true;//weiter auszuwerten
							break;

			//20 Handshaking alle 1sec
			case 20://20
							if(!strncmp(CTec.ctHandshakeField, "ACK",3))
							{
								//CommTxString(COM1, "\tACK - no Answer");//
								//gesendetes abhaken
								for(i=0;i<8;i++)
									if(SendCommands[i].state==WaitForAck)//hierzu bestaetigung
									{
										//CommTxString(COM1, "\tACK Command abgehakt:");CommTxChar(COM1, i);//
										memset(&SendCommands[i],0,sizeof(SendCommands_t));
										SendCommands[i].state = Idx_free;//unnoetig weil 0=Idx_free
										i=100;//Abbruch Schleife
									}
								if(i==8) printDbgLevel(DebugBmzIfWarning, "CtErr3 Receive ACK", " unconnectable");
								//if(i==8) CommTxString(COM1, "\tERROR ACK auf was???");//
							}
							else if(!strncmp(CTec.ctHandshakeField, "ENQ",3))
							{
								nop();
								//CommTxString(COM1, "\tENQ - no Answer");//
							}
							else
							{
								printDbgLevel(DebugError, "CtErr4 Unknown PT20-Handshake", CTec.ctHandshakeField);
								//CommTxString(COM1, "\tUnklarENQ/ACK:");CommTxString(COM1, CTec.ctHandshakeField);//
							}
							TimeTickLetungsstoerung=0;//ReStartTimer(m_CTec_LS_Timer);SH250411
							CTecTime(0);
							ReturnValue=false;//nix weiter auszuwerten
							break;
			//Default case
			default:
						//CommTxString(COM1, "\tERROR Default PT:");for(char i=0;i<BufferCnt; i++)CommTxChar(COM1, BufferBMZ[i]);//
						printDbgLevelInt(DebugError, "CtErr5 unknown PT ", PT,3);
						SendAck();
						SendBmzAnUa(nachricht,nachrichtLen);    //SH240619 alles empfangene senden
						ReturnValue=false;//nix weiter auszuwerten?!
			break;
	}//switch

	return ReturnValue;
}

void CTecTime(uint8_t TimeFromMsg)//Zeit in Timestamp von Msg oder Uhr SM4 stellen
{
	//Von BMZ: TM:03/04/24 08:56:48
	//fuer SM4:  "10.09.2018 13:35:00" an GetUxTimeFromStr()

	uint8_t i;
	long t=0;

	strncpy(CTec.cttimeascii,CTec.ctDatumZeitStr,6);
	CTec.cttimeascii[2]='.';
	CTec.cttimeascii[5]='.';
	CTec.cttimeascii[6]='2';
	CTec.cttimeascii[7]='0';
	for(i=8;i<20;i++)
	{
		CTec.cttimeascii[i] = CTec.ctDatumZeitStr[i-2];
	}
	CTec.cttimeascii[19]=0x00;
	//CommTxString(COM1,"\t CTecTime1:");CommTxString(COM1,(char *) CTec.cttimeascii);		//02.04.2025 15:43:44
	//CommTxString(COM1,"\t CTecTime2:");CommTxString(COM1,(char *) CTec.ctDatumZeitStr);	//02/04/25 15:43:44

	if(TimeFromMsg)
	{
		CTecMsg.TimeStamp = GetUxTimeFromStr(CTec.cttimeascii);//Msg in Pipeline
		printDbgLevel(DebugBmzIfInfo, "Timestamp Msg: ", CTec.cttimeascii);
		//CommTxString(COM1, "\t   Msg DatumZeit:");CommTxString(COM1, szBmzTime);//
	}
	else//Kam mit ENQ = aktuelle Zeit
	{
		t = GetUxTimeFromStr(CTec.cttimeascii);
		SetTimeFromBMZ(t);
		printDbgLevel(DebugBmzIfInfo, "Aktuelle BMZ-Zeit: ", CTec.cttimeascii);
	}
}

void NachrichtErkennen(uint8_t *Message)//Msg-Teile erkennen
{
	//Geht durch Datagramm... Auswertung 2Zeichen nach gefundenem",":
	//<1><1><\0>L§PD:Panel 1,PN:001,TM:31/03/25 14:17:18,PT:020,HS:ENQ,AE:015,001,001,PR:3.20,<18>j<4> -> PN:... TM:...PT:...
	//Ein DataField: "XY: ... ,"
	uint8_t i=0;//Zaehler in Message: Komma gefunden
	uint8_t j=0;//Zaehler in DataField
	uint8_t FieldLen=0;
	uint16_t FieldType=0;
	char *pCtStruct=0;//Pointer auf Feld in CTec.-Struktur

	//CommTxString(COM1, "\t\tNeue Nachricht:");for(char i=0;i<BufferCnt; i++)CommTxChar(COM1, BufferBMZ[i]);//

	memset(&CTec,0,sizeof(CTec));//Init Struktur

	//PanelDescription "PD direkt nach Seq(vorher kein Komma)
	i=4;//Message[4] = Zeichen vor "PD:" -> sonst Komma
	FieldType = (Message[i+1]<<8) + Message[i+2];//Details der Msg: PD:... TM:... PT:...
	//Message[i+3]=':'
	if(FieldType== 0x5044)// PD (Panel Description)
	{
		//CommTxString(COM1," PD");//
		FieldLen=20;//len of DataField
		pCtStruct=CTec.ctPanelName;//Ziel in struct CTec.

    for(j=0;j<FieldLen;j++)//oder strncpy und dann falls 'Komma drin'=0=ETX
    {
    	if(Message[i+4+j]!=',')//andere zeichen
         pCtStruct[j]=Message[i+4+j];
      else//KOmma gefunden: Abbruch = next DataField
      {
      	i=i+4+j;// Komma als Marker Start fuer next DataField
      	pCtStruct[j]=0x00;//>ETX
				FieldLen=0;//als Init fuer next DataField
			}
    }
	}

	//weitere FieldType erkennen:
	for(; i<BufferCnt; i++)								// weitere DataField
	{
		if(Message[i] == ',')//Ende von vorigem DataField: auch leere Felder:"...,GP:002,,,,,GD:Akus..."
		{
			FieldType = (Message[i+1]<<8) + Message[i+2];
			switch (FieldType)//siehe AppendixA S.17
      {
				// PD Panel Description case 0x5044: siehe oben
        // PN (Panel Number:001)
        case 0x504E:
               	//CommTxString(COM1," PN");
            		FieldLen=4;//len of DataField
            		pCtStruct=CTec.ctPanelNumer;//Ziel in struct CTec
            		break;
        // TM (Time/Date:28/06/24 08:52:27)
        case 0x544D:
               	//CommTxString(COM1," TM");
             		FieldLen=18;//len of DataField
             		pCtStruct=CTec.ctDatumZeitStr;//Ziel in struct CTec.
             		//Zeit wird ausgewertet bei Meldung erstellen oder bei ENQ: aktuelle Zeit = Uhr stellen
             		break;
        // PT (Packet Type: 020)
        case 0x5054:
                //CommTxString(COM1," PT");
             		FieldLen=4;//len of DataField
             		pCtStruct=CTec.ctPacketTyp;//Ziel in struct CTec.
             		break;
         //LP Loop:001
        case 0x4C50:
              	//CommTxString(COM1," LP");
              	FieldLen=4;//len of DataField
              	pCtStruct=CTec.ctLoop;//Ziel in struct CTec.
              	break;
        // LS LoopDeviceState siehe S.10 64Byte-Array of BitFields
        // DN DeviceNummer:006
        case 0x444E:
              	//CommTxString(COM1," DN");
              	FieldLen=4;//len of DataField
              	pCtStruct=CTec.ctDevNumber;//Ziel in struct CTec.
              	break;
        // SA Sub-Adress:000
        case 0x5341:// SA (Sub-Adress)
                //CommTxString(COM1," SA");
             		FieldLen=4;//len of DataField
             		pCtStruct=CTec.ctSubAdd;//Ziel in struct CTec.
             		break;
        // DT Gerät Typ:0160
        case 0x4454:
              	//CommTxString(COM1," DT");
              	FieldLen=5;//len of DataField
              	pCtStruct=CTec.ctGerTyp;//Ziel in struct CTec.
              	break;
        // DD DeviceDescription:"Loop 1 - Device   9    " = 23Zeichen
        case 0x4444:
                //CommTxString(COM1," DD");
             		FieldLen=25;//len of DataField
             		pCtStruct=CTec.ctDeviceDescription;//Ziel in struct CTec.
             		break;
        // ZN Zone Nummer:001 Auch mehrere!! lt.Protokollbeschr: "ZN:1-8;14;15;23;24-28"
        case 0x5A4E:
              	//CommTxString(COM1," ZN");
              	FieldLen=4;//len of DataField
              	pCtStruct=CTec.ctZoneNummer;//Ziel in struct CTec.
              	break;
        // ZD Zone Description:":Zone 1             " = 19Zeichen
        case 0x5A44:
                //CommTxString(COM1," ZD");
             		FieldLen=20;//len of DataField
             		pCtStruct=CTec.ctZoneDescription;//Ziel in struct CTec.
             		break;
        // ST SensorType:000
        case 0x5354:
                //CommTxString(COM1," ST");
             		FieldLen=4;//len of DataField
             		pCtStruct=CTec.ctSensorTyp;//Ziel in struct CTec.
             		break;
        // AV Analogue Value:2113
        case 0x4156:
              	//CommTxString(COM1," AV");
              	FieldLen=5;//len of DataField
              	pCtStruct=CTec.ctAnalogV;//Ziel in struct CTec.
              	break;
       	// ET Event Type:010 siehe S.11
        case 0x4554:
                //CommTxString(COM1," ET");
             		FieldLen=4;//len of DataField
             		pCtStruct=CTec.ctEventTyp;//Ziel in struct CTec.
             		break;
        // GP (Group Number:002)
        case 0x4750:
        				//CommTxString(COM1," GP");
               	FieldLen=4;//len of DataField
               	pCtStruct=CTec.ctGroupNummer;//Ziel in struct CTec.
               	break;
        // GD GroupDescription:"Akustik        " = 15Zeichen SH250411 kommt bei AB/Zuschaltung OutputGroups
        case 0x4744:
        				//CommTxString(COM1," GD");
               	FieldLen=16;//len of DataField
               	pCtStruct=CTec.ctGroupDescription;//Ziel in struct CTec.
               	break;
        // PR Version of Protocol: "PR:3.20," Am Ende von ENQ
        case 0x5052:
        				//CommTxString(COM1," PR");
               	FieldLen=5;//len of DataField
               	pCtStruct=CTec.ctProtocolVersion;//Ziel in struct CTec.
               	break;
        // (FC) Fault Code:
        case 0x4643:
        				//CommTxString(COM1," FC");
              	FieldLen=4;//len of DataField
              	pCtStruct=CTec.ctFaultCode;//Ziel in struct CTec.
              	break;
        // (HS) HandshakeField:ENQ
        case 0x4853:
        				//CommTxString(COM1," HS");
               	FieldLen=4;//len of DataField
               	pCtStruct=CTec.ctHandshakeField;//Ziel in struct CTec.
               	break;
        default:
        	//0x2C2C= ",," falls Felder leer
        	// CT ControlType siehe S.8
        	// UP UserPrompt
        	// PC PairingCode
        	// A1 Sensor1 Value
          // A2 Sensor2 Value
          // A3 Sensor3 Value
          // AE ActionEnables                 "AE:015,001,001" bei ENQ
          // OP OutputValue siehe S.17
          // BL OpticalBackgroundLevel
          // OL Estimated Optical Life remaining
          // DA DeviceAge (in 4weeks-units)
          // TN Tone/Message Number 0...15
          // WA Wiring Sequence from End-A
          // WB Wiring Sequence from End-B
          // CommTxString(COM1,"\t NachrichtErkennen() Unklar nach Komma:");CommTxShort(COM1, steuerBuffer);//
               break;
       } //switch

			if(pCtStruct)//FieldType erkannt
			{
				for(j=0;j<FieldLen;j++)//entsprechendes Feld in Strukt fuellen:
				{
					//",ET:<Text soll in Struct>"
					if(Message[i+4+j]!=',')//andere zeichen -> Feld
						 pCtStruct[j]=Message[i+4+j];
					else//Komma gefunden: Abbruch = next DataField
					{
						pCtStruct[j]=0x00;//ETX
						i=i+4+j-2;// Komma als Marker Start fuer next DataField-> zur Sicherheit 2vorher anfangen
						break;//Schleife abbrechen
					}
				}
			}//if FC
			//else: unerkanntesFieldType(siehe default) -> weiter zum naechsten Komma
			FieldLen=0;//als Init fuer next DataField
			pCtStruct=NULL;
		} //if comma
	} // for
}

void BMZ2FAT(void)//cModus,(bei SysMsg auch szGruppe...) füllen
{
	extern const uint8_t RED_STER[21];
	InitMsg(&CTecMsg);//leere Msg
	CTecMsg.cModus = NOTHING;
	uint16_t ET =atoibf(CTec.ctEventTyp,10);
	uint16_t GP = atoibf(CTec.ctGroupNummer,10);
	uint16_t FC =atoibf(CTec.ctFaultCode,10);

	/*
	//Ausgabe test
	CommTxString(COM1, "\t\tEvType:");CommTxArr(COM1, CTec.ctEventTyp,3);// "001
	CommTxString(COM1, "\tPanel:");CommTxArr(COM1, CTec.ctPanelNumer,3);// "001
	CommTxString(COM1, "\tLoop  :");CommTxArr(COM1, CTec.ctLoop,4);// "001"
	CommTxString(COM1, "\tDevice:");CommTxArr(COM1, CTec.ctDevNumber,4);// "008"
	CommTxString(COM1, "\tSubAdr:");CommTxArr(COM1, CTec.ctSubAdd,4);//immer "0000"
	CommTxString(COM1, "\tZone  :");CommTxArr(COM1, CTec.ctZoneNummer,4);// "001"
	 */
	if(sysconpro_config.GruppeAlsBMZRingAnstattZone())//Anzeige BMZ/Ring statt Gruppe SH250530
	{
		//szGruppe: 12stelig (11+'\0') <== CTec.ctPanelNumer[4] + CTec.ctLoop[4]
		strncpy(CTecMsg.szGruppe,"0000000",7);//[0...6]
		CTecMsg.szGruppe[6]='\0';
		//CTecMsg.szGruppe[7]=CTec.ctPanelNumer[3];//BMZ-Nr einstellig
		strncat(CTecMsg.szGruppe,&CTec.ctPanelNumer[1],2);//[6...7] <- 2stellig
		//if(sysconpro_config.PunktStattTrennstrich()) -> Zeichen zwischen Gr und Melder
		if(sysconpro_config.PunktStattTrennstrich()) 	CTecMsg.szGruppe[8]='.';	// "." als Trennzeichen Zwischen Zentralennummer und Gruppennnummer /250530
		else														 							CTecMsg.szGruppe[8]='/';	// "/" als Trennzeichen Zwischen Zentralennummer und Gruppennnummer
		CTecMsg.szGruppe[9]='\0';
		strncat(CTecMsg.szGruppe,&CTec.ctLoop[1],2);//[9...10] <- 2stellig
		CTecMsg.szGruppe[11]='\0';
		//Melder=Adresse
		strcpy (CTecMsg.szMelder, s_melder_000);//Melder vorbelegen
		//strncpy(CTecMsg.szMelder, CTec.ctSubAdd,4);
		if (memcmp("\0\0\0\0", CTec.ctDevNumber, 4)) 		// Wenn nix devnumber, dann auch nix reinkopieren
			strncpy(CTecMsg.szMelder, CTec.ctDevNumber,4);
	}
	else//Anzeige Zone als Guppe
	{
		//Gruppe=Zone
		strncpy(CTecMsg.szGruppe,"00000000",8);//[0...7]
		CTecMsg.szGruppe[8]='\0';
		strncat(CTecMsg.szGruppe,CTec.ctZoneNummer,4);//[8...11]
		//Melder=GerNummer
		strcpy (CTecMsg.szMelder, s_melder_000);//Melder vorbelegen
		//strncat(CTecMsg.szMelder,(char *) CTec.ctDevNumber,4);
		if (memcmp("\0\0\0\0", CTec.ctDevNumber, 4))		// Wenn nix devnumber, dann auch nix reinkopieren
			strncpy(CTecMsg.szMelder, CTec.ctDevNumber,4);
	}


	//CommTxString(COM1, "\tNeue Msg ET,GP,FC:");CommTxChar(COM1, ET);CommTxChar(COM1, GP);CommTxChar(COM1, FC);//
	//CommTxString(COM1, "\tGruppe:");CommTxArr(COM1, CTecMsg.szGruppe,12);//
	//CommTxString(COM1, "\tMelder:");CommTxArr(COM1, CTecMsg.szMelder,4);//
	//Datagrammausgabe siehe NachrichtErkennen() Z700

	//cModus festlegen, Gr/Mel ueberschreiben? -> MeldungSuchen()
	switch (ET)
	{
		case  1: 									//  "001" Device OK = Ruhe
						//Das eine Device nun in Ruhe. Bei Systemmeldungen(unten erstellte Gruppe)schwer wieder zu trennen
						//-> alle Stoerungen loeschen und Update anfordern. (->AL bleiben stehen, Stoerungen kommen gleich wieder)
						//-> eigentlich nur Systemstoerungen loeschen und Update anfordern
						//AlarmReset(cMyAdr);SH250603 nicht alle Msg loeschen
						StoerungReset(cMyAdr, bmzstoerReset);//SH250605
						CTecMsg.cModus  = RESET_MSGALL; //falls keine Stoerung war
						UpdateRequest=true;	//in 2sec kommen nochmal alle Msg SH250605
						//Gr/Mel schon drin; Text unten hinzu -> dann del
						break;
		case 10:									//	"010" Device hat einen Fehler
						CTecMsg.cModus  = SET_STOERUNG;
						switch (FC)
						{
						//Systemstoerung allgemein
							case 46:								// Zone fault
							case 49:								// PSU fault
							case 62://Date overdue
							case 80: //Loop configuration changed
							case 89: //Watchdog
							case 94: //AUX24V Fuse fault
							case 106: //Network device fault
							case 138: //Weekly test overdue
							case 201: //Event log full
							case 204: //Data checksum fault
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szGruppe,"000000SSYST");
											strcpy(CTecMsg.szText2,"Allgemein");
											break;
							case 128://Printer out of Paper
							case 129://Printer head fault
							case 130://Printer Paper sensor fault
							case 131://Printer head voltage low
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szGruppe,"000000SPRIN");
											strcpy(CTecMsg.szText2,"Printer");
											break;
							case  5:								// "5" Address Conflict
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szGruppe,"000000SADDR");
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2,"Adressconflict");
							break;
							case 26:								// "26" Open Circuit
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szGruppe,"000000SOFKL");
											strcpy(CTecMsg.szText2,"Open Circuit        ");
							break;
							case 27:								// "27" Short Circuit
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szGruppe, s_gruppe_stoerung_erde);
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2, get_s_erdschluss());
							break;
							case 59:								// "59"	PSU Mains Failed (Netz fählt aus)
											//CommTxString(COM1,"NetzTeil Fault!\n");
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szGruppe, s_gruppe_stoerung_netz);
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2, s_netz[currentLanguage]);
							break;
							case 71://Batterie nicht angeschlossen
							case 72://Battery low
							case 74://Charger fault
							case 76://Battery resistance hight
											//CommTxString(COM1,"Battery Fault!\n");
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szGruppe, s_gruppe_stoerung_batterie);
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2, s_batterie[currentLanguage]);
							break;
							case 73://Battery OK
											CTecMsg.cModus  = RESET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szGruppe, s_gruppe_stoerung_batterie);
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2, s_batterie[currentLanguage]);
											break;
							//Akustik Stoerung
							case 31:								//Open Circuit Sounder
							case 32:								//Sounder Failed
							case 33:								//Beacon failed
							case 34:								//Sounder&Beacon failed
							case 66:								//Panel Sounderopen circuit
							case 67:								//Panel sounder short circuit
							case 96:								//Panel Sounder overload
											//CommTxString(COM1," Stoerung Akustik");
											strcpy(CTecMsg.szGruppe, "000000SPSOC");
											CTecMsg.cModus  = SET_SYSTEMSTOERUNG;
								      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
								      strcpy(CTecMsg.szText2,"Panel Sounder O/C   ");
							break;
							case 68: 								//Panel Sounder OK
											//CommTxString(COM1," Stoerung Akustik OK");
											strcpy(CTecMsg.szGruppe, "000000SPSOC");
											CTecMsg.cModus  = RESET_SYSTEMSTOERUNG;
											strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
											strcpy(CTecMsg.szText2,"Panel Sounder O/C   ");
											break;
							//Melderstoerung
							case  2:								// "2" Device Missing
							case  4:								// "4" Device Type fault
							case  6:								// Addrtessconflict
							case 11:								// "11" Smoke Detector Contamination
							case 30:								// "30" Isolator Activated
											//CommTxString(COM1," Melderstoerung");
											CTecMsg.cModus  = SET_STOERUNG;
											strcpy(CTecMsg.szText2,"Melderstoerung  ");
							break;
							case 35:								//XP95 Head missing
							case 36:								//XP95 Beam Signal low
							case 37:								//XP95 Battery fault
							case 38:								//XP95 Detector fault
							case 40:								//XP95 Sensor failed
							case 43:								//XP95 General fault
							case 44:								//XP95 Beam signal high
							case 45:								//XP95 Contamination
											//CommTxString(COM1," XP95 Fault");
											CTecMsg.cModus  = SET_STOERUNG;
											strcpy(CTecMsg.szText2,"Melderstoerung XP95");
							break;
							default:printDbgLevelInt(DebugBmzIfWarning, "CtErr6 Unknown Fault FC:", FC,3);//CommTxString(COM1, " Unklare Stoerung!");//
							break;
						}//switch FC
						break;	//case "010"	DeFault

		case 15:					 				// 	"015" End of device information list
						break;
		case 20: 									// 	"020" VORALARM
						CTecMsg.cModus  = SET_VORALARM;
						//CommTxString(COM1,"VORALARM!\n");
						//MeldungSuchen();SH250411 raus siehe BMZgetText
						break;
		case 22:				 					// 	"022" Testalarm
						CTecMsg.cModus  = SET_REVISION;
						//CommTxString(COM1,"REVISION!\n");
						//MeldungSuchen();
						break;
		case 23:					 				//  "023" 1st Stage Alarm
						break;
		case 30:				 					// 	"030" Device disabled (isolated)
						//CommTxString(COM1,"Device disabled!\n");
						CTecMsg.cModus  = SET_ABSCHALTUNG;
						break;
		case 31:					 				// 	"031" Device endabled
						//CTecMsg.cModus  = REVISION;
						//CommTxString(COM1,"Device enabled!\n");
						CTecMsg.cModus  = RESET_ABSCHALTUNG;//SH250411
						//CTecMsg.cModus |= ADD;//bei Delete muss |=DEL oder gleich RESET_ABSCHALTUNG
						//MsgDelete(CTecMsg, sSrcBmz);
						break;
		case 40:					 				//  "040" Zone disabled (isolated)
						CTecMsg.cModus = SET_ABSCHALTUNG;
						break;
		case 41:					 				// 	"041" Zone enabled
						CTecMsg.cModus = RESET_ABSCHALTUNG;
						break;
		case 42: // "042" Output Group disabled
						//CommTxString(COM1, "\t Neuer Absch GP:");CommTxChar(COM1, GP);//
						if(GP == 641) // Akustik(Rämungsalarm)
						{
							//CommTxString(COM1,"\t Output Akustik");//
							CTecMsg.cModus  = SET_SYSTEMABSCHALTUNG;
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_akustik);
							strcpy(CTecMsg.szText2, s_akustik[currentLanguage]);
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
							MenuVsButton |= MenuBMZ_AK;//FBFLed2Arr(LED_Akustik, tLED_ON);//SH250411
						}
						else if(GP == 642) //
						{
							//CommTxString(COM1,"\t Output all");//
							CTecMsg.cModus  = SET_SYSTEMABSCHALTUNG;
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
							strcpy(CTecMsg.szText2,get_s_brandfallsteuerung());
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
							MenuVsButton |= MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfall, tLED_ON);//SH250411
						}
						/*else if(GP == 3) //
						{
							//CommTxString(COM1, "\t Outputgroup BFS-Gruppe?!");//
							CTecMsg.cModus  = SET_SYSTEMABSCHALTUNG;
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
							strcpy(CTecMsg.szText2,get_s_brandfallsteuerung());
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
							MenuVsButton |= MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfall, tLED_ON);//SH250411
						}*/
						else
						{
							//CommTxString(COM1, "\tERROR Unbekannte Outputgroup:");CommTxChar(COM1, GP);//
							printDbgLevelInt(DebugBmzIfWarning, "CtErr7 Disable Unknown OutputGroup: ", GP,3);
						}
						break;
		case 43: // "043" Output Group enabled
						//CommTxString(COM1, "\t Neuer Zusch GP:");CommTxChar(COM1, GP);//
						//GP = atoibf((char *)CTec.ctGroupNummer,10);schon oben
						if(GP == 641)
						{
							//CommTxString(COM1,"\t Output Akustik");//
							CTecMsg.cModus  = RESET_SYSTEMABSCHALTUNG;
							MenuVsButton &= ~MenuBMZ_AK;//FBFLed2Arr(LED_Akustik, tLED_OFF);//SH250411
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_akustik);
							strcpy(CTecMsg.szText2, s_akustik[currentLanguage]);
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
						}
						else if(GP == 642)
						{
							//CommTxString(COM1,"\t Output all");//
							CTecMsg.cModus  = RESET_SYSTEMABSCHALTUNG;
							MenuVsButton &= ~MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfal, tLED_OFF);//SH250411
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
							strcpy(CTecMsg.szText2,get_s_brandfallsteuerung());
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
						}
						/*else if(GP == 3) //
						{
							//CommTxString(COM1, "\t Outputgroup BFS-Gruppe?!");//
							CTecMsg.cModus  = RESET_SYSTEMABSCHALTUNG;
							MenuVsButton &= ~MenuBMZ_BFS;//FBFLed2Arr(LED_Brandfal, tLED_OFF);//SH250411
							strcpy(CTecMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
							strcpy(CTecMsg.szText2,get_s_brandfallsteuerung());
							strcpy(CTecMsg.szText3,"Outgroup:");
							strncat(CTecMsg.szText3,CTec.ctGroupDescription,11);//Bezeichnung der OutputGroup
						}*/
						else
						{
							printDbgLevelInt(DebugBmzIfWarning, "CtErr8 Enable Unknown OutputGroup: ", GP,3);
							//CommTxString(COM1, "\tERROR Unbekannte Outputgroup:");CommTxChar(COM1, GP);//
						}
						//{CommTxString(COM1, "\t Unbekannt:");for(char i=0;i<BufferCnt;i++ )CommTxChar(COM1, BufferBMZ[i]);}//
						/*strcpy(CTecMsg.szMelder,(char *) CTec.ctDevNumber);*/
						break;
		case 44:					 				// 	"044" Input Group disabled
						break;
		case 45:					 				// 	"045" Input Group enabled
						break;
		case 46:					 				// 	"046" Zone enters Walk-Test
						break;
		case 47:					 				// 	"031" Zone lefts Walk-Test
						break;
		case 50:				 					// 	"050" Alarm (Action Fire)
						//CommTxString(COM1,"\tALARM!");
						CTecMsg.cModus  = SET_ALARM;
						FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
						break;
		case 51:					 				// 	"051" Device Normalised Fire Alarm
						break;
		case 52:					 				// 	"052" Activated Level Fire level 1 (Action Supervisory)
						break;
		case 53:					 				// 	"053" Device Normalised Fire level 1
						break;
		case 64:					 				// 	"064" Data logging event
						break;
		case 65:					 				// 	"065" optical Background Level + optical life remaining estimate
						break;
		case 70:					 				// 	"070" Device output activated
						break;
		case 71:					 				// 	"071" Device output deactivated
						break;
		case 100: 								// 	"100" Panel Mute
						//CTecMsg.cModus  = SET_SYSTEMABSCHALTUNG;// was in Text2??
						//strcpy(CTecMsg.szText2,"Panel Mute");//SH250411
						//CommTxString(COM1,"Mute!\n");
						//MeldungSuchen();
						break;
		case 101: 								// 	"101" Silence
						//CTecMsg.cModus  = SET_SYSTEMABSCHALTUNG;// was in Text2??
						//strcpy(CTecMsg.szText2,"Panel Silence");//SH250411
						//CommTxString(COM1,"Silence!\n");
						//MeldungSuchen();
						break;
		case 102: 								//  "102" Panel Reset
						FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
						// Zentralenreset ohne Abschaltungsreset
						printDbgLevelInt(DebugBmzIfInfo, "DBG5025 Zentralenreset ohne Abschaltungsreset ",cMyAdr,3);
						AlarmReset(cMyAdr);
						StoerungReset(cMyAdr, bmzstoerReset);
						BrandfallReset(cMyAdr)	;
						VoralarmReset(cMyAdr);//SH230203 hinzu
						RevisionReset(cMyAdr);//SH230203 hinzu
						TalReset(cMyAdr);//SH230721 hinzu
						FbfRasterWiederholen();//Raster lokal nochmal an BMZ (nach NeustartBMZ / Wiederanlauf Schnittstelle) SH241212
						/*
						strcpy(CTecMsg.szGruppe, "000000SNEU0");
						CTecMsg.cModus    = SET_SYSTEMSTOERUNG;
						strcpy(CTecMsg.szText2,"Neustart BMZ				 ");
						*/
						break;
		case 112:					 				//  "112" Time & Date set
						break;
		case 113:					 				//  "113" Device Pairing code received
						break;
		case 200:									//	"200" Output Group Activated
						//= SET_BFSTEUERUNG
						break;
		case 201:									//	"201" Output Group Deactivated
						//= RESET_BFSTEUERUNG
						break;
		case 300:									//	"300"	Panel Restarted
						break;
		default:									// 	""    Default
						break;
	}

	if(CTecMsg.cModus == NOTHING)//nicht ausgewertet
		return;

	//Texte hinzu
	BMZgetText();
	CTecTime(1);//Timestamp
/*
	if(Systemmeldung())//verbleibenden nie genutzt?? raus da oben alle eingefuegt
	{
		CommTxString(COM1, "Systemmeldung empfangen ET:");CommTxChar(COM1, ET);//
		CTecMsg.cModus = SET_SYSTEMSTOERUNG;
	}
*/
	//CommTxString(COM1, "\t Gr/Mel :");CommTxString(COM1, CTecMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, CTecMsg.szMelder);//
	//CommTxString(COM1, "\t szText1:");for(char i=0;i<20;i++)CommTxChar(COM1, CTecMsg.szText1[i]);//
	//CommTxString(COM1, "\t szText2:");for(char i=0;i<20;i++)CommTxChar(COM1, CTecMsg.szText2[i]);//
	//CommTxString(COM1, "\t szText3:");for(char i=0;i<20;i++)CommTxChar(COM1, CTecMsg.szText3[i]);//

	//Msg add/delete
	if((CTecMsg.cModus & ADD)==ADD)
		MsgAdd(CTecMsg, sSrcBmz);
	else if( ((CTecMsg.cModus & DEL)==DEL) || CTecMsg.cModus==RESET_MSGALL )//SH250603 auch MSGALL
		MsgDelete(CTecMsg, sSrcBmz);
	else
		printDbgLevelInt(DebugBmzIfWarning, "CtErr9 Unknown cModus: ", CTecMsg.cModus,3);
		//CommTxString(COM1, "\tERROR cModus unvollstaendig!");//

} //BMZ2FAT

void BMZgetText(void)//ctDeviceDescription[25] in Text1+2+3 fuellen
{
	Format5_2(&CTecMsg);
	fb20(CTecMsg.szText1);
	//CTecMsg.szText1[9] = '\0';

	//P&P Text1
	switch (CTecMsg.cModus & 0x0f)  //auch beim Reset wega ESPA, Drucker und CoKG
	{
		case ALARM:
						fb20(CTecMsg.szText1);
						strcpy(&CTecMsg.szText1[9], s_feuer_12[currentLanguage]);//FEUER
						break;
		case REVISION:
						strcpy(&CTecMsg.szText1[9], s_revision_12[currentLanguage]);
						break;
		case TECHALARM:
						strcpy(&CTecMsg.szText1[9], s_techalarm_12[currentLanguage]);
						break;
		case VORALARM:
						strcpy(&CTecMsg.szText1[9], s_voralarm_12[currentLanguage]);
						break;
		case STOERUNG:
		case SYSTEMSTOERUNG:
						strcpy(&CTecMsg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG));
						break;
		case ABSCHALTUNG:
		case SYSTEMABSCHALTUNG:
						strcpy(&CTecMsg.szText1[9], get_s_abschaltung(LEN_12));
						break;
		case BFSTEUERUNG:// Ansteuerungstrcpy(FlexMsg.szText1, get_s_aktivierung(LEN_21));
						strcpy(&CTecMsg.szText1[9], get_s_aktivierung(LEN_21));//SH261022
						break;
		default: 	strcpy(&CTecMsg.szText1[9], "UNKLAR");
						printDbgLevelInt(DebugError, "CtErr10 GetText Unknown cModus: ", CTecMsg.cModus,3);
						//CommTxString(COM1, "\tERROR unklarer cModus:");CommTxChar(COM1, CTecMsg.cModus);//
	}//switch

	fb20(CTecMsg.szText1);
	fb20(CTecMsg.szText2);
	fb20(CTecMsg.szText3);

	if((CTecMsg.cModus & 0x0f)==SYSTEMSTOERUNG || (CTecMsg.cModus & 0x0f)==SYSTEMABSCHALTUNG )
		return;//vordefinierte Texte schon drin

	//CommTxString(COM1, "\t GerName:");CommTxString(COM1, CTec.ctDeviceDescription);//
	//weitere Texte
	//if(sysconpro_config.TexteNurInZeile2())//Nur Zeile2 Text SH261028 immer: neuer Standard
	{
		strncpy(CTecMsg.szText2, CTec.ctDeviceDescription, 20);
		if(strlen(CTec.ctDeviceDescription)>20)strncpy(CTecMsg.szText3, &CTec.ctDeviceDescription[20], 20);
		else strncpy(CTecMsg.szText3, CTec.ctZoneDescription, 20);//Gruppenname in Zeile3
	}
	/*SH261028 raus: neuer Standard
	else//alle Zeilen
	{
		if(CTecMsg.cModus==SET_ALARM)
		{
			//strncpy(&CTecMsg.szText1[9], CTec.ctDeviceDescription, 11);   /// Bitte nicht mehr benutzen es schreibt die Meldung über //MAN 251119
		    strncpy(CTecMsg.szText2, CTec.ctDeviceDescription, 20);         // MAN 251119
		    if(strlen(CTec.ctDeviceDescription)>20)strncpy(CTecMsg.szText3, &CTec.ctDeviceDescription[20], 20); //MAN 251119
			//if(strlen(CTec.ctDeviceDescription)>31)strncpy(CTecMsg.szText3, &CTec.ctDeviceDescription[31], 20); nicht benoetigt da nur 25Zeichen
		}
		else//ABSCHALTUNG, STOERUNG, VORALARM, TECHALARM, REVIION, BFSEUERUNG...
		{
			strncpy(CTecMsg.szText2, CTec.ctDeviceDescription, 20);
			if(strlen(CTec.ctDeviceDescription)>20)strncpy(CTecMsg.szText3, &CTec.ctDeviceDescription[20], 20);
		}
		strncpy(CTecMsg.szText3, CTec.ctZoneDescription, 20);//Gruppenname in Zeile3
	}//else
	*/
}

uint8_t FbfTasten2CTec(void)		//FBF Tasten zur Protec senden SH250411
{
	uint8_t OutElement;
	uint8_t OutState;

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
			//CommTxString(COM1, "\t Taste abholen CTec:"); CommTxChar(COM1,OutElement ); CommTxChar(COM1,OutState );//
			case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
										if (OutState == T_DOWN)
										{
											CTec_SendFBF(CTec_AkAb);
											return true;//Taste gesendet
										}
										//Akustik einschalten
										if (OutState == T_UP)
										{
											CTec_SendFBF(CTec_AkAn);
											return true;//Taste gesendet
										}
										break;
			case Taste_Brandfall:										// BFS
										if (OutState == T_DOWN)
										{
											CTec_SendFBF(CTec_BfsAb);
											return true;//Taste gesendet
										}
										if(OutState == T_UP)
										{
											CTec_SendFBF(CTec_BfsAn);
											return true;//Taste gesendet
										}
										break;
			case Taste_BMZ_Rueck:							// T_SYSTEM
										if (OutState == T_DOWN)
										{
											CTec_SendFBF(CTec_BMZr);										// BMZ RESET		sofort senden
											FBFLed2Arr(LED_BMZ_Rueck, tLED_RESET_NO_TIMER);
											return true;//Taste gesendet
										}
										break;
			//case Taste_UE_Ab:				kann C-Tec nicht -> siehe if_BmzOutput
			//case Taste_UE_Pruefen:	kann C-Tec nicht -> siehe if_BmzOutput
			case Taste_Summer_Ab: summer_pressed(); break;//SH250821
			//case Taste_Alarmierung_Ab:			// Sirene Austria: immer umschalten!
			default:
										//CommTxString(COM1,"CTec FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
										break;
		}//switch
	}//if
	return false;//keine Taste gesendet
}


/*
int8_t Systemmeldung(void)//wenn SysMsg Text1 und Text2 befuellen => direkt bei Auswertung ET
{
	//SH250411 werden nie genutzt? Wenn von BMZ wann |ADD bzw. |DEL gesetzt???
	//Die Systemmeldungen die im Quelltext auftauchen sind vor Ort bearbeitet = hier raus
	//-> eigentlich kann ganze Funktion weg?

   uint8_t bReturn = 0;
 //Stoerungen
   if(strcmp(CTecMsg.szGruppe,"00000000000") == 0)
   {
  	  fb20(CTecMsg.szText1);
  	  fb20(CTecMsg.szText2);
  	  fb20(CTecMsg.szText3);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_sammelstoerung) == 0)
   {
      strcpy(CTecMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_sammelstoerung[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_stoerung_netz) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_netz[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_stoerung_spannungsversorgung) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_spannungsversorgung[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe,get_s_gruppe_stoerung_com(0)) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_drahtbruch[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe,get_s_gruppe_stoerung_com(1)) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Redundanzkanal 1    ");
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe,get_s_gruppe_stoerung_com(2)) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Redundanzkanal 2    ");
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_stoerung_erde) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_kurzschluss[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }

   if(strcmp(CTecMsg.szGruppe,"000000SOFKL") == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Open Circuit        ");
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_stoerung_batterie) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2, (char *)s_batterie[currentLanguage]);
      fb20(CTecMsg.szText2);
      bReturn = 1;
   }

   if(strcmp(CTecMsg.szGruppe, "000000SPSOC") == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Panel Sounder O/C   ");
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, "000000SPSSC") == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Panel Sounder S/C   ");
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe,get_s_gruppe_stoerung_uee(0)) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"ÜE                  ");
      if (CTecMsg.szGruppe[10] != '0')
        CTecMsg.szText2[3] = CTecMsg.szGruppe[10];
      bReturn = 1;
   }
   if(strncmp(CTecMsg.szGruppe,"000000SLOU",10) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Loop   Unterbrechung");
      CTecMsg.szText2[5] = CTecMsg.szGruppe[10];
      bReturn = 1;
   }
   if(strncmp(CTecMsg.szGruppe,"000000SLOK",10) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Loop   Kurzschluß   ");
      CTecMsg.szText2[5] = CTecMsg.szGruppe[10];
      bReturn = 1;
   }
   if(strncmp(CTecMsg.szGruppe,"000000SLOO",10) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(CTecMsg.szText2,"Loop                ");
      CTecMsg.szText2[5] = CTecMsg.szGruppe[10];
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe,"000000SNEU0") == 0)
   {
  	 strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
  	 strcpy(CTecMsg.szText2,"Neustart BMZ				 ");
  	 bReturn = 1;
   }

  //Abschaltungen
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_abschaltung(LEN_21));
      strcpy(CTecMsg.szText2, (char *)s_akustik[currentLanguage]);
      fb20(CTecMsg.szText2);
      fb20(CTecMsg.szText3);
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, get_s_gruppe_abschaltung_uee(0)) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_abschaltung(LEN_21));
      strcpy(CTecMsg.szText2,"ÜE                  ");
      if (CTecMsg.szGruppe[10] != '0')
        CTecMsg.szText2[3] = CTecMsg.szGruppe[10];
      bReturn = 1;
   }
   if(strcmp(CTecMsg.szGruppe, (char *)s_gruppe_abschaltung_brandfallsteuerung) == 0)
   {
      strcpy(CTecMsg.szText1,get_s_abschaltung(LEN_21));
      strcpy(CTecMsg.szText2,get_s_brandfallsteuerung());
      fb20(CTecMsg.szText2);
      fb20(CTecMsg.szText3);
      bReturn = 1;
   }

 //Redundanzmeldungen?!
  if(strcmp(CTecMsg.szGruppe,"000000RDDEV") == 0)
  {
    strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    // Text2 immer "Plug&Play" wg. Gerätenummer
    if(!(strcmp(CTecMsg.szText2, "                    ")))
    {
      strcpy(CTecMsg.szText2, "Ausfall RED-Gerät");
      strcat(CTecMsg.szText2, CTecMsg.szMelder);
    }
    bReturn = 1;
  }
  if(strcmp(CTecMsg.szGruppe,"000000RDBMZ") == 0)
  {
    strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    // Text2 immer "Plug&Play" wg. Gerätenummer
    if(!(strcmp(CTecMsg.szText2, "                    ")))
    {
      strcpy(CTecMsg.szText2, "Leitungsbruch an ");
      strcat(CTecMsg.szText2, CTecMsg.szMelder);
    }
    bReturn = 1;
  }
  if(strcmp(CTecMsg.szGruppe,"000000RDSYN") == 0)
  {
    strcpy(CTecMsg.szText1  ,"           Verlust  ");
    strcpy(CTecMsg.szText2  ,"Daten-/Synchronität-");
    bReturn = 1;
  }
 //FKS-Meldungen
  if(strcmp(CTecMsg.szGruppe,"000000SSFKS") == 0)
  {
    strcpy(CTecMsg.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(CTecMsg.szText2 ,"FKS-Kommunikation   ");
    bReturn = 1;
  }
  if(strcmp(CTecMsg.szGruppe,"000000LKFKS") == 0)
  {
    strcpy(CTecMsg.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(CTecMsg.szText2 ,"FKS: Laufkarte fehlt");
    bReturn = 1;
  }
  if(strcmp(CTecMsg.szGruppe,"000000DRFKS") == 0)
  {
    strcpy(CTecMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(CTecMsg.szText2  ,"FKS: Drucker/Papier!");
    bReturn = 1;
  }


  if((cDipModus.bit.bmz == 0) && (CTecMsg.cFuck > ABSCHALTUNG))
  {
    TextAusTelDin();
    bReturn = 1;
  }

  return bReturn;
}
*/

#endif//ifdef BMZ_
