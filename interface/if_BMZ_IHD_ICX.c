
//#if defined(BMZ_DC3500) || defined(BMZ_Advanced)
/**************************************************************************************************************
*                                                                                                							*
*  FILE        :BMZ_Detect_dc3500.c                                                              							*
*  DATE        :16.05.2024                                                                       							*
*  DESCRIPTION :Auswertung Detectomat dc3500 RS485                                               							*
*  CPU TYPE    :unabhaengig                                                                       						*
*  Created			:M.S. in Anlehnung an SM3-Version                                                      				*
*  Rev.        :1.0                                                                        										*
*                                                                                                							*
*	 MS240524 Uebernommen von SM3																																								*
*	 SH240805 auch 3Zeilen Text                                                                           			*
*	 SH251222 unsigned int -> unsigned short; Texte korrigiert: Text1 immer 5Leerzeichen vorn, LastFBF enthielt Taster und LED=Vermischung!
*	 SH260112 ueberarbeitet und nun allgemeine Anpassung IHD und ICX
*	 SH260126 BMZ_Meld -> Ifam_Meld umbenannt
*	 SH260227 DC3500(ICX) und Telenot(IHD) FBF-Absch nur aus LEDs, keine Unterscheidung ob von FBF oder BMZ
*	 SH260520 mit/ohne FBF(Datagrammlaenge) abh. von UgisDeviceContent
*	 SH261029 "Neuer Standard" text immer Zeile 2-3
**************************************************************************************************************/
#include "init.h"
#include <checksum.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

#include "BMZ_Interface.h"
//#include "BMZ_Detect_dc3500.h"
#include "if_BMZ_IHD_ICX.h"
#include "init.h"
#include "meldungen.h"
#include "seriell.h"
#include "string.h"
#include "timer.h"
#include "utils.h"
#include "timeUTC.h"
#include "moduldata.h"
#include "UGISbus.h"
#include "anzeige.h"
#include "strings.h"
#include "rtc.h"

/*
Noch offen:
*CRC-Pruefung wieder aktivieren? (Hertek immer falsch)
*Bei LeitungsstoerungOn() nicht wieder: "DetFlag |= PROT_UNKNOWN; Datagrammcount=0" (Hertek nur IHD)
*/

/* Unterscheidung IHD/ICX:
 * in szBMZTyp[21] letzten 3Zeichen frei fuer IHD/ICX(automatisch in ProcessBMZ)
 * IHD:
 * Datagramm: 0x05 ...ASCII... 0x0D
 *            0x01 ...ASCII... 0x0D
 *
 * ICX:
 * Datagramm: 0x04 ...ASCII... 0x0D
 *
 * DetFlag = FIRSTSTART | PROT_UNKNOWN;	//FirstStart, IHD unsicher: bei Start
 * DetFlag |= ICX;	DetFlag &= ~IHD; 		//-> ICX
 */


//defines DetFlag
/*enum det_flags {
	PROT_UNKNOWN = 1 << 0,//0x01 noch unsicher ob IHD oder ICX
	ICX          = 1 << 1,//0x02 sicher ICX
	IHD          = 1 << 2,//0x04 sicher IHD
	FIRSTSTART   = 1 << 3,//0x08 erstes datagramm: VERSIONSANTWORT
	NEXTFBFBMZ   = 1 << 4,//0x10 gesetzt bei CMD=13FF = folgende FBF-Fkt. von Menu ausgefuehrt
};*/

/* Zentralen mit IFAM-Protokoll
 * ----------------------------
 * Hertec Penta / Advanced: IHD oder SchranerInterface
 * 	                  sendet immer SMS ohne FBF aber immer wieder CMD=1E=FBF only
 * 	                  Nutzt NEXTFBFBMZ -> Unterscheidung FBF-Absch von BMZ oder FBF. FBF-Absch fuer FAT nicht nur aus LEDs
 *
 * Detectomat DC3500: IHD & ICX(frueher nur IHD) automatische Auswahl(Pollt Anfangs beide Protokolle - wenn möglich ICX)
 * 										SH260227 FBF-Absch nur aus LEDs weil BMZ sendet Zuschalt und sofort Absch wenn Zuschaltung aber Funktion noch von BMZ abgeschaltet-> zu schnell fuer UGIS-Bus
 *
 * Telenot Hifier: 2 verschiedene IHD (frueher nur IHD): "deutsches FAT"(AkAb als Taster) und "IFAM4000"=empfohlen
 *                   SH260227 Absch-FBF nur aus LEDs dass nix doppelt(eigentlich Unterscheidung von FBF oder BMZ moeglich)
 *
 * UTC 2X: IHD
 */


#if defined(BMZ_Advanced) || defined(BMZ_DC3500) || defined(BMZ_Telenot) || defined(BMZ_UTC_2X)// //und andere... vorerst Platz sparen - eigentlich sollte Linker-Optimizer alles raus nehmen was nicht genutzt

det_flags_t DetFlag;//IHD/ICX Status: Bit0:1=sicher|0=unsicher Bit1:0=IHD|1=ICX; Bit2: 1=FirstStart


enum telegram_status {
	TELEGRAM_OK,
	TELEGRAM_WRONG_LEN,
	TELEGRAM_WRONG_CRC,
	TELEGRAM_WRONG_ADDR,
	TELEGRAM_UNKNOWN,
};

enum antwort_type {
	VERSIONSANTWORT,
	UNKLARANTWORT,
	STANDARDANTWORT
};

// Prototypen(ststic=nur in diesem Modul)
// IHD
static enum telegram_status CheckTel_IHD(void);//Laenge, Adresse, CRC pruefen und Auswerten(ProcTel oder ProcSMS)
static void Tel_IHD(void);//analyse anch CMD ehem. ProcTel()
static void SMS_IHD(void);//emem. ProcSMS()
static void CMD_IHD(void);//ehem. ProcFat

// ICX
static enum telegram_status CheckTel_ICX(void);//Laenge, Adresse, CRC pruefen und Auswerten(ProcTel oder ProcSMS)
static void Tel_ICX(void);//analyse anch CMD = CMD_IHD+Tel_IHD

// Gemeinsam IHD und ICX
static void TextID(void);//Text hinzu, ID->Gr bei Stoe ehem. EvalFat()
static void TextID_Gruppenbezogen(void);
static void TextID_Einzelmelderbezogen(void);
static void TextID_Systemmeldungen(void);
static void UpdateFbfLeds(unsigned char mask);
static void GetKeyFBF(void);//Taste(Arr)->
static void RespFat(enum antwort_type type);//Antwort an BMZ
static void MsgAddDC3500(struct MELDUNG NewMsg);//MsgAdd

// Hilfsroutinen, Zahlenkonvertierung,- formatierung etc.
static void Set_SB(unsigned char *pos, unsigned char value);
static void CheckIHD_ICX(void);//Timer am Anfang 5Datagramme nur zuhoeren ob IHD oder ICX
static void OnTimer_BMZr_Ifam(void);				//Timer BMZrueck und SummerAb fuer 3sec mit Poll an BMZ senden(dann hats hoff verstanden)
static void OnTimer_NoColdstart(void);//SH260112 Kaltstart nur einmalig in 5sec ausfuehren
static void OnTimer_BMZbusy(void);//alle Meldungen loeschen - noch nicht BMZ antworten
static void OnTimer_TimeoutRX(void); //EmpfangsBufferCounter=0 wenn 200ms nix empfangen
static void OnTimer_Leitungsstoerung(void);
static void KonvertTimeIcx(char* sTime);//konvertiere: hhmmssYYMMDD -> DD.MM.20YY hh:mm:ss
//void Asc4dec (unsigned long nWert, char* szText);//ASCII(hex)->dec(text)

// Globale Variablen
struct MELDUNG Ifam_Meld;					//prototyp fuer Empfangene Meldung

timer_t m_Timer_RXTimeout = INIT_TIMER; 	//Timer wenn 200ms nix empfangen BMZ_RC=0
timer_t m_Timer_BMZbusy   = INIT_TIMER;		//Timer nach Zentralenreset erst alles aufgelaufenes abarbeiten (noch nicht antworten - reinquatschgefahr)
timer_t m_Timer_BMZR_det  = INIT_TIMER; 	//Timer BMZ ruecksetzen 3sec übertragen an BMZ
timer_t m_Timer_NoColdstart=INIT_TIMER;		//SH260112 Kaltstart nur einmal in 5sec(alle Msg loeschen)
//timer_t m_Timer_CheckICX	=	INIT_TIMER;		//SH260112 erst mal nur ICX probiern

bool is_busy = false; 						// Modul beschaeftigt mit Zentralenreset
bool NoColdstart=false;						//Nur einmal alle Meldungen loeschen in 5sec moeglich(Kaltstart bei IHD Hifire mehrmals gesendet

uint8_t Datagrammcount=0;					//SH260112 am Anfang 5Datagramme empfang ohne Antwort: entscheiden ob IHD oder ICX(ICX-BMZ pollen auch IHD ->ICX Prio)
unsigned char cR_NodeAdr; 				//eigene Adresse(Syscon)
unsigned char BMZ_RB[255];        //Eingangspuffer
unsigned char BMZ_RC;             //Counter für Eingangspuffer
unsigned char ASCII_RB[200];			//BMZ_RB 2hex->1ASCII ausser Text bereits fertig
				 char TelText[66];				//ICX Meldertext aus Datagramm SH180409 (SH210915 [41->66])


unsigned char BMZ_SC;             //Counter für Sendespuffer
unsigned char KeysFBF = 0x00; 		//aktuelle Tastenstaende FBF
//unsigned char LastKeyFBF = 0x00;	//letzter FBF-Taste //braucht man nicht: immer aktuellen senden
unsigned char TelFBF;							//FBF-LED-Status aus letzten Telegramm
unsigned char LastLedFBF=0;				//SH251222 war vermischt mit Tastern!!(gab nur ein "LstFBF")

//Status aus telegramm:
//TelFBF
unsigned char TelErr;
unsigned char Meldernummer; 			//Meldernummer aus letzten Telegramm
//unsigned short  TelZoneh;			//Gruppennummer aus letzten Telegramm(IHD)
unsigned long TelZone=0; //SH260112 Zone 8Byte: 0xFFFFFFFF=4294967295 (10stellig

unsigned char TelStgr;			//Steuergruppe nur bei ICX
unsigned char TelLength;		//Datagrammlaenge aus Datagramm: Byte aus ASCII(2Byte->1Byte ASCII) außer Text: direkt ASCII

//ICX: defines wichtiges aus Datagramm als ASCIIhex[#define]
//Stelle im ASCII_RB[] = in ASCII gewandelte Zeichen
//			TelLength //globale variable
const uint8_t LENGTH_IDX = 0x00;//ASCII-Zeichen inkl. CRC zzgl. 0x04...0x0D
const uint8_t ADDRESS_IDX = 0x01;
const uint8_t FBF_IDX = 0x08;
const uint8_t CMD_IDX = 0x0A;//10-11 = CMD
const uint8_t STATUS_IDX = 0x0C;
const uint8_t ZONE_L_IDX = 0x0E;//14 MGruppe //SH210823 14=TelZoneL
const uint8_t ZONE_H_IDX = 0x0F;
const uint8_t UNKLAR_IDX = 0x0D;//13 Unklar vorerst gedacht ZoneH //SH210823 das ist TelZoneH
const uint8_t MELDER_IDX = 0x12;//Melder
const uint8_t STRGRPPN_IDX = 0x13;
#define CRC_IDX (TelLength - 2)//CRC

extern com_t COM_BMZ;//in Anpassung


//IHD/ICX Status: Bit0:1=sicher|0=unsicher Bit1:0=IHD|1=ICX; Bit2: 1=FirstStart

//IHD:
//spezielle FBF status
unsigned short TelCMD;			//cmd = Alarm, Stoe, ... vor SH210909 auch ICX dann nur noch fuer IHD
unsigned char PanaAck;	//ACK mit Resetinfo/Sendebestaetigung senden
unsigned char PanaUpd;
unsigned char PanaErr;

uint8_t m_Timer_Leitungsstoerung = INIT_TIMER;	// Timer Leitungsstoerung

//Timer------------------------------------------------------------------------------------------------------------------------
void OnTimer_BMZr_Ifam (void)
{
  //KeysFBF &= ~0x11;//BMZr und UeE pruef losgelassen
  KeysFBF &= ~0x51;//BMZr und SummerAb losgelassen
  StoppTimer(m_Timer_BMZR_det);
}
void OnTimer_TimeoutRX (void)//EmpfangsbufferCounter=0 wenn 200ms nix empfangen
{
	//CommTxString(COM1, "\rERROR TimeoutRX:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
	printDbgLevelFormat(DebugBmzIfInfo, "\n§ ERROR TimeoutRX");//SH260318
	BMZ_RC = 0;
	memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
	StoppTimer(m_Timer_RXTimeout);
}

void OnTimer_BMZbusy (void)//alle Meldungen loeschen - noch nicht BMZ antworten
{
	StoppTimer(m_Timer_BMZbusy);
	KillTimer(&m_Timer_BMZbusy);//SH260112 weil erst bei Ereignis SetTimer -> sonst mehrfach SetTimer moeglich
	is_busy = false;//wieder alles i.o.  wieder antworten
}
void OnTimer_NoColdstart(void)
{
	StoppTimer(m_Timer_NoColdstart);
	KillTimer(&m_Timer_NoColdstart);
	NoColdstart=false;// wieder moegloch alle Msg durch Kaltstartdatagramm zu loeschen
}
void OnTimer_Leitungsstoerung(void)
{
	LeitungsstoerungOn();
	//DetFlag |= PROT_UNKNOWN; /raus: wüde bei Hertek auch pruefen ob IHD oder ICX...
	//Datagrammcount=0;
}
//void LeitungsstoerungOn(void) siehe anzeige.c
//void LeitungsstoerungOff(void) siehe anzeige.c

//Init------------------------------------------------------------------------------------------------------------------------
void InitBMZ_IHD_ICX(void)//andere BMZ: Init Schnittstelle, IHD/ICX dort entschieden
{
	//Erst Init BMZ:
	//Hertek: nur IHD br19200 8n1 (oder SchranerInterface)
	//DC3500: IHD und ICX br57600 8n1
	//Telenot:IHD und ICX br19200 8n1


	//Allgem. Init IHD/ICX:
	if(DetFlag & PROT_UNKNOWN)//BMZ kann IHD und ICX
	{
		DetFlag &= ~ICX;	DetFlag &= ~IHD;	//vorerst kein IHD&ICX wenn unbekannt
		strcpy(&szBMZTyp[17],"UKN");
	}
	else if( DetFlag & IHD)			strcpy(&szBMZTyp[17],"IHD");
	else if( DetFlag & ICX)			strcpy(&szBMZTyp[17],"ICX");

	m_Timer_Leitungsstoerung = SetTimer(30000, OnTimer_Leitungsstoerung);
  m_Timer_RXTimeout = SetTimer(200, OnTimer_TimeoutRX);//EmpfangsBufferCounter BMZ_RC=0
  StoppTimer(m_Timer_RXTimeout);

	if (deviceConfig->cBmzAdr == 0x00 || deviceConfig->cBmzAdr > 0x1f) {            // nicht oder fehlerhaft versorgt
		if (cMyAdr > 0 && cMyAdr < 0x20)                                  // "eigene"Adresse prüfen
			cR_NodeAdr = cMyAdr;                                            // RED übernehmen wenn gültig
		else
			cR_NodeAdr = 1;                                              // sonst default "1"
  } else
		cR_NodeAdr = deviceConfig->cBmzAdr;

  BMZ_RC  = 0;
  PanaUpd = 0;
  PanaErr = 0;
  PanaAck = 2;
  Datagrammcount=0;

}

//------------------------------------------------------------------------------------------------------------------------
//***************************************************
//Funktion:	ProcessBMZ
//			Schnittstelle abrufen -> Empfangsbuffer BMZ_RB[]
//			Entscheidung ob IHD oder ICX
//In:
//Out:	BMZ_RB[BMZ_RC]
//***************************************************
void ProcessBMZ_IHD_ICX(void)//anderer Name ehem. ProcessBMZ()
{
	//Puffer aufbauen
  unsigned char c;
  enum telegram_status tel_stat;
  //static uint8_t ProtVers=0; //nur Protokollversion

  GetKeyFBF();//FBF-Tasten abholen aus Array

	if (is_busy)
		return;//warten bis Reset fertig: Zeichen im RingSpeicher lassen

	while (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1)) {
		//ReStartTimer(m_Timer_RXTimeout);//wenn 800ms nix empfangen: OnTimer_TimeoutRX(): BMZ_RC=0; memset(BMZ_RB)

		if (BMZ_RC) 														//tel. in Aufzeichnung
		{
      BMZ_RB[BMZ_RC++] = c;
			if(c == 0x0d)//Datagrammende IHD+ICX
			{
				//CommTxString(COM1, "\rTel:");CommTxChar(COM1, DetFlag);CommTxArr(COM1, BMZ_RB, BMZ_RC);//
				//Noch Protokollpruefung:
				if(DetFlag & PROT_UNKNOWN)
				{
					CheckIHD_ICX();
					return;//nur entscheiden, BMZ_RB bereits geloescht
				}

				//Normaler Betrieb:
				if(DetFlag & ICX)//if (BMZ_RB[0] == 0x04)	 //Telegramm fertig ICX
				{
				 	 if( (BMZ_RB[0] == 0x01) || (BMZ_RB[0] == 0x05) )//=IHD - eigentlich war IHD sicher??? Kommt am Anfang da DC3500 alle Adressen in IHD+ICX pollt
					{
						//CommTxString(COM1, "\rWiso IHD? War doch ICX:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
						//aendern: szBMZ und DetFlag
						//DetFlag |= ICX;	DetFlag &= ~IHD;	//ICX mit Prio
						BMZ_RC = 0;								//fertig
						memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
						StoppTimer(m_Timer_RXTimeout);
						return;
					}
					PanaAck = 0x04;
					//CommTxString(COM1, "\r\rICX-Tel:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
					tel_stat = CheckTel_ICX();			//0=i.O.
					if (tel_stat == TELEGRAM_OK)
						Tel_ICX();//Auswertung
				}
				else if(DetFlag & IHD)//else if ( (BMZ_RB[0] == 0x01) || (BMZ_RB[0] == 0x05) )	 //Telegramm fertig IHD
				{
					/*if(BMZ_RB[0] == 0x04)//=ICX - eigentlich war IHD sicher???
					{
						//CommTxString(COM1, "\rWiso IHD? War doch ICX???");//
						//aendern: szBMZ und DetFlag
						//DetFlag |= IHD;	DetFlag &= ~ICX;	/ICX mit Prio!
						BMZ_RC = 0;								//fertig
						memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
						return;
					}*/
					PanaAck = 0x04;					//Data transmit-request senden
					//CommTxString(COM1, "\rIHD-Tel:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
					tel_stat = CheckTel_IHD();			//Laenge, Adresse, CRC prüfen -> Auswerten(Tel_IHD oder SMS_IHD)
				}
				//else: Ende aber kein gueltiger Anfang - gibts nicht da nie angefangen

				//TODO Fehler: DetFlag&IHD aber nur ICX empfangen

				BMZ_RC = 0;								//fertig
				memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
				StoppTimer(m_Timer_RXTimeout);
			}//Telegrammende

			//Error
			if((c==0x04 && BMZ_RC>1) 								//Err doppelter Datagrammanfang ICX
			||((c==0x01 || c==0x05) && BMZ_RC>1 ) )	//Err doppelter Datagrammanfang IHD
			{
				BMZ_RC=1,
				BMZ_RB[0]=c;
				ReStartTimer(m_Timer_RXTimeout);//wenn 800ms nix empfangen: OnTimer_TimeoutRX(): BMZ_RC=0; memset(BMZ_RB)
				//CommTxString(COM1, "\rERROR DblStart:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
				printDbgLevelFormat(DebugBmzIfInfo, "\n§ Error DblStart");//SH260318
			}
    }
		else if( (c==0x01) || (c==0x04) || (c==0x05) ) //BMZ_RC==0 ->TelStart IHD&ICX
		{
 			BMZ_RB[BMZ_RC++] = c;
			InitMsg(&Ifam_Meld);
			Meldernummer = 0xff; //Meldernummer vorbelegen
			ReStartTimer(m_Timer_RXTimeout);//wenn 800ms nix empfangen: OnTimer_TimeoutRX(): BMZ_RC=0; memset(BMZ_RB)
		}
		//else: mitten im datagramm: warten auf Anfang

		if(BMZ_RC > 250)  //Ueberlauf verhindern SH210510
		{
			BMZ_RC = 0;													// fertig
			memset(BMZ_RB, 0, sizeof(BMZ_RB)); 	// leer
			StoppTimer(m_Timer_RXTimeout);
			printDbgLevelFormat(DebugBmzIfInfo, "\n§ Error Ueberlauf Buffer");//SH260318
		}
  }//while
}

void CheckIHD_ICX(void)//Analyse nach ersten 5Datagrammen: IHD oder auch ICX(Prio)
{
	if((DetFlag & PROT_UNKNOWN)==0) return;//bereits entschieden
	if(Datagrammcount<10)Datagrammcount++;//kein ueberlauf
	//CommTxString(COM1, "\r D-Count:");CommTxChar(COM1, Datagrammcount);CommTxChar(COM1, DetFlag);//

	//Noch in Pruefung:
	if ( (BMZ_RB[0] == 0x01) || (BMZ_RB[0] == 0x05) )	 //Telegramm fertig IHD
	{
		DetFlag |= IHD;
		BMZ_RC = 0;								//fertig
		memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
		StoppTimer(m_Timer_RXTimeout);
	}
	if (BMZ_RB[0] == 0x04)	 //Telegramm fertig ICX
	{
		DetFlag |= ICX;
		BMZ_RC = 0;								//fertig
		memset(BMZ_RB, 0, sizeof(BMZ_RB));//leer
		StoppTimer(m_Timer_RXTimeout);
	}

	//Nun entscheiden
	if(Datagrammcount>5)
	{
		DetFlag &= ~PROT_UNKNOWN;//bekannt SH260112
		//CommTxString(COM1,"\rCheckIHD_ICX:");//

		if( DetFlag & ICX)//ICX mit Prio
		{
			DetFlag |= ICX;	DetFlag &= ~IHD;	//ICX
			strcpy(&szBMZTyp[17],"ICX");
			//CommTxString(COM1," ->ICX");//
		}
		else if( DetFlag & IHD)
		{
			DetFlag &= ~ICX;	DetFlag |= IHD;	//IHD
			strcpy(&szBMZTyp[17],"IHD");
			//CommTxString(COM1," ->IHD");//
		}
		else//bisher weder IHD noch ICX empfangen
		{
			//CommTxString(COM1, " noch UNBEKANNT IHD/ICX");//
			DetFlag &= ~ICX;	DetFlag &= ~IHD;	//nix
			DetFlag |= PROT_UNKNOWN;
			Datagrammcount=0;//nochmal 5Datagramme abwarten
		}
		//CommTxChar(COM1, DetFlag);//
	}
}

//***************************************************
//Funktion: CheckTel_ICX
//			wenn ICX Laenge, CRC, Adresse pruefen
//
//In:		BMZ_RB[BMZ_RC]
//Out:	ASCII_RB[] //ASCII umgerechent in hex
//***************************************************
enum telegram_status CheckTel_ICX(void) { //Laenge, Adresse, CRC prüfen und Auswerten->Tel_ICX()
	uint8_t CountRB = 0;			//Zaehler in Bearbeitung RB
	uint8_t CountASCII = 0;
	uint8_t CountCRC = 0;
	uint16_t CRC_tmp = 0;
	uint8_t TextMode = 0;//Text separieren
	//Ganzes Array 2Hex -> 1ASCII(hec), Text wenn vorhanden zus. in TelText[]
  CountRB = 1;			//Zaehler Zaehler BMZ_RB[]
	CountASCII = 0;		//Zaehler ASCII_RB[]
	unsigned char text_ctr = 0;		//Zaehler TelText[]
	memset(TelText, 0, sizeof(TelText));//leeren //SH210823
	memset(ASCII_RB, 0,sizeof(ASCII_RB));

	//CommTxString(COM1, "Check ICX:");//
	while ((BMZ_RB[CountRB] != 0x0d) && (CountRB < BMZ_RC)) { //Teil1+Text+CRC
		if (TextMode) { //Text im Datagramm: <02>...Text...<00><03>
			while (BMZ_RB[CountRB] != 0x03) 	//...Text max 60Zeichen in Configtool aber max. 40Zeichen in Datagramm
			{
				//CommTxChar(COM1, BMZ_RB[CountRB]);//
				if (text_ctr < 63)
					TelText[text_ctr++] = BMZ_RB[CountRB++];//text inkl '\0'
				else
					TelText[63] = 0;//SH210915 Ueberlauf verhindern hinzu
			}
			if (BMZ_RB[CountRB] == 0x03) { //Textende
				TextMode = 0;
				CountRB++;//ASCII_RB[CountASCII++]=BMZ_RB[CountRB++];//Text auch in normales Datagramm //
			}
			//CountASCII++;//0x02...0x03 zusammen 1Zeichen
		} else { //normales Datagramm
			if (BMZ_RB[CountRB] == 0x02) { //Textanfang erkannt
				CountRB++;
				TextMode = true;
				text_ctr = 0;
			} else { //normales Datagramm
				if (CountASCII > 197) {//Ueberlauf verhindern SH210510{
					ASCII_RB[CountASCII] = 0;
					CountASCII -= 2;			//-> fliegt dann bei Len/CRC raus...
				}

				ASCII_RB[CountASCII++] = hexasc2byte(&BMZ_RB[CountRB]);
				CountRB += 2;//in BMZ_RB[]
			}
		}//else
	}//while

  //genug Bytes?
	TelLength = ASCII_RB[LENGTH_IDX];//zwischen 04...0D(eigentlich immer 2ASCI=1ByteHex=1Zaehler, bei Text immer ein Zeichen=1Zaehler, Textanfang und Ende = zusammen 1Zaehler
  if ((TelLength != (CountASCII + text_ctr)) || (TelLength == 0))
  {
  	//DC3500SE Anfang:"\1 0E 05 46 00 AB 5A \D" -> Len falsch: Tel=0E / Natur=06
  	memset(dbg_msg, 0, sizeof(dbg_msg));
  	sprintf(dbg_msg, "Telegramm-Laenge falsch. Gelesen: %d, Gezaehlt: %d", TelLength, CountASCII + text_ctr);
  	printDbgLevel(DebugBmzIfWarning, "Erhaltenes Telgramm ", dbg_msg);
    TelErr |= 0x02;

    //<4>0C01010100C605030000E8C7<\r>
    //<4>0E01014100C60503000002044F65<\r>
    //<4>0E01014100C60503000002044F65<\r>
    //<4>0E01014100C60503000002011FC0<\r>

    //CommTxString(COM1, " Len falsch:");CommTxChar(COM1, TelLength);CommTxChar(COM1, CountASCII);CommTxChar(COM1, text_ctr);//
    //CommTxString(COM1, "\r Datagr   :");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
    printDbgLevelFormat(DebugBmzIfInfo, "\n§ Error Len falsch");//SH260318
    return TELEGRAM_WRONG_LEN;
  }

	//Adr
  unsigned char TelAdress = ASCII_RB[ADDRESS_IDX];
	if ((TelAdress != cR_NodeAdr) && (TelAdress != 0xFF) && (TelAdress != 0xAA) )
	{
		//DC3500 pollt auch andere Adressen 2-5 an
		//CommTxString(COM1, " Adr falsch:");CommTxChar(COM1, TelAdress);//
		//CommTxString(COM1, "\rAdr falsch Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
		return TELEGRAM_WRONG_ADDR;
	}

	//Prüfsumme berechnen auf Basis ASCII_RB	CRC16_CCIT_Zero: alles nach <4>...vor 0x0D gewandelt(hex->ASCII) mit Text: ohne <2>...<3>
	unsigned short RecCRC = 0; //temporaer zaehler durch (Teil)Array
	RecCRC = RecCRC | ((ASCII_RB[CRC_IDX]) << 8);//H
	RecCRC |= (RecCRC | ASCII_RB[CRC_IDX + 1]);//L
	for (CountCRC = 0; CountCRC < (CountASCII - 2); CountCRC++) 	//Teil1 ohne angehaengte CRC
		CRC_tmp = get_CRC16_CCIT(ASCII_RB, CountASCII - 2, 0);

	if (text_ctr) {											//auch Text berechnen ohne 0x02...0x03 mit \0 am Ende??
		CRC_tmp = get_CRC16_CCIT((unsigned char *)TelText, text_ctr, CRC_tmp);
	}
	if ((CRC_tmp != RecCRC) && (text_ctr == 0))  //CRC falsch - bei Text hier noch ein Fehler bei mir.
	{
		printDbgLevel(DebugBmzIfWarning, "Erhaltenes Telgramm ", "CRC falsch");
		//CommTxString(COM1, "\rCRC falsch Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
		//CommTxString(COM1, " CRC falsch");//
		//return TELEGRAM_WRONG_CRC; ### z.Zt. ignorieren?
	}

	if (GetSetResetIFStatus(GET_STATUS, ERR_BMZ))//(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ) { //SH251030 immer LtgStoe aus: wird dort nur einmalig
		LeitungsstoerungOff();

  ResetTimer(m_Timer_Leitungsstoerung);
	TelErr = 0;

  return TELEGRAM_OK;//OK
}
//***************************************************
//Funktion: CheckTel_IHD
//			wenn ICX Laenge, CRC, Adresse pruefen
//
//In:		BMZ_RB[BMZ_RC]
//Out:
//***************************************************
enum telegram_status CheckTel_IHD(void)//Laenge, Adresse, CRC prüfen und Auswerten(Tel_IHD oder SMS_IHD)
{

	unsigned char TelLength = hexasc2byte(&BMZ_RB[1]);
  unsigned char TelAdress = hexasc2byte(&BMZ_RB[3]);
  unsigned short  RecCRC  = hexasc2word(&BMZ_RB[BMZ_RC - 5]); //SH260112 war hexasc2byte()
  unsigned short CRC_tmp = 0;

  //CommTxString(COM1, "\r\rCheckTel:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
  //genug Bytes nur IHD
  if ((TelLength > BMZ_RC) || (TelLength == 0)) {
    TelErr |= 0x02;
    //CommTxString(COM1, " len falsch");//
    return TELEGRAM_WRONG_LEN;//len falsch
	}

//Prüfsumme: inkl. 0x01/0x05...bis vor CS in Datagramm
//#if !defined(BMZ_Advanced) && !defined(BMZ_Telenot)//Bei HertekPenta-IHD fehlt "ETX" vor CRC -> immer falsch SH251222, Bei Telenot IHD CRC Berechnung falsch

  //CommTxString(COM1, "\t CS pruef :");CommTxArr(COM1, BMZ_RB, (BMZ_RC-5));//
  CRC_tmp = get_CRC16_CCIT(BMZ_RB, BMZ_RC - 5, 0);
   if (CRC_tmp != RecCRC) {
    TelErr |= 0x01;
    //CommTxString(COM1, "CS falsch clc/tel:");CommTxShort(COM1, CRC_tmp);CommTxShort(COM1, RecCRC);//
    return TELEGRAM_WRONG_CRC;//CRC falsch
	}

  //Adr
  ResetTimer(m_Timer_Leitungsstoerung);
  if ((memcmp(&BMZ_RB[3], "EF", 2) != 0) && (memcmp(&BMZ_RB[3], "FF", 2) != 0) && (memcmp(&BMZ_RB[3], "AA", 2) != 0) //kein Multicast
  		&& (TelAdress != cR_NodeAdr))  //Adresse falsch (nicht an mich)
  {
  	//CommTxString(COM1, " Adr falsch");//
    return TELEGRAM_WRONG_ADDR;
  //Multicast -> Antwort abbrechen in RespFat()
  }

  switch (BMZ_RB[0]) {
    case 0x01: //long message
			Tel_IHD();
		  break;
    case 0x05: //short message
			SMS_IHD();
      break;
    default:
      return TELEGRAM_UNKNOWN;//unbekannt
      break;
  }
  TelErr = 0;
  if (GetSetResetIFStatus(GET_STATUS, ERR_BMZ))//(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ) { //immer LtgStoe aus: wird dort nur einmalig SH260112
  	LeitungsstoerungOff();

  return TELEGRAM_OK;//OK
}


//***************************************************
//Funktion: Tel_ICX
//			ICX-Datagramm auswerten: CMD, MGr, Zeit...
//
//In:		ASCII_RB[]
//Out:	-> TextID()//Text an Meldung
// SH210823 TelZoneH
//***************************************************
void Tel_ICX(void)//analyse anch CMD,Zeit,Gr/Mel
{
 	char s_date_buffer[] = {"01.01.2000 00:00:00"};
	char s_conversion_buffer[12];
	char UnklarStart[] = {0x13,0x01,0x01,0x21,0x00,0xC6,0x01,0x03};//gefolgt: FBF 00 07...
	char TelPoll[] =     {0x0c,0x01,0xAA,0x01,0x00,0xc6,0xAA,0x03,0xFF,0x00,0xFF,0xFF};//FF=FBF und CRC   0xAA=variabel 00 oder 01
	//char converttext[3];//gewandelter Text hex->dec

	// fuer TelStat
	enum tel_stat {
		STAT_SET = 0x00,
		STAT_RESET = 0x01,
	};

	//TelLength =ASCII_RB[D_Lenth]; bereits drin/geprueft: in ASCII gewandelt -> alle hex-bytes zwischen 04...0D
	//TelAdress[3-4]
	TelFBF  							= ASCII_RB[FBF_IDX];//FBF-Tastenstatus[8]
	unsigned char TelCMD2 = ASCII_RB[CMD_IDX + 1];//L //command [10-11]
	unsigned char TelCMD1 = ASCII_RB[CMD_IDX];//H
	unsigned char TelStat = ASCII_RB[STATUS_IDX];//Status[12] 00=SET | 01=RESET
	unsigned char TelUkr  = ASCII_RB[UNKLAR_IDX];//Unklar (FBF-Kft und BMZ-rückstellen)
	unsigned short Meldergruppe = ASCII_RB[ZONE_L_IDX];//Zone L [13-14]
								 Meldergruppe|= ASCII_RB[ZONE_H_IDX]<<8;//(ASCII_RB[D_Zone])<<8;//H;//SH210819 da sind die H-Bits
	Meldernummer  				= ASCII_RB[MELDER_IDX];//Detector= Melder[18]
	TelStgr 							= ASCII_RB[STRGRPPN_IDX];//Steuergruppen[19]
	//Aufzeichnung Hofecker: ...0092 27 00 00 01...->0x2792=10130

	//CommTxString(COM1, " Auswertung ICX");//
	//FBF auswerten(in jedem Datagramm)
	UpdateFbfLeds(TelFBF);//FBF-LEDs

	//Polling
	//if(TelLen<0x10)//Poll: nur FBF (len Poll=0C; Antwort: 0F, Unbekannt nach Start:0x13)
	if (0 == memcmp((char *)ASCII_RB, TelPoll, 2)) {
		//Adresse schon CheckTel() geprueft
		if (DetFlag & FIRSTSTART)
			RespFat(VERSIONSANTWORT);
		else
			RespFat(STANDARDANTWORT);
		DetFlag &= ~NEXTFBFBMZ;							// gesetzt bei CMD=13FF = folgende FBF-Fkt. von Menu ausgefuehrt SH210510
		return;
	}
	//Unklar1 oder Unklar2 nach Start (13 01 01 21...)
	else if (!memcmp((char *)ASCII_RB, UnklarStart, 2)) {
		RespFat(STANDARDANTWORT);	//Pollantw
		return;
	}
	/*
	else if (TelCMD2 == 0x2F) //kein Poll/Unklar1-2 und Voralarm!!!
	{
		printDbgLevel(DebugBmzIfWarning, "TelCMD2 0x2F erhalten ", "Unklar, wird ignoriert");
		//CommTxString(COM1, "\rUnklar Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
		RespFat(STANDARDANTWORT);	//Standardantwort
		return;//nix weiter auswerten???###
	}
	*/
	//Aktuelle Uhrzeit SH260129
	if((TelLength==0x15 ) && (TelCMD1==0x07) )//CMD2 gibts nicht:ist schon Stunde...
	{
		//   0  1  2 3 4 5 6 7  8  9  10     11 12 13 14 15 16  17 18 1920
		//   ln Ad              FBF   C1C2    h  m  s  Y  M  D         CRC
		//<4>15 01 016100C60503 00 00 07      02 14 22 1B 03 04  02 04 E9C6<\r>// Datagr: 02:20:34 2027-03-04
		//CommTxString(COM1, "\r\rAkt.Zeitdatagr hex :");CommTxArr(COM1,BMZ_RB,BMZ_RC);//
		memcpy(s_date_buffer, &BMZ_RB[23],12);
		KonvertTimeIcx(s_date_buffer);//konvertiere: hhmmssYYMMDD -> DD.MM.20YY hh:mm:ss
		tmUnix_t unix_time = GetUxTimeFromStr(s_date_buffer);//->Unixtime
		if(CheckTimestring(s_date_buffer))
			SetTimeFromBMZ(unix_time);
		//CommTxString(COM1, "\r Aktuelle Zeit  :");CommTxArr(COM1, (uint8_t*)s_date_buffer, 20);//

		RespFat(STANDARDANTWORT);	//Standardantwort
		return;//nix weiter auswerten (Std als CMD2)
	}

	//Normale Meldung:
	//Meldegruppe  "00D3" -> "0211"
	sprintf(s_conversion_buffer, "%lu", Meldergruppe);
  FillStringWith(s_conversion_buffer, 11, '0');
  strcpy(Ifam_Meld.szGruppe, s_conversion_buffer);

	//Melder
	sprintf(s_conversion_buffer, "%lu", Meldernummer);
  FillStringWith(s_conversion_buffer, 2, '0');
  strncpy(Ifam_Meld.szMelder, "0", 1);
  Ifam_Meld.szMelder[1] = '\0';
  strncat(Ifam_Meld.szMelder,s_conversion_buffer, 2);

  //Meldung DatumZeit:
  if(TelLength>=0x1D)//Polling etc. keine Uhrzeit drin
  {
		//CommTxString(COM1, "\r\rMeldung hex :");CommTxArr(COM1,BMZ_RB,BMZ_RC);//
		memcpy(s_date_buffer, &BMZ_RB[43],12);
		KonvertTimeIcx(s_date_buffer);//konvertiere: hhmmssYYMMDD -> DD.MM.20YY hh:mm:ss
		if(CheckTimestring(s_date_buffer))
			Ifam_Meld.TimeStamp = GetUxTimeFromStr(s_date_buffer);
		//CommTxString(COM1, "\r Meldung Zeit1 :");CommTxArr(COM1, (uint8_t*)s_date_buffer,20);//
  }

	switch (TelCMD2)//rechtes Byte
  {
		case 0x00: //Alarm	//1200,1800,1900...3A00
							if ((TelCMD1 > 0x11) && (TelCMD1 < 0x3F)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_ALARM;
								else
									Ifam_Meld.cModus = RESET_ALARM;//Stat==0x01 CMD1==12
								RespFat(STANDARDANTWORT);	//Standardantwort
								TextID();		//Text hinzu und Msg erstellen/loeschen
							}
							//else {CommTxString(COM1, "\relse CMD2=01 Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
							break;
		case 0x01: //Stoerung oder Unklar1
							//Unklar 0201
							if (TelCMD1 == 0x02)//Unklar1 nach FirstStart(0E 01 01 41 00 C6...02 01<CRC>)
							{
								RespFat(UNKLARANTWORT);//unklar1 Antwort
								//CommTxString(COM1, "\relse CMD2=02 unklar Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
							}
							//Stoerung
							else if ((TelCMD1 > 0x11) && (TelCMD1 < 0x3F)) { //kann raus?? irgend welche unklare mit drin??
								//<4>1E01010101C605030000120101000000000000AC000C01151A011C00D07B<\r> CMD=1201=Stoerung St=01=reset Sg=AC=Loop ==Schnittstelle-FAT??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_STOERUNG;
								else
									Ifam_Meld.cModus = RESET_STOERUNG;//Stat==0x01 CMD1==12
								RespFat(STANDARDANTWORT);		//Standardantwort
								TextID();		//Text hinzu und Msg erstellen/loeschen
							}
							//else {CommTxString(COM1, "\relse CMD2=01  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
							break;
		case 0x02: //Unklar 0202 kommt zyklisch immer: 	<4>0E 01 01 41 00 C6 05 03 00 00 0201 1FC0<\r> (immer gleich = keine Uhrzeit - FBF verwertbar)
		case 0x04: //Unklar 0204 kommt immer zykklisch: <4>0E 01 01 41 00 C6 05 03 00 00 0204 4F65<\r> (immer gleich = keine Uhrzeit - FBF verwertbar)
							if (TelCMD1 == 0x02) //Unklar1 nach FirstStart(0E 01 01 41 00 C6...02 02<CRC>)
								RespFat(UNKLARANTWORT);//unklar1 Antwort
							//CommTxString(COM1, "\r CMD2=02 unklar  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
							break;
		case 0x13://Abschaltung/Zuschaltung Melder/FBF-Funktion / AE
							//Abschaltung/Zuschaltung Melder/FBF-Funktion: 1213,1E13,1F13,2013
							//CommTxString(COM1, "\rSet/Reset Absch:");CommTxChar(COM1, TelStgr);CommTxChar(COM1, TelStat+0x30);//
							if((TelCMD1 > 0x11) && (TelCMD1 < 0x30)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_ABSCHALTUNG;
								else
									Ifam_Meld.cModus = RESET_ABSCHALTUNG;//Stat==0x01  CMD1==12
								RespFat(STANDARDANTWORT);
								TextID();		//Text hinzu und Msg erstellen/loeschen
							}
							//Abschaltung AE: 3213,3313,3913
							else if((TelCMD1>0x2F) && (TelCMD1<0x3F)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_BFSTEUERUNG;
								else
									Ifam_Meld.cModus = RESET_BFSTEUERUNG;
								TextID();        //Text hinzu und Msg erstellen/loeschen
								RespFat(STANDARDANTWORT);
							}
							//else {CommTxString(COM1, "\relse CMD2=13  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
							break;
		case 0x2F: //Voralarm/Erstalarm	 //SH210923 hinzu
							if((TelCMD1>0x11) && (TelCMD1<0x3F)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_VORALARM;
								else
									Ifam_Meld.cModus = RESET_VORALARM;//Stat==0x01 CMD1==12
								TextID();		//Text hinzu und Msg erstellen/loeschen
								RespFat(STANDARDANTWORT);
							}
							//else {CommTxString(COM1, "\relse CMD2=2F  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
							break;
		case 0x49: //RevisionsAlarm	//SH210923 hinzu
							if ((TelCMD1 > 0x11) && (TelCMD1 < 0x3F)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_REVISION;
								else
									Ifam_Meld.cModus = RESET_REVISION;//Stat==0x01 CMD1==12
								TextID();		//Text hinzu und Msg erstellen/loeschen
								RespFat(STANDARDANTWORT);
							}
							//else {CommTxString(COM1, "\relse CMD2=49  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
							break;
		/*case 0x56: //MGr in Revisionsmodus	/SH210923 hinzu
							if ((TelCMD1 > 0x11) && (TelCMD1 < 0x3F)) { //kann raus?? irgend welche unklare mit drin??
								if (TelStat == STAT_SET)
									Ifam_Meld.cModus = SET_ABSCHALTUNG;
								else
									Ifam_Meld.cModus = RESET_ABSCHALTUNG;//Stat==0x01 CMD1==12
								RespFat(STANDARDANTWORT);
								TextID();		//Text hinzu und Msg erstellen/loeschen
							}
							break;*/
		case 0xFF:
							if (TelCMD1 == 0x13) {//| "...13FF 00 03 00 AC" =BMZ rückstellen von BMZ | (Abschaltung FBF über Menu:(kommt auch 1213)
								if (((Meldergruppe & 0xff00) == 0xAC00) && (TelUkr == 0x03)) { //BMZ rueckstellen //SH210819 &0xff00 hinzu (eigentlich TelZone)
									PanaAck = 0x02; //Ack mit ResetInfo
									RespFat(STANDARDANTWORT);	//Standard-Poll-Antwort einmal
									if (!is_busy) { //nur einmal
										is_busy = true;
										m_Timer_BMZbusy	 = SetTimer(1900, OnTimer_BMZbusy);//2100//2+1s zwischengespeicherte Meldungen loeschen, nicht antworten(reinquatschgefahr) (ab Ver3.2<2,0s!!!!!)
										AlarmReset(cMyAdr); //AlleMeldungenLoeschen(); Stoe und Absch werden separat geloescht
									}
									LeitungsstoerungOff();
								}
								else
								{
									DetFlag |= NEXTFBFBMZ;// SH210510
									//{CommTxString(COM1, "\relse CMD2=FF  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);}//
								}
								RespFat(STANDARDANTWORT);	//Standardantwort
							}
							break;
 		default: //alles was wir nicht auswerten - mit Standardantwort antworten SH170712
			//Unklar 0x070?: //beim Start070b, 070E, ... auch die Zeichen hinter CMD sind unterschiedlich.
 			//CommTxString(COM1, "\rDefault CMD2  Datagr:");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
			//case 0x070C: //Unklar bei BMZ rückstellen
			//case 0x0710: //Unklar bei BMZ rückstellen
 			/*zyklisch:
 				<4>0E01014100C6050300000204 4F65<\r> alle 5s (keine Uhrzeit da gleich)
 				<4>0E01014100C6050300000201 1FC0<\r>
 				<4>0E01014100C6050300000202 2FA3<\r>
 			*/

			RespFat(STANDARDANTWORT);	//Standardantwort (HDTE und check LastKeyFBF nun in RespFat(0)
			break;
	}//switch CMD2
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			Tel_IHD()
//						Auswertung Zeit, text, Gr/Mel
//Aktualisierte Var:
//Version:				V1.0 S.H.
//SH160705 "komisches Tel..."=Timesync raus,
//SH200813 Datum/Zeit mit BMZ-Ver. 3.4 immer in ASCII
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void Tel_IHD(void)//
{
  unsigned char i;
  char s_date_buffer[] = {"01.01.2000 00:00"};
  char s_conversion_buffer[12];
  unsigned short TelZoneh= 0;
  unsigned short TelZonel= 0;
  Meldernummer=0;

  TelCMD  = hexasc2byte(&BMZ_RB[5]);//command
  if( ((BMZ_RB[7]>0x2F)&&(BMZ_RB[7]<0x3A)) && ((BMZ_RB[7]>0x2F)&&(BMZ_RB[7]<0x3A)) )//Zahlen! SH260108 kam auch "1F 32" != 02 sonst Loeschanlage-LED
  	TelFBF  = hexasc2byte(&BMZ_RB[7]);//FBF-LED-status
  if(BMZ_RC>24)//'04'len+adr+...Gr+Mel+CRC+'0D'= mind. 25Byte(ohne Zeit...) SH260112
  {
  	TelZoneh= hexasc2word(&BMZ_RB[11]);//Zone Teil1 [11-14] -> dann komplette Gruppennnummer: unsigned long TelZone
  	TelZonel= hexasc2word(&BMZ_RB[15]);//Zone Teil2 [15-18]
  	Meldernummer  = hexasc2byte(&BMZ_RB[19]);//Detector= Melder
  }
  uint8_t *pos=NULL;
  uint8_t *end_pos = NULL;

  //CommTxString(COM1, "\r\rTel_IHD :");CommTxArr(COM1, BMZ_RB, BMZ_RC);//
  //CommTxString(COM1, "CMD:");memset(s_date_buffer,0,sizeof(s_date_buffer));	itoa(TelCMD,s_date_buffer,16);CommTxString(COM1, s_date_buffer);//
  //CommTxString(COM1, "\r Gr :");CommTxShort(COM1, TelZoneh);CommTxShort(COM1, TelZonel);//
  //CommTxString(COM1, "\r Mel:");CommTxChar(COM1, Meldernummer);//
  //CommTxString(COM1, "\tIHD FBF   :");CommTxArr(COM1, &BMZ_RB[7], 2);//

	//Time
  i = 0;
  pos = memchr(BMZ_RB, 0x1f, BMZ_RC);
  memset(s_date_buffer,0,sizeof(s_date_buffer));
  if (pos) { //suchen nach 0x1f
  	i = pos - BMZ_RB;
		//SH200813 BMZ-Vers 3.4 nun immer schon in ASCII -> ":. " bereits hier dazu gemacht
  	sprintf(s_date_buffer, "%.2s.%.2s.20%.2s %.2s:%.2s",
  	   &BMZ_RB[i + 11], &BMZ_RB[i + 9], &BMZ_RB[i + 7], &BMZ_RB[i + 1], &BMZ_RB[i + 3]);
  	//CommTxString(COM1, "\r Tel_Time:");CommTxArr(COM1, (uint8_t*)s_date_buffer,16);//
  	Ifam_Meld.TimeStamp = GetUxTimeFromStr(s_date_buffer);//in Meldung einfügen
  }

	//P&P Text neu -> global -> EvalFAT() hinzufügen SH180409
  TelText[0] = '\0';														//falls kein text
  pos = memchr(BMZ_RB, 0x02, BMZ_RC);						// Textanfang suchen
  end_pos=memchr(pos, 0x03, 40);								// Textende suchen
  if(end_pos==NULL)end_pos = &BMZ_RB[BMZ_RC-5];	//bei Hertek kein Textende -> Text bis an CRC SH260112
  if(pos && end_pos) memcpy(TelText, pos + 1, end_pos - pos - 1); //else: kein Anfang -> TelText[0]=0
  TelText[end_pos - pos-1]=0;										//Textende
  //TelText[strlen(TelText)] = '\0';//Textende: quatsch? wenn keine NULL gefunden keine einfügen;)
  TelText[65]=0;																//Sicherheit SH260112
  //CommTxString(COM1, "\rTelText:");CommTxArr(COM1, TelText,45);//
  //CommTxString(COM1, "\rTxtLen:");CommTxChar(COM1,cTextLen);//


	//Meldegruppe
  TelZone=0;
  TelZone = (TelZoneh<<16) + TelZonel;//SH260112 4Byte
  //neu
  sprintf(s_conversion_buffer, "%lu",  TelZone);
  FillStringWith(s_conversion_buffer, 11, '0');
  strcpy(Ifam_Meld.szGruppe, s_conversion_buffer);

	//Melder
  sprintf(s_conversion_buffer, "%lu", Meldernummer);
  FillStringWith(s_conversion_buffer, 2, '0');
  strncpy(Ifam_Meld.szMelder, "0", 1);
  Ifam_Meld.szMelder[1] = '\0';
  strncat(Ifam_Meld.szMelder, s_conversion_buffer, 2);

  //CommTxString(COM1, "\r TeZ:");CommTxShort(COM1, (uint16_t)(TelZone>>16));CommTxShort(COM1, (uint16_t)TelZone);//
  //CommTxString(COM1, "\r TeGr:");CommTxString(COM1, Ifam_Meld.szGruppe);//
  //CommTxString(COM1, "\r Mel:");CommTxChar(COM1, Meldernummer);//

  CMD_IHD();//CMD auswerten
  UpdateFbfLeds(TelFBF);//SH260112 erst nach Msg fertig!(sonst Gr kaputt)
}
//-----------------------------------------------------------------------
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			ProcSMS_IHD
//						 FBF-LED extrahieren aus Tel
//Aktualisierte Var:
//Version:				V1.0 S.H.
//SH160901  hinzu hier gleich FBF-LED setzen
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void SMS_IHD(void)
{
  TelCMD = hexasc2byte(&BMZ_RB[5]);

  if (BMZ_RC >= 14)//0x0E
  {
  	//CommTxString(COM1, "\tSMS FBF   :");CommTxArr(COM1, &BMZ_RB[7], 2);//
		TelFBF  = hexasc2byte(&BMZ_RB[7]);
		UpdateFbfLeds(TelFBF);
		if (BMZ_RC > 14)	TelErr  = hexasc2byte(&BMZ_RB[9]);
	}
  //else CommTxString(COM1, "\tSMS ohne FBF(0x0C):");CommTxChar(COM1, BMZ_RC);//
	CMD_IHD();
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			ProcFAT()
//						 <CMD> aus Nachricht auswerten
//Aktualisierte Var:
//Version:				V1.0 S.H.
//SH160705  case 0x11, 0x12 hinzu; 0x20 Busytime kürzer
//SH180409 hinzu case 0x63: //Revisionsalarm Ruhe
//SH180914 CMD08 auch(!) Zuschaltung MGr
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void CMD_IHD(void)//
{
 	/*++++++++++++++++++++++++++++++++++++++++++++++++++
	* Neu SH 29.01.2015 Reset nach Timer:
	* Wenn Reset von BMZ(CMD=0x20)
	* ->Zentralenreset=alles loeschen und Start Timer_BMZreset 2s dass genug Zeit bis alles geloescht
	* ->cBusy=1: nur warten und alle Meldungen gehen in Ringspeicher
	*
	* ->Ende Timer_BMZreset: cBusy = 2: aufgelaufene Meldungen bearbeiten aber noch nicht antworten(reinnquatschgefahr)
	* ->Ende Timer_BMZbusy:  cBusy = 0: alles wieder normal
	*
	*
	*++++++++++++++++++++++++++++++++++++++++++++++++++++*/
	char s_time[20];
	char *pos;

	switch (TelCMD) {
    //   0x00  reserved
    case 0x01: //Alarm Detectomat
    	//CommTxString(COM1, "\r Alarm");//
      Ifam_Meld.cModus = SET_ALARM;
      TextID();	//auswerten nach Modus
			RespFat(STANDARDANTWORT);
			break;

    case 0x02: //Pre-Alarm
    case 0x09: //1st 2Melder
    case 0x0a: //1st 2Gruppen
    //case 0xCC:	//Hardware v2 ICX //SH231012***
    //case 0x80:	//"Voralarm aus Abhaengigkeit" v2 ICX //SH231012***
    	//CommTxString(COM1, "\r Voralarm");//
      Ifam_Meld.cModus = SET_VORALARM;
      TextID();
			RespFat(STANDARDANTWORT);
			break;

    case 0x03: //Fault Detectomat
    	//CommTxString(COM1, "\r Stoerung");//
      Ifam_Meld.cModus = SET_STOERUNG;
      TextID();
			RespFat(STANDARDANTWORT);
			break;

    case 0x04: //technischer Alarm
    	//CommTxString(COM1, "\r TAL");//
      Ifam_Meld.cModus = SET_TECHALARM;//->RESET_TECHALARM??? CMD=0x21...24??
      TextID();
 			RespFat(STANDARDANTWORT);
 			break;

    case 0x05: //Disable Detectomat
    	//CommTxString(COM1, "\r Absch");//
      Ifam_Meld.cModus = SET_ABSCHALTUNG;
			TextID();
			RespFat(STANDARDANTWORT);
			break;

    //   0x06  Input act.
    //   0x07  Output act.
		case 0x08: //Detectomat Reset-Abschaltung Akustik, Reset Abschaltung Meldegruppe
    case 0x10: //Detectomat Reset-Stoerung UND Reset-Abschaltung
    	//CommTxString(COM1, "\r ResetAbsch");//
    	Ifam_Meld.cModus = RESET_ABSCHALTUNG;//SH180913 geae Stoe->Absch
			//Ifam_Meld.cModus = RESET_STOERUNG;
			TextID();
			RespFat(STANDARDANTWORT);
			break;

    //   0x0b  Info
/*  case 0x10: //Reset Alarm/Fault
      Ifam_Meld.cModus = RESET_STOERUNG;
      TextID();
*/
	  case 0x11: //Reset (Pre)-Alarm			                                  //SH201600705 dazu
	  	//CommTxString(COM1, "\r ResetAL+VA");//
      Ifam_Meld.cModus = RESET_ALARM;
      TextID();
			RespFat(STANDARDANTWORT);
			break;

    case 0x12: //Reset Element Fault 																//SH201600705 dazu
      //StoerungReset();
    	//CommTxString(COM1, "\r ResetStoe");//
			Ifam_Meld.cModus = RESET_STOERUNG;
      TextID();
			RespFat(STANDARDANTWORT);
			break;

    case 0x13: //Reset Prealarm
    	//CommTxString(COM1, "\r ResetVA");//
      Ifam_Meld.cModus = RESET_VORALARM;
      TextID();
      RespFat(STANDARDANTWORT);
    	break;
/*
    //case 0x14  Reset Info
    case 0x18: //Refresh: alle Msg(außer AL) loeschen die nicht in letzten 2Zyklus refreshed
    case 0x19: //Refresh: alle Msg(auch AL) loeschen die nicht in letzten 2Zyklus refreshed "<01> 0E FF 19 00 0007 <0D>"
			CheckForDelete();
      PanaUpd == 0x18;
    	break;

    case 0x1a: //Refresh start w Alm
      PanaUpd = 0x1a;
    	break;

    case 0x1b: //Refresh end w Alm
      PanaUpd == 0x1a;
    	break;
 */
    case 0x1e: //FBF-Data only
    	//CommTxString(COM1, "\treceive FBF only:"); CommTxChar(COM1, BMZ_RB[7]);CommTxChar(COM1, BMZ_RB[8]);//
    	//UpdateFbfLeds(TelFBF);//bereits bei Tel_IHD() gemacht
			RespFat(STANDARDANTWORT);
			break;

		case 0x1f:  //Time-Sync           <----------------Zeitsync Zeit in ASCII-dec (bei Alarm, Tasten etc immer ASCII-hex)
			//bei Telenot ist nur: SetTimeFromBMZ(Ifam_Meld.TimeStamp);
			// Start der Uhrzeit finden
			//CommTxString(COM1, "\r Uhrsync");//
			memset(s_time,0,sizeof(s_time));
			pos = memchr(BMZ_RB, 0x1f, sizeof(BMZ_RB));
			if (pos) {
				pos++;		// Auf erstes Zeichen der Zeit setzen
				char s_hours[3]   = {pos[0], pos[1], '\0'};
				char s_minutes[3] = {pos[2], pos[3], '\0'};
				char s_seconds[3] = {pos[4], pos[5], '\0'};
#if defined(BMZ_Advanced) || defined(BMZ_Telenot)//SH260112 Hertek und Telenot Tag <-> Jahr vertauscht
				char s_day[3]     = {pos[10], pos[11], '\0'};
				char s_month[3]   = {pos[8], pos[9], '\0'};
				char s_year[5]    = {'2', '0', pos[6], pos[7], '\0'};
#else	//detectomat nur dc300???
				char s_day[3]     = {pos[6], pos[7], '\0'};
				char s_month[3]   = {pos[8], pos[9], '\0'};
				char s_year[5]    = {'2', '0', pos[10], pos[11], '\0'};
#endif

				sprintf(s_time, "%s.%s.%s %s:%s:%s", s_day, s_month, s_year, s_hours, s_minutes, s_seconds);
				s_time[19] = '\0';
				//CommTxString(COM1, "\r TimeSync:");CommTxArr(COM1, (uint8_t*)s_time,19);//
				tmUnix_t unix_time = GetUxTimeFromStr(s_time);
				SetTimeFromBMZ(unix_time);
			}
		  RespFat(STANDARDANTWORT);
		  break;
    case 0x20: //coldstart
    	//CommTxString(COM1, "\r Kaltstart:");//
     	PanaAck = 0x02; //Ack mit ResetInfon bei ICX
			RespFat(STANDARDANTWORT);
			if (!is_busy && !NoColdstart) //nur einmal
			{
				//CommTxString(COM1, " KALTSTART");//
				is_busy = true;
				NoColdstart=true;
				m_Timer_BMZbusy	 = SetTimer(1900, OnTimer_BMZbusy);//2100//2+1s zwischengespeicherte Meldungen loeschen, nicht antworten(reinquatschgefahr) (ab Ver3.2<2,0s!!!!!)
				m_Timer_NoColdstart=SetTimer(5000, OnTimer_NoColdstart);//SH260112
				ZentralenReset();
			}
			//else CommTxString(COM1, " ABBRUCH");//
			//Telenot sendet auch mal zwischendurch!! -> alle mkeldungen weg!!
		 LeitungsstoerungOff();
		 break;
    case 0x21: //reset alm/fault
    	//CommTxString(COM1, "\r AL+Stoerreset");//
    	AlarmReset(cMyAdr);
    	StoerungReset(cMyAdr, bmzstoerReset);
			RespFat(STANDARDANTWORT);
			break;
    case 0x22: //reset alm
    	//CommTxString(COM1, "\r AlarmReset");//
      Ifam_Meld.cModus = RESET_ALARM;
    	AlarmReset(cMyAdr);
    	VoralarmReset(cMyAdr);	//SH260114
			RespFat(STANDARDANTWORT);
			break;
    case 0x23: //reset fault
    	//CommTxString(COM1, "\r Stoerreset");//
      Ifam_Meld.cModus = RESET_STOERUNG;
    	StoerungReset(cMyAdr, bmzstoerReset);
			RespFat(STANDARDANTWORT);
			break;
    case 0x24: //reset disable
    	//CommTxString(COM1, "\r AbschReset");//
      Ifam_Meld.cModus = RESET_ABSCHALTUNG;
    	AbschaltungReset(cMyAdr);
			RespFat(STANDARDANTWORT);
			break;
    //   0x28  Disco cmd
    //   0x29  Reco cmd
    case 0x2c: //Piezo off
      //SetLed(SUMMER,tSuOFF);//SetSummer(tLED_OFF);
    	//CommTxString(COM1, "\r SuAb von BMZ");//
    	FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle SH250821
    	summer_pressed();//lokal SH250821
      break;
    //   0x30  Query State
    case 0x40: //Query External Device (Daten im Multicast => "last State"! or alive)
      RespFat(STANDARDANTWORT);
      break;
    case 0x41: //ACK from ext
      BMZ_SC = 0;
      break;
    //   0x42  NAK from ext ??Maßnahmen??
    //   0x43  ACK from FAT mit "Reset-Info"??
    //   0x44  NAK from FAT mit "Reset-Info"??
    //   0x45  ACK from FAT mit "transmit request"??
    //   0x46  Version Requ/Answ
    //   0x48  power on Dual-module
		case 0x48: //Poll neue BMZ-Firmware???
      RespFat(STANDARDANTWORT);
      break;
		case 0x60: //diese Gruppe in Revisionsmodus
      RespFat(STANDARDANTWORT);
      break;
		case 0x61: //diese Gruppe aus Revisionsmodus raus
//      Ifam_Meld.cModus = RESET_REVISION;
//      TextID();
			RespFat(STANDARDANTWORT);
    break;
		case 0x62: //Revision-Alarm
			//CommTxString(COM1, "\rSetRevision");//
			Ifam_Meld.cModus = SET_REVISION;
      TextID();	//auswerten / Meldung erstellen
			RespFat(STANDARDANTWORT);
			break;
		case 0x63: //Revisionsalarm Ruhe	//SH180409 hinzu
			//CommTxString(COM1, "\rResetRevision");//
      Ifam_Meld.cModus = RESET_REVISION;
      TextID();
			RespFat(STANDARDANTWORT);
			break;

	  default: //alles was wir nicht auswerten - mit Standardantwort antworten SH170712 (immer wieder 0x19)
	  	memset(s_time,0,sizeof(s_time));
	  	itoa(TelCMD,s_time,16);
	  	//CommTxString(COM1, "\rUNKLARES CMD:");CommTxString(COM1, s_time);//
			RespFat(STANDARDANTWORT);
			break;

  }
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			TextID()
//						//TelText->Msg oder allg. Stoerungstext hinzu, DevID->Gr bei Stoe
//Aktualisierte Var:
//Version:				V1.0 S.H.
//SH160705 case 0xac hinzu
//SH170519 Option München "BMZ->ÜE"
//SH180409 Text nur Tex2 oder beide Zeilen
//SH240805 Text 3zeilig(40Zeichen)
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void TextID(void)//DeviceID auswerten = Stoerungen Text hinzu...
{
	/*bei Detectomat RESET_STOERUNG==RESET_ABSCHALTUNG -> beides kommt als RESET_STOERUNG
	   -> jeweils als ResStoe und ResAbsch bearbeiten (nur eine konnte geloescht werden/andere umsonst)
	*/
	if ((DetFlag & ICX) && (Meldernummer == 0))
		Meldernummer = TelStgr;//ICX: Steuerungen separat, IHD: Steuergruppe als Meldernummer -> gleiche Auswertung unten

	//CommTxString(COM1, "\rTextID");//CommTxChar(COM1, DetFlag);CommTxChar(COM1, TelStgr);//
  //CommTxString(COM1, "\r Gr :");CommTxShort(COM1, (uint16_t)TelZone);//
  //CommTxString(COM1, "\r Mel:");CommTxChar(COM1, Meldernummer);//

	if (	 ((DetFlag & ICX) && (TelStgr == 0xC7)) 			//ICX
			|| ((DetFlag & IHD) && (Meldernummer <= 0x80))) //Melder  IHD
	{
		//CommTxString(COM1, "\r Gr/Einzelmeldung");//
    //Melderbezogen Format "5/2_Text
		//if ((!(DetFlag & IHD) && !TelZoneh) || (DetFlag & ICX)) //EinzelMelderbezogen // !(DetFlag & IHD) == DetFlag & ICX oder unsicher???
		if( ((DetFlag & IHD) && TelZone && Meldernummer<=0x80 ) || (DetFlag & ICX)) //EinzelMelderbezogen  (0xA0=160)  //SH260112
			TextID_Einzelmelderbezogen();
    else//Gruppenbezogen(Melder==0)
    	TextID_Gruppenbezogen();

		fb20(Ifam_Meld.szText1);
		fb20(Ifam_Meld.szText2);
		fb20(Ifam_Meld.szText3);
		if (Ifam_Meld.cModus < 0x60) //SET_...
			MsgAddDC3500(Ifam_Meld);
    else  											//RESET_...
			MsgDelete(Ifam_Meld, sSrcBmz);

 		//FBF
		if ((DetFlag & ICX) && (TelFBF != LastLedFBF))//ICX: schon in Tel_ICX()
				UpdateFbfLeds(TelFBF);//wiso hier??? bereitsbei Tel_ICX() gemacht

	}//if (((DetFlag & ICX) && (TelStgr == 0xC7)) || ((DetFlag & IHD) && (Meldernummer < 0x80)))  //Melder ICX || IHD
	else  //Systemmeldungen (Meldernummer>0x80) || TelStg!=0xC7
		TextID_Systemmeldungen();
}

void TextID_Gruppenbezogen(void)
{
 	//CommTxString(COM1, "\r Gruppenbezogen");//
 	//Format5_2(&Ifam_Meld);//SH251222
 	GetLinie11(&Ifam_Meld);//SH260112 kompatibel 11stellig
  fb20(Ifam_Meld.szText1);
  Ifam_Meld.szText1[10] = '\0';//SH251222

  switch(Ifam_Meld.cModus & 0x4f)  //auch beim Reset wega ESPA, Drucker und CoKG
  {
     case SET_ALARM:        strcat(Ifam_Meld.szText1,"         "); break;
     case SET_VORALARM:     strncat(Ifam_Meld.szText1,(char *)s_voralarm_12[currentLanguage],10); break;// - sind doch noch 10Zeichen frei?!
     case SET_TECHALARM:    strncat(Ifam_Meld.szText1,(char *)s_techalarm_12[currentLanguage],10); break;//SH260112
     case SET_BFSTEUERUNG:  strncat(Ifam_Meld.szText1,get_s_bfsteuerung_12(),10); break;//SH260112
     case SET_REVISION:  		strncat(Ifam_Meld.szText1,(char *)s_revision_12[currentLanguage],10); break;//SH260112
     case SET_STOERUNG:     strncat(Ifam_Meld.szText1,get_s_stoerung(LEN_12, BMZSTOERUNG),10); break;
     case SET_ABSCHALTUNG:  strncat(Ifam_Meld.szText1,get_s_abschaltung(LEN_12),10);
     	 	 	 	 	 	 	 	 	 	 	 	if(Ifam_Meld.szText1[19]>0x20) {Ifam_Meld.szText1[18]='.';Ifam_Meld.szText1[19]=' ';}//ABSCHALTUN -> ABSCHALT.
     	 	 	 	 	 	 	 	 	 	 	 	break;
     default:								strncat(Ifam_Meld.szText1," Message  ",10); break;//SH260112 unbekannter typ
  }
  fb20(Ifam_Meld.szText1);//noch ein Leerzeichen dran?
	strncpy(Ifam_Meld.szText2, TelText, 20);//nur Text2 füllen
	fb20(Ifam_Meld.szText2);
	//TODO Text3 leer?
}

void TextID_Einzelmelderbezogen(void)
{
	uint8_t cTextLen = 0;//Meldertextlaenge
	cTextLen = strlen(TelText);//laenge Gesamttext
	//CommTxString(COM1, "\r Einzelmelderbezogen");//

	if(TelZone<=99999)//5stellig
	{
				Format5_2(&Ifam_Meld);//SH251222
	      fb20(Ifam_Meld.szText1);
	      Ifam_Meld.szText1[9] = '\0';

				//P&P Text1
	      switch (Ifam_Meld.cModus & 0x4f)  //auch beim Reset wegen ESPA, Drucker und Co
	      {
					case SET_ALARM:        fb20(Ifam_Meld.szText1);break;//erste Zeile vorerst leer
					case SET_VORALARM:     strcat(Ifam_Meld.szText1,(char *)s_voralarm_12[currentLanguage]); break;// - sind doch noch 10Zeichen frei?!
					case SET_TECHALARM:    strcat(Ifam_Meld.szText1,(char *)s_techalarm_12[currentLanguage]); break;//SH260112
					case SET_BFSTEUERUNG:  strcat(Ifam_Meld.szText1,get_s_bfsteuerung_12()); break;//SH260112
					case SET_REVISION:  	 strcat(Ifam_Meld.szText1,(char *)s_revision_12[currentLanguage]); break;//SH260112
					case SET_STOERUNG:     strcat(Ifam_Meld.szText1,get_s_stoerung(LEN_12, BMZSTOERUNG)); break;
					case SET_ABSCHALTUNG:  strcat(Ifam_Meld.szText1,get_s_abschaltung(LEN_12));
																 if(Ifam_Meld.szText1[19]>0x20) {Ifam_Meld.szText1[18]='.';Ifam_Meld.szText1[19]=' ';}//ABSCHALTUN -> ABSCHALT.
																 break;
					default:							 strncat(Ifam_Meld.szText1," Message  ",10); break;//SH260112 unbekannter typ
 	      }//switch


	      //CommTxString(COM1, "\t\tText:");CommTxString(COM1, TelText);//
	      //CommTxString(COM1, "\tTxtLen:");CommTxChar(COM1,cTextLen);//
	      //weitere Texte
	      //if(sysconpro_config.TexteNurInZeile2())//Nur Zeile2 Text
				{//SH261029 immer "Neuer Standard"
					strncpy(Ifam_Meld.szText2, TelText, 20);
					if(cTextLen>20)strncpy(Ifam_Meld.szText3, &TelText[20], 20);
	    	}
				/*else//alle Zeilen SH261029 raus "Neuer Standard"
				{
					if(Ifam_Meld.cModus==SET_ALARM)
					{
						strncpy(&Ifam_Meld.szText1[9], TelText, 11);
						if(cTextLen>11)strncpy(Ifam_Meld.szText2, &TelText[11], 20);
						if(cTextLen>31)strncpy(Ifam_Meld.szText3, &TelText[31], 20);
					}
					else
					{
						strncpy(Ifam_Meld.szText2, TelText, 20);
						if(cTextLen>20)strncpy(Ifam_Meld.szText3, &TelText[20], 20);
					}
					//CommTxString(COM1, "\tText1:");for(i=0;i<20;i++)CommTxChar(COM1, Ifam_Meld.szText1[i]);//
					//CommTxString(COM1, "\tText2:");for(i=0;i<20;i++)CommTxChar(COM1, Ifam_Meld.szText2[i]);//
					//CommTxString(COM1, "\tText3:");for(i=0;i<20;i++)CommTxChar(COM1, Ifam_Meld.szText3[i]);//

				}//else: alle Zeilen
				*/
	}
	else//6-11stellig
	{
		//Gruppe max. 4Byte in Datagramm -> 0xFFFFFFFF=4294967295 -> 10Stellig
		//Datagramm 40Zeichen Text -> reicht Zeile 2+3
		GetLinie11(&Ifam_Meld);
		GetMelder11_3(&Ifam_Meld);
		fb20(Ifam_Meld.szText1);
		Ifam_Meld.szText1[15]='\0';
		//TODO z.Zt. nur in deutsch
		switch(Ifam_Meld.cModus & 0x4f) //auch beim Reset wega ESPA, Drucker und CoKG
		{
		  case SET_ALARM:             strcat(Ifam_Meld.szText1,"     "); break;
		  case SET_VORALARM:          strcat(Ifam_Meld.szText1," VALM"); break;
		  case SET_TECHALARM:         strcat(Ifam_Meld.szText1," TAL "); break;//SH241014
		  case SET_BFSTEUERUNG:  			strcat(Ifam_Meld.szText1," BFST"); break;//SH260112
		  case SET_REVISION:  	 			strcat(Ifam_Meld.szText1," REVI"); break;//SH260112
		  case SET_STOERUNG:          strcat(Ifam_Meld.szText1," STÖR"); break;
		  case SET_ABSCHALTUNG:       strcat(Ifam_Meld.szText1,"ABSCH"); break;
		  default:							 			strcat(Ifam_Meld.szText1," Msg "); break;//SH260112 unbekannter typ
		}
		strncpy(Ifam_Meld.szText2, TelText, 20);//nur Text2 füllen
		if(strlen(TelText)>20)strcpy(Ifam_Meld.szText3, &TelText[20]);
		fb20(Ifam_Meld.szText2);
		fb20(Ifam_Meld.szText3);
	}
}

void TextID_Systemmeldungen(void)
{
	//Systemmeldungen: (IHD:Meldernummer>0x80) || ICX:TelStg!=0xC7->Meldernummer=TelStg
	//keine Texte in Datagramm
	char szTmp[3]={0,0,0};
	unsigned char bmzfbf = Ifam_Meld.szGruppe[10];//bisher letztes Zeichen(dann ueberschrieben):wer zustaendig: Gruppe 1=FBF | 2=BMZ: "00000000001\0"
	Ifam_Meld.szGruppe[5] = bmzfbf;//wer zustaendig: Gruppe 1=FBF | 2=BMZ: 	"00000100000\0"
	//gleich Ifam_Meld.szGruppe[7-10] =																		"0000000LOOP\0"
	//unten: Ifam_Meld.szGruppe[6] = 'S' =Stoerung; 'A' =Absch, 'B' =BFS		"000000S0000\0
	//CommTxString(COM1, "\r TSy_Gr2:");CommTxString( COM1, Ifam_Meld.szGruppe);
	//CommTxString(COM1, "\rSystemmeldung:");CommTxChar(COM1, Meldernummer);//

#if defined(BMZ_DC3500) || defined(BMZ_Telenot) //bei DC3500@ICX wird nicht unterschieden SH260226
	DetFlag &= ~NEXTFBFBMZ;
#endif
		//Dev-Ident(bei ICX Meldernummer=TelStgr
	  switch (Meldernummer)  //wenn TelDet==0->Meldernummer=TelStg
	  {
        // 0xff: //dummy-upper limit
#if !defined(BMZ_DC3500) && !defined(BMZ_Telenot) //SH260227 DC3500 nur aus LEDs
	  	case 0xfe: //RT=ÜE
#endif
      case 0xf6: //RT 'FBF'(DC3500ICX immer FE)
      case 0xc0: //RT fault
					        if( (DetFlag & ICX) && (DetFlag & NEXTFBFBMZ) ) //Abschaltung/Zuschalt von BMZ erzeugt SH210510 nur Detectomat???
										strncpy(&Ifam_Meld.szGruppe[7], "UEEB",4);
									else//IHD oder ICX von FBF
										strncpy(&Ifam_Meld.szGruppe[7], "UEE0",4);
					        strcpy(Ifam_Meld.szText2, get_s_uebertragungseinheit(-1));
      break;
#if !defined(BMZ_DC3500) && !defined(BMZ_Telenot) //SH260227 DC3500 nur aus LEDs
      case 0xfd: //Acoustics
#endif
      case 0xf5: //Acoustics 'FBF'(DC3500ICX: immer FD)
      	//stoerung absch
					        if ((DetFlag & ICX) && (DetFlag & NEXTFBFBMZ)) //Abschaltung/Zuschalt von BMZ erzeugt SH210510 nur Detectomat???
										strncpy(&Ifam_Meld.szGruppe[7], "AKUB", 4);
									else//IHD oder ICX von FBF
										strncpy(&Ifam_Meld.szGruppe[7], "AKUS", 4);
								  strcpy(Ifam_Meld.szText2, (char *)s_akustik[currentLanguage]);
      break;
      case 0xfc: //Loop
      case 0xc2: //Loop Interface
			case 0xac: //ICX: FAT-SCI gestoert(in HTerm als 2c kopiert)
					        strncpy(&Ifam_Meld.szGruppe[7], "LOOP", 4);
					        strcpy(Ifam_Meld.szText2, "Loop");
      break;
      case 0xfb: //Erdschluß
					        strncpy(&Ifam_Meld.szGruppe[7], "ERDE",4);
					        strcpy(Ifam_Meld.szText2, get_s_erdschluss());
      break;
      case 0xfa: //Mains
      case 0xc1: //power supply board
					        strncpy(&Ifam_Meld.szGruppe[7], "NETZ", 4);
					        strcpy(Ifam_Meld.szText2, (char *)s_netz[currentLanguage]);
      break;
      case 0xf9: //Accumulator
      case 0xbd: //Accu charging
					        strncpy(&Ifam_Meld.szGruppe[7], "AKKU", 4);
					        strcpy(Ifam_Meld.szText2, (char *)s_batterie[currentLanguage]);
      break;
      case 0xf8: //Communication
					        strncpy(&Ifam_Meld.szGruppe[7], "COMS", 4);
					        strcpy(Ifam_Meld.szText2, (char *)s_kommunikation[currentLanguage]);
      break;
      case 0xf7: //System
					        strncpy(&Ifam_Meld.szGruppe[7], "SYST", 4);
					        strcpy(Ifam_Meld.szText2, (char *)s_system[currentLanguage]);
      break;
        // 0xf4: //Input
        // 0xf3: //Output
        // 0xf2: //Control
      case 0xf1: //Network
					        strncpy(&Ifam_Meld.szGruppe[7], "NETW", 4);
					        strcpy(Ifam_Meld.szText2, "Netzwerk");
      break;
        // 0xef: //RT door ??ÜE ab durch TÜR??
      case 0xf0: //FSD
					        strncpy(&Ifam_Meld.szGruppe[7], "FSD", 4);
					        strcpy(Ifam_Meld.szText2, "FSD");
      break;
      case 0xee: //Erkundung ??ÜE ab??
					        strncpy(&Ifam_Meld.szGruppe[7], "ERKU", 4);
					        strcpy(Ifam_Meld.szText2, "Erkunden BMZ");
      break;
        // 0xed: //Fuse
        // 0xe5: //Fuse
        // 0xec: //Serial IF
        // 0xeb: //Parallel IF
#if !defined(BMZ_DC3500) && !defined(BMZ_Telenot) //SH260227 DC3500 nur aus LEDs
      case 0xea: //fire controls
					        if ((DetFlag & ICX) && (DetFlag & NEXTFBFBMZ)) //Abschaltung/Zuschalt von BMZ erzeugt SH210510
										strncpy(&Ifam_Meld.szGruppe[7], "BFSB", 4);
									else//IHD oder ICX von FBF
										strncpy(&Ifam_Meld.szGruppe[7], "BFST", 4);
					        strcpy(Ifam_Meld.szText2, get_s_brandfallsteuerung());
      break;
#endif
      case 0xe9: //estinguishing = Loescheinrichtung
					        strncpy(&Ifam_Meld.szGruppe[7], "LOES", 4);
					        strcpy(Ifam_Meld.szText2, get_s_loescheinrichtung());
			break;
        // 0xe8: //netword device
        // 0xe7: //co-processor
        // 0xe6: //IFAM net dev
        // 0xe4: //transmission line
        // 0xe3: //overflow
        // 0xe2: //exteral element
        // 0xe1: //display
      case 0xe0: //FBF
					        strncpy(&Ifam_Meld.szGruppe[7], "FBF0", 4);
					        strcpy(Ifam_Meld.szText2, "Feuerwehrbedienfeld");
      break;
      case 0xdf: //slave FCP
					        strncpy(&Ifam_Meld.szGruppe[7], "UNTZ", 4);
					        strcpy(Ifam_Meld.szText2, "Unter-Zentrale");
      break;
        // 0xde: //FSE
        // 0xdd: //FSD aktiv
        // 0xdc: //cover
        // 0xdb: //aut.output
        // 0xda: //flash light
        // 0xd9: //piezo
      case 0xd8: //Control--------------------------------------neu Panasonic
					        strncpy(&Ifam_Meld.szGruppe[7], "STEU", 4);//SYST
					        strcpy(Ifam_Meld.szText2, "Steuerung");
      break;
        // 0xd7: //ALORG Siemens
      case 0xd6: //printer
					        strncpy(&Ifam_Meld.szGruppe[7], "LPT0", 4);
					        strcpy(Ifam_Meld.szText2, (char *)s_drucker[currentLanguage]);
      break;

			case 0xb4: //System Abschaltung/Stoerung allgemein---------neu Panasonic
					        strncpy(&Ifam_Meld.szGruppe[7], "SYAL", 4);//SYST
					        strcpy(Ifam_Meld.szText2, "Syst.allgemein");
      break;


			case 0xb1: //Rauchabzug--------------------------------------neu Panasonic
					        strncpy(&Ifam_Meld.szGruppe[7], "RABZ", 4);//SYST
					        strcpy(Ifam_Meld.szText2, "Rauchabzug");
      break;
			/*
		  case 0xac: //Schnittstelle FAT/GLT????(seit Ver. 3.2
					        strncpy(&Ifam_Meld.szGruppe[7], "SFAT",4);//SYST
					        strcpy  (Ifam_Meld.szText2, "weit. BMZ-Schnittst.");//
      break;
			*/

				// 0xb0: //dummy-lower limit
      default: //alles was wir nicht auswerten
								memset(szTmp,0,sizeof(szTmp));
								itoa(TelCMD,szTmp,16);
								printDbgLevel(DebugExternIfWarning, "Steuergr nicht ausgewertet:", szTmp);
								//CommTxString(COM1, "\rNICHT AUSGEWERTET"); CommTxString(COM1, szTmp);//
								return;//nix erstellen/loeschen
			break;
    }//switch (Meldernummer) { //wenn TelDet==0->Meldernummer=TelStg

	  //CommTxString(COM1, "\r TSy_Gr3:");CommTxString( COM1, Ifam_Meld.szGruppe);
	  //CommTxString(COM1, "\r Tx2:");CommTxString( COM1, Ifam_Meld.szText2);//
#if !defined(BMZ_DC3500) && !defined(BMZ_Telenot) //bei DC3500@ICX wird nicht unterschieden SH260226
		//Text2 vervollstaendigen SH180409
		if (Ifam_Meld.cModus == SET_ABSCHALTUNG)  //SH221122 nur  Abschaltung
		{
			if (strstr(Ifam_Meld.szGruppe, "AKU") || strstr(Ifam_Meld.szGruppe, "BFS") || strstr(Ifam_Meld.szGruppe, "UEE"))  //nur FBF-Tasten
			{
				//ICX: NEXTFBFBMZ gesetzt bei CMD=13FF = folgende FBF-Fkt. von Menu ausgefuehrt
				if (((DetFlag & IHD) && (bmzfbf == 0x31)) || (!(DetFlag & NEXTFBFBMZ) && (DetFlag & ICX))) //Abschaltung etc. von FBF erzeugt SH210510
					if (strlen(Ifam_Meld.szText2) <= 15)
						strcat(Ifam_Meld.szText2, "(FBF)");
				else//Abschaltung etc. von BMZ erzeugt
					if (strlen(Ifam_Meld.szText2) <= 15)
							strcat(Ifam_Meld.szText2, "(BMZ)");
			}
		}//if cModus==SET_ABSCHALTUNG
#endif
		fb20(Ifam_Meld.szText2);
    strcpy(Ifam_Meld.szText1 , "         ");
    strcpy(Ifam_Meld.szMelder, (char *)s_melder_000);
    Meldernummer = 0;

    // fuer RESET_STOERUNG/RESET_ABSCHALTUNG, damit nicht zweimal strcat mit dem gleichen string,
    // sondern jeweils mit dem original string
    //char textbuffer[21] = {0};

		//Meldung erstellen oder loeschen
	  switch (Ifam_Meld.cModus)
	  {
	  	//case TAL, VA, Revision: gibts nicht als Systemmeldung
      case SET_STOERUNG:
      									//CommTxString(COM1, "\r SET_SYSTEMSTOERUNG");//
								        Ifam_Meld.szGruppe[6]  = 'S';
								        Ifam_Meld.cModus       = SET_SYSTEMSTOERUNG;
								        strcat(Ifam_Meld.szText1, get_s_stoerung(LEN_12, BMZSTOERUNG));
								        MsgAddDC3500(Ifam_Meld);
      break;
#ifdef BMZ_DC3500//bei Detectomat falls Reset-Abschaltung gemeint;
      case RESET_STOERUNG:
	    case RESET_ABSCHALTUNG:
												//CommTxString(COM1, "\r RESET_ABSCH_STOE");//
	    									//strcpy(textbuffer, Ifam_Meld.szText1);
												Ifam_Meld.szGruppe[6]  = 'A';
								        Ifam_Meld.cModus       = RESET_SYSTEMABSCHALTUNG;
								        strcat(Ifam_Meld.szText1, get_s_abschaltung(LEN_12));
								        MsgDelete(Ifam_Meld, sSrcBmz);
//### nur wenn es störung gibt? sollte raus???
												Ifam_Meld.szGruppe[6]  = 'S';
								        Ifam_Meld.cModus       = RESET_SYSTEMSTOERUNG;
								        //strcpy(Ifam_Meld.szText1, textbuffer); aber dann ohne get_s_stoerung sonst zu lang = korrupt!!
								        strcat(Ifam_Meld.szText1, get_s_stoerung(LEN_12, BMZSTOERUNG));
								        MsgDelete(Ifam_Meld, sSrcBmz);
//
			break;
#else //Telenot: separat; Hertek?
      case RESET_STOERUNG:
      									//CommTxString(COM1, "\r RESET_SYSTEMSTOE");//
      									Ifam_Meld.szGruppe[6]  = 'S';
      									Ifam_Meld.cModus       = RESET_SYSTEMSTOERUNG;
      									strcat(Ifam_Meld.szText1, get_s_stoerung(LEN_12, BMZSTOERUNG));
      									MsgDelete(Ifam_Meld, sSrcBmz);
      break;
	    case RESET_ABSCHALTUNG:													//bei Detectomat falls Reset-Abschaltung gemeint; Telenot, Hertek separat?
												//CommTxString(COM1, "\r RESET_ABSCH");//
												Ifam_Meld.szGruppe[6]  = 'A';
								        Ifam_Meld.cModus       = RESET_SYSTEMABSCHALTUNG;
								        strcat(Ifam_Meld.szText1, get_s_abschaltung(LEN_12));
								        MsgDelete(Ifam_Meld, sSrcBmz);
			break;
#endif
      case SET_ABSCHALTUNG:
												//CommTxString(COM1, "\r SET_SYSTEMABSCHALTUNG");//
												Ifam_Meld.szGruppe[6]  = 'A';
								        Ifam_Meld.cModus       = SET_SYSTEMABSCHALTUNG;
								        strcat(Ifam_Meld.szText1, get_s_abschaltung(LEN_12));
								        MsgAddDC3500(Ifam_Meld);
      break;
      case SET_BFSTEUERUNG:
												//CommTxString(COM1, "\r SET_BFSTEUER");//
								        Ifam_Meld.szGruppe[6]  = 'B';
								        strcat(Ifam_Meld.szText1, get_s_bfsteuerung_12());
								        MsgAddDC3500(Ifam_Meld);
      break;
      case RESET_BFSTEUERUNG:
      									//CommTxString(COM1, "\r RESET_BFSTEUER");//
								        Ifam_Meld.szGruppe[6]  = 'B';
								        strcat(Ifam_Meld.szText1, get_s_bfsteuerung_12());
								        MsgDelete(Ifam_Meld, sSrcBmz);
      break;
    }//switch cModus
	  //CommTxString(COM1, "\r Gr/Mel:");CommTxString( COM1, Ifam_Meld.szGruppe);CommTxChar(COM1, '/');CommTxString( COM1, Ifam_Meld.szMelder);//
	  //CommTxString(COM1, "\r Text1 :");CommTxString( COM1, Ifam_Meld.szText1);//
	  //CommTxString(COM1, "\r Text2 :");CommTxString( COM1, Ifam_Meld.szText2);//
}









//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			UpdateFbfLeds()
//						LED-Status aenderung von BMZ empfangen -> LEDs schalten; AktLed = TelFBF
//Aktualisierte Var: ArrFBFData[]
//Version:				V1.0 S.H.
//SH160705 immer "if(FBFChange..." anstatt elseif und in ArrFBFData[1-5] -> auch mehrere Tasten
//SH260108 LastLedFBF=AktLed wenn fertig
//SH260227 Meldung aus LED erzeugen/loeschen als Systemabsch
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void UpdateFbfLeds(uint8_t AktLed)//
{
  //Bits-LED:
  // 0 ÜE ausgeloest
  // 1 Loeschanlage
  // 2 BFS ab
  // 3 Akus ab
  // 4 BMZ rück
  // 5 ÜE ab
  // 6 (Tasten-LED: Akus ab) = durch FBF => eigensteuerung
  uint8_t FBFChange = LastLedFBF ^ AktLed;
  //if(LastLedFBF != AktLed){CommTxString(COM1, "\rFBF-LED neu:");CommTxChar(COM1, AktLed);}//

  // BMZ Rueck
  if (FBFChange & 0x10) {
  	if (AktLed & 0x10)
  		FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
  	else
  		FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
  }

  // UE ab
  if (FBFChange & 0x20)
  {
		strcpy(Ifam_Meld.szMelder, "000");
		strcpy(Ifam_Meld.szGruppe,get_s_gruppe_abschaltung_uee(0));
		strcpy(Ifam_Meld.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
  	strcpy(Ifam_Meld.szText2,(char *)get_s_uebertragungseinheit(1));

		if (AktLed & 0x20)
		{
			FBFLed2Arr(LED_UE_Ab, tLED_ON);
			Ifam_Meld.cModus = SET_SYSTEMABSCHALTUNG;//SH260227
			MsgAdd(Ifam_Meld, sSrcBmz);
		}
		else
		{
			FBFLed2Arr(LED_UE_Ab, tLED_OFF);

			//derartige Msg loeschen: SH210510
			//strcpy(Ifam_Meld.szGruppe,"000000AUEEB");
			//strcpy(Ifam_Meld.szMelder,(char *)s_melder_000);
      Ifam_Meld.cModus=RESET_SYSTEMABSCHALTUNG;
			MsgDelete(Ifam_Meld, sSrcBmz);
			//strcpy(Ifam_Meld.szGruppe, get_s_gruppe_abschaltung_uee(0));
			//MsgDelete(Ifam_Meld, sSrcBmz);
		}
  }

  // BFS ab
  if (FBFChange & 0x04)
  {
		strcpy(Ifam_Meld.szMelder, "000");
		strcpy(Ifam_Meld.szGruppe,(char *)s_gruppe_abschaltung_brandfallsteuerung);
		strcpy(Ifam_Meld.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
  	strcpy(Ifam_Meld.szText2,get_s_brandfallsteuerung());

		if (AktLed & 0x04)
		{
			FBFLed2Arr(LED_Brandfall, tLED_ON);
			Ifam_Meld.cModus = SET_SYSTEMABSCHALTUNG;//SH260227
		  MsgAdd(Ifam_Meld, sSrcBmz);
		}
		else
		{
			FBFLed2Arr(LED_Brandfall, tLED_OFF);
			//derartige Msg loeschen: SH210510
			//strcpy(Ifam_Meld.szGruppe, "000000ABFSB");
			//strcpy(Ifam_Meld.szMelder, "000");
			Ifam_Meld.cModus = RESET_SYSTEMABSCHALTUNG;//SH260227 Systemabsch
			MsgDelete(Ifam_Meld, sSrcBmz);
			//strcpy(Ifam_Meld.szGruppe, (char *)s_gruppe_abschaltung_brandfallsteuerung);
			//MsgDelete(Ifam_Meld, sSrcBmz);
		}
  }

  // Akustik ab
  if (FBFChange & 0x08)
  {
		strcpy(Ifam_Meld.szMelder, "000");
		strcpy(Ifam_Meld.szGruppe,(char*)s_gruppe_abschaltung_akustik);
		strcpy(Ifam_Meld.szText1, get_s_abschaltung(LEN_21));//"    ABSCHALTUNG"
		strcpy(Ifam_Meld.szText2, s_akustik[currentLanguage]);//"Akustik"

  	if (AktLed & 0x08)
  	{
			FBFLed2Arr(LED_Akustik, tLED_ON);
  		Ifam_Meld.cModus = SET_SYSTEMABSCHALTUNG;//SH260227
  		MsgAdd(Ifam_Meld, sSrcBmz);
  	}
		else
		{
			FBFLed2Arr(LED_Akustik, tLED_OFF);
			//derartige Msg loeschen: SH210510
			Ifam_Meld.cModus = RESET_SYSTEMABSCHALTUNG;
			MsgDelete(Ifam_Meld, sSrcBmz);
			//strcpy(Ifam_Meld.szGruppe, (char *)s_gruppe_abschaltung_akustik);
			//MsgDelete(Ifam_Meld, sSrcBmz);
		}
  }
  //Bit6: LED in Taste Akustik: eigensteuerung
  if (FBFChange & 0x40)
  {
  	if(sysconpro_config.AKabAlsTaster() )//-> SysconPro-Option: als Taster: losgelassen senden wenn LED empfangen
  		KeysFBF &= ~0x08;
  }


  // UE ausgeloest
  if (FBFChange & 0x01)
  {
		if (AktLed & 0x01)
			FBFLed2Arr(LED_UE_Ausg, tLED_ON);
		else
			FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
  }

  // Loeschanlage ausgeloest
  if (FBFChange & 0x02)
  {
		if (AktLed & 0x02)
			FBFLed2Arr(LED_LoeschAnlage, tLED_ON);
		else
			FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
  }


  LastLedFBF = AktLed;//übernehmen
}
//----------------------------------------------------------------
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:			GetKeyFBF()
//						Tastendruck -> KeysFBF (bei Poll senden an BMZ), immer ProzessBMZ aufgerufen
//Aktualisierte Var: ArrFBFData[]; KeysFBF
//Version:				V1.1 S.H. 170309 ÜE-prüfen blinkte - nun einzeln
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void GetKeyFBF(void)//
{
  //Bits-Key:
  // 0 ÜE ausgeloest
  // 1 ???
  // 2 BFS ab
  // 3 Akus ab
  // 4 BMZ rück
  // 5 ÜE ab
  // 6 Summer ab
	// 7 ??? "DIP-SW8 only FBF2003"
	//Bit1/7 zumindest nicht Akustik stumm
	uint8_t c_FBF_element, c_FBF_state;

	if (NewFBF4BMZ(&c_FBF_element, &c_FBF_state))
	{
		switch (c_FBF_element)
		{
			case Taste_UE_Ab:
											//CommTxString(COM1, "\t\tTaste UE ab:");CommTxChar(COM1, c_FBF_state+0x30);//
											if (c_FBF_state == T_DOWN)
												KeysFBF |= 0x20;
											else
												KeysFBF &= ~0x20;
											break;
			case Taste_UE_Pruefen:
											//CommTxString(COM1, "\t\tTaste UE pruef:");CommTxChar(COM1, c_FBF_state+0x30);//
											if (c_FBF_state == T_DOWN)
												KeysFBF |= 0x01;
											else
												KeysFBF &= ~0x01;
											break;
			case Taste_Akustik:
											//CommTxString(COM1, "\t\tTaste Akustik ab:");CommTxChar(COM1, c_FBF_state+0x30);//
											if(sysconpro_config.AKabAlsTaster() )//-> SysconPro-Option: als Taster senden: Hertek IHD und Telenot "deutsches FAT"
												KeysFBF |= 0x08;
											else//normal: Raster
											{
												if (c_FBF_state == T_DOWN)
												{
													KeysFBF |= 0x08;
													/* wenn BWA: Akustik nur an/abschalten wie BMA: nix gefunden wie stumm schalten
													#ifdef deviceBWA//###wenn Akustik nur stumm schalten?!
													ReStartTimer(m_TimerBF_LedAkustikAb); //> onTimerBF_LedAkustikAb() in fbf_ft.c => verschieben in andere
													#endif*/
												}
												else
													KeysFBF &= ~0x08;
											}
											break;
			case Taste_Brandfall:
											//CommTxString(COM1, "\t\tTaste BFS ab:");CommTxChar(COM1, c_FBF_state+0x30);//
											if (c_FBF_state == T_DOWN)
												KeysFBF |= 0x04;
											else
												KeysFBF &= ~0x04;
											break;
			case Taste_BMZ_Rueck:
											//CommTxString(COM1, "\t\tTaste BMZr ab:");CommTxChar(COM1, c_FBF_state+0x30);//
											if (c_FBF_state == T_DOWN) {
												m_Timer_BMZR_det = SetTimer(3000, OnTimer_BMZr_Ifam);//BMZrueck wieder loslassen senden
												KeysFBF |= 0x10;
											}
											break;
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			case Taste_Summer_Ab://von anderem FAT/SIT
											//CommTxString(COM1, "\rTaste SummerAb:");CommTxChar(COM1, c_FBF_state+0x30);//
											summer_pressed();//Eigen
											if(sysconpro_config.SummerAbZurBMZSenden() && (c_FBF_state == T_DOWN))//
											{
												m_Timer_BMZR_det = SetTimer(3000, OnTimer_BMZr_Ifam);//BMZrueck wieder loslassen senden
												KeysFBF |= 0x40;//an BMZ
											}
											//else: Losgelassen gibts nicht/kommt nie = losgelassen nach Timer OnTimer_BMZr_Ifam()
											break;//SH250821
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
		}//switch
		//CommTxString(COM1, "\tKeysFBF nun:");CommTxChar(COM1, KeysFBF);//
	}//if(New...)
}
//----------------------------------------------------------------


//----------------------------------------------------------------

void RespFat(enum antwort_type type)//Standardantwort senden wenn nicht gerade gesperrt(cBusy==1 oder 2)
{
	unsigned char i, j;
	unsigned char hex_len;								//SendebufferLen inkl. 04 und 0D
	unsigned char CRC_len;							//ueber das wird CRC berechnet
	unsigned char ascii_len = 0;						//Len fuer BMZ(ASCII-Zeichen)
  uint16_t 	CRC_tmp = 0;

  unsigned char s_ascii[40];				//Sendebuffer ICX noch in ASCII
  unsigned char s_hex[70];         //Sendepuffer (in hex gewandelt)

	unsigned char Standardantw[15]= {0x0F,0x01,0x01,0x06,0x00,0xE1,0x01,0x03,0xFF,0x00,0x03,0x00,0x00,0xFF,0xFF};//FF=FBF bzw. CRC
	char 					VersionAntw[]=	  {0x22,0x01,0x03,0x06,0x02,0xe1,0x01,0x03,0xFF,0x00,0x03,0x00,0x00,0x13,0x01,0x00,0x00,0x00,0x01,0x01,0x1a,0x01,0x00,0x03,0x07};//25
	char 					VersionText[]=		"ADP4000";//davor: 0x02, dahinter:0x03 +CRC +0x0D
	char 					UnklarAntw[]=		  {0x11,0x01,0x01,0x46,0x00,0xE1,0x01,0x03,0xFF,0x00,0x03,0x00,0x00,0x02,0x01,0xFF,0xFF};
	//                       [11]     0   1    2                                                           0e   0f  10
	uint8_t text_len = strlen(VersionText);
	//static unsigned char KeysFBFold=0;// nur debug

	//CommTxString(COM1, " snd Antwort");//
	if (DetFlag & ICX)  //sicher ICX
	{
		//ASCII_SB vorbelegen mit Antwort
		switch (type) {
			case VERSIONSANTWORT://ICX FirstPoll -> VersionAntwort
					ascii_len = 0x22;//in ASCII 34
					memcpy(s_ascii, VersionAntw, ascii_len - text_len);	//FirstStart Teil1
					DetFlag &= ~FIRSTSTART;//nun  immer normale Pollantwort
			break;
			case UNKLARANTWORT: //ICX Unklar 1(0E 01 01 41...) -> 11 01 01 46 00...)
				ascii_len = 0x11;//in ASCII
					text_len = 0;//kein Text
					memcpy(s_ascii, UnklarAntw, ascii_len);	//Unklarantwort1
					UnklarAntw[ascii_len - 3] = ASCII_RB[CRC_IDX - 1];//Letztes Zeichen vor CRC übernehmen oder [TelLenth-3]
			break;
			default:	//==0 //run
					ascii_len = 0x0F;
					text_len = 0;//kein Text
					memcpy(s_ascii, Standardantw, ascii_len);	//init -> FBF und CRC ersetzen, 0x04...0x0D hinzu
			break;
		}
		s_ascii[0] = ascii_len;//ASCII anzahl len fuer BMZ

		//FBF-Tasten
		//s_ascii[8] = KeysFBF ^ ((LastKeyFBF & 0x40) / 8); //Schalter in Taster transformieren
		s_ascii[8] = KeysFBF;//SH260108 geht so
		//if(KeysFBF&0x40)KeysFBF &= ~0x40;//"Summer ab" wird losgelassen bei next -> Taster??? -> nach OnTimer_BMZr_Ifam()

		//CRC ab alles nach 0x04
		if (type == VERSIONSANTWORT)//ICX FirstStart
			CRC_len = ascii_len - text_len;//Teil1
		else
			CRC_len = ascii_len;
		CRC_tmp = get_CRC16_CCIT(s_ascii, CRC_len - 2, 0x00);

		//zzgl. Text(Teil2)
		if (type == VERSIONSANTWORT) { //ICX FirstStart
			//CRC weiter rechnen: Text
			CRC_tmp = get_CRC16_CCIT((unsigned char *)VersionText, text_len, CRC_tmp);
		}

	  //0x04...0x0D hinzu und in hex wandeln -> BMZ_SB
		s_hex[0] = 0x04;//Start
		j = 1;//Zaehler BMZ_SB[]
		//Teil1 bzw. Standardantwort wandeln
		for (i = 0; i < (ascii_len - text_len - 2); i++) {
		 Set_SB(&s_hex[j], s_ascii[i]);
		 j += 2;//immer 1hex->2ASCII
		 if ((j > 68) || (i > 37)) {//BMZ_SB[70] ASCII_SB[40] Ueberlauf verhindern SH210510
			 i = 0;
			 j = 0;
			 return;
		 }
		}

		if(type == VERSIONSANTWORT) { //ICX FirstStart
			//Text anfügen
			s_hex[j++] = 0x02;
			for (i = 0; i < text_len; i++) {
				s_hex[j++] = VersionText[i];
			}
			s_hex[j++] = 0x03;
		}

		//CRC anfügen
		Set_SB(&s_hex[j], (unsigned char)(CRC_tmp >> 8));	//nicht[Ascii_Len] da in ASCII
		j += 2;
		Set_SB(&s_hex[j], (unsigned char)(CRC_tmp));
		j += 2;
		//Ende
		s_hex[j++] = 0x0D;	//Ende
		hex_len = j;						//zu senden inkl 04...0D
		s_hex[j++] = 0;		//zur Sicherheit 0
		if (type == VERSIONSANTWORT)
			DetFlag &= ~FIRSTSTART;//0x04;//FirstStart vorbei=0x08
	// ICX
	}




	else //IHD:
	{
		//0x05....
		s_hex[0x00] = 0x05;
	  //len
		if(UgisDeviceContent != 1)//if(sysconpro_config.GeraetHatFBF() )//SH260520 abh. Geräte im Bus (nurFAT=default)
	  	hex_len = 0x0e;
	  else
	  	hex_len = 0x0c;

	  Set_SB(&s_hex[1], hex_len);
	  //Adr
		Set_SB(&s_hex[3], cR_NodeAdr);
		/*CMD siehe S.11:
		 * 40 Poll/Query
		 * 41 ACK
		 * 42 NAK
		 * 43 ACK inkl. Reset-Flag
		 * 44 NAK inkl. Reset-Flag
		 * 45 ACK inkl. transmission request
		 */
		Set_SB(&s_hex[5], 0x41);// | PanaAck);// wie IFAM immer 0x41(Test 200828 mit FW3.5: 40,42, 43, 44, 45, 46geht auch nicht - kein Loslauf
		if (TelErr)
			Set_SB(&s_hex[5], 0x40 | PanaAck);//ERR mit Reset-Info / Transmit-Request 	(42 oder 44)
		//+fbf
		if (hex_len > 0x0c)
		{
			//Set_SB(&s_hex[7], KeysFBF ^ ((LastKeyFBF & 0x40) / 8)); //Schalter in Taster transformieren Taster IHD ???
			Set_SB(&s_hex[7], KeysFBF);//SH260107  immer aktuell
			//if(KeysFBF&0x40)KeysFBF &= ~0x40;//"Summer ab" wird losgelassen bei next -> Taster??? -> nach OnTimer_BMZr_Ifam()
		}

	  //+Err
		if (hex_len > 0x0e)
			Set_SB(&s_hex[9], PanaErr);
	  //CRC inkl 0x05
		CRC_tmp = get_CRC16_CCIT(s_hex, hex_len - 5, 0x00);
	  Set_SB(&s_hex[hex_len - 5], (unsigned char) (CRC_tmp >> 8));
	  Set_SB(&s_hex[hex_len - 3], (unsigned char) (CRC_tmp & 0xff));
	  //...0x0D
	  s_hex[hex_len - 1] = 0x0d;
	}//IHD

	//senden
	if (!is_busy && (memcmp(&BMZ_RB[3], "FF", 2) || memcmp(&BMZ_RB[3], "EF", 2) ) ) 	//waehrend reset gesperrt (1 und 2) && bei Multicast keine Antwort
	{
		for (i = 0; i < hex_len; i++)
			CommTxChar(COM_BMZ, s_hex[i]);
		/*debug
		if((KeysFBF != KeysFBFold) && (hex_len > 0x0c) )//in jeder Antwort - ausgabe nur wenn anders
		{
			if(DetFlag & ICX) {CommTxString(COM1, "\rsnd FBF ICX     :");CommTxArr(COM1, &s_ascii[8], 2);}//ICX
			else 							{CommTxString(COM1, "\rsnd FBF IHD     :");CommTxArr(COM1, &s_hex[7], 2);}//IHD;
			KeysFBFold=KeysFBF;
		}
		 */
	}


  PanaAck = 0;
	TelErr = 0;
	PanaErr = 0;
}
//==============================================================================================================================================================
//---- Hilfsroutinen, Zahlenkonvertierung,- formatierung etc.
//----------------------------------------------------------------
void Set_SB(unsigned char *pos, unsigned char value)//Sendebuffer setzen
{
	unsigned char s_word[3];
	byte2hexasc(value, (char *)s_word);

	pos[0] = s_word[0];
	pos[1] = s_word[1];
}


void MsgAddDC3500(struct MELDUNG NewMsg) { //Msg erstellen - warum nicht gleich MsgAdd()???
	struct MELDUNG *NewE8Msg;

	switch (NewMsg.cModus) {
				case SET_ALARM :
				case SET_VORALARM://SH210927 hinzu
													NewE8Msg = SuchMsg(NewMsg, AnfangAlarm);
													break;
				case SET_STOERUNG :
				case SET_SYSTEMSTOERUNG :
				case SET_FATSTOERUNG:
				case SET_REVISION :
													NewE8Msg = SuchMsg(NewMsg, AnfangStoerung);
													break;
				case SET_ABSCHALTUNG :
				case SET_SYSTEMABSCHALTUNG :
													NewE8Msg = SuchMsg(NewMsg, AnfangAbschaltung);
													break;
			}

	if (NewE8Msg) {
		NewE8Msg->arUSE[0] = true;
	} else {
		NewMsg.arUSE[0] = true;
		MsgAdd(NewMsg, sSrcBmz);
	}
}
/*
void Asc4dec (unsigned long nWert, char* szText)//ASCII(hex)->dec(text)
{
  unsigned char i,j;
  if (nWert == 0) strcpy (szText, "0");
  else
  {
    szText[0] = 0x00;
    do
		{
      i = nWert % 10;
      for (j = strlen(szText) + 1; j > 0; j--) szText[j] = szText[j-1];
      szText[0] = 0x30 | i;
      nWert = nWert / 10;
    } while (nWert);
  }
}
*/
//#endif

void KonvertTimeIcx(char* sTime)
{//              012345678901    0123456789012345678
	//konvertiere: hhmmssYYMMDD -> DD.MM.20YY hh:mm:ss
	char s_date_buffer[] = {"01.01.2000 00:00:00"};
	char converttext[3];//gewandelter Text hex->dec

	memcpy(&s_date_buffer[0], &sTime[10],2);//day
	memcpy(&s_date_buffer[3], &sTime[8],2);//month
	memcpy(&s_date_buffer[8], &sTime[6],2);//year
	memcpy(&s_date_buffer[11], &sTime[0],2);//hour
	memcpy(&s_date_buffer[14], &sTime[2],2);//min
	memcpy(&s_date_buffer[17], &sTime[4],2);//sec

	//CommTxString(COM1, "\r Zeitteil0     :");CommTxArr(COM1, (uint8_t*)sTime,12);//
	//CommTxString(COM1, "\r Zeitteil1     :");CommTxArr(COM1, (uint8_t*)s_date_buffer,20);//

	//Jahr
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[8]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[8], converttext, 2); //gewandelt zurück
	//Monat
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[3]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[3], converttext, 2); //gewandelt zurück
	//Day
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[0]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[0], converttext, 2); //gewandelt zurück
	//Hour
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[11]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[11], converttext, 2); //gewandelt zurück
	//Min
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[14]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[14], converttext, 2); //gewandelt zurück
	//Sec
	itoa_2((unsigned int)hexasc2byte(&(unsigned char)s_date_buffer[17]), converttext);//hex->ASCII und als String
	memcpy(&s_date_buffer[17], converttext, 2); //gewandelt zurück


	//CommTxString(COM1, "\r Zeitstring :");CommTxArr(COM1, (uint8_t*)s_date_buffer,20);//

	memcpy(sTime, s_date_buffer,20);
	//return
}


#endif

