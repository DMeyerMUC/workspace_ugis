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
 * DM220318 ACHTUNG Wenn COM7 nicht initialisiert ist bleibt Programm stehen bei Ausgabe auf COM7
 * DM220318 ACHTUNG Nicht Loeschen Debug Ausgabe wird Deaktiviert
 * DM220919 Interne Speicherpruefung implemenziert
 * DM260909 Im ersten Heartbeat nach einem Reset wird eine Loeschmeldung fuer dieses Geraet ueber den BUS geschickt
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


#include "init.h"		// MS240117: init.h immer zuerst. Sonst kann es Probleme mit den #defines und #ifdef geben.

//device_hw
#include "bluetooth.h"
#include "display.h"
#include "hardware.h"
#include "long_reset.h"

//Modul
#include "frontend.h"

//interface
#include "BMZ_Interface.h"

// shared
#include "seriell.h"
#include "memory.h"
#include "watchdog.h"
#include "rtc.h"
#include "flashprog.h"
#include "timer.h"
#include "utils.h"
#include "UGISbus.h"
#include "meldungen.h"
#include "anzeige.h"
#include "syscon.h"
#include "if_mobileF.h"
#include "if_espa.h"
#include "if_BmzOutput.h"//BMZ-Protocoll an COM7(ESPA)
#include "tastenfunktionen.h"
#include "fbf.h"
#include "fbf_c.h"
#include "fat_ft.h"
#include "moduldata.h"
#include "history.h"//SH230221
#include "license.h"

#include "measurements/adc.h"
#include "measurements/input_voltage.h"
#include "measurements/output_current.h"
#include "measurements/ms8607.h"
#include "measurements/climate.h"
#include "measurements/ds2411.h"
#include "measurements/sm4_pin_config.h"

uint8_t m_TimerTst = 0;
uint8_t m_TimerReinitDisp=0;
uint16_t  tstmsg = 0;				// Nur fuer Testzwecke
uint8_t executeTest = 0;		// Nur fuer Testzwecke

void ProcessTest() {				// Damit die ganzen debug Ausgabe nicht im Interrupt stattfinden
	if (executeTest != 1)
		return;
	executeTest = 0;
														// Hier die eigentlichen Testanweisungen
	tstmsg++;

return;

if (tstmsg % 4 == 0) {
  	StateFbfLedSet(3, tLED_ON);
  	printDbgInt("TRC1020 ProcessTest tLED_ON   Nr ",3,2);
  }

return;

  if (tstmsg % 4 == 0) {
      uint8_t k = ((tstmsg / 4) - 1) % 24;
      if (k < 12) {
          StateFbfLedSet(k, tLED_ON);
          printDbgInt("TRC1020 ProcessTest tLED_ON   Nr ",k,2);
      } else {
          StateFbfLedSet(k - 12, tLED_OFF);
          printDbgInt("TRC1020 ProcessTest tLED_OFF  Nr ",k - 12,2);
      }
  }


/*
	extern char Adr_Chk_Wait;//
		extern char StartCount;//
		extern char AdrChkRunning;//
		extern char Adr_Chk_OK;

		if (tstmsg % 2)//alle 2sec
		{
			//cSingleUGISBusA = false //test suche SH
			//Test UGIS-Leds
			CommTxString(COM1, "\t           Init UGISBus:");//
			CommTxChar(COM1, StartCount);//ersten 5sec nix schicken: zaehlt immer weiter bis 100
			CommTxChar(COM1,AdrChkRunning);//Adresscheck am Anfan=1 -> nach 5sec==0
			CommTxChar(COM1,Adr_Chk_Wait);//zaehlt hoch bis 5(sec) zaehlt bis 6
			CommTxChar(COM1,Adr_Chk_OK);//Init=true -> wenn AdrDoppelt=false
			CommTxChar(COM1,tstmsg);
			CommTxChar(COM1,InitUGISBus_LedBlink); //Jede LED 1Bit: 1=blinkt
		}
		return;
/*
		if (tstmsg > 20) {
			return;
		}

		if (tstmsg % 2) {
	//		SysEvent2Flash("INF1207 Neue Msg    ");
		}

		if (tstmsg == 2) {
			printDbgLevelHex(DebugAlways, "DBG4440 tstmsg",tstmsg);
			// Hier die eigentlichen Testanweisungen
	//		FBFTaste2Arr(Taste_BMZ_Rueck, T_DOWN);					// FBFTaste -> Slave -> UGISBUS -> Master -> BMZ
	//		FBFLed2Arr(LED_Key_AK, tLED_OFF);									// FBFLed   -> Slave -> UGISBUS -> Master -> ???
	//		addUgisUserCmd(3, T_SubCmdTest, "TEST");
	//		addUgisReturnCmd(T_SubCmdTest, "Mein Parameter");		// Darf nur Slave senden
			tstmsg = 0;
		}


	if (tstmsg == 1) {
		printDbgLevel(DebugAlways, "§ DBG4440 1 Taste_UE_Ab ","T_DOWN");
		FBFTaste2Arr(Taste_UE_Ab, T_DOWN);
	}
	if (tstmsg == 2) {
		printDbgLevel(DebugAlways, "§ DBG4442 Taste_UE_Ab ","T_UP");
		FBFTaste2Arr(Taste_UE_Ab, T_UP);
	}


	if (tstmsg > 2) {
			tstmsg = 0;
		return;
	}
*/
}

void onTestTimer(void) {
	executeTest = 1;					//DM240220 Eigendliche Aktion aus dem Interrupt entfernen
														//         Prozedur ProcessTest wird in der Hauptschleife aufgerufen
														//         Dort findet dann die eigentliche Aktion statt
	//alles weitere unten in ProcessTest()...
}

void OnTimerReinitDisp(void) 		// 1 Sekunden nochmals InitDisp()
{
	//Wenn Modul laenger Stromlos war bleibt Display weiß - nach RESET war kein Problem
	//-> evtl benoetigt Display lang zum Hochfahren nach Stromlos? Nochmals InitDisplay() vor while(1) reichte nicht
	//Nach RESET nochmals InitDisp() macht keine Probleme - auf Display nicht sichtbar.
	StoppTimer(m_TimerReinitDisp);
	KillTimer(&m_TimerReinitDisp);
	InitDisp(); 							// Display initialisieren nochmal sonst nach Stromlos Display aus SH260225
	//Bei SM4RM ist InitDisplay() eine leere Funktion
	//CommTxString(COM1, "\r\rReinit Display");//
}

void InitDeviceConfig(void) {

#if defined(SysconPro485)
	optSysconPro485 = true;
#endif
															//SH230505 FT mit elif da keine kombinationen(FAT+FBF nun im FAT)
#if defined(deviceFAT_FT)			// FAT mit Folientastatur
myDevice = devFAT_FT;
#elif defined(deviceFBT_FT) || defined(deviceBWBT_FT)
myDevice = devFBT_FT;
#elif defined(deviceFBA_FT)		// Schweizer Feuerwehrbedien- und anzeigeteil
myDevice = devFBA_FT;
#elif defined(deviceFBF_FT)		// FBF-D mit Folientastatur
myDevice = devFBF_FT;
#elif defined(deviceFBF_C)		// FAT und FBF Östereich
myDevice = devFBF_C;
#elif defined(deviceSIT_FT)		// SIT
myDevice  = devSIT_FT;
#elif defined(deviceSIT_WA)		// Webaccessor //SH230130 Nur myDisplay ist Webacc - Keyboard ist SIT weil nix anders
myDevice  = devWA_FT;
#else
//kein FT - nur SM4
//		myDisplay  = devSM4;
myDevice  = devNo;   //DM240229 nur SM4 also kein Display vorhanden MS260302 nicht auf devSM4 setzen ohne die dadurch entstehenden Probleme zu beruecksichtigen!
#endif
//Error Compiler wenn mehrere FT
#if defined(deviceFAT_FT)	&& (defined(deviceSIT_FT) || defined(deviceFBF_C) || defined(deviceFBF_FT) || defined(deviceSIT_WA) || defined(deviceFBT_FT) || defined(deviceBWBT_FT) )
ERROR1 zu viele FT
//#endif
#elif defined(deviceFBF_FT)	&& (defined(deviceSIT_FT) || defined(deviceFBF_C)  || defined(deviceSIT_WA) || defined(deviceFBT_FT) || defined(deviceBWBT_FT))
ERROR2 zu viele FT
#elif defined(deviceSIT_FT)	&& ( defined(deviceFBF_C)  || defined(deviceSIT_WA) )
ERROR3 zu viele FT
#elif defined(deviceSIT_WA)	&&  defined(deviceFBF_C)
ERROR4 zu viele FT
#endif
}

void InitCom7(void) {
#ifdef RTraceSM4Activ
	if ((EspaInterface == t_IfNo) && (mobileFInterface == t_IfNo)) {
		InitCom(COM7, br115200, paNone, db8, sb1);		// SCI_CH7 COM7 und UGISBus Trace
		printDbgLevel(DebugAlways, "DBG4408  ","Init COM7 UGISBusTrace");
	} else {
		printDbgLevel(DebugAlways, "ERR4408  ","ACHTUNG ACHTUNG kein UGISBusTrace da ESPA Aktiv");
	}
#elif defined(RTraceSM3Activ)
	InitCom(COM7, br38400, paNone, db8, sb1);	  	// SCI_CH7 COM7 und BMZ UGISBus Trace 38400 wegen Kompatibilitaet mit RTraceSM3
	printDbgLevel(DebugAlways, "DBG4408  ","Init COM7 BMZ UGISBusTrace");
#else		//DM220318 ACHTUNG Wenn COM7 nicht initialisiert ist bleibt Programm stehen bei Ausgabe auf COM7

//	printDbgLevel(DebugAlways, "DBG4410 COM7 ----------          "," **********************");

				//	printDbgLevel(DebugAlways, "DBG4410 COM7 ----------          "," **********************");
	if ( !sysconpro_config.ExternesProtokollForwardBMZ() &&  (EspaInterface == t_IfNo) && (mobileFInterface == t_IfNo))//kein BMZForward an COM7, kein ESPA/mobileF
		{
			//Weder ESPA noch UGISBusTrace  dann standard 19200
  		InitCom(COM7, br19200, paNone, db8, sb1);		// SCI_CH7 COM7
			Com7_DbgActive = true;				//DM241130BLUE						//DM241128 TODO TRUE fuer Test von 2. SysconPro Schnittstelle
			printDbgLevel(DebugAlways, "DBG4409 COM7           ","Standard 19200");
			printDbgCom(COM7, "DBG4409  ","COM7 Standard 19200");  //DM210517 Info
		} else {
//			printDbgLevel(DebugAlways, "DBG4410 COM7 ----------          "," **********************");
		}
#endif
}

void IntSignalization(void)
{
	extern uint8_t InitUGISBus_LedBlink;//UGISbus.c
	SetLed(LED_BETRIEB_GN, tLED_ON);		// LED auf SM4 Modul SH240118

	if (optUGISBusActive)			// UGIS-Bus-Betrieb nochmal LEDs schalten SH240129
	{
		SetLed(LED_DIAG_UGIS1, tBLINK);
		SetLed(LED_DIAG_UGIS2, tBLINK);
		InitUGISBus_LedBlink=0x03;//SH260227
	}
#if defined(BMZ_AlterRedBus) || defined(BMZ_TycoProfile)//SH260515 hier ist das wie BMZ-Schnittstelle
	SetLed(LED_DIAG_UGIS1, tBLINK);
	SetLed(LED_DIAG_UGIS2, tBLINK);
	InitUGISBus_LedBlink=0x03;//SH260227
#endif


	//else	SetLed(LED_DIAG_UGIS1/2, tLED_OFF); reicht nicht: Ende DispFatInformation()
	//SetLed(REL_STOER,tLED_OFF);//geschaltet DispFatInformation() -> LedStateRuecksichern() nicht wieder aus da je nach IFStatus oder adere Fkt
	//in Ruhe auch wenn nicht als SaS: SH251031
	cLBetrieb_ge=tLED_OFF;//gelbe Betriebs-LED als Zustandsanzeige des Relais: LED_BETRIEB_GE
	cLRel=tLED_ON;	//Relais invers
}

void main(void) {
  uint32_t k = 0;						//uint32_t = unsigned int
	InitWatchdog();						// Watchdog aktivieren   Interval ca. 4 Sekunden

	Init_DataFlash_Read();		// Enable data flash reading SH230505 ganz am Anfang sonst kein deviceConfig->...
	InitDeviceConfig();				// Geraete Konfiguration Anhand von defines ind der init.h setzen
	InitTimer();							// Software Timer aktivieren
	SetLed(SUMMER,tSuOFF);		// DM211214 Summer aus wegen invertierter Ansteuerung
	LedTask();								// DM211214 Sonst ist der Summer beim Start immer AN
	InitDisp(); 							// Display initialisieren
	InitSyscon();							// Ab hier Ausgabe von Startmeldungen Debug.on
	InitFT_Device();  				// Geraete mit Folientastatur initialisieren
	InitMemLiveState();				// Contrast, Tasten von vor RESET wiederherstellen
#ifdef NoDebugStart
	DebugStop(0);//SH240104
#endif
	InitDevice();							// Beinhaltet InitBMZ, InitBMZInfo und InitUGISBus  //Anpassung->szAnpassung
	InitMsgSpeicher();				// Meldungsspeicher
	InitMemCheck();						// Vergleichs Checksumme bilden
	InitHistory();						// SH230221
//	 InitTemp();						// Temperatur Sensor ???
	ResetWatchdog();					// Hier nochmal ruecksetzen. Sonst irgendwo in rtc_init teilweise timeout und dauerhafter Neustart
	InitRtc();								// Realtime Clock am Ende damit oszi stabil  //DM220106 dauert 2 Sekunden warum?


	InitLongReset();					// Einmaligen Ruecksetzauftrag nach RTC-Initialisierung ausfuehren
	SaveLongResetTimestamp();			// Ersten gueltigen Zeitstempel sofort sichern
	InitHardware();						// Hardware spezifische Funktionen initialisieren
	InitAnzeige();
	InitFbfFlashState();
	debugInterfaceInfo();			// Schnittstellen Informationen auf der DEBUG Schnittstelle ausgeben
	ResetWatchdog();					// Watchdog starten
	InitPagerInterface();			// ESPA Interface Initialisieren
	InitmobilefInterface();		// SMARTRYX WEB Interface initialisieren
	InitCom7();   //DM260210
	IntSignalization();
	InitBlue();						  	//DM241130BLUE
  verifyProgrammcode(); 		//DM250410
	checkLicence();
	SysEvent2Flash("INF1001 Systemstart    ");  //DM250829 Systemstart Meldung erst nach InitRtc, ansonsten falscher Timestamp
	printDbgLevel(DebugAlways, "DBG4404 Start Main LOOP","------------------------");

	//	DebugStop(0);
	//  Timer fuer Tests von Funktionen
m_TimerTst = SetTimer(1000, onTestTimer); 		// 1 Sekunden Timer fuer Testzwecke
printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_TimerTst",m_TimerTst);

	m_TimerReinitDisp = SetTimer(1000, OnTimerReinitDisp); 		// 1 Sekunden nochmals InitDisp() SH260225

	// OS loop---------------------------------------------------------------------------------
while(1)
	{
		k++;
		mainLoopCount++;
		if(mainLoopCount==0)mainLoopCount=1;//nie wieder 0
		// TODO: Evtl. Frequenz des Aufrufs bisschen runterschrauben

		ProcessCurrentMonitoring(k);  // Leitungsueberwachung
//		ProcessMeasuring(k);       	// Diverse Messungen durchführen
		ProcessSundries(k);        		// RTC, TempSpeicher, Check Spannung
		//-------------------------------------
		ProcessTest();        //DM231016 Damit Testroutine nicht im Interrupt laeuft

		LedTask();
		ProcessKeyboard();
		//		Process4DSystem(); BMZ PORT

		//		ProcessCan();
		ProcessSyscon();					// Syscon Schnittstelle abarbeiten
		ProcessBlue2Syscon();			// DM241130BLUE DM241128 TODO Test forward Bluetooth Modul to COM7
		ProcessComSrvSyscon();		// DM260209 SysconPro auf zweiter BMZ Schnittstelle (Malte WebAccessor)

#ifdef UBoutAsOutput					//SH240318 bei Protec/C-TEC = CZ: UBout missbraucht und BMZ-Prot auch an COM7
			ProcessBmzAnUa();				//COM7 überwachen auf Pollantwort von UA(CZ) nach processKeyboard und  vor ProcessBMZ() sonst Tasten schon ACK(hier nur gelesen)
#endif
		if (true == optBmzActive && !(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)){
			ProcessBMZ();						// Kommunikation mit BMZ, Tasten abholen-> an BMZ senden
			ProcessKeyLedBwa();       //wenn ich==BWA: LEDs/Tasten die es bei BWA nicht gibt: immer aus bevor ausgerwertet(nach Leds von BMZ)
		}
#ifndef BMZ_AlterRedBus//nicht RedBus: Tasten/Leds in if_BMZ_AlterRedbus.c abgeholt(aufgerufen in ProcessRedBus() unten
		else if (!(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ))
			FbfTastenNoBmz();				//SH250821 wenn keineBMZ angeschlossen trotzdem FBF abholen und SummerAb auswerten
#endif
		CountMessages();					//DM200630	// MS240919: Zwischen ProzessBMZ und ProcessAnzeige verschoben, damit lfnNr der Meldung (fuer FBF-C) in ProcessAnzeige immer aktuell ist.

		ProcessOutRelais();				//SH251020 SaS-Relais nicht nur bei Stoerung
		ProcessUGISBus();					//UgisBus abarbeiten
		ProcessKeyLedBwa();       //wenn ich==BWA: LEDs/Tasten die es bei BWA nicht gibt: immer aus bevor ausgerwertet(nach UGIS)
		ProcessmobileFInterface();
		ProcessPagerInterface();
		ResetWatchdog();
		FreeMessages();
		ProcessFT();							//Tasten
		ProcessKeyLedBwa();       //wenn ich==BWA: LEDs/Tasten die es bei BWA nicht gibt: immer aus bevor ausgerwertet(nach FT)
		ProcessAnzeige();					//Display
		if (TakeFbfFlashUpdate())
			ProcessMemLiveState();
		ProcessMemCheck();				//Speicher pruefen

#ifdef DEBUG_LEVEL_CHECK
		if ((k % 10000) == 0) {
			checkDebugLevel();
		}
#endif
	}//while(1)
}//main

