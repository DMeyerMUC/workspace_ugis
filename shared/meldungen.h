/***********************************************************************/
/*                                                                     */
/*  FILE        :meldungen.h 	                                   		   */
/*  DATE        :Fri, Nov 25, 2002                                     */
/*  DESCRIPTION :Meldungsverarbeitung                                  */
/*  CPU TYPE    :H8/3048BF                                             */
/*  Created		:Ch.K.,B.F.                                           	 */
/*  Rev.        :1.0                                                   */		 
/*  Copyright 2002 SCHRANER GmbH                                       */
/*                                                                     */
/*  31.07.09 AktDebugMsg Meldungen können ueber Syscon gelesen werden  */
/*  DM091019 Voralarme zugefuegt																			 */
/*	DM100309 UGISBus Stoerung Stoerung im RED BUS beide Kanaele				 */
/*	DM101119  Platz sparen																						 */	
/*  DM150424 Zeiger auf aktuelle Meldung die web accessor sendet 			 */
/*	DM210630 Steuerung ESPA GSM Interface ueberarbeitet 							 */
/*  DM220114 MeldungsOffset generiert aus szTxtOffset  -> iMsgOffset   */
/*                                                                     */
/***********************************************************************/
#ifndef MELDUNGEN_H_
#define MELDUNGEN_H_
//------------------------- Compiler Konstanten



#include <stdbool.h>

#include "init.h"

#define LINE_LEN 20

typedef enum {sSrcSelf, sSrcBmz, sSrcUGISBus, sSrcDevice, sSrcNoOffset} TMsgSource;  // DM220113 Wer die Meldungsbearbeitung ausloest
			//  sSrcNoOffset==>  Wenn die Anpassung kein Offset unterstuetzt
			//  sSrcBmz 		==>  Meldung kommt von einer BMZ und wird mit Offset versehen und im UGISbus verteilt
			//	sSrcUGISBus	==>  Meldung kommt aus UGISBus
			//	sSrcDevice	==>  Meldung ist eine Meldung des Geraets, auch ueber UGISBus
			//  sSrcSelf    ==>  DM231019 Interne Meldungsverarbeitung wird nicht ueber den UGISBus weitergegeben

#define UPDATE_MSG           			0x80	// bit 8 ==> Update Kennzeichnung im RED Bus	

#define SET_KUNDENTEXT      			0x3E	// >
#define NOTHING             			0x3F	// ?
//ALARM und SET/CLEAR einzeln siehe controls.h
#define SET_VORALARM     		 			0x40	// @		
#define SET_ALARM        		 			0x41	// A  
#define SET_STOERUNG      				0x42	// B
#define SET_BFSTEUERUNG						0x43	// C
#define SET_ABSCHALTUNG   				0x44  // D     
#define SET_SYSTEMSTOERUNG      	0x45  // E
#define SET_SYSTEMABSCHALTUNG   	0x46	// F
#define SET_FATSTOERUNG      			0x47	// G	Device Stoerung
//#define SET_BRANDFALL    		 			0x48	// H SH230621 raus: BFSTEUERUNG
#define SET_REVISION							0x49	// I
#define SET_TECHALARM							0x4A	// J
#define SET_DEVSTOERUNG      			0x4B	// K   Device Stoerung nicht ueber REBBUS weiterleiten
#define SET_END										0x4B	//  groesste SET_-Meldung

#define SET_msgAll		      			0x50	// P   Alle anstehenden Meldungen nur als Vergleich

//#define SET_TO_RESET							0x20	// Addieren von 0x20 macht SET_XY -> RESET_XY SH250207 raus nicht mehr genutzt. Gefahr: ungueltiger cModus

#define RESET_VORALARM     		 		0x60	//
#define RESET_ALARM        		 		0x61	// a
#define RESET_STOERUNG      			0x62	// b
#define RESET_BFSTEUERUNG					0x63	// c
#define RESET_ABSCHALTUNG   			0x64  // d 
#define RESET_SYSTEMSTOERUNG      0x65  // e
#define RESET_SYSTEMABSCHALTUNG   0x66	// f
#define RESET_FATSTOERUNG      		0x67	// g	Device Stoerung
//#define RESET_BRANDFALL  		 			0x68	// h
#define RESET_REVISION						0x69	// i 
#define RESET_TECHALARM						0x6A	// j
#define RESET_DEVSTOERUNG      		0x6B	// k	Device Stoerung nicht ueber UGISBus weiterleiten

#define RESET_MSGALL							0x70	// p   // DM230731  Alle Meldungen aus dem Speicher entfernen

//einzeln auch siehe control.h
#define RESET_MSGAFTERSEND     		0x78	// x  Meldung nach dem senden (ESPA oder WEB Accessor) loeschen //SH250207 raus da nie genutzt

#define	ZENTRALENRESET						0x4D	// M
#define ALARMRESET      					0x4E	// N
#define	STOERUNGRESET							0x4F	// O
#define ABSCHALTUNGRESET					0x50	// P

/* in ugisbus.h:
//Status-Bits
#define bStatMaster 0x10 // Bit SM3 Module wird zum Master
#define bStatInit   0x40 // Bit Anforderung von FAT an SM3 Initialisierung
#define bStatBMZ    0x80 // Bit fuer Geraet hat FATSTOERUNG (z.B. ESPA, FBF, FT...)
#define bStatBMZErr 0x01 // Bit fuer Status Geraet hat BMZ-Schnittstellenstoerung
#define bStatAL			0x02 // Bit fuer Status Alarme vorhanden
#define bStatST			0x04 // Bit fuer Status Stoerungen vorhanden
#define bStatAB			0x08 // Bit fuer Status Abschaltungen vorhanden
#define bStatBF   	0x01 // Bit fuer Status Brandfallsteuerung
*/
//extern char BMZ_Stoerung;	// FAT Red Modul Anzeige Stoerung SM3 BMZ
extern char SuAb2BMZ;			// Summerab Taste an BMZ Melden

#define bMsg2Red 	 			0x01	//neue Msg muss gesendet werden UGISBus
#define bMsgDelete 			0x02	//
//#define bMsgMobileF 		0x04  //DM150421 Neue Msg muss gesendet werden mobileF
//#define bMobileFActive 	0x08  //DM150427 Msg in Bearbeitung Sendeprozess mobileF
//#define bMobileFFail	 	0x10  //DM170822 Msg konnte nicht gesendet werden
#define bMsgUpDate 			0x40	//"das ist ein Update" nur UGISBus-Verarbeitung??
#define bMsgFree   			0x80	//alles bearbeitet - kann gelöscht werden
#define bMsg2Delete bMsg2Red + bMsgDelete
//#define bMsgMobileFOut bMsgMobileF + bMobileFActive + bMobileFFail

#define extMsgMark2Send     0x01  // Meldung markiert zur Ausgabe auf externe Schnittstelle (ESPA oder WEB Accessor)
#define extMsgIsInProcess		0x02  // Meldung wird gerade uebermittelt
#define extMsgSendFailed    0x04  // Meldung konnte nicht uebermittelt werden (Uebermittlung wird wiederholt)
#define extMsgReady2Delete  0x80  // Ruhe Meldung gesendet, jetzt kann die Meldung aus dem Speicher entfernt werden

#define bMsgIncomplete	0x01	//##DM100506 Markierung Bosch Meldungen wenn der Update noch fehlt.
															//           Das BIT wird mit ueber den BUS geschickt, um ESPA Meldungen
															//           ohne Text zu verhindern.

extern unsigned char MSG2RED;
extern unsigned char MSG2SysconActive;	// Damit OnTimerSysConMobileF nicht ins Senden pfuscht
//extern unsigned char MSG2DB;						//DM150424

// ACHTUNG Heap Speicher in r_bsp_config.h
// FAT\r_config\ r_bsp_config.h
// #define BSP_CFG_HEAP_BYTES 0x1F * 0x620 = 0xBDE0 ==> 48608
// 404 Meldungen sind so moeglich (getestet)
// Eine Meldung besteht aus 108 Byte

struct MELDUNG	{
		char szGruppe[12];
		char szMelder[4];
		uint8_t cModus;
		char szText1[21];
		char szText2[21];
		char szText3[21];
    unsigned char cDStatus;  	// ##DM100506 Freie Variable  Status fuer ESPA  bMsgIncomplete
    unsigned char arUSE[3];  	// ##DM Freie Variable
		long TimeStamp;					 	// ##DM080723 Uhrzeit im UTC Format (sec vom 01.01.1970)
		int8_t msgSource;					// device Address of sender
		uint8_t extStatus;				// Infos Uebermittelung an externe Schnittstelle (extMsgxxxx)
		uint8_t RedStatus;				// Infos fuer den UGISBus
		unsigned long AdrArray;		// Bitweise Kodierung der Geraete (max 32)
		uint8_t lfndNr;						// MS220919: laufende Nummer der Meldung bezogen auf den jeweiligen cModus
		struct MELDUNG *next;
		struct MELDUNG *prev;
	} ;//100byte

typedef struct MELDUNG MELDUNG_T;

// Alle Meldungen kommen in einen Speicher von FirstMessage bis LastMessage
extern MELDUNG_T *FirstMessage;     	// Zeiger auf die erste Meldung
extern MELDUNG_T *LastMessage;       	// Zeiger auf die letzte Meldung

extern MELDUNG_T *AnfangAlarm;     	// Zeiger auf den ersten Alarm
extern MELDUNG_T *AktuellAlarm;    	// Zeiger auf den in der ersten Zeile dargestellten Alarm
extern MELDUNG_T *EndeAlarm;       	// Zeiger auf den letzten Alarm

extern MELDUNG_T *AnfangStoerung;   // Zeiger auf die erste Störung
extern MELDUNG_T *AktuellStoerung;  // Zeiger auf die in der ersten Zeile dargestellten Störung
extern MELDUNG_T *EndeStoerung;     // Zeiger auf die letzte Störung

extern MELDUNG_T *AnfangAbschaltung;   // Zeiger auf die erste Abschaltung
extern MELDUNG_T *AktuellAbschaltung;  // Zeiger auf die in der ersten Zeile dargestellten Abschaltung
extern MELDUNG_T *EndeAbschaltung;     // Zeiger auf die letzte Abschaltung

extern MELDUNG_T *AnfangVoralarm;	//SH230125 hinzu
extern MELDUNG_T *AktuellVoralarm;
extern MELDUNG_T *EndeVoralarm;

extern MELDUNG_T *AnfangRevision;	//SH230125 hinzu
extern MELDUNG_T *AktuellRevision;
extern MELDUNG_T *EndeRevision;

extern MELDUNG_T *AnfangBFSteuerung;   // Zeiger auf die erste Brandfallsteuerung
extern MELDUNG_T *AktuellBFSteuerung;  // Zeiger auf die in der ersten Zeile dargestellten Brandfallsteuerung
extern MELDUNG_T *EndeBFSteuerung;     // Zeiger auf die letzte Brandfallsteuerung

extern MELDUNG_T *AnfangHistory;
extern MELDUNG_T *AktuellHistory;
extern MELDUNG_T *EndeHistory;

extern MELDUNG_T *AktUGISBusMsg; 			// Zeiger auf aktuelle Meldung die im REBUS bearbeitet wird
extern MELDUNG_T *AktDebugMsg; 				// Zeiger auf aktuelle Meldung die von Syscon gelesen wird
extern MELDUNG_T *AktDBMsg; 					//	DM150424 Zeiger auf aktuelle Meldung die web accessor sendet

extern int iMsgOffset;  						  // DM220114 MeldungsOffset generiert aus szTxtOffset

extern unsigned int MsgAnz_ALL;   // Nur zu Debug Zwecken
extern unsigned int MsgAnz_AL; 	 	// Anzahl Alarme
extern unsigned int MsgAnz_ST; 		// Anzahl Stoerungen
extern unsigned int MsgAnz_AB; 		// Anzahl Abschaltungen
extern unsigned int MsgAnz_VA; 		// Anzahl Voralarm	//SH230125
extern unsigned int MsgAnz_REV; 	// Anzahl Revisionsalarm 	//SH230125
extern unsigned int MsgAnz_BF; 		// Anzahl Brandfall Steuerungen
extern unsigned int MsgAnz_LA; 		// Anzahl Loeschanlagen Steuerungen
extern unsigned int MsgAnz_Hi; 		// Anzahl Offener ESPA Meldungen
extern unsigned int MsgAnz_ELSE; 	// Anzahl sonstiger Meldungen
//extern unsigned int MsgAnz_TAL; 	// Anzahl Voralarm	// nicht genutzt
extern unsigned int MsgAnz_SST; 	// Anzahl System Steuerungen
extern unsigned int MsgAnz_SAB; 	// Anzahl System Abschaltungen
extern unsigned int MsgAnz_FST; 	// Anzahl FAT Stoerungen
extern unsigned int MsgAnz_RUHE; 	// DM250929 Anzahl Meldungen die in Ruhe gehen (UGIS Bus und externes Geraet)


extern unsigned int OldAnz_AL; 	 	// Anzahl Alarme
extern unsigned int OldAnz_ST; 		// Anzahl Stoerungen
extern unsigned int OldAnz_AB; 		// Anzahl Abschaltungen
extern unsigned int OldAnz_VA; 		// Anzahl Voralarm	//SH230125
extern unsigned int OldAnz_Rev; 	// Anzahl Revisionsalarm 	//SH230125
extern unsigned int OldAnz_BF; 		// Anzahl Brandfall Steuerungen
extern unsigned int OldAnz_LA; 		// Anzahl Loeschanlagen Steuerungen
extern unsigned int OldAnz_Hi; 		// Anzahl Offener ESPA Meldungen
extern unsigned int OldAnz_ELSE; 	// Anzahl sonstiger Meldungen
//extern unsigned int OldAnz_TAL; 	// Anzahl tech Alarme nicht genutzt


// MS220916: Speichern des letzten Alarms fuer Anzeige am FBF-C
extern MELDUNG_T letzterAlarm;
extern bool isLetzterAlarmInitialised;

//extern uint32_t Total_AL;					// DM211124 Gesamtanzahl der Alarme in der BMZ Alarmzaehler
extern uint32_t BMZ_AL_COUNT;					// DM230807 Gesamtanzahl der Alarme in der BMZ

extern unsigned char Flag_Sirene;			//	Markierung fuer Sirene FBFB
extern unsigned char mobileFLanError; //DM150428 Wenn keine Verbindung zur DB anders loeschen

#define MsgLeer "                    "

//------------------------- Struktur Definitionen		ca. 136 Meldungen
// extern struct  MELDUNG       // verkettete Struktur für die Speicherung einer Meldung
//{
//------------------------------------------
//extern struct STANDARDCOMP      // Struktur zum Vergleich einer Standardmeldung

typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[5];
 	char szMelder[2];
 	char szText1[11];
 	char szText2[20];
} TextStandard2M2_t;			// 40 Byte		Standard 2 Zeilen Melder 2 Stellen

typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[5];
 	char szMelder[3];				// Melder 3 stellig
 	char szText1[11];
 	char szText2[20];
} TextStandard2M3_t;			// 41 Byte		Standard 2 Zeilen Melder 3 Stellen

typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[5];
 	char szMelder[2];
 	char szText1[11];
 	char szText2[20];
 	char szText3[20];
} TextStandard3M2_t;			// 60 Byte		Standard 3 Zeilen Melder 2 Stellen

typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[5];
 	char szMelder[3];				// Melder 3 stellig
 	char szText1[11];
 	char szText2[20];
 	char szText3[20];
} TextStandard3M3_t;			// 61 Byte		Standard 3 Zeilen Melder 3 Stellen

//extern struct FREIERCOMP        // Struktur zum Vergleich einer Freien Meldung
typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[11];
 	char szMelder[3];
 	char szText1[20];
 	char szText2[20];
} Text2x20_t;								// 56 Byte

typedef struct 	{
 	char cReserve;
 	unsigned char cModus;
 	char szGruppe[11];
 	char szMelder[3];
 	char szText1[20];
 	char szText2[20];
 	char szText3[20];
} Text3x20_t;							// 76 Byte

typedef struct 	{
	char line0[21];
	char line1[21];
	char line2[21];
} deviceRuheText_t;

typedef struct {
	char szBereichAnfang[11];
	char szBereichEnde[11];
  unsigned char cBereichAttr1;
  unsigned char cBereichAttr2; // bit1 ==>  Bereich auswerten
} Bereich_t;

typedef struct {
	Bereich_t BereichArr[25];
} BereichArr_t;

//extern uint16_t tstcnt;

extern deviceRuheText_t DispKundenText;

typedef enum {
	stoerReset 				= 0x01,
	systemstoerReset 	= 0x02,
	fatstoerReset 		= 0x04,
	devstoerReset 		= 0x08,
	bmzstoerReset			= stoerReset | systemstoerReset,
	allstoerReset 		= stoerReset | systemstoerReset | fatstoerReset | devstoerReset
} StoerungResetMode_t;

//------------------------- Funktion Prototypen
extern void InitListe(void);

extern void StoreRuhetext(void);

extern void ZentralenReset(void); 							//alle eigene Meldungen(cMyAdr)
extern void ZentralenResetRed(uint8_t devAdr);	//alle Meldungen dieser Adresse
extern void AlarmReset(uint8_t devIdx);					//alle AL dieser Adr
extern void StoerungReset(uint8_t devIdx, StoerungResetMode_t mode);//alle Stoerungen dieser Typs: siehe meldung.h Z.314
extern void AbschaltungReset(uint8_t devIdx);		//alle Abschaltungen und Systemabschaltungen dieser Adr.
extern void BrandfallReset(uint8_t devIdx);			//alle BFSTEUERUNG(Ansteuerungen) dieser Adr.
extern void VoralarmReset(uint8_t devIdx);			//alle Voralarme dieser adr.
extern void RevisionReset(uint8_t devIdx);			//alle Revisionsalarme dieser Adr.
extern void TalReset(uint8_t devIdx);						//alle TAL dieser Adr
//void ResetMsg(uint8_t msgType, uint8_t devIdx)//nur intern meldungen.c: z.B. ResetMsg(RESET_ALARM, 5); loescht alle Alarme von Adr.5
extern void HistoryReset(void);									//gesamte History (nach DIN nach 90min)
//------ ##DM1 --------------------------------------------
// extern unsigned char CursZu; 

extern void InitMsgSpeicher();
extern void SetMsgOffset();
extern void InitMsg(MELDUNG_T *MyMsg);
extern void MsgPut(MELDUNG_T NewMsg, TMsgSource msgSrc); 	 	// DM220113 Erweitert um Meldungsquelle
extern int MsgAdd(MELDUNG_T NewMsg, TMsgSource msgSrc);  	 	// DM220113 Erweitert um Meldungsquelle
extern void MsgUpDate(MELDUNG_T NewMsg, TMsgSource msgSrc);
//extern void MsgDelA(MELDUNG_T MyMsg);
extern void MsgDelete(MELDUNG_T MyMsg, TMsgSource msgSrc);
extern void MsgDeleteWithStatus(MELDUNG_T MyMsg, TMsgSource msgSrc);
extern MELDUNG_T *SuchEspaMsg(MELDUNG_T *Liste);
extern MELDUNG_T *SuchEspaMsg2Delete(MELDUNG_T *Liste);
extern MELDUNG_T *SuchMsg(MELDUNG_T MyMsg, MELDUNG_T *Liste);
extern void FreeMessages();
int SystemStAktiv();				// Pruefen ob Systemstoerung anliegt

//extern unsigned char DeleteHistory(struct MELDUNG *MyMsg, struct MELDUNG *ItemList);
//extern void DeleteFromList(struct MELDUNG *ItemDel, struct MELDUNG *FirstMsg, struct MELDUNG *LastMessage);
extern void DeleteFromList(MELDUNG_T *ItemDel, MELDUNG_T **FirstMsg, MELDUNG_T **LastMsg);
extern void DbgInterface(MELDUNG_T *DbgMsg, char* Caption);
extern void Msg2Mem(MELDUNG_T *MyMsg);
extern void MsgOut(MELDUNG_T *MyMsg);  //DM150428
//extern MELDUNG_T *SuchNextMsg(MELDUNG_T *Liste, unsigned char msgType);
extern void CountMessages();
extern void deleteAllMsgDirect(void);
#endif
