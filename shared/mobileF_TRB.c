/*
 * mobileF_LAN.c
 *
 *  Created on: 08.03.2023
 *      Author: max.schleifer
 */

#include "init.h"

#ifdef deviceFAT6
#else


#include <string.h>

#include "hardware.h"
#include "timer.h"
#include "measurements/sm4_pin_config.h"
#include "measurements/output_current.h"
#include "seriell.h"
#include "utils.h"
#include "if_mobileF.h"
#include "syscon.h"


// Zum Warten nach Start bis Modem sicher betriebsberei
uint8_t m_Timer_wait_for_start = INIT_TIMER;
void OnTimerWaitForStart();


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ProcessTRB()
//						Fuehrt Konfig oder Kommunikation mit Server aus
//						Wird regelmaessig in ProcessMobileFInterface aufgerufen
//						
//Aktualisierte Var: 
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ProcessTRB() {
	if (getcFlagMobileF(IS_REBOOTING))
		return;

	ProcessServer();

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		InitLAN()
//						Initialisiert das LAN-Modul und setzt die Konfig auf
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void InitTRB() {
	InitCom(COM_mobileF, br115200, paNone, db8, sb1);
//	InitCom(COM_mobileF, br19200, paNone, db8, sb1);			//DM240507 Dieter Test Umgebung
	StoppTimer(m_Timer_mobileF);

	printDbgLevel(DebugError, "DBG6004 InitTRB ", "br115200");


	// MS240606: 60s reichen nicht!
	// Reboot ist nach 90s vermutlich rum. 18 * 5s warten und jedesmal Restzeit anzeigen
	m_Timer_wait_for_start = SetTimer(5 * 1000, OnTimerWaitForStart);
//	m_Timer_wait_for_start = SetTimer(1 * 100, OnTimerWaitForStart);				//DM240510 TODO

	setcFlagMobileF(IS_REBOOTING, SET_FLAG);
	setcFlagMobileF(CONFIG_STILL_RUNNING, UNSET_FLAG);
	strcpy(szCurrentModem, "TRB255");

	/// MobileF ueber Syscon konfiguriert?
	if (t_IfNo == mobileFInterface) {
		printDbgLevel(DebugError, s_module, "mobileF Interface (TRB) nicht aktiv");
		return;
	}
	if (NULL == strstr(mobilefConfig->sz_mobilefId, "mobileF")) {
		printDbgLevel(DebugError, s_module, "mobileF nicht konfiguriert");
		mobileFInterface = t_IfConfError;
		return;
	}
}



//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerWaitForReboot()
//						Zeigt an, wenn die Zeit, die fuer das Rebooten nach 
//						einer Konfig-Aenderung eingeplant wird, rum ist.
//						Startet den mobileF-Timer
//						alle 5sec aufgerufen
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerWaitForStart() {
	static int ctr = 18;
	printDbgLevelInt(DebugError, "DBG7010 Warten auf Modem [s] ", ctr * 5, 2);
	ctr--;

	//CommTxString(COM1, "\t---Schnellstart Modem---");//ohne if(ctr>0)
	if (ctr > 0)
		return;

	ctr = 12;
	setcFlagMobileF(IS_REBOOTING, UNSET_FLAG);
	DbgMobileF(DebugError, "DBG7012", "MobileF-Timer los nach Start");
	KillTimer(&m_Timer_wait_for_start);			// Timer wird nie mehr benoetigt, deshalb freigabe
	ReStartTimer(m_Timer_mobileF);
}
#endif
