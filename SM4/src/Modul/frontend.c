/*
 * FAT_FT.c
 *
 *  Created on: 03.05.2022
 *      Author: samuel.henker
 *
 * allgemeine Funktionen in FAT und FBF-C-Frontend
 *
 * SH220504 		alles allgemeine von FBF_C, FAT_FT hier rein, vorbereitet fuer FBF_FT und SIT
 * SH220728/29 	Timer/LEDs senden umgebaut 200ms/300ms und Polling(1sec) nur wenn kein Datenaustausch war(nicht mehr zwischen Tasten Empfang und ACK senden moeglich)
 * SH220808 SendAckNak umgebaut dass nur aus ProcessFT gesendet.
 * SH220921 Nach Lampentest auch in Stoerebene, Display FBF-C nur 4Zeilig, FBF-C letzte Alarm bei Taste Alarm... auch MS2209xx
 * SH230203 myDisplay==devWA_FT hinzu
 * SH250917 Wartungsmodus als LED im UGIS verteilen hinzu
 * SH250912 isEineTasteLangerDruck() hinzu
 * SH260423 ProcessLedBwa() hinzu: LEDs die es bei BWA nicht gibt: immer aus(ein Geraet im UGIS weiß dass es an einer BWA ist)
 * SH260922 FT_Set_LED_temp() hinzu: LEDs schalten in Lampentest() / MakeLightshow(): nicht in ft.leds[][].stored sichern
 * SH261102 15min-Timer bei BMZr starten auch in SM4 ohne FT(Master)
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include "frontend.h"

//device_HW
#include "hardware.h"
#include "display.h"

//Modul
#include "fat_ft.h"
#include "sit_ft.h"
#include "fbf_c.h"
#include "fbf_ft.h"
#include "fba_ft.h"

//shared
#include "fbf.h"
#include "history.h"
#include "utils.h"
#include "syscon.h"
#include "anzeige.h"
#include "moduldata.h"
#include "timer.h"
#include "watchdog.h"
#include "rtc.h"
#include "strings.h"


#include "BMZ_Interface.h"

enum lampentest_states {
	LAMPENTEST_STOPPED,
	LAMPENTEST_RUNNING,
	LAMPENTEST_FINISHED
} lampentest_state = LAMPENTEST_FINISHED;


const char * const s_FT_CMDs[] = {
	[FT_CMD_Poll]       = "Poll",
	[FT_CMD_PollAnswer] = "Pollantwort",
	[FT_CMD_SetLED]     = "LED tx",
	[FT_CMD_GetKey]     = "Taste rx",
	[FT_CMD_Update]     = "Update",
	[FT_CMD_ACK]        = "ACK",
	[FT_CMD_Config]     = "Konfig",
	[FT_CMD_StrSend]    = "Text tx",
	[FT_CMD_StrReceive] = "Text rx",
	[FT_CMD_Version]    = "Version",
	[FT_CMD_SetAll]     = "Alle tx",
	[FT_CMD_GetAll]     = "Alle rx",
	[FT_CMD_FTRestart]  = "Neustart",
	[FT_CMD_NAK]        = "NAK",
	[FT_CMD_notused1]   = "unused1",
	[FT_CMD_notused2] 	= "unused2",
	[FT_CMD_notused3] 	= "unused3",
	[FT_CMD_notused4]   = "unused4",
	[FT_CMD_notused5] 	= "unused5",
	[FT_CMD_notused6] 	= "unused6",
	[FT_CMD_notused7]   = "unused7"
};

const char * const s_FAT_LEDs[] = {
	[LED_FAT_notused0]   = "unused",
	[LED_FAT_KeyUp]      = "T. hoch",
	[LED_FAT_KeyDown]    = "T. runter",
	[LED_FAT_KeyLevel]   = "T. Ebene",
	[LED_FAT_KeyAkustik] = "T. Akustik",
	[LED_FAT_Betrieb]    = "Betrieb",
	[LED_FAT_Alarm]      = "Alarm",
	[LED_FAT_Stoer]      = "Störung",
	[LED_FAT_Ab]         = "Absch",
	[LED_FAT_notused1]   = "unused",
	[LED_FAT_Zusatz1]    = "Zusatz1",
	[LED_FAT_Zusatz2]    = "Zusatz2",
	[LED_FAT_Zusatz3]    = "Zusatz3",
	[LED_FAT_Zusatz4]    = "Zusatz4",
	[LED_DispReset]      = "D. Reset",
	[LED_HGB]            = "HGB",
};
const char * const s_FBF_LEDs[] = {
	[LED_FBF_notused0]   = "unused",
	[LED_FBF_KeyAkustik] = "T. Akustik",
	[LED_FBF_KeyUEab]    = "T. ÜE ab",
	[LED_FBF_KeyBFSab]   = "T. BFS ab",
	[LED_FBF_Betrieb]    = "Betrieb",
	[LED_FBF_LAausg]     = "LA ausg",
	[LED_FBF_AkustikAb]  = "Akustik ab",
	[LED_FBF_UEAb]       = "ÜE ab",
	[LED_FBF_UEausg]     = "ÜœE ausg",
	[LED_FBF_BFSab]      = "BFS ab",
	[LED_FBF_BMZrueck]   = "BMZ rück",
};
const char * const s_FBFC_LEDs[] = {
	[LED_FBFC_notused0]   = "unused",
	[LED_FBFC_Alarmier]  = "Alarmierung",
	[LED_FBFC_notused1]   = "unused1",
	[LED_FBFC_BFaktiv]   = "BF aktiv",
	[LED_FBFC_Betrieb]   = "Betrieb",
	[LED_FBFC_LAausg]    = "LA ausg",
	[LED_FBFC_Alarm]     = "Alarm",
	[LED_FBFC_Stoer]     = "Störung",
	[LED_FBFC_Ab]        = "Absch",
	[LED_FBFC_notused2]   = "unused2",
	[LED_DispReset]      = "D. Reset",
	[LED_HGB]            = "HGB",
};
const char * const s_SIT_LEDs[] = {
	[LED_SIT_notused0]   = "unused",
	[LED_SIT_KeyUp]      = "T. hoch",
	[LED_SIT_KeyDown]    = "T. runter",
	[LED_SIT_KeyLevel]   = "T. Ebene",
	[LED_SIT_KeyAkustik] = "T. Akustik",
	[LED_SIT_Betrieb]    = "Betrieb",
	[LED_SIT_Alarm]      = "Alarm",
	[LED_SIT_Stoer]      = "Störung",
	[LED_SIT_Ab]         = "Absch",
	[LED_SIT_Voralarm]   = "Voralarm",
	[LED_SIT_RevAlarm]   = "Rev. Alarm",
	[LED_SIT_Revision]	 = "Revision",
	[LED_SIT_Gateway]    = "Gateway",
	[LED_DispReset]      = "D. Reset",
	[LED_HGB]            = "HGB"
};
const char * const s_FBA_LEDs[] = {
	[LED_FBA_notused0]   				= "unused",
	[LED_FBA_Brandalarm] 				= "Brandalarm",
	[LED_FBA_Stoerung] 	 				= "Störung",
	[LED_FBA_Fernalarm]  				= "Fernalarm",
	[LED_FBA_Betrieb]    				= "Betrieb",
	[LED_Relais_FBA_Akustik] 		= "LED/Relais Akustik",
	[LED_Relais_FBA_BMZ_Rueck] 	= "LED/Relais BMZ Rück",
};

const char * const s_FAT_KEYs[] = {
	[KEY_FAT_Up]      = "Hoch",
	[KEY_FAT_Down]    = "Runter",
	[KEY_FAT_Level]   = "Ebene",
	[KEY_FAT_Akustik] = "Summer",
	[KEY_FAT_DIP1]    = "DIP1",
	[KEY_FAT_DIP2]    = "DIP2",
	[KEY_FAT_DIP3]    = "DIP3",
	[KEY_FAT_DIP4]    = "DIP4",
};
const char * const s_FBF_KEYs[] = {
	[KEY_FBF_Akustik] 	= "Akustik",
	[KEY_FBF_UEab]    	= "ÜE ab",
	[KEY_FBF_BFSab]   	= "BFS ab",
	[KEY_FBF_BMZRueck] 	= "BMZ rück",
	[KEY_FBF_UEPruefen] = "ÜE prüfen",
};
const char * const s_FBFC_KEYs[] = {
	[KEY_FBFC_Alarmier]   = "Alarmierung",
	[KEY_FBFC_AkustikAb]  = "Akustik ab",
	[KEY_FBFC_Lampentest] = "Lampentest",
	[KEY_FBFC_BMZRueckst] = "BMZ rück",
	[KEY_FBFC_AlScroll]   = "Alarm Scr",
	[KEY_FBFC_AbScroll]   = "Absch Scr",
	[KEY_FBFC_StScroll]   = "Stör Scr",
	[KEY_FBFC_BfScroll]   = "Stg Scr"
};
const char * const s_SIT_KEYs[] = {
	[KEY_SIT_Up]      = "Up",
	[KEY_SIT_Down]    = "Down",
	[KEY_SIT_Level]   = "Level",
	[KEY_SIT_Akustik] = "Summer",
	[KEY_SIT_DIP1]    = "DIP1",
	[KEY_SIT_DIP2]    = "DIP2",
	[KEY_SIT_DIP3]    = "DIP3",
	[KEY_SIT_DIP4]    = "DIP4",
};
const char *const s_FBA_KEYs[] = {
	[KEY_FBA_Akustik] 			= "Akustik",
	[KEY_FBA_BMZRueckst] 		= "BMZ rück",
	[KEY_FBA_notused0] 			= "unused",
	[KEY_FBA_notused1] 			= "unused",
	[INPUT_FBA_Brandalarm] 	= "Brandalarm",
	[INPUT_FBA_Stoerung] 		= "Störung",
	[INPUT_FBA_Fernalarm] 	= "Fernalarm",
};

const char * const * const s_FT_LEDs[] = {
	[devFAT_FT] = s_FAT_LEDs,
	[devFBF_FT] = s_FBF_LEDs,
	[devFBF_C] 	= s_FBFC_LEDs,
	[devSIT_FT] = s_SIT_LEDs,
	[devWA_FT] 	= s_SIT_LEDs,
	[devFBA_FT] = s_FBA_LEDs,
};
const char * const * const s_FT_KEYs[] = {
	[devFAT_FT] = s_FAT_KEYs,
	[devFBF_FT] = s_FBF_KEYs,
	[devFBF_C] 	= s_FBFC_KEYs,
	[devSIT_FT] = s_SIT_KEYs,
	[devWA_FT] 	= s_SIT_KEYs,
	[devFBA_FT] = s_FBA_KEYs,
};


struct ft_states ft = {
	.ContrastValue = 0,

	.SendFTFlag = SEND_NONE,

	.fat_version = 0,
	.fbf_version = 0,

	.TimerCntFrontEnd = 0,
#define NOT_WAITING_FOR_REPLY 0xFF
	.NoReceiveFromFT_Count = NOT_WAITING_FOR_REPLY,
	.ReceiveFromFT_idx = 0,
	.ReceiveFromFT_Data = {0},

	.tasten = {
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
		{ NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED, NOT_PRESSED },
	},
	.check_langer_tastendruck = { false, false, false, false, false, false, false },

	//.leds,			/* wird in InitFT_Device() initialisiert */

	.devices_seconds_up = { 0, 0, 0, 0, 0, 0, 0 },

	.LED_STATE_RESET_TIMEOUT = 600,
	.led_state_reset_ctr = 0,
	.led_out_of_sync_ctr = 0,

	.poll_without_reply_ctr = {.FBFC = 0, .SIT = 0, .FAT = 0, .FBF = 0, .FBA = 0},

	.current_led = {
			.target = devNo,
			.repcount = 0,
			.p_led = NULL,
			.p_all_leds = NULL,
			.sent_state = tDUMMY,
	},

	.all_leds_buf =
	    { 0xFF, 0xFF, 0xFF, 0xFF
	    , 0xFF, 0xFF, 0xFF, 0xFF
			, 0xFF, 0xFF, 0xFF, 0xFF
			, 0xFF, 0xFF, 0xFF, 0xFF },
//	    { 0, 0, 0, 0
//	    , 0, 0, 0, 0
//			, 0, 0, 0, 0
//			, 0, 0, 0, 0 },

	.AckNak = {
		{ .Target = devNo, .cmd = FT_CMD_DUMMY },
		{	.Target = devNo, .cmd = FT_CMD_DUMMY },
		{	.Target = devNo, .cmd = FT_CMD_DUMMY },
	},

	.SYNCHRONIZE_LEDS_EACH_X_SECONDS = 1200,
	.MAXREPCOUNT = 5,
};

/*! Anzahl der zu sendenden LEDs, ab der einfach alle LEDs gesendet werden */
int MIN_NUMBER_TO_SEND_ALL_LEDS = 4;

/*! Wird gesetzt, wenn zu lange nix mehr vom FT empfangen wurde. Anschliessend wird in naechster main-Iteration Fehler ausgegeben.
 *
 * Hintergrund: Es wurde ab und zu eine Fehlermeldund ausgegeben, obwohl das Frontend nach maximal 10ms geantwortet hat. Scheinbar
 * war das SM4 so lange beschaeftigt. Jetzt also warten bis zur naechsten ProcessFT()-Iteration und wenn da nach dem Zeichen abholen
 * immer noch gewartet wird, dann Fehler ausgeben.
 */
bool print_receive_timeout_in_next_iteration = false;

bool do_stop_second_counter = false;
zus_t StateAlerting;//SH251028 Satatus Alarmierungen(tLED_ON=aktiv)
tmUnix_t wartungsmodus_timeout = 0;

//globale Variablen
uint8_t m_TimerFrontend = INIT_TIMER;  //DM220604
void onTimerFrontEnd(void);

uint8_t	m_Timer_Lampentest = INIT_TIMER;
uint8_t m_Timer_ResetWartungsmodus = INIT_TIMER;
uint8_t m_TimerBF_LedAkustikAb; //SH231212

void ClearFT_ACK(void); // Kein ACK Telegram erhalten: aufgeben oder nochmal senden
void FT_Polling(void);

void ProcessLED_FT(void);

void Process_FBFC_LED(void);
void Process_SIT_LED(void);
void Process_FAT_LED(void);
void Process_FBF_LED(void);
void Process_FATFBF_LED(void);
void Process_FBA_LED(void);			// TODO +++

void ReadFT_Data(void);      	//	Daten vom Folien Geraet empfangen

//Prototypen
bool FT_PrepareAckNak(Tdevice Target, enum FT_CMDs AckNak);//NAK oder ACK in next ProcessFT() senden
bool FT_ProcessAckNak(void);// NAK oder ACK senden nur aus ProcessFT() //SH220808

void DbgFT_data(char* szCmd, char* Caption);

void deviceNotConnected(Tdevice device);//Ausgabe wenn SM4=FAT/FBF aber FBF_FT nicht angeschlossen
void FT_Polling(void);//in ProcessFT(->while(1) ) zyklisch aufgerufen ob Pollzeit schon ran
void ClearFT_Data(void); // Empfangspuffer Initialisieren
void AuswertFTData(void); //Empfangenes Datagramm pruefen/verarbeiten/antworten
void InitFBF_C(void);//leer
void InitMyKeyboard(void);
void InitMyDisplay(void);
void onTimerFrontEnd(void);    				// alle 10 ms

void CheckCurrentLEDStates(uint8_t *szCmd, Tdevice device);		// Vergleicht die empfangenen LED-Stati mit den Soll-Stati

bool FT_Write_CMD(enum FT_CMDs cmd, Tdevice target);

bool is_led_used(Tdevice device, uint8_t led);
//void FT_Set_LED_temp(Tdevice Target, uint8_t LedId, zus_t LedState); //SH260922 schalten einer LED bei Lampentest oder MakeLightshow() weil nicht in .stored uebernehmen = nur jetzt kurz!
// void UpDateFatLED_FT(void); //nicht genutzt - nur Test

//------------------------------------------------------------------------------------------------------------------------


/**
 * \brief Sendet ein Kommando an ein Frontend
 *
 * \param cmd Zu sendendes Kommando
 * \param target Zieladresse des Kommandos
 *
 * \return true, wenn das Telegramm gesendet wurde, sonst false
 *
 * \details Falls eine oder alle LEDs gesendet werden sollen, werden die Daten aus \see ft.current_led benutzt.
 * Deshalb keine Parameter dafuer noetig.
 */
bool FT_Write_CMD(enum FT_CMDs cmd, Tdevice target) {
	// Empfangen im Gange und Antwort wird erwartet
	if (ft.ReceiveFromFT_idx > 0 && ft.NoReceiveFromFT_Count != NOT_WAITING_FOR_REPLY) {
		printDbgLevelFormat(DebugFrontendWarning
				, "ERR001 FT: Senden während Empfangen cmd %s nicht gesendet (NoReceiveFromFT_Count %i, ReceiveFromFT_idx %i)\n"
				,(char *)s_FT_CMDs[cmd], ft.NoReceiveFromFT_Count, ft.ReceiveFromFT_idx);
		return false;
	}

	uint8_t s_raw[21] = {0};				// maximale Laenge eines Kommandos ans Frontend (alle LEDs setzen). Beginnt bei length, endet bei CRC

	s_raw[1] = target == devWA_FT ? devSIT_FT : target;
	s_raw[2] = devSM4;
	s_raw[3] = (uint8_t)cmd;

	//Geraet nicht angeschlossen -
	if (((target == devFAT_FT) && (myDevice != devFAT_FT && myDevice != devFBT_FT))
			|| ((target == devFBF_FT) && (myDevice != devFBF_FT && myDevice != devFBT_FT))
			|| ((target == devFBF_C)  && (myDevice != devFBF_C))
			|| ((target == devSIT_FT && myDevice != devSIT_FT && myDevice != devWA_FT))
			|| (target == devFBA_FT && myDevice != devFBA_FT)) {
		deviceNotConnected(target);
		return false;
	}

	switch (cmd) {
		case FT_CMD_Version:
			s_raw[0] = 0x05;
			break;

		case FT_CMD_Poll:
		case FT_CMD_NAK:
		case FT_CMD_ACK:
		case FT_CMD_Update:
			s_raw[0] = 0x05;
			break;

		case FT_CMD_SetLED:
			s_raw[0] = 0x07;
			s_raw[4] = ft.current_led.p_led - ft.leds[target];
			s_raw[5] = ft.current_led.p_led->soll;
			ft.current_led.repcount++;

// BWA-Bedienfeld hat nur 3 LEDs, ist aber im Prinzip ein FBF -> andere LEDs nicht schalten, da man sie durch die Folie sieht
//#if defined(BMZ_DAITEM) || defined(BMZ_Teletek_Expera)
#ifdef deviceBWA
			if (target == devFBF_FT) {
				if (s_raw[4] != LED_FBF_Betrieb && s_raw[4] != LED_FBF_BMZrueck && s_raw[4] != LED_FBF_KeyAkustik) {
					printDbgLevel(DebugFrontendInfo, "FBF: Led wird nicht geschaltet, da kein Teil des BF-FT ", (char *)s_FT_LEDs[target][s_raw[4]]);
					return false;//SH240410 false hinzu sonst Warnung
				}
			}

#endif
			ft.current_led.sent_state = (zus_t)s_raw[5];
			break;

		case FT_CMD_SetAll:
			s_raw[0] = 0x15;
			memcpy(&s_raw[4], ft.current_led.p_all_leds, 16);
			ft.current_led.repcount++;
			break;

		default:
			printDbgLevel(DebugError, "Soll nichtlegitimes CMD an FT senden ", s_FT_CMDs[cmd] == 0 ? "Unbekannt" : (char *)s_FT_CMDs[cmd]);
			return false;
	}

	if (cmd != FT_CMD_Poll)
		DbgFT_data((char *)s_raw, "DBG7200 WRITE ");

	// Checksumme rein
	s_raw[s_raw[0] - 1] = (uint8_t)Get_ArrBCC(s_raw, s_raw[0] - 1, false);

	uint8_t s_ascii_tmp[3];

	CommTxChar(COM9, 0x02);
	for (int i = 0; i < s_raw[0]; i++) {
		byte2hexasc(s_raw[i], (char *)s_ascii_tmp);//Byte2Hex(s_raw[i], (char *)s_ascii_tmp);
		CommTxChar(COM9, s_ascii_tmp[0]);
		CommTxChar(COM9, s_ascii_tmp[1]);
	}
	CommTxChar(COM9, 0x03);


	// Bei ACK und NAK wird keine Antwort erwartet
	if (cmd != FT_CMD_ACK && cmd != FT_CMD_NAK) {
		NO_INTERRUPTS {
			ft.NoReceiveFromFT_Count = 0;			// Ab jetzt auf Antwort warten
			print_receive_timeout_in_next_iteration = false;
		}
	}
	ft.TimerCntFrontEnd = 0;
	ft.SendFTFlag &= UPDATE_TIME;			// Update senden nicht zuruecksetzen. Kann irgendwann demnaechst gesendet werden.
	return true;
}

/**
 * \brief Berechnet die Checksumme eines FT-Telgramms
 *
 * \param Arr Zeiger auf das Array, fuer das eine Checksumme berechnet werden soll
 * \param Len Laenge des Arrays
 * \param is_rx true, wenn das Telegramm empfangen wurde, sonst false
 *
 * \return Checksumme
 *
 * \details Wegen eines Implementierungsfehlers im Frontend muss hier zwischen Empfang und
 * Senden unterschieden werden.
 * Beim Empfangen besteht die Checksumme aus einem XOR ueber alle Bytes des Telegramms.
 * Beim Senden muss jedes Byte zweimal beachtet werden. Die oberen 4 bits werden nach unten
 * geschoben und mit der Checksumme verodert. Anschliessend werden die unteren 4 bits mit der
 * Checksumme verodert.
 *
 * Nicht schoen, aber da bereits einige Frontends im Umlauf sind, ist das das kleinste Uebel.
 */
int Get_ArrBCC(uint8_t Arr[], uint16_t Len, bool is_rx) { // Block Check Summe berechnen
	int bcc = 0;
	int i = 0;
	if (is_rx) {
		while(i < Len) {
			bcc = bcc ^ *Arr++;
			i++;
		}
	} else {
		uint8_t wrong_byte = 0;
		while (i < Len) {
			uint8_t byte = Arr[i];
			wrong_byte = (byte >> 4) & 0x0F;
			bcc = bcc ^ wrong_byte;
			//wrong_byte *= 10;

			wrong_byte = (byte & 0x0F);		// Hex eins zu eins in dec
			bcc = bcc ^ wrong_byte;
			i++;
		};
	}
	return bcc;
}

/**
 * \brief Gibt Informationen zum Frontend / zu den Frontends aus
 *
 * \details Gibt folgende Informationen zum Frontend ueber printDbgLevel (DebugAlways) aus:
 * - Art des Frontends
 * - Uptime (des / der Frontends und) des SM4s
 * - Anzahl der nicht synchronen LED-Stati seit dem letzten Boot
 *
 */
void printFrontendInfo(void) {
	if (myDevice == devNo) {
		printDbgLevel(DebugAlways,    "Kein Frontend vorhanden", "");
		return;
	} else if (myDevice == devFBF_C) {
		printDbgLevelInt(DebugAlways, "FBF-C-Frontend        v", ft.fat_version, 2);
	} else if (myDevice == devSIT_FT) {
		printDbgLevelInt(DebugAlways, "SIT-Frontend          v", ft.fbf_version, 2);
	} else if (myDevice == devWA_FT) {
		printDbgLevelInt(DebugAlways, "WebAccessor-Frontend  v", ft.fbf_version, 2);
	} else if (myDevice == devFAT_FT) {
		printDbgLevelInt(DebugAlways, "FAT-Frontend          v", ft.fat_version, 2);
	} else if (myDevice == devFBF_FT) {
		printDbgLevelInt(DebugAlways, "FBF-Frontend          v", ft.fbf_version, 2);
	} else if (myDevice == devFBT_FT) {
#ifdef deviceBWA
		printDbgLevel(DebugAlways,    "FAT/BF-Kombi-Frontend(BWA)", "");
		printDbgLevelInt(DebugAlways, "FAT-Frontend          v", ft.fat_version, 2);
		printDbgLevelInt(DebugAlways, "BF-Frontend           v", ft.fbf_version, 2);
#else
		printDbgLevel(DebugAlways,    "FAT/FBF-Kombi-Frontend ", "");
		printDbgLevelInt(DebugAlways, "FAT-Frontend          v", ft.fat_version, 2);
		printDbgLevelInt(DebugAlways, "FBF-Frontend          v", ft.fbf_version, 2);

#endif
	} else if (myDevice == devFBA_FT) {
		printDbgLevelInt(DebugAlways, "FBA-Frontend          v", ft.fbf_version, 2);
	} else {
		printDbgLevel(DebugAlways,    "Keine gültige FT-Kombi ", "");
		return;
	}

	if (myDevice == devFBT_FT) {
		if (ft.devices_seconds_up[devFAT_FT] < 300)
			printDbgLevelInt(DebugAlways,                     "FAT-Uptime [s]         ", ft.devices_seconds_up[devFAT_FT], 3);
		else if (ft.devices_seconds_up[devFAT_FT] < 600 * 60)
			printDbgLevelInt(DebugAlways,                     "FAT-Uptime [min]       ", ft.devices_seconds_up[devFAT_FT] / 60, 3);
		else
			printDbgLevelInt(DebugAlways,                     "FAT-Uptime [h]         ", ft.devices_seconds_up[devFAT_FT] / 60 / 60, 5);

		if (ft.devices_seconds_up[devFBF_FT] < 300)
			printDbgLevelInt(DebugAlways,                     "FBF-Uptime [s]         ", ft.devices_seconds_up[devFBF_FT], 3);
		else if (ft.devices_seconds_up[devFBF_FT] < 600 * 60)
			printDbgLevelInt(DebugAlways,                     "FBF-Uptime [min]       ", ft.devices_seconds_up[devFBF_FT] / 60, 3);
		else
			printDbgLevelInt(DebugAlways,                     "FBF-Uptime [h]         ", ft.devices_seconds_up[devFBF_FT] / 60 / 60, 5);
	} else {
		if (ft.devices_seconds_up[myDevice] < 300)
			printDbgLevelInt(DebugAlways,                     "Frontend-Uptime [s]    ", ft.devices_seconds_up[myDevice], 3);
		else if (ft.devices_seconds_up[myDevice] < 600 * 60)
			printDbgLevelInt(DebugAlways,                     "Frontend-Uptime [min]  ", ft.devices_seconds_up[myDevice] / 60, 3);
		else
			printDbgLevelInt(DebugAlways,                     "Frontend-Uptime [h]    ", ft.devices_seconds_up[myDevice] / 60 / 60, 5);
	}
	printDbgLevelInt(DebugAlways,                         "FT-LED Diffzähler      ", ft.led_out_of_sync_ctr, 5);

}


/**
 * \brief Erstellt Debug-Ausgaben fuer ein FT-Kommando
 *
 * \param szCmd Hexdaten, beginnend mit der Laenge des Telegramms
 * \param Caption Text, der vor den Hexdaten ausgegeben wird
 * Bsp.: SET   > SM4 -> SM4: LED tx. Falsches El. B<
 * Neu:  DBG7201 SETLED  > SM4 -> SM4: LED tx. Falsches El. >0BH<<
 */
void DbgFT_data(char* szCmd, char* Caption)
{
	// Nix auszugeben, schnell weg
	if (!Debug.on)
		return;

	uint8_t myTarget;
	uint8_t mySource;
	uint8_t myFTdevice;
	uint8_t myCmd;
	uint8_t myElement;
	uint8_t myState;
	static char szDebug[350];
	char szZahl[3]={0,0,0};

	t_DebugLevel level = DebugFrontendInfo;

	// MS240207: raus, sonst werden Fehler auch nicht angezeigt. Zu viel Overhead? if (!isDebugLevel(DebugFtIf)) 	{ return; }   //Kein Debug fuer FT Kommunikation

	memset(szDebug, 0, sizeof(szDebug));

	myTarget = szCmd[1];
	mySource = szCmd[2];
	myFTdevice = myTarget == devSM4 ? mySource : myTarget;

	// Von
	strcat(szDebug," ");
	if (mySource <= DEV_MAX) {
		strcat(szDebug, s_devices[mySource]);
	} else {
		itoa(mySource, szZahl, 16);
		strcat(szDebug, "Falsches Gerät ");
		strcat(szDebug, szZahl);
		level = DebugError;
	}
	strcat(szDebug," -> ");


	// An
	if (myTarget <= DEV_MAX) {
		strcat(szDebug, s_devices[myTarget]);
	} else {
		itoa(myTarget, szZahl, 16);
		strcat(szDebug, "Falsches Gerät ");
		strcat(szDebug, szZahl);
		level = DebugError;
	}

	strcat(szDebug,": ");
	myCmd = szCmd[3];
	if (myCmd <= FT_CMD_MAX && s_FT_CMDs[myCmd] != NULL) {
		strcat(szDebug, s_FT_CMDs[myCmd]);
	} else {
		itoa(myCmd, szZahl, 16);
		strcat(szDebug, "Falsches CMD ");
		strcat(szDebug, szZahl);
		level = DebugError;
	}
	strcat(szDebug, ". ");

	if (myCmd == FT_CMD_Version && mySource != devSM4) {
		level = DebugAlways;
		itoa(szCmd[4], szZahl, 10);
		strcat(szDebug, szZahl);
	}

	if (myCmd == FT_CMD_SetLED || myCmd == FT_CMD_GetKey) {
		uint8_t max_led;
		uint8_t max_key;
		switch (myFTdevice) {
			case devFAT_FT:
				max_led = LED_FAT_MAX;
				max_key = KEY_FAT_MAX;
				break;
			case devFBF_FT:
				max_led = LED_FBF_MAX;
				max_key = KEY_FBF_MAX;
				break;
			case devFBF_C:
				max_led = LED_FBFC_MAX;
				max_key = KEY_FBFC_MAX;
				break;
			case devSIT_FT:
			case devWA_FT:
				max_led = LED_SIT_MAX;
				max_key = KEY_SIT_MAX;
				break;
			case devFBA_FT:
				max_led = LED_FBA_MAX;
				max_key = KEY_FBA_MAX;
			break;
			default:
				max_led = 0;
				max_key = 0;
				break;
		}

		myElement = szCmd[4];
		myState   = szCmd[5];

		if (myCmd == FT_CMD_SetLED && myElement <= max_led) {
			strcat(szDebug, s_FT_LEDs[myFTdevice][myElement]);
			if (myState <= FT_LED_STATES_MAX) {
				strcat(szDebug, " ");
				strcat(szDebug, s_FT_LED_STATES[myState]);
			} else {
				itoa(myState, szZahl, 16);
				strcat(szDebug, " Fehlerh. Stat. ");
				strcat(szDebug, szZahl);
				level = DebugError;
			}

		} else if (myCmd == FT_CMD_GetKey && myElement <= max_key) {
			strcat(szDebug, s_FT_KEYs[myFTdevice][myElement]);
			if (myState == 1) {
				strcat(szDebug, " SET");
			} else if (myState == 0) {
				strcat(szDebug, " RESET");
			} else {
				itoa(myState, szZahl, 16);
				strcat(szDebug, " Fehlerh. Stat. ");
				strcat(szDebug, szZahl);
				level = DebugError;
			}
		} else {
			char szFormat[40] = "Falsches El. >%02XH<";	// Beispiel Falsches El. >0x0B<
			char szVal[40];
			sprintf(szVal,szFormat,myElement);					// DM240216 sprintf fuer die Umwandlung benutzen
			strcat(szDebug, szVal);
			level = DebugError;
		}
	} else if (myCmd == FT_CMD_SetAll) {
		for (int i = 0; i < 16; i++) {
			if (szCmd[4 + i] == 0xFF)
				continue;
			strcat(szDebug, s_FT_LEDs[myFTdevice][i + 1]);
			strcat(szDebug, ": ");
			strcat(szDebug, s_FT_LED_STATES[szCmd[4 + i]]);
			strcat(szDebug, ", ");
		}		
	} else if (myCmd == FT_CMD_GetAll) {
		for (int i = 0; i < 16; i++) {
			if (szCmd[4 + i] == 0xFF)
				continue;
			strcat(szDebug, s_FT_LEDs[myFTdevice][i + 1]);
			strcat(szDebug, ": ");
			// invertiert
			if (szCmd[4 + i] == 0 && (i + 1) != LED_HGB)
				strcat(szDebug, s_FT_LED_STATES[1]);
			else if (szCmd[4 + i] == 1 && (i + 1) != LED_HGB)
				strcat(szDebug, s_FT_LED_STATES[0]);
			else
				strcat(szDebug, s_FT_LED_STATES[szCmd[4 + i]]);
			strcat(szDebug, ", ");
		}
		for (int i = 0; i < 4; i++) {
			if (szCmd[20 + i] == 0xFF)
				continue;
			strcat(szDebug, "DIP: ");
			strcat(szDebug, s_FT_LED_STATES[szCmd[20 + i]]);
			strcat(szDebug, ", ");
		}
	}
	szDebug[349] = '\0';
	printDbgLevel(level, Caption, szDebug);
	return;
}

/**
 * \brief Setzt den Sollstatus einer LED.
 *
 * \param Target Zielgeraet
 * \param LedId ID der LED (nach den enum-Werten in frontend.h)
 * \param LedState Sollstatus der LED
 */
#ifdef VERBOSE_DEBUG_FT_SET_LED //Ausgabe woher FT_Set_LED() aufgerufen - aber nicht ausfuehren
void FT_Set_LED_Dbg(Tdevice Target, uint8_t LedId, zus_t LedState, const char *file, const char *func, int line) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "FT_Set_LED: %s. Aufgerufen von %s:%d in Funktion %s mit Zustand %s", s_FT_LEDs[Target][LedId], file, line, func, s_FT_LED_STATES[LedState]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");

#else
void FT_Set_LED(Tdevice Target, uint8_t LedId, zus_t LedState) {//allgem. Fkt zum schalten einer LED
#endif
	//SH260929 Funktion gekuerzt bzw. Abbrueche cERR zusammengefasst
	/*
	//			  					0     1     2      3     4     5    6
	//                 LNG   TAR   SOR    CMD   LED  STAT   CS
	char szCmd[7] = { 0x07, 0x01 ,0x00, 0x03, 0x01, 0x00, 0x00 };//LED nur fuer Debug
	szCmd[01] = Target;				// siehe utils.h   		devFAT_FT => 01,  devFBF_FT => 02, ....
	szCmd[04] = LedId;				// siehe Frontend.h		LED_FAT_KeyUp => 01, ...
	szCmd[05] = LedState;			// siehe moduldata.h 	tLED_OFF => 00, tLED_ON => 01, ...
	*/
#ifdef deviceBWA//bei BWA: BF -> gibts manche LEDs/Tasten nicht -> immer aus  //SH240508
	if( (Target== devFBF_FT) &&
		( (LedId==LED_FBF_KeyUEab) || (LedId==LED_FBF_KeyBFSab) || (LedId==LED_FBF_LAausg) || (LedId==LED_FBF_UEAb)
			|| (LedId==LED_FBF_UEausg) || (LedId==LED_FBF_BFSab) || (LedId==LED_FBF_UEAb) || (LedId==LED_FBF_AkustikAb) ))
	LedState=tLED_OFF;
#endif
	uint8_t cERR=0;
	level_t current_ebene = get_current_ebene();


//Fehlerbetrachtung alt:
/*
	if (Target == devFBT_FT) {
		//CommTxString(COM1, "\tERR1124 FT_Set_LED FBT als Gerät gegeben");//
		printDbgLevel(DebugError, "ERR1124 FT_Set_LED ", "FBT als Gerät gegeben");
		return;
	}

	if(LedState==tDUMMY)
		LedState=tLED_OFF;//SH240513 wenn Dummy->off(auch zwischenspeichern)

	// Soll ungleich ist
	if (ft.leds[Target][LedId].soll != ft.leds[Target][LedId].ist)
		nop();//DbgFT_data(szCmd, "DBG7201 SETLED");			// Debug Ausgabe
	// Soll gleich ist gleich neuer Status
	else if (ft.leds[Target][LedId].ist == LedState)
	{
		// TODO +++ Nicht ausgeben. Sonst sehr, sehr oft diese Ausgabe, falls Debug FT DbgFT_data(szCmd, "DBG7202 LED schon gesetzt");
		return;
	}
	// Soll gleich ist ungleich neuer Status -> setzen
	else
		nop();//DbgFT_data(szCmd, "DBG7203 SETLED");

	if (Target == devNo) // Geraet ist nicht aktiv
		return;

	//Geraet nicht angeschlossen
	if ((Target != myDevice && myDevice != devFBT_FT) || (myDevice == devFBT_FT && Target != devFBF_FT && Target != devFAT_FT)) {
		printDbgLevel(DebugError, "DBG8390 FT_Set_LED not con. Gerät  ", (char *)s_devices[Target]);
		printDbgLevel(DebugError, "DBG8390 FT_Set_LED not con. LED ID ", (char *)s_FT_LEDs[Target][LedId]);
		return;
	}
*/

	//Fehler:
	if(Target == devFBT_FT)																																																			cERR=1;//FBT als Geraet angegeben -> =FAT+FBF
	if(LedState==tDUMMY)																																																				LedState=tLED_OFF;//SH240513 wenn Dummy->off(auch zwischenspeichern)
	/*SH261006 raus: evtl noch nicht in .stored?! -> ruecksichern nach Lampentest/MakeLightshow()
	if( (ft.leds[Target][LedId].soll == ft.leds[Target][LedId].ist) && (ft.leds[Target][LedId].ist == LedState) )								return;//LED ist schon so: zu oft = keine Ausgabe (nur soll==ist: weiter und uebernehmen...)
	*/
	if(Target == devNo) 																																																				cERR=3;// Geraet ist nicht aktiv
	if ((Target != myDevice && myDevice != devFBT_FT) || (myDevice == devFBT_FT && Target != devFBF_FT && Target != devFAT_FT))	cERR=4; //Geraet nicht angeschlossen
	//if (current_ebene == lvl_lampentest || current_ebene == lvl_dispfatinformation)																							cERR=5;//fuer temporaere ZUstaende(Tests) gibts nun FT_Set_LED_temp!!
	if(cERR)
	{
		printDbgLevelInt(DebugError, "ERR0815 FT_Set_LED:", cERR, 1);
		//CommTxString(COM1, "\tERROR FT_Set_LED():");CommTxChar(COM1, cERR); //
		return;
	}

	//fuer Lampentest zwischenspeichern (wird an ganz vielen verschiedenen Stellen gesetzt, darum hier einfacher)
	// HGB-LED wird immer zwischengespeichert, da waehrend Lampentest und DispFatInformation immer an
	ft.leds[Target][LedId].stored = LedState;	//kann immer weil nun sep Fuktion bei Lampentest
	ft.leds[Target][LedId].soll = LedState;		//neuer Zustand
}

void FT_Set_LED_temp(Tdevice Target, uint8_t LedId, zus_t LedState) //temporaer schalten einer LED bei Lampentest oder MakeLightshow(): nicht in ft.leds.stored uebernehmen = nur jetzt kurz!
{
#ifdef deviceBWA//bei BWA: BF -> gibts manche LEDs/Tasten nicht -> immer aus  //SH240508
	if( (Target== devFBF_FT) &&
		( (LedId==LED_FBF_KeyUEab) || (LedId==LED_FBF_KeyBFSab) || (LedId==LED_FBF_LAausg) || (LedId==LED_FBF_UEAb)
			|| (LedId==LED_FBF_UEausg) || (LedId==LED_FBF_BFSab) || (LedId==LED_FBF_UEAb) || (LedId==LED_FBF_AkustikAb) ))
	LedState=tLED_OFF;
#endif
	uint8_t cERR=0;

	//if(mainLoopCount && Target==devFBF_FT)CommTxString(COM1, "\tFT_Set_LED_temp: ");//
	//Fehler:
	if(Target == devFBT_FT)																																																			cERR=1;//FBT als Geraet angegeben -> =FAT+FBF
	if(LedState==tDUMMY)																																																				LedState=tLED_OFF;//SH240513 wenn Dummy->off(auch zwischenspeichern)
	//if( (ft.leds[Target][LedId].ist == LedState) || (ft.leds[Target][LedId].soll == ft.leds[Target][LedId].ist) )								cERR=2;//LED ist schon so
	if(Target == devNo) 																																																				cERR=3;// Geraet ist nicht aktiv
	if((Target != myDevice && myDevice != devFBT_FT) || (myDevice == devFBT_FT && Target != devFBF_FT && Target != devFAT_FT))	cERR=4; //Geraet nicht angeschlossen
	if(cERR)
	{
		printDbgLevelInt(DebugError, "ERR0815 FT_Set_LED_temp():", cERR, 1);
		//CommTxString(COM1, " Error:");CommTxChar(COM1, cERR); //
		return;
	}

	//ft.leds[Target][LedId].stored = LedState; im Fall Lampentest / ShowLightshow eben nicht!
	ft.leds[Target][LedId].soll = LedState;
}


//-------------------------------------------------------------------------------------------------------------------

// RAW Daten fuer LED Ansteuerung
//										0     1     2      3     4     5 	   6
//                  LNG   TAR   SOR    CMD   LED  STAT    CS
//char szCmd[7] = { 0x07, 0x01 ,0x00, 0x03, 0x01, 0x00, 0x00 };

//Aufbereiteter String wird uebertragen
//														  0		  1		 2		 3		4			 5     6 		 5     6      7    8     9   10    11     12   13
//														STX		  7 Bytes  Ziel  FAT    Von   SM4   CMD   LED  Taste   UP   LED  AUS	 CS     04  ETX
//									    		 0x02        0x07        0x01        0x00        0x03        0x01        0x00        0x04  0x03
//char szLedCmd[20]      = { 0x02, 0x30, 0x37, 0x30, 0x31, 0x30, 0x30, 0x30, 0x33, 0x30, 0x31, 0x30, 0x30, 0x30, 0x34, 0x03 };

/**
 * \brief Wenn Zielgeraet eines Telegramms nicht angeschlossen ist
 *
 * \param device Zielgeraet
 *
 * \details
 * Sollte nicht aufgerufen werden. Kann vermutlich irgendwann weg. Kommandos an unbekannte Geraete
 * sollten schon vorher abgefangen werden.
 */
void deviceNotConnected(Tdevice device)			//Ausgabe wenn SM4=FAT/FBF aber FBF_FT nicht angeschlossen
{
	static uint16_t errCount = 0;							//DM260317 Im Fehlerfall viel zu viele Debug Ausgaben
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "§ DBG8400 Kein Gerät %s", s_devices[device]);

	if (ft.current_led.p_led) {
		strcat(dbg_msg," für LED ");
		ft.current_led.p_led->ist = ft.current_led.p_led->soll;
		strcat(dbg_msg, s_FT_LEDs[device][ft.current_led.p_led - ft.leds[device]]);
	} else if (ft.current_led.p_all_leds) {
		strcat(dbg_msg, " für alle LEDs");
		for (int i = 0; i < sizeof(ft.leds[ft.current_led.target]) / sizeof(ft.leds[ft.current_led.target][0]); i++) {
			ft.leds[ft.current_led.target][i].ist = ft.leds[ft.current_led.target][i].soll;
		}
	}

	errCount++;
	if (errCount == 60000) {
		errCount = 0;
		printDbgLevel(DebugError, dbg_msg, "");
	}
	ft.current_led.p_led = NULL;
	ft.current_led.p_all_leds = NULL;
	ft.current_led.target = devNo;
	ft.current_led.repcount = 0;
}


/**
 * \brief Markiert ein ACK oder NAK als zu senden.
 *
 * \param cTarget Zieladresse
 * \param cAckNak CMD ACK oder NAK
 *
 * \return true, wenn das ACK oder NAK markiert wurde, sonst false
 *
 */
bool FT_PrepareAckNak(Tdevice cTarget, enum FT_CMDs cAckNak)//SH220623 NAK oder ACK in next ProcessFT() senden //SH220808
{
	//SH220808 nun nur Byte gesetzt und in naechsten ProcessFT() gesendet sonst Kollision/Schmutzzeichen weil senden aus Interrupt
	uint8_t i=0;
	for(i=0;i<3;i++)
	{
		if(ft.AckNak[i].cmd == FT_CMD_DUMMY)//frei
		{
			// TODO +++ Testen ob das jemals vorkommt. Wenn nicht, dann aus Array nur ein Wert machen
			if (i > 0)
				printDbgLevelInt(DebugAlways, "Eine Stelle nicht 0 war innerhalb AckNak frei ", i, 2);

			ft.AckNak[i].Target = cTarget;
			ft.AckNak[i].cmd = cAckNak;//zu senden
			return true;
		}
	}
	return false;
}

/**
 * \brief Sendet ein ACK oder NAK, falls eines gesendet werden soll und genuegend Zeit vergangen ist
 *
 * \return true, wenn ein ACK oder NAK gesendet wurde, sonst false
 *
 * \details
 * Wenn das Flag \see ACKDELAY von \see ft.SendFTFlag noch nicht gesetzt ist, wird nichts gesendet.
 * Ansonsten wird ein ACK oder NAK gesendet, falls eines in \see ft.AckNak als zu senden markiert ist.
 */
bool FT_ProcessAckNak(void)// NAK oder ACK senden nur aus ProcessFT() //SH220808
{
	uint8_t ActiveAckNak=0;

	if (0 == (ft.SendFTFlag & ACK_TIME))		// (Noch) kein ACK oder NAK senden
		return false;

	//SH220808 ACK oder NAK zu senden?
	for(ActiveAckNak=0; ActiveAckNak<3; ActiveAckNak++)
	{
		if (ft.AckNak[ActiveAckNak].cmd != FT_CMD_DUMMY)	//zu senden
			break;
	}
	if(ActiveAckNak == 3) {
		return false;		// nix zu senden
	}

	// Geraet ist nicht aktiv
	if (ft.AckNak[ActiveAckNak].Target == devNo)
	{
		ft.AckNak[ActiveAckNak].cmd = FT_CMD_DUMMY;
		return false;
	}

	bool success = FT_Write_CMD(ft.AckNak[ActiveAckNak].cmd, ft.AckNak[ActiveAckNak].Target);

	ft.AckNak[ActiveAckNak].cmd = FT_CMD_DUMMY;//abgearbeitet SH220808
	ft.AckNak[ActiveAckNak].Target = devNo;

	return success;
}


void InitFBF_C(void)//leer
{
}

void dbgErrFt(char *name) {
	static uint16_t errCount = 0;							//DM260317 Im Fehlerfall viel zu viele Debug Ausgaben
	errCount++;
	if (errCount == 1000) {
		errCount = 0;
		printDbgLevel(DebugError, name,"ON");
	}
}


/**
 * \brief Sendet ggf. einen Poll oder eine Update-Anfrage an ein Frontend und setzt ggf. eine Stoerung,
 * wenn oft genug keine Antwort kam.
 *
 * \details
 * Wenn das Flag \see POLLTIME von \see ft.SendFTFlag noch nicht gesetzt ist, wird nichts gesendet.
 * Wenn das Flag gesendet ist und das Flag \see UPDATE_TIME gesetzt ist, wird ein Update gesendet.
 * Ansonsten wird ein Poll gesendet.
 * Wenn auf zehn Polls keine Antwort kam, wird eine Stoerung gesetzt.
 *
 * Wird zyklisch in \see ProcessFT() aufgerufen.
 */
void FT_Polling(void)
{
	static bool PollFirst = false; 					//SH220801 Geraete abwechseltd pollen
	static bool sent_first_update = false;	// Bei zwei Geraeten unterscheiden, ob das erste Update schon gesendet wurde

	// Zeit, Poll zu senden (oder ggf. Updateanfrage)
	if (ft.SendFTFlag & POLL_TIME)		//SH220728
	{
		enum FT_CMDs cmd = FT_CMD_Poll;

		level_t current_ebene = get_current_ebene();
		// Wenn POLLTIME und UPDATE_TIME: Zeit, die LEDs zu synchronisieren
		if ((ft.SendFTFlag & UPDATE_TIME) && current_ebene != lvl_lampentest && current_ebene != lvl_dispfatinformation) {
			cmd = FT_CMD_Update;
			// Wenn FATFBF, dann erst zuruecksetzen, wenn beide gefragt wurden
			if ((myDevice == devFBT_FT) && sent_first_update) {
				ft.SendFTFlag &= ~UPDATE_TIME;
				sent_first_update = false;
			} else if (myDevice == devFBT_FT) {
				sent_first_update = true;
			} else {
				ft.SendFTFlag &= ~UPDATE_TIME;
			}
		}

		// FAT + FBF
		if (myDevice == devFBT_FT)//abwechselnd SH220801
		{
			if (!PollFirst)
			{
				FT_Write_CMD(cmd, devFAT_FT);
				ft.poll_without_reply_ctr.FAT++;
				if (ft.poll_without_reply_ctr.FAT > 10)
				{
					GetSetResetIFStatus(SET_STATUS, ERR_FT_FAT);
					if (ft.poll_without_reply_ctr.FAT == 40)
					{
						ft.poll_without_reply_ctr.FAT = 10;
						printDbgLevel(DebugError, "DBG7620 ERR_FT_FAT ","ON");
					}
				}
				else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FAT)
					GetSetResetIFStatus(RESET_STATUS, ERR_FT_FAT);
				PollFirst = true;
			} else {
				FT_Write_CMD(cmd, devFBF_FT);
				ft.poll_without_reply_ctr.FBF++;
				if (ft.poll_without_reply_ctr.FBF > 10) {
					GetSetResetIFStatus(SET_STATUS, ERR_FT_FBF);
					if (ft.poll_without_reply_ctr.FBF == 40) {
						ft.poll_without_reply_ctr.FBF = 10;
						printDbgLevel(DebugError, "DBG7620 ERR_FT_FBF ","ON");
					}
				} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FBF) {
					GetSetResetIFStatus(RESET_STATUS, ERR_FT_FBF);
				}
				PollFirst = false;
			}
		// nur FAT
		} else if (myDevice == devFAT_FT) {

			ft.poll_without_reply_ctr.FAT++;
			if (ft.poll_without_reply_ctr.FAT > 10) {
				GetSetResetIFStatus(SET_STATUS, ERR_FT_FAT);
				if (ft.poll_without_reply_ctr.FAT == 40) {
					ft.poll_without_reply_ctr.FAT = 10;
					printDbgLevel(DebugError, "DBG7620 ERR_FT_FAT ","ON");
				}
			} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FAT) {
				GetSetResetIFStatus(RESET_STATUS, ERR_FT_FAT);
			}
			FT_Write_CMD(cmd, devFAT_FT);
		// nur FBF
		} else if (myDevice == devFBF_FT) {
			ft.poll_without_reply_ctr.FBF++;
			if (ft.poll_without_reply_ctr.FBF > 10) {
				ft.poll_without_reply_ctr.FBF = 10;
				GetSetResetIFStatus(SET_STATUS, ERR_FT_FBF);
				printDbgLevel(DebugError, "DBG7620 ERR_FT_FBF ","ON");
			} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FBF) {
				GetSetResetIFStatus(RESET_STATUS, ERR_FT_FBF);
			}
			FT_Write_CMD(cmd, devFBF_FT);
		// FBF-C
		} else if (myDevice == devFBF_C) {
			ft.poll_without_reply_ctr.FBFC++;
			if (ft.poll_without_reply_ctr.FBFC > 10)
			{
				GetSetResetIFStatus(SET_STATUS, ERR_FT_FBFC);
				if (ft.poll_without_reply_ctr.FBFC == 40)
				{
					ft.poll_without_reply_ctr.FBFC = 10;
					printDbgLevel(DebugError, "DBG7620 ERR_FT_FBFC ","ON");
				}
			} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FBFC) {
				GetSetResetIFStatus(RESET_STATUS, ERR_FT_FBFC);
			}
			FT_Write_CMD(cmd, devFBF_C);
		// SIT
		} else if( (myDevice == devSIT_FT) || (myDevice == devWA_FT) ) {
			ft.poll_without_reply_ctr.SIT++;
			if (ft.poll_without_reply_ctr.SIT > 10) {
				GetSetResetIFStatus(SET_STATUS, ERR_FT_SIT);
				if (ft.poll_without_reply_ctr.SIT == 40) {
					ft.poll_without_reply_ctr.SIT = 10;
					dbgErrFt("§ DBG7620 ERR_FT_SIT ");
					//DM260317					printDbgLevel(DebugError, "DBG7620 ERR_FT_SIT ","ON");
				}
			} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_SIT) {
				GetSetResetIFStatus(RESET_STATUS, ERR_FT_SIT);
			}
			FT_Write_CMD(cmd, devSIT_FT);
		// FBA
		} else if (myDevice == devFBA_FT) {
			ft.poll_without_reply_ctr.FBA++;
			if (ft.poll_without_reply_ctr.FBA > 10) {
				GetSetResetIFStatus(SET_STATUS, ERR_FT_FBA);		// keine Verbindung FBA
				if (ft.poll_without_reply_ctr.FBA == 40) {
					ft.poll_without_reply_ctr.FBA = 10;
					printDbgLevel(DebugError, "DBG7620 ERR_FT_FBA ", "ON");
				}
			} else if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_FT_FBA) {
				GetSetResetIFStatus(RESET_STATUS, ERR_FT_FBA);		// Verbindung FBA wieder da
			}
			FT_Write_CMD(cmd, devFBA_FT);
		}
	}
}


/**
 * \brief FT-Empfangsbuffer zuruecksetzen
 *
 * \details
 * Wird aufgerufen, wenn zu lange keine Antwort vom Frontend kam
 * und nachdem ein Telegramm ausgewertet wurde.
 */
void ClearFT_Data(void) // Empfangspuffer Initialisieren
{
	memset(ft.ReceiveFromFT_Data,0,sizeof(ft.ReceiveFromFT_Data));
	ft.ReceiveFromFT_idx = 0;
	NO_INTERRUPTS {
		ft.NoReceiveFromFT_Count = NOT_WAITING_FOR_REPLY;			// MS240222: von 0 auf 0xFF, da nicht auf Antwort gewartet wird
		print_receive_timeout_in_next_iteration = false;
	}
}

/**
 * \brief Setzt gesendete LEDs auf den tatsaechlich gesendeten Status und setzt
 * die zu sendende LED (bzw. die zu sendenden LEDs) zurueck.
 *
 * \details
 * Aufgerufen, wenn ein Versionstelegramm, ein ACK, eine Taste
 * oder alle LEDs empfangen wurde.
 */
void LedSendOK()
{
	// eine LED erfolgreich gesendet -> Ist auf den gesendeten Zustand
	if (ft.current_led.p_led) {
		ft.current_led.p_led->ist = ft.current_led.sent_state;
	// alle LEDs erfolgreich gesendet -> Alle LEDs Ist auf all_leds
	} else if (ft.current_led.p_all_leds) {
		for (int i = 0; i < sizeof(ft.all_leds_buf) / sizeof(ft.all_leds_buf[0]) - 1; i++) {
			// auf all_leds setzen, nicht leds.soll, da zwischendurch evtl. neue LEDs gesetzt
			ft.leds[ft.current_led.target][i + 1].ist = (zus_t)ft.all_leds_buf[i];
		}
	}
	ft.current_led.target = devNo;
	ft.current_led.repcount = 0;
	ft.current_led.p_led = NULL;
	ft.current_led.p_all_leds = NULL;
}



/**
 * \brief Empfangenes Datagramm pruefen / verarbeiten / Antwort veranlassen
 */
void AuswertFTData(void)
{
	int Anz;
	char  tempStr[3]={0,0,0};	// Zum Umwandeln des Strings in den RAW String
	uint8_t szCmdRaw[30];			// 30 Byte, da Nachricht mit allen LEDs und DIPs empfangen recht lang ist (25 Raw-Bytes ohne STX und ETX)
	int i=0;
	uint8_t Bcc=0;//SH220624
	Tdevice myTarget, mySource;
	enum FT_CMDs myCmd;

	/*! Hilfsstruktur zum Abfragen der FT-Version */
	static struct GetVersion {
		bool asked;						/*! Wurde Version schon gefragt? */
		uint8_t rx_ctr;				/*! Poll-Antworten zaehlen, da erst nach x Pollantworten nach Version gefragt wird (damit das SM4 sicher bereit fuer Antwort ist */
	} GetVer = {false, 0};

	// Raw Daten Initialisieren
	memset(szCmdRaw,0,sizeof(szCmdRaw));
	Anz = strlen(ft.ReceiveFromFT_Data);  // Anzahl Bytes ohne STX und ETX
	Anz = Anz - 2;
	Anz = Anz / 2;

	// Umwandeln des Strings in den RAW String
	for(i=0; i<Anz; i++)	{
		memcpy(tempStr,&ft.ReceiveFromFT_Data[1+i*2],2);
		tempStr[2]=0;//SH220530
		szCmdRaw[i] = (char) atoibf(tempStr,16);
	}

	myTarget = (Tdevice)szCmdRaw[1];
	mySource = (Tdevice)szCmdRaw[2];
	myCmd = (enum FT_CMDs)szCmdRaw[3];

	if (myCmd != FT_CMD_PollAnswer)
		DbgFT_data((char*)szCmdRaw, "DBG7204 READ  ");

	// ACK/NAK: Checksumme und Laenge ignorieren, sonst Endlosschleife
	if ((myCmd != FT_CMD_ACK) && (myCmd != FT_CMD_NAK))
	{
		// Len falsch
		if(szCmdRaw[0] != Anz)
		{
			printDbgLevelFormat(DebugError, "ERR9802 FT-Telegramm. Falsche Länge (ist0/istrx/soll): %i/%i\n", Anz, ft.ReceiveFromFT_idx, szCmdRaw[0]);
			for (i = 0; i < ft.ReceiveFromFT_idx; i++)
				printDbgLevelFormat(DebugError, "%02x ", ft.ReceiveFromFT_Data[i]);
			printDbgLevelFormat(DebugError, "\n");
			FT_PrepareAckNak(mySource, FT_CMD_NAK);//SH220623
			return;
		}

		//Check BCC	//SH220624
		Bcc = Get_ArrBCC(szCmdRaw, Anz-1, true);
		if(szCmdRaw[Anz-1] != Bcc)
		{
			printDbgLevelHex(DebugError, "ERR9804 Falsche CS BERECHNET ",Bcc);								//DM220902
			printDbgLevelHex(DebugError, "ERR9805              GELESEN ",szCmdRaw[Anz-1]);
			FT_PrepareAckNak(mySource, FT_CMD_NAK);//SH220623
			//CommTxString(COM1, "\tBCC ERR(ist,soll,Data:");CommTxChar(COM1, Anz-1);CommTxChar(COM1, Bcc);CommTxChar(COM1, szCmdRaw[Anz-1]);for(i=0;i<10;i++)CommTxChar(COM1, szCmdRaw[i]);//
			return;
		}
	}

	// Sollte nie passieren!
	if(myTarget != devSM4) { printDbgLevelHex(DebugError, "DBG8500 Frontend CMD nicht an mich, sondern ",myTarget); return;}

	// Bei empfangenen Nachricht wird der Kommunikationsstoerungszaehler zurueckgesetzt
	if (myCmd == FT_CMD_GetKey || myCmd == FT_CMD_PollAnswer || myCmd == FT_CMD_FTRestart
			|| myCmd == FT_CMD_ACK || myCmd == FT_CMD_Version || myCmd == FT_CMD_GetAll) {
		switch (mySource) {
			case devFAT_FT:
				ft.poll_without_reply_ctr.FAT = 0;
				break;
			case devFBF_FT:
				ft.poll_without_reply_ctr.FBF = 0;
				break;
			case devSIT_FT:
				ft.poll_without_reply_ctr.SIT = 0;
				break;
			case devFBF_C:
				ft.poll_without_reply_ctr.FBFC = 0;
				break;
			case devFBA_FT:
				ft.poll_without_reply_ctr.FBA = 0;
				break;
		}	
	}

	//Auswertung CMD
	switch(myCmd)//SH220602
	{
		// Es handelt sich um eine Taste
		case FT_CMD_GetKey:
			FT_PrepareAckNak(mySource, FT_CMD_ACK);		// ACK zum Senden markieren

			LedSendOK();

			// Bei Tastendruck Licht an
			HGB_on(DO_TIMEOUT);

			// Eine Taste wurde losgelassen -> Sekundenanzeige im Display stoppen
			if (szCmdRaw[4] < DIP_START && !szCmdRaw[5])
				NO_INTERRUPTS { do_stop_second_counter = true; }

			// Taste verarbeiten
			switch(mySource)	{
				case devFAT_FT:
					Keyboard_FAT_FT(szCmdRaw[4], szCmdRaw[5]);
					break;
				case devFBF_FT:
					Keyboard_FBF_FT(szCmdRaw[4], szCmdRaw[5]);
					break;
				case devFBF_C:
					Keyboard_FBF_C(szCmdRaw[4], szCmdRaw[5]);
					break;
				case devSIT_FT:
					Keyboard_SIT_FT(szCmdRaw[4], szCmdRaw[5]);
					break;
				case devFBA_FT:
					Keyboard_FBA_FT(szCmdRaw[4], szCmdRaw[5]);
					break;
			}
		break;
		// Pollantwort -> nix tun
		case FT_CMD_PollAnswer:
			break;
		// ACK: ggf. nach Version fragen und ggf. gesendete LED(s) als erfolgreich gesendet verarbeiten
		case FT_CMD_ACK 	:	//	06 ACK
			LedSendOK();
			if (!GetVer.asked) {
				GetVer.rx_ctr++;
				// MS240319: Direkt nach Version fragen
				if (GetVer.rx_ctr > 0) {
					GetVer.asked = true;
					delay_ms(2);			// aktives warten nicht gut, aber sollte max. einmal passieren.
					if(myDevice == devFAT_FT)
						FT_Write_CMD(FT_CMD_Version, myDevice);
					else if (myDevice == devFBT_FT)
						FT_Write_CMD(FT_CMD_Version, devFAT_FT);
					if(myDevice == devFBF_C)
						FT_Write_CMD(FT_CMD_Version, myDevice);
					if(myDevice == devFBF_FT)
						FT_Write_CMD(FT_CMD_Version, myDevice);
					if(myDevice == devSIT_FT)
						FT_Write_CMD(FT_CMD_Version, myDevice);
					if(myDevice == devWA_FT)
						FT_Write_CMD(FT_CMD_Version, myDevice);
					if (myDevice == devFBA_FT)
						FT_Write_CMD(FT_CMD_Version, myDevice);
				}
			}
			break;
		// Text empfangen. Frontend-seitig nicht implementiert, wird nicht passieren
		case FT_CMD_StrReceive:
			FT_PrepareAckNak(mySource, FT_CMD_ACK);
			break;
		// FT-Version empfangen -> Version speichern, ggf. nach FBF-Version fragen und ggf. gesendete LED(s) als erfolgreich gesendet verarbeiten
		case FT_CMD_Version:
			LedSendOK();
			if(ft.fat_version == 0 && (mySource == myDevice || (mySource == devFAT_FT && myDevice == devFBT_FT)))
				ft.fat_version = szCmdRaw[4];//SH220624 erst devDisplay
			else if (mySource == myDevice || (myDevice == devFBT_FT && mySource == devFBF_FT))//FBF-C	// MS220929: Wenn (FBF) und (Version bereits erhalten), dann nicht nochmal fragen
				ft.fbf_version = szCmdRaw[4];//SH220624 dann devKeyboard

			FT_PrepareAckNak(mySource, FT_CMD_ACK);   // MS230817 hinzu

			if((myDevice == devFBT_FT) && (ft.fbf_version == 0)) {
				// Pfusch wegen aktivem Warten, aber passiert max. einmal (wenn FATFBF und FBF noch nicht nach Version gefragt). Deshalb direkt hier ACK senden.
				ft.SendFTFlag |= ACK_TIME;
				delay_ms(2);
				FT_ProcessAckNak();
				delay_ms(2);
				FT_Write_CMD(FT_CMD_Version, devFBF_FT);
			}

			break;
		// NAK empfangen -> Fehler ausgeben. Sonst nix tun. In 200ms wird nochmal gesendet
		case FT_CMD_NAK 			 	:	//		15 NAK
			printDbgLevel(DebugError, "DBG0002 FT receive"," NAK" );//SH220621
			if (ft.current_led.p_led || ft.current_led.p_all_leds)
				printDbgLevel(DebugError, "DBG0004 FT receive NAK von ", (char *)s_devices[mySource]);//SH220621
			break;
		// FT ist neugestartet -> ACK zum Senden markieren, Uptime zuruecksetzen und Display neu intialisieren, DispFatInformation durchlaufen und LEDs ruecksichern
		case FT_CMD_FTRestart:
			FT_PrepareAckNak(mySource, FT_CMD_ACK);
			ft.devices_seconds_up[mySource] = 0;
			// Neustartkommando in den ersten 20s ignorieren. DispFatInformation laeuft eh grad
			if (ft.devices_seconds_up[devSM4] < 20)
				break;
			InitDisp();
			// DispFatInformation zeitnah starten
			if (get_current_ebene() != lvl_dispfatinformation)
				special_state(special_dispfatinformation);
			break;
		// Alle LEDs und DIPs empfangen -> ACK zum Senden markieren, ggf. gesedete LED(s) als erfolgreich gesendet verarbeiten
		// und LEDs mit internen Stati verleichen und ggf. FT-LED-Zustand korrigieren
		case FT_CMD_GetAll:
			FT_PrepareAckNak(mySource, FT_CMD_ACK);
			level_t current_ebene = get_current_ebene();
			if (current_ebene == lvl_dispfatinformation || current_ebene == lvl_lampentest)
				CheckCurrentLEDStates(szCmdRaw, mySource);
			LedSendOK();
			break;
	}

}

/**
 * \brief Prueft ob die LED-States des FT mit den internen States uebereinstimmen und korrigiert ggf. die FT-LEDs.
 *
 * \param szCmd Empfangenes Datagramm
 * \param device Das Geraet, von dem das Datagramm stammt
 *
 * And Index 0 in \see szCmd ist das Laengenbyte. Die LEDs beginnen also an Index drei und dort steht der Wert
 * der LED 1. An-/Aus-Werte der LEDs kommen invertiert! (0 = An, 1 = Aus)!
 *
 * In der Funktion wird geprueft, ob die internen LED-States des FT mit den uebermittelten States uebereinstimmen.
 * Falls das nicht der Fall ist, wird die jeweilige LED des Frontends neu gesetzt.
 *
 * TODO: Hier koennten auch noch die DIP-Zustaende abgefragt werden
 */
void CheckCurrentLEDStates(uint8_t *szCmd, Tdevice device) {
	// Hier beginnen die LEDs (LED 1 steht an diesem Index)
	uint8_t *led_ptr = &szCmd[3];
	uint8_t idx = 1;
	while (true) {
		// Alle LEDs schon durch? Dann abbrechen
		switch (device) {
			case devFAT_FT:
				if (idx > LED_FAT_MAX)
					return;
				break;
			case devFBF_FT:
				if (idx > LED_FBF_MAX)
					return;
			break;
			case devFBF_C:
				if (idx > LED_FBFC_MAX)
					return;
			break;
			case devSIT_FT:
			case devWA_FT:
				if (idx > LED_SIT_MAX)
					return;
				break;
			case devFBA_FT:
				if (idx > LED_FBA_MAX)
					return;
				break;
			default:
				printDbgLevelHex(DebugError, "Unbekanntes Geraet in CheckCurrentLEDStates", device);
				return;
		}

		char debug_text[128] = { 0 };
		uint8_t led_at_idx = led_ptr[idx];	// An-/Aus-/Blink-Wert der LED

		// Keine LED an diesem Index
		if (led_at_idx == 0xFF) {
			idx++;
			continue;
		}
		// Alle LEDs sind invertiert, ausser HGB
		if (idx != LED_HGB) {
			if (led_at_idx == 0)
				led_at_idx = 1;
			else if (led_at_idx == 1)
				led_at_idx = 0;
		}

		if ((ft.leds[device][idx].ist != led_at_idx)){
			strcat(debug_text, s_devices[device]);
			strcat(debug_text, ", ");
			strcat(debug_text, s_FT_LEDs[device][idx]);
			debug_text[127] = '\0';
			printDbgLevel(DebugFrontendWarning, "LED-Status FT <-> SM4 nicht synchronisiert: ", debug_text);
			ft.led_out_of_sync_ctr++;
			FT_Set_LED(device, idx, ft.leds[device][idx].ist);
		}
		idx++;
	}
}

void ClearFT_ACK(void) // Kein ACK Telegram erhalten: aufgeben oder nochmal senden
{
	if (ft.current_led.p_led)
		printDbgLevel(DebugError, "DBG8420 LED konnte nicht gesetzt werden "
				, (char *)s_FT_LEDs[ft.current_led.target][ft.current_led.p_led - ft.leds[ft.current_led.target]]);
	else
		printDbgLevel(DebugError, "DBG8421 LEDs konnten nicht gesetzt werden ", (char *)s_devices[ft.current_led.target]);

	// eine LED nicht erfolgreich gesendet
	if (ft.current_led.p_led) {
		ft.current_led.p_led->ist = ft.current_led.p_led->soll;
	// alle LEDs nicht erfolgreich gesendet
	} else if (ft.current_led.p_all_leds) {
		for (int i = 0; i < sizeof(ft.leds[ft.current_led.target]) / sizeof(ft.leds[ft.current_led.target][0]); i++) {
			ft.leds[ft.current_led.target][i].ist =
					ft.leds[ft.current_led.target][i].soll;
		}
	}

	ft.current_led.target = devNo;
	ft.current_led.repcount = 0;
	ft.current_led.p_led = NULL;
	ft.current_led.p_all_leds = NULL;
	return;
}

// Empfang der Antwort dauert ca 20 ms
void ReadFT_Data(void)		//Empfangsroutine einzelne Zeichen von FT (FBF_C, FAT, SIT...)
{
	uint8_t data;

	while(SCI_SUCCESS == R_SCI_Receive(SCI_CH_9_handle, &data, 1))
	{
		if (data != 0x02 && ft.ReceiveFromFT_idx == 0)
			return;

		if (data == 0x02) {//Datagrammstart
			ClearFT_Data();

			NO_INTERRUPTS {
				ft.NoReceiveFromFT_Count = NOT_WAITING_FOR_REPLY;	// Nachricht empfangen -> Kein Warten mehr auf Antwort
				print_receive_timeout_in_next_iteration = false;
				ft.ReceiveFromFT_idx = 0;				// Schon hier zuruecksetzen, da in AuswertFTData (sehr selten) ein ACK gesendet werden soll
			}																				// und das fehlschlaegt, wenn der Index > 0 ist (SM4 denkt, dass gerade empfangen wird)
		}

		ft.TimerCntFrontEnd = 0;
		ft.SendFTFlag &= UPDATE_TIME;

		ft.ReceiveFromFT_Data[ft.ReceiveFromFT_idx] = data;
		ft.ReceiveFromFT_idx++;

		if (data == 0x03)
		{
			AuswertFTData();
			ClearFT_Data();
			return; 					// Nach Telegram Schleife verlassen
		}
	}
}

void Process_FBFC_LED(void)				//LED aus Array -> schalten
{
	uint8_t InElement;
	zus_t z_InState;
	uint8_t u_InState;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_FBFC_LED  InElement ",InElement);
		switch(InElement)
		{
			case LED_Alarmierung://SH230224 war falsch
				FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
				//StateAlerting=z_InState;//SH260313 bereits in NewStat4FBF()
				break;
			case LED_Brandfall:
				FT_Set_LED(devFBF_C, LED_FBFC_BFaktiv, z_InState);
				break;

			/*case LED_Btr: SH250904 raus:Eigensteuerung
				FT_Set_LED(devFBF_C, LED_FBFC_Betrieb, z_InState);
				break;*/
			case LED_LoeschAnlage:
				FT_Set_LED(devFBF_C, LED_FBFC_LAausg, z_InState);
				break;
			case LED_Alarm:
				FT_Set_LED(devFBF_C, LED_FBFC_Alarm, z_InState);
				break;
			case LED_Stoerung:
				FT_Set_LED(devFBF_C, LED_FBFC_Stoer, z_InState);
				break;
			case LED_Abschaltung:
				FT_Set_LED(devFBF_C, LED_FBFC_Ab, z_InState);
				break;
			/*case DISPLAY_RESET: SH250904 raus:Eigensteuerung
				FT_Set_LED(devFBF_C, LED_DispReset, z_InState);
				break;*/
			case LED_Zusatz1: //SH251020 LEDs gibts am FT nicht aber evtl. Relais schalten
			case LED_Zusatz2:
			case LED_Zusatz3:
			case LED_Zusatz4:
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;

			case State_Wartungsmodus://SH250917
				//CommTxString(COM1, "\t FBFC Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			/*case HGB: SH250904 raus:Eigensteuerung
				FT_Set_LED(devFBF_C, LED_HGB, z_InState);
				break;*/
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_FBFC_LED: Unbekannte LED: ", InElement);
		}
	}
}

void Process_FAT_LED(void) {
	uint8_t InElement;
	zus_t z_InState;
	uint8_t u_InState;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_FAT_LED  InElement ",InElement);
		switch(InElement)
		{
			/*case LED_KeyUp: SH250904 raus:Eigensteuerung
				FT_Set_LED(devFAT_FT, LED_FAT_KeyUp, z_InState);
				break;
			case LED_KeyDown:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyDown, z_InState);
				break;
			case LED_KeyEbene:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyLevel, z_InState);
				break;
			case LED_KeySummerAb:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyAkustik, z_InState);
				break;
			case LED_Btr:
				FT_Set_LED(devFAT_FT, LED_FAT_Betrieb, z_InState);
				break;
			case LED_Alarm:
				FT_Set_LED(devFAT_FT, LED_FAT_Alarm, z_InState);
				break;
			case LED_Stoerung:
				FT_Set_LED(devFAT_FT, LED_FAT_Stoer, z_InState);
				break;
			case LED_Abschaltung:
				FT_Set_LED(devFAT_FT, LED_FAT_Ab, z_InState);
				break;
			case DISPLAY_RESET:
				FT_Set_LED(devFAT_FT, LED_DispReset, z_InState);
				break;
			case HGB:
				FT_Set_LED(devFAT_FT, LED_HGB, z_InState);
				break;*/
			case LED_Zusatz1:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz1, z_InState);
				SetOutRelais(LED_Zusatz1, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz2:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz2, z_InState);
				SetOutRelais(LED_Zusatz2, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz3:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz3, z_InState);
				SetOutRelais(LED_Zusatz3, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz4:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz4, z_InState);
				SetOutRelais(LED_Zusatz4, z_InState);//Rel schalten? SH251020
				break;
												
		//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF(); 	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																					
					
			case State_Wartungsmodus://SH250902
				//CommTxString(COM1, "\t FAT Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_FAT_LED: Unbekannte LED: ", InElement);
		}
	}
}

void Process_FBF_LED(void) {
	uint8_t InElement;
	zus_t z_InState;
	uint8_t u_InState;

	if (myDevice != devFBF_FT && myDevice != devFBT_FT) //SH230505 nicht angeschlossen
		return;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_FBF_LED  InElement ",InElement);
		switch(InElement)
		{
			case LED_Key_AK:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyAkustik, z_InState);//evtl. ueber RedGeraet
				isTasterAkustikAbPressed=z_InState;//SH231220 auch Taste als gerastet gesetzt
				break;
			case LED_Key_UE_Ab:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyUEab, z_InState);
				isTasterUEEAbPressed=z_InState;//SH231220
				break;
			case LED_Key_BF:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyBFSab, z_InState);
				isTasterBFSAbPressed=z_InState;//SH231220
				break;
			/*case LED_Btr:  SH250904 raus:Eigensteuerung
				FT_Set_LED(devFBF_FT, LED_FBF_Betrieb, z_InState);
				break;*/
			case LED_LoeschAnlage:
				FT_Set_LED(devFBF_FT, LED_FBF_LAausg, z_InState);
				break;
			case LED_Akustik:
				FT_Set_LED(devFBF_FT, LED_FBF_AkustikAb, z_InState);
				break;
			case LED_UE_Ab:
				FT_Set_LED(devFBF_FT, LED_FBF_UEAb, z_InState);
				break;
			case LED_UE_Ausg:
				FT_Set_LED(devFBF_FT, LED_FBF_UEausg, z_InState);
				break;
			case LED_Brandfall:
				FT_Set_LED(devFBF_FT, LED_FBF_BFSab, z_InState);
				break;
			case LED_BMZ_Rueck://hier Schalten(Timer start/stop zur Sicherheit - eigentlich wenn LED in ArrFBF[])
				if (!FbfIsController()) {
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck,
						z_InState == tLED_RESET_NO_TIMER ? tLED_OFF : z_InState);
					break;
				}
				if (z_InState == tLED_ON) //einschalten
				{
					//CommTxString(COM1, "\t BMZr: ON");//
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_ON);
					if( (FBF_15Min_aktiv == false) && (ft.leds[devFBF_FT][LED_FBF_BMZrueck].ist==tLED_OFF)) //SH241216 und LED aus war(bei Hertek alle 2min Update -> nach 15min Timer wieder gestartet
					{
						printDbgLevel(DebugFrontendInfo,"LED BMZr: Set ON", "-ReStart Timer 15min");
						//CommTxString(COM1, " ReStart Timer 15min2");//
						ReStartTimer(m_TimerFBF15Min);
						FBF_15Min_aktiv = true;
					}
					else printDbgLevel(DebugFrontendInfo,"LED BMZr: Set ON", "-Timer 15min laeuft schon oder noch nicht rueckgestellt");
				} 
				else if (z_InState == tLED_OFF) //ausschalten
				{
					//CommTxString(COM1, "\t BMZr: soll OFF");//
					if(FBF_15Min_aktiv == false)
					{
						//CommTxString(COM1, " Timer abgelaufen=AUS");//
						printDbgLevel(DebugFrontendInfo,"LED BMZr soll OFF ", "-Timer war abgelaufen: LED=OFF");
						FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);			// Timer schon abgelaufen
					}
				}
				else if (z_InState == tLED_RESET_NO_TIMER)
				{
					//CommTxString(COM1, " nix Timer sofort AUS1");//
					printDbgLevel(DebugFrontendInfo,"LED BMZr soll OFF ", "-ohne Timer sofort =OFF!");
					StoppTimer(m_TimerFBF15Min);
					FBF_15Min_aktiv = false;
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);			// Timer schon abgelaufen
				}
				break;
			case LED_Zusatz1: //SH251020 LEDs gibts am FT nicht aber evtl. Relais schalten
			case LED_Zusatz2:
			case LED_Zusatz3:
			case LED_Zusatz4:
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
												
		//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF(); 	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																					
					
			case State_Wartungsmodus://SH250902
				//CommTxString(COM1, "\t FBF-D Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_FBF_LED: Unbekannte LED: ", InElement);
		}
	}
}

void Process_SIT_LED(void) {
	uint8_t InElement;
	uint8_t u_InState;
	zus_t z_InState;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_SIT_LED  InElement ",InElement);
		switch(InElement)
		{
			/*case LED_KeyUp:  SH250904 raus:Eigensteuerung
				FT_Set_LED(devSIT_FT, LED_SIT_KeyUp, z_InState);
				break;
			case LED_KeyDown:
				FT_Set_LED(devSIT_FT, LED_SIT_KeyDown, z_InState);
				break;
			case LED_KeyEbene:
				FT_Set_LED(devSIT_FT, LED_SIT_KeyLevel, z_InState);
				break;
			case LED_KeySummerAb:
				FT_Set_LED(devSIT_FT, LED_SIT_KeyAkustik, z_InState);
				break;
			case LED_Btr:
				FT_Set_LED(devSIT_FT, LED_SIT_Betrieb, z_InState);
				break;
			case LED_Alarm:
				FT_Set_LED(devSIT_FT, LED_SIT_Alarm, z_InState);
				break;
			case LED_Stoerung:
				FT_Set_LED(devSIT_FT, LED_SIT_Stoer, z_InState);
				break;
			case LED_Abschaltung:
				FT_Set_LED(devSIT_FT, LED_SIT_Ab, z_InState);
				break;
			case LED_Voralarm:
				FT_Set_LED(devSIT_FT, LED_SIT_Voralarm, z_InState);
				break;
			case LED_RevAlarm:
				FT_Set_LED(devSIT_FT, LED_SIT_RevAlarm, z_InState);
				break;
			case LED_Revision:
				FT_Set_LED(devSIT_FT, LED_SIT_Revision, z_InState);
				break;
			case LED_Gateway:
				FT_Set_LED(devSIT_FT, LED_SIT_Gateway, z_InState);
				break;
			case DISPLAY_RESET:
				FT_Set_LED(devSIT_FT, LED_DispReset, z_InState);
				break;
			case HGB:
				FT_Set_LED(devSIT_FT, LED_HGB, z_InState);
				break;*/
		case LED_Key_AK:
						//FT_Set_LED(devFBF_FT, LED_FBF_KeyAkustik, z_InState);
						isTasterAkustikAbPressed=u_InState;//SH231220 auch Taste als gerastet gesetzt
						break;
			case LED_Zusatz1: //SH251020 LEDs gibts am FT nicht aber evtl. Relais schalten
			case LED_Zusatz2:
			case LED_Zusatz3:
			case LED_Zusatz4:
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
												
		//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF(); 	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																					
					
			case State_Wartungsmodus://SH250902
				//CommTxString(COM1, "\t SIT Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_SIT_LED: Unbekannte LED: ", InElement);
		}
	}
}

void Process_FATFBF_LED(void) { //wenn myDisplay==FAT und myKeyboard==FBF
	uint8_t InElement;
	zus_t z_InState;
	uint8_t u_InState;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_FATFBF_LED  InElement ",InElement);
		//CommTxString(COM1, "\nFAT/FBF LED empfangen:");CommTxChar(COM1, InElement);CommTxChar(COM1, u_InState);//
		switch(InElement)
		{
		/* 	 SH250904 raus:Eigensteuerung
		// FAT + FBF
			case LED_Btr:
				FT_Set_LED(devFAT_FT, LED_FAT_Betrieb, z_InState);
				FT_Set_LED(devFBF_FT, LED_FBF_Betrieb, z_InState);
				break;
			// FAT
			case LED_KeyUp:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyUp, z_InState);
				break;
			case LED_KeyDown:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyDown, z_InState);
				break;
			case LED_KeyEbene:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyLevel, z_InState);
				break;
			case LED_KeySummerAb:
				FT_Set_LED(devFAT_FT, LED_FAT_KeyAkustik, z_InState);
				break;
			case LED_Alarm:
				FT_Set_LED(devFAT_FT, LED_FAT_Alarm, z_InState);
				break;
			case LED_Stoerung:
				FT_Set_LED(devFAT_FT, LED_FAT_Stoer, z_InState);
				break;
			case LED_Abschaltung:
				FT_Set_LED(devFAT_FT, LED_FAT_Ab, z_InState);
				break;
			case DISPLAY_RESET:
				FT_Set_LED(devFAT_FT, LED_DispReset, z_InState);
				break;
			case HGB:
				FT_Set_LED(devFAT_FT, LED_HGB, z_InState);
				break;*/
			case LED_Zusatz1:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz1, z_InState);
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz2:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz2, z_InState);
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz3:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz3, z_InState);
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
			case LED_Zusatz4:
				FT_Set_LED(devFAT_FT, LED_FAT_Zusatz4, z_InState);
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;

			// FBF
			case LED_Key_AK:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyAkustik, z_InState);
				isTasterAkustikAbPressed=u_InState;//SH231220 auch Taste als gerastet gesetzt

				break;
			case LED_Key_UE_Ab:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyUEab, z_InState);
				isTasterUEEAbPressed=u_InState;//SH231220
				break;
			case LED_Key_BF:
				FT_Set_LED(devFBF_FT, LED_FBF_KeyBFSab, z_InState);
				isTasterBFSAbPressed=u_InState;//SH231220
				break;
			case LED_LoeschAnlage:
				FT_Set_LED(devFBF_FT, LED_FBF_LAausg, z_InState);
				break;
			case LED_Akustik:
				FT_Set_LED(devFBF_FT, LED_FBF_AkustikAb, z_InState);
				break;
			case LED_UE_Ab:
				FT_Set_LED(devFBF_FT, LED_FBF_UEAb, z_InState);
				break;
			case LED_UE_Ausg:
				FT_Set_LED(devFBF_FT, LED_FBF_UEausg, z_InState);
				break;
			case LED_Brandfall:
				FT_Set_LED(devFBF_FT, LED_FBF_BFSab, z_InState);
				break;
			case LED_BMZ_Rueck://hier Schalten(Timer start/stop zur Sicherheit - eigentlich wenn LED in ArrFBF[])
				if (!FbfIsController()) {
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck,
						z_InState == tLED_RESET_NO_TIMER ? tLED_OFF : z_InState);
					break;
				}
				if (z_InState == tLED_ON) //einschalten
				{
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_ON);
					printDbgLevel(DebugFrontendInfo,"LED BMZr:", "Set ON");
					//CommTxString(COM1, "\tBMZr LED=ON:");CommTxChar(COM1, ft.leds[devFBF_FT][LED_FBF_BMZrueck].ist);//
					if( (FBF_15Min_aktiv == false) && (ft.leds[devFBF_FT][LED_FBF_BMZrueck].ist==tLED_OFF)) //SH241216 und LED aus war(bei Hertek alle 2min Update -> nach 15min Timer wieder gestartet
					{
						//CommTxString(COM1, " - ReStart Timer 15min1");//
						printDbgLevel(DebugFrontendInfo,0," ReStart Timer 15min");
						ReStartTimer(m_TimerFBF15Min);
						FBF_15Min_aktiv = true;
					}
					else printDbgLevel(DebugFrontendInfo,0, " Timer laeuft schon oder noch nicht rueckgestellt"); //CommTxString(COM1, " - Timer laeuft schon oder noch an");//
				} 
				// Aus, wenn 15 mins rum
				else if (z_InState == tLED_OFF)//ausschalten
				{
					// //CommTxString(COM1, "\tBMZr LED soll AUS");//
					if(FBF_15Min_aktiv == false)
					{
						printDbgLevel(DebugFrontendInfo,"LED BMZr soll OFF ", "-Timer war abgelaufen: LED=OFF");
						//CommTxString(COM1, " Timer war abgelaufen=AUS");//
						FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);			// Timer schon abgelaufen
					}
					else printDbgLevel(DebugFrontendInfo,"LED BMZr soll OFF ", "-Timer laeuft noch: LED bleibt =ON");//CommTxString(COM1, " ach nee Timer läuft noch");//
				}
				// JETZT aus
				else if (z_InState == tLED_RESET_NO_TIMER)
				{
					printDbgLevel(DebugFrontendInfo,"LED BMZr soll OFF ", "-ohne Timer sofort =OFF!");//CommTxString(COM1, " nix Timer sofort AUS2");//
					StoppTimer(m_TimerFBF15Min);
					FBF_15Min_aktiv = false;
					FT_Set_LED(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);
				}
				break;
												
		//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF(); 	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																					
					
			case State_Wartungsmodus://SH250917
				//CommTxString(COM1, "\t FBT Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_FATFBF_LED: Unbekannte LED: ", InElement);
		}
	}
}

void Process_FBA_LED(void) {
	uint8_t InElement;
	zus_t z_InState;
	uint8_t u_InState;


	if (myDevice != devFBA_FT)//SH230505 nicht angeschlossen
		return;

	if (NewStat4FBF(&InElement, &u_InState))//durch Array bis Element gefunden
	{
		z_InState = (zus_t)u_InState;
		printDbgLevelHex(DebugFrontendInfo, "DBG7805 Process_FBA_LED  InElement ",InElement);
		switch(InElement)
		{
			case LED_Btr: //TODO nur Eigensteuerung??
				FT_Set_LED(devFBA_FT, LED_FBA_Betrieb, z_InState);//evtl. ueber RedGeraet
				break;
			case LED_Brandalarm:
				FT_Set_LED(devFBA_FT, LED_FBA_Brandalarm, z_InState);
				break;
			case LED_Stoerung:
				FT_Set_LED(devFBA_FT, LED_FBA_Stoerung, z_InState);
				break;
			case LED_Fernalarm:
				FT_Set_LED(devFBA_FT, LED_FBA_Fernalarm, z_InState);
				break;
			case LED_Zusatz1: //SH251020 LEDs gibts am FT nicht aber evtl. Relais schalten
			case LED_Zusatz2:
			case LED_Zusatz3:
			case LED_Zusatz4:
				SetOutRelais(InElement, z_InState);//Rel schalten? SH251020
				break;
												
		//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF(); 	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																					
					
			case State_Wartungsmodus://SH250902
				//CommTxString(COM1, "\t SIT Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, u_InState+0x30);//
				if(z_InState==tLED_ON)StartWartungsmodus();
				else	StoppWartungsmodus();
				break;
			default:
				printDbgLevelHex(DebugFrontendInfo, "Process_FBF_LED: Unbekannte LED: ", InElement);
		}
	}
}


void ProcessLED_FT()//in ProcessFT(->while1) pruefen ob neue oder alte LEDs zu senden wenn Timer abgelaufen
{

	//SH220728 eingebaut nach 200/300ms Pause senden
	uint8_t cTarget;		//Geraet(FAT_FT, FBF_FT, SIT_FT... max=5	SH220729 geaendert i->cTarget
	uint8_t cLedNr;		//LED-Nr max=LedStaeAnz		SH220729 geaendert j->cLedNr

	//SH220728 erst wiederholungen
	if(ft.SendFTFlag & REPEAT_TIME)//alle 200ms gesetzt = LEDs wiederholen falls kein ACK empfangen
	{
		if (ft.current_led.repcount >= ft.MAXREPCOUNT) {
			ClearFT_ACK();
		} else if (ft.current_led.p_led) {
			FT_Write_CMD(FT_CMD_SetLED, ft.current_led.target);				// nochmal senden
			return;
		} else if (ft.current_led.p_all_leds) {
			FT_Write_CMD(FT_CMD_SetAll, ft.current_led.target);
			return;
		}
	}

	//dann neue LEDs
	if (ft.SendFTFlag & LEDSEND_TIME)//alle 300ms gesetzt = neue LED senden
		for (cTarget = DEV_MIN; cTarget <= DEV_MAX; cTarget++) 	// Normale Ausgabe
		{
			// nicht angeschlossene Geraete nicht behandeln
			if (cTarget != get_keyboard() && cTarget != get_display())
				continue;

			int8_t led_to_send = -1;
			uint8_t num_leds_to_send = 0;
			for (cLedNr = 0; cLedNr < sizeof(ft.leds[cTarget]) / sizeof(ft.leds[cTarget][0]); cLedNr++) {
	      // LED gibts nicht fuer dieses Frontend
				if (!is_led_used((Tdevice)cTarget, cLedNr))
					continue;

				if (ft.leds[cTarget][cLedNr].ist != ft.leds[cTarget][cLedNr].soll) {
					num_leds_to_send++;
					if (led_to_send == -1)
						led_to_send = cLedNr;
				}
			}

			// Mind. 3 LEDs zu senden? Dann alle LEDs senden (weniger Datenverkehr)
			if (num_leds_to_send >= MIN_NUMBER_TO_SEND_ALL_LEDS) {

				// Alle soll in den Buffer schreiben (LED 1 ist im Puffer an Index 0, da direkt ins Telegramm kopiert)
				for (uint8_t i = 0; i < sizeof(ft.all_leds_buf) / sizeof(ft.all_leds_buf[0]); i++) {
					// Die letzte LED existiert in keinem Frontend: FT <-> SM4 Protokollfehler. Deshalb
					// letzten Index immer 0xFF
					if (i == sizeof(ft.all_leds_buf) / sizeof(ft.all_leds_buf[0]) - 1)
						ft.all_leds_buf[i] = 0xFF;
					else
						ft.all_leds_buf[i] = ft.leds[cTarget][i + 1].soll;
				}
				ft.current_led.p_all_leds = ft.all_leds_buf;
				ft.current_led.repcount = 0;
				ft.current_led.target = (Tdevice)cTarget;
				ft.current_led.p_led = NULL;

				FT_Write_CMD(FT_CMD_SetAll, ft.current_led.target);
				return;
			// Sonst nur eine LED senden, falls eine gesendet werden soll
			} else if (led_to_send != -1) {
				ft.current_led.p_led = &ft.leds[cTarget][led_to_send];
				ft.current_led.repcount = 0;
				ft.current_led.target = (Tdevice)cTarget;
				ft.current_led.p_all_leds = NULL;
				FT_Write_CMD(FT_CMD_SetLED, ft.current_led.target);
				return;
			}
		}
}


void ProcessFT(void)//in while(1)
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	if (flashAction != actNothing)  return;

	// TODO +++ FIXME
	for (int device = 0; device < sizeof(ft.tasten) / sizeof(ft.tasten[0]); device++) {
		for (int key = 0; key < sizeof(ft.tasten[0]) / sizeof(ft.tasten[0][0]); key++) {
			if (ft.tasten[device][key] >= 50) {
				printDbgLevelFormat(DebugAlways, "Achtung: Langer Tastendruck Geraet %s, Taste %s, Wert %d[ms]\n", s_devices[device], s_FT_KEYs[device][key], ft.tasten[device][key] * 100);
			}
		}
	}

	// Existiert ein langer Tastendruck fuer ein Frontend? Bearbeiten/Pruefen und Flag zuruecksetzen
	if (ft.check_langer_tastendruck[devFAT_FT]) {
		CheckFATLangerTastendruck();
		ft.check_langer_tastendruck[devFAT_FT] = false;
	} else if (ft.check_langer_tastendruck[devFBF_FT]) {
		CheckFBFLangerTastendruck();
		ft.check_langer_tastendruck[devFBF_FT] = false;
	} else if (ft.check_langer_tastendruck[devFBF_C]) {
		CheckFBFCLangerTastendruck();
		ft.check_langer_tastendruck[devFBF_C] = false;
	} else if (ft.check_langer_tastendruck[devSIT_FT]) {
		CheckSITLangerTastendruck();
		ft.check_langer_tastendruck[devSIT_FT] = false;
	}
	// FBA hat keine langen Tastendruecke

	// Die ersten 30 Sekunden immer wieder zuruecksetzen, da zu Beginn die LED-Stati noch nicht korrekt sind -> falsche Inkrementierung
	if (ft.devices_seconds_up[devSM4] < 30)
		ft.led_out_of_sync_ctr = 0;

	// Altes Frontend: Alle LED_STATE_RESET_TIMEOUT Sekunden LEDs neu setzen und Display neu initialisieren
	if (ft.led_state_reset_ctr >= ft.LED_STATE_RESET_TIMEOUT
			&& ((ft.fat_version > 0 && ft.fat_version < 4) || (ft.fbf_version > 0 && ft.fbf_version < 4))) {
		LedStateRuecksichern();
		InitDisp();
		ft.led_state_reset_ctr = 0;
		printDbgLevel(DebugAlways, "Frontend ", "LEDs neu gesetzt und Display neu initialisiert");
	}

	// Nach LED-Update fragen alle SYNCHRONIZE_LEDS_EACH_X_SECONDS Sekunden (aber nur neuere FTs und nur, wenn in dieser
	// Sekunde noch nicht gefragt wurde
	static bool get_update_was_set = false;
	if ((ft.devices_seconds_up[devSM4] % ft.SYNCHRONIZE_LEDS_EACH_X_SECONDS) == 0
			&& ft.devices_seconds_up[devSM4] != 0
			&& !get_update_was_set
			&& ((ft.fat_version >= 4) || (ft.fbf_version >= 4))) {
		ft.SendFTFlag |= UPDATE_TIME;
		get_update_was_set = true;
	} else if ((ft.devices_seconds_up[devSM4] % ft.SYNCHRONIZE_LEDS_EACH_X_SECONDS) != 0) {
		get_update_was_set = false;
	}

	ReadFT_Data();
	FT_ProcessAckNak();		//SH220808 ein ACK uder NAK zu senden?


	//if(isLampentestOngoing) nop();//SH230417 bei Lampentest LEDs nicht nach Zustand raus
	// FBF Zustaende die von der BMZ bzw UGISBus kommen: FBFArr,[]->FT_Set_LED()
	// FBF-C
	if (myDevice == devFBF_C)
		Process_FBFC_LED();
	// SIT
	else if (myDevice == devSIT_FT || myDevice == devWA_FT)//bei WA nur myDisplay=devWA_FT
		Process_SIT_LED();
	// nur FAT
	else if (myDevice == devFAT_FT)
		Process_FAT_LED();
	// nur FBF
	else if (myDevice == devFBF_FT)
		Process_FBF_LED();
	// FAT + FBF
	else if (myDevice == devFBT_FT)
		Process_FATFBF_LED();
	else if (myDevice == devFBA_FT)
		Process_FBA_LED();
	// kein FT / SM4RM
	else
	{
		uint8_t InElement;
		uint8_t InState;
		if (NewStat4FBF(&InElement, &InState))//durch Array bis Element gefunden
		{

			switch(InElement)//SH251028 if-> switch case
			{

				case State_Wartungsmodus://SH250917 bei SM4RM
													//CommTxString(COM1, "\t SM4RM Wartungsmode als LED in Arr gefunden:");CommTxChar(COM1, InState+0x30);//
													if(InState==tLED_ON)StartWartungsmodus();
													else	StoppWartungsmodus();
													break;
				case LED_Zusatz1:
				case LED_Zusatz2:
				case LED_Zusatz3:
				case LED_Zusatz4:
													SetOutRelais(InElement, (zus_t)InState);//Rel schalten? SH251020
													break;
												 
			//case LED_Alarmierung: SH260313 StateAlerting bereits in NewStat4FBF	//FT_Set_LED(devFBF_C, LED_FBFC_Alarmier, z_InState);
																																												
				case LED_BMZ_Rueck://SH261102 SM4 ohne FT: nur Timer starten
													if (InState == tLED_ON) //einschalten
													{
														//CommTxString(COM1, "\tBMZr=ON im Master: ReStart Timer 15min");//
														if(FBF_15Min_aktiv == false)ReStartTimer(m_TimerFBF15Min);
														FBF_15Min_aktiv = true;
													}
													else if (InState == tLED_RESET_NO_TIMER)
													{
														//CommTxString(COM1, "\tBMZr=SOFORT_OFF im Master: Stopp Timer 15min");//
														StoppTimer(m_TimerFBF15Min);
														FBF_15Min_aktiv = false;
													}
													break;

				default: //printDbgLevel(DebugFrontendError, "ProcessFT: ", "ERR5010 Kein güliges Frontend angebunden");
													break;
			}

		}
		return;  // Nur SM4 Modul
	}

	if (print_receive_timeout_in_next_iteration) {
		printDbgLevelInt(DebugFrontendWarning, "§ ERR9080 Timeout zig ms nichts empfangen ", ft.NoReceiveFromFT_Count, 2);
		memset(ft.ReceiveFromFT_Data,0,sizeof(ft.ReceiveFromFT_Data));
		ft.ReceiveFromFT_idx = 0;
		ft.NoReceiveFromFT_Count = NOT_WAITING_FOR_REPLY;			// MS240222: von 0 auf 0xFF, da nicht auf Antwort gewartet wird
		print_receive_timeout_in_next_iteration = false;
	}

	ProcessLED_FT();			// LED Zustand wird an Device gesendet
	FT_Polling();					//wenn Timer Poll senden und wenn keine Antworten -> Störung
}

void InitMyKeyboard(void)//myKeyboard
{
	Tdevice keyboard = get_keyboard();

	//SH261102 immer Timer vorhanden: laeuft auch in Master ohne FT
	if (m_TimerFBF15Min == 0) m_TimerFBF15Min = SetTimer(15*60*1000, onTimerFBF15Min);// 15min * 60sec * 1000msec
		StoppTimer(m_TimerFBF15Min);

	if (keyboard == devNo) return;
	if (flashAction != actNothing) return;

	InitFBFData();
	if(keyboard != devNo)//SH240314 nur wenn Haken aktiv
	{
		FBFAktiv = true;//SH220112 hinzu sonst keine Tasten zu BMZ
	}

	if ((keyboard == devFBF_FT)  || (keyboard == devSIT_FT))//bei WA nur myDisplay=WA
	{
		// MS221205: Timer fuer BMZ-Ruecksetzen-LED
		//if (m_TimerFBF15Min == 0) m_TimerFBF15Min = SetTimer(15*60*1000, onTimerFBF15Min);// 15min * 60sec * 1000msec SH261102 raus da nun immer vorhanden
		//StoppTimer(m_TimerFBF15Min);
		FT_Set_LED( devFBF_FT, LED_FBF_KeyBFSab, tLED_OFF);	// LED Br
		FT_Set_LED( devFBF_FT, LED_FBF_LAausg, tLED_OFF);		// LED Loeschanlage
		//#if defined(BMZ_Daitem) || defined(BMZ_Teletek_Expera)	//Brandwarn
	}

	if (keyboard == devFBF_C)
	{
		InitFBF_C();
		FT_Set_LED( devFBF_C, LED_FBFC_BFaktiv, tLED_OFF);	// LED Brandfallsteuerung
		FT_Set_LED( devFBF_C, LED_FBFC_LAausg, tLED_OFF);		// LED Loeschanlage
	}

	if (keyboard == devFBA_FT) {
		// irgendwas tun, falls noetig
	}
}

void InitMyDisplay(void)//myDisplay
{
	Tdevice display = get_display();
	if (display == devNo)
		return;

	FT_Set_LED(display, LED_DispReset, tLED_OFF);

	if (display == devFAT_FT || display == devSIT_FT || display == devWA_FT) {
		m_Timer_ResetWartungsmodus = SetTimer(0xFFFF, OnTimerResetWartungsmodus);				// Mit Dummy-Wert aufsetzen. Wird jedes Mal neu gesetzt
		StoppTimer(m_Timer_ResetWartungsmodus);
	}
}

void onTimerFrontEnd(void)    				// alle 10 ms
{
	//extern uint8_t TimerCntFrontEnd; global -> bei senden=0
	//SH220831 hatte auch erfolgreich getestet: Tasten/repeat nach 150ms; Poll nach 300ms
	//FlagTimerFT Bit0:200ms=Widerholung Tasten  Bit1:300ms=RuheAmBus(neue LED senden)  Bit2:1sec=Pollintervall //SH220728)
	ft.TimerCntFrontEnd++;													//10ms-Zaehler - bei Aktion ausgefuehrt=0
	if(ft.TimerCntFrontEnd<3)			ft.SendFTFlag &= UPDATE_TIME; // Send update nicht zuruecksetzen, damit statt naechstem Poll gesendet
	if(ft.TimerCntFrontEnd>=2)		ft.SendFTFlag |= ACK_TIME;		 //20ms= ACK/NAK senden
	if(ft.TimerCntFrontEnd>=15)		ft.SendFTFlag |= REPEAT_TIME;	 //150ms=LED widerholen falls kein ACK
	if(ft.TimerCntFrontEnd>=15)		ft.SendFTFlag |= LEDSEND_TIME; //150=Ruhe am Bus: neue LEDs senden
	if(ft.TimerCntFrontEnd>=30)		ft.SendFTFlag |= POLL_TIME;		 //300ms Neuer Poll Intervall 1sec=Pollintervall
	if(ft.TimerCntFrontEnd>=250)	ft.TimerCntFrontEnd--;        //Ueberlauf verhindern

	//TimerFlag und TimerCntFrontEnd geloescht sofort wenn etwas gesendet.
	//Empfang
	if (ft.NoReceiveFromFT_Count != NOT_WAITING_FOR_REPLY) {
		ft.NoReceiveFromFT_Count++;
		if (ft.NoReceiveFromFT_Count > 20) //DM230420  erhoeht auf 200ms. Wenn kein Empfang nach 200ms, dann Abbruch und Fehlerausgabe in naechster ProcessFT-Iteration, falls dann immer noch keine Zeichen da sind.
			print_receive_timeout_in_next_iteration = true;
	}
}

void InitFT_Device(void)
{
	InitCom(COM9, br57600, paNone, db8, sb1);				//SH220623  COM9 FT nun 19200->57600
	// Alle benutzten LEDs auf soll ungleich ist setzen, damit sie zu Beginn gesendet werden
	// Alle anderen auf tDUMMY, damit sie nicht gesendet werden, bzw. wenn sie mit allen LEDs
	// gesendet werden, dann wird tDUMMY gesendet und die LED somit ignoriert.
	Tdevice display = get_display();
	Tdevice keyboard = get_keyboard();

	for (int i = 0; i < sizeof(ft.leds) / sizeof(ft.leds[0]); i++) {
		for (int j = 0; j < sizeof(ft.leds[i]) / sizeof(ft.leds[i][0]); j++) {

			if ((display == i || keyboard == i) && is_led_used((Tdevice)i, j)) {
				ft.leds[i][j].ist 		= tDUMMY;
				ft.leds[i][j].soll 		= tLED_OFF;
				ft.leds[i][j].stored 	= tLED_OFF;
			} else {
				ft.leds[i][j].ist 		= tDUMMY;
				ft.leds[i][j].soll 		= tDUMMY;
				ft.leds[i][j].stored 	= tDUMMY;
			}
		}
	}

	//Timerstart
	m_TimerFrontend = SetTimer(10,  (void *)onTimerFrontEnd);//10ms
	printDbgLevelHex(DebugAlways, "DBG3382 SetTimer m_TimerFrontend       ",m_TimerFrontend);

	InitMyDisplay();	// myDisplay
	InitMyKeyboard();	// myKeyboard

	InitMsg(&meldung_kein_ft1);
	InitMsg(&meldung_kein_ft2);

	meldung_kein_ft1.cModus = SET_FATSTOERUNG;
	meldung_kein_ft2.cModus = SET_FATSTOERUNG;

	strcpy(meldung_kein_ft1.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	strcpy(meldung_kein_ft2.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));

	strcpy(meldung_kein_ft1.szMelder, s_melder_000);
	strcpy(meldung_kein_ft2.szMelder, s_melder_000);

	strcpy(meldung_kein_ft1.szText2, "Keine Verb. Frontend");
	strcpy(meldung_kein_ft2.szText2, "Keine Verb. Frontend");

	if (display == devNo && keyboard == devNo) {
		return;
	// FATFBF
	} else if (display != devNo && keyboard != devNo && display != keyboard) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_fat_fehlt);
		strcpy(meldung_kein_ft2.szGruppe, s_gruppe_fbf_fehlt);
		strcpy(meldung_kein_ft1.szText3, "FAT");
		strcpy(meldung_kein_ft2.szText3, "FBF");
		//fb20(meldung_kein_ft1.szText3);
		//fb20(meldung_kein_ft2.szText3);
	} else if (display == devFAT_FT) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_fat_fehlt);
		strcpy(meldung_kein_ft1.szText3, "FAT");
		//fb20(meldung_kein_ft1.szText3);
	} else if (display == devFBF_C) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_fbfc_fehlt);
		strcpy(meldung_kein_ft1.szText3, "FBF-C");
		//fb20(meldung_kein_ft1.szText3);
	} else if (display == devSIT_FT) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_sit_fehlt);
		strcpy(meldung_kein_ft1.szText3, "SIT");
		//fb20(meldung_kein_ft1.szText3);
	} else if (display == devWA_FT) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_webaccessor_fehlt);
		strcpy(meldung_kein_ft1.szText3, "WebAccessor");
		//fb20(meldung_kein_ft1.szText3);
	} else if (keyboard == devFBF_FT) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_fbf_fehlt);
		strcpy(meldung_kein_ft1.szText3, "FBF");
		//fb20(meldung_kein_ft1.szText3);
	} else if (keyboard == devFBA_FT) {
		strcpy(meldung_kein_ft1.szGruppe, s_gruppe_fba_fehlt);
		strcpy(meldung_kein_ft1.szText3, "FBA");
		//fb20(meldung_kein_ft1.szText3);
	}
	//SH260723 Adresse in szMelder und in Text3 hinzu(sonst aus Meldung in Display unklar welcher Tln
#ifdef BMZ_AlterRedBus
	if( (deviceConfig->cRedBAdr > 0) && sysconpro_config.UGISBusAktiv() )//cRedBAnz irrelevant
	{
		sprintf( &meldung_kein_ft1.szText3[strlen(meldung_kein_ft1.szText3)], " Redbus Adr: %2d", deviceConfig->cRedBAdr);
		sprintf(meldung_kein_ft1.szMelder, "%03d",deviceConfig->cRedBAdr);
		sprintf(meldung_kein_ft2.szMelder, "%03d",deviceConfig->cRedBAdr);
	}
#else
	if( (deviceConfig->cUGISAdr > 0) && sysconpro_config.UGISBusAktiv() )
	{
		sprintf( &meldung_kein_ft1.szText3[strlen(meldung_kein_ft1.szText3)], " UGIS Adr: %2d", deviceConfig->cUGISAdr);
		sprintf(meldung_kein_ft1.szMelder, "%03d",deviceConfig->cUGISAdr);
		sprintf(meldung_kein_ft2.szMelder, "%03d",deviceConfig->cUGISAdr);
	}
#endif
	//else: kein Bus - nur BMZ
	fb20(meldung_kein_ft1.szText3);
	fb20(meldung_kein_ft2.szText3);
}

void LedStateRuecksichern(void)//LEDzustaende von vor Lampentest wieder herstellen  SH220601 umgebaut
{
	printDbgLevel(DebugFrontendInfo, "LED-Zustände wiederherstellen ", "LedStateRuecksichern");
	//CommTxString(COM1, "\tLedStateRuecksichern(): ft.leds.soll=ft,leds.stored");CommTxShort(COM1, 0);//

	//LEDs Alarm, Stoerung, Abschaltung, BFS koennen wieder berechnet werden
	//LEDs Loeschanlage  und AlarmierungAb muss gesichert werden

	//Betrieb_LED_state(tLED_ON);//SH230413 alle Betriebs-LEDs

	#ifdef deviceBWA //SH250709 bei BWA alle LEDs die es nicht gibt=aus!
	ft.leds[devFBF_FT][LED_FBF_LAausg].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_UEausg].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_AkustikAb].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_UEAb].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_BFSab].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_KeyUEab].stored = tLED_OFF;
	ft.leds[devFBF_FT][LED_FBF_KeyBFSab].stored = tLED_OFF;
	#endif
	Tdevice display = get_display();
	Tdevice keyboard = get_keyboard();

	if (display != devWA_FT)//LEDs gibts nur am Webacc SH250709
	{
		ft.leds[display][LED_SIT_Revision].stored = tLED_OFF;
		ft.leds[display][LED_SIT_Gateway].stored = tLED_OFF;
	}

	// Alle LEDs vorher auf OutIst = tDUMMY setzen, damit LED gesendet wird, egal ob das SM4
	// davon ausgeht, dass die LED schon so gesetzt ist oder nicht. Noetig, da aeltere FTs keine
	// Neustart-Nachricht senden. Wenn ein aelteres Frontend nun neu startet, bekommt das SM4 das nicht mit.
	// Also alle x Minuten bei aelteren Frontends.
	if(keyboard == devFBF_C)//nur die LEDs ruecksichern die nicht im Modul berechnet
	{
		ft.leds[devFBF_C][LED_FBFC_Betrieb].soll 	= ft.leds[devFBF_C][LED_FBFC_Betrieb].stored;
		ft.leds[devFBF_C][LED_FBFC_Betrieb].ist 	= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_Alarm].soll 		= ft.leds[devFBF_C][LED_FBFC_Alarm].stored;
		ft.leds[devFBF_C][LED_FBFC_Alarm].ist 		= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_Stoer].soll 		= ft.leds[devFBF_C][LED_FBFC_Stoer].stored;
		ft.leds[devFBF_C][LED_FBFC_Stoer].ist 		= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_Ab].soll 			= ft.leds[devFBF_C][LED_FBFC_Ab].stored;
		ft.leds[devFBF_C][LED_FBFC_Ab].ist 				= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_BFaktiv].soll 	= ft.leds[devFBF_C][LED_FBFC_BFaktiv].stored;
		ft.leds[devFBF_C][LED_FBFC_BFaktiv].ist 	= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_LAausg].soll 	= ft.leds[devFBF_C][LED_FBFC_LAausg].stored;
		ft.leds[devFBF_C][LED_FBFC_LAausg].ist 		= tDUMMY;
		ft.leds[devFBF_C][LED_FBFC_Alarmier].soll = ft.leds[devFBF_C][LED_FBFC_Alarmier].stored;
		ft.leds[devFBF_C][LED_FBFC_Alarmier].ist 	= tDUMMY;
	}

	// TODO: FAT, FBF, SIT: nicht alle LEDs aus Array ruecksichern?
	if(keyboard == devFBF_FT)
	{
		ft.leds[devFBF_FT][LED_FBF_Betrieb].soll 		= ft.leds[devFBF_FT][LED_FBF_Betrieb].stored;
		ft.leds[devFBF_FT][LED_FBF_Betrieb].ist 		= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_LAausg].soll 		= ft.leds[devFBF_FT][LED_FBF_LAausg].stored;
		ft.leds[devFBF_FT][LED_FBF_LAausg].ist 			= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_UEausg].soll 		= ft.leds[devFBF_FT][LED_FBF_UEausg].stored;
		ft.leds[devFBF_FT][LED_FBF_UEausg].ist 			= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_AkustikAb].soll 	= ft.leds[devFBF_FT][LED_FBF_AkustikAb].stored;
		ft.leds[devFBF_FT][LED_FBF_AkustikAb].ist 	= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_UEAb].soll 			= ft.leds[devFBF_FT][LED_FBF_UEAb].stored;
		ft.leds[devFBF_FT][LED_FBF_UEAb].ist 				= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_BMZrueck].soll 	= ft.leds[devFBF_FT][LED_FBF_BMZrueck].stored;
		ft.leds[devFBF_FT][LED_FBF_BMZrueck].ist 		= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_BFSab].soll 			= ft.leds[devFBF_FT][LED_FBF_BFSab].stored;
		ft.leds[devFBF_FT][LED_FBF_BFSab].ist 			= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_KeyAkustik].soll = ft.leds[devFBF_FT][LED_FBF_KeyAkustik].stored;
		ft.leds[devFBF_FT][LED_FBF_KeyAkustik].ist 	= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_KeyUEab].soll 		= ft.leds[devFBF_FT][LED_FBF_KeyUEab].stored;
		ft.leds[devFBF_FT][LED_FBF_KeyUEab].ist 		= tDUMMY;
		ft.leds[devFBF_FT][LED_FBF_KeyBFSab].soll 	= ft.leds[devFBF_FT][LED_FBF_KeyBFSab].stored;
		ft.leds[devFBF_FT][LED_FBF_KeyBFSab].ist 		= tDUMMY;
	}

	// MS220930: Auch FAT-LEDs zuruecksetzen
	if (display == devFAT_FT) {
		ft.leds[devFAT_FT][LED_FAT_Betrieb].soll 		= ft.leds[devFAT_FT][LED_FAT_Betrieb].stored;
		ft.leds[devFAT_FT][LED_FAT_Betrieb].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_KeyUp].soll 			= ft.leds[devFAT_FT][LED_FAT_KeyUp].stored;
		ft.leds[devFAT_FT][LED_FAT_KeyUp].ist 			= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_KeyDown].soll 		= ft.leds[devFAT_FT][LED_FAT_KeyDown].stored;
		ft.leds[devFAT_FT][LED_FAT_KeyDown].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_KeyLevel].soll 	= ft.leds[devFAT_FT][LED_FAT_KeyLevel].stored;
		ft.leds[devFAT_FT][LED_FAT_KeyLevel].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_KeyAkustik].soll = ft.leds[devFAT_FT][LED_FAT_KeyAkustik].stored;
		ft.leds[devFAT_FT][LED_FAT_KeyAkustik].ist 	= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Alarm].soll 			= ft.leds[devFAT_FT][LED_FAT_Alarm].stored;
		ft.leds[devFAT_FT][LED_FAT_Alarm].ist 			= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Stoer].soll 			= ft.leds[devFAT_FT][LED_FAT_Stoer].stored;
		ft.leds[devFAT_FT][LED_FAT_Stoer].ist 			= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Ab].soll 				= ft.leds[devFAT_FT][LED_FAT_Ab].stored;
		ft.leds[devFAT_FT][LED_FAT_Ab].ist 					= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Zusatz1].soll 		= ft.leds[devFAT_FT][LED_FAT_Zusatz1].stored;
		ft.leds[devFAT_FT][LED_FAT_Zusatz1].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Zusatz2].soll 		= ft.leds[devFAT_FT][LED_FAT_Zusatz2].stored;
		ft.leds[devFAT_FT][LED_FAT_Zusatz2].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Zusatz3].soll 		= ft.leds[devFAT_FT][LED_FAT_Zusatz3].stored;
		ft.leds[devFAT_FT][LED_FAT_Zusatz3].ist 		= tDUMMY;
		ft.leds[devFAT_FT][LED_FAT_Zusatz4].soll 		= ft.leds[devFAT_FT][LED_FAT_Zusatz4].stored;
		ft.leds[devFAT_FT][LED_FAT_Zusatz4].ist 		= tDUMMY;
	} 

	if( (keyboard == devSIT_FT) )
	{
		// myDisplay nutzen, damit je nach Geraet WA oder SIT angesprochen wird
		ft.leds[display][LED_SIT_KeyUp].soll 			= ft.leds[display][LED_SIT_KeyUp].stored;
		ft.leds[display][LED_SIT_KeyUp].ist 			= tDUMMY;
		ft.leds[display][LED_SIT_KeyDown].soll 		= ft.leds[display][LED_SIT_KeyDown].stored;
		ft.leds[display][LED_SIT_KeyDown].ist 		= tDUMMY;
		ft.leds[display][LED_SIT_KeyLevel].soll 	= ft.leds[display][LED_SIT_KeyLevel].stored;
		ft.leds[display][LED_SIT_KeyLevel].ist 		= tDUMMY;
		ft.leds[display][LED_SIT_KeyAkustik].soll = ft.leds[display][LED_SIT_KeyAkustik].stored;
		ft.leds[display][LED_SIT_KeyAkustik].ist 	= tDUMMY;
		ft.leds[display][LED_SIT_Betrieb].soll 		= ft.leds[display][LED_SIT_Betrieb].stored;
		ft.leds[display][LED_SIT_Betrieb].ist 		= tDUMMY;
		ft.leds[display][LED_SIT_Alarm].soll 			= ft.leds[display][LED_SIT_Alarm].stored;
		ft.leds[display][LED_SIT_Alarm].ist 			= tDUMMY;
		ft.leds[display][LED_SIT_Stoer].soll 			= ft.leds[display][LED_SIT_Stoer].stored;
		ft.leds[display][LED_SIT_Stoer].ist 			= tDUMMY;
		ft.leds[display][LED_SIT_Ab].soll 				= ft.leds[display][LED_SIT_Ab].stored;
		ft.leds[display][LED_SIT_Ab].ist 					= tDUMMY;
		ft.leds[display][LED_SIT_Voralarm].soll 	= ft.leds[display][LED_SIT_Voralarm].stored;
		ft.leds[display][LED_SIT_Voralarm].ist 		= tDUMMY;
		ft.leds[display][LED_SIT_RevAlarm].soll 	= ft.leds[display][LED_SIT_RevAlarm].stored;
		ft.leds[display][LED_SIT_RevAlarm].ist 		= tDUMMY;
		// bei SIT ohne WA folgende=aus(siehe oben):
		ft.leds[display][LED_SIT_Revision].soll 	= ft.leds[display][LED_SIT_Revision].stored;
		ft.leds[display][LED_SIT_Revision].ist 		= tDUMMY;
		ft.leds[display][LED_SIT_Gateway].soll 		= ft.leds[display][LED_SIT_Gateway].stored;
		ft.leds[display][LED_SIT_Gateway].ist 		= tDUMMY;
	}

	if (keyboard == devFBA_FT) {
		ft.leds[keyboard][LED_FBA_Brandalarm].soll 	= ft.leds[keyboard][LED_FBA_Brandalarm].stored;
		ft.leds[keyboard][LED_FBA_Brandalarm].ist 	= tDUMMY;
		ft.leds[keyboard][LED_FBA_Stoerung].soll 		= ft.leds[keyboard][LED_FBA_Stoerung].stored;
		ft.leds[keyboard][LED_FBA_Stoerung].ist 		= tDUMMY;
		ft.leds[keyboard][LED_FBA_Fernalarm].soll 	= ft.leds[keyboard][LED_FBA_Fernalarm].stored;
		ft.leds[keyboard][LED_FBA_Fernalarm].ist 		= tDUMMY;
		ft.leds[keyboard][LED_FBA_Betrieb].soll 		= ft.leds[keyboard][LED_FBA_Betrieb].stored;
		ft.leds[keyboard][LED_FBA_Betrieb].ist 			= tDUMMY;
	}

	switch_ebene(lvl_unknown);
	//SetLed(REL_STOER, tLED_ON); in DispFatInformation() wurde eingeschaltet -> nicht hier wieder aus da auch nach Lampentest aufgerufen: evtl. noch Stoerung etc.
}

void SetLedAllOff(void)//SH251203
{
	Tdevice display = get_display();

	FT_Set_LED(display, LED_HGB, tLED_OFF);
	//LEDs
	if (display == devFAT_FT)
	{
		FT_Set_LED(devFAT_FT, 	LED_FAT_Betrieb, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Alarm, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Stoer, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Ab, tLED_OFF);

		FT_Set_LED( devFAT_FT,  LED_FAT_KeyUp, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_KeyDown, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_KeyLevel, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_KeyAkustik, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Zusatz1, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Zusatz2, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Zusatz3, tLED_OFF);
		FT_Set_LED( devFAT_FT,  LED_FAT_Zusatz4, tLED_OFF);
	}
	if( (display == devSIT_FT) || (display == devWA_FT) )
	{
		FT_Set_LED(display, LED_SIT_Betrieb, tLED_OFF);
		FT_Set_LED(display, LED_SIT_Alarm, tLED_OFF);
		FT_Set_LED(display, LED_SIT_Stoer, tLED_OFF);
		FT_Set_LED(display, LED_SIT_Ab, tLED_OFF);
		FT_Set_LED(display, LED_SIT_Voralarm, tLED_OFF);
		FT_Set_LED(display, LED_SIT_KeyUp, tLED_OFF);
		FT_Set_LED(display, LED_SIT_KeyDown, tLED_OFF);
		FT_Set_LED(display, LED_SIT_KeyLevel, tLED_OFF);
		FT_Set_LED(display, LED_SIT_KeyAkustik, tLED_OFF);
		if (display == devWA_FT)
		{
			FT_Set_LED(display, LED_SIT_RevAlarm, tLED_OFF);
			FT_Set_LED(display, LED_SIT_Revision, tLED_OFF);
			FT_Set_LED(display, LED_SIT_Gateway, tLED_OFF);
		}
	}
	if (get_keyboard() == devFBA_FT) {
		FT_Set_LED(devFBA_FT, LED_FBA_Brandalarm, tLED_OFF);
		FT_Set_LED(devFBA_FT, LED_FBA_Stoerung, tLED_OFF);
		FT_Set_LED(devFBA_FT, LED_FBA_Fernalarm, tLED_OFF);
		FT_Set_LED(devFBA_FT, LED_FBA_Betrieb, tLED_OFF);
	}
	SetLed(SUMMER, tSuOFF);
	LedTask();
	//CommTxString(COM7, "\tSetLedAllOff");//
}


int Lampentest(void)
{
	//SH260922 FT_Set_LED ersetzt durch FT_Set_LED_temp
	static int which_iteration = 0;
	char szDispString[25] = {0};

	if (0 == which_iteration)
		lampentest_state = LAMPENTEST_RUNNING;

	if (is_device(devFBF_C)) {
		const uint8_t MAX_LED_NUM = 8;

		switch (which_iteration) {
			case 0:
				printDbgLevel(DebugAnzeigeInfo, "Lampentest ", "beginnt");
				DispBlackScr();
				FT_Set_LED_temp(devFBF_C, LED_HGB, tLED_ON);
				for (uint8_t led_iterator = 1; led_iterator <= MAX_LED_NUM; led_iterator++) {
					if (is_led_used(devFBF_C, led_iterator))
						FT_Set_LED_temp(devFBF_C,	led_iterator, tLED_ON);
				}
				if (!sysconpro_config.SummerPermanentAus())
					SetLed(SUMMER,tSuON);
				LedTask();
				which_iteration++;
				return 2500;
		case 1: //2s: Display weiss, LED normal
				SetLed(SUMMER,tSuOFF);
				LedTask();
				DispClrScr();//Display weiss
				which_iteration++;
				return 2500;
		case 2:
				//Zeile1 Alarmzähler
				FT_Set_LED_temp(get_display(), LED_HGB, tLED_ON);
				//Zeile4 Alarmzaehler
				strcpy(szDispString, "Alarmzähler:");
				if (BMZ_AL_COUNT == 0)
					strcat(szDispString," n. verfügbar");//SH220120 //mit Punkt am Ende macht Reset=Watchdog
				else
					sprintf(&szDispString[strlen(szDispString)], " %d", BMZ_AL_COUNT);
				DispString(firstline(), 0, szDispString);
				//Zeile2-3 leer

				// Als alterinatives Geraet anzeigen
				if(sysconpro_config.AlsAlternativesGeraetAusgeben())	//SH230329
					DispString(2, 0, "  Nur FBF-B Funktionen!  ");

				memset(szDispString, 0, sizeof(szDispString));
				//Zeile4 Firmware + FT-Version
				sprintf(szDispString, "%s (FT%d)", szAnpassung, ft.fat_version);
				DispString(4, 0, szDispString);
				which_iteration++;
				return 7500;			// Laut Norm: 15s Alarmzaehler-Anzeige und zur Haelfte die 4. Zeile wechseln (FT-Version -> Build)
			case 3:
				DispClrLine(4);//Zeile1 bleibt, Zeile2-3 war leer
				//Zeile4: Build
				memset(szDispString, 0, sizeof(szDispString));
				sprintf(szDispString, "Build: %s", get_s_build());
				DispString(4, 0, szDispString);
				which_iteration++;
				return 7500;
			case 4: //16s: Timer stopp
				which_iteration = 0;
				if (lampentest_state != LAMPENTEST_FINISHED) {
					LedStateRuecksichern();
					lampentest_state = LAMPENTEST_FINISHED;
				}
				printDbgLevel(DebugAnzeigeInfo, "Lampentest ", "beendet");
				return 0;
			default:
				printDbgLevel(DebugError, "Lampentest ", "Logischer Fehler in Funktion");
				return 0;
		}
	} else {
		switch(which_iteration) {
			case 0:
			{
				printDbgLevel(DebugAnzeigeInfo, "Lampentest ", "beginnt");
				FT_Set_LED_temp(get_display(), LED_HGB, tLED_ON);
				DispBlackScr();//SH220111
				//CommTxString(COM1, "\tSTART LAMPENTEST");//
				Tdevice display = get_display();
				Tdevice keyboard = get_keyboard();

				//LEDs
				if (display == devFAT_FT)
				{
					FT_Set_LED_temp(devFAT_FT, 	LED_FAT_Betrieb, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Alarm, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Stoer, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Ab, tLED_ON);

					FT_Set_LED_temp( devFAT_FT,  LED_FAT_KeyUp, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_KeyDown, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_KeyLevel, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_KeyAkustik, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Zusatz1, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Zusatz2, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Zusatz3, tLED_ON);
					FT_Set_LED_temp( devFAT_FT,  LED_FAT_Zusatz4, tLED_ON);
				}
				if (keyboard == devFBF_FT)
				{
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_Betrieb, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_UEausg, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_BMZrueck, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_AkustikAb, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_UEAb, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_LAausg, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_BFSab, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_KeyUEab, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_KeyAkustik, tLED_ON);
					FT_Set_LED_temp( devFBF_FT,  LED_FBF_KeyBFSab, tLED_ON);
				}
				if( (display == devSIT_FT) || (display == devWA_FT) )
				{
					FT_Set_LED_temp(display, LED_SIT_Betrieb, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_Alarm, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_Stoer, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_Ab, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_Voralarm, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_KeyUp, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_KeyDown, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_KeyLevel, tLED_ON);
					FT_Set_LED_temp(display, LED_SIT_KeyAkustik, tLED_ON);
					if (display == devWA_FT)
					{
						FT_Set_LED_temp(display, LED_SIT_RevAlarm, tLED_ON);
						FT_Set_LED_temp(display, LED_SIT_Revision, tLED_ON);
						FT_Set_LED_temp(display, LED_SIT_Gateway, tLED_ON);
					}
				}
				if (keyboard == devFBA_FT) {
					FT_Set_LED_temp(keyboard, LED_FBA_Brandalarm, tLED_ON);
					FT_Set_LED_temp(keyboard, LED_FBA_Stoerung, tLED_ON);
					FT_Set_LED_temp(keyboard, LED_FBA_Fernalarm, tLED_ON);
					FT_Set_LED_temp(keyboard, LED_FBA_Betrieb, tLED_ON);
				}
				if (!sysconpro_config.SummerPermanentAus())
					SetLed(SUMMER, tSuON);
				LedTask();
				which_iteration++;
				return 1000;
			}
			case 1:
			{
				DispClrScr();//Display weiss
				// MS240124: Laut Norm muss Summer klingeln bis Taste nicht mehr gedrueckt -> StopAllgLampentest SetLed(SUMMER, tSuOFF);//SH231127
				which_iteration++;
				return 1000;
			}
			case 2: //4s: anzeige Alarmzaehler, Firmware...
			{
					//0 "Lampentest"
					DispString(0,7, (char *)s_lampentest[currentLanguage]);
					//1 Schraner GmbH+Geraet+FT-Firmwareversion
					// SIT und WebAcc werden in fbf_version gespeichert. TODO: Evtl. immer in fat_version speichern, wenn nur ein Geraet?
					sprintf(szDispString, "SCHRANER GmbH (FT%d)", ft.fat_version == 0 ? ft.fbf_version : ft.fat_version);
					DispString(1,0,szDispString);
					//2 Anpassung "NSC Soution F1/F2"
					memset(szDispString, 0, sizeof(szDispString));
					if(COM_BMZ==COM_CAN) //SH230112
						sprintf(szDispString, "%s CAN", szBMZTyp);
					else
						sprintf(szDispString, "%s COM%d", szBMZTyp, COM_BMZ);
					DispString(2, 0, szDispString);
					//3 Firmware "NSCS_F1F1_FAT_..."
					DispString(3, 0, szAnpassung);//BOSCH_EAPS_SM4_01a00
					//4 Build "Build 28.2.2023"
					memset(szDispString, 0, sizeof(szDispString));
					sprintf(szDispString, "Build: %s", get_s_build());
					DispString(4,0,szDispString);
					//5 Textmodus "Texte Plug and Play"
					switch (PlugPlayActiv) //SH221005
					{
						case 0x01 :     DispString(5,0,"Texte Plug and Play");			break;
						case 0x02 :     DispString(5,0,"Texte Syscon");							break;
						case 0x03 :     DispString(5,0,"Texte Syscon + PlugPlay");	break;
						default:        DispString(5,0,"Texte ???");								break;//???
					}
					//UGISBus-Adresse "UGISBus n. aktiv..."
					DispString(6, 0, get_s_ugis_info());
					//7 Terminierung
					DispString(7, 0, get_s_terminierung_bmz(sysconpro_config.BMZSchnittstelleTerminierungAktiv()));
					which_iteration++;
					return 4000;
				}
				case 3:
				{
					which_iteration = 0;
					printDbgLevel(DebugAnzeigeInfo, "Lampentest ", "beendet");
					//CommTxString(COM1, "\tSTOPP LAMPENTEST");//
					// Der letzte macht das Licht aus. Wenn Taste Summer bereits losgelassen, dann hier ruecksichern und Summer aus, sonst in StoppSummerLEDsLampentest
					if (lampentest_state == LAMPENTEST_STOPPED) {
						SetLed(SUMMER, tSuOFF);
						LedTask();
						LedStateRuecksichern();
						lampentest_state = LAMPENTEST_FINISHED;
					// Lampentest im Prinzip fertig, aber noch warten, bis Taste Summer Ab wieder losgelassen wurde (s. StoppSummerLEDsLampentest)
					} else if (lampentest_state == LAMPENTEST_RUNNING) {
						which_iteration = 3;
						return 200;			// 200ms warten solange Taste Summer noch gedrueckt
					}
					return 0;
				}
				default:
				{
					printDbgLevel(DebugAnzeigeInfo, "Lampentest ", "Fehlerhaft beendet");
					return 0;
				}
		}
		return 0;
	}
}


// fuer SIT/WA/FAT
void StoppSummerLEDsLampentest(bool is_immediately) {
	// Lampentest laeuft noch
	if (lampentest_state != LAMPENTEST_FINISHED) {
		// kann jetzt beendet werden. Bei FBF-C direkt beenden
		if (is_immediately || lampentest_state == LAMPENTEST_STOPPED || is_device(devFBF_C)) {
			SetLed(SUMMER, tSuOFF);
			LedTask();
			LedStateRuecksichern();
			lampentest_state = LAMPENTEST_FINISHED;
		// anzeigen, dass er beendet werden kann
		} else {
			lampentest_state = LAMPENTEST_STOPPED;
		}
	}

	return;
}

void StartWartungsmodus(void)//wenn LED aus Arr abgeholt
{
	printDbgLevel(DebugFrontendInfo, "Wartungsmodus ", "Start");
	//CommTxString(COM1, "\tWartungsmodus allg. start");//

	FT_Set_LED(devWA_FT, LED_SIT_Revision, tLED_ON);//SH250917 nur webacc
	SetLed(LED_DIAG_ESPA_GE,tLED_ON);	//LED65 Stoerung ESPA/mobileF SH250917
	SetLed(SUMMER, tSuOFF);
	GetSetResetIFStatus(SET_STATUS, FT_Wartungsmodus); //-> ueberall pruefen: if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)

	tmUnix_t unix_timeout;
	uint64_t secs_until_timeout = 0;
	ReadTimeRTC();																													// Zeit aktualisieren
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);										// Unix-Zeit berechnen

	// bis zum naechsten Tag, 18 Uhr
	if (current_time.tm_hour >= 17) {
		secs_until_timeout += 18 * 60 * 60;																		// Sekunden von Mitternacht bis 18 Uhr
		secs_until_timeout += (24 - (current_time.tm_hour + 1)) * 60 * 60;		// Sekunden ab der naechsten vollen Stunde bis kommende Mitternacht
	// bis heute, 18 Uhr
	} else {
		secs_until_timeout += (18 - (current_time.tm_hour + 1)) * 60 * 60;		// Sekunden ab der naechsten vollen Stunde bis 18 Uhr
	}
	secs_until_timeout += (60 - current_time.tm_min - 1) * 60;							// Sekunden ab der naechsten vollen Minute bis zur naechsten vollen Stunde
	secs_until_timeout += 60 - current_time.tm_sec;													// Sekunden bis zur naechsten vollen Minute

	unix_timeout = unix_time + secs_until_timeout;

	ResetTimerNewEndTime(m_Timer_ResetWartungsmodus, secs_until_timeout * 1000);
	ReStartTimer(m_Timer_ResetWartungsmodus);

	wartungsmodus_timeout = unix_timeout;
	SysEvent2Flash("INF022 Start Wartungsmodus");//max. 27Zeichen:
}

void OnTimerResetWartungsmodus(void)//wirklich nach Timer oder wenn Tastenkombi(FAT und SIT-FT): auch Status im UGIS verteilen
{
	FBFLed2Arr(State_Wartungsmodus, tLED_OFF);//SH250917 im UGIS verteilen
	//StoppWartungsmodus(); unnoetig weil wenn Led abholen
	//CommTxString(COM1, "\tWartungsmodus Timer stopp");//
	StoppTimer(m_Timer_ResetWartungsmodus);
	SysEvent2Flash("INF022 Reset Wartungsmodus");//max. 27Zeichen:
}
void StoppWartungsmodus(void)//SH250917 getrennt von OnTimer: wenn LED empfangen wirklich abschalten (ohne LED erneut senden)
{
	printDbgLevel(DebugFrontendInfo, "Wartungsmodus ", "Stop");

	//FT-Led nur Webacc
	FT_Set_LED(devWA_FT, LED_SIT_Revision, tLED_OFF);//SH250917 nur webacc LED am FT

	//LED65 = ESPA/mobuileF-Status wieder normal
	if (t_IfNo != EspaInterface)//gibt ESPA
	{
		if(EspaInterface == t_IfError || EspaInterface == t_IfConfError) 	SetLed(LED_DIAG_ESPA_GE,tLED_ON);//LED65
		else if(EspaInterface == t_IfRunning || EspaInterface == t_IfYes) SetLed(LED_DIAG_ESPA_GE,tBLINK);// oder LED65 tLED_1HZ
	}
	if (t_IfNo != mobileFInterface)//gibt mobileF
	{
		if(mobileFInterface == t_IfError || mobileFInterface == t_IfConfError) 	SetLed(LED_DIAG_ESPA_GE,tLED_ON);//LED65
		else if(mobileFInterface == t_IfRunning || mobileFInterface == t_IfYes) SetLed(LED_DIAG_ESPA_GE,tBLINK);// oder LED65 tLED_1HZ
	}
	else SetLed(LED_DIAG_ESPA_GE,tLED_OFF);//kein mobileF oder ESPA

	//IfStatus
	GetSetResetIFStatus(RESET_STATUS, FT_Wartungsmodus);
	//CommTxString(COM1, "\tWartungsmodus stopp(Timer/Taste/Led)");//
	StoppTimer(m_Timer_ResetWartungsmodus);
	SysEvent2Flash("INF022 Stop Wartungsmodus");//max. 27Zeichen:
}



/**
 * \brief Prueft ob ein langer Tastendruck fuer zwei Tasten vorliegt
 *
 * \param seconds Zu pruefende Dauer Tastendruck
 * \param allowed_diff_milliseconds Erlaubte unterschiedliche Dauer des Tastendrucks in Millisekunden
 * \param device Geraet, fuer das geprueft werden soll
 * \param key1 Eine Taste
 * \param key2 Die andere Taste
 *
 * \return true, wenn der abgefragte lange Tastendruck der zwei Tasten vorliegt, sonst false
 *
 * Nutzt den laengeren Druck der zwei Tasten als Referenz (wenn eine Taste mind. \see seconds gedrueckt wurde
 * und die andere Taste maximal \see allowed_diff_milliseconds ms kuerzer, wird true zurueckgegeben).
 */
bool isZweiTastenLangerDruck(uint8_t seconds, uint32_t allowed_diff_milliseconds, Tdevice device, uint8_t key1, uint8_t key2) {

	// Beide Tasten nicht lang genug gedrueckt -> zurueck (ft.tasten ist in 100ms)
	if (ft.tasten[device][key1] < seconds * 10 && ft.tasten[device][key2] < seconds * 10)
		return false;

	int diff = abs(ft.tasten[device][key1] - ft.tasten[device][key2]);	// diff in 100ms

	// diff in ms ausrechnen
	if (diff * 100 <= allowed_diff_milliseconds)
		return true;
	else
		return false;
}

bool isEineTasteLangerDruck(void)//SIT/FAT: nur eine Taste lange gedrueckt: return true SH250912
{
	uint8_t Anz=0, device=0;//Anzahl Tasten
	Tdevice display = get_display();
	if(display==devSIT_FT || display==devFAT_FT || display==devWA_FT) Anz=4;
	//else if(myDisplay==devFBA_FT) Anz=2; FBA und FBF-D kein Display - nur myKeyboard
	//else if(myDisplay==devFBF_FT) Anz=4;
	else if(display==devFBF_C) Anz=8;
	else return true;//kein FT eigentlich keine Taste gedrueckt
	//CommTxString(COM1, "\tmyDisplay,Anz:");CommTxChar(COM1, myDisplay);CommTxChar(COM1, Anz);//

	if(display==devWA_FT)device=devSIT_FT;//Tasten in myKeyboard!!
	else device=display;//

	for(uint8_t j=1;j<Anz;j++)
		for(uint8_t i=2;i<=Anz;i++)
			if( (i!=j) && (ft.tasten[device][i] >= 10) && (ft.tasten[device][j] >= 10) )
			{
				//CommTxString(COM1, "\t2Tasten:");CommTxChar(COM1, i);CommTxChar(COM1, j);//
				return false;//sind 2Tasten gedrueckt oder keine
			}
	return true;// 1Tasten gedrueckt
}


/**
 * \brief Preuft ob eine LED auf einem Geraet benutzt wird
 *
 * \param device Geraet
 * \param led LED (nach FT-Protokoll)
 *
 * \return true, wenn die LED benutzt wird, sonst false
 */
bool is_led_used(Tdevice device, uint8_t led) {
	if (led == 0)
		return false;

	if (device == devSM4)
		return false;

	if (device == devFBF_C && led > LED_FBFC_MAX)
		return false;

	if (device == devFAT_FT && led > LED_FAT_MAX)
		return false;

	if ((device == devSIT_FT || device == devWA_FT) && led > LED_SIT_MAX)
		return false;

	if (device == devFBF_FT && led > LED_FBF_MAX)
		return false;

	if (device == devFBF_C && (led == LED_FBFC_notused1 || led == LED_FBFC_notused2))
			return false;

	if (device == devFAT_FT && led == LED_FAT_notused1)
		return false;

	if (device == devFBA_FT && (led > LED_FBA_MAX || led == LED_FBA_notused0))
		return false;

	return true;
}

/**
 * \brief Handelt es sich um eine Taste?
 *
 * \param device zu pruefendes Geraet
 * \param taste zu pruefende Zahl
 *
 * \return true, wenn es sich um eine Taste des Geraets handelt, sonst false.
 *
 * \details
 * False z.B. wenn es sich um einen DIP handelt
 */
bool is_taste(Tdevice device, uint8_t taste) {

	switch (device) {
		case devFAT_FT:
			return taste >= KEY_FAT_Up && taste <= KEY_FAT_Akustik;
			break;
		case devFBF_FT:
			return taste >= KEY_FBF_Akustik && taste <= KEY_FBF_UEPruefen;
			break;
		case devSIT_FT:
		case devWA_FT:
			return taste >= KEY_SIT_Up && taste <= KEY_SIT_Akustik;
			break;
		case devFBF_C:
			return taste >= KEY_FBFC_Alarmier && taste <= KEY_FBFC_BfScroll;
			break;
		case devFBA_FT:
			return taste >= KEY_FBA_Akustik && taste <= INPUT_FBA_Fernalarm && taste != KEY_FBA_notused0 && taste != KEY_FBA_notused1;
		default:
			return false;
	}
}


/*
void UpDateFatLED_FT(void) //nicht genutzt - nur Test
{
	uint8_t j;
	if (myDisplay != devFAT_FT)			// Kein FAT also nichts machen
		return;
	for(j=1; j<LED_FAT_Anz+1; j++)
	{
		LedFtStateArr[devFAT_FT][j].Update = 1;
	}
}
*/

//***************************************************
//Funktion:	onTimerBF_LedAkustikAb
//			Bei BF(nicht FBF) an Brandwarn ist Taste nur zum stummschalten = leuchtet als Betätigung 2sec nach
//In:
//Out:
//***************************************************
void onTimerBF_LedAkustikAb(void)
{
	StoppTimer(m_TimerBF_LedAkustikAb);
	//CommTxString(COM1, "\tTimer AkAb Auto-losgelassen");CommTxChar(COM1,get_keyboard() );CommTxChar(COM1,isTasterAkustikAbPressed );//
	FT_Set_LED(get_keyboard(), FT_TasteAkustikAb, tLED_OFF);//LED an meinem FT
	FBFTaste2Arr(Taste_Akustik	, T_UP);//ueberall Taste loesen
	FBFLed2Arr(LED_Key_AK, tLED_OFF);//ueberall LED in Taste aus
	isTasterAkustikAbPressed = T_UP;//!isTasterAkustikAbPressed;
/*
#ifdef deviceFAT6
	SetLed(LED_FBF_KeyAkustik, tLED_OFF);//Beleuchtung Taste nur 2sec SH221213 LED_FBF_TASTAKA->LED_FBF_KeyAkustik
#else//FAT_FT
	//FBFLed2Arr(LED_Key_AK, tLED_OFF);
	FT_Set_LED(devFBF_FT, LED_FBF_KeyAkustik, tLED_OFF);//LED direkt
#endif
*/
}

