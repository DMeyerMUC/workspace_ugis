/*
 *  FILE        : BMZ_test.c
 *	DATE        : Thu, Apr 04, 2019
 *	DESCRIPTION : BMZ
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: V1.02	FAT Projekt
 *	Author			: CK
 *
*/

//Keine "Leitungsstörung BMZ"
//FBF-Tasten -> LED neben Taste wird bei aktivieren mit angesteuert
//FBF-Tasten erzeugen/löschen Testmeldungen
#include "init.h"
#ifdef BMZ_TEST

#include "BMZ_test.h"
#include "stdbool.h"
#include "moduldata.h"
#include "frontend.h"
#include "fbf.h"
#include "timer.h"
//#include "sm4_pin_config.h"

//Variablen
com_t COM_BMZ=COM0;


#pragma section DeviceInfo									// 16 Byte Protokoll Informationen
	const unsigned char devProt[4] ="PRO ";	  		// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="SCHR ";			// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="TEST ";			// 9..13  ID Zentrale
	const unsigned char devVer[1]  ="a";			  	// 14..15 ID Interface Version
	const uint8_t LicenceBmzBit    = 35;		 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif
#pragma section


//Prototypen
void Process_FBF_Key(void);
void SetTestMeldung(unsigned char cTestmodus);


uint8_t cAktMsg=0;//Testmeldung aktiv

void SetTestMeldung(unsigned char cTestmodus)
{
	struct MELDUNG ActMsg;

	CommTxString(COM1, "\tSET_TESTMELDUNG:");CommTxChar(COM1, cTestmodus);//CommTxChar(COM1, cAktMsg);CommTxChar(COM1, 0x20);//###

	InitMsg(&ActMsg);
	ActMsg.cModus = cTestmodus;
	strcpy(ActMsg.szGruppe,"000000STEST");
	//strcpy(ActMsg.szMelder,"000");
	strcpy(ActMsg.szText2 ,"       Guckst du...");
	strcpy(ActMsg.szText3 ," ...aber schnell!  ");
  switch(cTestmodus)
  {
		case SET_ALARM:	 			strcpy(ActMsg.szText1 ,"12/1 Testmsg Alarm  ");strcpy(ActMsg.szMelder,"001");cAktMsg|=0x01;break;
		case SET_STOERUNG: 		strcpy(ActMsg.szText1 ,"21/2 Testmsg Störung");strcpy(ActMsg.szMelder,"002");cAktMsg|=0x02;break;
		case SET_ABSCHALTUNG: strcpy(ActMsg.szText1 ,"56/7 Testmsg Abschlt");strcpy(ActMsg.szMelder,"003");cAktMsg|=0x04;break;
		case SET_VORALARM: 		strcpy(ActMsg.szText1 ,"99/1 Test Voralarm");strcpy(ActMsg.szMelder,"004");cAktMsg|=0x08;break;
		case SET_REVISION: 		strcpy(ActMsg.szText1 ,"77/1 Test Revision");strcpy(ActMsg.szMelder,"005");cAktMsg|=0x10;break;
		case SET_TECHALARM:		strcpy(ActMsg.szText1 ,"88/1 Test tech.Alarm");strcpy(ActMsg.szMelder,"006");cAktMsg|=0x20;break;
		default: 							strcpy(ActMsg.szText1 ,"00/0 Testmesg Unklar");strcpy(ActMsg.szMelder,"007");cAktMsg|=0x80;
  }


	MsgAdd(ActMsg, sSrcBmz);
	//CommTxChar(COM1, cAktMsg);//
}

void ClearTestMeldung(unsigned char cTestmodus)
{
	struct MELDUNG ActMsg;

	CommTxString(COM1, "\tRESET_TESTMELDUNG:");CommTxChar(COM1, cTestmodus);//CommTxChar(COM1, cAktMsg);CommTxChar(COM1, 0x20);//###

 	InitMsg(&ActMsg);
	ActMsg.cModus = cTestmodus;
	strcpy(ActMsg.szGruppe,"000000STEST");
	//strcpy(ActMsg.szMelder,"000");
	strcpy(ActMsg.szText2 ,"         XXXX       ");
	strcpy(ActMsg.szText3 ,"         XXXX       ");
	 switch(cTestmodus)
	  {
			case RESET_ALARM:	 			strcpy(ActMsg.szText1 ,"12/1 Testmsg Alarm  ");strcpy(ActMsg.szMelder,"001");cAktMsg&=~0x01;break;
			case RESET_STOERUNG: 		strcpy(ActMsg.szText1 ,"21/2 Testmsg Störung");strcpy(ActMsg.szMelder,"002");cAktMsg&=~0x02;break;
			case RESET_ABSCHALTUNG: strcpy(ActMsg.szText1 ,"56/7 Testmsg Abschlt");strcpy(ActMsg.szMelder,"003");cAktMsg&=~0x04;break;
			case RESET_VORALARM: 		strcpy(ActMsg.szText1 ,"99/1 Test Voralarm");strcpy(ActMsg.szMelder,"004");cAktMsg&=~0x08;break;
			case RESET_REVISION: 		strcpy(ActMsg.szText1 ,"77/1 Test Revision");strcpy(ActMsg.szMelder,"005");cAktMsg&=~0x10;break;
			case RESET_TECHALARM:		strcpy(ActMsg.szText1 ,"88/1 Test tech.Alarm");strcpy(ActMsg.szMelder,"006");cAktMsg&=~0x20;break;
			default: 								strcpy(ActMsg.szText1 ,"00/0 Testmsg Unklar");strcpy(ActMsg.szMelder,"007");cAktMsg&=~0x80;
	  }

  MsgDelete(ActMsg, sSrcBmz);
  //CommTxChar(COM1, cAktMsg);//
}


void InitBMZInfo()	 					// Meldungen fuer Programmstart Initialisieren
{//               "-------------------"
	strcpy(szBMZTyp,"Schraner BMZ_Test.c");
	//strcpy(szBMZTyp,"Test #*~&%$§ ²³{}");//
}

//-----------------------------------------------------------------------
void InitBMZ()									// Programmstart Initialisieren
{
	InitBMZInfo();
}
//-----------------------------------------------------------------------
void ProcessBMZ()
{
	Process_FBF_Key();//Tasten->LEDs
}



void Process_FBF_Key(void)//Tasten aus ArrFBF -> LED am FBF schalten
{
	uint8_t OutElement;
	uint8_t OutState;
	extern void setOutput1(bool is_on);
	extern void setOutput2(bool is_on);
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//CommTxString(COM1, "\t Neue Taste:");CommTxChar(COM1, OutElement+0x30);CommTxChar(COM1, OutState+0x30);//
		//BMZ rueckstellen
		if (OutElement == Taste_BMZ_Rueck)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				//CommTxString(COM1, "\t BMZ_r");
				printDbgLevel(DebugAlways, "§ BMZ    ","Rueckstellen gedrueckt");
				FBFLed2Arr(LED_BMZ_Rueck,tLED_ON);
			}
			if (OutState == T_UP)							// TR_RESET
			{
#error "MS250416: Taste BMZ Rueckstellen wird nicht mehr als T_UP ins Array gelegt! Dieser Fall wird also nie betreten. -> Umbauen oder kann das einfach raus?"
				//CommTxString(COM1, "\t BMZ_r");
				printDbgLevel(DebugAlways, "§ BMZ    ","Rueckstellen losgelassen");
				FBFLed2Arr(LED_BMZ_Rueck,tLED_OFF);
				StoppTimer(m_TimerFBF15Min);//sofort - nicht erst nach 15min
				FBF_15Min_aktiv = false;

				if(cAktMsg&0x08) ClearTestMeldung(RESET_VORALARM);//###TEST VORALARM
				else SetTestMeldung(SET_VORALARM);//###TEST
#ifdef deviceFAT6
				SetLed(LED_FBF_BMZrueck, tLED_OFF);
#else
				FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);
#endif
			}
		}
		//BFS ab
		if (OutElement == Taste_Brandfall)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","BFS ab gedrueckt");
				FBFLed2Arr(LED_Brandfall,tLED_ON);
				if(cAktMsg&0x20) ClearTestMeldung(RESET_TECHALARM);//###TEST ALARM
				else SetTestMeldung(SET_TECHALARM);//###TEST
				setOutput1(ON);//SH240318
				//R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_HIGH);
			}
			if (OutState == T_UP)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","BFS ab losgelassen");
				FBFLed2Arr(LED_Brandfall,tLED_OFF);
				setOutput1(OFF);//SH240318
				//R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_LOW);
			}
		}
		//UeE ab
		if (OutElement == Taste_UE_Ab)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","UeE ab gedrueckt");
				FBFLed2Arr(LED_UE_Ab,tLED_ON);
				if(cAktMsg&0x10) ClearTestMeldung(RESET_REVISION);//###TEST REVISION
				else SetTestMeldung(SET_REVISION);//###TEST
				setOutput2(ON);//SH240318
				//R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_HIGH);
			}
			if (OutState == T_UP)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","UeE ab losgelassen");
				FBFLed2Arr(LED_UE_Ab,tLED_OFF);
				setOutput2(OFF);//SH240318
				//R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_HIGH);
			}
		}
		//Akustik ab
		if (OutElement == Taste_Akustik)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Akustik ab gedrueckt");
				FBFLed2Arr(LED_Akustik,tLED_ON);
				if(cAktMsg&0x04) ClearTestMeldung(RESET_ABSCHALTUNG);//###TEST ABSCHALTUNG
				else SetTestMeldung(SET_ABSCHALTUNG);//###TEST
			}
			if (OutState == T_UP)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Akustik ab losgelassen");
				FBFLed2Arr(LED_Akustik,tLED_OFF);
			}
		}
		//UeE pruefen
		if (OutElement == Taste_UE_Pruefen)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","UeE pruef gedrueckt");
				FBFLed2Arr(LED_UE_Ausg,tLED_ON);

				//if(cAktMsg&0x20) ClearTestMeldung(RESET_TECHALARM);
				//else SetTestMeldung(SET_TECHALARM);
				if(cAktMsg&0x02) ClearTestMeldung(RESET_STOERUNG);//###TEST STOERUNG
				else SetTestMeldung(SET_STOERUNG);//###TEST
			}
			if (OutState == T_UP)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","UeE pruef losgelassen");
				FBFLed2Arr(LED_UE_Ausg,tLED_OFF);
			}
		}
		//Summer ab
		if (OutElement == Taste_Summer_Ab)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Summer ab gedrueckt");
				FBFLed2Arr(LED_LoeschAnlage,tLED_ON);
				/*
				CommTxString(COM1, "\tZeiger AnfangXXX:");
				if(AnfangAlarm==NULL) CommTxString(COM1, "\tAL =0");//
				else CommTxString(COM1, "\tAL =X");
				if(AnfangAlarm==EndeAlarm) CommTxString(COM1, " 0");//
				else CommTxString(COM1, " X");

				if(AnfangStoerung==NULL) CommTxString(COM1, "\tSt =0");//
				else CommTxString(COM1, "\tSt =X");
				if(AnfangStoerung==EndeStoerung) CommTxString(COM1, " 0");//
				else CommTxString(COM1, " X");

				if(AnfangAbschaltung==NULL) CommTxString(COM1, "\tAb =0");
				else CommTxString(COM1, "\tAb =X");//
				if(AnfangAbschaltung==EndeAbschaltung) CommTxString(COM1, " 0");//
				else CommTxString(COM1, " X");

				if(AnfangVoralarm==NULL) CommTxString(COM1, "\tVA =0");
				else CommTxString(COM1, "\tVA =X");
				if(AnfangVoralarm==EndeVoralarm) CommTxString(COM1, " 0");//
				else CommTxString(COM1, " X");

				if(AnfangRevision==NULL) CommTxString(COM1, "\tRev=0");
				else CommTxString(COM1, "\tRev=X");
				if(AnfangRevision==EndeRevision) CommTxString(COM1, " 0");//
				else CommTxString(COM1, " X");
				CommTxString(COM1, "\tAnzahl AL,St,Ab,VA,Rev,Tal:");
				CommTxChar(COM1,MsgAnz_AL+0x30 );CommTxChar(COM1, MsgAnz_ST+0x30 );CommTxChar(COM1,MsgAnz_AB+0x30  );
				CommTxChar(COM1, MsgAnz_VA+0x30 );CommTxChar(COM1,MsgAnz_Rev+0x30  );CommTxChar(COM1, MsgAnz_TAL+0x30 );
				*/
				if(AnfangAlarm!=NULL){CommTxChar(COM1, '\t');CommTxString(COM1, AnfangAlarm->szText1);}
				if(EndeAlarm!=NULL){CommTxChar(COM1, '\t');CommTxString(COM1, EndeAlarm->szText1);}

				//if(cAktMsg&0x20) ClearTestMeldung(RESET_TECHALARM);
				//else SetTestMeldung(SET_TECHALARM);
			}
			if (OutState == T_UP)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Summer ab losgelassen");
				FBFLed2Arr(LED_LoeschAnlage,tLED_OFF);
			}
		}
		//Alarmierung ab(FBF-C)
		if (OutElement == Taste_Alarmierung_Ab)
		{
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Alarmierung ab gedrueckt");
				FBFLed2Arr(LED_Alarmierung,tLED_ON);
			}
			if (OutState == T_DOWN)							// TR_RESET
			{
				printDbgLevel(DebugAlways, "§ BMZ    ","Alarmierung ab losgelassen");
				FBFLed2Arr(LED_Alarmierung,tLED_OFF);
			}
		}
	}
}



#endif//ifdef BMZ_





