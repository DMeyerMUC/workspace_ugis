/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_Esser800x.c																			 */
/*  SM4-Version	:basierend auf der SM3-Version vom 21.10.21						 */
/*  DATE        :29.04.2022                                            */
/*  DESCRIPTION :Auswertung Esser Schnittstelle Protokoll 2            */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:D.Meyer																							 */
/*  Angepasst		:M.Schleifer                                           */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2022 SCHRANER GmbH                                       */
/*                                                                     */
/*  ##DM080805  Timestamp eingefuegt                                   */
/*  ##DM080805  Technischer Alarm eingefuegt                           */
/*  ##DM080829  (f) Problem bei Rücknahme von Stöerungen/Alarme  			 */
/*  ##DM090127  (g) Voralarm (ZMA Zwei Melderabhängigkeit) Eingefügt 	 */
/*  ##DM090415  (h) Kein HB wenn keine Daten von Zentrale   	 				 */
/*	##DM090923	(i) Steuergruppen mit anzeigen												 */
/*  DM090930 Bei Steuergruppen wird Melder auf 64 gesetzt							 */
/*  DM100527 HB auch waehrend langem Telegramm												 */
/*  SH150520 CheckAllMsg() geä. nur eigene Störungen löschen           */
/*  SH210329 define UNIT_ENGLISH auswertung und ifdef-übersetzung hinzu*/
/*  MS220429 Anapssung SM4, Simulation der FBF-Taster eingefuegt, getestet mit der Meldersimulation*/
/*  MS241024 Version b. Sobald ein ungueltiges (nicht alle Zeichen doppelt) Telegramm empfangen wurde, wird dieser Block ignoriert */
/* const unsigned char devVer[1] = "z";//SH250205 testversion Malte für Enercon-Magdeburg: Debug wenn unerkannter Msg-typ, angesteuerte AE auch als BFS erstellen, Meldernummer 64 raus bei AE */
/*  Vers. c??																													 */
/*  SH251106 Vers. d auch RS485HD: nie reinquatschen da Halbduplex!    */
/*  SH251119 ueberarbeitet: Gruppen/Meldernummer/Steuergruppen         */
/***********************************************************************/ 

//TODO: FBF-LEDs kommen angeblich mit über Protokoll siehe Protokollbeschreibung S. 10,15,16 von 20 siehe GetGruppeMelder() -> nie aufgezeichnet
#include "init.h"
#ifdef BMZ_ESSER

#include "BMZ_esser800x.h"
#include <string.h>
#include "timer.h"			
#include "seriell.h"			
#include "meldungen.h"		
#include "anzeige.h"		// MS220429		
#include "BMZ_Interface.h"
#include "strings.h"

#include "utils.h"
#include "timeUTC.h"
#include "rtc.h"
#include "syscon.h"			// MS220429
#include "moduldata.h"	// MS220429


#pragma section DeviceInfo
const unsigned char devProt[4] = "PRO ";
const unsigned char devFab[5] = "ESSE ";
const unsigned char devBMZ[5] = "IQ80 ";
const unsigned char devVer[1] = "d";
const uint8_t LicenceBmzBit = 6;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung

#pragma section

const uint16_t SET_TIME = 1500;                        	// Ca. einmal am Tag die Uhr stellen (alle sechs Sekunden kommt ca. eine Nachricht -> 14400 mal am Tag bei wenig anstehenden Meldungen)


const char ALIVE_MSG[4]    = {0x1C, 0x1C, 0x54, 0x54};  // Lebendmeldung Parallel Tableau
//const char ALIVE_MSG_EED[2] = {0x1C,0x54}; 				      // Lebendmeldung EED: gibts nicht lt. Protokollbeschreibung

com_t COM_BMZ = COM0;					                               // Schnittstelle an der die Esser BMZ haengt

typedef enum {
	SOT_E = 0x1C,
	EOT_E = 0x54,

	// 			= 0x50 		//Einschalten//Prot.Beschr. S. 18??
	// 			= 0x34 		//Abschalten zu HZ Prot.Beschr. S. 14/18?? ==> FBF-Tasten??
	// 			= 0x60		//Eingeschaltet
	// 			= 0x68		//Pruefbetrieb = Revision? -> Revisionsalarm oder in Revision geschaltet?
	// 			= 0x2C		//Alarm HZ-Gruppe
	AE_E 		= 0x6C,		//Erregt(Steuergr)SH250205
	// 			= 0x3C		//Handalarm aktiv
	FEUER_E = 0x28,		//Feuer
	TAL_E   = 0x38,   //technischer Alarm
	ZMA_E   = 0x4C,   //Voralarm (ZMA auf Linie nur bei Loeschmittelsteuer)
	STOER_E = 0x04,		//Stoerung
	ABGES_E = 0x58,		//Abschgaltung
	Einsch_E= 0x60,		//Einschaltung kommt nur einmalig -> sollte nicht auswerten

	STOERUNG_SCHNITTSTELLE = 0xC8,
	STOERUNG_NETZTEIL      = 0x0C,
	TASTATUR_FREIGEGEBEN   = 0x44,//Tuer geoeffnet
	//Steuerrelais 				 = 0x5C
	//FWBF-LED-Code				 = 0x20 ??FBF-LEDs??
	//FWBF-Tastencode			 = 0x24 ??FBF-Tasten?? S.18

	UHRZEIT_DATUM = 0xC0,
} msg_type_t;

// meldung->still_active einfacher zu verstehen als meldung->arUSE[0]
#define msg_info arUSE[0]							// Infos ueber Meldungsstatus
#define activate(x) ((x) |= 0x01)			// Meldung als aktiv setzen
#define deactivate(x) ((x) &= 0xFE)		// Meldung nicht mehr aktiv -> loeschbar
#define is_active(x) ((x) & 0x01)			// Meldung noch aktiv?
#define already_deleted 0x02					// Meldung schon an MsgDelete uebergeben?
#define TIMEOUT_MAX 40   							// 40 Sekunden nach letztem Telegramm bis wir nicht mehr zur BMZ senden
#define HBTIME 4											//alle 8sec soll HB gesendet werden //SH251106 als define

bool is_telegram_correct = true;			//ein Datagramm war falsch -> Block nicht auswerten
bool is_EED_protocol = false;	  			// EED Protokoll active
bool HB_send;													// true ==> Heartbeat senden
uint8_t mp = 2;												// mp multiplicator  for EED = 1   Prallel Tableau = 2
uint8_t HB_TimeTick=0;	  						// Timer fuer die Alive Meldung
uint8_t TimeOutTick=0;								// Timer fuer Leitungsstoerung
uint8_t m_Timer_BMZ;
static uint16_t SetTimeCtr = 0;				//Uhrzeit nicht immer stellen
uint16_t rx_counter; 									// Anzahl der Daten
uint8_t ReceiveArr[25]; 							// Aray fuer empfangene Daten: max. 16Byte ParTab
char szBmzTime[17] = "01.01.1970 00:00";
tmUnix_t TimeStamp;
struct MELDUNG E8Msg;
int idx = 0;

//Prototypen
static bool isTelegramCorrect();							//prueft ob dieses Datagramm korrekt -> wenn eins inkorrekt: Block nicht auswerten
static void SendHeartBeat();									//HB senden alle 8sec
static void OnTimerBMZ();										// Timer jede Sekunde
static void MsgAddEsser(struct MELDUNG NewMsg);
static void ProcessStoerungSchnittstelle();
static void ProcessStoerungNetzteil();
//static void ProcessStoerungUE();
//static void ProcessStoerungUE2();
//static void ProcessAbschaltUE();
//static void ProcessAbschaltUE2();
//static void ProcessTastaturFreigegeben();
static int GetGruppennummer(uint16_t idx, uint16_t *Linie);
//static uint8_t GetMelder(uint16_t idx);
static void GetGruppeMelder(int idx);								//Auswert1()
static void	ReadUhrZeit(bool set_sm4_time);	// 1C 1C C0 C0 4D 4D 3E 3E 40 40 2D 2D 22 22 54 54
static void CheckForDelete();
static void Auswert();												//wenn alle Zeichen doppelt: Erkennen MsgTyp
static bool isTelegramCorrect();

static void FbfTasten2BMZ(void);							//FBF-Tasten z.Zt nur Summer ab - andere ueber KM-Modul
/*
//Tasten an BMZ lt. Protokollbeschreibung nur Esser3008 (nicht 800x)
static void setupFBFTastenStates();					// Testen der Tasterbefehle
static void switchTaster();									// Testen der Tasterbefehle
struct states
{
	unsigned char OutElement;
	unsigned char OutState;
};
struct states st[5];//Array Element + Status
//int switch_tasten_ctr = 0;
*/

void OnTimerBMZ()						// Timer jede Sekunde
{ 
	//Protokollbeschreibung: alle 20sec HB zu senden
	if(HB_TimeTick < (TIMEOUT_MAX+5)) HB_TimeTick++;						//SH251111 kein ueberlauf
	if ((HB_TimeTick > HBTIME)	&& (TimeOutTick < TIMEOUT_MAX))	// Intervall alle 9 sec
		HB_send     = true;					// Damit nicht im Interrupt gesendet wird

	//Leitungsstoerung
	if (TimeOutTick < (TIMEOUT_MAX+5))	TimeOutTick++;		// Leitungsstoerung
	if( (TimeOutTick >= TIMEOUT_MAX))		// Leitungsstoerung erkannt
	{
		LeitungsstoerungOn();
		is_telegram_correct=false; //erst mal einen kompletten Block empfangen vor evtl fehlende loeschen
		rx_counter = 0;
		memset(ReceiveArr, 0, sizeof(ReceiveArr));

	}
	else if( (TimeOutTick < 2) )		// Leitungsstoerung wieder OK
		LeitungsstoerungOff();
} 
void SendHeartBeat()
{
	if (!is_EED_protocol)	CommTxArr(COM_BMZ, (unsigned char *)ALIVE_MSG, 		 sizeof(ALIVE_MSG));
	//else                CommTxArr(COM_BMZ, (unsigned char *)ALIVE_MSG_EED, sizeof(ALIVE_MSG_EED));//gibts nicht lt. Beschreibung nicht ueberwacht
	HB_TimeTick = 0;
	HB_send     = false;//gesendet
}

void InitBMZ()									// Programmstart Initialisieren
{
	if(sysconpro_config.AlternativesProtokoll() )
	{
		is_EED_protocol = true;
		mp = 1;//			Zeichen nicht doppelt
		InitCom(COM_BMZ, br600, paNone, db8, sb1); //600
		//CommTxString(COM1, "\t\tEED-Protokoll");//
	}
	else
	{
		is_EED_protocol=false;
		mp=2;  //=init -> alle Zeichen doppelt
		InitCom(COM_BMZ, br600, paOdd, db8, sb1);  //600
		//CommTxString(COM1, "\t\tParTab4820-Protokoll");//
	}
	HB_TimeTick = HBTIME-2;//bald HB senden
	TimeOutTick = 0;//keine LtgStoerung
	TimeStamp = 0;
	is_telegram_correct=true;
	SetTimeCtr=  SET_TIME-2; //Uhr nach 2 Bloecken erstes mal stellen
	COM_BMZ = COM0;	
 	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 	// Timer alle sec
	//setupFBFTastenStates();// Testen der Tasterbefehle
	InitBMZInfo();
}
void InitBMZInfo()
{
	if (is_EED_protocol)
		strcpy(szBMZTyp, "IQ8/800x    EED     ");
	else
		strcpy(szBMZTyp, "IQ8/800x 4820ParTabl");
}


void ProcessBMZ()//SH251111 in ProcessBMZ() SCI abholen und evtl. senden
{
	static bool is_recording = false;
  unsigned char cData;

  if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &cData, 1))//COM_BMZ=COM0=SCI_CH_0
  {
  	if(HB_TimeTick > (HBTIME-2))HB_TimeTick = HBTIME-2;//SH251111 nicht waehrend Empfang

   	//Fehlerbehandlung
   	if (rx_counter > 20		//kein Ende gefunden SH2511 max Laenge nur 16Byte je Datagramm(ParTab)
   	||  TimeOutTick>5   ) //Timeout Datagramm(falls halbes Datagramm noch drin)
   	{
   		is_recording=false;
 			//is_telegram_correct=true; nicht aendern
   		rx_counter = 0;
   		memset(ReceiveArr, 0, sizeof(ReceiveArr));
   	}

  	//Datagrammanfang 0x1C
    if ((SOT_E == cData) && (!is_recording))
    {
    		//CommTxString(COM1, "\t Datagrammanfang#");//
    		is_recording = true;
      	rx_counter = 0;
      	memset(ReceiveArr, 0, sizeof(ReceiveArr));
      	TimeOutTick=0;
		}

    //Datagrammaufzeichnung
		if (is_recording)
		{
			//CommTxChar(COM1, cData);//
			ReceiveArr[rx_counter++] = cData;
     	// Auswertung, wenn (254 Zeichen erhalten) oder (EED-Protokoll und EOT erhalten) oder (nicht EED-Protokoll und zweimal EOT erhalten)
     	if (   (is_EED_protocol  && EOT_E == ReceiveArr[rx_counter - 1])	//letztes Zeichen ==EOT=0x54 (EED: Zeichen nur 1x)
     			|| (!is_EED_protocol && EOT_E == ReceiveArr[rx_counter - 1] && EOT_E == ReceiveArr[rx_counter - 2]) //vorletztes Zeichen ==EOT (PAralleltableau:alle Zeichen doppelt
				)
     	{
     		//CommTxString(COM1, "#Datagrammende");//
     		if (!is_EED_protocol && !isTelegramCorrect()) //Paralleltableau: alle Zeichen doppelt?
     		{
     			is_telegram_correct = false;//dieses Datagramm war falsch -> nach Block nichts evtl. fehlendes loeschen
     			//CommTxString(COM1, "\t=> Datagrammfehler");//
     			printDbgLevel(DebugError, "IQ8 Datagr inkorrekt", "Dieser Block ignoriert");
     		}
     		else//EED oder ParTab&&Telegramm_correct
     		{
     			//CommTxString(COM1, "\tDatagr=OK");//
     			Auswert();
     			TimeOutTick = 0;//Leitungsstoerung
     		}

 		   	is_recording = false;
 		   	rx_counter = 0;
 		   	memset(ReceiveArr, 0, sizeof(ReceiveArr));
			}
     	//nochmal SOT_E(Datagrammanfang) als MGr o.ae. moeglich
		}
	}
 	if (HB_send) SendHeartBeat();//sende HB nicht im Timer
	FbfTasten2BMZ();//z.zT nur Summerab auswerten: Tasten ueber KM-Modul

}

bool isTelegramCorrect()//dieses Datagramm pruefen
{
	if (rx_counter < 2)
		return false;

	if (!(EOT_E == ReceiveArr[rx_counter - 1] && EOT_E == ReceiveArr[rx_counter - 2]))//letzten beiden Zeichen "EOT"?
		return false;

	for (int i = 0; i < rx_counter - 1; i += 2) //alle Zeichen doppelt?
	{
		if (ReceiveArr[i] != ReceiveArr[i + 1])
			return false;
	}

	return true;//letzten beiden Zeichen "EOT und alle Zeichen waren doppelt
}

void Auswert()
{
	/*Uhrzeit immer erstes Datagramm im Block - kein festes letztes Datagramm(nach Prio):
	 *-> Auswertung eben erst am Anfang vom nächsten oder nach 1sec nix empfangen?
	 *Pause zwischen Bloecken: 0-8sec(Protokollbeschr) -> IQ8 ~15sec
	 *SH251113 nur wenn dieses Datagramm korrekt: diese Msg erstellen, wenn Uhr&BlockOk auch CheckForDelete()
	*/
	uint16_t idx=0;
	char cZeichen[3]={0,0,0};
	uint8_t i=0;
	char szText[40];//3mal so gross wie RX-String

	idx = 1 * mp;//mp=2 bei Paralleltableau
	InitMsg(&E8Msg);     // Meldung Initialisieren

	//CommTxChar(COM1, ReceiveArr[idx]);// CMD

	switch ((msg_type_t)ReceiveArr[idx])//CMD ReceiveArr[2+3] bei ParTab
 	{
 		// Datum Uhrzeit Immer erster Teil eines Blocks

  	case UHRZEIT_DATUM://0xC0 = das erste empfanegne Datagramm im Paket! -> bisher alle korrekt: Check for delete
											//pruefen ob letzten Datagramme Korrekt: CheckForDelete() - sonst alte Msg erhalten da ungewiss ob diese nur nicht verstanden
  										if (is_telegram_correct)
											{
												//Uhr stellen alle 1500Datagramme = 1500
												if (!(SetTimeCtr % SET_TIME)) {
													ReadUhrZeit(true);//aktuelle Uhrzeit anpassen
													SetTimeCtr = 0;
												}
												else
												{
													ReadUhrZeit(false);//aktuelle Uhr nicht anpassen
												}
												SetTimeCtr++;        // erst nach ReadUhrZeit() inkrementieren, damit Uhrzeit zu Beginn einmal gesetzt wird.
												//CommTxString(COM1, " Uhrzeit \tBlock ende: auswerten\t");//
												CheckForDelete();    // alle Msg vom letzten Block waren korrkt: auch alte Meldungen loeschen
											}
  										//else CommTxString(COM1, " Uhrzeit aber vorher inkorrekte: Block kein CheckForDelete()\t");//

  										is_telegram_correct=true;//Uhr ist Anfang vom Block...
											break;
		case FEUER_E://0x28
											//CommTxString(COM1, " Feuer");//
												E8Msg.cModus = SET_ALARM;
												GetGruppeMelder(idx);
											break;
		case TAL_E://0x38
											//CommTxString(COM1, " TAL");//
												E8Msg.cModus = SET_TECHALARM;
												//strcpy(&E8Msg.szText1[9], "TAL");
												GetGruppeMelder(idx);
											break;
		case AE_E:				//0x6C Angesteuerte AE
												//CommTxString(COM1, "\tAnsteuerrung");//CommTxArr(COM1, ReceiveArr, rx_counter);//
												E8Msg.cModus = SET_BFSTEUERUNG;
												GetGruppeMelder(idx);
												break;
		case ZMA_E://0x4C
											//CommTxString(COM1, " VA");//
												E8Msg.cModus = SET_VORALARM; 	// SET_ALARM
												GetGruppeMelder(idx);
											break;
		case STOER_E://0x04
											//CommTxString(COM1, " Stoerung");//
												E8Msg.cModus = SET_STOERUNG;
												GetGruppeMelder(idx);
											break;
		case ABGES_E://0x58
											//CommTxString(COM1, " Absch");//
												E8Msg.cModus = SET_ABSCHALTUNG;
												GetGruppeMelder(idx);
											break;
		case STOERUNG_NETZTEIL://0x0C
												ProcessStoerungNetzteil();
											break;
	 	case STOERUNG_SCHNITTSTELLE://0xC8
												ProcessStoerungSchnittstelle();
											break;

		case TASTATUR_FREIGEGEBEN://0x44 Tastatur oder Deckel
												//CommTxString(COM1, "\tTastatur");CommTxArr(COM1, ReceiveArr, rx_counter);//
												E8Msg.cModus = SET_ABSCHALTUNG;
												GetGruppeMelder(idx);
												//ProcessTastaturFreigegeben();
											break;
		case Einsch_E: //Einschaltung: nur einmalig gesendet -> sollte man nicht auswerte
											break;
		default:					//CommTxString(COM1, " Unklar:");CommTxChar(COM1, ReceiveArr[idx]);//
											memset(szText, 0,sizeof(szText));
											for(i=0;i<(rx_counter / mp);i++)//Ausgabe in ASCII gewandelt fuer Debug
											{
												memset(cZeichen,0,sizeof(cZeichen));//inkl Textende
												itoa(ReceiveArr[mp*i],(char*)cZeichen,16);
												if(strlen((char*)cZeichen)==1)strcat(szText, "0");//fuehrende NULL
												strcat(szText, cZeichen);
												strcat(szText, " ");//Leerzeichen
											}
											printDbgLevel(DebugError, "Datagramm unbekannter MsgType:", szText);//SH250204
											break;
 	}
}

void GetGruppeMelder(int idx)//szGruppe, szMelder fuellen
{ /*                            Byte1       Byte2       Byte3       Byte4      Byte5
	/*3Byte Gruppeninformation: oooo oo01   oaaa oo10   bbbb bb11
	 *3Byte Stgrinformation:    gggg gg01   o100 rr10   bbbb bb11
	 *5Byte Melderinformation:  oooo oo01   oaaa oo10   bbbb bb11   mmmm mm01   0011 0010
	 * o=Gruppennummer
	 * g=Relais  1... 63
	 * r=Relais 64...192
	 * a=Auswahlcode =
	 * b=Bereichsnummer (bei Stgr Offset 100)
	 * m=Meldernummer
	 * Melderunformation
	 *=>Gruppe=rrgg gggg (1Bit aus Byet2 vorn
	 *
	 * FBF-LED Deutschland:
	 * 1ggg gg01  0000gg10 FW rufen
	 * g1gg gg01  0000gg10 UeE ausgeloest
	 * gg1g gg01  0000gg10 Betrieb
	 * ggg1 gg01  0000gg10 Loeschanlage ausgeloest
	 * gggg 1g01  0000gg10 Akustik ab
	 * gggg g101  0000gg10 UeE abgeschaltet
	 *
	 * FBF-LED Oesterreich
	 * g1gg gg01  0000gg10 Stoerung/Abschaltung
	 * gg1g gg01  0000gg10 Betrieb
	 * ggg1 gg01  0000gg10 Loeschanlage ausgeloest
	 * gggg 1g01  0000gg10 Brandfallsteuerung ausgeloest
	 * gggg g101  0000gg10 Sammelfeuer
	 *
	 * FBF-LED Schweiz
	 * 1ggg gg01  0000gg10 Verzoegerung aktiv
	 * g1gg 0001  0000gg10 TWG ausgeloest
	 * gg1g 0001  0000gg10 Betrieb
	 * gggg 0001  0000gg10 Pruefbetrieb aktiv
	 * gggg 1001  0000gg10 Sammelstoerung
	 * gggg 0001  0000gg10 Erkunden aktiv
	 *
	 *=> Auswertung aaaa = Herkunft
	 *   if(By2 & 0x00 ==0x00) -> FBF-LED 					(2.Byte H=0=aaaa)
	 *   if(By2 & 0x40 == 0x40|0xC0 -> Steuergruppe (2.Byte H=0100 oder 1100
	 *
	 */

	//uint16_t Li;
	//uint8_t Me;
	char szText[5] = "0000"; //Gruppe max. 4stellig

//Variante SH
	bool isMelderbezogen=false;
	uint8_t Byte2=0, Byte3=0, Byte4=0;//3Bytes mit Gruppe, Objektcode, Auswahlcode, Bereich und 1Byte Meldernummer
	uint16_t Gruppe=0;
	uint8_t Melder=0;//, Bereich=0;
	strcpy(E8Msg.szGruppe, "0000000");
	E8Msg.szGruppe[7] = '\0';

	//Byte1=ReceiveArr[idx + 1 * mp];//Gruppennummer 6Bit -> direkt in GetGruppennummer()
	Byte2=ReceiveArr[idx + 2 * mp];//Auswahlcode+2Bit Gruppennummer
	Byte3=ReceiveArr[idx + 3 * mp];//Meldernummer 6Bit (oder bei 5Byte: Bereich)
	Byte4=ReceiveArr[idx + 4 * mp];// Bei 4Byte: fix 0b00110010, Bei 5Byte(mit Bereich):Meldernummer
	//bei 5Byte: fix 0b00110010 = Byte vorher enthaelt Meldernummer

	//CommTxString(COM1, "\tGetGruppeMelder:");CommTxArr(COM1, ReceiveArr, rx_counter);//
	//CommTxString(COM1, "\t CMD:");CommTxChar(COM1, ReceiveArr[idx*mp]);//
	//CommTxString(COM1, "\t Byte1-4:");CommTxChar(COM1, Byte1);CommTxChar(COM1, Byte2);CommTxChar(COM1, Byte3);CommTxChar(COM1, Byte4);//


	//Gruppen/Melderbezogen: Datagrammlaenge: oder if(rx_counter>...)
	if     (ReceiveArr[mp*7]==0x54)
	{
		//5Datenbyte:Melderbezogen mit Bereich(5Datenbyte) (EED 9Byte / ParTab 18Byte)
		isMelderbezogen=true;
		//Bereich=Byte3>>2;
		Melder=	Byte4>>2;
	}
	else if(ReceiveArr[mp*6]==0x54) //4Datenbyte: Melderbezogen ohne Bereich (EED 8Byte / ParTab 16Byte)
	{
		isMelderbezogen=true;
		if( (Byte3&0x03)==0x01) Melder=	Byte3>>2; //Melder= Bit7...2, eigentlich letzten 2Bit=01
		else Melder=	Byte3>>1; //bei 98/1: Bit7...2=0, letzten 2Bit=11 wiso?!?!
	}
	else if(ReceiveArr[mp*5]==0x54)
	{
		isMelderbezogen=false;//3Datenbyte: Gruppenbezogen (EED 6Byte / ParTab 12Byte)
	}
	else if(ReceiveArr[mp*4]==0x54)//Tastatur (EED 5Byte / ParTab 10Byte
	{
		strcpy(E8Msg.szGruppe, (char *)s_gruppe_abschaltung_tastatur);
		strcpy(E8Msg.szMelder, (char *)s_melder_000);
		E8Msg.cModus = SET_SYSTEMABSCHALTUNG;
		strcpy(E8Msg.szText2, s_tastatur[currentLanguage]);
		fb20(E8Msg.szText2);
		E8Msg.TimeStamp = TimeStamp;
		MsgAddEsser(E8Msg);
		return;
	}

	GetGruppennummer(idx, &Gruppe);

	//Auswahlcode
	if(!isMelderbezogen && ((Byte2&0x70)==0x40) )//Bit 654=100 Steuergruppe 0x40=0b_100 __10
	{
		//Gruppennummer = Steuergruppe
		//CommTxString(COM1, " Steuergruppe");//
		strncpy(E8Msg.szGruppe, "00000AE", 7);
		if(Gruppe<3)//1+2 = UeE1 und UeE2
		{
			if(E8Msg.cModus == SET_STOERUNG)
			{
				strcpy(E8Msg.szGruppe, get_s_gruppe_stoerung_uee(Gruppe));
				E8Msg.cModus = SET_SYSTEMSTOERUNG;
			}
			if(E8Msg.cModus == SET_ABSCHALTUNG)
			{
				strcpy(E8Msg.szGruppe, get_s_gruppe_abschaltung_uee(Gruppe));
				E8Msg.cModus = SET_SYSTEMABSCHALTUNG;
			}
			else//SET_BFSTEUERUNG = Angesteuert
			{
				strcpy(E8Msg.szGruppe, get_s_gruppe_abschaltung_uee(Gruppe));
				//E8Msg.cModus = SET_BFSTEUERUNG;
			}
			strcpy(E8Msg.szMelder, (char *)s_melder_000);
			strcpy(E8Msg.szText2, get_s_uebertragungseinheit(Gruppe));
			fb20(E8Msg.szText2);
			E8Msg.TimeStamp = TimeStamp;
			MsgAddEsser(E8Msg);
			return;//fertig
		}
	}
	else if(!isMelderbezogen && ((Byte2&0x70)==0) )//Bit 654=000 FBF-LED
	{
		//FBF-LED - noch nie in Aufzeichnung gesehen
		printDbgLevel(DebugError, "IQ8/8000 LED-Zustand empfangen", 0);
		//CommTxString(COM1, " FBF-LED");//
		strncpy(E8Msg.szGruppe, "0000LED", 7);//TODO: LED schalten
	}
	//else if(!isMelderbezogen && ((Byte2&0x70)==0x10) ) CommTxString(COM1, " Gruppenbezogne Abschaltung ");//Bit 654=001 bei Abschaltung Gruppe => Gruppenbezogen
	//else	CommTxString(COM1, " Melderbezogen");//


	//szGruppe 1-4stellig
	if(Gruppe<10)				itoa(Gruppe, &szText[3], 10);//1stellig
	else if(Gruppe<100)	itoa(Gruppe, &szText[2], 10);//2stellig
	else if(Gruppe<1000)itoa(Gruppe, &szText[1], 10);//2stellig
	else 								itoa(Gruppe, szText, 10);//4stellig
	strncpy(&E8Msg.szGruppe[7], szText, 4);
	E8Msg.szGruppe[11]=0;

	//Melder
	Melder2Meldung(&E8Msg, Melder);

	//CommTxString(COM1, "\t Gruppe:");CommTxChar(COM1, Gruppe);//
	//CommTxString(COM1, " Melder:");CommTxChar(COM1, Melder);//
	//CommTxString(COM1, " Bereich:");CommTxChar(COM1, Bereich);//
	//CommTxString(COM1, "\t szGruppe:");CommTxString(COM1, E8Msg.szGruppe);//
	//CommTxString(COM1, "\t szMelder:");CommTxString(COM1, E8Msg.szMelder);//
	//CommTxChar(COM1, '\t');//

	//Format5_2(&E8Msg);
	MsgAddEsser(E8Msg);


/*Variante alt
	if (GetGruppennummer(idx, &Li))
	{
		Me = GetMelder(idx);

		if ((ReceiveArr[idx + 2 * mp] & 0x40) == 0x40)  // DM090930 Byte 2   0x40 ==> Steuergruppe
		{
			if (1 == Li) // UE1
			{
				if (E8Msg.cModus == SET_STOERUNG)
					ProcessStoerungUE();
				if (E8Msg.cModus == SET_ABSCHALTUNG)
					ProcessAbschaltUE();
				return;									// ##DM130130
			}
			if (2 == Li) // UE2 #CHK 180919
			{
				if (E8Msg.cModus == SET_STOERUNG)
					ProcessStoerungUE2();
				if (E8Msg.cModus == SET_ABSCHALTUNG)
					ProcessAbschaltUE2();
				return;									// ##DM130130
			}
			//Me = 64;   // DM090930 Bei Steuergruppen wird Melder auf 64 gesetzt
			Me = 0;   // SH250205 wiso war 64??? -> Melder=0
		}

		//Gruppe
		itoa(Li, szText, 10);
		strncpy(E8Msg.szGruppe, "000000", 6);////SH200302 entfaellt
		E8Msg.szGruppe[6] = '\0';
		strncat(E8Msg.szGruppe, szText, 5);

		//Melder
		Melder2Meldung(&E8Msg, Me);
		GetLinie5(&E8Msg);

		MsgAddEsser(E8Msg);
	}
	*/
}

int GetGruppennummer(uint16_t idx, uint16_t *Linie)//MGr -> *Linie
{
	uint16_t l, k, m, n;
	l = ( ReceiveArr[idx + 1 * mp] >> 2) & 0x3F;    				//   { Byte 1  Bit7...2 = Gruppe 0 ..63 }
	k = ((ReceiveArr[idx + 2 * mp] >> 2) & 0x03) * 64;    	//   { Byte 2  Bit3...2 = Gruppe 64.. 192 }

	m = ((ReceiveArr[idx + 3 * mp] & 0x03) == 0x03)					//Byte3 Bit7...2 = Bereich
		? ((ReceiveArr[idx + 3 * mp] >> 2) & 0x3F) * 100
		: 0;

	n = ((ReceiveArr[idx + 2 * mp] & 0x80) == 0x80)					//Byte2 Bit7=hoechstes Bit Gruppe
		? 6400
		: 0;

	*Linie = n + m + k + l;

	return (((ReceiveArr[idx + 1 * mp] & 0x01) == 0x01) && ((ReceiveArr[idx + 2 * mp] & 0x02) == 0x02));
}

void MsgAddEsser(struct MELDUNG NewMsg) //Art in Text1(AE-Nummer in Text2)
{
	struct MELDUNG *NewSuchMsg;

	fb20(NewMsg.szText1);
	fb20(NewMsg.szText2);
	fb20(NewMsg.szText3);
	NewMsg.TimeStamp = TimeStamp;
	//uint8_t i=0;

	Leding0(NewMsg.szGruppe, 11);
	NewSuchMsg = SuchMsg(NewMsg, FirstMessage);

	if (NewSuchMsg) //gibts schon
	{
		activate(NewSuchMsg->msg_info);
	}
	else //neue Meldung
	{
		Format5_2(&NewMsg);
		activate(NewMsg.msg_info);
		// MS220429: Aus utils.c hierher geschoben. Bei Steuergruppen wird Melder 64 durch 0 in Text1 ersetzt
		if (strIn(NewMsg.szMelder, "64"))
			strcpy(NewMsg.szMelder, (char *)s_melder_000);

		switch (NewMsg.cModus) {
			case SET_VORALARM:
				strncpy(&NewMsg.szText1[9], s_voralarm_12[currentLanguage], 11);
				break;
			case SET_ALARM:
				strncpy(&NewMsg.szText1[9], s_feuer_12[currentLanguage], 11);
				break;
			case SET_STOERUNG:
			case SET_SYSTEMSTOERUNG:
				strncpy(&NewMsg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG), 11);
				break;
			case SET_ABSCHALTUNG:
			case SET_SYSTEMABSCHALTUNG:
				strncpy(&NewMsg.szText1[9], get_s_abschaltung(LEN_12), 11);
				break;
			case SET_TECHALARM:
				strncpy(&NewMsg.szText1[9], s_techalarm_12[currentLanguage], 11);
				break;
			case SET_BFSTEUERUNG://Angesteuerte AE
				strncpy(&NewMsg.szText1[9],get_s_brandfallsteuerung(LEN_12),11);//SH250205
				/*
				strcpy(NewMsg.szText2, "          AE: ");//AE-Ne = szGruppe
				//for(i=0;i<10;i++)if(NewMsg.szText2[i]!=0)break;
				strcat(NewMsg.szText2, &NewMsg.szGruppe[9]);
				fb20(NewMsg.szText2);
				//strcpy(NewMsg.szText3, NewMsg.szGruppe);strcat(NewMsg.szText3,"/");strcat(NewMsg.szText2, NewMsg.szMelder);//AE-Nr
				 */
				break;
			default:
				printDbgLevelHex(DebugBmzIfWarning, "Habe für den szText1 nicht berücksichtigten cModus gefunden ", NewMsg.cModus);
				return;//SH250210 kein MsgAdd() !
				break;//sinnlos
		}


		if(!strncmp(NewMsg.szGruppe, "00000AE", 7) )//nur relevant wenn Syscon & P&P-Texte (nur P&P bei IQ8 unueblich)
		{
			strcpy(NewMsg.szText2, "          AE: ");//AE-Ne = szGruppe
			//for(i=0;i<10;i++)if(NewMsg.szText2[i]!=0)break;
			strcat(NewMsg.szText2, &NewMsg.szGruppe[9]);
			fb20(NewMsg.szText2);
			//strcpy(NewMsg.szText3, NewMsg.szGruppe);strcat(NewMsg.szText3,"/");strcat(NewMsg.szText2, NewMsg.szMelder);//AE-Nr

		}

		MsgAdd(NewMsg, sSrcBmz);		// MS220429: sSrcBmz hinzugefuegt
	}	
}

void	ReadUhrZeit(bool set_sm4_time)		// 1C 1C C0 C0 4D 4D 3E 3E 40 40 2D 2D 22 22 54 54
{
	tm_t tb;

	tb.tm_sec = 0;
	tb.tm_min  = (ReceiveArr[2 * mp] >> 2) & 0x3F;        // { Byte 1  Bit 2 bis 7 Minute }
	tb.tm_hour = (ReceiveArr[3 * mp] >> 2) & 0x3F;        // { Byte 2  Bit 2 bis 7 Stunde }

	tb.tm_mon  = ((ReceiveArr[5 * mp] >> 2) & 0x3F) - 1;  // { Byte 4  Bit 2 bis 7 Monat }
	tb.tm_mday = ( ReceiveArr[6 * mp] >> 2) & 0x3F;       // { Byte 5  Bit 2 bis 7 Tag }
	tb.tm_year = current_time.tm_year;                    // Jahr von SM4 uebernehmen (wird nicht mit gesendet)
	TimeStamp = GetUxTimeFromDt(&tb);

	if (set_sm4_time)
		SetTimeFromBMZ(TimeStamp);
}

void CheckForDelete()
{
	MELDUNG_T *msg_ptr = FirstMessage;
	// Alle Meldungen iterieren
	while (msg_ptr) {
		// Meldung wurde eben hinzugefuegt -> beim naechsten Mal als loeschbar markieren
		if (is_active(msg_ptr->msg_info)) {
			deactivate(msg_ptr->msg_info);
			msg_ptr = msg_ptr->next;
		// Fatstoerungen nicht loeschen, sondern nur Meldungen von der BMZ
		} else if (msg_ptr->cModus == SET_FATSTOERUNG || msg_ptr->cModus == RESET_FATSTOERUNG) {
			msg_ptr = msg_ptr->next;
		// zu loeschende Nachricht gefunden
		} else {
			// Beim Loeschen: zu loeschende Nachricht kopieren, cModus auf RESET setzen und dann MsgDelete
			if (msg_ptr->msg_info & already_deleted) {
				msg_ptr = msg_ptr->next;
			} else {
				msg_ptr->msg_info |= already_deleted;
				MELDUNG_T copy_msg;
				InitMsg(&copy_msg);
				memcpy(&copy_msg, msg_ptr, sizeof(MELDUNG_T));
				//copy_msg.cModus = msg_ptr->cModus + SET_TO_RESET;		// cModus: SET -> RESET
				copy_msg.cModus=RESET_MSGALL;//SH250207 gefahr gebannt dass ungueltiger Modus
				msg_ptr = msg_ptr->next;
				MsgDelete(copy_msg, sSrcBmz);
			}
		}
	}
	return;
}










void ProcessStoerungSchnittstelle()
{
	// Nummer der Schnittstlle 2Byte: ssss ss01 0101 0010
	struct MELDUNG EMsg;
	InitMsg(&EMsg);  
	strcpy(EMsg.szGruppe, get_s_gruppe_stoerung_com(0));
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(EMsg.szText2, s_schnittstelle[currentLanguage]);
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    

void ProcessStoerungNetzteil()
{
	//Zentralennummer 2Byte: zzzz zz01 01010010
	struct MELDUNG EMsg;
	InitMsg(&EMsg);  
	strcpy(EMsg.szGruppe, s_gruppe_stoerung_spannungsversorgung);
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(EMsg.szText2, (char *)s_allgemein_netzteil[currentLanguage]);
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    
/*
void ProcessStoerungUE()
{
	struct MELDUNG EMsg;
	InitMsg(&EMsg); 
	
	//if(FatHeader.szErweiterungen[1] & 0x40)	// MS220429
	if (sysconpro_config.SonderTextUEStoerungMuenchen())				// MS220429: Angepasst an SM4
		strcpy(EMsg.szGruppe, get_s_gruppe_stoerung_uee(1));
	else
		strcpy(EMsg.szGruppe, get_s_gruppe_stoerung_uee(0));
		
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(EMsg.szText2, get_s_uebertragungseinheit(1));
	fb20(EMsg.szText1);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    

void ProcessStoerungUE2()
{
	struct MELDUNG EMsg;
	InitMsg(&EMsg); 
	
	//if(FatHeader.szErweiterungen[1] & 0x40)	// MS220429	 
	if (sysconpro_config.SonderTextUEStoerungMuenchen())				// MS220429: Angepasst an SM4
		strcpy(EMsg.szGruppe,get_s_gruppe_stoerung_uee(3));
	else
		strcpy(EMsg.szGruppe,get_s_gruppe_stoerung_uee(2));
		
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMSTOERUNG;
	strcpy(EMsg.szText2, get_s_uebertragungseinheit(2));
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    

void ProcessAbschaltUE()
{
	struct MELDUNG EMsg;
	InitMsg(&EMsg);  
	strcpy(EMsg.szGruppe, get_s_gruppe_abschaltung_uee(0));
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(EMsg.szText2, get_s_uebertragungseinheit(1));
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    

void ProcessAbschaltUE2()
{
	struct MELDUNG EMsg;
	InitMsg(&EMsg);  
	strcpy(EMsg.szGruppe, get_s_gruppe_abschaltung_uee(2));
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(EMsg.szText2, get_s_uebertragungseinheit(2));
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}    
/*
void ProcessTastaturFreigegeben()
{
	//Tuer/Tast: zzzz zz01 x101 zz10   z=Zentralennummer
	struct MELDUNG EMsg;
	InitMsg(&EMsg); 
	strcpy(EMsg.szGruppe, (char *)s_gruppe_abschaltung_tastatur);
	strcpy(EMsg.szMelder, (char *)s_melder_000);
	EMsg.cModus = SET_SYSTEMABSCHALTUNG;
	strcpy(EMsg.szText2, s_tastatur[currentLanguage]);
	fb20(EMsg.szText2);
	EMsg.TimeStamp = TimeStamp;
	MsgAddEsser(EMsg);
}
*/



//-------------MS220421 TESTEN DER FBF-TASTER---------------------------------------------------
/*
void setupFBFTastenStates()//in InitBMZ()
{
	//Array immer Taste+ Status
	st[0].OutElement = Taste_Brandfall;
	st[0].OutState = T_UP;
	st[1].OutElement = Taste_UE_Ab;
	st[1].OutState = T_UP;
	st[2].OutElement = Taste_UE_Pruefen;
	st[2].OutState = T_UP;
	st[3].OutElement = Taste_Akustik;
	st[3].OutState = T_UP;
	st[4].OutElement = Taste_BMZ_Rueck;
	st[4].OutState = T_UP;
}

//FIXME: Vor der Benutzung evtl. drauf achten, dass BMZ Rueckstellen nur noch als T_DOWN ins Array gelegt wird (kommend vom jeweiligen Frontend)
void switchTaster()
{
	if (st[idx].OutState == T_UP)
		st[idx].OutState = T_DOWN;
	else
		st[idx].OutState = T_UP;

	memset(dbg_msg, 0, sizeof(dbg_msg));

	FBFTaste2Arr(st[idx].OutElement, st[idx].OutState);

	switch (st[idx].OutElement)
	{
		case Taste_Brandfall:
			strcat(dbg_msg, "Brandfall / ");
			break;
		case Taste_UE_Ab:
			strcat(dbg_msg, "UE ab / ");
			break;
		case Taste_UE_Pruefen:
			strcat(dbg_msg, "UE pruefen / ");
			break;
		case Taste_Akustik:
			strcat(dbg_msg, "Akustik / ");
			break;
		case Taste_BMZ_Rueck:
			strcat(dbg_msg, "BMZ ruecksetzen / ");
			break;
	}
	if (st[idx].OutState == T_UP)
		strcat(dbg_msg, "losgelassen");
	else
		strcat(dbg_msg, "gedrueckt");

	printDbgLevel(DebugBmzIfInfo, "Taste / Status ", dbg_msg);

	idx = ++idx % 5;
}
*/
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
			case Taste_Summer_Ab: summer_pressed(); break;//SH250821 lokalen Summer aus
			default:
						//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
						break;
			}//switch
	}
}


#endif//ifdef BMZ_
