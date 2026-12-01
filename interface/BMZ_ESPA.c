/***********************************************************************/
/*                                                                     */
/*  FILE        : BMZ_ESPA.c   	  		                	               */
/*  DATE        : 18.04.2023                                           */
/*  DESCRIPTION : BMZ-Anpassung fuer Hekatron ESPA Protokoll  	       */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 1.0                                            			 */		 
/*                                                                     */
/*  Copyright 2023 SCHRANER GmbH                                       */
/*                                                                     */
/*                                                                     */
/***********************************************************************/ 

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//Bisher nur an SM3(Netaccessor) getestet/verkauft. Sollte theoretisch auch mit SM4 laufen(diese BMZ_ESPA.c): müsste noch von Dato FW-Übernahme SM3->SM4 beauftragt werden und getestet werden.
//Generell: IFAM-ESPA-Anpassung ist noch nicht vollständig(Netzstö, Erdschluss, VA, TAL...) siehe: Y:\UGIS_INTERFACE\2025\ESPA_IFAM_Hekatron\neu.txt

//device_hw

//shared
#include "seriell.h"
#include "anzeige.h"
#include "meldungen.h"
#include "UGISbus.h"
#include "timer.h"
#include "utils.h"
#include "if_espa.h"
#include "syscon.h"
#include "moduldata.h"//FBF-Tasten
//interface
#include "BMZ_Interface.h"
#include "BMZ_ESPA.h"


com_t COM_BMZ=COM0;

#pragma section DeviceInfo
	// 16 Byte Protokoll Informationen
	const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
	const unsigned char devFab[5]  ="HEKA ";		// 4..8   ID Hersteller BMZ Hekatron
	const unsigned char devBMZ[5]  ="ESPP ";		// 9..13  ID Zentrale		Protokoll ESPA
	const unsigned char devVer[1]  ="a";			  // 14		  ID Interface Version
	const uint8_t LicenceBmzBit = 35;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	/*#if BS_Version>5
		#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
	#endif*/
#pragma section
//  EOT gibt Leitung frei nach 5sec wenn ESPA-Error

#define  Poll {0x31,0x05,0x32,0x05,0x00}

char read_HB	    [3] 	= {'2', ENQ, '\0'};  						// 2<ENQ>
char read_Poll	  [5] 	= {'1', ENQ, '2', ENQ, '\0'};  	// 1<ENQ>2<ENQ>

char ReceiveStr[255];
uint8_t ReceivePos;
char SendStr[10];

#define EspaTimeout  (unsigned char) 10			// 10 Sekunden Timeout
#define DEV_ErrChBmz	(unsigned char) 0x01	// Chanel 1 Error
uint8_t m_EspaIfTimer;
uint8_t FEspaErrorCount 	= 0;
unsigned char bmzState 		= 0;	// BMZ Status
unsigned char bmzStateOld = 0;	// vorheriger BMZ Status

//Prototypen
void FbfTasten2BMZ(void);//FBF-Tasten z.Zt nur Summer ab - andere ueber KM-Modul?

void onEspaTimer(void)  // jede Sekunde
{
	if (FEspaErrorCount < 0xFF)
		FEspaErrorCount++;

	if ((FEspaErrorCount > EspaTimeout))
	{
		bmzState |= DEV_ErrChBmz;
	}
	else
	{
		bmzState &= ~DEV_ErrChBmz;
	}

	if (bmzState != bmzStateOld)  // Meldung ausgeben
	{
		bmzStateOld = bmzState;
		if (bmzState & DEV_ErrChBmz)
			LeitungsstoerungOn();
		else {
			LeitungsstoerungOff();
		}
	}
}

void FbfTasten2BMZ(void)
{
	uint8_t OutElement;
	uint8_t OutState;

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
			//case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			//case Taste_Brandfall:										// BFS
			//case Taste_BMZ_Rueck:							// T_SYSTEM
			//case Taste_UE_Ab:
			//case Taste_UE_Pruefen:
			case Taste_Summer_Ab: summer_pressed(); break;//SH250821
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}
}

bool CheckBccOk() {
	int i;
  uint8_t  x;

  x = 0;
	for(i=1; i < strlen(ReceiveStr) -1; i++) {
		x = x  ^ ReceiveStr[i];
	}

//	printDbgLevelHex(DebugBmzIfInfo, "DBG7070 First Char      ",ReceiveStr[1]);
//	printDbgLevelHex(DebugBmzIfInfo, "DBG7070 Last  Char      ",ReceiveStr[strlen(ReceiveStr) -2]);

//	printDbgLevelHex(DebugBmzIfInfo, "DBG7070 Checksumme ist  ",x);
//	printDbgLevelHex(DebugBmzIfInfo, "DBG7070 Checksumme soll ",ReceiveStr[strlen(ReceiveStr) -1]);

	return (ReceiveStr[strlen(ReceiveStr) -1] == x);
}

//  "Feuer 2/1 Ich bin ein DKM"
//	"Storung 3/1"
//	"Storung Grp 3"
//  "Absch. Grp 2"
//  "Storung Loop101 Storung oder Ausfall"
//	"RevFeuer 2/1 Ich bin ein DKM"

void msgAuswerten(char* parValue, uint8_t myDir) {
//	char parValue[80] = "Feuer 2/1 Ich bin ein DKM";
	//	char parValue[80] = "Storung Loop101 Storung oder Ausfall";
	//	char parValue[80] = "Storung Grp 3";

	struct MELDUNG myNewMsg;
	InitMsg(&myNewMsg);

	char szMsgTyp[21] = "";
	char szMG[12]     = "";
	char szMelder[21] = "";
	char szTmp[21]    = "";
	char myText1[21]  = "";
	char myText2[21]  = "";
	uint8_t bMsgTyp = 0;
	uint8_t txtLen = 20;

//	printDbgLevel(DebugBmzIfInfo, "******* sz1 ",parValue);

	NextWord(parValue, szMsgTyp,' '); 			//	2/1 Ich bin ein DKM  und  Feuer
	getUpper(szMsgTyp);						//  FEUER

	if (strIn(szMsgTyp,"FEUER")) 		{	bMsgTyp =	SET_ALARM;	}
	if (strIn(szMsgTyp,"STORUNG")) 	{	bMsgTyp =	SET_STOERUNG;	}
	if (strIn(szMsgTyp,"ABSCH.")) 	{	bMsgTyp =	SET_ABSCHALTUNG;	}
	if (strIn(szMsgTyp,"REVFEUER"))	{	bMsgTyp =	SET_REVISION;	}

	if (myDir == 0)  bMsgTyp = bMsgTyp + 0x20;  // Ruhemeldung


	if (bMsgTyp > 0) {
		NextWord(parValue, szMG,' ');

		getUpper(szMG);
		if (strIn(szMG,"GRP"))     // Bsp. Storung Gruppe 3
 			NextWord(parValue, szMG,' ');

		if (strIn(szMG,"LOOP")) {     // Bsp. Storung Loop101 Storung oder Ausfall
			strcpy(myText1, szMG);
		}

		if (strIn(szMG,"/")) {
			strcpy(szTmp, szMG);
			memset(szMG, '\0', sizeof(szMG));
      NextWord(szTmp,szMG,'/');
      NextWord(szTmp,szMelder,'/');
		}

//		printDbgLevel(DebugBmzIfInfo, "DBG7500 B*********** ",myText1);


		triml(parValue);
		if (strlen(parValue) < txtLen)
			txtLen = strlen(parValue);
		strncpy(myText2, parValue,  txtLen);
	}

	Leding0(szMG,11);
	Leding0(szMelder,3);
	fb20(myText2);
/*
	printDbgLevelInt(DebugBmzIfInfo, "DBG7564 txtLen",txtLen,1);
	printDbgLevel(DebugBmzIfInfo, "*******A szMsgTyp ",szMsgTyp);
	printDbgLevel(DebugBmzIfInfo, "*******A szMG     ",szMG);
	printDbgLevel(DebugBmzIfInfo, "*******A szMelder ",szMelder);
	printDbgLevel(DebugBmzIfInfo, "*******A szText1  ",myText1);
	printDbgLevel(DebugBmzIfInfo, "*******A szText2  ",myText2);
*/
	if (bMsgTyp != 0) {
		myNewMsg.cModus = bMsgTyp;
		strncpy(myNewMsg.szGruppe, szMG, 11);
		strncpy(myNewMsg.szMelder, szMelder, 3);
		strncpy(myNewMsg.szText2, myText2, 20);
		myNewMsg.msgSource = cMyAdr;
//printDbgLevel(DebugBmzIfInfo, "*******A1 szText1  ",myText1);
		if (strlen(myText1) > 0) {
			strcpy(myNewMsg.szText1, myText1);
//			printDbgLevel(DebugBmzIfInfo, "*******A2 szText1  ",myText1);
		} else {
			GetLinie5(&myNewMsg);
		}
		fb20(myNewMsg.szText1);
//		printDbgLevelHex(DebugBmzIfInfo, "DBG7800 bMsgTyp ", bMsgTyp);
//		printDbgLevel   (DebugBmzIfInfo, "DBG7800 szText1 ", myNewMsg.szText1);

		if (bMsgTyp ==	SET_STOERUNG)
			strncpy(&myNewMsg.szText1[13], "STÖRUNG", 7);
		if (bMsgTyp ==	SET_ABSCHALTUNG)
			strncpy(&myNewMsg.szText1[9],"ABSCHALTUNG",11);

		MsgPut(myNewMsg, sSrcDevice);
	}
}

void datenAuswerten(char *szReceiveStr) {
	int k;
	uint8_t myHead = 0;
	uint8_t myRec  = 0;
	char tempStr1[40] = "";
	char msgStr[80]   = "";
	char tempStr2[80] = "";
	bool ende = false;
	char tmpStr[2] = {0,0};
	uint8_t msgDir = 0;

	memset(tempStr1,0,sizeof(tempStr1)) ;
//	printDbgLevel(DebugBmzIfInfo, "DBG7080A ESPA szReceiveStr ",szReceiveStr);
	tmpStr[0] = SOH;
//  printDbgLevel(DebugBmzIfInfo, "DBG7050 tmpStr",tmpStr);
	k = pos(szReceiveStr, tmpStr); 													//<SOH>1<STX>1<US>55555<RS>2<US>Feuer 2/1 Ich bin ein DKM<RS>3<US>1<RS>4<US>3<RS>5<US>1<RS>6<US>1<ETX><84>
//	printDbgLevelInt(DebugBmzIfInfo, "DBG7050      k ",k,1);
//	printDbgLevelInt(DebugBmzIfInfo, "DBG7050 Laenge ",strlen(szReceiveStr)-k-1,3);
  memcpy(&szReceiveStr[0], &szReceiveStr[k+1], strlen(szReceiveStr)-k);  // SOH entfernen

//	printDbgLevel(DebugBmzIfInfo, "DBG7080B ESPA szReceiveStr ",szReceiveStr); 	//1<STX>1<US>55555<RS>2<US>Feuer 2/1 Ich bin ein DKM<RS>3<US>1<RS>4<US>3<RS>5<US>1<RS>6<US>1<ETX><84>
  myHead = szReceiveStr[0];      // Header
	switch(myHead)
	{
		case	'1' : strcpy(tempStr1,"Call to pager      "); break;
		case	'2' : strcpy(tempStr1,"Status Information "); break;
		case	'3' : strcpy(tempStr1,"Status Request     "); break;
		case	'4' : strcpy(tempStr1,"Call to pager      "); break;
		case	'5' : strcpy(tempStr1,"Other Information  "); break;
		default:    strcpy(tempStr1,"Unbekannt          "); break;
	}
//	printDbgLevel(DebugBmzIfInfo, "DBG7080 ESPA Header Blocktype ",tempStr1);		// HeaderTyp entfernen
	strdel(szReceiveStr,0,1);
//	printDbgLevel(DebugBmzIfInfo, "DBG7080C ESPA szReceiveStr ",szReceiveStr);		//<STX>1<US>55555<RS>2<US>Feuer 2/1 Ich bin ein DKM<RS>3<US>1<RS>4<US>3<RS>5<US>1<RS>6<US>1<ETX><84>

	tmpStr[0] = STX;
	k = pos(szReceiveStr, tmpStr);
  memcpy(&szReceiveStr[0],&szReceiveStr[k+1],strlen(szReceiveStr)-k);		//STX entfernen
//  printDbgLevel(DebugBmzIfInfo, "DBG7080D ESPA szReceiveStr ",szReceiveStr);		//1<US>55555<RS>2<US>Feuer 2/1 Ich bin ein DKM<RS>3<US>1<RS>4<US>3<RS>5<US>1<RS>6<US>1<ETX><84>

  while ((strlen(szReceiveStr) > 0) && (!ende)) {
  	memset(tempStr1,0,sizeof(tempStr1));
  	memset(tempStr2,0,sizeof(tempStr2));
  	tmpStr[0] = US;			// Variable  <US>  Wert
    k = pos(szReceiveStr, tmpStr);
    if (k == -1)
      ende = true;

//  	printDbgLevelInt(DebugBmzIfInfo, "DBG7086 Seperator US ",k,1);
    myRec = szReceiveStr[0];      // Header
  	switch(myRec)   	{
  		case	'1' : strcpy(tempStr1,"Pager Nr.      "); break;
  		case	'2' : strcpy(tempStr1,"Message        "); break;
  		case	'3' : strcpy(tempStr1,"Beep           "); break;
  		case	'4' : strcpy(tempStr1,"Call Type      "); break;
  		case	'5' : strcpy(tempStr1,"Transm.        "); break;
  		case	'6' : strcpy(tempStr1,"Priority       "); break;
  		case	'7' : strcpy(tempStr1,"Call Status    "); break;
  		case	'8' : strcpy(tempStr1,"System Status  "); break;
  		default:    strcpy(tempStr1,"Unbekannt      "); break;
  	}
  	strdel(szReceiveStr,0,k+1);	// Record Type und US entfernen
  	tmpStr[0] = RS;
  	k = pos(szReceiveStr, tmpStr);
  	if (k == -1) {
    	tmpStr[0] = ETX;
      k = pos(szReceiveStr, tmpStr);
      if (k == -1)
        return;
  		ende = true;
  	}
//  	printDbgLevelInt(DebugBmzIfInfo, "DBG7085 Seperator RS ",k,1);
  	memcpy(&tempStr2[0],&szReceiveStr[0],k);   // Wert kopieren
  	if (myRec == '2') memcpy(msgStr,tempStr2,k);   						//  Bsp.: Feuer 2/1 Ich bin ein DKM
  	if ((myRec == '4') && (tempStr2[0] == '3'))  msgDir = 1;  //  Call Type      >3< ==> Meldung kommend

  	printDbgLevel(DebugBmzIf, tempStr1,tempStr2);
  	strdel(szReceiveStr,0,k+1);	// Wert und RS entfernen

  }
  msgAuswerten(msgStr, msgDir);
}

void ser_BMZ_auswerten(unsigned char RedNr) {
	unsigned char z1;
	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &z1, 1)) {
		ReceiveStr[ReceivePos] = z1; ReceivePos++;
//		printDbgLevel(DebugBmzIfInfo, "DBG7061 ReceiveStr",ReceiveStr);

		if (strIn(ReceiveStr, read_Poll)) {
			printDbgLevel(DebugBmzIf, "DBG7063 ReceiveStr ","1<ENQ>2<ENQ>");
			memset(ReceiveStr,0,sizeof(ReceiveStr)) ;
    	ReceivePos = 0;
      SendStr[0] = ACK;
      FEspaErrorCount = 0;
    }

		if (strIn(ReceiveStr, read_HB)) {
			printDbgLevel(DebugBmzIf, "DBG7064 ReceiveStr ","2<ENQ>");
			memset(ReceiveStr,0,sizeof(ReceiveStr)) ;
    	ReceivePos = 0;
      SendStr[0] = EOT;
      FEspaErrorCount = 0;
    }

		if ((ReceivePos > 4) && (ReceiveStr[ReceivePos-2] == ETX)) {
//      sz := CheckBCC(ReceiveStr);
			printDbgLevel(DebugBmzIf, "DBG7065 ReceiveStr ",ReceiveStr);
			if (CheckBccOk()) {
				datenAuswerten(ReceiveStr);
	      SendStr[0] = ACK;
			} else {
	      SendStr[0] = NAK;
				printDbgLevel(DebugError, "DBG7066 ReceiveStr ","Checksum ERROR");
			}
			memset(ReceiveStr,0,sizeof(ReceiveStr)) ;
    	ReceivePos = 0;
      FEspaErrorCount = 0;
		}
	}
}

void InitBMZInfo()	   // Laden der Informationen nur fuer Anzeige
{
	printDbgLevelInt(DebugAlways, "BMZ3001 cBmzAdr  ", deviceConfig->cBmzAdr, 2);  //DM220104 BMZ Adresse 2 = FPA Mode
	strcpy(szBMZTyp,  "HEKATRON  ESPA Proto");
}

void InitBMZ()				// Programmstart Initialisieren
{
	InitBMZInfo();
  InitCom(COM_BMZ, br9600, paEven, db7, sb2);
	memset(ReceiveStr,0,sizeof(ReceiveStr));
	ReceivePos = 0;
	memset(SendStr,0,sizeof(SendStr)) ;
	m_EspaIfTimer = SetTimer(1000,onEspaTimer);				// Jede Sekunde
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_EspaIfTimer",m_EspaIfTimer);

}

void EspaTxString(char *str)
{
	while(*str) {
		CommTxChar(COM_BMZ,*str++);
	}
}

void ProcessBMZ() 			//
{
	ser_BMZ_auswerten(COM_BMZ);
	if (strlen(SendStr) > 0) {
		printDbgLevel(DebugBmzIfInfo, "DBG7070 SendStr    ", SendStr);
		EspaTxString(SendStr);
//		CommTxString(COM_BMZ,SendStr);
  	memset(SendStr,0,sizeof(SendStr)) ;
	}
	FbfTasten2BMZ();//z.zT nur Summerab auswerten: Tasten ueber KM-Modul?
}
