/***********************************************************************/
/*                                                                     */
/*  FILE        :moduldata.h		                                         */
/*  DATE        :										                                   */
/*  DESCRIPTION :										                                   */
/*  CPU TYPE    :					                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*                                                                     */
/*  DM091005 IO Karte nach RedBus                                      */
/*  DM091017 2 neue Funktionen fuer Datenuebergabe an serielles FBF			 */
/*	DM091104 Pruefen ob FBFStatus Vorhanden REDBUS (BMZ on SM3)				 */
/*	DM091119 Fuer wiederholung FBF CMD															 	 */	
/*	SH250917 Wartungsmodus als LED im UGIS verteilen hinzu                     */
/*                                                                     */
/***********************************************************************/ 
#ifndef FBFDATA_H_
#define FBFDATA_H_
#include <stdint.h>
#include <string.h>

#include "init.h"

//device_hw
#include "hardware.h"

#include "seriell.h"
#include "meldungen.h"
#include "syscon.h"
#include "utils.h"

#define BMZ_Local 0x01		// BMZ an diesem Geraet
#define BMZ_Ugis   0x02		// BMZ im UGISBus

#define FBF2BMZ 0x00		// FBF Command send to BMZ
#define BMZ2FBF 0x01		// FBF Status send from BMZ

//Tasten FAT/FBF kompatibel zu alten System
	#define	Taste_Brandfall				0x01	//kompatibel: T_FIRECTRL = BFS Brandfallsteuerung
	#define	Taste_UE_Ab						0x02	//kompatibel: T_RTFIRE	= ÜE ab/prüfen
	#define Taste_UE_Pruefen			0x0d	//inkompatibel! T_RTFIRE
	#define	Taste_Akustik					0x03	//kompatibel: T_SOUNDER	= Akustik ab
	#define	Taste_BMZ_Rueck				0x04	//kompatibel: T_SYSTEM = BMZ rueckstellen
	#define Taste_Summer_Ab				0x0e	//inkompatibel bisher T_SOUNDER,TR_SINLENCEBUZZER
	#define Taste_Alarmierung_Ab	0x0f		//FBF-C: Alarmierung = Sirenen = Akustik in D aber Akustik separat auf FBF-C
	#define T_OUT1								0x05	/*T_OUT bleibt so - gibts noch nicht - evtl erweitern bis T_OUT32?)*/
	#define T_OUT2								0x06
	#define T_OUT3								0x07
	#define T_OUT4								0x08
	#define T_OUT5								0x09
	#define T_OUT6								0x0a	/* ACHTUNG: TODO ArrFBFData[10] muesste groesser und alle beruecksichtigen! (teilweise "LED_FBF_MAX" teilweise "10" genutzt*/
	#define T_OUT7								0x0b
	#define T_OUT8								0x0c
	
	#define TastenLangerDruckAnz	0x20    //max groesse TastenLangerDruck[]!!
	
	//State
	#define T_DOWN								0x01	//vorbereitet Taste gedrueckt anstelle inkompatibel! TR_ON, TR_TEST, TR_RESET
	#define T_UP									0x00	//vorbereitet Taste losgelassen anstelle inkompatibel! TR_OFF

	//Tasten Frontend in frontend.h

//LEDs FAT/FBF/FBF_C(UGIS_Bus)
enum led_types {
	LED_Btr					    	= 0x00,	// Gruen	Betriebs LED
	LED_LoeschAnlage			= 0x01,	// Rot		Loeschanlage
	LED_Akustik						= 0x02,	// Gelb		Akustische Signale Ab
	LED_UE_Ab 						= 0x03,	// Gelb 	UE ab
	LED_UE_Ausg						= 0x04,	// Rot		UE ausgeloest
	LED_Brandfall					= 0x05,	// Gelb		Brandfallsteuerung abgeschaltet
	LED_BMZ_Rueck					= 0x06,	// Rot 		BMZ Rueckstellen
//LED in FBFTasten
	LED_Key_AK 						= 0x07,	// weiss	Taste Akustik
	LED_Key_UE_Ab					= 0x08, // weiss	Taste UE ab
	LED_Key_BF 						= 0x09, // weiss  Taste Brandfallsteuerung
//FAT/SIT...
	LED_Alarm							= 0x0A,	// Alarm LED
	LED_Stoerung					= 0x0B,	// Stoerung LED
	LED_Abschaltung				= 0x0C,	// Abschaltung LED
	LED_Zusatz1						= 0x0F,
	LED_Zusatz2						= 0x10,
	LED_Zusatz3						= 0x11,
	LED_Zusatz4						= 0x12,
	LED_Key_Alarmierung		= 0x13,
	LED_Voralarm					= 0x15,
	LED_RevAlarm					= 0x16,
	LED_Revision					= 0x17,
	LED_Gateway						= 0x18,
	LED_Alarmierung				= 0x14,	//FBF-C: LED-rot Alarmierung = Sirenen = Akustik in D aber Akustik auf FBF-C separat
	LED_KeyUp							= 0x19,	// SH220502
	LED_KeyDown						= 0x1A,	// SH220502
	LED_KeyEbene					= 0x1B,	// SH220502
	LED_KeySummerAb				= 0x1C,	// SH SH220502
	LED_HGB_Generic				= 0x1F, // Wird benoetigt fuer FT_Anzeige_LED
	LED_Brandalarm				= 0x1D,	// FBA
	LED_Fernalarm					= 0x1E,	// FBA
	State_Wartungsmodus		= 0x1F, //Wartungsmodus im UGIS-Bus verteilen SH250917
	LED_MAX								= 0x1F,
	LED_OUT1							= 0x21,	//SH261013 Ausgaenge schon mal vorbereitet
	LED_OUT2							= 0x22,	//SH261013
	LED_OUT3							= 0x23,	//SH261013
	LED_OUT4							= 0x24,	//SH261013
	LED_OUT5							= 0x25,	//SH261013
	LED_OUT6							= 0x26,	//SH261013
	LED_OUT7							= 0x27,	//SH261013
	LED_OUT8							= 0x28,	//SH261013
	// LED_HGB -> nutzbar, aber direkt fuer Geraet definiert
};

extern const char * const s_LED_TYPES[];
	

	#define LedStateAnz						20    //max groesse LedState[]!!
	#define KeyStateAnz						10    //max Tastenanzahl in Tastatur Array
	//Status muss in LedState[InElement]=InState; siehe fbf_c/fat_ft.c//SH220225 TODO mal in allgemeine Steuerfunktion sonst nur gesteuert wenn ueber FbfArr[]

//Frontend
	#define	DISPLAY_RESET					0x0D	// Display
	#define HGB						    		0x0E	// Hingergrund in Display
	//SH220131 bereinigt(auch in fat_ft.c und fbf_c.c

// LED Zustände fuer Geräte mit Folientastatur
typedef struct {
		zus_t OutIst;	 				// Istzustand der LED
		zus_t OutSoll;			  // Sollzustand der LED
		uint8_t RepCount;			// Repeat Count 0...5
		uint8_t Update;	 			// 5...0 dann erneut senden
		uint16_t LED_Id;			// device * 100 + LED_ID
	} sLED_t;

#define tKeyUp 		0
#define tKeyDown 	1
// Tastenzustand fuer Geräte mit Folientastatur
typedef struct {
		uint8_t KeyIst;	 				// Istzustand der Taste 0 / 1   ==>   losgelassen / gedrueckt  ==>  up / down
		uint16_t TimeCount;			// Timeout fuer Entprellen der Taste
		uint16_t Key_Id;				// device * 100 + Key_ID	fals debug Bedarf besteht
	} sKey_t;

//DM261204 obsolete  extern sLED_t LedFtStateArr[7][LedStateAnz];		// Array fuer LED in den FT Geraeten (FAT_FT, FBF_FT, FBF_C, FBF_SIT)
//DM261204 obsolete  extern sKey_t KeyFtStateArr[7][KeyStateAnz];		// Array fuer LED in den FT Geraeten (FAT_FT, FBF_FT, FBF_C, FBF_SIT)

//--------------------------------------------------------------------------------------
extern unsigned char cFBFAlt, cFBFNeu, FBFLedMem, UEP;//,FBFStatus

//extern struct sFBF {
typedef struct {
		unsigned char FBFOut;				 					// fuer Schalter Erkennung
		uint8_t FBFOutProcess;					// Status FBF -> BMZ
		uint8_t FBFInProcess;					  // Status BMZ -> FBF
		uint8_t FBFOutElement;
		uint8_t FBFOutState; 	  				// FBF Command
		uint8_t FBFInElement;
		uint8_t FBFInState;		 					// FBF Status
		uint8_t FBFTransmitionCount;	  //
	} sFBF_t;

extern uint16_t	UGIS_FBFCMD_Timeout;  //DM260220 Timeout fuer wiederholung
extern char szLastFbfCmd[8];

extern int8_t FBFActArrNr;		 				// Aktuelles FBF Arr
extern sFBF_t ArrFBFData[10];
extern uint8_t FBFAktiv ;  			// aus utils.c verschoben
extern volatile bool is_FK1SV_on;//SH250728
extern volatile bool is_FK2SV_on;//SH250728

extern void InitFBFData();								// FBF Daten Initialisieren

void ReceiveFbfHeartbeatLeds(uint16_t ledBits);
//DM261204 obsolete		void ReceiveUgisLedStatus(unsigned char *data);
bool FbfIsController(void);
typedef struct {
	uint32_t ledValid;
	uint8_t leds[LED_MAX + 1];
	uint8_t latched;
	uint8_t reserved[3];
} FbfMasterState;

#define FBF_LATCH_AKUSTIK  0x01u
#define FBF_LATCH_UE       0x02u
#define FBF_LATCH_BRANDFALL 0x04u
#define FBF_LATCH_MASK (FBF_LATCH_AKUSTIK | FBF_LATCH_UE | FBF_LATCH_BRANDFALL)

bool FbfIsUgisMaster(void);
bool TakeFbfFlashUpdate(void);
void ReadFbfMasterState(FbfMasterState *state);
void RestoreFbfMasterState(const FbfMasterState *state);
void FbfButtonEvent(uint8_t key, uint8_t pressed);
#define FBF_KEY_CMD_LEGACY_SIZE 7u
#define FBF_KEY_CMD_SIZE 8u
#define FBF_KEY_ACK_SIZE 2u
void ReceiveFbfKey(const unsigned char *data, uint8_t source, uint8_t ackSequence);
void ResetFbfKeySource(uint8_t source);
void ReleaseFbfTestFrom(uint8_t source);
void WriteFbfKeyAck(unsigned char *data);
void ReceiveFbfKeyAck(const unsigned char *data);
void ReceiveLegacyFbfKeyAck(const unsigned char *data);
extern void FBFTaste2Arr(uint8_t OutElement, uint8_t OutState); 	// FBF Taste in Arr  Nur FAT6  ==> tastenfunktionen.c
extern void SetFBFCmd(char* szFBF);				// Taste ueber UGISBus erhalten   Nur SM4 ==> UGISBus.c via SetFBFData
extern int NewFBFCmd2BMZ(char *szFBF, bool heartbeat, uint8_t frame);		// Send FBFCmd to BMZ   via UGISBus	(FBF on SM3 / FAT)
extern int NewFBF4BMZ(uint8_t* OutElement, uint8_t* OutState);	//  Taste an BMZ uebermitteln   Interface der jeweiligen Anpassung

extern void SetFBFData(unsigned char t_Data[], char direction);	// Handle SetFBFCmd or SetFBFStatus
extern void FBFKey2Arr(uint8_t OutElement, uint8_t OutState, uint8_t toRed);//Taste in das Array eintragen  toRed = false wenn die Taste ueber UGISBus kommt (sonst LOOP)

extern void FBFLed2Arr(uint8_t InElement, uint8_t InState); 	  //neue FBF LED in ArrFBFData eintragen
extern void FBF2LedArr(uint8_t InElement, uint8_t InState, uint8_t toRed);// wie FBFLed2Arr() mit Angabe ob in UGIS verteilen
//DM261204 obsolete	extern int NewFBFStat2FBF(char* szFBF);	  // Send FBFStatus to FBF  via UGISBus
//DM261204 obsolete	extern void SetFBFStatus(char* szFBF);		// FBFStatus from BMZ received on UGISBus (FBF on SM3 / FAT)
extern int NewStat4FBF(uint8_t* InElement, uint8_t* InState);	  // LED Status aus Array holen und im FBF setzen
extern void ProcessKeyLedBwa(void);//wenn ich==BWA: LEDs/Tasten die es bei BWA nicht gibt: immer aus bevorausgerwertet
//-----------------------------------------------------------------------------------------------
#endif
