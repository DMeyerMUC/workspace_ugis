/*
 *  FILE        : Main.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program OS
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: V1.01	FAT Projekt
 *	Author			: CK
 *
 * V1.01 28.11.2018	e2studio 7.2 FIT 1.16 update FAT Prj
 * V1.02 04.04.2019 e2studio 7.3 FIT 1.18 update FAT Prj
 */

#include <ctype.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <r_byteq_if.h>
#include <r_cmt_rx_if.h>
#include <r_flash_rx_if.h>
#include <r_gpio_rx_if.h>
#include <r_iwdt_rx_if.h>
#include <r_lvd_rx_if.h>
#include <r_mpc_rx_if.h>
#include <r_rtc_rx_if.h>
#include <r_s12ad_rx_if.h>
#include <r_sci_rx_if.h>
#include <r_can_api.h>
#include <config_r_can_rapi.h>

#include "init.h"

//device_hw
#include "bluetooth.h"
#include "display.h"
#include "hardware.h"
#include "seriell.h"
#include "moduldata.h"//FBFAktiv

//interface
#include "BMZ_Interface.h"



// shared
#include "watchdog.h"
#include "rtc.h"
//#include "4DSystems.h"
#include "flashprog.h"
//#include "temp.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "meldungen.h"
#include "anzeige.h"
#include "syscon.h"
#include "if_espa.h"
#include "tastenfunktionen.h"
#include "fbf.h"  //MZ210507
#include "history.h"//SH230222
#include "hardware.h"//SH230222
//#include "BMZ_Daitem.h" //DM210615 Nur in der Daitem.c //MZ210519

#include "dummy_ft.h"

//Variablen
unsigned char m_TimerTst;
//bool shall_lampentest_stop = false;		// MS230103: Wird auf true gesetzt, wenn bei FAT Summer-ab-Taster wieder logelassen wurde

//Variablen eigentlich in frontend.c...
//bool is_lampentest = false;
//uint16_t ContrastValue=0;//FAT6 sinnlos da ueber Poti
//uint8_t SetContrastFlag;//FAT6 sinnlos da ueber Poti
//uint8_t state_FBF_LED[LED_FBF_Anz];//SH220610 LEDs von BMZ gesteuert(nur in ProcessFT_LED() von BMZ geschrieben) ebenso Tastenzustand FBF
//uint8_t state_FAT_LED[LED_FAT_Anz];//MS220930 Merken der FAT- und SIT-LED-Zustaende
//uint8_t SetContrastFlag=false;




//Prototypen
void StopAllgLampentest();//Taste Summerab losgelassen(nach langem Druck)
void OnTimerLampentest_FAT6(void);//FAT, SIT alle 2sec //SH220303
void OnTimerTaste5s(void);
void LedsSichernFAT6(uint8_t sichern);//1=sichern | 0=ruecksichern cLedName <-> array SH230301

void TestLED(void) {
	SetLed(LED_FAT_Betrieb,tLED_ON);

	SetLed(LED_FAT_Alarm,tLED_ON);
	SetLed(LED_FAT_Stoer,tBLINK);
	SetLed(LED_FAT_Ab,tLED_2HZ);

	SetLed(LED_FAT_KeyDown,tLED_ON);
	SetLed(LED_FAT_KeyUp,tBLINK);
	SetLed(LED_FAT_KeyAkustik,tBLINK);
	SetLed(LED_FAT_KeyLevel,tLED_2HZ);

	SetLed(SUMMER,tBLINK);
	SetLed(REL_STOER,tLED_ON);

	SetLed(LED_DIAG1,tLED_ON);
	SetLed(LED_DIAG2,tBLINK);

	SetLed(LED_DIAG3,tLED_1HZ);
	SetLed(LED_DIAG4,tLED_2HZ);

	SetLed(LED_DIAG5,tLED_1HZ);
	SetLed(LED_DIAG6,tLED_2HZ);
}

int tstCount = 0;

uint8_t m_Timer_Lampentest;//SH230228
uint8_t m_Timer_Tst1 = 0;
uint8_t m_Timer_Tst2 = 0;


void onTestTimer(void) {

return;

	int8_t myTargetDev = 1;
	int8_t mySubCmd = T_SubCmdPower;
	char myUsrParam[10];
	memset(myUsrParam,0,sizeof(myUsrParam)) ;

	tstCount++;

	if (tstCount == 1) strcat(myUsrParam,"A1");
	if (tstCount == 2) strcat(myUsrParam,"A0");
	if (tstCount == 3) strcat(myUsrParam,"B1");
	if (tstCount == 4) {
			strcat(myUsrParam,"B0");
			tstCount = 0;
	}

//	printDbgLevelCom(DebugAlways, COM7,"DBG2000 addRedUserCmd  myUsrParam ",myUsrParam);
	addRedUserCmd(myTargetDev, mySubCmd, myUsrParam);


	return;

	tstCount++;

	if (tstCount == 2) {
		FBFTaste2Arr(Taste_Akustik, T_DOWN);
	}
	if (tstCount == 4) {
		FBFTaste2Arr(Taste_Akustik, T_UP);
	}
	if (tstCount == 6) {
		FBFLed2Arr(LED_Brandfall, tLED_ON);
	}
	if (tstCount == 8) {
		FBFLed2Arr(LED_Brandfall, tLED_OFF);
	}


	return;

/*

	char tstMsgText[128];
	struct MELDUNG myMeldung;

	memset(tstMsgText,0,strlen(tstMsgText));

	switch(tstCount)
		{
			case 2 : strcpy(tstMsgText, " 1004/01 ABSCHALTUNG Handmelder 4 Test 1"); 	break;
			case 3 : strcpy(tstMsgText, " 1004/01 ABSCHALTUNGHandmelder 4 Test2 2"); 	break;
			case 4 : strcpy(tstMsgText, " 1004/01 ABSCHALTUNG Handmelder 4 Test 3 Text in Zeile 3"); 	break;
			case 5 : strcpy(tstMsgText, " 1004/01xABSCHALTUNG Handmelder 4 Test 4"); 	break;
			case 6 : strcpy(tstMsgText, " 1004/01xABSCHALTUNGxHandmelder 4 Test 5"); 	break;
		}

	printDbgLevelInt(DebugAlways, "==================== tstCount ", tstCount, 3);
	printDbgLevelInt(DebugAlways, "msgText len ",strlen(tstMsgText), 6);
	printDbgLevel(DebugAlways, "msgText A ",tstMsgText);

	InitMsg(&myMeldung);
	str2szText(&myMeldung, tstMsgText);

	printDbgLevel(DebugAlways, "msgText B ",tstMsgText);
	printDbgLevel(DebugAlways, "szText1 ",myMeldung.szText1);
	printDbgLevel(DebugAlways, "szText2 ",myMeldung.szText2);
	printDbgLevel(DebugAlways, "szText3 ",myMeldung.szText3);
*/
	if (tstCount == 6) {
		tstCount = 0; }

return;

	switch(tstCount)
		{
			case 1 : SetLed(LED_FAT_Betrieb,tLED_ON); 	break;
			case 2 : SetLed(LED_FAT_Alarm,tLED_ON); 		break;
			case 3 : SetLed(LED_FAT_Stoer,tLED_ON); 		break;
			case 4 : SetLed(LED_FAT_Ab,tLED_ON); 			break;

			case 5 : SetLed(LED_FAT_KeyDown,tBLINK); 	break;
			case 6 : SetLed(LED_FAT_KeyUp,tLED_ON); 			break;
			case 7 : SetLed(LED_FAT_KeyAkustik,tLED_ON); break;
			case 8 : SetLed(LED_FAT_KeyLevel,tLED_ON); 	break;

			case 9 : SetLed(LED_DIAG1,tBLINK); 		break;
			case 10 : SetLed(LED_DIAG2,tBLINK); 	break;
			case 11 : SetLed(LED_DIAG3,tBLINK); 	break;
			case 12 : SetLed(LED_DIAG4,tBLINK); 	break;
			case 13 : SetLed(LED_DIAG5,tBLINK); 	break;
			case 14 : SetLed(LED_DIAG6,tBLINK); 	break;
		}
	if (tstCount == 20) {
		tstCount = 0; }
}

void main(void)
{
	int k = 0;

	InitTimer();							// Software Timer aktivieren
	InitSyscon();							//
	printDbgLevel(DebugAlways, "§ DBG1004 Start","Programm");

#ifdef NoDebugStart
	DebugStop();//SH240104
#endif


	Init_DataFlash_Read();		// Enable data flash reading
	InitDevice();							// Beinhaltet InitBMZ, InitBMZInfo und InitRedBus
	InitMsgSpeicher();
	InitWatchdog();						// Watchdog aktivieren ca. 4 Sekunden
	InitDisp();								// Display initialisieren
	//	Init4DSystems();					// Graphisches Display
	InitHistory();//SH230222

	deviceId2Str();						//DM230821 Beim FAT6 gibt es keien Devixce ID wird auf 00 gesetzt
	printDbgLevel(DebugAlways, "DBG3004 szDeviceId ",szDeviceId);

	EN_DIAG_LED(tLED_ON);				// LED's initialisieren

	InitCom(COM2, br19200, paNone, db8, sb1);   // SCI_CH2 COM2 BMZ PORT 2
	InitCom(COM6, br19200, paNone, db8, sb1);
	//InitCom(COM9, br19200, paNone, db8, sb1);
	InitCom(COM11, br19200, paNone, db8, sb1);
	//InitCom(COM12, br19200, paNone, db8, sb1);

 	InitVersion();						// Geraeteinformationen initialisieren szAnpassung
	// InitBlue();						// Bluetooth Schnittstelle initialisieren
	// InitTemp();						// Temperatur Sensor ???
	//	 InitConsole();				// Console Bedienung ???  siehe FAT6_To_Know.docx
	RTC.RCR3.BIT.RTCEN = 0;   //disable sub-clock
	InitRtc();								// Realtime Clock am Ende damit oszi stabil  DM230201 Dauert ueber 2 Sekunden (rtc_init)
 	// InitCan();							// CAN Bus Initialisieren

	myDisplay  = devFAT6;
	myKeyboard = devFAT6;
	InitFBF6();   							// MZ210507 the green led in Fbf is activ.
	RestoreFbfMasterState();
	InitRuhetext();							//
	deviceId2Str();
	if (false == fastStartActive)	// Kein Schnellstart
		DispFatInformation();			// Geraeteinformationen ausgeben
	debugInterfaceInfo();

	//printf("\nRenesas Virtual Debug Console \n"); // In e2 Studio Ausgabe in Renesas Debug Virtual Condole
	SetCursorAvailable(ON);						// Cursor ist aktiviert

	SetLed(LED_FAT_Betrieb, tLED_ON);
	//	SetLed(LED_DIAG3,tSET);

 m_TimerTst = SetTimer(10000, onTestTimer); // 10 Sekunden

	//	TestLED();
	//	BMZ Schnittstelle 01 => RS232; 02 => RS442 Halb; 03 => RS485 Voll Dublex; 04 => CAN Bus

	InitPagerInterface();
#ifdef RTraceSM4Activ
	InitCom(COM7, br115200, paNone, db8, sb1);		// SCI_CH7 COM7 und REDBUS Debug
	printDbgLevel(DebugAlways, "DBG4408  ","Init COM7 RedBusTrace");
#else
	if (EspaActiv == false) {		//Weder ESPA noch RedBusTrace  dann standard 19200
		InitCom(COM7, br19200, paNone, db8, sb1);		// SCI_CH7 COM7
//		InitCom(COM7, br115200, paNone, db8, sb1);		// SCI_CH7 COM7

		Com7_DbgActive = true;														//DM230731 DEBUG Aktivieren
		printDbgLevel(DebugAlways, "DBG4408  ","COM7 Standard 19200");
		printDbgCom(COM7, "DBG4408  ","COM7 Standard 19200");  //DM210517 Info

	}
#endif

	printDbgLevel(DebugAlways, "DBG4404  ","Start Main LOOP");

//	DebugStop();    //DM230830 muss fuer die Produktion aktiviert werden

	k = 0;
	while(1)					// OS loop
	{
		//		if ((k % 20000) == 0) {
		if ((k % 100000) == 0) {
			//			printDbgInt("§ ##5",k,8);
			//			printDbgInt("Dbg4404 Levelx  ",debugLevel,3);
			if (k > 800000) {
				k = 0;
			}
		}
		k++;
		setTasterLed();
		LedTask();

		CountMessages();
		ProcessKeyboard();
		ProcessDisp();					  // Display Ausgabe aktualisieren
		//		Process4DSystem(); BMZ PORT
		//		ProcessBlue();
		//		ProcessCan();
		ProcessSyscon();					// Syscon Schnittstelle abarbeiten

		//    ProcessConsole();				// InitConsole()
		//		doDispArr();
		if (true == optBmzActive)
			ProcessBMZ();							// InitBMZ()
		if (true == optRedBusActive)
			ProcessRedBus();					// RedBus abarbeiten

		ProcessPagerInterface();
		TaskLeitungsstoerung();
		ProcessTimeRTC();
		ResetWatchdog();
		FreeMessages();
		ProcessFBF6();   //SH210615
		if(HISTORYGO) Geh2History();//SH230222

		//	Schnittstellen
		//	Debug <-> LAN
		//	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c0, 1)) { CommTxChar(COM0,  c0);		}
		//	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_1_handle, &c1, 1))	{	CommTxChar(COM12, c1);	}

		//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_4_handle, &c4, 1))	{	CommTxChar(COM_DBG,  c4);	}
		//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_5_handle, &c5, 1))	{	CommTxChar(COM_DBG,  c5);	}


		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_2_handle, &c2, 1))	{	CommTxChar(COM2,  c2); 	}
		//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_4_handle, &c4, 1))	{	CommTxChar(COM4,  c4);	}
		//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_5_handle, &c5, 1))	{	CommTxChar(COM5,  c5);	}
		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_6_handle, &c6, 1))	{ CommTxChar(COM6,  c6);	}

//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_7_handle, &c7, 1))	{	CommTxChar(COM7,  c7);	}
//		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_7_handle, &c7, 1))	{	printDbgHex("DBG9998 Receive Char", c7);	}

		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_9_handle, &c9, 1))	{	CommTxChar(COM9,  c9);	}


		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_11_handle, &c11, 1))	{	CommTxChar(COM11, c11);	}
		if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_12_handle, &c12, 1))	{ CommTxChar(COM_DBG, c12);	}
	}
}



//für FAT6
void OnTimerTaste5s(void)//SH230301
{
	printDbgLevel(DebugAlways, "§ DBG4711 OnTimerTaste5s ","---------");

	//CommTxString(COM1, "\t Taste 5s:");//CommTxChar(COM1,sNewKey); CommTxChar(COM1,sNewKeyS); CommTxChar(COM1,T_EBENE_DOWN);  CommTxChar(COM1,sKey2Process);//
	StoppTimer(m_Timer_Taste5s);//setTimer in timer.c
	if(T_EBENE_DOWN)//Taste Ebene>5s->History
	{
		//CommTxString(COM1, " ->TEbene lang->HISTORYGO");//
		// MS230509 FAT6-History weg, damit keine zwei unterschiedlichen Displays behandelt werden muessen
		HISTORYGO=true;//SH240117 war raus?!
	}
	if(T_SUMMER_AB_DOWN)//Taste Ebene>5s->History
	{
		ft.is_lampentest = true;
		OnTimerLampentest_FAT6();//SH220603 Set/KillTimer in Timerfunktion
	}
}

void OnTimerLampentest_FAT6(void)//alle 2sec //SH230228
{
	//const uint8_t cAppPlugPlay = deviceConfig->cAppPlugPlay;
	static uint8_t Count=0;		// static ==> Wie eine Globale Variable
	char szDispString[25];
	char szTemp[20]; //itoa Alarmzaehler,
	char i, szDummy[21], cDummy;
	//uint8_t i=0;
	switch(Count)
	{
	case 0:	m_Timer_Lampentest = SetTimer(2000, OnTimerLampentest_FAT6); // SH220603 OeNORM LAmpentest: 2,5sec schwarzes/2,5sec weißes Display dann 10sec ALzähler anzeigen
					DispLight(ON);			// MS221024: hinzu
					ReStartTimer(m_Timer_Lampentest);//SH220603
					ft.is_lampentest = true;
					SetTimeAvailable(OFF);
					SetCursorAvailable(OFF);

					// MS230103: Hinzu, damit Zeit sicher weg ist
					ReadTimeRTC();

					//DispBlackScr();//FAT6 anderes Display:
					cDummy = 0xff;
				  for(i=0; i<20; i++)
				  	szDummy[i] = cDummy;
					szDummy[i] = '\0';
					DispString(0,0,szDummy);
					DispString(1,0,szDummy);
					DispString(2,0,szDummy);
					DispString(3,0,szDummy);
					//LEDs
					LedsSichernFAT6(1);//sichern
					SetLed(LED_FAT_Betrieb,tLED_ON);
					SetLed(LED_FAT_Alarm,tLED_ON);
					SetLed(LED_FAT_Stoer,tLED_ON);
					SetLed(LED_FAT_Ab,tLED_ON);
					SetLed(LED_FAT_KeyDown,tLED_ON);
					SetLed(LED_FAT_KeyUp,tLED_ON);
					SetLed(LED_FAT_KeyAkustik,tLED_ON);
					SetLed(LED_FAT_KeyLevel,tLED_ON);
					SetLed(SUMMER,tLED_ON);
					LedTask();

					if(FBFAktiv)
						//if (deviceConfig-> cBmzFBF == 1)
					{
						SetLed(LED_FBF_LAausg,tLED_ON);
						SetLed(LED_FBF_AkustikAb,tLED_ON);
						SetLed(LED_FBF_UEAb,tLED_ON);
						SetLed(LED_FBF_UEausg,tLED_ON);
						SetLed(LED_FBF_KeyBFSab,tLED_ON);
						SetLed(LED_FBF_BMZrueck,tLED_ON);
						LedTask();
					}
					SetLed(SUMMER, tSuON);//
					LedTask();
					Count++;
				break;

	case 1: //2s: Display weiß, LED normal
					DispClrScr();//Display weiß
					Count++;
				break;
	case 2: //6s Anzeige  Firmware...
					/*
					DispString(0,0,"TestZeile0");
					DispString(1,0,"TestZeile1");
					DispString(2,0,"TestZeile2");
					DispString(3,0,"TestZeile3");
					*/

				//0 Anpassung
					DispString(0,0,szBMZTyp);
				//1 Firmware
					DispString(1,0,szAnpassung);//SCHR_SRBP_SM4_01a00
				//2 Build
					strcpy(szDispString, "Bld:");
					strcat(szDispString, szBuild);
					DispString(2,0,szDispString);
				//3 Adresse RedBus
					memset(szTemp, 0, sizeof(szTemp));
					itoa(deviceConfig->cUGISAdr, szTemp, 10);
					memset(szDispString, 0, sizeof(szDispString));
					switch (devOperatingMode) {
						case opMaster:
							strcpy(szDispString, "Redbus-Mastr Adr:");
							break;
						case opSlave:
						case opOnlySlave:
							strcpy(szDispString, "Redbus-Slave Adr:");
							break;
						case opStandAlone:
							strcpy(szDispString, "Redbus inakt. Adr:");
							break;
					}
					strncat(szDispString, szTemp,3);szDispString[20]=0;
					DispString(3, 0, szDispString);
/*
 	 	 	 	//Datum/Uhrzeit lauft
					SetTimeAvailable(ON);
					ReadTimeRTC();


				//7 Offset
					if(strncmp(deviceConfig->szTxtOffset,"\0\0\0\0\0",5))
					{
						strcpy(szDispString,"Offset:");
						strncat(szDispString,deviceConfig->szTxtOffset,6);
						DispString(LASTLINE,0,szDispString);
						//CommTxString(COM1, "\tOffset:");for(i=0;i<6;i++)CommTxChar(COM1,deviceConfig->szTxtOffset[i]);//
					}
*/
					//CommTxString(COM1, "\tLampentest1 OK");//
					Count++;
				break;
		case 3:	//2sec warten
					Count++;
				break;
		case 4:	//Datum/Uhrzeit lauft in letzten Zeile
					SetTimeAvailable(ON);
					ReadTimeRTC();
					Count++;
				break;
		default:
					// Wurde StopAllgLampentest schon aufgerufen? Ja: Test fertig. Nein: nochmal zwei Sekunden warten
					if (ft.shall_lampentest_stop)//Taste losgelassen
					{
						SetTimeAvailable(OFF);	// +++
						ft.shall_lampentest_stop = false;
						cEBENE = 0xFF;
						KillTimer(&m_Timer_Lampentest);
						Count = 0;
						ft.is_lampentest = false;		// vor LedStateRuecksichern!
						LedsSichernFAT6(0);//ruecksichern
						StandardAlarmAnzeige();
					}
					//else Taste noch gehalten -> next Timer(2sec) warten
				break;

		}
}

void LedsSichernFAT6(uint8_t sichern)//1=sichern | 0=ruecksichern cLedName <-> array SH230301
{
	static zus_t LedZustandFAT6[24];//zum sichern der LED-Zustaende FAT(Tasten+LEDs) + FBF(Tasten+LEDs) + DiagLeds = 24 LEDs
	uint8_t i=0;

	if(sichern)
		for(i=0;i<24;i++)
			switch(i)
			{
				case 0: LedZustandFAT6[i]= (zus_t)cLBetrieb;	break;
				case 1: LedZustandFAT6[i]= (zus_t)cLAlarm;		break;
				case 2: LedZustandFAT6[i]= (zus_t)cLStoerung;	break;
				case 3: LedZustandFAT6[i]= (zus_t)cLAbschaltung;	break;
				case 4: LedZustandFAT6[i]= (zus_t)cLRueck;		break;
				case 5: LedZustandFAT6[i]= (zus_t)cLVor;			break;
				case 6: LedZustandFAT6[i]= (zus_t)cLEbene;		break;
				case 7: LedZustandFAT6[i]= (zus_t)cLSab;			break;
				case 8: LedZustandFAT6[i]= (zus_t)cLFLoeausg;	break;
				case 9: LedZustandFAT6[i]= (zus_t)cLFAkustik;	break;
				case 10: LedZustandFAT6[i]= (zus_t)cLFUueabge;break;
				case 11: LedZustandFAT6[i]= (zus_t)cLFUueausg;break;
				case 12: LedZustandFAT6[i]= (zus_t)cLFBrandfa;break;
				case 13: LedZustandFAT6[i]= (zus_t)cLFBmzruec;break;
				case 14: LedZustandFAT6[i]= (zus_t)cLFBetrieb;break;
				case 15: LedZustandFAT6[i]= (zus_t)cLFTastaka;break;
				case 16: LedZustandFAT6[i]= (zus_t)cLFTastuea;break;
				case 17: LedZustandFAT6[i]= (zus_t)cLFTastbfa;break;
				case 18: LedZustandFAT6[i]= (zus_t)cLDiag1;		break;
				case 19: LedZustandFAT6[i]= (zus_t)cLDiag2;		break;
				case 20: LedZustandFAT6[i]= (zus_t)cLDiag3;		break;
				case 21: LedZustandFAT6[i]= (zus_t)cLDiag4;		break;
				case 22: LedZustandFAT6[i]= (zus_t)cLDiag5;		break;
				case 23: LedZustandFAT6[i]= (zus_t)cLDiag5;		break;
				default: break;//gibts nicht
			}
	else//ruecksichern
		for(i=0;i<24;i++)
			switch(i)
			{
				case 0: SetLed(LED_FAT_Betrieb,	LedZustandFAT6[i]);		break;
				case 1: SetLed(LED_FAT_Alarm,		LedZustandFAT6[i]);		break;
				case 2: SetLed(LED_FAT_Stoer,		LedZustandFAT6[i]);		break;
				case 3: SetLed(LED_FAT_Ab,			LedZustandFAT6[i]);		break;
				case 4: SetLed(LED_FAT_KeyDown,	LedZustandFAT6[i]);		break;
				case 5: SetLed(LED_FAT_KeyUp,		LedZustandFAT6[i]);		break;
				case 6: SetLed(LED_FAT_KeyLevel,LedZustandFAT6[i]);		break;
				case 7: SetLed(LED_FAT_KeyAkustik,LedZustandFAT6[i]);	break;
				case 8: SetLed(LED_FBF_LAausg,	LedZustandFAT6[i]);		break;
				case 9: SetLed(LED_FBF_AkustikAb,LedZustandFAT6[i]);	break;
				case 10: SetLed(LED_FBF_UEAb,		LedZustandFAT6[i]);		break;
				case 11: SetLed(LED_FBF_UEausg,	LedZustandFAT6[i]);		break;
				case 12: SetLed(LED_FBF_KeyBFSab,LedZustandFAT6[i]);	break;
				case 13: SetLed(LED_FBF_BMZrueck,LedZustandFAT6[i]);	break;
				case 14: SetLed(LED_FBF_Betrieb,LedZustandFAT6[i]);		break;
				case 15: SetLed(LED_FBF_KeyAkustik,LedZustandFAT6[i]);break;
				case 16: SetLed(LED_FBF_KeyUEab,LedZustandFAT6[i]);		break;
				case 17: SetLed(LED_FBF_BFSab,	LedZustandFAT6[i]);		break;
				case 18: SetLed(LED_DIAG1,			LedZustandFAT6[i]);		break;
				case 19: SetLed(LED_DIAG2,			LedZustandFAT6[i]);		break;
				case 20: SetLed(LED_DIAG3,			LedZustandFAT6[i]);		break;
				case 21: SetLed(LED_DIAG4,			LedZustandFAT6[i]);		break;
				case 22: SetLed(LED_DIAG5,			LedZustandFAT6[i]);		break;
				case 23: SetLed(LED_DIAG6,LedZustandFAT6[i]);					break;
				default: break;//gibts nicht
			}
}

void StopAllgLampentest(void)//Taste Summerab losgelassen(nach langem Druck)
{
	//VdS: "LEDs und Summer müssen mindestens die Betätigungsdauer an sein"
	//CommTxString(COM1, "\t StopAllgLampentest: Summer aus");//
	ft.shall_lampentest_stop = true;//geht aus lampentest nach routine raus(sonst wartet bis Taste losgelassen)
	SetLed(SUMMER, tSuOFF);//Summer nur solange an wie TAste gehalten(VdS)
	LedTask();
}

