/*
 * frontend.h
 *
 *  Created on: 03.05.2022
 *      Author: samuel.henker
 *
 *  SH250912 isEineTasteLangerDruck() hinzu
 */

#ifndef MODUL_FRONTEND_H_
#define MODUL_FRONTEND_H_

#include "init.h"

//shared
#include "moduldata.h"
#include "utils.h"

#include "timeUTC.h"


/**
 * \brief Kommandos zu / von den Geraeten
 *
 * \details
 * Alle bis FT_CMD_MAX befuellt. Wenn nicht in Benutztung FT_CMD_notusedx.
 * So kann auch auf diese Indizes zugegriffen werden ohne undefiniertes Verhalten.
 */
enum FT_CMDs {
  FT_CMD_notused0   = 0x00,			/*!< kein Kommando */                                                                     /*!< FT_CMD_notused0 */
	FT_CMD_Poll       = 0x01,			/*!< Poll (SM4 -> FT) */                                                                   /*!< FT_CMD_Poll */
	FT_CMD_PollAnswer = 0x02, 		/*!< Pollantwort (SM4 <- FT) */                                                            /*!< FT_CMD_PollAnswer */
	FT_CMD_SetLED     = 0x03,			/*!< FT-LED setzen (SM4 -> FT) */                                                          /*!< FT_CMD_SetLED */
	FT_CMD_GetKey     = 0x04,			/*!< Neue Taste (SM4 <- FT) */                                                             /*!< FT_CMD_GetKey */
	FT_CMD_Update     = 0x05,	    /*!< Bitte alle LEDs/DIPs senden (SM4 -> FT) */                                          /*!< FT_CMD_Update */
	FT_CMD_ACK        = 0x06,	 		/*!< ACK */                                                                               /*!< FT_CMD_ACK */
	FT_CMD_Config     = 0x07,			/*!< Nicht in Benutzung (in FT nicht implementiert) */                                     /*!< FT_CMD_Config */
	FT_CMD_StrSend    = 0x08,			/*!< Nicht in Benutzung (in FT nicht implementiert) */                                     /*!< FT_CMD_StrSend */
	FT_CMD_StrReceive = 0x09,			/*!< Nicht in Benutzung (in FT nicht implementiert) */                                     /*!< FT_CMD_StrReceive */
	FT_CMD_Version    = 0x0A,	    /*!< Version abfragen (SM4 -> FT) oder senden (SM4 <- FT) */                             /*!< FT_CMD_Version */
	FT_CMD_SetAll     = 0x0B,			/*!< Alle LEDs setzen (SM4 -> FT) */                                                       /*!< FT_CMD_SetAll */
	FT_CMD_GetAll     = 0x0C,			/*!< Alle LEDs und DIPs empfangen (Antwort auf \see FT_CMD_Update) (SM4 <- FT) */          /*!< FT_CMD_GetAll */
	FT_CMD_notused1 	= 0x0D,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused1 */
	FT_CMD_notused2 	= 0x0E,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused2 */
	FT_CMD_notused3 	= 0x0F,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused3 */
	FT_CMD_notused4 	= 0x10,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused4 */
	FT_CMD_FTRestart  = 0x11,			/*!< FT ist neu gestartet (SM4 <- FT). Nur implementiert bei FT-Version >= 3. */           /*!< FT_CMD_FTRestart */
	FT_CMD_notused5 	= 0x12,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused5 */
	FT_CMD_notused6 	= 0x13,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused6 */
	FT_CMD_notused7 	= 0x14,			/*!< kein Kommando */                                                                       /*!< FT_CMD_notused7 */
	FT_CMD_NAK      	= 0x15,	    /*!< NAK */                                                                               /*!< FT_CMD_NAK */

	FT_CMD_MAX      	= 0x15,			/*!< maximale Anzahl Kommandos */                                                           /*!< FT_CMD_MAX */
	FT_CMD_DUMMY			= 0xFF,			/*!< Kommandos der zu sendenden ACKs/NAKs werden hierauf gesetzt, wenn sie nicht aktiv sind *//*!< FT_CMD_DUMMY */
};
extern const char * const s_FT_CMDs[];

/*! Geräteübergreifende LEDs */
enum GENERAL_LEDs {
#if		!defined(deviceSIT_FT) && !defined(deviceSIT_WA)//SH230203 WA
	LED_HGB       = 0x0B,			/*!< Hintergrundbeleuchting */
	LED_DispReset = 0x0A,			/*!< Display-Reset */
#else // SIT-Zuordnung
	LED_HGB       = 0x0E,			/*!< Hintergrundbeleuchtung */
	LED_DispReset = 0x0D,			/*!< Display-Reset */
#endif

#if defined(deviceFAT_FT) || defined(deviceFBT_FT) || defined(deviceBWBT_FT)
	#define DIP_START KEY_FAT_DIP1
#elif defined(deviceSIT_FT) || defined(deviceSIT_WA)
	#define DIP_START KEY_SIT_DIP1
#else
	#define DIP_START 0xFF
#endif
};

/*! Definition der FAT-LEDs nach FT-Protokoll (so kommen sie, bzw. werden gesendet). */
enum FAT_LEDs {
	LED_FAT_notused0   	= 0x00,					/*!< keine LED */
	LED_FAT_KeyUp      	= 0x01,					/*!< Taste hoch */
	LED_FAT_KeyDown    	= 0x02,					/*!< Taste runter */
	LED_FAT_KeyLevel   	= 0x03,					/*!< Taste Ebene */
	LED_FAT_KeyAkustik 	= 0x04,					/*!< Taste Summer ab */
	LED_FAT_Betrieb    	= 0x05,					/*!< Betrieb */
	LED_FAT_Alarm      	= 0x06,					/*!< Alarm */
	LED_FAT_Stoer      	= 0x07,					/*!< Störung */
	LED_FAT_Ab         	= 0x08,					/*!< Abschaltung */
	LED_FAT_notused1   	= 0x09,					/*!< keine LED */
	//LED_FAT_DispReset		= 0x0A,					/*!< Display Reset */
	//LED_FAT_HGB					= 0x0B,	    		/*!< HGB */
	LED_FAT_Zusatz1    	= 0x0C,					/*!< 1. Zusatz-LED */
	LED_FAT_Zusatz2    	= 0x0D,					/*!< 2. Zusatz-LED */
	LED_FAT_Zusatz3    	= 0x0E,					/*!< 3. Zusatz-LED */
	LED_FAT_Zusatz4    	= 0x0F,					/*!< 4. Zusatz-LED */

	LED_FAT_MAX        	= 0x0F,					/*!< maximale LED-Nummer im FAT */
	LED_FAT_Anz        	= 17						/*!< TODO: Warum 17 und nicht 16? */
};
extern const char * const s_FAT_LEDs[];

/*! Definition der FBF-LEDs nach FT-Protokoll (so kommen sie, bzw. werden gesendet). */
enum FBF_LEDs {
	LED_FBF_notused0   = 0x00,
	LED_FBF_KeyAkustik = 0x01,	// LED FAT Taste Key Up
	LED_FBF_KeyUEab    = 0x02,	// LED FAT Taste Key Down
	LED_FBF_KeyBFSab   = 0x03,	// LED FAT Taste Key Ebene
	LED_FBF_Betrieb    = 0x04,	// LED FAT Taste Summer AB
	LED_FBF_LAausg     = 0x05,	// LED Betrieb
	LED_FBF_AkustikAb  = 0x06,	// LED Alarm
	LED_FBF_UEAb       = 0x07,	// LED SToerung
	LED_FBF_UEausg     = 0x08,	// LED Abschaltungen
	LED_FBF_BFSab      = 0x09,	// LED ???
	LED_FBF_BMZrueck   = 0x0A,	// LED Display Reset

	LED_FBF_MAX        = 0x0A,
	LED_FBF_Anz        = 17	    // Anzahl der LED's im Geraet(0x01...0x0F+HGB+Reset)
};
extern const char * const s_FBF_LEDs[];

/*! Definition der FBF-C-LEDs nach FT-Protokoll (so kommen sie, bzw. werden gesendet). */
enum FBFC_LEDs {
	LED_FBFC_notused0 = 0x00,
	LED_FBFC_Alarmier = 0x01,	// LED Alarmierung aktiv/inaktiv
	LED_FBFC_notused1 = 0x02,	// LED gibts nicht
	LED_FBFC_BFaktiv  = 0x03,	// LED Brandfallsteuerung aktiv
	LED_FBFC_Betrieb  = 0x04,	// LED Betrieb
	LED_FBFC_LAausg   = 0x05,	// LED Loeschanlage ausgeloest
	LED_FBFC_Alarm    = 0x06,	// LED Alarm
	LED_FBFC_Stoer    = 0x07,	// LED Stoerung
	LED_FBFC_Ab       = 0x08,	// LED Abschaltungen
	LED_FBFC_notused2 = 0x09,	// LED gibts nicht
	// LED_DispReset: 0x0A,	// LED Display Reset
	// LED_FBFC_HGB: 0x0B,	// LED HGB

	LED_FBFC_MAX      = 0x0B,
	LED_FBFC_Anz      = 9	// Anzahl der LEDs SH230731
};
extern const char * const s_FBFC_LEDs[];

/*! Definition der SIT-LEDs nach FT-Protokoll (so kommen sie, bzw. werden gesendet). */
enum SIT_LEDs {
	LED_SIT_notused0		= 0x00,
	LED_SIT_KeyUp      	= 0x01,	// LED SIT Taste Key Up
	LED_SIT_KeyDown    	= 0x02,	// LED SIT Taste Key Down
	LED_SIT_KeyLevel   	= 0x03,	// LED SIT Taste Key Ebene
	LED_SIT_KeyAkustik 	= 0x04,	// LED SIT Taste Summer AB
	LED_SIT_Betrieb    	= 0x05,	// LED Betrieb
	LED_SIT_Alarm      	= 0x06,	// LED Alarm
	LED_SIT_Stoer      	= 0x07,	// LED SToerung
	LED_SIT_Ab         	= 0x08,	// LED Abschaltungen
	LED_SIT_Voralarm   	= 0x09,	// LED Voralarm
	LED_SIT_RevAlarm   	= 0x0A,	// LED RevAlarm
	LED_SIT_Revision   	= 0x0B,	// LED Revision
	LED_SIT_Gateway    	= 0x0C,	// LED Gateway
	// LED_DispReset: 0x0D
	// LED_HGB: 0x0E

	LED_SIT_MAX        = 0x0E,
	LED_SIT_Anz        = 17	    // Anzahl der LED's im Geraet(0x01...0x0F+HGB+Reset)
};
extern const char * const s_SIT_LEDs[];

enum FBA_LEDs {
	LED_FBA_notused0 					= 0x00,
	LED_FBA_Brandalarm 				= 0x01,
	LED_FBA_Stoerung					= 0x02,
	LED_FBA_Fernalarm					= 0x03,
	LED_FBA_Betrieb						= 0x04,
	LED_Relais_FBA_Akustik 		= 0x05,
	LED_Relais_FBA_BMZ_Rueck 	= 0x06,

	LED_FBA_MAX					= 0x06,
	LED_FBA_Anz					= 7,
};
extern const char *const s_FBA_LEDs[];

/*! Definition der FAT-Tasten nach FT-Protokoll (so kommen sie). */
enum FAT_KEYs {
	KEY_FAT_Up      = 0x01,	// FAT Taste Key Up
	KEY_FAT_Down    = 0x02,	// FAT Taste Key Down
	KEY_FAT_Level   = 0x03,	// FAT Taste Key Ebene
	KEY_FAT_Akustik = 0x04,	// FAT Taste Akustik AB
	KEY_FAT_DIP1    = 0x05, // FAT DIP1
	KEY_FAT_DIP2    = 0x06, // FAT DIP2
	KEY_FAT_DIP3    = 0x07, // FAT DIP3
	KEY_FAT_DIP4    = 0x08, // FAT DIP4

	KEY_FAT_MAX     = 0x08,
};
extern const char * const s_FAT_KEYs[];

/*! Definition der FBF-Tasten nach FT-Protokoll (so kommen sie). */
enum FBF_KEYs {
	KEY_FBF_Akustik   = 0x01,	// FBF Taste Akustik ab
	KEY_FBF_UEab      = 0x02,	// FBF Taste UE ab
	KEY_FBF_BFSab     = 0x03,	// FBF Taste Brandfallsteuerung ab
	KEY_FBF_BMZRueck  = 0x04,  // FBF Taste BMZ rueckstellen
	KEY_FBF_UEPruefen = 0x05,  // FBF Taste UE pruefen

	KEY_FBF_MAX       = 0x05,
};
extern const char * const s_FBF_KEYs[];

/*! Definition der FBF-C-Tasten nach FT-Protokoll (so kommen sie). */
enum FBFC_KEYs {
	KEY_FBFC_Alarmier   = 0x01,	// FBF-C Taste LED Alarmierung an/aus
	KEY_FBFC_AkustikAb  = 0x02,	// FBF-C Taste Akustik ab
	KEY_FBFC_Lampentest = 0x03,	// FBF-C Taste Lampentest, AL Zaehler
	KEY_FBFC_BMZRueckst = 0x04,	// FBF-C Taste BMZ rueckstellen
	KEY_FBFC_AlScroll   = 0x05,	// FBF-C Taste Alarm scroll
	KEY_FBFC_AbScroll   = 0x06,	// FBF-C Taste Abschaltung scroll
	KEY_FBFC_StScroll   = 0x07,	// FBF-C Taste Stoerung scroll
	KEY_FBFC_BfScroll   = 0x08,	// FBF-C Taste aktive Brandfallscroll

	KEY_FBFC_MAX        = 0x08,
};
extern const char * const s_FBFC_KEYs[];

/*! Definition der SIT-Tasten nach FT-Protokoll (so kommen sie). */
enum SIT_KEYs {
	KEY_SIT_Up      = 0x01,	// SIT Taster Key Up
	KEY_SIT_Down    = 0x02,	// SIT Taster Key Down
	KEY_SIT_Level   = 0x03,	// SIT Taster Key Ebene
	KEY_SIT_Akustik = 0x04,	// SIT Taster Key Akustik
	KEY_SIT_DIP1    = 0x05, // SIT DIP1
	KEY_SIT_DIP2    = 0x06, // SIT DIP2
	KEY_SIT_DIP3    = 0x07, // SIT DIP3
	KEY_SIT_DIP4    = 0x08, // SIT DIP4

	KEY_SIT_MAX     = 0x08,
};
extern const char * const s_SIT_KEYs[];

enum FBA_KEYs {
	KEY_FBA_Akustik			= 0x01,
	KEY_FBA_BMZRueckst 	= 0x02,
	KEY_FBA_MAX					= 0x02,
	KEY_FBA_notused0		= 0x03,
	KEY_FBA_notused1		= 0x04,
	INPUT_FBA_Brandalarm= 0x05,
	INPUT_FBA_Stoerung	= 0x06,
	INPUT_FBA_Fernalarm	= 0x07,
};
extern const char * const s_FBA_KEYs[];

extern const char * const * const s_FT_LEDs[];
extern const char * const * const s_FT_KEYs[];

extern bool do_stop_second_counter;
//DM261204 obsolete		extern zus_t StateAlerting;//SH251028 Satatus Alarmierungen(tLED_ON=Sirenen sind aktiv)
extern tmUnix_t wartungsmodus_timeout;
//extern zus_t isTasterBFSAbPressed, isTasterAkustikAbPressed, isTasterUEEAbPressed;




/*! Werte, die die FT-Tastenzustände haben können */
enum ft_tasten_states {
	UNUSED_VALUE 			= -3,		/*!< Nicht in Verwendung (keine Taste) */
	UNACKED_PRESSED 	= -2,		/*!< Wurde kurz gedrückt, wieder losgelassen und soll jetzt verarbeitet werden */
	NOT_PRESSED 			= -1,		/*!< Nicht gedrückt */
	PRESSED 					= 0,		/*!< Gedrückt */
	LONG_SHORT_BORDER = 2,		/*!< Ab so vielen Sekunden gilt es als langer Tastendruck */
};

/*! Flags für an das FT zu sendende Nachrichten */
enum ft_send_flags {
	SEND_NONE 	= 0x00,		/*!< Nichts zu senden */
	REPEAT_TIME	= 0x01,		/*!< LED kann jetzt nochmal gesendet werden, falls kein ACK dafür empfangen wurde */
	LEDSEND_TIME= 0x02,		/*!< Jetzt kann eine neue LED gesendet werden */
	POLL_TIME 	= 0x04,		/*!< Jetzt kann ein neuer Poll gesendet werden */
	ACK_TIME 		= 0x08,		/*!< Jetzt kann ein ACK gesendet werden */
	UPDATE_TIME	= 0x10,		/*!< Eine Updateanforderung soll gesendet werden (statt dem nächsten Poll) */
};

/*! \brief Sollen ACKs/NAKs gesendet werden und wohin? */
typedef struct
{
	Tdevice Target;					/*!< Ziel des Kommandos (\see devNo, wenn nicht aktiv) */
	enum FT_CMDs cmd;				/*!< Zu sendendes \see FT_CMD_ACK bzw. \see FT_CMD_NAK. \see FT_CMD_DUMMY, wenn nicht aktiv */
} SendAckNak_t;

/**
 * \brief Stati der Frontends zusammengefasst.
 *
 * \details
 * Hier liegen viele der Variablen und Stati fuer
 * die Frontends.
 *
 */
extern struct ft_states {
	uint16_t ContrastValue;											/*!< Wert der Kontrasteinstellung */

	uint8_t SendFTFlag;													/*!< Sende-Flags für FT (\see ft_send_flags) */

	uint8_t fat_version;												/*!< Version FAT, SIT, FBF-C */
	uint8_t fbf_version;												/*!< Version FBF */

	uint8_t TimerCntFrontEnd;										/*!< Zählt alle 10 ms hoch fuer Bestimmung Poll etc. senden */
	uint8_t NoReceiveFromFT_Count;							/*!< Zählt alle 10ms hoch, wenn auf Antwort gewartet wird. Wenn nicht gewartet wird: \see NOT_WAITING_FOR_REPLY */
	uint8_t ReceiveFromFT_idx;									/*!< Index in vom FT empfangene Nachricht. Wird nur in \see ClearFT_Data() und \see ReadFT_Datat() geändert */
	char ReceiveFromFT_Data[128];								/*!< Vom FT empfangene Daten */

	int tasten[7][9];						      /*!< Tastenstati des/der FT(s). Index des Geräts wird durch \see Tdevice bestimmt */
	bool check_langer_tastendruck[7];		/*!< Soll langer Tastendruck für Gerät geprüft werden? Index des Geräts wird durch \see Tdevice bestimmt */

	/**
	 * \brief Speichert fuer jede LED jedes Geraets den Zustand ist, soll und zum Ruecksichern einen Zwischengespeicherten Zustand
	 *
	 * \details
	 * Bei Lampentest etc. Abweichung zwischen stored und ist, deshalb extra stored member. Hieraus werden auch die LEDs beim regelmaessigen
	 * Updaten oder LedRuecksichern genommen.
	 */
	struct led {
		zus_t ist;												/*!< Ist-Zustand der LED, von dem das SM4 ausgeht */
		zus_t soll;												/*!< Soll-Zustand der LED. Bei Abweichung zu ist wird dieser Zustand gesendet */
		zus_t stored;											/*!< Gespeicherter Zustand der LED. Wird neu gesetzt, wenn FT_Set_LED und kein Lampentest und kein DispFatInformation */
	} leds[8][LED_FAT_MAX + 1];

	uint64_t devices_seconds_up[7];			/*!< Wie lange sind die Geräte schon wach? Index des Geräts wird durch \see Tdevice bestimmt */

	const int LED_STATE_RESET_TIMEOUT;					/*!< \see ft.led_state_reset_ctr */
	uint64_t led_state_reset_ctr;								/*!< Wenn FT-Verision < 4, dann alle x Minuten LEDs neu setzen und InitDisp (weil Frontend keine Neustart-Nachricht sendet). TODO: Sollte auch mit Version 3 gehen, aber vorher testen. */
	uint32_t led_out_of_sync_ctr;								/*!< Wie oft haben abgefragte LED-Zustände nicht mit den erwarteten übereingestimmt? */

	struct device_count {
		uint8_t FBFC;
		uint8_t SIT;
		uint8_t FAT;
		uint8_t FBF;
		uint8_t FBA;
	} poll_without_reply_ctr;						/*!< Zählen, wie oft ein Gerät nicht auf einen Poll antwortet (um ggf. die entsprechende Störung zu setzen)  */

	/**
	 * \brief LED oder LEDs, die gerade gesendet wurden oder gesendet werden sollen und auf Bestaetigung warten.
	 *
	 * \details
	 * Wenn keine LED zu senden ist, bzw. das SM4 auf das ACK einer LED / aller LEDs wartet,
	 * ist target \see devNo und sowohl p_led als auch p_all_leds NULL.
	 */
	struct current_led {
		Tdevice target;														/*!< Das Zielgeraet */
		uint8_t repcount;													/*!< Wie oft wurde(n) die LED(s) schon gesendet ohne ein ACK zu empfangen? */
		struct led *p_led;												/*!< Pointer zu der LED, die gesendet wurde oder gesendet werden soll oder NULL, falls alle LEDs gesendet wurden oder gesendet werden sollen. */
		uint8_t *p_all_leds;											/*!< Pointer zu einem 16-Byte-Array mit 16 LED-Zustaenden, die gesendet wurden oder gesendet werden sollen, oder NULL, falls eine LED gesendet wurde oder gesendet werden soll. */
		zus_t sent_state;										/*!< Der zuletzt fuer p_led tatsaechlich gesendete Zustand. */
	} current_led;

	uint8_t all_leds_buf[16];										/*!< Alle LEDs zum Zwischenspeichern, wenn alle gesendet werden sollen (LED 1 an Index 0, sodass direkt ins Telegramm kopiert werden kann) */

	SendAckNak_t AckNak[3];											/*!< 3 Platzhalter für zu sendende ACKs/NAKs. TODO: Reicht da nicht eins, bzw. zwei (FAT + FBF)? Frontend schickt keine Nachricht bis es ACK erhalten hat. */

	const int SYNCHRONIZE_LEDS_EACH_X_SECONDS;	/*! Wie oft FT nach LED-Stati fragen? */
	const int MAXREPCOUNT;											/*!< Wie oft LEDs wiederholen vor Aufgabe? */

} ft;																					/*!< FT-Stati in einem Struct */

extern uint8_t m_Timer_ResetWartungsmodus;

extern uint8_t m_TimerBF_LedAkustikAb; //SH231212 Timer Taste AkustikAb bei BWA nach 2sec wieder loesen
extern void onTimerBF_LedAkustikAb(void);//Taste AkustikAb bei BWA nach 2sec wieder loesen

/*! Gibt die Anzahl der Millisekunden bis zum naechsten Aufruf zurueck. Bei 0 wird StoppSummerLEDsLampentest() aufgerufen. */
int Lampentest(void);
/*! Stoppt den Summer und den Lampentest (sofort oder bald, je nach is_immediately). */
void StoppSummerLEDsLampentest(bool is_immediately);

extern void LedStateRuecksichern(void);//LEDzustaende vor Lampentest wieder herstellen
extern void SetLedAllOff(void);//SH251203
/*! Debug-Ausgaben zum Start */
void printFrontendInfo(void);

/*! Checksumme fuer FT-Telegramme */
int Get_ArrBCC(uint8_t Arr[], uint16_t Len, bool is_rx); // Block Check Summe berechnen

/*! Zyklisch in main aufgerufen fuer Abarbeitung FT */
void ProcessFT(void);
/*! Initialisierung der FTs */
void InitFT_Device(void);
/*! LED als zum Senden markieren */
#ifdef VERBOSE_DEBUG_FT_SET_LED
void FT_Set_LED_Dbg(Tdevice Target, uint8_t LedId, zus_t LedState, const char *file, const char *func, int line);
#define FT_Set_LED(Target, LedId, LedState) FT_Set_LED_Dbg(Target, LedId, LedState, __FILE__, __func__, __LINE__)
#else
void FT_Set_LED(Tdevice Target, uint8_t LedId, zus_t LedState);//allgem. Fkt zum schalten einer LED
void FT_Set_LED_temp(Tdevice Target, uint8_t LedId, zus_t LedState); //SH260922 schalten einer LED bei Lampentest oder MakeLightshow() weil nicht in .stored uebernehmen = nur jetzt kurz!
#endif

/*! Startet den Lampentest fuer FTs ausser FBF-C. Wird erst manuell aufgerufen. Dann in Funktion Timer gesetzt fuer weitere Bearbeitung */
void OnTimerLampentest_Allg_FT(void);
void StopAllgLampentest();						// MS230103: Damit Summer und LEDs so lange an sind, wie die Taste gedrueckt wird
/*! Startet den Lampentest fuers FBF-C. Wird erst manuell aufgerufen. Dann in Funktion Timer gesetzt fuer weitere Bearbeitung */
void OnTimerLampentest_FBF_C(void);

extern void StartWartungsmodus(void);
extern void OnTimerResetWartungsmodus(void);
void StoppWartungsmodus(void);//SH250917 getrennt von OnTimer wegen LED schalten/im UGIS verteilen

/*! Pruefen ob es sich um eine Taste handelt (im Gegensatz zu einem DIP z.B.) */
extern bool is_taste(Tdevice device, uint8_t taste);

/*! Pruefen ob zwei Tasten lange gedrueckt sind */
bool isZweiTastenLangerDruck(uint8_t seconds, uint32_t allowed_diff_milliseconds, Tdevice device, uint8_t key1, uint8_t key2);
bool isEineTasteLangerDruck(void);//SIT/WA/FAT: nur eine Taste lange gedrueckt

/*Preuft ob eine LED auf einem Geraet benutzt wird*/
extern bool is_led_used(Tdevice device, uint8_t led);

#endif /* MODUL_FRONTEND_H_ */
