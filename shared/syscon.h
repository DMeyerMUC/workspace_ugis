/*
 *  FILE        : syscon.h
 *	DATE        : 21.01.2020
 *	DESCRIPTION : syscon
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 2.0
 *	Author			: DM  Dieter Meyer
 *
 * DM210519  Struktur deviceConfig_d angepasst an section DeviceConfig
 * DM220427 Textformat fuer die Anzeige cTxtFormat wenn keine Benutzertexte ansonsten cFatTextFormat
 * DM230128 Zusaetzliche Programm Daten
 *
*/


#ifndef BOARD_SHARED_SYSCON_H_
#define BOARD_SHARED_SYSCON_H_

#include <stdint.h>
#include <stdbool.h>
#include "init.h"
#include "utils.h"
#include "flashprog.h"
#include "string.h"
#include "timeUTC.h"

extern char szBuild[17];

extern uint8_t DEVICE_ID[7];
extern char szDeviceId[16];									//DM230821	eindeutige Geräte Nummer aus Chip ds2411 48BIT sserial Number
//enum HARDWARE_REVISION HardwareRevision;
extern uint8_t NewTimeFromSyscon;//SH231214 Flag dass Zeit von Syscon gesetzt(Daitem auch an BMZ)

#define SYSTEMMELDUNG_MAX_TEXT_LEN 27

typedef enum
{
	actNothing		=		(uint8_t)	0,//Ruhe = Normalbetrieb
	actFlashTexte,
	actFlashFirmw
} cFlashAction_t;

extern cFlashAction_t flashAction;

typedef enum {mTST, mTRB255, mLTE, mLAN, mSER} TmConnection;

//-------------------------  Definitionen fuer Device Informationen
//extern struct DEVINFO
typedef struct 	{
	const unsigned char devProt[4];   // 0..3   Kennung Geraete Information
	const unsigned char devFab[5];  	// 4..8   ID Hersteller
	const unsigned char devBMZ[5]; 		// 9..13  ID Zentrale
//	const unsigned char devVer[1];  // 14..15 ID Interface Version
	const unsigned char devVer[1];   	// 14 		ID Interface Version
	const uint8_t LicenceBmzBit;      // 15 		Device Lizenz BIT fuer Anpassung
	const unsigned char devInfo[4];		// 16..19 Kennung Geraete Information
	const unsigned char devId[4];			// 20..23 ID Geraete Kennung FAT
	const uint8_t LicenceDeviceBit;		// 24	   	 Device Lizenz BIT fuer Geraet
	const unsigned char devRel[3];		// 25..27  Aktuelle Versionsnummer Betriebssystem
	const unsigned char devOpt[4];		// 28..31  Optionen zweistellig

																		// 32 Byte Build Informationen
	const unsigned char szDate[6];		// 32..37  Kennung Build
	const unsigned char devDate[11];	// 38..48  Build Datum
	const unsigned char SpaceA[1];		// 49      Sperator
	const unsigned char devTime[8];		// 50..57  Build Time
	const unsigned char SpaceB[6];	  // 58..63  Sperator

																		// 16 Byte Firmware Checksumme
	const unsigned char szLCS[3];		 	// 64..66  Beschriftung CS
	const unsigned char szVCS[5];		 	// 67..70  Wert Checksumme

	} deviceInfo_t ;

typedef struct {
		char sz_mobilefId[10];					// 00 .. 09		Hier muß mobileFxx stehen sonst ist es kein mobileF Definition xx Steht fuer die Versionsnummer
		uint8_t connectionType;					// 10					//enum {mTST, mTRB255, mLTE, mLAN, mSER} TmConnection;
		char sz_Server[81];							// 11 .. 91
		char sz_Project[81];						// 92 .. 172
		char sz_PrjUser[21];						// 173 .. 193
		char sz_PrjPw[21];							// 194 .. 204
		char sz_SM4ID[4];								// 204 .. 207
		char sz_Netz[21];								// 208 .. 228
		char sz_APN[101];								//
		char sz_DNS1[21];								//
		char sz_DNS2[21];								//
		char sz_User[41];								//
		char sz_Password[41];						//
		char sz_SIMPIN[10];							//
		uint8_t IpUseDhcp;    					//
		char sz_IpAdr[21];							//
		char sz_IpSubnetMask[21];				//
		char sz_IpGateWay[21];					//
		uint8_t IpOptionA;    					//
		uint8_t IpOptionB;    					//
		uint8_t dummy;    							// DM240507 dummy wegen nachfolgendem uint_16  uint_16 immer auf geradem byte
		uint16_t CSmobileF;							// DM240625 Variable umbenannt
} mobilef_t;

typedef struct {
	char sz_BlueName[21];
	char sz_BluePwd[21];
} blueUsr_t;											// 42 Byte

typedef struct {
	char sz_BlueDataId[10];					// 00 .. 09		Hier muß BlueUsr02 stehen sonst keine Bluetooth Benutzerdaten  Definition xx Steht fuer die Versionsnummer
	blueUsr_t blueArray[10];						// 10 * 42 Byte = 420 Bytes
} blueData_t;											//

#define UsrTxtVersion 0x41 		// DM230712 Version A  Kennung Meldertexte
/*
Bedeutung cFatTextFormat
	01H			2 Zeilen Standard		Melder 2-stellig		obsolete
	02H 		2 * 20 Zeichen
	03H 		3 Zeilen Standard		Melder 2-stellig		obsolete
	04H 		3 * 20 Zeichen
	05H			2 Zeilen Standard		Melder 3-stellig		replace 01
	06H 		3 Zeilen Standard		Melder 3-stellig		replace 03
*/
typedef struct {									// ACHTUNG short funktioniert hier nicht, da short immer auf geradem byte beginnt. Problem bei short ueber SysconPro Telegramm
		char 		sz_Identify[4];				// Hier muß TXT stehen
		uint8_t cFatTextFormat;				// Bedeutung siehe oben
		uint8_t msgCountLow;					// Lower Byte Anzahl der hinterlegten Texte
		uint8_t msgCountHigh;					// HigherByte Anzahl der hinterlegten Texte  wird benutzt für msgFatTxtCount
		char		dummy[9];
} fattext_t;


// Zugriff auf Section DeviceConfig in flashprog.c
typedef struct							// Definitionen in Flashprog.c
{
	char szDevDummyId[16];  	// 00 .. 15 Platzhalter wird durch szDeviceId ersetzt
	char szDeviceName[16];		// 16 .. 31 Geraete Name

												// 32 Byte
	char cDevIf;
	char cDevSys;
	char cBmzAdr;							// Geraete Adresse die an die BMZ weitergegeben wird
	char cBmzIfDef;						// BMZ Schnittstelle 01 => RS232; 02 => RS442 Halb; 03 => RS485 Voll Dublex
	uint8_t cBmzArg1;         // siehe flashprog.c
	uint8_t cBmzArg2; 				// siehe flashprog.c
	uint8_t cDevOptA; 	  		// siehe flashprog.c
	uint8_t cFbfPara1;  			// siehe flashprog.c
	uint8_t cOptIf1;  				// siehe flashprog.c
	uint8_t cOptIf2;  				// siehe flashprog.c
	uint8_t cSpecialOption;		// siehe flashprog.c
	uint8_t cLanguage; 				// siehe flashprog.c
	char szBmzDummy[4];	  		// Platzhalter
												// 48 Byte
	char cUGISAdr;							// Adresse im RED Bus
	char cUGISAnz;							// Anzahl Geraete im RED Bus
	char cRedDef1;						// UGISBus Definition 0 siehe oben
	uint8_t cViewRText; 		 	// System Definition siehe flashprog.c
	uint8_t cViewCursor;			// Cursor 0 --> Cursor, 1 --> Datum und Zeit
	uint8_t cRedBAdr;					// DM260619 Spezialfall Schraner REDB  Redbus Interface
	uint8_t cRedBAnz;					// Anzahl Geraete im RED Bus
	char szRedDummy[9];				// Platzhalter
//	char szRedDummy[11];			// Platzhalter
												// 64 Byte
	char cAppPlugPlay;
	char cAppMsg1;						// System Definition siehe oben
	char cAppMsg2;						// System Definition siehe oben
	char cAppSys1;						// System Definition siehe oben
	char cAppSys2;						// System Definition siehe oben
	char cAppSummer;					// Summer Definition siehe oben
	char cAppLED;							// LED Definition siehe oben
	char cAppPar1;						//
	char cAppExt1;						// siehe flashprog.c
	char cAppExt2;						//
	char cAppExt3;						//
	char cAppExt4;						//
	char szAppDummy[4];	  		// Platzhalter
												// 80 Byte
	char cTxtFormat;					// wird nicht mehr verrwendet ersetzt durch cFatTextFormat

	char szTxtOffset[6];			// Meldergruppen Offset
	char szTxtFormat[8];			// Formatierung fuer Gruppen und Melderanzeige
	char cRTxtFormatEnd;			  // Stringende szTxtFormat
												// 96 Byte
	char cExtDevice;					// Externes Geraet siehe oben
	char cExtVersion;					// Software Version fuer ext. Geraet
	char cExtPara1;					  // Parameter
	char szExtDummy[5]; 			// Platzhalter

	uint8_t cDeviceIn1;				// 104   Funktion Eingang 1  IN1		//DM251015
	uint8_t cDeviceIn2;				// 105   Funktion Eingang 2  IN2
	uint8_t cDeviceOut1;			// 106   Funktion Eingang 2  IN2
	uint8_t szDevDummy[5];    // 107 111 Platzhalter

														// 112 Byte
	char cntAL[2];						// Anzahl Alarmtexte
	char cntST[2];						// Anzahl Stoerungstexte
	char cntAB[2];						// Anzahl Abschltungstexte
	char cntSS[2];						// Anzahl System Stoerungstexte
	char cntSA[2];						// Anzahl System Abschaltungstexte
	//char szCntDummy[6];			// Platzhalter
	char szCntDummy[3];		    // 122 124 Platzhalter
	uint8_t CSExists;					// 125     0 ==> nach Low Level Flash
	uint16_t CSConfig;				// 126 127 DM240703 Checksumme der Konfiguration
} deviceConfig_t;


typedef struct {				// DM240703 HeaderTexte habe eigene Struktur
												// 128 Byte
	 uint8_t szRText1[20];
	 uint8_t szRText2[20];
	 uint8_t szRText3[20];
	 uint8_t szRText4[20];
	 uint8_t Rdummy[48];

} ruheTexte_t;

typedef struct {				// 128 Byte DM250410 Lizenz Schluessel
	uint8_t 	sz_LicenceId[12];			// 00  .. 11		Hier muß LicenceIdxx stehen sonst ist es kein Lizenz Schluessel xx Steht fuer die Versionsnummer
	uint8_t 	sz_Licence[87];				// 12  .. 98   87 Byte Lizenz String
	uint8_t 	sz_LicenceDevId[13];	// 99  .. 111  13 Byte Geraete ID im Lizenz Schluessel (mit 0)
	uint64_t 	LicenceKey;						// 112 .. 119 8  Byte Lizenzen im Lizenz Schluessel
	tmUnix_t 	LicenceExpire;	 		 	// 120 .. 123 4  Byte Ablaufdatum im Lizenz Schluessel
	uint8_t 	dummy;					 		 	// 124
	uint8_t 	CSExist;				  		// 125 		    Markierung Checksumme exist
	uint16_t 	CSConfig;				  		// 126 127    Checksumme Lizenz
} devLicence_t;

typedef struct {								// DM230128 Zusaetzliche Programm Daten
		char 			prgIdentify[9];		// 00 .. 08  9 Byte Hier muß PrgData:
		uint8_t 	prgFastStart;			// 09        1 Byte Schneller Start ohne Startmeldungen
		uint16_t  prgStartCount;		// 10 .. 11  2 Byte ACHTUNG ACHTUNG uint_16 muss auf geradem Byte beginnen
		char			szN10[4];					// 12 .. 15  4 Bytes Dummy
		uint8_t   prgUgisContent;   // 16        1 Byte 1 ==> FAT, 2 ==> FBF, 3 ==> FBT  //DM260407 Was ist alles im UGIS Bus
		char		szN11[110];					// 17 .. 127 110 Byte Dummy DM240508 ACHTUNG ACHTUNG darf nicht entfernt werden; Sonst Fehler beim kopieren aus Flash
} progData_t;

typedef struct {									// DM250825 System Meldungen Initialisierung
		char 			sysMsgIdentify[12];	// Hier muß sysMsgArr01 stehen
		uint8_t 	firstSysMsg;				// Zeiger auf erste System Meldung
		char		  szN11[115];					// DM240508 ACHTUNG ACHTUNG darf nicht entfernt werden; Sonst Fehler beim kopieren aus Flash
} sysMsgInfoRec_t;

typedef struct {									// DM250825 System Meldungen
	uint8_t	sysMsgExist;						// Record ist belegt
	char 		sysMsgTime[4];					// Unix TimeStamp
	char 		sysMsgText[27];					// Systemmeldung Meldung
} sysMsgRec;											// Systemmeldung

extern deviceInfo_t *deviceInfo;		// device Info Global verfuegbar machen
extern deviceConfig_t *deviceConfig;  	// device Configuration
extern ruheTexte_t 		*ruheTexte;  			// device Configuration
extern fattext_t 			*fatTextConfig;		// Konfiguration der Hinterlegten Texte
extern mobilef_t 			*mobilefConfig;		// WEB Accessor Definitionen
extern blueData_t 	  *blueDataRec;			// Bluetooth Login Berechtigungen
extern progData_t 		progData;					// Programm Interne Definitionen
extern sysMsgInfoRec_t	sysMsgInfoRec;			// Bereich fuer Systemstoerungen

extern uint8_t 				devTextFormat;		// DM230711 Textformat fuer die Anzeige cFatTextFormat
extern short msgFatTxtCount;						// Anzahl der hinterlegten Texte

extern const uint8_t szProject[64];     // Projekt Name
extern const uint8_t szFile[64];    		// Projekt Name Datei (Konfigurations Datei)
extern const uint8_t LzDef[256];				// Bosch LZ Definitionen

extern bool FlashWrite;
//extern bool STextRead;
extern uint16_t cnt;
extern uint8_t m_Timer_Syscon;
extern uint32_t FLASHWRITEADR;
//extern int32_t TEXTREADADR;


extern char szBMZTyp[];
extern char szAnpassung[21];
extern uint8_t fastStartActive;
extern uint8_t furtherConfigAction;
extern uint8_t bluetoothActive;
extern uint8_t devRelease;						// Release Nummer der Firmware aus devRel[3]

extern void verifyProgrammcode();	// DM250410 Programm Code auf Integritaet pruefen
extern void Cmd2Device(uint8_t mySubCmd);		// DM230831 Command to execute on the device
extern void RebootDevice(void);
/* Neustart mit vorheriger, einmaliger Ruecksetzung der erweiterten Einstellungen. */
extern void RebootDeviceWithExtendedReset(void);
extern void ProcessSyscon(void);
extern void ProcessBlue2Syscon(void);
extern void ProcessComSrvSyscon(void);
extern void InitSyscon(void);
extern void clearSyscon(uint8_t myidx);
extern void InitVersion(void);
extern void InitDevice(void);								// Geraet Initialisieren
extern void debugInterfaceInfo(void);
extern void getConfigDataToUGISBus(uint8_t devNumber, uint8_t subCmd, uint8_t idxBlk);
extern void writeConfigDataToROM(uint8_t subCmd, uint8_t idxBlk, uint8_t dataArr[], uint16_t dataLen);
extern void configDataToSyscon(uint8_t mySubCmd, uint8_t dataArr[], uint16_t dataLen);
extern void writeprogData(void);
void auswerten(void);
void DebugStart(uint8_t myIdx);
void DebugStop(uint8_t myIdx);
extern void SysEvent2Flash(char *eventMsg);//Ereignisspeicher im Flash 60Eintraege

extern uint64_t getLicenceBits(void);
extern uint8_t getLicenceBmzBit(void);

void SendData(com_t myCOM, uint8_t command, uint8_t dat[], uint8_t len);
extern void OnTimerSyscon(void);
uint8_t WriteText(uint8_t text[]);
uint8_t WriteFirmw(uint8_t text[]);


#endif /* BOARD_SHARED_SYSCON_H_ */
