/*
 *  FILE        : bluetooth.c
 *	DATE        : Wed, Mai 09, 2018
 *	DESCRIPTION : Bluetooth
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
 * DM250729 Bluetooth nur nach erfolgreicher Anmeldung
 *
*/

//DBG2001 Execute            >V<
//DBG1003 ResponceOK >RN4871 V1.18.3 4/14/2016 (c)Microchip Technology Inc
//DM260915 Geraetspezifische ID's Bsp.: FAT__02_5E2C, YXSB_02_5E2C

/*
 * aaaa_kk_xxxx
 * aaaa ==> Device Id aus sectionInfo
 * kk	==> Adresse in UGIS Definition
 * xxxx ==> Die ersten 4 Stellen
 * Bsp.: FAT__02_5E2C, YXSB_02_5E2C
*/
#include <r_gpio_rx_if.h>
#include <r_sci_rx_if.h>

#include <stdio.h>
#include <string.h>
#include <stdbool.h>

//device_hw
#include "bluetooth.h"
#include "hardware.h"
#include "seriell.h"
#include "syscon.h"
#include "watchdog.h"

//shared
#include "timer.h"
#include "rtc.h"

uint8_t bluetoothSessionValid = false; 		//  DM250729 Bluetooth nur nach erfolgreicher Anmeldung


//------------------------------------------------------- BL command
// CommTxString(COM_BT,"+\r");			// Blue echo on
// CommTxString(COM_BT,"$$$");			// Blue command mode
// CommTxString(COM_BT,"V\r");			// Blue AOK, V Firmware

bool waitforResponce(char * szSollResp) {
	char szIstResp[80];
	bool ready = false;
	uint8_t c3;
	uint8_t RxIn = 0;
	uint16_t waitCount = 0;

//	printDbgCom(COM7,"DBG1001 Receive Soll ", szSollResp);
	memset(szIstResp,0,sizeof(szIstResp));

	while (ready == false) {
	  while (R_SCI_Receive(SCI_CH_3_handle, &c3, 1) == SCI_SUCCESS) {
//		  printDbgHexCom(COM7,"BLU1002 Receive ", c3);
	  	szIstResp[RxIn++] = c3;
	  }

//	  printDbgCom(COM7,"BLU1002 Receive Ist ", szIstResp);

	  if (strIn(szIstResp, szSollResp)) {
	  	printDbgCom(COM7,"DBG1003 ResponceOK ", szIstResp);
	  	return true;
	  }
		ResetWatchdog();

	  waitCount++;
		R_BSP_SoftwareDelay(20, BSP_DELAY_MILLISECS);   		// 10 ms warten
		if (waitCount > 40) {																// 40 * 20 ms ==> 800 ms ==> timeout
			ready = true;
		}
	}
//	printDbgCom(COM7,"DBG1004 ResponceError ", szIstResp);
	return false;
}

bool EnterCommandMode(void) {				// Ohne delay funktioniert es nicht
	uint8_t z1 = '$';
	bool b;

//	printDbgCom(COM7,"DBG1000 Enter Command Mode ", "-----------");
	R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);   		// min 100 ms nach letztem Zeichen
	CommTxChar(COM_BT, z1);
	R_BSP_SoftwareDelay(10, BSP_DELAY_MILLISECS);   		// 10 ms warten
	CommTxChar(COM_BT, z1);
	R_BSP_SoftwareDelay(10, BSP_DELAY_MILLISECS);   		// 10 ms warten
	CommTxChar(COM_BT, z1);
	R_BSP_SoftwareDelay(10, BSP_DELAY_MILLISECS);   		// 10 ms warten
	b = waitforResponce("CMD");
	if (b == true) {
//	  printDbgCom(COM7,"DBG2000 Enter CMD Mode ", "successful");
	} else {
//	  printDbgCom(COM7,"ERR9002 Enter CMD Mode  ", "Error");
	}
	return b;
}

bool executeBluCmd(char* myCMD, char* myResponce) {
	char szCmdBlue[32];
	bool b;
	memset(szCmdBlue,0,sizeof(szCmdBlue));
	strcat(szCmdBlue, myCMD);																// SN,SM4_01
	strcat(szCmdBlue, "\n");																// SN,SM4_01\n
	CommTxString(COM_BT, szCmdBlue);
  printDbgCom(COM7,"DBG2001 Execute            ", myCMD);		//DM250728 Debug Ausgabe ohne Linefeed
	b = waitforResponce(myResponce);
	if (b == true) {
	  printDbgCom(COM7,"DBG2002 Execute successful ", myCMD);
	} else {
	  printDbgCom(COM7,"ERR0002 Error Execute CMD ", myCMD);
	}
	return b;
}

void ResetBlueTooth(void) {
	uint16_t i;
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_0, GPIO_LEVEL_HIGH);		// MODE_B
	for(i=0;i<4000;i++);
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_LOW);			// RESET_B
	for(i=0;i<4000;i++);
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_HIGH);		// RESET_B END
}

void InitBlue(void) {
	bool b;
	if (devRelease < 6)  { // DM250527 Wenn kein Bluetooth dann zurueck
		printDbgLevel(DebugAlways, "ERR4408 Firmware mit Version < 6 unterstuetzt kein Bluetooth ","");
		bluetoothActive = false;
	}
//	if (bluetoothActive == false)  // DM250527 Wenn kein Bluetooth dann zurueck
//		return;
	char devCmd[32];

	char devName[5] = {0};
	memcpy(devName, deviceInfo->devId, 4);        // "SM4_"

	snprintf(devCmd, sizeof(devCmd),
	         "SN,%s_%02d_%.4s",
	         devName,
	         deviceConfig->cUGISAdr,
	         szDeviceId);

  printDbg("DBG1002 Blue ID ", devCmd);  // DM260915 Geraetspezifische ID's Bsp.: FAT__02_5E2C, YXSB_02_5E2C


	ResetBlueTooth();

	R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);   	// 100 ms warten

	b = EnterCommandMode();													// Eigene Prozedur
	if (b == false) {
		return;
	}
	if (bluetoothActive == false) { // DM250527 Advertising stoppen Geraet nicht mehr sichtbar
		executeBluCmd("V", "Inc");					  	// DM250527 Advertising stoppen Geraet nicht mehr sichtbar
		executeBluCmd("SN,UNBEKANNT", "AOK");						// Name des Geräts
		executeBluCmd("R,1", "%REBOOT%");					// Reboot des Geraets
		return;
	}

	executeBluCmd("SS,C0", "AOK");					  	// DM241210 Enable Service "Device Information" and "UART Transparent"
	executeBluCmd("SDN,Schraner", "AOK");				// Name des Herstellers
	executeBluCmd(devCmd, "AOK");						// Name des Geräts
	executeBluCmd("SGA,0", "AOK");						// Advertisement-Leistung am Hochsten 0, am Niedrigsten 5"AOK"
	executeBluCmd("SC,0", "AOK");						// Conn. Adv. enabled, nonConn. Beacon disabled
	executeBluCmd("IA,Z", "AOK");						// Loeschen Advetisement Einstelungen
	executeBluCmd("IA,01,05", "AOK");					// Name des Geräts
	executeBluCmd("A", "AOK");							// Advertisement-Modus

	executeBluCmd("R,1", "%REBOOT%");						// Reboot des Geraets
	bluetoothSessionValid = false; 		//  DM250729 Bluetooth nur nach erfolgreicher Anmeldung
}

void ProcessBlue(void)  {				//DM241128 Forward Bluetooth Data to COM7
    uint8_t c3=0;
	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_3_handle, &c3, 1))
	{
		CommTxChar(COM7, c3);
		printDbgHex("DBG1001 Receive ", c3);
	}


}

void CmdTest(void) {
	char * myCMD1 = "$$$";
	char * myCMD2 = "r,1\n";

	CommTxString(COM_BT, myCMD1);
	printDbg("DBG2800 CmdTest",myCMD1);
  waitforResponce("CMD");
  CommTxString(COM_BT, myCMD2);
	printDbg("DBG2800 CmdTest",myCMD2);
  waitforResponce("Rebooting");

}

void ProcessDataFromBlue(char* sz_Receive) {
	printDbg("DBG2800 ProcessDataFromBlue ", sz_Receive);

	if (strIn(sz_Receive,"DISCONNECT")) {					// Wenn die Verbindung geschlossen wurde Bluetooth neu booten
		printDbg("DBG2800 ProcessDataFromBlue ", "REBOOT");
		EnterCommandMode();
		executeBluCmd("R,1", "%REBOOT%");						// Reboot des Geraets
		bluetoothSessionValid = false; 		//  DM250729 Bluetooth nur nach erfolgreicher Anmeldung
		clearSyscon(1);										// DM260203 Freigben der SysconPro Schnittstelle
	}

}


/*
void Config_Test_B(void)//SM4
{

	CommTxString(COM_BT, "$$$");															// command
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

//	CommTxString(COM12, "+\r\n");													// echo on
//	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM_BT, "V\r\n");
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM_BT, "ST,0064,0C80,0020,0600\r\n");
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM_BT, "SS,C0\r\n");												// serial profil
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM_BT, "---\r\n");													// command end
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM_BT, "R,1\r\n");													// reboot
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

}

void FirwareUpdate_B(void)//BT
{

	//R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);			// MODE_B	###das ist DxEN von COM0!! SH240802 raus
	R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);

	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);
	R_BSP_SoftwareDelay(200, BSP_DELAY_MILLISECS);
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_HIGH);

}

*/


