/****************************************************************************************
*                                                                     									*
*  FILE        :BMZ_NF3000.c                                          									*
*  DATE        :26.09.2024                                            									*
*  DESCRIPTION :Auswertung Notifier 3000 / 400                        									*
*  Protocol    : 0010A or 0011A																													*
*  CPU TYPE    :Renesas RX63N                                         									*
*  Created			:S.H.                                                  									*
*  Rev.        :1.0  (beruht auf Vers."l" im SM3 vom 25.9.24)   			 									*
*  Copyright 2024 SCHRANER GmbH                                       									*
*																																		 										*
* SH241005 hinzu: CS rechnen separat, Datum Uhrzeit auswerten und in Msg/aktuelle Uhr, 	*
*           Umlauter ersetzen, Gruppentext/Meldertext, verzoegert antworten							*
* MS?????? Inspire gemacht aber ÜEprüfen fehlt noch...               										*
*	SH260421 Debugausgaben formatiert (BmzInformation)                  									*
*	SH261029 immer "Neuer Standard" = Text nur inZeile2-3																	*
*                                                                     									*
* NOCH KEIN FBF WEIL KEIN SM4                                        										*
*                                                                     									*
*****************************************************************************************/

/**
 * TODO
 * - Batteriestoerung zuruecksetzen. Was kommt da? Wird das verarbeitet? (Batteriestoerung hinzu ist event code 291)
 * - LED BMZ Rueckstellen geht nicht an bei Alarm -> explizit setzen?
 * - > im Text moeglich?
 * - Inspire-Umlaute: immer als 2 Byte kodiert. NF-Umlaute: Immer als 1 Byte kodiert. Betrifft auch die gleiche Protokollversion (11A)!
 * -> Was tun? Optionen:
 * 			- Wenn 1-Byte-Umlaut kommt, immer als Umlaut interpretieren. Dann fallen aber Z mit umgedrehten Dach, Trademark, s mit umgedrehten Dach,
 * 				Gaensefuesschen unten, Gaensefuesschen oben, á bei Texten raus. Diese werden dann im Umlaute umgewandelt.
 *			- Immer nach #define gehen (NF: 1 Byte, Inspire: 2 Byte). Ist aber auch doof.
 * AuswertStatusWord() fehlt: B>FSab
 *
 * Netzstoerung kommt(~3sec) geht nur bei BMZr(bleibt auch an BMZ stehen)
 * Akkustoerung wird nicht erkannt von BMZ = nicht an SM4
 */

//alle Datagrammanfänge aus II
/* TODO:
 * Tasten senden nur ab Protokoll 13
 * als erstes Timesync dass Protokollversion abfragen?!
 * check tasten wiederholen
 * check Statusbits(simulation mal ohne cs-check)
 * ACK with wait sec: BMZ soll noch zeit warten mit next >IE... noetig? siehe3.1.7.
 *
 * Brandfallsteuerung, UEE und Loeschanlage geht noch nicht. Wenn Module fuer LA und UEE da sind, dann
 * nochmal alle EventCodes durchprobieren. Die, die sich gut anhoeren, gehen zum Beispiel bei Brandfallsteuerung nicht.
 */

//!! bei senden in BMZ: BMZ sendet echo! -> jedes Zeichen Echo abwarten bevor next Zeichen senden!!
//Timeout pSendString
/*
 * Datagr max. 128Byte lt Protokollbeschr.
 * darf kein " im Text sein sonst Abbruch
 * Gruppentext muss vergeben sonst Störung BMZ
 * derzeit nur FAT/SIT/WA ohne FBF weil FBF-Befehle ueber I/O
 * Akkustörung nach: nicht erkannt
 * Netzstörung nach: 3sec -> rueckstellen mit BMZ rückstellen
 * Leitungsstörung nach: 10min -> rueckstellen wenn BMZr
 * als HB zaehlt: StatusRequest, InformationRequest, Event(Tasten), ACK -> Timeout BMZ: 1min
 * HB seden alle 10sec (wenn Verbindungsproblem alle 3sec HB versuchen)
 */ 

/*NF400 anders:
 * senden ">IACK\r" / ">IQS\r" ohne 0x0A=\n
 * kein senden NAK ">IN" implementiert
 * FormatMeldung()  etwas anders: weniger EventCodes und ">IE..." =SET_MELDUNG | ">Ie..." = RESET_MELDUNG
 */

/*Anfragen senden:
 * ">IACK" mit ohne delay
 * ">IN" = NAK
 * ">IQS" Status request = HB -> Antwort ">IS..."
 * ">IQR..." specific Status request an bestimmte Netzwerkzentrale/Adresse (Nur Protokoll 13) -> "ISR..."
 * ">IQI..." Status request with time -> Antwort ">IS..." (BMZ stellt uhr??? Unterschied zu IQS/IQR??)
 * ">IQD..." Device status request -> Antwort ">ISD..."
 * ">IQE..." oder ">IQF..." Extended device status request -> Antwort: Extended device status message ">ISE..."
 * ">IQZ0" oder ">IQZ1" Zone status request -> Antwort: "ISZ0" oder ">ISZ1"
 * ">IQC" Concise device status request -> Antwort: ">ISC..."
 * ">IQL" Access level enquiry -> Antwrt: ">ISL..."
 *
 */

//#include "BMZ_NF3000.h"
#include "init.h"
#if defined(BMZ_Inspire) || defined(BMZ_NF30xx	) || defined(BMZ_NF40xx	)

#include <string.h>
#include <stdio.h>
#include <stdlib.h>//atoi()

#include "timer.h"
#include "seriell.h"
#include "utils.h"
#include "anzeige.h"
#include "frontend.h"
#include "moduldata.h"
#include "flashprog.h"
#include "BMZ_Interface.h"		// MS220421
#include "meldungen.h"
#include "timeUTC.h"
#include "rtc.h"
#include "UGISbus.h"
#include "strings.h"
#include "checksum.h"

typedef enum {
	SEND_NOTHING				= 0x00,
	SEND_NAK 						= 0x01,
	SEND_ACK 						= 0x02,
	SEND_CMD 						= 0x04,
	SEND_HB 						=	0x08,
	SEND_INFOREQUEST 		= 0x10,
	SEND_POWER_RESTART 	= 0x20,
} send_flag_t;


#define MAXREPEAT 5 			//maximale Sendeversuche Taste
//-----------------------------------------------------------------------
MELDUNG_T NotifierMsg;
com_t COM_BMZ;
timer_t m_Timer_BMZ, m_Timer_Send;
uint16_t SecTimeTick;  		// Wird durch Timer jede sec hochgezaehlt: mit ueberalauf
uint16_t HB_TimeTick;	  	// Timer fuer die Alive Meldung
uint16_t TimeOutTick;			// Timer fuer Leitungsstoerung alle sec: ++; Datagramm: =0
char DATA[150];						//Emmpfangsarray max. 128Byte lt Protokollbeschr.
uint16_t nCount;					//Zaehler in DATA[]
send_flag_t ToSendFlag = SEND_NOTHING;			//wenn wieder frei zu senden...
uint8_t NakCount = 0;				//Entscheidung Wdh sinnvoll
char *pSendString = NULL;		//pointer next Char SendString
bool has_received_information_message = false;

typedef enum {
	PROT_UNKNOWN,
	PROT_3A,
	PROT_10A,
	PROT_11,
	PROT_11A,
	PROT_11B,
	PROT_12,
	PROT_13,
	PROT_14,
} protocol_version_t;

const char *const s_protocol_version[] = {
		[PROT_UNKNOWN] = "Unbekannt",
		[PROT_3A] 	= "0003A",
		[PROT_10A] 	= "0010A",
		[PROT_11] 	= "0011 ",
		[PROT_11A] 	= "0011A",
		[PROT_11B] 	= "0011B",
		[PROT_12] 	= "0012 ",
		[PROT_13] 	= "0013 ",
		[PROT_14]		= "0014 ",
};

typedef enum {
	MODE_UNKNOWN 										= 0,
	PANEL_MODE_MIN									= '0',
	MODE_VDS_NO_NETWORK_ZONES_NO		= '0',
	MODE_VDS_YES_NETWORK_ZONES_NO		= '1',
	MODE_VDS_NO_NETWORK_ZONES_YES		= '2',
	MODE_VDS_YES_NETWORK_ZONES_YES	= '3',
	PANEL_MODE_MAX									= '3',
} panel_mode_t;


const char *const s_panel_mode[] = {
		[MODE_UNKNOWN] 										= "Unbekannt",
		[MODE_VDS_NO_NETWORK_ZONES_NO] 		= "kein VdS-Mode, keine Netzwerk-Zonen",
		[MODE_VDS_YES_NETWORK_ZONES_NO] 	= "VdS-Mode, keine Netzwerk-Zonen",
		[MODE_VDS_NO_NETWORK_ZONES_YES] 	= "kein VdS-Mode, Netzwerk-Zonen",
	  [MODE_VDS_YES_NETWORK_ZONES_YES] 	= "VdS-Mode, Netzwerk-Zonen",
};

typedef enum {
	LANG_UNKNOWN = 0,
	LANG_BRITISH,
	LANG_SPANISH,
	LANG_FRENCH,
	LANG_GERMAN,
	LANG_DUTCH,
	LANG_ICELANDIC,
	LANG_PORTUGESE,
	LANG_SWEDISH,
	LANG_POLISH,
	LANG_RUSSIAN,
	LANG_CZECH,
	LANG_HUNGARIAN,
	LANG_NORWEGIAN,
	LANG_DANISH,
	LANG_FINNISH,
	LANG_ITALIAN,
	LANG_SLOVENIAN,
	LANG_TURKISH,
	LANG_GREEK,
	LANG_ROMANIAN,
	LANG_BULGARIAN,
	LANG_AUSTRIAN,
	LANG_SLOVAKIAN,
	LANG_CROATIAN,
	LANG_MAX,
} notifier_language_t;

struct language_recognition {
	const char ccTLD[3];		/** neu: Nach Top Level Domain */
	const char ivr[3];			/** alt: nach Vehicle Registration Code */
};

const struct language_recognition notifier_languages[] = {
	[LANG_UNKNOWN] 		= { "??", "??"},
	[LANG_BRITISH] 		= { "uk", "GB" },
	[LANG_SPANISH] 		= { "es", "E "},
	[LANG_FRENCH] 		= { "fr", "F "},
	[LANG_GERMAN] 		= { "de", "D "},
	[LANG_DUTCH] 			= { "nl", "NL"},
	[LANG_ICELANDIC] 	= { "is", "IS"},
	[LANG_PORTUGESE] 	= { "pt", "P "},
	[LANG_SWEDISH] 		= { "se", "SV "},
	[LANG_POLISH] 		= { "pl", "PL"},
	[LANG_RUSSIAN] 		= { "ru", "RU"},
	[LANG_CZECH] 			= { "cz", "CZ"},
	[LANG_HUNGARIAN] 	= { "hu", "HU"},
	[LANG_NORWEGIAN] 	= { "no", "NO"},
	[LANG_DANISH] 		= { "dk", "DK"},
	[LANG_FINNISH] 		= { "fi", "FI"},
	[LANG_ITALIAN] 		= { "it", "I "},
	[LANG_SLOVENIAN] 	= { "si", "SI"},
	[LANG_TURKISH] 		= { "tr", "TR"},
	[LANG_GREEK] 			= { "gr", "GR"},
	[LANG_ROMANIAN] 	= { "ro", "RO"},
	[LANG_BULGARIAN] 	= { "bg", "BG"},
	[LANG_AUSTRIAN] 	= { "at", "AT"},
	[LANG_SLOVAKIAN] 	= { "sk", "SK"},
	[LANG_CROATIAN] 	= { "hr", "HR"},
};



struct Panel
{
	protocol_version_t 	ProtocolVersion;	//Protokollversion
	uint16_t 						Firmware;			//FW BMZ
	notifier_language_t Language;		//Sprache BMZ
	panel_mode_t  			Mode;		//VdS-Mode, Einzel/Netzwerk, Zone-Mode

}Panel;

typedef enum {
	NOT_YET_DECIDED,
	HALF_DUPLEX,
	FULL_DUPLEX
} communication_type_t;
communication_type_t communication_type = NOT_YET_DECIDED;

const uint8_t LOCAL_PANEL 	= 0x00;
const uint8_t NO_LOOP 			= 0x00;
const uint8_t NO_ZONE 			= 0x00;
const uint8_t NO_SUBADDRESS = 0x00;

typedef enum EventCodes {
	NO_EVENT                                    = 0,		/** Kein Ereignis */

	/// Panel 2 External System: Device events
	FIRE                                        = 1,		/** Feuer */
	DISABLED_FIRE                               = 2,		/** Feuer in Abschaltung */
	TEST_FIRE                                   = 3,		/** Feuer im Test */
	TRANSMISSION_FAULT_WITH_LOOP_DEVICE         = 4,		/** Melder-/Gruppenstoerung */
	NO_REPLY_MISSING                            = 5,	 	/** Systemstoerung? */
	TYPE_MISMATCH_ERROR                         = 6,		/** falscher Meldertyp */
	COMMAND_LOOPBACK_ERROR                      = 7,		/** Kommandoschleife */
	SENSOR_FAULT                                = 8, 		/** Sensorstoerung? */
	PRE_ALARM                                   = 10,		/** Voralarm */
	TYPE_MISMATCH_ERROR_TEST_DISABLEMENT        = 14,		/** falscher Meldertyp (in Abschaltung oder Test) (nur CLIP-Geraete) */
	COMMAND_LOOPBACK_ERROR_TEST_DISABLEMENT     = 15,		/** Kommandoschleife (in Abschaltung oder Test) */
	DATA_FAULT_TEST_DISABLEMENT                 = 16,		/** Low chamber level for sensor or open circuit for a module (Melderstoerung) */
	PRE_ALARM_TEST_DISABLEMENT                  = 18,		/** Revisions-Voralarm */
	RETURN_FROM_FIRE                            = 19,		/** Druckknopfmelder: Knopf raus, bzw. kein Rauch mehr im Melder */
	RETURN_FROM_FAULT                           = 20,		/** Stoerung wieder weg */
	RESTORED_AFTER_MISSING                      = 21,		/** Wieder gefunden */
	SIMULATED_TEST_FAILURE                      = 22,		/** Alarmtest fehlgeschlagen */

	/// Panel 2 External System: Device events und External System 2 Panel: Device commands
	DEVICE_ENABLED                              = 23,		/** Zuschaltung */
	DEVICE_DISABLED                             = 24,		/** Abschaltung */

	/// Panel 2 External System: Device events
	DUPLICATE_ADDRESS                           = 28,		/** Adresse doppelt */
	DEVICE_CREATED                              = 29,		/** Neues Geraet (z.B. Gateway) */
	MODULE_LOAD_SHORT_CIRCUIT                   = 33,		/** Modul Kurzschluss */

	/// Panel 2 External System: Device events und External System 2 Panel: Device commands
	SENSOR_MODULE_TEST_ACTIVATION               = 34,		/** UE pruefen? */
	SENSOR_MODULE_TEST_DEACTIVATION             = 35,		/** UE pruefen? */

	/// Panel 2 External System: Device events
	DUPLICATE_ADDRESS_TEST_DISABLEMENT          = 36,		/** Adresse doppelt (in Abschaltung oder Test) */
	AUX_MODULE_ACTIVATED                        = 37,		/** technischer Alarm */
	AUX_MODULE_DEACTIVATED                      = 38,		/** technischer Alarm (AUX_MODULE_ACTIVATED) wieder zurueckgesetzt */
	INCOMPATIBLE_OR_FAULTY_SENSOR_INSTALLED     = 43,		/** Inkompatibler/fehlerhafter Sensor */
	TECHNICAL_ALARM                             = 44,		/** technischer Alarm */
	MODULE_POWER_SUPPLY_FAULT                   = 45,		/** Spannungsversorung Output module */
	TRANSIENT_MISSING_DEVICE                    = 46,		/** transient missing device */
	LOOP_BOOSTER_MODULE_FAULT                   = 48,		/** booster internal fault (probably battery or power) */
	THERMAL_ALARM                               = 50,		/** Thermischer Alarm */
	VIEW_SENSOR_AT_INVALID_ADDRESS              = 55,		/** VIEW sensor at invalid address */
	EXTINGUISHING_SYSTEM_RELEASED               = 56,		/** Loeschanlage ausgeloest */
	OPAL_DEVICE_CONFIGURATION_FAULT             = 57,		/** Config fault, OPAL only */
	FIRST_FIRE_CONDITION                        = 58,		/** Erstalarm bei Zweimelderabhaengigkeit */
	LOOP_ISOLATOR_OPERATED                      = 59,		/** Melder Trenner geoeffnet */
	INPUT_OPEN_CIRCUIT                          = 60,		/** Eingang: Offener Stromkreis */
	OUTPUT_OPEN_CIRCUIT                         = 61,		/** Ausgang: Offener Stromkreis */
	INPUT_SHORT_CIRCUIT                         = 62,		/** Eingang: Kurzschluss */
	OUTPUT_SHORT_CIRCUIT                        = 63, 	/** Ausgang: Kurzschluss */
	GENERAL_DEVICE_FAULT_AT_REMOTE_PANEL        = 64,		/** Sammelstoerung Modul */
	WALK_TEST_PLANT_ALARM                       = 66,		/** Revisionsalarm */
	DEVICE_MAINTENANCE                          = 67,		/** Geraete-Wartung */
	DEVICE_FAILED_INITIALISATION                = 69,		/** Geraet konnte nicht initialisiert werden */
	DEVICE_INTERNAL_FAULT                       = 70,		/** Geraete-interne Stoerung */
	DEVICE_CONTAMINATED                         = 71,		/** Geraet verschmutzt */
	DEVICE_FAILED_CALIBRATION                   = 72,		/** Geraete-Kalibrierungsfehler */
	DEVICE_INPUT_WIRING_FAULT                   = 90,		/** Geraete-Eingangsverdrahtungsfehler */
	MAINTENANCE_ALERT                           = 103,	/** Kommt mit 311, wenn Stoerung UE (z.B. Widerstand falsch) */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	SYSTEM_RESET                                = 129,	/** Zentralenreset */
	TERMINATE_TEST                              = 130,	/** Revision beendet */
	SILENCE_SOUNDERS                            = 131, 	/** Akustik stumm? */
	MUTE_INTERNAL_BUZZER                        = 132,	/** Summer aus */
	EVACUATE                                    = 138,	/** Hupen und Co. an */

	/// Panel 2 External System: Panel and System events
	SYSTEM_CLOCK_ADJUSTED                       = 139,	/** BMZ-Zeit eingestellt */
	SUSPECTED_BREAK_LOOP_N                      = 143,	/** Stoerung Unterbrechung Loop */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	POWER_RESTART                               = 146,	/** Neustart Zentrale */

	/// Panel 2 External System: Panel and System events
	LOSS_OF_ENTIRE_LOOP_N                       = 148,	/** Stoerung Loop Ausfall */
	LOSS_OF_PART_OF_LOOP_N                      = 149,	/** Stoerung Loop Teilausfall */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	RESOUND_SOUNDERS                            = 157,	/** Akustik reaktivieren */
	SOUNDERS_DISABLED                           = 159,	/** Akustik von und an Zentrale */
	REMOTE_FIRE_OUTPUT_DISABLED                 = 160,	/** Taste UEE ab gedrueckt */

	/// Panel 2 External System: Panel and System events
	MUTE_INTERNAL_BUZZER_ID2000                 = 161,	/** Summer aus (nur ID2000) */
	CONTROL_OUTPUTS_DISABLED                    = 162,	/** Steuerausgang abgeschaltet */
	REMOTE_FIRE_OUTPUT_ACTIVATED                = 165,	/** UE ausgeloest */
	CONTROL_OUTPUTS_ENABLED                     = 166,	/** Steuerausgang eingeschaltet */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	REMOTE_FIRE_OUTPUT_ENABLED                  = 168,	/** Taste UEE ab losgelassen */
	SOUNDERS_ENABLED                            = 169,	/** Akustik von und an Zentrale */
	SYSTEM_IN_DAY_MODE                          = 172,	/** BMZ im Tagmodus */
	SYSTEM_IN_NIGHT_MODE                        = 173,	/** BMZ im Nachtmodus */

	/// Panel 2 External System: Panel and System events
	REMOTE_FIRE_OUTPUT_TEST                     = 176,	/** UE pruefen */
	REMOTE_FIRE_OUTPUT_DEACTIVATED              = 177,	/** UE nicht ausgeloest */
	FIRE_CONTROL_DEVICES_DISABLED               = 179,	/** BFS Abgeschaltet */
	FIRE_CONTROL_DEVICES_ENABLED                = 180,	/** BFS Angeschaltet */
	FAULT_RELAY_DISABLED                        = 183,	/** Relais Stoerungsuebertragungseinrichtung unbeschaltet */
	FAULT_RELAY_ENABLED                         = 186,	/** Relais Stoerungsuebertragungseinrichtung beschaltet */
	SST_DEVICES_DISABLED                        = 187,	/** BFS abgeschaltet von Zentrale */
	SST_DEVICES_ENABLED                         = 188,	/** BFS angeschaltet von Zentrale */
	ZONE_N_PUT_INTO_TEST_MODE                   = 191,	/** Zone n in Revision */
	ZONE_N_ENABLED                              = 192,	/** Zuschaltung Zone */
	ZONE_N_DISABLED                             = 193,	/** Abschaltung Zone */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	SOUNDERS_ENABLED_IN_ZONE_N                  = 197,	/** Akustik eingeschaltet fuer Zone */
	SOUNDERS_DISABLED_IN_ZONE_N                 = 198,	/** Akustik abgeschaltet fuer Zone */

	/// Panel 2 External System: Panel and System events
	ZONE_N_FAULT_NETWORK_ZONES_MODE             = 199,	/** Fehler in Zone (Network Zones mode) */
	ZONE_N_FAULT_PANEL_ZONES_MODE               = 200,	/** Fehler in Zone (Panel Zones mode) */

	/// Panel 2 External System: Panel and System events and External System 2 Panel: Panel and system commands
	ACCESS_LEVEL_1                              = 205,	/** Ebene 1 */
	ACCESS_LEVEL_2                              = 206,	/** Ebene 2 */
	ACCESS_LEVEL_3                              = 207,	/** Ebene 3 */
	ACCESS_LEVEL_4                              = 208,	/** Ebene 4 */
	CONTROL_OUTPUTS_ENABLED_IN_ZONE_N           = 209,	/** Steuerausgang eingeschaltet */
	CONTROL_OUTPUTS_DISABLED_IN_ZONE_N          = 210,	/** Steuerausgang abgeschaltet */

	/// Panel 2 External System: Panel and System events
	LIB_CARD_LOOP_SHORT_CIRCUIT                 = 265,	/** LIB driver detected short circuit */
	RS232_LINK_FAULT                            = 288,	/** Stoerung Schnittstelle RS232 */
	MAINS_PSU_FAILURE                           = 289,	/** Netzstoerung */
	PSU_CHARGER_FAULT                           = 290,	/** Stoerung Ladegeraet */
	BATTERY_LOW_VOLTAGE                         = 291,	/** Batterie: Spannung zu gering. Kommt auch, wenn Batterie abgezogen wird */
	BATTERY_FAILURE                             = 292,	/** Batteriestoerung */
	SOFTWARE_FAILURE                            = 302,	/** BMZ: Softwarefehler */
	BASEBOARD_EXPANSION_HARDWARE_FAULT          = 304,	/** Hardware-Fehler Modul */
	SOUNDER_CIRCUIT_2_SHORT_CIRCUIT_FAULT       = 306,	/** UEE 2 Kurzschluss */
	SOUNDER_CIRCUIT_1_SHORT_CIRCUIT_FAULT       = 307,	/** UEE 1 Kurzschluss */
	SOUNDER_CIRCUIT_2_OPEN_CIRCUIT_FAULT        = 308,	/** UEE 2 Bruch */
	SOUNDER_CIRCUIT_1_OPEN_CIRCUIT_FAULT        = 309,	/** UEE 1 Bruch */
	SOUNDER_CIRCUIT_2_RELAY_FAULT               = 310,	/** UEE 2 Relaystoerung */
	SOUNDER_CIRCUIT_1_RELAY_FAULT               = 311,	/** UEE 1 Relaystoerung */
	EARTH_FAULT                                 = 312,	/** Erdschluss */
	POWERED_OFF_DUE_TO_LOW_BATTERY              = 331,	/** BMZ hat sich selbst heruntergefahren wegen Batterie leer (wird gesendet beim naechsten Hochfahren) */
	EXTINGUISHING_SYSTEM_EXTERNAL_FAULT         = 378,	/** Stoerung Loeschanlage */
	BATTERY_WIRING_FAULT                        = 419,	/** Batteriestoerung */
	GENERAL_NON_DEVICE_FAULT_AT_REMOTE_PANEL    = 429,	/** Sammelstoerung */
	REMOTE_FIRE_OUTPUT_TEST_END                 = 441, 	/** -> LED UE Ausgeloest aus */
	ACTIVATE_REMOTE_FIRE_OUTPUTS                = 444,	/** UE ausgeloest */
	ACTIVATE_SST_DEVICES                        = 445,	/** Loeschanlage ausgeloest */
	SUPPRESS_INTERNAL_BUZZER                    = 446,	/** Summer aus */
} t_event;

typedef enum EventSource {
	SENSOR = 'S',		/** Sensor */
	MODULE = 'M',		/** Modul */
} t_event_source;

t_event last_button = NO_EVENT;

typedef enum {
	MESSAGE_TIME,
	BMZ_TIME,
} time_type_t;

//Strings SH250113 ohne \r am Ende!
char Str_ACK[7]					= { '>', 'I', 'A',  'C',  'K', '\r', '\0' };		// wenn cs richtig ACK senden
char Str_HB[6]					= { '>', 'I', 'Q',  'S',       '\r', '\0' };		// alle 6sec gesendet = Heartbeat empfange ich auch
char Str_INFOREQUEST[7]	= { '>', 'I', 'Q',  'I',  '0', '\r', '\0' };		// alle 3h gesendet = Uhrsync
char Str_NAK[5]					= { '>', 'I', 'N',             '\r', '\0' };		// wenn cs falsch senden = NAK

char str_event_buffer[33] = {0};
char *get_panel_system_event_msg(uint8_t panel_number, t_event event_code, tm_t time, uint8_t loop, uint16_t zone_sector);
char *get_sensor_module_event_msg(uint8_t panel_number, t_event event_code, tm_t time, uint8_t loop, uint16_t zone_secor, t_event_source source, uint8_t address, uint8_t subaddress);

typedef struct
{
	uint8_t 		WaitTime;					//zaehlt sekunden nach gesendeten Befehl(in StartSendCmd=0)
	uint8_t 		RepeatCount;	 		//Sendeversuche
	send_flag_t WaitForCmd;				//dieser CMD gesendet: auf ACK warten.
} waitforack_t;
waitforack_t WaitForAck;//auf entsprechende(!) Antwort warten

#pragma section DeviceInfo	//
	const unsigned char devProt[4] 	= "PRO ";
	const unsigned char devFab[5] 	= "NOTI ";
	#ifdef BMZ_Inspire
		const unsigned char devBMZ[5] 	= "INSP ";
	#elif defined(BMZ_NF30xx)
		const unsigned char devBMZ[5] 	= "NF30 ";
	#elif defined (BMZ_NF40xx)
		const unsigned char devBMZ[5] 	= "NF40 ";
	#endif

	//const unsigned char devVer[1] 	= "a";//SH240926 beruht auf Vers. "l" im SM3
	const unsigned char devVer[1] 	= "b";//Inspire+NF300+NF400 in einer Anpassung. Bei NFxxx nicht alle FBF-Befehle(eigentlich KM), Bei Inspire noch kein UeEpruefen
	//const unsigned char devVer[1] 	= "z";//SH250130 etliches hinzu, vorbereitet fuer Inspire

	#ifdef BMZ_Inspire
		const uint8_t LicenceBmzBit = 35;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
		#if BS_Version>5
			#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
		#endif
	#elif defined(BMZ_NF30xx)
		const uint8_t LicenceBmzBit = 8;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
	#elif defined (BMZ_NF40xx)
		const uint8_t LicenceBmzBit = 35;			 			// 15     DM250408 Licence Id Nummer ==> Bit in der Lizenzierung
		#if BS_Version>5
			#error "ERROR noch kein LicenceBmzBit vergeben: nicht 35"	//SH260728 Fehler beim compilieren erzeugen
		#endif
	#endif
#pragma section

uint8_t	readyToSend = false;//kann naechstes Zeichen senden

//Prototypen
void OnTimerBMZ(void);								// Timer jede Sekunde
void AnalyseDatagrammart(void);				//Datagrammanfang auswerten (ACK, NAK, >IS..., >IE...)
void NotifierEventDatagramm(void);//Datagrammanfang ">IE..." = Event
void MakeGruppeMelder(void);	//Gr/Mel aus Datagramm
void FillText(void);									//Text aus Datagramm -> szText1/2/3
bool CheckTel();//Check Datagrammanfang, CS
bool is_crc_okay(); // ueber DATA[]cs rechnen
void ResetDatagramm(void);
void ReadUhrzeit(time_type_t time_type);//true=DatumZeit mit Msg | false=aktuelle DatumZeit->Uhr stellen
void ReplaceUmlautNotifier(char *pCharOut,char *pCharIn);//Umlaute BMZ-> ANSI
uint8_t ProcessTasteFBF(void);//Protokollversion ab 11?
void StartSendCmd(send_flag_t SendFlag);//darf immer nur ein Bit gesetzt!
void SendCmdStop(void);//gesendeter Befehl ACK oder Abbruch
void AuswertStatusWord(uint16_t StWrd1,uint16_t StWrd2,uint16_t StWrd3);//Statusword Bits auswerten

#define DEBUG_STATUS_WORDS

#ifdef DEBUG_STATUS_WORDS
void debug_status(uint16_t status, uint16_t status_prev, const char *descriptions[], const char *label) {
  printDbgHex((char *)label, status);
  for (int i = 0; i < 16; i++) {
  	// Nur Unterschiede anzeigen
  	if ((status_prev & (1 << i)) != (status & (1 << i))) {
			if (status & (1 << i)) {
				printDbgLevel(DebugBmzIfInfo, "              hinzu ", (char *)descriptions[i]);
			}
			else {
				printDbgLevel(DebugBmzIfInfo, "              weg ", (char *)descriptions[i]);

			}
  	}
  }
}

void debug_status_words(uint16_t status1, uint16_t status1_prev, uint16_t status2, uint16_t status2_prev, uint16_t status3, uint16_t status3_prev) {
  static const char *status1_descriptions[16] = {
    "Fire",
		"Prealarm",
		"Fault",
		"Abschaltung",
    "Evacuat",
		"Test",
		"Ebene 3a/3b",
		"ID3000 Network komm fault",
    "Ebene 3a/3b mute",
		"Sounder delay mode (Tagbetrieb?)",
		"Akustik ab",
		"Output test (nur Prot.12)",
    "Tagbetrieb",
		"ÜE abgeschaltet",
		"Local inputs disabled (nur Prot.12)",
		"Fehler: Bit 15 nicht in Benutzung"
  };

  static const char *status2_descriptions[16] = {
    "Internal Buzzer Muted",
		"Alarms silenced",
		"Panel in Daymode Period (Delays Running)",
		"System Fault active",
    "Sounder fault active",
		"Power supply fault active",
		"Transmission device active (ÜE ausgelöst)",
		"Extinguishing system active (Löschanlage ausgelöst)",
    "Loop output disabled",
		"Panel in delayed detection mode (Duplicate Bit12 oben)",
		"Earth fault (Prot 13)",
		"Transmission Device fault (ÜE Störung)",
    "Technical alarm (Prot 13)",
		"Löschanlage Störung (Prot 13)",
		"Löschanlage abgeschaltet (Prot 13)",
		"SaS-Relais abgeschaltet (Prot 13)"
  };

  static const char *status3_descriptions[16] = {
    "Fault routing disabled (Störweiterleitung abgeschaltet)",
		"Maintenance alert active",
		"Auxiliary active",
		"Thermal alarm",
    "Backup fire line input active (only local panel)",
		"Backup fire line output active (only local panel)",
    "Fehler: Bit 6 n.a.",
		"Fehler: Bit 7 n.a.",
    "Fehler: Bit 8 n.a.",
		"Fehler: Bit 9 n.a.",
		"Fehler: Bit 10 n.a.",
		"Fehler: Bit 11 n.a.",
    "Fehler: Bit 12 n.a.",
		"Fehler: Bit 13 n.a.",
		"Fehler: Bit 14 n.a.",
		"Fehler: Bit 15 n.a."
  };

  if (status1 != status1_prev || status2 != status2_prev || status3 != status3_prev)
  	printDbgLevel(DebugBmzIfInfo, "              Neuer Status ", "von BMZ");

  if (status1 != status1_prev)
  	debug_status(status1, status1_prev, status1_descriptions, "              StatusWord 1 ");
  if (status2 != status2_prev)
  	debug_status(status2, status2_prev, status2_descriptions, "              StatusWord 2 ");
  if (status3 != status3_prev)
  	debug_status(status3, status3_prev, status3_descriptions, "              StatusWord 3 ");
}
#else
#define debug_status_words(s1, s2, s3)  // Keine Ausgabe und kein Speicherverbrauch
#endif

//-----------------------------------------------------------------------
void OnTimerBMZ(void)					// Timer jede Sekunde
{ 
	SecTimeTick++;		//immer nur weiter zaehlen -> Überlauf; -> HB senden, ACK verzoegert senden...
	HB_TimeTick++;		//HB: alle 10sec etwas senden(siehe oben) =0 wenn derartiges gesendet

	//eigene LtgStoerung ->=0 bei Datagrammempfang
	if (TimeOutTick > 35)				// Leitungsstoerung
		LeitungsstoerungOn();
	else
	{
		LeitungsstoerungOff();
		TimeOutTick++; //eigener Timeout: Leitungsstoerung nach 30sec nix empfangen
	}

	if ((SecTimeTick % (3 * 60 * 60) == 0))//alle 3h
		ToSendFlag |= SEND_INFOREQUEST;	// Uhrsync
	if (HB_TimeTick % 10 == 0)
		ToSendFlag |= SEND_HB;

	if(HB_TimeTick > 20)
		printDbgLevel(DebugError, "ERROR ", "kein HB"); //habe seit 20sec nix gesendet?! darf nie passieren

	if(WaitForAck.RepeatCount)//warten auf Ack/NAK von gesendeten CMD
	{
		WaitForAck.WaitTime++;								//Sekunden++
		if(WaitForAck.WaitTime > 2)						// 2Sekunden Timeout
			StartSendCmd(WaitForAck.WaitForCmd);//nochmal senden(ob zu oft hier geprueft)
	}

} 

void processSend(void)  //aufgerfen in ProcessBMZ()   DM260317 Schittstellen Ausgaben aus Interrupt separiert
{
	readyToSend = false;//abgearbeitet

	if(pSendString != NULL)//ich sende gerade
	{
		//loeschen/ausschalten wenn letztes echo empfangen oder nach Timeout hier:
		if(*pSendString == '\0')//String fertig gesendet - ERROR:sollte eigentlich schon bei Echo letztes Zeichen abbrechen
		{
			//hier wenn letztes Zeichen kein Echo empfangen: z.B. wenn BMZ nicht angeschlossen
			printDbgLevel(DebugError, "              ERROR ", "Send Abbruch keine Kommunikation");//
			pSendString = NULL;
		}
		else//next Zeichen senden
		{
			// Wenn halb-duplex, dann alles senden
			if (communication_type == HALF_DUPLEX)
			{
				//printDbgLevelFormat(DebugBmzIfInfo, "§ Sende(HD): %s\n", pSendString);
				CommTxString(COM_BMZ,pSendString);
				pSendString = NULL;
			// wenn noch unbekannt oder voll-duplex: Zeichen fuer Zeichen
			}
			else
			{
				//printDbgLevelFormat(DebugError, "§ Sende >%c< \n",*pSendString);  //DM260317 Diese Funktion wurde immer Ausgefuehrt und hat die Schnittstelle blockiert
				CommTxChar(COM_BMZ,*pSendString++);
			}
		}
	}
}

void OnTimerSend(void)//alle 10ms oder wenn Zeichen empfangen was gesendet
{
	readyToSend = true;
}

//-----------------------------------------------------------------------
void InitBMZInfo(void)	 	 // Meldungen fuer Programmstart Initialisieren
{
#ifdef BMZ_Inspire
		strcpy(szBMZTyp,"NOTIFIER Inspire    ");
#elif defined(BMZ_NF30xx)
		strcpy(szBMZTyp,"NOTIFIER NF30xx     ");
#elif defined (BMZ_NF40xx)
		strcpy(szBMZTyp,"NOTIFIER NF40xx     ");
#endif
}

void InitBMZ(void)
{
	InitBMZInfo();
	HB_TimeTick = 0;
	TimeOutTick = 0;
	COM_BMZ = COM0;
 	m_Timer_BMZ = SetTimer(1000, OnTimerBMZ); 		// Timer alle sec
 	m_Timer_Send = SetTimer(50, OnTimerSend); 		// Timer 10ms Timeout für echo-Zeichen SH250110 soll 10ms
 	ReStartTimer(m_Timer_Send);//laeuft immer: ReadyToSend nur gesetzt wenn noetig
 	SendCmdStop();//kein Befehl in Pipeline
 	InitCom(COM_BMZ, br9600, paNone, db8, sb1);
 	nCount = 0; //Zähler in DATA[]
	InitMsg(&NotifierMsg);

	Panel.ProtocolVersion 	= PROT_UNKNOWN;			// Protokoll noch unbekannt
	Panel.Firmware 					= 0;								// BMZ-Firmware noch unbekannt
	Panel.Language 					= LANG_UNKNOWN;			// BMZ-Sprache noch unbekannt
	Panel.Mode 							= MODE_UNKNOWN;			// Panel-Mode noch unbekannt
	ToSendFlag |= SEND_HB;											// erst mal Lebenszeichen
	ToSendFlag |= SEND_INFOREQUEST;							// dann sofort Protokollversion abfragen
	ToSendFlag |= SEND_POWER_RESTART;						// bitte alle anstehenden Meldungen
}


//-----------------------------------------------------------------------
void ProcessBMZ(void)
{
	static int16_t prev_meldungen_in_alarm_ebene = 0;
	int16_t current_meldungen_in_alarm_ebene = 0;

	unsigned char c;//empfangenes Zeichen
	//uint8_t i=0;
	static uint16_t SecTimeTick_old=0;
	//Datagramm: ">IE ... 0D 0A"
	//wenn laufende Aufzeichnung und etwas zu senden: zwischendurch senden

	//etwas zu senden?
	if (readyToSend == true) //&&(!is_recording) &&  (pSendString)  //SH260421gibt etwas zu senden: in processSend auch abgefragt
		processSend();

	//Schnittselle abfragen
	if (SCI_SUCCESS == R_SCI_Receive(SCI_CH_0_handle, &c, 1))//COM_BMZ
	{
		if (pSendString != NULL) //sende gerade
		{
			if (c== *(pSendString - 1)) //Echo empfangen
			{
				if(*pSendString == '\0')//next Zeichen==NULL: String fertig gesendet
				{
					pSendString = NULL;
					ResetDatagramm();
				}
				else if (communication_type != HALF_DUPLEX)//VullDuplex: Echo empfangen -> sofort next char
				{
					ReStartTimer(m_Timer_Send);//10ms
					readyToSend=true;//OnTimerSend();//Sofort next senden
				}
				//else: HalfDuplex: gibt eigentich kein Echo
			}
			return;
		}

		//Datagrammanfang?
		if((!nCount) && (c=='>'))
		{
			ResetDatagramm();
			DATA[nCount++] = c;
		}
		//laufende Aufzeichnung
		else if(nCount > 0)
		{
			//SH260421 raus: nie weil is_recording nur bei '>' - sonst nie mehr nCount==0
			//if (nCount == 0 && c == 0x0A)	return; // 0x0A vom vorherigen Telegramm ignorieren (NF3000)

			DATA[nCount++] = c;      				// Zeichen vom Empfangspuffer holen
			
			if( (nCount>3) && (c == 0x0d) )											//Datagrammende nur 0x0D -> 0x0A wird ignoriert
			{
				// TODO +++
				printDbgLevelFormat(DebugBmzIfInfo, "\n§ Receive: %s\n", DATA);

				if(CheckTel())			//Datagrammanfang und CS richtig -> Antwort
					AnalyseDatagrammart();											//Meldung analysieren
				ResetDatagramm();
			}//Datagrammende ohne 0x0a

			//Fehler
			if(nCount>2)
			{
				if(c == '>')						//erneuter Datagrammanfang? odr im Text moeglich?
				{
					ResetDatagramm();
					DATA[nCount++] = c;
				}

				if(nCount >= sizeof(DATA)) {//Ueberlauf
					ResetDatagramm();
				}

			}//Fehler
		}//is_recording
		//else: warten auf Datagrammanfang
	}//R_SCI_Receive


	//nur 1Befehl je Sec
	if(SecTimeTick_old == SecTimeTick)
		return;
	else
		SecTimeTick_old = SecTimeTick;

	if (get_display() == devNo) {
		countLogischeMeldungen();		// Erstmal explizit zaehlen bei Geraeten ohne Anzeige
	}
	current_meldungen_in_alarm_ebene = get_meldungen_in_logischer_ebene(lvl_alarm);
	//printDbgLevelInt(DebugBmzIfInfo, "current_meldungen_in_alarm_ebene ", current_meldungen_in_alarm_ebene, 3);
	if (current_meldungen_in_alarm_ebene == 0 && prev_meldungen_in_alarm_ebene > 0) {
		FBFLed2Arr(LED_BMZ_Rueck, tLED_OFF);
		printDbgLevel(DebugBmzIfInfo, "              LED BMZ Rueck ", "mit Timer aus");
	} else if (current_meldungen_in_alarm_ebene > 0 && prev_meldungen_in_alarm_ebene == 0) {
		FBFLed2Arr(LED_BMZ_Rueck, tLED_ON);
		printDbgLevel(DebugBmzIfInfo, "              LED BMZ Rueck ", "an");
	}

	if (current_meldungen_in_alarm_ebene != prev_meldungen_in_alarm_ebene)
		prev_meldungen_in_alarm_ebene = current_meldungen_in_alarm_ebene;

	if (pSendString != NULL)
		return;//busy: gerade beim senden

	if (!has_received_information_message) {
		//printDbgLevel(DebugBmzIfInfo, "Send ", "INFOREQUEST");
		StartSendCmd(SEND_INFOREQUEST);
		return;
	}

	//Send ACK(wichtiger als auf Ack warten - BMZ sendet evtl. vorher Event)
	if( (ToSendFlag & SEND_ACK) || (ToSendFlag & SEND_NAK) ) //ACK/NAK jetzt senden und gueltiger Command (bei Ueberlauf auch i=0)
	{
		if(ToSendFlag & SEND_NAK)	StartSendCmd(SEND_NAK);
		else 											StartSendCmd(SEND_ACK);
		ToSendFlag &= ~SEND_ACK;ToSendFlag &= ~SEND_NAK;//beide loeschen - geht nur eins
		return;
	}

	//Weiter nach Prio:
	//send HB hoechste Prio: wenn das nicht geht noch keine Tasten/Zeit etc senden
	if(ToSendFlag & SEND_HB)//alle 6sec IQS senden aber nicht noch ACK zu senden//HB senden
	{
		StartSendCmd(SEND_HB);
		return;
	}


	//Noch auf Ack warten? -> nix neues senden
	if(WaitForAck.RepeatCount)//noch auf Ack warten -> evtl wiederholen
	{
		return;//Sendeversuche Laufen in Timer/bei NAK/ACK... nix neues senden
	}

	//send Uhrzeitrequest, FW, Protokollversion: Wichtig am Anfang: welche Protokollversion
	if(ToSendFlag & SEND_INFOREQUEST)//nach 12sec und alle 3h Uhrsync
	{
		StartSendCmd(SEND_INFOREQUEST);
		return;
	}

	if (ToSendFlag & SEND_POWER_RESTART) {
		StartSendCmd(SEND_POWER_RESTART);
		//printDbgLevel(DebugBmzIfInfo, "Send ", "Power Restart");
		return;
	}

	//Commando(Taste) senden (behandelt: wenn pSendString eben gerade bereits anders belegt)
	if(ProcessTasteFBF())//Taste in BUTTON[] zu senden
	{
		StartSendCmd(SEND_CMD);
		return;
	}
	else if(ToSendFlag & SEND_CMD)//noch alte Taste wiederholen
	{
		if(pSendString !=NULL)
		{
			printDbgLevel(DebugBmzIfWarning,  "Taste ", "reaktivieren");
			StartSendCmd(SEND_CMD);//diese taste senden/reaktivieren
		}
		else
		{
			printDbgLevel(DebugError, "ERROR ", "leere Taste");
			ToSendFlag &= ~SEND_CMD;
		}

	}
}


bool CheckTel()//Check Datagrammanfang, CS return: true wenn weiter auszuwerten
{
	//NAK empfangen
	if(!strncmp(DATA,Str_NAK,3)) //ACK/NAK empfangen: gesendet wiederholen
	{
		NakCount++;
		if(WaitForAck.RepeatCount)//habe Cmd gesendet und warte auf ACK
		{
			printDbgLevelFormat(DebugError, "NAK empfangen. RepeatCount %i\n", WaitForAck.RepeatCount);
			StartSendCmd(WaitForAck.WaitForCmd);	//nochmal (ob zu oft wird hier geprueft)
		}
		else printDbgLevel(DebugError, "ERROR ", "NAK");
		TimeOutTick = 0;//LtgStoerung
		return false;//>IN\r\n				NAK = kein CS pruefen, nix weiter ausztuwerten
	}
	NakCount = 0;//einmal kein NAK empfangen

	//ACK empfangen
	if(!strncmp(DATA,Str_ACK,5)) //ACK gesendet war OK - nicht wiederholen
	{
		printDbgLevelFormat(DebugBmzIfInfo, "              ACK empfangen. WaitForCmd %i\n", WaitForAck.WaitForCmd);
		if(WaitForAck.WaitForCmd != SEND_CMD && WaitForAck.WaitForCmd != SEND_POWER_RESTART)
		{
			ToSendFlag |= WaitForAck.WaitForCmd;//ToSendFlag wieder setzen da immer noch noetig
			printDbgLevelFormat(DebugError, "ERROR Antwort ACK auf WaitForCmd %i\n", WaitForAck.WaitForCmd);
		}
		SendCmdStop();
		last_button = NO_EVENT;
		TimeOutTick = 0;//LtgStoerung
		return false;//kein CS pruefen, nix weiter ausztuwerten
	}

	//Status = Heartbeatantwort von BMZ auf ">IQS" oder ">IQT" -> Statusword auswerten
	if(!strncmp(DATA,">IS",3))//Protokoll unterschiedlich viele Statusbits
	{
		TimeOutTick = 0;
		if(WaitForAck.WaitForCmd != SEND_HB)
		{
			ToSendFlag |= WaitForAck.WaitForCmd;//ToSendFlag wieder setzen da immer noch noetig
			printDbgLevelFormat(DebugError, "ERROR Antwort >IS auf WaitForCmd %i\n", WaitForAck.WaitForCmd);
		}
		SendCmdStop();//Antwort warten loeschen
	}

	//DatumZeit 83Byte Information message(als Antwort auf ">IQI0": Auswerten aber keine Antwort senden
	if( (!strncmp(DATA,">IF0",3)) || (!strncmp(DATA,">IF1",3)) )
	{
		if(WaitForAck.WaitForCmd != SEND_INFOREQUEST)// noch warten auf ">IS..."
		{
			ToSendFlag |= WaitForAck.WaitForCmd;//ToSendFlag wieder setzen da immer noch noetig
			printDbgLevelFormat(DebugError, "ERROR Antwort Uhr auf: %i\n", WaitForAck.WaitForCmd);
		}
		SendCmdStop();//Antwort warten loeschen
	}

	if (!strncmp(DATA, ">IE", 3)) {
		// irgendwas
		// damit Fehler-Ausgabe ERROR Antwort unklar auf WaitForCmd nicht kommt, wenn Zentrale mit Event antwortet
	}
	//Antwort passte nicht auf Anfrage
	else if(WaitForAck.WaitForCmd)
	{
		ToSendFlag |= WaitForAck.WaitForCmd;//ToSendFlag wieder setzen da immer noch noetig
		printDbgLevelFormat(DebugError, "ERROR Antwort unklar auf WaitForCmd %i\n", WaitForAck.WaitForCmd);
		SendCmdStop();//Antwort warten loeschen
	}

	//Status IQI0, IQI1, IQD, IQT, ...
	if(!strncmp(DATA,">IQ",3))//Anfrage von FAT->BMZ?! Echo sollte igentlich schon raus sein
	{
		TimeOutTick = 0;
		return false;//nix auswerten, keine Antwort senden?
	}
	//if(!strncmp(DATA,">QS",3)) {TimeOutTick = 0; return false;}//>QS\r\n manchmal als Antwort auf ">IQS"???
	//Auswerten:
	//>IE... -> Nachricht -> ACK senden
	//>Ie... -> Nachricht NF400 RESET_Meldung
	//>IF0...-> Status mit Uhrzeit -> kein ACK senden
	//if(!strncmp(DATA,">IS",3)) {TimeOutTick = 0; return false;}//">IS <PanelNo>..." z.B. ">IS0000490\r\n" ">IS0200492<\r><\n>" 	=Status = Heartbeatantwort von BMZ auf ">IQS" oder ">IQT"

	if (is_crc_okay()) {
		TimeOutTick = 0;//LtgStoerung

		//Request-Antwort: auswerten aber keine Antwort senden:
		if( !strncmp(DATA,">IF0",3) || !strncmp(DATA,">IF1",3) )
			return true;//83Byte Information message(DAtum/Zeit als Antwort auf ">IQI0": Auswerten aber keine Antwort senden
		if(!strncmp(DATA,">IS0",3))
			return true;//HB-Antwort: Auswertung Statusword aber keine Antwort senden

		//bei allen anderen ACK senden:
		ToSendFlag |= SEND_ACK;
		return true;//alles richtig -> auszuwerten
	} else {
		//Requestantwort nicht auswerten
		if(!strncmp(DATA,">IF0",3)) {
			TimeOutTick = 0;
			return false;
		}//83Byte Information message(DAtum/Zeit als Antwort auf "QI" keine Antwort senden
		if(!strncmp(DATA,">IS0",3)) {
			TimeOutTick = 0;
			return false;
		}//HB-Antwort aber keine Antwort senden
		//CS falsch: Timeout LtgStoerung laeuft weiter

		//NAK senden
		printDbgLevel(DebugAnzeigeInfo, "Sende ", "NAK");
		ToSendFlag |= SEND_NAK;
	 	return false;// nicht auswerten weil cs falsch
	}
}

void AnalyseDatagrammart(void)
{	
	//0x1b in Messsage = Abbruch!

	char szTemp[6]={0,0,0,0,0,0};//
	uint16_t StWrd1=0, StWrd2=0, StWrd3=0;//StatusWord bei ">IS..."

	//Meldung oder LED schalten
	if(!strncmp(DATA,">IE",3) || !strncmp(DATA,">Ie",3)) //weder ">IE" noch ">Ie" -> Event=Meldung
	{
		printDbgLevelFormat(DebugBmzIfInfo, "              >IE = EventDatagramm %s\n", DATA);//bis zur ersten \0
		NotifierEventDatagramm();
		return;
	}

	//Panel Status message: Antwort auf >IQS", ">IQI..." - je nach ProtVers. unterschiedlich viele Statusbytes
	if(!strncmp(DATA,">IS",3) && DATA[3]!='R' ) // HB-Antwort = allg. Status Protokolle unterschiedlich! Seite 29f
	{
		//">IS<PanelNo> <StatWord[5-8)> <addStatWord[9-12][13-16][17-20]> <CS> \r"
		//Prot.11 nur ein Statusbyte aber Statusbyte von anderen Netzwerk-BMZ - vorerst nicht auswerten TODO
		// ein/erstes StatusWord immer -
		strncpy(szTemp, &DATA[4], 4);
		StWrd1=atoibf(szTemp, 16);
		if (Panel.ProtocolVersion >= PROT_12)//Additional StatusWord ab Prot12
		{
			strncpy(szTemp, &DATA[8], 4);
			StWrd2 = atoibf(szTemp, 16);
			if (Panel.ProtocolVersion >= PROT_13)//Additional StatusWord + 2ndAddStatusWord ab Prot13
			{
				strncpy(szTemp, &DATA[12], 4);
				StWrd3 = atoibf(szTemp, 16);
			}
		}
		AuswertStatusWord(StWrd1, StWrd2, StWrd3);
		return;
	}

	//nur Prot13 ">ISR..." = specific StatusMessage Antwort auf ">IQR..."
	if(!strncmp(DATA,">ISR",4) )
	{
		//Specific PanelStatusMessage von bestimmten Netzwerk-BMZ - nur Protokoll 13 see 3.3.1.7  S.34
		//mit 4Statusbytes
		return;
	}




	//Antwort auf ">IQI0": InformationMessage (Antwort auf ">IQI0" oder "IQI1..."
	if( !strncmp(DATA,">IF0 ",4) || !strncmp(DATA,">IF10",4) ) //">IF0 ..." InformationMessage: Datum/Uhrzeit von BMZ, Protokollversion, FW-Version...
	{
		/*
		 * >IF0<space> <6-7reserviert> bei Prot11-12 networkPanelInformationMessage
		 * >IF10       <6-7 Adresse bei Prot.13 -> Specific networkPanelInformationMessage von bestimmten Netzwerk-BMZ Antwort auf ">IQI1"
		 */

		if (!has_received_information_message) {
			has_received_information_message = true;
			if (strlen(DATA) == 104 || strlen(DATA) == 83) {
				printDbgLevel(DebugBmzIfInfo, "              Kommunikationstyp ", "Voll-Duplex erkannt");
				communication_type = FULL_DUPLEX;
			} else if (strlen(DATA) == 106 || strlen(DATA) == 85) {
				printDbgLevel(DebugBmzIfInfo, "              Kommunikationstyp ", "Halb-Duplex erkannt");
				communication_type = HALF_DUPLEX;
			} else {
				printDbgLevelFormat(DebugError, "Fehler. Konnte Kommunikation nicht anhand der Information Message erkennen. Laenge %i\n", strlen(DATA));
			}
		}

		//DatumZeit
		ReadUhrzeit(BMZ_TIME);//false = aktuelle DatumZeit

		//FW BMZ [62-65]
		memset(szTemp,0,sizeof(szTemp));
		strncpy(szTemp, &DATA[61], 4);
		printDbgLevelFormat(DebugBmzIfInfo, "              Firmw. BMZ: %s\n", szTemp);
		Panel.Firmware=atoibf(szTemp, 16);

		memset(szTemp,0,sizeof(szTemp));
		strncpy(szTemp, &DATA[65], 2);
		for (int lang = 1; lang < LANG_MAX; lang++) {
			if (!strncmp(szTemp, notifier_languages[lang].ccTLD, 2) || !strncmp(szTemp, notifier_languages[lang].ivr, 2)) {
				Panel.Language = (notifier_language_t)lang;
				break;
			}
		}
		printDbgLevel(DebugBmzIfInfo, "              BMZ-Sprache ", (char *)notifier_languages[Panel.Language].ccTLD);
		// TODO +++ FIXME Sprache einstellen wie Syscon

		//VdS-Mode [68-69] bz. Network/Single
		Panel.Mode = (panel_mode_t)DATA[68];
		if (Panel.Mode < PANEL_MODE_MIN || Panel.Mode > PANEL_MODE_MAX) {
			printDbgLevelHex(DebugBmzIfWarning, "Unbekannter Panel-Mode ", Panel.Mode);
			Panel.Mode = MODE_UNKNOWN;
		} else {
			printDbgLevelFormat(DebugBmzIfInfo, "              Panel-Mode: %s\n", s_panel_mode[Panel.Mode]);
		}

		//Prot.Version[70-74]
		memset(szTemp,0,sizeof(szTemp));
		strncpy(szTemp, &DATA[69], 5);
		if (!strncmp(szTemp, s_protocol_version[PROT_3A], 5)) {
			Panel.ProtocolVersion = PROT_3A;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_10A], 5)) {
			Panel.ProtocolVersion = PROT_10A;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_11], 5)) {
			Panel.ProtocolVersion = PROT_11;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_11A], 5)) {
			Panel.ProtocolVersion = PROT_11A;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_11B], 5)) {
			Panel.ProtocolVersion = PROT_11B;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_12], 5)) {
			Panel.ProtocolVersion = PROT_12;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_13], 5)) {
			Panel.ProtocolVersion = PROT_13;
		} else if (!strncmp(szTemp, s_protocol_version[PROT_14], 5)) {
			Panel.ProtocolVersion = PROT_14;
		} else {
			printDbgLevelFormat(DebugError, "ACHTUNG: Unbekanntes TPP-Protokoll %s\n", szTemp);
			Panel.ProtocolVersion = PROT_UNKNOWN;
			return;
		}

		printDbgLevel(DebugBmzIfInfo, "              TPP-Protokoll-Version ", (char *)s_protocol_version[Panel.ProtocolVersion]);

		//SoftwarePartNummer[81-92] und PanelSerialNumber[94-101] nur Prot.13
		return;
	}

	//Device Status Message - Antwort auf ">IQD..."(Device Status Request)
		if(!strncmp(DATA,">ISD",4) )
	{
		//Device Status Message see 3.3.3.4 S.44
		return;
	}
	//Multiple device summary list - Antwort auf ??
	if(!strncmp(DATA,">ISM",4) )
	{
		//see 3.3.3.6 S48
		return;
	}
	//Extended device status message ">ISE..." Antwort auf ">IQE..."  Extended device status request
	if(!strncmp(DATA,">ISE",4) )
	{
		//see 3.3.4.3 S. 52
	 	return;
	}
	//Extended device status message ">ISE..." Antwort auf  ">IQF..." Extended multiple device summary list
	if(!strncmp(DATA,">ISF",4) )
	{
	 //see 3.3.4.4 S. 54
		return;
	}
	//Single/multiple zone status request
	if(!strncmp(DATA,">ISZ0",4) || !strncmp(DATA,">ISZ1",4))
	{
	 //see 3.3.5 S. 56
		return;
	}
	//Concise device status response -> Antwort auf: ">IQC..."
	if(!strncmp(DATA,">ISC",4) )
	{
	 //see 3.3.6 S. 60
		return;
	}
	//Access level status -> Antwort auf: ">IQL"
	if(!strncmp(DATA,">ISL",4) )
	{
	 //see 3.3.7 S. 63
		return;
	}


	printDbgLevelFormat(DebugError, "ERROR Datagrammanfang nicht erkannt %s\n", DATA);//bis zur ersten 0

}

void NotifierEventDatagramm(void)//Datagrammanfang ">IE..." = Event
{
	// TODO: Hier werden viel mehr Meldungen gesetzt als zurueckgesetzt. Kann es sein,
	// dass viele Meldungen nur durch Reset geloescht werden koennen? (z.B. Stoerung Batterie)

	char szTemp[6]={0,0,0,0,0,0};//
	t_event event_code = NO_EVENT;//EventCode
	/*
		0-2		">IE"
		3-4		Number of Panel/Repeater
		5-7 	Event Code
		8			Day-of-week
		9-14 	Time
		15-16 Loop
		17-19 Zone
		20		"S"=Sensor, "M"=Module
		21-22	Adress 1-99
		23-24	Type Code
		25-27	Cell
		28-30	Value(analog sensor-value %)
		31		" =text start
		...		" =text end
	*/

	char *start_text;
	char *end_text;
	bool is_delete_msg = false;

	//Eventcode aus Datagr
	strncpy(szTemp, &DATA[5],3);
	event_code = (t_event)strtoul(szTemp,NULL, 10);
	//CommTxString(COM1, "\t  szEventCode:");CommTxString(COM1, szEventCode);//

	// Event-Codes ohne Meldungserstellung. Hier schon bearbeiten, wegen ReadUhrzeit weiter unten.
	switch (event_code) {
		case RETURN_FROM_FIRE:
			printDbgLevel(DebugBmzIfInfo, "              Return from fire ", "von BMZ");
			return; //Feuer steht noch an BMZ = nix tun
		case EXTINGUISHING_SYSTEM_RELEASED:
		case ACTIVATE_SST_DEVICES:
			FBFLed2Arr(LED_LoeschAnlage, tLED_ON);
			return;
		case SYSTEM_RESET:
		case POWER_RESTART:
			printDbgLevel(DebugBmzIfInfo, "              Zentralenreset ", "durchgeführt");
			AlarmReset(cMyAdr);
			StoerungReset(cMyAdr, bmzstoerReset);
			FBFLed2Arr(LED_LoeschAnlage, tLED_OFF);
			return;
		case MUTE_INTERNAL_BUZZER:
		case MUTE_INTERNAL_BUZZER_ID2000:
		case SUPPRESS_INTERNAL_BUZZER:
		//case 447: enable internal buzzer
			//SetLed(SUMMER,tSuOFF);
			FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);//Taste in Arr fuer alle SH250821
			summer_pressed();//lokal SH250821
			return;
		case SYSTEM_CLOCK_ADJUSTED:
			ToSendFlag |= SEND_INFOREQUEST;//-> anfragen
			return;
		case REMOTE_FIRE_OUTPUT_ACTIVATED:
		case ACTIVATE_REMOTE_FIRE_OUTPUTS:
		case REMOTE_FIRE_OUTPUT_TEST:
			FBFLed2Arr(LED_UE_Ausg, tLED_ON);
			return;
		case REMOTE_FIRE_OUTPUT_DEACTIVATED:
			FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
			return;
		case SYSTEM_IN_DAY_MODE:
			printDbgLevel(DebugBmzIfInfo, "              BMZ ", "im Tagmodus");
			return;
		case SYSTEM_IN_NIGHT_MODE:
			printDbgLevel(DebugBmzIfInfo, "              BMZ ", "im Nachtmodus");
			return;
		case ZONE_N_PUT_INTO_TEST_MODE:
			printDbgLevel(DebugBmzIfInfo, "              Zone n put into Test Mode ", "von BMZ");
			return;
		case ACCESS_LEVEL_1:
			printDbgLevel(DebugBmzIfInfo, "              Access_Level_1 ", "von BMZ");
			return;
		case ACCESS_LEVEL_2:		// BMZ ist in Ebene 2
			printDbgLevel(DebugBmzIfInfo, "              Access_Level_2 ", "von BMZ");
			return;
		case ACCESS_LEVEL_3:
			printDbgLevel(DebugBmzIfInfo, "              Access_Level_3 ", "von BMZ");
			return;
		case ACCESS_LEVEL_4:
			printDbgLevel(DebugBmzIfInfo, "              Access_Level_4 ", "von BMZ");
			return;
		case SILENCE_SOUNDERS:
			// ggf. LED Alarmierung fuer FBF-C
			printDbgLevel(DebugBmzIfInfo, "              Silence Sounders ", "von BMZ");
			return;
		case EVACUATE:
			printDbgLevel(DebugBmzIfInfo, "              Evacuate ", "von BMZ");
			return;
		case RESOUND_SOUNDERS:
			// ggf. LED Alarmierung fuer FBF-C
			printDbgLevel(DebugBmzIfInfo, "              Resound Sounders ", "von BMZ");
			return;
		case SOFTWARE_FAILURE:
			printDbgLevel(DebugBmzIfInfo, "              Software-Fehler", "von BMZ");
			return;
		case BASEBOARD_EXPANSION_HARDWARE_FAULT:
			printDbgLevelFormat(DebugBmzIfInfo, "              Baseboard/Expansion hardware fault. Loop/Sector %.2s, Zone %.5s\n", &DATA[15], &DATA[17]);
			return;
		case SOUNDER_CIRCUIT_1_RELAY_FAULT:
			printDbgLevelFormat(DebugBmzIfInfo, "              Sounder Circuit 1 Relay Fault. Loop/Sector %.2s, Zone %.5s\n", &DATA[15], &DATA[17]);
			return;
		case SOUNDER_CIRCUIT_2_RELAY_FAULT:
			printDbgLevelFormat(DebugBmzIfInfo, "              Sounder Circuit 2 Relay Fault. Loop/Sector %.2s, Zone %.5s\n", &DATA[15], &DATA[17]);
			return;
		case MAINTENANCE_ALERT:
			printDbgLevelFormat(DebugBmzIfInfo, "              Maintenance Alert. Loop/Sector %.2s, Zone %.5s\n", &DATA[15], &DATA[17]);
			return;
		case FAULT_RELAY_DISABLED:
			printDbgLevel(DebugBmzIfInfo, "              Fault Relay Disabled", "Stoerungsuebertragungseinrichtung");
			return;
		case FAULT_RELAY_ENABLED:
			printDbgLevel(DebugBmzIfInfo, "              Fault Relay Enabled", "Stoerungsuebertragungseinrichtung");
			return;
		case REMOTE_FIRE_OUTPUT_TEST_END:
			FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
			return;
	}


	if (DATA[2] == 'e' && event_code == 0)
		event_code = DEVICE_ENABLED; // Zuschaltung Melder NF400

	char s_gruppe[6] = { 0 };
	char s_melder[3] = { 0 };


	switch(event_code)
	{

		case FIRE:
		case THERMAL_ALARM:
		//case 235: Backup Fire: allgemein/System falls CPU defekt
						NotifierMsg.cModus=SET_ALARM;
						MakeGruppeMelder();
						FillText();
						break;
		case DISABLED_FIRE:
		case TEST_FIRE:
		case WALK_TEST_PLANT_ALARM:
		case PRE_ALARM_TEST_DISABLEMENT:
						NotifierMsg.cModus = SET_REVISION;
						MakeGruppeMelder();
						FillText();
						break;
		case TERMINATE_TEST:
						// gibt kein Gegenstueck zu 66. Zentrale sendet aber Meldergruppe mit 130, wenn Revision fuer Gruppe beendet.
						// Dann einfach RESET_REVISION fuer Gruppe
						NotifierMsg.cModus = RESET_REVISION;
						MakeGruppeMelder();
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		// FIXME: Nur eine Systemstoerung moeglich. Wenn !strcmp(NotifierMsg.szGruppe, "00000000000"), dann wird Systemstoerung erstellt und zwar immer mit der gleichen Kombi aus Gruppe/Melder -> Nur einmalig moeglich.
		// Ist zum Beispiel der Fall, wenn das Modem abgezogen wird
		case NO_REPLY_MISSING:
		case DEVICE_CREATED:
						NotifierMsg.cModus = SET_STOERUNG;
						MakeGruppeMelder();
						FillText();

						if(!strcmp(NotifierMsg.szGruppe, "00000000000") /*&& !strcmp(NotifierMsg.szMelder, (char *)s_melder_000)*/ )//SH250716 wenn kein gueltiger Gr/Mel: Ringstoerung
						{
							if (event_code == NO_REPLY_MISSING) {
								NotifierMsg.cModus = SET_SYSTEMSTOERUNG;	//Ringstoerung = Systemstoerung(z.B. neues Geraet
							} else {
								NotifierMsg.cModus = RESET_SYSTEMSTOERUNG;
								is_delete_msg = true;
							}
							strcpy(NotifierMsg.szGruppe, "000000SDVCE");
							strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
							strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
							strcpy(NotifierMsg.szText2, "Gerät fehlt");
							fb20(NotifierMsg.szText2);
							start_text = strchr(DATA, '"');
							end_text = strchr(start_text + 1, '"');
							if (start_text && end_text) {
								memset(dbg_msg, 0, sizeof(dbg_msg));
								strncpy(dbg_msg, start_text + 1, end_text - start_text - 1);
								ReplaceUmlautNotifier(dbg_msg, dbg_msg);
								strncpy(NotifierMsg.szText3, dbg_msg, sizeof(NotifierMsg.szText3) - 1);
							} else {
								if (event_code == 5)
									printDbgLevel(DebugBmzIfInfo, "              Gerät fehlt ", "von BMZ");
								else
									printDbgLevel(DebugBmzIfInfo, "              Neues Gerät ", "von BMZ");
							}
							fb20(NotifierMsg.szText3);

						}
						break;
/* so wars von Max
		case NO_REPLY_MISSING:
		case DEVICE_CREATED:
						if (event_code == NO_REPLY_MISSING) {
							NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						} else {
					  	NotifierMsg.cModus = RESET_SYSTEMSTOERUNG;
					  	is_delete_msg = true;
						}
						strcpy(NotifierMsg.szGruppe, "000000SDVCE");
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, "Gerät fehlt");
						fb20(NotifierMsg.szText2);
						start_text = strchr(DATA, '"');
						end_text = strchr(start_text + 1, '"');
						if (start_text && end_text) {
							memset(dbg_msg, 0, sizeof(dbg_msg));
							strncpy(dbg_msg, start_text + 1, end_text - start_text - 1);
							ReplaceUmlautNotifier(dbg_msg, dbg_msg);
							strncpy(NotifierMsg.szText3, dbg_msg, sizeof(NotifierMsg.szText3) - 1);
						} else {
							if (event_code == 5)
								printDbgLevel(DebugBmzIfInfo, "Gerät fehlt ", "von BMZ");
							else
								printDbgLevel(DebugBmzIfInfo, "Neues Gerät ", "von BMZ");
						}
						fb20(NotifierMsg.szText3);
						break;
*/
		case TRANSMISSION_FAULT_WITH_LOOP_DEVICE:
//NF400: case 5: Stoerung UeE (bei DATA[22]=='M')
		case TYPE_MISMATCH_ERROR:
		case COMMAND_LOOPBACK_ERROR:
		case SENSOR_FAULT:
		//case 9: //009 kurzzeitige Effekte
		//case 12: Komm-St in Abschaltung
		case TYPE_MISMATCH_ERROR_TEST_DISABLEMENT:
		case COMMAND_LOOPBACK_ERROR_TEST_DISABLEMENT:
		case DATA_FAULT_TEST_DISABLEMENT:
		case SIMULATED_TEST_FAILURE:
		case DUPLICATE_ADDRESS:
		case MODULE_LOAD_SHORT_CIRCUIT:
		case DUPLICATE_ADDRESS_TEST_DISABLEMENT:
		case INCOMPATIBLE_OR_FAULTY_SENSOR_INSTALLED:
		case MODULE_POWER_SUPPLY_FAULT:
		case TRANSIENT_MISSING_DEVICE:
		case VIEW_SENSOR_AT_INVALID_ADDRESS:
		case OPAL_DEVICE_CONFIGURATION_FAULT:
		case LOOP_ISOLATOR_OPERATED:
		case INPUT_OPEN_CIRCUIT:
		case OUTPUT_OPEN_CIRCUIT:
		case INPUT_SHORT_CIRCUIT:
		case OUTPUT_SHORT_CIRCUIT:
		case GENERAL_DEVICE_FAULT_AT_REMOTE_PANEL:
		//case 65://PSU Stoerung	//SH250124
		//case 66://Reset Stoerung PSU	//SH250124
		case DEVICE_MAINTENANCE:
		case DEVICE_FAILED_INITIALISATION:
		case DEVICE_INTERNAL_FAULT:
		case DEVICE_CONTAMINATED:
		case DEVICE_FAILED_CALIBRATION:
		case DEVICE_INPUT_WIRING_FAULT:
		case ZONE_N_FAULT_NETWORK_ZONES_MODE:
		case ZONE_N_FAULT_PANEL_ZONES_MODE:
						NotifierMsg.cModus = SET_STOERUNG;
						MakeGruppeMelder();
						FillText();
						break;
		case PRE_ALARM:
		case FIRST_FIRE_CONDITION:
						NotifierMsg.cModus = SET_VORALARM;
						MakeGruppeMelder();
						FillText();
						break;
		case RETURN_FROM_FAULT:
		case RESTORED_AFTER_MISSING:
						NotifierMsg.cModus = RESET_STOERUNG;//SH250124
						MakeGruppeMelder();
						is_delete_msg = true;
						break;
		case DEVICE_ENABLED:
						NotifierMsg.cModus = RESET_ABSCHALTUNG;
						MakeGruppeMelder();
						is_delete_msg = true;
						break;
		case DEVICE_DISABLED:
						NotifierMsg.cModus = SET_ABSCHALTUNG;
						MakeGruppeMelder();
						FillText();
						break;
		case AUX_MODULE_ACTIVATED:
		case TECHNICAL_ALARM:
						NotifierMsg.cModus = SET_TECHALARM;
						MakeGruppeMelder();
						FillText();
						break;
		case AUX_MODULE_DEACTIVATED:
						NotifierMsg.cModus = RESET_TECHALARM;
						MakeGruppeMelder();
						is_delete_msg = true;
						break;
		//case 107://Redundant Ring FPG: IFAM	//SH250124
		//case 108://Reset Stoerung redundant Ring FPG: IFAM
		//case 257: //LOB-card: Loop CPU (zzgl. Loop-number)
		//case 273: LIb card missing(zzgl. LoopNumber)
		//case 2777: Loop end driver fault (zzgl. LoopNumber)
		case SUSPECTED_BREAK_LOOP_N:
		case LOSS_OF_ENTIRE_LOOP_N:
		case LOSS_OF_PART_OF_LOOP_N:
		case LIB_CARD_LOOP_SHORT_CIRCUIT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_stoerung_loop);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strncpy(NotifierMsg.szText2, get_s_bmz_x_loop_y(DATA[4] - '0', (DATA[15] - '0') * 10 + DATA[16] - '0'), 20);

						if (event_code == SUSPECTED_BREAK_LOOP_N)
							strcpy(NotifierMsg.szText3, get_s_unterbrechung());
						else if (event_code == LOSS_OF_ENTIRE_LOOP_N)
							strcpy(NotifierMsg.szText3, get_s_komplettausfall());
						else if (event_code == LOSS_OF_PART_OF_LOOP_N)
							strcpy(NotifierMsg.szText3, get_s_teilausfall());
						else if (event_code == LIB_CARD_LOOP_SHORT_CIRCUIT)
							strcpy(NotifierMsg.szText3,  s_kurzschluss[currentLanguage]);

						fb20(NotifierMsg.szText2);
						fb20(NotifierMsg.szText3);
						break;
		case ZONE_N_ENABLED:
						NotifierMsg.cModus = RESET_ABSCHALTUNG;
						MakeGruppeMelder();
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		case ZONE_N_DISABLED:
						NotifierMsg.cModus = SET_ABSCHALTUNG;
						MakeGruppeMelder();
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						FillText();
						break;
		case BATTERY_FAILURE:
		case BATTERY_LOW_VOLTAGE:
		case LOOP_BOOSTER_MODULE_FAULT:
		case POWERED_OFF_DUE_TO_LOW_BATTERY:
		case BATTERY_WIRING_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_stoerung_batterie);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, (char *)s_batterie[currentLanguage]);
						fb20(NotifierMsg.szText2);
						break;
		case MAINS_PSU_FAILURE:
		case PSU_CHARGER_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_stoerung_netz);		//Netzstoerung wird erkannt aber erst bei BMZr zurückgesetzt!!
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, (char *)s_netz[currentLanguage]);
						fb20(NotifierMsg.szText2);
						break;
		case RS232_LINK_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_stoerung_schnittstelle);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, (char *)s_schnittstelle[currentLanguage]);
						fb20(NotifierMsg.szText2);
						break;
		case SOUNDER_CIRCUIT_2_SHORT_CIRCUIT_FAULT:
		case SOUNDER_CIRCUIT_1_SHORT_CIRCUIT_FAULT:
		case SOUNDER_CIRCUIT_2_OPEN_CIRCUIT_FAULT:
		case SOUNDER_CIRCUIT_1_OPEN_CIRCUIT_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));

						if (event_code == SOUNDER_CIRCUIT_2_SHORT_CIRCUIT_FAULT || event_code == SOUNDER_CIRCUIT_2_OPEN_CIRCUIT_FAULT) {
							strcpy(NotifierMsg.szGruppe, get_s_gruppe_stoerung_uee(2));
							strcpy(NotifierMsg.szText2, get_s_uebertragungseinheit(2));
						} else {
							strcpy(NotifierMsg.szGruppe, get_s_gruppe_stoerung_uee(1));
							strcpy(NotifierMsg.szText2, get_s_uebertragungseinheit(1));
						}

						if (event_code == SOUNDER_CIRCUIT_2_SHORT_CIRCUIT_FAULT || event_code == SOUNDER_CIRCUIT_1_SHORT_CIRCUIT_FAULT)
							strcpy(NotifierMsg.szText3, s_kurzschluss[currentLanguage]);
						else
							strcpy(NotifierMsg.szText3, s_drahtbruch[currentLanguage]);

						fb20(NotifierMsg.szText2);
						fb20(NotifierMsg.szText3);
						break;
		case EARTH_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_stoerung_erde);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, get_s_erdschluss());
						fb20(NotifierMsg.szText2);
						break;
		case EXTINGUISHING_SYSTEM_EXTERNAL_FAULT:
						NotifierMsg.cModus = SET_SYSTEMSTOERUNG;
						strncpy(s_gruppe, &DATA[17], 5);
						strcpy(NotifierMsg.szGruppe, get_s_gruppe_stoerung_loescheinrichtung(strtoul(s_gruppe, NULL, 10)));
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						strcpy(NotifierMsg.szText1, get_s_stoerung(LEN_21, BMZSTOERUNG));
						strcpy(NotifierMsg.szText2, get_s_loescheinrichtung());
						strncpy(s_melder, &DATA[15], 2);
						sprintf(NotifierMsg.szText3, "%i/%i", strtoul(s_gruppe, NULL, 10), strtoul(s_melder, NULL, 10));
						fb20(NotifierMsg.szText3);
						break;
		//case 387: //RAS fehler
		//case 388: //RAS FehlerLuftdurchsatz
		//case 389: //FAAST Konfigurierbarer Fehler
		//case 319 Panel Key stuck - was heißt das??

		//Akustik
		//case 131://silence sounders sector/panel
		//case 154://general silence sounders master/slave network
		//case 155://general mute internal Sounders master /slave network = akustik stumm
		//case 157://resound sounders
		case SOUNDERS_DISABLED:
		case SOUNDERS_DISABLED_IN_ZONE_N:
						FBFLed2Arr(LED_Akustik, tLED_ON);
						NotifierMsg.cModus = SET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						fb20(NotifierMsg.szText1);
						strncpy(&NotifierMsg.szText1[9], get_s_abschaltung(LEN_12),11);
						strcpy(NotifierMsg.szText2, (char *)s_akustik[currentLanguage]);
						fb20(NotifierMsg.szText2);
						break;
		case SOUNDERS_ENABLED:
		case SOUNDERS_ENABLED_IN_ZONE_N:
						FBFLed2Arr(LED_Akustik, tLED_OFF);
						NotifierMsg.cModus = RESET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_abschaltung_akustik);//SH241113
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		//UeE
		case REMOTE_FIRE_OUTPUT_DISABLED:
		//case 177://remote fire output deactivated(VdS)
						FBFLed2Arr(LED_UE_Ab, tLED_ON);
						//FBFLed2Arr(LED_UE_Ausg, tLED_OFF);
						NotifierMsg.cModus = SET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, get_s_gruppe_abschaltung_uee(0));
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						fb20(NotifierMsg.szText1);
						strncpy(&NotifierMsg.szText1[9], get_s_abschaltung(LEN_12), 11);
						strcpy(NotifierMsg.szText2, get_s_uebertragungseinheit(-1));
						fb20(NotifierMsg.szText2);
						break;
		case REMOTE_FIRE_OUTPUT_ENABLED:
						FBFLed2Arr(LED_UE_Ab, tLED_OFF);
						NotifierMsg.cModus = RESET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, get_s_gruppe_abschaltung_uee(0));
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		//BFS
		case CONTROL_OUTPUTS_DISABLED:
		case CONTROL_OUTPUTS_DISABLED_IN_ZONE_N:
						NotifierMsg.cModus = SET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, s_gruppe_abschaltung_steuergruppe);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						fb20(NotifierMsg.szText1);
						memset(szTemp, 0, sizeof(szTemp));
						strncpy(szTemp, &DATA[17], sizeof(szTemp) - 1);
						strncpy(&NotifierMsg.szText1[9], get_s_abschaltung(LEN_12), 11);
						strcpy(NotifierMsg.szText2, get_s_steuergruppe(strtoul(szTemp, 0, 10)));
						fb20(NotifierMsg.szText2);
						break;
		case CONTROL_OUTPUTS_ENABLED:
		case CONTROL_OUTPUTS_ENABLED_IN_ZONE_N:
						NotifierMsg.cModus = RESET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, s_gruppe_abschaltung_steuergruppe);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		case FIRE_CONTROL_DEVICES_DISABLED:
		case SST_DEVICES_DISABLED:
						FBFLed2Arr(LED_Brandfall, tLED_ON);
						NotifierMsg.cModus = SET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						fb20(NotifierMsg.szText1);
						strncpy(&NotifierMsg.szText1[9], get_s_abschaltung(LEN_12), 11);
						strcpy(NotifierMsg.szText2, get_s_brandfallsteuerung(-1));
						fb20(NotifierMsg.szText2);
						break;
		case FIRE_CONTROL_DEVICES_ENABLED:
		case SST_DEVICES_ENABLED:
						FBFLed2Arr(LED_Brandfall, tLED_OFF);
						NotifierMsg.cModus = RESET_SYSTEMABSCHALTUNG;
						strcpy(NotifierMsg.szGruppe, s_gruppe_abschaltung_brandfallsteuerung);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						is_delete_msg = true;
						break;
		case GENERAL_NON_DEVICE_FAULT_AT_REMOTE_PANEL:
						NotifierMsg.cModus=SET_SYSTEMSTOERUNG;
						strcpy(NotifierMsg.szGruppe, (char *)s_gruppe_sammelstoerung);
						strcpy(NotifierMsg.szMelder, (char *)s_melder_000);
						fb20(NotifierMsg.szText1);
						strncpy(&NotifierMsg.szText1[9], get_s_stoerung(LEN_12, BMZSTOERUNG), 11);
						strcpy(NotifierMsg.szText2, s_sammelstoerung[currentLanguage]);
						fb20(NotifierMsg.szText2);
						strcpy(NotifierMsg.szText3, "gen. n. device fault");
						fb20(NotifierMsg.szText3);
						printDbgLevel(DebugBmzIfInfo, "              General non device fault at remote panel ", "placeholder for otherwise unspecified fault");
						break;
		//case 138://evacuate
		//case 163://Over-ride sounder/investigation delays
		//case 187://'SST' devices disabled(VdS)
		//case 188://'SST' devicesenabled(VdS)
		//case 442://'SST' devices test start
		//case 443://'SST' devices test end

		default:
						printDbgLevelInt(DebugBmzIfWarning, "              Unbekannter Eventcode ", event_code, 3);
						return;
	}

	if (DATA[2] == 'e')		// NF400 Loeschmeldung: e statt E
		is_delete_msg = true;

	ReadUhrzeit(MESSAGE_TIME);//DatumZeit aus Datagramm
	if (is_delete_msg)
		MsgDelete(NotifierMsg, sSrcBmz);
	else
		MsgAdd(NotifierMsg, sSrcBmz);

	InitMsg(&NotifierMsg);
}
//-----------------------------------------------------------------------
void MakeGruppeMelder(void)
{
	strncpy(&NotifierMsg.szGruppe[0],"000000",6);
	strncpy((char *)&NotifierMsg.szGruppe[6],(char *)&DATA[17],5);//DATA[17...21] Zone=Gruppe 5stellig
	strncpy(&NotifierMsg.szMelder[0],"0",1);
	strncpy((char *)&NotifierMsg.szMelder[1],(char *)&DATA[33],2);//DATA[33-34] ReferenceNumber=Melder	3stellig
}
//-----------------------------------------------------------------------
void FillText(void)
{
	char Meldertext[33], Gruppentext[33];//je max 32Zeichen
	char converted_Meldertext[33], converted_Gruppentext[33];
	memset(Meldertext,0,sizeof(Meldertext));
	memset(Gruppentext,0,sizeof(Gruppentext));
	memset(converted_Meldertext,0,sizeof(converted_Meldertext));
	memset(converted_Gruppentext,0,sizeof(converted_Gruppentext));

	//GetLinie5(&NF3000Msg);
	//GetMelder5_2(&NF3000Msg);//immer mit fehrender Null?!
	Format5_2(&NotifierMsg);
	fb20(NotifierMsg.szText1);
	switch(NotifierMsg.cModus)
		{
			case SET_ALARM					:
				strncpy(&NotifierMsg.szText1[9],(char *)s_feuer_12[currentLanguage],11);
				break;
			case SET_REVISION					:
				//strncpy(&NF3000Msg.szText1[9],"Alarm in AB",11);//Alarm in Abschaltung	CK161123
				strncpy(&NotifierMsg.szText1[9],(char *)s_revision_12[currentLanguage],11);//SH210511 hinzu fuer normale Version - dieses case fehlte ganz
				break;				
			case SET_VORALARM				:
				strncpy(&NotifierMsg.szText1[9],(char *)s_voralarm_12[currentLanguage],11);
				break;	
			case SET_STOERUNG				:	
				strncpy(&NotifierMsg.szText1[9],get_s_stoerung(LEN_12, BMZSTOERUNG),11);
				break;
			case SET_ABSCHALTUNG	:	
				strncpy(&NotifierMsg.szText1[9],get_s_abschaltung(LEN_12),11);
				break;	
			case SET_TECHALARM	:	
				strncpy(&NotifierMsg.szText1[9],(char *)s_techalarm_12[currentLanguage],11);//SH220525
				break;	
		}				

	char *start_text = strchr(DATA, '"');
	if (start_text != NULL && start_text[1] != '"') {
		char *end_text = strchr(start_text + 1, '"');
		if (end_text != NULL) {
			char *trennzeichen = strchr(start_text, 0xFE);
			if (trennzeichen == NULL || trennzeichen > end_text)
				trennzeichen = end_text;

			strncpy(Meldertext, start_text + 1, trennzeichen - start_text - 1);
			if (trennzeichen != end_text)
				strncpy(Gruppentext, trennzeichen + 1, end_text - trennzeichen - 1);

			// FIXME: Nur Gruppentext ist auch moeglich
			ReplaceUmlautNotifier(converted_Meldertext, Meldertext);
			ReplaceUmlautNotifier(converted_Gruppentext, Gruppentext);

			printDbgLevel(DebugBmzIfInfo, "              converted_Meldertext ", converted_Meldertext);
			if (trennzeichen != end_text)
				printDbgLevel(DebugBmzIfInfo, "              converted_Gruppentext ", converted_Gruppentext);

			//if (sysconpro_config.TexteNurInZeile2()) {  SH261029 immer "Neuer Standard"
				strncpy(NotifierMsg.szText2, converted_Meldertext, 20);
				if( (strlen(converted_Gruppentext)<2) && (strlen(converted_Meldertext)>20) )//kaum/kein Gruppentext: Zeile mit weiteren Meldertext fuellen
					strncpy(converted_Gruppentext, &converted_Meldertext[20], 20);
				strncpy(NotifierMsg.szText3, converted_Gruppentext, 20);
		/* SH261029 raus "Neuer Standard
			} else {
				if (NotifierMsg.cModus == SET_ALARM) {
					strncpy(&NotifierMsg.szText1[9], converted_Meldertext, 11);
					if (strlen(converted_Meldertext) > 11)
						strncpy(NotifierMsg.szText2, converted_Meldertext + 11, 20);
					strncpy(NotifierMsg.szText3, converted_Gruppentext, 20);
				} else {
					strncpy(NotifierMsg.szText2, converted_Meldertext, 20);
					strncpy(NotifierMsg.szText3, converted_Gruppentext, 20);
				}
			}
		*/
		}
	}
	fb20(NotifierMsg.szText1);
	fb20(NotifierMsg.szText2);
	fb20(NotifierMsg.szText3);
}
//-----------------------------------------------------------------------
void ReadUhrzeit(time_type_t time_type)//true=aus >IE...=event | false = >IF0 = Statusdatagramm
{
	/*
	         hhmmss
	>IE0000500206060100001S360300000002"Im KellerþHallodri"7A<\r><\n> //Msg ohne Datum
	          1         2         3         4         5         6         7         8
	012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789
	>IF0 00 00000000000000000000 2022-04-03 00:57:22 02/255 00/0 0506D  30011A 00000CB<\r><\n>
	>IF0 00 00000000000000000000 2024-11-18 19:05:32 02/255 00/0 0309D  10010A 00000D3<\r><\n>

	->2Loops genutzt
	->FW BMZ: 05.06
	->Protokoll RS232: 11A
	*/
	//                    01234567890123456789
	char szBmzTime[20] = "01.01.1970 00:00:00";
	tmUnix_t uxTimestamp=0;

	//Tag
	if(time_type == MESSAGE_TIME) //	Timestamp Message
	{
		sprintf(szBmzTime, "%02d.%02d.%04d %.2s:%.2s:%.2s"
				, current_time.tm_mday, current_time.tm_mon + 1, current_time.tm_year + 1900, &DATA[9], &DATA[11], &DATA[13]);
		NotifierMsg.TimeStamp = GetUxTimeFromStr(szBmzTime);
	}
	else//Zeitsync
	{
		sprintf(szBmzTime, "%.2s.%.2s.%.4s %.2s:%.2s:%.2s", &DATA[37], &DATA[34], &DATA[29], &DATA[40], &DATA[43], &DATA[46]);
		uxTimestamp = GetUxTimeFromStr(szBmzTime);
		SetTimeFromBMZ(uxTimestamp);
	}

	printDbgLevel(DebugBmzIfInfo, "              szBmzTime ", szBmzTime);
}

bool is_crc_okay() {
	// CRC ignorieren bis klar ist ob Vollduplex oder Halbduplex
	if (communication_type == NOT_YET_DECIDED)
		return true;

	uint8_t s_crc[5] = {0};
	if (communication_type == HALF_DUPLEX) {
		uint16_t crc_read;
		uint16_t crc_calc = 0;
		memcpy(s_crc, &DATA[nCount - 5], 4);
		crc_read = strtol((char *)s_crc, NULL, 16);
		crc_calc = get_CRC16_MODEM((uint8_t *)(&DATA[1]), nCount - 6);

		if (crc_calc == crc_read) {
			printDbgLevel(DebugBmzIfInfo, "              CRC-Berechnung (Halbduplex) ", "okay");
			return true;
		} else {
			printDbgLevelFormat(DebugError, "              CRC-Berechnung (Halbduplex). Gelesen: %04X, Berechnet: %04X\n", crc_read, crc_calc);
			return false;
		}
	} else {
		uint8_t crc_read;
		uint8_t crc_calc = 0;
		memcpy(s_crc, &DATA[nCount - 3], 2);
		crc_read = strtol((char *)s_crc, NULL, 16);
		for (int i = 1; i < nCount - 3; i++)
			crc_calc += DATA[i];

		if (crc_calc == crc_read) {
			printDbgLevel(DebugBmzIfInfo, "              CRC-Berechnung (Vollduplex) ", "okay");
			return true;
		} else {
			printDbgLevelFormat(DebugError, "              CRC-Berechnung (Vollduplex). Gelesen: %02X, Berechnet: %02X\n", crc_read, crc_calc);
			return false;
		}
	}
}

void ResetDatagramm(void)
{
	printDbgLevel(DebugBmzIfInfo, "              ResetDatagramm ", "aufgerufen");
	memset(DATA,0,sizeof(DATA));								//Buffer leeren
	nCount=0;
}

void ReplaceUmlautNotifier(char *s_out, char *s_in)//Umlaute BMZ-> ANSI
{
	int in_idx;
	int out_idx = 0;

	bool is_utf8_character = false;

	for(in_idx = 0; in_idx < strlen(s_in); in_idx++)
	{
		// Achtung: Hier wird eine Eigentuemlichkeit vom TPP-Protokoll (oder ein Fehler von Notifier?) behandelt.
		// Bei der Inspire (Protokoll-Version 11A) werden Umlaute als zwei Bytes kodiert. Bei den NF-Zentralen
		// (Protokoll-Version auch 11A) werden Umlaute als ein Byte kodiert. Jetzt werden Zeichen, die als 1-Byte-Umlaute
		// erkannt werden, einfach umgewandelt. Das hat zur Folge, dass diese Zeichen nicht mehr korrekt dargestellt werden,
		// wenn sie von der Inspire kommen und als diese Zeichen dargestellt werden sollen (ASCII 0x8E, 0x99, 0x9A, 0x84, 0x94, 0x81, 0xE1).
		if (s_in[in_idx] == 0x8E && !is_utf8_character) {
			s_out[out_idx++] = 'Ä';
		} else if (s_in[in_idx] == 0x99 && !is_utf8_character) {
			s_out[out_idx++] = 'Ö';
		} else if (s_in[in_idx] == 0x9A && !is_utf8_character) {
			s_out[out_idx++] = 'Ü';
		} else if (s_in[in_idx] == 0x84 && !is_utf8_character) {
			s_out[out_idx++] = 0xE4;		// 'ä'
		} else if (s_in[in_idx] == 0x94 && !is_utf8_character) {
			s_out[out_idx++] = 0xF6;		// 'ö'
		} else if (s_in[in_idx] == 0x81 && !is_utf8_character) {
			s_out[out_idx++] = 0xFC;		// 'ü'
		} else if (s_in[in_idx] == 0xE1 && !is_utf8_character) {
			s_out[out_idx++] = 'ß';
		// UTF-8 von 0xC2 0x80 bis 0xC2 0xBF.
		// 0xC2 0xA0 ... 0xC2 0xBF entspricht bei uns 0xA0 ... 0xBF. Deshalb erstes Zeichen ignorieren und zweites
		// einfach uebernehmen. Annahme: Steuerzeichen 0xC2 0x80 ... 0xC2 ... 0x9F werden nicht gesendet.
		} else if (s_in[in_idx] == 0xC2) {
			is_utf8_character = true;
			in_idx++;
			continue;
		// UTF-8 von 0xC3 0x80 bis 0xC3 0xBF.
		// Bei uns liegt das entsprechende Zeichen auf (0x80 ... 0xBF) + 0x40.
		} else if (s_in[in_idx] == 0xC3) {
			is_utf8_character = true;
			continue;
		} else if (s_in[in_idx] == 0xE2) {
			in_idx += 2;		// 3 Bytes UTF-8-Zeichen (z.B. Eurozeichen). Zu aufwendig, um sie zu behandeln.
			continue;
		// Das ist das zweite Byte eines UTF-8-Zeichens
		} else if (is_utf8_character) {
			// s. oben
			if (s_in[in_idx - 1] == 0xC2) {
				s_out[out_idx] = s_in[in_idx];
				out_idx++;
			// s. oben
			} else if (s_in[in_idx - 1] == 0xC3) {
				if (s_in[in_idx] >= 0x80 && s_in[in_idx] <= 0xBF) {
					s_out[out_idx] = s_in[in_idx] + 0x40;
					out_idx++;
				} else {
					printDbgLevelFormat(DebugError, "Unerwartetes Zeichen: %02X %02X\n", s_in[in_idx - 1], s_in[in_idx]);
				}
			} else {
				printDbgLevelFormat(DebugError, "Unerwartetes Zeichen: %02X %02X\n", s_in[in_idx - 1], s_in[in_idx]);
			}
			is_utf8_character = false;
		// normales Zeichen. Einfach uebernehmen
		} else {
			s_out[out_idx] = s_in[in_idx];
			out_idx++;
		}
	}
}
//***********************************************************************************************************************************************
uint8_t ProcessTasteFBF(void)//Protokollversion ab 11?
{
	static int zone_iterator = 0;

	uint8_t OutElement;
	uint8_t OutState;

	if ((ToSendFlag & SEND_CMD) || (WaitForAck.RepeatCount != 0) || (pSendString != NULL))//nochwas anderes zu senden: Taste noch nicht abholen
	{
		printDbgLevelFormat(DebugError, "ERROR busy Btn: ToSendFlag %i, RepeatCount %i, %s\n", ToSendFlag, WaitForAck.RepeatCount, pSendString != NULL ? "Ptr": "");
	}
	else if(last_button != 0)
	{
		printDbgLevelFormat(DebugError, "ERROR ", "noch alter Button. Eventcode %i\n", last_button);
	}
	else if (NewFBF4BMZ(&OutElement, &OutState))
	{
		memset(str_event_buffer, 0, sizeof(str_event_buffer));
		switch (OutElement)
		{
			case Taste_Brandfall:
													if (OutState == T_DOWN) {
														// Senden mit Gruppe Melder 1, Gruppe 0
														get_panel_system_event_msg(LOCAL_PANEL, FIRE_CONTROL_DEVICES_DISABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = FIRE_CONTROL_DEVICES_DISABLED;
													} else {
														get_panel_system_event_msg(LOCAL_PANEL, FIRE_CONTROL_DEVICES_ENABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = FIRE_CONTROL_DEVICES_ENABLED;
													}
													return true;
			case Taste_UE_Ab:
													if (OutState == T_DOWN) {
														get_panel_system_event_msg(LOCAL_PANEL, REMOTE_FIRE_OUTPUT_DISABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = REMOTE_FIRE_OUTPUT_DISABLED;
													} else {
														get_panel_system_event_msg(LOCAL_PANEL, REMOTE_FIRE_OUTPUT_ENABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = REMOTE_FIRE_OUTPUT_ENABLED;
													}
													return true;
			case Taste_UE_Pruefen:
													if (OutState == T_DOWN) {
														printDbgLevelInt(DebugBmzIfInfo, "SENDE REMOTE_FIRE_OUTPUT_TEST mit zone_iterator ", zone_iterator, 0);
														get_panel_system_event_msg(LOCAL_PANEL, REMOTE_FIRE_OUTPUT_TEST, current_time, NO_LOOP, zone_iterator);
														zone_iterator++;
														last_button = REMOTE_FIRE_OUTPUT_TEST;
														return true;
													}
													break;		// FIXME geht noch nicht, da UE pruefen unklar
			case Taste_Akustik:
													if (OutState == T_DOWN) {
														get_panel_system_event_msg(LOCAL_PANEL, SOUNDERS_DISABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = SOUNDERS_DISABLED;
													} else {
														get_panel_system_event_msg(LOCAL_PANEL, SOUNDERS_ENABLED, current_time, NO_LOOP, NO_ZONE);
														last_button = SOUNDERS_ENABLED;
													}
													return true;
			//case Akustik Stumm: ButtonEC=131;
			//case Akustik reaktivieren: ButtonEC=157;
			case Taste_BMZ_Rueck:
													if (OutState == T_DOWN) {
														get_panel_system_event_msg(LOCAL_PANEL, SYSTEM_RESET, current_time, NO_LOOP, NO_ZONE);
														last_button = SYSTEM_RESET;
														return true;
													}
													//else: loslassen nix tun
													break;
			case Taste_Summer_Ab:
													if (sysconpro_config.SummerAbZurBMZSenden() && OutState == T_DOWN) {
														get_panel_system_event_msg(LOCAL_PANEL, MUTE_INTERNAL_BUZZER, current_time, NO_LOOP, NO_ZONE);
														last_button = MUTE_INTERNAL_BUZZER;
														return true;
													}
													summer_pressed();//SH250821 lokal
													break;
			default							:
													printDbgLevelFormat(DebugBmzIfWarning, "Unbekannte Taste %i, Status %i\n", OutElement, OutState);
													break;
		}
	}//NewFBF4BMZ
	return false;
}


void StartSendCmd(send_flag_t SendFlag)//darf immer nur ein Bit gesetzt!
{
	if (!has_received_information_message) {
		//printDbgLevel(DebugBmzIfInfo, "Sende info request ", "fuer Protokollinformation ");
		SendFlag = SEND_INFOREQUEST;
		HB_TimeTick = 0;
	}

	//HB_TimeTick=0; als HB zaehlt: StatusRequest, InformationRequest, Event(Tasten), ACK -> Timeout BMZ: 1min
	switch (SendFlag)//immer nur ein Bit gestzt
	{
		case SEND_NAK:
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "NAK");
			pSendString=Str_NAK;
			break;
		case SEND_ACK:
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "ACK");
			pSendString=Str_ACK;
			HB_TimeTick=0;
			break;
		case SEND_CMD:
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "CMD");
			pSendString=str_event_buffer;		// str_event_buffer schon gefuellt in ProcessTasteFBF
			HB_TimeTick=0;
			break;
		case SEND_HB :
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "HB");
			pSendString=Str_HB;
			HB_TimeTick=0;
			break;
		case SEND_INFOREQUEST:
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "INFOREQUEST");
			pSendString = Str_INFOREQUEST;
			HB_TimeTick=0;
			break;
		case SEND_POWER_RESTART:
			printDbgLevel(DebugBmzIfInfo, "\n§ StartSendCmd ", "POWER_RESTART");
			pSendString = get_panel_system_event_msg(LOCAL_PANEL, POWER_RESTART, current_time, NO_LOOP, NO_ZONE);
			HB_TimeTick=0;
			break;
		default:
			printDbgLevelFormat(DebugError, "\n§ Fehler in StartSendCmd: Unbekannte SendFlag %04X\n", SendFlag);
			pSendString= NULL;
			break;
	}
	ReStartTimer(m_Timer_Send);//in 10ms gehts los
	ToSendFlag &= ~SendFlag;//dieses nun abgearbeitet
	HB_TimeTick=0;


	if ((SendFlag != SEND_ACK) && (SendFlag != SEND_NAK)) //CMD/HB an BMZ: auf entsprechende(!) Antwort warten
	{
		//CMD an BMZ:
		//pSendString schon oben gesetzt
		WaitForAck.WaitForCmd=SendFlag;
		WaitForAck.WaitTime = 0;				//Sekunden=0
		if(WaitForAck.RepeatCount)//dies ist eine Wiederholung
		{
			if(WaitForAck.WaitForCmd != SendFlag)//warte auf andere Antwort?
				printDbgLevelFormat(DebugError, "              ERROR WaitForCmd %i ungleich SendFlag %i\n", WaitForAck.WaitForCmd, SendFlag);

			WaitForAck.RepeatCount++;				//Sendeversuche++
			if(WaitForAck.RepeatCount > MAXREPEAT) //zu oft wiederholt: abbrechen
			{
				printDbgLevelFormat(DebugError, "              ERROR Abbruch Repeat: %i\n", WaitForAck.RepeatCount);
				//ToSendFlag Bit bereits geloescht bei senden
				ToSendFlag |= SEND_HB;//HB: wenn das nich klappt nix anderes versuchen

				//Spaeter nochmal: ?
				if(WaitForAck.WaitForCmd == SEND_CMD) //Taste Abbruch
				{
					if (NakCount > 4)//Abbruch weil nur NAK = aussichtslos
						last_button = NO_EVENT;
					else//weil timeout =Unterbrechung =nicht aussichtslos
						printDbgLevelFormat(DebugBmzIfWarning, "              SPAETER Button %i\n", last_button);
				}
				if (WaitForAck.WaitForCmd == SEND_INFOREQUEST)//sobald HBOK wieder probiern
					ToSendFlag |= SEND_INFOREQUEST;
				SendCmdStop();//Abbruch
				//Hinweis: wenn Abbruch weil Timeout antwort koennte man nochmal versuchen(kurze LtgStoe?) Wenn Abbruch weil 5x NAK = aussichtslos
			}
			//else weiter... pSendString wird gleich wiederholt
		}
		else//Neuer befehl
		{
			//printDbgLevel(DebugBmzIfInfo, "              Senden ", "CMD neu");
			WaitForAck.RepeatCount=1;				//1.Sendeversuch
		}
		if (communication_type == HALF_DUPLEX)	printDbgLevelFormat(DebugBmzIfInfo, "              Sende(HD): %s\n", pSendString);//SH260421
		else 																		printDbgLevelFormat(DebugBmzIfInfo, "              Sende(VD): %s\n", pSendString);//SH260421
	}
	//else ACK/NAK nicht wiederholen
}

void SendCmdStop(void)//gesendeter Befehl ACK oder Abbruch
{
	WaitForAck.RepeatCount=0;				//1.Sendeversuch
	WaitForAck.WaitTime = 0;				//Sekunden=0
	WaitForAck.WaitForCmd = SEND_NOTHING;				//Befehl sichern falls wiederholen
	pSendString=NULL;
}

void AuswertStatusWord(uint16_t StWrd1,uint16_t StWrd2,uint16_t StWrd3)
{
	//BFS ab fehlt, Löschanlage ausgel. unsicher - oder BFS?? TODO FIXME
	static uint16_t StWrd1_old=0, StWrd2_old=0, StWrd3_old=0;//alte StatusWords
	uint16_t AddBit=0, LessBit=0;//nur 1Bit gesetzt: dieses bit ist neu/nicht mehr gesetzt
	uint8_t i=0;//Bbitzaehler

	debug_status_words(StWrd1, StWrd1_old, StWrd2, StWrd2_old, StWrd3, StWrd3_old);

	if(StWrd1_old != StWrd1)//dieses Statusword ist anders
	{
		AddBit = StWrd1 & ~StWrd1_old;		//neue Bits
		LessBit = StWrd1_old & ~StWrd1;		//nicht mehr gesetzte Bits

		for (i = 0; i < 16; i++)//Low->Hi Bitaenderung suchen
		{
			switch(AddBit & (0x1 << i))
			{
				case 0x0000: /*nix*/ break;
				case 0x0001: /*Alarm-LED=ON*/ break;
				case 0x0002: /*Voralarm-LED=ON*/ break;
				//case 0x0200: FBFLed2Arr(LED_Alarmierung, tLED_OFF); break;//Akustik stumm
				case 0x0400: FBFLed2Arr(LED_Akustik, tLED_ON); break;
				case 0x2000: FBFLed2Arr(LED_UE_Ab, tLED_ON); break;
			}

			switch(LessBit & (0x1 << i))
			{
				case 0x0000: /*nix*/ break;
				case 0x0001: /*Alarm-LED=OFF*/ break;
				case 0x0002: /*Voralarm-LED=OFF*/ break;
				//case 0x0200: FBFLed2Arr(LED_Alarmierung, tLED_ON); StWrd_old |= 0x0400; break;//Akustik stumm
				case 0x0400: FBFLed2Arr(LED_Akustik, tLED_OFF); break;
				case 0x2000: FBFLed2Arr(LED_UE_Ab, tLED_OFF); break;
			}
		}
		StWrd1_old |= AddBit;//abgearbeitet
		StWrd1_old &= ~LessBit;//abgearbeitet
	}

		if(StWrd2_old != StWrd2)//dieses Statusword ist anders
		{
			AddBit = StWrd2 & ~StWrd2_old;		//neue Bits
			LessBit = StWrd2_old & ~StWrd2;		//nicht mehr gesetzte Bits

			for(i=0;i<16;i++)//Low->Hi Bitaenderung suchen
			{
				switch(AddBit & (0x1 << i))
				{
					case 0x0000: /*nix*/ break;
					case 0x0001: FBFTaste2Arr(Taste_Summer_Ab, T_DOWN); summer_pressed(); break;//SH260421 Summer ab von BMZ: fuer alle und lokal
					case 0x0040: FBFLed2Arr(LED_UE_Ausg, tLED_ON); break;//UeE ausgel
					case 0x0080: FBFLed2Arr(LED_LoeschAnlage, tLED_ON); break;//Loeschanlage ausgel
				}
				switch(LessBit & (0x1 << i))
				{
					case 0x0000: /*nix*/ break;
					case 0x0001: /*Summer BMZ wieder an*/ break;
					case 0x0040: FBFLed2Arr(LED_UE_Ausg, tLED_OFF); break;//UeE ausgel
					case 0x0080: FBFLed2Arr(LED_LoeschAnlage, tLED_OFF); break;//Loeschanlage ausgel
				}
			}
			StWrd2_old |= AddBit;
			StWrd2_old &= ~LessBit;//abgearbeitet
		}

		if(StWrd3_old != StWrd3)//dieses Statusword ist anders
		{
			AddBit = StWrd3 & ~StWrd3_old;		//neue Bits
			LessBit = StWrd3_old & ~StWrd3;		//nicht mehr gesetzte Bits

			for(i=0;i<16;i++)//Low->Hi Bitaenderung suchen
			{
				switch(AddBit & (0x1 << i))
				{
					case 0x0000: /*nix*/ break;
					//case 0x0001: FBFLed2Arr(LED_UE_Ab, tLED_ON); break;//Stoerungsweiterleit
				}
				switch(LessBit & (0x1 << i))
				{
					case 0x0000: /*nix*/ break;
				//case 0x0001: FBFLed2Arr(LED_UE_Ab, tLED_OFF); break;//Stoerungsweiterleit
				}
			}

			StWrd3_old &= ~LessBit;//abgearbeitet
			StWrd3_old |= AddBit;//abgearbeitet
		}


}

char *get_panel_system_event_msg(uint8_t panel_number, t_event event_code, tm_t time, uint8_t loop, uint16_t zone_sector) {
	// >IE pp eee d hh mm ss ll zzzzz \r
	memset(str_event_buffer, 0, sizeof(str_event_buffer));

	snprintf(str_event_buffer, sizeof(str_event_buffer), ">IE%02u%03u%1u%02u%02u%02u%02u%05u",
           panel_number, event_code, time.tm_wday, time.tm_hour, time.tm_min, time.tm_sec,
           loop, zone_sector);

	uint8_t s_crc[5] = {0};
	uint16_t crc;
	if (communication_type == HALF_DUPLEX) {
		crc = get_CRC16_MODEM((uint8_t *)(&str_event_buffer[1]), 21);
		snprintf((char *)s_crc, sizeof(s_crc), "%04X", crc);
	}

	strcat(str_event_buffer, (char *)s_crc);
	strcat(str_event_buffer, "\r");

  return str_event_buffer;
}

// Sensor/Module related Ext -> Panel
//                       1   2   3   4   5   6   7   8   9   10  11  12  13  14  15  16  17  18  19  20  21  22  23  24  25   26   27  28
// PROT 11                          PANELAD EVENTCODE   d   hours   minutes seconds Loop    ZONE                S/M ADDR     CR
// PORT 13                          PANELAD EVENTCODE   d   hours   minutes seconds Loop    ZONE                S/M ADDR     SUBADDR  CR  (Subaddr 0 fuer nicht valides Feld)
//char Str_BUTTON[26]	={'>','I','E','0','0','1','2','9','1','1','2','3','0','5','9','0','0','0','0','0','0','0','3','F','\r','\0'};//Befehle an BMZ

char *get_sensor_module_event_msg(uint8_t panel_number, t_event event_code, tm_t time, uint8_t loop
		, uint16_t zone_sector, t_event_source source, uint8_t address, uint8_t subaddress) {
	memset (str_event_buffer, 0, sizeof(str_event_buffer));

	//                                                       pnl evt d  h   m   s   loo zon sr adr
	snprintf(str_event_buffer, sizeof(str_event_buffer), ">IE%02u%03u%1u%02u%02u%02u%02u%05u%c%02u",
					 panel_number, event_code, time.tm_wday, time.tm_hour, time.tm_min, time.tm_sec,
					 loop, zone_sector, source, address);

	if (Panel.ProtocolVersion >= PROT_12) {
		sprintf(&str_event_buffer[strlen(str_event_buffer)], "%02u", subaddress);
	}

	char s_crc[5] = {0};
	uint16_t crc;
	if (communication_type == HALF_DUPLEX) {
		crc = get_CRC16_MODEM((uint8_t *)(&str_event_buffer[1]), strlen(str_event_buffer) - 1);
		snprintf(s_crc, sizeof(s_crc), "%04X", crc);
	}

	strcat(str_event_buffer, s_crc);
	strcat(str_event_buffer, "\r");

	return str_event_buffer;
}


#endif//ifdef BMZ_
