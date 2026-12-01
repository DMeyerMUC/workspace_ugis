/********************************************************************************************
*
*  FILE        :bmz.c
*  DATE        :Tue, Mar 21, 2006
*  DESCRIPTION :BMZ-Anpassung
*  CPU TYPE    :H8/3048BF
*  Created     :chr
*  Rev.        :1.0
*  Copyright 2002, 2006 SCHRANER GmbH
*  Copyright 2007 SCHRANER GmbH
*  Rev.        :2.0
*  Revisor     :chr
*  OS-Migration:BMZ-Routinen f. NSC/profiSYS
*
*
*	SH 180103 Ver.n Taste "Sirene" an FBF-B nicht mehr 'Akustik off'
*						sndern nur aktive Sounder deaktiv bis nächster Alarm
*	SH190226	Ver. p Taste "Sirene" soll immer 0x80 zur BMZ senden. BMZ schaltet dann um(!!) Angabe Herr Surmann
*						->Änderung fat5.c "Si Ein/Aus" weg
*	SH191001	Ver. q automatisch kleines SM3 "FBF aktiv" ignoriern
*  SH220404  Timer Leitungsstörung überarbeitet
*  MZ220423  überarbeitet
*  SH220726  FBF-LEDs schalten
*  SH2208xx	Empfang Zeichen nicht Timer(MZ) sondern ProcessBMZ(), SM4-Zeit nach BMZ stellen, LEDs/TAsten ueberarbeitet
*  SH220822 CS berechnen in sep. Funktion. Bei senden erst Datagr zusammenstellen, CS berechnen, dann senden(bisher CS berechnen neben empfang/senden)
*  MS220907: Com-Stoerung erst nach 30 Sekunden, nicht nach 10 (Wunsch von NSC).
*  SH220912 LED Brandfall auf FBF-C nur wenn BMZ dieses Bist gesetzt - nicht bei jeder Ansteuerung! (Tel Herr Buß 12.9.22)
*  SH220913 Delay eingefuegt fuer RS485HD (nach Protokollbeschr mind. 2ms; max 50ms(Timeout)
*  SH220921 Ver."b" Nach Lampentest auch in Stoerebene, Display FBF-C nur 4Zeilig, FBF-C letzte Alarm bei Taste Alarm... auch MS2209xx (Zulasssung ÖNorm nun OK?!)
*  SH230807 Vers."c" FBF-Funktionen RedBus und lokal
*  SH230810 Debugausgabe empfangene Zeichen inkl. buf[Nr] test Zeilentrennung
*  SH230811 Zeichenempfang/Neustart bei Fehler sicherer(kein Zeichen verlieren) Fehler behoben: wenn ein ungueltiges Zeichen völlig aus dem Tritt - findet nicht mehr Anfang(immmer nach 2.Zeichen abgebrochen > Neustart(next Zeichen=1.Zeichen)
*	 SH230816 BMZgetText() Text3 mit nutzen
*	 SH231113 Version "d"LtgStöTimer ruecksetzen bereits in BMZ2LOW() und CounterLtgBmz, Timer alle 10sec -> 3x10sec=30sec. OnTimterLtgBmz() 2x alle 10sec (und 12sec??) aufgerufen. Mit Counter faellt nicht mehr auf
*	 					MeldungSuchen() Gr/Mel automatisch format5_2() sonst kein Offset in Text1
*	 SH231114 Mit ersten Pollantwort "RESET Info" senden
*						nach Neustart erst mal Empfangspuffer leeren sonst sendet SM4 nach ersten Pollantwort(mit "RESET-Info" noch weitere 10Pollantworten ohne neu angepollt zu sein
*	 SH241021 Ver."e"LEDs gingen nicht:FBF war deaktiviert; BFS wurden nicht angezeigt: wenn Format5_2 geht cModus verloren... ausgebaut und Anzeige Steuer/Relaisnummer hinzu
*	 SH260612 Brandwarn: geht auch Akustik stumm aber wieder raus da falls "normalse" SM4RM waere anders als BWBT direkt
*	 SH260619 bei BMZr nicht nur Stoe+AL rueckstellen, auch VA, Revi, TAL, Bfs
*	 SH261016 in Syscon "Absch steuert AL/St weggefallen-als Funktion bei Sigma eingebaut vor MsgAdd()
*	 SH261029 "Neuer Standard" = Text immer Zeile 2-3
***********************************************************************************************/
//Ver. z 200716: ohne Delay 1000 für FBF-B in BMZ2LOW()
//test: alle Meldungen die Empfangen ausgewertet / angezeigt?
//Achtung: in Anpassung if(myDisplay==devFBF_C) unterschieden: geht nur weil Austria=nur FBF-C(kein SIT/SM4...) -> else ist dann immer Deutschland: FAT/SIT/SM4...
//Brandwarnanlage: Akustik stumm wäre moeglich: Taste &0x08 für ca. 2sec senden(=Akustik umschalten am FBF-C). Da in BMZ als FAT(nicht FBF-C) konfig kommt österr. LED nicht)

/*
 * Aenderungen SM4:
 * pragma section DeviceInfo
 * "FatHeader.cBMZAdr" -> "deviceConfig->cBmzAdr"
 * COM0_HDRE
 * if(TRACE) -> if(traceLevel == TraceBMZ)
 * HDTE/HDRE raus da in seriell geregelt
 * struct stat Flag; -> struct statusFlag Flag;
 * struct    BMZF BmzF; ->
 * com_t COM_BMZ=COM0;
 * In InitBMZ() auch InitBMZInfo() aufrufen oder Anpassungsname auch kopiern
 * SET / RESET -> tLED_ON / tLED_OFF
 * T_ACTIVE / T_INACTIVE -> TR_ON / TR_OFF (LED Löschanlage)
 * als BMZ2: COM2 statt COM4
 * Auswahl BMZ-Schnittstelle: JP11 in Syscon
 * FBF aktiv JP11 -> deviceConfig->cFbfPara1 & 0x01
 * MsgAdd() / DeleteMsg() nun 2.Parameter Herkunft: MsgAdd(BMZ_Meld, sSrcBmz);
 * if(!(CommIsEmpty(COM0))) ... c = CommGetChar(COM0); -> if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &cEmpf, 1))
 * AlarmReset()/StoerungReset() -> AlarmReset(cMyAdr)/StoerungReset(cMyAdr)
 * #ifdef FBF_B -> #ifdef deviceFBF_C
*/

//TODO: Datagramm erst zusammenstellen - dann berechnen&pruefen (BMZ_Chk)
//ich schicke keine Antwort auf Datagramme - nur Poll (FatResp oder so nicht aufgerufen)
//CMD=0xC0 = Dat/Uhr siehe Z400: OK wie oft?? wird geräteuhr gestellt. Alle 1min = OK
//Datum &Zeit senden CMD=0x95 -> 0x15 = BMZ-Uhr nach Syscon stellen nicht implementiert
#include "init.h"
#if defined(BMZ_NSC) || defined(BMZ_ProfiSYS)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h> //isalpha()

#include "BMZ_Interface.h"
#include "BMZ_NSC_ProfiSYS.h"

#include "flashprog.h"

//device_hw
#include "hardware.h"

#include "flashprog.h"
#include "rtc.h"
#include "timer.h"
#include "utils.h"
#include "moduldata.h"
#include "meldungen.h"
#include "control.h"// defines TECHALARM, REV, STOERUNG... zusammengebastelt mit |=ADD bzw. DEL -> =SET_TECHALARM...
#include "syscon.h"
#include "timeUTC.h"
#include "strings.h"
#include "anzeige.h"
#include "fbf_c.h"  //MZ220423
#include "frontend.h"//SH220726
#include "UGISbus.h"

//---------------------- globale Variablen
com_t COM_BMZ=COM0;
unsigned char FirstStart=false;//SH231114 einmalig Empfangspuffer leeren
unsigned  char BMZ_Cnt;                       // Counter für Eingangspuffer
unsigned  char BMZ_Buf[61];                   // Eingangspuffer: Def max 60 Bytes
unsigned  char BMZ_SBF[8];                    // Sendepuffer

unsigned  char BMZ_LId;                       // Last ID
unsigned  char BMZ_State;
//unsigned char m_Timer_UEPR;
//unsigned  char FBF_Leds;                                                // falls angeschl.FBF
unsigned  char FBF_State;											//Tasten aus Array -> Bits ->zu senden

const     char RH_UGIS       ='0';

struct    BMZF BmzF;
struct statusFlag Flag;                       // Flags Betriebszustand
struct MELDUNG BMZ_Meld;
unsigned char tmr_LtgBMZ = 0;      // Timer Leitungsstoerung BMZ
uint8_t CounterLtgBmz = 0;//Zaehler wie oft 10sec timer ablaeuft

#pragma section DeviceInfo	//
const unsigned char devProt[4] ="PRO ";	  	// 0..3   Kennung Geraete Information
#ifdef BMZ_NSC // NSC Solution F1 / F2
	const unsigned char devFab[5]  ="NSCS ";		// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="F1F2 ";		// 9..13  ID Zentrale ID Zentrale
#else//Schraner Profisys
	const unsigned char devFab[5]  ="SCHR ";		// 4..8   ID Hersteller
	const unsigned char devBMZ[5]  ="PROF ";		// 9..13  ID Zentrale ID Zentrale
#endif
	const unsigned char devVer[1]  ="e";			  // 14..15 ID Interface Version (alte Gen = "l") //Vers. a = alt: q
	const uint8_t LicenceBmzBit = 16;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
#pragma section

//Prototypen
void COM_BMZ_alive(void);                     // BMZ-Schnittstelle laeuft... bei jedem senden aufgerufen
void BMZ2LOW(com_t com);                      // (Low-Level) Telegramm-receive/response
void BMZresp(com_t com);                      // Antwort an BMZ
void BMZrequ(com_t com);                      // Anfrage an BMZ
void BMZ2FAT(void);                           //Auswertung BMZ an FBF
void OnTimerLtgBMZ(void);                        //Softwaretimer
void BMZgetText(void);                        // Text aus BMZ-Telegramm extrahieren
void MeldungSuchen(void);      								//hier P&P vorbereiten
void MeldungReset(void);       								//durchreichen alt -> neu
char FindMyDeviceAddress(void);								//Geräteadresse leider hardwareabhängig
char Systemmeldung();
void FbfTaste2Bmz(void);
//void TimerUEPR(void);
void LedVonBMZ(uint8_t FBFNewState);
uint8_t CalcCS(uint8_t *Buffer, uint8_t len); //SH220822 Cheksumme berechnen, return Checksum
bool CheckLogicSpecial(MELDUNG_T NewMsg);//return: true=Meldung erstelen | false=Meldung ignorieren

void InitBMZ(void)
{

	//NoAlOnOff=true;//Ab steuert AL //SH220830 hinzu
	//NoStOnOff=true;//Ab steuert St //SH220830 hinzu

	tmr_LtgBMZ = SetTimer( 10000, OnTimerLtgBMZ);    	// 3x10sec Leitungsstoerung BMZ
	ReStartTimer(tmr_LtgBMZ);

	COM_BMZ_alive();														//Lebenszeichen von BMZ
	Flag.SCBMZ      = 0;   //SH220404 keine LtgStoe BMZ
	InitCom(COM_BMZ,br9600,paNone,db8,sb1);
	//if (FBFAktiv)   														//	FBF angeschlossen	Status um FBF-bit ergänzen
		BMZ_State |= 0x80; //SH231114 Bit dass FAT/FBF... neu gestartet hat
	//else
	//	BMZ_State |= 0x00;
	InitBMZInfo();

}
//-------------------------------------------------------
void InitBMZInfo()	 					// Meldungen fuer Programmstart Initialisieren
{
#ifdef BMZ_NSC // NSC Solution F1 / F2
	strcpy(szBMZTyp,"NSC Solution F1/F2  ");
#else
	//strcpy(szBMZTyp,"     Schraner       ");//profiSYS bzw. RedBus allgemein
	strcpy(szBMZTyp,"Schraner prof/Redbus");//profiSYS bzw. RedBus allgemein
#endif
	//strcpy(szAnpassung,"????????"); // raus sonst nur ? in Displayanzeige statt FW
	FBFAktiv = true;//SH230329 Syscon "Gerät hat FBF"//IsJumper(JP11);
	FirstStart=true;//SH231114
}

void ProcessBMZ(void)
{
	unsigned char tmp;
	if(FirstStart)//SH231114 einmalig Empfangspuffer leeren
		while (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &tmp, 1));//SH231114 alle angestauten abholen und verwerfen
	FirstStart=false;

	BMZ2LOW(COM_BMZ);  	//Zeichen abholen

	if (BmzF.RBF)
		BMZ2FAT();    		//Auswerten wenn gefüllt

	//Process_M_State(FBF_Leds); //LEDs schalten direkt bei Empfang
	FbfTaste2Bmz();			//FBF-Tasten aus Array -> FBF_State
/*
	if(FBFStatus) TODO gebraucht? bei keiner Anpassung?? SH220818 raus
	{
		FBFStatus = false;		//ein FAT hat Init angefordert in redbus.c sonst nirgends verwendet?!
		Process_M_State_Up(FBF_Leds);
	}
	*/
}

void BMZ2LOW(com_t com)                                         // (Low-Level) Telegramm-receive/response
{
 // unsigned short i=0;
	unsigned char c;
  static uint16_t  BMZ_Chk;                       								// Prüfsumme TODO: Datagramm erst zusammenstellen - dann berechnen&pruefen
  if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1)) //&& !(BmzF.RBF)) //SH230810 while->if; unabh RBF weil Zeichen schon geholt!
  {

//    if(BmzF.RBF)
//    	{CommTxString(COM1, "\tVerloren:");CommTxChar(COM1, c);}//noch in Auswertung: Zeichen werden an vorhandenes angehängt aber nicht mehr verarbeitet

    //CommTxChar(COM1, '\t');CommTxChar(COM1, BMZ_Cnt);CommTxChar(COM1, c);//
    switch(BMZ_Cnt)                                                     // nach Puffer-Position
    {
      //BMZ_Buf[0] Adr
    	case 0:                                                           // noch kein laufendes Tel./erstes Byte
    					if( (c!=0) && ((c < 0x40) || (c == 0xc0)) )                    // gültige Adresse? (01-0x3f | c0=Broadcast)SH230811: nicht 0
							{
								BMZ_Buf[BMZ_Cnt]    = c;                                      // Adresse in Puffer
								BMZ_Chk             = c;                                      // Init Prüfsumme
								BMZ_Cnt++;                                                    // nächstes Byte
							}
							break;
			//BMZ_Buf[1] Datenlänge
    	case 1:                                     											//Datenlänge
							if((c>3)&&(c < 60))                                             // definierte Maximallänge SH230810 Mindestens 4
							{
								BMZ_Buf[BMZ_Cnt]    = c;                                      // Datenlänge in Puffer
								BMZ_Chk            += c;                                      // Prüfsumme berechnen
								BMZ_Cnt++;                                                    // nächstes Byte
							}
							else                                                            // Fehler -> neuen Anfang suchen
							{
								if( (c!=0) && ((c < 0x40) || (c == 0xc0)) )										//SH230811 ist evtl das das erste Zeichen?
								{
									BMZ_Buf[0]    = c;
									BMZ_Cnt=1;
								}
								else																													//Neuanfang
									BMZ_Cnt             = 0;
							}
							break;
			//BMZ_Buf[2] CMD
      case 2:                                                           // Kommando
							switch (c & 0x7f)                                               // Kommando ohne Richtung(91->11; c1->41...)
							{
								case 0x01:                                                    // Softwareversion
								case 0x11:                                                    // Status
								case 0x33:                                                    // Status Interrupt
								case 0x40:                                                    // Datum&Uhrzeit
								case 0x41:                                                    // Meldung!
								case 0x42:                                                    // Konfiguration
								case 0x43:                                                    // LOGO Zeile1
								case 0x44:                                                    // LOGO Zeile2
								case 0x45:                                                    // Verzögerung
			//            BmzF.TRY          = 0;                                      // normaler Datenverkehr
									BMZ_Buf[BMZ_Cnt]  = c;                                      // Kommando mit Richtung in Puffer
									BMZ_Chk          += c;                                      // Prüfsumme berechnen
									BMZ_Cnt++;                                                  // nächstes Byte
								break;

								default:                                                      // Kommando nicht erkannt -> Abbruch
									BMZ_Cnt           = 0;
									//CommTxString(COM1, "Uups");//
								break;
							}
							break;
			//BMZ_Buf[3...]
      default:                                                          			// ab 3 Daten
							if (BMZ_Cnt < (BMZ_Buf[1] - 1))                                 // Daten aufzeichnen
							{
								BMZ_Buf[BMZ_Cnt]    = c;                                      // Datum in Puffer
								BMZ_Chk            += c;                                      // Prüfsumme berechnen
								BMZ_Cnt++;                                                    // nächstes Byte
							}
							else                                                            // Prüfsumme erreicht (or worse)
							{
								//CommTxChar(COM1, 0xDD);//SH230810 test Zeilentrennung
								BMZ_Buf[BMZ_Cnt]    = c;																			//Cheksumme =letztes Zeichen (nur zur Ausgabe benoetigt)
								//BMZ_Cnt==BMZ_Buf[1]-1
								//CommTxString(COM1, "\tDataLen:");CommTxChar(COM1, BMZ_Cnt);CommTxChar(COM1, BMZ_Buf[1]);//
								//CommTxString(COM1, "\tDatagramm:");for(i=0;i<BMZ_Buf[1];i++)CommTxChar(COM1, BMZ_Buf[i]);//
								//CommTxString(COM1, "\tMyAdr-30/Buf0:");CommTxChar(COM1, (FindMyDeviceAddress() - 0x30));CommTxChar(COM1, BMZ_Buf[0]);//

							//CS ok? = gültiges Telegramm
								//if(((BMZ_Chk & 0xff) - c) == 0)                             // Prüfsumme ok? = gültiges Telegramm
								if(CalcCS(BMZ_Buf, BMZ_Cnt)== c)															//CS richtig?
								{
								//an mich?
									if(BMZ_Buf[0] == (FindMyDeviceAddress() - 0x30))						//an mich
									{
										//BmzF.RBF      = 1;                                      // ReceiveBuffer "Full" -> HighLevel auswerten festgestellt in BMZresp()
										COM_BMZ_alive();//SH231113
										//CommTxString(COM1, "\t\tBMZresp");//
										BMZresp(COM_BMZ);                                             // Antwort generieren -> BmzF.RBF=1;
										BMZ_Cnt= 0;
									}
									else//nicht an mich oder Broadcast
									{
										//CommTxString(COM1, "\tBroadc?");CommTxChar(COM1, BMZ_Buf[2]);//
										if( (BMZ_Buf[0] == 0xc0) && (BMZ_Buf[2] & 0x80) )         // Broadcast-Adr.
										{
											BmzF.RBF      = 1;                                      // ReceiveBuffer "Full" -> HighLevel auswerten Broadcast
											//nix antworten
											COM_BMZ_alive();//SH231113
											//CommTxString(COM1, "\tBroadc");//
										}
										else if (BmzF.SRQ && ((BMZ_Buf[2] == 0x11) || (BMZ_Buf[2] == 0x41))) // anstehender ServiceReQuest und Fremdtelegramm
										{
											//CommTxString(COM1, "\tAntworten2");//
											COM_BMZ_alive();//SH231113
											BMZrequ(COM_BMZ); //cLDiag1 = 50; ##wird nie gesendet??
										}
										//else an andere
									}
								}
								//else CommTxString(COM1, "\t CS falsch");//CommTxChar(COM1,BMZ_Buf[1]);CommTxChar(COM1,BMZ_Cnt);for(i=0;i<BMZ_Buf[1];i++)CommTxChar(COM1,BMZ_Buf[i]);}//
								BMZ_Cnt             = 0;                                      // in jedem Fall nächstes Telegramm
								//nicht memset(BMZ_Buf...) sonst nix mehr auszuwerten in ProcessBMZ()
								//CommTxChar(COM1, '\t');//
							}
							break;
    }//switch
  }//while
}

uint8_t CalcCS(uint8_t *Buffer, uint8_t len) //SH220822 Cheksumme berechnen, return CS
{
	//alle Bytes addieren -> letztes Zeichen angehaengt
	uint8_t i;
	uint16_t CS=0;
	//CommTxString(COM1, "\tCS berechnen:");//

	for(i=0;i<(len);i++)
	{
		//CommTxChar(COM1, Buffer[i]);//
		CS+=Buffer[i];
	}
	CS &= ~0xFF00;//H-Bits loeschen
	//CommTxString(COM1, " CS:");CommTxChar(COM1, (uint8_t)CS);//

	return (uint8_t)CS;

}


//---------------------------------------------------------------------- Telegramm von der BMZ?
void BMZ2FAT(void)
{

	//Prämissen: Kommando Cx direkt oder Broadcast, korrektes Tel.laut Prüfsumme und Länge
	extern const char RED_STOER[21];
	//char BMZ_Clock[] = {"00.00.2000 00:00"}; als
	char szDateTime[20]="00.00.2000 00:00:03";//SH220819
	unsigned char i,j; //,j,k;
	unsigned int p1,p2;
	char szZahl[6];
	
	InitMsg(&BMZ_Meld);//SH220307 hinzu weil erste stelle Auswertung Datagramm
	Flag.SCbusy        = 1;                                                // BMZ_Meld.~ reservieren
	BMZ_LId            = BMZ_Buf[4];                                       // Letzte ID merken
	BMZ_Meld.cModus  = NOTHING;
	//CommTxString(COM1, "\tAuswerten:");for(i=0;i<BMZ_Buf[1];i++)CommTxChar(COM1, BMZ_Buf[i]);//
	//CommTxString(COM1, "\t");//

	switch (BMZ_Buf[2])//Kommando
	{
	//case 0x95: BMZ fordert Zeit an -> CMD15 Zeit senden = BMZ-Uhr stellen
	//Datum/Zeit von BMZ (alle 1min)
	case 0xc0:                                                           // Uhrzeit BCD-codiert
							//if ((0 < Flag.VCount) && (Flag.VCount < 3)) Flag.VCount++;       // nach Init weiterzählen für lock
							//strcpy(BMZ_Clock, "00:00");                                      // vorbelegen, terminieren

		//müsste: Tag,Mon,Std,Min-1
							//Tag
							szDateTime[0]  	|= ((BMZ_Buf[5] & 0xf0) >>4);
							szDateTime[1]  	|= ((BMZ_Buf[5] & 0x0f));
							//Mon -1
							szDateTime[3]  	|= ((BMZ_Buf[6] & 0xf0) >>4);
							szDateTime[4]  	|= ((BMZ_Buf[6] & 0x0f));
							//Jahr
							szDateTime[8]  	|= ((BMZ_Buf[7] & 0xf0) >>4);		//3F=?
							szDateTime[9]  	|= ((BMZ_Buf[7] & 0x0f));				//3F=?
							//Std
							szDateTime[11]  |= ((BMZ_Buf[8] & 0xf0) >>4);
							szDateTime[12]  |= ((BMZ_Buf[8] & 0x0f));
							//Min
							szDateTime[14]  |= ((BMZ_Buf[9] & 0xf0) >>4);
							szDateTime[15]  |= ((BMZ_Buf[9] & 0x0f));
							//CommTxString(COM1, "\tZ400 szDateTime:");for(i=0;i<20;i++)CommTxChar(COM1, szDateTime[i]);//alle 1min
							BMZ_Meld.TimeStamp = GetUxTimeFromStr(szDateTime);//fuer BMZ-Meldung
							SetTimeFromBMZ(BMZ_Meld.TimeStamp);
							break;//0xc0

	//Meldung
	case 0xc1:                                                          // Meldung!
							strcpy (BMZ_Meld.szMelder, "000");
							//CommTxString(COM1, "\tAnalyse Meldung(Org/Ke):");CommTxChar(COM1, BMZ_Buf[8]);CommTxChar(COM1, BMZ_Buf[9]);//
							switch (BMZ_Buf[8])//Org. = Herkunft
							{                                                                 // 00/01:
							// Protokollbeschr:"Einzelmelder" kommt bei Gruppenabschaltung/Gruppe in Revision
								case 0:	//Einzelmelder
												// @suppress("No break at end of case")
								case 1:	//Gruppe
												/*
												itoa_5(BMZ_Buf[5]*256+BMZ_Buf[6], BMZ_Meld.szGruppe);         // führende Nullen aber 0-4 statt 6-10
												for (i=0; i<5; i++)
												{
													BMZ_Meld.szGruppe[6+i] = BMZ_Meld.szGruppe[i];              // auf korrekte Position
													BMZ_Meld.szGruppe[i]   = '0';                               // führende Nullen
												}
												BMZ_Meld.szGruppe[5]     = '0';                               // fehlende 'Mittelnull' ergänzen
												BMZ_Meld.szGruppe[11]    = 0x00;
												BMZ_Meld.szMelder[3]     = 0x00;
												 */
												//Meldernummer
												if (BMZ_Buf[8] == 0) //Org=00=Einzelmelder
													itoa_3(BMZ_Buf[7], BMZ_Meld.szMelder);//Meldernummer in szMelder

												//Gruppennummer
												p1 = (unsigned char)BMZ_Buf[5];
												p1 = p1 << 8;
												p2 = (unsigned char)BMZ_Buf[6];
												p1 = p1 + p2;
												itoa_5(p1,szZahl);

												strncpy(BMZ_Meld.szGruppe,"000000",6);
												BMZ_Meld.szGruppe[6]='\0';
												strncat(BMZ_Meld.szGruppe,szZahl,5);
												//CommTxString(COM1,"\t Gruppe/Mel:");CommTxString(COM1,BMZ_Meld.szGruppe);CommTxChar(COM1,'/');CommTxString(COM1,BMZ_Meld.szMelder);//
												//----------------------------------------------------------------
												BMZgetText();
												switch(BMZ_Buf[9])//Kennung = Meldungstyp
												{
													case 0x01:
														BMZ_Meld.cModus  = ALARM;
														//CommTxString(COM1, " ALARM");//
														MeldungSuchen();
													break;
													case 0x02: // 2.Alarm Grenzwert
														BMZ_Meld.cModus  = ALARM;
														MeldungSuchen();
													break;
													case 0x03: // Revisionsalarm
														BMZ_Meld.cModus  = REVISION;
														MeldungSuchen();
													break;
													case 0x04: // Voralarm
														BMZ_Meld.cModus  = VORALARM;//STOERUNG; SH220323
														MeldungSuchen();
													break;
													case 0x05: // Störung "Technischer Alarm"
														BMZ_Meld.cModus  = TECHALARM;//STOERUNG; SH220323
														MeldungSuchen();
													break;
													case 0x06: // Störung
														BMZ_Meld.cModus  = STOERUNG;
														MeldungSuchen();
													break;
													//case 08 Erstalarm
													//case 0a Auslösung (z.B. 99/3 Hupe angesteuert)
													//case 0b Ruhe Auslösung
													//case 0e Information
													//case 0f Ruhe Information
													case 0x10: //Einschalten
													case 0x31: //aus Revisionsmodus //SH220919
														BMZ_Meld.cModus  = ABSCHALTUNG;
														MeldungReset();//nur diese
													break;
													case 0x20: // Ausschalten
													case 0x30: //Gr in Revisionsmodus //SH220919
														BMZ_Meld.cModus  = ABSCHALTUNG;
														MeldungSuchen();
													break;
													//case 31 Revision aus
													case 0x90: //AL+ST Rückstellen															//SH220823
													case 0xFF: //Ruhe n. Stoerung oder Techalarmn!
														BMZ_Meld.cModus  = STOERUNG;
														MeldungReset();//nur diese
														BMZ_Meld.cModus  = TECHALARM;//auch TAL SH230929
														MeldungReset();//nur diese
														//AlleMeldungenLoeschen;//alle ????
													break;
													default:
														//CommTxString(COM1, " DEFAULT");//
														//nicht ausgewertet
														break;
												}//switch Buf[9]
												//if(BMZ_Meld.cModus  == NOTHING) return;//SH220927 Was ist mit InitMsg() -> malloc frei zu geben TODO
												break; //1                                                         // 00/01:Ende Gruppe/Melder
//--------------------------------------------- #chk 16.02.22 Ausgänge 02:Ausgang
								//Ausgang
								case 0x02:
												//CommTxString(COM1, "\t BMZ2FAT() Ausgang =BFSTEUERUNG");//
												BMZgetText();
												//Gruppe/Melder
												p1 = (unsigned char)BMZ_Buf[6];
												itoa_5(p1,szZahl);
												strncpy(BMZ_Meld.szGruppe,"0S0000",6);			// STGo
												BMZ_Meld.szGruppe[6]='\0';
												strncat(BMZ_Meld.szGruppe,szZahl,5);
												strcpy(BMZ_Meld.szMelder, (char *)s_melder_000);
												i = 11; j = 0;
												while (BMZ_Buf[i] == 0x20) i++;                           // führende Leerzeichen verwerfen
												while((i < BMZ_Buf[1] -1) && (j < 20))                    // noch "im Telegramm" und "im String"
												{ BMZ_Meld.szText2[j] = BMZ_Buf[i];
													i++; j++;
												}
												while (j<20) BMZ_Meld.szText2[j++] = 0x20;                // auffüllen mit <SPC>
												BMZ_Meld.szText2[20]     = 0x00;                          // Terminierung

												switch(BMZ_Buf[9])//Kennung	SH241023
												{
													case 0x06://Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungSuchen();
																		break;
													case 0x0a://Ausloesung
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungSuchen();
																		break;
													case 0x0b://Ausloesung Ruhe
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungReset();
																		break;
													case 0x10://einschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungReset();
																		//auch RESET BFSTEUERUNG??
																		break;
													case 0x20://Ausschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungSuchen();
																		break;
													//case 0x0a://Auslösung
													//case 0x0b://Ruhe Auslösung
													//case 0x0e Information
													//case 0x0f: Information Ruhe
													case 0xFF://Ruhe Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungReset();
																		break;
												}
												break; //0x02
//-------------------------------------------- #chk 16.02.24	03:Relais					            
								//Relais
								case 0x03:
												//CommTxString(COM1, "\t BMZ2FAT() Relais =BFSTEUERUNG");//
												//Gruppe/Melder
												p1 = (unsigned char)BMZ_Buf[6];
												itoa_5(p1,szZahl);
												strncpy(BMZ_Meld.szGruppe,"0R0000",6);		// STGr
												BMZ_Meld.szGruppe[6]='\0';
												strncat(BMZ_Meld.szGruppe,szZahl,5);
												strcpy(BMZ_Meld.szMelder, (char *)s_melder_000);

												i = 11; j = 0;
												while (BMZ_Buf[i] == 0x20) i++;                           // führende Leerzeichen verwerfen
												while((i < BMZ_Buf[1] -1) && (j < 20))                    // noch "im Telegramm" und "im String"
												{ BMZ_Meld.szText2[j] = BMZ_Buf[i];
													i++; j++;
												}
												while (j<20) BMZ_Meld.szText2[j++] = 0x20;                // auffüllen mit <SPC>
												BMZ_Meld.szText2[20]     = 0x00;                          // Terminierung
												//CommTxString(COM1, "\t  cModus-1=");CommTxChar(COM1, BMZ_Meld.cModus);//
												switch(BMZ_Buf[9])//Kennung	SH241023
												{
													case 0x06://Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungSuchen();
																		break;
													case 0x0a://Ausloesung
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungSuchen();
																		break;
													case 0x0b://Ausloesung Ruhe
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungReset();
																		break;
													case 0x10://einschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungReset();
																		//auch RESET BFSTEUERUNG??
																		break;
													case 0x20://Ausschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungSuchen();
																		break;
													//case 0x0a://Auslösung
													//case 0x0b://Ruhe Auslösung
													//case 0x0e Information
													//case 0x0f: Information Ruhe
													case 0xFF://Ruhe Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungReset();
																		break;
												}
												break; //0x03
//-------------------------------------------- #chk 16.02.24 04:Steuerlinie	??? noch test			
								//Steuerlinie
								case 0x04:
												//CommTxString(COM1, "\t BMZ2FAT() Steuerlinie =BFSTEUERUNG");//
												p1 = (unsigned char)BMZ_Buf[6];
												itoa_5(p1,szZahl);
												strncpy(BMZ_Meld.szGruppe,"0L0000",6);		// STGü
												BMZ_Meld.szGruppe[6]='\0';
												strncat(BMZ_Meld.szGruppe,szZahl,5);
												strcpy(BMZ_Meld.szMelder, (char *)s_melder_000);

												i = 11; j = 0;
												while (BMZ_Buf[i] == 0x20) i++;                           // führende Leerzeichen verwerfen
												while((i < BMZ_Buf[1] -1) && (j < 20))                    // noch "im Telegramm" und "im String"
												{ BMZ_Meld.szText2[j] = BMZ_Buf[i];
													i++; j++;
												}
												while (j<20) BMZ_Meld.szText2[j++] = 0x20;                // auffüllen mit <SPC>
												BMZ_Meld.szText2[20]     = 0x00;                          // Terminierung
												//CommTxString(COM1, "\t  cModus-1=");CommTxChar(COM1, BMZ_Meld.cModus);//
												switch(BMZ_Buf[9])//Kennung	SH241023
												{
													case 0x06://Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungSuchen();
																		break;
													case 0x0a://Ausloesung
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungSuchen();
																		break;
													case 0x0b://Ausloesung Ruhe
																		BMZ_Meld.cModus = BFSTEUERUNG;
																		MeldungReset();
																		break;
													case 0x10://einschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungReset();
																		//auch RESET BFSTEUERUNG??
																		break;
													case 0x20://Ausschalten
																		BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																		MeldungSuchen();
																		break;
													//case 0x0a://Auslösung
													//case 0x0b://Ruhe Auslösung
													//case 0x0e Information
													//case 0x0f: Information Ruhe
													case 0xFF://Ruhe Störung
																		BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																		MeldungReset();
																		break;
												}
												break; //0x04
								//Eingang
								case 0x05:                                                      // 05:Eingang
											//if( deviceConfig->cAppMsg1 & 0x40)//Steuergruppen	//SH230524 raus da Bit anders genutzt
											{
												itoa_3(BMZ_Buf[6], BMZ_Meld.szMelder);                      // Nr.nach ASCII
												strcpy(BMZ_Meld.szGruppe, "000000");                        // führende Nullen
												if (BMZ_Buf[8] == 2) BMZ_Meld.szGruppe[7] = 'A';
												if (BMZ_Buf[8] == 3) BMZ_Meld.szGruppe[7] = 'R';
												if (BMZ_Buf[8] == 4) BMZ_Meld.szGruppe[7] = 'S';
												if (BMZ_Buf[8] == 5) BMZ_Meld.szGruppe[7] = 'E';
												//BMZ_Meld.szGruppe[7] = ':';
												for (i=0; i<3; i++)
													{
														BMZ_Meld.szGruppe[8 + i] = BMZ_Meld.szMelder[i];          // Nr.übernehmen
														BMZ_Meld.szMelder[i]     = '0';                           // und aus Melder löschen
													}
												BMZ_Meld.szGruppe[11]    = 0x00;
												BMZ_Meld.szMelder[3]     = 0x00;
							
												BMZgetText();
												if (!strcmp(BMZ_Meld.szText2, "                    "))        // kein Text aus Telegramm
												{
													if (BMZ_Buf[8] == 2) strcpy(BMZ_Meld.szText2, "Ausgang             ");
													if (BMZ_Buf[8] == 3) strcpy(BMZ_Meld.szText2, "Relais              ");
													if (BMZ_Buf[8] == 4) strcpy(BMZ_Meld.szText2, "Steuerlinie         ");
													if (BMZ_Buf[8] == 5) strcpy(BMZ_Meld.szText2, "Eingang             ");
													for (i=0; i<3; i++)
													{
														BMZ_Meld.szText2[17+i] = BMZ_Meld.szGruppe[8 + i];        // Nr.übernehmen
													}
												}
												if (BMZ_Buf[9] == 0x06) {BMZ_Meld.szGruppe[6] = 'S'; BMZ_Meld.cModus = SYSTEMSTOERUNG;    MeldungSuchen();}
												if (BMZ_Buf[9] == 0x10) {BMZ_Meld.szGruppe[6] = 'A'; BMZ_Meld.cModus = SYSTEMABSCHALTUNG; MeldungReset();}
												if (BMZ_Buf[9] == 0x20) {BMZ_Meld.szGruppe[6] = 'A'; BMZ_Meld.cModus = SYSTEMABSCHALTUNG; MeldungSuchen();}
												if (BMZ_Buf[9] == 0xff) {BMZ_Meld.szGruppe[6] = 'S'; BMZ_Meld.cModus = SYSTEMSTOERUNG;    MeldungReset();}
											}//Steuergruppen
											break; //0x05                                                         	// 2-5:I-O Ende

								//diverse Hardware
								case 0x06:                                                      	// 06:Hardware
											if (BMZ_Buf[7] == 1) strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_netz); // Netzspannung
											if (BMZ_Buf[7] == 2) strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_batterie); // Akku

											BMZ_Meld.cModus    = SYSTEMSTOERUNG;
											if (BMZ_Buf[7] < 3)                                           	// weitere Details ignoriert
											{
												if (BMZ_Buf[9] == 0x06) MeldungSuchen();
												if (BMZ_Buf[9] == 0xff) MeldungReset();
											}
											break;//0x06                                                          // 06:Hardware Ende
								//24V Spannung
								case 0x07:                                                      // 07:24V_Versorgung
											strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_spannungsversorgung);                     // "Spannungsversorgung"/Sicherungen
											BMZ_Meld.cModus    = SYSTEMSTOERUNG;
											if (BMZ_Buf[7] < 4)                                           // weitere Details ignoriert
											{
												if (BMZ_Buf[9] == 0x06) MeldungSuchen();
												if (BMZ_Buf[9] == 0xff) MeldungReset();
											}
											break;                                                          // 07:24V_Versorgung Ende
								//csae 08 Melderbaugruppe
								//case 09 Arcnet Karte
								case 0x0a://10 Loop
															strcpy(BMZ_Meld.szGruppe, "000000SLOOP");
															switch(BMZ_Buf[9])//Kennung	SH241023
															{
																case 0x06://Störung
																					BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																					MeldungSuchen();
																					break;
																//case 0x0e Information
																case 0xFF://Ruhe Störung
																					BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																					MeldungReset();
																					break;
															}
															break;

									case 0x0b://11 Löschanlage
														strcpy(BMZ_Meld.szGruppe, "000000SEXTN");
														switch(BMZ_Buf[9])//Kennung	SH241023
														{
															case 0x06://Störung
																				BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																				MeldungSuchen();
																				break;
															//case 0x0a://Auslösung
															//case 0x0b://Ruhe Auslösung
															case 0xFF://Ruhe Störung
																				BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																				MeldungReset();
																				break;
														}
														break;

								//12 FSD
								case 0x0e://14 Signalgeber
													strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_abschaltung_akustik);
													switch(BMZ_Buf[9])//Kennung	SH241023
													{
														case 0x06://Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungSuchen();
																			break;
														case 0x10://einschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungReset();
																			break;
														case 0x20://Ausschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungSuchen();
																			break;
														//case 0x0a://Auslösung
														//case 0x0b://Ruhe Auslösung
														case 0xFF://Ruhe Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungReset();
																			break;
													}
													break;
								case 0x0f://15 ÜE
													strcpy(BMZ_Meld.szGruppe, get_s_gruppe_abschaltung_uee(0));
													switch(BMZ_Buf[9])//Kennung	SH241023
													{
														case 0x06://Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungSuchen();
																			break;
														case 0x10://einschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungReset();
																			break;
														case 0x20://Ausschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungSuchen();
																			break;
														//case 0x0a://Auslösung
														//case 0x0b://Ruhe Auslösung
														case 0xFF://Ruhe Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungReset();
																			break;
													}
													break;
										//16 Verzögerung
								case 0x11://17 Brandfallsteuerung
													strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_abschaltung_brandfallsteuerung);
													switch(BMZ_Buf[9])//Kennung	SH241023
													{
														case 0x06://Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungSuchen();
																			break;
														case 0x10://einschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungReset();
																			break;
														case 0x20://Ausschalten
																			BMZ_Meld.cModus  = SYSTEMABSCHALTUNG;
																			MeldungSuchen();
																			break;
														//case 0x0a://Auslösung
														//case 0x0b://Ruhe Auslösung
														case 0xFF://Ruhe Störung
																			BMZ_Meld.cModus  = SYSTEMSTOERUNG;
																			MeldungSuchen();
																			break;
													}
													break;
								case 0x12://18 Summer
													if (BMZ_Buf[9] == 0x20)
													{
								//            cLSummer      = 0;
								//            if (cDipModus.bit.red) RED_cmd(AKUSTIK);
														//SetLed(SUMMER,tSuOFF);//SetSummer(tLED_OFF);//SH230807 nur lokal - LEDs ueber Array
														FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle SH250821
														summer_pressed();//lokal SH250821
														//FBFLed2Arr(...als LED gibts noch nicht
														//FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//SH230807 auch ueber array: alle Summer an Slaves gehen auch aus??
														//FBFTaste2Arr(Taste_Summer_Ab, T_UP);//wieder loesen
													}
													break;                                                          // 12:Summer ab ENDE
								//19 Wartung
								//20 Melderkonfig
								//21 Abschirmung
								case 22: //Org 0x16 Erdschluss	SH231120
											strcpy(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_erde);
											BMZ_Meld.cModus    = SYSTEMSTOERUNG;
											strcpy(BMZ_Meld.szText2,get_s_erdschluss());
											if (BMZ_Buf[9] == 0x06) MeldungSuchen();
											if (BMZ_Buf[9] == 0xff) MeldungReset();
											break;
								//23 Cheksum Dataflash
								//24 Neustart BMZ
								case 24:// 0x18 -> Neustart BMZ
											//ZentralenReset();//SH220823 oder nur Stoe+Al loeschen?
											//CommTxString(COM1, "\t\tZENTRALENRESET, Stoe Neustart setzen");//
											AlarmReset(cMyAdr);
											StoerungReset(cMyAdr, bmzstoerReset);
											AbschaltungReset(cMyAdr);//SH231116 hinzu
											BrandfallReset(cMyAdr)	;//SH231116 hinzu
											VoralarmReset(cMyAdr);//SH231116 hinzu
											RevisionReset(cMyAdr);//SH231116 hinzu
											TalReset(cMyAdr);//SH231116 hinzu

											strcpy(BMZ_Meld.szGruppe, "000000SNEU0");//SH231120
											BMZ_Meld.cModus    = SYSTEMSTOERUNG;
											//strcpy(BMZ_Meld.szText2,"Neustart BMZ");
											//if (BMZ_Buf[9] == 0x90 //immer setzen
												MeldungSuchen();
											//if (BMZ_Buf[9] == 0x??) MeldungReset(); gibts nicht: loeschen mit Org=0xFF=BMZrueckstellen
											break;
								//25 PC-Komm
								//26 RS485
								case 0x1a:                                                      // 26:RS485
											strcpy(BMZ_Meld.szGruppe, get_s_gruppe_stoerung_com(0));                     // Vorgabe "Leitungsbruch"
											BMZ_Meld.szGruppe[10] |= BMZ_Buf[7];                          // Kanal präzisieren
											BMZ_Meld.cModus    = SYSTEMSTOERUNG;
											if (BMZ_Buf[7] < 4)                                           // weitere Details ignoriert
											{
												if (BMZ_Buf[9] == 0x06) MeldungSuchen();
												if (BMZ_Buf[9] == 0xff) MeldungReset();
											}
											break;                                                          // 26:RS485 ENDE

								case 0xff:// 0xFF:BMZ rückstellen
											if ((BMZ_Buf[9] == 0x90) )//&&                                   // "Rückstellen"
													//(BMZ_Buf[6] == 0x00) && sh220823 raus                                  // Adressierung 0
													//(BMZ_Buf[7] == 0x00)) SH220823 raus
													//ZentralenReset(); Funktion in OS geändert - ersetzen durch:
											{
												AlarmReset(cMyAdr);
												StoerungReset(cMyAdr, bmzstoerReset);
												BrandfallReset(cMyAdr);	//SH260619 hinzu
												VoralarmReset(cMyAdr);	//SH260619 hinzu
												RevisionReset(cMyAdr);	//SH260619 hinzu
												TalReset(cMyAdr);     	//SH260619 hinzu
											}
											break;                                                          // FF:ENDE BMZ rückstellen/Melder einlesen
							}//Buf[8]                                                                 // Ende switch("Meldungsherkunft")
							break;                                                              // Ende Meldung 'C1'
		//Konfig
    case 0xc2:                                                          // Konfiguration?
    					break;//0xc2
    //Logo Zeile1 40Zeichen
    case 0xc3:                                                          // LOGO / Ruhetext von BMZ
							for (i=0; i<20; i++)
							{
								if ((BMZ_Buf[5+i] > 0x1f)                                       // darstellbares Zeichen
									&&(BMZ_Buf[1]   > i +6))                                      // Länge gg. 5Offset + CRC
									DispKundenText.line0[i] = BMZ_Buf[5+i];
								else
									DispKundenText.line0[i] = 0x20;                               // mit SPC auffüllen
							}
							DispKundenText.line0[i] = 0x00;
							break;//0xc3
    //Logo Zeile2 40 Zeichen
    case 0xc4:
							for (i=0; i<20; i++)
							{
								if ((BMZ_Buf[5+i] > 0x1f)                                       // darstellbares Zeichen
									&&(BMZ_Buf[1]   > i +6))                                      // Länge gg. 5Offset + CRC
									DispKundenText.line1[i] = BMZ_Buf[5+i];
								else
									DispKundenText.line1[i] = 0x20;                               // mit SPC auffüllen
							}
							DispKundenText.line1[i] = 0x00;
							break;//0xc4
		//Verzoegerung
    case 0xc5:                                                          // Verzögerung?
    					break;//0xc5
    //case 0xc7: Meldung senden neues FAT-Format

    default:	//0x91 = Poll
    					//0x11 = Pollantwort(von anderen = nie an mich)
    					//0x41 =
    					break;
  }//switch Buf[2] Kommando
  BmzF.RBF           = 0;  // ausgewertet - Puffer nach Auswertung freigeben
  Flag.SCbusy        = 0;  // BMZ_Meld.~ freigeben

  //CommTxChar(COM1, '\t');//fertig
}


void MeldungSuchen(void)      //hier P&P vorbereiten
{
	//CommTxString(COM1, "\t  cModus 0=");CommTxChar(COM1, BMZ_Meld.cModus);// wenn diese Ausgabe fehlt cModus==0 nach Format5_2()?!?!

	if(Systemmeldung()==0)        //Systemmeldung = ferster Text1
		Format5_2(&BMZ_Meld);				//norm.Meldung Gr/Mel->Text1
	else fb20(BMZ_Meld.szText1);

	if(BMZ_Meld.cModus != ALARM)  BMZ_Meld.szText1[9]='\0';

	switch(BMZ_Meld.cModus)
	{
		case STOERUNG			:
		case SYSTEMSTOERUNG : 	strcpy(&BMZ_Meld.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG)); break;//SH231113 "strcpy(&Arr[9]..." anstatt "strcat(Arr..."
		case ABSCHALTUNG		:
		case SYSTEMABSCHALTUNG: strcpy(&BMZ_Meld.szText1[9],get_s_abschaltung(LEN_12)); break;
		case REVISION				: 	strcpy(&BMZ_Meld.szText1[9],(char *)s_revision_12[currentLanguage]); break;
		case BFSTEUERUNG		: 	strcpy(&BMZ_Meld.szText1[9],get_s_bfsteuerung_12()); break;
	}

	//BMZ_Meld.cModus |= ADD;
	BMZ_Meld.cModus = BMZ_Meld.cModus + ADD;
	if(CheckLogicSpecial(BMZ_Meld))//SH261016
		MsgAdd(BMZ_Meld, sSrcBmz);
	//InitMsg(&BMZ_Meld);	//SH220307 raus nur BMZ2FAT()

}

void BMZgetText(void)
{
	//SH230816 Zähler i,j,k umbenannt, Text3 hinzu(Zeilenumbruch Zeile 2-3 hart
  unsigned char CntBuf,CntTxt,LastSPC;//ZählerBuf, Zähler szText, Merker Leerzeichen
  strcpy(BMZ_Meld.szText1, "                    ");
  strcpy(BMZ_Meld.szText2, "                    ");             // Initialisieren
  strcpy(BMZ_Meld.szText3, "                    "); //SH230816 Text3

  //CommTxString(COM1, "\tBMZgetText()");//

//          if ((BMZ_Buf[1] > 12) && cDipModus.bit.PuP)                 // übernehmbarer Text?
          if ((BMZ_Buf[1] > 12) && (PlugPlayActiv&0x01) )                   		// übernehmbarer Text? PlugPlayActiv = deviceConfig->cAppPlugPlay;Wert groesser 0: Plug and Play
          {
            //Texte in Zeile 1+2+3
          	//if((devTextFormat) &&  (BMZ_Buf[9] < 3))           					 // "2x20" und Alarm
          	/*SH261029 raus "Neuer Standard" Text nur in Zeile2-3
          	if( !sysconpro_config.TexteNurInZeile2() && (BMZ_Buf[9] < 3))//SH230816 Text Zeile1+2+3
            {
            	CntBuf=11; CntTxt=0; LastSPC=0;
              //Text1 restliche 11Zeichen
            	while (BMZ_Buf[CntBuf] == 0x20) CntBuf++;                           // führende Leerzeichen verwerfen
              while ((CntBuf < BMZ_Buf[1] -1) && (CntTxt < 11))
              {
              	BMZ_Meld.szText1[9+CntTxt] = BMZ_Buf[CntBuf];                     // Zeichen übernehmen
                if (BMZ_Buf[CntBuf] == 0x20) LastSPC = CntBuf;                          // mögl.Zeilenumbruch merken
                CntTxt++; CntBuf++;
              }
              BMZ_Meld.szText1[9+11] = 0x00;                            // terminieren
              if(CntTxt != 11)                                               // szFrei unvollständig gefüllt?
              	fb20(BMZ_Meld.szText1);
              else                                                      // szFrei vollständig gefüllt
              {
              	//zufällig Zeilenumbruchfaehig?
              	if (BMZ_Buf[CntBuf] != 0x20) // nicht zufällig umbruchfähig: letzte Zeichen wieder loeschen
                {
                  if(LastSPC)                                                // Umbruchmöglichkeit/<SPC> im Text?
                  {
                  	CntTxt--;                                                // Zeiger auf letztes Zeichen
                    while (BMZ_Meld.szText1[9+CntTxt] != 0x20)
                    {
                      BMZ_Meld.szText1[9+CntTxt] = 0x20;                     // löschen
                      CntTxt--;                                              // zurück bis Leerzeichen
                    }
                    CntBuf = LastSPC;                                              // Pos letzter <SPC> während szFrei
                  }
                }

                //Text2
                 CntTxt = 0;LastSPC=0;
                while (BMZ_Buf[CntBuf] == 0x20) CntBuf++;                         // führende Leerzeichen verwerfen
                while((CntBuf < BMZ_Buf[1] -1) && (CntTxt < 20))
                {
                	BMZ_Meld.szText2[CntTxt] = BMZ_Buf[CntBuf];
                	if (BMZ_Buf[CntBuf] == 0x20) LastSPC = CntBuf;
                	CntBuf++; CntTxt++;
                }

                //zufällig Zeilenumbruchfaehig?
                if (BMZ_Buf[CntBuf] != 0x20) // nicht zufällig umbruchfähig: letzte Zeichen wieder loeschen
                {
                  if(LastSPC)                                                // Umbruchmöglichkeit/<SPC> im Text?
                  {
                  	CntTxt--;                                                // Zeiger auf letztes Zeichen
                    while (BMZ_Meld.szText2[CntTxt] != 0x20)
                    {
                      BMZ_Meld.szText2[CntTxt] = 0x20;                     // löschen
                      CntTxt--;                                              // zurück bis Leerzeichen
                    }
                    CntBuf = LastSPC;                                              // Pos letzter <SPC> während szFrei
                  }
                }

                //Text3 SH230816 hinzu
                CntTxt = 0;LastSPC=0;
                while (BMZ_Buf[CntBuf] == 0x20) CntBuf++;                         // führende Leerzeichen verwerfen
                while((CntBuf < BMZ_Buf[1] -1) && (CntTxt < 20))
                {
                 	BMZ_Meld.szText3[CntTxt] = BMZ_Buf[CntBuf];
                 	CntBuf++; CntTxt++;
                }

              }
            }
            else
            	*/
            {// nur Text2+3
            	CntBuf = 11; CntTxt = 0;LastSPC=0;
              while (BMZ_Buf[CntBuf] == 0x20) CntBuf++;                           // führende Leerzeichen verwerfen
              while((CntBuf < BMZ_Buf[1] -1) && (CntTxt < 20))                    // noch "im Telegramm" und "im String"
              {
              	BMZ_Meld.szText2[CntTxt] = BMZ_Buf[CntBuf];
              	if (BMZ_Buf[CntBuf] == 0x20) LastSPC = CntBuf;
              	CntBuf++; CntTxt++;
              }
              //zufällig Zeilenumbruchfaehig?
              if (BMZ_Buf[CntBuf] != 0x20) // nicht zufällig umbruchfähig: letzte Zeichen wieder loeschen
              {
                if(LastSPC)                                                // Umbruchmöglichkeit/<SPC> im Text?
                {
                	CntTxt--;                                                // Zeiger auf letztes Zeichen
                  while (BMZ_Meld.szText2[CntTxt] != 0x20)
                  {
                    BMZ_Meld.szText2[CntTxt] = 0x20;                     // löschen
                    CntTxt--;                                              // zurück bis Leerzeichen
                  }
                  CntBuf = LastSPC;                                              // Pos letzter <SPC> während szFrei
                }
              }

              //Text3 SH230816 hinzu
              CntTxt = 0;LastSPC=0;
              while (BMZ_Buf[CntBuf] == 0x20) CntBuf++;                         // führende Leerzeichen verwerfen
              while((CntBuf < BMZ_Buf[1] -1) && (CntTxt < 20))
              {
               	BMZ_Meld.szText3[CntTxt] = BMZ_Buf[CntBuf];
               	if (BMZ_Buf[CntBuf] == 0x20) LastSPC = CntBuf;
               	CntBuf++; CntTxt++;
              }
            }
          	fb20(BMZ_Meld.szText2);
            fb20(BMZ_Meld.szText3);
          }
}


//Antwort---------------------------------------------------------------------------------------------------------------------------
void BMZresp(com_t com)                                         // respond to BMZ
{
  unsigned char i;
  //uint8_t NSC_Out[13], OutCnt=0;//SH220822 erst Sendarray zusammenstellen dann CS berechnen+anhaengen dann senden
  //Prämissen: eigene Adresse, korrektes Tel.laut Prüfsumme und Länge
  //COM_BMZ_alive();                              // SH231113 schon in BMZ2Low()
  uint8_t  BMZ_Chk=0;
  //CommTxString(COM1, "\t0123456789");//test Delay vor senden: 10Zeichen = 5,2ms
  delay_ms(10);//SH220913

/*
	//Neu erst zusammenstellen  Antwort auf C1 scheint nicht zu stimmen??
  switch(BMZ_Buf[2])                            // Kommando und Richtung
   {
   	// Softwareversion
     case 0x81:
    	 	 	 	 	 NSC_Out[OutCnt++]=(FindMyDeviceAddress() - 0x30);	//eigene Adr
        	 	 	 NSC_Out[OutCnt++]=0x0f;														//len
            	 NSC_Out[OutCnt++]=0x01;														//SW-Version TODO
            	 if(FBFAktiv)
            		 NSC_Out[OutCnt++]=0x3F;													//Kennung FAT mit FBF
            	 else
            		 NSC_Out[OutCnt++]=0x3D;													//Kennung FAT ohne FBF
            	 for (i=0; i<8; i++)
            	 {
            		 NSC_Out[OutCnt+=i]=0x00;													//Anpassung???
            	 }
            	 //OutCnt++;
     	 	 	 	 	 NSC_Out[OutCnt++]=0x20;														//<SPC>
     	 	 	 	 	 NSC_Out[OutCnt++]=(FBFAktiv | 0x30);								//RED-Kennung mit/ohne FBF
     	 	 	 	 	 NSC_Out[OutCnt++]=0xFF;
     	 	 	 	 	 NSC_Out[OutCnt++]=CalcCS(NSC_Out, OutCnt);  				//CS anhaengen
     	 	 	 	   for(i=0;i<OutCnt;i++)CommTxChar(com, NSC_Out[i]);	//senden
     	 	 	 	//CommTxString(COM1, "\tSend     :");	for(i=0;i<OutCnt;i++)CommTxChar(COM1, NSC_Out[i]);	//
     	 	 	 	 	 //entfällt ersatzlos mangels HW-Zugriff auf zwei Kanäle
     	 	 	 	 	 //BmzF.CH1    = 0; BmzF.CH2    = 0;               	// Beim Auszählen intakten Bus vermuten
     	 	 	 	 	 break;
 		// Status
     case 0x91:
 							LedVonBMZ(BMZ_Buf[3]);                           		// FBF-LEDs aus Statusanfrage merken

 							if (BmzF.SBF)                                      	// anstehende Sendedaten?
 							{
 								//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;        // eigene Adresse
 								NSC_Out[OutCnt++]=(FindMyDeviceAddress() - 0x30); // eigene Adresse
 								NSC_Out[OutCnt++]= 0x0c;                					// Länge
 								NSC_Out[OutCnt++]= 0x41;                        	// Kommando an BMZ
 								for (i=0; i < 8; i++)
 									NSC_Out[OutCnt+=i]=BMZ_SBF[i];
 							}
 							else// 'nur' Statusantwort
 							{
 								//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;        // eigene Adresse
 								NSC_Out[OutCnt++]= (FindMyDeviceAddress() - 0x30);// eigene Adresse
 								NSC_Out[OutCnt++]= 0x07;                          // Länge
 								NSC_Out[OutCnt++]= 0x11;                          // Softwareversion an BMZ
 								NSC_Out[OutCnt++]= BMZ_LId;                      	// letzte ID
 								//printDbgLevelInt(DebugBmzIfInfo, "Send1 FBF_State //SH",FBF_State,3);//debug SH190226
 								NSC_Out[OutCnt++]= BMZ_State;	                  	// Status
 								NSC_Out[OutCnt++]= FBF_State; 	                 	//
 								NSC_Out[OutCnt++]=CalcCS(NSC_Out, OutCnt);  			//CS anhaengen
 								BMZ_State &= 0x7f;
 							}
							for(i=0;i<OutCnt;i++)CommTxChar(com, NSC_Out[i]);	//senden
				//CommTxString(COM1, "\tSend     :");	for(i=0;i<OutCnt;i++)CommTxChar(COM1, NSC_Out[i]);	//

 							FBF_State &= ~0x01;   																							//BMZ rückstellen entrasten
 							BMZ_State &= ~0x40;                                                 // Summer off wieder entrasten
 							FBF_State &= ~0x80; 																								//SH190226 Sounder umschalten übertragen -> entrasten für nächsen Alarm
 							break;


 		//Meldung -> Statusantwort da direkt
     case 0xc1:
     //Scheint nicht zu passen?!?!
     	 	 	 	 //01 0C 41 1F 32 01 00 02 06 7F 01 28  Antw:01 07 11 32 00 00 4B
     	 	 	 	 //01 0C 41 1F 33 01 00 02 06 06 01 30  Antw:01 07 11 33 00 00 4C
     	 	 	 	 //01 0C 41 1F 34 01 00 02 06 7F 01 2A  Antw:01 07 11 34 00 00 4D
     	 	 	 	 //01 0C 41 1F 35 01 00 02 06 06 01 32  Antw:01 07 11 35 00 00 4E
 							//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;
    	 	 	 	 	NSC_Out[OutCnt++]= (FindMyDeviceAddress() - 0x30);	// eigene Adresse
    	 	 	 	 	NSC_Out[OutCnt++]= 0x07;                        	 	// Länge
    	 	 	 	 	NSC_Out[OutCnt++]= 0x11;                        	 	// Softwareversion an BMZ
    	 	 	 	 	NSC_Out[OutCnt++]= BMZ_Buf[4];            	   			// aktuelle ID
    	 	 	 	 	NSC_Out[OutCnt++]= BMZ_State;             	   			// Status
 							//printDbgLevelInt(DebugBmzIfInfo"Send2 FBF_State //SH",FBF_State,2);//debug SH190226
    	 	 	 	 	NSC_Out[OutCnt++]= FBF_State;
    	 	 	 	 	NSC_Out[OutCnt++]=CalcCS(NSC_Out, OutCnt);  				//CS anhaengen
    	 	 	 	 	for(i=0;i<OutCnt;i++)CommTxChar(com, NSC_Out[i]);		//senden
    	 	 	 	CommTxString(COM1, "\tSend     :");	for(i=0;i<OutCnt;i++)CommTxChar(COM1, NSC_Out[i]);	//
 							//COM_BMZ_Wait(1);  SH220404 raus
 							//Ergänzung da kein BMZ_Reset-lösen aus OS
 							BMZ_State &= 0x1e;
 							FBF_State &= ~0x01;   																						//BMZ rückstellen entrasten
 							BMZ_State &= ~0x40;																								//Summer off an BMZ wieder entrasten
 							FBF_State &= ~0x80; 																							//SH190226 Sounder umschalten übertragen -> entrasten für nächsen Alarm
 							//no break

     case 0xc0:                                                          				// Uhrzeit (eigentlich nie direkt)
   	case 0xc2:                                                          				// Konfiguration
   	case 0xc3:                                                          				// LOGO Zeile 1
   	case 0xc4:                                                          				// LOGO Zeile 2
     case 0xc5:                                                          				// Verzögerung
 							BmzF.RBF      = 1;                                                // ReceiveBuffer "Full" -> HighLevel auswerten
 							//nix senden
 							break;

     default:	//unbekanntes Datagramm - nicht beantwortet = nicht auswerten
 							BmzF.RBF      = 0;
 							//nix senden
 							break;
   }

*/

  //CommTxString(COM1, "\tAntw:");CommTxChar(COM1, BMZ_Buf[2]);		//
  //alt CS berechnen waehrend senden
  switch(BMZ_Buf[2])  // Kommando und Richtung
  {
  	// Softwareversion / Tableaus einlesen
    case 0x81:
    					//CommTxString(COM1, "\tAntw Tableaus einlesen");// wird an alle Adressen durchgepollt bei "Tableaus einlesen: <Adr> 04 81 <CS>
    					//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;        // eigene Adresse
							CommTxChar(com, (FindMyDeviceAddress() - 0x30));      BMZ_Chk  = (FindMyDeviceAddress() - 0x30);          // eigene Adresse
							CommTxChar(com, 0x0f);            BMZ_Chk += 0x0f;                // Länge
							CommTxChar(com, 0x01);            BMZ_Chk += 0x01;                // Kommando=Softwareversion an BMZ

							//if(RH_Geraet == '2')                                            // FAT mit FBF?
							if(FBFAktiv)
							{ CommTxChar(com, 0x3f);          BMZ_Chk += 0x3f; }              // Kennung FATmFBF
							else
							{ CommTxChar(com, 0x3d);          BMZ_Chk += 0x3d; }              // Kennung FAT ohne FBF

							//Softwareversion
							for(i=0;i<5;i++)//SH241023 reale Softwareversion
							{
								CommTxChar(com,szAnpassung[15+i]); BMZ_Chk += szAnpassung[15+i]; //...04c00
							}
							CommTxChar(com,0x00);//Byte uebrig Softwareversion(gesamt bisher 8 - Softwarebeschreibung: 10)
							CommTxChar(com,0x00);//Byte uebrig Softwareversion(gesamt bisher 8 - Softwarebeschreibung: 10)
							CommTxChar(com,0x00);//Byte uebrig Softwareversion(gesamt bisher 8 - Softwarebeschreibung: 10)

							CommTxChar(com, 0x20);            	BMZ_Chk += 0x20;                // <SPC>
							//CommTxChar(com, RH_Geraet);       BMZ_Chk += RH_Geraet;         	// RED-Kennung mit/ohne FBF
							CommTxChar(com, (FBFAktiv | 0x30)); BMZ_Chk += (FBFAktiv | 0x30);   // RED-Kennung mit/ohne FBF

							//Checksumme
							CommTxChar(com, BMZ_Chk & 0xff);
							//entfällt ersatzlos mangels HW-Zugriff auf zwei Kanäle
							//BmzF.CH1    = 0; BmzF.CH2    = 0;                               	// Beim Auszählen intakten Bus vermuten
						break;
		// Status / Poll
    case 0x91:
    					//CommTxString(COM1, "\tPollAntw91:");CommTxChar(COM1, BMZ_Buf[3]);		//
    					LedVonBMZ(BMZ_Buf[3]);                                           		// FBF-LEDs aus Statusanfrage auswerten/uebernehmen
							if (BmzF.SBF)                                                     	// anstehende Sendedaten?
							{
								//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;        // eigene Adresse
								CommTxChar(com, (FindMyDeviceAddress() - 0x30));      BMZ_Chk  = (FindMyDeviceAddress() - 0x30);          // eigene Adresse
								CommTxChar(com, 0x0c);            BMZ_Chk += 0x0c;                // Länge
								CommTxChar(com, 0x41);            BMZ_Chk += 0x41;                // Kommando an BMZ
								for (i=0; i < 8; i++)
								{
									CommTxChar(com, BMZ_SBF[i]);
									BMZ_Chk      += BMZ_SBF[i];
								}
								CommTxChar(com, BMZ_Chk & 0xff);  BmzF.SBF = 0;                   // Prüfsumme,Puffer freigeben
							}
							else// 'nur' Statusantwort / Pollantwort/ACK
							{
								//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;        // eigene Adresse
								CommTxChar(com, (FindMyDeviceAddress() - 0x30));             		  // eigene Adresse
																									BMZ_Chk  = (FindMyDeviceAddress() - 0x30);
								CommTxChar(com, 0x07);            BMZ_Chk += 0x07;                // Länge
								CommTxChar(com, 0x11);            BMZ_Chk += 0x11;                // Softwareversion an BMZ
								CommTxChar(com, BMZ_LId);         BMZ_Chk += BMZ_LId;             // letzte ID
								//printDbgLevelInt(DebugBmzIfInfo, "Send1 FBF_State //SH",FBF_State,3);//debug SH190226
								CommTxChar(com, BMZ_State);       BMZ_Chk += BMZ_State;           // Status
								CommTxChar(com, FBF_State);       BMZ_Chk += FBF_State;           //
								CommTxChar(com, BMZ_Chk & 0xff);  BMZ_State &= 0x7f;
							}
							FBF_State &= ~0x01;   																							//BMZ rückstellen entrasten
							BMZ_State &= ~0xC0;//                                               // Summer off wieder entrasten und Neustart SH231114
							FBF_State &= ~0x80; 																								//SH190226 Sounder umschalten übertragen -> entrasten für nächsen Alarm
							break;
		//Meldung -> Statusantwort da direkt
    case 0xc1:
    					//CommTxString(COM1, "\t##MeldungC1");CommTxChar(COM1, BMZ_Buf[5]);CommTxChar(COM1, BMZ_Buf[6]);CommTxChar(COM1, BMZ_Buf[7]);//
							//01 07 11 09 00 00 22
    					//01 07 11 17 00 00 30
    					//01 07 11 16 00 00 2F
    					//CommTxChar(com, cREDBusAdr);      BMZ_Chk  = cREDBusAdr;       	 // eigene Adresse
							CommTxChar(com, (FindMyDeviceAddress() - 0x30));//[0 Ad]
							BMZ_Chk  = (FindMyDeviceAddress() - 0x30);          								// eigene Adresse
							CommTxChar(com, 0x07);            BMZ_Chk += 0x07; //[1 len]            	   // Länge
							CommTxChar(com, 0x11);            BMZ_Chk += 0x11;  //[2 CMD]             	 // Softwareversion an BMZ
							CommTxChar(com, BMZ_Buf[4]);      BMZ_Chk += BMZ_Buf[4]; //[3 ID]      	   // aktuelle ID
							CommTxChar(com, BMZ_State);       BMZ_Chk += BMZ_State;  //[4 FAT]      	   // Status
							//printDbgLevelInt(DebugBmzIfInfo, "Send2 FBF_State //SH",FBF_State,2);//debug SH190226
							CommTxChar(com, FBF_State);       BMZ_Chk += FBF_State;//[5 FBF]
							CommTxChar(com, BMZ_Chk & 0xff);//[6 CS]
							//COM_BMZ_Wait(1);  SH220404 raus
							//Ergänzung da kein BMZ_Reset-lösen aus OS
							BMZ_State &= 0x1e;
							FBF_State &= ~0x01;   																						//BMZ rückstellen entrasten
							BMZ_State &= ~0x40;																								//Summer off an BMZ wieder entrasten
							//BMZ_State &= ~0xC0;																							//Summer off an BMZ wieder entrasten und Neustart SH231114
							FBF_State &= ~0x80; 																							//SH190226 Sounder umschalten übertragen -> entrasten für nächsen Alarm
							//CommTxString(COM1, "\t Taste gesendet");//
							BmzF.RBF      = 1;                                                // ReceiveBuffer "Full" -> HighLevel auswerten
							break;

    case 0xc0:                                                          				// Uhrzeit (eigentlich nie direkt)
  	case 0xc2:                                                          				// Konfiguration
  	case 0xc3:                                                          				// LOGO Zeile 1
  	case 0xc4:                                                          				// LOGO Zeile 2
    case 0xc5:                                                          				// Verzögerung
    	//CommTxString(COM1, "\tVerzoegerung? nix antw");//
							BmzF.RBF      = 1;                                                // ReceiveBuffer "Full" -> HighLevel auswerten
							break;

    default:	//unbekanntes Datagramm - nicht beantwortet = nicht auswerten
    	//CommTxString(COM1, "\tUnklar! nix antw");//
							BmzF.RBF      = 0;
							break;
  }
//
}

void BMZrequ(com_t com)                                         // Anfrage anBMZ
{
	unsigned  int  BMZ_Chk;                       												// Prüfsumme
	//unsigned char i=0;

	//COM_BMZ_alive(); 																								 // SH231113 schon in BMZ2Low()
	//CommTxString(COM1, "Antwort2");/
//  CommTxChar(com, cREDBusAdr);
  CommTxChar(com, (FindMyDeviceAddress() - 0x30));
  CommTxChar(com, 0x04);
  CommTxChar(com, 0x33);

  BMZ_Chk = (FindMyDeviceAddress() - 0x30) + 0x37 ; // eigene Adresse + Länge 4 + Kommando 0x33
  CommTxChar(com, BMZ_Chk & 0xff);//nur 1Byte
  BmzF.SRQ                    = 0;
}


/*
void Process_M_State_Up(unsigned char cFBF)//alle LED von BMZ->Arr //in Abh if(FBFStatus)... nur in redbus.c gesetzt wenn ein FAT Init anfordert?!
{ 	
	
	if(cFBF & 0x04)		
		FBFLed2Arr(LED_Akustik, tLED_OFF);
	if(cFBF & 0x01)
		FBFLed2Arr( LED_UE_Ab, tLED_OFF);
	if(cFBF & 0x10)
		FBFLed2Arr( LED_Brandfall, tLED_OFF);
	if(cFBF & 0x08)
		FBFLed2Arr( LED_UE_Ausg, tLED_ON);
	if(cFBF & 0x02)
		FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
	if(cFBF & 0x20)
		FBFLed2Arr(LED_LoeschAnlage, tLED_ON);
}
*/
//--------------------------------------------------- Neu 22.07.2009 Chk
void LedVonBMZ(uint8_t FBFNewState)//LED von BMZ->Arr
{ 	
	static uint8_t FBFOldState;
	uint8_t changes=0;//Aenderungen

	//CommTxString(COM1, "\tLedVonBMZ:");CommTxChar(COM1, FBFOldState);CommTxChar(COM1, FBFNewState);//
	if(FBFNewState != FBFOldState)
	{
			changes=FBFNewState^FBFOldState;
			//CommTxString(COM1, "\tneue LedVonBMZ:");CommTxChar(COM1, FBFOldState);CommTxChar(COM1, FBFNewState);//
			//Bit0 "Ue Abgeschaltet"
			if( 0x01 & changes)
			{
				if(0x01 & FBFNewState )
				{
					FBFLed2Arr(LED_UE_Ab, tLED_ON);
					FBFOldState |= 0x01;
				}		
				else
				{
					FBFLed2Arr(LED_UE_Ab, tLED_OFF);
					FBFOldState &= ~0x01;
				}				
			}
			//Bit1 "Alarm" = BMZrueckst an FBF fuer 15min
			if( 0x02 & changes)
			{
				//CommTxString(COM1, " BMZr");//
				if(0x02 & FBFNewState )
				{
					//CommTxString(COM1, " ein");//
					FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
					// MS220929: FBF hat keine Alarm-LED, aber das #define ist die Akustik-LED am FBF
					//if (myDevice == devFBF_C) SH230824 raus bei jedem Geraet in Arr
						FBFLed2Arr(LED_Alarm, tLED_ON);//SH220923 NSC Mail Herr Ryschka: nicht nach Liste
					FBFOldState |= 0x02;
				}		
				else
				{
					//CommTxString(COM1, " aus");//
					FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
					// MS220929: FBF hat keine Alarm-LED, aber das #define ist die Akustik-LED am FBF
					//if (myDevice == devFBF_C) SH230824 raus bei jedem Geraet in Arr
						FBFLed2Arr(LED_Alarm, tLED_OFF);//SH220923 NSC Mail Herr Ryschka: nicht nach Liste
					//FBFLed2Arr(true, LED_BMZ_Rueck, tLED_OFF_NO_TIMER);
					FBFOldState &= ~0x02;
				}
			}
		//Bit2 "Akust. AB"
			if( 0x04 & changes)
			{
				//CommTxString(COM1, " AkAb");//
				if(0x04 & FBFNewState )
				{
					//CommTxString(COM1, " ein");//
					FBFLed2Arr(LED_Akustik, tLED_ON);
					FBFOldState |= 0x04;
				}
				else
				{
					//CommTxString(COM1, " aus");//
					FBFLed2Arr(LED_Akustik, tLED_OFF);
					FBFOldState &= ~0x04;
				}
			}

			//Bit3 "ÜE Ausgelöst" bzw. FBF-C "Alarmierung ein"
			if( 0x08 & changes)
			{
				//CommTxString(COM1, " UEausg/Alarmierrung");//
				if(0x08 & FBFNewState )
				{
					//CommTxString(COM1, " ein");//
					if(myDevice==devFBF_C)
						FBFLed2Arr( LED_Alarmierung, tLED_ON);//SH220726
					else
						FBFLed2Arr( LED_UE_Ausg, tLED_ON);
					FBFOldState |= 0x08;
				}		
				else
				{
					//CommTxString(COM1, " aus");//
					if(myDevice==devFBF_C)
						FBFLed2Arr( LED_Alarmierung, tLED_OFF);//SH220726
					else
						FBFLed2Arr( LED_UE_Ausg, tLED_OFF);
					FBFOldState &= ~0x08;
				}			
			}
			//Bit4 "BFST AB" bzw. FBF-C: "BSE angest." => beides!!
			if( 0x10 & changes)
			{
				//CommTxString(COM1, " BFS/BSE");//
				if(0x10 & FBFNewState )
				{
					//CommTxString(COM1, " ein");//
					FBFLed2Arr(LED_Brandfall, tLED_ON); //Nicht Eigensteuerung nach "SET_BRANDFALL"! Nur wenn BMZ Zustand sendet!SH220912
					FBFOldState |= 0x10;
				}		
				else
				{
					//CommTxString(COM1, " aus");//
					FBFLed2Arr( LED_Brandfall, tLED_OFF);//Nicht Eigensteuerung nach "SET_BRANDFALL"! Nur wenn BMZ Zustand sendet!SH220912
					FBFOldState &= ~0x10;
				}
			}
			//Bit5 "Lösch. Ausgel."
			if( 0x20 & changes)
			{
				if(0x20 & FBFNewState )
				{
					FBFLed2Arr( LED_LoeschAnlage, tLED_ON);
					FBFOldState |= 0x20;
				}		
				else
				{
					FBFLed2Arr( LED_LoeschAnlage, tLED_OFF);
					FBFOldState &= ~0x20;
				}
			}
			//Bit6: TK BMZ auf
			if( 0x40 & changes) FBFOldState=FBFNewState;
			//Bit7: Kommando ACK
			if( 0x80 & changes) FBFOldState=FBFNewState;
	}
}
//--------------------------------------------------- Neu 22.07.2009 Chk zu BMZ Senden
/*SH230807 nicht Process=false sonst kein RedBus mehr
void FbfTaste2Bmz(void)//Tasten zu BMZ( Bits in BMZ_State setzen
{
	//SH18010 Änderung FBF-B"Sirenen" soll nicht abschalten sondern nur inakiv bis naechste Auslösung	
	int i;	
	for(i=0;i<6;i++)
	{
		if(ArrFBFData[i].FBFOutProcess)
		{
			switch(ArrFBFData[i].FBFOutElement)
			{
			case Taste_BMZ_Rueck:				// T_SYSTEM
													if (ArrFBFData[i].FBFOutState == T_DOWN)				// TR_RESET
														FBF_State |= 0x01;
													ArrFBFData[i].FBFOutProcess = false;
													//CommTxString(COM1, "\tBR");//
													break;
			case Taste_Summer_Ab:		//SIT
													if (ArrFBFData[i].FBFOutState == T_DOWN)					// TR_ON
														BMZ_State |= 0x40;		// Summer Ab NSC
													ArrFBFData[i].FBFOutProcess = false;
													//CommTxString(COM1, "\tSA");//
													break;

			case Taste_Alarmierung_Ab:			// Sirene Austria
													if (ArrFBFData[i].FBFOutState == T_DOWN)				// TR_OFF
													{
														FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
													}
													//--> wieder FBF_State&=0x20 entrastet wenn Status übertragen
													if(ArrFBFData[i].FBFOutState == T_UP)
													{
														FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
														//printDbgLevel(DebugBmzIfInfo, "Sirenen (on/)off //SH",0);//debug SH190226
													}
													ArrFBFData[i].FBFOutProcess = false;
													//CommTxString(COM1, "\tAA");//
													break;

			//Auch FBF Deutschland
			case Taste_UE_Ab:
												if(ArrFBFData[i].FBFOutState == T_DOWN)
													FBF_State |= 0x04;
												if(ArrFBFData[i].FBFOutState == T_UP)
													FBF_State &= ~0x04;
												ArrFBFData[i].FBFOutProcess = false;
												break;
			case Taste_Akustik:
												if(myDevice==devFBF_C)//Austria nur Summer ab
												{
													if (ArrFBFData[i].FBFOutState == T_DOWN)					// TR_ON
															BMZ_State |= 0x40;		// Summer Ab NSC
												}
												else//Deutschland Akustik(Hupen) aus
												{

													if(ArrFBFData[i].FBFOutState == T_DOWN)
													{
														FBF_State |= 0x02;
														//printDbgLevel(DebugBmzIfInfo, "Set 0x02 //SH",0);//debug
													}
													//Akustik einschalten
													if(ArrFBFData[i].FBFOutState == T_UP)
													{
														FBF_State &= ~0x02;
														//printDbgLevel(DebugBmzIfInfo, "Reset 0x02 //SH",0);//debug
													}
												}
												ArrFBFData[i].FBFOutProcess = false;
												break;
			case Taste_Brandfall:
												if(ArrFBFData[i].FBFOutState == T_DOWN)
													FBF_State |= 0x10;
												else
													FBF_State &= ~0x10;
												ArrFBFData[i].FBFOutProcess = false;
												break;
			case Taste_UE_Pruefen:
												if(ArrFBFData[i].FBFOutState == T_DOWN)
												{
													FBF_State |= 0x08;
													/*if(!(FBF_State & 0x04))
													{
													 	//FBF_State |= 0x08;
														//m_Timer_UEPR = SetTimer(5000, TimerUEPR);
														switch(UEP)
														{
															case false	:
																	FBF_State |= 0x08;
																	UEP = true;
															break;
															case true	:
																	FBF_State &= ~0x08;
																	UEP = false;
															break;
														}
													}
													*//*
												}
												else
													FBF_State &= ~0x08;
												ArrFBFData[i].FBFOutProcess = false;
												break;



			default:
										//CommTxString(COM1,"\tunklare FBF-Taste:");//
										//CommTxChar(COM1,ArrFBFData[i].FBFOutElement);	//
										//CommTxChar(COM1,ArrFBFData[i].FBFOutState);//oder TR_ON //
										ArrFBFData[i].FBFOutProcess = false;
										break;
			}//switch
		}//if Process
	}//for
	//printDbgLevelInt(DebugBmzIfInfo, "toSend FBF_State //SH",FBF_State,2);//debug SH190226
}
*/
void FbfTaste2Bmz(void)//Tastendruck in Array gefunden -> BMZ SH230807 neu dass auch RedBus
{
	uint8_t OutElement;
	uint8_t OutState;
	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		switch (OutElement)
		{
		case Taste_Akustik:			// T_SOUNDER
												if(myDevice==devFBF_C)//Austria nur Summer ab
												{
													if (OutState == T_DOWN)							 	// TR_ON
														BMZ_State |= 0x40;		// Summer Ab NSC
												}
												else//Deutschland Akustik(Hupen) aus
												{
													if (OutState == T_DOWN){
/*#ifdef deviceBWA SH260612 funktioniert aber nur an BWBT - "normales" SM4RM bräuchte auch #define sonst hier dann umschalten
													FBF_State |= 0x80;//SH260609 bei Brandwarn: kurz "Alarmierung ab"wie Austria senden = Akustik wird stumm geschaltet
													ReStartTimer(m_TimerBF_LedAkustikAb); //-> onTimerBF_LedAkustikAb() LED in Taste bei Brandwarn nach 2sec aus
													//CommTxString(COM1, "\t\t Start Timer");//
#else*/
													FBF_State |= 0x02;//normal BMA: Akustik ab schalten
//#endif
													}
													//Akustik einschalten
													if (OutState == T_UP)
														FBF_State &= ~0x02;
												}
												break;
		case Taste_Summer_Ab:		//SIT
												if (OutState == T_DOWN)
												{
													if (sysconpro_config.SummerAbZurBMZSenden() || myDevice  == devFBF_C)
														BMZ_State |= 0x40;		// Summer Ab NSC
													summer_pressed(); //SH250821 lokal
												}
												break;
		case Taste_Alarmierung_Ab:			// Sirene Austria oder Brandwarn: Akustik stumm
												//auch bei Brandwarn: Akustik stumm: taste nach 2sec loesen (ich=UGIS-RM: bin ich in D oer A??
												if (OutState == T_DOWN){
													FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
												}
												if (OutState == T_UP)
													FBF_State |= 0x80;//SH190226 immer 0x80 senden = Zusatand umschalten
												break;
		case Taste_BMZ_Rueck:							// T_SYSTEM
												if (OutState == T_DOWN)
													FBF_State |= 0x01;
												break;
		//FBF Deutschland
		case Taste_UE_Ab:
												if (OutState == T_DOWN)
													FBF_State |= 0x04;
												if (OutState == T_UP)
													FBF_State &= ~0x04;
												break;
		case Taste_Brandfall:
												if (OutState == T_DOWN)
													FBF_State |= 0x10;
												else
													FBF_State &= ~0x10;
												break;
		case Taste_UE_Pruefen:
												if (OutState == T_DOWN)
													FBF_State |= 0x08;
												else
													FBF_State &= ~0x08;
												break;
		default:
												//CommTxString(COM1,"\tunklare FBF-Taste:");//
												//CommTxChar(COM1,ArrFBFData[i].FBFOutElement);	//
												//CommTxChar(COM1,ArrFBFData[i].FBFOutState);//oder TR_ON //
												break;
		}//switch
	}//if
}

//----------------------------------------------------------------------------------------
/*
void TimerUEPR(void)
{
	if(m_Timer_UEPR)
		KillTimer(&m_Timer_UEPR);
	FBF_State &= ~0x08;
}
*/
//----------------------------------------------------------------------------------------
char Systemmeldung(void)
{            
   unsigned char bReturn = 0, i=0;
 //Stoerungen
   if(strcmp(BMZ_Meld.szGruppe,(char *)s_gruppe_sammelstoerung) == 0)
   {
      strcpy(BMZ_Meld.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,(char *)s_sammelstoerung[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_netz) == 0)
   {
      strcpy(BMZ_Meld.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2, (char *)s_netz[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe,s_gruppe_stoerung_spannungsversorgung) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2, (char *)s_spannungsversorgung[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe,get_s_gruppe_stoerung_com(0)) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2, (char *)s_schnittstelle[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe,get_s_gruppe_stoerung_com(1)) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,"Redundanzkanal 1    ");
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe,get_s_gruppe_stoerung_com(2)) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,"Redundanzkanal 2    ");
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe, (char *)s_gruppe_stoerung_erde) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,get_s_erdschluss());
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                    
   if(strcmp(BMZ_Meld.szGruppe,(char *)s_gruppe_stoerung_batterie) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2, (char *)s_batterie[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strcmp(BMZ_Meld.szGruppe,get_s_gruppe_stoerung_uee(0)) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2, get_s_uebertragungseinheit(-1));
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                                              
   if(strncmp(BMZ_Meld.szGruppe,"000000SLOU",10) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,"Loop   Unterbrechung");
      BMZ_Meld.szText2[5] = BMZ_Meld.szGruppe[10];
      bReturn = 1;
   }
   if(strncmp(BMZ_Meld.szGruppe,"000000SLOK",10) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,"Loop   Kurzschluß   ");
      BMZ_Meld.szText2[5] = BMZ_Meld.szGruppe[10];
      bReturn = 1;
   }
   if(strncmp(BMZ_Meld.szGruppe,"000000SLOO",10) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
      strcpy(BMZ_Meld.szText2,"Loop                ");
      BMZ_Meld.szText2[5] = BMZ_Meld.szGruppe[10];
      bReturn = 1;
   }
   if(strcmp(BMZ_Meld.szGruppe,"000000SNEU0") == 0)//SH231120
   {
  	 strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
  	 strcpy(BMZ_Meld.szText2,"Neustart BMZ");
  	 bReturn = 1;
   }

   if(strcmp(BMZ_Meld.szGruppe,"000000SLOOP") == 0)//SH241023
   {
  	 strcpy(BMZ_Meld.szText1,"         STöRUNG    ");
  	 strcpy(BMZ_Meld.szText2,"Loop");
  	 bReturn = 1;
   }
   if(strcmp(BMZ_Meld.szGruppe,"000000SEXTN") == 0)//SH241023
   {
  	 strcpy(BMZ_Meld.szText1,"         STöRUNG    ");
  	 strcpy(BMZ_Meld.szText2,"Löschanlage");
  	 bReturn = 1;
   }
   //Ausgaenge/Steuerlinien/Relais SH241023
 	if(BMZ_Meld.szGruppe[1]=='S')
 	{
   	strcpy(BMZ_Meld.szText3,"Ausgang ");
   	while( (BMZ_Meld.szGruppe[6+i]=='0') && (i<5))i++;//fuehrende Nullen raus
   	strcat(BMZ_Meld.szText3, &BMZ_Meld.szGruppe[6+i]);//5stellig
   	bReturn=1;//dass kein Format5_2()
 	}
  if(BMZ_Meld.szGruppe[1]=='R')
 	{
   	strcpy(BMZ_Meld.szText3,"Relais ");
   	while( (BMZ_Meld.szGruppe[6+i]=='0') && (i<5))i++;//fuehrende Nullen raus
   	strcat(BMZ_Meld.szText3, &BMZ_Meld.szGruppe[6+i]);//5stellig
   	bReturn=1;//dass kein Format5_2()
 	}
  if(BMZ_Meld.szGruppe[1]=='L')
 	{
   	strcpy(BMZ_Meld.szText3,"Steuerlinie ");
   	while( (BMZ_Meld.szGruppe[6+i]=='0') && (i<5))i++;//fuehrende Nullen raus
   	strcat(BMZ_Meld.szText3, &BMZ_Meld.szGruppe[6+i]);//5stellig
   	bReturn=1;//dass kein Format5_2()
 	}

  //Abschaltungen
   if(strcmp(BMZ_Meld.szGruppe, (char *)s_gruppe_abschaltung_akustik) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_abschaltung(LEN_21));
      strcpy(BMZ_Meld.szText2, (char *)s_akustik[currentLanguage]);
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }                 
   if(strcmp(BMZ_Meld.szGruppe, get_s_gruppe_abschaltung_uee(0)) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_abschaltung(LEN_21));
      strcpy(BMZ_Meld.szText2,get_s_uebertragungseinheit(-1));
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }       
   if(strcmp(BMZ_Meld.szGruppe, (char *)s_gruppe_abschaltung_brandfallsteuerung) == 0)
   {
      strcpy(BMZ_Meld.szText1,get_s_abschaltung(LEN_21));
      strcpy(BMZ_Meld.szText2,get_s_brandfallsteuerung());
      fb20(BMZ_Meld.szText2);
      bReturn = 1;
   }       
/***********************************************************************/
 //Redundanzmeldungen?!
  if(strcmp(BMZ_Meld.szGruppe,"000000RDDEV") == 0)
  {
    strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    // Text2 immer "Plug&Play" wg. Gerätenummer
    if(!(strcmp(BMZ_Meld.szText2, "                    ")))
    {
      strcpy(BMZ_Meld.szText2, "Ausfall RED-Gerät");
      strcat(BMZ_Meld.szText2, BMZ_Meld.szMelder); 
    }
    bReturn = 1;
  }       
  if(strcmp(BMZ_Meld.szGruppe,"000000RDBMZ") == 0)
  {
    strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    // Text2 immer "Plug&Play" wg. Gerätenummer
    if(!(strcmp(BMZ_Meld.szText2, "                    ")))
    {
      strcpy(BMZ_Meld.szText2, "Leitungsbruch an ");
      strcat(BMZ_Meld.szText2, BMZ_Meld.szMelder); 
    }
    bReturn = 1;
  }       
  if(strcmp(BMZ_Meld.szGruppe,"000000RDSYN") == 0)
  {
    strcpy(BMZ_Meld.szText1  ,"           Verlust  ");
    strcpy(BMZ_Meld.szText2  ,"Daten-/Synchronität-");
    bReturn = 1;
  }
/***********************************************************************/
 //FKS-Meldungen
  if(strcmp(BMZ_Meld.szGruppe,"000000SSFKS") == 0)
  {
    strcpy(BMZ_Meld.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(BMZ_Meld.szText2 ,"FKS-Kommunikation   ");
    bReturn = 1;
  }
  if(strcmp(BMZ_Meld.szGruppe,"000000LKFKS") == 0)
  {
    strcpy(BMZ_Meld.szText1 ,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(BMZ_Meld.szText2 ,"FKS: Laufkarte fehlt");
    bReturn = 1;
  }
  if(strcmp(BMZ_Meld.szGruppe,"000000DRFKS") == 0)
  {
    strcpy(BMZ_Meld.szText1,get_s_stoerung(LEN_21, BMZSTOERUNG));
    strcpy(BMZ_Meld.szText2  ,"FKS: Drucker/Papier!");
    bReturn = 1;
  }


/*
  if((cDipModus.bit.bmz == 0) && (BMZ_Meld.cFuck > ABSCHALTUNG))
  {
    TextAusTelDin();
    bReturn = 1;
  }
*/
  return bReturn;
}


void MeldungReset(void)       //diese Msg loeschen
{
	BMZ_Meld.cModus |= DEL;
	MsgDelete(BMZ_Meld, sSrcBmz);
	//InitMsg(&BMZ_Meld);//SH220307 raus nur BMZ2FAT()
}
//-------------------------------------------------------
char FindMyDeviceAddress(void)
{
	if(deviceConfig->cBmzAdr == 0x00 || deviceConfig->cBmzAdr == 0xff)
			return (0x31);//Adr1=default
		else
			return(deviceConfig->cBmzAdr +0x30);
}

//Kommunikation BMZ überwachen; TimeOut
void COM_BMZ_alive(void)         //SH220404 bei jederm Datagramm an mich oder Broadcast
{
	//CommTxString(COM1, "\tRestart Tmr-BMZ");//
	CounterLtgBmz=0;
	if(Flag.SCBMZ)
	{
		LeitungsstoerungOff();
		//CommTxString(COM1, "\tLeitungsstoerung rueckgesetzt(Timer)");//
		Flag.SCBMZ      = 0;
	}
}
void OnTimerLtgBMZ(void)       // via SW-Timer 10sec
{
	//CommTxString(COM1, "\tTimer-BMZ:");CommTxChar(COM1, CounterLtgBmz);//
	if(CounterLtgBmz<10)CounterLtgBmz++;
	if( (Flag.SCBMZ==0) && (CounterLtgBmz>=3) )//3x10sec
	{
		LeitungsstoerungOn();//noch nicht erkant
		Flag.SCBMZ    = 1;        // Max.Telegrammabstand überschritten
		//CommTxString(COM1, "Leitungsstoerung erkannt(Timer)");//
	}
}


bool CheckLogicSpecial(MELDUNG_T NewMsg)//return: true=Meldung erstelen | false=Meldung ignorieren
{
	extern int MsgExists(struct MELDUNG MyMsg, unsigned char MsgMode);  // Pruefen ob Meldung schon existiert meldungen.c
	//SH261016 ehemals Checkbox in Syscon: Abschaltung steuert Stoerung und Alarme
	if(NewMsg.cModus == SET_ABSCHALTUNG)
	{
		if ( MsgExists(NewMsg,SET_ALARM))				// Vorhandene Alarme loeschen
		{
			DbgMeldung("DBG2020 ","Alarm loeschen weil Abschaltung");
			//DeleteAlarm(NewMsg,FirstMessage);
			MsgDelete(NewMsg, sSrcBmz);// Meldung wird gelöscht egal welcher cModus
			return true;//AL geloescht: nun Absch erstellen
		}
		if( MsgExists(NewMsg,SET_STOERUNG))		// Vorhandene Stoerungen loeschen
		{
			DbgMeldung("DBG2021  ","Stoerung loeschen weil Abschaltung");
			//DeleteStoerung(NewMsg,FirstMessage);
			MsgDelete(NewMsg, sSrcBmz);// Meldung wird gelöscht egal welcher cModus
			return true;//AL geloescht: nun Absch erstellen
		}
	}

	if((NewMsg.cModus == SET_ALARM) || (NewMsg.cModus == SET_VORALARM) || (NewMsg.cModus == SET_REVISION))//SH230203 Rev hinzu
	{
		if(MsgExists(NewMsg,SET_ABSCHALTUNG))
		{
			DbgMeldung("DBG2022  ","Kein Alarm weil Abschaltung");
			return false;
		}
	}

	if(NewMsg.cModus == SET_STOERUNG)
	{
		if(MsgExists(NewMsg,SET_ABSCHALTUNG) )
		{
			DbgMeldung("DBG2023  ","Keine Stoerung weil Abschaltung");
			return false;
		}
	}
	return true;
}


#endif//ifdef BMZ_
