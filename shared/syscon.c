/*
 *  FILE        : syscon.c
 *	DATE        : 21.01.2020
 *	DESCRIPTION : syscon
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 2.0
 *	Author			: DM  Dieter Meyer
 *
 SH200630 HD Umschalten Schnittstelle
 DM210408 Performance Probleme
 DM210426 Beim Programm Start wird die Debug Ausgabe aktiviert bis zum MainLOOP
 DM210518 Optimierung Datenverkehr bei Firmware Update und Text Programmierung
 DM210518 Man kann nicht ueber verschieden Grosse Bloecke loeschen
 DM210821 Flash Programmierung Ueberwachung durch Timer implementiert
 DM221116 2 ==> nur Ausgabe wenn Syscon Texte vorhanden
 DM221129 man kann nicht nach jedem Telegramm die Ausgabe neu setzen
 DM230102 geht hier nicht SH220105 dass Anzeige aus Display verschwindet
 DM230110  2 Sek nach letztem Syscon Telegramm  Display wieder auf Standard Ausgabe setzen
 DM230120 ESPA Fehlerbehandlung zugefuegt
 DM230425 Neue Definition  (IpUseDhcp == 1) ==> DHCP
 DM230925 Konfigurations Problem erkennen
 DM240704 LOW Level Flash mit Code ID  (Flash Daten bleiben erhalten)
 DM240803 Kennung richtig gesetzt
 MS241114 Betriebssystemversion 1 hoch wegen neuer Anzeige
 DM241210 Problem mit devNumber behoben
 DM250204 Optimiert und zusammengefasst
 DM250409 Programm Code auf Integritaet pruefen
 DM250423 an die Aktuelle Syscon Schnittstelle senden
 DM250729 Bluetooth nur mit LOGIN
 DM250901 Neu Debug Start  mit mehr Parametern
 DM260921 Debug Ausgabe fehlte für 5 und 6
*/

#include <r_sci_rx_if.h>
#include <r_flash_rx_if.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "init.h"

//device_hw
#include "hardware.h"
#include "display.h"
#include "long_reset.h"
#include "measurements/input_voltage.h"
#include "bluetooth.h"

#ifndef deviceFAT6
	#include "frontend.h"
	#include "anzeige.h"
#endif
//Interface
#include "BMZ_Interface.h"

//shared
#include "seriell.h"
#include "memory.h"
#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "strings.h"
#include "syscon.h"
#include "anzeige.h"
#include "meldungen.h"
#include "if_mobileF.h"
#include "if_espa.h"
#include "UGISbus.h"
#include "moduldata.h"
#include "checksum.h"
#include "fbf.h"

const char read_DevNr	  [4] 	= {0x02, 0x04, 0x40,'\0'}; 				// @ Ermitteln an welchem Gerät Syscon ist
const char read_DevInfo	[4] 	= {0x02, 0x04, 0x41,'\0'}; 				// A Geraete Informationen
const char read_Config  [4]   = {0x02, 0x04, 0x42,'\0'}; 				// B Geraete Konfiguration lesen
const char write_Config	[4] 	= {0x02, 0x84, 0x62,'\0'}; 				// b Geraete Konfiguration schreiben
const char read_RText   [4]   = {0x02, 0x04, 0x43,'\0'}; 				// C Geraete RuheText lesen
const char write_RText	[4] 	= {0x02, 0x84, 0x63,'\0'}; 				// c Geraete RuheText schreiben
const char read_LZ	    [4]   = {0x02, 0x04, 0x44,'\0'}; 				// D Geraete LZ Konfiguration lesen
const char write_LZ	    [4]   = {0x02, 0x84, 0x64,'\0'}; 				// d Geraete LZ Konfiguration schreiben
const char read_Texte   [4]   = {0x02, 0x04, 0x45,'\0'}; 				// E Texte auslesen
const char write_Texte  [4]   = {0x02, 0x04, 0x65,'\0'}; 				// e Texte schreiben
const char dbg_Start    [4] 	= {0x02, 0x05, 0x46,'\0'}; 				// F Debug Start
const char dbg_StartA   [4] 	= {0x02, 0x0C, 0x46,'\0'}; 				// F DM250901 Neu Debug Start  mit mehr Parametern
const char dbg_Stop   	[4] 	= {0x02, 0x04, 0x66,'\0'}; 				// f Debug Stop
const char Block_EmpfD	[4]		= {0x02, 0x83, 0x47,'\0'};    		// G Block mit Daten Laenge 0x83 ==> 128 Byte Daten
const char Block_EmpfE	[4]		=	{0x02, 0x05, 0x47,'\0'};				// G Anzahl leerer Datenbloecke (gefuellt mit 0xFF)
const char Block_EmpfF	[4]		=	{0x02, 0x03, 0x47,'\0'};				// G Endeblock ohne Daten laenge 03
const char read_Rtc 		[4]		= {0x02, 0x04, 0x48,'\0'};				// H RTC auslesen
const char write_Rtc		[4]		= {0x02, 0x0A, 0x68,'\0'};				// h RTC setzen
const char trc_Start    [4] 	= {0x02, 0x05, 0x49,'\0'}; 				// I BMZ Trace Start
const char trc_Stop   	[4] 	= {0x02, 0x04, 0x69,'\0'}; 				// i BMZ Trace Stop
const char cmd_Cancel   [4] 	= {0x02, 0x04, 0x4A,'\0'}; 				// J Kommunikation beenden und baudrate auf 19200 setzen
const char newBaudRate  [4] 	= {0x02, 0x05, 0x4B,'\0'}; 				// K Neue baudrate setzen 19200
const char execBlueLogin[4] 	= {0x02, 0x2C, 0x4C,'\0'}; 				// L Bluetooth Login ausfuehren
const char write_Firmw  [4] 	= {0x02, 0x04, 0x6C,'\0'}; 				// l Update Firmware schreiben
const char read_Bereich [4]   = {0x02, 0x04, 0x4D,'\0'}; 				// M Anzeigebereiche lesen
const char write_Bereich[4]   = {0x02, 0x84, 0x6D,'\0'}; 				// m Anzeigebereiche schreiben
const char read_Mobilef [4]   = {0x02, 0x04, 0x4E,'\0'}; 				// N WebAccessor Definitionen lesen
const char write_Mobilef[4]   = {0x02, 0x84, 0x6E,'\0'}; 				// n WebAccessor Definitionen schreiben
const char read_Espa    [4]   = {0x02, 0x04, 0x4F,'\0'}; 				// O Espa Definitionen lesen
const char write_Espa   [4]   = {0x02, 0x84, 0x6F,'\0'}; 				// o Espa Definitionen schreiben
const char read_Msg     [4]   = {0x02, 0x04, 0x50,'\0'}; 				// P Meldungen auslesen
const char read_SysEvent[4]   = {0x02, 0x04, 0x70,'\0'}; 				// p System Ereignisse auslesen
const char cmd_ClearMsg [4]   = {0x02, 0x04, 0x51,'\0'};        // Q Alle Meldungen löschen
const char read_PrjInfo [4]   = {0x02, 0x04, 0x52,'\0'}; 				// R Projekt Info lesen lesen
const char write_PrjInfo[4] 	= {0x02, 0x84, 0x72,'\0'}; 				// r Projekt Info schreiben
const char CMDDeviceCmd [4]   = {0x02, 0x05, 0x53,'\0'}; 				// S Kommando an Geraet senden
const char cmd_Reboot   [4]   = {0x02, 0x04, 0x73,'\0'};        // s Reboot Device
const char espaMonStart [4]   = {0x02, 0x03, 0x54,'\0'}; 				// T Start ESPA auf COM1 fuer Test Monitoring
const char espaMonStopp [4]   = {0x02, 0x03, 0x74,'\0'}; 				// t Stopp ESPA auf COM1 fuer Test Monitoring
const char read_BlueUsr [4]   = {0x02, 0x04, 0x55,'\0'}; 				// U Lesen Bluetooth Benutzer
const char write_BlueUsr[4]   = {0x02, 0x84, 0x75,'\0'}; 				// u Schreiben Bluetooth Benutzer
const char write_Vect 	[4]		= {0x02, 0x83, 0x76,'\0'};    		// v FIXEDVECT Tabelle Laenge 0x83 ==> 128 Byte Daten Ende FLASH Programmierung
const char cFlashOK 				  = 						 0x58;   					  // X Flash Block OK
const char read_Licence [4]   = {0x02, 0x04, 0x59,'\0'}; 				// Y Lesen Lizenz Schluessel
const char write_Licence[4]   = {0x02, 0x84, 0x79,'\0'}; 				// y Schreiben Lizenz Schluessel

const uint8_t SubCmdDispContrast = 0x61;      // $61 a DM230831 Display Kontrast auf Standard setzen

// x Flash Result 0 ==> Fehler 1 ==> OK
//const char CMDAbbruch		[6] 	= {0x02, 0x03, 0x55, 0x03, 0x55,'\0'}; 	// U  Kommunikation beenden und baudrate auf 19200 setzen


//const char NBaudRate	[7] 	= {0x02, 0x04, 0x4F, 0x00, 0x03, 0x4F,'\0'}; 		// O Baudrate ändern 3. Byte variabler Parameter
//const char TXT6_Prog	[6] 	= {0x02, 0x03, 0x62, 0x03, 0x62,'\0'}; 					// b FAT6 Texte Programmieren
//const char Text_Ausl	[6] 	= {0x02, 0x03, 0x4c, 0x03, 0x4c,'\0'}; 					// L 76
//const char Read_Espa	[6]		= {};
//const char Write_Espa	[6]		= {};

char szAnpassung[21] = "????_????_????______";
char szBuild[17]     = "01.01.1990 00:00\0";
char szBMZTyp[21]    = "Undefinierte BMZ    ";
//uint8_t DEVICE_ID[7] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
uint8_t DEVICE_ID[7] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
char szDeviceId[16] = "";  //DM230830 Nach Merge war hier wieder der alte Wert szDEVICE_ID drin
uint8_t fastStartActive = false;
uint8_t NewTimeFromSyscon=false;//SH231214 Flag dass Zeit von Syscon gesetzt(Daitem auch an BMZ)

uint8_t m_TimerFlashProg = 0;    										//DM210821  Timer Ueberwachung Flash Programmierung
cFlashAction_t flashAction = actNothing;

//DM241206
//#define  ComTimeoutZeit 100   	// max 10 Sekunde fuer ein Telegramm  100 * 100ms
#define  ComTimeoutZeit 10   	// max 1 Sekunde fuer ein Telegramm  10 * 100ms
#define  NoSysconTimeout 255  // Schnittstelle ist nicht aktiv

struct {
	sci_hdl_t ComHandle;
	com_t 	ComNr;
	uint8_t timeoutCnt;
	uint8_t st_start,st_cs,st_dal,st_dal_sp,st_dal_z,st_ti,st_ende;
	char st_text[255];
	char sz_BlText[40];
	uint8_t BlAktiv;
	uint8_t BlPos;
} SysconDataArr[3];				//  0 ==> COM1 (SysconPro)  1 ==> COM 3 (Bluetooth)   2 ==> COM 7 (ComServer) //DM260210

bool FlashWrite=false;
bool STextRead=false;
uint16_t cnt;
uint8_t m_Timer_Syscon = 0;
uint8_t m_Timer_ClearDisplay = 0;

int32_t TEXTREADADR;

uint32_t startAdr;
uint16_t dataBlockCount = 0;			//DM231211 int8_t ==> Ueberlauf bei vielen ESPA Daten
bool   dataBlockMulti = false;

deviceConfig_t *deviceConfig    = (deviceConfig_t*)__sectop("CDeviceConfig_1");
ruheTexte_t 	 *ruheTexte		= (ruheTexte_t *) (START_selfRText);
deviceInfo_t 	 *deviceInfo   	= (deviceInfo_t*)__sectop("CDeviceInfo_1");
fattext_t 		 *fatTextConfig = (fattext_t *) (START_FATTEXT);
mobilef_t 		 *mobilefConfig = (mobilef_t *) (START_selfMobilef);
devLicence_t	 *devLicence	= (devLicence_t *) (START_selfLicence);
blueData_t 		 *blueDataRec   = (blueData_t *) (START_selfBlueData);  // Bluetooth Login Berechtigungen
sysMsgRec      *sysMsgArr       = (sysMsgRec*)(START_selfSysEvents + 128);

//progData_t 		 *progData 			= (progData_t *) (START_selfProgData);
progData_t 		 progData;			//DM230128  Liegt im RAM wird aber im ROM an dieser Adresse gespeicher  START_selfProgData
															//DM230830  progData Problem war als Point definiert
sysMsgInfoRec_t 		sysMsgInfoRec;		//DM250825  fuer Systemmeldungen


uint8_t 				devTextFormat = 1;		// DM220427 Textformat fuer die Anzeige cTxtFormat wenn keine Benutzertexte ansonsten cFatTextFormat
short	msgFatTxtCount = 0;					// Anzahl der hinterlegten Texte

uint8_t furtherConfigAction = 0;  // Weitere Action nach Konfig Daten ueber UGISBUS
uint8_t bluetoothActive =  false;
uint8_t devRelease = 0;

static uint8_t dbgStartStep = 0;
static uint8_t sysconDbgDelayCount = 0;


com_t selfCOM;			//DM250423 gueltig fuer ganze Datei gerade aktuelle SysconPro Schnittstelle

/*
Geraete Bezeichnung:

Doku siehe FAT6-Firmwareversionen.pdf vom

BOSC_EAPS_FAT6_01cxx_190822.cde

1.  bis 4. 	Stelle BMZ Hersteller lt. Tabelle
6.  bis 9. 	Stelle BMZ Protokoll lt. Tabelle z.B. EAPS
11. bis 14. Stelle Baugruppe FAT / SM4 usw.
16. bis 17. Stelle Betriebssystem 00 bis 99 (Versionsnummer 00..99 von 00 aufsteigend
18. 				Stelle Protokollversion a..z von a aufsteigend
19. bis 20. Stelle Zusatzoptionen, Sonderversionen xx aufsteigend
22. bis 27. Stelle Erstelldatum 190822

*/

#pragma section DeviceInfo
																	// 16 Byte Protokoll Informationen
// Die nachfolgenden Werte sind im Interface Teil definiert
//const unsigned char devProt[4] ="PRO ";	    // 0..3   Kennung Geraete Information
//const unsigned char devFab[5]  ="BOSC ";		// 4..8   ID Hersteller
//const unsigned char devBMZ[5]  ="EAPS ";		// 9..13  ID Zentrale
//const unsigned char devFab[5]  ="ESSE ";		// 4..8   ID Hersteller
//const unsigned char devBMZ[5]  ="IQ80 ";		// 9..13  ID Zentrale
//const unsigned char devVer[1]  ="b";			  // 14     ID Interface Version
//const uint8_t LicenceBmzBit = 2;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung Bsp.: 9 => 0x100
//Ende der Werte im Interface Teil
																	// 16 Byte Geraete Informationen
const unsigned char devInfo[4] ="DEV ";		// 16..19 Kennung Geraete Information
#ifdef deviceFAT6
	const unsigned char devId[4] ="FAT6";				// 20..24 ID Geraete Kennung FAT
	const uint8_t LicenceDeviceBit = 65;			  // Lizenz BIT fuer FAT
//#elif defined(UNIT_Smartryx)
#elif defined(deviceSIT_WA)										//SH230720
	const unsigned char devId[4] ="YXSB";	 			// ID Geraete Kennung smartryx
	const uint8_t LicenceDeviceBit = 43;			  // Lizenz BIT fuer WEB-Accessor
#elif defined(deviceSIT_FT)
	const unsigned char devId[4] ="SISB";			 	// ID Geraete Kennung SIT#elif defined(deviceSIT_FT)
	const uint8_t LicenceDeviceBit = 44;			  // Lizenz BIT fuer SIT
#elif defined(deviceFAT_FT)
	const unsigned char devId[4] ="FAT_";			  // ID Geraete Kennung FAT_FT und Kombi FAT/FBF-FT SH230505
	const uint8_t LicenceDeviceBit = 46;			  // Lizenz BIT fuer FAT/FBF-FT
#elif defined(deviceBWBT_FT)									//FBT an BWA vor FBT an BWA
	const unsigned char devId[4] ="BWBT";     // ID Geraete Kennung FBT fuer BWA SH260609
	const uint8_t LicenceDeviceBit = 39;			// Lizenz BIT fuer FBT an BWA: 39
#elif defined(deviceFBT_FT)
	const unsigned char devId[4] ="FBT_";
	const uint8_t LicenceDeviceBit = 41;
#elif defined(deviceFBF_FT)
	const unsigned char devId[4] ="FBF_";			  // ID Geraete Kennung FBF-D
	const uint8_t LicenceDeviceBit = 45;			  // Lizenz BIT fuer FBF-D
#elif defined(deviceFBF_C)
	const unsigned char devId[4] ="FBFC";			  // ID Geraete Kennung FBF-C
	const uint8_t LicenceDeviceBit = 42;			  // Lizenz BIT fuer FBF-C
#elif defined(deviceFBA_FT)
	const unsigned char devId[4] ="FBA_";       // ID Geraete Kennung FBA_FT
	const uint8_t LicenceDeviceBit = 65;			  // NOCH UNBESETZT // Lizenz BIT fuer FBA
/*
#elif defined(UBoutAsOutput) SH250129 raus -> Sonderoption "SR"
	const unsigned char devId[5] ="SMSR ";			    // ID Geraete Kennung SM4 nicht redundant UBout als Relais fuer CZ und Webacc SH240611
*/
#elif defined(deviceNETA)//SH261022 Netaccessor auf SM4-Basis
	const unsigned char devId[4] ="NETA";		    // ID Geraete Kennung SM4
	const uint8_t LicenceDeviceBit = 37;			  // Lizenz BIT fuer SM4
#elif defined(deviceESPA)//SH260521 ESPA nun als separates Modul
	const unsigned char devId[4] ="ESPA";		    // ID Geraete Kennung SM4
	const uint8_t LicenceDeviceBit = 40;			  // Lizenz BIT fuer ESPA-SM4
#elif defined(UBoutAsOutput)
	const unsigned char devId[4] ="SMSR";		    // ID Geraete Kennung SM4 nicht redundant UBout als Relais fuer CZ
	const uint8_t LicenceDeviceBit = 38;			  // Lizenz BIT fuer SM4-RM
#elif defined(deviceSM4)
	const unsigned char devId[4] ="SM4_";		    // ID Geraete Kennung SM4
	const uint8_t LicenceDeviceBit = 47;			  // Lizenz BIT fuer SM4
#elif defined(deviceSM4_1a)
	const unsigned char devId[4] ="SM4_";		    // ID Geraete Kennung SM4
	const uint8_t LicenceDeviceBit = 47;			  // Lizenz BIT fuer SM4-RM
#else
	const unsigned char devId[4] ="UNBE ";		  // ID Geraete Kennung Unbekannt
	const uint8_t LicenceDeviceBit = 65;			  // Lizenz BIT 65 gibt es nicht
#endif

#ifdef ProgSize256																// 25..27  Aktuelle Versionsnummer Betriebssystem 256 KByte Programmspeicher
//  ACHTUNG Version 6 aktivieren fuer Lizenzen und Bluetooth support
#if BS_Version == 5
	const unsigned char devRel[3]  ="05 ";			    // 25..27  DM240704 LOW Level Flash mit Code ID  (Flash Daten bleiben erhalten)	***********************
#elif BS_Version == 6
	const unsigned char devRel[3]  ="06 ";			    // 25..27  DM250527 Mit Version 6 wird Lizensierung und Bluetooth unterstuetzt	**********************
#else
	#error "ACHTUNG: Unbestimmte BS-Version"
#endif
//	const unsigned char devRel[3]  ="03 ";			  // 25..27  Aktuelle Versionsnummer Betriebssystem 256 KByte Programmspeicher
#else
	const unsigned char devRel[3]  ="02 ";			// 25..27  Aktuelle Versionsnummer Betriebssystem 192 KByte Programmspeicher
#endif

//#ifdef UBoutAsOutput
//	const unsigned char devOpt[4]  ="SR ";			// 28..31  Optionen zweistellig SH250129 nicht mehr extra Geraet SMSR
//#else
const unsigned char devOpt[4]  ="00 ";			// 28..31  Optionen zweistellig
//const unsigned char devOpt[4]  ="01 ";			// VdS: immer als FATFBFDE an SiemFC20 melden###
//#endif
																	// 32 Byte Build Informationen
const unsigned char szDate[6]  ="Build "; 	// 32..37  Kennung Build
const unsigned char devDate[11] =__DATE__;	// 38..48  Build Datum
//const unsigned char devDate[11] ="Jun 18 2026";	// 38..48  Build Datum manimulieren
const unsigned char SpaceA[1]   =" ";		 		// 49      Sperator
const unsigned char devTime[8]  =__TIME__;  // 50..57  Build Time
//const unsigned char devTime[8]  ="10:02:00";  // 50..57  Build Time  zurückgepfuscht: 18.8.25 10:02
const unsigned char SpaceB[6]   = {0,0,0,0,0,0};	// 58..63  Sperator

																	// 16 Byte Firmware Checksumme
const unsigned char szLCS[3]  ="CS=";		 	  // 64..66 cra Beschriftung CS
const unsigned char szVCS[5]  ="4711";		 	// 67..70  Wert Checksumme
const unsigned char SpaceC[8]   = {0,0,0,0,0,0,0,0};	// 71..79  Sperator

#pragma section

const unsigned char szLblID[4]   =" ID=";		 	  	// 80..83   DM240729  Label fuer device ID

const unsigned char szLSyscon[4]   ="VER=";		 	  // 80..83   DM240229 Mindest Version von SysconPro
const unsigned char szVSyscon[20]  ="1.1.2.60";	  // 84..95   DM240729 wegen Label fuer devicew ID (szLblID)
//const unsigned char szVSyscon[12]  ="1.1.1.56";	// 84..95   DM240704 Wegen LOW Level Programmierung
//const unsigned char szVSyscon[12]  ="1.0.9.48";	// 84..95   DM240229 wegen 192 und 256 KByte Programmcode




/*
 * const unsigned char devFab[2] ="B";				// ID Hersteller
const unsigned char devBMZ[5] ="EAPS";		// ID Zentrale
const unsigned char devVer[1] ="a";				// ID Interface Version

#ifdef FAT
	const unsigned char devId[2]="A";			    // ID Geraete Kennung FAT
#elif FBF			// muß nach hier, da SM3 auch gesetzt ist bei FBF
	const unsigned char devId[2]="F";			    // ID Geraete Kennung FBF
#elif SM3
	const unsigned char devId[2]="B";			    // ID Geraete Kennung SM3
#elif UNIT_Smartryx
	const unsigned char devId[2]="X";			    // ID Geraete Kennung smartryx
#elif SIT
	const unsigned char devId[2]="C";			    // ID Geraete Kennung SIT
#elif FBF_B
	const unsigned char devId[2]="E";			    // ID Geraete Kennung FBF-B
#else
	const unsigned char devId[2]="?";			    // ID Geraete Kennung Unbekannt
#endif

const unsigned char devRel[3]  ="00";		 	  // Aktuelle Versionsnummer Betriebssystem
const unsigned char devOpt[3]  ="xx";		 	  // Optionen zweistellig
const unsigned char szDate[6] ="Build ";
const unsigned char devDate[11]=__DATE__;		// Build Datum
const unsigned char Space[1]  =" ";		 	    // Sperator
const unsigned char devTime[10] =__TIME__;		// Build Time
 *
 *
 */

//Prototypen
extern void InitBMZInfo(void);
extern void InitBMZ(void);
//extern void ProcessBMZ(void);
//extern com_t COM_BMZ;

uint64_t getLicenceBits(void) {
	if (strncmp("LicenceId", (char*)devLicence->sz_LicenceId, 9))
		return 0;
	else
		return devLicence->LicenceKey;
}

uint8_t getLicenceBmzBit(void) {
	return deviceInfo->LicenceBmzBit;
}


void verifyProgrammcode()	{	//DM250410 Programm Code auf Integritaet pruefen
	uint16_t myCsA = 0;
	uint16_t myCsB = 0;
	uint32_t PrgStart = 0xFFF00000;		// Start Adresse 00F0 0000   ==> beim Lesen FFF0 0000
	struct MELDUNG MsgStoer;
	myCsA = GetIBM_CRC16((uint8_t *) PrgStart, 0,  0x3FF40);

	printDbgLevelHex(DebugAlways, "DBG7462 InitMemCheck myCsA CRC16  ",myCsA);
	myCsB = atoibf((char*)deviceInfo->szVCS, 16);
//	myCsB++;
	printDbgLevelHex(DebugAlways, "DBG7462 InitMemCheck myCsB CRC16  ",myCsB);
	if (myCsA != myCsB) {
		printDbgLevel(DebugAlways, "§ ERR9500 ERROR Firmware korrupt  ","************");
		//Störung Programm-Speicher: checksummer der FW-Datei war falsch (nicht SysconPro genutzt sondern Renesas Flashtool?)
		InitMsg(&MsgStoer);
		strcpy(MsgStoer.szGruppe,(char *)s_gruppe_stoerung_flash);
		strcpy(MsgStoer.szMelder, (char *)s_melder_000);
		MsgStoer.cModus = SET_FATSTOERUNG;
		strcpy(MsgStoer.szText1,get_s_stoerung(LEN_21, enFATSTOERUNG));
		strcpy(MsgStoer.szText2, (char *)s_prog_speicher[currentLanguage]);//"Programm-Speicher"
		fb20(MsgStoer.szText2);
		MsgAdd(MsgStoer, sSrcSelf);

		SysEvent2Flash("ERR9500 Firmware korrupt");
	}
}


int sysDbgNr = 0;
uint32_t FLASHWRITEADR;

void writeprogData(void) {
	uint8_t hbuf[255];
	startAdr = START_selfProgData;
	memcpy(&hbuf[0], &progData, 128);	//DM260407
	flash128Byte(startAdr, hbuf);   // Flash ohne Rueckmeldung an SysconPro
}

void InitSysMsgArr(void) {
	uint8_t hbuf[255];
	char *sysIdentify = "sysMsgArr01";												 // DM250826
	memcpy(&sysMsgInfoRec, (void *)START_selfSysEvents, 128);  //DM250825 System Meldungs Parameter aus dem Datenflash
//	printDbgLevel(DebugAlways, "DBG4206 InitSysMsgArr  *******************************   ", sysMsgInfoRec.sysMsgIdentify);
	if(!strncmp(sysMsgInfoRec.sysMsgIdentify, sysIdentify, 11)) {
//		printDbg("DBG4207 InitSysMsgArr schon initialisiert","");
		return;
	}
	startAdr = START_selfSysEvents;
	memcpy(&sysMsgInfoRec.sysMsgIdentify[0], &sysIdentify[0], 12);
	sysMsgInfoRec.firstSysMsg = 0;
	memset(&hbuf[0], 0xFF, 128);
	memcpy(&hbuf[0], &sysMsgInfoRec, 13);
//	printDbgHex("DBG4800 InitSysMsgArr A Flash Adr ", startAdr);
	flash128Byte(startAdr, hbuf);   // Flash Systemmeldungen Konfigurationsbereich

	memset(&hbuf[0], 0xFF, 128);
	int i;
	for(i = 1; 15; i++) {
//		printDbgHex("DBG4800 InitSysMsgArr B Flash Adr ", startAdr + i*128);
		flash128Byte(startAdr + i*128, hbuf);   // Flash Systemmeldungen Datenbereich mit FF fuellen
	}
}

void writeConfigCS(deviceConfig_t myDeviceConfig) {   // Bei Erstinstallation CS erzeugen
	uint8_t hbuf[255];
	startAdr = START_selfConfig;
	memcpy(&hbuf[0], &myDeviceConfig, sizeof(deviceConfig_t));
	printDbgLevelHex(DebugAlways, "DBG6009 writeConfigCS CS ", myDeviceConfig.CSConfig);
	flash128Byte(startAdr, hbuf);   // Flash ohne Rueckmeldung an SysconPro
}

void activateFastStart() {
	progData.prgFastStart = true;									// Beim naechsten Start keine Startmeldungen im Display ausgeben
//	printDbgLevel(DebugAlways, "DBG4206 prgIdentify   **********  ",progData.prgIdentify);
	writeprogData();																// Zaehler im FLASH speichern
}

static void RebootDeviceInternal(bool resetExtendedSettings) {
	if (resetExtendedSettings)
		ResetExtendedSettings();
#ifndef deviceFAT6
	if (FbfIsUgisMaster())
		ProcessMemLiveState();
#endif
	activateFastStart();
	//CommTxString(COM7, "\tRebootDevice");//
  printDbgLevel(DebugAlways, "DBG9902 Reboot Device","prgFastStart");
	SYSTEM.PRCR.WORD = 0xA503u;			// Protection off
	SYSTEM.SWRR = 0xA501; 					// Reset Board
	SYSTEM.PRCR.WORD = 0xA500u; 		// Protection on
}

void RebootDevice(void) {
	RebootDeviceInternal(false);
}

void RebootDeviceWithExtendedReset(void) {
	RebootDeviceInternal(true);
}

void Cmd2Device(uint8_t mySubCmd) {			// DM230831 Command to execute on the device
  if (mySubCmd == SubCmdDispContrast) {
    SetContrastDefault();
  	//printDbgCom(COM7, "DBG9905 Command to Device  SET Display Kontrast ", "Standard");
    printDbgLevel(DebugInternalInfo, "DBG9905 Command to Device SET Display Kontrast ", "Standard");
  } else {
  	//printDbgHexCom(COM7, "DBG9904 Unknown Command to Device ", mySubCmd);
    printDbgLevelHex(DebugError, "DBG9904 Unknown Command to Device ", mySubCmd);
  }
}

void clearSysconData(uint8_t myIdx) {
	SysconDataArr[myIdx].timeoutCnt = NoSysconTimeout;
	memset(SysconDataArr[myIdx].st_text,0,sizeof(SysconDataArr[myIdx].st_text));
	SysconDataArr[myIdx].st_ti=0;
	SysconDataArr[myIdx].st_cs=0;
	SysconDataArr[myIdx].st_dal=0;
	SysconDataArr[myIdx].st_ende=0;
	SysconDataArr[myIdx].st_dal_z=0;
	SysconDataArr[myIdx].st_start=0;
	memset(SysconDataArr[myIdx].sz_BlText,0,sizeof(SysconDataArr[myIdx].sz_BlText));
	SysconDataArr[myIdx].BlPos=0;
	SysconDataArr[myIdx].BlAktiv=0;
}

void clearSyscon(uint8_t myidx) {
	//uint8_t err=0;
	//Debugausgaben Display loeschen siehe OnTimerClearDbgDisplay()
	//CommTxString(COM7, "\tClearSyscon");//
	if (m_TimerFlashProg) {
		KillTimer(&m_TimerFlashProg);
	}
	dataBlockCount = 0;
	STextRead = false;
	Debug.level = NoDebug;
//	traceActive = false;
	traceLevel = 0x00;
	if (flashAction != actNothing) {
		//printDbgHexCom(COM7, "§ DBG5405 clearSyscon  flashAction ", flashAction);
		flashAction = actNothing;
		FlashWrite = false;
		R_FLASH_Close();//err = R_FLASH_Close();
		//if (err != 0)		printDbgHexCom(COM7, "§ ERR5406 clearSyscon  Error R_FLASH_Close ", err);
	}
	// TODO +++DispClrScr();//SH240105
	switch_ebene(lvl_unknown);
	if (myidx != 1) {							//DM251216 Nur bei Bluetooth nicht zuruecksetzen
		SetBaudRate(SysconDataArr[myidx].ComNr, br19200);
	}
	clearSysconData(myidx);

  switch_ebene(lvl_unknown);;
	dataBlockCount = 0;
  //printDbg("DBG2001 ClearSyscon()","");//
}
																				//DM210821 Flash Programmierung Ueberwachung durch Timer implementiert
void onFlashTimer(void) {
	//printDbgCom(COM7, "§ DBG5404 onFlashTimer ","Timeout");
	clearSyscon(0);
}

void InitTexte(void) {
	devTextFormat = 1;		//DM230815 Wenn keine Texte hinterlegt sind Standard Formatierung
	if(!strncmp("TXT", fatTextConfig->sz_Identify,3)) {
		devTextFormat = fatTextConfig->cFatTextFormat;
		printDbgLevelHex(DebugAlways, "DBG4429 fatTextConfig->cFatTextFormat ",devTextFormat);
	} else {
		printDbgLevel(DebugAlways, "DBG4430 Es sind keine Texte hinterlegt ","****");
	}
}

uint8_t WriteText(uint8_t text[ROM_PROGRAM_SIZE])
{
	uint8_t err=0;
	if(false == FlashWrite)												// Write vorbereiten
	{
		FlashWrite = true;
		R_BSP_InterruptsDisable();
		err=R_FLASH_Open();

#ifdef ProgSize256
															// Speicher_ROM_25	6.xlsx fuer 256 KByte Programm Speicher
															// DM210518  Man kann nicht ueber verschieden Grosse Bloecke loeschen
		err=R_FLASH_Erase(START_FlashText,8);			// DM240216  Block45 - Block38 Blockgroesse 32kB
		//printDbgHexCom(COM7, "DBG4504 WriteText R_FLASH_Erase FLASH_CF_BLOCK_45 0x00F40000 err", err);
		err=R_FLASH_Erase(START_FlashText,14);		// DM210518  Block37 - Block24 Blockgroesse 16kB
		//printDbgHexCom(COM7, "DBG4506 WriteText R_FLASH_Erase FLASH_CF_BLOCK_37 0x00F80000 err", err);
		R_BSP_InterruptsEnable();
		FLASHWRITEADR=START_FlashText;						// DM210518 Anfang Text Block 45
#else
															// Speicher_ROM_192.xlsx fuer 192 KByte Programm Speicher
															// DM210518  Man kann nicht ueber verschieden Grosse Bloecke loeschen
		err=R_FLASH_Erase(START_FlashText,10);		// DM210518  Block47 - Block38 Blockgroesse 32kB
		//printDbgHexCom(COM7, "DBG4504 WriteText R_FLASH_Erase FLASH_CF_BLOCK_47 0x00F30000 err", err);
		err=R_FLASH_Erase(FLASH_CF_BLOCK_37,18);		// DM210518  Block37 - Block20 Blockgroesse 16kB
		//printDbgHexCom(COM7, "DBG4506 WriteText R_FLASH_Erase FLASH_CF_BLOCK_37 0x00F80000 err", err);
		R_BSP_InterruptsEnable();
		FLASHWRITEADR=START_FlashText;						// DM210518 Anfang Text Block 47
#endif

		return(err);
	}
	else																					// hier FLASH WRITE
	{
		if(text == NULL)														// Ende kein Text
		{
			FlashWrite = false;
			err = R_FLASH_Close();										// später ???? sinvoll ????
			flashAction = actNothing;
//			printDbgHexCom(COM7, "§ DBG4507 WriteText R_FLASH_Close err ",err);		//DBGFLASH
			InitMemCheck(); 													// Neue Checksumme fuer Flash Speicher Pruefung berechnen
			clearSyscon(0);
			InitTexte();      												// DM230712 Damit devTextFormat neu gesetzt wird
			//CommTxChar(COM7, err+0x30);
		}
		else
		{
			R_BSP_InterruptsDisable();
			if(FLASHWRITEADR < END_FlashText)	{					// Ende Block 14	ende Text
				err = R_FLASH_Write((uint32_t) &text[0], FLASHWRITEADR, ROM_PROGRAM_SIZE);
				/*if (err != 0) {
					printDbgHexCom(COM7, "§ DBG4508 WriteText Error R_FLASH_Write err ",err);
					printDbgHexCom(COM7, "§ DBG4509 WriteText Error R_FLASH_Write Adr ",FLASHWRITEADR);
				}*/
			}
			else {
				err=0x34;
				//printDbgHexCom(COM7, "§ DBG4510 WriteText Error Out of Range err ",err);
			}
			FLASHWRITEADR=FLASHWRITEADR+ROM_PROGRAM_SIZE;
			R_BSP_InterruptsEnable();
		}
		return(err);
	}
}

uint8_t WriteVect(uint8_t text[ROM_PROGRAM_SIZE]) {
	uint8_t err=0;
	uint32_t flashAdr;
	flashAdr = 	FLASH_CF_BLOCK_1 + 0xF80;	  	// 0x00FFEF80
	R_BSP_InterruptsDisable();
	err=R_FLASH_Write((uint32_t) &text[0], flashAdr, ROM_PROGRAM_SIZE);
	//if (err != 0) 	printDbgHexCom(COM7, "§ DBG4510 Error WriteVect R_FLASH_Write err ",err);
	R_BSP_InterruptsEnable();
	return(err);
}

uint8_t WriteFirmw(uint8_t text[ROM_PROGRAM_SIZE])
{
	uint8_t err=0;

	if(false == FlashWrite)												// Write vorbereiten
	{
		FlashWrite = true;

		err=R_FLASH_Open();
		R_BSP_InterruptsDisable();

#ifdef ProgSize256
		err=R_FLASH_Erase(WRITE_FirmwareCpy,16);	  // Temporaerer Zwischenspeicher FLASH_CF_BLOCK_19 löschen insgesamt 16 Bloecke a 16 KByte *******
		//printDbgHexCom(COM7, "DBG4511 WriteFirmw R_FLASH_Erase FLASH_CF_BLOCK_23 0x00FB8000 err", err);
#else
		err=R_FLASH_Erase(WRITE_FirmwareCpy,12);	  // Temporaerer Zwischenspeicher FLASH_CF_BLOCK_19 löschen insgesamt 12 Bloecke a 16 KByte *******
		//printDbgHexCom(COM7, "DBG4511 WriteFirmw R_FLASH_Erase FLASH_CF_BLOCK_19 0x00FC8000 err", err);
#endif

		err=R_FLASH_Erase(FLASH_CF_BLOCK_1,1);		  // löschen Block1 FIXEDVECT Tabelle
		//printDbgHexCom(COM7, "DBG4512 WriteFirmw R_FLASH_Erase FLASH_CF_BLOCK_1  0x00FFE000 err", err);
		R_BSP_InterruptsEnable();
		FLASHWRITEADR=WRITE_FirmwareCpy;				    // DM201029 Anfang Firmware Copy Block19 WRITE_FirmwareCpy
		return(err);
	}
	else																					// hier FLASH WRITE
	{
		if(text == NULL)														// Ende kein Text
		{
			FlashWrite = false;
			err = R_FLASH_Close();										// Firmware ist jetzt im Zwischenspeicher
			//printDbgHexCom(COM7, "§ DBG4513 WriteFirmw R_FLASH_Close err ",err);
//			printDbgIntCom(COM7,"Ende ",FLASHWRITEADR,8);
			//CommTxChar(COM7, err+0x30);
		}
		else
		{

 			R_BSP_InterruptsDisable();
			if(FLASHWRITEADR < 0xFFFF8000)	{					// DM201029 Ende Block 8	ende Firmware Speicher
				err=R_FLASH_Write((uint32_t) &text[0], FLASHWRITEADR, ROM_PROGRAM_SIZE);
				/*if (err != 0) {
					printDbgHexCom(COM7, "§ DBG4514 WriteFirmw Error R_FLASH_Write err ",err);
					printDbgHexCom(COM7, "§ DBG4515 WriteFirmw Error R_FLASH_Write Adr ",FLASHWRITEADR);
				}*/
			}
			else
				err=0x34;
			FLASHWRITEADR=FLASHWRITEADR+ROM_PROGRAM_SIZE;
			R_BSP_InterruptsEnable();
		}
		return(err);
	}
}

void addToDispArr(char* line1, char* line2) {
	struct MELDUNG UgisMsg;
	InitMsg(&UgisMsg);
	sysDbgNr++;
	UgisMsg.cModus = SET_FATSTOERUNG;					// ##DM080717
//	UgisMsg.cModus = SET_ALARM;					// ##DM080717
	strncpy(UgisMsg.szGruppe, "00000SYSCON", 11);
//	strncpy(UgisMsg.szMelder, "000", 3);
  itoa_3(sysDbgNr,UgisMsg.szMelder);         // aktueller Melder
	strncpy(UgisMsg.szText1, line1, 20);
	strncpy(UgisMsg.szText2, line2, 20);
	UgisMsg.msgSource = cMyAdr;
	MsgAdd(UgisMsg, sSrcDevice);
	SetByte(&RelErrStatus, RelErrUGISB, ON);	// Error BIT fuer UGISBus Stoerung setzen
}

void printLineSeperator() {
	printDbgLevel(DebugAlways,                          "------------------------------------------","");
}


void printEspaDbg() {
	ESPA = (struct s_ESPA*)(START_ESPA);

	if (EspaInterface == t_IfNo)    {  // ESPA Interface nicht vorhanden
		return;
	}
	printLineSeperator();
	if (EspaInterface == t_IfConfError) {  // ESPA Interface vorhanden, aber Fehler in der Konfiguration
		printLineSeperator();
		printDbgLevel(DebugAlways,             "ACHTUNG                ", "Fehler in der ESPA Konfiguration");
		return;
	}

	printLineSeperator();
	printDbgLevel(DebugAlways,     "ESPA Version           ", ESPA_VERSION);
//	printDbgInt("ESPA ePort y****  ",ESPA->ePort,2);
	if (ESPA->ePort == 0) {
	 	 printDbgLevel(DebugAlways,  "ESPA Port              ", "COM0");
	} else if (ESPA->ePort == 1) {
		 printDbgLevel(DebugAlways,  "ESPA Port              ", "COM7");
	} else {
		 printDbgLevel(DebugAlways,  "ESPA Port              ", "FEHLER Bitte Pruefen");
	}
	printDbgLevelInt(DebugAlways,  "Regeln                 ", ESPA->RegelAnz, 6);
	printDbgLevelInt(DebugAlways,  "Gruppen                ", ESPA->GruppenAnz, 6);
	printDbgLevelInt(DebugAlways,  "Pager                  ", ESPA->PagerAnz, 6);

}

void printMobilefDbg() {
	if (mobileFInterface == t_IfNo) {  // Wenn nicht aktiv dann nichts machen
		return;
	}
	uint16_t myCs = 0;

	printLineSeperator();
	printDbgLevel(DebugAlways,         "mobileF                ","    Aktiv    ");
	printDbgLevel(DebugAlways,         "mobileF Version        ", MOBILEF_VERSION);
	printDbgLevel(DebugAlways,         "mobilefId              ", mobilefConfig->sz_mobilefId);   //DM230412

	myCs = GetIBM_CRC16((uint8_t *) &mobilefConfig->sz_mobilefId[0], 0,  sizeof(mobilef_t) - 2);

	if (myCs != mobilefConfig->CSmobileF) {
		printDbgLevel(   DebugAlways,      "ERR9060 ACHTUNG  ACHTUNG  ACHTUNG Checksummenfehler in der mobileF Konfiguration", "");
		printDbgLevelHex(DebugAlways,      "mobileF Soll CRC       ", mobilefConfig->CSmobileF);
		printDbgLevelHex(DebugAlways,      "mobileF Ist  CRC       ", myCs);
	}

	if (mobileFInterface == t_IfConfError) {  // mobileF Interface vorhanden, aber Fehler in der Konfiguration
		printDbgLevel(DebugAlways,       "ACHTUNG                ", "Fehler in der mobileF Konfiguration");
		printDbgLevel(DebugAlways,       "mobileF                ", "Keine Ausgabe");
		return;
	}
	printDbgLevelHex(DebugAlways,      "mobileF OptionA        ", mobilefConfig->IpOptionA);
	printDbgLevelHex(DebugAlways,      "mobileF OptionB        ", mobilefConfig->IpOptionB);
	printDbgLevelHex(DebugAlways,      "mobileF Checksum       ", mobilefConfig->CSmobileF);

	if (mobilefConfig->IpOptionA & 0x01)
		printDbgLevel(DebugAlways,       "mobileF Protokoll      ","HTTPS");

	printDbgLevel(DebugAlways,         "  Projekt              ",mobilefConfig->sz_Project);
	printDbgLevel(DebugAlways,         "  Benutzer             ",mobilefConfig->sz_PrjUser);
	printDbgLevel(DebugAlways,         "  Passwort             ",mobilefConfig->sz_PrjPw);
	printDbgLevel(DebugAlways,         "  Server               ",mobilefConfig->sz_Server);
	printDbgLevel(DebugAlways,         "  SM4ID                ",mobilefConfig->sz_SM4ID);

	switch(mobilefConfig->connectionType)
	{
		case mTST :
			printDbgLevel(DebugAlways,     "mobileF                ","ACHTUNG Test Modus");
			printDbgLevel(DebugAlways,     "mobileF                ","ACHTUNG Kein Ausgabemodul definiert");
			break;
		case mTRB255 :
			// DM240507 implementation Teltonika TRB255
			printDbgLevel(DebugAlways,     "mobileF                ","Teltonika TRB255 Treiber aktiv");
			break;
		case mLTE :
			printDbgLevel(DebugAlways,     "mobileF                ","LTE Treiber aktiv");
//			printDbg("  Netz       ",mobilefConfig->sz_Netz);
			printDbgLevel(DebugAlways,     "  APN                  ",mobilefConfig->sz_APN);
			printDbgLevel(DebugAlways,     "  User                 ",mobilefConfig->sz_User);
			printDbgLevel(DebugAlways,     "  Password             ",mobilefConfig->sz_Password);
			printDbgLevel(DebugAlways,     "  SIM PIN              ",mobilefConfig->sz_SIMPIN);
			break;
		case mLAN :
			// TODO: Ausgaben wie fuer LTE
			printDbgLevel(DebugAlways,     "mobileF                ","LAN Treiber aktiv");
			if (mobilefConfig->IpUseDhcp == 1) {									//DM230425 Neue Definition  (IpUseDhcp == 1) ==> DHCP
				printDbgLevel(DebugAlways,   "mobileF                ","DHCP        aktiv");
			} else if (mobilefConfig->IpUseDhcp == 0) {										//DM230411  Erweiterte DEBUG Ausgabe
				printDbgLevel(DebugAlways,   "mobileF                ","Manuelle Adresse ");
				printDbgLevel(DebugAlways,   "  Adresse              ",mobilefConfig->sz_IpAdr);
				printDbgLevel(DebugAlways,   "  Subnetzmaske         ",mobilefConfig->sz_IpSubnetMask);
				printDbgLevel(DebugAlways,   "  Gateway              ",mobilefConfig->sz_IpGateWay);
				printDbgLevel(DebugAlways,   "  DNS1                 ",mobilefConfig->sz_DNS1);
				printDbgLevel(DebugAlways,   "  DNS2                 ",mobilefConfig->sz_DNS2);
			} else {
				printDbgLevelHex(DebugAlways, "ERR9680 Error ungültiger Parameter  mobilefConfig->IpUseDhcp",mobilefConfig->IpUseDhcp);
			}
			break;
		case mSER :
			printDbgLevel(DebugAlways,     "mobileF                ","serieller Treiber aktiv");
			break;
    default:
			printDbgLevel(DebugAlways,     "mobileF                ","nicht definiert  ");
	}
}

void debugInterfaceInfo(void) {
	if (true == optBmzActive) {
			printLineSeperator();
  		printDbgLevel(DebugAlways,               "DBG4000 BMZ-Interface  ","aktiv");
  		switch (deviceConfig->cBmzIfDef) {
  			case 1 : printDbgLevel(DebugAlways,    "Schnittstelle          ","RS232"); break;
  			case 2 : printDbgLevel(DebugAlways,    "Schnittstelle          ","RS485 Halb Duplex"); break;
  			case 3 : printDbgLevel(DebugAlways,    "Schnittstelle          ","RS422 VOLL Duplex"); break;
  			case 4 : printDbgLevel(DebugAlways,    "Schnittstelle          ","CAN Bus"); break;
  			default: printDbgLevelInt(DebugAlways, "ACHTUNG ERR9040 ungueltige Schnittstelle  ",deviceConfig->cBmzIfDef,3);
  		}
  		if (deviceConfig->cBmzArg2 & 0x01) {
  			printDbgLevel(DebugAlways,             "BMZ Schnittstelle      ","Terminierung 120 Ohm");
  		} else {
  			printDbgLevel(DebugAlways,             "BMZ Schnittstelle      ", "Keine Terminierung");
  		}
			printDbgLevelHex(DebugAlways,            "BMZ Adresse            ", deviceConfig->cBmzAdr);
			printDbgLevelHex(DebugAlways,            "cBmzArg1               ", deviceConfig->cBmzArg1);
			printDbgLevelHex(DebugAlways,            "cBmzArg2               ", deviceConfig->cBmzArg2);
	} else {
    	printDbgLevel(DebugAlways,               "DBG4010 BMZ-Interface  ","inaktiv");
	}
	printLineSeperator();
	if (strncmp((const char *)deviceInfo->devBMZ, "REDB", 4) == 0) {
		printDbg(                                   "DBG4660 Sonderversion REDB ","Standalone Geraet");
		printDbgHex(                                "DBG4661 cRedBAdr      ",deviceConfig->cRedBAdr);
		printDbgHex(                                "DBG4662 cRedBAnz      ",deviceConfig->cRedBAnz);
		printDbgLevelInt(DebugAlways,               "DBG4022 cUGISAdr      ", deviceConfig->cUGISAdr,2);//
		printDbgLevelInt(DebugAlways,               "DBG4023 cUGISAnz      ", deviceConfig->cUGISAnz,2);//
	} else {
		if (true == optUGISBusActive) {
			printDbgLevel(DebugAlways,                "DBG4020 UGIS BUS       ","aktiv");
		} else {
			printDbgLevel(DebugAlways,                "DBG4021 UGIS BUS       ","inaktiv");
		}
		printDbgLevelInt(DebugAlways,               "DBG4022 Adresse        ", deviceConfig->cUGISAdr,2);
		printDbgLevelInt(DebugAlways,               "DBG4023 Anzahl         ", deviceConfig->cUGISAnz,2);
		if (cSingleUGISBusA == true)
			 printDbgLevel(DebugAlways,               "DBG4024 UGIS Single Bus Schnittstelle ", "** COM4 **");
		if (sysconpro_config.UGISBusAktiv() && (deviceConfig->cUGISAnz < 2)) {//SH260407 bereinigt
			printDbgLevel(DebugAlways,                "ERR4412 Anzahl der Geräte muß größer 1 sein  ", "");
		}
	}
}

void debugErrorMsg(void) {   //DM231005 Ausgabe von detaillierten Fehlermeldungen beim DEBUG Start
	printLineSeperator();
	TIFStatus IFStatus = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);
	if (IFStatus) {
		printDbgLevelHex(DebugAlways, "ERR7602 Schnittstellenfehler IFStatus ",IFStatus);
		if (IFStatus & ERR_BMZ) 			printDbgLevel(DebugAlways, "STOERUNG       ","BMZ Schnittstelle       ");
		if (IFStatus & ERR_UGIS)				printDbgLevel(DebugAlways, "STOERUNG       ","UGISBus Beide Kanäle     ");
		if (IFStatus & ERR_ADR_FAIL)	printDbgLevel(DebugAlways, "STOERUNG       ","UGISBus Adresse unbekannt");
		if (IFStatus & ERR_ADR_DBL)		printDbgLevel(DebugAlways, "STOERUNG       ","UGISBus Adresse doppelt  ");
		if (IFStatus & ERR_BMZext)		printDbgLevel(DebugAlways, "STOERUNG       ","ERR_BMZext  ");
		if (IFStatus & ERR_CS_Config)	printDbgLevel(DebugAlways, "STOERUNG       ","CS Fehler in der Konfiguration  ");
		if (IFStatus & ERR_LIZENZ) 		printDbgLevel(DebugAlways, "ACHTUNG FEHLER!        ","BERECHTIGUNGEN NICHT OKAY. GERÄT NICHT BETRIEBSBEREIT ");
	}
	if (BmzIfStatus > 0) {
		printDbgLevelHex(DebugAlways, "ERR7604 BMZ Schnittstellenfehler BmzIfStatus ", BmzIfStatus);
	}

	if (RelErrStatus) {
//		printDbgLevelHex(DebugAlways, "ERR7602 debugErrorMsg RelErrStatus ",RelErrStatus);
	}

	if (RelErrStatus & RelErrESPA)
		printDbgLevel(DebugError, "STOERUNG       ","ESPA Schnittstelle      ");

	if (RelErrStatus & RelErrUGISA)
	{
		printLineSeperator();
		printDbgLevel(DebugError, "STOERUNG       ","UGISBUS Schnittstelle  A ");
		Debug_ErrMsg(RelErrUGISA);
	}

	if (RelErrStatus & RelErrUGISB)
	{
		printLineSeperator();
		printDbgLevel(DebugError, "STOERUNG       ","UGISBUS Schnittstelle  B ");
		Debug_ErrMsg(RelErrUGISB);
	}

	if (RelErrStatus & RelErrBMZext)
	{
		printLineSeperator();
		printDbgLevel(DebugError, "STOERUNG       ","Sammelstoerung von      ");
		Debug_ErrMsg(DEV_Error);
	}

	if (RelErrStatus & RelErrMobF)
		printDbgLevel(DebugError, "STOERUNG       ","mobileF Schnittstelle   ");
}

void DebugLicence(void) {
	static char s_time[21] = {0};

	if (strncmp("LicenceId", (char*)devLicence->sz_LicenceId, 9)) {					// 0 wenn die STrings gleich sind
		printDbgLevel(DebugAlways,                       "Keine Lizenz Informationen vorhanden","");
		return;
	}

	printLineSeperator();
	printDbg("LicenceDevId  ", (char*)devLicence->sz_LicenceDevId);
	uint64_t x = devLicence->LicenceKey;				// Ausgabe der gesetzten Lizenz BITs
//	printDbgFormat("DBG8009 devLicence->LicenceKey %llu \n", (unsigned long long)x);

	char szFormat[5] = "%02d ";					// 4 Byte Integer
	char szVal[20];
	char szString[255] = "";

	for (int k = 0; k < 64; k++) {
       // Prüfe, ob das Bit an Position k gesetzt ist
  	if ((x >> (63 - k)) & 1) {
//  		printDbgInt("DBG6667 isSet Licence BIT ",63 - k ,2);
      sprintf(szVal, szFormat, 63 - k);			// DM230423 sprintf fuer die Umwandlung benutzen
      strcat(szString, szVal);
    }
  }
 	printDbg("Licence BITs  ", szString);

//	printDbgFormat("DBG8009 Uhrzeit %lu \n", devLicence->LicenceExpire);
	GetStrFromUxTime(&devLicence->LicenceExpire, s_time);
	printDbgFormat("Ablaufdatum   >%s< \n", s_time);
//	printDbgFormat("Checksumme    >%lu< \n", devLicence->CSConfig);
	printDbgInt("BMZ    Lizenz BIT ", (int)deviceInfo->LicenceBmzBit,2);
	printDbgInt("Device Lizenz BIT ", (int)deviceInfo->LicenceDeviceBit,2);
}

void DebugBlueUser(void) {																						//DM250526
	//printDbgHex("Bluetooth Bluetooth ist****** ", bluetoothActive);
	if (bluetoothActive == true) {
		printLineSeperator();
		printDbg("Bluetooth Bluetooth ist", "aktiviert");
		if (!strncmp("BlueUsr", (char*)blueDataRec->sz_BlueDataId, 6)) {
			printDbg("Bluetooth  *****  ", (char*)blueDataRec->sz_BlueDataId);
			for (int k = 0; k < 10; k++) {
				printDbgFormat("User >%s<    >%s< \n", (char*)blueDataRec->blueArray[k].sz_BlueName, (char*)blueDataRec->blueArray[k].sz_BluePwd);
//				printDbgFormat("User %d  >%s<    >%s< \n", k+1, (char*)blueDataRec->blueArray[k].sz_BlueName, (char*)blueDataRec->blueArray[k].sz_BluePwd);
			}
			return;
		} else {
			printDbgLevel(DebugAlways,                       "ACHTUNG","Keine Bluetooth Benutzer definiert");
		}
	}
	printDbg("Bluetooth Bluetooth ist", "inaktiv");
}

void DebugParameter(void) {																						//DM260303
	printLineSeperator();
	printDbgLevelHex(DebugAlways,                       "Debug-Level            ",Debug.level);
	if (Debug.level & DebugMsg)
		printDbgLevel(DebugAlways,                        "DebugMsg               ","Aktiv");
	if (Debug.level & DebugMsg2Mem)
		printDbgLevel(DebugAlways,                        "DebugMsg2Mem           ","Aktiv");
	if (Debug.level & DebugMsg2UGIS)
		printDbgLevel(DebugAlways,                        "DebugMsg2UGIS          ","Aktiv");
	if (Debug.level & DebugUGIS)
		printDbgLevel(DebugAlways,                        "DebugUGIS              ","Aktiv");
	if (Debug.level & DebugBmzIf)
		printDbgLevel(DebugAlways,                        "DebugBmzIf             ","Aktiv");
	if (Debug.level & DebugFtIf)
		printDbgLevel(DebugAlways,                        "DebugFtIf              ","Aktiv");
	if (Debug.level & DebugExternIf)
		printDbgLevel(DebugAlways,                        "DebugExternIf          ","Aktiv");

	if (Debug.level & DebugBmzIfWarning)			printDbgLevel(DebugAlways,                        "DebugBmzIfWarning      ","Aktiv");
	if (Debug.level & DebugBmzIfInfo)					printDbgLevel(DebugAlways,                        "DebugBmzIfInfo         ","Aktiv");
	if (Debug.level & DebugBmzIfDebug)				printDbgLevel(DebugAlways,                        "DebugBmzIfDebug        ","Aktiv");

	if (Debug.level & DebugExternIfWarning)		printDbgLevel(DebugAlways,                      	"DebugExternIfWarning   ","Aktiv");
	if (Debug.level & DebugExternIfInfo)			printDbgLevel(DebugAlways,                    		"DebugExternIfInfo      ","Aktiv");
	if (Debug.level & DebugExternIfDebug)			printDbgLevel(DebugAlways,                      	"DebugExternIfDebug     ","Aktiv");

	if (Debug.level & DebugUGISWarning)				printDbgLevel(DebugAlways,                      	"DebugUGISWarning       ","Aktiv");
	if (Debug.level & DebugUGISInfo)					printDbgLevel(DebugAlways,                      	"DebugUGISInfo          ","Aktiv");
	if (Debug.level & DebugUGISDebug)					printDbgLevel(DebugAlways,                      	"DebugUGISDebug      		","Aktiv");

	if (Debug.level & DebugSensorWarning)			printDbgLevel(DebugAlways,                      	"DebugSensorWarning     ","Aktiv");
	if (Debug.level & DebugSensorInfo)				printDbgLevel(DebugAlways,                      	"DebugSensorInfo        ","Aktiv");
	if (Debug.level & DebugSensorDebug)				printDbgLevel(DebugAlways,                      	"DebugSensorDebug       ","Aktiv");

	if (Debug.level & DebugInternalWarning)		printDbgLevel(DebugAlways,                      	"DebugInternalWarning   ","Aktiv");
	if (Debug.level & DebugInternalInfo)			printDbgLevel(DebugAlways,                      	"DebugInternalInfo      ","Aktiv");
	if (Debug.level & DebugInternalDebug)			printDbgLevel(DebugAlways,                      	"DebugInternalDebug     ","Aktiv");

	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)//SH250917 oder ganz am Ende wenn aktiv?
		printDbgLevel(DebugAlways,                        "Wartungsmodus          ","Aktiv");
	else
		printDbgLevel(DebugAlways,                        "Wartungsmodus          ","Inaktiv");

	printDbgLevelHex(DebugAlways,                       "prgStartCount          ",progData.prgStartCount);
	printDbgLevelHex(DebugAlways,                       "UgisDeviceContent      ",UgisDeviceContent);

//  printDbg("DeviceName  ", deviceConfig->szDevAlias);
	printDbgLevel(DebugAlways,                          "Seriennummer           ", szDeviceId);
#ifndef deviceFAT6  //DM230830  Variables are unknown in FAT6
	switch (HardwareRevision) {
		case V1C:
			printDbgLevel(DebugAlways,                          "Hardware-Revision      ", "V1C");
			break;
		case V2A:
			printDbgLevel(DebugAlways,                          "Hardware-Revision      ", "V2A");
			break;
		default:  // REV_UNKNOWN
			printDbgLevel(DebugAlways,                          "Hardware-Revision      ", "unbekannt");
			break;
	}
#endif
}

void DebugFirmwareInfo(void) {																						//DM260303
	printDbgLevel(DebugAlways,                          "Anpassung              ", szAnpassung);
	printDbgLevel(DebugAlways,                          "Build                  ", szBuild);
	printDbgLevel(DebugAlways,                          "SysconPro              ", (char*)szVSyscon);
	if (deviceInfo->szVCS[4] != 0) {
		printDbgLevel(DebugAlways,                        "CS  ACHTUNG            ", "*** UNGUELTIG ***");
	} else
		printDbgLevel(DebugAlways,                        "CS                     ", (char*)deviceInfo->szVCS);
	printDbgLevel(DebugAlways,                          "BMZ                    ", szBMZTyp);
	printDbgLevel(DebugAlways,                          "Projekt                ", (char*)szProject);
	printDbgLevel(DebugAlways,                          "Dateiname Projekt      ", (char*)szFile);
//	printDbgHex("DBG7462 SOLL CS  ",checksumvgl);
	/* SH260420 obsolete da nun separates FBT -> FAT immer ohne FBF
	if (!(myDevice == devFBT_FT || myDevice == devFBF_FT || myDevice == devFBF_C)) {
		printDbgLevel(DebugAlways,                        "DBG8502 FBF            ","Ohne FBF");
	} */
	printDbgLevel(DebugAlways, 											    "DBG4411 Gerätesprache  ", (char *)s_language[currentLanguage]);
}

void DebugDeviceConfig(void) {																						//DM260303
	char szTmp[20];
	printLineSeperator();
	printDbgLevelHex(DebugAlways,                       "Konfig Checksumme      ", deviceConfig->CSConfig);

	switch(PlugPlayActiv) {
		case 0 : 	printDbgLevel(DebugAlways,              "MSG Texte              ", "Syscon Texte");					break; // Wert 2 wird umgesetzt auf Wert 0
		case 1 : 	printDbgLevel(DebugAlways,              "MSG Texte              ", "Plug and Play");				break;
		case 2 : 	printDbgLevel(DebugAlways,              "MSG Texte              ", "Syscon Texte");					break;
		case 3 : 	printDbgLevel(DebugAlways,              "MSG Texte              ", "Syscon sonst Plug and Play");		break;
		default:  printDbgLevelHex(DebugAlways,           "MSG Texte  Unbekannter Wert PlugPlayActiv ",PlugPlayActiv);	break;
	}

	printDbgLevelInt(DebugAlways,                       "DBG4030 Offset         ", iMsgOffset, 5);
//	printDbg("DBG4031 Format ",deviceConfig->szTxtFormat);

	printDbgLevelHex(DebugAlways,                       "Textformat             ", deviceConfig->cTxtFormat);

	if(!strncmp("TXT", fatTextConfig->sz_Identify,3)) {

		msgFatTxtCount = (fatTextConfig->msgCountHigh * 256) + fatTextConfig->msgCountLow;						// Anzahl der hinterlegten Texte
		printDbgLevel(DebugAlways,                        "DBG8504 TexteVorhanden ","JA");
		printDbgLevelInt(DebugAlways,                     "DBG8505 Text Anzahl    ",msgFatTxtCount,5);
		switch(devTextFormat) {
			case 0 : 	printDbgLevel(DebugAlways,            "Text Format            ", "Keine Texte hinterlegt");		break;
			case 1 : 	printDbgLevel(DebugAlways,            "Text Format            ", "2 Zeilen Standard");		break;    // Obsolete Melder 2 stellig
			case 2 : 	printDbgLevel(DebugAlways,            "Text Format            ", "2*20 Zeichen");					break;
			case 3 : 	printDbgLevel(DebugAlways,            "Text Format            ", "3 Zeilen Standard");		break;	// Obsolete Melder 2 stellig
			case 4 : 	printDbgLevel(DebugAlways,            "Text Format            ", "3*20 Zeichen");					break;
			case 5 : 	printDbgLevel(DebugAlways,            "Text Format            ", "2 Zeilen Standard Md3");	break;	//DM260921 Debug Ausgabe fehlte für 5 und 6
			case 6 : 	printDbgLevel(DebugAlways,            "Text Format            ", "3 Zeilen Standard Md3");	break;
			default:  printDbgLevel(DebugAlways,            "Text Format            ", "2 Zeilen Standard X");	break;
		}
	} else {
		printDbgLevel(DebugAlways,                        "DBG8506 TexteVorhanden ", "NEIN");
	}

	debugInterfaceInfo();

	printLineSeperator();
	printDbgLevelHex(DebugAlways,                       "cExtDevice             ", deviceConfig->cExtDevice);
	switch (deviceConfig->cExtDevice) {
		case 1 :  	printDbgLevel(DebugAlways,            "Externes Interface     ", "ESPA"); 				break;
		case 2 :  	printDbgLevel(DebugAlways,            "Externes Interface     ", "SMS"); 					break;
		case 4 :  	printDbgLevel(DebugAlways,            "Externes Interface     ", "mobileF"); 			break;
		case 8 :  	printDbgLevel(DebugAlways,            "Externes Interface     ", "Net Accessor"); break;
	}
	if ((deviceConfig->cExtDevice == 4) && (mobileFInterface != t_IfRunning)) {
		strcpy(szTmp, szInterfaceStatus[mobileFInterface]);
		printDbgLevel(DebugAlways,            "Interface Problem      ", szTmp);
	}
}

void DebugDeviceInfo(void) {																						//DM260303
	printLineSeperator();
	switch (devOperatingMode) {
		case opStandAlone :
			printDbgLevel(DebugAlways,                      "Device Mode            ", "Standalone"); 	break;
		case opOnlySlave :
			printDbgLevel(DebugAlways,                      "Device Mode            ", "Only Slave"); 	break;
		case opSlave :
			printDbgLevel(DebugAlways,                      "Device Mode            ", "Slave"); 				break;
		case opMaster :
			printDbgLevel(DebugAlways,                      "Device Mode            ", "Master"); 			break;
	default :
		printDbgLevel(DebugAlways,                        "Device Mode            ", "**** UNBEKANNT ****"); 			break;
	}
#ifndef deviceFAT6
	if (ft.devices_seconds_up[devSM4] < 300)
		printDbgLevelInt(DebugAlways,                     "Uptime [s]             ", ft.devices_seconds_up[devSM4], 3);
	else if (ft.devices_seconds_up[devSM4] < 600 * 60)
		printDbgLevelInt(DebugAlways,                     "Uptime [min]           ", ft.devices_seconds_up[devSM4] / 60, 3);
	else
		printDbgLevelInt(DebugAlways,                     "Uptime [h]             ", ft.devices_seconds_up[devSM4] / 60 / 60, 5);
	printLineSeperator();
	printFrontendInfo();
#endif
}

void DebugMsgConfig(void) {																						//DM260303
	printLineSeperator();

	printDbgLevelHex(DebugAlways,                       "cAppMsg1               ", deviceConfig->cAppMsg1);
	printDbgLevelHex(DebugAlways,                       "cAppMsg2               ", deviceConfig->cAppMsg2);
	printDbgLevelHex(DebugAlways,                       "cAppSys1               ", deviceConfig->cAppSys1);
	printDbgLevelHex(DebugAlways,                       "cAppSys2               ", deviceConfig->cAppSys2);

	printDbgLevelHex(DebugAlways,												"cAppSummer             ", deviceConfig->cAppSummer);

	printDbgLevelHex(DebugAlways,                       "cAppLED                ", deviceConfig->cAppLED);
	if (deviceConfig->cAppLED & 0x01)
		printDbgLevel(DebugAlways,                        "cAppLED                ", "LED Ebene blinkt bei ST und AB");
	if (deviceConfig->cAppLED & 0x02)
		printDbgLevel(DebugAlways,                        "cAppLED                ", "Aut. Ebenenwechsel");

	printDbgLevelHex(DebugAlways,                       "cViewCursor            ", deviceConfig->cViewCursor);
	if (deviceConfig->cViewCursor & t_ShowCursor)
		printDbgLevel(DebugAlways,                        "cViewCursor            ", "Cursor anzeigen");
	if (deviceConfig->cViewCursor & t_ShowDT)
		printDbgLevel(DebugAlways,                        "cViewCursor            ", "Datum + Uhrzeit anzeigen");

	printDbgLevelInt(DebugAlways,                       "Geräteanzahl           ", deviceConfig->cUGISAnz, 2);
	printDbgLevel(DebugAlways,                          "MSG2RED                ", MSG2RED ? "TRUE" : "FALSE");
	printDbgLevel(DebugAlways,                          "DBG4449 Ebene          ", (char *)s_ebene[get_current_ebene()]);
#ifdef RTraceSM4Activ
	printDbgLevel(DebugAlways,                          "DBG4409                ", "UGISBusTrace AKTIV auf COM7");
#endif
#ifdef RTraceSM3Activ
	printDbgLevel(DebugAlways,                          "DBG4410                ", "BMZ UGISBusTrace AKTIV auf COM7");
#endif

	printDbgLevelInt(DebugAlways,                       "Input1 cDeviceIn1      ", deviceConfig->cDeviceIn1, 3);
	printDbgLevelInt(DebugAlways,                       "Input2 cDeviceIn2      ", deviceConfig->cDeviceIn2, 3);
	printDbgLevelInt(DebugAlways,                       "Relais cDeviceOut1     ", deviceConfig->cDeviceOut1, 3);

	printDbgLevelHex(DebugAlways,                       "cDevOptA               ", deviceConfig->cDevOptA);
	if (optSysconPro485 == true) {
		printDbgLevel(DebugAlways,                        "Optional SysconPro     ", "COM2");
	}
}

void DebugInfoEnd(void) {																						//DM260303
	if (sysconpro_config.DrahtbruchcheckAktiv()) printDbgLevel(DebugAlways, "DBG7601 Drahtbruchcheck", "aktiv");
	printDbgLevelInt(DebugAlways,                       "Gesamtanzahl Alarme    ", BMZ_AL_COUNT, 8);//Alarmzaehler

	debugErrorMsg();

	printDbgLevel(DebugAlways,                          "§ DBG4412   DEBUG        ","Gestartet");
	printDbgLevel(DebugAlways,                          "==========================================","");
}

void DebugStart(uint8_t myIdx)  {
	sysconDbgDelayCount = 0;
  if (dbgStartStep == 0) {		// Im Normalfall nichts tun
      return;
  }

  dbgStartStep++;

  switch (dbgStartStep) {
      case 2:																			// Debug Mode wird gestartet
      	SysconDataArr[myIdx].timeoutCnt = 255;    // Telegramm ist abgearbeitet
       	COM_DBG =   SysconDataArr[myIdx].ComNr;
      	Debug.on = true;
      	delay_ms(200);
				printDbgLevel(DebugAlways,                          "§ DEBUG Start ","--------------------------");
				printDbgInt(                                        "Release:      ",devRelease, 3);
				printDbgLevel(   DebugAlways,                       "Gerätezeit:   ",szRtcTime);//SH260211
        break;

      case 3:
				DebugLicence();
        break;

      case 4:
				DebugBlueUser();
        break;

      case 5:
				DebugParameter();
        break;

      case 6:
				DebugFirmwareInfo();
        break;

      case 7:
				DebugDeviceConfig();
        break;

      case 8:
				printMobilefDbg();
				printEspaDbg();
        break;
      case 9:
				DebugDeviceInfo();
        break;
      case 10:
				DebugMsgConfig();
        break;
      case 11:
				DebugInfoEnd();
        dbgStartStep = 0;
        break;
      default:
        dbgStartStep = 0;
        break;
  }

  sysconDbgDelayCount = 8;
  if (COM_DBG == COM_BT)
    	sysconDbgDelayCount = 8;						// Langer delay nur bei der Bluetooth Schnittstelle
  else
    	sysconDbgDelayCount = 10;
}

void DebugStop(uint8_t myIdx) {
//	printDbgLevel(DebugAlways, "§ DEBUG Ende    ","------------------------");  // Darf nicht gesendet werden
	Debug.on = false;
	Debug.level = NoDebug;
	clearSyscon(myIdx);												//DM250925	Baudrate wieder auf 19200 setzen
	COM_DBG = SysconDataArr[myIdx].ComNr;			// DBUG Ausgabe wieder auf USB Port (Syscon Port)  setzen
}

void traceStart(uint8_t myIdx) {
//	traceActive = true;
//	KillTimer(&m_Timer_Syscon);  //DM240907		Sonst kommt ein NAK weil der TimeOut zuschlaegt
	COM_TRACE = SysconDataArr[myIdx].ComNr;			//
	SysconDataArr[myIdx].timeoutCnt = 255;   // Telegramm ist abgearbeitet
	printDbgLevel(DebugAlways,    "§ TRACE Start  ","------------------------");
	printDbgLevelHex(DebugAlways, "TRACE Level  ",traceLevel);
	printDbgLevel(DebugAlways,    "Anpassung    ", szAnpassung);
	printDbgLevel(DebugAlways,    "Build        ", szBuild);
	//printDbgCom(COM7, "§ TRACE Start  ","------------------------");
	//printDbgHexCom(COM7, "TRACE Level  ",traceLevel);
}

void traceStop(uint8_t myIdx)
{
	printDbgLevel(DebugAlways, "§ TRACE Ende   ","------------------------");
//	traceActive = false;
	traceLevel = 0x00;
	clearSyscon(myIdx);					//DM230918	Baudrate wieder auf 19200 setzen
	COM_TRACE = SysconDataArr[0].ComNr;			// DBUG Ausgabe wieder auf USB Port (Syscon Port)  setzen
}

void SetNewBaudRate(com_t myCOM, uint8_t myArr[]) {
	uint8_t idx;
	uint32_t newBaudrate;
	idx = myArr[4];
	switch(idx) {
	case 0 : 	newBaudrate = 19200;
						break;
	case 1 : 	newBaudrate = 38400;
						break;
	case 2 : 	newBaudrate = 57600;
						break;
	case 3 : 	newBaudrate = 115200;
						break;
	case 4 : 	newBaudrate = 256000;
						break;
	default: 	newBaudrate = 19200;
						break;
	}
	CommTxArr(myCOM, myArr, 7);										//DM100315  Befehl als ECHO zurueck
//	printDbgIntCom(COM7, "§ DBG8400 New Baudrate ", newBaudrate, 6);
//	printDbgIntCom(COM7, "DBG84001 For Port  ", myCOM, 2);

	R_BSP_SoftwareDelay(200, BSP_DELAY_MILLISECS);
	SetBaudRate(myCOM, newBaudrate);
}

void SendData(com_t myCOM, uint8_t command, uint8_t dat[], uint8_t len)
{
	uint8_t i;
	uint8_t sendcs=0;
	unsigned char data2Send[255];

	memset(data2Send,0,sizeof(data2Send));
	data2Send[0]=0x02;
	data2Send[1]=len + 3;
	data2Send[2]=command;
	if(len > 0)
		memcpy(&data2Send[3],(char *) &dat[0],len);
	data2Send[len+3]=0x03;
	for(i=1;i<len+4;i++)
		sendcs = sendcs ^ data2Send[i];
	data2Send[len+4]=sendcs;
	CommTxArr(myCOM, (uint8_t *)data2Send, len+5);
}

void InitSyscon(void) {
	InitCom(COM_SYSCON, br19200, paNone, db8, sb1);
	InitCom(COM_BT, br115200, paNone, db8, sb1);				//Aktivieren der Bluetooth Schnittstelle
	clearSyscon(0);
	clearSyscon(1);
	SysconDataArr[0].ComNr = COM_SYSCON;
	SysconDataArr[0].ComHandle = SCI_CH_1_handle;

	SysconDataArr[1].ComNr = COM_BT;
	SysconDataArr[1].ComHandle = SCI_CH_3_handle;

	if (optSysconPro485 == true) {			//DM260212 COM2 als zusaetzliche SysconPro Schnittstelle
		InitCom(COM2, br19200, paNone, db8, sb1);					// DM251216 Schnittstelle Com2 fuer SysconPro via ComServer (Malte)
//	InitCom(COM7, br19200, paNone, db8, sb1);					// DM260210 Schnittstelle Com7 fuer SysconPro via ComServer (Malte)
		clearSyscon(2);
//	SysconDataArr[2].ComNr = COM7;
//	SysconDataArr[2].ComHandle = SCI_CH_7_handle;				//DM260210
		SysconDataArr[2].ComNr = COM2;
		SysconDataArr[2].ComHandle = SCI_CH_2_handle;
	}

	m_Timer_Syscon = SetTimer(100, OnTimerSyscon);		//DM241111 Timer laeuft jetzt immer alle 100ms  //DM231104 Dies ist der NAK beim DEBUG und TRACE Start

	Debug.on = true;   //DM210426 Beim Programm Start wird die Debug Ausgabe aktiviert bis zum MainLOOP
	printDbgLevel(DebugAlways, "§ DBG1004 Start","Programm");

	printDbgHex("INF3380 INFO *********** Port0 Handle ",(int)SysconDataArr[0].ComHandle);
	printDbgHex("INF3380 INFO *********** Port1 Handle ",(int)SysconDataArr[1].ComHandle);
	printDbgHex("INF3380 INFO *********** Port2_Handle ",(int)SysconDataArr[2].ComHandle);

	printDbgHex("DBG3380 Aktuelle Syscon Schnittstelle ",SysconDataArr[0].ComNr);
	printDbgHex("DBG3380 Aktuelle Bluetooth Schnittstelle ",SysconDataArr[1].ComNr);
	printDbgHex("DBG3380 Aktuelle ComServer Schnittstelle ",SysconDataArr[2].ComNr);

	// Diese Timer werden Aktiviert, bevor die Debug Schnittstelle initialisiert ist
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_TimerBlinkFast      ",m_TimerBlinkFast);
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_TimerBlinkSlow      ",m_TimerBlinkSlow);
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_TimerKeyboard       ",m_TimerKeyboard);
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_Timer_Taste_100msec ",m_Timer_Taste_100msec);
//	printDbg("DBG7501 ********************************  clearSyscon ","***********************");
}

void Msg2Syscon(com_t myCOM)
{
//	char h_modus[2] = " ";
	uint8_t sendArr[80] = "                                                                                ";
//	int i;

	if ((AktDebugMsg == NULL) && (false == STextRead))
	{
		AktDebugMsg = FirstMessage;
		STextRead = true;
	}

	if (AktDebugMsg != NULL)
	{
		sendArr[0] = 0x02;
		sendArr[1] = 79;    //58
		sendArr[2] = 0x42;  // B				//DM240806 Bitte Pruefen
		memcpy(&sendArr[0],AktDebugMsg->szGruppe,11);
		memcpy(&sendArr[11],AktDebugMsg->szMelder,3);
		sendArr[14] = AktDebugMsg->cModus;
		memcpy(&sendArr[15],AktDebugMsg->szText1,20);
		memcpy(&sendArr[35],AktDebugMsg->szText2,20);
		memcpy(&sendArr[55],AktDebugMsg->szText3,20);
		sendArr[75] = AktDebugMsg->msgSource;    // device von dem die Meldung kommt  0 eigenes Gerät und keine Verteilung
		sendArr[76] = AktDebugMsg->RedStatus;    // DM250924
	  SendData(myCOM, 'P', sendArr, 77);   //55

		AktDebugMsg = AktDebugMsg->next;
	}
	else
	{
//		printDbg("ENDE-----","");
	  SendData(myCOM, 'P', NULL, 0);
 		AktDebugMsg = NULL;
		STextRead = false;
	}

}

void SysEvent2Flash(char *eventMsg)// max. 27Zeichen Byte Text -> Ereignisspeicher in Flash automatisch mit Uhrzeit...
{
	uint8_t hbuf[128];
	uint8_t myIdx;
	uint8_t startData;
	char szText[64];

	szText[0] = '\0';

	// Sichere Kopie unter Beachtung der Puffergrenze
	strncpy(szText, eventMsg, sizeof(szText) - 1);
	szText[sizeof(szText) - 1] = '\0';	fillblank(szText, SYSTEMMELDUNG_MAX_TEXT_LEN);

  printDbgLevel(DebugInternalInfo, "SysEvent2Flash ", szText);


	memcpy(&sysMsgInfoRec, (void *)START_selfSysEvents, 128);  //DM250825 System Meldungs Parameter aus dem Datenflash
	myIdx = sysMsgInfoRec.firstSysMsg;
	startAdr = START_selfSysEvents;
	sysMsgInfoRec.firstSysMsg++;
	if (sysMsgInfoRec.firstSysMsg > 59) {
		sysMsgInfoRec.firstSysMsg = 0;
	}
	memset(&hbuf[0], 0xFF, 128);
	memcpy(&hbuf[0], &sysMsgInfoRec, 13);
//	printDbgHex("DBG4800 InitSysMsgArr A Flash Adr ", startAdr);
//	printDbgHex("DBG4801 InitSysMsgArr A myIdx     ", myIdx);
	flash128Byte(startAdr, hbuf);   // Flash Systemmeldungen Konfigurationsbereich

	uint8_t idxCol = myIdx % 4;		// record 0 .. 3 im 128 Byte Bereich
	uint8_t idxRow = myIdx / 4;		// Nummer des 128 Byte Bereichs
//	printDbgLevelFormat(DebugAlways, "DBG4801 myIdx %d idxCol %d idxRow %d\n", myIdx, idxCol, idxRow);

	ReadTimeRTC();																													// Zeit aktualisieren
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);										// Unix-Zeit berechnen

	idxRow++;
	startAdr = startAdr + (idxRow * 128);
	memcpy(&hbuf[0], (void *)startAdr, 128);   // DM250825 128 Byte aus dem Datenflash in den Puffer kopieren
	startData = idxCol * 32; 									 // 0, 32, 64, 96
	hbuf[startData] = myIdx; 	            	   // 1 Byte ==> 0 .. 59 Datensatz Nummer
	memcpy(&hbuf[startData+1], &unix_time, 4); // 4 Byte ==> UNIX Zeitstempel
	memcpy(&hbuf[startData+5], szText, SYSTEMMELDUNG_MAX_TEXT_LEN);    // 27 Byte ==> Meldungsschluessel und Text

//	printDbgHex("DBG4801 InitSysMsgArr startAdr    ", startAdr);
//	printDbgHex("DBG4801 InitSysMsgArr unix_time   ", unix_time);
	flash128Byte(startAdr, hbuf);   // Flash Systemmeldungen Konfigurationsbereich
}

void flashMyData(com_t myCom, uint32_t flashAdr, uint8_t dataArr[])
{
	uint8_t hbuf[255];
	myFlash_res_t res;
	res = flash128Byte(flashAdr, dataArr);

	hbuf[0] = cMyAdr;
	if (res != myFLASH_SUCCESS) {
		hbuf[1] = 0x30;				// 0 ==> Fehlerhaft
	} else {
		hbuf[1] = 0x31;				// 1 ==> Flash erfolgreich
	}
	SendData(myCom, cFlashOK, hbuf, 2);   // 0x58 X Flash Ergebnis
}

void OnTimerClearDbgDisplay (void) {		// DM230110  2 Sek nach letztem Syscon Telegramm  Display wieder auf Standard Ausgabe setzen
	//CommTxString(COM7, "\tOnTimerClearDisplay");//
	stopp_special_generic(0);		// Beliebige Display-Ausgabe stoppen
	//switch_ebene(lvl_unknown);
//	printDbgHexCom(COM7, "DBG5040 Clear Syscon Ausgabe m_Timer_ClearDisplay ",m_Timer_ClearDisplay);
	KillTimer(&m_Timer_ClearDisplay);
}

//Debugausgaben auf Display "Write Firmware" o.ae.
void dbg2Display(char *strA, char *strB, uint8_t myId)
{
	char LineA[21] = "";
	char LineB[21] = "";
	uint8_t len;

	if (m_Timer_ClearDisplay > 0) {
		ReStartTimer(m_Timer_ClearDisplay);
//		printDbgHexCom(COM7, "DBG5020 ReStartTimer m_Timer_ClearDisplay ",m_Timer_ClearDisplay);
	} else {
		m_Timer_ClearDisplay = SetTimer(2000, OnTimerClearDbgDisplay);
//		printDbgHexCom(COM7, "DBG5022 SetTimer m_Timer_ClearDisplay ",m_Timer_ClearDisplay);
	}

//	printDbgCom(COM7, "DBG5010 dbg2Display Write output ",strA);

	len = strlen(strA);
	if (len > 20) { len = 20; }
	strncat(LineA, strA, len);
	len = strlen(strB);
	if (len > 20) { len = 20; }
	strncat(LineB, strB, len);
	fb20(LineA);
	fb20(LineB);
	LineB[8] = 0x30+myId;
//	addToDispArr(LineA, LineB);//##TODO
	//DispClrScr();SH240103 raus - nur relevante Zeilen loeschen sonst LtgStoe weg
	if (get_display() != devNo) {
		if (special_state(special_generic)) {
			DispString(firstline() + 1,0,LineA);
			DispString(firstline() + 2,0,LineB);
		}
	}
}

uint8_t getDataDeviceInfo(uint8_t hbuf[], uint8_t devNumber) {  //DM250204 Optimiert und zusammengefasst
	uint8_t AnzByte=0;
	AnzByte = 71;

  hbuf[0] = devNumber;
	memcpy(&hbuf[1], deviceInfo, AnzByte);
	AnzByte++;

	memcpy(&hbuf[AnzByte], szLblID, sizeof(szLblID)); 			//DM240729  ID= Label fuer Geraete ID
	AnzByte = AnzByte + sizeof(szLblID);
	memcpy(&hbuf[AnzByte], szDeviceId, sizeof(szDeviceId));  //DM230116  Geraete ID auslesen (Seriennummer, DeviceID)
	AnzByte = AnzByte + sizeof(szDeviceId);

	memcpy(&hbuf[AnzByte], szLSyscon, sizeof(szLSyscon));  //DM240301  Ver= Kleinste Syscon Version
	AnzByte = AnzByte + sizeof(szLSyscon);
	memcpy(&hbuf[AnzByte], szVSyscon, sizeof(szVSyscon));  //DM240301  1.0.9.48 Kleinste Syscon Version
	AnzByte = AnzByte + sizeof(szVSyscon);
	return AnzByte;																				 //PRO BOSC EAPS a DEV SM4_ 05 00  Build Feb  4 2025 11:29:12      CS=D706 ID=741D911B0000    VER=1.1.2.60
}

void auswertSysconData(uint8_t ifIdx)		//ifIdx  Interface Index 0 ==> SysconPro COM1  1 ==> Bluetooth COM3
{
	ugisCmd_t MyCmdSend2Red;
	uint8_t selfData[255];			// SysconPro Daten Datenbereich ist kein c String, denn er kann 0 als Werte enthalten
	char selfCMD[4];						// SysconPro Kommando
//	com_t selfCOM;

	uint8_t hbuf[255];
	uint8_t AnzByte=0;
	uint8_t devNumber;
	mobilef_t *readMobilef;
	uint8_t m_nLen;
	uint8_t tmpI;
	uint8_t mySubCmd;
	int RIdx;
	int RStart;



	if (m_Timer_ClearDisplay > 0) {
		ReStartTimer(m_Timer_ClearDisplay);
	}



	memset(selfCMD, 0, sizeof(selfCMD));
	memset(selfData, 0, sizeof(selfData));
	memset(hbuf, 0, sizeof(hbuf));

	memcpy(&selfCMD[0], &SysconDataArr[ifIdx].st_text[0], 3);																// Zeichen 0 .. 2  Kommando
	devNumber = SysconDataArr[ifIdx].st_text[3];																						// Zeichen 3			 Geraetnummer des Ziels //DM241210 Problem mit devNumber behoben
	memcpy(&selfData[0], &SysconDataArr[ifIdx].st_text[4], SysconDataArr[ifIdx].st_ti-4);  	// Zeichen 4 .. x Daten des Befehls
	selfCOM = SysconDataArr[ifIdx].ComNr;																										// Aktuell SysconPro an Port

//	printDbgHexCom(COM7, "DBG8704 auswertSysconData ",selfCMD[2]);   // Das aktuelle Kommando

  if(!strncmp(selfCMD, execBlueLogin, 3))									// Bluetooth User Login  DM250729
 	{
  	bool usrOk;
  	uint8_t i;
//  char sollName[21] = "Hugo";
//	char sollPwd[21]  = "4711";
  	char myName[21];
  	char myPwd[21];
		memset(myName,0,sizeof(myName));
		memset(myPwd,0,sizeof(myPwd));
		memcpy(&myName, &selfData[0], 20);
		memcpy(&myPwd, &selfData[20], 20);
		usrOk = false;
//		printDbgCom(COM7,"DBG2071 Bluetooth myName ", myName );
//		printDbgCom(COM7,"DBG2072 Bluetooth myPwd ", myPwd );

		if (!strncmp("BlueUsr", (char*)blueDataRec->sz_BlueDataId, 6)) {
			i = 0;
			while ((usrOk == false) && (i < 10)) {
//				printDbgFormat("User  >%s<    >%s< \n", (char*)blueDataRec->blueArray[i].sz_BlueName, (char*)blueDataRec->blueArray[i].sz_BluePwd);
        if ((strcmp(myName, (char*)blueDataRec->blueArray[i].sz_BlueName) == 0) &&
            (strcmp(myPwd, (char*)blueDataRec->blueArray[i].sz_BluePwd) == 0) &&
            (strlen(myName) > 3) && (strlen(myPwd) > 3)) {
//printDbgCom(COM7,"DBG2070 Bluetooth sz_BlueName ",(char*)blueDataRec->blueArray[i].sz_BlueName );
            usrOk = true; // Benutzer gefunden
        }
				i++;
			}
		}

  	hbuf[0] = devNumber;
		if (usrOk == false) {
//			printDbgCom(COM7, "DBG8705 Login ","Abgelehnt");
			hbuf[1] = 0x30;
		}	else	{
//			printDbgCom(COM7, "DBG8705 Login ","OK");
			hbuf[1] = 0x31;
			bluetoothSessionValid = true; 		//  DM250729 Bluetooth nur nach erfolgreicher Anmeldung
		}

		AnzByte = 2;
		SendData(selfCOM, 'L', hbuf, AnzByte);			// Antwort auf login 0x30  ==> Fehler    0x31 Login OK
	 	return;
 	}

	if (1 == ifIdx) {
//		printDbgHexCom(COM7,"DBG2060 Bluetooth CMD ",bluetoothSessionValid);
		if (0 == bluetoothSessionValid) {							//DM250729 Bluetooth nur mit LOGIN
	  	hbuf[0] = devNumber;
			hbuf[1] = 0x32;
			AnzByte = 2;
			SendData(selfCOM, 'L', hbuf, AnzByte);			// Antwort Login benoetigt  0x32 Login Required
			//printDbgCom(COM7,"DBG2062 Bluetooth Benutzer nicht angemeldet  CMD ", &selfCMD[2]);
			return;
		}
		//printDbgCom(COM7,"DBG2064 Bluetooth CMD ", &selfCMD[2]);
	}

// Syscon ermittelt an welchem Geraete es angeschlossen ist
  if (!strncmp(selfCMD, read_DevNr, 3))
 	{
  	dataBlockCount = 0;
  	devNumber = cMyAdr;
  	AnzByte = 3;
 	  hbuf[0] = devNumber;								// Geraete Adresse
 	  hbuf[1] = deviceConfig->cUGISAnz;    // Anzahl der Geraete im Bus
 	  hbuf[2] = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);		// Geraete Stoerungen

 	  dbg2Display("RD009 READ Dev Id","Device",devNumber);

 	  SendData(selfCOM, '@', hbuf, AnzByte);
 		return;
 	}

	if(!strncmp(selfCMD,read_Rtc,3))										// Read RTC Time Uhrzeit
  	{
  		AnzByte = 7;
  		hbuf[0]= devNumber;

  		hbuf[1]= current_time.tm_year - 100;      // Year from 2000
  		hbuf[2]= current_time.tm_mon + 1;					// Month Jan is 1
  		hbuf[3]= current_time.tm_mday;
  		hbuf[4]= current_time.tm_hour;
  		hbuf[5]= current_time.tm_min;
  		hbuf[6]= current_time.tm_sec;

  		//  		hbuf[7] = hex2bcd(current_time.tm_wday);

  		SendData(selfCOM, 'H',hbuf, AnzByte);
  	}

  if(!strncmp(selfCMD,write_Rtc,3))						  				// Write RTC Time Uhrzeit
  {
  	uint8_t tmpBuf[6];
  	memcpy(tmpBuf, &selfData, 6);
//  printDbgCom(COM7, "DBG3333  ","##1");  //DM210517 Info
  	SetTimeFromSyscon(tmpBuf);

  	initUgisCmdAdr(&MyCmdSend2Red, TargetAddresses);				// DM211119  Verteilen an alle Bus Teilnehmer
  	MyCmdSend2Red.szCmdDataLen = 6;
  	memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);
//  	memcpy(hbuf, &st_text[4], redCmd.szCmdDataLen);
  	MyCmdSend2Red.cmd2Execute = T_SETTIME;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadEspa idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
  	NewTimeFromSyscon = true;	//SH231214 nur Daitem auch Zeit an BMZ: flag dass zeit ueber Syscon gesetzt
  }

  if (!strncmp(selfCMD, read_DevInfo, 3))	{						// Geraete Informationen auslesen
 		dataBlockCount = 0;  						// Nur zur Sicherheit Zähler auf 0 setzen
  	AnzByte = 71;
 	  hbuf[0] = devNumber;

 	  dbg2Display("RD010 READ INFO","Device",devNumber);

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet

			AnzByte = getDataDeviceInfo(&hbuf[0], devNumber);
			SendData(selfCOM, 'A', hbuf, AnzByte);
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
   	MyCmdSend2Red.cmdSub = T_ConfReadDevInfo;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadDevInfo idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
 	}

  if(!strncmp(selfCMD, read_Config, 3))									// Geraete Konfiguration auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 128;
		dataBlockCount = 0;

 	  dbg2Display("RD011 READ CONFIG","Device",devNumber);

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			memcpy(&hbuf[1], (void *)START_selfConfig, AnzByte);
			tmpI = atoi(ESPA_VERSION);
			hbuf[98] = tmpI;
			tmpI = atoi(MOBILEF_VERSION);
			hbuf[99] = tmpI;
			AnzByte++;
		  SendData(selfCOM, 'B', hbuf, AnzByte);
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
   	MyCmdSend2Red.cmdSub = T_ConfReadConfig;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadConfig idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
  }

  if(!strncmp(selfCMD, write_Config, 3))								// Geraete Konfiguration schreiben
 	{
  	AnzByte = 128;

 	  dbg2Display("WD011 WRITE CONFIG","Device",devNumber);

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfConfig;
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			InitDevice();
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfig Daten schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteConfig;		// Konfiguration schreiben
			MyCmdSend2Red.szCmdDataLen = AnzByte;				// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteConfig idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
		  dataBlockMulti = false;
	  }
  }

	if (!strncmp(selfCMD, read_RText, 3))					// RTexte Geraete Ruhetext auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 80;

		dataBlockCount = 0;
 	  dbg2Display("RD012 READ RText","Device",devNumber);
 	 //CommTxString(COM7, "\t READ RText");// vorher InitCOM7!

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			memcpy(&hbuf[1], (void *)START_selfRText, AnzByte);
			AnzByte++;
		  SendData(selfCOM, 'C', hbuf, AnzByte);
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
   	MyCmdSend2Red.cmdSub = T_ConfReadRText;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadRText idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
  }

  if(!strncmp(selfCMD, write_RText, 3))								// Geraete Ruhetext schreiben
 	{
  	AnzByte = 128;

 	  dbg2Display("WD012 WRITE RText","Device",devNumber);

		dataBlockCount = 0;
		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfRText;
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			StoreRuhetext();								//DM231006 RuheText laden
			switch_ebene(lvl_unknown);						//DM231006 RuheText anzeigen
			if (SM4_DevTyp == T_Master) {
				furtherConfigAction = 2;		//DM231006 Nach Ruhetext Aenderung Ruhetext neu initialisieren
				StartDelay = 0;  						//DM231006 Wenn am Master ein neuer Ruhetext geschrieben wird, diesen ueber den UGISBUS senden
			} else {
				cmdInitHBCount = 0;					//DM231006 Anfordern vom Ruhetext vom Master
			}
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteRText;			// Kundentext Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;				// 0 Blacknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;				// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteRText idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
		  dataBlockMulti = false;
	  }
  }

	if (!strncmp(selfCMD, read_PrjInfo, 3))									// Projekt Info lesen lesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 128;

 	  dbg2Display("RD018 READ PText","Device",devNumber);

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			memcpy(&hbuf[1], (void *)START_selfPrjInfo, AnzByte);
			AnzByte++;
		  SendData(selfCOM, 'R', hbuf, AnzByte);							// R Projekt Info lesen lesen
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
   	MyCmdSend2Red.cmdSub = T_ConfReadPrjInfo;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadPrjInfo idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
  }

  if(!strncmp(selfCMD, write_PrjInfo, 3))								// Geraete Ruhetext schreiben
 	{
  	AnzByte = 128;

 	  dbg2Display("WD019 WRITE PrjInfo test test ","Device ",devNumber);

		dataBlockCount = 0;
		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfPrjInfo;
//			startAdr = START_selfRText;
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
		} else { 									 							// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWritePrjInfo;		// Projekt Informationen schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;				// 0 Blacknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;				// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWritePrjInfo idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
		  dataBlockMulti = false;
	  }
  }

  if(!strncmp(selfCMD, read_LZ, 3))						// LZ Konfiguration auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 128;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD013 READ LZ","Device",devNumber);
			dataBlockMulti = true;
  	}

		if (dataBlockCount > 1) {  									// zweimal wurde gesendet, jetzt ist Ende
		  SendData(selfCOM, 'D', NULL, 0);									  // Leerer Record wird zurueckgesendet
		  dataBlockCount = 0;
			dataBlockMulti = false;
		  return;
		}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfLZ + (AnzByte * dataBlockCount);
			memcpy(&hbuf[1], (void *)startAdr, AnzByte);
			AnzByte++;
		  SendData(selfCOM, 'D', hbuf, AnzByte);
		  dataBlockCount++;
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);												   // Von Geraet im UGISBus lesen
		MyCmdSend2Red.cmd2Execute = T_CONFREAD;			//
		MyCmdSend2Red.cmdSub = T_ConfReadLZ;						// Sub Kommando
   	MyCmdSend2Red.idxBlock = dataBlockCount;
//		printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadLZ idx ",dataBlockCount);
		add2UgisCmdArr(&MyCmdSend2Red);
  }

  if(!strncmp(selfCMD, write_LZ, 3))									// LZ Konfiguration schreiben selfCMD
  {
  	AnzByte = 128;

  	if (dataBlockCount == 0) {
   	  dbg2Display("WD013 WRITE LZ","Device",devNumber);
			dataBlockMulti = true;
  	}
		if (dataBlockCount > 1) {  // zweimal wurde empfangen, jetzt ist Ende
			dataBlockCount = 0;
			dataBlockMulti = false;
		}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet  selfData
			startAdr = START_selfLZ + (AnzByte * dataBlockCount);
			memcpy(&hbuf[0], &selfData[0], AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			dataBlockCount++;
			if (dataBlockCount > 1) {  //DM240813 Endeerkennung verbessert
				dataBlockCount = 0;
				dataBlockMulti = false;
			}
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteLZ;				  // LZ Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;			// 0, 1 Blacknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;				  // Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteLZ idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
	  }
  }

  if(!strncmp(selfCMD, read_Bereich, 3))									// Bereiche Bereichs Konfiguration auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 24;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD014 READ Bereich","Device",devNumber);
			dataBlockMulti = true;
  	}

		if (dataBlockCount > 23) {  						  // 24 * wurde gesendet, jetzt ist Ende
		  SendData(selfCOM, 'M', NULL, 0);									// Leerer Record als Endekennung
		  dataBlockCount = 0;											// wird zurueckgesendet
			dataBlockMulti = false;
		  return;
		}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfBereiche + (AnzByte * dataBlockCount);
			memcpy(&hbuf[1], (void *)startAdr, AnzByte);
			AnzByte++;
		  SendData(selfCOM, 'M', hbuf, AnzByte);					// DM240803 Kennung richtig gesetzt
		  dataBlockCount++;
		} else {
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);												// Von Geraet im UGISBus lesen
	   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
	   	MyCmdSend2Red.cmdSub = T_ConfReadVRange;
	   	MyCmdSend2Red.idxBlock = dataBlockCount;
//printDbgHexCom(COM7,"DBG2009 XXXX cmd2Execute T_ConfReadVRange idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
			if (dataBlockCount > 23) {  //
				dataBlockMulti = false;
			}
		}
 		return;
  }

  if(!strncmp(selfCMD, write_Bereich, 3))									// Anzeigebereiche schreiben
  {
  	AnzByte = 128;

		if (dataBlockCount > 4) {  // 5 Bloecke wurden gesendet, jetzt ist Ende
			dataBlockCount = 0;
			dataBlockMulti = false;
		}
  	if (dataBlockCount == 0) {
   	  dbg2Display("WD014 WRITE Bereich","Device",devNumber);
			dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfBereiche + (AnzByte * dataBlockCount);
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			dataBlockCount++;
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);		// T_ConfWriteVRange
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;					// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteVRange;					// Bereiche Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;					// 0 .. 5 Blocknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;							// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteVRange idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
	  }
  }

  if(!strncmp(selfCMD, read_Mobilef, 3))									// mobileF Konfiguration auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 24;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD015 READ mobileF","Device",devNumber);
		  dataBlockMulti = true;
//		  printDbgHexCom(COM7,"DBG2020 **** cmd2Execute T_ConfReadMobilef Start ", dataBlockCount);
  	}

		if (dataBlockCount > 21) {  // 21 mal wurde gesendet, jetzt ist Ende
//		  printDbgHexCom(COM7,"DBG2021 **** cmd2Execute T_ConfReadMobilef Ende ", dataBlockCount);
		  SendData(selfCOM, 'W', NULL, 0);
		  dataBlockCount = 0;
		  dataBlockMulti = false;
		  return;
		}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  		// Eigenes Geraet
			readMobilef = (mobilef_t *) (START_selfMobilef);    // 0x00101000 mobileF  Definitionen
/*
			if (mobileFInterface == t_IfNo) {    // NO mobileF Interface
				memcpy(&hbuf[1], "X",1);
				SendData('O', hbuf, 2);
				dataArrCount = 0;
				return;
			}
/*
			if (mobileFInterface == t_IfConfError) {  // mobileF Interface is active but Error in Configuration
				memcpy(&hbuf[1], "Y",1);
				SendData('O', hbuf, 2);
				dataArrCount = 0;
				return;
			}
*/

//			printDbgHexCom(COM7,"DBG2009 ##2 cmd2Execute T_ConfReadMobilef idx ",dataBlockCount);

			switch	(dataBlockCount) {
				case 0 : 	m_nLen = strlen(readMobilef->sz_mobilefId);
									memcpy(&hbuf[1],"A",1);
									memcpy(&hbuf[2],&readMobilef->sz_mobilefId,m_nLen);
									break;
				case 1 : 	m_nLen = 1;    //DM220322  Laenge 2 war falsch
									memcpy(&hbuf[1],"B",1);											// ConnectionType Type
									memcpy(&hbuf[2],&readMobilef->connectionType,m_nLen);
									break;
				case 2 : 	m_nLen = strlen(readMobilef->sz_Server);
									memcpy(&hbuf[1],"C",1);											// Ziel domain
									memcpy(&hbuf[2],&readMobilef->sz_Server,m_nLen);
									break;
				case 3: 	m_nLen = strlen(readMobilef->sz_Project);
									memcpy(&hbuf[1],"D",1);											// Projekt Name
									memcpy(&hbuf[2],&readMobilef->sz_Project,m_nLen);
									break;
				case 4: 	m_nLen = strlen(readMobilef->sz_PrjUser);
									memcpy(&hbuf[1],"E",1);											// Projekt Passwort
									memcpy(&hbuf[2],&readMobilef->sz_PrjUser,m_nLen);
									break;
				case 5: 	m_nLen = strlen(readMobilef->sz_PrjPw);
									memcpy(&hbuf[1],"F",1);											// Projekt Passwort
									memcpy(&hbuf[2],&readMobilef->sz_PrjPw,m_nLen);
									break;
				case 6: 	m_nLen = strlen(readMobilef->sz_SM4ID);
									memcpy(&hbuf[1],"G",1);											// SM3ID
									memcpy(&hbuf[2],&readMobilef->sz_SM4ID,m_nLen);
									break;
				case 7 : 	m_nLen = strlen(readMobilef->sz_Netz);
									memcpy(&hbuf[1],"H",1);											// GSM Netz
									memcpy(&hbuf[2],&readMobilef->sz_Netz,m_nLen);
									break;
				case 8 : 	m_nLen = strlen(readMobilef->sz_APN);
									memcpy(&hbuf[1],"I",1);											// Access point name
									memcpy(&hbuf[2],&readMobilef->sz_APN,m_nLen);
									break;
				case 9 : 	m_nLen = strlen(readMobilef->sz_DNS1);
									memcpy(&hbuf[1],"J",1);											// DNS server 1
									memcpy(&hbuf[2],&readMobilef->sz_DNS1,m_nLen);
									break;
				case 10 :	m_nLen = strlen(readMobilef->sz_DNS2);
									memcpy(&hbuf[1],"K",1);											// DNS server 2
									memcpy(&hbuf[2],&readMobilef->sz_DNS2,m_nLen);
									break;
				case 11 :	m_nLen = strlen(readMobilef->sz_User);
									memcpy(&hbuf[1],"L",1);											// User
									memcpy(&hbuf[2],&readMobilef->sz_User,m_nLen);
									break;
				case 12 :	m_nLen = strlen(readMobilef->sz_Password);
									memcpy(&hbuf[1],"M",1);											// Passwort
									memcpy(&hbuf[2],&readMobilef->sz_Password,m_nLen);
									break;
				case 13: 	m_nLen = strlen(readMobilef->sz_SIMPIN);
									memcpy(&hbuf[1],"N",1);											// SIM PIN
									memcpy(&hbuf[2],&readMobilef->sz_SIMPIN,m_nLen);
									break;
				case 14: 	m_nLen = 1;
									memcpy(&hbuf[1],"O",1);											// DHCP oder Manuell
									memcpy(&hbuf[2],&readMobilef->IpUseDhcp,m_nLen);
									break;
				case 15: 	m_nLen = strlen(readMobilef->sz_IpAdr);
									memcpy(&hbuf[1],"P",1);											// IP Adresse
									memcpy(&hbuf[2],&readMobilef->sz_IpAdr,m_nLen);
									break;
				case 16: 	m_nLen = strlen(readMobilef->sz_IpSubnetMask);
									memcpy(&hbuf[1],"Q",1);											// Subnetmask
									memcpy(&hbuf[2],&readMobilef->sz_IpSubnetMask,m_nLen);
									break;
				case 17: 	m_nLen = strlen(readMobilef->sz_IpGateWay);
									memcpy(&hbuf[1],"R",1);											// Gateway
									memcpy(&hbuf[2],&readMobilef->sz_IpGateWay,m_nLen);
									break;
				case 18: 	m_nLen = 1;
									memcpy(&hbuf[1],"S",1);											// DHCP oder Manuell
									memcpy(&hbuf[2],&readMobilef->IpOptionA,m_nLen);
									break;
				case 19: 	m_nLen = 1;
									memcpy(&hbuf[1],"T",1);											// DHCP oder Manuell
									memcpy(&hbuf[2],&readMobilef->IpOptionB,m_nLen);
									break;
				case 20: 	m_nLen = 2;
									memcpy(&hbuf[1],"V",1);											//DM240625 Checksumme zurueckgeben
									memcpy(&hbuf[2],&readMobilef->CSmobileF,m_nLen);
									break;
				case 21:	m_nLen = 9; // Laenge der Version immer 8 Zeichen Version und zweistellige Nr
									memcpy(&hbuf[1],"W",1);
									memcpy(&hbuf[2],"Version",7);
									memcpy(&hbuf[9],MOBILEF_VERSION,2);					// MobileF Version
									break;
			}
			AnzByte = m_nLen + 2;
		  SendData(selfCOM, 'N', hbuf, AnzByte);		//
		  dataBlockCount++;
		  return;
		} else {
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);												// Von Geraet im UGISBus lesen
			MyCmdSend2Red.cmd2Execute = T_CONFREAD;
			MyCmdSend2Red.cmdSub = T_ConfReadMobilef;
			MyCmdSend2Red.idxBlock = dataBlockCount;
//printDbgHexCom(COM7,"DBG2009 ##1 cmd2Execute T_ConfReadMobilef idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
		}
	}

  if(!strncmp(selfCMD, read_Espa, 3))									// ESPA Konfiguration auslesen
 	{
  	hbuf[0] = devNumber;
		int dataPos = 9;
		m_nLen = 1;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD016 READ ESPA","Device",devNumber);
//   	 printDbgHexCom(COM7,"DBG2030 **** cmd2Execute read_Espa Start ", dataBlockCount);
		  dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
//			printDbgHexCom(COM7,"DBG2007 cmd2Execute T_ConfReadEspa LOCAL dataBlockCount ",dataBlockCount);   //DM231105

			ESPA = (struct s_ESPA*)(START_ESPA);
			startAdr = START_ESPA;
			ESPAIDX = (struct s_IdxArr*) (START_ESPAIDX);
/*
			if (EspaInterface == t_IfNo) {    // NO ESPA Interface
				memcpy(&hbuf[1], "E",1);
				SendData('O', hbuf, 2);
				dataBlockCount = 0;
			  dataBlockMulti = false;
				return;
			}
*/
			if (EspaInterface == t_IfConfError) {  // ESPA is active but Error in Configuration
				memcpy(&hbuf[1], "F",1);
				SendData(selfCOM, 'O', hbuf, 2);
				dataBlockCount = 0;
			  dataBlockMulti = false;
				return;
			}

			if (dataBlockCount > dataPos + ESPA->RegelAnz + ESPA->GruppenAnz + ESPA->PagerAnz) {
				SendData(selfCOM, 'O', hbuf, 1);
				dataBlockCount = 0;
			  dataBlockMulti = false;
//        printDbgHexCom(COM7,"DBG2031 **** cmd2Execute read_Espa Ende ", dataBlockCount);
				return;
			}
//   printDbgIntCom(COM7,"DBG2036 dataBlockCount ", dataBlockCount, 3);

			if (dataBlockCount == 0) {
				m_nLen = 36;
				memcpy(&hbuf[1], "I",1);
				memcpy(&hbuf[2], (void *)startAdr, m_nLen);

//				printDbgHexCom(COM7,"DBG2032 **** cmd2Execute read_Espa Start ", dataBlockCount);
//				printDbgIntCom(COM7, "§ Regeln  ", ESPA->RegelAnz, 6);
//				printDbgIntCom(COM7, "§ Gruppen ", ESPA->GruppenAnz, 6);
//				printDbgIntCom(COM7, "§ Pager   ", ESPA->PagerAnz, 6);
			}
			else if (dataBlockCount < dataPos) {
				m_nLen = sizeof(ESPA->HeaderArr[0]);
				memcpy(&hbuf[1],"H",1);														// Kennung HeaderTexte
				memcpy(&hbuf[2],&ESPA->HeaderArr[(dataBlockCount-1)],m_nLen); // 8 * Header Texte
			}
			else if (dataBlockCount <= dataPos + ESPA->RegelAnz + ESPA->GruppenAnz + ESPA->PagerAnz)
			{
				if(dataBlockCount <= dataPos + ESPA->RegelAnz)
					memcpy(&hbuf[1],"R",1);														// Kennung Regel COM7
				else if(dataBlockCount <= dataPos + ESPA->RegelAnz + ESPA->GruppenAnz)
					memcpy(&hbuf[1],"G",1);														// Kennung Gruppe
				else
					memcpy(&hbuf[1],"P",1);														// Kennung Pager

//				printDbgIntCom(COM7, "§ count ", dataArrCount, 6);
				RIdx   = dataBlockCount - 10;
				RStart = ESPAIDX->IdxArr[RIdx];
				m_nLen = ESPAIDX->IdxArr[RIdx+1] - RStart;
				startAdr  = START_ESPA + RStart;
				memcpy(&hbuf[2], (void *)startAdr, m_nLen);
			}

			AnzByte = m_nLen + 2;
		 	SendData(selfCOM, 'O', hbuf, AnzByte);
		  dataBlockCount++;
		  return;
		} else {
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);												// Von Geraet im UGISBus lesen
			MyCmdSend2Red.cmd2Execute = T_CONFREAD;
			MyCmdSend2Red.cmdSub = T_ConfReadEspa;
			MyCmdSend2Red.idxBlock = dataBlockCount;
// 			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfReadEspa UGISBUS dataBlockCount ",dataBlockCount);   //DM231105
			add2UgisCmdArr(&MyCmdSend2Red);
		}
  }

	if (!strncmp(selfCMD, read_BlueUsr, 3))	{								// Bluetooth Benutzer Definitionen lesen
  	hbuf[0] = devNumber;
		m_nLen = 1;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD016 READ BlueUsr","Device",devNumber);
    	 //printDbgHexCom(COM7,"DBG2030 **** cmd2Execute read_BlueUsr Start ", dataBlockCount);
		  dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet

			if (strncmp("BlueUsr", (char*)blueDataRec->sz_BlueDataId, 6)) {			// Es sind keine Bluetooth User Daten auf dem Geraet
				memcpy(&hbuf[1],"N",1);						// N -> No data
				SendData(selfCOM, 'U', hbuf, 2);
				dataBlockCount = 0;
			  dataBlockMulti = false;
        //printDbgHexCom(COM7,"DBG2031 **** cmd2Execute read_BlueUsr Ende ", dataBlockCount);
				return;
			}

			if (dataBlockCount > 9) {
				memcpy(&hbuf[1],"E",1);						// E -> end of data
				SendData(selfCOM, 'U', hbuf, 2);
				dataBlockCount = 0;
			  dataBlockMulti = false;
        //printDbgHexCom(COM7,"DBG2031 **** cmd2Execute read_BlueUsr Ende ", dataBlockCount);
				return;
			}

			memcpy(&hbuf[1],"D",1);  // Bluetooth User Daten
			AnzByte = 2;
			m_nLen = strlen((char*)blueDataRec->blueArray[dataBlockCount].sz_BlueName);
			memcpy(&hbuf[2], (char*)blueDataRec->blueArray[dataBlockCount].sz_BlueName, m_nLen);
			AnzByte = AnzByte + m_nLen;
			memcpy(&hbuf[AnzByte],";",1);											//
			AnzByte++;
			m_nLen = strlen((char*)blueDataRec->blueArray[dataBlockCount].sz_BluePwd);
			memcpy(&hbuf[AnzByte], (char*)blueDataRec->blueArray[dataBlockCount].sz_BluePwd, m_nLen);
			AnzByte = AnzByte + m_nLen;
			AnzByte = AnzByte + 2;
		 	SendData(selfCOM, 'U', hbuf, AnzByte);
		  dataBlockCount++;
		  return;
		} else {
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);			// Von Geraet im UGISBus lesen
			MyCmdSend2Red.cmd2Execute = T_CONFREAD;
			MyCmdSend2Red.cmdSub = T_ConfReadBlueUsr;
			MyCmdSend2Red.idxBlock = dataBlockCount;
 			//printDbgHexCom(COM7,"DBG2009 cmd2Execute read_BlueUsr UGISBUS dataBlockCount ",dataBlockCount);   //DM250526
			add2UgisCmdArr(&MyCmdSend2Red);
		}
	}

	if (!strncmp(selfCMD, write_BlueUsr, 3))	{								// Bluetooth Benutzer Definitionen schreiben
  	AnzByte = 128;

  	if (dataBlockCount == 0) {
  	  dbg2Display("WD015 WRITE blueUser","Device",devNumber);
  	  //printDbgHexCom(COM7,"DBG2010 **** cmd2Execute write_BlueUsr Start ", dataBlockCount);
		  dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfBlueData + (AnzByte * dataBlockCount);
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			dataBlockCount++;
			if (dataBlockCount > 3) {  // 4 Bloecke empfangen, jetzt ist Ende
				dataBlockCount = 0;
//	printDbgHexCom(COM7,"DBG2011 **** cmd2Execute T_ConfWriteMobilef Ende ", dataBlockCount);
			  dataBlockMulti = false;
			}
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteBlueUsr;		// Bluetooth Benutzer Daten Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;				// 0, 1 Blacknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;				// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteMobilef idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
			if (dataBlockCount > 3) {  // 5 Bloecke   ACHTUNG  Im UGIS-Bus wird dataBlockCount beim Datenempfang erhoeht
				dataBlockCount = 0;
//	printDbgHexCom(COM7,"DBG2012 ******** cmd2Execute T_ConfWriteMobilef Ende ", dataBlockCount);
			  dataBlockMulti = false;
			}
	  }
  }

	if (!strncmp(selfCMD, write_Mobilef, 3))									// WEB Accessor Definitionen schreiben
  {
  	AnzByte = 128;

  	if (dataBlockCount == 0) {
   	  dbg2Display("WD015 WRITE mobileF","Device",devNumber);
//printDbgHexCom(COM7,"DBG2010 **** cmd2Execute T_ConfWriteMobilef Start ", dataBlockCount);
		  dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfMobilef + (AnzByte * dataBlockCount);
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
			dataBlockCount++;
			if (dataBlockCount > 4) {  // 5 Bloecke empfangen, jetzt ist Ende   DM230412 weg damit flexibler
				dataBlockCount = 0;
//	printDbgHexCom(COM7,"DBG2011 **** cmd2Execute T_ConfWriteMobilef Ende ", dataBlockCount);
			  dataBlockMulti = false;
			}
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteMobilef;		// mobileF Daten Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;				// 0, 1 Blacknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;				// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//			printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteMobilef idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
			if (dataBlockCount > 3) {  // 5 Bloecke   ACHTUNG  ImUGISBus wird dataBlockCount beimDatenempfang erhoeht
				dataBlockCount = 0;
//	printDbgHexCom(COM7,"DBG2012 ******** cmd2Execute T_ConfWriteMobilef Ende ", dataBlockCount);
			  dataBlockMulti = false;
			}
	  }
  }

  if(!strncmp(selfCMD, write_Espa, 3))									// Espa Definitionen schreiben
  {
  	AnzByte = 128;

  	if (dataBlockCount == 0) {
   	  dbg2Display("WD016 WRITE ESPA","Device",devNumber);
   	 dataBlockMulti = true;  //DM231106
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfEspa + (AnzByte * dataBlockCount);
	  	dataBlockCount++;
			memcpy(&hbuf[0], &selfData, AnzByte);
			flashMyData(selfCOM, startAdr, hbuf);
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;			// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteEspa;				// ESPA Daten Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;			// Blocknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;					// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
			add2UgisCmdArr(&MyCmdSend2Red);
	  }
  }

  if(!strncmp(selfCMD,write_Texte,3))									// Start Texte programmieren
  {
  	if (dataBlockCount == 0) {
   	  dbg2Display("WD017 WRITE Texte","Device",devNumber);
  	}
//  	printDbgCom(COM7, "§ DBG1202 Start Flash Texte ", "onFlashTimer");		//DBGFLASH
		m_TimerFlashProg = SetTimer(2000, onFlashTimer); 	// 2 Sekunden
  	flashAction = actFlashTexte;
		WriteText(NULL);
  	SendData(selfCOM, 'G',NULL,0);
  }

  if(!strncmp(selfCMD,write_Firmw,3))									// Start Firmware Programmierung
  {
  	if (dataBlockCount == 0) {
   	  dbg2Display("WD018 WRITE Firmware","Device",devNumber);
  	}
		m_TimerFlashProg = SetTimer(2000, onFlashTimer); 	// 2 Sekunden
  	flashAction = actFlashFirmw;
		WriteFirmw(NULL);
		//printDbgHexCom(COM7, "§ DBG1200 Start Flash Firmware  FLASHWRITEADR ", FLASHWRITEADR);
  	SendData(selfCOM, 'G',NULL,0);
  }

  if(!strncmp(selfCMD,Block_EmpfD,3))									// Block empfangen mit Daten
  	{
  		ResetTimer(m_TimerFlashProg);
  		memcpy(hbuf, &SysconDataArr[ifIdx].st_text[3],ROM_PROGRAM_SIZE);
  		if (flashAction == actFlashTexte) { WriteText(hbuf); 	}
  		if (flashAction == actFlashFirmw) { WriteFirmw(hbuf); }
  	}

	if(!strncmp(selfCMD, Block_EmpfE, 3))									// Anzahl leerer Bloecke gefuellt mit $FF
	{
		ResetTimer(m_TimerFlashProg);
		RIdx = SysconDataArr[ifIdx].st_text[3] * 256 + SysconDataArr[ifIdx].st_text[4];
		FLASHWRITEADR=FLASHWRITEADR + RIdx * 128;				// x Leere Bloecke, die nicht Programmiert werden muessen
//		printDbgIntCom(COM7, "DBG1226 Leere Bloecke  ", RIdx, 4);
//		printDbgHexCom(COM7, "DBG1227 FLASHWRITEADR  ", FLASHWRITEADR);
	}

	if(!strncmp(selfCMD, Block_EmpfF, 3))									// Ende Block ohne Daten
	{
		if (flashAction == actFlashTexte) {
			WriteText(NULL);
		}
		flashAction = actNothing;
		dataBlockCount = 0;
	}

  if(!strncmp(selfCMD,write_Vect,3))									// FIXEDVECT Tabelle
  {
		//printDbgHexCom(COM7, "§ DBG1221 Ende  Flash Firmware  FLASHWRITEADR ", FLASHWRITEADR);
		KillTimer(&m_TimerFlashProg);
  	memcpy(hbuf, &SysconDataArr[ifIdx].st_text[3],ROM_PROGRAM_SIZE);
  	WriteVect(hbuf);
		activateFastStart();
		// SysconPro-Update: vor dem Ueberschreiben des Programmflashs zuruecksetzen.
		ResetExtendedSettings();
		R_Firmware_Open();    // Kopieren der Firmware vom Zwischenspeicher in der Programmspeicher
		//printDbgCom(COM7, "DBG1222 ERROR Nach Firmware Flashen ", "*****");  // Darf nicht kommen da vorher ein REBOOT statfindet
  }


  if (!strncmp(selfCMD, read_Texte, 3))									// Texte auslesen standard
		{
			AnzByte=40;
			switch(devTextFormat) {
				case 1 : 	AnzByte=40;				break;
				case 2 : 	AnzByte=56;				break;
				case 3 : 	AnzByte=60;				break;
				case 4 : 	AnzByte=76;				break;
				case 5 : 	AnzByte=41;				break;  // 2 Zeilen Standard  Melder 3 Zeichen
				case 6 : 	AnzByte=61;				break;	// 3 Zeilen Standard  Melder 3 Zeichen
				default:  AnzByte=40;				break;
		  }
			memset(hbuf,0,255);

			if(false == STextRead)
			{
				TEXTREADADR = START_FATTEXT;
				//printDbgHexCom(COM7, "§ DBG4530 read_Texte Start Adr ", TEXTREADADR);
				AnzByte = sizeof(fattext_t);       // 16 Byte Header Informationen
				STextRead = true;
				memcpy(&hbuf[0], (uint8_t *)TEXTREADADR, AnzByte);
				hbuf[15] = UsrTxtVersion;
	   	  dbg2Display("RD017 READ Texte","Device",devNumber);
			} else {
				memcpy(&hbuf[0], (uint8_t *)TEXTREADADR, AnzByte);
			}
			if(hbuf[0] != 0xff)
			{
				SendData(selfCOM, 'E', hbuf, AnzByte);
				TEXTREADADR = TEXTREADADR + AnzByte;
			}
			else
			{
				SendData(selfCOM, 'E', NULL, 0);
				STextRead = false;
			}
		}

	if(!strncmp(selfCMD, cmd_Cancel,3))          	//
	{
		clearSyscon(ifIdx);
	}

  if(!strncmp(selfCMD, dbg_Start, 3))						// Debug Start
  {
		// MS230614: Vorbereitung fuer mehr DebugLevel. t_DebugLevel hat mehr als 8 Eintraege
		// Deshalb hier sicherheitshalber Bit fuer Bit setzen
  	uint8_t myValue = selfData[0];
		Debug.level = NoDebug;
		if (myValue & 0x01) setDebugLevel(DebugMsg);
		if (myValue & 0x02)	setDebugLevel(DebugMsg2Mem);
		if (myValue & 0x04)	setDebugLevel(DebugMsg2UGIS);
		if (myValue & 0x08)	setDebugLevel(DebugUGIS);
		if (myValue & 0x10)	setDebugLevel(DebugBmzIf);
		if (myValue & 0x40)	setDebugLevel(DebugFtIf);
		if (myValue & 0x80)	setDebugLevel(DebugExternIf);

//		setDebugLevel(DebugExternIfInfo);

		//debugLevel = st_text[4];
		dbgStartStep = 1;
		DebugStart(ifIdx);
  }

  if(!strncmp(selfCMD, dbg_StartA, 3)) {					// DM250901 Debug Start mit mehr Parametern
  	uint8_t dbgOptionMsg 		= selfData[0];
  	uint8_t dbgOptionBmz 		= selfData[1];
  	uint8_t dbgOptionExt 		= selfData[2];
  	uint8_t dbgOptionUgis   = selfData[3];
  	uint8_t dbgOptionSensor = selfData[4];
  	uint8_t dbgOptionIntern = selfData[5];
//  	uint8_t dbgOptionA		  = selfData[5];
//  	uint8_t dbgOptionB 			= selfData[6];
//  	uint8_t dbgOptionC 			= selfData[7];
//  	uint8_t dbgOptionD 			= selfData[8];
 		Debug.level = NoDebug;
 		if (dbgOptionMsg & 0x01) setDebugLevel(DebugMsg);
 		if (dbgOptionMsg & 0x02)	setDebugLevel(DebugMsg2Mem);
 		if (dbgOptionMsg & 0x04)	setDebugLevel(DebugMsg2UGIS);

 		if (dbgOptionBmz & 0x01) setDebugLevel(DebugBmzIfWarning);
 		if (dbgOptionBmz & 0x02) setDebugLevel(DebugBmzIfInfo);
 		if (dbgOptionBmz & 0x04) setDebugLevel(DebugBmzIfDebug);

 		if (dbgOptionExt & 0x01) setDebugLevel(DebugExternIfWarning);
 		if (dbgOptionExt & 0x02) setDebugLevel(DebugExternIfInfo);
 		if (dbgOptionExt & 0x04) setDebugLevel(DebugExternIfDebug);

 		if (dbgOptionUgis & 0x01) setDebugLevel(DebugUGISWarning);
 		if (dbgOptionUgis & 0x02) setDebugLevel(DebugUGISInfo);
 		if (dbgOptionUgis & 0x04) setDebugLevel(DebugUGISDebug);
 		if (dbgOptionUgis & 0x08) setDebugLevel(DebugUGIS);

 		if (dbgOptionSensor & 0x01) setDebugLevel(DebugSensorWarning);
 		if (dbgOptionSensor & 0x02) setDebugLevel(DebugSensorInfo);
 		if (dbgOptionSensor & 0x04) setDebugLevel(DebugSensorDebug);

 		if (dbgOptionIntern & 0x01) setDebugLevel(DebugInternalWarning);
 		if (dbgOptionIntern & 0x02) setDebugLevel(DebugInternalInfo);
 		if (dbgOptionIntern & 0x04) setDebugLevel(DebugInternalDebug);

// 		if (myValue & 0x08)	setDebugLevel(DebugUGIS);
//  		if (myValue & 0x10)	setDebugLevel(DebugBmzIf);
//  		if (myValue & 0x40)	setDebugLevel(DebugFtIf);
//  		if (myValue & 0x80)	setDebugLevel(DebugExternIf);

 		dbgStartStep = 1;
 		DebugStart(ifIdx);
    }
  //------------------------------
  if(!strncmp(selfCMD, dbg_Stop, 3))      			// Debug Stop
 	{
		DebugStop(ifIdx);
  }

  if(!strncmp(selfCMD, trc_Start, 3))						// Trace Start
  {
		if (Debug.on == true) {					//DM260915 Falls Debug aktiviert ist
			DebugStop(ifIdx);
		}
		traceLevel = selfData[0];
		traceStart(ifIdx);
  }
//------------------------------
  if(!strncmp(selfCMD, trc_Stop, 3))      			// Trace Stop
 	{
		traceStop(ifIdx);
  }

  if(!strncmp(selfCMD, read_Msg, 3)) 						// Aktuelle Meldungen auslesen
 	{
  	Msg2Syscon(selfCOM);
  }

  if(!strncmp(selfCMD, read_SysEvent, 3)) {			//DM250826 Systemereignisse auslesen
//  	SysEvent2Syscon(selfCOM);
  	if (dataBlockCount > 59) {
  		dataBlockCount = 0;
  	  SendData(selfCOM, 'p', NULL, 0);	// Ende der Daten
  	  return;
  	}
		if (sysMsgArr[dataBlockCount].sysMsgExist < 60) {                  //Meldungs Index 0 .. 59
			memcpy(&hbuf[0], &sysMsgArr[dataBlockCount], sizeof(sysMsgRec)); //DM250826 gesamter record wird kopiert
			SendData(selfCOM, 'p', hbuf, sizeof(sysMsgRec));
		} else {
  		dataBlockCount = 0;
  	  SendData(selfCOM, 'p', NULL, 0);	// Ende der Daten
		}
	  dataBlockCount++;
  }

  if(!strncmp(selfCMD, cmd_ClearMsg, 3)) 				// Alle Meldungen löschen
  {
  	ExecRuheAnfordern();
  	ZentralenReset();
		// FIXME: LEDs und Tasten zuruecksetzen
		FBFLed2Arr(LED_UE_Ab, tLED_OFF);
		FBFLed2Arr(LED_Brandfall, tLED_OFF);
		FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
		FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
		FBFLed2Arr(LED_Akustik, tLED_OFF);
		FBFLed2Arr(LED_UE_Ausg, tLED_OFF);

		isTasterBFSAbPressed = false;
		FBFLed2Arr(LED_Key_BF, tLED_OFF);
		FBFTaste2Arr(Taste_Brandfall, T_UP);

		isTasterUEEAbPressed = false;
		FBFLed2Arr(LED_Key_UE_Ab, tLED_OFF);
		FBFTaste2Arr(Taste_UE_Ab, T_UP);

		isTasterAkustikAbPressed = false;
		FBFLed2Arr(LED_Key_AK, tLED_OFF);
		FBFTaste2Arr(Taste_Akustik, T_UP);
	}

  if(!strncmp(selfCMD, cmd_Reboot, 3)) 			// Reboot device
  {
		AnzByte = 0;
 	  dbg2Display("RD012 Reboot","Device",devNumber);
 	  printDbgLevelHex(DebugAlways, "DBG9900 Reboot Device",devNumber);
		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
	  	RebootDeviceWithExtendedReset();
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
		MyCmdSend2Red.szCmdDataLen = 0;		    				// Anzahl der Bytes
		MyCmdSend2Red.cmd2Execute = T_REBOOT;					// DM230120 Reboot auch ueber den UGISBus
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
	}

  if(!strncmp(selfCMD, CMDDeviceCmd, 3)) 			// DM230831  Command to device
  {
		AnzByte = 0;
		mySubCmd = selfData[0];										// Erste Byte beinhaltet das subcommando
 	  dbg2Display("RD012 CMD to ","Device",devNumber);
 	  printDbgLevelHex(DebugUGISInfo, "DBG9904 CMDDeviceCmd Device",devNumber);
		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			Cmd2Device(mySubCmd);
		  dataBlockMulti = false;
	 		return;
		}

		initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);
		MyCmdSend2Red.szCmdDataLen = 0;		    				// Anzahl der Bytes
		MyCmdSend2Red.cmd2Execute = T_DEVCMD;					// Commando fuer Geraet
		MyCmdSend2Red.cmdSub = mySubCmd;							// Command
		add2UgisCmdArr(&MyCmdSend2Red);
	  dataBlockMulti = false;
	}

  if(!strncmp(selfCMD, read_Licence, 3))					// DM250410 Lizenz Schluessel auslesen
 	{
	  hbuf[0] = devNumber;
		AnzByte = 128;
	  dataBlockCount = 0;										// Immer nur ein Block
		dataBlockMulti = false;

  	if (dataBlockCount == 0) {
   	  dbg2Display("RD018 READ Lizenz","Device",devNumber);
//			dataBlockMulti = true;
  	}

		if (dataBlockCount > 0) {  						  // 1 * wurde gesendet, jetzt ist Ende
		  SendData(selfCOM, 'Y', NULL, 0);			// Leerer Record als Endekennung
		  dataBlockCount = 0;										// wird zurueckgesendet
//			dataBlockMulti = false;
		  return;
		}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfLicence + (AnzByte * dataBlockCount);
			memcpy(&hbuf[1], (void *)startAdr, AnzByte);
// printDbgCom(COM7,"DBG2009 cmd2Execute read_Licence ",(char *)hbuf);
			AnzByte++;
		  SendData(selfCOM, 'Y', hbuf, AnzByte);					// Lesen Licence Key
		  //dataBlockCount++;
		} else {
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);												// Von Geraet im UGISBus lesen
	   	MyCmdSend2Red.cmd2Execute = T_CONFREAD;
	   	MyCmdSend2Red.cmdSub = T_ConfReadLicence;
	   	MyCmdSend2Red.idxBlock = dataBlockCount;
	   	//printDbgHexCom(COM7,"DBG2009 XXXX cmd2Execute read_Licence idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
//			if (dataBlockCount > 1) {  //
//				dataBlockMulti = false;
//			}
		}
 		return;
  }

  if(!strncmp(selfCMD, write_Licence, 3))								// DM250410 Lizenz Schluessel schreiben
  {
  	AnzByte = 128;

		if (dataBlockCount > 1) {  // 1 Bloecke wurden gesendet, jetzt ist Ende
			dataBlockCount = 0;
			dataBlockMulti = false;
		}
  	if (dataBlockCount == 0) {
   	  dbg2Display("WD018 WRITE Lizenz","Device",devNumber);
//			dataBlockMulti = true;
  	}

		if ((devNumber == 0) || (devNumber == cMyAdr)) {  // Eigenes Geraet
			startAdr = START_selfLicence + (AnzByte * dataBlockCount);
			memcpy(&hbuf[0], &selfData, AnzByte);
			//printDbgCom(COM7,"DBG2009 cmd2Execute write_Licence ",(char *)selfData);

			flashMyData(selfCOM, startAdr, hbuf);
			dataBlockCount++;
		} else { 																// sonst an entsprechendes Geraet im UGISBus
			initUgisCmdSingleAdr(&MyCmdSend2Red, devNumber);		// T_ConfWriteVRange
			MyCmdSend2Red.cmd2Execute = T_CONFWRITE;					// Konfiguration schreiben
			MyCmdSend2Red.cmdSub = T_ConfWriteLicence;				// Bereiche Schreiben
			MyCmdSend2Red.idxBlock = dataBlockCount;					// 0 .. 5 Blocknummer
			MyCmdSend2Red.szCmdDataLen = AnzByte;							// Anzahl der Bytes
			memcpy(MyCmdSend2Red.szCmdData, &selfData, MyCmdSend2Red.szCmdDataLen);		// Konfigurationsdaten
//printDbgHexCom(COM7,"DBG2009 cmd2Execute T_ConfWriteVRange idx ",dataBlockCount);
			add2UgisCmdArr(&MyCmdSend2Red);
	  }
  }


  if(!strncmp(selfCMD, newBaudRate, 3))
 	{
  	SetNewBaudRate(selfCOM, (uint8_t *) SysconDataArr[ifIdx].st_text);
 	}

  if(!strncmp(selfCMD, espaMonStart, 3))		// T Start ESPA auf COM1 fuer Test Monitoring
  {
  	InitPagerSimulation();
  }
}
/*
// 132   * 3 = 396      10 * 3 = 30
//===================================================================================================
//void bytes10_to_hex(const unsigned char *in, char *out) {
	void bytes10_to_hex(const char *in, char *out) {		//DM260210
    for (int i = 0; i < 132; i++) {
        sprintf(out + i*3, "%02X ", in[i]);
    }
    out[396] = '\0';
}
*/

//DM241108 Zentrale Prozedur fuer die Auswertung der SysconPro Daten Wird von Schnittstelle SysconPro und alternativer Schnittstelle benutzt
void ProcessSysconPort(uint8_t myPortIdx) {								//			0 ==> COM1 SysconPro		1 ==> COM3 Bluetooth
	uint8_t z1;
//  char hex[512];
	while (SCI_SUCCESS == R_SCI_Receive(SysconDataArr[myPortIdx].ComHandle, &z1, 1)) {  //DM230907
/*	Debug Bluetooth auf COM7
if (myPortIdx == 1) {
		CommTxChar(COM7, z1);    // Zeichen an COM7
}
*/
		if (SysconDataArr[myPortIdx].st_ende == 1) {
			SysconDataArr[myPortIdx].st_ende=0;
			if(SysconDataArr[myPortIdx].st_cs == z1) {
				R_BSP_SoftwareDelay(1, BSP_DELAY_MILLISECS);   		// DM260212 1 ms warten
		 		CommTxChar(SysconDataArr[myPortIdx].ComNr, 0x06);
		 		SysconDataArr[myPortIdx].st_text[SysconDataArr[myPortIdx].st_ti++] = z1;
		 		SysconDataArr[myPortIdx].st_text[SysconDataArr[myPortIdx].st_ti]='\0';
     		auswertSysconData(myPortIdx);
		  } else  {
		  	printDbgHexCom(COM7, "§ DBG8424 wrong CS ProcessSysconPort NAK ", z1);		//DM260210
		   	CommTxChar(SysconDataArr[myPortIdx].ComNr, 0x15);
		  }
//			KillTimer(&m_Timer_Syscon);
			SysconDataArr[myPortIdx].timeoutCnt = 255;   // Telegramm ist abgearbeitet
			z1 = 0;  //DM190828 Ansonsten Problem wenn Checksumme 02 ==> STX
			clearSysconData(myPortIdx);
		}

		if (SysconDataArr[myPortIdx].st_ti == 512) {
			printDbgHexCom(COM7, "§ ERR8424 String zu lang ", z1);		//DM260210
			clearSysconData(myPortIdx);
		}

		if(SysconDataArr[myPortIdx].st_dal-1==SysconDataArr[myPortIdx].st_dal_z && z1==0x03)
			SysconDataArr[myPortIdx].st_ende=1;

		if(SysconDataArr[myPortIdx].st_start ==1 ) {
			SysconDataArr[myPortIdx].st_text[SysconDataArr[myPortIdx].st_ti++] = z1;
			SysconDataArr[myPortIdx].st_cs = SysconDataArr[myPortIdx].st_cs ^ z1;
			SysconDataArr[myPortIdx].st_dal_z++;
			if(SysconDataArr[myPortIdx].st_dal_sp == 1) {
		  	SysconDataArr[myPortIdx].st_dal=z1;
		  	SysconDataArr[myPortIdx].st_dal_sp=0;
			}
		}

		if((z1 == 0x02) && (SysconDataArr[myPortIdx].st_start == 0)) {
			SysconDataArr[myPortIdx].timeoutCnt = 0;
			SysconDataArr[myPortIdx].st_start=1; SysconDataArr[myPortIdx].st_dal_sp=1; SysconDataArr[myPortIdx].st_cs=0;
			SysconDataArr[myPortIdx].st_dal=0; SysconDataArr[myPortIdx].st_ende=0;  SysconDataArr[myPortIdx].st_dal_z=0;
			SysconDataArr[myPortIdx].st_text[SysconDataArr[myPortIdx].st_ti++]=z1;
		}
																																		// Bsp.:  %STREAM_OPEN%   %DISCONNECT%
		if ((myPortIdx == 1) &&(SysconDataArr[myPortIdx].st_start == 0)) {											// Kein Daten Telegramm
			if ((z1 == '%') && (SysconDataArr[myPortIdx].BlAktiv == 0)) {		// Erstes $ Kennzeichnet begin Bluetooth Daten
				SysconDataArr[myPortIdx].BlAktiv = 1;
			}

			if (SysconDataArr[myPortIdx].BlAktiv == 1) {
				SysconDataArr[myPortIdx].sz_BlText[SysconDataArr[myPortIdx].BlPos] = z1;
				SysconDataArr[myPortIdx].BlPos++;

				if ((z1 == '%') && (SysconDataArr[myPortIdx].BlPos > 1)) {		// Zweites $ Kennzeichnet Ende Bluetooth Daten
					SysconDataArr[myPortIdx].BlAktiv = 0;
//					printDbg("BLU1002 Send ", SysconDataArr[myPortIdx].sz_BlText);
					ProcessDataFromBlue(SysconDataArr[myPortIdx].sz_BlText);
					memset(SysconDataArr[myPortIdx].sz_BlText,0,sizeof(SysconDataArr[myPortIdx].sz_BlText));
					SysconDataArr[myPortIdx].BlAktiv = 0;
					SysconDataArr[myPortIdx].BlPos=0;
				}
			}
		}
	}
}

void ProcessSyscon(void) {
  if (dbgStartStep > 0) {		//DM260303 Debug Start Ausgaben ausserhalb von Interrupts
		if (sysconDbgDelayCount > 10) {					//DM260303  10 x 100ms ==> 1 Sekunde ms
			DebugStart(COM_DBG);
		}
  }
	if (true == EspaMonitorTstActive) {
		return;
	}
	ProcessSysconPort(0);					// Index 0 ==> COM1 ==>  USB Port fuer SysconPro
}

void ProcessBlue2Syscon(void) {
	if (bluetoothActive == false)  // DM250527 Wenn kein Bluetooth dann zurueck
		return;
	ProcessSysconPort(1);					// Index 1 ==> COM3 ==>  Port fuer Bluetoothschnittstelle   DM241111 Testweise ist COM7 eingestellt

	/*	Debug Bluetooth auf COM7   Ueber COM7 koennen haendisch Kommandos an RN4870 gesendet werden
	char tx[2] = {0,0};		//DM241130BLUE
	unsigned char z1;
	while (SCI_SUCCESS == R_SCI_Receive(SCI_CH_7_handle, &z1, 1)) {
			tx[0]=z1;
			printDbg("BLU1002 Send ", tx);
			CommTxChar(COM_BT, z1);
			CommTxChar(COM7, z1);    // Echo auf Schnittstelle
	}
	*/
}

void ProcessComSrvSyscon(void) {
	if (optSysconPro485 == false) {
		return;
	}
	ProcessSysconPort(2);					// Index 2 ==> COM2 ==>  Port fuer 2. BMZ Schnittstelle  wird fuer COM Server verwendet  (Malte)
}

void execTimerSyscon(uint8_t myIdx) {
//  char hex[512];
	if (SysconDataArr[myIdx].timeoutCnt < 200)
		SysconDataArr[myIdx].timeoutCnt++;
	if ((SysconDataArr[myIdx].timeoutCnt > ComTimeoutZeit) && (SysconDataArr[myIdx].timeoutCnt < NoSysconTimeout))  {
		if (SysconDataArr[myIdx].st_ti > 0)	{
			printDbgHexCom(COM7, "§ DBG4420 OnTimerSyscon TIMEOUT Receive length ",SysconDataArr[myIdx].st_ti);  //DM260210 Timeout
//			bytes10_to_hex(SysconDataArr[myIdx].st_text, hex);
//			printDbgCom(COM7, "§ DBG4420 Bytes " , hex);
		}

		clearSysconData(myIdx);
	  CommTxChar(SysconDataArr[myIdx].ComNr, NAK);
	}
}

void OnTimerSyscon(void) {			//Alle 100 ms
	execTimerSyscon(0);
	execTimerSyscon(1);		//DM241111 aktivieren
	if (optSysconPro485 == true) {
		execTimerSyscon(2);		//DM251215 Fuer virtuellen ComServer
	}
  if (dbgStartStep > 0) {		//
  	sysconDbgDelayCount++;
  }
}

// Syscon an anderm Geraet liest die Konfigurationsdaten Daten dieses Geraetes
// Read Befehl empfangen
void getConfigDataToUGISBus(uint8_t devNumber, uint8_t subCmd, uint8_t idxBlk) {
	uint8_t m_nLen;
	mobilef_t *readMobilef;
	uint8_t AnzByte;

//	printDbgLevelHex(DebugAlways, "DBG3002 getConfigDataToUGISBus Device ****** ", devNumber);
	initUgisCmdSingleAdr(&ugisCmdAnswer, devNumber);
	ugisCmdAnswer.cmd2Execute = T_CONFTRANSMIT; // Transmit Conf data to device via UGISBus Funktion sendDeviceData()
	ugisCmdAnswer.cmdSub = subCmd;
	ugisCmdAnswer.idxBlock = idxBlk;
	//		ugisCmdAnswer.szCmdData[0] = devNumber;
	ugisCmdAnswer.szCmdData[0] = cMyAdr;						//DM250526  Es wird immer zurueckgegeben vom whem die Daten kommen
	if (T_ConfReadDevInfo == subCmd) 	{
		AnzByte = getDataDeviceInfo(&ugisCmdAnswer.szCmdData[0], devNumber);
		ugisCmdAnswer.szCmdDataLen = AnzByte;
		ugisCmdAnswer.szCmdDataLen++;							// PRO BOSC EAPS a DEV SM4_ 05 00  Build Feb  4 2025 11:29:12      CS=D706 ID=741D911B0000    VER=1.1.2.60
		printDbgLevel(DebugAlways, "DBG3001 getConfigDataToUGISBus", "T_ConfReadDevInfo");
	}
	if (T_ConfReadConfig == subCmd) 	{
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 128;
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)START_selfConfig, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevel(DebugAlways, "DBG3002 getConfigDataToUGISBus", "T_ConfReadConfig");
	}
	if (T_ConfReadRText == subCmd) 	{
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 80;
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)START_selfRText, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevel(DebugAlways, "DBG3003 getConfigDataToUGISBus","T_ConfReadRText");
	}
	if (T_ConfReadLicence == subCmd) 	{
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 128;
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)START_selfLicence, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevel(DebugAlways, "DBG3007 getConfigDataToUGISBus","T_ConfReadLicence");
	}
	if (T_ConfReadPrjInfo == subCmd) 	{
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 128;
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)START_selfPrjInfo, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevel(DebugAlways, "DBG3004 getConfigDataToUGISBus","T_ConfReadPrjInfo");
	}
	if (T_ConfReadLZ == subCmd) {
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 128;
//		ugisCmdAnswer.idxBlock = idxBlk;
		startAdr = START_selfLZ + (ugisCmdAnswer.szCmdDataLen * idxBlk);
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)startAdr, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevelHex(DebugAlways, "DBG3005 getConfigDataToUGISBus T_ConfReadLZ Block ",ugisCmdAnswer.idxBlock);
	}
	if (T_ConfReadVRange == subCmd) 	{
//		ugisCmdAnswer.szCmdData[0] = devNumber;
		ugisCmdAnswer.szCmdDataLen = 24;
		startAdr = START_selfBereiche + (ugisCmdAnswer.szCmdDataLen * idxBlk);
		memcpy(&ugisCmdAnswer.szCmdData[1], (void *)startAdr, ugisCmdAnswer.szCmdDataLen);
		ugisCmdAnswer.szCmdDataLen++;
		printDbgLevelHex(DebugAlways, "DBG3006 getConfigDataToUGISBus T_ConfReadVRange Block ", idxBlk);
	}
	if (T_ConfReadMobilef == subCmd) 	{
		readMobilef = (mobilef_t *) (START_selfMobilef);    // 0x00101000 mobileF  Definitionen

//		ugisCmdAnswer.szCmdData[0] = devNumber;
		switch	(idxBlk) {
			case 0 : 	m_nLen = strlen(readMobilef->sz_mobilefId);
								memcpy(&ugisCmdAnswer.szCmdData[1],"A",1);
								memcpy(&ugisCmdAnswer.szCmdData[2], &readMobilef->sz_mobilefId, m_nLen);
								break;
			case 1 : 	m_nLen = 1;
								memcpy(&ugisCmdAnswer.szCmdData[1],"B",1);											// ConnectionType Type
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->connectionType,m_nLen);
								break;
			case 2 : 	m_nLen = strlen(readMobilef->sz_Server);
								memcpy(&ugisCmdAnswer.szCmdData[1],"C",1);											// Ziel domain
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_Server,m_nLen);
								break;
			case 3: 	m_nLen = strlen(readMobilef->sz_Project);
								memcpy(&ugisCmdAnswer.szCmdData[1],"D",1);											// Projekt Name
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_Project,m_nLen);
								break;
			case 4: 	m_nLen = strlen(readMobilef->sz_PrjUser);											// DM250219 Aktualisiert
								memcpy(&ugisCmdAnswer.szCmdData[1],"E",1);											// Projekt Passwort
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_PrjUser,m_nLen);
								break;
			case 5: 	m_nLen = strlen(readMobilef->sz_PrjPw);
								memcpy(&ugisCmdAnswer.szCmdData[1],"F",1);											// SM3ID
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_PrjPw,m_nLen);
								break;
			case 6: 	m_nLen = strlen(readMobilef->sz_SM4ID);
								memcpy(&ugisCmdAnswer.szCmdData[1],"G",1);											// SM3ID
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_SM4ID,m_nLen);
								break;
			case 7 : 	m_nLen = strlen(readMobilef->sz_Netz);
								memcpy(&ugisCmdAnswer.szCmdData[1],"H",1);											// GSM Netz
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_Netz,m_nLen);
								break;
			case 8 : 	m_nLen = strlen(readMobilef->sz_APN);
								memcpy(&ugisCmdAnswer.szCmdData[1],"I",1);											// Access point name
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_APN,m_nLen);
								break;
			case 9 : 	m_nLen = strlen(readMobilef->sz_DNS1);
								memcpy(&ugisCmdAnswer.szCmdData[1],"J",1);											// DNS server 1
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_DNS1,m_nLen);
								break;
			case 10 :	m_nLen = strlen(readMobilef->sz_DNS2);
								memcpy(&ugisCmdAnswer.szCmdData[1],"K",1);											// DNS server 2
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_DNS2,m_nLen);
								break;
			case 11 :	m_nLen = strlen(readMobilef->sz_User);
								memcpy(&ugisCmdAnswer.szCmdData[1],"L",1);											// User
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_User,m_nLen);
								break;
			case 12 :	m_nLen = strlen(readMobilef->sz_Password);
								memcpy(&ugisCmdAnswer.szCmdData[1],"M",1);											// Passwort
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_Password,m_nLen);
								break;
			case 13: 	m_nLen = strlen(readMobilef->sz_SIMPIN);
								memcpy(&ugisCmdAnswer.szCmdData[1],"N",1);											// SIM PIN
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_SIMPIN,m_nLen);
								break;
			case 14: 	m_nLen = 1;
								memcpy(&ugisCmdAnswer.szCmdData[1],"O",1);											// DHCP oder Manuell
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->IpUseDhcp,m_nLen);
								break;
			case 15: 	m_nLen = strlen(readMobilef->sz_IpAdr);
								memcpy(&ugisCmdAnswer.szCmdData[1],"P",1);											// IP Adresse
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_IpAdr,m_nLen);
								break;
			case 16: 	m_nLen = strlen(readMobilef->sz_IpSubnetMask);
								memcpy(&ugisCmdAnswer.szCmdData[1],"Q",1);											// Subnetmask
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_IpSubnetMask,m_nLen);
								break;
			case 17: 	m_nLen = strlen(readMobilef->sz_IpGateWay);
								memcpy(&ugisCmdAnswer.szCmdData[1],"R",1);											// Subnetmask
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->sz_IpGateWay,m_nLen);
								break;
			case 18: 	m_nLen = 1;
								memcpy(&ugisCmdAnswer.szCmdData[1],"S",1);											// OptionA
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->IpOptionA,m_nLen);
								break;
			case 19: 	m_nLen = 1;
								memcpy(&ugisCmdAnswer.szCmdData[1],"T",1);											// OptionB
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->IpOptionB,m_nLen);
								break;
			case 20: 	m_nLen = 2;
								memcpy(&ugisCmdAnswer.szCmdData[1],"V",1);											//DM240625 Checksumme zurueckgeben
								memcpy(&ugisCmdAnswer.szCmdData[2],&readMobilef->CSmobileF,m_nLen);
								break;
			case 21:	m_nLen = 9; // Laenge der Version immer 8 Zeichen Version und zweistellige Nr
								memcpy(&ugisCmdAnswer.szCmdData[1],"W",1);
								memcpy(&ugisCmdAnswer.szCmdData[2],"Version",7);
								memcpy(&ugisCmdAnswer.szCmdData[9],MOBILEF_VERSION,2);					// MobileF Version
								break;

		}
		ugisCmdAnswer.szCmdDataLen = m_nLen;
		ugisCmdAnswer.szCmdDataLen++;
		ugisCmdAnswer.szCmdDataLen++;
//		printDbgLevel(DebugAlways, "DBG3006 getConfigDataToUGISBus", "T_ConfReadMobilef");
		printDbgLevelHex(DebugAlways, "DBG3007 getConfigDataToUGISBus T_ConfReadMobilef Block ", idxBlk);
	}
	if (T_ConfReadEspa == subCmd) 	{
		int dataPos = 9;
		int RIdx;
		int RStart;

//		ugisCmdAnswer.szCmdData[0] = devNumber;

		ESPA = (struct s_ESPA*)(START_ESPA);
		startAdr = START_ESPA;
		ESPAIDX = (struct s_IdxArr*) (START_ESPAIDX);
/*																								// DM230120 ESPA Fehlerbehandlung zugefuegt
		if (EspaInterface == t_IfNo) {   					 	// NO ESPA Interface
			m_nLen = 0;
			memcpy(&ugisCmdAnswer.szCmdData[1],"E",1);
		}
		else if (EspaInterface == t_IfConfError) {  // ESPA is active but Error in Configuration
		}
*/
	  if (EspaInterface == t_IfConfError) {  // ESPA is active but Error in Configuration
			m_nLen = 0;
			memcpy(&ugisCmdAnswer.szCmdData[1],"F",1);
		}
		else if (idxBlk == 0) {
			m_nLen = 36;
			memcpy(&ugisCmdAnswer.szCmdData[1],"I",1);
			memcpy(&ugisCmdAnswer.szCmdData[2], (void *)startAdr, m_nLen);

//				printDbgIntCom(COM7, "§ Regeln  ", ESPA->RegelAnz, 6);
//				printDbgIntCom(COM7, "§ Gruppen ", ESPA->GruppenAnz, 6);
//				printDbgIntCom(COM7, "§ Pager   ", ESPA->PagerAnz, 6);
		}
		else if (idxBlk < dataPos) {
			m_nLen = sizeof(ESPA->HeaderArr[0]);
			memcpy(&ugisCmdAnswer.szCmdData[1],"H",1);														// Kennung HeaderTexte
			memcpy(&ugisCmdAnswer.szCmdData[2],&ESPA->HeaderArr[(idxBlk-1)],m_nLen); // 8 * Header Texte
		}
		else if (idxBlk <= dataPos + ESPA->RegelAnz + ESPA->GruppenAnz + ESPA->PagerAnz)
		{
			if(idxBlk <= dataPos + ESPA->RegelAnz)
				memcpy(&ugisCmdAnswer.szCmdData[1],"R",1);														// Kennung Regel COM7
			else if(idxBlk <= dataPos + ESPA->RegelAnz + ESPA->GruppenAnz)
				memcpy(&ugisCmdAnswer.szCmdData[1],"G",1);														// Kennung Gruppe
			else
				memcpy(&ugisCmdAnswer.szCmdData[1],"P",1);														// Kennung Pager

//				printDbgIntCom(COM7, "§ count ", dataArrCount, 6);
			RIdx   = idxBlk - 10;
			RStart = ESPAIDX->IdxArr[RIdx];
			m_nLen = ESPAIDX->IdxArr[RIdx+1] - RStart;
			startAdr  = START_ESPA + RStart;
			memcpy(&ugisCmdAnswer.szCmdData[2], (void *)startAdr, m_nLen);
		} else {
			m_nLen = 0;
			memcpy(&ugisCmdAnswer.szCmdData[1],"O",1);														// Keine weiteren Daten
		}
		ugisCmdAnswer.szCmdDataLen = m_nLen;
		ugisCmdAnswer.szCmdDataLen++;
		ugisCmdAnswer.szCmdDataLen++;
//		printDbgLevel(DebugAlways, "DBG3006 getConfigDataToUGISBus", "T_ConfReadESPA");
		printDbgLevelHex(DebugAlways, "DBG3008 getConfigDataToUGISBus T_ConfReadESPA Block ", idxBlk);
	}

	if (T_ConfReadBlueUsr == subCmd) 	{

			if (strncmp("BlueUsr", (char*)blueDataRec->sz_BlueDataId, 6)) {			// Es sind keine Bluetooth User Daten auf dem Geraet
				m_nLen = 2;
				memcpy(&ugisCmdAnswer.szCmdData[1],"N",1);														// Kennung Gruppe
				ugisCmdAnswer.szCmdDataLen = m_nLen;
				ugisCmdAnswer.szCmdDataLen++;
				ugisCmdAnswer.szCmdDataLen++;
//				printDbgLevelHex(DebugAlways, "DBG3007 getConfigDataToUGISBus T_ConfReadBlueUsr Block ", idxBlk);
				printDbgLevel(DebugAlways, "DBG3018 getConfigDataToUGISBus A T_ConfReadBlueUsr Keine Bluetooth User vorhanden ", "x");
				return;
			}

			if (idxBlk > 9) {
				m_nLen = 2;
				memcpy(&ugisCmdAnswer.szCmdData[1],"E",1);														// Kennung Gruppe
				ugisCmdAnswer.szCmdDataLen = m_nLen;
				ugisCmdAnswer.szCmdDataLen++;
				ugisCmdAnswer.szCmdDataLen++;
				printDbgLevelHex(DebugAlways, "DBG3017 getConfigDataToUGISBus T_ConfReadBlueUsr Block ", idxBlk);
				return;
			}

			memcpy(&ugisCmdAnswer.szCmdData[1],"D",1);  // Bluetooth User Daten
			AnzByte = 2;
			m_nLen = strlen((char*)blueDataRec->blueArray[idxBlk].sz_BlueName);
			memcpy(&ugisCmdAnswer.szCmdData[2], (char*)blueDataRec->blueArray[idxBlk].sz_BlueName, m_nLen);
			AnzByte = AnzByte + m_nLen;
			memcpy(&ugisCmdAnswer.szCmdData[AnzByte],";",1);											//
			AnzByte++;
			m_nLen = strlen((char*)blueDataRec->blueArray[idxBlk].sz_BluePwd);
			memcpy(&ugisCmdAnswer.szCmdData[AnzByte], (char*)blueDataRec->blueArray[idxBlk].sz_BluePwd, m_nLen);
			AnzByte = AnzByte + m_nLen;
			ugisCmdAnswer.szCmdDataLen = AnzByte;
			ugisCmdAnswer.szCmdDataLen++;
			ugisCmdAnswer.szCmdDataLen++;
//printDbgLevel(DebugAlways, "DBG3016 getConfigDataToUGISBus T_ConfReadBlueUsr read ", (char*)ugisCmdAnswer.szCmdData);
//		  dataBlockCount++;
		  return;
	}
//	}
}

// Daten sind ueber den UGISBus gekommen und werden ins ROM geschrieben
void writeConfigDataToROM(uint8_t subCmd, uint8_t idxBlk, uint8_t dataArr[], uint16_t dataLen) {
	uint8_t hbuf[255];
	myFlash_res_t res;
	uint8_t AnzByte = 128;
	startAdr = 0;

//	initRedCmd(myDeviceDataRec->devAddress);
	initUgisCmdSingleAdr(&ugisCmdAnswer, UgisRxData.cDevSource);
	ugisCmdAnswer.cmd2Execute = T_CONFRESULT; 			   //  Ergebnis der FLASH Programmierung zurueckgeben Funktion sendDeviceData()
	ugisCmdAnswer.cmdSub = subCmd;
	ugisCmdAnswer.idxBlock = idxBlk;

	if (T_ConfWriteConfig == subCmd) {
		startAdr = START_selfConfig;
		printDbgLevel(DebugAlways, "DBG3009 writeConfigDataToROM ", "T_ConfWriteConfig");
		furtherConfigAction = 1;									//DM231006 Nach Konfig Aenderung Daten neu initialisieren
	}

	if (T_ConfWriteRText == subCmd) {
		startAdr = START_selfRText;
		printDbgLevel(DebugAlways, "DBG3010 writeConfigDataToROM ", "T_ConfWriteRText");
		furtherConfigAction = 2;									//DM231006 Nach Ruhetext Aenderung Ruhetext neu initialisieren
		StartDelay = 0;  		//DM231006 Wenn am Master ein neuer Ruhetext geschrieben wird, diesen ueber den UGISBUS senden
	}

	if (T_ConfWriteLZ == subCmd) {
		startAdr = START_selfLZ + (AnzByte * idxBlk);
		printDbgLevelHex(DebugAlways, "DBG3015 writeConfigDataToROM T_ConfWriteLZ Block ", idxBlk);
	}

	if (T_ConfWriteVRange == subCmd) {
		startAdr = START_selfBereiche + (AnzByte * idxBlk);
		printDbgLevelHex(DebugAlways, "DBG3016 writeConfigDataToROM T_ConfWriteVRange Block ", idxBlk);
//		printDbgLevel(DebugAlways, "DBG3006 writeConfigDataToROM", "T_ConfWriteVRange");
	}

	if (T_ConfWriteMobilef == subCmd) {
		startAdr = START_selfMobilef + (AnzByte * idxBlk);
		printDbgLevelHex(DebugAlways, "DBG3017 writeConfigDataToROM T_ConfWriteMobilef Block ", idxBlk);
//		printDbgLevel(DebugAlways, "DBG3006 writeConfigDataToROM", "T_ConfWriteMobilef");
	}

	if (T_ConfWriteEspa == subCmd) {
		startAdr = START_selfEspa + (AnzByte * idxBlk);
		printDbgLevelHex(DebugAlways, "DBG3018 writeConfigDataToROM T_ConfWriteEspa Block ", idxBlk);
//		printDbgLevel(DebugAlways, "DBG3006 writeConfigDataToROM", "T_ConfWriteEspa");
	}

	if (T_ConfWriteBlueUsr == subCmd) {
		startAdr = START_selfBlueData + (AnzByte * idxBlk);
		printDbgLevelHex(DebugAlways, "DBG3018 writeConfigDataToROM T_ConfWriteBlueUsr Block ", idxBlk);
//		printDbgLevel(DebugAlways, "DBG3006 writeConfigDataToROM", "T_ConfWriteBlueUsr");
	}

	if (T_ConfWritePrjInfo == subCmd) {
		startAdr = START_selfPrjInfo;
		printDbgLevel(DebugAlways, "DBG3006 writeConfigDataToROM ", "T_ConfWritePrjInfo");
	}

	if (T_ConfWriteLicence == subCmd) {
		startAdr = START_selfLicence;
		printDbgLevel(DebugAlways, "DBG3006 writeLicenceDataToROM ", "T_ConfWriteLicence");
	}

	res = myFLASH_ERROR;
	if (startAdr != 0) {
		res = flash128Byte(startAdr, dataArr);
	}

	hbuf[0] = cMyAdr;
	if (res != myFLASH_SUCCESS) {
		hbuf[1] = 0x30;				// 0 ==> Fehlerhaft
	} else {
		hbuf[1] = 0x31;				// 1 ==> Flash erfolgreich
	}
	ugisCmdAnswer.szCmdDataLen = 2;
	memcpy(&ugisCmdAnswer.szCmdData[0], &hbuf[0], ugisCmdAnswer.szCmdDataLen);
//	redCmd.szCmdDataLen++;
}


// Konfigurations Daten aus dem UGISBus werden an Syscon gesendet
// Antwort auf den getConfigDataToUGISBus Read Befehl
void configDataToSyscon(uint8_t mySubCmd, uint8_t dataArr[], uint16_t dataLen) {
	SendData(selfCOM, mySubCmd, dataArr, dataLen);  //DM250423 an die Aktuelle Syscon Schnittstelle senden
	if (dataBlockMulti == true) {				// Nur Zaehlen wenn es mehrere Bloecke gibt
		dataBlockCount++;									//DM231026 nur auf naechsten Block springen, wenn Daten aus dem Bus gekommen sind
	} else {
		dataBlockCount = 0;
	}
//printDbgHexCom(COM7, "DBG4420  configDataToSyscon ",dataBlockCount);
}

void xBuildTimeStamp()
{
	char szMon[4] = "   ";
	/* __DATE__ ==>"Nov 16 2009" wird zu "16.11.2009 00:00"*/

	memcpy(szMon,devDate,3);
	if (strIn("Jan",szMon)) memcpy(&szBuild[3],"01",2);
	if (strIn("Feb",szMon)) memcpy(&szBuild[3],"02",2);
	if (strIn("Mar",szMon)) memcpy(&szBuild[3],"03",2);
	if (strIn("Apr",szMon)) memcpy(&szBuild[3],"04",2);
	if (strIn("May",szMon)) memcpy(&szBuild[3],"05",2);
	if (strIn("Jun",szMon)) memcpy(&szBuild[3],"06",2);
	if (strIn("Jul",szMon)) memcpy(&szBuild[3],"07",2);
	if (strIn("Aug",szMon)) memcpy(&szBuild[3],"08",2);
	if (strIn("Sep",szMon)) memcpy(&szBuild[3],"09",2);
	if (strIn("Oct",szMon)) memcpy(&szBuild[3],"10",2);
	if (strIn("Nov",szMon)) memcpy(&szBuild[3],"11",2);
	if (strIn("Dec",szMon)) memcpy(&szBuild[3],"12",2);
	memcpy(&szBuild[0],&devDate[4],2);
	memcpy(&szBuild[6],&devDate[7],4);
	memcpy(&szBuild[11],&devTime[0],2);
	memcpy(&szBuild[14],&devTime[3],2);

	if (szBuild[0] == ' ') szBuild[0] = 0x30;

/* printDbg("Date",__DATE__); */
//	printDbg("Date",szBuild);
}

void CheckConfig(void) {
	uint16_t myCS;
	deviceConfig_t myDeviceConfig;
	memcpy(&myDeviceConfig, (void *)START_selfConfig, sizeof(myDeviceConfig));  //DM240508 Programm Parameter aus dem Datenflash ins RAM
	myCS = GetIBM_CRC16((uint8_t *)START_selfConfig, 0,  125);
//	printDbgHex("DBG3393 CSExists *********** ", myDeviceConfig.CSExists);
//	printDbgHex("DBG3393 CSConfig ", myDeviceConfig.CSConfig);
//	printDbgHex("DBG3393 myCS     ", myCS);
	if (0 == myDeviceConfig.CSExists) {				// Es existiert noch keine CS (Low Level Programmierung)
		myDeviceConfig.CSExists = 1;
		myDeviceConfig.CSConfig = myCS;
		writeConfigCS(myDeviceConfig);
	} else if (1 == myDeviceConfig.CSExists)  {
		if (myCS == myDeviceConfig.CSConfig) {
			printDbgLevelHex(DebugAlways, "DBG3394 CheckConfig   Checksum OK   ",myDeviceConfig.CSConfig);
		} else {
			printDbgLevelHex(DebugAlways, "ERR3395 CheckConfig   Checksum ERROR   ",myDeviceConfig.CSConfig);
			GetSetResetIFStatus(SET_STATUS, ERR_CS_Config);		// Checksum Error in deviceConfig_t
		}
	}
}

void CheckStartPara(void) {//einmalig aufgerufen in InitDevice()
	memcpy(&progData, (void *)START_selfProgData, 128);  //DM240508 Programm Parameter aus dem Datenflash ins RAM

	printDbgLevel(DebugAlways,    "DBG4201 prgUgisContent     ",progData.prgIdentify);
	progData.prgStartCount++;
	//progData.prgUgisContent++;																	// SH260417 raus
	UgisDeviceContent = progData.prgUgisContent;								//Speicherinhalt
	if ((UgisDeviceContent < 1) || (UgisDeviceContent > 3)) {		//wenn ungueltig
		UgisDeviceContent = 1;																		//nur FAT = default
		progData.prgUgisContent = UgisDeviceContent;							//Speicherinhalt zu schreiben
	}
	printDbgLevelHex(DebugAlways, "DBG4202 prgStartCount   ",progData.prgStartCount);
	fastStartActive = progData.prgFastStart;
	printDbgLevelHex(DebugAlways, "DBG4203 fastStartActive ",fastStartActive);
	progData.prgFastStart = false;
	memcpy(progData.prgIdentify,"PrgData:\0",9);
	writeprogData();																		// Zaehler im FLASH speichern
}

void InitVersion(void)					// Versionsnummer und Geraetekennung laden
{
	char szTmp[3] = "  ";
//	printDbg("INF1010 InitVersion deviceInfo ",szAnpassung);
	memcpy(&szAnpassung[0], &deviceInfo->devFab[0],4);	//BOSCH
	memcpy(&szAnpassung[5], &deviceInfo->devBMZ[0],4);	//EAPS
	memcpy(&szAnpassung[10],&deviceInfo->devId[0],4);		//SM4_
	memcpy(&szAnpassung[15],&deviceInfo->devRel[0],2);	//02
	memcpy(&szAnpassung[17],&deviceInfo->devVer[0],1);	//a
	memcpy(&szAnpassung[18],&deviceInfo->devOpt[0],2);	//00

	//char i=0;//
	//CommTxString(COM1, "\t\tszAnpassung1:");for(i=0;i<20;i++)CommTxChar(COM1, szAnpassung[i]);//
  xBuildTimeStamp();
//	itoa(devRelease, (char *)deviceInfo->devRel, 10);

	memcpy(&szTmp[0],&deviceInfo->devRel[0],2);	//02
  devRelease = atoibf((char *)szTmp, 10);
}

void InitDevice(void)	{				// Geraet Initialisieren
	InitVersion();							// Verionsinformationen laden
	CheckConfig();
	CheckStartPara();						//UgisDeviceContent gesetzt
	InitSysMsgArr();						// Speicher fuer Systemmeldungen einmal initialisieren

	if (true == fastStartActive)
			DebugStop(0);		//DM240118

//printDbgHex("DBG4402 cSpecialOption       ",deviceConfig->cSpecialOption);
	if (deviceConfig->cSpecialOption & 0x80) {
		bluetoothActive = true;
	};
//printDbgHex("DBG4402 bluetoothActive      ",bluetoothActive);
	SetLed(LED_BETRIEB_GN, tLED_ON);		// LED auf SM4 Modul //wird nochmal überschrieben durch DispFatInformation()

	//if (deviceConfig->cAppSys1 & 0x01)	NoAlOnOff = true; SH261015 raus in letzten SysconPro entfallen
	//if (deviceConfig->cAppSys1 & 0x02)	NoStOnOff = true; SH261015 raus in letzten SysconPro entfallen

	PlugPlayActiv = deviceConfig->cAppPlugPlay;					//	Wenn Wert groesser 0, dann Plug and Play
	if(PlugPlayActiv == 4)	PlugPlayActiv=3;						//	BIT 1 =nur P&P; BIT 2 = nur Syscon; BIT 1 + 2 = 3 = Syscon - wenn nicht verfuegbar: P&P
	/*SH240206 raus - ueberall separat
	if (deviceConfig->cAppPlugPlay == 0) 	PlugPlayActiv = 1;	// DM221127 Wegen Kompatibilitaet mit alter SysconPro Version
	if (deviceConfig->cAppPlugPlay == 2) 	PlugPlayActiv = 0;	// DM221116 2 ==> nur Ausgabe wenn Syscon Texte vorhanden
	*/

	printDbgLevelHex(DebugAlways, "DBG4402 cAppPlugPlay      ",deviceConfig->cAppPlugPlay);
	printDbgLevelHex(DebugAlways, "DBG4403 PlugPlayActiv     ",PlugPlayActiv);

	switch(deviceConfig->cBmzIfDef) {			//DM210311 Ausgabe Hardware Schnittstelle zur BMZ
			case 1 : printDbgLevel(DebugAlways, "DBG4404 BMZ Schnittstelle ","RS232"); 							SetCom0_RS232(); 	SetCom0_termination();	break; // COM0 ==> BMZ Schnittstelle aktivieren
			case 2 : printDbgLevel(DebugAlways, "DBG4405 BMZ Schnittstelle ","RS485 Halb Duplex");	SetCom0_RS485HD();SetCom0_termination(); 	break; // COM0 ==> 485 voll duplex //SH200630 HD
			case 3 : printDbgLevel(DebugAlways, "DBG4406 BMZ Schnittstelle ","RS422 Voll Duplex"); 	SetCom0_RS485VD();SetCom0_termination();	break; // COM0 ==> 485 halb duplex	//SH200630 VD
			case 4 : printDbgLevel(DebugAlways, "DBG4407 BMZ Schnittstelle ","CAN BUS"); 															SetCom0_termination();	break;
	}

	if (deviceConfig->cBmzArg2 & 0x01) {
		printDbgLevel(DebugAlways, "DBG4408 BMZ Schnittstelle ","Terminierung 120 Ohm");	//nur debug geschaltet in SetCom0_termination
	} else {
		printDbgLevel(DebugAlways, "DBG4408 BMZ Schnittstelle ","Keine Terminierung");
	}
	SetMsgOffset();
	InitTexte();

	clearSyscon(0);
	clearSyscon(1);
	if (optSysconPro485 == true) {			//DM260212 COM2 als zusaetzliche SysconPro Schnittstelle
		clearSyscon(2);
	}
/*
	if (fatTextConfig->cFatTextFormat != 0xFF) {			// Eigene Meldungstexte im ROM
		devTextFormat = fatTextConfig->cFatTextFormat;
		printDbgLevelHex(DebugAlways, "DBG4409 fatTextConfig->cFatTextFormat ",devTextFormat);
	} else {
		devTextFormat = deviceConfig->cTxtFormat;				// Keine eigenen Meldungstexte
		printDbgLevelHex(DebugAlways, "DBG4410 deviceConfig->cTxtFormat ",devTextFormat);
	}
*/
	printDbgLevelInt(DebugAlways, "DBG1605 Config cDevIf     ",deviceConfig->cDevIf,3);
	//if (deviceConfig->cDevIf & 0x01) optBmzActive = true;  		// BMZ Betrieb
	if (sysconpro_config.BMZSchnittstelleAktiv()) optBmzActive = true;  		// BMZ Betrieb SH260407 bereinigt
	//if (deviceConfig->cDevIf & 0x02) optUGISBusActive = true;  // UGISBus Betrieb
	if (sysconpro_config.UGISBusAktiv()) optUGISBusActive = true;  // UGISBus Betrieb SH260407 bereinigt

	if ((deviceConfig->cUGISAnz < 2) && (optUGISBusActive == true)) {  //DM230925 Konfigurations Problem erkennen
		optUGISBusActive = false;
		printDbgLevelHex(DebugAlways, "ERR4410 Anzahl der Geräte muß größer 1 sein  IST: ", deviceConfig->cUGISAnz);
	}

	if (deviceConfig->cLanguage >= LANG_COUNT) {		//DM241104 Verwenden der Spracheinstellung
		currentLanguage = DE;
		printDbgLevelHex(DebugAlways, "ERR4412 Ungueltiger Wert fuer Variable cLanguage  ", deviceConfig->cLanguage);
	} else {
		currentLanguage = (enum language_t)deviceConfig->cLanguage;
	}
	printDbgLevelHex(DebugAlways, "DBG4411 Gerätesprache ", currentLanguage);
	memset(szBMZTyp,0,sizeof(szBMZTyp));
	if (true == optBmzActive)
		InitBMZ();   									// BMZ Schnittstelle initialisieren
	else
		InitBMZInfo();

	SetLedAllOff();//SH251203
	ResetCounterMeldungen();//alles auf ungueltige Werte -> neu zaehlen und LEDs aendern SH251203
	InitUGISBus();						// UGISBus Schnittstelle immer initialisieren: wenn inaktiv: ...return
	applyDrahtbruchConfig();		// Freigabe nach wirksamer Konfigurationsuebernahme aktualisieren.

	m_TimerBF_LedAkustikAb = SetTimer(2000, onTimerBF_LedAkustikAb);									// Brandwarn Taste AkustikAb leuchtet nur 2sec als Bestaetigung SH231212
	StoppTimer(m_TimerBF_LedAkustikAb);
}

