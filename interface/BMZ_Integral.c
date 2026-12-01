/***********************************************************************
*                                                                     
*  FILE        :BMZ_Integral.c                                        
*  DATE        :25.04.2008                                            
*  DESCRIPTION :Auswertung Hekatron Schnittstelle Integral            
*  CPU TYPE    :H8/3052BF                                             
*  Created			:Ch.K.                                                 
*  Rev.        :1.0                                             			 		 
*  Copyright 2008 SCHRANER GmbH                                       
*                                                                     
*  DM091006 Ueberarbeitet verlagert in peripherie.c									 
*	 SH160314 ProcessCAMP() Z940 "SET_ALARM" kam bei Abschaltung        
*	 SH220125 Vers e Revisionsalarme als SET_REVISION(war SET_ALARM); 
*						RESET_Revision mit Timer weil BMZ alle 10sec RESET,SET sendet, Interne Module static    
*	         	COM_E->COM_BMZ                                            
*	 SH240723 Neuanpassung SM4 Version"a"; nur fuer Webacc - keine FBF da KM- benoetigt
*	          Basis aus SM3: HBINTE9e von 220126
*	                                                                   
*                                                                     
***********************************************************************/ 
//nur fuer Webacc - keine FBF da KM- benoetigt
//Trace  im Mithoerbetrieb nicht moeglich da Timing eng; BMZ:57600bps -> Syscon:19200bps (anderer antwortet schneller)
//Allgemein: von BMZ keine Texte - nur Info zu Melder(automatischer Melder/Löschanlage/Handmelder...)
/*
Msg:
68 20 20 68 21 40 01 00 30 01 00 00 00 8B 01 80 00 00 00 00 01 00 17 05 03 04 FF 06 00 00 59 05 0B 2E E4 07 4A 16
Start    Start                                                                                                 Ende
   len len

Poll
10 21 00 00 00 21 16
10 A1 00 00 00 A1 16
Start             Ende    //len immer=7

Revision: 
kommt alle 10sec(Timer fuer jede Gruppe separat in BMZ) RESET_REVISION Gruppe
-> ca.85-200ms später SET_REVISION Gruppe/Melder(wenn mehrere: nach weiteren 85-200ms naechster Melder)
=>Loesung SH220125: Bei RESET_REVISION Timer starten(bei SET_REVISION Timer stoppen)...erst wenn Timer abgelaufen MsgDelete

Aus USI-Schnittstelle kommen immer nur die Msg dieser BMZ - keine Msg von vernetzten BMZ!
*/
#include "init.h"
#ifdef BMZ_Integral

#include <string.h>
//#include <stdio.h>
//#include "stdlib.h"//atoi()

#include "timer.h"
#include "seriell.h"
#include "utils.h"
#include "anzeige.h"
//#include "frontend.h"
#include "moduldata.h"
#include "flashprog.h"
//#include "BMZ_Interface.h"		// MS220421
#include "meldungen.h"
#include "BMZ_Integral.h"
#include "timeUTC.h"
#include "rtc.h"
//#include "UGISbus.h"
#include "strings.h"

/* SM3
#include "iodefine.h"
#include "string.h"
#include "init.h"
#include "timer.h"
#include "peripherie.h"
#include "tabcon.h"
#include "seriell.h"
#include "utils.h"
#include "fat5.h"
#include "meldungen.h"
#include "fbfdata.h"
#include "BMZ_Integral.h"		
#include "timeUTC.h"
*/
//-----------------------------------------------------------------------

com_t COM_BMZ;
uint8_t m_Timer_BMZ;
uint16_t BMZ_TimeTick;  	// Wird durch Timer jede sec hochgezaehlt
uint16_t HB_TimeTick;	  	// Timer fuer die Alive Meldung
uint16_t TimeOutTick;			// Timer fuer Leitungsstoerung
uint8_t HB_send;				// true ==> Heartbeat senden
//uint8_t m_Timer_BMZ;
//-----------------------------------------------------------------------
/*
union LEN
	{
		uint8_t LenArray[2];
		uint16_t LenInt;
	} Len;
*/
struct MELDUNG IntegralMsg;
//-----------------------------------------------------------------------
uint16_t m_nCountTelegrammCOM0;								//Zaehler Empfangsarray
uint16_t m_nCountEndeCOM0;     								//len (Datagrammlaenge gesamtt)
uint8_t m_timer_RevisionReset=0;
uint8_t m_szTelegrammCOM0[1024];		//Empfangsarray
char RevResetGruppe[13], RevResetMelder[5];//SH220125 sichern der zu loeschenden Revisionsmeldung falls dazwischen nochwas anderes

//interne Prototypen
static void InitBMZ_Integral(void);
static char ProcessTelegramm(uint8_t* szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend);
static char CheckTelegramm(uint8_t* szTelegramm, uint16_t nCount);
static void ProcessVarTelegramm(uint8_t *szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend);
static void ProcessCNP(uint8_t* szTelegramm);
static char ProcessFixTelegramm(uint8_t *szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend);
static void GetProtocol(uint8_t* cProtocolGroup, uint8_t* cProtocolID, uint8_t cProtocol);
static void MakeControlByte(uint8_t cReceivedControlByte, uint8_t* cSendControlByte);
static void ProcessCAMP(uint8_t* szTelegrammCNP);
static long itoabf_in(const long nWert, char* szText, const uint16_t nBase);
static void MakeLineTwoZone(char* szOutput, uint16_t nSubType);
static uint8_t Systemmeldung(void);
static void ConVertTime(uint8_t* szTimeTel, uint8_t Sync);
static void OnTimerRevisionReset(void);//SH220125
static void FbfTasten2BMZ(void);//SH250821 z.Zt nur Summer ab lokal -> KM-Modul


#pragma section DeviceInfo	// Heka_Inte
const uint8_t devProt[4] 	= "PRO ";
const uint8_t devFab[5] 	= "HEKA ";
const uint8_t devBMZ[5] 	= "INTE ";
const uint8_t devVer[1] 	= "a";
const uint8_t LicenceBmzBit = 4;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section    


//-----------------------------------------------------------------------
void InitBMZInfo(void)	 			// Meldungen fuer Programmstart Initialisieren
{
//----------------"                    "	
	strcpy(szBMZTyp,"HEKATRON Integral   ");
	//strcpy(szAnpassung,"????????"); raus sonst nur ? in Displayanzeige statt FW
}
//-----------------------------------------------------------------------
void InitBMZ(void)						// Programmstart Initialisieren
{
	InitBMZ_Integral();
	InitMsg(&IntegralMsg);
	//strcpy(IntegralMsg.szMelder,"000");
	InitBMZInfo();
}
//-----------------------------------------------------------------------
void OnTimerBMZ(void)					// Timer jede Sekunde
{ 
	BMZ_TimeTick++;
	if (TimeOutTick < 25)				// Leitungsstoerung
			TimeOutTick++;

	if (TimeOutTick > 20)				// Leitungsstoerung
		LeitungsstoerungOn();
	else
		LeitungsstoerungOff();		
} 
//-----------------------------------------------------------------------
void InitBMZ_Integral(void)
{
	BMZ_TimeTick = 0;
	HB_TimeTick = 0;
	TimeOutTick = 0;
	COM_BMZ = COM0;	
 	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 			// Timer alle sec
	m_timer_RevisionReset= SetTimer(500, OnTimerRevisionReset);//SH220125
	StoppTimer(m_timer_RevisionReset);//SH220125
	InitCom(COM_BMZ,br57600,paEven,db8,sb1);  				// Schnittstelle initialisieren		
//	InitCom(COM_BMZ,br19200,paNone,db8,sb1); 		
	 m_nCountTelegrammCOM0 = 0;
   m_nCountEndeCOM0 = 0;   	
}
//-----------------------------------------------------------------------
void ProcessBMZ(void)
{   
   uint8_t c, szTelegrammSend[101];
   uint16_t nTelegrammSend = 0, i;

   FbfTasten2BMZ(); //SH250821 z.Zt nur Summer ab lokal -> KM-Modul

   if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))
   {    		         


      if(m_nCountTelegrammCOM0 == 0)//erstes Zeichen
     	{
       	if(c == 0x10)
       	{
             m_nCountEndeCOM0 = 7;//len=7
             m_szTelegrammCOM0[0] = c;
             m_nCountTelegrammCOM0 = 1;
       	}
       	else if(c == 0x68)
       	{
             m_nCountEndeCOM0 = 0;//-> len = 2.Zeichen+6
             m_szTelegrammCOM0[0] = c;
             m_nCountTelegrammCOM0 = 1;
       	}
       	//else kein Datagrammanfang: nix tun
     	}
      else//weitere Zeichen
      {
       	if( (m_nCountEndeCOM0 == 0) && m_nCountTelegrammCOM0 == 1)//zweites Zeichen "0x68 xx..." = len?
           m_nCountEndeCOM0 = c+6;//len
         	
				m_szTelegrammCOM0[m_nCountTelegrammCOM0] = c;//in Buffer
        m_nCountTelegrammCOM0++;

        if(m_nCountTelegrammCOM0 == m_nCountEndeCOM0)//len vollständig
        {

        	if(CheckTelegramm(m_szTelegrammCOM0, m_nCountTelegrammCOM0))  //Anfang, Ende, len, CS pruefen
        	if(ProcessTelegramm(m_szTelegrammCOM0, m_nCountTelegrammCOM0, szTelegrammSend, &nTelegrammSend))

        			TimeOutTick = 0;
         	//reset Datagramm:
					m_nCountTelegrammCOM0 = 0;
          m_nCountEndeCOM0 = 0;
				}
			}

      //Etwas zu senden?
      if(nTelegrammSend)
        for(i=0; i<nTelegrammSend; i++)
        {
          CommTxChar(COM_BMZ, szTelegrammSend[i]);
//        if(TRACE == 0x01)
//          CommTxChar(COM1, szTelegrammSend[i]+(uint8_t)0x80);
        }
   }
}

// checksumme wird berechnet von inkl. data[start] bis inkl. data[end]
uint8_t get_checksum(uint8_t *data, uint8_t start, uint8_t end) {
	uint8_t crc = 0;
	for (int i = start; i <= end; i++)
		crc += data[i];

	return crc;
}


static void FbfTasten2BMZ(void)//SH250821 z.Zt nur Summer ab lokal -> KM-Modul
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
			case Taste_Summer_Ab:
											//if (sysconpro_config.SummerAbZurBMZSenden() )
												//Befehl an BMZ
											summer_pressed(); //SH250821 lokal
											break;
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}
}
//-----------------------------------------------------------------------
char ProcessTelegramm(uint8_t* szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend)//Msg 68....16
{
   char bReturn = 0;
    		              
   if(szTelegramm[0] == 0x10)//Polling
      bReturn = ProcessFixTelegramm(szTelegramm, nCount, szTelegrammSend, nTelegrammSend);
   else//Msg
      ProcessVarTelegramm(szTelegramm, nCount, szTelegrammSend, nTelegrammSend);
   
   return bReturn;
}       
//-----------------------------------------------------------------------
char CheckTelegramm(uint8_t* szTelegramm, uint16_t nCount)//Anfang, Ende, len, CS pruefen
{
   char bReturn = 1;
   uint8_t cCheck = 0;//Cheksum
   uint16_t i;

   if(szTelegramm[nCount-1] == (uint8_t)0x16)    // Telegrammendekennung
   {
      if(szTelegramm[0] == (uint8_t)0x10)        // Startzeichen prüfen 10...16 == Polling
      {
         if(nCount != 7)// immer 7Zeichen
            bReturn = 0;
         else
         {
            // Prüfsumme bilden
            for(i=1; i<nCount-2; i++)
               cCheck += szTelegramm[i];
         }
      }
      else if(szTelegramm[0] == (uint8_t)0x68)   // Startzeichen prüfen 68...16
      {
         if(szTelegramm[1] != szTelegramm[2]) // Gleichheit der Längeneinträge  
            bReturn = 0;
         else if(szTelegramm[3] != (uint8_t)0x68)     // Wiederholtes immer Startzeichen
            bReturn = 0;
         else
         {
            // Prüfsumme bilden
            for(i=4; i<nCount-2; i++)
               cCheck += szTelegramm[i]; 
         }
      }
      else//Datagrammanfang falsch: nicht 0x10 || 0x68 
         bReturn = 0;
      if(cCheck != szTelegramm[nCount-2])//CS falsch
         bReturn = 0;
   }
   else 
      bReturn = 0;

   return bReturn;
}
//-----------------------------------------------------------------------
void ProcessVarTelegramm(uint8_t *szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend)//Msg empfangen
{
	/*
	// Neue Version
	uint8_t cControl, cProtocolGroup, cProtocolID;
	MakeControlByte(szTelegramm[4], &cControl);
	GetProtocol(&cProtocolGroup, &cProtocolID, szTelegramm[5]);

	if (cProtocolGroup == 0 && cProtocolID == 2 && szTelegramm[6] == 0) {
		memset(szTelegrammSend, 0, 24);
		szTelegrammSend[0] = 0x68;
		szTelegrammSend[1] = 0x12;
		szTelegrammSend[2] = 0x12;
		szTelegrammSend[3] = 0x68;
		szTelegrammSend[4] = cControl;
		szTelegrammSend[5] = szTelegramm[5];
		szTelegrammSend[6] = 0x01;
		szTelegrammSend[7] = 0x40;
		szTelegrammSend[8] = 0x01;
		szTelegrammSend[9] = 0x01;    // Time Option 0x01
		szTelegrammSend[10] = 0x01;
		szTelegrammSend[11] = 0x0a;   // Client Identifier

		szTelegrammSend[14] = 0x12;   // Group Adress

		szTelegrammSend[16] = 0x0F;
		szTelegrammSend[17] = 0x19;   // CMM - Option

		szTelegrammSend[19] = 0x22;   // Time-Master Option

		szTelegrammSend[23] = 0x16;

		szTelegrammSend[22] = get_checksum(szTelegrammSend, 4, 21);
		*nTelegrammSend = 24;
	} else {
		if (cProtocolGroup == 1 && cProtocolID == 0 && nCount > 16)
			ProcessCNP(szTelegramm);
		memset(szTelegrammSend, 0, 7);
		szTelegrammSend[0] = 0x10;
		szTelegrammSend[1] = cControl;
		szTelegrammSend[6] = 0x16;
		szTelegrammSend[5] = get_checksum(szTelegrammSend, 1, 4);
		*nTelegrammSend = 7;
	}

	return;
	*/

	// Alte Version
   uint8_t cControl, cProtocolGroup, cProtocolID;
   uint16_t i;

	//CommTxString(COM1, "\tTelegramm:");for(i=0;i<nCount;i++)CommTxChar(COM1, szTelegramm[i]);//
	
	//Datagramm analysieren
   MakeControlByte(szTelegramm[4], &cControl);//Controlbyte für Antwort erstellen
   GetProtocol(&cProtocolGroup, &cProtocolID, szTelegramm[5]); //ProtocolID und und -Group erstellen

   // Annahme Empty Token als Antwort
   szTelegrammSend[0] = (uint8_t)0x10;
   szTelegrammSend[1] = cControl;
   szTelegrammSend[2] = (uint8_t)0x00;
   szTelegrammSend[3] = (uint8_t)0x00;
   szTelegrammSend[4] = (uint8_t)0x00;
   szTelegrammSend[5] = (uint8_t)0x00;
   szTelegrammSend[6] = (uint8_t)0x16;

   for(i=1; i<5; i++)
      szTelegrammSend[5] += szTelegrammSend[i];
   *nTelegrammSend = 7;
 	
   switch(cProtocolGroup)//aus Datagramm[5]>>6
   {
      case 0:
						 switch(cProtocolID)//aus Datagramm[5]&= 0x3F
						 {
								case 0://LCP/NCP
											// N3-PPP/LCP Link Contorl Protocol (N3-PPP.pdf)
											break;

								case 2:
											 // N3-PPP/NCP Network Contorl Protocol (N3-PPP.pdf)
											 switch(szTelegramm[6])
											 {
													case 0:
														 // ClientRequest
														 szTelegrammSend[0] = (uint8_t)0x68;
														 szTelegrammSend[1] = (uint8_t)0x12;
														 szTelegrammSend[2] = (uint8_t)0x12;
														 szTelegrammSend[3] = (uint8_t)0x68;
														 szTelegrammSend[4] = (uint8_t)cControl;
														 szTelegrammSend[5] = (uint8_t)szTelegramm[5];
														 szTelegrammSend[6] = (uint8_t)0x01;
														 szTelegrammSend[7] = (uint8_t)0x40;
														 szTelegrammSend[8] = (uint8_t)0x01;
														 szTelegrammSend[9] = (uint8_t)0x01;    // Time Option 0x01
														 szTelegrammSend[10] = (uint8_t)0x01;		// 0x01
														 szTelegrammSend[11] = (uint8_t)0x0a;   // Client Identifier
														 szTelegrammSend[12] = (uint8_t)0x00;
														 szTelegrammSend[13] = (uint8_t)0x00;
														 szTelegrammSend[14] = (uint8_t)0x12;   // Group Adress
														 szTelegrammSend[15] = (uint8_t)0x00;
														 szTelegrammSend[16] = (uint8_t)0x0F;
														 szTelegrammSend[17] = (uint8_t)0x19;   // CMM - Option
														 szTelegrammSend[18] = (uint8_t)0x00;   // 0x05;
														 szTelegrammSend[19] = (uint8_t)0x22;   // Time-Master Option
														 szTelegrammSend[20] = (uint8_t)0x00;
														 szTelegrammSend[21] = (uint8_t)0x00;
														 szTelegrammSend[22] = (uint8_t)0x00;
														 szTelegrammSend[23] = (uint8_t)0x16;
														 *nTelegrammSend = 24;
														 for(i=4; i<22; i++)
																szTelegrammSend[22] += szTelegrammSend[i];
														 break;

											case 2:
														// Client Acknowledge
		//                     	if(szTelegramm[7] > 0)
		//                       	AfxMessageBox("Fehler initialisierung"); // Protokoll nicht verstanden
														break;
											 }//szTelegamm[6]
											 break;
						 }//ProtocolID
						 break;

      case 1://CNP/SFP
						 switch(cProtocolID)//[5] &= 0x3F
						 {
								case 0:
											 // N3-CNP Client Network Protocol (N3-CNP.pdf)
											 if(nCount > 16)
													ProcessCNP(szTelegramm);
											 break;
								case 1:
											 // N3-SFP Subnet Flooding Protocol (N3-SFP.pdf)
											 break;
								case 2:
											 // H1-P-MNW Max Network Protocol (H1-P-MNW.pdf)
											 break;
						 }//ProtocolID
						 break;
   }//switch(cProtocolGroup)
}
//-----------------------------------------------------------------------
void ProcessCNP(uint8_t* szTelegramm)
{
   uint16_t nLength = szTelegramm[13] & 0x7F;//erstes Bit weg
   uint16_t i;

   uint8_t szTelegrammCNP[1025];// szAusgabe[1025], szText[1025];
   //uint16_t nCount, nWert;

   for(i=0; i<nLength; i++)//immer 2Byte zusammen aber getauscht szTelegramm[14ff]: 12345678 -> 21436587
   {
      szTelegrammCNP[i*2]   = szTelegramm[14 + 1 + i*2];//CNP[0,2,4,6] = Tel[15,17,19,21]
      szTelegrammCNP[i*2+1] = szTelegramm[14 + i*2];//CNP[1,3,5,7] = Tel[14,16,18,20]
   }
   //CommTxString(COM1, "\t\tEmpfang :");for(i=0;i<=m_nCountTelegrammCOM0;i++)CommTxChar(COM1,  m_szTelegrammCOM0[i]);//
   //CommTxString(COM1, "\tCNPData :");for(i=0;i<(2*nLength);i++)CommTxChar(COM1, szTelegrammCNP[i]);//Zeichen gedreht [14...] ohne "...CS CS 00"
   switch(szTelegramm[12])  // Protocol ID
   {
      case 0:   // N3-CAMP			
         ProcessCAMP(szTelegrammCNP);
      break;

      case 1:   // N3-TP alle 1min
      	//CommTxString(COM1, "\t\tEmpfang :");for(i=0;i<=m_nCountTelegrammCOM0;i++)CommTxChar(COM1,  m_szTelegrammCOM0[i]);//
      	//CommTxString(COM1, "\t***Time :");for(i=0;i<(2*nLength);i++)CommTxChar(COM1, szTelegrammCNP[i]);//
      	ConVertTime(&szTelegrammCNP[4],true);//Uhrsync
      break;

      case 2:   // N3-CMP
      break;
   }
}
//-----------------------------------------------------------------------
char ProcessFixTelegramm(uint8_t *szTelegramm, uint16_t nCount, uint8_t* szTelegrammSend, uint16_t* nTelegrammSend)
{

#ifdef NEW_VERSION_1234
	// Hier neue Version mit gleicher Funktion und weniger Verwirrung (alte Version ist aus dem SM3)
	uint8_t cControl, cProtocolGroup, cDummyProtocolID;			// cProtocolID wird nicht benutzt

	MakeControlByte(szTelegramm[1], &cControl);
	GetProtocol(&cProtocolGroup, /* not used */&cDummyProtocolID, szTelegramm[2]);
	memset(szTelegrammSend, 0, 7);
	szTelegrammSend[0] = 0x10;
	szTelegrammSend[1] = cControl;
	szTelegrammSend[6] = 0x16;

	*nTelegrammSend = 7;

	bool ret = false;

	if (cProtocolGroup == 0) {
		switch (szTelegramm[3]) {
			case 0:
				ret = true;
				break;
			case 1:
				szTelegramm[3] = 0x02;
				break;
			case 3:
				szTelegramm[3] = 0x03;
				szTelegramm[4] = 250;
				break;
			case 5:
				szTelegramm[3] = 0x06;
				break;
		}
	}

	szTelegramm[5] = get_checksum(szTelegramm, 1, 4);
	return ret;
#endif

//#ifdef OLD_VERSION_123
	// Hier alte Version. Entweder erweitern und Daten auch nutzen oder weg?
	char bReturn = 0;

	uint8_t cControl, cProtocolGroup, cProtocolID;
   uint16_t i;

/*   vorerst keine Auswertung des Satzfolgebits   
   if(!MakeControlByte(szTelegramm[1], &cControl))
   {
      // letztes Telegramm wiederholen
   }
   else
*/  
   {
      MakeControlByte(szTelegramm[1], &cControl);
      GetProtocol(&cProtocolGroup, &cProtocolID, szTelegramm[2]);
      // Annahme Empty Token als Antwort
      szTelegrammSend[0] = (uint8_t)0x10;
      szTelegrammSend[1] = cControl;
      szTelegrammSend[2] = (uint8_t)0x00;
      szTelegrammSend[3] = (uint8_t)0x00;
      szTelegrammSend[4] = (uint8_t)0x00;
      szTelegrammSend[5] = (uint8_t)0x00;
      szTelegrammSend[6] = (uint8_t)0x16;

      *nTelegrammSend = 7;

      switch(cProtocolGroup)
      {
         case 0:
            switch(cProtocolGroup)
            {
               case 0:
                  // N3-PPP/LCP Link Contorl Protocol (N3-PPP.pdf)
                  switch(szTelegramm[3])
                  {
                     case 0:   // Empty Token
                        bReturn = 1;
                     break;

                     case 1:   // Master Call Request
                        szTelegrammSend[3] = (uint8_t)0x02;
                        szTelegrammSend[4] = (uint8_t)0x00;
                     break;

                     case 3:   // Actual Token Time
                        szTelegrammSend[3] = (uint8_t)0x03; // 0x03
                        szTelegrammSend[4] = (uint8_t)250;  // 250
                     break;

                     case 4:   // Actual Token Time Ack

                     break;

                     case 5:   // Cancel Link
                        szTelegrammSend[3] = (uint8_t)0x06;
                        szTelegrammSend[4] = (uint8_t)0x00;
                     break;

                     case 6:   // Cancel Link Acknowledge

                     break;

                     default:

                     break;
                  }
               break;

               case 2:
                  // N3-PPP/NCP Network Contorl Protocol (N3-PPP.pdf)
               break;
            }
         break;

         case 1:
            switch(cProtocolGroup)
            {
               case 0:
                  // N3-CNP Client Network Protocol (N3-CNP.pdf)
               break;

               case 1:
                  // N3-SFP Subnet Flooding Protocol (N3-SFP.pdf)
               break;

               case 2:
                  // H1-P-MNW Max Network Protocol (H1-P-MNW.pdf)
               break;
            }
         break;
      }
   }
   if(*nTelegrammSend)
   {
      for(i=1; i<5; i++)
         szTelegrammSend[5] += szTelegrammSend[i];
   }
   
   return bReturn;
//#endif
}
//-----------------------------------------------------------------------
void GetProtocol(uint8_t* cProtocolGroup, uint8_t* cProtocolID, uint8_t cProtocol)
{
	// Neue Version
	*cProtocolGroup = cProtocol >> 6;
	*cProtocolID = cProtocol & 0x3F;
	return;

	// Alte Version
   *cProtocolGroup = *cProtocolID = cProtocol;
   *cProtocolGroup = *cProtocolGroup >> 6;
   *cProtocolID &= 0x3F;
}
//-----------------------------------------------------------------------
void MakeControlByte(uint8_t cReceivedControlByte, uint8_t* cSendControlByte)//Controlbyte aus Datagramm für Antwort erstellen
{
	// Neue Version
	//*cSendControlByte = cReceivedControlByte & 0x83;
	//return;

	// Alte Version
   uint8_t cPB = 0x80 & cReceivedControlByte;
   *cSendControlByte = 0; // Bits 2,3,4 werden mit 0 besetzt. 
                         // Bit6 (RRQ) wird auf 0 gesetzt.
                         // Bit5 (M/S) wird auf 0 gesetzt.
   *cSendControlByte |= (0x02 & cReceivedControlByte);  // Bit1 (LC) wird an den Master zurückgesendet.
   *cSendControlByte |= (0x01 & cReceivedControlByte);  // Bit0 (LF) wird an den Master zurückgesendet.

   *cSendControlByte |= cPB;     
/*
   // Bit7 (PB) wird aus dem gesendeten Control-Eintrag übernommen, 
   // wenn letztes Telegramm akzeptiert wurde, 
   // das letzte Telegramm wird ansonsten wiederholt. 
   if(cPB != m_cOldPB)
   {
      *cSendControlByte |= cPB;     
      m_cOldPB = cPB;
   }
   else
   {
      *cSendControlByte |= m_cOldPB;
      bReturn = FALSE;
   }
*/   
}
//-----------------------------------------------------------------------
void ProcessCAMP(uint8_t* szTelegrammCNP)//Analyse empfangenes Datagramm
{
   uint16_t nFunctionType, nSubType, nElementNumber;
   uint16_t nSubElementNumber, nState, nSubState, nAddInfo;// nLevel
   uint16_t nStateEnd, nElementTypeMember, nElementTypeClass;
   uint16_t nGruppe, nMelder;
   //uint8_t i=0;
   uint8_t bProcess = 0;//i;

   switch(szTelegrammCNP[3])
   {
      case 0:
      case 1:
         // Element Type
         nElementTypeMember = (uint8_t)szTelegrammCNP[4];
         nElementTypeMember &= (uint8_t)0x0F;
         nElementTypeClass = (uint8_t)szTelegrammCNP[5];
         nFunctionType = (uint8_t)szTelegrammCNP[6];
         nSubType = (uint8_t)szTelegrammCNP[7];
         nElementNumber = (uint8_t)szTelegrammCNP[8];
         nElementNumber = nElementNumber << 8;//uint8 <<8 immer =0?!
         nElementNumber |= (uint8_t)szTelegrammCNP[9];
         nSubElementNumber = (uint8_t)szTelegrammCNP[10];
         nState = (uint8_t)szTelegrammCNP[11];
         nSubState = (uint8_t)szTelegrammCNP[12];
         //nLevel = (uint8_t)szTelegrammCNP[13];
         nAddInfo = (uint8_t)szTelegrammCNP[14];
         nAddInfo = nAddInfo << 8;
         nAddInfo |= (uint8_t)szTelegrammCNP[15];

         nStateEnd = (uint16_t)nAddInfo & (uint8_t)0x01;
         nGruppe = (uint16_t)nElementNumber + 1;
         nMelder = (uint16_t)nSubElementNumber;


         //CommTxString(COM1, "\tCNPDatagr:");for(i=0;i<=nLength;i++)CommTxChar(COM1, szTelegrammCNP[i]);//
         //CommTxString(COM1, "\tnElementTypeClass:"); CommTxChar(COM1, (char)(nElementTypeClass>>8));CommTxChar(COM1, (char)nElementTypeClass);//
         //CommTxString(COM1, "\tnState  :"); CommTxChar(COM1, (char)(nState >>8));CommTxChar(COM1, (char)nState );//
         //CommTxString(COM1, "\tnSubType:"); CommTxChar(COM1, (char)(nSubType>>8));CommTxChar(COM1, (char)nSubType);//
         //CommTxString(COM1, "\tnGruppe :"); CommTxChar(COM1, (char)(nGruppe>>8));CommTxChar(COM1, (char)nGruppe);//
         //CommTxString(COM1, "\tnMelder :"); CommTxChar(COM1, (char)(nMelder>>8));CommTxChar(COM1, (char)nMelder);//
         //CommTxString(COM1, "\tZeit[16]:"); for(i=0;i<5;i++)CommTxChar(COM1, szTelegrammCNP[16+i] );//


				//for(i=0;i<6;i++)CommTxChar(COM1,szTelegrammCNP[i+16]);
         if( (nFunctionType == 0) && (nElementTypeMember == 0) )
         {
            switch(nElementTypeClass)//siehe N3-CAMP.pdf
            {
               case 0:   			// Alarm, Störung, Abschaltung  (Zone)
                  switch(nState)//N3 CAMP
                  {
                     //case 0: Idle Ruhe
										 case 1:   // Alarm    

                           if(nGruppe)
                           {	
														 	//CommTxString(COM1, "\tAlarm");CommTxChar(COM1, nGruppe);//
														  IntegralMsg.cModus = SET_ALARM;     
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');    
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
                           }
                       
                     break;

                     case 2:   // Revisions Alarm
    
                           if(nGruppe)
                           {
														 	//CommTxString(COM1, "\tset Revision");CommTxChar(COM1, nGruppe);//
                              IntegralMsg.cModus = SET_REVISION;//SET_ALARM;     //SH220125 Revisionsalarm
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
                           }
                        
                     break;

                     case 3:   // Störung
                     
                           if(nGruppe)
                           {
														 	//CommTxString(COM1, "\tStoerung");CommTxChar(COM1, nGruppe);//
                              IntegralMsg.cModus = SET_STOERUNG;     
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                                switch(nSubState)
                                 {
                                    case 1:
                                       strcpy(IntegralMsg.szText2, (char *)s_kurzschluss[currentLanguage]);
                                    break;

                                    case 2:
                                       strcpy(IntegralMsg.szText2, (char *)s_drahtbruch[currentLanguage]);
                                    break;

                                    case 3:
                                       strcpy(IntegralMsg.szText2, "simulierte Störung");
                                    break;

                                    case 6:
                                       strcpy(IntegralMsg.szText2, "Element fehlt");
                                    break;
             
                                    case 7:
                                       strcpy(IntegralMsg.szText2, get_s_erdschluss());
                                    break;
                                 }               
															fb20(IntegralMsg.szText2);	                                     
                              bProcess = 1;
                           }
                       
                     break;

                     case 4:   // Revisions Störung
                   
                           if(nGruppe)
                           {
														 	//CommTxString(COM1, "\tRevisionsstoerung");CommTxChar(COM1, nGruppe);//
                              IntegralMsg.cModus = SET_STOERUNG;     
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                                 switch(nSubState)
                                 {
                                    case 1:
                                       strcpy(IntegralMsg.szText2, (char *)s_kurzschluss[currentLanguage]);
                                    break;

                                    case 2:
                                       strcpy(IntegralMsg.szText2, (char *)s_drahtbruch[currentLanguage]);
                                    break;

                                    case 6:
                                       strcpy(IntegralMsg.szText2, "Element fehlt");
                                    break;

                                    case 7:
                                       strcpy(IntegralMsg.szText2, get_s_erdschluss());
                                    break;
                                 }                                                   
															 fb20(IntegralMsg.szText2);
                               bProcess = 1;
                           }
                       
                     break;

                     case 5:   // Abschaltung
             
                           if(nGruppe)
                           {
														 	//CommTxString(COM1, "\tAbschaltung");CommTxChar(COM1, nGruppe);//
															IntegralMsg.cModus = SET_ABSCHALTUNG;     
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
                           }
                       
                     break;
										 default://SH220125
										 //case 6: Interne Abschaltung
										 //case 7: Revision
										 //case 8: Ansteuerrung
										 //case 9: Ruecksetzung
										 //case 10: Harter Alarm(mit UeE)
										 //...
										 //CommTxString(COM1, "\tDefault:");CommTxChar(COM1, nState);CommTxChar(COM1, nGruppe);//
										 break;
                  }
               break;
             //case 1: Input
               case 2:   // Systemstörung, Systemabschaltung (Output)
                  switch(nState)
                  {
                     case 3:   // Störung
                     case 4:   // Revisions Störung
                     
                           switch(nSubType)
                           {
                              case 1:
                                 IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                                 strcpy(IntegralMsg.szGruppe, get_s_gruppe_stoerung_loescheinrichtung(0));
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              break;

                              case 2:
                                 IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                                 strcpy(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_akustik);
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              break;

                              case 4:
                                 IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                                 strcpy(IntegralMsg.szGruppe, get_s_gruppe_stoerung_uee(0));
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              break;

                              case 6:
                                 IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                                 strcpy(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_brandfallsteuerung);
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              break;
                           }
                                                
                     break;

                     case 5:   // Abschaltung
                     
                           switch(nSubType)
                           {
                              case 1:
                                 IntegralMsg.cModus = SET_SYSTEMABSCHALTUNG;     
                                 strcpy(IntegralMsg.szGruppe, get_s_gruppe_abschaltung_loescheinrichtung(0));
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              break;

                              case 2:
															/*
															IntegralMsg.cModus = SET_ABSCHALTUNG;                              
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
															*/
															
                                 IntegralMsg.cModus = SET_SYSTEMABSCHALTUNG;     
                                 strcpy(IntegralMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik);
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
                              
															break;

                              case 4:
															/*
															IntegralMsg.cModus = SET_ABSCHALTUNG;                              
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
															*/
															
                                 IntegralMsg.cModus = SET_SYSTEMABSCHALTUNG;     
                                 strcpy(IntegralMsg.szGruppe, get_s_gruppe_abschaltung_uee(0));
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
																 
                              break;

                              case 6:
															/*
															IntegralMsg.cModus = SET_ABSCHALTUNG;                              
                              itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                              FillStringWith(IntegralMsg.szGruppe, 11, '0');
                              IntegralMsg.szGruppe[11] = '\0';
                              if( nMelder && (nMelder < 255) )
                              {
                                 itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                 FillStringWith(IntegralMsg.szMelder, 3, '0');   
                                 IntegralMsg.szMelder[3] = '\0';
                              }
                              MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                              bProcess = 1;
															*/
															
                                 IntegralMsg.cModus = SET_SYSTEMABSCHALTUNG;     
                                 strcpy(IntegralMsg.szGruppe,(char *)s_gruppe_abschaltung_brandfallsteuerung);
                                 IntegralMsg.szGruppe[11] = '\0';
                                 bProcess = 1;
																 
                              break;
                           }
                                              
                     break;
                  }
               break;
               //External fiktives Element
               case 3:   										// Sprinkler Löschanlage ???         // nElementTypeClass
                    	//CommTxString(COM1, "\tLoeschanlage:");CommTxChar(COM1, nState);CommTxChar(COM1, nGruppe);//
   									switch(nState)
                     {
                        case 1:   // Alarm Sprinkler Löschanlage

                              if(nGruppe)
                              {
   														  IntegralMsg.cModus = SET_ALARM;
                                 itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                                 FillStringWith(IntegralMsg.szGruppe, 11, '0');
                                 IntegralMsg.szGruppe[11] = '\0';
                                 if( nMelder && (nMelder < 255) )
                                 {
                                    itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                    FillStringWith(IntegralMsg.szMelder, 3, '0');
                                    IntegralMsg.szMelder[3] = '\0';
                                 }
                                 //if( !(GetJumper()&JP13) )
                                 MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                                 bProcess = 1;
                              }

                        break;
                        case 3:   // Störung Sprinkler Löschanlage

                              if(nGruppe)
                              {
                                 IntegralMsg.cModus = SET_STOERUNG;
                                 itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                                 FillStringWith(IntegralMsg.szGruppe, 11, '0');
                                 IntegralMsg.szGruppe[11] = '\0';
                                 if( nMelder && (nMelder < 255) )
                                 {
                                    itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                    FillStringWith(IntegralMsg.szMelder, 3, '0');
                                    IntegralMsg.szMelder[3] = '\0';
                                 }
                                 //if( !(GetJumper()&JP13) )
                                 MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                                 bProcess = 1;
                              }

                        break;
                        case 7:   // Störung Sprinkler Revision Löschanlage

                              if(nGruppe)
                              {
                                 IntegralMsg.cModus = SET_STOERUNG;
                                 itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                                 FillStringWith(IntegralMsg.szGruppe, 11, '0');
                                 IntegralMsg.szGruppe[11] = '\0';
                                 if( nMelder && (nMelder < 255) )
                                 {
                                    itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                    FillStringWith(IntegralMsg.szMelder, 3, '0');
                                    IntegralMsg.szMelder[3] = '\0';
                                 }
                                 //if( !(GetJumper()&JP13) )
                                 MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                                 bProcess = 1;
                              }

                        break;

                        case 5:   // Abschaltung Sprinkler Löschanlage

                              if(nGruppe)
                              {
   															IntegralMsg.cModus = SET_ABSCHALTUNG;
                                 itoabf_in(nGruppe, IntegralMsg.szGruppe, 10);
                                 FillStringWith(IntegralMsg.szGruppe, 11, '0');
                                 IntegralMsg.szGruppe[11] = '\0';
                                 if( nMelder && (nMelder < 255) )
                                 {
                                    itoabf_in(nMelder, IntegralMsg.szMelder, 10);
                                    FillStringWith(IntegralMsg.szMelder, 3, '0');
                                    IntegralMsg.szMelder[3] = '\0';
                                 }
                                 //if( !(GetJumper()&JP13) )
                                 MakeLineTwoZone(IntegralMsg.szText2, nSubType);
                                 bProcess = 1;
                              }

                        break;
                      }
               break;
               //Printer
   						 case 4:   // Abschaltung Drucker ???                          // nElementTypeClass
                     switch(nState)
                     {
                        case 5:   // Abschaltung Drucker

                              if(nGruppe)
                              {
                                IntegralMsg.cModus = SET_SYSTEMABSCHALTUNG;
                                strcpy(IntegralMsg.szGruppe, "000000ABDR0");
                                IntegralMsg.szGruppe[11] = '\0';
                                bProcess = 1;
                              }

                        break;
                      }
               break;
             //case 5:CI Bedienfeld
               case 6:   // Störung Batterie (Battery)
                     IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                     strcpy(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_batterie);
                     IntegralMsg.szGruppe[11] = '\0';
                     bProcess = 1;
               break;

               case 7:   // Störung Netz (Net)
                     IntegralMsg.cModus = SET_SYSTEMSTOERUNG;     
                     strcpy(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_netz);
                     IntegralMsg.szGruppe[11] = '\0';
                     bProcess = 1;
               break;
           
//---- hier Sprinkler einfügen IdF --------------------------------------------------------------------

                               								// nElementTypeClass
            }
//---------------------------- 						
            if(bProcess)
            {
               if(nStateEnd)//Reset
							 {
									//CommTxString(COM1, "\tbProcess ->RESET:");//
									//CommTxString(COM1, IntegralMsg.szGruppe);//				
									//CommTxString(COM1, IntegralMsg.szMelder);//
									
									switch(IntegralMsg.cModus)
										{
											case	SET_ALARM							:
												IntegralMsg.cModus = RESET_ALARM ;
												break;
											case 	SET_STOERUNG						:
												IntegralMsg.cModus = RESET_STOERUNG ;
												break;
											case 	SET_SYSTEMSTOERUNG			:
												IntegralMsg.cModus = RESET_SYSTEMSTOERUNG ;
												break;													
											case 	SET_ABSCHALTUNG				:
												IntegralMsg.cModus = RESET_ABSCHALTUNG ;
												break;	
											case 	SET_REVISION				:
												IntegralMsg.cModus = RESET_REVISION ;
												//CommTxString(COM1, "\t++++Timerstart RESET_REVISION:");//
												ReStartTimer(m_timer_RevisionReset);//SH220125
												strncpy(RevResetGruppe, IntegralMsg.szGruppe,12);RevResetGruppe[12]=0;//sichern
												strncpy(RevResetMelder, IntegralMsg.szMelder,4);RevResetMelder[4]=0;
												return;//SH220125 warten mit DelMsg nach Timer
												break;	
											case 	SET_SYSTEMABSCHALTUNG	:
												IntegralMsg.cModus = RESET_SYSTEMABSCHALTUNG ;
												break;					
										}
									GetLinie5(&IntegralMsg);
									fb20(IntegralMsg.szText1);				
									//CommTxString(COM1, "\t++++MsgDelete++++");//
                  MsgDelete(IntegralMsg, sSrcBmz);
							 }
							 else  
               {	
									//CommTxString(COM1, "\t ->Meldung:");CommTxString(COM1, IntegralMsg.szGruppe);CommTxChar(COM1, '/');CommTxString(COM1, IntegralMsg.szMelder);//
/*                 
										 if(IntegralMsg.cModus == SET_ABSCHALTUNG)		SH160314 Auskommentiert da falls Alarm RESET_ALARM an anderer Stelle bereits
                  	{
											IntegralMsg.cModus = SET_ALARM;// -> bei Absch kam immer Alarm+Abschaltung    :-(
                     	MsgDelete(IntegralMsg);
                     	IntegralMsg.cModus = SET_ABSCHALTUNG;
                  	}
*/									
									switch(IntegralMsg.cModus)
									{
										case SET_ALARM							:
											ConVertTime(&szTelegrammCNP[16],false);
											GetLinie5(&IntegralMsg);
											GetMelder5_2(&IntegralMsg);
											fb20(IntegralMsg.szText1);
											break;
										case SET_REVISION							:
											ConVertTime(&szTelegrammCNP[16],false);
											GetLinie5(&IntegralMsg);
											GetMelder5_2(&IntegralMsg);
											fb20(IntegralMsg.szText1);
											if(m_timer_RevisionReset)StoppTimer(m_timer_RevisionReset);//SH220125
											break;
										case SET_STOERUNG						:
											GetLinie5(&IntegralMsg);
											GetMelder5_2(&IntegralMsg);
											fb20(IntegralMsg.szText1);												
											strncpy(&IntegralMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);
											break;
										case SET_ABSCHALTUNG				:	
											GetLinie5(&IntegralMsg);
											GetMelder5_2(&IntegralMsg);
												fb20(IntegralMsg.szText1);		
											strncpy(&IntegralMsg.szText1[9],get_s_abschaltung(LEN_12),11);
											break;
										case SET_SYSTEMSTOERUNG			:
										case SET_SYSTEMABSCHALTUNG	:
											Systemmeldung();
											break;	
										default	:
											break;	
									}
									//CommTxString(COM1, "\t++++MsgAdd++++");//
                  MsgAdd(IntegralMsg, sSrcBmz);
               }
            }
         }
      break;
   }
	InitMsg(&IntegralMsg); 
	strcpy(IntegralMsg.szMelder,"000");
}
//----------------------------------------------------------------------
void OnTimerRevisionReset(void)//SH220125 Revision erst loeschen wenn kein erneuter SET dieser Gruppe kommt
{
	if(m_timer_RevisionReset)StoppTimer(m_timer_RevisionReset);//SH220125
	
	//CommTxString(COM1, "\t++++Timer:REVISION loeschen:");//
	//CommTxString(COM1, RevResetGruppe);//
	//CommTxString(COM1, RevResetMelder);//

	strncpy(IntegralMsg.szGruppe,RevResetGruppe, 12);//ruecksichern
	strncpy(IntegralMsg.szMelder,RevResetMelder, 4);//immer ==0 -> ganze Gruppe
	
	GetLinie5(&IntegralMsg);
	fb20(IntegralMsg.szText1);				
  MsgDelete(IntegralMsg, sSrcBmz);

}
//-----------------------------------------------------------------------
long itoabf_in(const long nWert, char* szText, const uint16_t nBase)
{
   unsigned long nErgebnis = 0, nWertIntern = (unsigned long)nWert, nRest = 0;
   unsigned long i = 0, j = 0, nBaseIntern = (unsigned long)nBase;
   char szTextIntern[33];  
   //uint8_t bNegative = 0;
   
   if( (nBase > 16) || (nBase <= 1) )
      return 0;
      
   do 
   {
      nRest = nWertIntern % nBaseIntern;          // der Rest ist das interessante       
      szTextIntern[i] = (char) nRest + '0';     
      i++;                                        // Zähler für Textfeld erhöhen
      nErgebnis   = nWertIntern / nBaseIntern;    // was ergibt die Division ?
      nWertIntern = nErgebnis;                    // letztes Ergebnis umspeichern
   }
   while(nErgebnis);     													// solange noch was da ist

   do
   {
      i--;
      szText[j] = szTextIntern[i];
      j++;      
   }
   while(i > 0);
   szText[j] = '\0';  														// Text mit '\0' abschliessen

   return j;          														// Anzahl Zeichen zurückgeben
}     
//-----------------------------------------------------------------------
void MakeLineTwoZone(char* szOutput, uint16_t nSubType)
{
   switch(nSubType)
   {
      case 1:
         strcpy(szOutput, "automatischer Melder");
      break;

      case 2:
         strcpy(szOutput, "Druckknopfmelder    ");
      break;

      case 3:
         strcpy(szOutput, "Sprinkler Gruppe    ");
      break;

      case 4:
         strcpy(szOutput, "CO2 Löschbereich    ");
      break;

      case 5:
         strcpy(szOutput, "Inergen Löschbereich");
      break;

      case 6:
         strcpy(szOutput, "Zwischendecke       ");
      break;

      case 7:
         strcpy(szOutput, "Doppelboden         ");
      break;

      case 8:
         strcpy(szOutput, "Funkmelder          ");
      break;
   }
   szOutput[20] = '\0';
}                                              
//-----------------------------------------------------------------------
uint8_t Systemmeldung(void)
{            
   uint8_t bReturn = 0;

      if(strcmp(IntegralMsg.szGruppe,(char *)s_gruppe_stoerung_netz) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, (char *)s_netz[currentLanguage]);
         fb20(IntegralMsg.szText2);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                                              
      if(strcmp(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_erde) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, get_s_erdschluss());
         fb20(IntegralMsg.szText2);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                                    
      if(strcmp(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_batterie) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, (char *)s_batterie[currentLanguage]);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                                               
      if(strcmp(IntegralMsg.szGruppe,"000000SFSK0") == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strncpy(IntegralMsg.szText2,"FSK Sabotage        ",20);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe,"000000SAEJ0") == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strncpy(IntegralMsg.szText2,"AEJ                 ",20);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe,get_s_gruppe_stoerung_loescheinrichtung(0)) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, get_s_loescheinrichtung());
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_akustik) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, (char *)s_akustik[currentLanguage]);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe,get_s_gruppe_stoerung_uee(0)) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strncpy(IntegralMsg.szText2,"ÜE                  ",20);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe, (char *)s_gruppe_stoerung_brandfallsteuerung) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, get_s_brandfallsteuerung());
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }   
      if(strcmp(IntegralMsg.szGruppe,(char *)s_gruppe_abschaltung_akustik) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_abschaltung(LEN_21),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2,(char *)s_akustik[currentLanguage]);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                 
      if(strcmp(IntegralMsg.szGruppe, get_s_gruppe_abschaltung_uee(0)) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_abschaltung(LEN_21),20);
         IntegralMsg.szText1[20] = '\0';
         strncpy(IntegralMsg.szText2,"ÜE                  ",20);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                 
      if(strcmp(IntegralMsg.szGruppe, (char *)s_gruppe_abschaltung_brandfallsteuerung) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_abschaltung(LEN_21),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2,get_s_brandfallsteuerung());
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                 
      if(strcmp(IntegralMsg.szGruppe,get_s_gruppe_abschaltung_loescheinrichtung(0)) == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_abschaltung(LEN_21),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2,get_s_loescheinrichtung());
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }     
      if(strcmp(IntegralMsg.szGruppe,"000000ABDR0") == 0)
      {
         strncpy(IntegralMsg.szText1,get_s_abschaltung(LEN_21),20);
         IntegralMsg.szText1[20] = '\0';
         strcpy(IntegralMsg.szText2, (char *)s_drucker[currentLanguage]);
         IntegralMsg.szText2[20] = '\0';
         bReturn = 1;
      }                 			            
   return bReturn;
}  
//-----------------------------------------------------------------------
void ConVertTime(uint8_t* szTimeTel, uint8_t Sync)
{
	/*3x 2Byte uhrzeit komprimiert:
	 * 15 14 13 12 11 10 9 8 7 6 5 4 3 2 1 0					Byte1
	 * 0  |---Minuten-----|--Sekunden-|-Wochentag
	 * 15 14 13 12 11 10 9 8 7 6 5 4 3 2 1 0					Byte2
	 * 0  0  |--Monat---|--Tag----|--Std----|
	 * 15 14 13 12 11 10 9 8 7 6 5 4 3 2 1 0					Byte3
	 *|-----Jahr----------------------------|
	 */
	//uint8_t i;
	tmUnix_t uxTimestamp=0;
	uint16_t iVar;
	char szBmzTime[20] = "01.01.1970 00:00:00";
	char tmp[3]={0,0,0};
	union LEN
	{
		char LenArray[2];
		uint16_t LenInt;
	} Len;

	szBmzTime[0]='\0';
	/*/Tag
	CommTxString(COM1, "\tszTimeTe:");for(i=0;i<5;i++)CommTxChar(COM1,szTimeTel[i]);//
	CommTxString(COM1, "\tTag2+3:");CommTxChar(COM1,szTimeTel[2]);CommTxChar(COM1,szTimeTel[3]);//
	memcpy(&Len.LenArray[0],&szTimeTel[2],2);
	CommTxString(COM1, "\tTag2+3:");CommTxChar(COM1,Len.LenArray[0]);CommTxChar(COM1,Len.LenArray[1]);//
	iVar = Len.LenInt;
	CommTxString(COM1, "\tVarHex:");CommTxChar(COM1,(iVar>>8));CommTxChar(COM1,iVar);//
	iVar &= 0x03e0;
	CommTxString(COM1, "\tiVar &:");CommTxChar(COM1,(iVar>>8));CommTxChar(COM1,iVar);//
	iVar = iVar >> 5;
	CommTxString(COM1, "\tiVar>>:");CommTxChar(COM1,(iVar>>8));CommTxChar(COM1,iVar);//
	itoa_0(iVar, tmp, 2);
	CommTxString(COM1, "\tASCII :");CommTxString(COM1, tmp);//
	strcpy(szBmzTime, tmp);
	strcat(szBmzTime, ".");
	*/
	//Tag
	memcpy(&Len.LenArray[0],&szTimeTel[2],2);
	iVar = Len.LenInt;	
	iVar &= 0x03e0;
	iVar = iVar >> 5;
	itoa_0(iVar, tmp, 2);
	strcpy(szBmzTime, tmp);
	strcat(szBmzTime, ".");
	//Monat
	memcpy(&Len.LenArray[0],&szTimeTel[2],2);
	iVar = Len.LenInt;		
	iVar &= 0x3c00; iVar = iVar >> 10;	
	itoa_0(iVar, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ".");
	//Jahr
	strcat(szBmzTime, "20");	//Tausender und Hunderter fix - kommt nicht von BMZ
	memcpy(&Len.LenArray[0],&szTimeTel[4],2);															// Jahr
	iVar = Len.LenInt;			
	itoa_0(iVar, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, " ");
	//Std
	memcpy(&Len.LenArray[0],&szTimeTel[2],2);
	iVar = Len.LenInt;		
	iVar &= 0x001f; 	
	itoa_0(iVar, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ":");
	//Min
	memcpy(&Len.LenArray[0],&szTimeTel[0],2);
	iVar = Len.LenInt;	
	iVar &= 0x7e00; iVar = iVar >> 9;	
	itoa_0(iVar, tmp, 2);
	strcat(szBmzTime, tmp);
	strcat(szBmzTime, ":00");//sec

	if(Sync)//aktuelle Uhrzeit
	{
		uxTimestamp = GetUxTimeFromStr(szBmzTime);
		SetTimeFromBMZ(uxTimestamp);
		printDbgLevel(DebugBmzIfInfo, "Aktuelle BMZ-Zeit: ", szBmzTime);
		//CommTxString(COM1, "\t***Set DatumZeit:");CommTxString(COM1, szBmzTime);//
	}
	else//Msg in Pipeline
	{
		//IntegralMsg.TimeStamp = SetFatTime(sTime);
		IntegralMsg.TimeStamp = GetUxTimeFromStr(szBmzTime);
		printDbgLevel(DebugBmzIfInfo, "Timestamp Msg: ", szBmzTime);
		//CommTxString(COM1, "\t***Msg DatumZeit:");CommTxString(COM1, szBmzTime);//
	}


	//CommTxString(COM1, "\tszTimeTe:");for(i=0;i<12;i++)CommTxChar(COM1,szTimeTel[i]);//
	//CommTxString(COM1, "\tDatumZei:");CommTxString(COM1,szBmzTime);//
}


#endif//ifdef BMZ_
