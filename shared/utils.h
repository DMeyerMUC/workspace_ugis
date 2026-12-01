/***********************************************************************/
/*                                                                     */
/*  FILE        : utils.h            	                               	 */
/*  DATE        : 18.02.2008                                           */
/*  DESCRIPTION : Verschiedene Hilfsroutinen                           */
/*  CPU TYPE    : H8/3048BF, H8/5250BF, H8S/2368                       */
/*  Created			: D.Meyer                                              */
/*  Rev.        : 1.0                                            	     */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*  DM080308  trim, trimr, triml  Eingefuegt(entfernen von blanks)     */
/*  DM080401  pos, strIn          Eingefuegt                           */
/*  DM090417  Steuerung fuer Stoerungs Relais eingefuegt               */
/*  DM120717  Debug -> mobileF Details																 */
/*	DM210607 Trace Ausgabe komplett Ueberarbeitet											 */
/* 	DM220320 mobileF Interface vorhanden															 */
/* 	DM230112 Ruhetext,  Cursor oder Datum und Zeit anzeigen						 */
/*  DM230117 Debugausgabe auf der BMZ Schnittstelle										 */
/*  DM231211 Jedes Geraet kann ein BMZ Interface haben  							 */
/* 					 Fuer BMZ Stoerung ein BIT pro Geraet                      */
/*  DM240705 Checksum Error in der Konfiguration											 */
/*	DM260409 UgisDeviceContent Enthaelt welche Geräte im UgisBus vorhanden sind	*/
/*  DM260511 HEX String Ausgabe																				 */
/*                                                                     */
/***********************************************************************/

#ifndef SHARED_UTILS_H_
#define SHARED_UTILS_H_

#include <stdint.h>

#include "seriell.h"
#include "meldungen.h"
// Uebergebe Variable und erhalte Namen der Variable als String
#define GET_VARIABLE_NAME(Variable) (#Variable)

/**
 * \brief Uber NO_INTERRUPTS { interruptfreier Code } koennen so Interrupts
 * ausgeschaltet werden
 */
#define NO_INTERRUPTS \
	for(int _once = (R_BSP_InterruptsDisable(), 1); _once; _once = 0, R_BSP_InterruptsEnable())

/**
 * \brief
 * Kann genutzt werden, um eine Aktion einmalig auszufuehren.
 * Ersetzt somit folgendes Konstrukt:
 * static bool is_first = true;
 * if (is_first) {
 * 	do_something();
 * 	is_first = false;
 * }
 * mit diesem:
 * ONCE({
 * 	do_something()
 * });
 *
 * \details
 * __COUNTER__ wird benutzt, um eindeutige Variablen zu erzeugen.
 * __COUNTER__ wird bei jedem Aufruf um eins erhoeht.
 * Somit kann ONCE auch mehrmals in einem Block aufgerufen werden.
 */
#define ONCE(block) ONCE_UNIQUE(__COUNTER__, block)
#define ONCE_UNIQUE(id, block)	\
	do {													\
		static bool done_##id = false;	\
		if (!done_##id) {								\
			done_##id = true;							\
			block													\
		}																\
	} while (0)


typedef enum {
	OFF,
	ON,
} t_state;

#ifdef deviceFAT6
#define DISP_WIDTH 20
#else
#define DISP_WIDTH 26
#endif


#define bMsgRequest 1  								// Bit wenn noch kein Textupdate erfolgt ist fuer Zentralen wo der Text Angefordert werden muss

extern MELDUNG_T meldung_kein_ft1;
extern MELDUNG_T meldung_kein_ft2;


typedef enum {
	NoDebug               = 0x00000000,
	DebugMsg              = 0x00000001,	 // Debug -> BMZ Meldungen ausgeben
	DebugMsg2Mem          = 0x00000002,	 // Debug -> Debug Meldungsverarbeitung
	DebugMsg2UGIS         = 0x00000004,  // Debug -> Meldungen an UGIS-Bus
	DebugUGIS		          = 0x00000008,  // Debug -> UGIS Trace
	DebugBmzIf            = 0x00000010,  // Debug -> DM230117 Debugausgabe der BMZ Schnittstelle
	DebugError						= 0x00000020,
	DebugFtIf             = 0x00000040,  // Debug -> Kommunikation mit FT Frontend
	DebugExternIf         = 0x00000080,  // Debug -> mobileF Details      DM120717

	// Externe Interfaces (ESPA, mobileF ...)
	DebugExternIfWarning  = 0x00000100,  // MobileF-Warnungen MS230614
	DebugExternIfInfo     = 0x00000200,  // MobileF-Infos
	DebugExternIfDebug    = 0x00000400,

	// Kommunikation mit BMZ
	DebugBmzIfWarning     = 0x00000800,
	DebugBmzIfDebug       = 0x00001000,
	DebugBmzIfInfo        = 0x00002000,

	// Kommunikation mit Frontend
	DebugFrontendWarning  = 0x00004000,
	DebugFrontendDebug    = 0x00008000,
	DebugFrontendInfo     = 0x00010000,   // z.B. Taste xy gedrueckt

	// Messungen (Temp, Spannung, Strom, ...)
	DebugSensorWarning   = 0x00020000,
	DebugSensorDebug     = 0x00040000,
	DebugSensorInfo      = 0x00080000,

	// UGIS-Bus
	DebugUGISWarning    	= 0x00100000,
	DebugUGISDebug      	= 0x00200000,
	DebugUGISInfo       	= 0x00400000,

	// grafische Display-Anzeige
	DebugAnzeigeWarning		= 0x00800000,
	DebugAnzeigeDebug			= 0x01000000,
	DebugAnzeigeInfo			= 0x02000000,

	// Interne Sachen (memlivestate, Meldungen, ...)
	DebugInternalWarning	= 0x04000000,
	DebugInternalDebug 		= 0x08000000,
	DebugInternalInfo			= 0x10000000,

	// Ausgaben auf Display (ueber init.h #define)
	DebugDisplay          = 0x20000000,

	// Ausgeben, solange Debug.On (Debug an in SysconPro)
	DebugAlways           = 0x7FFFFFFF,		// BITTE NUR VORSICHTIG BEI SICH WIEDERHOLENDEN AUSGABEN NUTZEN! Sonst wird die Debug-Ausgabe zugemuellt. Nutzen z.B. Informationen, die bei InitXYZ einmalig ausgegeben werden
} t_DebugLevel;

struct dbg {
	bool on;
	t_DebugLevel level;
};
extern struct dbg Debug;

//extern uint8_t traceActive;
extern uint8_t traceLevel;   // DM210607 Trace Ausgabe komplett Ueberarbeitet

extern uint32_t mainLoopCount;

#define TraceBMZ       0x01  // Trace -> BMZ Interface Kommunikation
#define TraceRED       0x02  // Trace -> UGISBus Interface
#define TraceESPA      0x03  // Trace -> ESPA Interface
#define TraceMobileF   0x04  // Trace -> mobileF Interface
#define TraceFrontend  0x05  // Trace -> Frontend-Kommunikation

#define ErrorAdr 			0x01	// Address is duplicate on the RED bus

//RelErrStatus:
#define RelErrBMZ     0x01  // Relais Markierung BMZ Fehler  
#define RelErrUGISA   0x02  // Relais Markierung UGIS-Bus A Fehler
#define RelErrUGISB   0x04  // Relais Markierung UGIS-Bus B Fehler
#define RelErrESPA    0x08  // Relais Markierung ESPA Fehler  
#define RelErrFBF    	0x10  // Relais Markierung FBF Fehler  
#define RelErrBMZext 	0x20  // Relais Markierung BMZ an anderem SM3 Fehler  
#define RelErrAllg		0x40	//Relais Markierung Allgemeiner Fehler SH240712 umgenannt von RelErrRED
#define RelErrMobF    0x80  // Relais Markierung mobileF Fehler  

//DM220519  Definition der Geraete
//DM231005  Erweitert devBMZ   Wird jetzt auch benutzt um im UGIS Bus den Geraete Typ zu uebertragen Variable myDisplay
typedef enum {	devSM4				= 0x00,		// SM4 Hauptmodul
								devFAT_FT 		= 0x01, 	// Standard FAT mit Folientastatur
								DEV_MIN				= devFAT_FT,
								devFBF_FT 		= 0x02, 	// Standard FBF mit Folientastatur
								devFBF_C		 	= 0x03, 	// FAT Östereich mit Folientastatur (FAT und FBF)
								devSIT_FT		 	= 0x04, 	// SIT mit Folientastatur
								devWA_FT		 	= 0x05, 	// Webaccessor mit Folientastatur SH220125 hinzu
								devFBA_FT     = 0x06,		// Schweizer Feuerwehrbedien- und Anzeigeteil
								DEV_MAX       = devFBA_FT, //DM240905
								devFBT_FT			= 0x07,		// FAT + FBF. Hinter DEV_MAX, da logisches und kein physisches Geraet
								devFAT6			  = 0x10,		// FAT6 Hardware alles vorher fuer SM4 Folientastatur reserviert
								dev_BMZ			  = 0x11,		// A Telegramm kommt direkt von einer BMZ
								devUnknown		= 0x20,   // Y undefiniert
								devNo 				= 0x21    // Z undefiniert
						 } Tdevice;
extern const char * const s_devices[];
extern Tdevice myDevice;

extern uint8_t UgisDeviceContent;   // DM260409 Enthaelt welche Geräte im UgisBus vorhanden sind
																	  // 1 ==> FAT, 2 ==> FBF, 3 ==> FBT

extern unsigned char RelErrStatus; // Status des Relais 

//extern unsigned char NoAlOnOff;
//extern unsigned char NoStOnOff;

//-----------------
extern unsigned char Unit_Error;								// Global Field for Errors
//extern unsigned char ShowBmzNr;

//xtern uint8_t IsJumper(unsigned char Jump); SH220831 raus: gibts nicht mehr

// ##TODO zusammenfassen
//typedef enum {Off, On, Blink} TSummer;
//#define Blink FBF_C_LED_1KHZ //geht derzeit nur bei FBF-C

//              0       1      	2     				3        				4       5         6          7       8        9      A       B


typedef enum {t_IfNo, t_IfYes, t_IfRunning, t_IfConfError, t_IfError} TInterface;    		// Interface Status
extern const char *szInterfaceStatus[]; 	//DM251014  Erweiterte Ausgabe beim Debug Start

typedef enum {t_ShowCursor = 1, t_ShowDT = 2} TCursorView;  // DM230112 Cursor oder Datum und Zeit anzeigen
// DM100309 Neue Verarbeitung von BMZ Stoerung und RED Stoerung
typedef enum {	NO_ERR				   = 0x000000,		// MS220918: Hinzugefuegt, ist schoener als mit 0 vergleichen
								ERR_BMZ 			   = 0x000001, 	// Stoerung BMZ Schnittstelle
								ERR_ESPA			   = 0x000002,
								ERR_MOBF			   = 0x000004,
								ERR_UGIS				 = 0x000008,
								// MS260930 Gibt nur ERR_RED (bzw. ERR_UGIS). Nicht mehr einzeln, wurde nicht einzeln gesetzt ERR_REDB			   = 0x000010,
								ERR_ADR_FAIL 	   = 0x000020, 	// Geraet wird nicht angesprochen
								ERR_ADR_DBL 	   = 0x000040, 	// Geraete Adresse existiert schon
								ERR_CS_Config    = 0x000080, 	// DM240705 Checksum Error in der Konfiguration
								ERR_BMZext		   = 0x000100,		// aus RelErrStatus extrahiert = Slave in UGISBus Störung / modem Webaccessor
								//frei					 = 0x000200
								ERR_FT_FBFC		   = 0x000400,
								ERR_FT_SIT		   = 0x000800,
								ERR_FT_FAT		   = 0x001000,
								ERR_FT_FBF	 	   = 0x002000,
								ERR_FT_FBA 		   = 0x004000,
								FT_Wartungsmodus = 0x008000,
								YX_Revision 	   = 0x010000,			// TODO +++ Mit Leben fuellen
								ERR_FATSTOERUNG  = 0x020000,
								ERR_LIZENZ			 = 0x040000,
								//frei					 = 0x080000,
								//frei					 = 0x100000,
								//frei					 = 0x200000,
								//frei					 = 0x400000,
								//frei					 = 0x800000,
								IFSTAT_DUMMY     = 0xFFFFFF,
						 } TIFStatus;

enum GET_SET_RESET {
	GET_STATUS,
	SET_STATUS,
	RESET_STATUS,
};
extern TIFStatus GetSetResetIFStatus(enum GET_SET_RESET direction, TIFStatus in_status);

extern uint32_t BmzIfStatus;      // DM231211 Jedes Geraet kann ein BMZ Interface haben  Fuer BMZ Stoerung ein BIT pro Geraet
extern uint32_t BmzIfStatusOld;

#define SIRENE              0x10          // Kommando Tasten
#define AKUSTIK             0x20
#define BMZRESET            0x30
#define BMZ_SYNC            0x40          // Kommando Softwarezustände
#define BMZCLEAR            0x50
#define ESPASTOER						0x60					//SH220607

#define uSET					(unsigned char)  0x01
#define uRESET				(unsigned char)  0x00
#define uBLINK				(unsigned char)  0x11

#define dTxtPlugandPlayOnly 	 	0x01
#define dTxtSysconOnly		  	 	0x02
#define dTxtPlugAndPlayOrSyscon 0x03

extern unsigned char FPA_Mode;  // Markierung fuer FBF Befehle speziell die Sierene Steuerung

extern int8_t optSysconPro485;	// DM240212 Optionale SysconPro Schnittstelle auf COM2  (zweite BMZ Schnittstelle)
extern int8_t optBmzActive;		  // BMZ Schnittstelle active
extern int8_t optUGISBusActive;	// UGISBus Active
extern int8_t PlugPlayActiv;		//
extern int8_t RedBoxOn;				  // SH180413 nur wenn Wartungsbox dran
extern TInterface EspaInterface;  	// ESPA Interface vorhanden
extern TInterface mobileFInterface; // DM220320 mobileF Interface vorhanden

extern int8_t cShowMsg;
typedef enum {grUndefiniert = 0x30, grFAT5,grSM3,grFAT_OE} TGeraet;
typedef enum {opStandAlone = 0x30, opOnlySlave, opSlave, opMaster} TdevOperatingMode; //Geraet ist Master oder Slave im Bus
extern TdevOperatingMode devOperatingMode;	// opStandAlone = 48, 49, 50 ,51

extern int8_t SummerOff;

extern int myTestAl;
extern int myTestAlStart;

extern void itoa_0(unsigned int wert, char* szText, int laenge); // Integer To Alpha  mit fuerenden Nullen
extern int Format5_2(struct MELDUNG *MeldungB);
extern int u_GetLinie(struct MELDUNG *MeldungB, unsigned char len);//MGr ??stellig in Text1 (Formatierung: links-/rechtsbuendig, führende Nullen) nicht beachtet!
extern int GetLinie5(struct MELDUNG *MeldungA);				// Linie 5 stellig in Text1
extern int GetLinie11(struct MELDUNG *MeldungA);				// Linie 11 stellig in Text1
extern int GetMelder5_2(struct MELDUNG *MeldungA);	 		// Standard Melder Format 5/2
extern int GetMelder11_3(struct MELDUNG *MeldungA);		// User Format Melder Format 11/3
extern int u_GetMelder(struct MELDUNG *MeldungB, unsigned char len, unsigned char TPos);
extern void Leding0(char* szValue, int Anz);						// String mit fuehrenden Nullen fuellen
extern void str2szText(struct MELDUNG *myMeldung, char *msgText);	//DM221229 Zeilenumbruch bei Leerzeichen(Austria pflicht)

//long atoibf(unsigned char* szText, const unsigned char nBase);
extern long atoibf(char* szText, int nBase);
extern int itoa(const unsigned long nWert, char* szText, const int nBase);
extern int FillStringWith(char* szText, const int nCount, const char cFill);
extern void fillblank(char *szText, int laenge);
extern void fb9(char *szText);													 // Mit Blanks auf 20 Zeichen fuellen
extern void fb20(char *szText);												 // Mit Blanks auf 20 Zeichen fuellen
extern void trimr(char *szText);												 // Leerzeichen am Ende entfernen
extern void triml(char *szText);												 // Leerzeichen am Anfang entfernen
extern void trim(char *szText);												 // Leerzeichen am Anfang und Ende entfernen

extern void SplittByte(char* sp, char b);							 // Ein Byte in zwei zerlegen	Bsp: 0x51 ==> 0x35 und 0x31
extern char BuildByte(char* sp);												 // Aus zwei Byte wieder eins machen
extern void Set_BCC(unsigned char bcc_Arr[], int len);  // Block Check Summe berechnen

extern int pos(char* szSource, char* SearchStr);				 // Gibt Position des Suchstrings zurueck -1 nicht gefunden
extern int strIn(char* szSource, char* SearchStr);      // 1 (true) wenn String gefunden
extern void strdel(char* szSource, int Start, int Anz); // Loescht ab Start Anz Zeichen

extern unsigned int b_daten_2(char *s);
extern unsigned int b_daten_4(char *s);

																								 // Zustaende fuer Stoerungs Relais setzen
extern void SetByte(unsigned char *cByte, unsigned char cBit, t_state state);
extern void Bit2Long(uint32_t *cByte, unsigned char cBitNr, t_state state);
extern void itoa_5(unsigned long iZahl, char *spZahl);
extern void itoa_3(unsigned int iZahl, char *spZahl);
extern void itoa_2(unsigned int iZahl, char *spZahl);

extern void setTestAlarm(int myLi);
extern void delTestAlarm(int myLi);

extern char szKeyString[];
extern void encryptVigenere(char* szCryptText, char* szInText, char* szKey);

extern void ReplaceUmlautCP1252(char* MsgText);//SH220113 hinzu  DM221010 In utils.c verschoben
extern void deviceId2Str();

extern void NextWord(char* szSource, char* nexWord, uint8_t delimeter);
extern void getUpper(char* myStr);

extern bool isDebugLevel(t_DebugLevel level);
extern void setDebugLevel(t_DebugLevel level);
extern void unsetDebugLevel(t_DebugLevel level);

#ifdef DEBUG_LEVEL_CHECK
extern void checkDebugLevel();
#endif

extern char *UTF8toLatin1(char *str);

//DM240703 Fuer internes Testen Bitte nicht entfernen
//Wenn diese Prozedur Aufrufe im Sourcode aktiv sein sollten koennen sie auskommentiert werden
extern void printDbg(char *VName, char *Value);
extern void printDbgFormat(const char *format, ...);
extern void printDbgInt(char *VName, int Value, int laenge);
extern void printDbgHex(char *VName, int Value);
extern void printDbgStrHex(char *VName, const uint8_t *Arr, uint16_t Len);									//DM260511 HEX String Ausgabe

extern void printDbgLevel(t_DebugLevel level, char *name, char *desc);
/**
 * \brief Debug-Ausgaben wie (s)printf etc. Neue Zeile am Ende wird nicht automatisch hinzugefuegt.
 *
 * \param level Welches Debug-Level?
 * \param format String-Formatierung
 *
 * \details
 * Kann wie sprintf genutzt werden. Z.B.
 * printDbgLevelFormat(DebugFrontendInfo, "Text mit String %s und Zahl %i und Zeichen %c", string, zahl, zeichen);
 * ergibt mit s := "Hier wurde ein String eingefuegt", zahl := 1234, zeichen := 'B'
 * "Text mit String Hier wurde ein String eingefuegt und Zahl 1234 und Zeichen B"
 */
extern void printDbgLevelFormat(t_DebugLevel level, const char *format, ...);
extern void printDbgLevelInt(t_DebugLevel level, char *name, int value, int laenge);
extern void printDbgLevelHex(t_DebugLevel level, char *name, int hex);

// Fuer alles was NICHT COM_DBG ist. Nicht mit COM_DBG verwenden, sonst Datenmuell in Debug-Ausgabe, da nicht nach Level gefiltert!
extern void printDbgCom(com_t com, char *name, char *desc);
extern void printDbgIntCom(com_t com, char *name, int value, int laenge);
extern void printDbgHexCom(com_t com, char *name, int hex);
extern void printDbgStrHexCom(com_t myCom, char *VName, const uint8_t *Arr, uint16_t Len);  //DM260511 HEX String Ausgabe

extern void DbgMeldung(char* Msg, char* Text);
extern void DbgMeldungInt(char* Msg, int Value, int laenge);

extern void delay_ms(unsigned int);//SH231214 aus display.c verschoben
extern void delay_us(unsigned int);//SH231214 aus display.c verschoben

extern double dabs(double d_signed);
extern double dmax(double d1, double d2);
extern void Trace2RX(uint8_t cRecBuffer[], uint8_t len);//cBuffer[CountBuffer] als TRACE2 ausgeben
extern void Trace2TX(unsigned char cSendBuffer[], unsigned char len);//Sendarray als TRACE2 ausgeben
unsigned char FlipByte(unsigned char zahl);//0x34->0x43

/**
 * \brief Meldernummer in Meldung einfuegen
 *
 * \param meldung Pointer zur Meldung
 * \param melder Meldernummer
 *
 * \details Fuegt melder so ein, dass der eingefuegte String aus genau drei Zeichen besteht.
 * Wenn melder 4- oder mehrstellig ist, werden nur die letzten drei Stellen genutzt. Wenn melder
 * 0-, 1-, oder 2-stellig ist, werden 3, 2 oder 1 "0" am Anfang angefuegt.
 */
extern void Melder2Meldung(MELDUNG_T *meldung, unsigned int melder);

extern bool is_device(Tdevice device);

/**
 * printf-artiger Wrapper fuer SysEvent2FlashFormat. Argumente werden uebergeben wie bei printf.
 * Der entstehende String, der SysEvent2Flash uebergeben wird, ist maximal 27 Zeichen lang.
 */
extern void SysEvent2FlashFormat(const char *fmt, ...);//formatiert -> Ereignisspeicher


// Kann ausserhalb vom Interrupt-Kontext fuer Debug-Nachrichten verwendet werden. Dann muss nicht jedesmal eine neue Variable angelegt werden
extern char dbg_msg[200];

////////////////////////////////////////////////////////////
/// Umwandlung ASCII -> Zahl //////////////////////////////
//////////////////////////////////////////////////////////
extern uint8_t hexchar2nibble(unsigned char c);		// 'e' -> 0x0E
extern uint8_t hexasc2byte(unsigned char *s);			// "1e" -> 0x1E
extern uint16_t hexasc2word(unsigned char *s);		// "120F" -> 0x120F

extern Tdevice get_display();
extern Tdevice get_keyboard();

////////////////////////////////////////////////////////////
/// Umwandlung Zahl -> ASCII //////////////////////////////
//////////////////////////////////////////////////////////
extern void byte2hexasc(uint8_t b, char *wort1);		 // Byte als Hex string

uint8_t ProzentVonWert(int16_t Min, int16_t Wert, int16_t Max);

////////////////////////////////////////////////////////////////
////// SysconPro-Konfiguration im Klartext abfragen ///////////
///////////////////////////////////////////////////////////////
/**
 * \brief Funktionspointer typedef fuer die Member von sysconpro_config.
 * Hat keinen Parameter und gibt bool zurueck.
 */
typedef bool (*is_config_checked)(void);
/**
 * \brief Struktur, in der Zugriffsfunktionen fuer SysconPro-Konfigurationen
 * gesammelt werden.
 * \details ACHTUNG: Unbedingt als Funktionsaufruf zugreifen, nicht Variablenzugriff.
 * Also z.B. sysconpro_config.BetriebsartMuenchenStadt() statt sysconpro_config.BetriebsartMuenchenStadt
 */
extern struct sysconpro_config {
	is_config_checked BetriebsartMuenchenStadt;
	is_config_checked SonderTextUEStoerungMuenchen;
	is_config_checked Melder0WirdMelder1;
	is_config_checked ESPAAufTextWarten;
	is_config_checked PunktStattTrennstrich;
	//is_config_checked TexteNurInZeile2; SH261029 raus
	is_config_checked MeldertypInText1;
	is_config_checked GruppeAlsBMZRingAnstattZone;
	is_config_checked StromMeldungenAnzeigen;
	is_config_checked AlarmierungSenden;
	is_config_checked AKabAlsTaster;
	is_config_checked DrahtbruchcheckAktiv;
	is_config_checked RuhetextAnzeigen;
	is_config_checked UhrzeitAnzeigen;
	is_config_checked CursorAnzeigen;
	is_config_checked SummerPermanentAus;
	is_config_checked SummerLeitungsstoerungRepeat;
	is_config_checked SummerAbZurBMZSenden;
	is_config_checked SummerStoerungPulsierend;
	is_config_checked SummerStoerungEin;
	is_config_checked SummerAbschaltungPulsierend;
	is_config_checked SummerAbschaltungEin;
	is_config_checked TechnischeAlarmeAlsAlarme;
	is_config_checked Bereichsanzeige;
	is_config_checked Text1ABUndSTWieAL;
	is_config_checked AlarmeAnzeigen;
	is_config_checked StoerungenAnzeigen;
	is_config_checked AbschaltungenAnzeigen;
	is_config_checked VoralarmeAnzeigen;
	is_config_checked SystemstoerungenAnzeigen;
	is_config_checked SystemabschaltungenAnzeigen;
	is_config_checked TechnischeAlarmeAnzeigen;
	is_config_checked RevisionsalarmeAnzeigen;
	is_config_checked LEDEbeneBlinktBeiStoerungUndAbschaltung;
	is_config_checked AutomatischerEbenenWechsel;
	is_config_checked TextformatStandard;
	is_config_checked Textformat2x20Zeichen;
	is_config_checked Textformat3ZeilenStandard;
	is_config_checked Textformat3x20Zeichen;
	is_config_checked BMZSchnittstelleTerminierungAktiv;
	is_config_checked BMZSchnittstelleAktiv;
	is_config_checked UGISBusAktiv;
	is_config_checked BluetoothAktiv;
	is_config_checked ExternesProtokollNein;
	is_config_checked ExternesProtokollESPA;
	is_config_checked ExternesProtokollSMS;
	is_config_checked ExternesProtokollWebAccessor;
	is_config_checked ExternesProtokollForwardBMZ;
	is_config_checked UGISSendenNurUeberKanal1;
	is_config_checked BMZSchnittstelleRS232;
	is_config_checked BMZSchnittstelleRS485HD;
	is_config_checked BMZSchnittstelleRS485VD;
	is_config_checked BMZSchnittstelleCAN;
	is_config_checked BMZZeitUebernehmen;
	is_config_checked NurDatenverkehrMitBMZAbhoeren;
	is_config_checked SITWAAkustikStumm;
	is_config_checked SITWABMZRueckstellen;
	is_config_checked AlsAlternativesGeraetAusgeben;
	is_config_checked AlternativesProtokoll;
	//is_config_checked AbschaltungSteuertAlarme;  SH261015 raus in letzten SysconPro entfallen
	//is_config_checked AbschaltungSteuertStoerungen; SH261015 raus in letzten SysconPro entfallen
	is_config_checked GeraeteStoermeldungen;
} sysconpro_config;
																																		
#endif /* SHARED_UTILS_H_ */
