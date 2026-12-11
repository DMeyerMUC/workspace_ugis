/*
 * anzeige.c
 *
 *  Created on: 03.01.2020
 *      Author: DMeyer
 *  Updated on: 15.07.2024
 *      Author: Max Schleifer
 */


#include "anzeige.h"

#include <stdio.h>				// sprintf
#include <string.h>				// memset
#include <stdbool.h>			// bool
#include <limits.h>

#include "long_reset.h"

#include <r_rtc_rx_if.h>	// R_RTC_Read

#include "meldungen.h"		// MELDUNG_T
#include "timeUTC.h"			// tmUnix_t
#include "rtc.h"					// current_time
#include "timer.h"				// Timer
#include "syscon.h"				// deviceConfig
#include "device_hw/display.h" // DispClrScr
#include "UGISbus.h"
#include "strings.h"
#include "timeUTC.h"
#include "frontend.h"
#include "watchdog.h"
#include "history.h"
#include "fbf.h"

/////////////////////// KONSTANTEN //////////////////////////
const int HGB_TIMEOUT_MS 			= 30000;						/**< Timeout fuer Hintergrundbeleuchtung */
static int DISPLAY_TIMEOUT_MS() {									/**< Timeout fuer "Display neu aufsetzen" */
	if (is_device(devFBF_C))
		return 15000;
	else
		return 30000;
}
const int HISTORY_TIMEOUT_MS 	= 30000;						/**< Timeout fuer History */
const int CONTRAST_TIMEOUT_MS = 8000;							/**< Timeout fuer Kontrast */
static int SCROLL_TIMEOUT_MS() {									/**< Timeout fuer Scrollen */
	if (is_device(devFBF_C))
		return 15000;
	else
		return 30000;
}

/** \brief Zeigt an, dass ein in StoppOrResetCounter/OnTimer10ms verwalteter Counter nicht aktiv ist */
const int CTR_NOT_ACTIVE 			= -1;
//////////////////// KONSTANTEN ENDE ////////////////////////


////////////////////// VARIABLEN ////////////////////////////

/** \brief Alle 10ms aufgerufener Timer */
timer_t m_Timer_10ms 					= INIT_TIMER;
/** \brief Timer fuer Special States (weiterblaettern etc.) */
timer_t m_Timer_special_state = INIT_TIMER;

///////////////////// VARIABLEN ENDE ////////////////////////

/** \brief Enum fuer die moeglichen Zustaende in der letzten Zeile. */
typedef enum {
	lastline_cursor_time							= 0x000,	/**< Prio 11: Cursor oder Uhrzeit */
	lastline_none											= 0x001,	/**< Prio 1: Display besetzt */
	lastline_leitungsstoerung_bmz			= 0x002,	/**< Prio 2: Leitungsstoerung BMZ */
	lastline_daitem_bmz_rueckstellen 	= 0x004,  /**< Prio 3: Bei Daitem und Alarm: Unten BMZ Rueckstellen anzeigen */
	lastline_no_connection_ft12				= 0x008,	/**< Prio 4: Keine Verbindung Frontend 1 und 2 */
	lastline_no_connection_ft1				= 0x010,	/**< Prio 5: Keine Verbindung Frontend 1 */
	lastline_no_connection_ft2				= 0x020,	/**< Prio 6: Keine Verbindung Frontend 2 */
	lastline_leitungsstoerung_ugis		= 0x040,	/**< Prio 7: Leitungsstoerung UGIS */
	lastline_address_fail_ugis				= 0x080,	/**< Prio 8: Adresse UGIS fehlerhaft */
	lastline_address_double_ugis			= 0x100,	/**< Prio 9: Adresse UGIS doppelt */
	lastline_smartryx_revision				= 0x200,	/**< Prio 10: Revision Smartryx */
	lastline_wartungsmodus						= 0x400,	/**< Prio 11: Wartungsmodus */
} lastline_t;


const char *s_lastline(lastline_t mode) {
	switch (mode) {
		case lastline_cursor_time:
			return "Cursor/Uhrzeit";
		case lastline_none:
			return "none";
		case lastline_leitungsstoerung_bmz:
			return "Leitungsstrng BMZ";
		case lastline_daitem_bmz_rueckstellen:
			return "BMZ Rueck";
		case lastline_no_connection_ft12:
			return "K. Verb. FT1/2";
		case lastline_no_connection_ft1:
			return "K. Verb. FT1";
		case lastline_no_connection_ft2:
			return "K. Verb. FT2";
		case lastline_leitungsstoerung_ugis:
			return "Leitungsstrng UGIS";
		case lastline_address_fail_ugis:
			return "Adr. UGIS fehlerhaft";
		case lastline_address_double_ugis:
			return "Adr. UGIS doppelt";
		case lastline_smartryx_revision:
			return "Smartryx-Rev.";
		case lastline_wartungsmodus:
			return "Wartungsmod.";
		default:
			return "unknown";
	}
}

/** \brief Enum fuer die verschiedenen Timer-Counter. */
enum counter_type {
	HGB_COUNTER,											/**< Hintergrundbeleuchtung */
	SEC_COUNTER,											/**< Jede Sekunde */
	DISPLAY_TIMEOUT_COUNTER,					/**< Display-Timeout (neu aufsetzen) */
	TEN_MS_COUNTER,										/**< Alle 10ms */
	STOPP_SPECIAL_GENERIC_MS_COUNTER,	/**< Timer fuers Stoppen der generischen Display-Ausgabe */
};

const char *const s_counter_type[] = {
	[HGB_COUNTER] 										= "HGB_COUNTER",
	[SEC_COUNTER] 										= "SEC_COUNTER",
	[DISPLAY_TIMEOUT_COUNTER] 				= "DISPLAY_TIMEOUT_COUNTER",
	[TEN_MS_COUNTER] 									= "TEN_MS_COUNTER",
	[STOPP_SPECIAL_GENERIC_MS_COUNTER] 	= "STOPP_SPECIAL_GENERIC_MS_COUNTER"
};

/** \brief Enum fuer die verschiedenen Zustande der Timer-Counter. */
enum counter_state {
	COUNTER_STOPP,			             	/**< Timer stoppen */
	COUNTER_RESET										 	/**< Timer zuruecksetzen (neu starten) */
};

const char *const s_counter_state[] = {
	[COUNTER_STOPP] 									= "STOPP",
	[COUNTER_RESET] 									= "RESET"
};

const char * const s_ebene[] = {
	[lvl_none]												= "none",
	[lvl_unknown]											= "unknown",
	[lvl_auto]												= "auto",
	[lvl_alarm]												= "alarm",
	[lvl_stoerung]										= "stoerung",
	[lvl_abschaltung]									= "abschaltung",
	[lvl_brandfallsteuerung]					= "brandfallsteuerung",
	[lvl_ruhe]												= "ruhe",
	[lvl_letzter_alarm]								= "letzter_alarm",
	[lvl_voralarm]										= "voralarm",
	[lvl_revision]										= "revision",
	[lvl_lampentest]									= "lampentest",
	[lvl_history]											= "history",
	[lvl_contrast]										= "contrast",
	[lvl_dispfatinformation]					= "dispfatinformation",
	[lvl_generic]											= "generische Display-Ausgabe"
};

/**
 * \brief Enum, das fuer die Funktion is_in_level benutzt wird,
 * um mit einem uebergebene level_t und Flags zu pruefen, ob
 * eine der Flags in der level_t vorhanden ist. level_t kann
 * hierfuer nicht genutzt werden, da den Eintraegen strings
 * zugewiesen werden (s_ebene) und das Array s_ebene somit
 * sehr, sehr gross waere.
 */
enum lvl {
	no = 1 << 0,		/** lvl_none */               /**< no */
	un = 1 << 1,		/** lvl_unknown */            /**< un */
	au = 1 << 2,		/** lvl_auto */               /**< au */
	al = 1 << 3,		/** lvl_alarm */              /**< al */
	st = 1 << 4,		/** lvl_stoerung */           /**< st */
	ab = 1 << 5,		/** lvl_abschaltung */        /**< ab */
	bf = 1 << 6,		/** lvl_brandfallsteuerung */ /**< bf */
	ru = 1 << 7,		/** lvl_ruhe */               /**< ru */
	la = 1 << 8,		/** lvl_letzter_alarm */      /**< la */
	va = 1 << 9,		/** lvl_voralarm */          /**< va */
	re = 1 << 10,		/** lvl_revision */          /**< re */
	lt = 1 << 11,		/** lvl_lampentest */        /**< lt */
	hi = 1 << 12,		/** lvl_history */           /**< hi */
	co = 1 << 13,		/** lvl_contrast */          /**< co */
	di = 1 << 14,		/** lvl_dispfatinformation *//**< di */
	ge = 1 << 15,		/** lvl_generic */           /**< ge */
};


const char * const s_special_state[] = {
	[special_none]										= "none",
	[special_lampentest]							= "lampentest",
	[special_dispfatinformation]			= "dispfatinformation",
	[special_contrast]								= "contrast",
	[special_history]									= "history",
	[special_next_page]								= "next_page",
	[special_generic]               	= "generisch",
};

const char * const s_scroll[] = {
	[scroll_none] 										= "none",
	[scroll_up]												= "up",
	[scroll_down] 										= "down",
	[scroll_both] 										= "both",
};

/**	\brief Enum fuer Summer-Einstellung Stoerung/Abschaltung */
enum summer_settings {
	SUMMER_OFF,												/**< Summer aus */
	SUMMER_PULSE,											/**< Summer pulsierend */
	SUMMER_ON,												/**< Summer an */
};

/** \brief Enum, um anzuzeigen, wo eine Meldung im Display ausgegeben werden soll. */
enum oben_unten {
	OBEN,
	UNTEN
};


/** \brief Struktur fuer den aktuellen Zustand der letzten Zeile. */
struct printed_lastline {
	lastline_t lastline;									/**< Was wird angezeigt? */
	/** \brief Union fuer evtl. zusaetzliche Informationen, die in der letzten Zeile angezeigt werden. */
	union info {					
		uint8_t address;										/**< Adresse UGIS/BMZ */
		tmUnix_t timeout;										/**< Timeout Wartungsmodus / Smartryx Revision */
	} info;
};

/** \brief Struktur zum Zwischenspeichern der aktuell angezeigten Meldungen. */
struct show_meldung {
	MELDUNG_T *show_oben;									/**< Meldung, die oben angezeigt wird (oder NULL) */
	MELDUNG_T *show_unten;								/**< Meldung, die unten angezeigt wird (oder NULL) */
};

/** \brief Struktur fuer die Timer, die in StoppOrResetCounter/OnTimer10ms verwaltet werden. */
struct timer_counters {
	int hgb_counter;																											/**< Fuer Timeout Hintergrundbeleuchtung */
	int sec_counter;																											/**< Jede Sekunde */
	int display_timeout_counter;        																	/**< Fuer Display-Timeout (neu aufsetzen) */
	int ten_ms_counter;																										/**< Alle 10ms */
	int beep_bmz_leitungsstoerung_60s_seconds_passed;											/**< Summer Beep bei Leitungsstoerung (jede Min), jede Sekunde hoch, wenn Option aktiviert */
	int beep_fat_error_and_bmz_leitungsstoerung_10min_vds_seconds_passed;	/**< Summer Beep bei Leitungs- oder FAT-Stoerung (alle 10 Mins nach VdS). Jede Sekunde hoch */
	int stopp_special_generic_ms_ctr;																			/**< Timer fuers Stoppen der generischen Display-Ausgabe */
} timer_counters = {0, 0, 0, 0, 0, 0, -1};


/** \brief Struktur fuer die Anzahl der Meldungen in den logischen Ebenen.
 *  \details Selbst wenn z.B. ein Voralarm ansteht, es aber keine reale Ebene fuer Voralarme gibt,
 *  bleibt die Ebene Voralarm leer und der Voralarm wird in der Alarmebene gezaehlt.
 *  Wenn z.B. Alarme nicht angezeigt werden sollen, wird auch kein Alarm gezaehlt. Wenn aber
 *  Voralarme angezeigt werden sollen, wird die Alarm-Ebene trotzdem mit Voralarmen gefuellt.
 *
 *  Kurz gesagt: In der Struktur werden die logischen Meldungen in jeder real existierenden Ebene
 *  gezaehlt.
 */
struct meldungen_in_logischer_ebene {
	uint16_t 	num_alarm;									/**< Anzahl der Alarme */
	MELDUNG_T *first_alarm;								/**< Erste Alarmmeldung */
	MELDUNG_T *last_alarm;								/**< Letzte Alarmmeldung */
	int16_t 	num_alarm_diff;							/**< Differenz zu vorheriger Anzahl Alarme */
	uint16_t 	num_stoerung;								/**< Anzahl der Stoerungen */
	MELDUNG_T *first_stoerung;						/**< Erste Stoerungsmeldung */
	MELDUNG_T *last_stoerung;							/**< Letzte Stoerungsmeldung */
	int16_t 	num_stoerung_diff;					/**< Differenz zu vorheriger Anzahl Stoerungen */
	uint16_t 	num_abschaltung;						/**< Anzahl der Abschaltungen */
	MELDUNG_T *first_abschaltung;					/**< Erste Abschaltungsmeldung */
	MELDUNG_T *last_abschaltung;					/**< Letzte Abschaltungsmeldung */
	int16_t 	num_abschaltung_diff;				/**< Differenz zu vorheriger Anzahl Abschaltungen */
	uint16_t 	num_brandfallsteuerung;			/**< Nur FBF-C: Anzahl der Brandfallsteuerungen */
	MELDUNG_T *first_brandfallsteuerung;	/**< Nur FBF-C: Erste Brandfallsteuerungsmeldung */
	MELDUNG_T *last_brandfallsteuerung;		/**< Nur FBF-C: Letzte Brandfallsteuerungsmeldung */
	int16_t 	num_brandfallsteuerung_diff;	/**< Nur FBF-C: Differenz zu vorheriger Anzahl Brandfallsteuerungen */
	uint16_t 	num_voralarm;								/**< WA und SIT: Anzahl der Voralarme */
	MELDUNG_T *first_voralarm;						/**< WA und SIT: Erste Voralarmmeldung */
	MELDUNG_T *last_voralarm;							/**< WA und SIT: Letzte Voralarmmeldung */
	int16_t 	num_voralarm_diff;					/**< WA und SIT: Differenz zu vorheriger Anzahl Voralarme */
	uint16_t 	num_revision;								/**< Nur WA: Anzahl der Revisionsalarme */
	MELDUNG_T *first_revision;						/**< Nur WA: Erste Revisionsalarmmeldung */
	MELDUNG_T *last_revision;							/**< Nur WA: Letzte Revisionsalarmmeldung */
	int16_t 	num_revision_diff;					/**< Nur WA: Differenz zu vorheriger Anzahl Revisionsalarme */
};

/** \brief Struktur den zukuenftigen Zustand (Wunschzustand) der Anzeige. */
struct future_state {
	bool 						is_display_timeout;			/**< Display-Timeout (Neu aufsetzen?) */
	bool 						is_hgb_timeout;					/**< HGB-Timeout (HGB aus?) */
	bool 						is_second_passed;				/**< Sekunde vergangen (fuer Cursor/Uhrzeit) */
	level_t 				switch_ebene;						/**< Ebene wechseln? */
	special_state_t special_state;					/**< Special state starten/stoppen/aendern? */
	scroll_t 				scroll;									/**< Scrollen? */
	bool 						is_summer_pressed;			/**< Wurde Summer Ab gedrueckt? */
	bool 						do_reprint_lastline;		/**< Letzte Zeile neu drucken? */
	int 	          stopp_special_generic_after_ms;	/**< Timer fuer Stoppen der generischen Display-Ausgabe */
} future_state;


/** \brief Struktur fuer den aktuellen Zustand der Anzeige. */
struct display_state {
	level_t 														current_ebene;													/**< Aktuelle Ebene */
	level_t 														old_ebene;															/**< Alte Ebene */
	struct printed_lastline 						printed_lastline;												/**< Aktueller Zustand der letzten Zeile */
	struct show_meldung 								show_meldung;														/**< Aktuell angezeigte Meldungen */
	struct meldungen_in_logischer_ebene old_meldungen_in_logischer_ebene;				/**< Alte Anzahl der Meldungen in den logischen Ebenen */
	struct meldungen_in_logischer_ebene current_meldungen_in_logischer_ebene;		/**< Aktuelle Anzahl der Meldungen in den logischen Ebenen */
} display_state;

void countLogischeEbenenMeldungen(void);
void checkSummer(void);
void checkSpecialState(void);
void checkLEDs(void);
void ebenenWechsel(void);
void checkScroll(void);
void checkLastline(void);

int MakeLightshowFAT();
int MakeLightshowFBF();
int MakeLightshowSITWA();
int MakeLightshowFBA();
int MakeLightshowFBFC();

static bool isAutoRuheEbene(void);

level_t getDisplayEbene(level_t ebene);
level_t getNextEbene(level_t prev);
void printMeldung(level_t ebene);

void printRuhetext(void);
void printObenUnten(MELDUNG_T *meldung, level_t ebene, enum oben_unten position);

MELDUNG_T *getNextScrollMsg(level_t ebene, scroll_t direction);

void countMessagesBeforeAndAfter(level_t ebene, MELDUNG_T *meldung, uint16_t *out_before, uint16_t *out_after);

void getMoreLastlineInfo(lastline_t lastline, uint8_t *address, tmUnix_t *timeout);

bool is_in_logischer_ebene(unsigned char cModus, level_t ebene);
bool is_in_level(level_t level, enum lvl flags);

void printUhrzeitOrCursor(void);

int DispFatInformation(void);
lastline_t getCurrentLastline(void);
void StoppSpecialState(void);
uint8_t firstruhetextline(void);


/**  Bei VERBOSE_DEBUG_ANZEIGE bei jedem FT_Anzeige_LED-Aufruf die aufrufende Funktion, LED und Status mit ausgeben */
#ifdef VERBOSE_DEBUG_ANZEIGE
	void FT_Anzeige_LED_Dbg(enum led_types led, zus_t state, const char *funcname, const int line);
#define FT_Anzeige_LED(led, state) FT_Anzeige_LED_Dbg(led, state, __func__, __LINE__)
	void set_current_ebene(level_t ebene, const char *funcname, const int line);
#define set_current_ebene(ebene) set_current_ebene_Dbg(ebene, __func__, __LINE__)
	void StoppOrResetCounter_Dbg(enum counter_type type, enum counter_state state, const char *funcname, const int line);
#define StoppOrResetCounter(type, state) StoppOrResetCounter_Dbg(type, state, __func__, __LINE__)
#else
	void FT_Anzeige_LED(enum led_types led, zus_t state);
	void set_current_ebene(level_t ebene);
	void StoppOrResetCounter(enum counter_type type, enum counter_state state);
#endif


/**
 * \brief Setter fuer aktuelle Ebene.
 *
 * \param ebene die neue Ebene.
 *
 * \details Die Funktion ist bewusst nicht nach aussen sichtbar! Nicht von aussen aendern. Der Setter hat als Hintergrund
 * eigentlich nur die bessere Debug-Moeglichkeit (nicht das Setzen von aussen).
 */
#ifdef VERBOSE_DEBUG_ANZEIGE
void set_current_ebene_Dbg(level_t ebene, const char *funcname, const int line) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s hat set_current_ebene in Zeile %i mit Ebene %s gerufen", funcname, line, s_ebene[ebene]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
#else
void set_current_ebene(level_t ebene) {
	printDbgLevel(DebugAnzeigeInfo, "Aktuelle Ebene ", (char *)s_ebene[ebene]);
#endif
	if (ebene != lvl_unknown)
		display_state.old_ebene = display_state.current_ebene;

	display_state.current_ebene = ebene;
}


/**
 * \brief Timer-Counter zuruecksetzen oder stoppen.
 *
 * \param type welcher Counter?
 * \param state stoppen oder zuruecksetzen?
 */
#ifdef VERBOSE_DEBUG_ANZEIGE
void StoppOrResetCounter_Dbg(enum counter_type type, enum counter_state state, const char *funcname, const int line) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s hat StoppOrResetCounter in Zeile %i mit Counter %s und State %s gerufen", funcname, line, s_counter_type[type], s_counter_state[state]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
#else
void StoppOrResetCounter(enum counter_type type, enum counter_state state) {
#endif
	switch (type) {
		case HGB_COUNTER:
			if (state == COUNTER_STOPP)
				timer_counters.hgb_counter = CTR_NOT_ACTIVE;
			else
				timer_counters.hgb_counter = 0;
			break;
		case SEC_COUNTER:
			if (state == COUNTER_STOPP)
				timer_counters.sec_counter = CTR_NOT_ACTIVE;
			else
				timer_counters.sec_counter = 0;
			break;
		case DISPLAY_TIMEOUT_COUNTER:
			if (state == COUNTER_STOPP)
				timer_counters.display_timeout_counter = CTR_NOT_ACTIVE;
			else
				timer_counters.display_timeout_counter = 0;
			break;
		case TEN_MS_COUNTER:
			if (state == COUNTER_STOPP)
				timer_counters.ten_ms_counter = CTR_NOT_ACTIVE;
			else
				timer_counters.ten_ms_counter = 0;
			break;
		case STOPP_SPECIAL_GENERIC_MS_COUNTER:
			if (state == COUNTER_STOPP)
				timer_counters.stopp_special_generic_ms_ctr = CTR_NOT_ACTIVE;
			else
				timer_counters.stopp_special_generic_ms_ctr = 0;
			break;
	}
}

/**
 * \brief Timer alle 10ms. Ggf. Flags setzen
 */
void OnTimer10ms(void) {
	// Fuer Summer an/aus bei Leitungsstoerung (Summer Leitungsstoerung Repeat)
	static bool is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping = false;

	if (timer_counters.hgb_counter != CTR_NOT_ACTIVE)
		timer_counters.hgb_counter++;
	if (timer_counters.sec_counter != CTR_NOT_ACTIVE)
		timer_counters.sec_counter++;
	if (timer_counters.display_timeout_counter != CTR_NOT_ACTIVE)
		timer_counters.display_timeout_counter++;
	if (timer_counters.ten_ms_counter != CTR_NOT_ACTIVE)
		timer_counters.ten_ms_counter++;
	if (timer_counters.stopp_special_generic_ms_ctr != CTR_NOT_ACTIVE) {
		timer_counters.stopp_special_generic_ms_ctr += 10;
	}

	// Jede Sekunde
	if (timer_counters.sec_counter % 100 == 0) {
		OnCheckSecondHistory();
		static uint8_t three_sec_beep_counter = 0;

		future_state.is_second_passed = true;
		timer_counters.sec_counter = 0;

		// Laut VdS Summer jede 10 Mins bei Leitungsstoerung und FAT-Stoerung
		if (!sysconpro_config.SummerPermanentAus() && sysconpro_config.SummerLeitungsstoerungRepeat() && (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & (ERR_BMZ | ERR_FATSTOERUNG))) {
			if (!is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping) {
				timer_counters.beep_fat_error_and_bmz_leitungsstoerung_10min_vds_seconds_passed++;
				if (timer_counters.beep_fat_error_and_bmz_leitungsstoerung_10min_vds_seconds_passed % 600 == 0) {
					SetLed(SUMMER, tSuON);
					is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping = true;
					timer_counters.beep_fat_error_and_bmz_leitungsstoerung_10min_vds_seconds_passed = 0;
				}
			// Beep 3s laufen lassen
			} else if (is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping && three_sec_beep_counter < 3) {
				three_sec_beep_counter++;
			} else if (is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping) {
				SetLed(SUMMER, tSuOFF);
				is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping = false;
			}
		}
	}

	// Falls der Fehler genau beim Beep zurueckgesetzt wird, Summer auf jeden Fall aus! Sonst sehr nervig
	if (is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping && !((GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & (ERR_BMZ | ERR_FATSTOERUNG)))) {
		SetLed(SUMMER, tSuOFF);
		is_fat_error_and_bmz_leitungsstoerung_10min_vds_beeping = false;
	}

	// Display-Timeout?
	if ((timer_counters.display_timeout_counter * 10) % DISPLAY_TIMEOUT_MS() == 0) {
		future_state.is_display_timeout = true;
		timer_counters.display_timeout_counter = CTR_NOT_ACTIVE;
		printDbgLevel(DebugAnzeigeInfo, "OnTimer10ms ", "Display-Timeout");
	}

	// HGB-Timeout?
	if ((timer_counters.hgb_counter * 10) % HGB_TIMEOUT_MS == 0) {
		future_state.is_hgb_timeout = true;
		timer_counters.hgb_counter = CTR_NOT_ACTIVE;
		printDbgLevel(DebugAnzeigeInfo, "OnTimer10ms ", "HGB-Timeout");
	}
}

/**
 * \brief Timer fuer Special-State (History, Lampentest, Kontrast, DispFatInformationen und Scroll-Timeout)
 */
void OnTimerSpecialState(void) {
	future_state.special_state = special_next_page;
	StoppTimer(m_Timer_special_state);
}

///////////////////////////////////////////////////////////////////////////////
///////////// ZUSTAENDE AENDERN/ABFRAGEN VON AUSSEN //////////////////////////
/////////////////////////////////////////////////////////////////////////////
void countLogischeMeldungen() {
	countLogischeEbenenMeldungen();
}

level_t get_current_ebene() {
	return display_state.current_ebene;
}

#ifdef VERBOSE_DEBUG_ANZEIGE
void switch_ebene_Dbg(level_t switch_ebene, const char *filename, const char *funcname, const int line) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s hat switch_ebene in Datei %s und Zeile %i mit Ebene %s gerufen", funcname, filename, line, s_ebene[switch_ebene]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
#else
void switch_ebene(level_t switch_ebene) {
#endif
	memset(dbg_msg, 0, sizeof(dbg_msg));

	t_DebugLevel debug_level = DebugAnzeigeInfo;

	switch (switch_ebene) {
		case lvl_auto:
			if (is_device(devFBF_C)) {
				sprintf(&dbg_msg[strlen(dbg_msg)], ". FBF-C kann nur explizit die Ebene wechseln.");
				debug_level = DebugAnzeigeWarning;
			}
			break;
		case lvl_alarm:
		case lvl_stoerung:
		case lvl_abschaltung:
		case lvl_brandfallsteuerung:
			if (!is_device(devFBF_C)) {
				sprintf(&dbg_msg[strlen(dbg_msg)], ". Nur das FBF-C kann explizit in eine Ebene wechseln.");
				debug_level = DebugAnzeigeWarning;
			}
			break;
		case lvl_unknown:
			break;
		default:
			sprintf(&dbg_msg[strlen(dbg_msg)], ". Ungueltige Ebene gewaehlt.");
			switch_ebene = lvl_unknown;
			debug_level = DebugAnzeigeWarning;
			break;
	}

	printDbgLevel(debug_level, dbg_msg, "");
	future_state.switch_ebene = switch_ebene;
}

bool special_state(special_state_t special_state) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s(%s)", __func__, s_special_state[special_state]);

	t_DebugLevel debug_level = DebugAnzeigeInfo;

	if (special_state == special_none) {
		sprintf(&dbg_msg[strlen(dbg_msg)], ". Ungueltiger special_state gewaehlt.");
		debug_level = DebugAnzeigeWarning;
	} else if (special_state == special_generic && (ERR_LIZENZ & GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY))) {
		// Sonst wird wenn der special_generic-Display-Modus wieder gestartet wird, die Lizenz-Fehler-Anzeige ueberschrieben (z.B. beim Verbinden mit SysconPro)
		printDbgLevel(DebugError, "Generische Display-Ansicht nicht aktiviert ", "Lizenz-Fehler aktiv");
		return false;
	} else {
		future_state.special_state = special_state;
	}

	// Bei beliebiger Display-Ausgabe alles bis auf letzte Zeile loeschen. Diese koennen anschliessend bis zum Aufruf von
	// stopp_special_generic() neu beschrieben werden
	if (special_state == special_generic) {
		StoppSpecialState();
		future_state.special_state = special_none;
		set_current_ebene(lvl_generic);
		DispClrScr();
		StoppOrResetCounter(STOPP_SPECIAL_GENERIC_MS_COUNTER, COUNTER_STOPP);
	}

	printDbgLevel(debug_level, dbg_msg, "");
	return true;
}

void stopp_special_generic(uint32_t ms_timeout) {
	if (ERR_LIZENZ & GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY)) {
		printDbgLevel(DebugError, "Special State nicht gestoppt ", "Wegen Lizenzfehler");
		return;
	}

	if (ms_timeout > 0) {
		future_state.stopp_special_generic_after_ms = ms_timeout;
		StoppOrResetCounter(STOPP_SPECIAL_GENERIC_MS_COUNTER, COUNTER_RESET);
		printDbgLevelInt(DebugAnzeigeInfo, "Beliebige Display-Ausgabe wird nach ms gestoppt.", ms_timeout, 8);
		return;
	} else {
		printDbgLevel(DebugAnzeigeInfo, "Display wieder freigegeben.", "");
		DispClrScr();
		StoppOrResetCounter(STOPP_SPECIAL_GENERIC_MS_COUNTER, COUNTER_STOPP);
		StoppSpecialState();
		future_state.do_reprint_lastline = true;
	}
}

void scroll(scroll_t direction) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s(%s)", __func__, s_scroll[direction]);

	t_DebugLevel debug_level = DebugAnzeigeInfo;

	if (direction == scroll_none) {
		sprintf(&dbg_msg[strlen(dbg_msg)], ". Ungueltige Scroll-Richtung gewaehlt.");
		debug_level = DebugAnzeigeWarning;
	} else {
		future_state.scroll = direction;
	}

	printDbgLevel(debug_level, dbg_msg, "");
}

void summer_pressed(void) {
	printDbgLevel(DebugAnzeigeInfo, "Taste Summer Ab ", "gedrueckt");
	future_state.is_summer_pressed = true;
}

void FbfTastenNoBmz(void)//SH250821 wenn keineBMZ angeschlossen trotzdem SummerAb auswerten
{
	uint8_t OutElement;
	uint8_t OutState;
	//TODO andere Tasten koennten bei Webacc an Server geschickt werden?!
	//Taste Summer nicht "mopsen" da bei manchen BMZ auch an BMZ geschickt! -> fuer Summer an diesem Geraet immer in BMZ.c abholen!

	if (true == NewFBF4BMZ(&OutElement, &OutState))
	{
		//CommTxString(COM1, "\tNoBmz aus Arr FBF-Taste: ");//
		switch (OutElement)
		{
			//case Taste_Akustik:											// T_SOUNDER (Räumungsalarm ab)
			//case Taste_Alarmierung_Ab:							// Sirene Austria: immer umschalten!
			//case Taste_Brandfall:										// BFS
			//case Taste_BMZ_Rueck:							// T_SYSTEM
			//case Taste_UE_Ab:
			//case Taste_UE_Pruefen:
			case Taste_Summer_Ab:
				//CommTxString(COM1, "Summer ab empfangen");//
				summer_pressed(); break;//SH250821
			default:
											//CommTxString(COM1,"Zentrale FBF-Taste nicht bearbeitet:");CommTxChar(COM1,OutElement);CommTxChar(COM1,OutState);//oder TR_ON //
											break;
			}//switch
	}

}


int16_t get_meldungen_in_logischer_ebene(level_t logische_ebene) {
	switch (logische_ebene) {
		case lvl_alarm:
			return display_state.current_meldungen_in_logischer_ebene.num_alarm;
		case lvl_stoerung:
			return display_state.current_meldungen_in_logischer_ebene.num_stoerung;
		case lvl_abschaltung:
			return display_state.current_meldungen_in_logischer_ebene.num_abschaltung;
		case lvl_brandfallsteuerung:
			return display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung;
		case lvl_voralarm:
			return display_state.current_meldungen_in_logischer_ebene.num_voralarm;
		case lvl_revision:
			return display_state.current_meldungen_in_logischer_ebene.num_revision;
		default:
			return 0;
	}
}
///////////////////////////////////////////////////////////////////////////////
////////////// ENDE ZUSTAENDE AENDERN/ABFRAGEN VON AUSSEN ////////////////////
/////////////////////////////////////////////////////////////////////////////

void InitAnzeige(void) {

	// future_state zuruecksetzen
	memset(&future_state, 0, sizeof(future_state));

	// display_state zuruecksetzen
	memset(&display_state, 0, sizeof(display_state));

	// Aktuell nix unten anzeigen
	display_state.printed_lastline.lastline = lastline_none;

	m_Timer_10ms = SetTimer(10, OnTimer10ms);
	// Erstmal mit 1s vorbesetzen. Wird anschliessend je nach Situation angepasst
	m_Timer_special_state = SetTimer(1000, OnTimerSpecialState);
	StoppTimer(m_Timer_special_state);

	// LED-Betrieb und HGB zu Beginn an
printDbg("TRC1030 InitAnzeige LED_Btr ","tLED_ON");
	FT_Anzeige_LED(LED_Btr, tLED_ON);
	HGB_on(DO_TIMEOUT);
	
	// Ruhetext laden
	StoreRuhetext();

	if (!fastStartActive)
		special_state(special_dispfatinformation);
	switch_ebene(lvl_unknown);
}

void ProcessAnzeige(void) {
	// Wenn kein Display: Nur DispFatInformation
	if (get_display() == devNo && get_keyboard() != devFBF_FT && future_state.special_state != special_dispfatinformation && future_state.special_state != special_next_page) {
		return;
	} else if (get_display() == devNo) {
  	checkSpecialState();
  	if (get_keyboard() == devFBF_FT)
  		checkLEDs();
  	return;
   }

	// Meldungen zaehlen und erste/letzte Meldungen setzen
	countLogischeEbenenMeldungen();

	// Summer pruefen
	checkSummer();
	// Special-State pruefen
	checkSpecialState();

	// Bei Display-Timeout neu aufsetzen (lvl_unknown), wenn in der Zwischenzeit nicht explizit gewechselt werden soll (!= lvl_none)
	if (future_state.is_display_timeout) {
		future_state.is_display_timeout = false;
		if (future_state.switch_ebene == lvl_none)
			future_state.switch_ebene = lvl_unknown;
	}

	// Ebene wechseln?
	ebenenWechsel();
	// LEDs schalten?
	checkLEDs();

	// Scrollen?
	checkScroll();
	// Aenderungen in letzter Zeile?
	checkLastline();

	// Wenn HGB-Timeout und Uhrzeit/Cursor in letzter Zeile und nicht Drahtbruchcheck (fuer konstanteren Stromverbrauch) und kein special_state dann HGB aus
	if (future_state.is_hgb_timeout && display_state.printed_lastline.lastline == lastline_cursor_time && !GetSetIsVdSSpannungsueberwachung(GET_STATUS, false) && !is_in_level(display_state.current_ebene, (enum lvl)(di | lt | ge | hi | co))) {
		future_state.is_hgb_timeout = false;
		FT_Anzeige_LED(LED_HGB_Generic, tLED_OFF);
	}

	if (future_state.stopp_special_generic_after_ms > 0
			&& timer_counters.stopp_special_generic_ms_ctr
					>= future_state.stopp_special_generic_after_ms) {
		stopp_special_generic(0);
	}
}


/**
 * \brief Zaehlen wie viele Meldungen in den logischen Ebenen liegen und setzt die ersten und letzten Meldungen.
 *
 * \details:
 * Updated 
 *		- display_state.current_meldungen_in_logischer_ebene
 *		- display_state.old_meldungen_in_logischer_ebene
 * Gibt einen Hinweis aus, wenn es Aenderungen gab und DebugAnzeigeInfo aktiv ist.
 */
void countLogischeEbenenMeldungen(void) {
	
	if(get_current_ebene()==lvl_dispfatinformation ) return;//SH260715 nicht zaehlen solange Startvorgang = danach erst AnzAL auch "neu" -> Summer an...

	display_state.old_meldungen_in_logischer_ebene = display_state.current_meldungen_in_logischer_ebene;

	memset(&display_state.current_meldungen_in_logischer_ebene, 0, sizeof(display_state.current_meldungen_in_logischer_ebene));

	MELDUNG_T *iterator = FirstMessage;

	// Alle Meldungen durchgehen und je nach Geraet/SysconPro-Option einsortieren
	while (iterator) {
		switch (iterator->cModus) {
			case SET_VORALARM:
				if (sysconpro_config.VoralarmeAnzeigen()) {
					// SIT und WA eigene Ebene fuer Voralarme
					if (is_device(devSIT_FT) || is_device(devWA_FT)) {
						display_state.current_meldungen_in_logischer_ebene.num_voralarm++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_voralarm)
							display_state.current_meldungen_in_logischer_ebene.first_voralarm = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_voralarm = iterator;
					} else {
						display_state.current_meldungen_in_logischer_ebene.num_alarm++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_alarm)
							display_state.current_meldungen_in_logischer_ebene.first_alarm = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_alarm = iterator;
					}
				}
				break;

			case SET_ALARM:
				if (sysconpro_config.AlarmeAnzeigen()) {
					display_state.current_meldungen_in_logischer_ebene.num_alarm++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_alarm)
						display_state.current_meldungen_in_logischer_ebene.first_alarm = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_alarm = iterator;
				}
				break;

			case SET_STOERUNG:
				if (sysconpro_config.StoerungenAnzeigen()) {
					display_state.current_meldungen_in_logischer_ebene.num_stoerung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_stoerung)
						display_state.current_meldungen_in_logischer_ebene.first_stoerung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_stoerung = iterator;
				}
				break;
			case SET_FATSTOERUNG:
			case SET_DEVSTOERUNG:
				if (sysconpro_config.GeraeteStoermeldungen()) {
					display_state.current_meldungen_in_logischer_ebene.num_stoerung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_stoerung)
						display_state.current_meldungen_in_logischer_ebene.first_stoerung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_stoerung = iterator;
				}
				break;
			case SET_BFSTEUERUNG:
				if (is_device(devFBF_C)) {
					display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_brandfallsteuerung)
						display_state.current_meldungen_in_logischer_ebene.first_brandfallsteuerung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_brandfallsteuerung = iterator;
				}
				break;

			case SET_ABSCHALTUNG:
				if (sysconpro_config.AbschaltungenAnzeigen()) {
					display_state.current_meldungen_in_logischer_ebene.num_abschaltung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_abschaltung)
						display_state.current_meldungen_in_logischer_ebene.first_abschaltung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_abschaltung = iterator;
				}
				break;

			case SET_SYSTEMSTOERUNG:
				if (sysconpro_config.SystemstoerungenAnzeigen()) {
					display_state.current_meldungen_in_logischer_ebene.num_stoerung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_stoerung)
						display_state.current_meldungen_in_logischer_ebene.first_stoerung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_stoerung = iterator;
				}
				break;

			case SET_SYSTEMABSCHALTUNG:
				if (sysconpro_config.SystemabschaltungenAnzeigen()) {
					display_state.current_meldungen_in_logischer_ebene.num_abschaltung++;
					if (NULL == display_state.current_meldungen_in_logischer_ebene.first_abschaltung)
						display_state.current_meldungen_in_logischer_ebene.first_abschaltung = iterator;
					display_state.current_meldungen_in_logischer_ebene.last_abschaltung = iterator;
				}
				break;

			case SET_REVISION:
				if (sysconpro_config.RevisionsalarmeAnzeigen()) {
					// WA hat eigene Revisionsalarm-Ebene
					if (is_device(devWA_FT)) {
						display_state.current_meldungen_in_logischer_ebene.num_revision++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_revision)
							display_state.current_meldungen_in_logischer_ebene.first_revision = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_revision = iterator;
					// SIT: Revisionsalarme in Voralarm-Ebene
					} else if (is_device(devSIT_FT)) {
						display_state.current_meldungen_in_logischer_ebene.num_voralarm++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_voralarm)
							display_state.current_meldungen_in_logischer_ebene.first_voralarm = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_voralarm = iterator;
					// alles andere: Alarmebene
					} else {
						display_state.current_meldungen_in_logischer_ebene.num_alarm++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_alarm)
							display_state.current_meldungen_in_logischer_ebene.first_alarm = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_alarm = iterator;
					}
				}
				break;

			case SET_TECHALARM:
				if (sysconpro_config.TechnischeAlarmeAnzeigen()) {
					if (sysconpro_config.TechnischeAlarmeAlsAlarme()) {
						display_state.current_meldungen_in_logischer_ebene.num_alarm++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_alarm)
							display_state.current_meldungen_in_logischer_ebene.first_alarm = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_alarm = iterator;
					} else {
						display_state.current_meldungen_in_logischer_ebene.num_stoerung++;
						if (NULL == display_state.current_meldungen_in_logischer_ebene.first_stoerung)
							display_state.current_meldungen_in_logischer_ebene.first_stoerung = iterator;
						display_state.current_meldungen_in_logischer_ebene.last_stoerung = iterator;
					}
				}
				break;

			default:
				break;
		}

		iterator = iterator->next;
	}

	// Differenzen zaehlen, fuer einfacheren Zugriff spaeter
	display_state.current_meldungen_in_logischer_ebene.num_alarm_diff
		= display_state.current_meldungen_in_logischer_ebene.num_alarm
			- display_state.old_meldungen_in_logischer_ebene.num_alarm;

	display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff
		= display_state.current_meldungen_in_logischer_ebene.num_stoerung
			- display_state.old_meldungen_in_logischer_ebene.num_stoerung;

	display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff
		= display_state.current_meldungen_in_logischer_ebene.num_abschaltung
			- display_state.old_meldungen_in_logischer_ebene.num_abschaltung;

	display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung_diff
		= display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung
			- display_state.old_meldungen_in_logischer_ebene.num_brandfallsteuerung;

	display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff
		= display_state.current_meldungen_in_logischer_ebene.num_voralarm
			- display_state.old_meldungen_in_logischer_ebene.num_voralarm;

	display_state.current_meldungen_in_logischer_ebene.num_revision_diff
		= display_state.current_meldungen_in_logischer_ebene.num_revision
			- display_state.old_meldungen_in_logischer_ebene.num_revision;

	// Bei Wechsel der Anzahl und Debug eine Info ausgeben
	if (isDebugLevel(DebugAnzeigeInfo)) {
		bool do_print = false;
		memset(dbg_msg, 0, sizeof(dbg_msg));
		sprintf(dbg_msg, "Aenderung bei der Anzahl der logischen Meldungen: ");
		if (display_state.current_meldungen_in_logischer_ebene.num_alarm_diff) {
			do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Alarme: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_alarm,
					display_state.current_meldungen_in_logischer_ebene.num_alarm);
		}
		if (display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff) {
			do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Stoerungen: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_stoerung,
					display_state.current_meldungen_in_logischer_ebene.num_stoerung);
		}
		if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff) {
		  do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Abschaltungen: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_abschaltung,
					display_state.current_meldungen_in_logischer_ebene.num_abschaltung);
		}
		if (display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung_diff) {
			do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Brandfallsteuerungen: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_brandfallsteuerung,
					display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung);
		}
		if (display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff) {
		  do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Voralarme: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_voralarm,
					display_state.current_meldungen_in_logischer_ebene.num_voralarm);
		}
		if (display_state.current_meldungen_in_logischer_ebene.num_revision_diff) {
			do_print = true;
			sprintf(&dbg_msg[strlen(dbg_msg)], "Revisionsalarme: %d -> %d, ",
					display_state.old_meldungen_in_logischer_ebene.num_revision,
					display_state.current_meldungen_in_logischer_ebene.num_revision);
		}
		if (do_print)
			printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
	}
}

void ResetCounterMeldungen(void)//alles auf ungueltige Werte -> neu zaehlen und LEDs aendern SH251203
{
	display_state.old_meldungen_in_logischer_ebene.num_alarm=0xFF;
	display_state.old_meldungen_in_logischer_ebene.num_stoerung=0xFF;
	display_state.old_meldungen_in_logischer_ebene.num_abschaltung=0xFF;
	display_state.old_meldungen_in_logischer_ebene.num_brandfallsteuerung=0xFF;
	display_state.old_meldungen_in_logischer_ebene.num_voralarm=0xFF;
	display_state.old_meldungen_in_logischer_ebene.num_revision=0xFF;
	//CommTxString(COM7, "\tResetCountedMsg");//
}

/**
 * \brief Pruefen ob Aenderunen beim Summer noetig sind.
 *
 * \details
 * Hinweis: Der Einfachheit halber wird der Summer wieder zurueckgesetzt,
 * sobald eine Quelle fuer Summer ausgeschaltet wird. Wenn also konfiguriert,
 * dass Summer bei Stoerung dauerhaft an und erst kommt Alarm (Summer blinkt),
 * dann kommt Stoerung (Summer dauerhaft an) und danach Alarm wieder weg, dann
 * geht der Summer aus. Falls sich jemand beschwert, kann das in Zukunft implementiert
 * werden. Ist aber nicht ganz trivial
 */
void checkSummer(void) {
	// Gabs Aenderungen in den Meldungen?
	enum meldungs_value {
		NEW,						/**< Neue Meldung */
		NO_CHANGE,			/**< Keine Aenderung */
		ZERO,						/**< Keine Meldung mehr */
	};

	// Gibt es neue Stoerungen/Abschaltungen/Alarme oder sind sie weg?
	// Nur Alarm/Stoerung/Abschaltung pruefen, da andere nicht relevant fuer Summer
	struct meldungs_uebersicht {
		enum meldungs_value alarm;
		enum meldungs_value stoerung;
		enum meldungs_value abschaltung;
		enum meldungs_value voralarm;
	} meldungsuebersicht = {NO_CHANGE, NO_CHANGE, NO_CHANGE, NO_CHANGE};

	// Keine Aenderungen
	if (!display_state.current_meldungen_in_logischer_ebene.num_alarm_diff
			&& !display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff
			&& !display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff
			&& !display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff) {

		// Keine Aenderungen und Summer gedrueckt -> Summer und LED aus
		if (future_state.is_summer_pressed) {
			future_state.is_summer_pressed = false;
			FT_Anzeige_LED(LED_KeySummerAb, tLED_OFF);
			SetLed(SUMMER, tSuOFF);
			LedTask();
		}
		return;
	}

	if (display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0) {
		meldungsuebersicht.alarm = NEW;
	} else if (display_state.old_meldungen_in_logischer_ebene.num_alarm  > 0 
			&& display_state.current_meldungen_in_logischer_ebene.num_alarm == 0) {
		meldungsuebersicht.alarm = ZERO;
	}

	if (display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff > 0) {
		meldungsuebersicht.voralarm = NEW;
	} else if (display_state.old_meldungen_in_logischer_ebene.num_voralarm  > 0 
			&& display_state.current_meldungen_in_logischer_ebene.num_voralarm == 0) {
		meldungsuebersicht.voralarm = ZERO;
	}

	if (display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff > 0) {
		meldungsuebersicht.stoerung = NEW;
	} else if (display_state.old_meldungen_in_logischer_ebene.num_stoerung  > 0 
			&& display_state.current_meldungen_in_logischer_ebene.num_stoerung == 0) {
		meldungsuebersicht.stoerung = ZERO;
	}

	if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff > 0) {
		meldungsuebersicht.abschaltung = NEW;
	} else if (display_state.old_meldungen_in_logischer_ebene.num_abschaltung  > 0 
			&& display_state.current_meldungen_in_logischer_ebene.num_abschaltung == 0) {
		meldungsuebersicht.abschaltung = ZERO;
	}

	// Pruefen ob Summer ausgeschaltet werden kann.
	uint8_t summer_off = 0;			// nicht ausschalten
	const uint8_t al = 1 << 0;
	const uint8_t st = 1 << 1;
	const uint8_t ab = 1 << 2;
	const uint8_t va = 1 << 3;


	// neuer Alarm
	if (meldungsuebersicht.alarm == NEW) {
		FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
		// Nur Summer
		if (!sysconpro_config.SummerPermanentAus() && !(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)) {
			SetLed(SUMMER, tBLINK);
			return;
		}
	// jetzt kein Alarm mehr
	} else if (meldungsuebersicht.alarm == ZERO) {
		summer_off |= al;
	}

	if (meldungsuebersicht.voralarm == NEW) {
		FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
		if (!sysconpro_config.SummerPermanentAus() && !(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)) {
			SetLed(SUMMER, tBLINK);
			return;
		}
	}
	else if (meldungsuebersicht.voralarm == ZERO)
	{
		summer_off |= va;
	}

	// neue Stoerung
	if (meldungsuebersicht.stoerung == NEW) {
		if (sysconpro_config.SummerStoerungPulsierend() || sysconpro_config.SummerStoerungEin()) {
			if (!sysconpro_config.SummerPermanentAus() && !(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)) {
				if (sysconpro_config.SummerStoerungPulsierend())
					SetLed(SUMMER, tBLINK);
				else
					SetLed(SUMMER, tSuON);
				FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
				return;
			}
			// LED auch an, wenn Summer permanent aus
			FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
		}
		if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
			FT_Anzeige_LED(LED_KeyEbene, tLED_1HZ);

	// jetzt keine Stoerung mehr
	} else if (meldungsuebersicht.stoerung == ZERO && (sysconpro_config.SummerStoerungPulsierend() || sysconpro_config.SummerStoerungEin())) {
		summer_off |= st;
	}


	// neue Abschaltung
	if (meldungsuebersicht.abschaltung == NEW) {
		if (sysconpro_config.SummerAbschaltungPulsierend() || sysconpro_config.SummerAbschaltungEin()) {
			if (!sysconpro_config.SummerPermanentAus() && !(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)) {
				if (sysconpro_config.SummerAbschaltungPulsierend())
					SetLed(SUMMER, tBLINK);
				else
					SetLed(SUMMER, tSuON);
				FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
				return;
			}
			// LED auch an, wenn Summer permanent aus
			FT_Anzeige_LED(LED_KeySummerAb, tLED_1HZ);
		}
		if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
			FT_Anzeige_LED(LED_KeyEbene, tLED_1HZ);

	// jetzt keine Abschaltung mehr
	} else if (meldungsuebersicht.abschaltung == ZERO && (sysconpro_config.SummerAbschaltungPulsierend() || sysconpro_config.SummerAbschaltungEin())) {
		summer_off |= ab;
	}

	if(flashAction != actNothing)//SH251013 Summer waehrend FW-Update
		summer_off |= st;

	if (summer_off != 0) {
		FT_Anzeige_LED(LED_KeySummerAb, tLED_OFF);
		SetLed(SUMMER, tSuOFF);		// FIXME: Warum geht Summer nicht aus, wenn nix mehr Alarm? (evtl. kein LedTask()? Vermutlich nicht, da es funktioniert, wenn oben nur SetLed)
	}

	if (future_state.is_summer_pressed) {
		future_state.is_summer_pressed = false;
		FT_Anzeige_LED(LED_KeySummerAb, tLED_OFF);
		SetLed(SUMMER, tSuOFF);
		LedTask();
	}

}


/**
 * \brief Special State stoppen. Genutzt, wenn die Ebene-Taste waehrend einem Special State gedrueckt wird.
 */
void StoppSpecialState(void) {
	printDbgLevel(DebugAnzeigeInfo, "StoppSpecialState", "");

	if (display_state.current_ebene == lvl_generic) {
		set_current_ebene(lvl_unknown);
		switch_ebene(lvl_unknown);
		return;
	}

	// Bei History und Kontrast koennen LEDs hoch/runter blinken -> aus machen
	FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
	FT_Anzeige_LED(LED_KeyDown, tLED_OFF);

	if (display_state.current_ebene == lvl_history) {
		StoppHistory();												// History stoppen
		FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
		FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
	} else if (display_state.current_ebene == lvl_dispfatinformation) {
		while (DispFatInformation()) {};			// durchlaufen bis fertig
	} else if (display_state.current_ebene == lvl_lampentest) {
		while (Lampentest()) {}; 							// durchlaufen bis fertig
		StoppSummerLEDsLampentest(true);
	} else if (display_state.current_ebene == lvl_contrast) {
		// nix zu tun
	} else {
		printDbgLevel(DebugAnzeigeInfo, "StoppSpecialState: Kein special_state anliegend. current_ebene: ", (char *)s_ebene[display_state.current_ebene]);
	}

	future_state.do_reprint_lastline = true;
	set_current_ebene(lvl_unknown);
	switch_ebene(lvl_unknown);
	DispClrScr();

	StoppTimer(m_Timer_special_state);
	future_state.special_state = special_none;
}

/**
 * \brief Pruefen ob ein spezieller Zustand (History, Lampentest, Kontrast, DispFatInformationen) anliegt / anliegen soll / sich geaendert hat.
 */
void checkSpecialState(void) {
	if (display_state.current_ebene == lvl_generic)
		return;

	// Nix zu tun (kein special_state_t starten und auch nicht weiterblaettern)
	if (!future_state.special_state)
		return;

	// HGB an bis wieder in Ruheeebene
	HGB_on(FOREVER);
	// Display-Timeout zuruecksetzen. Die generische Display-Ausgabe muss explizit beendet werden.
	if (future_state.special_state != special_generic)
		StoppOrResetCounter(DISPLAY_TIMEOUT_COUNTER, COUNTER_RESET);
	else
		StoppOrResetCounter(DISPLAY_TIMEOUT_COUNTER, COUNTER_STOPP);
	future_state.is_display_timeout = false;

	// Lampentest laeuft, aber anderer special_state_t soll gestartet werden -> Durchlaufen bis fertig.
	if (display_state.current_ebene == lvl_lampentest && future_state.special_state != special_next_page) {
		StoppTimer(m_Timer_special_state);
		while (Lampentest()) {};		// durchlaufen bis fertig
		StoppSummerLEDsLampentest(true);
	// DispFatInformation laeuft, aber anderer special_state_t soll gestartet werden -> Durchlaufen bis fertig.
	} else if (display_state.current_ebene == lvl_dispfatinformation && future_state.special_state != special_next_page) {
		StoppTimer(m_Timer_special_state);
		while (DispFatInformation()) {};
	// Kontrast oder History laeuft, aber anderer special_state_t soll gestartet werden -> Durchlaufen bis fertig.
	} else if (is_in_level(display_state.current_ebene, (enum lvl)(co | hi)) && future_state.special_state != special_next_page) {
		if (display_state.current_ebene == lvl_history)
			StoppHistory();
		StoppTimer(m_Timer_special_state);
	}

	// In letzter Zeile nix anzeigen!
	display_state.printed_lastline.lastline = lastline_none;

	uint64_t next_timeout;

	// fuer History
	scroll_t scroll_led;

	switch (future_state.special_state) {
		// Lampentest los
		case special_lampentest:
			DispClrScr();
			set_current_ebene(lvl_lampentest);
			next_timeout = Lampentest();
			ResetTimerNewEndTime(m_Timer_special_state, next_timeout);
			ReStartTimer(m_Timer_special_state);
			future_state.switch_ebene = lvl_none;
			break;
		// DispFatInformation los
		case special_dispfatinformation:
			set_current_ebene(lvl_dispfatinformation);
			next_timeout = DispFatInformation();
			ResetTimerNewEndTime(m_Timer_special_state, next_timeout);//alle UGISAdr in sec
			ReStartTimer(m_Timer_special_state);
			future_state.switch_ebene = lvl_none;
			break;
		// Kontrast los
		case special_contrast:
			DispClrScr();
			Contrast(scroll_none);
			FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
			FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
			ResetTimerNewEndTime(m_Timer_special_state, CONTRAST_TIMEOUT_MS);
			ReStartTimer(m_Timer_special_state);
			set_current_ebene(lvl_contrast);
			future_state.switch_ebene = lvl_none;
			break;
		// History los
		case special_history:
			scroll_led = History(future_state.scroll);
			switch (scroll_led) {
				case scroll_none:
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					break;
				case scroll_both:		// kann eigentlich nicht passieren (da zu Beginn nur Scroll in eine Richtung)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
					FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
					break;
				case scroll_up:
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					break;
				case scroll_down:		// kann eigentlich nicht passieren (da zu Beginn nur kein Scroll oder hoch moeglich ist)
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
					break;
			}
			ResetTimerNewEndTime(m_Timer_special_state, HISTORY_TIMEOUT_MS);
			ReStartTimer(m_Timer_special_state);
			set_current_ebene(lvl_history);
			future_state.switch_ebene = lvl_none;
			break;
		case special_generic:
			set_current_ebene(lvl_generic);
			break;
		// naechste Seite / Timeout
		case special_next_page:
			switch (display_state.current_ebene) {
				case lvl_lampentest:
					next_timeout = Lampentest();
					// Lampentest laeuft weiter
					if (next_timeout) {
						ResetTimerNewEndTime(m_Timer_special_state, next_timeout);
						ReStartTimer(m_Timer_special_state);
					// Lampentest beendet
					} else {
						switch_ebene(lvl_unknown);
						set_current_ebene(lvl_unknown);
						future_state.do_reprint_lastline = true;
						DispClrScr();
					}
					break;
				case lvl_dispfatinformation:
					next_timeout = DispFatInformation();
					// DispFatInformation laeuft weiter
					if (next_timeout) {
						ResetTimerNewEndTime(m_Timer_special_state, next_timeout);
						ReStartTimer(m_Timer_special_state);
					// DispFatInformation beendet
					} else {
						set_current_ebene(lvl_unknown);
						switch_ebene(lvl_unknown);
						future_state.do_reprint_lastline = true;
						DispClrScr();
					}
					break;
				// History stoppen
				case lvl_history:
					StoppHistory();
					switch_ebene(lvl_unknown);
					set_current_ebene(lvl_unknown);
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					future_state.do_reprint_lastline = true;
					DispClrScr();
					break;
				case lvl_contrast:
					set_current_ebene(lvl_unknown);
					switch_ebene(lvl_unknown);
					future_state.do_reprint_lastline = true;
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					DispClrScr();
					break;
				// Scroll-Timeout -> Display neu aufsetzen
				default:
					set_current_ebene(lvl_unknown);
					switch_ebene(lvl_unknown);
					future_state.do_reprint_lastline = true;
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					DispClrScr();
			}
			break;
	}
	future_state.special_state = special_none;		// abgearbeitet
}

/**
 * \brief Pruefen ob LED-Zustaende an SIT/WA/FAT/FBF-C geaendert werden muessen. Ausserdem RelErr
 */
void checkLEDs(void) {
	// waehrend Lampentest und DispFatInformation keine LED-Aenderungen
	//if (is_in_level(display_state.current_ebene, (enum lvl)(di | lt | co | hi)))
	if (is_in_level(display_state.current_ebene, (enum lvl)(di | lt)))
		return;

	// Bei diesen Interface-Stati geht die Betriebs-LED aus, bzw. beim FBF-C: Stoer-LED blink
	const TIFStatus LED_STOER_STATI = (TIFStatus)(ERR_BMZ | ERR_UGIS);

	static TIFStatus old_IFStatus = NO_ERR;

	TIFStatus current_IFStatus = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);

	// Aenderungen bei den LEDs zum Anzeigen von Leitungsstoerung etc. (LED-Stoerung bei FBF-C, sonst LED-Betrieb)
	if ((current_IFStatus != old_IFStatus || BmzIfStatus != BmzIfStatusOld) && !is_in_level(display_state.current_ebene, (enum lvl)(di | lt))) {

		if (((current_IFStatus & LED_STOER_STATI) && !(old_IFStatus & LED_STOER_STATI)) || (BmzIfStatus && !BmzIfStatusOld)) {
			if (is_device(devFBF_C))
				FT_Anzeige_LED(LED_Stoerung, tLED_1HZ);
			else {
				FT_Anzeige_LED(LED_Btr, tLED_OFF);
				printDbg("TRC1032 checkLEDs LED_Btr ","tLED_OFF");
			}
		} else if (!(current_IFStatus & LED_STOER_STATI) && !BmzIfStatus
				&& ((old_IFStatus & LED_STOER_STATI) || BmzIfStatusOld)) {
			// Erst Entwarnung anzeigen, wenn beide Fehlerquellen frei sind.
			if (is_device(devFBF_C) && display_state.current_meldungen_in_logischer_ebene.num_stoerung == 0) {
				FT_Anzeige_LED(LED_Stoerung, tLED_OFF);
			} else {
				FT_Anzeige_LED(LED_Btr, tLED_ON);
				printDbg("TRC1033 checkLEDs LED_Btr ","tLED_ON");
			}
		}
		old_IFStatus = current_IFStatus;
	}

	// reines FBF
	if (get_display() == devNo)
		return;

	static level_t stored_ebene = (level_t)0xFFFF;

	// keine Aenderungen bei den Meldungen und kein Ebenen-Wechsel -> return
	if (!memcmp(&display_state.current_meldungen_in_logischer_ebene
				, &display_state.old_meldungen_in_logischer_ebene
				, sizeof(display_state.current_meldungen_in_logischer_ebene))
			&& stored_ebene == display_state.current_ebene)
		return;
	else if (stored_ebene != display_state.current_ebene)
		stored_ebene = display_state.current_ebene;

	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "old_ebene: %s, current_ebene: %s", s_ebene[display_state.old_ebene], s_ebene[display_state.current_ebene]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");

	if (is_device(devFBF_C)) {
		if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
			FT_Anzeige_LED(LED_Alarm, tLED_ON);
		else
			FT_Anzeige_LED(LED_Alarm, tLED_OFF);

		if (display_state.current_meldungen_in_logischer_ebene.num_stoerung || (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ))
			FT_Anzeige_LED(LED_Stoerung, tLED_1HZ);
		else
			FT_Anzeige_LED(LED_Stoerung, tLED_OFF);

		if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
			FT_Anzeige_LED(LED_Abschaltung, tLED_ON);
		else
			FT_Anzeige_LED(LED_Abschaltung, tLED_OFF);

		if (display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung)
			FT_Anzeige_LED(LED_Brandfall, tLED_ON);
		else
			FT_Anzeige_LED(LED_Brandfall, tLED_OFF);
	} else {
		bool is_in_ebene = false;							// ist eine Meldungs-Ebene aktuell?
		uint8_t num_ebenen_occupied = 0;			// sind weitere Ebenen belegt (wenn die Ebene-LED blinken soll)?

		// es gibt Alarme
		if (display_state.current_meldungen_in_logischer_ebene.num_alarm) {
			// ich bin in der Alarmebene -> LED an und setzen, dass ich in einer Ebene bin
			if (display_state.current_ebene == lvl_alarm) {
				FT_Anzeige_LED(LED_Alarm, tLED_ON);
				is_in_ebene = true;
			// nicht in der Alarmebene -> LED blinken und Zaehler fuer besetzte Ebenen hoch
			} else {
				if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
					num_ebenen_occupied++;
				FT_Anzeige_LED(LED_Alarm, tLED_1HZ);
			}
		// keine Alarm -> LED aus
		} else {
			FT_Anzeige_LED(LED_Alarm, tLED_OFF);
		}

		// es gibt Stoerungen
		if (display_state.current_meldungen_in_logischer_ebene.num_stoerung) {
			// ich bin in der Stoerungsebene -> LED an und setzen, dass ich in einer Ebene bin
			if (display_state.current_ebene == lvl_stoerung) {
				FT_Anzeige_LED(LED_Stoerung, tLED_ON);
				is_in_ebene = true;
			// nicht in der Stoerungsebene -> LED blinken und Zaehler fuer besetzte Ebenen hoch, falls in SysconPro gesetzt
			} else {
				if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
						num_ebenen_occupied++;
				FT_Anzeige_LED(LED_Stoerung, tLED_1HZ);
			}
		// keine Stoerung -> LED aus
		} else {
			FT_Anzeige_LED(LED_Stoerung, tLED_OFF);
		}

		// es gibt Abschaltungen
		if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung) {
			// ich bin in der Abschaltungsebene -> LED an und setzen, dass ich in einer Ebene bin
			if (display_state.current_ebene == lvl_abschaltung) {
				FT_Anzeige_LED(LED_Abschaltung, tLED_ON);
				is_in_ebene = true;
			// nicht in der Abschaltungsebene -> LED blinken und Zaehler fuer besetzte Ebenen hoch, falls in SysconPro gesetzt
			} else {
				if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
						num_ebenen_occupied++;
				FT_Anzeige_LED(LED_Abschaltung, tLED_1HZ);
			}
		// keine Abschaltung -> LED aus
		} else {
			FT_Anzeige_LED(LED_Abschaltung, tLED_OFF);
		}

		if (is_device(devSIT_FT) || is_device(devWA_FT)) {
			if (display_state.current_meldungen_in_logischer_ebene.num_voralarm) {
				// ich bin in der Voralarmebene -> LED an und setzen, dass ich in einer Ebene bin
				if (display_state.current_ebene == lvl_voralarm) {
					FT_Anzeige_LED(LED_Voralarm, tLED_ON);
					is_in_ebene = true;
					// nicht in der Voralarmebene -> LED blinken und Zaehler fuer besetzte Ebenen hoch, falls in SysconPro gesetzt
				} else {
					if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
							num_ebenen_occupied++;
					FT_Anzeige_LED(LED_Voralarm, tLED_1HZ);
				}
			// kein Voralarm -> LED aus
			} else {
				FT_Anzeige_LED(LED_Voralarm, tLED_OFF);
			}
		}

		if (is_device(devWA_FT)) {
			if (display_state.current_meldungen_in_logischer_ebene.num_revision) {
				// ich bin in der Revisionsebene -> LED an und setzen, dass ich in einer Ebene bin
				if (display_state.current_ebene == lvl_revision) {
					FT_Anzeige_LED(LED_RevAlarm, tLED_ON);
					is_in_ebene = true;
					// nicht in der Revisionsebeen -> LED blinken und Zaehler fuer besetzte Ebenen hoch, falls in SysconPro gesetzt
				} else {
					if (sysconpro_config.LEDEbeneBlinktBeiStoerungUndAbschaltung())
							num_ebenen_occupied++;
					FT_Anzeige_LED(LED_RevAlarm, tLED_1HZ);
				}
			// keine Revision -> LED aus
			} else {
				FT_Anzeige_LED(LED_RevAlarm, tLED_OFF);
			}
		}

		memset(dbg_msg, 0, sizeof(dbg_msg));
		sprintf(dbg_msg, "checkLEDs: is_in_ebene: %d, num_ebenen_occupied: %d", is_in_ebene, num_ebenen_occupied);
		printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");

		// ich bin in einer Meldungsebene und weitere Ebenen sind besetzt -> LED an
		if (is_in_ebene && num_ebenen_occupied > 0) {
			FT_Anzeige_LED(LED_KeyEbene, tLED_1HZ);
		// ich bin in keiner Meldungsebene, aber es sind Ebenen besetzt -> LED an
		} else if (num_ebenen_occupied > 0 && !is_in_level(display_state.current_ebene, (enum lvl)(hi | lt | di | co))) {
			FT_Anzeige_LED(LED_KeyEbene, tLED_1HZ);
		// ansonsten: LED aus
		} else {
			FT_Anzeige_LED(LED_KeyEbene, tLED_OFF);
		}
	}
}


/**
 * \brief Pruefen ob Ebene gewechselt werden soll.
 */
void ebenenWechsel(void) {
	bool do_reset_display_counter = true;		// Wenn Display neu aufgesetzt wird, aber in gleicher Ebene bleibt, dann nicht den Timer zuruecksetzen

	// beliebige Display-Ausgabe aktiv -> nix tun
	if (display_state.current_ebene == lvl_generic)
		return;

	// Durch Ebene-Taste special_state_t beenden und Display neu aufsetzen
	if (future_state.switch_ebene == lvl_auto && is_in_level(display_state.current_ebene, (enum lvl)(hi | di | co | lt)))
		StoppSpecialState();

	// keine Aenderungen -> nix zu tun
	if (display_state.old_ebene == display_state.current_ebene
			&& (future_state.switch_ebene == lvl_none
					&& !memcmp(&display_state.current_meldungen_in_logischer_ebene
					, &display_state.old_meldungen_in_logischer_ebene
					, sizeof(display_state.current_meldungen_in_logischer_ebene))))
		return;

	// Wenn in Special State und neuer Alarm oder neue Stoerung (wenn automatischer Wechsel) -> Special State stoppen
	if (is_in_level(display_state.current_ebene, (enum lvl)(hi | di | co | lt))
			&& ((display_state.current_meldungen_in_logischer_ebene.num_alarm_diff)
				|| (display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff && sysconpro_config.AutomatischerEbenenWechsel()))) {
		StoppSpecialState();
	// Wenn sonst in Special State, dann hier nix zu tun
	} else if (is_in_level(display_state.current_ebene, (enum lvl)(hi | di | co | lt))) {
		return;
	}

	bool switch_to_stoerung = sysconpro_config.AutomatischerEbenenWechsel() && display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff > 0;
	// Ich bin in einer Ebene und es gibt keine neuen Meldungen in dieser Ebene und noch kein Timeout -> nix Ebene wechseln
	// Ausser neue Meldungen in hoeher priorisierter Ebene
	if (future_state.switch_ebene == lvl_none && !future_state.is_display_timeout
			&& ((display_state.current_ebene == lvl_alarm && !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff)
				|| (display_state.current_ebene == lvl_stoerung && !display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0)
				|| (display_state.current_ebene == lvl_abschaltung && !display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0 && !switch_to_stoerung)
				|| (display_state.current_ebene == lvl_voralarm && !display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0 && !switch_to_stoerung)
				|| (display_state.current_ebene == lvl_revision && !display_state.current_meldungen_in_logischer_ebene.num_revision_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0 && !switch_to_stoerung)))
		return;

	level_t stored_switch_ebene = future_state.switch_ebene;

	// bei Scrollen FBF-C nix tun (bei FBF-C gibts keine Scroll-Taste, sondern durch nochmaliges Druecken der Meldungs-Taste wird gescrollt)
	if (is_device(devFBF_C) && ((future_state.switch_ebene == display_state.current_ebene && future_state.switch_ebene != lvl_unknown)
			|| (future_state.switch_ebene == lvl_none
					&& !display_state.current_meldungen_in_logischer_ebene.num_alarm_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff
					&& !display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung_diff)))
		return;

	if (is_device(devFBF_C) && !is_in_level(future_state.switch_ebene, (enum lvl)(un | al | st | ab | bf)))
		printDbgLevel(DebugAnzeigeWarning, "ebenenWechsel: FBF-C: Unerwartete switch_ebene: ", (char *)s_ebene[future_state.switch_ebene]);

	if (!is_device(devFBF_C) && future_state.switch_ebene != lvl_unknown
			&& future_state.switch_ebene != lvl_auto && future_state.switch_ebene != lvl_none)
		printDbgLevel(DebugAnzeigeWarning, "ebenenWechsel: Unerwartete switch_ebene: ", (char *)s_ebene[future_state.switch_ebene]);

	FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
	FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
	
	// gibts neue Alarme?
	bool is_more_alarms = display_state.current_meldungen_in_logischer_ebene.num_alarm_diff > 0;
	// Sollte in Stoerungsebene gewechselt werden wegen neuer Stoerung und automatischem Wechsel?
	bool do_switch_to_stoerungs_ebene = display_state.current_ebene != lvl_alarm && display_state.current_ebene != lvl_voralarm
			&& sysconpro_config.AutomatischerEbenenWechsel() && display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff > 0;
	// Gibt es Aenderungen in der aktuellen Ebene? Wenn jetzt keine Meldungen mehr vorhanden sind, dann nicht Ebene neu aufsetzen
	bool is_current_ebene_diff_present =
			(display_state.current_ebene == lvl_stoerung && display_state.current_meldungen_in_logischer_ebene.num_stoerung_diff
					&& display_state.current_meldungen_in_logischer_ebene.num_stoerung != 0)
			|| (display_state.current_ebene == lvl_abschaltung && display_state.current_meldungen_in_logischer_ebene.num_abschaltung_diff
					&& display_state.current_meldungen_in_logischer_ebene.num_abschaltung != 0)
			|| (display_state.current_ebene == lvl_brandfallsteuerung && display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung_diff
					&& display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung != 0)
			|| (display_state.current_ebene == lvl_voralarm && display_state.current_meldungen_in_logischer_ebene.num_voralarm_diff
					&& display_state.current_meldungen_in_logischer_ebene.num_voralarm != 0)
			|| (display_state.current_ebene == lvl_revision && display_state.current_meldungen_in_logischer_ebene.num_revision_diff
					&& display_state.current_meldungen_in_logischer_ebene.num_revision != 0);

	// in welche Ebene wird tatsaechlich gewechselt?
	level_t display_ebene;
	// In aktueller Ebene bleiben und neu aufsetzen, da Aenderungen vorhanden sind
	if (!future_state.is_display_timeout && !is_more_alarms && !do_switch_to_stoerungs_ebene && is_current_ebene_diff_present) {
		do_reset_display_counter = false;
		display_ebene = display_state.current_ebene;
	// Neu aufsetzen, hoechste Prio
	}	else if (future_state.switch_ebene == lvl_none) {
		display_ebene = getDisplayEbene(lvl_unknown);
	} else {
		display_ebene = getDisplayEbene(future_state.switch_ebene);
		future_state.switch_ebene = lvl_none;
	}
	printDbgLevel(DebugAnzeigeInfo, "ebenenWechsel: display_ebene", (char *)s_ebene[display_ebene]);

	set_current_ebene(display_ebene);

	// Pruefen ob Scroll-LED. Wenn mehr als zwei Meldungen in Ebene, dann Scroll-LED an.
	if (!is_device(devFBF_C)) {
		switch (display_ebene) {
			case lvl_alarm:
				if (display_state.current_meldungen_in_logischer_ebene.num_alarm > 2)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				break;

			case lvl_stoerung:
				if (display_state.current_meldungen_in_logischer_ebene.num_stoerung > 2)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				break;

			case lvl_abschaltung:
				if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung > 2)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				break;

			case lvl_voralarm:
				if (display_state.current_meldungen_in_logischer_ebene.num_voralarm > 2)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				break;

			case lvl_revision:
				if (display_state.current_meldungen_in_logischer_ebene.num_revision > 2)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				break;
		}
	}

	// Angezeigte Meldungen zuruecksetzen
	display_state.show_meldung.show_oben = NULL;
	display_state.show_meldung.show_unten = NULL;

	// Alle Zeilen, die zur Meldungsanzeige verwendet werden, loeschen
	if (is_device(devFBF_C))
		DispClrLines(firstline(), lastline());
	else
		DispClrLines(firstline(), lastline() - 1);

	switch (display_ebene) {
		// In Ruheebene -> Ruhetext anzeigen und HGB nach Timeout aus
		case lvl_ruhe:
			printRuhetext();
			HGB_on(DO_TIMEOUT);
			break;
		// In Meldungsebene -> Meldung ausgeben und HGB an
		default:
			printMeldung(display_ebene);
			HGB_on(FOREVER);
			break;
	}

	if (stored_switch_ebene == lvl_unknown) {
		StoppOrResetCounter(DISPLAY_TIMEOUT_COUNTER, COUNTER_STOPP);
		future_state.is_display_timeout = false;
	} else {
		if (do_reset_display_counter)
			StoppOrResetCounter(DISPLAY_TIMEOUT_COUNTER, COUNTER_RESET);
		future_state.is_display_timeout = false;
	}
}


/**
 * \brief Ruhetext ausgeben.
 */
void printRuhetext(void) {
	if (sysconpro_config.RuhetextAnzeigen()) {
		DispString(firstruhetextline(),     3, DispKundenText.line0);
		DispString(firstruhetextline() + 1, 3, DispKundenText.line1);
		DispString(firstruhetextline() + 2, 3, DispKundenText.line2);
	}
}

/**
 * \brief Je nach Ebene Meldung(en) ausgeben.
 */
void printMeldung(level_t ebene) {
	MELDUNG_T *first = NULL;
	MELDUNG_T *last = NULL;

	switch (ebene) {
		case lvl_alarm:
			first = display_state.current_meldungen_in_logischer_ebene.first_alarm;
			last = display_state.current_meldungen_in_logischer_ebene.last_alarm;
			break;
		case lvl_stoerung:
			first = display_state.current_meldungen_in_logischer_ebene.first_stoerung;
			last = display_state.current_meldungen_in_logischer_ebene.last_stoerung;
			break;
		case lvl_abschaltung:
			first = display_state.current_meldungen_in_logischer_ebene.first_abschaltung;
			last = display_state.current_meldungen_in_logischer_ebene.last_abschaltung;
			break;
		case lvl_brandfallsteuerung:
			first = display_state.current_meldungen_in_logischer_ebene.first_brandfallsteuerung;
			last = display_state.current_meldungen_in_logischer_ebene.last_brandfallsteuerung;
			break;
		case lvl_voralarm:
			first = display_state.current_meldungen_in_logischer_ebene.first_voralarm;
			last = display_state.current_meldungen_in_logischer_ebene.last_voralarm;
			break;
		case lvl_revision:
			first = display_state.current_meldungen_in_logischer_ebene.first_revision;
			last = display_state.current_meldungen_in_logischer_ebene.last_revision;
			break;
		case lvl_letzter_alarm:
			break;
	}

	// "History" bei FBF-C aktiv -> letzten Alarm ausgeben
	if (is_device(devFBF_C) && ebene == lvl_letzter_alarm)
		first = &letzterAlarm;

	// FBF-C: Display einfach leer, wenn keine Meldung in Ebene
	if (is_device(devFBF_C) && first == NULL && last == NULL)
		return;

	// Meldung oben ausgeben
	display_state.show_meldung.show_oben = first;
	printObenUnten(first, ebene, OBEN);
	// Wenn Meldung unten vorhanden, dann Meldung unten ausgeben
	if (first != last && last != NULL) {
		// FBF-C: Kein Platz fuer eine Linie
		if (!is_device(devFBF_C))
			DispDividingLine(3, DIVIDING_LINE_CONSTANT);
		display_state.show_meldung.show_unten = last;
		printObenUnten(last, ebene, UNTEN);
	}
}

/**
 * \brief Meldung oben oder unten ausgeben.
 *
 * \param meldung Auszugebende Meldung
 * \param ebene Ebene, in der die Meldung angezeigt wird
 * \param position Oben oder unten
 */
void printObenUnten(MELDUNG_T *meldung, level_t ebene, enum oben_unten position) {
// MS241115 hinzu, dass bei TycoRBUS und SIT/WA die Meldungsanzeige wie FBF-C
#ifdef BMZ_TycoRBUS
	if (is_device(devFBF_C) || is_device(devSIT_FT) || is_device(devWA_FT)) {
#else
	if (is_device(devFBF_C)) {
#endif
		char s_text1[24] = {0};
		if (ebene != lvl_letzter_alarm)
			sprintf(s_text1, "%02d.", meldung->lfndNr);
		switch (ebene) {
			case lvl_alarm:
			case lvl_letzter_alarm:
				strcat(s_text1, "A   ");
				break;
			case lvl_stoerung:
				strcat(s_text1, "st  ");
				break;
			case lvl_abschaltung:
				strcat(s_text1, "ab  ");
				break;
			case lvl_brandfallsteuerung:
				if (meldung->szGruppe[1] == 'S')
					strcat(s_text1, "STGo");
				else if (meldung->szGruppe[1] == 'R')
					strcat(s_text1, "STGr");
				else if (meldung->szGruppe[1] == 'L')
					strcat(s_text1, "STG\xF5");
				else
					strcat(s_text1, "STG ");
				break;
			default:
				printDbgLevel(DebugAnzeigeWarning, "printObenUnten: FBF-C: Unerwartete Ebene: ", (char *)s_ebene[ebene]);
				break;
		}

		int i = 0;
		while (meldung->szText1[i] == ' ' && i < 4)
			i++;

		strncat(s_text1, &meldung->szText1[i], sizeof(s_text1) - strlen(s_text1) - i - 1);
		if (position == OBEN) {
			DispString(firstline(), 		0, s_text1);
			DispString(firstline() + 1, 0, meldung->szText2);
			DispString(firstline() + 2, 0, meldung->szText3);
		} else {
#ifdef BMZ_TycoRBUS
			if (is_device(devSIT_FT) || is_device(devWA_FT)) {
				DispString(lastline() - 3, 0, s_text1);
				DispString(lastline() - 2, 0, meldung->szText2);
				DispString(lastline() - 1, 0, meldung->szText3);
			} else {
				DispString(firstline() + 3 /* == lastline() */, 0, s_text1);
			}
#else
			DispString(firstline() + 3 /* == lastline() */, 0, s_text1);
#endif
		}
	} else {
		if (position == OBEN) {
			DispString(firstline()		, 0, meldung->szText1);
			DispString(firstline() + 1, 0, meldung->szText2);
			DispString(firstline() + 2, 0, meldung->szText3);
		} else {
			DispString(lastline() - 3, 0, meldung->szText1);
			DispString(lastline() - 2, 0, meldung->szText2);
			DispString(lastline() - 1, 0, meldung->szText3);
		}
	}
}

/**
 * \brief Gibt die tatsaechlich anzuzeigende Ebene zurueck, ausgehend von einer Ebene.
 *
 * \param ebene Ebene, von der ausgegangen wird.
 *
 * \return Die tatsaechlich anzuzeigende Ebene.
 *
 * \details
 * Noetig, da bei FBF-C explizit in eine Ebene gewechselt wird. Wenn dort allerdings keine Meldungen anstehen,
 * wird in die naechste Prio gewechselt.
 */
level_t getDisplayEbene(level_t ebene) {
	// keine Meldungen -> Ruheebene
	if (!memcmp(&display_state.current_meldungen_in_logischer_ebene
				, 0
				, sizeof(display_state.current_meldungen_in_logischer_ebene))) 
		return lvl_ruhe;

	switch (ebene) {
		// FBF-C: expliziter Wechsel in eine Ebene
		case lvl_alarm:
			// Wenn kein Alarm ansteht, aber mal einer angestanden hat, dann letzten Alarm anzeigen
			if (!display_state.current_meldungen_in_logischer_ebene.num_alarm && isLetzterAlarmInitialised)
				return lvl_letzter_alarm;
			// sonst: Alarmebene, egal ob leer oder nicht leer.
			else
				return lvl_alarm;
		case lvl_abschaltung:
			return lvl_abschaltung;
		case lvl_stoerung:
			return lvl_stoerung;
		case lvl_brandfallsteuerung:
			return lvl_brandfallsteuerung;
		// alle anderen Geraete: Ebene gedrueckt 
		case lvl_auto:
			return getNextEbene(display_state.current_ebene);		// naechste Ebene nach aktueller
		// alle Geraete: Display neu aufsetzen
		case lvl_unknown:
			return getNextEbene(lvl_unknown);				// hoechste Prio zurueck
	}

	printDbgLevel(DebugAnzeigeWarning, "getDisplayEbene: Unerwartete Ebene ", (char *)s_ebene[ebene]);
	return lvl_none;
}

static bool isAutoRuheEbene(void) {
	if (display_state.current_meldungen_in_logischer_ebene.num_alarm > 0)
		return false;

	if (sysconpro_config.AutomatischerEbenenWechsel() && display_state.current_meldungen_in_logischer_ebene.num_stoerung > 0)
		return false;

	return true;
}

/**
 * \brief Gibt die naechste Ebene mit Meldungen zurueck.
 *
 * \param prev vorherige Ebene
 *
 * \return die naechste Ebene
 */
level_t getNextEbene(level_t prev) {
	printDbgLevel(DebugAnzeigeInfo, "getNextEbene gerufen mit Ebene ", (char *)s_ebene[prev]);

	if (is_device(devFBF_C)) {

		// FBF-C rein nach Prioritaet
		if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
			return lvl_alarm;
		else if (display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung)
			return lvl_brandfallsteuerung;
		else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
			return lvl_stoerung;
		else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
			return lvl_abschaltung;
		else
			return lvl_ruhe;

	} else {
		switch (prev) {

			case lvl_ruhe:
				// Alarme ? Alarmebene : naechste Prio
				if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// Stoerungen ? Stoerungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// Voralarme ? Voralarmebene : naechste Prio
				else if ((is_device(devSIT_FT) || is_device(devWA_FT)) && display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				// Revisionen ? Revisionsebene : naechste Prio
				else if (is_device(devWA_FT) && display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			case lvl_alarm:
				// Stoerungen ? Stoerungsebene : naechste Prio
				if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// Voralarme ? Voralarmebene : naechste Prio
				else if ((is_device(devSIT_FT) || is_device(devWA_FT)) && display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				// Revisionen ? Revisionsebene : naechste Prio
				else if (is_device(devWA_FT) && display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// Alarme ? Alarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			case lvl_stoerung:
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// Voralarme ? Voralarmebene : naechste Prio
				else if ((is_device(devSIT_FT) || is_device(devWA_FT)) && display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				// Revisionen ? Revisionsebene : naechste Prio
				else if (is_device(devWA_FT) && display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// Wenn automatisch in Ruheebene gesprungen wird, kann auch haendisch in Ruheebene gesprungen werden
				else if (isAutoRuheEbene())
					return lvl_ruhe;
				// Alarme ? Alarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// Stoerungen ? Stoerungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			case lvl_abschaltung:
				// Voralarme ? Voralarmebene : naechste Prio
				if ((is_device(devSIT_FT) || is_device(devWA_FT)) && display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				// Revisionen ? Revisionsebene : naechste Prio
				else if (is_device(devWA_FT) && display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// Wenn automatisch in Ruheebene gesprungen wird, kann auch haendisch in Ruheebene gesprungen werden
				else if (isAutoRuheEbene())
					return lvl_ruhe;
				// Alarme ? Alarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// Stoerungen ? Stoerungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			case lvl_voralarm:
				// Revisionen ? Revisionsebene : naechste Prio
				if (is_device(devWA_FT) && display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// Wenn automatisch in Ruheebene gesprungen wird, kann auch haendisch in Ruheebene gesprungen werden
				else if (isAutoRuheEbene())
					return lvl_ruhe;
				// Alarme ? Alarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// Stoerungen ? Stoerungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// Voralarme ? Voralarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			case lvl_revision:
				// Wenn automatisch in Ruheebene gesprungen wird, kann auch haendisch in Ruheebene gesprungen werden
				if (isAutoRuheEbene())
					return lvl_ruhe;
				// Alarme ? Alarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				// Stoerungen ? Stoerungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung)
					return lvl_stoerung;
				// Abschaltungen ? Abschaltungsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_abschaltung)
					return lvl_abschaltung;
				// Voralarme ? Voralarmebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				else if (isAutoRuheEbene())
					return lvl_ruhe;
				// Revisionen ? Revisionsebene : naechste Prio
				else if (display_state.current_meldungen_in_logischer_ebene.num_revision)
					return lvl_revision;
				// keine Meldungen -> Ruheebene
				else
					return lvl_ruhe;

				break;
			// Display neu aufsetzen: Wenn Alarm, dann Alarmebene, sonst wenn Stoerung und automatischer Ebenen-Wechsel: Stoerungsebene
			case lvl_unknown:
				if (display_state.current_meldungen_in_logischer_ebene.num_alarm)
					return lvl_alarm;
				else if ((is_device(devSIT_FT) || is_device(devWA_FT)) && display_state.current_meldungen_in_logischer_ebene.num_voralarm)
					return lvl_voralarm;
				else if (display_state.current_meldungen_in_logischer_ebene.num_stoerung && sysconpro_config.AutomatischerEbenenWechsel())
					return lvl_stoerung;
				else
					return lvl_ruhe;
				
				break;
			default:
				printDbgLevel(DebugAnzeigeWarning, "getNextEbene: Unerwartete Ebene: ", (char *)s_ebene[prev]);
				return lvl_ruhe;
				break;
		}
	}
}

/**
 * \brief Pruefen ob gescrollt werden soll.
 */
void checkScroll(void) {
	// Nix zu scrollen oder bei FBF-C: Nicht die Ebenen-Taste der aktuellen Ebene gedrueckt (-> kein Scroll)
	if ((!future_state.scroll && !is_device(devFBF_C)) || (is_device(devFBF_C) && display_state.current_ebene != future_state.switch_ebene))
		return;

	// Bei beliebiger Display-Ausgabe nix tun.
	if (display_state.current_ebene == lvl_generic)
		return;

	printDbgLevel(DebugAnzeigeInfo, "checkScroll: Scrollrichtung ", (char *)s_scroll[future_state.scroll]);

	// Licht an und Display-Timeout zuruecksetzen
	HGB_on(DO_TIMEOUT);
	StoppOrResetCounter(DISPLAY_TIMEOUT_COUNTER, COUNTER_RESET);
	future_state.is_display_timeout = false;

	MELDUNG_T *scrollMsg = NULL;
	if (is_device(devFBF_C)) {
		scrollMsg = getNextScrollMsg(future_state.switch_ebene, scroll_up);
		future_state.switch_ebene = lvl_none;
	} else {
		// History scrollen extra
		if (display_state.current_ebene == lvl_history) {
			scroll_t scroll_led = History(future_state.scroll);
			printDbgLevel(DebugAnzeigeInfo, "History: Scroll-LEDs ", (char *)s_scroll[scroll_led]);
			switch (scroll_led) {
				case scroll_none:
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					break;
				case scroll_both:
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
					FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
					break;
				case scroll_up:
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
					break;
				case scroll_down:
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
					FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
					break;
			}
			ResetTimerNewEndTime(m_Timer_special_state, HISTORY_TIMEOUT_MS);
			ReStartTimer(m_Timer_special_state);
			future_state.scroll = scroll_none;
			return;
		// Kontrasteinstellung extra
		} else if (display_state.current_ebene == lvl_contrast) {
			Contrast(future_state.scroll);
			ResetTimerNewEndTime(m_Timer_special_state, CONTRAST_TIMEOUT_MS);
			ReStartTimer(m_Timer_special_state);
			future_state.scroll = scroll_none;
			return;
		// Alle anderen Ebenen zusammen
		} else {
			scrollMsg = getNextScrollMsg(display_state.current_ebene, future_state.scroll);
			if (scrollMsg) {
				// Fuer Hoch-/Runter-LED zaehlen wie viele Meldungen vorher und nachher
				uint16_t num_meldungen_before = 0;
				uint16_t num_meldungen_after = 0;
				countMessagesBeforeAndAfter(display_state.current_ebene, scrollMsg, &num_meldungen_before, &num_meldungen_after);
				if (num_meldungen_before > 0) 
					FT_Anzeige_LED(LED_KeyDown, tLED_1HZ);
				else
					FT_Anzeige_LED(LED_KeyDown, tLED_OFF);
				if (num_meldungen_after > 1)
					FT_Anzeige_LED(LED_KeyUp, tLED_1HZ);
				else
					FT_Anzeige_LED(LED_KeyUp, tLED_OFF);
			}

			future_state.scroll = scroll_none;		// abgearbeitet
		}
	}
	// Es gibt was zu scrollen: Oben anzeigen
	if (scrollMsg) {
		ResetTimerNewEndTime(m_Timer_special_state, SCROLL_TIMEOUT_MS());
		ReStartTimer(m_Timer_special_state);
		printObenUnten(scrollMsg, display_state.current_ebene, OBEN);
		display_state.show_meldung.show_oben = scrollMsg;
	}
}

/**
 * \brief Gibt die naechste Meldung in einer Ebene nach einem Scroll zurueck.
 *
 * \param ebene Ebene, in der gescrollt wird.
 * \param direction Scrollrichtung.
 *
 * \return Die naechste Meldung. NULL, wenn keine Meldung gefunden wurde.
 */
MELDUNG_T *getNextScrollMsg(level_t ebene, scroll_t direction) {
	// naechste Scroll-Meldung heisst, dass oben schon was angezeigt wird
	MELDUNG_T *current = display_state.show_meldung.show_oben;
	MELDUNG_T *iterator = current;

	if (direction == scroll_up) {
		iterator = iterator->next;
		// FBF-C: Am Ende wieder neu anfangen bis zur aktuellen Meldung.
		// Alle anderen Geraete: Am Ende stoppen
		while ((!is_device(devFBF_C) && iterator) || (is_device(devFBF_C) && iterator != current)) {
			// Bei FBF-C wieder von vorne anfangen
			if (is_device(devFBF_C) && iterator == NULL)
				iterator = FirstMessage;
			if (is_in_logischer_ebene(iterator->cModus, ebene)) {
				// Bei Nicht-FBF-C wird die letzte Meldung nicht nochmal oben angezeigt
				if (!is_device(devFBF_C) && iterator == display_state.show_meldung.show_unten)
					return NULL;
				else
					return iterator;

			} else {
				iterator = iterator->next;
			}
		}
	}	else if (direction == scroll_down) {
		// FBF-C: nur nach oben scrollen
		if (is_device(devFBF_C)) {
			printDbgLevel(DebugAnzeigeWarning, "getNextScrollMsg: FBF-C: Unerwartete Scrollrichtung: ", (char *)s_scroll[direction]);
			return NULL;
		}

		iterator = iterator->prev;
		while (iterator) {
			if (is_in_logischer_ebene(iterator->cModus, ebene))
				return iterator;
			else 
				iterator = iterator->prev;
		}
	} else {
		printDbgLevel(DebugAnzeigeWarning, "getNextScrollMsg: Unerwartete Scrollrichtung: ", (char *)s_scroll[direction]);
	}

	return NULL;		// nix gefunden
}

/**
 * \brief Zaehlt die Meldungen vor und nach einer Meldung in einer Ebene.
 *
 * \param ebene Ebene, in der gezaehlt wird.
 * \param meldung Meldung, von der ausgegangen wird.
 * \param out_before Ausgabeparameter. Anzahl der Meldungen in dieser Ebene vor der Meldung.
 * \param out_after Ausgabeparameter. Anzahl der Meldungen in dieser Ebene nach der Meldung.
 */
void countMessagesBeforeAndAfter(level_t ebene, MELDUNG_T *meldung, uint16_t *out_before, uint16_t *out_after) {
	*out_before = 0;
	*out_after = 0;

	// vorher zaehlen
	MELDUNG_T *iterator = meldung->prev;
	while (iterator) {
		if (is_in_logischer_ebene(iterator->cModus, ebene))
			(*out_before)++;
		iterator = iterator->prev;
	}

	// nachher zaehlen
	iterator = meldung->next;
	while (iterator) {
		if (is_in_logischer_ebene(iterator->cModus, ebene))
			(*out_after)++;
		iterator = iterator->next;
	}
}

/**
 * \brief Status der letzten Zeile pruefen und ggf. updaten.
 */
void checkLastline(void) {
	// Bei Aenderungen in letzter Zeile (ausser naechste Sekunde anzeigen): HGB an
	bool hgb_on = true;

	// Speichern zum Vergleichen
	static lastline_t old_lastline = (lastline_t)0xFFFF;

	bool second_passed = future_state.is_second_passed;			// Zwischenspeichern, da gleich zurueckgesetzt
	// Wenn Sekunde rum, dann Uhrzeit aktualisieren
	if (future_state.is_second_passed) {
		future_state.is_second_passed = false;
		ReadTimeRTC();
	}

	if (display_state.current_ebene == lvl_generic)
		return;

	// Fuer weitere Informationen zu Leitungsstoerung, Smartryx-Revision, ...
	uint8_t address = 0;
	tmUnix_t timeout = 0;

	// Was steht alles an?
	lastline_t current_lastline = getCurrentLastline();

	// Letzte Zeile nicht explizit neu ausgeben und keine Aenderung, bzw. es wird keine Zeit/Cursor angezeigt und eine Sekunde ist rum -> return
	if (old_lastline == current_lastline && (current_lastline != lastline_cursor_time || !second_passed) && !future_state.do_reprint_lastline)
		return;

	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "Printed lastline: %s. old_lastline: %#X. current_lastline: %#X", (char *)s_lastline(display_state.printed_lastline.lastline), old_lastline, current_lastline);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
	old_lastline = current_lastline;

	// Nach Prio alle durchgehen, bis ggf. Treffer
	// Prio 1: Nix anzeigen (z.B. wegen Lampentest etc.)
	if (current_lastline & lastline_none) {
		if (display_state.printed_lastline.lastline != lastline_none) {
			printDbgLevel(DebugAnzeigeWarning, "checkLastline: Unerwartete lastline. Soll: None. Ist ", (char *)s_lastline(display_state.printed_lastline.lastline));
			display_state.printed_lastline.lastline = lastline_none;
			DispClrLine(lastline());
		}
	// Prio 2: Leitungsstoerung BMZ anzeigen, falls vorhanden
	} else if (current_lastline & lastline_leitungsstoerung_bmz) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Leitungsstoerung BMZ");
		getMoreLastlineInfo(lastline_leitungsstoerung_bmz, &address, NULL);
		if (display_state.printed_lastline.lastline != lastline_leitungsstoerung_bmz
				|| display_state.printed_lastline.info.address != address || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_leitungsstoerung_bmz;
			display_state.printed_lastline.info.address = address;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_leitungsstoerung_bmz(address));
		}
	// Prio 3: BMZ Rueckstellen anzeigen, wenn SIT und Option gewaehlt
	} else if (current_lastline & lastline_daitem_bmz_rueckstellen) {
			printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "BMZ Rueckstellen");
			if (display_state.printed_lastline.lastline != lastline_daitem_bmz_rueckstellen || future_state.do_reprint_lastline) {
				display_state.printed_lastline.lastline = lastline_daitem_bmz_rueckstellen;
				DispClrLine(lastline());
				DispString(lastline(), 0, "2s Taste \x15: BMZ rückst.");
			}
	// Prio 4: Keine Verbindung mit 2 Frontends (FATFBF) anzeigen, falls Stoerung vorhanden
	} else if (current_lastline & lastline_no_connection_ft12) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Keine Verbindung FT1/2");
		if (display_state.printed_lastline.lastline != lastline_no_connection_ft12 || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_no_connection_ft12;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_no_connection(0xFF));		// 0xFF fuer zwei Geraete
		}
	// Prio 5: Keine Verbindung mit Frontend 1 (FAT bei FATFBF)
	} else if (current_lastline & lastline_no_connection_ft1) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Keine Verbindung FT1");
		if (display_state.printed_lastline.lastline != lastline_no_connection_ft1 || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_no_connection_ft1;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_no_connection(1));
		}
	// Prio 6: Keine Verbindung mit Frontend 2 (FBF bei FATFBF)
	} else if (current_lastline & lastline_no_connection_ft2) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Keine Verbindung FT2");
		if (display_state.printed_lastline.lastline != lastline_no_connection_ft2 || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_no_connection_ft2;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_no_connection(2));
		}
	// Prio 7: Leitungsstoerung UGIS, falls vorhanden
	} else if (current_lastline & lastline_leitungsstoerung_ugis) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Leitungsstoerung UGIS");
		if (display_state.printed_lastline.lastline != lastline_leitungsstoerung_ugis || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_leitungsstoerung_ugis;
			DispClrLine(lastline());
			DispString(lastline(), 0, (char *)s_leitungsstoerung_ugis[currentLanguage]);
		}
	// Prio 8: Adresse fehlerhaft UGIS, falls vorhanden
	} else if (current_lastline & lastline_address_fail_ugis) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Adresse fehlerhaft UGIS");
		getMoreLastlineInfo(lastline_address_fail_ugis, &address, NULL);
		if (display_state.printed_lastline.lastline != lastline_address_fail_ugis
				|| display_state.printed_lastline.info.address != address || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_address_fail_ugis;
			display_state.printed_lastline.info.address = address;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_ugis_adresse_fehlerhaft(address));
		}
	// Prio 9: Adresse doppelt UGIS, falls vorhanden
	} else if (current_lastline & lastline_address_double_ugis) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Adresse doppelt UGIS");
		getMoreLastlineInfo(lastline_address_double_ugis, &address, NULL);
		if (display_state.printed_lastline.lastline != lastline_address_double_ugis
				|| display_state.printed_lastline.info.address != address || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_address_double_ugis;
			display_state.printed_lastline.info.address = address;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_ugis_adresse_doppelt(address));
		}
	// Prio 10: Smartryx-Revision aktiv, falls vorhanden
	} else if (current_lastline & lastline_smartryx_revision) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Smartryx-Revision");
		getMoreLastlineInfo(lastline_smartryx_revision, NULL, &timeout);
		if (display_state.printed_lastline.lastline != lastline_smartryx_revision
				|| display_state.printed_lastline.info.timeout != timeout || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_smartryx_revision;
			display_state.printed_lastline.info.timeout = timeout;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_smartryx_revision(timeout));
		}
	// Prio 11: Wartungsmodus aktiv, falls vorhanden
	} else if (current_lastline & lastline_wartungsmodus) {
		printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Wartungsmodus");
		getMoreLastlineInfo(lastline_wartungsmodus, NULL, &timeout);
		if (display_state.printed_lastline.lastline != lastline_wartungsmodus
				|| display_state.printed_lastline.info.timeout != timeout || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_wartungsmodus;
			DispClrLine(lastline());
			DispString(lastline(), 0, get_s_wartungsmodus_aktiv(timeout));
		}
	// Prio 12: Uhrzeit/Cursor anzeigen
	} else {
		if (display_state.current_ebene == lvl_ruhe && (sysconpro_config.CursorAnzeigen() || sysconpro_config.UhrzeitAnzeigen())) {
			printDbgLevel(DebugAnzeigeInfo, "checkLastline ", "Cursor/Uhrzeit");
			// Jetzt Uhrzeit/Cursor anzeigen
			if (display_state.printed_lastline.lastline != lastline_cursor_time || future_state.do_reprint_lastline) {
				if (second_passed)
					second_passed = false;
				display_state.printed_lastline.lastline = lastline_cursor_time;
				DispClrLine(lastline());
				printUhrzeitOrCursor();
			// Jetzt Sekunde vergangen -> Uhrzeit aktualisieren bzw. Cursor blinken
			} else if (second_passed) {
				second_passed = false;
				DispClrLine(lastline());
				printUhrzeitOrCursor();
				hgb_on = false;			// HGB kann ausgemacht werden
			}
		// Sollte eigtl. nicht passieren
		} else if (display_state.printed_lastline.lastline != lastline_none || future_state.do_reprint_lastline) {
			display_state.printed_lastline.lastline = lastline_none;
			DispClrLine(lastline());
		} else {
			hgb_on = false;				// HGB kann ausgemacht werden
		}
	}

	if (hgb_on)
		HGB_on(DO_TIMEOUT);

	if (future_state.do_reprint_lastline)
		future_state.do_reprint_lastline = false;

}

/**
 * \brief Gibt alle anstehenden Stati der letzten Zeile zurueck.
 *
 * \return Bitmaske der anstehenden Stati.
 */
lastline_t getCurrentLastline(void) {
	// Vorbelegen mit niedrigster Prio
	lastline_t current = lastline_cursor_time;
	// Special State -> nix in der untersten Zeile anzeigen
	if (display_state.current_ebene == lvl_history || display_state.current_ebene == lvl_contrast
			|| display_state.current_ebene == lvl_dispfatinformation || display_state.current_ebene == lvl_lampentest)
		current |= lastline_none;

	// FBF-C: Wenn zwei Meldungen in aktueller Ebene, dann unten nix mehr Platz
	if (is_device(devFBF_C)
				&& ((display_state.current_ebene == lvl_alarm && display_state.current_meldungen_in_logischer_ebene.num_alarm > 1)
					|| (display_state.current_ebene == lvl_brandfallsteuerung && display_state.current_meldungen_in_logischer_ebene.num_brandfallsteuerung > 1)
					|| (display_state.current_ebene == lvl_stoerung && display_state.current_meldungen_in_logischer_ebene.num_stoerung > 1)
					|| (display_state.current_ebene == lvl_abschaltung && display_state.current_meldungen_in_logischer_ebene.num_abschaltung > 1))) {
			current |= lastline_none;
	} else if ((is_device(devSIT_FT) || is_device(devWA_FT)) && sysconpro_config.SITWABMZRueckstellen()//SH250130 auch Webacc
				&& (display_state.current_meldungen_in_logischer_ebene.num_alarm > 0
						|| display_state.current_meldungen_in_logischer_ebene.num_voralarm > 0//SH250130 Voralarme auch rückstellbar
						|| display_state.current_meldungen_in_logischer_ebene.num_revision > 0//SH250130 Revisionsalarme auch rückstellbar
						/*|| display_state.current_meldungen_in_logischer_ebene.num_stoerung > 0*/)) {	// MS261021: Bei Stoerung nicht. Ist nicht sicher ueber BMZ Rueckstellen rueckstellbar
			current |= lastline_daitem_bmz_rueckstellen;
	}

	TIFStatus IFStatus = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY);

	// Leitungsstoerung BMZ
	if ((IFStatus & ERR_BMZ) || (BmzIfStatus/* & ERR_BMZ*/)){
		//printDbgLevel(DebugError, "ERR Leitungsstörung BMZ letzte Zeile ", "An");// Achtung Dbg kommt dann permanent
			current |= lastline_leitungsstoerung_bmz;
	}
	// Keine Verbdindung mit FT1 (FBF-C oder SIT oder WA oder FAT oder FBF oder FAT bei FAT/FBF-Kombi)
	if ((is_device(devFBF_C) && (IFStatus & ERR_FT_FBFC))
			|| (is_device(devFAT_FT) && (IFStatus & ERR_FT_FAT))
			|| (is_device(devSIT_FT) && (IFStatus & ERR_FT_SIT))
			|| (is_device(devFBF_FT) && (IFStatus & ERR_FT_FBF))
			|| (is_device(devFBT_FT) && (IFStatus & ERR_FT_FAT) && !(IFStatus & ERR_FT_FBF)))
		current |= lastline_no_connection_ft1;
	// keine Verbindung mit FT1 und FT2 (FAT und FBF)
	if (is_device(devFBT_FT) && (IFStatus & ERR_FT_FAT) && (IFStatus & ERR_FT_FBF))
		current |= lastline_no_connection_ft12;
	// keine Verbindung zu FBF bei FAT/FBF-Kombi
	if (is_device(devFBT_FT) && !(IFStatus & ERR_FT_FAT) && (IFStatus & ERR_FT_FBF))
		current |= lastline_no_connection_ft2;
	// Leitungsstoerung UGIS
	if (IFStatus & ERR_UGIS)
		current |= lastline_leitungsstoerung_ugis;
	// Adressfehler UGIS
	if (IFStatus & ERR_ADR_FAIL)
		current |= lastline_address_fail_ugis;	
	// Adresse doppelt UGIS
	if (IFStatus & ERR_ADR_DBL)
		current |= lastline_address_double_ugis;
	// Smartryx Revision
	// TODO +++ IFStatus-Flag mit Leben fuellen
	if (IFStatus & YX_Revision)
		current |= lastline_smartryx_revision;
	// Wartungsmodus
	if (IFStatus & FT_Wartungsmodus)
		current |= lastline_wartungsmodus;

	return current;
}

/**
 * \brief Gibt zusaetzliche Informationen zu einer lastline zurueck.
 *
 * \param lastline Um welchen Status geht es?
 * \param address Pointer zu Adresse, falls es um eine Adresse geht. Sonst NULL.
 * \param timeout Pointer zu Timeout, falls es um einen Timeout geht. Sonst NULL.
 */
void getMoreLastlineInfo(lastline_t lastline, uint8_t *address, tmUnix_t *timeout) {
	switch (lastline) {
		case lastline_leitungsstoerung_bmz:
			if (!address)
				printDbgLevel(DebugAnzeigeWarning, "getMoreLastlineInfo: keine Adresse fuer Leitungsstoerung BMZ", "");
			else
				*address = NextBMZ(BmzIfStatus);
			break;
		case lastline_address_fail_ugis:
		case lastline_address_double_ugis:
			if (!address)
				printDbgLevel(DebugAnzeigeWarning, "getMoreLastlineInfo: keine Adresse fuer UGIS-Adressfehler", "");
			else
				*address = cMyAdr; // Beide Fehler betreffen das eigene Geraet.
			break;
		case lastline_smartryx_revision:
			if (!timeout)
				printDbgLevel(DebugAnzeigeWarning, "getMoreLastlineInfo: kein Timeout fuer Smartryx-Revision", "");
			else
			// TODO +++ Echten Smartryx-Timeout hinzu
			*timeout = LONG_MAX;
			break;
		case lastline_wartungsmodus:
			if (!timeout || !wartungsmodus_timeout)
				printDbgLevel(DebugAnzeigeWarning, "getMoreLastlineInfo: kein Timeout fuer Smartryx-Revision", "");
			else
				*timeout = wartungsmodus_timeout;
			break;

		default:
			if (address != NULL)
				*address = 0;
			if (timeout != NULL)
				*timeout = 0;
			printDbgLevel(DebugAnzeigeWarning, "getMoreLastlineInfo: Unerwartete lastline: ", (char *)s_lastline(lastline));
			break;
	}
}

/**
 * \brief Uhrzeit oder Cursor oder gar nichts ausgeben, je nach SysconPro-Option.
 */
void printUhrzeitOrCursor(void) {
	char s_uhrzeit_cursor[27] = {0};
	static bool is_second_switch = false;

	if (sysconpro_config.CursorAnzeigen())
	{// Immer eine Sekunde leer und eine Sekunde was anzeigen
#ifdef BMZ_AlterRedBus //SH260519
				if (is_second_switch)
					sprintf(s_uhrzeit_cursor, ">> komp. RedBus Adr.%i", cMyAdr);
				else
					sprintf(s_uhrzeit_cursor, "   komp. RedBus Adr.%i", cMyAdr);
#else
		if (is_second_switch) {
			if (sysconpro_config.UGISBusAktiv())
				sprintf(s_uhrzeit_cursor, ">> UGIS-Adresse %i", cMyAdr);
			else
				sprintf(s_uhrzeit_cursor, ">>");
		} else if (sysconpro_config.UGISBusAktiv())
			sprintf(s_uhrzeit_cursor, "   UGIS-Adresse %i", cMyAdr);
#endif
	}
	else if (sysconpro_config.UhrzeitAnzeigen()) {
		strncpy(s_uhrzeit_cursor, szRtcTime, sizeof(s_uhrzeit_cursor));
		// Englisch: Datum mit / statt .
		if (currentLanguage == EN) {
			s_uhrzeit_cursor[2] = '/';
			s_uhrzeit_cursor[5] = '/';
		}
		// 2 Zeichen muessen blinken. Deshalb einmal normal : und einmal . zwischen Minute und Sekunde
		if (is_second_switch) 
			s_uhrzeit_cursor[sizeof(szRtcTime) - 4] = 0x1C; // 0x1C ist der untere Teil des Doppelpunkts
	} else {
		printDbgLevel(DebugAnzeigeInfo, "printUhrzeitOrCursor ", "Keine Uhrzeit und kein Cursor anzeigen");
	}
	DispString(lastline(), 3, s_uhrzeit_cursor);
	is_second_switch = !is_second_switch;
}

/**
 * \brief Pruefen ob ein cModus in einer logischer Ebene liegt.
 *
 * \param cModus Modus der Meldung.
 * \param ebene Ebene, in der der cModus evtl. liegt.
 *
 * \return true, wenn der cModus in der logischen Ebene ist, sonst false.
 */
bool is_in_logischer_ebene(unsigned char cModus, level_t ebene) {
	switch (ebene) {
		// Ebenen ohne normale Meldungen: false
		case lvl_none:
		case lvl_unknown:
		case lvl_auto:
		case lvl_ruhe:
		case lvl_letzter_alarm:
		case lvl_lampentest:
		case lvl_history:
		case lvl_contrast:
		case lvl_dispfatinformation:
			return false;

		case lvl_alarm:
			// Alarme anzeigen
			if (cModus == SET_ALARM && sysconpro_config.AlarmeAnzeigen())
				return true;
			// TAL anzeigen und zwar als Alarm
			if (cModus == SET_TECHALARM && sysconpro_config.TechnischeAlarmeAnzeigen() && sysconpro_config.TechnischeAlarmeAlsAlarme())
				return true;
			// Revisionen anzeigen und kein WebAccessor
			if (cModus == SET_REVISION && sysconpro_config.RevisionsalarmeAnzeigen() && !is_device(devWA_FT))
				return true;
			// Voralarme anzeigen und kein WebAccessor und kein SIT
			if (cModus == SET_VORALARM && sysconpro_config.VoralarmeAnzeigen() && !is_device(devSIT_FT) && !is_device(devWA_FT))
				return true;
			break;

		// nur SIT und WebAccessor
		case lvl_voralarm:
			// Voralarme anzeigen
			if (cModus == SET_VORALARM && sysconpro_config.VoralarmeAnzeigen())
				return true;
			break;

		case lvl_stoerung:
			// Stoerungen anzeigen
			if (cModus == SET_STOERUNG && sysconpro_config.StoerungenAnzeigen())
				return true;
			// FAT-Stoerungen anzeigen
			if (cModus == SET_FATSTOERUNG && sysconpro_config.GeraeteStoermeldungen())
				return true;
			// Dev-Stoerungen anzeigen
			if (cModus == SET_DEVSTOERUNG && sysconpro_config.GeraeteStoermeldungen())
				return true;
			// Systemstoerungen anzeigen
			if (cModus == SET_SYSTEMSTOERUNG && sysconpro_config.SystemstoerungenAnzeigen())
				return true;
			// Technische Alarme anzeigen (in Stoerungeebene)
			if (cModus == SET_TECHALARM && !sysconpro_config.TechnischeAlarmeAlsAlarme() && sysconpro_config.TechnischeAlarmeAnzeigen())
				return true;

			break;
		case lvl_abschaltung:
			// Abschaltungen anzeigen
			if (cModus == SET_ABSCHALTUNG && sysconpro_config.AbschaltungenAnzeigen())
				return true;
			// Systemabschaltungen anzeigen
			if (cModus == SET_SYSTEMABSCHALTUNG && sysconpro_config.SystemabschaltungenAnzeigen())
				return true;
			break;

		// nur FBF-C
		case lvl_brandfallsteuerung:
			// keine SysconPro-Option fuer Brandfallsteuerung -> immer anzeigen
			if (cModus == SET_BFSTEUERUNG)
				return true;
			break;

		// nur WebAccessor
		case lvl_revision:
			if (cModus == SET_REVISION && sysconpro_config.RevisionsalarmeAnzeigen())
				return true;
			break;

		default:
			printDbgLevel(DebugAnzeigeWarning, "is_in_logischer_ebene: Unerwartete Ebene: ", (char *)s_ebene[ebene]);
			return false;
	}

	return false;
}

uint8_t firstline(void) {
	// FBF-C ab Zeile 1, sonst 0
	if (is_device(devFAT_FT) || is_device(devFBT_FT) || is_device(devSIT_FT) || is_device(devWA_FT) || is_device(devFAT6))
		return 0;
	else
		return 1;
}

uint8_t lastline(void) {
	// FAT6 0 - 3, FBF-C 1 - 4, alle anderen 0 - 7
	if (is_device(devFAT6))
		return 3;
	else if (is_device(devFAT_FT) || is_device(devSIT_FT) || is_device(devWA_FT) || is_device(devFBT_FT))
		return 7;
	else if (is_device(devFBF_C))
		return 4;
	else
		return 1;	
}

/**
 * \brief Gibt die erste Zeile (0-indiziert) zurueck, in der der Ruhetext angezeigt wird.
 *
 * \details Wie firstline(), aber falls irgendwann eine Aenderung kommt, lieber eine eigene Funktion.
 */
uint8_t firstruhetextline(void) {
	if (is_device(devFBF_C))
		return 1;
	else
		return 0;
}

void HGB_on(hgb_timeout_t timeout) {
	FT_Anzeige_LED(LED_HGB_Generic, tLED_ON);
	if (timeout == DO_TIMEOUT)
		StoppOrResetCounter(HGB_COUNTER, COUNTER_RESET);
	else if (timeout == FOREVER)
		StoppOrResetCounter(HGB_COUNTER, COUNTER_STOPP);
	future_state.is_hgb_timeout = false;
}

/**
 * \brief Eine Anzeige-bezogene LED auf einem Frontend setzen.
 *
 * \param led LED, die gesetzt werden soll. Nutzt die LED-Definitionen unter moduldata.h:led_type
 * \param state Zustand, in dem die LED gesetzt werden soll.
 *
 * \details
 * Diese Funktion betrifft nur gewisse LEDs. Dazu gehoeren Betriebs-LEDs und LEDs, die durch das Geraet
 * selbst gesetzt werden (also z.B. keine Loeschanlage ausgeloest. Alarm-LED auf dem FAT allerdings schon, 
 * da diese durch das Geraet selbst gesetzt wird).
 * LED_HGB ist nicht in led_type definiert. Kann allerdings trotzdem genutzt werden, da immer korrekt
 * ueber #defines je nach Geraet.
 */
#ifdef VERBOSE_DEBUG_ANZEIGE
void FT_Anzeige_LED_Dbg(enum led_types led, zus_t state, const char *funcname, const int line) {
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s hat FT_Anzeige_LED in Zeile %i gerufen: LED %s auf %s setzen.", funcname, line, s_LED_TYPES[led], s_FT_LED_STATES[state]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");
#else
void FT_Anzeige_LED(enum led_types led, zus_t state) {
#endif

	memset(dbg_msg, 0, sizeof(dbg_msg));
	// moegliche states: tLED_OFF, tLED_ON, tLED_1HZ
	switch (led) {
		case LED_KeyUp:
			if (is_device(devFBF_C) || is_device(devFBF_FT))
				break;
			else 
				FT_Set_LED(get_display(), LED_FAT_KeyUp, state);	// Gleiche Beledung fuer alle Frontends
			break;
		case LED_KeyDown:
			if (is_device(devFBF_C) || is_device(devFBF_FT))
				break;
			else 
				FT_Set_LED(get_display(), LED_FAT_KeyDown, state);	// Gleiche Beledung fuer alle Frontends
			break;
		case LED_KeyEbene:
			if (is_device(devFBF_C) || is_device(devFBF_FT))
				break;
			else 
				FT_Set_LED(get_display(), LED_FAT_KeyLevel, state);	// Gleiche Beledung fuer alle Frontends
			break;
		case LED_KeySummerAb:
			if (is_device(devFBF_C) || is_device(devFBF_FT))
				break;
			else 
				FT_Set_LED(get_display(), LED_FAT_KeyAkustik, state);	// Gleiche Beledung fuer alle Frontends
			break;
		case LED_Btr:
			if (FbfRetainedMaster() && (is_device(devFBF_FT) || is_device(devFBT_FT)))
				FBF2LedArr(LED_Btr, state, false);
			if (is_device(devSIT_FT) || is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_Betrieb, state);
			else if (is_device(devFBT_FT)) {
				FT_Set_LED(devFAT_FT, LED_FAT_Betrieb, state);
				FT_Set_LED(devFBF_FT, LED_FBF_Betrieb, state);
			} else if (is_device(devFBF_FT))
				FT_Set_LED(devFBF_FT, LED_FBF_Betrieb, state);
			else if (is_device(devFAT_FT))
				FT_Set_LED(devFAT_FT, LED_FAT_Betrieb, state);
			else if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_Betrieb, state);
			else if (is_device(devFBA_FT))
				FT_Set_LED(devFBA_FT, LED_FBA_Betrieb, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Betrieb fuer dieses Geraet. ", sizeof(dbg_msg));

			break;
		case LED_Alarm:
			if (is_device(devSIT_FT) || is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_Alarm, state);
			else if (is_device(devFAT_FT) || is_device(devFBT_FT))
				FT_Set_LED(get_display(), LED_FAT_Alarm, state);
			else if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_Alarm, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Alarm fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		case LED_Stoerung:
			if (is_device(devSIT_FT) || is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_Stoer, state);
			else if (is_device(devFAT_FT) || is_device(devFBT_FT))
				FT_Set_LED(get_display(), LED_FAT_Stoer, state);
			else if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_Stoer, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Stoerung fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		case LED_Abschaltung:
			if (is_device(devSIT_FT) || is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_Ab, state);
			else if (is_device(devFAT_FT) || is_device(devFBT_FT))
				FT_Set_LED(get_display(), LED_FAT_Ab, state);
			else if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_Ab, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Abschaltung fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		case LED_Voralarm:
			if (is_device(devSIT_FT) || is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_Voralarm, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Voralarm fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		case LED_RevAlarm:
			if (is_device(devWA_FT))
				FT_Set_LED(get_display(), LED_SIT_RevAlarm, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED RevAlarm fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		// TODO +++ Brandfall und LoeschAnlage vermutlich nicht noetig, da nicht durch Anzeige gesteuert
		case LED_Brandfall:
			if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_BFaktiv, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Brandfall fuer dieses Geraet. ", sizeof(dbg_msg));
			break;
		case LED_LoeschAnlage:
			if (is_device(devFBF_C))
				FT_Set_LED(devFBF_C, LED_FBFC_LAausg, state);
			else
				strncpy(dbg_msg, "Fehler: Keine LED Loeschanlage fuer dieses Geraet. ", sizeof(dbg_msg));
		break;
		case LED_HGB_Generic:
			if (get_display() != devNo)
				FT_Set_LED(get_display(), LED_HGB, state);
			else
				strncpy(dbg_msg, "Fehler: Kein Display fuer HGB-LED. ", sizeof(dbg_msg));
			break;
		default:
			sprintf(dbg_msg, "Fehler: Unbekannte LED %x. ", led);
			break;
	}
	if (strlen(dbg_msg) > 0)
		printDbgLevel(DebugAnzeigeWarning, "FT_Anzeige_LED: ", dbg_msg);
}


/**
 * \brief LEDs der angeschlossenen Geraete an.
 *
 * \return 0 wenn fertig, sonst die Millisekunden bis zum naechsten Aufruf(UGISAdr in sec)
 *
 * \details
 * Wenn mehrere Geraete im Bus sind, werden die Adressen
 * nacheinander angesprochen mit 1s Verzoegerung pro Adresse.
 *
 * bei ersten Aufruf return:Wartezeit UGISAdr; jeder 2.Aufruf: LEDs schalten und return:0
 */
int MakeLightshow() {

	static int which_iteration = 0;
	const uint16_t WAIT_TIME_BETWEEN_DEVICES = 1000;
	uint8_t wait_cycles;
/* Wenn Lauflicht:
 * <Anz LEDs> Aufrufe: je eine LED=an/alte=aus
 * 											return: Zeit wie diese LED an sein soll
 * letzter Aufruf: return 0;//geht in DispFatInformation dann nach 3sec in next step
 * => hoher traffic zum FT
 * Zeit zwischen Aufrufen: UGISAdr/AnzLEDs aber mind. 50ms? oder fix und erst mal nur warten?
 */
	if (deviceConfig->cUGISAdr > 0)
		wait_cycles = deviceConfig->cUGISAdr - 1;
	else
		wait_cycles = 0;

	//erste Aufruf: nur return:Wartezeit=UGISAdr
	if (which_iteration == 0)
	{
		which_iteration++;
		if (wait_cycles > 0)
			return WAIT_TIME_BETWEEN_DEVICES * wait_cycles;
	}

	int delay;

	if (is_device(devFBT_FT)) {
		if (which_iteration == 1) {
			delay = MakeLightshowFAT();
			if (delay > 0) {
				return delay;
			} else {
				which_iteration++;
				return 50;
			}
		} else if (which_iteration == 2) {
			delay = MakeLightshowFBF();
			if (delay == 0) {
				which_iteration = 0;
			}
			return delay;
		} else {
			which_iteration = 0;
			return 0;
		}
	} else if (is_device(devFAT_FT)) {
		delay = MakeLightshowFAT();
		if (delay == 0)
			which_iteration = 0;
		return delay;
	} else if (is_device(devFBF_FT)) {
		delay = MakeLightshowFBF();
		if (delay == 0)
			which_iteration = 0;
		return delay;
	} else if (is_device(devSIT_FT) || is_device(devWA_FT)) {
		delay = MakeLightshowSITWA();
		if (delay == 0)
			which_iteration = 0;
		return delay;
	} else if (is_device(devFBF_C)) {
		delay = MakeLightshowFBFC();
		if (delay == 0)
			which_iteration = 0;
		return delay;
	} else if (is_device(devFBA_FT)) {
		delay = MakeLightshowFBA();
		if (delay == 0)
			which_iteration = 0;
		return delay;
	} else {
		which_iteration = 0;
		return 0;
	}
}

int MakeLightshowFAT() {
	//SH220926 FT_Set_LED() ersetzt durch FT_Set_LED_temp(): LEDs nicht in ft.leds.stored uebernehmen
	static int which_iteration = 0;

	for (int i = 0; i <= LED_FAT_MAX; i++) {
		if (is_led_used(devFAT_FT, i))
			ft.leds[devFAT_FT][i].ist = tDUMMY;
	}

	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyUp, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyDown, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyLevel, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyUp, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyAkustik, tLED_ON);
			break;
		case 4:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyDown, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Betrieb, tLED_ON);
			break;
		case 5:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyLevel, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Alarm, tLED_ON);
			break;
		case 6:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_KeyAkustik, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Stoer, tLED_ON);
			break;
		case 7:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Betrieb, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Ab, tLED_ON);
			break;
		case 8:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Alarm, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz1, tLED_ON);
			break;
		case 9:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Stoer, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz2, tLED_ON);
			break;
		case 10:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Ab, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz3, tLED_ON);
			break;
		case 11:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz1, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz4, tLED_ON);
			break;
		case 12:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz2, tLED_OFF);
			break;
		case 13:
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz3, tLED_OFF);
			FT_Set_LED_temp(devFAT_FT, LED_FAT_Zusatz4, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 150;
}

int MakeLightshowFBF() {
	static int which_iteration = 0;

	for (int i = 0; i <= LED_FAT_MAX; i++) {
		if (is_led_used(devFBF_FT, i))
			ft.leds[devFBF_FT][i].ist = tDUMMY;
	}

#ifdef deviceBWBT_FT
	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_Betrieb, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyAkustik, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BMZrueck, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_Betrieb, tLED_OFF);
			break;
		case 4:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyAkustik, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 500;

#else
	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_Betrieb, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_LAausg, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_AkustikAb, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_Betrieb, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyAkustik, tLED_ON);
			break;
		case 4:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_LAausg, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_UEAb, tLED_ON);
			break;
		case 5:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_AkustikAb, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyUEab, tLED_ON);
			break;
		case 6:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyAkustik, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_UEausg, tLED_ON);
			break;
		case 7:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_UEAb, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BFSab, tLED_ON);
			break;
		case 8:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyUEab, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyBFSab, tLED_ON);
			break;
		case 9:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_UEausg, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BMZrueck, tLED_ON);
			break;
		case 10:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BFSab, tLED_OFF);
			break;
		case 11:
			FT_Set_LED_temp(devFBF_FT, LED_FBF_KeyBFSab, tLED_OFF);
			FT_Set_LED_temp(devFBF_FT, LED_FBF_BMZrueck, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 150;
#endif
}

int MakeLightshowSITWA() {
	Tdevice display = get_display();
	static int which_iteration = 0;

	for (int i = 0; i <= LED_FAT_MAX; i++) {
		if (is_led_used(display, i))
			ft.leds[display][i].ist = tDUMMY;
	}

	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(display, LED_SIT_Betrieb, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(display, LED_SIT_Alarm, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(display, LED_SIT_Stoer, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(display, LED_SIT_Betrieb, tLED_OFF);
			FT_Set_LED_temp(display, LED_SIT_Ab, tLED_ON);
			break;
		case 4:
			FT_Set_LED_temp(display, LED_SIT_Alarm, tLED_OFF);
			FT_Set_LED_temp(display, LED_SIT_Voralarm, tLED_ON);
			break;
		case 5:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyUp, tLED_ON);
			} else {
				FT_Set_LED_temp(display, LED_SIT_RevAlarm, tLED_ON);
			}
			FT_Set_LED_temp(display, LED_SIT_Stoer, tLED_OFF);
			break;
		case 6:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyDown, tLED_ON);
			} else {
				FT_Set_LED_temp(display, LED_SIT_Revision, tLED_ON);
			}
			FT_Set_LED_temp(display, LED_SIT_Ab, tLED_OFF);
			break;
		case 7:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyLevel, tLED_ON);
			} else {
				FT_Set_LED_temp(display, LED_SIT_Gateway, tLED_ON);
			}
			FT_Set_LED_temp(display, LED_SIT_Voralarm, tLED_OFF);
			break;
		case 8:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyUp, tLED_OFF);
				FT_Set_LED_temp(display, LED_SIT_KeyAkustik, tLED_ON);
			} else {
				FT_Set_LED_temp(display, LED_SIT_RevAlarm, tLED_OFF);
				FT_Set_LED_temp(display, LED_SIT_KeyUp, tLED_ON);
			}
			break;
		case 9:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyDown, tLED_OFF);
			} else {
				FT_Set_LED_temp(display, LED_SIT_Revision, tLED_OFF);
				FT_Set_LED_temp(display, LED_SIT_KeyDown, tLED_ON);

			}
			break;
		case 10:
			if (display == devSIT_FT) {
				FT_Set_LED_temp(display, LED_SIT_KeyLevel, tLED_OFF);
				FT_Set_LED_temp(display, LED_SIT_KeyAkustik, tLED_OFF);
				which_iteration = 0;
				return 0;
			} else {
				FT_Set_LED_temp(display, LED_SIT_Gateway, tLED_OFF);
				FT_Set_LED_temp(display, LED_SIT_KeyLevel, tLED_ON);

			}
			break;
		// Jetzt nur noch WA
		case 11:
			FT_Set_LED_temp(display, LED_SIT_KeyUp, tLED_OFF);
			FT_Set_LED_temp(display, LED_SIT_KeyAkustik, tLED_ON);
			break;
		case 12:
			FT_Set_LED_temp(display, LED_SIT_KeyDown, tLED_OFF);
			break;
		case 13:
			FT_Set_LED_temp(display, LED_SIT_KeyLevel, tLED_OFF);
			FT_Set_LED_temp(display, LED_SIT_KeyAkustik, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 150;

}

int MakeLightshowFBA() {
	static int which_iteration = 0;

	for (int i = 0; i <= LED_FAT_MAX; i++) {
		if (is_led_used(devFBA_FT, i))
			ft.leds[devFBA_FT][i].ist = tDUMMY;
	}

	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Betrieb, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Brandalarm, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Stoerung, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Betrieb, tLED_OFF);
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Fernalarm, tLED_ON);
			break;
		case 4:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Brandalarm, tLED_OFF);
			FT_Set_LED_temp(devFBA_FT, LED_FAT_Betrieb, tLED_ON);
			break;
		case 5:
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Stoerung, tLED_OFF);
			FT_Set_LED_temp(devFBA_FT, LED_FBA_Fernalarm, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 200;
}

int MakeLightshowFBFC() {
	static int which_iteration = 0;

	for (int i = 0; i <= LED_FAT_MAX; i++) {
		if (is_led_used(devFBF_C, i))
			ft.leds[devFBF_C][i].ist = tDUMMY;
	}

	switch (which_iteration) {
		case 0:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Betrieb, tLED_ON);
			break;
		case 1:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Alarm, tLED_ON);
			break;
		case 2:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Stoer, tLED_ON);
			break;
		case 3:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Betrieb, tLED_OFF);
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Ab, tLED_ON);
			break;
		case 4:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Alarm, tLED_OFF);
			FT_Set_LED_temp(devFBF_C, LED_FBFC_BFaktiv, tLED_ON);
			break;
		case 5:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Stoer, tLED_OFF);
			FT_Set_LED_temp(devFBF_C, LED_FBFC_LAausg, tLED_ON);
			break;
		case 6:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Ab, tLED_OFF);
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Alarmier, tLED_ON);
			break;
		case 7:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_BFaktiv, tLED_OFF);
			break;
		case 8:
			FT_Set_LED_temp(devFBF_C, LED_FBFC_LAausg, tLED_OFF);
			FT_Set_LED_temp(devFBF_C, LED_FBFC_Alarmier, tLED_OFF);
			which_iteration = 0;
			return 0;
	}

	which_iteration++;
	return 150;
}

/**
 * \brief Informationen zu Firmware und Konfiguration ausgeben. Ausserdem alle LEDs an/aus.
 *
 * \return 0 wenn fertig, sonst die Millisekunden bis zum naechsten Aufruf.
 */
int DispFatInformation(void)
{
	static int which_iteration = 0;			// Welche Iteration der Funktion?
	bool longReset = LongResetWasDetected();
	if (!longReset && which_iteration == 0) {
		which_iteration = 4;
	}

	char s_buffer[DISP_WIDTH + 1] = {0};// Ein Puffer fuer alle Texte
	int delay;													// Wartezeit bis zum naechsten Aufruf
	bool is_fbf_c_line_free = false;		// Zeile 3 bei FBF-C frei fuer Terminierung BMZ aktiv/inaktiv? (nur wenn nicht "Nur FBF-B-Funktionen!")
LongResetWasDetected();
	switch (which_iteration)
	{
		case 0:
			SetLed(SUMMER, tSuON);
			LedTask();
			which_iteration++;
			return 100;
		case 1:
			SetLed(SUMMER, tSuOFF);
			LedTask();
			which_iteration++;
			return 50;
		case 2:
			SetLed(SUMMER, tSuON);
			LedTask();
			which_iteration++;
			return 100;
		case 3:
			SetLed(SUMMER, tSuOFF);
			LedTask();
			which_iteration++;
			return 50;
		case 4:
					DispClrScr();

					/// Erste Zeile erste Seite
					if (is_device(devFBT_FT))
#ifdef deviceBWA
						strcpy(s_buffer, "FAT/BF(BWA)");
#else
						strcpy(s_buffer, "FAT/FBF");
#endif
					else
					{
						Tdevice dev = (myDevice == devNo) ? devSM4 : myDevice;
						strcpy(s_buffer, s_devices[dev]);
					}
					strncat(s_buffer, " SCHRANER GmbH", DISP_WIDTH - strlen(s_buffer));
					DispString(firstline(), 0, s_buffer);
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 1. Zeile: ", s_buffer);

					/// Zweite Zeile erste Seite
					DispString(firstline() + 1, 0, get_s_ugis_info());
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 2. Zeile: ", get_s_ugis_info());


					/// Dritte Zeile erste Seite
					if (is_device(devFBF_C) && sysconpro_config.AlsAlternativesGeraetAusgeben())
						DispString(firstline() + 2, 0, "Nur FBF-B-Funktionen!");
					else if (!is_device(devFBF_C))
						DispDividingLine(firstline() + 2, DIVIDING_LINE_SPLIT);
					else
						is_fbf_c_line_free = true;

					/// Vierte Zeile erste Seite
					memset(s_buffer, 0, sizeof(s_buffer));
					sprintf(s_buffer, "BMZ: %s", szBMZTyp);
					DispString(firstline() + 3, 0, s_buffer);
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 4. Zeile: ", s_buffer);

					/// Fuenfte Zeile erste Seite bzw. 3. Zeile, wenn FBF-C und nicht "Nur FBF-B-Funktionen"
					memset(s_buffer, 0, sizeof(s_buffer));
					sprintf(s_buffer, "%s", get_s_terminierung_bmz(sysconpro_config.BMZSchnittstelleTerminierungAktiv()));
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 5. Zeile: ", s_buffer);
					if (is_device(devFBF_C) && is_fbf_c_line_free)
						DispString(firstline() + 2, 0, s_buffer);
					else if (!is_device(devFBF_C))
						DispString(firstline() + 4, 0, s_buffer);

					// FIXME: Es kann immer noch sein, dass zwischendurch von woanders eine interne LED gesetzt wird.
					// Diese wird dann ueberschrieben bei RestoreLeds(true) weiter unten.
					RestoreLeds(false);		// Alle internen SM4-LEDs zwischenspeichern

					//Alle LEDs direkt auf SM4 an
					//SetLed(LED_BETRIEB_GE, tLED_ON);SH260204 raus: nie einzeln: wie SaS-Relais
					SetLed(LED_BETRIEB_GN, tLED_ON);
					SetLed(LED_DIAG_CAN_GE, tLED_ON);//OK
					SetLed(LED_DIAG_CAN_GN, tLED_ON);//OK
					SetLed(LED_DIAG_ESPA_GE, tLED_ON);//OK
					SetLed(LED_DIAG_ESPA_GN, tLED_ON);//OK
					SetLed(LED_DIAG_UGIS1, tLED_ON);			//D165
					SetLed(LED_DIAG_UGIS2, tLED_ON);			//D164
					SetLed(REL_STOER, tLED_ON);
					//CommTxString(COM1, "\tIteration0: alle SM4-LED an:");CommTxShort(COM1, 5);//
					LedTask();

					which_iteration++;
					return 5;//in 5ms next??
		case 5://Lauflicht/alle LEDs an
					delay = MakeLightshow();//return: UGISAdr in sec

					//erster Aufruf MakeLightshow: UGISAdr in sec nur warten
					if(delay)//nur wenn Slave im UGIS: nur warten UGISAdr. in sec(koennte auch LEDs durchlaufen lassen)
					{
						//CommTxString(COM1, "\tIteration1.1: nur warten(UGIS in sec)");CommTxShort(COM1, delay);//
						return delay;
					}
					//letzter Aufruf MakeLightshow: darin alle LEDs=an und hier Summer=an
					else
					{
						which_iteration++;
						#if !defined(NoSummerTest)   				// SH260721 Summer erst an wenn Lightshow laeuft(~3sec lang)
							SetLed(SUMMER, tSuON);
							LedTask();
						#endif

						//CommTxString(COM1, "\tIteration1.2: LEDs und Summer an(3sec)");CommTxShort(COM1, 3000);//
						return 3000;//in 3sec next iteration2 (solange Summer und LEDs an)
					}
		case 6://3sec
					DispClrScr();
					SetLed(SUMMER, tSuOFF);//
					LedTask();
					/// Erste Zeile zweite Seite
					DispString(firstline(), 0, szAnpassung);
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 1. Zeile: ", szAnpassung);

					/// Zweite Zeile zweite Seite
					sprintf(s_buffer, "Build: %s", get_s_build());
					DispString(firstline() + 1, 0, s_buffer);
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 2. Zeile: ", s_buffer);

					/// Dritte Zeile zweite Seite
					DispString(firstline() + 2, 0, get_s_textformat_info());
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 3. Zeile: ", get_s_textformat_info());

					/// Vierte Zeile zweite Seite
					DispString(firstline() + 3, 0, get_s_meldergruppen_offset());
					printDbgLevel(DebugAnzeigeInfo, "§ Display-Ausgabe 4. Zeile: ", get_s_meldergruppen_offset());

					which_iteration++;
					//CommTxString(COM1, "\tIteration2:Su=aus, text:");CommTxShort(COM1, 4000);//
					return 4000;//in 4sec next iteration3 (solange Text anzeigen, Summer aus, LEDs nioch an)
		case 7:

					which_iteration = 0;
					RestoreLeds(true);//interne SM4-LEDs
					LedStateRuecksichern();//FT-LEDs
					GetSetResetIFStatus(SET_STATUS, NO_ERR);//nix setzen, nur Rel nach IfStatus setzen SH260204

					if(optUGISBusActive==false){//kein UGISBus
						SetLed(LED_DIAG_UGIS1, tLED_OFF);
						SetLed(LED_DIAG_UGIS2, tLED_OFF);
					}
					//CommTxString(COM1, "\tIteration3: LED ruecksichern:");CommTxShort(COM1, 0);//
					return 0;
	}
  return 0;
}


//Leitungsstoerung BMZ:
void LeitungsstoerungOn(void) {//ich habe LeitungsstoerungBMZ
	if (!(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ)) {
		printDbgLevel(DebugError, "ERR032 LeitungsstörungOn ", "On");//ok
		//CommTxString(COM1, "\nLeitungsstoerung ON");//
		GetSetResetIFStatus(SET_STATUS, ERR_BMZ);
		SysEvent2Flash("ERR032 Leitungsstörung BMZ");
		SetResetMeldungLeitungsstoerung(deviceConfig->cUGISAdr,uSET);//Meldung erstellen
	}
	LeitungsstoerungDevOn(deviceConfig->cUGISAdr);
}

void LeitungsstoerungOff(void) {
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_BMZ) {
		printDbgLevel(DebugError, "INF019 Leitungsstörung ", "Off");
		//CommTxString(COM1, "\nLeitungsstoerung OFF");//
		GetSetResetIFStatus(RESET_STATUS, ERR_BMZ);
		SysEvent2Flash("INF019 K. Leitungsstör. BMZ");
		SetResetMeldungLeitungsstoerung(deviceConfig->cUGISAdr, uRESET);//Meldung loeschen
	}
	LeitungsstoerungDevOff(deviceConfig->cUGISAdr);
}

void LeitungsstoerungDevOn(uint8_t dev) {//diese Adr. hat Leitungsstoerung-BMZ
	BmzIfStatusOld = BmzIfStatus;
	Bit2Long(&BmzIfStatus, dev, ON);//setze Bit fuer Leitungsstoerung BMZ: jede Adresse hat ein Bit-> koennen auch mehrere
	if (BmzIfStatus != BmzIfStatusOld)	printDbgLevelHex(DebugError, "§ DBG1111 set LeitungsstörungDev Gerät: ", dev);//
}

void LeitungsstoerungDevOff(uint8_t dev) {
	BmzIfStatusOld = BmzIfStatus;
	Bit2Long(&BmzIfStatus, dev, OFF);
	if (BmzIfStatus != BmzIfStatusOld){
		printDbgLevelHex(DebugError, "§ DBG1111 LeitungsstörungDev klar Gerät: ", dev);
	}
}

void SetResetMeldungLeitungsstoerung(uint8_t dev, bool SetReset)//SH260306 Meldung erstellen dass auch an mobileF versand
{
	//Meldung sollte nur das Geraet erzeugen welches BMZ-Stoerung hat(und im UGIS verteilen)
	// - andere nur in untersten zeile anzeigen
	struct MELDUNG SM4Meld;
	memset(&SM4Meld,0,sizeof(SM4Meld));
	strcpy(SM4Meld.szMelder, "000");
	strcpy(SM4Meld.szGruppe,get_s_gruppe_stoerung_com(dev));
	strcpy(SM4Meld.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));//"    STÖRUNG   "
	strcpy(SM4Meld.szText2,(char *)get_s_leitungsstoerung_bmz(dev));
	fb20(SM4Meld.szText2);
	fb20(SM4Meld.szText3);

	if (SetReset)
	{
		SM4Meld.cModus = SET_FATSTOERUNG;//SH260227
		MsgAdd(SM4Meld, sSrcDevice);
	}
	else
	{
		SM4Meld.cModus=RESET_FATSTOERUNG;
		MsgDelete(SM4Meld, sSrcDevice);
	}
}


/**
 * \brief Prueft, ob level einem der gesetzten Flags entspricht.
 *
 * \param level Welche Ebene soll geprueft werden?
 * \param flags Welche Ebenen sollen ein positives Ergebnis bringen?
 *
 * \return true, wenn level in flags enthalten ist, sonst false.
 */
bool is_in_level(level_t level, enum lvl flags) {
	if ((flags & al) && level == lvl_alarm)
		return true;
	if ((flags & st) && level == lvl_stoerung)
		return true;
	if ((flags & ab) && level == lvl_abschaltung)
		return true;
	if ((flags & bf) && level == lvl_brandfallsteuerung)
		return true;
	if ((flags & ru) && level == lvl_ruhe)
		return true;
	if ((flags & la) && level == lvl_letzter_alarm)
		return true;
	if ((flags & no) && level == lvl_none)
		return true;
	if ((flags & un) && level == lvl_unknown)
		return true;
	if ((flags & au) && level == lvl_auto)
		return true;
	if ((flags & va) && level == lvl_voralarm)
		return true;
	if ((flags & re) && level == lvl_revision)
		return true;
	if ((flags & lt) && level == lvl_lampentest)
		return true;
	if ((flags & hi) && level == lvl_history)
		return true;
	if ((flags & co) && level == lvl_contrast)
		return true;
	if ((flags & di) && level == lvl_dispfatinformation)
		return true;
	if ((flags & ge) && level == lvl_generic)
		return true;
	return false;
}


