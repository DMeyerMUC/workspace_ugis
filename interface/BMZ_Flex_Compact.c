/**************************************************************************
*                                                                    		 	
*  FILE        :BMZ_Flex.c                                            		
*  DATE        :01.12.2011                                            		
*  DESCRIPTION :Auswertung Esser                                      		
*  CPU TYPE    :H8/3052BF                                             		
*  Created			:Ch.K.                                                 		
*  Rev.        :1.0                                             			 		
*  Copyright 2011 SCHRANER GmbH                                       		
*                                                                     		
*	SH191001 Ver. r automatisch kleines SM3 "FBF aktiv" ignoriern		 			
*	SH200302 Gr/Mel immer mit "...000\0" vorbelegen, u_GetMelder() (utils.c)	ueberarbeitet
*	MS220703 Abarbeitung der Textanfragen geaendert										 		
*	SH230713 TextFromBmz() wenn Text in Zeile1+2 war fehlerhaft						
*	SH240109 FBF-Tasten senden hoehere Prio als Texte/Update anfordern			
*	SH240515 Ver."b"Neuerungen bis 14.5.2024 Flex(Ver."w" an SM3) implementiert(Meldungsupdates...)
*	SH240612 Ver."c"Updateanfragen/Summaryupdate ueberarbeitet wie SM3; Texte in Text1+2+3
*	SH240711 Text nur einmal abfragen(sonst immer wieder MsgUpdate(); Zeitsync mit BMZ
*	SH240724 ProcessStoerungSystem() auch mehrere Msg in ein Datagramm, Loopnummer hinzu
*	SH240808 pFlexSuchMsg.arUSE[0] & bMsgRequest raus => alles ueber Msg.cDStatus&bMsgIncomplete, Textrequest unr 1 Array in Strukt; BMZr ohne Timer
*						Senden nur in SendFrame() mit delay;
*	SH250602 Version d: EsserFlex und Compact kombiniert und etliche CMD erweitert
*	SH250925 Status 0x47=Netzstoerung -> nicht alle Stoerungen loeschen(Netzstoerung kam und ging alle 5min)
*	SH251121 Compact: keine Meldungsupdates, FBF senden nur wenn anders(ausser BMZ hat angefordert...)
*	DM2606xx Version e: Code optimiert: Kommunikation aehnlicher IFAM dass keine "Störung 99":
*	DM260608 Pufferueberlauf absichern
*	DM260609 0x02 immer Telegramm Anfang  In den Daten wird 0x02  Escaped
*	DM260610 Gehende Meldung ==> Keine Textabfrage durchfuehren
*	DM260710 Tasten nur Senden wenn zwischendurch ein gueltiges Telegramm empfangen wurde IFAM Like
*	DM260713 Alle 20 Sekunden (IFAM Aufzeichnung)
*	DM260713 Gruppen Nummer aus Telegramm extrahieren
*	DM260714 0x1213 Texte immer mit ACK1 quitieren Verschiedene IFAM Aufzeichnungen
*	DM260714 0x1210 Wenn ein Text angefordert wird ist mit ACK2 zu antworten
*	DM260714 Es wird nur geprueft ob diese Gruppe und Melder existiert
*	DM260716 Podcast Update Request ueberarbeitet Einzelabfrage nur noch, wenn sich was veraendert hat
*						Wenn Abfragen dann ACK2  ansonsten ACK1
* SH260729 FBF-LEDs als 16Bit: "Brandschutzeinrichtung aktiv" in DATAN[7]
* SH260915 Wenn Melder VA->Ruhe wurden alle Feuer/VA geloescht
* 					Wenn LtgStoe-BMZ weg kein Zentralenreset() weil nicht sofort Update von BMZ angefordert
* SH261007 LastTextanfrageIdx hinzu: aktivieren falls Trace abspielen moechte(sonst LaufendeNummer meiner Textanfrage anders als Textantwort im Trace)
*						Text bei neuen Msg auch anfordern wenn vorhanden(Wechsel VA->Feuer LoeschmeldungVA noch vorhanden weil YX versenden und AL-Meldung kommt schon)
*	SH261022 "Neue Standardanzeige" = Text nur in Zeile 2-3
***************************************************************************/
//ToDo: "laufendeNummer" bei Textanfragen nicht selbst "ausdenken" sondern =LaufendeNummer aus Meldungsdatagramm? -> könnte Trace abspielen da LN aus Meldungsdatagramm bekannt... -> LastTextanfrageIdx kann wieder weg

/*SH250122 Versuch dass auch an EsserCompact...
 * InitCom(COM_BMZ,br19200,paNone,db8,sb2);//2Stopbits in SM3
 * Datagr. Poll=PollAntwort: TPollOK[]
 * Uhrzeit von BMZ nicht "02 12 12 ..." sondern "02 00 12 ..." in SM3(?)
 * CMD1 Systemmeldungen BFSab/Revision =0x69 anstatt 0x1e
 * 02 00 14 3C 00 00 00 B0 03 //alle  Status?? -> ACK1
 * Kommen immer 2Alarmmeldungen: erst Einzelmeldung - dann Gruppenmeldung
 * Kommen nur Gruppentexte vs. in SM3 kommen nur Meldertext?!(1234/15; 1/1) dafuer 1/2 und 1/3 garnix
 * wenn 2.Melder aus Gruppe: Texte anfordern gesendet: kein ACK von BMZ sondern Poll (sendet nur einmal GrText??)
 * 				-> siehe SendTextanfrage() Z2086
 * Compact antwortet auf FBF-Tasten"02 12 14..." mit "02 06 FA 03" (Poll bei Flex?!
 *
 *
 * Bei Abschaltung gestoerte Loop: sendet erst SET_ABSCHALTUNG und dann RESET_SYSTEMSTOERUNG -> Abschaltung wird gleich geloescht(kommt spaeter mit Update)
 * Compact sendet manchmal Stoerung/Abschaltung Loop "4:1" anstatt 114 -> Msg wird ignoriert
 *
 * Theoretisch  moeglich beide BMZ-Schnittstellen fuer Flex mit 2CPU nutzen: soll nicht PSt Apr.2026(noch pruefen ob Konkurrenz das macht?)
 */

#include "init.h"
#ifdef  BMZ_Flex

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
#include "meldungen.h"
#include "BMZ_Flex.h"		
#include "timeUTC.h"
#include "rtc.h"
#include "UGISbus.h"
#include "strings.h"
#include "control.h"

#define bMsgRequest 1  									// Bit wenn noch kein Textupdate erfolgt ist 
#define PAUSE 2													//ask_for_allg_update = pausieren weil Meldungen
#define RET_ACK1 1													//als Flag TACK1 senden
#define RET_ACK2 2													//als Flag: TACK2 senden

uint8_t RetToSend;		//DM260714

//WaitForAck SH250521
#define MAXREPEAT 5 			//maximale Sendeversuche Taste

typedef enum {
	SEND_NOTHING				= 0x00,
	//SEND_NAK 						= 0x01, gibts bei Flex nicht?!
	//SEND_ACK 						= 0x02, -> sofort
	SEND_BTN 						= 0x04,
	SEND_BUZZER					=	0x08,
	SEND_UPDREQUEST 		= 0x10,
	SEND_TXTREQUEST		 	= 0x20,
	SEND_TMEREQUEST		= 0x40,
} send_flag_t;
send_flag_t ToSendFlag = SEND_NOTHING;
//uint8_t NakCount = 0;				//Entscheidung Wdh sinnvoll
//char *pSendString = NULL;		//pointer next Char SendString

typedef struct
{
	uint8_t WaitTime;					//zaehlt sekunden nach gesendeten Befehl(in StartSendCmd=0)
	uint8_t RepeatCount;	 		//Sendeversuche
	send_flag_t WaitForCmd;				//dieser CMD gesendet: auf ACK warten.
}waitforack_t;
waitforack_t WaitForAck;

//defines
#define MAX_NUM_TRIES 3 								//MS230425 max Wiederholungen Textanforderung
#define NUM_TEXT_REQUESTS 256
#define MAX_IDX_UPDATEABFRAGEN 60
const unsigned char STAT_SET            = 0x00;
const unsigned char STAT_RESET          = 0x01;
const unsigned char STAT_MELDERBEZOGEN  = 0x02;
const unsigned char STAT_GRUPPENBEZOGEN = 0x84;

//Structuren
struct FLEXTEL	//Datenihalt Datagramm auf Basis T1210
{	
//			 				  DATAN[0]=0x02//Anfang
	unsigned char Typ1;		//DATAN[1];//=0x12//Typ1
	unsigned char Typ2;		//DATAN[2];//=0x10//Typ2
	uint16_t	 		Typ;		//DATAN[1-2] als Zahl SH250224
	unsigned char FrameNr;	//DATAN[3];//FrameNr von BMZ
//	unsigned char ???		//DATAN[4];//=01 ausser bei langer unklarer Meldung==05
//	unsigned char ???		//DATAN[5];//=00
	unsigned char Len;		//DATAN[6];// Laenge= itoa(DATAN[6])+8
	unsigned char Anz;		//DATAN[7];//Anzahl der Msg in Datagramm
	unsigned char CMD1;		//DATAN[8];//CMD1 
	unsigned char Stat1; 	//DATAN[9];//Status SET/RESET/LED 
	unsigned char CMD2;		//DATAN[10];//CMD2 
//	unsigned char ???		//DATAN[11];//	00	
//	unsigned char ???		//DATAN[12];// 01
//	unsigned char ???		//DATAN[13];// 00
//	unsigned char ???		//DATAN[14];// 00
	unsigned char GR1;		//DATAN[15];//Gr
	unsigned char GR2;		//DATAN[16];//Gr
	unsigned char Mel;		//DATAN[17];//Mel
	unsigned char Stat2;	//DATAN[18];//Kurzschluss/Unterbrechung
	unsigned char Min;		//DATAN[19];//Minuten    			
	unsigned char Std;		//DATAN[20];//Stdunden
	unsigned char Tag;		//DATAN[21];//Tag
	unsigned char Mon;		//DATAN[22];//Mon
//	unsigned char ???		//DATAN[23];//=FF ausser bei langer unklarer Meldung
	unsigned char CS;		//DATAN[24];//CRC 
//							  DATAN[25]=0x03 //Ende
	unsigned short FbfLed;	//DATAN[8] in T1214
	unsigned char Jahr;		//DATAN[12] bei T1212 Zeitsync
	//unsigned char Sec;		//DATAN[7] bei T1212 Zeitsync	SH240711
};//sFlexTel

struct Textanfrage {//Inhalt Datagramm Textanfrage
	const unsigned char NO_CHANGE1[3];
	unsigned char				framenumber[1];
	const unsigned char	NO_CHANGE2[3];
	unsigned char				cmd1[1];
	const unsigned char NO_CHANGE3[1];
	unsigned char				ref_number[1];
	unsigned char				kind[1];
	const unsigned char NO_CHANGE4[4];
	unsigned char				meldergruppe[2];
	unsigned char				meldernummer[1];
	unsigned char				checksumme[1];
	const unsigned char NO_CHANGE5[1];
	const unsigned char NUM_ELEMENTS;
} Textanfrage = {{0x02, 0x12, 0x13}, {0xFF}, {0x00, 0x00, 0x0B}, {0xFF}, {0x00}, {0xFF}, {0xFF}, {0x00, 0x01, 0x00, 0x00}, {0xFF, 0xFF}, {0xFF}, {0xFF}, {0x03}, 20};
//                                   Framenr                      CMD1            refNr   kind                               Gruppe       Mel     CS             len

struct TEXT_REQUESTS
{
	struct TEXT_REQUEST
	{
		unsigned char CMD1;				// CMD1 der Meldung, auf die sich die Anforderung bezieht
		uint8_t	 CMD2;					// CMD2 MeldungsTyp Datei "Protokollbeschreibung Esser FlexCompact  v5.docx"
		unsigned short meldergruppe;	// Meldergruppe der Meldung
		unsigned char meldernummer;		// Meldernummer der Meldung
		uint16_t on_time_to_send;		//bei Sekundenstand soll wieder angefragt werden
		unsigned char num_tries;		//vergangene Versuche
		unsigned char receive_ok;		//true: Update empfangen
	} Request[NUM_TEXT_REQUESTS];

	unsigned char next_text_request_to_fill;//hier next neuer hin
	unsigned char next_text_request_to_send;//der muss als neachster gesendet werden

} TextRequests;



#define MAX_UPDATEANFRAGEN 60

// Bytes, die fuer TalgUD gesendet werden
typedef struct {
    uint8_t daten[MAX_UPDATEANFRAGEN];
    uint8_t head;    // naechste Position zum Lesen
    uint8_t tail;    // naechste Position zum Schreiben
    uint8_t count;   // Anzahl Elemente
} UpdateAnfragen_t;

static UpdateAnfragen_t Updateanfragen = { {0}, 0, 0, 0 };

uint8_t NewUpdatesRequests[MAX_UPDATEANFRAGEN];
uint8_t OldUpdatesRequests[MAX_UPDATEANFRAGEN];
uint8_t NewRequestAnz;
uint8_t OldRequestAnz;



/*
// Bytes, die fuer TalgUD gesendet werden
typedef struct
{
	unsigned char bytes[61];//SH240612 nur noch 60 noetig
	unsigned char idx_to_send;
/*  DM260608

	enum
	{
		alarm = 0x02,
		systemstoerung = 0x0E,	//z.B. Stoerung Ltg 112
		stoerung = 0x0F,				//z.B. Stoerung MGr 0x21
		abschaltung = 0x14,
		systemabschaltung1 = 0x15,//z.B. Steuergruppen
		systemmeldung1 = 0x48,		//z.B. Erdschluss
		systemabschaltung2= 0x13, 	//z.B. Absch UeE SH231103
		systemmeldung2= 0x4F,		//z.B. Deckel offen	SH231103
		techalarme = 0x03,			//z.B. TAL	SH231103
		//Netzstoerung = 0x47 SH250925
		//Akkustoerung = ??? SH250925
	} byte_description;

} Updateanfragen_t;
Updateanfragen_t Updateanfragen = { {0}, 0};
*/

//Variablen
com_t COM_BMZ;
//uint8_t TimesyncFlag=false;//zyklische Zeitsync BMZ->SM4
unsigned char ask_for_allg_update = false;//true alle 5min
unsigned short OneSecondTickCounter = 0;	//aktueller Sekundenzaehler
//Empfangsarrays
unsigned char cBuffer[512]; 	//Rohdaten von BMZ: wenn Datagrammstart erkannt jedes Zeichen in DATA[]
unsigned char DATAN[512];		//Datagramm von BMZ mit ersetzten Zeichen
unsigned short CountBuffer, CountDATAN;
//unsigned char CS=0x00; Checksomme Empfang - nicht genutzt
unsigned char cOutBuffer[100];//Sendebuffer mit bereits ersetzten Daten
unsigned char cCountOut=0;//Zaehler der zu sendenden Zeichen
unsigned char FrameNrFat=0;			//laufende Framenummer des FAT
unsigned char UE_ABGESCHALTET=0;
//unsigned char FirstStart = 1;	//Zeitsync BMZ->FAT noetig => Zeit wird bei next Poll angefordert
unsigned char FBF_State;//aktuelle Tasten
unsigned char textupdate_frame_num = 0;
struct FLEXTEL sFlexTel;//Struktur mit Datagrammdetails auf Basis T210
struct MELDUNG FlexMsg;
struct MELDUNG FlexMsgUpdate;

uint8_t FlexDebug=0;//
uint8_t Anz_Idx_UpdateAnfragen = 0;
uint16_t LastTextanfrageIdx=0;//SH261007 nur bei abspielen TRACE
//Timer
unsigned char m_Timer_BMZ;
uint16_t BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
uint16_t TimeOutTick;			// Timer fuer Leitungsstoerung
//unsigned char m_Timer_Reset;	//Timer BMZ-rueck 3sec angesteuert
unsigned char m_TimerUpdateanfragen;

//Flags
uint8_t EsserCompact = false;//SH250122 Erkannt dass EsserCompact am ersten(jeden) Poll


//Datagrammtypen von BMZ(Empfangen
unsigned char T0011[13]				= {0x02,0x00,0x11,0xFF,0x01,0x00,0x04,0x00,0xCC,0x00,0x00,0xFF,0x03};//alle 3min Compact FBF??? 02 00 11  D6  01 00 04 00 CC 00 00 48 03
unsigned char TPoll[5]				= {0x02,0x06,0xfa,0x03,0x00};//BMZ-> FAT Poll 
unsigned char T1210[4]				=	{0x02,0x12,0x10,0x00};//Meldung BMZ->FAT ->ACK senden
//Datagrammtypen von FAT(senden)
unsigned char TPollOK[5]			= {0x02,0x04,0xFC,0x03,0x00};//FAT->BMZ PollOK	SH250122 Compact: Poll=Pollantwort
//unsigned char SendMeTime0[11] = {0x02,0x12,0x14,0x00,0x02,0x00,0x02,0x00,0x00,0xD6,0x03};	//bei ersten Kommunikation DatumZeit anfordern
unsigned char SendMeTime1[6]  = {0x02,0x01,0x12,0x01,0xEC,0x03};											 		//bei ersten Kommunikation DatumZeit anfordern							 
unsigned char TalgUD[11]			= {0x02,0x12,0x10,0x00,0x00,0x00,0x01,0x02,0x00,0x03,0x00};	//allgem. Meldungsupdate??? FAT->BMZ bei Poll der BMZ als Antwort senden
unsigned char T1211[21]				= {0x02,0x12,0x11,0xff,0x00,0x00,0x0C,0x00,0x00,0x00,0x0A,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC5, 0x03};//Summer aus an BMZ
//Datagramme senden/empfangen
unsigned char T1212[17]				= {0x02,0x12,0x12,0x00,0xff,0x00,0x07,0x12,0x0f,0x0d,0x16,0x0c,0x0b,0x04,0x00,0x03,0x00};											//BMZ->FAT SetTime Flex(Byte0-6 immer gleich) -> ACK senden
unsigned char T0012[17]				= {0x02,0x12,0x12,0x00,0xff,0x00,0x07,0x12,0x0f,0x0d,0x16,0x0c,0x0b,0x04,0x00,0x03,0x00};											//BMZ->FAT SetTime Compact -> ACK senden

unsigned char T1213[21]				= {0x02,0x12,0x13,0x00,0x00,0x00,0x0b,0x96,0x1c,0x91,0x84,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00};	//Textupdate anfordern/empfangen
unsigned char T0014[9]				= {0x02,0x00,0x14,0xFF,0x00,0x00,0x00,0xEE,0x03};//unklar Compact FBF-Tasten-Request von BMZ??
unsigned char T1214[12]				=	{0x02,0x12,0x14,0x00,0x00,0x00,0x00,0x00,0x06,0x00,0x03,0x00};																							//FBF von/an BMZ -> ACK senden | eigene FBF-Zustaende senden

unsigned char TACK1[7]				= {0x02,0x01,0x00,0x00,0x8D,0x03,0x00};//ACK1 FAT->BMZ:	02 01 00 72 8D 03 (FrNr=72, CS=8D)
unsigned char TACK2[7]				= {0x02,0x03,0x00,0x71,0x8C,0x03,0x00};//ACK2 FAT->BMZ: 02 1B F2 00 71 8C 03 (FrNr=71, CS=8C)	oder ist das NAK???
	//							FrNr
	//ACK1:	02 01 00 72 8D 03 
	//ACK2: 02 1B F2 00 71 8C 03 
	//                 FrNr
//unsigned char CompactUnklar1[8] = {0x02,0x00,0x14,0xFF,0x00,0x00,0xFF,0x03};//alle 3min Status??

uint8_t ReadyToSendFBF = true;
uint16_t MGrZwischenspeicher=0xAFFE;

//Prototypen
//Timer
//void OnTimerReset(void);
void OnTimerBMZ(void);				// Timer jede Sekunde
//Laufzeit
void ProcessBMZ(void);			// BMZ Daten auswerten
void fnProcFlex(void);//je nach Empfang Antwort
void Make_Meldung(unsigned char cModus, unsigned char Anzahl);//Verarbeitung mehrere Meldungen in 1Datagramm
unsigned char MakeStdMld(unsigned char cModus, unsigned char cDataStelle);//normale Msg AL/ST/AB-Msg aus Datagramm erstellen
//void fnFirstStart(void);//erster Poll empfang = Zeit abfragen, allg. UD anfordern
void MakeStandardMelder_Flex_Reset(void);
void TextFromBmz(void);//Datagramm 1213 empfanegn
//senden
void SendFrame(com_t com, unsigned char frame[],unsigned char len);//Zeichen ersetzen und in cOutBuffer[] und senden
void fnSendAck(uint8_t Vers);//Ack1 oder ACK2 zusammenstellen und mit SendFrame() senden
//void SendFBF2Flex(void);
void SendTPollOK(void);//Pollantwort senden
//FBF-Funktionen
void Process_M_State(unsigned short cFBF);
void AbschaltungFbfFunktionen(unsigned char InElement, unsigned char InState);//Funktionen aus LED-State erstellen
void ProcessTasteFBF(void);
//allgemein
//void ProcessStoerungUe(unsigned char ZUS, unsigned char cDeteil);//SH200612
//void ProcessAbschaltungUe(unsigned char ZUS);
//void ProcessAbschaltungAkustik(unsigned char ZUS);
void ProcessStoerungSystem(unsigned char cStat1, unsigned char cCmd1);//SH231024 Stoerung Netz, Akku, Erde, Loop
//void ProcessAbschaltungAE(unsigned char cStat1, unsigned char cCmd1);//SH231024 ersetzt andere Einzelfunktionen
void ProcessFunktionAE(unsigned char cStat1, unsigned char cCmd1, unsigned char cCmd2);//Compact - Flex auch?
void ReadUhrZeit(unsigned char cOffset);//SH200612 neu nur eine
void ProzessMeldungFlex( void);//Meldung von BMZ-> umsetzen
//unsigned char fnReplaceCharOut(unsigned char cSendArray[], unsigned char len);//cSendArray -> cOutBuffer kopierenmit ersetzten Zeichen
unsigned char fnReplaceCharOut(unsigned char cSendArray[], unsigned char FrNr, unsigned char cs,unsigned char len);//SH250122 Vers.2
void fnReplaceCharIn(void);//Daten cBuffer->DATAN kopiern und ersetzen
void SendTextanfrage(uint16_t text_request_idx);
//void InsertNewTextRequest(uint16_t meldergruppe, unsigned char meldernummer, unsigned char CMD1, uint8_t direction);
void InsertNewTextRequest(uint16_t meldergruppe, unsigned char meldernummer, unsigned char CMD1, uint8_t CMD2, uint8_t direction);
int shallSendTextAnfrageAgain(); //MS230425
//void OnTimerUpdateanfragen();//ale 5min
void ReplaceUmlautFlex(char *pCharOut,char *pCharIn, uint8_t Count);//Umlaute bei Flex nicht ANSI //SH240603
void StartSendCmd(send_flag_t SendFlag);//darf immer nur ein Bit gesetzt!
void SendCmdStop(void);//gesendeter Befehl ACK oder Abbruch
void MsgDeleteSpecial(MELDUNG_T MyMsg, TMsgSource msgSrc);//SH260915 loescht Meldungen DIESES cModus(nicht andere cModus wie MsgDelete() )

#ifdef SMARTRYX_IO
	#pragma section DeviceInfo	// Esser FFlex
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "ESSE ";
	const unsigned char devBMZ[5] 	= "FLIO ";
	const unsigned char devVer[1] 	= "b";
	const uint8_t LicenceBmzBit 		= 10;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#pragma section    
#else
	#pragma section DeviceInfo	// Esser FFlex
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "ESSE ";
	const unsigned char devBMZ[5] 	= "FLEX ";
	const unsigned char devVer[1] 	= "e"; //
	//const unsigned char devVer[1] 	= "z"; //test LEDs/Tasten nach RESET
	const uint8_t LicenceBmzBit			= 10;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#pragma section    
#endif

bool UpdateValueExists(const UpdateAnfragen_t *p, uint8_t wert) {
	uint8_t idx = p->tail;
	for(uint8_t i = 0; i < p->count; i++) {
		if(p->daten[idx] == wert) {
			return true;
	  }

	  idx++;
	  if(idx >= MAX_UPDATEANFRAGEN) {
	  	idx = 0;
	  }
	}
	return false;
}

bool UpdateValueAdd(UpdateAnfragen_t *p, uint8_t wert) {
	if(UpdateValueExists(p, wert)) {
		return false;
  }

  if(p->count >= MAX_UPDATEANFRAGEN) {
  	return false;   // Puffer voll
  }

  p->daten[p->head] = wert;

  p->head++;
  if(p->head >= MAX_UPDATEANFRAGEN) {
  	p->head = 0;
  }

  p->count++;
  return true;
}

bool UpdateValueGet(UpdateAnfragen_t *p, uint8_t *wert) {
	if(p->count == 0) {										// Liste Leer
		return false;
  }
  *wert = p->daten[p->tail];						// Meldungstyp der Abgefragt wird
  p->tail++;
  if(p->tail >= MAX_UPDATEANFRAGEN) {
  	p->tail = 0;
  }
  p->count--;
  return true;
}

void InitBMZInfo(void)	 	 							// Meldungen fuer Programmstart Initialisieren
{									 
	strcpy(szBMZTyp,"ESSER FLEX          ");
}

void InitBMZ(void)											// Programmstart Initialisieren
{
	InitBMZInfo();		// MS221107 hinzu
	InitBMZ_Flex();
	InitMsg(&FlexMsg);	
}




//*****INIT*****

//***************************************************
//Funktion:	Init BMZ
//			Set Com 19200 8n1
//			FlexDebug?
//In:		 
//Out:		 
//***************************************************
void InitBMZ_Flex(void)
{	
//	unsigned short ua_index;
//	unsigned char byte_to_fill;
	unsigned short i = 0;
	char szJahr[3]={0,0,0};
	BMZ_TimeTick = 0;
	TimeOutTick = 0;
	COM_BMZ = COM0;	
 	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 			// Timer alle sec
 	OneSecondTickCounter=0;//Sekundenzaehler -> wann wieder nach Text fragen
	//InitCom(COM_BMZ,br19200,paNone,db8,sb1);  // Schnittstelle initialisieren
	InitCom(COM_BMZ,br19200,paNone,db8,sb2);  	//SH250122 Compact
	InitMsg(&FlexMsg);
	InitMsg(&FlexMsgUpdate);
	//FBFOldState = 0;
	//FBFNewState = 0;
	FBF_State = 0;
	UEP = false;
	//m_Timer_Reset = 0;
//START_UP=1;///neu gestartet: Zeitsync und allgem. Meldungsupdate noetig
	//ResetTelegramm: 
	CountBuffer=0; //CS=0; 
	
	//struct sFlexTel mit Jahreszahl vorbelegen SH240711
	memset(&sFlexTel, 0,sizeof(sFlexTel));//SH240711
	ReadTimeRTC();// Read Current Time -> szRtcTime[] "10.09.2018 13:35:00" =19Zeichen
	strncpy(szJahr,&szRtcTime[8],2);
	sFlexTel.Jahr =atoi(szJahr); //aktuelles Jahr - spaeter aktualisiert von BMZ wenn aktuelle Zeit kommt

	// Textanfragen initialisieren
	for (i = 0; i < NUM_TEXT_REQUESTS; i++)
	{
		TextRequests.Request[i].meldernummer = 0xFF;		// alle Elemente als frei anzeigen (0xFF ist frei)
		TextRequests.Request[i].receive_ok = true;//bereits Text da
		TextRequests.Request[i].on_time_to_send=0xFFFF;//nie
		TextRequests.Request[i].num_tries=0;
		TextRequests.Request[i].CMD1=0xFF;
	}
	TextRequests.next_text_request_to_fill = 0;
	TextRequests.next_text_request_to_send = 0;
	
		//FirstStart = 1;
	ToSendFlag|=SEND_BTN;
	ToSendFlag|=SEND_TMEREQUEST;
}


//*****TIMER*****

//***************************************************
//Funktion:	OnTimerBMZ
//			jede sec
//In:		1Sec
//Out:		Leitungsstoerung setzen
//***************************************************
void OnTimerBMZ(void)//jede sec
{
	static bool isLeitungsstoerungOn = false;
	static unsigned char RequestUpdate;//nach LtgStoe Tasten wieder senden und Uhrzeit anfordern
//	static uint16_t TimesynCount=0xFF00;//erstes mal nach 240sec=4min
	static uint16_t TimesynCount=0;    //erstes mal nach 10sec

	//zyklisch Zeit anfordern
	TimesynCount++;
//	if(TimesynCount>(0xFFF0))//alle 18h
	if(TimesynCount > (20)) {					//DM260713 Alle 20 Sekunden (IFAM Aufzeichnung)
//printDbgInt("§ TRC1200 OnTimerBMZ SEND_TMEREQUEST ", TimesynCount, 2);
		ToSendFlag |= SEND_TMEREQUEST;//FlexFlag.TIMESYNC=true;//bei next Poll Zeit anfordern
		//CommTxString(COM1, "\t1.Bmz Zeit anzufordern");//
		TimesynCount=0;
	}

	//Wann wieder nach Textupdate nachfragen
	OneSecondTickCounter++;//Irgendwann Ueberlauf; Bei Textanfrage immer "akt+20"-> auch Ueberlauf

	if(WaitForAck.RepeatCount)//warten auf Ack/NAK von gesendeten CMD
	{
		WaitForAck.WaitTime++;								//Sekunden++
		//if(WaitForAck.WaitTime > 2)						// 2Sekunden Timeout
		//Nur hochzaehlen - senden bei next Poll
			//StartSendCmd(WaitForAck.WaitForCmd);//nochmal senden(ob zu oft hier geprueft)
	}

	// Leitungsstoerung setzen
	BMZ_TimeTick++;
	if (TimeOutTick < 40)
			TimeOutTick++;

	if (TimeOutTick > 35)
	{
		if (!isLeitungsstoerungOn)
		{
			LeitungsstoerungOn();
			isLeitungsstoerungOn = true;
			RequestUpdate = true;
		}
	} 
	else //jede sec noch keine LtgStoe
	{
		if (isLeitungsstoerungOn) 
		{
			LeitungsstoerungOff();
			isLeitungsstoerungOn = false;
			if(RequestUpdate)
			{
				//FirstStart=1;//Uhrzei, Update Meldungen noetig weil evtl. etwas verpasst?!
				ToSendFlag|=SEND_BTN;
				ToSendFlag|=SEND_TMEREQUEST;
//DM260608				ask_for_allg_update = true;//
//DM260608				Updateanfragen.idx_to_send=0;//von Anfang
//DM260608   ReStartTimer(m_TimerUpdateanfragen);
				RequestUpdate = false;
				//ZentralenReset();//SH260915 raus: es kommt nicht sofort ein Update = alte Msg erst mal stehen lassen bis nach Summary->Updaterequest an BMZ
			}

		}
	}
}
/*
void OnTimerUpdateanfragen()//alle 5min allg. Update DM2606xx raus: nur nach Summaryupdate von BMZ
{
	//CommTxString(COM1, "\t...5min: Update anfordern");//
	for (uint16_t i = 0; i < NUM_TEXT_REQUESTS; i++)//durch ganzes Arr
	{
		if(TextRequests.Request[i].receive_ok == false)//noch kein Update da
		{
			ask_for_allg_update = PAUSE;//nach Textupdate geht los
			return;
		}
	}
	ask_for_allg_update = true;
}
*/

//*****SENDEN*****

//***************************************************
//Funktion:	ACK an BMZ senden
//Uebergabe:DATAN[]
//Return:	void
//Ver: SH240814 ACK1 oder ACK2 senden
//***************************************************
void fnSendAck(uint8_t Vers)//Ack1 oder ACK2
{
	//uint8_t i=0, cs=0, num_chars=0;
	//FrNr = Framenummer des Datagramms das bestaetigt werden soll
	//							FrNr
	//ACK1:	                          02 01 00 72 8D 03
	//ACK2: 02 1B F2 00 71 8C 03		= 02 03 00 71 8C 03
	//                 FrNr

	sFlexTel.FrameNr=DATAN[3];//Framenr SH231107 nun hier
	if(Vers == RET_ACK1)//
	{
		//CommTxString(COM1, "\t send ACK1");//CommTxChar(COM1, sFlexTel.FrameNr);//
		SendFrame(COM_BMZ,TACK1,6);
	}
	else if(Vers == RET_ACK2)//
	{
		//CommTxString(COM1, "\t send ACK2");//CommTxChar(COM1, sFlexTel.FrameNr);//
		SendFrame(COM_BMZ,TACK2,6);
	}
	//else CommTxString(COM1, "\tERR falsches ACK");//
			
}
//***************************************************
//Funktion:	
//			
//In:		
//Out:		
//Rev:	CK <2020
//***************************************************
void SendTPollOK(void)
{
	//CommTxString(COM_BMZ,(char*)TPollOK);
	//SendFrame(COM_BMZ, TPollOK, 4);//SH240814 alles senden in SendFrame()

//	printDbgHex("DBG4840 CMD3 SendTPollOK EsserCompact ",EsserCompact);
	if(EsserCompact)
		SendFrame(COM_BMZ, TPoll, 4);//bei Compact: 02 06 FA 03 -> Antwort 02 06 FA 03
	else //Flex
		SendFrame(COM_BMZ, TPollOK, 4);//EsserFlex: 02 06 FA 03 -> Antwort 02 04 FC 03
}

//***************************************************
//Funktion:	Tel an BMZ senden. vor Senden Zeichen ersetzen
//In:	COM, Vorlage, len
//Out:	gesendet an BMZ	
//Rev:	1.0 SH200824 neu
//SH250123 umgebaut dass nicht Orginalstring frame[] geaendert wird
//***************************************************
//an BMZ senden
void SendFrame(com_t com, unsigned char frame[],unsigned char len)
{
	unsigned char i = 0, cs = 0x00, FrNr=0;

	//Framenummer SH250122 aber nicht in Orginalframe zerstoeren!!
	if(!strncmp((char*)frame, (char*)TPollOK, 3))//Pollantwort
		FrNr=0xFF;//wid eh gleich ueberschrieben da gesamt nur 4Byte
	else if( (!strncmp((char*)frame, (char*)TACK1, 3)) || (!strncmp((char*)frame, (char*)TACK2, 3)) )	//bei ACK Framenr aus Empfang
		FrNr=sFlexTel.FrameNr;
	else//bei Nachricht an BMZ eigene Framenummer
		FrNr=FrameNrFat++;
	
	//CS
	for (i = 1; i < (len - 2); i++)
	{
		if(i==3)cs = cs - FrNr;
		else cs = cs - frame[i];
	}

	//len=Anz der zu sendenden Zeichen inkl. 02...03
	len = fnReplaceCharOut(frame, FrNr, cs, len);//02, 03... im Datagram ersetzen->cOutBuffer; len aendern falls Zeichen ersetzt
	//Ausgabe SendString vor escapen siehefnReplaceCharOut

	//delay
	if(!EsserCompact)//Flex
		delay_ms(10);//SH240814 test da BMZ sendet trotz ACK Daten mehrfach?!
	//else: Compact

	//senden
	for (i = 0; i < len; i++)
		CommTxChar(com, cOutBuffer[i]);
}

//*****EMPFANG*****
//***************************************************
//Funktion:	Daten von BMZ in cBuffer[] 
//			Bei vollstaendig ->CopyData() in DATAN[] -> Antwort() -> IstTelFuerFat()
//			CS nicht ausgewertet. Aufruf zyklisch while(1) bzw. ProcessBMZ()
//Out:	cBuffer[]
//Ver.2	SH200626 ohne DATA[] und nur einmal Zeichen ersetzen in fnReplaceCharIn()
//***************************************************
void ProcessBMZ(void)
{
	unsigned char c;
	static unsigned char tel_start=0;

	ProcessTasteFBF();//FBF gedrueckt? -> in FBF_State, FlexFlag.SENDFBF=true
	
	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))//COM_BMZ
	{ 
		TimeOutTick=0;//keine LtgStoerung

		//laufende Aufzeichnung
		if (true == tel_start)
		{
			if (CountBuffer < sizeof(cBuffer)) 	{
				cBuffer[CountBuffer] = c;
				CountBuffer++;
			} else {							//DM260608 Pufferueberlauf absichern
			    CountBuffer = 0;
			    tel_start = false;
			}
			//Datagrammende erkannt
			if (0x03 == c)
			{
					tel_start=false;
					//CommTxString(COM1, "\t\tcBuffer:");	for(i=0;i<25;i++)	CommTxChar(COM1, cBuffer[i]);//
					fnReplaceCharIn();//cBuffere[] -> DATAN[] und ersetzen und Debug
					fnProcFlex();//Antwort();//analyse + Antwort an BMZ
					//IstTelFuerFat_Flex();//Auswerten und antworten	-alt				
					
					//ResetTelegramm:
					CountBuffer=0;  tel_start=0;//CS=0;
					//Datagrammstart erkannt(02 kommt in Datagramm nicht vor)
			}
		}
//		else if (0x02 == c)//Datagrammanfang
		if (0x02 == c)  // DM260609 0x02 immer Telegramm Anfang  In den Daten wird 0x02  Escaped
		{
	    CountBuffer = 0;
			cBuffer[CountBuffer] = c;//cBuffer[0]
			CountBuffer++;
			tel_start = true;
		}
	}
}

void fnHandlePoll(void) {//angepollt durch BMZ
	uint8_t msgTyp;

	if(!strncmp((char*)DATAN,(char*)TPollOK,4))
		EsserCompact=true;//SH250122 Compact erkannt an ersten Poll

	TimeOutTick = 0;//Leitungsstoerung BMZ
	MGrZwischenspeicher=0xAFFE;//SH260915 falls Melder aus VA: geloescht

	//Text anzufragen?
	if((ToSendFlag & SEND_TXTREQUEST)==0)//nicht grad anderer Textanfrage in Pipeline(falls grad gesendet und keine Kommt wird irgendwann wiederholt)
	{
		//regulaer ein Textrequest anstehend
		if (PlugPlayActiv && TextRequests.Request[TextRequests.next_text_request_to_send].meldernummer != 0xFF) //&& TextRequests.Request[TextRequests.next_text_request_to_send].receive_ok != true// ?besser??
		{
			//CommTxString(COM1, "\t Textanfrage zusammenstellen");
			if(ask_for_allg_update==true) ask_for_allg_update = PAUSE;
			//CommTxString(COM1, "\t reg. Textanfrage an BMZ(Req):");CommTxChar(COM1, TextRequests.next_text_request_to_send);//
			SendTextanfrage(TextRequests.next_text_request_to_send);	//Sendarray zusammenstellen ->ToSendFlag |= SEND_TXTREQUEST;
			TextRequests.next_text_request_to_send++;	//next waere regulaer(wenn ueberhaupt vergeben)
		}

		//Textrequest zu wiederholen
		else if (-1 != (shallSendTextAnfrageAgain() ) ) //irgendwas zu wiederholen?(return index oder -1
		{
			//CommTxString(COM1, "\t Textanfrage wiederholen");
			if(ask_for_allg_update==true) ask_for_allg_update = PAUSE;
			//CommTxString(COM1, "\tTextanfrage Wiederholung an BMZ");//
			 SendTextanfrage(shallSendTextAnfrageAgain() );//war ja nicht -1!! ->ToSendFlag |= SEND_TXTREQUEST;
		}
		else if( ask_for_allg_update == PAUSE)
			 ask_for_allg_update = true;//wurde unterbrochen durch Textanfrage
	}

	//allg. Update anfordern? SH251121 nur Flex(Compact schickt nix - nur ACK aber keine Msg)
	if ( !EsserCompact &&   ask_for_allg_update==true && (ToSendFlag & SEND_UPDREQUEST)==0 && WaitForAck.RepeatCount==0 ) //Allgemein Update anfragen TODO: auch nicht mehr vorhandene loeschen
	{
		if(UpdateValueGet(&Updateanfragen, &msgTyp)) {
		  TalgUD[7] = msgTyp;
		  ToSendFlag |= SEND_UPDREQUEST;
		}
	}
	//else if (ask_for_allg_update){CommTxString(COM1, "\t noch warten Updateanfrage:");CommTxChar(COM1, ask_for_allg_update);}//

	//Senden anderes nach Prio
	if(WaitForAck.RepeatCount)//nochwas gesendet aber warten auch ACK
	{
		if(WaitForAck.WaitTime > 2)	StartSendCmd(WaitForAck.WaitForCmd);//nochmal wiederholen(ob zu oft wird hier geprueft)
		else SendTPollOK();//CommTxString(COM1, "...busy");}//
	}
	else if((ToSendFlag & SEND_BTN)==SEND_BTN)				StartSendCmd(SEND_BTN);//SH250521
	else if((ToSendFlag & SEND_BUZZER)==SEND_BUZZER)			StartSendCmd(SEND_BUZZER);//SH250521
	//else if(FirstStart) fnFirstStart();
	else if((ToSendFlag & SEND_TXTREQUEST)==SEND_TXTREQUEST)	StartSendCmd(SEND_TXTREQUEST);//SH250521
	else if(!EsserCompact &&(ToSendFlag & SEND_UPDREQUEST)==SEND_UPDREQUEST)	StartSendCmd(SEND_UPDREQUEST);//SH251121 nur bei Flex-nicht Compact
	else if((ToSendFlag & SEND_TMEREQUEST)==SEND_TMEREQUEST)	StartSendCmd(SEND_TMEREQUEST);//SH250521
	else SendTPollOK();
}


//***************************************************
//Funktion:	analyse + Antwort an BMZ+Reaktion
//Uebergabe:DATAN[]
//Return:	void
//Version:
//***************************************************
void fnProcFlex(void)//je nach Empfang Antwort
{
	//static int idx_to_send=0;//SH231103 initialisiert mit 0 und als static
//	unsigned char cZeichen[3]={0,0,0};//ausgabe DATAN in ASCII
//	printDbgStrHex("DBG7854 fnProcFlex DATAN ", (uint8_t *) DATAN, CountBuffer);

	FlexMsg.cDStatus = bMsgIncomplete;

	if(FlexDebug)
	{
		if(EsserCompact)
			{CommTxString(COM_DBG, "\t\tRX Compact:");for(char i=0;i<CountBuffer;i++)CommTxChar(COM_DBG, DATAN[i]);}//
		else
			{CommTxString(COM_DBG, "\t\tRX Flex:");for(char i=0;i<CountBuffer;i++)CommTxChar(COM_DBG, DATAN[i]);}//
	}

	//Pollme SH250122 Compact: Poll=Pollantwort
	// Poll empfangen (Heartbeat)
	if( (!strncmp((char*)DATAN,(char*)TPoll,4)) || (!strncmp((char*)DATAN,(char*)TPollOK,4)) )	// angepollt: FBF/Updateanforderung senden -> nach ACK Pollantwort senden
	{
		fnHandlePoll();
		return;//Pollme nix weiter auswerten
	}
	// Anderes Telegramm auswerten
	sFlexTel.Typ=0;
	sFlexTel.Typ |= ((uint16_t)DATAN[1])<<8;
	sFlexTel.Typ |= DATAN[2];

	switch(sFlexTel.Typ) {
		case 0x0100://TACK1
		case 0x0300://TACK2 -> send PollOK wenn noch nicht getan?
								//if(sFlexTel.Typ==0x0100)CommTxString(COM1, "\t RX ACK1");//
								//else CommTxString(COM1, "\t RX ACK2/NAK??");//
								SendCmdStop();//gesendet abgearbeitet
								if(EsserCompact==0)//nur Flex auch Pollantwort
									SendTPollOK();//wiso Pollantwort auf "ACK von BMZ? -> wenn nix senden BMZ wiederholt ACK 5x
								break;
		case 0x0014://Compact FBF-Request von BMZ
								//02 00 14 <FR> 00 00 00 <CS> 03 =Status?? FBF-Tasten-Request?
								//CommTxString(COM1, "\t RX UnklarCompact 00 14 FBF-Request1?->1214?");//
								sFlexTel.FrameNr=DATAN[3];//Framenr
								//nix antworten - kommt sofort "UnklarCompact 12 14" (FBF-LEDs)hinterher
								ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
								break;
		case 0x0011://Unklares DAtagramm von Compact - keine LEDs?!
								//Compact bei Absch FBF-Funktionen: 02 00 11 D6 01 00 04 00 CC 00 00 48 03
								//CMD1=CC, Stat1=0, CMD2=0 -> immer gleich ausserer FrameNr und CS egal ob zu- oder Abschaltung, ob weitere Stoe/Absch
								//CommTxString(COM1, "\t RX UnklarCompact 00 11 FBF-Request2??");//
								sFlexTel.FrameNr=DATAN[3];//Framenr
								//fnSendAck(ACK1); nix antworten
								ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
								break;
		case 0x1214://FBF-LEDs und FBF Request von BMZ -> ACK senden
								//CommTxString(COM_DBG, "\t\tRX Flex:");for(i=0;i<CountBuffer;i++)CommTxChar(COM_DBG, DATAN[i]);//
								sFlexTel.FrameNr=DATAN[3];//Framenr
								sFlexTel.FbfLed=0;//init
								sFlexTel.FbfLed |= DATAN[8];// FBF-LED von BMZ
								sFlexTel.FbfLed |= DATAN[7]<<8;// auch FBF-LED SH260728 hinzu
								if((DATAN[4]==0x00)	&& (DATAN[5]==0x00) && (DATAN[6]==0x00)) 	//FBF-Request:00 00 00 -> FBF-Tasten senden noetig be Flex. Compact: T0014
								{
				          //CommTxString(COM1, "\t Tasten-Request");//
									if(ReadyToSendFBF == false) //DM260710 Tasten nur Senden wenn zwischendurch ein gueltiges Telegramm empfangen wurde IFAM Like
										fnSendAck(RET_ACK1);
									else
									{
				          	fnSendAck(RET_ACK2);			//DM260710 IFAM Like
										ToSendFlag |= SEND_BTN;		//FlexFlag.SENDFBF=true;SH250521
				          }
						 			//return; kein LED-Empfang auswerten - aber unten Arr loeschen
								}
								else if((DATAN[4]==0x01)	&& 	(DATAN[6]==0x02)) 				//LED-zustaende von BMZ
								{
									//CommTxString(COM1, "\t FBF-LEDs von BMZ:");CommTxChar(COM1, DATAN[7]);CommTxChar(COM1, DATAN[8]);//
									Process_M_State(sFlexTel.FbfLed);//LED-Zustaende auswerten
									fnSendAck(RET_ACK1);
								}
								//else{CommTxString(COM1, "\t Unklar???");CommTxChar(COM1, DATAN[4]);CommTxChar(COM1, DATAN[6]);}//
								break;
		case 0x1210://Meldung
								//CommTxString(COM1, "\tRX Meldung");//
								//CommTxString(COM_DBG, "\t\tRX Msg:");for(char i=0;i<CountBuffer;i++)CommTxChar(COM_DBG, DATAN[i]);//
								sFlexTel.FrameNr=DATAN[3];//Framenr von BMZ
								RetToSend = RET_ACK1;    //DM260714
								ProzessMeldungFlex();//SH200714 NEU bisher "IstTelFuerFat_Flex()",
								fnSendAck(RetToSend);// Kann ACK1 oder ACK2 sein
								break;
		case 0x1213: //Textupdate von BMZ
								//CommTxString(COM_DBG, "\t\tRX Txt:");for(char i=0;i<CountBuffer;i++)CommTxChar(COM_DBG, DATAN[i]);//
								sFlexTel.FrameNr=DATAN[3];//Framenr
								fnSendAck(RET_ACK1);//DM260714 Texte immer mit ACK1 quitieren Verschiedene IFAM Aufzeichnungen
//								fnSendAck(ACK2);//SH240814 ACK2
								//CommTxString(COM1, "\t RX Text von BMZ");//
								TextFromBmz();	//Update erzeugen
								break;

		case 0x1212://Set Time ACK2 senden
		case 0x0012://bei Compact
								//CommTxString(COM1, "\t RX Uhrzeit BMZ");//
								if(WaitForAck.WaitForCmd==SEND_TMEREQUEST)SendCmdStop();//kommt kein ACK sondern direkt Uhrzeit
								//FirstStart++;//4->5 wieder auf Poll warten
								sFlexTel.FrameNr=DATAN[3];
								sFlexTel.Len=DATAN[6];//Gesamtlen=Len+9
								fnSendAck(RET_ACK2);//SH240814 ACK2
								if(DATAN[4]==0xff && DATAN[5]==0x00 && DATAN[6]==0x07) { //&& DATAN[3]==0x01
									ReadUhrZeit(0);	//ohne Offset: DATAN[8-12]
								}
								break;
		case 0x1211://Summer SH240612
								//CommTxString(COM1, "\t RX Summer=ON?");// BMZ sendet nicht Summer=OFF??
								//02 12 11 <fr> 01 00 04 00 00 00 00 <CS> 03
								sFlexTel.FrameNr=DATAN[3];//Framenr
								fnSendAck(RET_ACK1);
								break;
		default:
								//CommTxString(COM1, "\t RX unklares Datagramm:");for(char i=0;i<25;i++)CommTxChar(COM1, DATAN[i]);//
								if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe
								{
									printDbgStrHex("ERR7852 Telegramm Unbekannt HexString ", (uint8_t *) DATAN, sFlexTel.Len+9);
								}
								fnSendAck(RET_ACK1);//SH240814 einfach bestaetigen?!
								break;
	}


	//fertig abgearbeitet
	memset(DATAN,0,sizeof(DATAN));
	CountDATAN=0;
	if ((sFlexTel.Typ != 0x0100) &&
//		(sFlexTel.Typ != 0x0300) &&
		(sFlexTel.Typ != 0x0300))
	{
		ReadyToSendFBF = true;
	}
}

//***************************************************
//Funktion:	Meldung von BMZ-> umsetzen
//			
//In:		DATAN[] mit Datagramm T1210
//Out:	Meldung SET/RESET	
//Rev:	SH200714
//***************************************************
void ProzessMeldungFlex(void)
{
	unsigned short i;//count DATAN[]
//	unsigned char j;//Count Updateanfrage
//	static unsigned char idxNr=0;//count next updateanfrage SH240612 war nicht initialisiert und nicht static
	//unsigned char cZeichen[3]={0,0,0};//ausgabe DATAN in ASCII
	//char cZeichen[2]={0,0};//Compact angesteuerte AE
	unsigned char cMsgTyp[3]={0,0,0};//0=AL;1=St;2=AB  Kategorien
	unsigned char cZeichen[3]={0,0,0};//ausgabe DATAN in ASCII
	//char szTemp[4]={0,0,0,0}; //LtgNummer im Datagr=Gruppe in BCD
	uint8_t newData;
	uint8_t myTyp;

	InitMsg(&FlexMsg);
	FlexMsg.cDStatus = bMsgIncomplete; //noch kein Textupdate da
	
	sFlexTel.FrameNr=DATAN[3];//FrameNr von BMZ
	sFlexTel.Len		=DATAN[6];// Laenge= itoa(DATAN[6])+9
	//sFlexTel.Typ	=NATAN[1-2] bereits in fnProcFlex
	sFlexTel.Anz		=DATAN[7];//Anzahl der Msg in Datagramm
	sFlexTel.CMD1		=DATAN[8];//CMD1 
	sFlexTel.Stat1 	=DATAN[9];//Status SET/RESET/LED 
	sFlexTel.CMD2		=DATAN[10];//CMD2 
	sFlexTel.GR1		=DATAN[15];//Gr
	sFlexTel.GR2		=DATAN[16];//Gr
	sFlexTel.Mel		=DATAN[17];//Mel
	sFlexTel.Stat2	=DATAN[18];//Kurzschluss/Unterbrechung
	sFlexTel.Min		=DATAN[19];//Minuten    			
	sFlexTel.Std		=DATAN[20];//Stdunden
	sFlexTel.Tag		=DATAN[21];//Tag
	sFlexTel.Mon		=DATAN[22];//Mon
	sFlexTel.CS			=DATAN[24];//CS 

	//CommTxString(COM1, "\tProcessMeldungFlex:");//

	printDbgStrHex("TRC7850 HexString ", (uint8_t *) DATAN, sFlexTel.Len + 9);

	//02 12 10 <Fr> 03 00 01 00 <CS> 03 -> keine derartigen Meldungen(angefragt mit: 02 12 10 <fr> 00 00 01 <Typ> <CS> 03)
	if( (DATAN[4]==0x03) && (DATAN[5]==0x00) && (sFlexTel.Len==0x01) && (sFlexTel.Anz==0x00) )//SH231103
	{
		//Beachte: Normale Msg: 02 12 10 <Fr> 03 00 <len=0x11>... oder //02 12 10 <Fr> 01 00 <len=0x11>... 
		//CommTxString(COM1, "\t Summaryupdate: keine derartige Msg");//
		//Antwort: ACK2
		return;
	}
	//02 12 10 xx 05 00 ... xx 03 -> keine derartigen Meldungen(angefragt mit: 02 12 10 <fr> 00 00 01 <Typ> <CS> 03)
	else if( (DATAN[4]==0x05) && (DATAN[5]==0x00) )//SH231103
	{
		//Flex sendet jede 1:13min -> alle Timer werden alle bgefragt
		//Compact: jede min aber nie dass nix ansteht
		//TODO: merken wie Zustaende: wenn anders al letztes mal sofort alle abfragen? Wenn Typ nicht mehr da diese loeschen: Risiko ich kenne nicht alle Typen!
		//CommTxString(COM1, "\t Summaryupdate von BMZ. Idx=");CommTxChar(COM1, Updateanfragen.idx_to_send);//
		//Antwort: ACK2
		if(sFlexTel.Len==0x00)//keine Msg anstehend
		{
			//AlleMeldungenLoeschen();//02 12 10 <Fr> 05 00 00 <CS> 03 -> len==0 -> keine Msg in BMZ
			ZentralenReset();
//			Updateanfragen.idx_to_send=Anz_Idx_UpdateAnfragen+1;//gibt keine Meldungen - brauche ich nix nachfragen
//DM260608			ReStartTimer(m_TimerUpdateanfragen);//wenn immer neu gestartet wird nie abgefragt
			//CommTxString(COM1, "\t  ->BMZ-RESET -> ALLE LOESCHEN");//
		}
		else//nur Meldungen z.B. Alarme loeschen wenn keine mehr anstehen. Sonst werden geloesch-> bei Update abgefragt->neu erstellt->Summer/Smartryx neu aktiviert
		{
			//CommTxString(COM1, "\tBMZ-RESET -> NUR BESTIMMTE LOESCHEN len:");CommTxChar(COM1, sFlexTel.Len);//
		//0  1  2   3   4  5  6  7  8  9  10 11 12
		//02 12 10 <Fr> 05 00 06 0E 01 08 48 01 0D <CS> 03 //Alles loeschen aber es stehen... an(6Bytes: 0E  01  08 48  01  0D )
		//auch 9,12Bytes etc. moeglich                                                                      Typ Anz ?? Typ Anz ??

			NewRequestAnz = 0;
			memset(NewUpdatesRequests,0,sizeof(NewUpdatesRequests));

			i=7;//die erste Kategorie
			while(i<(sFlexTel.Len+5))//noch ein Typ
			{
				myTyp = DATAN[i];
				switch(myTyp)//markieren welche Art von Msg(AL/ST/AB) nicht geloescht werden duerfen
				{
					case 0x02://alarm SH240312 ALARM ist 02(nicht 01)
					case 0x03: //TAL
											//CommTxString(COM1, ", AL/TAL");//CommTxChar(COM1,DATAN[i]);//
											cMsgTyp[0]=true;//gibt AL
											break;
					case 0x0E://systemstoerung
					case 0x0F://stoerung
					case 0x47://Netzstoerung SH250925
					case 0x48://systemmeldung1
											//CommTxString(COM1, ", Stoe");//CommTxChar(COM1,DATAN[i]);//
											cMsgTyp[1]=true;//gibt ST
											break;
					case 0x14://abschaltung
					case 0x15://systemabschaltung1
					case 0x13://systemabschaltung2(Absch UeE)
					case 0x4F://systemmeldung2 (Deckel
											//CommTxString(COM1, ", Absch");//CommTxChar(COM1,DATAN[i]);/
											cMsgTyp[2]=true;//gibt AB
											break;
					default: //CommTxString(COM1, ", unbek.Typ:");CommTxChar(COM1,DATAN[i]);//unbekannter Typ
										//29 ???
										//50 ???
										//Compact: 07,10, 18, 20, 32, 3a, 46, 47, 51, 52
										break;
				}
				//CommTxString(COM1, "\t Typ gefunden:");CommTxChar(COM1,DATAN[i]);//CommTxChar(COM1,i);//

				switch (myTyp) {
				    case 0x35:				// IFAM ignoriert auch
				    case 0x50:				// IFAM ignoriert auch
				        break;

				    default:
//				        printDbgHex("DBG4100 Podcast Message Type ", myTyp);
				    			NewUpdatesRequests[NewRequestAnz] = myTyp;  // Alle neuen Meldungstype in Zwischenspeicher
				    			NewRequestAnz++;
								break;
				}
				i+=3;//"Typ Anz ??" = 3Byte -> next = DATAN[10] ->DATAN[13]...
			}//while

			newData = false;  //DM260716 Podcast Update Request ueberarbeitet Einzelabfrage nur noch, wenn sich was veraendert hat
			if (NewRequestAnz != OldRequestAnz)	{										       // Anzahl hat sich geaendert
				newData = true;
			}	else if (memcmp(OldUpdatesRequests, NewUpdatesRequests, OldRequestAnz) != 0) { // Inhalt hat sich geaendert
				newData = true;
			}

			if (newData == true) {
    			RetToSend = RET_ACK2;    //DM260715 Wenn es Meldungen gibt, dann mit ACK2 antowrten
				i = 0;
				while (i < NewRequestAnz) {
					myTyp = NewUpdatesRequests[i];
					i++;
					UpdateValueAdd(&Updateanfragen, myTyp);			// Jetzt die Meldungen abfragen
				}
				OldRequestAnz = NewRequestAnz;
				memcpy(OldUpdatesRequests, NewUpdatesRequests, NewRequestAnz);
			}



			ask_for_allg_update = true;
//			Anz_Idx_UpdateAnfragen = idxNr - 1;
//			Updateanfragen.idx_to_send=0;

			//AL/ST/AB sind keine dabei: alle davon loeschen:
			if(cMsgTyp[0]==false) AlarmReset(cMyAdr);
			if(cMsgTyp[1]==false) StoerungReset(cMyAdr, bmzstoerReset); //CommTxString(COM1, "XXXX");}//
			if(cMsgTyp[2]==false) AbschaltungReset(cMyAdr);//CommTxString(COM1, "xxxx");}//
			//CommTxString(COM1, "\t  vorh.Typen nicht loeschen:");CommTxChar(COM1,cMsgTyp[0]);CommTxChar(COM1,cMsgTyp[1]); CommTxChar(COM1,cMsgTyp[2]); //
			//Timer nicht neu starten: alle Timer werden diese Typen abgefragt
		}

		//Updatenfrage starten/weiter
		if(sFlexTel.Len )
		{
/*
			if(Updateanfragen.idx_to_send >= Anz_Idx_UpdateAnfragen )
				Updateanfragen.idx_to_send=0;// gibt welche und nicht gerade beim abfragen: immer von Anfang -> nur bekannte Typen
			//else: grad mitten drin: lassen und weiter machen
		}
		else//len==0 -> keine Msg anstehend
			Updateanfragen.idx_to_send = Anz_Idx_UpdateAnfragen+1;//gibt keine Meldungen - brauche ich nix nachfragen
*/
		}
		return;
	}
	//Normale Msg: 02 12 10 <Fr> 03 00 <len=0x11>... oder //02 12 10 <Fr> 01 00 <len=0x11>...


	//CommTxString(COM1, "\t Meldung CMD1:");/*CommTxChar(COM1,DATAN[1]);CommTxChar(COM1,DATAN[2]);*/CommTxChar(COM1,sFlexTel.CMD1	);//
	/*
	CommTxString(COM1, "\t\tT1210 Msg  :");for(i=0;i<25;i++)CommTxChar(COM1, DATAN[i]);
	CommTxString(COM1,"\t  CMD1 :");CommTxChar(COM1,sFlexTel.CMD1);
	CommTxString(COM1,"\t  CMD2 :");CommTxChar(COM1,sFlexTel.CMD2);
	CommTxString(COM1,"\t  Stat1:");CommTxChar(COM1,sFlexTel.Stat1);
	CommTxString(COM1,"\t  Stat2:");CommTxChar(COM1,sFlexTel.Stat2);
	CommTxString(COM1,"\t  MGr  :");CommTxChar(COM1,sFlexTel.GR1);CommTxChar(COM1,sFlexTel.GR2);
	CommTxString(COM1,"\t  Mel  :");CommTxChar(COM1,sFlexTel.Mel);
	CommTxString(COM1,"\t  Stat2:");CommTxChar(COM1,sFlexTel.Stat2);
	*/
	//CommTxChar(COM1,0x09);///tab
//printDbgHex("TRC1204 ProzessMeldungFlex sFlexTel.CMD1 ", sFlexTel.CMD1);

	switch(sFlexTel.CMD1)
	{
		/*case 0x00://Unklar 02 12 10 xx 03 00 01 00 xx 03
		 *          //                Fr ?? ?? ln An C1
		 *case 0x30	//02 12 10...0x30
		 *case 0x32	//02 12 10...0x32
		 *case 0x2F	//02 12 10...0x2F
		 */


		//Alarm 
		case 0x96:	//bei Compact: (C2=2, S2=81)->Alarm.   auch BFS?!
		case 0x13: //SH230411 hinzu Fa. Pfaettisch FSE(CMD2=0x1E, Stat2=0x81)
		//case 0xF0: Notbetriebsfeuer
							if(sFlexTel.Stat1 == STAT_SET)//SET
							{
								//CommTxString(COM1, "  Alarm set  :");CommTxChar(COM1, DATAN[15]);CommTxChar(COM1,DATAN[16]);CommTxChar(COM1,DATAN[17]);//
								ReadUhrZeit(11);//mit Offset 11
								Make_Meldung(SET_ALARM, sFlexTel.Anz);
							}
							else if(sFlexTel.Stat1 == STAT_RESET) //RESET
							{
								//CommTxString(COM1, "  Alarm reset:");CommTxChar(COM1, DATAN[15]);CommTxChar(COM1,DATAN[16]);CommTxChar(COM1,DATAN[17]);//
								FlexMsg.cModus = RESET_ALARM;  
							 	MakeStandardMelder_Flex_Reset();  
								MsgDelete(FlexMsg, sSrcBmz);
								//Alarme+VA loeschen?!
							}	
							else printDbgLevelHex(DebugBmzIfWarning, "DBG4103 Unklares Alarm-Datagramm Stat1:",sFlexTel.Stat1);//CommTxString(COM1, "  Alarm unklar stat1:");CommTxChar(COM1, sFlexTel.Stat1);//
							break;
		//Voralarm
		case 0x09://SH231024 stand in Beschreibung??
		case 0x98://Voralarm Flex normaler Melder
		case 0x0D://Zweimelderabh
		case 0x0E://Zweigruppenabh
		case 0x57://Voralarm
		case 0x0A://Alarmzwischenspeicherzeit
							//CommTxString(COM1, "  Voralarm");//
							if(sFlexTel.Stat1	== STAT_SET)
							{
								Make_Meldung(SET_VORALARM, sFlexTel.Anz);
							}
							else if(sFlexTel.Stat1 == STAT_RESET)
							{
								FlexMsg.cModus = RESET_VORALARM;
						 		MakeStandardMelder_Flex_Reset();
								//MsgDelete(FlexMsg, sSrcBmz);
								//MsgDeleteSpecial(FlexMsg, sSrcBmz);//SH260915nur Voralarme loeschen!!
								MsgDeleteWithStatus(FlexMsg, sSrcBmz);//SH260917 alternativ if(Melder==0)GruppeReset(NurVoralarm); else NurDieserMelderReset(Voralarm);

							}
							else printDbgLevelHex(DebugBmzIfWarning, "Unklares VA-Datagramm Stat1:",sFlexTel.Stat1);//CommTxString(COM1, "VA unklar stat1:");CommTxChar(COM1, sFlexTel.Stat1);//
							break;
		//Technischer Alarm
		case 0x0c:
							//CommTxString(COM1, "  TechAlarm");//
							if(sFlexTel.CMD2 == STAT_MELDERBEZOGEN || sFlexTel.CMD2 == STAT_GRUPPENBEZOGEN)
							{
								if(sFlexTel.Stat1	== STAT_SET)
									Make_Meldung(SET_TECHALARM, sFlexTel.Anz);//SH230714 TECHALARM
								else if(sFlexTel.Stat1==STAT_RESET)
								{
									FlexMsg.cModus = RESET_TECHALARM;  //SH230714 TECHALARM
							 		MakeStandardMelder_Flex_Reset();
									MsgDelete(FlexMsg, sSrcBmz);
								}
								else printDbgLevelHex(DebugBmzIfWarning, "Unklares TAL-Datagramm Stat1:",sFlexTel.Stat1);//CommTxString(COM1, "TAL unklar stat1:");CommTxChar(COM1, sFlexTel.Stat1);//
							}
							break;

		//case 0x11: Testbetrieb
		//case 0x12: Testalarm			-> TODO SET_REVISION
		//case 0x13: Test Stoerung
		//case 0x15: Einschaltphase
		//case 0x18: Verzoegerung aktiv
		//case 0x19: Verzoegerung laeuft
		//case 0x1A: Erkunden laeuft -> Todo Voralarm??
		//case 0x1C: UeE Rueckmeldung = FW gerufen
		//case 0x1E Revision aktiv
		//case 0x24: PC Diagnose
		//case 0x4E: FW rufen
		//case 0x56: Meldertausch
		//case 0x5C: Akustik ab
		//case 0x5E: Akustik stumm
		//case 0x
		//Stoerung
		case 0x9C:	//Stoerung system/loop "
		case 0x53:	//SH231024 Kopplereingang Kurz/Unt
							//CommTxString(COM1, "  Stoerung ");//
							switch(sFlexTel.CMD2)
							{
								//Melderstoerung
								case 0x02://??
								case 0x84://Gr/Mel
								case 0x1E://SH231024 Kopplereingang
													//CommTxString(COM1, "Melder ");//
													if(sFlexTel.Stat1 == STAT_SET)//SET
													{
														// ReadUhrZeit(11);
														Make_Meldung(SET_STOERUNG, sFlexTel.Anz);
													}
													else if(sFlexTel.Stat1 == STAT_RESET)//RESET
													{
														FlexMsg.cModus = RESET_STOERUNG;  
												 		MakeStandardMelder_Flex_Reset();  
														MsgDelete(FlexMsg, sSrcBmz);
													}	
													break;
								//UeE 	Compact Stoerung AE (Gr=AE-Nr, Stat2=05) Compact SH250127
								case 0x86:	
													//CommTxString(COM1, "Steuergr ");//
													//ProcessStoerungUe(sFlexTel.Stat1,sFlexTel.Stat2);	//(ZUS, Deteil(kurz/unt)
													ProcessFunktionAE(sFlexTel.Stat1, sFlexTel.CMD1, sFlexTel.CMD2);
													break;

								case 0x09://Leitungsstoerung (C1=9c, C2=09)
													//CommTxString(COM1, "\t\t Stoerung Loop1:");CommTxChar(COM1, sFlexTel.CMD1);CommTxChar(COM1, sFlexTel.CMD2);CommTxChar(COM1, sFlexTel.Stat2);//
													ProcessFunktionAE(sFlexTel.Stat1, sFlexTel.CMD1, sFlexTel.CMD2);//SH250602
													//Gr: "01 12" Mel: "00" -> Leitung 112 = ser. Schnittstellle
													break;
								case 0x89://Compact bei "Stoerung EsserbusBasiskarte Seriennummer"
													//CommTxString(COM1, "\t\t Stoerung Loop2:");CommTxChar(COM1, sFlexTel.CMD1);CommTxChar(COM1, sFlexTel.CMD2);CommTxChar(COM1, sFlexTel.Stat2);//
													//02 12 10 C9 01 00 11 01 9C 60 89 00 00 2D 0E 17 04 19 D9 03
													//CMD1=9C, Stat1=60, C2=89, Gr,Mel... gibts nicht
													ProcessStoerungSystem(sFlexTel.Stat1,sFlexTel.CMD1);//ProcessStoerungLoop(sFlexTel.Stat1);
													break;
								default:  //CommTxString(COM1, " Stoerung unklar stat1,CMD2:");CommTxChar(COM1, sFlexTel.Stat1);CommTxChar(COM1, sFlexTel.CMD2);//
													if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe Datagr komplett
													{
														printDbg("§ ","Unklare Stoerung:");//CommTxString(COM1, "\t T1210 A6Msg:");
														for(uint8_t i=0;i<(sFlexTel.Len+9);i++)
														{
															cZeichen[2]=0;//Textende
															itoa(DATAN[i],(char*)cZeichen,16);
															if(strlen((char*)cZeichen)==1)CommTxChar(COM_DBG, 0x30);//fuehrende NULL
															CommTxString(COM_DBG,(char*)cZeichen);//itoa
															//CommTxChar(COM_DBG, 0x20);//leerzeichen
														}
														CommTxChar(COM_DBG,0x0D);
														CommTxChar(COM_DBG,0x0A);
													}
													break;
							}			 
							break;
		case 0x36://Stoerung Akku//SH231024 Akku und netz zusammen: CMD1 wird eh uebertragen
		case 0x37://Stoerung Netz
		case 0x38://Erdschluss//if(sFlexTel.CMD2==0x0a)//Erdschluss  SH231024 raus falls Zuschaltung nicht erkannt?
		//case 0x39: //Stoerung Netzteil
		//case 0x3A: Stoerung Drucker
		//case 0x4C: CPU ausfall
		//case 0x67: BSE Stoerung
		//case 0x68: BSE ausgeloest
		//case 0x69: BSE abgeschaltet
		//case 0xF1: Kurz/Unt. links von Zentrale
		//case 0xF2: Kurz/Unt. rechts von Zentrale
		//case 0xF3: Tln. wurde in Live-Liste eingetragen
		//case 0xF4: keine UserCom fuer Zentrale
							//CommTxString(COM1, "  Systemstoerung");//
							ProcessStoerungSystem(sFlexTel.Stat1,sFlexTel.CMD1);//ProcessStoerungNetzteil(sFlexTel.Stat1,sFlexTel.CMD1);//Zustand, Deteil(37=Netz)
							break;		

		case 0x08://CommTxString(COM1, " Eingang Mainboard");//
							//if(sFlexTel.Stat1==0)CommTxString(COM1, " SET");//
							//else CommTxString(COM1, " RESET");//
							/*
							CommTxString(COM1,"\t  CMD2 :");CommTxChar(COM1,sFlexTel.CMD2);
							CommTxString(COM1,"\t  Stat1:");CommTxChar(COM1,sFlexTel.Stat1);
							CommTxString(COM1,"\t  Stat2:");CommTxChar(COM1,sFlexTel.Stat2);
							CommTxString(COM1,"\t  MGr  :");CommTxChar(COM1,sFlexTel.GR1);CommTxChar(COM1,sFlexTel.GR2);
							CommTxString(COM1,"\t  Mel  :");CommTxChar(COM1,sFlexTel.Mel);
							CommTxString(COM1,"\t  Stat2:");CommTxChar(COM1,sFlexTel.Stat2);
							*/
							//UeE Rueckmeld: Gr=9, Mel=0; CMD2=84; Stat1=0=ausgeloest | Stat1=1=Ruhe, Stat2=0
							break;
							
		//Abschaltung
		case 0xA6://Compact Absch Gruppe(CMD2=84) AE(CMD2=86) Loop(CMD2=09)
		case 0x0F://kam nie?!
							//CommTxString(COM1, "  Abschaltung ");//
//			printDbgHex("TRC1205 ProzessMeldungFlex sFlexTel.CMD2 ", sFlexTel.CMD2);
							switch(sFlexTel.CMD2)
							{
								case 0x02://??
								//case 0x09://UeE?Akustik?
								case 0x84://Compact/Flex Absch. MGr/Mel
								case 0x1E://Kopplereingang
												//CommTxString(COM1, " MGr");//
												if(sFlexTel.Stat1 == STAT_SET)
												{
													Make_Meldung(SET_ABSCHALTUNG, sFlexTel.Anz);
												}
												else if(sFlexTel.Stat1 == STAT_RESET)
												{
													FlexMsg.cModus = RESET_ABSCHALTUNG;
												 	MakeStandardMelder_Flex_Reset();
													MsgDelete(FlexMsg, sSrcBmz);
												}
												break;
								case 0x86://Compact Absch Steuergr
								case 0x09: //Ringleitung:
												//CommTxString(COM1, "\t\t Abschaltung AE/Loop3:");CommTxChar(COM1, sFlexTel.CMD1);CommTxChar(COM1, sFlexTel.CMD2);CommTxChar(COM1, sFlexTel.Stat2);//
												ProcessFunktionAE(sFlexTel.Stat1, sFlexTel.CMD1, sFlexTel.CMD2);//SH250602
											break;
									//case 0x0D = Schnittstelle112 		oder Stat2??
									default: //CommTxString(COM1, " unklar AbschEinsch stat1, CMD2:");CommTxChar(COM1, sFlexTel.Stat1);CommTxChar(COM1, sFlexTel.CMD2);//
												if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe Datagr komplett
												{
													printDbg("§ ","Unklare Abschaltung:");//CommTxString(COM1, "\t T1210 A6Msg:");
													for(uint8_t i=0;i<(sFlexTel.Len+9);i++)
													{
														cZeichen[2]=0;//Textende
														itoa(DATAN[i],(char*)cZeichen,16);
														if(strlen((char*)cZeichen)==1)CommTxChar(COM_DBG, 0x30);//fuehrende NULL
														CommTxString(COM_DBG,(char*)cZeichen);//itoa
														//CommTxChar(COM_DBG, 0x20);//leerzeichen
													}
													CommTxChar(COM_DBG,0x0D);
													CommTxChar(COM_DBG,0x0A);
												}
												break;

							}
							break;


		case 0x17: //compact: C2=86, S2=00) -> Angesteuerte AE (AE-Nr=MGr, Mel=00)				SH250127
		case 0x1E://Revision aktiv - EsserFlex BFS
		case 0x20://Flex Deckel
		case 0x1F://Flex Tastatur
		case 0x21: //Compact Akustik ab/an (allgem)
		case 0x26: //Compact UeE ab/an(allgem)
		case 0x6B: //Compact BFS ab/an (allgem)
		case 0x1C: //Compact UeE ansteuern(allgem)
		case 0x27: //Compact Stoerung UeE allgem
		case 0x28://Akustik Stoerung - Abschaltung UeE allg.(ohne AE-Nummer)??
		//case 0x29 UeE ab
		//case 0x

		case 0x5B://Compact unklar?!
		case 0x15: //Compact Ringltg. Einschaltung...  (CMD2=0x09, Stat1=1, Stat2=0, MGr=0114(BCD), Mel=0, )
							ProcessFunktionAE(sFlexTel.Stat1, sFlexTel.CMD1, sFlexTel.CMD2);//
							break;

		case 0x39://SH231024 Neustart BMZ = alle Msg loeschen
							//Stat1=0x00; CMD2=0x0A; Stat2=0x3D
							ZentralenReset();
							break;				

	//case 0x7E: //lange Meldung ???? ohne Zeit


		case 0x45://02 12 10 12 01 00 11 01 45 01 0A 00 01 00 00 00 00 00 00 22 0F 14 03 19 07 03 Compact bei Stat1: 1=Login | 0=logout
							if(sFlexTel.Stat1==0)
							{
								//CommTxString(COM1, " Compact Login User0(Tast.gesperrt)");//
								ProcessFunktionAE(0x01,0x1F,0x0A);//wie Flex Tatstatur gesperrt
							}
							//else CommTxString(COM1, " Compact Logout User0(Tast.gesperrt)");//

							break;
		case 0x2A://02 12 10 13 01 00 11 01 2A 00 0A 00 01 00 00 00 00 00 00 22 0F 14 03 19 22 03 Vompact bei Login
							if(sFlexTel.Stat1==0)
							{
								//CommTxString(COM1, " Compact Login User1(Tast.frei)");//
								ProcessFunktionAE(0x00,0x1F,0x0A);//wie Flex Tatstatur frei
							}
							//else CommTxString(COM1, " Compact Logout User1(Tast.frei)");//

							break;
		case 0x2B://02 12 10 2D 01 00 11 01 2B 00 0A 00 01 00 00 00 00 00 00 2F 0F 14 03 19 FA 03 Compact Errrichter-Login
							if(sFlexTel.Stat1==0)
							{
								//CommTxString(COM1, " Compact Login User2(Errichter)");//
								ProcessFunktionAE(0x00,0x1F,0x0A);//wie Flex Tatstatur frei
							}
							//else CommTxString(COM1, " Compact Logout User1(Tast.frei)");//

							break;

		default:	
							/*
								CommTxString(COM1, " ##T1210 Unklare Meldg:");
								CommTxString(COM1,"\t   CMD1 :");CommTxChar(COM1,sFlexTel.CMD1);
								CommTxString(COM1,"\t   CMD2 :");CommTxChar(COM1,sFlexTel.CMD2);
								CommTxString(COM1,"\t   Stat1:");CommTxChar(COM1,sFlexTel.Stat1);
								CommTxString(COM1,"\t   Stat2:");CommTxChar(COM1,sFlexTel.Stat2);
								CommTxString(COM1,"\t   MGr  :");CommTxChar(COM1,sFlexTel.GR1);CommTxChar(COM1,sFlexTel.GR2);
								CommTxString(COM1,"\t   Mel  :");CommTxChar(COM1,sFlexTel.Mel);
								CommTxChar(COM1,'\t');
								//bei Rueckst AL: CMD1=5B, CMD2=0A, Stat1=1, Stat2=0, Gr/Mel=0
							*/
								if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe
								{
									printDbg("§  ","Unklare CMD1-Msg:");//CommTxString(COM1, "\t T1210 A6Msg:");
									for(uint8_t i=0;i<(sFlexTel.Len+9);i++)
									{
										cZeichen[2]=0;//Textende
										itoa(DATAN[i],(char*)cZeichen,16);
										if(strlen((char*)cZeichen)==1)CommTxChar(COM_DBG, 0x30);//fuehrende NULL
										CommTxString(COM_DBG,(char*)cZeichen);//itoa
										//CommTxChar(COM_DBG, 0x20);//leerzeichen
									}
									CommTxChar(COM_DBG,0x0D);
									CommTxChar(COM_DBG,0x0A);
								}
							break;
	}
}

//***************************************************
//Funktion:	Textupdate von BMZ empfangen nun beide: nur Text2 bzw. Text1-2
//			
//In:		
//Out:		
//Rev:	SH230713
//***************************************************
void TextFromBmz(void)
{
	// 0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15 16 17 18 19 
	//   T1 T2 Fr                LN ?? \0 Das ist der Text der Grupp \0      CS                  
	//02 12 13 1F 02 00 10 00 00 06 09 00 47 72 75 70 70 65 20 32 34 00 00 A2 03 //Bsp mit IFAM"...00 Text 00 00..."
	//02 12 13 94 02 00 06 00 00 02 01 00                               00 3C 03	//Text leer: "...00 00....
	//02 12 13 68 02 00 0D 00 00 03 08 00 4D 47 20 31 32 33 34 00 DB 03 00 00
	//LN=laufende Nummer=[i] in ArrUpdate[]
	unsigned char i = 0;//Zaehler in DATAN
	unsigned char j = 0;//Zaehler in Text2
	char meldergruppe[12] = {0};
	char meldernummer[4] = {0};
	unsigned char cUpdateNr = DATAN[9]; //==i in ArrUpdate[i]
	//cUpdateNr = (char)LastTextanfrageIdx;//TEST: bei abspielen TRACE immer letzte Anfrage!! weil angefragte nummer != Nummer in Trace!

	struct MELDUNG *pFlexSuchMsg;
	//uint8_t myMsgMode;
	uint8_t isSteuergruppe = false;
	//Gr/Mel aus Anfrage(kommt nicht in diesem Datagramm)
	itoa_0(TextRequests.Request[cUpdateNr].meldergruppe, meldergruppe, 11);
	itoa_0(TextRequests.Request[cUpdateNr].meldernummer, meldernummer, 3);
	strncpy(FlexMsgUpdate.szGruppe, meldergruppe, 11);
	strncpy(FlexMsgUpdate.szMelder, meldernummer, 3);
	/*
	CommTxString(COM1, "\tText empfangen Req,Gr/Mel:");
	CommTxChar(COM1,cUpdateNr );	CommTxChar(COM1, ',');
	CommTxString(COM1,&FlexMsgUpdate.szGruppe[8]);	CommTxChar(COM1, '/');
	CommTxString(COM1,&FlexMsgUpdate.szMelder[1] );
	CommTxString(COM1, "\t TextDatagramm:");for(char i=0;i<CountBuffer;i++)CommTxChar(COM1, DATAN[i]);CommTxChar(COM1, '\t');//
	*/
	if((DATAN[10]==0) && (DATAN[11]==0))//Textanfang-Textende und kein Text dazwischen
	{
		//CommTxString(COM1, " NO TEXT AVAILABLE");//
		TextRequests.Request[cUpdateNr].meldernummer=0xFF;
		TextRequests.Request[cUpdateNr].receive_ok=true;//nicht nochmal anfragen
		return;
	}
	//Meldung suchen
	pFlexSuchMsg = SuchMsg(FlexMsgUpdate,FirstMessage);	//DM260714 nur geprueft ob diese Gruppe/Melder existiert
	if (pFlexSuchMsg==NULL) {
		FlexMsgUpdate.szGruppe[5] = 'A';
		pFlexSuchMsg = SuchMsg(FlexMsgUpdate,FirstMessage);	//DM260714 Jetzt nach Steuergruppe suchen
		isSteuergruppe = true;
	}
	if (pFlexSuchMsg==NULL){//SH261007
		//CommTxString(COM1, " ERROR Meldung nicht gefunden");//
		printDbgLevel(DebugBmzIfWarning, "Warning: Text erhalten aber keine passende Msg:",FlexMsgUpdate.szGruppe);
		return;//Abbruch
	}
	//CommTxString(COM1, "\tText von BMZ:");//
	if(TextRequests.Request[cUpdateNr].meldernummer==0xFF)
	{
		//CommTxString(COM1, " Text lange abgearbeitet:");CommTxChar(COM1, cUpdateNr);CommTxString(COM1, meldergruppe);CommTxChar(COM1, '/');CommTxString(COM1, meldernummer);CommTxString(COM1, "-> return\t");//
		TextRequests.Request[cUpdateNr].meldernummer=0xFF;
		TextRequests.Request[cUpdateNr].receive_ok=true;//nicht nochmal anfragen
		return;//
	}
	else if(pFlexSuchMsg==NULL)
	{
		//CommTxString(COM1, " keine Msg: ");CommTxString(COM1, &FlexMsgUpdate.szGruppe[9]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsgUpdate.szMelder);	CommTxString(COM1, "\t-> return\t");//
		TextRequests.Request[cUpdateNr].meldernummer=0xFF;
		TextRequests.Request[cUpdateNr].receive_ok=true;//nicht nochmal anfragen
		return;// Abbruch
	}
	else if(pFlexSuchMsg->cModus >= RESET_VORALARM )//Loeschmeldung braucht kein Update SH261007
	{
		//CommTxString(COM1, " Msg zu loeschen- nix upzudaten: ");CommTxString(COM1, &FlexMsgUpdate.szGruppe[9]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsgUpdate.szMelder);	CommTxString(COM1, "\t-> return\t");//
		TextRequests.Request[cUpdateNr].meldernummer=0xFF;
		TextRequests.Request[cUpdateNr].receive_ok=true;//nicht nochmal anfragen
		return;// Abbruch
	}
	/*SH261007 raus: wenn Webacc VA->Feuer: VA noch nicht geloescht = vorhanden mit Text
	else if((pFlexSuchMsg->cDStatus & bMsgIncomplete)==0)//Text schon vorhanden
	{
		//FlexMsgUpdate.cDStatus &= ~bMsgIncomplete;???//Update erhalten SH240621
		CommTxString(COM1, " Text bereits vorhanden: ");CommTxString(COM1, &FlexMsgUpdate.szGruppe[9]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsgUpdate.szMelder);CommTxString(COM1, "\t-> return\t");//
		TextRequests.Request[cUpdateNr].meldernummer=0xFF;
		TextRequests.Request[cUpdateNr].receive_ok=true;//nicht nochmal anfragen
		return;//Abbruch
	}
	 */
	//CommTxString(COM1, " hinzu -> MsgUpdate()");//
//	GetLinie5(&FlexMsgUpdate);
	strncpy(FlexMsgUpdate.szText1, pFlexSuchMsg->szText1, 20);//vorbelegt aus gesuchten Msg -> mit Update ueberschreiben
	strncpy(FlexMsgUpdate.szText2, pFlexSuchMsg->szText2, 20);//vorbelegt aus gesuchten Msg -> mit Update ueberschreiben
	FlexMsgUpdate.cModus = pFlexSuchMsg->cModus;
	//myMsgMode = pFlexSuchMsg->cModus;

	fb20(FlexMsgUpdate.szText1);
	fb20(FlexMsgUpdate.szText2);
	if (!DATAN[11])//==0x00
	{
		char szText[34];
		memset(szText,0,sizeof(szText));
		ReplaceUmlautFlex(szText,&(char)DATAN[12], 33);//Umlaute bei TycoAExpert nicht ANSI //SH240603
		//CommTxString(COM1, "\t Text:");CommTxArr(COM1, &DATAN[1],10);//

		i=0; //szText
		j = 0;	//Text

		/*SH261022 "Neuer Standard: Text nur in Zeile2-3
		if(sysconpro_config.TexteNurInZeile2() //Text nur in Text2+3 = Text1 ist fest
			|| (myMsgMode == SET_STOERUNG) || (myMsgMode == SET_SYSTEMSTOERUNG)
			|| (myMsgMode == SET_ABSCHALTUNG)  || (myMsgMode == SET_SYSTEMABSCHALTUNG) ) //STOERUNG und ABSCHALTUNG
		*/
		{
			//CommTxString(COM1, "\t\tnur Text2+3 cModus:");CommTxChar(COM1, FlexMsgUpdate.cModus);//
			//Text1 fest

			if(FlexMsgUpdate.cModus == SET_VORALARM)
				strcpy(&FlexMsgUpdate.szText1[9], s_voralarm_12[currentLanguage]);//SH230713 erst ab Zeichen 9 sonst Gr/Mel weg
			if(FlexMsgUpdate.cModus == SET_ALARM)
				strcpy(&FlexMsgUpdate.szText1[9], s_feuer_12[currentLanguage]);
			if(FlexMsgUpdate.cModus == SET_TECHALARM)
				strcpy(&FlexMsgUpdate.szText1[9], s_techalarm_12[currentLanguage]);
			if((FlexMsgUpdate.cModus == SET_STOERUNG) || (FlexMsgUpdate.cModus == SET_SYSTEMSTOERUNG) )
				strcpy(&FlexMsgUpdate.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG));
			if((FlexMsgUpdate.cModus == SET_ABSCHALTUNG) || (FlexMsgUpdate.cModus == SET_SYSTEMABSCHALTUNG) )
				strcpy(&FlexMsgUpdate.szText1[9], get_s_abschaltung(LEN_12));
			if(FlexMsgUpdate.cModus == SET_BFSTEUERUNG)//SH261022 hinzu
				strcpy(FlexMsgUpdate.szText1, get_s_aktivierung(LEN_21));

//Text2:
			i=0; //szText
			if (isSteuergruppe == true)
				j = 20;	// Text in die dritte Zeile
			else
				j = 0;	// Text in Zeile 2 und 3

			while((szText[i] != 0x00) && (szText[i] != 0x03))//SH240612 nach len geht nicht weil inzwischen schon ACK o.ae.
			{
				if (j < 20)//SH240612 ab Zeichen[12...31] in Text2
					FlexMsgUpdate.szText2[j] = szText[i];	//Text2
				else if(j<40)
					FlexMsgUpdate.szText3[j - 20] = szText[i];	//Text3
				i++;
				j++;
			}
			if (j < 20)
				FlexMsgUpdate.szText2[j] = 0x00;//Textende
			else
				FlexMsgUpdate.szText3[j - 20] = 0x00;//Textende
			fb20(FlexMsgUpdate.szText1);
			fb20(FlexMsgUpdate.szText2);
			fb20(FlexMsgUpdate.szText3);
		}
		/*SH261022 "Neuer Standard: Text nur in Zeile2-3
		else// AL && wenn Text in Zeile1+2+3: H261022 "Neuer Standard: Text nur in Zeile2-3
		{
			i=0; //szText
			j = 0;	//Text
			if(FlexMsgUpdate.cModus == SET_VORALARM)
			{
				strcpy(&FlexMsgUpdate.szText1[9], "VA ");//SH230713 voranstellen
				j+=3;
			}
			if(FlexMsgUpdate.cModus == SET_TECHALARM)
			{
				strcpy(&FlexMsgUpdate.szText1[9], "TAL ");//SH230713 voranstellen
				j+=4;
			}
			//CommTxString(COM1, "\t\tText in 1+2+3 cModus:");CommTxChar(COM1, FlexMsgUpdate.cModus);//CommTxString(COM1, &DATAN[i]);
			while((szText[i] != 0x00) && (szText[i] != 0x03))//SH240612 nach len geht nicht weil inzwischen schon ACK o.ae.
			{
				if (j < 11)
					FlexMsgUpdate.szText1[9 + j] = szText[i];	//Text1
				else if (j < 31)//SH240612 ab Zeichen[12...31] in Text2
					FlexMsgUpdate.szText2[j - 11] = szText[i];	//Text2
				else if(j<51)
					FlexMsgUpdate.szText3[j - 31] = szText[i];	//Text3
				i++;
				j++;		
			}

			//unbenutzte = Leerzeichen
			fb20(FlexMsgUpdate.szText1);
			fb20(FlexMsgUpdate.szText2);
			fb20(FlexMsgUpdate.szText3);

		//kein AL bzw. nicht aktiviert: Text nur in Text2 - Text1 ist fest
		}
	*/

	}//Textanfang
	//else: ERROR: kein Textanfang?!	
	
	//Abgearbeitet:
	SetByte(&FlexMsgUpdate.cDStatus, bMsgIncomplete, OFF);//Update da in Suchnachricht
	//FlexMsgUpdate.cDStatus &= ~bMsgIncomplete;//Update erhalten SH240621 -> cDStatus wird mit uebernommen
	TextRequests.Request[cUpdateNr].meldernummer = 0xFF;//unguelti/abgearbeitet
	TextRequests.Request[cUpdateNr].receive_ok    = true;//abgearbeitet
	TextRequests.Request[cUpdateNr].num_tries = 0;//SH261007
	TextRequests.Request[cUpdateNr].on_time_to_send=0xFFFF;//groessr als short = nie SH261007

	//Update Msg:
	MsgUpDate(FlexMsgUpdate, sSrcBmz);
	/*
	  CommTxString(COM1, "\tGruppe:");CommTxString(COM1, FlexMsgUpdate.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsgUpdate.szMelder);//
	  CommTxChar(COM1, '\t');CommTxString(COM1, FlexMsgUpdate.szText1);//
	  CommTxChar(COM1, '\t');CommTxString(COM1, FlexMsgUpdate.szText2);//
	  CommTxChar(COM1, '\t');CommTxString(COM1, FlexMsgUpdate.szText3);//
 */
	InitMsg(&FlexMsgUpdate);
	return;
}

//*****FBF LED/Tasten*****


//***************************************************
//Funktion:	FBF-LED von BMZ
//			
//In:		
//Out:		
//Rev:	CK <2020
//SH260729 FBFState nun 16Bit (ev. zzgl. "Brandschutzeinrichtung aktiv")
//***************************************************
void Process_M_State(unsigned short FBFNewState)
{ 	
	static unsigned short FBFOldState=0x00C0;//LEDs Init: nur die unklaren=an
	/*FBFStat 16Bit: ??? ??? ??? ??? | unk1 BSE ??? ??? || ??? ??? BMZr BFSab | Loe AkAb UEab UEausg
	*
	* unk1 kommt nach BMZrueckstellen egal ob von FBF oder BMZ
	* BSE = Brandschutzeinrichtung ausgelöst (ist aber nicht Löschanlage?! IFAM geht auch nicht LED am FBF an)
	*/
	//Akustik ab/an; BFS ab/an, UEE ab/an NUR aus LEDs : Flex kommen untersch. Befehle wenn UEE  ueber TAste/Deckel etc abgeschaltet-> unzuverlaessig Zuschaltung!
	//ProcessFunktionAE(cStat1, cCmd1, cCmd2)

	if (FBFNewState != FBFOldState)
	{
		//CommTxString(COM1, "\tneue LED schalten:");CommTxChar(COM1, cFBF);//
		if ((FBFNewState & 0x0004) && !(FBFOldState & 0x0004)) {
			FBFLed2Arr(LED_Akustik, tLED_ON);
			AbschaltungFbfFunktionen(LED_Akustik, tLED_ON);//SH250223 Msg aus LED
			FBFOldState |= 0x0004;
		}		
		if (!(FBFNewState & 0x0004) && (FBFOldState & 0x0004)) {
			FBFLed2Arr(LED_Akustik, tLED_OFF);
			AbschaltungFbfFunktionen(LED_Akustik, tLED_OFF);//SH250223 Msg aus LED
			FBFOldState &= ~0x0004;
		}	
		if ((FBFNewState & 0x0002) && !(FBFOldState & 0x0002)) {
			FBFLed2Arr(LED_UE_Ab, tLED_ON);
			AbschaltungFbfFunktionen(LED_UE_Ab, tLED_ON);//SH250223 Msg aus LED
			FBFOldState |= 0x0002;
		}		
		if (!(FBFNewState & 0x0002) && (FBFOldState & 0x0002)) {
			FBFLed2Arr(LED_UE_Ab, tLED_OFF);
			AbschaltungFbfFunktionen(LED_UE_Ab, tLED_OFF);//SH250223 Msg aus LED
			FBFOldState &= ~0x0002;
		}				
		if ((FBFNewState & 0x0010) && !(FBFOldState & 0x0010)) {
			FBFLed2Arr(LED_Brandfall, tLED_ON);
			AbschaltungFbfFunktionen(LED_Brandfall, tLED_ON);//SH250223 Msg aus LED
			FBFOldState |= 0x0010;
		}		
		if (!(FBFNewState & 0x0010) && (FBFOldState & 0x0010)) {
			FBFLed2Arr(LED_Brandfall, tLED_OFF);
			AbschaltungFbfFunktionen(LED_Brandfall, tLED_OFF);//SH250223 Msg aus LED
			FBFOldState &= ~0x0010;
		}					
		if ((FBFNewState & 0x0001) && !(FBFOldState & 0x0001)) {
			FBFLed2Arr(LED_UE_Ausg, tLED_ON);
			FBFOldState |= 0x0001;
		}		
		if (!(FBFNewState & 0x0001) && (FBFOldState & 0x0001)) {
			FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
			FBFOldState &= ~0x0001;
		}																				
		if ((FBFNewState & 0x0020) && !(FBFOldState & 0x0020)) {
			FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
			FBFOldState |= 0x0020;
		}		
		if (!(FBFNewState & 0x0020) && (FBFOldState & 0x0020)) {
			FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
			FBFOldState &= ~0x0020;
		}
		if ((FBFNewState & 0x0008) && !(FBFOldState & 0x0008)) {
			FBFLed2Arr(LED_LoeschAnlage, tLED_ON);
			FBFOldState |= 0x0008;
		}		
		if (!(FBFNewState & 0x0008) && (FBFOldState & 0x0008)) {
			FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
			FBFOldState &= ~0x0008;
		}
		/*
		//SH260729 "Brandschutzeinrichtung aktiviert" nun DATAN[7]&0x04																			// nicht Löschanlage FBF LED?!
		if((FBFNewState & 0x0400) && !(FBFOldState & 0x0400))
			{
				FBFLed2Arr(LED_LoeschAnlage, tLED_ON);
				FBFOldState |= 0x0400;
				return;
			}
		if(!(FBFNewState & 0x0400) && (FBFOldState & 0x0400))
			{
				FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
				FBFOldState &= ~0x08;
				return;
			}
		*/

	}	
}		
//***************************************************
//Funktion:	FBF zur BMZ
//			
//In:		ArrFBFData
//Out:	FBF_State, SENDFBF=true	
//Rev:	CK <2020
//***************************************************
void ProcessTasteFBF(void)
{
	uint8_t OutElement;
	uint8_t OutState;
	static uint8_t FBF_State_old=0xFF;

	if (NewFBF4BMZ(&OutElement, &OutState))
	{
		//FlexFlag.SENDFBF = true;//alle ausser Buzzer
		//CommTxString(COM1, "\t     Flex Taste Arr->BMZ: ");//
		switch (OutElement)
		{
			case Taste_Brandfall:
													//CommTxString(COM1, "BFS ");//
													if (OutState == T_DOWN)
														FBF_State |= 0x01;
													else
														FBF_State &= ~0x01;
													ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
													break;
			case Taste_UE_Ab:
													//CommTxString(COM1, "UEab ");//
													if (OutState == T_DOWN)	{
														FBF_State |= 0x02;
														UE_ABGESCHALTET = 1;
													} else {
														FBF_State &= ~0x02;
														UE_ABGESCHALTET = 0;
													}
													ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
													break;
			case Taste_UE_Pruefen:
													//CommTxString(COM1, "UEpruef ");//
													if (OutState == T_DOWN)
														FBF_State |= 0x04;
													else
														FBF_State &= ~0x04;
													ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
													break;
			case Taste_Akustik:
													//CommTxString(COM1, "Akustik ");//
													if (OutState == T_DOWN)
														FBF_State |= 0x10;
													else
														FBF_State &= ~0x10;
													ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521
													break;
			case Taste_BMZ_Rueck:
													if (OutState == T_DOWN)
													{
														//CommTxString(COM1, "BMZr ");//
														FBF_State |= 0x08;
														ToSendFlag |= SEND_BTN;//FlexFlag.SENDFBF=true;SH250521 //jetzt senden dass gedrueckt - wenn gesendet: dass losgelassen
													}
													//else: loslassen nix tun
													break;
			case Taste_Summer_Ab:
													if (OutState == T_DOWN && sysconpro_config.SummerAbZurBMZSenden() )
														ToSendFlag |= SEND_BUZZER;//FlexFlag.BUZZER=true;//anderes Datagramm daher separat SH250530
													//CommTxString(COM1, "SummerAb ");//
													summer_pressed(); //SH250821 lokal
													break;
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			default							:
													//CommTxString(COM1, "Unbekannte Taste:");CommTxChar(COM1, OutElement);CommTxChar(COM1, OutState);//
													break;
		}
		//if (OutState == T_DOWN) CommTxString(COM1, "DOWN");//
		//else CommTxString(COM1, "UP");//

		//nur wenn geaendert senden SH251121
		if(FBF_State_old == FBF_State)
			ToSendFlag &= ~SEND_BTN;
		FBF_State_old = FBF_State;


	}
}

//*****HILFSFUNKTIONEN*****
//***************************************************
//Funktion:	Daten cBuffer->DATAN kopiern und ersetzen
//			1bf1 ->02; 1bf2->03; 1b1b->1b
//In:		DATA[]
//Out:		DATAN[]
//Ver2 SH200626 datenersetzen in ProcessBMZ entfaellt und kein DATA[] mehr
//***************************************************
void fnReplaceCharIn(void)
{
	//cBuffer -> DATAN kopieren und 
	
	uint16_t i = 0;
	CountDATAN = 0;
	
	for (i = 0; i < CountBuffer; i++)
	{
		if (cBuffer[i] != 0x1b)
			DATAN[CountDATAN++] = cBuffer[i];
		else {//==0x1b
       if ((i + 1) >= CountBuffer)  {
          break;                         //Problem letztes Zeichen ist ein 0x1b nichts machen es gibt kein i + 1 Zeichen
       }
			switch(cBuffer[i+1]) {
				case 0xf1:	
					DATAN[CountDATAN++]=0x02;//...1bf1 -> 02
					i++; 
					break;
				case 0xf2:
					DATAN[CountDATAN++]=0x03;//...1bf2 -> 03
					i++; 						
					break;
				case 0xf3:
					DATAN[CountDATAN++]=0x1b;//...SH hinzu 1bF3=1b in Framenummer?! ((1bf3=1c in Len?????))
					i++; 						
					break;
				case 0x1b:
					DATAN[CountDATAN++]=0x1b;//...1b1b -> 1b ????gibts das??
					i++; 						
					break;
				default: //ERROR was ist: f4, f5,...
					break;
			}
		}
	}
//	printDbgLevel(DebugBmzIfInfo, "DATAN ", "wurde escaped");
}
//***************************************************
//Funktion:	cSendArray -> cOutBuffer kopierenmit ersetzten Zeichen
//			02->1bf1; 03->1bf2; 1b->1bf3
//In:		cSendArray, len (Framenummer bereits eingesetzt)
//Out:		cOutBuffer[], Return: Laenge cOutBuffer
// SH200820 Version1
//SH250122 Version 2 FrNr und cs uebergeben und hier erst einfuegen
//***************************************************
//unsigned char fnReplaceCharOut(unsigned char cSendArray[], unsigned char len)
unsigned char fnReplaceCharOut(unsigned char cSendArray[], unsigned char FrNr, unsigned char cs,unsigned char len)
{
	unsigned char i = 0; //Zaehler cSendArray
	unsigned char nextChar=0;//SH250122 nicht Orginalarray zerstoeren
	memset(cOutBuffer, 0, sizeof(cOutBuffer));

	cOutBuffer[0] = 0x02;//erstes Zeichen fest
	cCountOut = 1;
	//CommTxString(COM1, "\tSendFrNr5:");CommTxChar(COM1, FrNr);//
	//CommTxString(COM1, "\tSendCS   :");CommTxChar(COM1, cs);//
	//CommTxString(COM1, "\tSendlen  :");CommTxChar(COM1, len);//

	if(FlexDebug)//Debug Send ohne escapen:
	{
		CommTxString(COM_DBG, "\tTX Frame:");
		for (i = 0; i < (len - 1); i++)
			{
				if(i==3) 							CommTxChar(COM_DBG, FrNr);//SH250122 nicht Orginalarray zerstoeren: erst hier einfuegen
				else if (i==(len-2)) 	CommTxChar(COM_DBG,cs);
				else									CommTxChar(COM_DBG,cSendArray[i]);
			}
		CommTxChar(COM_DBG,0x03);
	}



	for (i = 1; i < (len - 1); i++)
	{
		if(i==3) 							nextChar=FrNr;//SH250122 nicht Orginalarray zerstoeren: erst hier einfuegen
		else if (i==(len-2)) 	nextChar=cs;
		else									nextChar=cSendArray[i];
		switch (nextChar)
		{
			case 0x02:	
				cOutBuffer[cCountOut++] = 0x1b;//...1bf1 -> 02
				cOutBuffer[cCountOut++] = 0xf1;
				break;
			case 0x03:	
				cOutBuffer[cCountOut++] = 0x1b;//...1bf2 -> 03
				cOutBuffer[cCountOut++] = 0xf2;
				break;
			case 0x1b:	
				cOutBuffer[cCountOut++] = 0x1b;//...1bf3 -> 1b
				cOutBuffer[cCountOut++] = 0xf3;
				break;
			default: 
				cOutBuffer[cCountOut++] = nextChar;
				break;
		}	
	}
	//CommTxString(COM1, "\tEndezeichen:");CommTxChar(COM1, cCountOut);//
	cOutBuffer[cCountOut++] = 0x03;//letztes Zeichen fest
	return cCountOut;
}

//***************************************************
//Funktion:	normale AL/ST/AB ruecksetzen: Gr/Mel aus Datagramm
//			
//In:		DATAN[]
//Out:	FlexMsg	
//Rev:	CK <2020
//***************************************************
void MakeStandardMelder_Flex_Reset(void)       
{
	char szText[6];
	// Meldegruppe Datagramm 2xchar -> Union->int
	uint16_t myGrp=0;	 // Gruppen Nummer
	uint8_t myMel=0;

	myGrp = ((uint16_t)DATAN[15] << 8) | DATAN[15 + 1];
	memset(szText, 0, sizeof(szText)); //szText mit NULL fuellen
	itoa(myGrp, szText, 10) ;//Union Mgr->szText
	strncpy(FlexMsg.szGruppe,"00000000000",11);//SH240620 11stellig
	FlexMsg.szGruppe[11]='\0';
	strcpy(&FlexMsg.szGruppe[11-strlen(szText)], szText);//fuer SuchMsg muss 11stellig!

	//Melder
	//strcpy(FlexMsg.szMelder, (char *)s_melder_000); 					// Immer ganze Gruppe SH260917 ersetzt mit Meldernummer
	memset(szText,0,sizeof(szText));
	myMel=DATAN[17];
	itoa_3(myMel,szText);
	strncpy(FlexMsg.szMelder,szText,3);

	//CommTxString(COM1, "\t\tMeldung:");CommTxString(COM1, &FlexMsg.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
}    
    
//***************************************************
//Funktion:	Meldung erstellen
//			
//In:		cModus(nach CMD1), Gruppennr DATAN[cDataStelle]
//Out:		
//Rev:	CK <2020
//***************************************************
unsigned char MakeStdMld(unsigned char cModus, unsigned char cDataStelle)//Stelle in Datagramm mit Gruppe
{
	uint16_t cMel;				//Meldernummer aus Datagramm
	char szText[6];			//Zwischenspeicher itoa
	char szText_copy[6];//Gruppe Zwischenspeicher zum suchen EsserCompact
	// Meldegruppe Datagramm 2xchar -> Union->int

	uint16_t myGrp;	 // Gruppen Nummer

	struct MELDUNG *pFlexSuchMsg;
	char twelve_char_szGruppe[12] = {0};
	memset(twelve_char_szGruppe, '0', 11);
	//CommTxString(COM1, "\tMakeStdMld():");//

	//Uhrzeit
	ReadUhrZeit(cDataStelle - 4);// Index, in dem die Minute steht

	//cModus
	FlexMsg.cModus = cModus;  

	//Gruppe
	memset(szText, 0, sizeof(szText));
//	mg.MGInt = (DATAN[cDataStelle] << 8) + DATAN[cDataStelle + 1];
	myGrp = ((uint16_t)DATAN[cDataStelle] << 8) | DATAN[cDataStelle + 1];
	itoa(myGrp, szText, 10) ;
	strcpy(szText_copy, szText);//Zwischenspeicher fuer Compact
    strncpy(FlexMsg.szGruppe,"00000000000",11);//SH240620 11stellig
    FlexMsg.szGruppe[11]='\0';
	strcpy(&FlexMsg.szGruppe[11-strlen(szText)], szText);//fuer SuchMsg muss 11stellig!
	//CommTxString(COM1, "\t Gruppe:");CommTxString(COM1, FlexMsg.szGruppe);//
	//CommTxString(COM1, "\t szText:");CommTxString(COM1, szText);//
	//Melder	
	memset(szText,0,sizeof(szText));
	cMel=DATAN[cDataStelle+2];
	itoa_3(cMel,szText);
	strncpy(FlexMsg.szMelder,szText,3);
  //CommTxString(COM1, "\t MakeStdMld()");//CommTxChar(COM1, FlexMsg.cModus);CommTxString(COM1, FlexMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//

  if( (FlexMsg.cModus==NOTHING) || (!strncmp(FlexMsg.szGruppe, "00000000000", 11) && !strncmp(FlexMsg.szMelder, "000", 3)) )
  {
  	//if(FlexMsg.cModus==NOTHING) CommTxString(COM1, " return false: NOTHING");//
  	//else CommTxString(COM1, " return false: NOGROUP");//
  	return false;//ungueltig(noch)
  }

  pFlexSuchMsg = SuchMsg(FlexMsg, FirstMessage);//alle in einer Liste

  //Compact schickt erst EinzelAlarm dann Gruppenalarm: diesen ignorieren wenn Einzelalarm vorhanden
  if( (cModus == SET_ALARM) && (EsserCompact) && (pFlexSuchMsg!=NULL))
  {
  	//Such Msg -> schauen ob Gruppenmeldung auf einzelmeldung sonst neu erstellen
  	if(!strncmp(FlexMsg.szMelder,"000",3) && strncmp(pFlexSuchMsg->szMelder,"000",3) ) //Gruppenmeldung aber Einzelmeldung Vorhanden
  	{
  		//CommTxString(COM1, " -> ABBRUCH Gibt EinzAl");//
  		return false;//Abbruch: gibt schon Einzelmeldung
  	}
  }
	if (pFlexSuchMsg==NULL)   //Msg gibts noch nicht
	{
		//CommTxString(COM1, " -> Text anzufordern: ja,Msg neu:");	CommTxString(COM1, &FlexMsg.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
		//CommTxString(COM1, "\t Insert NEUE Textanfrage");
		InsertNewTextRequest(myGrp, (unsigned char)cMel, DATAN[cDataStelle - 7], DATAN[cDataStelle - 5], 0x02);
		SetByte(&FlexMsg.cDStatus, bMsgIncomplete, ON);//Update anzufordern
	}
	else if(pFlexSuchMsg->cDStatus&bMsgIncomplete )  //Msg Flag gesetzt dass Text noetig
	{
		//CommTxString(COM1, " ->Text anzufordern: ja,Text fehlt noch");CommTxString(COM1, &FlexMsg.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
		//CommTxString(COM1, "\t Insert BEKANNTE Textanfrage");
		InsertNewTextRequest(myGrp, (unsigned char)cMel, DATAN[cDataStelle - 7], DATAN[cDataStelle - 5], 0x02);//Gr, Mel, CMD1
		SetByte(&FlexMsg.cDStatus,bMsgIncomplete,ON);//ist schon ON
	}
	else//Msg mit Text bereits da...weiter. Mehrfach AddMsg() ist egal
	{
		//SetByte(&FlexMsg.cDStatus,bMsgIncomplete,OFF); SH261007 doch anfordern falls Status wechselt: VA->AL
		//CommTxString(COM1, "->Text da aber trotzdem anfordern: schon da:");CommTxString(COM1, &FlexMsg.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
		InsertNewTextRequest(myGrp, (unsigned char)cMel, DATAN[cDataStelle - 7], DATAN[cDataStelle - 5], 0x02);//Gr, Mel, CMD1
		SetByte(&FlexMsg.cDStatus,bMsgIncomplete,ON);//noch unkomplett
	}

	Format5_2(&FlexMsg);
	//Text1 schon mal vorbelegen SH250709
	if(FlexMsg.cModus == SET_VORALARM)
		strcpy(&FlexMsg.szText1[9], s_voralarm_12[currentLanguage]);//SH230713 erst ab Zeichen 9 sonst Gr/Mel weg
	if(FlexMsg.cModus == SET_ALARM)
		strcpy(&FlexMsg.szText1[9], s_feuer_12[currentLanguage]);
	if(FlexMsg.cModus == SET_TECHALARM)
		strcpy(&FlexMsg.szText1[9], s_techalarm_12[currentLanguage]);
	if((FlexMsg.cModus == SET_STOERUNG) || (FlexMsg.cModus == SET_SYSTEMSTOERUNG) )
		strcpy(&FlexMsg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG));
	if((FlexMsg.cModus == SET_ABSCHALTUNG) || (FlexMsg.cModus == SET_SYSTEMABSCHALTUNG) )
		strcpy(&FlexMsg.szText1[9], get_s_abschaltung(LEN_12));
	if(FlexMsg.cModus == SET_BFSTEUERUNG)//SH261022 hinzu
		strcpy(FlexMsg.szText1, get_s_aktivierung(LEN_21));

	fb20(FlexMsg.szText1);
	fb20(FlexMsg.szText2);
	fb20(FlexMsg.szText3);

	if (myGrp > 9999 || cMel > 99 || NULL==strncmp(FlexMsg.szGruppe,"00000000000",11) )//SH250423 wenn null
	{
		//CommTxString(COM1, " return false");//
		return false;//ungueltig
	}
	else
	{
		//CommTxString(COM1, " return true");//
		//CommTxString(COM1, "\t\tGruppe:");CommTxString(COM1, FlexMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
		//CommTxChar(COM1, '\t');CommTxString(COM1, FlexMsg.szText1);//
		return true;//gueltige Meldung erstellen
	}
}
//***************************************************
//Funktion:	Verarbeitung mehrere Msg in einem Datagramm
//			
//In:		cModus nach CMD1, Anz d Msg aus Datagramm
//Out:	MsgAdd()	
//Rev:	CK <2020
//***************************************************
void Make_Meldung(unsigned char cModus, unsigned char Anzahl)
{
	//Datagr: 
	//<02> T1 T2 Fr ?? ?? Le An |: C1 S1 C2 ?? ?? ?? ?? Grupp Me S2 Mi St Ta Mo <0xFF> :| CS <03>
	//  0   1  2  3  4  5  6  7     8  9 10 11 12 13 14 15 16 17 18 19 20 21 22    23
	//                             24 25 26 27 28 29 30 31 32 33 34 35 36 37 38    39
	//                             40 41 42 43 44 45 46 47 48 49 50 51 52 53 54    55
	//                             56 57 58 59 60 61 62 63 64 65 66 67 68 69 70    71
	
	uint16_t i;//Anzahl
	//uint16_t ret=0;
	//uint16_t i,p1;//Anzahl
	char szText[6];
	
	memset(szText,0,sizeof(szText));
	
	//Anzahl=sFlexTel.Anz;//DATAN[7];//Anzahl der Meldungen
	
	//CommTxString(COM1,"\t MakeMeldung()");
	
	for(i=0;i<Anzahl;i++)//wenn Mehrere Msg in einem Datagramm
	{
		if(MakeStdMld(cModus,8+7+(i*16)))//;Modus und Stelle mit Gruppe
		{
			//SetByte(&FlexMsg.cDStatus, bMsgIncomplete, ON); 		In MakeStdMld gemacht
			MsgAdd(FlexMsg,sSrcBmz);													// Add kann mehrfach	- wenn Msg schon da uebernimmt Bit nicht!
			//if(ret)CommTxString(COM1, "\t MakeMeldung() MsgAdd erstellt");	//
			//else CommTxString(COM1, "\t MakeMeldung() MsgAdd nicht erstellt\t");//
			//-> return false wenn Msg schon da/aussserhalb Filter...
		}
		//else CommTxString(COM1, " ->Make_Meldung: nix add");//
	}
}
//***************************************************
//Funktion:	StUNetz/Akku als Meldung erstellen/loeschen (Stat1, CMD1)
//
//In:	ZUS=0x00=SET	
//Out:	MsgAdd / MsgDelete	
//Rev:	SH200612
//***************************************************
void ProcessStoerungSystem(unsigned char cStat1, unsigned char cCmd1)
{
	unsigned char i=0;
	char abgearbeitet=0;//SH240723
	uint8_t arr_NULL[]={0,0,0,0,0,0,0,0,0,0,0};
	/*
	char szText[6];	//Zwischenspeicher itoa
	union //Meldegruppe Datagramm 2xchar ->Union->int
	{
		unsigned char MGArray[2];//2x char
		uint16_t MGInt;			 //int
	} mg;
	 */
	while(sFlexTel.Anz-abgearbeitet)//SH240723
	{
	
		InitMsg(&FlexMsg);
		i=0;
		if(abgearbeitet)//dies ist nicht erste Msg
		{
			i=abgearbeitet*16;//DATAN[7+n*16]=0xFF
			while( (i<CountDATAN) && (DATAN[i]!=0xFF) )i++;//next Msg nach 0xFF
			if(i>(CountDATAN-17))return;//da passt nix mehr rein ->Ende immer: DATAN[7+n*16]=0xFF
			cStat1			= DATAN[i+2];
			cCmd1				= DATAN[i+1];
			sFlexTel.GR1= DATAN[i+8];
			sFlexTel.GR2= DATAN[i+9];
		}
	
		//Melder
		strcpy(FlexMsg.szMelder, (char *)s_melder_000);
		//Text1
		strcpy(FlexMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));

		//CommTxString(COM1, "\t Systemstoerung:");CommTxChar(COM1, sFlexTel.CMD1);CommTxChar(COM1, sFlexTel.CMD2);CommTxChar(COM1, cStat1); CommTxChar(COM1, sFlexTel.Stat2);//

		//SH231024 immer gleiche Gruppe -> kann nicht 2 verschiedene aber wenn OK = alle geloescht untersch Stat2???
		if((cCmd1 == 0x36) || (cCmd1 == 0x37) || (cCmd1 == 0x38) )// Stoerung Akku, Netz, Erdschluss
		{
			//CommTxString(COM1," Akku/Netz/Erd");//
			strcpy(FlexMsg.szGruppe,"000000SAKNE");
			//cDeteil==0x37;ZUS=0x00 wenn Netz >30sec
			//cDeteil==0x36;ZUS=0x03 wenn Netz >5min
			//cDeteil==0x37;ZUS=0x01 Netz wieder OK
			//cDeteil==0x38;ZUS=0x00 Erdschluss
			//cDeteil==0x38;ZUS=0x01 Erdschluss OK
	
			//Text2
			if(cCmd1 == 0x36) //Batt
				strcpy(FlexMsg.szText2, (char *)s_batterie[currentLanguage]);
			if(cCmd1 == 0x37) //Netz
				strcpy(FlexMsg.szText2, (char *)s_netz[currentLanguage]);
			if(cCmd1 == 0x38) //Erdschluss
				strcpy(FlexMsg.szText2, get_s_erdschluss());
			fb20(FlexMsg.szText2);
		}
		else if( ((cCmd1 == 0x9C) && (sFlexTel.CMD2==0x09)) ) //Loop stoerung Flex/Compact
					//|| ((cCmd1 == 0x9C) && (sFlexTel.CMD2==0x09)) Compact anders?
		{
			//CommTxString(COM1," Loop");//
			//strcpy(FlexMsg.szGruppe, (char *)s_gruppe_stoerung_loop);
			strcpy(FlexMsg.szText2,"LOOP                ");
			//Loop-Nummer in MGr in BCD: 0x0113 = 113 => geht nicht MakeStdMld(NOTHING, 15)!!
			FlexMsg.szText2[5]= sFlexTel.GR1+0x30;//hunderter
			FlexMsg.szText2[6]= (sFlexTel.GR2>>4)+0x30;
			FlexMsg.szText2[7]= (sFlexTel.GR2 & 0x0F)+0x30;
			FlexMsg.szGruppe[8]=FlexMsg.szText2[5];
			FlexMsg.szGruppe[9]=FlexMsg.szText2[6];
			FlexMsg.szGruppe[10]=FlexMsg.szText2[7];
			FlexMsg.szGruppe[8]='L';
		}
		else
		{
			//CommTxString(COM1," ERR unbekannt CMD1:");CommTxChar(COM1, sFlexTel.CMD1);CommTxChar(COM1, sFlexTel.CMD2);//
			if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe Datagr komplett
			{
				printDbg("§  ","Unklare Msg StoeSys:");//CommTxString(COM1, "\t T1210 A6Msg:");
				char cZeichen[3]={0,0,0};
				for(uint8_t i=0;i<(sFlexTel.Len+9);i++)
				{
					cZeichen[2]=0;//Textende
					itoa(DATAN[i],(char*)cZeichen,16);
					if(strlen((char*)cZeichen)==1)CommTxChar(COM_DBG, 0x30);//fuehrende NULL
					CommTxString(COM_DBG,(char*)cZeichen);//itoa
					//CommTxChar(COM_DBG, 0x20);//leerzeichen
				}
				CommTxChar(COM_DBG,0x0D);
				CommTxChar(COM_DBG,0x0A);
			}
			continue;//gibts nicht / nicht ausgewertet
		}
		fb20(FlexMsg.szText2);

		//Debug:
		//CommTxString(COM1, "\t Gr/Mel :");CommTxString(COM1, FlexMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
		//CommTxString(COM1, "\t szText2:#");for(char i=0;i<20;i++)CommTxChar(COM1, FlexMsg.szText2[i]);CommTxChar(COM1, '#');//

		if(memcmp(FlexMsg.szGruppe,arr_NULL,11)==0)//nix getan SH250423
		{
			//CommTxString(COM1, "\t LEERE GRUPPE -> continue");
			continue;//zu while -> next Msg
		}

		//Set/Reset
		if(cStat1 == 0x01)
		{
			FlexMsg.cModus = RESET_SYSTEMSTOERUNG;	
			MsgDelete(FlexMsg, sSrcBmz);
		}
		else
		{
			FlexMsg.cModus = SET_SYSTEMSTOERUNG;
			MsgAdd(FlexMsg, sSrcBmz);
		}
		abgearbeitet++;//wenn mehrere in DAtagramm
	}//while mehrere Msg
}    

void ProcessFunktionAE(unsigned char cStat1, unsigned char cCmd1, unsigned char cCmd2)//Compact - Flex auch?
{
	//Ohne Schleife(Abgearbeitet) wie in ProcessStoerungSystem()?!
	//Gruppe=AE-Nummer
	/*Stat2=0 ausser Stoerung: 05=kurz|06=Bruch
	 * CMD1= unterschiedlich
	 * CMD2: 0A=allgem. Fkt(Akustik,BFS,...)ohne AE-Nr Ansteuerun/Stoerung/Ruhe
	 *       86=mit AE-Nr Absch/Ansteuerung/Stoerung
	 * Stat1: 00=SET | 01=RESET
	 */

//	char szText[6];	//Zwischenspeicher itoa
/*
	union //Meldegruppe Datagramm 2xchar ->Union->int
	{
		unsigned char MGArray[2];//2x char
		uint16_t MGInt;			 //int
	} mg;
*/
	uint16_t myGrp;	 // Gruppen Nummer

	//Init
	InitMsg(&FlexMsg);
	fb20(FlexMsg.szText1);
	fb20(FlexMsg.szText2);
	fb20(FlexMsg.szText3);
	//CommTxString(COM1, "\t FunktionAE:");CommTxChar(COM1, cCmd1);CommTxChar(COM1, cCmd2);CommTxChar(COM1, cStat1); CommTxChar(COM1, sFlexTel.Stat2);//

//	printDbgHex("TRC1206 ProcessFunktionAE cCmd2 ", cCmd2);

	if(cCmd2==0x86)//AE-Funktionen mit AE-Nummer in Gruppe
	{
//		memcpy(&myGrp, &DATAN[15], sizeof(myGrp));  	//DM260713 Gruppen Nummer aus Telegramm extrahieren
		myGrp = ((uint16_t)DATAN[15] << 8) | DATAN[15 + 1];
		ReadUhrZeit(15 - 4);// Index, in dem die Minute steht
		//MakeStdMld(NOTHING, 15); = nur szGr=AE-Nr, szMel aus Datagr und cModus=NOTHING
		switch(cCmd1)
		{
			case 0x1E://BFS ab Flex
								//CommTxString(COM1," Abschaltung Flex BFS mit Nummer -> aus LED");//
								return;//nix weiter
								break;

			case 0xA6://Abschaltung AE	Gr=AE-Nummer
			case 0x0F:
								//CommTxString(COM1," Abschaltung AE:");//
								//Flex: CMD1==0xA6; CMD2==0x09 => FBF-Meldung:
								MakeStdMld(NOTHING, 15);
								FlexMsg.szGruppe[5]='A';//szGruppe="00000A12345"
								FlexMsg.cModus = SYSTEMABSCHALTUNG;
								strcpy(FlexMsg.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
								//Text2
//								strcpy(FlexMsg.szText2, get_s_steuergruppe(strtoul(szText, 0, 10)));//strcpy(FlexMsg.szText2,"Ansteuerung AE");strncat(FlexMsg.szText2,szText,4);
								strcpy(FlexMsg.szText2, get_s_steuergruppe(myGrp));			//strcpy(FlexMsg.szText2,"Ansteuerung AE");strncat(FlexMsg.szText2,szText,4);
								InsertNewTextRequest(myGrp, (unsigned char)DATAN[15+2], DATAN[15 - 7], DATAN[15 - 5], cStat1);
								SetByte(&FlexMsg.cDStatus, bMsgIncomplete, ON);//Update anzufordern
								break;
			case 0x17://Compact Ansteuerung AE: Gr=AE-Nr
								//CommTxString(COM1," Ansteuerung AE:");CommTxString(COM1, szText);//
								MakeStdMld(NOTHING, 15);
								FlexMsg.szGruppe[5]='A';//szGruppe="00000A12345"
								FlexMsg.cModus = BFSTEUERUNG;
								strcpy(FlexMsg.szText1, get_s_aktivierung(LEN_21));//strcpy(FlexMsg.szText1, "        ANSTEUERRUNG");//
								//Text2
								strcpy(FlexMsg.szText2, get_s_steuergruppe(myGrp));//strcpy(FlexMsg.szText2,"Ansteuerung AE");strncat(FlexMsg.szText2,szText,4);
								//Text anfordern
								InsertNewTextRequest(myGrp, (unsigned char)DATAN[15+2], DATAN[15 - 7], DATAN[15 - 5], cStat1);//Mel=2Stellen nach Gr, CMD1=DATAN[8]
								SetByte(&FlexMsg.cDStatus, bMsgIncomplete, ON);//Update anzufordern
								break;

			//case 0x08: CMD2=0x84 (wird oben rausgefiltert) Compact: IN aktiv -> kommt noch Meldung mit Meldegruppe...

			case 0x9C://CommTxString(COM1," Stoerung AE:");CommTxString(COM1, szText);//
								MakeStdMld(NOTHING, 15);
								FlexMsg.cModus = SYSTEMSTOERUNG;
								FlexMsg.szGruppe[5]='A';
								strcpy(FlexMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));//"    STOERUNG"
								//Text2
								strcpy(FlexMsg.szText2, get_s_steuergruppe(myGrp));//strcpy(FlexMsg.szText2,"Stoerung AE");strncat(FlexMsg.szText2,szText,4);
								//Text3
								if(sFlexTel.Stat2==0x06)
								{
									//CommTxString(COM1, " Bruch");//
									strcpy(FlexMsg.szText3, get_s_unterbrechung());//strcpy(FlexMsg.szText3, " Unterbrechung");
								}
								else if(sFlexTel.Stat2==0x05)
								{
									//CommTxString(COM1, " Kurz");//
									strcpy(FlexMsg.szText3,  s_kurzschluss[currentLanguage]);//strcpy(FlexMsg.szText3, " Kurzschluss");
								}
								else printDbgLevelHex(DebugBmzIfWarning, "FunktionAE unklarer Stat2:",sFlexTel.Stat2);//CommTxString(COM1, "SYSTOE unklZust");//
								//Text anfordern
								InsertNewTextRequest(myGrp, (unsigned char)DATAN[15+2], DATAN[15 - 7], DATAN[15 - 5], cStat1);//Mel=2Stellen nach Gr, CMD1=DATAN[8]
								SetByte(&FlexMsg.cDStatus, bMsgIncomplete, ON);//Update anzufordern
								break;
			default: //CommTxString(COM1, "\tERR default CMD1  bei CMD2=86 ProcessFunktionAE():"); CommTxChar(COM1, cCmd1);//
								printDbgLevelHex(DebugBmzIfWarning, "FunktionAE(CMD2=86) unklarer CMD1:",sFlexTel.CMD1);
								return;//nix erstellen!!
								break;
		}
	}

	else if(cCmd2==0x0A)//AE-Funktionen allgemein ohne AE-Nummer
	{
		strcpy(FlexMsg.szMelder, (char *)s_melder_000);
		ReadUhrZeit(15 - 4);// Index, in dem die Minute steht

		//CommTxString(COM1,"ohne AE-Nr ");//

		switch(cCmd1)
		{
		case 0x28://bei Compact mit bei Absh Akustik(koennte man weglassen da Akustik separat)! Bei Flex UEE???
							//Compact bei Absch Akustik:        02 12 10 A0 01 00 11 01 28 01 0A 00 01 00 00 00 00 00 00 18 0E 17 04 19 9D 03//Einschaltung UEE(28)???
							//Compact bei Einschaltung Akustik: 02 12 10 A8 01 00 11 01 28 00 0A 00 01 00 00 00 00 00 00 18 0E 17 04 19 96 03//Absch UEE(28)???
		case 0x26://bei Flex???
						//if(cCmd1==0x28)CommTxString(COM1, " Abschaltung Compact Akustik(28) -> nur aus LED");//
						//else CommTxString(COM1, " Abschaltung UeE(26)??? -> nur aus LED");//
						return;//erst mal nix erstellen: nur aus LED
						break;
		case 0x27: //CommTxString(COM1," UeE Stoerung");//
						FlexMsg.cModus = SYSTEMSTOERUNG;
						strcpy(FlexMsg.szGruppe,get_s_gruppe_stoerung_uee(0));
						strcpy(FlexMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));//"    STOERUNG"
						strcpy(FlexMsg.szText2,(char *)get_s_uebertragungseinheit(1));
						break;

		case 0x21: //CommTxString(COM1," Abschaltung Akustik-> nur aus LED");//
						return;//erst mal nix erstellen
						break;
		case 0x5B://unklar
						//Compact kommt mit bei Abschaltung Akustik:  02 12 10 A1 01 00 11 01 5B 01 0A 00 01 00 00 00 00 00 00 18 0E 17 04 19 69 03//unklar RESET 5B
						//Compact kommt mit bei Einschaltung Akustik: 02 12 10 A9 01 00 11 01 5B 00 0A 00 01 00 00 00 00 00 00 18 0E 17 04 19 62 03//unklar SET 5B
						//CMD1=5B, Stat1=01=RESET, CMD2=0A=allgem. Fkt, Gr=Mel=Stat2=0 => unabh ob andere Absch/Stoer
						//if(cStat1==0)CommTxString(COM1,"SET Unklar5B return!");//
						//else CommTxString(COM1,"RESET Unklar5B return!");//
						return;//nix erstellen
						break;
		case 0x1E: //Abschaltung BFS Esser Flex
		case 0x6B: //Compact FBF-Msg: BFS ab/ein
						//CommTxString(COM1,"Abschaltung BFS -> nur aus LED");//
						return;//erst mal nix erstellen
						break;

		case 0x1C: //Compact FBF-Msg: UeE Ansteuerung
						//CommTxString(COM1," UeE ausgeloest");//
						FlexMsg.cModus = BFSTEUERUNG;
						strcpy(FlexMsg.szGruppe,get_s_gruppe_abschaltung_uee(0));
						strcpy(FlexMsg.szText1, get_s_aktivierung(LEN_21));//strcpy(FlexMsg.szText1, "        ANSTEUERRUNG");//"    BFSTEUERUNG"
						strcpy(FlexMsg.szText2,(char *)get_s_uebertragungseinheit(1));
						break;
		case 0x1F://Tastatur Flex
						//CommTxString(COM1,"  Flex Tast1");//
						strcpy(FlexMsg.szGruppe, (char *)s_gruppe_abschaltung_tastatur);
						strcpy(FlexMsg.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
						strcpy(FlexMsg.szText2,s_tastatur[currentLanguage]);
						FlexMsg.cModus = SYSTEMABSCHALTUNG;
						break;
		case 0x20://Deckel Flex
						//CommTxString(COM1," Abschaltung Flex Deckel1");//
						strcpy(FlexMsg.szGruppe,(char *)s_gruppe_abschaltung_deckel);
						strcpy(FlexMsg.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
						strcpy(FlexMsg.szText2,s_deckel[currentLanguage]);
						FlexMsg.cModus = SYSTEMABSCHALTUNG;
						break;

		default: //
						//CommTxString(COM1, "\tERR default CMD1 bei CMD2=0A ProcessFunktionAE():"); CommTxChar(COM1, cCmd1);//
						printDbgLevelHex(DebugBmzIfWarning, "FunktionAE(CMD2=0A) ohne AE-Nummer unklarer CMD1:",sFlexTel.CMD1);
						return;//nix erstellen!!
						break;
		}
	}

	else if(cCmd2==0x09)//Ringleitung (Gruppe = LoopNummer in BCD
	{
		//szGruppe
		strcpy(FlexMsg.szGruppe, (char *)s_gruppe_stoerung_loop);//"000000SLOOP\0"
		FlexMsg.szGruppe[3]=sFlexTel.GR1+0x30;//hunderter
		FlexMsg.szGruppe[4]=(sFlexTel.GR2>>4)+0x30;
		FlexMsg.szGruppe[5]=(sFlexTel.GR2 & 0x0F)+0x30;//-> "000114SLOOP\0"
		//szText2 LoopNummer
		strcpy(FlexMsg.szText2,"LOOP                ");
		FlexMsg.szText2[5]= sFlexTel.GR1+0x30;//hunderter
		FlexMsg.szText2[6]= (sFlexTel.GR2>>4)+0x30;
		FlexMsg.szText2[7]= (sFlexTel.GR2 & 0x0F)+0x30;

		//Loop100 Decke/Tastatur -> CMD1==0x1F
		if( (sFlexTel.Stat2==0x1C)		//Abschaltung Loop100 Tastatur Flex
				|| (sFlexTel.Stat2==0x1D) )	//Abschaltung Loop100 Deckel Flex
		{
			//CommTxString(COM1, "\t Loop 100 Deckel/Tastatur Flex-> nur Auswertung CMD2=0x0A; C1=1F/20; Stat2=1D/1C =ProcessFunktionAE() ");//
			return;
		}

		switch(cCmd1)//Stoerung/Einschaltung/Abschaltung
		{
			case 0x9C://Stoerung Ringleitung
								FlexMsg.cModus = SYSTEMSTOERUNG;
								strcpy(FlexMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));//"    STOERUNG"

								//TODO z.Zt ohne Loopnummer weil bei Compact teilweise fehlerhaft(statt 01 14 ->bei Stoerung Seriennummer:  04 A1 -> Anzeige "4:1"
								if(EsserCompact && (sFlexTel.GR1 >1))
								{
									//CommTxString(COM1, "UNGUELTIGER LOOP");//
									return;
									//strcpy(FlexMsg.szGruppe, (char *)s_gruppe_stoerung_loop);//SLOOP ohne Loopnummer weil bei Compact teilweise fehlerhaft
									//strcpy(FlexMsg.szText2,"LOOP                ");//ohne Loopnummer weil bei Compact teilweise fehlerhaft
								}
								break;
			case 0x15: //Einschaltung Loop...
								//nur Debugausgabe
								if(sFlexTel.Stat1==0)	printDbgLevel(DebugBmzIfInfo, "Einschaltung Ltg.",&FlexMsg.szGruppe[8]);
								else 									printDbgLevel(DebugBmzIfInfo, "Einschaltung Beendet Ltg.",&FlexMsg.szGruppe[8]);
								return;//nix erstellen
								break;
			case 0xA6: //Abschaltung Loop
								FlexMsg.cModus = SYSTEMABSCHALTUNG;
								strcpy(FlexMsg.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
								break;
								//Loop100 = Deckel/Tastatur -> cCmd2==0x0A, cCmd1=0x1F/20
			default: printDbgLevelHex(DebugBmzIfWarning, "FunktionAE(CMD2=09) Loop unklarer CMD1:",sFlexTel.CMD1);
								return;//nix erstellen
								break;
		}

	}

	else
	{
		//CommTxString(COM1, "\tERR unbekannt ProcessFunktionAE():"); CommTxChar(COM1, cCmd1);CommTxChar(COM1, cCmd2);//
		if (isDebugLevel(DebugBmzIfWarning))//Debugausgabe Datagr komplett
		{
			printDbg("§  ","Unklare ProcessAE Msg:");//CommTxString(COM1, "\t T1210 A6Msg:");
			char cZeichen[3]={0,0,0};
			for(uint8_t i=0;i<(sFlexTel.Len+9);i++)
			{
				cZeichen[2]=0;//Textende
				itoa(DATAN[i],(char*)cZeichen,16);
				if(strlen((char*)cZeichen)==1)CommTxChar(COM_DBG, 0x30);//fuehrende NULL
				CommTxString(COM_DBG,(char*)cZeichen);//itoa
				//CommTxChar(COM_DBG, 0x20);//leerzeichen
			}
			CommTxChar(COM_DBG,0x0D);
			CommTxChar(COM_DBG,0x0A);
		}
		return;//nix erstellen!!
	}
	fb20(FlexMsg.szText1);
	fb20(FlexMsg.szText2);

	//CommTxString(COM1, "\t Gr/Mel :");CommTxString(COM1, FlexMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, FlexMsg.szMelder);//
	//CommTxString(COM1, "\t szText2:#");for(char i=0;i<20;i++)CommTxChar(COM1, FlexMsg.szText2[i]);CommTxChar(COM1, '#');//
	//Ab- Zuschaltung
	if(cStat1 == 0x01)
	{
		//CommTxString(COM1," RESET");	//
		FlexMsg.cModus |= DEL;//-> RESET_ABSCHALTUNG
		MsgDelete(FlexMsg, sSrcBmz);
	}
	else
	{
		//CommTxString(COM1," SET");//
		FlexMsg.cModus |= ADD;//->SET_ABSCHALTUNG
		MsgAdd(FlexMsg, sSrcBmz);
	}
}

void AbschaltungFbfFunktionen(unsigned char InElement, unsigned char InState)//Meldung aus LED-State erstellen
{
	//wie FBFLed2Arr(LED_Akustik, tLED_OFF);
	//CommTxString(COM1,"\t Abschaltung FBF-Fkt");//
	FlexMsg.cModus = SYSTEMABSCHALTUNG;
	strcpy(FlexMsg.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
	switch(InElement)
	{
		case LED_UE_Ab:
									strcpy(FlexMsg.szGruppe,get_s_gruppe_abschaltung_uee(0));
									strcpy(FlexMsg.szText2,(char *)get_s_uebertragungseinheit(1));
									break;
		case LED_Brandfall:
									//CommTxString(COM1,"Abschaltung BFS");//
									strcpy(FlexMsg.szGruppe,(char *)s_gruppe_abschaltung_brandfallsteuerung);
									strcpy(FlexMsg.szText2,get_s_brandfallsteuerung());
									break;
		case LED_Akustik:
									strcpy(FlexMsg.szGruppe,(char*)s_gruppe_abschaltung_akustik);
									strcpy(FlexMsg.szText2, s_akustik[currentLanguage]);
									break;
		default:			break;//gibts nicht
	}

	//Ab- Zuschaltung
	if(InState == tLED_OFF)
	{
		//CommTxString(COM1," RESET");	//
		FlexMsg.cModus |= DEL;//-> RESET_ABSCHALTUNG
		MsgDelete(FlexMsg, sSrcBmz);
	}
	else
	{
		//CommTxString(COM1," SET");//
		FlexMsg.cModus |= ADD;//->SET_ABSCHALTUNG
		MsgAdd(FlexMsg, sSrcBmz);
	}
}

//***************************************************
//Funktion:	
//			
//In:	DATAN[], cOffset	
//Out:	TimeStamp Msg	
//Rev:	SH200612 waren 2 Funktionen. Wenn aus Meldung Offset in DATAN[+11]; wenn bei T1212 Zeisync:DATAN[11]
//***************************************************
void ReadUhrZeit(unsigned char cOffset)	//Set Datum/Zeit aus Datagramm	=> Uhr stellen oder nur an Msg
{
	//DatZeit  fuer Timestamp: DATAN[19...22] -> Offset=11 (ohne Jahreszahl)
	//aktuelle DatZeit T1212: DATAN[7...13] Offset=0 (Sec und Wochentag nicht ausgewertet)
	char tmp[3]={0,0,0};
	char szBmzTime[20] = "01.01.1970 00:00:00";
	tmUnix_t uxTimestamp=0;

	sFlexTel.Min =	DATAN[8 + cOffset];
	sFlexTel.Std =	DATAN[9 + cOffset];
	sFlexTel.Tag =	DATAN[10 + cOffset];
	sFlexTel.Mon =	DATAN[11 + cOffset];
	if (cOffset==0)//nur bei T1212 Zeitsync-Datagramm
	{
		//sFlexTel.Sec = DATAN[7]; auch bei UhrStellen nicht genutzt
		sFlexTel.Jahr = DATAN[12];
	}
	else //Jahr aus SM4-Zeit SH240711
	{
		strncpy(tmp,&szRtcTime[8],2);
		sFlexTel.Jahr =atoi(tmp);
	}

	szBmzTime[0] = 0;
	//Tag
	itoa_0(sFlexTel.Tag, tmp, 2);
	strcpy(szBmzTime, tmp);
	strcat(szBmzTime, ".");
	//Monat
	itoa_0(sFlexTel.Mon, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ".");
	//Jahr
	strcat(szBmzTime, "20");	//Tausender und Hunderter fix - kommt nicht von BMZ
	itoa_0(sFlexTel.Jahr, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, " ");
	//Std
	itoa_0(sFlexTel.Std, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ":");
	//Min
	itoa_0(sFlexTel.Min, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ":00");//sec

	if (cOffset)	// Zeit von normale Meldung cOffset=11
	{
		FlexMsg.TimeStamp = GetUxTimeFromStr(szBmzTime);//Msg in Pipeline
		printDbgLevel(DebugBmzIfInfo, "Timestamp Msg: ", szBmzTime);
//printDbg("TRC4820 Timestamp Msg: ", szBmzTime);
		//CommTxString(COM1, "\t   Msg DatumZeit:");CommTxString(COM1, szBmzTime);//
	}
	else//Timesync cOffset=0
	{
		uxTimestamp = GetUxTimeFromStr(szBmzTime);
		SetTimeFromBMZ(uxTimestamp);
		printDbgLevel(DebugBmzIfInfo, "Aktuelle BMZ-Zeit: ", szBmzTime);
//printDbg("TRC4821 Aktuelle BMZ-Zeit: ", szBmzTime);
		//CommTxString(COM1, "\t   Set DatumZeit:");CommTxString(COM1, szBmzTime);//
	}
}


void SendTextanfrage(uint16_t text_request_idx)//Sendarray zusammenstellen(regulaer oder Wiederholung)
{
	LastTextanfrageIdx = text_request_idx;//SH261007 nur bei abspielen TRACE
	//Textanfrage.framenumber[0]	= FrameNrFat++;//kann raus da in SendFrame()
	Textanfrage.cmd1[0]			= TextRequests.Request[text_request_idx].CMD1;
	Textanfrage.ref_number[0]	= text_request_idx;
//	Textanfrage.kind[0]			= TextRequests.Request[text_request_idx].meldernummer == 0x00 ? 0x84 : 0x02;		// je nach Meldernummer Gruppentext(0x84) oder Meldertext(0x02) anfordern <========= Meldertext vs. Gruppentext
	Textanfrage.kind[0]			= TextRequests.Request[text_request_idx].CMD2;
	Textanfrage.meldergruppe[0] = TextRequests.Request[text_request_idx].meldergruppe >> 8;
	Textanfrage.meldergruppe[1] = TextRequests.Request[text_request_idx].meldergruppe;
	Textanfrage.meldernummer[0] = TextRequests.Request[text_request_idx].meldernummer;

	//MS230425 (SH240809 in SM4 hinzu)
	TextRequests.Request[text_request_idx].num_tries++;
	TextRequests.Request[text_request_idx].on_time_to_send = OneSecondTickCounter + 20;//in 20sec wieder angfragen
	TextRequests.Request[text_request_idx].receive_ok = false;
	/*
	CommTxString(COM1, "\t ...SendTextanfrage(Req, Gr/Mel):");
	CommTxShort(COM1, text_request_idx);CommTxChar(COM1, ',');
	CommTxShort(COM1, TextRequests.Request[text_request_idx].meldergruppe);CommTxChar(COM1, '/');CommTxChar(COM1, TextRequests.Request[text_request_idx].meldernummer);//
	*/

	//SH240814 SendFrame() nutzen - auch Framenummer und CS rechnen drin
	ToSendFlag |= SEND_TXTREQUEST;//SendFrame(COM_BMZ, (unsigned char*)&Textanfrage, 20);SH250521
}

// Fuegt einen neuen Textrequest ein
void InsertNewTextRequest(uint16_t meldergruppe, unsigned char meldernummer, unsigned char CMD1, uint8_t CMD2, uint8_t direction)
{
	if (direction == 0x01) {   //DM260610 Gehende Meldung ==> Keine Textabfrage durchfuehren
		return;
	}
	RetToSend = RET_ACK2;    //DM260714 Wenn ein Text angefordert wird ist mit ACK2 zu antworten
	/*
	CommTxString(COM1, "\t InsertNewTextRequest Req,C1,Gr/Mel:");//
	CommTxChar(COM1, TextRequests.next_text_request_to_fill);CommTxChar(COM1, ',');// laufende Nummer
	CommTxChar(COM1, CMD1);CommTxChar(COM1, ',');//AL/St/Ab...
	CommTxShort(COM1, meldergruppe);CommTxChar(COM1, '/');CommTxChar(COM1, meldernummer);//Gr/Mel
	*/
	for(uint16_t i=0;i<NUM_TEXT_REQUESTS; i++)//gibts die schon als aktive Anfrage?(noch warten auf Antwort)
	{
		if( (TextRequests.Request[i].meldergruppe == meldergruppe)
				&&(TextRequests.Request[i].meldernummer == meldernummer)
				&&(TextRequests.Request[i].CMD1 == CMD1)
				&&(TextRequests.Request[i].receive_ok  == false) )
		{
			//CommTxString(COM1, "\t InsertTextanfrage gibts schon:");CommTxChar(COM1, meldergruppe);CommTxChar(COM1, '/');CommTxChar(COM1, meldernummer);//
			return;
		}
	}
	//CommTxString(COM1, "\tInsertTextanfrage:");CommTxChar(COM1, TextRequests.next_text_request_to_fill);CommTxChar(COM1, meldergruppe);CommTxChar(COM1, '/');CommTxChar(COM1, meldernummer);//
	TextRequests.Request[TextRequests.next_text_request_to_fill].meldergruppe = meldergruppe;
	TextRequests.Request[TextRequests.next_text_request_to_fill].meldernummer = meldernummer;
	TextRequests.Request[TextRequests.next_text_request_to_fill].CMD1         = CMD1;
	TextRequests.Request[TextRequests.next_text_request_to_fill].CMD2         = CMD2;
	TextRequests.Request[TextRequests.next_text_request_to_fill].num_tries = 0;
	TextRequests.Request[TextRequests.next_text_request_to_fill].receive_ok  = false;
	TextRequests.Request[TextRequests.next_text_request_to_fill].on_time_to_send = 0;//sofort bei next Poll
	TextRequests.next_text_request_to_fill++;//SH240812
}

int shallSendTextAnfrageAgain()
{
	uint16_t i;

	for (i = 0; i < NUM_TEXT_REQUESTS; i++)//durch ganzes Arr
	{
		if( (TextRequests.Request[i].receive_ok == false)//noch kein Update da
				&& (OneSecondTickCounter > TextRequests.Request[i].on_time_to_send) )//akt. Sekundenzaehler > soll next Anfrage
		{
			//CommTxString(COM1, "\tTextrequest wiederholen:");CommTxChar(COM1, i);CommTxChar(COM1, OneSecondTickCounter);CommTxChar(COM1,TextRequests.Request[i].on_time_to_send);//
			if (TextRequests.Request[i].num_tries >= MAX_NUM_TRIES) //zu oft probiert
			{
				//zu oft: alles loeschen:
				TextRequests.Request[i].num_tries = 0;
				TextRequests.Request[i].receive_ok   = true;
				TextRequests.Request[i].on_time_to_send=0xFFFF;//groessr als short = nie
				//TextRequests.Request[i].meldernummer=0xFF;
				//return -1;//dieses nicht mehr -> weiter suchen
			}
			else return i;//dieses wiederholen
		}
	}
	if(ask_for_allg_update==PAUSE) ask_for_allg_update = true;
	return -1;//durch = nix anzufragen

}


void ReplaceUmlautFlex(char *pCharOut,char *pCharIn, uint8_t Count)//Umlaute bei TycoAExpert nicht ANSI //SH240603
{
	/*myBmz:
	OE 0x99
	oe 0x94
	UE 0x9A
	ue 0x81
	AE 0x8E
	ae 0x84
	sz gibts nicht
	*/
	//CommTxString(COM1, "\tText to replace:");//
	for(uint8_t i=0;i<Count ;i++)
	{
		//CommTxChar(COM1, *pCharIn);//
		switch(	*pCharIn)
		{
			case 0   :	*pCharOut=0x00;return;//Textende
			case 0x84: 	*pCharOut=0xE4;	break;//ae=E4
			case 0x8E: 	*pCharOut=0xC4;	break;//AE=C4
			case 0x94: 	*pCharOut=0xF6;	break;//oe=0xF6
			case 0x99: 	*pCharOut=0xD6;	break;//OE=0xD6
			case 0x81: 	*pCharOut=0xFC;	break;//ue=0xFC
			case 0x9A: 	*pCharOut=0xDC;	break;//UE=0xDC
			//case 0xXX: 	*pCharOut=0xDF;	break;//sz=0xDF
			default: *pCharOut=*pCharIn;//alle anderen Zeichen lassen
		}

		pCharIn++;pCharOut++;
	}
}


void StartSendCmd(send_flag_t SendFlag)//darf immer nur ein Bit gesetzt! das muss jetzt gesendet werden:
{
	unsigned char *pSendString=NULL;
	unsigned char len=0;

	switch(SendFlag)//immer nur ein Bit gestzt
	{
		//case SEND_NAK: pSendString=Str_NAK;			break;
		//case SEND_ACK: pSendString=Str_ACK;		break;
		case SEND_BTN:				//CommTxString(COM1, "\t\t ->FBF toSend:");CommTxChar(COM1, FBF_State);//
													T1214[4] = 0x02;
													T1214[6] = 0x02;//len? 9+2=11
													T1214[8] = FBF_State;
													//CommTxString(COM1, " FBF-Taste:");CommTxChar(COM1, FBF_State);//CommTxChar(COM1, T_FBF_UUEPRUEFEN_DOWN);//
													printDbgLevel(DebugBmzIfInfo, "SendFBF2Flex ", "Wird jetzt gesendet");
													pSendString = T1214;len = 11;//SendFrame(COM_BMZ, T1214,11);
													ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet
//													ReadyToSendFBF = false;
													break;
		case SEND_BUZZER :		//CommTxString(COM1, "\t\t ->Buzzer toSend");//
													pSendString = T1211;len = 21;//SendFrame(COM_BMZ,T1211,21);
													ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet
													break;
		case SEND_TMEREQUEST: //CommTxString(COM1, "\t SenMeTime ");//
													pSendString = SendMeTime1;len = 6;//SendFrame(COM_BMZ,SendMeTime1,6);
													ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet
													ReadyToSendFBF = false;
													break;
		case SEND_UPDREQUEST:	//CommTxString(COM1, "\t TX Updateanfrage:");CommTxChar(COM1, Updateanfragen.idx_to_send);CommTxChar(COM1, Updateanfragen.bytes[Updateanfragen.idx_to_send]);//
													pSendString = TalgUD;len = 10;//SendFrame(COM_BMZ,TalgUD,10);//senden
													ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet - ask_for_allg_update bleibt bis>61
													break;
		case SEND_TXTREQUEST:	//CommTxString(COM1, "\t sende Textanfrage");//
													//SendFrame(COM_BMZ, (unsigned char*)&Textanfrage, 20); //gesetzt in SendTextanfrage();
													pSendString = (unsigned char*)&Textanfrage;len = 20;
													ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet
													break;

		default: 				//CommTxString(COM1, "\tERROR: Unklares oder mehrere Bits zu senden?!");CommTxChar(COM1, SendFlag); //
										printDbgLevelHex(DebugError, "SendCmd ERROR:",SendFlag);
										pSendString= NULL;
										return;//nix senden
										//pSendString= Str_HB;//ERROR: HB senden
										break;
	}

//	printDbgHex("DBG4840 StartSendCmd SendFlag ",SendFlag);

	if(SendFlag) //das senden
	{
		//pSendString und WaitForCmd schon oben gesetzt
		WaitForAck.WaitTime = 0;				//Sekunden=0
		if(WaitForAck.RepeatCount)//dies ist eine Wiederholung
		{
			//CommTxString(COM1, "\t  Wiederholung:");CommTxChar(COM1, SendFlag);CommTxChar(COM1, WaitForAck.RepeatCount);//
			WaitForAck.RepeatCount++;				//Sendeversuche++
			if(WaitForAck.RepeatCount > MAXREPEAT) //zu oft wiederholt: abbrechen
			{
				//CommTxString(COM1, "  ERROR Abbruch Repeat:");CommTxChar(COM1, WaitForAck.RepeatCount); CommTxChar(COM1, WaitForAck.WaitForCmd); //
				printDbgLevelHex(DebugError, "Abbruch Repeat CMD:",WaitForAck.WaitForCmd);
				SendCmdStop();//Abbruch
			}
			//else weiter... pSendString wird gleich gesendet
		}
		else//Neuer befehl
		{
			//CommTxString(COM1, "\t  Sendung neu:");CommTxChar(COM1, SendFlag);//
			WaitForAck.WaitForCmd=SendFlag;				//Befehl sichern falls wiederholen
			WaitForAck.RepeatCount=1;				//1.Sendeversuch
		}
		SendFrame(COM_BMZ,pSendString,len);//CS rechnen, Framenr -> senden
	}
}

void SendCmdStop(void)//gesendeter Befehl ACK oder Abbruch
{
	if(FBF_State&0x08)//BMZr wurde gedrueckt -> wieder losgelassen zu senden
	{
		FBF_State &= ~0x08;//SH240813
		ToSendFlag |= SEND_BTN; //bleibt da als naechstes loslassen senden
		//CommTxString(COM1, "\tTo send: BMZr UP");//
	}

	//CommTxString(COM1, "\t  Stop Send:");CommTxChar(COM1, WaitForAck.WaitForCmd);//
	WaitForAck.RepeatCount=0;				//1.Sendeversuch
	WaitForAck.WaitTime = 0;				//Sekunden=0
	WaitForAck.WaitForCmd=SEND_NOTHING;				//Befehl sichern falls wiederholen
	//pSendString=NULL;
}

/* SH260917 ersetzt durch MsgDeleteWithStatus()
void MsgDeleteSpecial(MELDUNG_T MyMsg, TMsgSource msgSrc)//SH260915 loescht Meldungen DIESES cModus(nicht andere cModus wie MsgDelete() )
{
	extern uint8_t Msg2ExtDevice(MELDUNG_T *MyMsg);
	extern unsigned char DeleteFromMsgList(MELDUNG_T MyMsg, MELDUNG_T *ItemList);
	extern void OffsetAddieren(MELDUNG_T *MyMsg);

	uint8_t delDirect = true;
	MELDUNG_T *SuchItem;
	MELDUNG_T *Hilf2;
	uint16_t sMGr=0;


	if (msgSrc == sSrcBmz)
	{
		MyMsg.msgSource = cMyAdr;     // Meldungen von BMZ an diesem Geraet
		OffsetAddieren(&MyMsg);				// Hier muss der Offset adiert werden
		DbgMeldungInt("DBG4120 MsgDeleteSpecial msgSource ", MyMsg.msgSource, 2);
	}

	Leding0(MyMsg.szGruppe,11);  // ##DM2 Gruppe 11 Stellen mit fuehernden Nullen
	Leding0(MyMsg.szMelder,3);	 // ##DM2 Melder 3 Stellen mit fuehernden Nullen
	DbgInterface(&MyMsg,"MsgDeleteSpecial");

	Hilf2 = SuchMsg(MyMsg, FirstMessage);
	if (Hilf2 == NULL)//Msg gibts nicht
	{
//		CommTxString(COM1, "\tMelder nicht gefunden");//
		DbgMeldung("DBG4061 No Message found ", MyMsg.szGruppe);
		if ((MSG2RED == true) || (mobileFInterface == t_IfRunning))
		{
			if (RESET_FATSTOERUNG != MyMsg.cModus && SET_FATSTOERUNG != MyMsg.cModus)   //Keine FATStoerungen weiterleiten, wenn sie nicht lokal vorhanden sind SH260710??
			{
				DbgMeldung("DBG4062 ****** No Message found ", MyMsg.szGruppe);
				SetByte(&MyMsg.RedStatus, bMsg2Delete, ON);
				MsgAdd(MyMsg, msgSrc);     //DM240516 Loeschmeldungen an den Server weiterleiten auch wenn lokal nicht existent
			}
		}
		return;
	}
	//	SuchItem->cModus = SuchItem->cModus + 0x20;  	// cModus auf entsprechende RESET Msg setzen

	sMGr=atoibf(MyMsg.szGruppe, 10);//szGruppe atoi sMGr
//	CommTxString(COM1, "\t\tMelder:");CommTxString(COM1, &MyMsg.szGruppe[7]);CommTxChar(COM1, '/');CommTxString(COM1, MyMsg.szMelder);//
//	CommTxString(COM1, "\tsMGr=");CommTxShort(COM1, sMGr);//
//	CommTxString(COM1, "\tMGrZ=");CommTxShort(COM1, MGrZwischenspeicher);//
	if( (MGrZwischenspeicher == sMGr) && 0==strcmp(MyMsg.szMelder, "000") )//einelmelder dieser Gruppe eben gerade geloescht && nun Gr loeschen
	{
//		CommTxString(COM1, "\t gerade eben Melder Geloescht: GruppeRuhe ignoriern");
		printDbgLevel(DebugExternIfInfo, "ERR9999 gerade eben Melder Geloescht: GruppeRuhe ignoriern", MyMsg.szGruppe);
		MGrZwischenspeicher=0xAFFE;
		return;
	}
//	else CommTxString(COM1, "\t Meldung gefunden nach Poll: Ruhemeldung Gr ausfuehren");//

	while (Hilf2 != NULL)
	{
		SuchItem = Hilf2;
		Hilf2 = SuchMsg(MyMsg, Hilf2->next);  // Pruefen ob weiterer Eintrag vorhanden

		//passende gefunden
		if( (SuchItem->cModus != (MyMsg.cModus-0x20)) && MyMsg.cModus!=RESET_MSGALL)//ist das Gegenteil?
		{
//			CommTxString(COM1, "\t Meldung gefunden-> ueberspringen: unpassender cModus(gef-vorh)");CommTxChar(COM1, SuchItem->cModus);CommTxChar(COM1, MyMsg.cModus);//
			printDbgLevelHex(DebugError, "DBG9999 Meldung gefunden aber unpassender cModus(gefunen)",SuchItem->cModus);//40
			printDbgLevelHex(DebugError, "DBG9999 Meldung gefunden aber unpassender cModus(loschen-20)",MyMsg.cModus-0x20);//
			DbgMeldung("DBG9999 Meldung nicht geloescht: ", MyMsg.szGruppe);
			continue;//weiter suchen
		}
//		else CommTxString(COM1, "\t Meldung gefunden passender cModus(gef-vorh)");CommTxChar(COM1, SuchItem->cModus);//

		MGrZwischenspeicher=sMGr;//SH260915 zwischenspeichern bis next Poll
//		CommTxString(COM1, "\t Gr->Zwischenspeicher");//
		if (true == Msg2ExtDevice(SuchItem)) 			// Loeschmeldung muss noch an externes Geraet gesendet werden´
		{
			printDbg("EXT0042 MsgDelete Msg2ExtDevice Gruppe ", SuchItem->szGruppe);
			printDbgLevel(DebugExternIfInfo, "EXT0042 MsgDelete Msg2ExtDevice Gruppe ", SuchItem->szGruppe);
			delDirect = false;
		}

		if ((MSG2RED) && (SuchItem->msgSource == cMyAdr))	// Wenn UGISBus dann nicht direkt loeschen sondern nur markierung setzen
		{
			SuchItem->AdrArray = TargetAddresses; 					//DM100722 Ziel hier setzen
			SetByte(&SuchItem->RedStatus, bMsg2Delete, ON);
			DbgMeldung("DBG4120 RedStatus ","bMsg2Delete");
			printDbgLevelHex(DebugUGISInfo, "DBG4023 Mark for delete after send RedStatus",SuchItem->RedStatus);
			delDirect = false;
		}

		if (delDirect == true)
		{
			DbgMeldung("DBG4123 Normal Delete", SuchItem->szGruppe);
			DeleteFromMsgList(MyMsg, FirstMessage); // Normales Löschen
		}
	}
}
*/








#endif//ifdef BMZ_
