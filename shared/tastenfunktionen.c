/*
 *  FILE        : tastenfunktionen.c
 *	DATE        : Mon, Okt 15, 2018
 *	DESCRIPTION : tastenfunktionen
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CK
 *
 *
 //DM210424   Gilt nur fuer Daitem
*/

#include <stdio.h>
#include <string.h>
#include "init.h"

//device_hw
#include "bluetooth.h"
#include "hardware.h"
#include "display.h"

//shared
#include "flashprog.h"
#include "utils.h"
#include "seriell.h"
#include "UGISbus.h"
#include "syscon.h"
#include "anzeige.h"
#include "tastenfunktionen.h"
#include "timer.h"		 	//MZ210302 function ReStartTimer is used but without head file. a warung comes for it.
#include "moduldata.h" 	//MZ210519
#include "fbf.h" 				//MZ210519
#include "if_mobileF.h"
#ifndef deviceFAT6
	#include "frontend.h"
	#include "sit_ft.h"//Wartunsmodus setzen
#endif
#ifdef deviceFAT6
	#include "dummy_ft.h"
#endif

#include "history.h"
//#include "fbf_ft.h"

//extern volatile bool FK1SV_on; siehe moduldata.c
//extern volatile bool FK2SV_on; siehe moduldata.c


//Prototypen
void InputToDebugLed(uint8_t Input, uint8_t state);//ESPA-LED gn = Status Eingaenge In1+In2
void InputToPrintDebug(uint8_t cInput,bool cOnOff);

//---- FAT
void tstRedCmd() {
// 	devNumber = st_text[3];

	return;

	ugisCmd_t MyRedCmd2Send;
 	initUgisCmdSingleAdr(&MyRedCmd2Send, 1);
 	MyRedCmd2Send.cmd2Execute = T_CONFREAD;
 	MyRedCmd2Send.cmdSub = T_ConfReadDevInfo;
 	add2UgisCmdArr(&MyRedCmd2Send);

	printDbgLevelInt(DebugAlways, "DBG1005 Lese Info von Geraet ",MyRedCmd2Send.cmdTarget,3);
	return;
}



//---- INPUTS

void sver_on(void)//SH240613 in Betrieb - nur debug
{
	//SH260310 umgestellt auf DebugInternalInfo und kein "ERROR" => wird verzoegert ausgewertet: checkSVER() input_voltages.c
	//if(cMyAdr<2 || sysconpro_config.UGISSendenNurUeberKanal1() || (cSingleUGISBusA) || !sysconpro_config.UGISBusAktiv())//SH260310 hinzu noetig??
	printDbgLevel(DebugInternalInfo, "DBG4812 RED Spg. ","nur eine Spannung");
	 //CommTxString(COM_DBG, "\tRED Spg. SVER Err");//
}

void sver_off(void)//SH240613 in Betrieb - nur debug
{
	printDbgLevel(DebugInternalInfo, "DBG4813 RED Spg. ","beide wieder da");
	//CommTxString(COM_DBG, "\tRED Spg. SVER OK");//
}

void InputAction(uint8_t cInput, bool cOnOff)//Aktion nach SysconPro auswaehlen wenn Eingang aktiviert/deaktiviert
{
	//extern char cDeviceIn1, cDeviceIn2;//in flashprg.c
	uint8_t Aktion=0, InputNr=0;
	struct MELDUNG ActMsg;
	char szFlashMsg[30], szState[3]={0,0,0};
	memset(szFlashMsg,0,sizeof(szFlashMsg));

	InputToDebugLed(cInput, cOnOff);//-> LED_DIAG_ESPA_GN: ein eingang aktiv: blinkt
	InputToPrintDebug(cInput, cOnOff);//debugausgabe und in Ereignisspeicher: "INF020 IN1 = OFF->Opt.:4"

	if(cInput==INPUT1)//0x20
	{
		InputNr=1;
		Aktion = deviceConfig->cDeviceIn1;
	}
	else if(cInput==INPUT2)//0x40
	{
		InputNr=2;
		Aktion = deviceConfig->cDeviceIn2;
	}
	else return;//ungueltiger Eingang

	//CommTxString(COM1, "\tInputAction:");CommTxChar(COM1, cInput);CommTxChar(COM1, cOnOff);CommTxChar(COM1, Aktion);//

	switch(Aktion)
	{
		case 0: return;// Inaktiv
						break;
		case 1: //Wartungsmodus
						if(cOnOff==ON) //Input steigende Flanke
						{
							if(!(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus))
								FBFLed2Arr(State_Wartungsmodus, tLED_ON); //SH250917 Wartungsmodus verteilen, auch selber abholen
							else
								FBFLed2Arr(State_Wartungsmodus, tLED_OFF);
							strcpy(szFlashMsg,"INF021 IN->Wartungsmod=");//23Byte
							itoa(cOnOff, szState,16);
							strcat(szFlashMsg,szState);
							SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 IN->Wartungsmod=1"-> Ereignisspeicher
						}
						//else if((OnOff==OFF) //fallende Flanke: nix tun
						break;
		case 2:	FBFLed2Arr(LED_Zusatz1, cOnOff);
						strcpy(szFlashMsg,"INF021 IN->FAT_LED1=");//20Byte
						itoa(cOnOff, szState,16);
						strcat(szFlashMsg,szState);
						SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 IN->FAT_LED1=1"-> Ereignisspeicher
						break;//im UGIS verteilen und jeweils lokal schalten wenn moeglich:
							//FT_Set_LED(devFAT_FT, LED_FAT_Zusatz1, cOnOff);// lokal FT Zusatz-LED am FAT immer wie Status Eingang
							//TODO auch invertieren? oder als separate Option in SysconPro
		case 3:	FBFLed2Arr(LED_Zusatz2, cOnOff); //im UGIS verteilen und jeweils lokal schalten wenn moeglich:
						strcpy(szFlashMsg,"INF021 IN->FAT_LED2=");//20Byte
						itoa(cOnOff, szState,16);
						strcat(szFlashMsg,szState);
						SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 IN->FAT_LED1=1"-> Ereignisspeicher
						break;
		case 4:	FBFLed2Arr(LED_Zusatz3, cOnOff); //im UGIS verteilen und jeweils lokal schalten wenn moeglich:
						strcpy(szFlashMsg,"INF021 IN->FAT_LED3=");//20Byte
						itoa(cOnOff, szState,16);
						strcat(szFlashMsg,szState);
						SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 IN->FAT_LED1=1"-> Ereignisspeicher
						break;
		case 5:	FBFLed2Arr(LED_Zusatz4, cOnOff); //im UGIS verteilen und jeweils lokal schalten wenn moeglich:
						strcpy(szFlashMsg,"INF021 IN->FAT_LED4=");//20Byte
						itoa(cOnOff, szState,16);
						strcat(szFlashMsg,szState);
						SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 IN->FAT_LED1=1"-> Ereignisspeicher
						break;
		case 6: //Meldung erstellen(an YX)
						//CommTxString(COM1, "\tSET_MELDUNG_IN1:");CommTxChar(COM1, cTestmodus);//CommTxChar(COM1, cAktMsg);CommTxChar(COM1, 0x20);//
						InitMsg(&ActMsg);
						strcpy(ActMsg.szGruppe,"000000INPUT");
						strcpy(ActMsg.szMelder,"000");
						snprintf(ActMsg.szText1,20, "Adr%d Eing.%d aktiv", deviceConfig->cUGISAdr, InputNr );
						ActMsg.szMelder[2]=InputNr+0x30;
						strcpy(ActMsg.szText2 ,"  stille Meldung   ");
						strcpy(ActMsg.szText3 ,"                   ");
						if(cOnOff==ON) {
							ActMsg.cModus = SET_BFSTEUERUNG;//BF-Steuerung = aktivierte AE = nur FBF-C angezeigt
							MsgAdd(ActMsg, sSrcDevice);
						} else {
							ActMsg.cModus = RESET_BFSTEUERUNG;
							MsgDelete(ActMsg, sSrcDevice);
						}
						strcpy(szFlashMsg,"INF021 Msg:");//11Byte
						strncat(szFlashMsg, ActMsg.szText1,12); //20Byte
						SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF021 Msg:Adr5 Eing.2"-> Ereignisspeicher
						break;
		//case ? : //FBF-Befehle statisch/impuls: AkAb/BMZr
		default:// CommTxString(COM1, "\tERR Zukuenftige Aktion bei Eingang: FW updaten!");//
						printDbgLevelInt(DebugAlways, "DBG4818 unbekannte InputAction in dieser FW...updaten?? Aktionsnummer:", Aktion,2);
						break;
	}
}



void FK1SV_on(void)//SH250728 hier bereits berichtigt: ist Output1
{
	is_FK1SV_on=true;
	//printDbgLevel(DebugSensorError, "§ Kanal1 on",0);//SH250728
}
void FK1SV_off(void)//SH250728 hier bereits berichtigt: ist Output1
{
	is_FK1SV_on=false;
	//printDbgLevel(DebugSensorError, "§ Kanal1 off",0);//SH250728
}
void FK2SV_on(void)//SH250728 hier bereits berichtigt: ist Output2
{
	is_FK2SV_on=true;
	//printDbgLevel(DebugSensorError, "§ Kanal2 on",0);//SH250728
}
void FK2SV_off(void)//SH250728 hier bereits berichtigt: ist Output2
{
	is_FK2SV_on=false;
	//printDbgLevel(DebugSensorError, "§ Kanal2 off",0);//SH250728
}


void fbf_gefunden(bool b)
{
	if (true == b) {
		printDbgLevel(DebugAlways, "DBG4810 FBF_PRESENT ","FBF Vorhanden");
	} else {
		printDbgLevel(DebugAlways, "DBG4812 FBF_PRESENT ","Kein FBF Vorhanden");
	}
}

void InputToDebugLed(uint8_t Input, uint8_t state)//IN1+IN2 -> ESPA-LED gn SH240131
{
	static uint8_t cInputState=0;//welcher Eingang aktiv(Bit0=In1; Bit1=IN2)


	if(state==ON)
	{
		if(Input==INPUT1)	cInputState|=0x01;
		else 							cInputState|=0x02;
	}
	else
	{
		if(Input==INPUT1)	cInputState&=~0x01;
		else 							cInputState&=~0x02;
	}
#ifndef deviceFAT6
	//CommTxString(COM1, "\tStatus Input: ");CommTxChar(COM1, Input);CommTxChar(COM1, state);//
	switch(cInputState)
	{
		case 0: SetLed(LED_DIAG_ESPA_GN, tLED_OFF);break;//kein Eingang
		case 1:
		case 2:SetLed(LED_DIAG_ESPA_GN, tBLINK);break;//ein Eingang
		case 3:SetLed(LED_DIAG_ESPA_GN, tLED_ON);break;//beide Eingaenge
	}
#endif

}

void InputToPrintDebug(uint8_t cInput,bool cOnOff)//Debug und Stoerungshistory
{
	char szDbgMsg[30], szOpt[3];
	char szFlashMsg[40];
	//printDbgLevel(DebugFrontendInfo, "DBG4815 Input 1 ","OFF");
	memset(szDbgMsg, 0, sizeof(szDbgMsg));
	memset(szFlashMsg, 0, sizeof(szFlashMsg));
	memset(szOpt, 0, sizeof(szOpt));

	if(cInput==INPUT1) 			{strcpy(szDbgMsg, "IN1 = ");itoa(deviceConfig->cDeviceIn1, szOpt,16);}
	else if(cInput==INPUT2) {strcpy(szDbgMsg, "IN2 = ");itoa(deviceConfig->cDeviceIn2, szOpt,16);}//6Byte
	else
	{
		printDbgLevel(DebugError, "§ Statuswechsel Unspezifizierter Eingang ",0);
		return;
	}

	if(cOnOff==1) strcat(szDbgMsg, "ON");
	else if(cOnOff==0) strcat(szDbgMsg, "OFF");
	else strcat(szDbgMsg, "unsp.");//5Byte
	strcat(szDbgMsg, "->Opt.:");strcat(szDbgMsg, szOpt);//7+2Byte

	strcpy(szFlashMsg,"INF020 ");//7Byte
	strcat(szFlashMsg, szDbgMsg); //6+5+7+2 +7Byte=27Byte
	SysEvent2Flash(szFlashMsg);//max. 27Zeichen: "INF020 IN1 = 5"-> Ereignisspeicher
	printDbgLevel(DebugBmzIfInfo, "§ Status Eingang: ", szDbgMsg);
}


