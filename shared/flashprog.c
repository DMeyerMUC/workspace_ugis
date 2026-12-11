/*
  *  FILE        : flashprog.c
 *	DATE        : Wed, Sep 19, 2018
 *	DESCRIPTION : flash
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CK
 *
 DM210512  DeviceConfig einige neue Variable cBmzArg1
 DM210518  section DeviceConfig Speicherzuweisung korrigiert
 SH211220 BMZ_Schraner erst mal RS232
 DM260928 UGIS Stoermeldungen
*/

#include <r_flash_rx_if.h>
#include <string.h>

#include "init.h"		//SH200701 hinzu wegen ifdef deviceSM4

//device_hw
#include "display.h"
#include "hardware.h"
#include "seriell.h"
#include "timer.h" //ReStartTimer(15min timer)
#include "moduldata.h"//FBF2LedArr()

#ifndef deviceFAT6
#include "frontend.h"
#include "fbf_ft.h"
#include "fbf.h"//SH241205 isTasterAkustikAbPressed
#else
#include "dummy_ft.h"
//extern uint16_t ContrastValue;//FAT6 sinnlos da ueber Poti
//extern uint8_t state_FBF_LED[LED_FBF_Anz];//SH220610 LEDs von BMZ gesteuert(nur in ProcessFT_LED() von BMZ geschrieben) ebenso Tastenzustand FBF
//extern uint8_t state_FAT_LED[LED_FAT_Anz];//MS220930 Merken der FAT- und SIT-LED-Zustaende
#endif

//shared
#include "utils.h"
#include "flashprog.h"
#include "syscon.h"

/*
flash_err_t fe;
flash_res_t res;
uint8_t write_buffer[32] = "Hello DataFlash\0";
flash_access_window_config_t  accessInfo;
int32_t addr;														// als int32_t sonst warning beim CF lesen
uint8_t i;
flash_lockbit_enable_t lp;
*/
struct MemWorkState	//SH230405 Zustaende in Dataflash hinterlegen(Block64)
{
	char ValidCheck[13];//Gueltigkeitspruefung
	uint16_t ContrastValue;//Wert in Speicher/Syscon 9Bit max. 0b101101000	SH230329
	//struct led leds[DEV_MAX][16];//SH240327 das geht nicht! Ist schon leds[6][16]=192Byte groß -> zu groß fuer 1Block 128Byte
	uint8_t state_FBF_LED[LED_FBF_Anz];// LEDs von BMZ (ebenso Tastenzustand FBF == LED-Zustand in Taste??) TODO
	//uint8_t state_FBF_Tasten[6];//Tasten 1...5 nicht noetig da rastfunktion nur ueber LED in Taste

};
typedef struct MemWorkState MemWorkState_t;

#ifndef deviceFAT6			//DM240403 sonst W0520177: Variable "RestoreOldLedstate" was declared but never referenced	flashprog.c	/FAT6/src/shared	line 59	C/C++ Problem
uint8_t RestoreOldLedstate=false; //nur einmalig alle alten LED-Zust. wiederherstellen
#endif

static const uint32_t OUTPUT_START_MARKER_MAGIC = 0x4C524D31UL;

typedef struct {
	uint32_t magic;
	uint32_t inverse_magic;
	uint32_t markers;
	uint32_t inverse_markers;
	uint32_t version;
	uint32_t inverse_version;
	uint32_t reserved[2];
} output_start_marker_record_t;

bool ReadOutputStartMarkers(uint8_t *markers)
{
	output_start_marker_record_t record;
	if (markers == NULL)
		return false;
	memcpy(&record, (const void *)OUTPUT_START_MARKER_ADDRESS, sizeof(record));
	if (record.magic != OUTPUT_START_MARKER_MAGIC
			|| record.inverse_magic != ~OUTPUT_START_MARKER_MAGIC
			|| record.inverse_markers != ~record.markers
			|| record.version != 1UL
			|| record.inverse_version != ~1UL
			|| (record.markers & ~0x03UL) != 0)
		return false;
	*markers = (uint8_t)record.markers;
	return true;
}

bool WriteOutputStartMarkers(uint8_t markers)
{
	flash_access_window_config_t access;
	flash_err_t error;
	output_start_marker_record_t record;
	uint8_t block[32];
	uint8_t markers_to_write = markers;
	if ((markers_to_write & (uint8_t)~0x03u) != 0)
		return false;
	if (!ReadOutputStartMarkers(&markers))
		memset(&record, 0xFF, sizeof(record));
	else
		memcpy(&record, (const void *)OUTPUT_START_MARKER_ADDRESS, sizeof(record));
	record.magic = OUTPUT_START_MARKER_MAGIC;
	record.inverse_magic = ~OUTPUT_START_MARKER_MAGIC;
	record.markers = markers_to_write;
	record.inverse_markers = ~((uint32_t)markers_to_write);
	record.version = 1UL;
	record.inverse_version = ~1UL;
	memcpy(block, &record, sizeof(block));
	error = R_FLASH_Open();
	if (error != FLASH_SUCCESS)
		return false;
	access.read_en_mask = 0xFFFF;
	access.write_en_mask = 0xFFFF;
	if (R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET, &access) != FLASH_SUCCESS
			|| R_FLASH_Erase((flash_block_address_t)OUTPUT_START_MARKER_ADDRESS, 1) != FLASH_SUCCESS
			|| R_FLASH_Write((uint32_t)block, OUTPUT_START_MARKER_ADDRESS, sizeof(block)) != FLASH_SUCCESS) {
		access.write_en_mask = 0x0000;
		R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET, &access);
		R_FLASH_Close();
		return false;
	}
	access.write_en_mask = 0x0000;
	R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET, &access);
	R_FLASH_Close();
	return memcmp((const void *)OUTPUT_START_MARKER_ADDRESS, block, sizeof(block)) == 0;
}

void InitMemLiveState(void)//bei boot pruefen ob Werte gueltig -> Werte aus Speicher ruecksichern oder Standard herstellen 128Byte
{
#ifndef deviceFAT6//FAT6 EOL
	flash_res_t res;
	union {
		uint8_t BlockArray[128];
		MemWorkState_t Zwischenspeicher;//weil ganzen Block loeschen und neu zu schreiben
	} FlashSpeicher;
	uint8_t MemValid=false;			//Werte im Flash ungueltig
	//uint8_t i=0;//debug
	//CommTxString(COM1, "\t\tInitMemLiveState");//

	//Speicher leer?
	R_FLASH_BlankCheck(START_LIVESTATE,BLANK_CHECK_SMALLEST, &res);
	if(res == FLASH_RES_NOT_BLANK)
	{
		memcpy(FlashSpeicher.BlockArray, (const void*)START_LIVESTATE,128);//128Byte in Zwischenablage
		//Speicherwerte gueltig?
		if (0==strcmp(FlashSpeicher.Zwischenspeicher.ValidCheck, "MemoryIsSafe"))
			MemValid=true;//eingelesenes gueltig -> wieder herstellen
	}

	//Flash ungueltig/leer: Standardwerte herstellen in Flash und RAM
	if(MemValid==false)
	{
		//CommTxString(COM1, "\t Speicher ungueltig: Standardwerte herstellen");//
		printDbgLevel(DebugError, "DBG6080 InitMemLiveState Speicher nicht initialisiert","->Standardwerte");
		memset(FlashSpeicher.BlockArray,0, sizeof(FlashSpeicher.BlockArray));//Init=0=LEDs aus, alle Tasten nicht gedrueckt
		strcpy(FlashSpeicher.Zwischenspeicher.ValidCheck, "MemoryIsSafe");													//Marker
		ft.ContrastValue=CONTRASTDEFAULT;																														//Standardcontrast->RAM
		FlashSpeicher.Zwischenspeicher.ContrastValue=ft.ContrastValue;															//Standardcontrast ->Flash
		//Tasten/LEDs bleiben aus
		flash128Byte(START_LIVESTATE,FlashSpeicher.BlockArray);																			//In Flash schreiben
	}

	RestoreOldLedstate=true; //spaeter nach  alle LEDs wiederherstellen

	//Werte gueltig: Flash->RAM übernehmen
	if(MemValid==true)
	{
		//CommTxString(COM1, "\t Speicher gueltig-uebernmn :");for(i=0;i<40;i++)CommTxChar(COM1, FlashSpeicher.BlockArray[i]);//
		ft.ContrastValue =	FlashSpeicher.Zwischenspeicher.ContrastValue;//Contrast
		/*erst spaeter weil noch LihtShow
		for(i=0;i<LED_FBF_Anz; i++)
			FT_Set_LED(devFBF_FT, i, (zus_t)FlashSpeicher.Zwischenspeicher.state_FBF_LED[i]);//LEDs FBF
		/*
		for(i=FT_TasteAkustikAb;i<=FT_TasteUEEPruef;i++) //Tasten wiederherstellen
			if(FlashSpeicher.Zwischenspeicher.state_FBF_Tasten[i])//1==gedrueckt
				ft.tasten[devFBF_FT][i] = UNACKED_PRESSED;//UNACKED_PRESSED = -2 #sinnlos da nur solange wirklich gedrueckt - Rastfunktion ueber LED in Taste
		*/
		printDbgLevelHex(DebugError, "DBG6081 InitMemLiveState Load from flash memory  ContrastValue  ",ft.ContrastValue);
	}

	//Contrast einstellen bei großen Display
	//if ((ft.ContrastValue < 0x00D9) || (ft.ContrastValue > 0x011B))
	if ((ft.ContrastValue < CONTRAST_MIN) || (ft.ContrastValue > CONTRAST_MAX))//SH260129
	{
		printDbgLevelHex(DebugError, "ERR6082 InitMemLiveState ContrastValue out of Range ",ft.ContrastValue);
		//CommTxString(COM1, "\t Contrastwert aus Speicher ungueltig");//
		ft.ContrastValue = CONTRASTDEFAULT;
	}
	printDbgLevelHex(DebugError, "DBG6083 InitMemLiveState Set ContrastValue  ",ft.ContrastValue);
	SetContrast(ft.ContrastValue);			//DM240308 Wenn ContrastValue initialisiert, dann muss der Kontrast gesetzt werden

	if (!FbfRetainedMaster())
		ProcessMemLiveState();//SH260922 sofort LEDs wieder herstellen(bevor UGIS laeuft

#endif
}


void ProcessMemLiveState(void) {	//Zyklisch prüfen ob reale Werte anders als in Speicher: 1. vor UGIS laeuft!
	//zueklisch aufrufen: pruefen ob Werte in RAM anders als in Flash -> in Flash schreiben
#ifndef deviceFAT6//FAT6 EOL
	uint8_t i=0;//debugausgabe
	uint8_t ChangeFlag=false;//nix geaendert
	static union
	{
		uint8_t BlockArray[128];
		MemWorkState_t Zwischenspeicher;			//weil ganzen Block loeschen und neu zu schreiben
	} OldFlashSpeicher;

	level_t current_ebene = get_current_ebene();
	if (RestoreOldLedstate && RestoreFbfMasterState())
		RestoreOldLedstate = false;
	if (current_ebene == lvl_lampentest || current_ebene == lvl_dispfatinformation)//SH240508 erst spaeter
		return;
	memcpy(OldFlashSpeicher.BlockArray, (const void*)START_LIVESTATE,128); //DM240309 Erst kopieren dann prüfen

	//Speicherabbild ungueltig? wiso bei init nicht aufgefallen? vor "if(RestoreOldLedState)"uebernehmen
	if(strcmp(OldFlashSpeicher.Zwischenspeicher.ValidCheck, "MemoryIsSafe"))
	{
		//CommTxString(COM1, "\t Speicher ungueltig ->aktuell Zust in Flash schreiben ");//
		if(RestoreOldLedstate)// Speicher ungueltig und wollte aus Speicher wieder herstellen: alles aus
			memset(OldFlashSpeicher.BlockArray, 0,128);//alles aus, -> "alles aus" uebernehmen
		ChangeFlag=true;
		printDbgLevel(DebugInternalInfo, "ERR6083 ERROR ProcessMemLiveState Werte nicht vorhanden ","MemoryIsSafe");
	}
	//else {CommTxString(COM1, "\t Speicher gueltig          :");for(i=0;i<40;i++)CommTxChar(COM1, OldFlashSpeicher.BlockArray[i]);}//

	//CommTxString(COM1, "\t\tProcessMemLiveState FBF:");for(i=0;i<LED_FBF_MAX;i++)CommTxChar(COM1, OldFlashSpeicher.Zwischenspeicher.state_FBF_LED[i]);//ROM
	//CommTxString(COM1, "\tStateFbfLed            :");for(i=0;i<LED_FBF_MAX;i++)CommTxChar(COM1, StateFbfLed[i]);//RAM


	if(RestoreOldLedstate)//SH240328 nur einmalig (nach Lightshow... alle aus)
	{
		//CommTxString(COM1, "\t\t\tLEDs/Tasten widerherstellen aus Speicher: ");//
		//for(i=0;i<LED_FBF_MAX;i++)CommTxChar(COM1, OldFlashSpeicher.Zwischenspeicher.state_FBF_LED[i]);CommTxChar(COM1, '\t ');//soll
		//for(i=0;i<LED_FBF_MAX;i++)CommTxChar(COM1, StateFbfLed[i]);//ist
		uint8_t toUGIS=false;//nur UGIS senden wenn ich BMZ habe oder wenn ich Master
		RestoreOldLedstate=false; //nur einmal

		//in StateFbfLed uebernehmen
		memcpy(StateFbfLed, OldFlashSpeicher.Zwischenspeicher.state_FBF_LED, LED_FBF_MAX);//SH260717

		//CommTxString(COM1, "\t\tRestore LEDs aus Flash:"); for(i=0;i<LED_FBF_MAX;i++)CommTxChar(COM1, StateFbfLed[i]);//
		//LEDs in StateFbfLed nach moduldata.h die ersten 10LEDs = alle FBF-LEDs inkl Betrieb(0)
		//CommTxString(COM1, "\t LED:");CommTxChar(COM1, i);CommTxChar(COM1, StateFbfLed[i]);//

		if(deviceConfig->cUGISAdr==1 && sysconpro_config.UGISBusAktiv())	toUGIS=true;//nur UGIS senden wenn ich Master(Master hat mehr recht)
		else 																															toUGIS=false;
#ifdef BMZ_AlterRedBus		//SH261012 im alten RedBus wird nix gesendet(ich bin nur Slave)
		toUGIS=false;
#endif

		for(i=1;i<LED_FBF_MAX;i++)//ohne Betriebs-LED
		{
			//alte LEDs in Arr als neu
			FBF2LedArr(i,StateFbfLed[i],toUGIS);//

			//wenn LED in Taste: Taste als gerastet
			if(i==LED_BMZ_Rueck)
			{
				if(StateFbfLed[i] == tLED_ON)//wenn LED BMZr noch an: auch Timer neu starten
				{
					ReStartTimer(m_TimerFBF15Min);// FIXME unklar wie lange dieser schon lief
					FBF_15Min_aktiv = true;
				}
				else
				{
					StoppTimer(m_TimerFBF15Min);
					FBF_15Min_aktiv = false;
				}
			}
			if(i==LED_Key_AK)//auch Taste als gerastet
			{
				FBFKey2Arr(Taste_Akustik, StateFbfLed[i], toUGIS);//SH241212
				isTasterAkustikAbPressed = StateFbfLed[i];//SH241205 gerastet
			}
			if(i==LED_Key_UE_Ab)//auch Taste als gerastet
			{
				FBFKey2Arr(Taste_UE_Ab, StateFbfLed[i], toUGIS);//SH241212
				isTasterUEEAbPressed = StateFbfLed[i];//SH241205 gerastet
			}
			if(i==LED_Key_BF)//auch Taste als gerastet
			{
				FBFKey2Arr(Taste_Brandfall, StateFbfLed[i], toUGIS);//SH241212
				isTasterBFSAbPressed = StateFbfLed[i];//SH241205 gerastet
			}
		}
		//Taste UeEpruef, BMZr immer als nicht gedrueckt! SH240529
		ft.tasten[devFBF_FT][KEY_FBF_UEPruefen] = NOT_PRESSED;
		FBFKey2Arr(Taste_UE_Pruefen, T_UP,false);
		UEP=false; isTasterUepPressed=false;
		//isTasterUEEAbPressed=false
		ft.tasten[devFBF_FT][KEY_FBF_BMZRueck] = NOT_PRESSED;
		FBFKey2Arr(Taste_BMZ_Rueck , T_UP,false);

		//CommTxString(COM1, "\t  isTasterpressed::");CommTxChar(COM1, isTasterAkustikAbPressed);CommTxChar(COM1, isTasterUEEAbPressed);CommTxChar(COM1,isTasterBFSAbPressed );//
		//CommTxString(COM1, "\t  akt.Tasten an meine BMZ in Arr:\t");//
		//for(i=0; i<10; i++){CommTxChar(COM1,ArrFBFData[i].FBFOutElement );CommTxChar(COM1,ArrFBFData[i].FBFOutState );CommTxChar(COM1,ArrFBFData[i].FBFOutProcess );CommTxChar(COM1,'\t');}//

		return;//SH260717 wenn gerade wieder hergestellt: nicht in Flash schreiben/pruefen ob gueltig...
	}

	//aktueller Kontrast mit Speicherabbild vergleichen: in Flash uebernehmen
	if(ft.ContrastValue != OldFlashSpeicher.Zwischenspeicher.ContrastValue)
	{
		//CommTxString(COM1, " Contrast");//
		ChangeFlag=true;
		printDbgLevelHex(DebugInternalInfo, "DBG6084 ProcessMemLiveState Zwischenspeicher.ContrastValue  ",ft.ContrastValue);
		OldFlashSpeicher.Zwischenspeicher.ContrastValue = ft.ContrastValue;
		//Restore: nur wenn bei Start ungueltiger Wert festgestellt - sonst in Display gespeichert
	}

	//SH260717 mit StateFbfLed[] unabh ob LEDs am FT vorhanden
	for(i=0;i<=LED_FBF_MAX; i++)
	{
		if((OldFlashSpeicher.Zwischenspeicher.state_FBF_LED[i]) != StateFbfLed[i] )//aktuell anders
		{
			OldFlashSpeicher.Zwischenspeicher.state_FBF_LED[i] = StateFbfLed[i];
			ChangeFlag=true;
		}
	}
	//Tasten: ft.tasten[devFBF_FT][cTaste] = PRESSED??? Nur solange Taste wirklich gedrueckt!! Rastfunktion ueber LED in Taste

	//wenn unterschiedlich Aenderung in Flash schreiben
	if(ChangeFlag)
	{
		//CommTxString(COM1, "\tFBF Aenderungen schreiben:\t ");for(i=0;i<=LED_FBF_MAX;i++)CommTxChar(COM1, OldFlashSpeicher.Zwischenspeicher.state_FBF_LED[i]);//for(i=0;i<40;i++)CommTxChar(COM1, OldFlashSpeicher.BlockArray[i]);//
		printDbgLevel(DebugInternalInfo, "DBG6088 ProcessMemLiveState flash128Byte  ChangeFlag ","true");
		flash128Byte(START_LIVESTATE,OldFlashSpeicher.BlockArray);
	}
#endif
}

/*
// DM230117 obsolete
void FlashDataExample(void)
{
	flash_err_t fe;
	flash_res_t res;
	uint8_t write_buffer[32] = "Hello DataFlash\0";
	flash_access_window_config_t  accessInfo;
	int32_t addr;														// als int32_t sonst warning beim CF lesen
	uint8_t i;
	flash_lockbit_enable_t lp;

	CommTxString(COM_DBG, "\nDATA Flash Example \n");

	//open
	fe = R_FLASH_Open();									// Open FIT
	CommTxString(COM_DBG, "\nOeffnen:");CommTxChar(COM_DBG, fe + 0x30);

	//schreiben einschalten lesen einschalten
	accessInfo.read_en_mask = 0x0002;			// block 64-127 enable read 2kB
	accessInfo.write_en_mask = 0x0002;		// write
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);
	CommTxString(COM_DBG, "\n LesenSchreiben einschalten");CommTxChar(COM_DBG, fe + 0x30);

	//loeschen
	fe = R_FLASH_Erase(FLASH_DF_BLOCK_64,1);
	CommTxString(COM_DBG, "\n loeschen:");CommTxChar(COM_DBG, fe + 0x30);

	//BlankCheck
	fe = R_FLASH_BlankCheck(FLASH_DF_BLOCK_64,BLANK_CHECK_SMALLEST, &res);
	CommTxString(COM_DBG, "\n BlankCheck:");CommTxChar(COM_DBG, fe + 0x30);
	if(res == FLASH_RES_BLANK)
		CommTxChar(COM_DBG, 'B');
	if(res == FLASH_RES_NOT_BLANK)
		CommTxChar(COM_DBG, '?');

	//schreiben
	addr = FLASH_DF_BLOCK_64;
	fe = R_FLASH_Write((uint32_t) write_buffer, addr, sizeof(write_buffer));
	CommTxString(COM_DBG, "\n schreiben:");CommTxChar(COM_DBG, fe + 0x30);

	//schreiben ausschalten/lesen einschalten
	accessInfo.read_en_mask = 0x0002;			//
	accessInfo.write_en_mask = 0x0000;		// write disable
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);
	CommTxString(COM_DBG, "\n Schreiben ausschalten");CommTxChar(COM_DBG, fe + 0x30);

	//BlankCheck
	fe = R_FLASH_BlankCheck(FLASH_DF_BLOCK_64,BLANK_CHECK_SMALLEST, &res);
	CommTxString(COM_DBG, "\n BlankCheck:");CommTxChar(COM_DBG, fe + 0x30);
	if(res == FLASH_RES_BLANK)
		CommTxChar(COM_DBG, 'B');
	if(res == FLASH_RES_NOT_BLANK)
		CommTxChar(COM_DBG, '?');

	//lesen
	CommTxString(COM_DBG, "\n Inhalt FlashBlock64:");CommTxString(COM_DBG,(char *) addr);			// read data flash

	//lesen und schreiben ausschalten
	accessInfo.read_en_mask = 0x0000;			// read disable
	accessInfo.write_en_mask = 0x0000;		// write disable
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);
	CommTxString(COM_DBG, "\n LesenSchreiben aus:");CommTxChar(COM_DBG, fe + 0x30);

	//schließen
	fe = R_FLASH_Close();									// Close FIT
	CommTxString(COM_DBG, "\nSchliessen:");CommTxChar(COM_DBG, fe + 0x30);

	CommTxString(COM_DBG,"\n\n");
}
*/
/* DM230117 obsolete
void FlashRomExample(void)
{
	fe = R_FLASH_Open();
	DispCursSet(2,0);		DispChar(fe + 0x30);

	fe = R_FLASH_Control(FLASH_CMD_STATUS_GET,  NULL);
	DispCursSet(2,1);		DispChar(fe + 0x30);

	R_BSP_InterruptsDisable();

	fe = R_FLASH_Erase(FLASH_CF_BLOCK_30,1);
	DispCursSet(2,2);		DispChar(fe + 0x30);

	addr = FLASH_CF_BLOCK_30;
	fe = R_FLASH_Write((uint32_t) &write_buffer[0], addr, ROM_PROGRAM_SIZE);
	DispCursSet(2,4);			DispChar(fe + 0x30);

	R_BSP_InterruptsEnable();

//	fe = R_FLASH_BlankCheck(FLASH_CF_BLOCK_30,BLANK_CHECK_SMALLEST,&res);
//	DispCursSet(2,4);			DispChar(fe + 0x30);

	addr = FLASH_RCF_BLOCK_30;				// zum lesen die addr benutzen
	DispCursSet(2,5);			DispChar(*((uint8_t *) addr));
	DispCursSet(2,6);			DispChar(*((uint8_t *) addr+1));
	CommTxString(COM_DBG,(char *) addr);

	fe = R_FLASH_Close();
	DispCursSet(2,7);			DispChar(fe + 0x30);

}
*/
/* DM230117 obsolete
void ReadBlock3031(void)				// Test Ausgabe
{
	int32_t addr;

	addr = FLASH_RCF_BLOCK_30;
	CommTxString(COM_DBG, (char *) addr);
	addr = FLASH_RCF_BLOCK_31;
	CommTxString(COM_DBG, (char *) addr);
	CommTxString(COM_DBG, "\n\n");
}
*/
/* DM230117 obsolete
void Read_DF(void)
{
	// int32_t addrDF;
	// addrDF = FLASH_DF_BLOCK_0;

	fe = R_FLASH_Open();

	accessInfo.read_en_mask = 0x0001;			// block 0-63 enable read 2kB
	accessInfo.write_en_mask = 0x0000;		// write
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);

	CommTxString(COM_DBG, deviceConfig->szDevAlias);

	accessInfo.read_en_mask = 0x0000;
	accessInfo.write_en_mask = 0x0000;
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);

	CommTxString(COM_DBG,"\n\n");
	fe = R_FLASH_Close();

}
*/
/* DM230117 obsolete
fat_header_t CopyHeader(fat_header_t Ziel, fat_header_t Quelle)
{
	flash_err_t fe;
	flash_res_t res;
	fat_header_t ret;
	flash_access_window_config_t  AccessInfo;
	uint8_t hbuffer[2048];

	printDbg("szDevServer ", deviceConfig->szDevId);

	fe = R_FLASH_Open();
	printDbgInt("R_FLASH_Open     ", fe, 3);

	AccessInfo.read_en_mask 	= 0x0009;																	// read 	block 0-63, Header HeaderA_Master, block 192-255, Header HeaderA_Kopie
	AccessInfo.write_en_mask 	= 0x0009;																	// write	""

	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &AccessInfo);			// open
	printDbgInt("R_FLASH_Control  ", fe, 3);

	fe = R_FLASH_Erase((flash_block_address_t) Ziel,64);
	printDbgInt("R_FLASH_Erase    ", fe, 3);

	fe = R_FLASH_BlankCheck(Ziel, BLANK_CHECK_ENTIRE_BLOCK, &res); 			// ????
	printDbgInt("R_FLASH_BlankCheck", fe, 3);
	printDbgInt("Result", res, 3);
	printDbgInt("Flash Type", FLASH_TYPE, 3);

	memcpy(hbuffer, (uint8_t *) Quelle, Header_Size);										// Quelle in Puffer für Programmieren

	fe = R_FLASH_Write((uint32_t) hbuffer, Ziel, Header_Size);					// write flash
	printDbgInt("R_FLASH_Write    ", fe, 3);

	if(!memcmp((void *)Ziel, (void *)Quelle, Header_Size))							// mit orginal vergleichen
		ret = COPY_SUCCESS;
	else
		ret = COPY_ERROR;

	printDbgInt("Compare          ", ret, 3);

	AccessInfo.read_en_mask 	= 0x0001;																	// read 	block 0-63, Header HeaderA_Master, block 192-255, Header HeaderA_Kopie
	AccessInfo.write_en_mask 	= 0x0000;																	// write	""

	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &AccessInfo);			// close

	R_FLASH_Close();
	printDbg("szDevServer ", deviceConfig->szDevId);

	return(ret);
}
*/

//myFlash_res_t flash128Byte(flash_block_address_t Ziel, uint8_t flashData[])
myFlash_res_t flash128Byte(uint32_t Ziel, uint8_t flashData[])
{
	flash_err_t fe;
	flash_res_t res;
	myFlash_res_t ret;
	flash_access_window_config_t  AccessInfo;

//	printDbg("szDevServer ", deviceConfig->szDevId);

	fe = R_FLASH_Open();
//	printDbgInt("R_FLASH_Open     ", fe, 3);

	AccessInfo.read_en_mask 	= 0xFFFF;																	// read 	block 0-63, block 64-127, block 128-191,
	AccessInfo.write_en_mask 	= 0xFFFF;																	// write	""

	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &AccessInfo);			// open
//	printDbgInt("R_FLASH_Control  ", fe, 3);

	fe = R_FLASH_Erase((flash_block_address_t) Ziel, 4);     						// 4 * 32 byte ==> 128 Byte
//	printDbgInt("R_FLASH_Erase    ", fe, 3);

//	fe = R_FLASH_BlankCheck(Ziel, BLANK_CHECK_ENTIRE_BLOCK, &res); 			// ????
	fe = R_FLASH_BlankCheck(Ziel, BLANK_CHECK_SMALLEST, &res); 			// ????
//	printDbgInt("R_FLASH_BlankCheck", fe, 3);
//	printDbgInt("Result", res, 3);
//	printDbgInt("Flash Type", FLASH_TYPE, 3);

//	memcpy(hbuffer, (uint8_t *) Quelle, Header_Size);										// Quelle in Puffer für Programmieren

//	fe = R_FLASH_Write((uint32_t) hbuffer, Ziel, 128);					// write flash
	fe = R_FLASH_Write((uint32_t) &flashData[0], Ziel, 128);					// write flash
//	printDbgInt("R_FLASH_Write    ", fe, 3);

	if(!memcmp((void *)Ziel, (void *)flashData, 128))							// mit orginal vergleichen
		ret = myFLASH_SUCCESS;
	else
		ret = myFLASH_ERROR;

//	printDbgInt("Compare          ", ret, 3);

	AccessInfo.read_en_mask 	= 0xFFFF;																	// read
	AccessInfo.write_en_mask 	= 0x0000;																	// write

	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &AccessInfo);			// close

	R_FLASH_Close();

	if (fe != FLASH_SUCCESS) {
		printDbgLevelInt(DebugAlways, "flash128Byte ", fe,1);
	}
	return(ret);
}
/*
void flashRText(uint32_t flashAdr, uint8_t dataKTxt[])
{
	myFlash_res_t res;
	res = flash128Byte(flashAdr, dataKTxt);
	if (res != myFLASH_SUCCESS) {
		printDbgInt("ERR9116 Flash RText ", res, 1);
	}
}

void flashLZ(uint32_t flashAdr, uint8_t dataLZ[])
{
	myFlash_res_t res;
	res = flash128Byte(flashAdr, dataLZ);   // START_selfLZ + offset
	if (res != myFLASH_SUCCESS) {
		printDbgInt("ERR9117 Flash LZ ", res, 1);
	}
}
*/
/*  DM230117 obsolete
void OpenDF(void)			// NUR für TEST
{
	flash_access_window_config_t  AccessInfo;

	fe = R_FLASH_Open();
	AccessInfo.read_en_mask 	= 0xffff;			// block 0-63,
	AccessInfo.write_en_mask 	= 0xffff;			// write

	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &AccessInfo);

	CommTxString(COM_DBG, "\n");
	CommTxArr(COM_DBG, (uint8_t *) HeaderA_Master,20);
	CommTxString(COM_DBG, "\n");
	CommTxArr(COM_DBG, (uint8_t *) HeaderA_Kopie,20);

}
*/

void Init_DataFlash_Read(void)
{
	flash_err_t fe;
	flash_access_window_config_t  accessInfo;
	fe = R_FLASH_Open();
	printDbgLevelInt(DebugInternalInfo, "DBG3400 Flash Open rc  ", fe, 3);
//	accessInfo.read_en_mask = 0x0001;			// block 0-63 enable read 2kB
//	accessInfo.read_en_mask = 0x0009;			// block 0-63 und 192-255 enable read 2kB
	accessInfo.read_en_mask = 0xFFFF;			// block 0-63 enable read 2kB
	accessInfo.write_en_mask = 0x0000;		// write
	fe = R_FLASH_Control(FLASH_CMD_ACCESSWINDOW_SET,  &accessInfo);
	printDbgLevelInt(DebugInternalInfo, "DBG3401 Set Flash rights rc  ",fe,3);

}

void R_FlashFirmwareCopy(void)
{
	uint8_t * p_rom_section;    // ROM source location
	uint8_t * p_ram_section;    // RAM copy destination
	uint32_t  bytes_copied;

	p_ram_section = (uint8_t *)__sectop("RPFUPDATE");																// Initialize pointers
	p_rom_section = (uint8_t *)__sectop("PFUPDATE");

	for (bytes_copied = 0; bytes_copied < __secsize("PFUPDATE"); bytes_copied++)		// Copy code from ROM to RAM
	{
			p_ram_section[bytes_copied] = p_rom_section[bytes_copied];
	}
}

void R_Firmware_Open(void)
{
	R_FLASH_Close();								// Schliessen notwendig ????
	R_FlashFirmwareCopy();					// copy in RAM
	R_FLASH_Open();									// OPEN Flash
	R_BSP_InterruptsDisable();			// INT OFF
																	// disable Watchdog !!!! fals > 4s noch einfügen
	R_FirmwareInit();								// Jump in RAM section FUPDATE
}

//----------------------------------------------------------------------------------------------------
#pragma section FUPDATE						// Funktionen für Firmware update dann -> kein Zugriff auf flash !!!
																	// Alles muß hier neu definiert werden
void SoftwareReset(void);
void InHw(void);
void ledon1(void);
void ledon2(void);
void ledoff(void);
//void Write256kB(void);
//void CopyFirmware12(void);
void CopyFirmware21(void);

void 	R_FirmwareInit(void)
{
	ledoff();
	ledon1();
//	CopyFirmware12();
	CopyFirmware21();

	nop();

	SoftwareReset();
}

/*
void Write256kB(void)
{
	uint32_t p_firm;
	uint32_t copied;
	uint8_t buf[128]="012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789\0";

	p_firm = FLASH_CF_BLOCK_45;
	R_FLASH_Erase(FLASH_CF_BLOCK_38,8);

	for(copied=0; copied < 2048; copied++)
	{
		R_FLASH_Write((uint32_t) &buf[0], p_firm, ROM_PROGRAM_SIZE);
		p_firm = p_firm + 128;
	}
}
*/
/*
void CopyFirmware12(void)
{
	int32_t 	firm1;
	uint32_t 	firm2;
	uint8_t 	buf[128];
	uint32_t 	i=0,j=0;

	firm1 = FLASH_RCF_BLOCK_53;
	firm2 = FLASH_CF_BLOCK_45;

//	R_FLASH_Erase(FLASH_CF_BLOCK_38,8);
	R_FLASH_Erase(FLASH_CF_BLOCK_45,8);

	while(j < 2048)
	{
		for(i=0;i<ROM_PROGRAM_SIZE;i++)
			buf[i] = *((uint8_t *)(firm1 + i));

		R_FLASH_Write((uint32_t) buf, firm2, ROM_PROGRAM_SIZE);

		firm1 = firm1 + ROM_PROGRAM_SIZE;
		firm2 = firm2 + ROM_PROGRAM_SIZE;

		j++;
	}
}
*/
void CopyFirmware21(void)
{
	int32_t 	firm1;
	uint32_t 	firm2;
	uint8_t 	buf[128];
	uint32_t 	i=0,j=0;
	uint16_t   AnzLoop;

	firm1 = START_FirmwareCpy;		//DM201029
	firm2 = FLASH_CF_BLOCK_53;		// Adresse ist immer Block 53

#ifdef ProgSize256
	R_FLASH_Erase(FLASH_CF_BLOCK_53,8);   // 8 -> 256 KByte
	AnzLoop = 0x800;											// 0x800 -> 256 KByte
#else
	R_FLASH_Erase(FLASH_CF_BLOCK_53,6);   // 6 -> 192 KByte
	AnzLoop = 0x600;											// 0x600 -> 192 KByte
#endif

	// Start Programmspeicher umkopieren
	while(j < AnzLoop)				//
	{
		for(i=0;i<ROM_PROGRAM_SIZE;i++)
			buf[i] = *((uint8_t *)(firm1 + i));

		R_FLASH_Write((uint32_t) buf, firm2, ROM_PROGRAM_SIZE);

		firm1 = firm1 + ROM_PROGRAM_SIZE;
		firm2 = firm2 + ROM_PROGRAM_SIZE;

		j++;
	}
	// Ende Programmspeicher umkopieren

	// Start VIXEDVEC Tabell umkopieren   0xFFFFEF80 nach 0xFFFFFF80
	firm1 = 0xFFFFEF80;			// FLASH_RCF_BLOCK_1;
	firm2 = 0x00FFFF80;			// FLASH_CF_BLOCK_0;

	R_FLASH_Erase(FLASH_CF_BLOCK_0,1);
	for(i=0;i<ROM_PROGRAM_SIZE;i++)
		buf[i] = *((uint8_t *)(firm1 + i));
	R_FLASH_Write((uint32_t) buf, firm2, ROM_PROGRAM_SIZE);
	// Ende VIXEDVEC

}

void InHw(void)
{
	PORT8.PDR.BYTE |= 0x0f;					// FAT LED 5mm
	PORT7.PDR.BYTE |= 0x0f;					// FAT LED in Tastern
}

void SoftwareReset(void)
{
	SYSTEM.PRCR.WORD = 0xA503u;			// Protection off
	SYSTEM.SWRR = 0xA501; 					// Reset Board
	SYSTEM.PRCR.WORD = 0xA500u; 		// Protection on
}

void ledon1(void)
{
	PORT8.PODR.BYTE |= 0x03;
	PORT7.PODR.BYTE |= 0x03;
}

void ledon2(void)
{
	PORT8.PODR.BYTE |= 0x0c;
	PORT7.PODR.BYTE |= 0x0c;
}

void ledoff(void)
{
	PORT8.PODR.BYTE &= ~0x0f;
	PORT7.PODR.BYTE &= ~0x0f;
}
#pragma section  // Ende Section FUPDATE

/* DM190621

		Bedeutung cDevIf Device Interface frueher DIP
			Bit0  01H BMZ Betrieb
			Bit1  02H UGISBus Betrieb

		Bedeutung cDevSys
			Bit0  01H Erweiterte Strom und Spannungsüberwachung  DM230114

		Bedeutung cBmzAdr	Byte	Adresse oder Parameter für die BMZ Anpassung
			0x02	Bosch Anpassung   ==> FPA Mode
			0xNN	NN Adresse die an BMZ übermittelt wird, wenn Anpassung dies unterstützt

		Bedeutung cBmzIfDef  Parameter der BMZ Schnittstelle
			Bit0  01H RS232
			Bit1 	02H RS485 Halb Duplex
			Bit2	04H RS422 Voll Dublex
			Bit3	08H CAN Bus

		Bedeutung cBmzArg1   BMZ Parameter 1
			Bit0  01H	Wenn gesetzt, dann Zeit aus BMZ übernehmen
			Bit1	02H	passiv Datenverkehr(nur mithoeren) bei Webacc

		Bedeutung cBmzArg2   Terminierung
			Bit0  01H	 Terminierung mit 120 Ohm im RS422 / RS485 Betrieb

		Bedeutung cDevOptA     //DM230405
			Bit0  01H FBF "als anderes Gerät ausgeben"						SiemensFC20: SIT/WA als FBF-B ausgeben | TycoRBus FBF-C als FBF-B ausgeben
			Bit1	02H	Gerät verwendet alternatives Kommunikationsprotokoll  //DM251113

		Bedeutung cFbfPara1 //SH230329 mit DM besprochen
			Bit0  01H frei (ehem. FBF "Gerät hat FBF" - gibts nicht mehr seit Apr2026)
			Bit1  02H FBF SM4KM Akustik ab als Taster / Schalter
			Bit2  04H
			Bit3	08H

		Bedeutung cOptIf1
			Bit0  01H   Bosch     ESPA  auf Text warten
			Bit1  02H 	Tyco      FBF-B  Punkt statt Trennstrich
			Bit2  04H 	Profisys  Texte nur in Zeile 2 SH261029 raus: obsolete da "Neuer Standard" immer Zeile 2-3)
			Bit3  08H 	FS20      Meldertyp in Text 1
			Bit4	10H 	Tyco/Protec			Logische Meldegruppen (Gruppe als BMZ/Ring anstatt Zone)
			Bit5	20H		Tyco			Batteriestoerung/Ladungsausfall/Netzstörung anzeigen (Strom Meldungen anzeigen)
			Bit6  40H   Daitem    Alarmierung auch an andere Zentralen aktivieren

		Bedeutung cOptIf2     Platzhalter

		Bedeutung cSpecialOption
			Bit0  01H   Akustik stumm = Taste "Summer ab" >5sec															(SIT und Webacc Sonderoptionen)
			Bit1  02H   BMZ rückstellen = Tasten "Hoch" und "Runter" gleichzeitig >5sec     (SIT und Webacc Sonderoptionen)
			Bit8  80H		 Device unterstuetzt Bluetooth							 DM250527

		Bedeutung cLanguage
						00		Sprache Deutsch Standard Einstellung
						01		Englisch
						02		Tschechisch
						03		Französisch

		Bedeutung von cAppPlugPlay  Auswerten von
			Bit0	01H Plug and Play
			Bit1	02H Syscon Texte
			Bit2	04H Syscon Texte sonst Plug and Play

		Bedeutung von cViewRText
			Bit0	01H Ruhetexte anzeigen

		Bedeutung von cViewCursor  DM230114
			Bit0	01H Cursor anzeigen
			Bit1	02H Datum und Uhrzeit anzeigen

		Bedeutung von cAppMsg1  Auswerten von	//SH221004 geändert wie in Syscon
			Bit0	01H Alarme
			Bit1	02H Störungen
			Bit2	04H Abschaltungen
			Bit3	08H Voralarme //SH230524 nun nur VA(bisher auch TAL)
			Bit4	10H Systemstoerungen
			Bit5	20H Systemabschaltungen
			Bit6	40H techn. Alarme(TAL) früer:Steuergruppen  "BFSTEUERUNG"
			Bit7	80H Revisions Alarme

		Bedeutung von cAppMsg2  Auswerten von
			Bit0	01H UGIS Geraete Stoemeldungen 			//DM260928 UGIS Stoermeldungen
			Bit1	02H Reserve
			Bit2	04H Reserve
			Bit3	08H Reserve
			Bit4	10H Reserve
			Bit5	20H Reserve
			Bit6	40H Reserve
			Bit7	80H Reserve

		Bedeutung cAppSys1
			//Bit0	01H Abschaltungen steuern Alarme																				 SH261015 raus in letzten SysconPro entfallen
			//Bit1	02H Abschaltungen steuern Störungen																			 SH261015 raus in letzten SysconPro entfallen

		Bedeutung cAppSys2
			//Bit0	01H Melderselektion   DM250428 ersetzt durch cAppPlugPlay							 SH261015 raus in letzten SysconPro entfallen
			Bit1	02H Bereichsanzeige
			//Bit2	04H Störung und Abschaltung gleicher Text1 wie bei Alarme								 SH261015 raus in letzten SysconPro entfallen
			Bit3	08H Technische Alarme als Alarm anzeigen(Standard: Störungen) DM221013

		Bedeutung cRedDef1
			Bit0	01H Nur UGISBus Kanal A

		Bedeutung cAppSummer  DM230114
			Bit0	01H Taste Summer Ab zur BMZ schicken, wenn Anpassung dies unterstützt
			Bit1	02H Bei Leitungsstörung wird jede 10 Minuten ein Akustisches Signal gegeben
			Bit2	04H Kein Cursor (Funktionsanzeige aus)
			Bit3  08H frei
			Bit4	10H Summer pulsierend bei Störung
			Bit5	20H Summer permanent  bei Störung
			Bit6	40H Summer pulsierend bei Abschaltung
			Bit7	80H Summer permanent  bei Abschaltung

		Bedeutung cAppLED
			Bit0  01H LED Ebene blinkt bei Stoerung und Abschaltung DM230114
			Bit1  02H Auto. Wechsel in Stoer Ebene, wenn ST und kein AL  DM230114


		Bedeutung cAppExt1    Extention 1
			Bit0  01H 	// FREI Technische Alarme für ESPA DM260928 wird nicht mehr benoetigt
			Bit1  02H		// Betriebsart München Stadt
			Bit2  04H		// Sondertext ÜE-Störung (München)
			Bit3  08H		// Optinon Meldernummer 0 durch 1 ersetzen Vorgabe Feuerwehr DM251126

		Bedeutung cAppExt2
			Bit0  01H 	// Frei
			Bit1  02H		// Frei

		Bedeutung cAppExt3   Platzhalter
		Bedeutung cAppExt4   Platzhalter

		Bedeutung cTxtFormat	Variable ist obsolete 	Wenn Texte vorhanden befindet sich die Konfiguration in fatTextConfig
			01H			2 Zeilen Standard		Melder 2-stellig		obsolete
			02H 		2 * 20 Zeichen
			03H 		3 Zeilen Standard		Melder 2-stellig		obsolete
			04H 		3 * 20 Zeichen
			05H			2 Zeilen Standard		Melder 3-stellig		replace 01
			06H 		3 Zeilen Standard		Melder 3-stellig		replace 03

		Bedeutung cExtDevice
			Bit0  01H  ESPA Meldungen
			Bit1	02H	 SMS via GSM Modem
			Bit2	04H	 WEB Accessor
			Bit3	08H	 Forward BMZ-Protokoll
			Bit4	10H	 Bluetooth Interface

		Bedeutung cDeviceIn1		Funktion fuer Eingang 1 IN1  DM251015 Funktion fuer IN1
			01			Wartungsmodus
			02			LED 1 im FAT wird angesteuert
			03			LED 2 im FAT wird angesteuert
			04			LED 3 im FAT wird angesteuert
			05			LED 4 im FAT wird angesteuert

		Bedeutung cDeviceIn2		Funktion fuer Eingang 2 IN2
			01			Wartungsmodus
			02			LED 1 im FAT wird angesteuert
			03			LED 2 im FAT wird angesteuert
			04			LED 3 im FAT wird angesteuert
			05			LED 4 im FAT wird angesteuert

		Bedeutung cDeviceOut1		Funktion fuer den Relais Ausgang im SM4
			00			Geraetestoerung
			01			Feueralarm

*/
/*
Projekt Explorer -> Projekt -> rechte Maustaste
Settings -> c/C++ Build -> Settings
Rechtes Fenster
Tool Settings -> Linker -> Section
Auf Button ... klicken
Section CDeviceInfo_1 0xFFF2FF00  bei Programmspeicher 192 KByte
Section CDeviceInfo_1 0xFFF3FF00  bei Programmspeicher 256 KByte
*/
// Section entspricht Struktur deviceConfig_t in syscon.h
// Zuweisung zu section in syscon.c Zeile 108
// deviceConfig_t *deviceConfig = (deviceConfig_t*)__sectop("CDeviceConfig_1");
// Zugriff ueber deviceConfig
// Bsp.: deviceConfig->cBmzIfDef
#pragma section DeviceConfig			// HeaderA 2048 Byte

// 128 Byte Geräte und Meldungs Konfiguration
// 128 Byte Ruhetexte
// 256 Byte LZ Zuweisung

// Start FLASH_DF_BLOCK_0
const uint8_t szDevId[16]					= "0123456789     \0";// 00 15 Seriennummer (FTZ)  zur Zeit 7 Stellen
const uint8_t szDevName[16]				= "               \0";// 16 31 Geraete Name

 //----------
#if defined(deviceSM4) || defined(deviceSM4_1a) //SH210621 beide HW-Staende nur TEST
	const uint8_t cDevIf						= 0x01;						  	// 32	   siehe oben Bit0 BMZ; Bit1 UGISBus => 0x02=nur UGISBus
#else//FAT6, SIT, FBF, Webacc...
	const uint8_t cDevIf						= 0x01;						  	// 32	   siehe oben Bit0 BMZ; Bit1 UGISBus => 0x02=nur UGISBus(03=BMZ+UGISBus)
#endif
const uint8_t cDevSys						  = 0x00;						 	  // 33    siehe oben

//BMZ-Adr
#if defined(BMZ_Daitem)
	const uint8_t cBmzAdr						= 0x08;							// 34    Bei Daitem Anpassung ist 8 Standard
#elif defined(BMZ_TycoRBUS)// FBF: Abr3 | SIT Adr.4
	#ifdef deviceFBF_C
		const uint8_t cBmzAdr					= 0x03;							// BMZ Adr FBF-C = 3
	#else
		const uint8_t cBmzAdr					= 0x04;							// BMZ Adr SIT = 4
	#endif
#else
	const uint8_t cBmzAdr						= 0x01;							// 34    Geraete Adresse die an die BMZ weitergegeben wird
#endif

//BMZ-Schnittstelle cBmzIfDef = 01 => RS232; 02 => RS442 Halb; 03 => RS485 Voll Duplex; 04 => CAN Bus
//CAN:
#if defined(BMZ_Daitem)//CAN
	const uint8_t cBmzIfDef					= 0x04;						// 35    BMZ Schnittstelle =CAN
//RS232:
#elif defined(BMZ_Teletek_Expera) || defined(BMZ_TycoProfile) || defined(BMZ_Protec) || defined(BMZ_CTec) || defined(BMZ_CTec_CZ) || defined(BMZ_ESSER) || defined(BMZ_Inspire) || defined(BMZ_NF30xx) || defined(BMZ_NF40xx) || defined(BMZ_BC600) || defined(BMZ_Sigmasys) || defined(BWZ_Schraner) || defined(BMZ_Teletek) || defined(BMZ_Sigmasys)//RS232
	const uint8_t cBmzIfDef					= 0x01;							// 35    BMZ Schnittstelle 01 => RS232
//RS485VD(4Draht)
#elif defined(BMZ_Integral) || defined(BMZ_BOSCH)//SH250312 Bosch Standard RS422
	const uint8_t cBmzIfDef					= 0x03;							// 35    BMZ Schnittstelle  RS485 Vollduplex
//RS485-HD(2Draht)
#else//#elif defined(BMZ_NSC) || defined(BMZ_Flex) || defined(BMZ_Schraner) || defined(BMZ_TycoRBUS) || BMZ_Telenot
	const uint8_t cBmzIfDef					= 0x02;							// 35    BMZ Schnittstelle 02 => RS442 Halbduplex
#endif

const uint8_t cBmzArg1						= 0x01;							  // 36 01=>BMZ-Zeit uebernehmen; 02=>nur mithoeren bei Webacc

//BMZ Terminierung Bus
#if defined(deviceFBF_C) && (defined(BMZ_TycoRBUS) || defined(BMZ_NSC)	)					//SH230824 auch NSC FBF-C gesetzt SH231124 nur FBF-C(SIT Tyco nicht gewuenscht)
	const uint8_t cBmzArg2					= 0x01;							  // 37 Busterminierung gesetzt
#else
	const uint8_t cBmzArg2					= 0x00;							  // 37 Terminierung BMZ-Schnittstelle inaktiv
#endif

	const uint8_t cDevOptA					= 0x00;								  // 38 Geraete Optionen
	const uint8_t cFbfPara1					= 0x00;								// 39 FBF Definition siehe oben  SH260522 "#ifdev device_mit FBF" raus weil gibts nicht mehr
	const uint8_t cOptIf1  						= 0x00;								// 40 Optionen fuer BMZ Interface Definition siehe oben
	const uint8_t cOptIf2  						= 0x00;								// 41 Optionen fuer BMZ Interface Definition siehe oben
	const uint8_t cSpecialOption			= 0x00;								// 42 Sonderoptionen 	Definition siehe oben
#if defined(BMZ_Protec) || defined(BMZ_CTec_CZ)
	const uint8_t cLanguage 					= 0x01;								// Tschechisch
#else
	const uint8_t cLanguage 					= 0x00;								// 43 Sprachauswahl   Definition siehe oben
#endif
	const uint8_t szBmzDummy[4]				= {0,0,0,0};    		  // 44 .. 47 Platzhalter

	const uint8_t cUGISAdr						= 0x01;								// 48 Adresse des Geraets  Es gibt keine Adresse 0
	const uint8_t cUGISAnz						= 0x01;								// 49 Anzahl Geraete im RED Bus

//UGIS-Bus Singlebus
#if defined(deviceFBF_C)	|| defined(BMZ_Protec) || defined(BMZ_CTec_CZ) || defined(BMZ_TycoRBUS)//Tyco und NSC(Mail Herr Hein 230801); Tyco auch SIT, In CZ auch nur Einkanal
 const uint8_t cRedDef1	  				= 0x01;								// 50 UGISBus Definition 0 siehe oben Austria nur einkanal
#else
 const uint8_t cRedDef1	  				= 0x00;								// 50 UGISBus Definition 0 siehe oben Standard redundant
#endif

 //Ruhetext - vordefiniert siehe unten
#ifdef BMZ_TycoRBUS
 const uint8_t cViewRText					= 0x01;								// 51 Kundentext anzeigen Tyco
 const uint8_t cViewCursor				= 0x02;								// 52 Cursor 01 ->  Cursor, 02 -> Datum und Zeit
#else
 const uint8_t cViewRText					= 0x00;								// 51 Kundentext anzeigen
 const uint8_t cViewCursor				= 0x02;		  					// 52 Cursor 01 |Cursor 02 -> Datum und Zeit
#endif

	const uint8_t cRedBAdr						= 0x01;								// 53 DM260619 Spezialfall Schraner REDB  Redbus Interface
	const uint8_t cRedBAnz						= 0x01;								// 54 Anzahl Geraete im RED Bus
	const uint8_t szRedDummy[9]			  = {0,0,0,0,0,0,0,0,0}; // 55 63 Platzhalter
//	const uint8_t szRedDummy[11]		= {0,0,0,0,0,0,0,0,0,0,0}; // 53 63 Platzhalter

	//-----------------------------------------------
	const uint8_t cAppPlugPlay				= 0x01;								// 64 Plug and Play  Definition siehe oben
	const uint8_t cAppMsg1						= 0x37;								// 65 System Definition siehe oben //0x07= AL,St,Ab=Standard;  0x8F=Al,St,Ab,VA,Rev SH230721 nun alle da BF nicht hier
	const uint8_t cAppMsg2						= 0x01;								// 66 System Definition siehe oben		// 0x01 -> Geraetestoerungen anzeigen
	const uint8_t cAppSys1						= 0x00;								// 67 System Definition siehe oben
	const uint8_t cAppSys2						= 0x00;								// 68 System Definition siehe oben
	#if defined(deviceSIT_FT) && defined(BMZ_TycoRBUS)
			const uint8_t cAppSummer			= 0x10;								// 69 Summer Definition siehe oben SH240514 SIT Tyco soll bei Stö Summer
	#else
		#if defined(deviceFAT_FT) || defined(deviceFBT_FT)
			const uint8_t cAppSummer			= 0x02;								// 69 Summer Definition siehe oben. Bei FAT und FBF ist Summer bei Leitungsstoerung Standard wegen VdS
		#else
			const uint8_t cAppSummer			= 0x00;								// 69 Summer Definition siehe oben
		#endif
	#endif
	const uint8_t cAppLED							= 0x00;								// 70 LED Definition siehe oben
	const uint8_t cAppPar1						= 0x00;								// 71 Platzhalter
	const uint8_t cAppExt1						= 0x00;								// 72 Definition siehe oben
	const uint8_t cAppExt2						= 0x00;								// 73 Definition siehe oben
	const uint8_t cAppExt3						= 0x00;								// 74 Definition siehe oben
	const uint8_t cAppExt4						= 0x00;								// 75 Definition siehe oben
	const uint8_t szAppDummy[4]		  	= {0,0,0,0}; 	        // 76 79 Platzhalter

	//-----------------------------------------------
	const uint8_t cTxtFormat					= 0x00;								// 80    Definition siehe oben  Variable ist obsolete neu siehe fatTextConfig
	const uint8_t szTxtOffset[6]			= {0,0,0,0,0,0};			// 81 86 Meldergruppen Offset
	const uint8_t szTxtFormat[8]		  = "     /# ";					// 87 94 Formatierung fuer Gruppen und Melderanzeige
	const uint8_t cRTxtFormatEnd			= 0x00;								// 95    Stringende szTxtFormat

	//-----------------------------------------------
	const uint8_t cExtDevice					= 0x00;								// 96    Externes Geraet wird über SysconPro definiert
	const uint8_t cESPAVersion		  	= 0x00;								// 97    Dummy fuer ESPA Version ESPA_VERSION
	const uint8_t cmobileFVersion   	= 0x00;								// 98    Dummy fuer mobileF Version MOBILEF_VERSION
	const uint8_t szExtDummy[5] 			= {0,0,0,0,0}; 				// 99 .. 103

	const uint8_t cDeviceIn1					= 0x00;								// 104   Funktion Eingang 1  IN1		//DM251015
	const uint8_t cDeviceIn2					= 0x00;								// 105   Funktion Eingang 2  IN2
	const uint8_t cDeviceOut1					= 0x00;								// 106   Funktion Relais Ausgang auf SM4 //DM251020

	const uint8_t szDevDummy[5]       = {0,0,0,0,0};	    // 106 111 Platzhalter

	const uint8_t cntAL[2]						= {0,0};							// 112 113 Anzahl Alarmtexte
	const uint8_t cntST[2]						= {0,0};							// 114 115 Anzahl Stoerungstexte
	const uint8_t cntAB[2]						= {0,0};							// 116 117 Anzahl Abschltungstexte
	const uint8_t cntSS[2]						= {0,0};							// 118 119 Anzahl System Stoerungstexte
	const uint8_t cntSA[2]						= {0,0};							// 120 121 Anzahl System Abschaltungstexte
	const uint8_t szCntDummy[3]				= "xx\0";			      	// 122 124 Platzhalter
	const uint8_t CSExists            = 0;									// 125     Es gibt noch keine CS fuer diese Firmware (Nach Flash Programmierung)
	const uint8_t CSConfig[2]	  			= {0,0};							// 126 127 DM240703 Checksumme der Konfiguration


	// ***** 128 Bytes Start FLASH_DF_BLOCK_4
	#ifdef BMZ_TycoRBUS
	const uint8_t szRText1[20]	      = "Zettler             ";  // 00 .. 19  Ruhetext Zeile 1
	const uint8_t szRText2[20]	      = "Brandmeldeanlage    ";  // 20 .. 39 (4x20Zeichen)
	const uint8_t szRText3[20]	      = "Johnson Controls    ";  // 40 .. 59
	#else
	const uint8_t szRText1[20]	      = "                    ";  // 00 .. 19  Ruhetext Zeile 1
	const uint8_t szRText2[20]	      = "                    ";  // 20 .. 39 (4x20Zeichen)
	const uint8_t szRText3[20]	      = "                    ";  // 40 .. 59
	#endif
	/*const uint8_t szRText1[20]	    = "der ganz lange Ruhe-";  // 00 .. 19  Ruhetext Zeile 1 //deviceConfig->cViewRText
	const uint8_t szRText2[20]	      = "text wird angezeigt.";  // 20 .. 39 (4x20Zeichen)
	const uint8_t szRText3[20]	      = "12345678912345678912";  // 40 .. 59
	*/
	const uint8_t szRText4[20]	      = ">>                  ";  // 60 .. 79
	const uint8_t Rdummy[48] 					= "";										   // 80 .. 127
	//-> Anzeige wenn cViewRTExt==1

	// ***** 128 Bytes Start FLASH_DF_BLOCK_8   (0010 0100 - 0010 017F)
	const uint8_t szProject[64]	= "Projekt";
	const uint8_t szFile[64]		= "Unbekannt";	//Dateiname Projekt.sm4
	// ***** 128 Bytes Start FLASH_DF_BLOCK_12   (0010 0180 - 0010 01FF) // Laufzeitzustand
	const uint8_t szN6[128]						= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";

	// ***** 256 Bytes Start FLASH_DF_BLOCK_16   (0010 0200 - 0010 02FF)
	const uint8_t LzDef[256] = {
				0,0,0,3,0,2,0,0,0,0,0,0,4,0,1,0,1,0,0,0,0,0,0,0,7,0,0,5,0,6,0,3, //  0-31
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //  32-63
				2,2,2,2,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //  64-95
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, //  96-127
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, // 128-159
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, // 160-191
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, // 192-223
				0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0  // 224-255
		};

	// ***** 512 Bytes
	const uint8_t szN7[128]						= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN8[128]						= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN9[128]						= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN10[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";

	//const uint8_t szN11[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";

	// Start FLASH_DF_BLOCK_40   0x00100500  128 Bytes fuer Interne Programmdaten siehe progData_t
	// const uint8_t  prgIdentify[10]	= "?????????\n";	//   00 .. 09   Value PrgData:
	const uint8_t prgIdentify[9] 		= "PrgData:\0";		  //   00 .. 09   Value PrgData:
	const uint8_t prgFastStart		  = false;					  //   10					Programm Schnellstart (ohne Displayausgabe)
	const uint8_t prgStartCountHi   = 0;							  //   11         Anzahl der Programm starts max. Wert 65536
	const uint8_t prgStartCountLow  = 0;							  //   12         Anzahl der Programm starts max. Wert 65536
	const uint8_t szN11[116]				= "1234567890000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000123456789\0";
	//const uint8_t szN11[115]			= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000\0";


	// Start FLASH_DF_BLOCK_44   0x00100580     24 * 24 ==>  576 Bytes fuer die Bereichsdefinition 64 Bytes am Ende unbenutzt
	const uint8_t Bereich1[128]				= "11111111111222222222220000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t Bereich2[128] 			= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t Bereich3[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t Bereich4[128] 			= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t Bereich5[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	#pragma section 	// Ende Section DeviceConfig

	/* DM240222 wird nicht benutzt
	//Kopie vom Header wird zur Zeit nicht benutzt
	#pragma section HeaderK
	const uint8_t szN1_k[128]					= "AAAAA2222111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111BBBBB";
	const uint8_t szN2_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN3_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN4_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN5_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN6_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN7_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN8_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN9_k[128]					= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN10_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN11_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN12_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN13_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN14_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN15_k[128]				= "00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
	const uint8_t szN16_k[128]				= "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000ENDE HEADER";
	#pragma section		// Ende Section HeaderK
	*/
