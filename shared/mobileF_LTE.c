/*
 * xbee.c
 *
 *  Created on: 11.01.2023
 *      Author: max.schleifer
 */

//#include <mobileF_XBee_NBIoT.h>

#include "init.h"

#ifdef deviceFAT6
#else


#include <string.h>

#include "timer.h"
#include "hardware.h"
#include "seriell.h"
#include "watchdog.h"
#include "measurements/sm4_pin_config.h"
#include "syscon.h"

#include "meldungen.h"

#include "if_mobileF.h"


// AT-Kommandos, die ans LTE-Modem gesendet werden koennen
// Die zugehoerigen Strings sind weiter unten
typedef enum  {
	// Special commands
	force_reset = 0,
	restore_defaults,
	shutdown,
	reboot,
	write,			// writes parameters to nvm

	// Cellular commands
	get_phone_number,
	get_ICCID,
	get_IMEI,
	get_IMSI,
	get_operator,
	get_modem_firmware_version,
	get_cellular_signal_strength,
	get_cellular_network_time,
	get_operating_access_technology,
	set_access_point_name,
	set_carrier_profile,
	set_airplane_mode,
	unset_airplane_mode,
	get_reference_signal_received_quality,
	get_reference_signal_received_power,
	set_sim_pin,
	set_sim_puk,
	set_cellular_user_name,
	set_cellular_password,

	// Network commands
	set_IP_protocol,
	set_TLS_protocol_version,
	set_TLS_profile0,
	set_IP_client_connection_timeout,
	set_IP_server_connection_timeout,
	set_device_options,

	// Addressing commands
	get_serial_number_high,
	get_serial_number_low,
	get_module_IP_address,
	set_destination_phone_number,
	get_DNS1_address,
	get_DNS2_address,
	set_destination_address,
	get_destination_address,
	set_destination_port,
	set_source_port,
	get_IP_address_of_FQDN,
	set_node_identifier,

	// Serial interfacing commands
	set_baud_rate,
	set_parity,
	set_stop_bits,
	set_packetization_timeout,
	set_text_delimiter,

	// Firmware version/information commands
	get_association_indication,

	NUM_CMDs,
	EMPTY,
} t_lte_cmd;

// Antwortstatus eines AT-Befehls ans LTE-Modem
typedef enum {
	REPLY_WAITING,
	REPLY_FINISHED,
	REPLY_ERROR,
} t_lte_reply_state;

// Struktur, die die Antwort eines AT-Befehls verwaltet (Antwortstatus und Antwortnachricht)
typedef struct {
	char *text;
	t_lte_reply_state state;
} t_lte_cmd_reply;

// Fuegt das Kommando cmd in die Warteschlange der zu sendenden Kommandos ein.
// Falls param == NULL wird kein Parameter gesendet. Die Antwort und der Antwort-
// Status wird in reply_buffer verwaltet
void sendLTECmd(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer);

// Konvertiert einen Wert, der aus einem Kommando erhalten wurde, in einen dB-Wert
void convertSignal2Decibel(char *s_val);		// dB-Wert des Signals ist -(<hex_value> / 0xa)


MELDUNG_T lte_err_msg = {0};           // LTE-Fehlermeldung, wenn kein Empfang etc.

t_lte_err_state lte_err_state = OK;    // LTE-Fehlerstatus



/////////////////////////////////////////////////
/* REGELMAESSIG ZU SENDENDE AT-BEFEHLE BEGINN */
uint8_t m_Timer_send_periodic_cmds;
void OnTimerSendPeriodicCmds();
const int FREQ_SEND_PERIODIC_CMDS_NO_ERR = 1000 * 50;	// alle Minute eins der Kommandos senden
const int FREQ_SEND_PERIODIC_CMDS_ON_ERR = 1000 * 5;	// alle fuenf Sekunden eins der Kommandos senden
char szOperatingAccessTechnology[16] = {0};
char szAssociationIndication[128]    = {0};
char szOperator[56]                  = {0};
char szDNS1[16]                      = {0};
char szDNS2[16]                      = {0};
void setAssociationIndication(char *s_assoc_indic);
void setOperator(char *s_operator);
void setOperatingTechnology(char *s_technology);
void setSignalStrength(char *s_signal);
void setDNS1Address(char *s_DNS1_addr);
void setDNS2Address(char *s_DNS2_addr);
typedef struct periodic_cmd_and_interpretation_func {
	t_lte_cmd cmd;
	void (*func)(char *param);
} t_periodic_cmd_and_interpretation_func;
t_periodic_cmd_and_interpretation_func periodic_cmds_and_funcs_to_send[] = {
	{get_operator,                    setOperator},
	{get_cellular_signal_strength,    setSignalStrength},
	{get_operating_access_technology, setOperatingTechnology},
	{get_association_indication,      setAssociationIndication},
	{get_DNS1_address,                setDNS1Address},
	{get_DNS2_address,                setDNS2Address}
};
struct strct_periodic_cmds_to_send {
	uint8_t num_cmds;
	uint8_t cur_cmd_idx;
	t_periodic_cmd_and_interpretation_func *cmds_and_funcs;
} strct_periodic_cmds_to_send = {
	sizeof(periodic_cmds_and_funcs_to_send) / sizeof(t_periodic_cmd_and_interpretation_func),
	0,
	periodic_cmds_and_funcs_to_send
};
/* REGELMAESSIG ZU SENDENDE AT-BEFEHLE ENDE */
/////////////////////////////////////////////

// Initialisiert den Puffer fuer Kommandos, die noch gesendet werden sollen
void initCmdBuffer(void);
// Ist noch ein zu sendendes Kommando im Puffer?
bool isCmdInBufferWaiting(void);
// Nimmt ein Kommando, das gesendet werden soll, aus dem Puffer und verschiebt es 
// in current_cmd_to_send
bool getCmdFromBufferAndMoveToCurrentCmdToSend(void);
// Fuegt ein neues Kommando in den Puffer ein
void addCmdToBuffer(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer);
// Setzt das aktuell zu sendende Kommando zurueck -> Senden erfolgreich oder endgueltig erfolglos
void resetCurrentCmdToSend();


// Antwort von Modem im Kommandomodus lesen
void cmdReadFromLTE(void);

//char dbg_msg[50];   // String, in dem Debug-Nachrichten zusammengebastelt werden

// Fuer den Konfigurationsmodus
const char DELIMITER           = '\r';
const char RESPONSE_OK[]       = "OK";
const char RESPONSE_ERROR[]    = "ERROR";
const char CMD_LEAVE_CMDMODE[] = "ATCN";
const char CMD_ENTER_CMDMODE[] = "+++";

// Prueft ob die Konfig fertig ist und setzt gegebenenfalls cFlagMobileF &= ~CONFIG_STILL_RUNNING
void checkIfConfigIsDone();

// Kommandos, die fuer die Initialisierung gesendet werden muessen
t_lte_cmd_reply APN_reply          = {{0}, REPLY_WAITING};
t_lte_cmd_reply PIN_reply          = {{0}, REPLY_WAITING};
t_lte_cmd_reply SERVER_reply       = {{0}, REPLY_WAITING};
t_lte_cmd_reply PORT_reply         = {{0}, REPLY_WAITING};
t_lte_cmd_reply IP_PROTOCOL_reply  = {{0}, REPLY_WAITING};
t_lte_cmd_reply TLS_PROTOCOL_reply = {{0}, REPLY_WAITING};

#define MAX_CONFIG_CMDS 15
t_lte_cmd_reply *konfig_replies[MAX_CONFIG_CMDS];   // Antworten fuer obige Kommandos
// Fuegt ein Kommando in konfig_replies und die Kommandowarteschlange ein
void addCmd4Config(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer);


// Ein AT-Kommando und der Parameter dazu
typedef struct {
	t_lte_cmd cmd;
	char param[50];
} t_lte_cmd_and_param;

// Ein AT-Kommando mit Parameter und Zeiger, um Antwort zu verwalten
typedef struct {
	t_lte_cmd_and_param cmd_and_param;
	t_lte_cmd_reply *reply;
} t_lte_cmd_and_param_and_reply;

// Status Sendeversuch Kommando
typedef enum {
	nothing,
	requested_cmd_mode,
	sent_cmd,
	requested_leave_cmd_mode,
} t_lte_cmd_state;
// Aktuell zu sendendes Kommando
const uint8_t MAX_TRIES_TO_SEND_CMD = 3;
struct current_cmd_to_send {
	uint8_t num_tries;
	t_lte_cmd_and_param_and_reply cmd_and_param_and_reply;
	t_lte_cmd_state state;
} current_cmd_to_send
	= {
			0,
			{{EMPTY, NULL}, {0}},
			nothing
		};

// Verarbeitet eine Antwort auf einen regelmaessigen AT-Befehl
bool checkForPeriodicCmdReply(struct current_cmd_to_send *cur, char *reply);

// AT-Befehle
const char * const CMD_strings[] = {
	/// Special commands
	// force reset
	"ATFR",
	// restore defaults
	"ATRE",
	// shutdown
	"ATSD0",
	// reboot
	"ATSD1",
	// write
	"ATWR",

	/// Cellular commands
	// read phone number
	"ATPH",
	// read ICCID of sim
	"ATS#",
	// read the devices's IMEI
	"ATIM",
	// read IMSI from sim
	"ATII",
	// read operator
	"ATMN",
	// read modem firmware version
	"ATMV",
	// read new signal strength, Parameter '1': aktuelle Signalstaerke senden, keine bereits gespeicherte ('0')
	"ATDB1",
	// read cellular network time, Parameter '1': liest Zeit in ISO8601-Format ('0' wuerde Sekunden ab 01.01.2000, 00:00 Uhr lesen)
	"ATDT1",
	// read the operating access technology (7: LTE, 9: E_UTRAN (NB1))
	"ATOT",
	// set access point name, Parameter: 1-100 ASCII-Zeichen mit APN-Bezeichnung (wird vom Provider gestellt)
	"ATAN",
	// configure carrier profile, No param: Carrier profile wird automatisch gesetzt
	"ATCP",
	// set airplane mode
	"ATAM1",
	// reset airplane mode
	"ATAM0",
	// read reference signal received quality
	"ATSQ",
	// read reference signal received power
	"ATSW",
	// set pin, Parameter: 4-8 ASCII-Zeichen mit SIM-PIN (leere Zeichen: ' ')
	"ATPN",
	// set puk, Parameter: 8 ASCII-Zeichen mit SIM-PUK (leere Zeichen: ' ', keine PUK: ' ')
	"ATPK",
	// set cellular user name, Parameter: 1-30 ASCII-Zeichen mit user name when authenticating to the cellular network (leere Zeichen: ' ', kein User Name: ' ')
	"ATCU",
	// set cellular password, Parameter: 1-20 ASCII-Zeichen mit password used when authenticating to the cellular network (leere Zeichen: ' ', kein User Name: ' ')
	"ATCW",

	/// Network commands
	// set IP protocol, Parameter: 0x00: UDP, 0x01: TCP (default), 0x02: SMS (Transparent mode), 0x03: Reserved, 0x04: TLS over TCP
	"ATIP",
	// set TLS protocol version, Parameter: 0x00: SSLv3, 0x01: TLS v1.0, 0x02: TLS v1.1, 0x03: TLS v1.2 (default)
	"ATTL",
	// Specifies the TLS certificate(s) to use in Transparent mode (ATIP == 0x04) or API mode, Parameter: Format server_vert;client_cert;client_key, 1-127 ASCII-Zeichen
	"AT$0",
	// set IP client connection timeout, Parameter: 0-0xFFFF [x100ms], default: 0xBB8 (5 Mins)
	"ATTM",
	// set IP server connection timeout, Parameter 10-0xFFFF [x100ms], default: 0xBB8 (5 Mins)
	"ATTS",
	// Parameter "ATDO\r":
	// Bit 0: Enable Remote Manager: Controls whether Remore Manager is enabled. Digi recommends that Remote Manager remains enabled
	// Bit 2: Enable USB Direct: Set bit 2 to enable USB direct mode. TODO: After setting, use WR to write all values to flash and use FR to reset the device
	// Bit 3: Enable PSM (power saving mode)
	// Bit 4: Enable Low Voltage Shutdown feature
	// Bit 5: Enable eDRX
	// {en,dis}able device options, Parameter: default 1 (Bit 0 enabled)
	"ATDO",

	/// Addressing commands
	// read serial number high (IMEI)
	"ATSH",
	// read serial number low (IMEI)
	"ATSL",
	// read module IP address
	"ATMY",
	// set destination phone number used for sms when IP = 2 while in transparent operating mode
	"ATP#",
	// read IPv4 address of primary domain name server
	"ATN1",
	// read IPv4 address of secondary domain name server
	"ATN2",
	// set destination address used by transparent mode, Parameter: XXX.XXX.XXX.XXX oder z.B. remotemanager.digi.com
	"ATDL",
	// read destination IPv4 address currently in use by transparent mode
	"ATOD",
	// set destination IP port number used in transparent mode, Parameter: Zielport (0x0 - 0xFFFF, default: 0x2616)
	"ATDE",
	// set IP port listening for incoming connections or incoming data, Parameter: 0: Disbaled (default), non-0: Enabled on that port
	"ATC0",
	// read IP address of FQDN
	"ATLA",
	// store string identifier, Parameter: 0-20 ASCII-Zeichen, default: ' '
	"ATNI",

	/// Serial interfacing commands
	// set baud rate, Parameter: 0x0/0x1/0x2/0x3/0x4/0x5/0x6/0x7/0x8/0x9/0xA 1200/2400/4800/9600/19200/38400/57600/115200/230400/460800/921600[b/s], default: 0x3 9600b/s
	"ATBD",
	// set parity, Parameter: 0x00-0x02 (No parity, Even parity, Odd parity), default: 0x00 No parity
	"ATNB",
	// set stop bits, Parameter: '0': One stop bit, '1': two stop bits
	"ATSB",
	// set packetization timeout, Parameter: 0-0xFF (x character times), default: 3
	"ATRO",
	// set text delimiter, Parameter: 1 ASCII-Zeichen oder 0x00, default: 0x00. Daten, die ueber die serielle Schnittstelle empfangen wurden, werden erst gesendet, wenn dieses Zeichen kam (bei 0x00 sofort)
	"ATTD",

	/// Serial interfacing commands
	// get association indication
	"ATAI",
};

////////////////////////////////////////////////////////
// Verwaltung der zu sendenden Kommandos //////////////
//////////////////////////////////////////////////////
// Puffer fuer zu sendende Kommandos
typedef void (*addCmd)(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer);
typedef bool (*getCmd)(void);
typedef bool (*isCmdWaiting)(void);

#define NUM_BUFFERED_CMDS 20
struct {
	uint8_t idx_to_send;
	uint8_t idx_to_fill;

	t_lte_cmd_and_param_and_reply cmd[NUM_BUFFERED_CMDS];

	addCmd add;
	getCmd get;
	isCmdWaiting isWaiting;

} cmd_buffer;   // Verwaltung zu sendender Kommandos

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		getCmdFromBufferAndMoveToCurrentCmdToSend()
//						Wenn ein AT-Befehl gesendet werden soll, wird dieser
//						in current_cmd_to_send kopiert und true zurueckgegeben.
//						Sonst wird false zurueckgegeben
//						
//Aktualisierte Var: current_cmd_to_send, cmd_buffer
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
bool getCmdFromBufferAndMoveToCurrentCmdToSend(void) {
	if (cmd_buffer.isWaiting()) {
		t_lte_cmd_and_param_and_reply *cpr       = &cmd_buffer.cmd[cmd_buffer.idx_to_send];

		// Kommando wurde noch gar nicht angefangen, bearbeitet zu werden
		current_cmd_to_send.num_tries             = 0;
		current_cmd_to_send.cmd_and_param_and_reply.reply->state = REPLY_WAITING;
		current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd = cpr->cmd_and_param.cmd;
		// Parameter-String kopieren
		memcpy(current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param, cpr->cmd_and_param.param, strlen(cpr->cmd_and_param.param) + 1);


		current_cmd_to_send.cmd_and_param_and_reply.reply             = cpr->reply;
		current_cmd_to_send.state                 = nothing;

		// Der Platz im Puffer kann wieder gefuellt werden
		cpr->cmd_and_param.cmd                    = EMPTY;
		// Naechstes Mal das naechste Kommando holen
		cmd_buffer.idx_to_send = (cmd_buffer.idx_to_send + 1) % NUM_BUFFERED_CMDS;

		return true;
	}
	return false;
}

bool isCmdInBufferWaiting(void) {
	return cmd_buffer.cmd[cmd_buffer.idx_to_send].cmd_and_param.cmd != EMPTY;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		addCmdToBuffer(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer)
//						Wenn Platz im cmd_buffer ist, wird cmd und param dort eingefuegt.
//						Wenn param == NULL wird das cmd ohne Parameter geschickt
//						
//Aktualisierte Var: cmd_buffer
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void addCmdToBuffer(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer) {
	// cmd_buffer schon voll
	if (cmd_buffer.idx_to_fill == cmd_buffer.idx_to_send
			&& cmd_buffer.cmd[cmd_buffer.idx_to_fill].cmd_and_param.cmd != EMPTY)
		return;

	if (param != NULL)
		memcpy(cmd_buffer.cmd[cmd_buffer.idx_to_fill].cmd_and_param.param, param, strlen(param) + 1);
	else
		memset(cmd_buffer.cmd[cmd_buffer.idx_to_fill].cmd_and_param.param, 0, strlen(cmd_buffer.cmd[cmd_buffer.idx_to_fill].cmd_and_param.param));
	cmd_buffer.cmd[cmd_buffer.idx_to_fill].cmd_and_param.cmd = cmd;
	cmd_buffer.cmd[cmd_buffer.idx_to_fill].reply             = reply_buffer;

	cmd_buffer.idx_to_fill = (cmd_buffer.idx_to_fill + 1) % NUM_BUFFERED_CMDS;
}

void initCmdBuffer(void) {
	cmd_buffer.add       = addCmdToBuffer;
	cmd_buffer.get       = getCmdFromBufferAndMoveToCurrentCmdToSend;
	cmd_buffer.isWaiting = isCmdInBufferWaiting;

	for (int i = 0; i < NUM_BUFFERED_CMDS; i++) {
		cmd_buffer.cmd[i].cmd_and_param.cmd = EMPTY;
		memset(cmd_buffer.cmd[i].cmd_and_param.param, 0, strlen(cmd_buffer.cmd[i].cmd_and_param.param));
	}
}
////////////////////////////////////////////////////////
// Verwaltung der zu sendenden Kommandos - ENDE ///////
//////////////////////////////////////////////////////



//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		InitLTE()
//						Initialisiert die Datenstrukturen, die fuers Modem
//						notwendig sind und veranlasst das Senden der 
//						Konfiguration
//						
//Aktualisierte Var: mobileFInterface, lte_err_state, cmd_buffer,
//            konfig_replies
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void InitLTE(void) {
	InitMsg(&lte_err_msg);
	lte_err_msg.cDStatus = 0;
	strcpy(lte_err_msg.szGruppe, "000000SLLTE");
	strcpy(lte_err_msg.szMelder, "000");
	strcpy(lte_err_msg.szText1,"STÖRUNG LTE-Modem   ");

	InitCom(COM_mobileF, br9600, paNone, db8, sb1);
	lte_err_state      = NO_SIGNAL | NOT_REGISTERED;  // aktuell laeuft noch nix

	DbgMobileF(DebugAlways, "", "Initialisierung startet");

	strcpy(szOperatingAccessTechnology, "EMPTY");
	strcpy(szAssociationIndication    , "EMPTY");
	strcpy(szOperator                 , "EMPTY");
	strcpy(szCSQ                      , "NaN");

	if (mobileFInterface == t_IfConfError) {
		printDbgLevel(DebugError, s_module, "Konfig-Error schon vor InitLTE");
		return;
	}

	/// Timer aufsetzen
	m_Timer_send_periodic_cmds       = SetTimer(FREQ_SEND_PERIODIC_CMDS_ON_ERR, OnTimerSendPeriodicCmds);
	StoppTimer(m_Timer_send_periodic_cmds);

	/// Modem reset
	R_GPIO_PinWrite(LTE_LAN_nRESET, GPIO_LEVEL_LOW);
	for (int i = 0; i < 2; i++) {
	 	R_BSP_SoftwareDelay(250, BSP_DELAY_MILLISECS);
		ResetWatchdog();
	}
	R_GPIO_PinWrite(LTE_LAN_nRESET, GPIO_LEVEL_HIGH);
	R_BSP_SoftwareDelay(250, BSP_DELAY_MILLISECS);

	/// Puffer fuer zu sendende Kommandos aufsetzen
	initCmdBuffer();

	/// MobileF ueber Syscon konfiguriert?
	if (mobileFInterface == t_IfNo) {
		printDbgLevel(DebugError, s_module, "mobileF Interface (LTE-M/NB-IoT) nicht aktiv");
		return;
	}
	if (NULL == strstr(mobilefConfig->sz_mobilefId, "mobileF")) {
		printDbgLevel(DebugError, s_module, "mobileF nicht konfiguriert");
		mobileFInterface = t_IfConfError;
		return;
	}

	setcFlagMobileF(CONFIG_STILL_RUNNING, SET_FLAG);
	setcFlagMobileF(TCP_MODE, SET_FLAG);      // Aktuell nicht im AT-Modus
	StoppTimer(m_Timer_mobileF);              // Pausieren bis Konfiguration fertig

	// Array fuer Antworten, die fuer die Konfig benoetigt werden 
	// (um eine erfolgreiche Konfig zu bestaetigen), aufsetzen
	for (int i = 0; i < MAX_CONFIG_CMDS; i++)
		konfig_replies[i] = NULL;


	/////////////////////////////////////////////////////////
	/// Konfigurationskommandos in den Kommandopuffer legen
	char cmd_param[30] = {0};

	/// APN setzen
	strncpy(cmd_param, mobilefConfig->sz_APN, strlen(mobilefConfig->sz_APN));
	// hat das Auslesen funktioniert?
	if (cmd_param[29] == '\0' && strlen(cmd_param) > 0) {
		addCmd4Config(set_access_point_name, cmd_param, &APN_reply);
		DbgMobileF(DebugAlways, "APN", cmd_param);
	} else {
		printDbgLevel(DebugError, s_module, "APN konnte nicht aus SysconPro ausgelesen werden. Wird leer gesetzt.");
		addCmd4Config(set_access_point_name, "-", &APN_reply);
	}

	/// PIN setzen
	memset(cmd_param, 0, 30);
	strncpy(cmd_param, mobilefConfig->sz_SIMPIN, strlen(mobilefConfig->sz_SIMPIN));
	// hat das Auslesen funktioniert?
	if (cmd_param[29] == '\0' && strlen(cmd_param) > 0) {
		addCmd4Config(set_sim_pin, cmd_param, &PIN_reply);
		DbgMobileF(DebugAlways, "PIN", cmd_param);
	} else {
		printDbgLevel(DebugError, s_module, "PIN konnte nicht aus SysconPro ausgelesen werden!");
		mobileFInterface = t_IfConfError;
		return;
	}

	// Server setzen
	memset(cmd_param, 0, 30);
	strncpy(cmd_param, mobilefConfig->sz_Server, strlen(mobilefConfig->sz_Server));
	// hat das Auslesen funktioniert?
	if (cmd_param[29] == '\0' && strlen(cmd_param) > 0) {
		addCmd4Config(set_destination_address, cmd_param, &SERVER_reply);
		DbgMobileF(DebugAlways, "Server", cmd_param);
	} else {
		printDbgLevel(DebugError, s_module, "Server konnte nicht aus SysconPro ausgelesen werden!");
		mobileFInterface = t_IfConfError;
		return;
	}

	// Port und Protokoll (http/https, 80/443) setzen
	is_encryption = !mobilefConfig->IpOptionA ? false : true;
	char *port_param = (is_encryption ? "1BB" : "50");
	char *prot_param = (is_encryption ? "4"   : "1");
	if (is_encryption) {
		DbgMobileF(DebugAlways, "", "verschlüsselte Kommunikation (Port 443, TLS over TCP, TLS v1.2)");
		addCmd4Config(set_TLS_protocol_version, "3", &TLS_PROTOCOL_reply);  // TLS v1.2
	} else {
		DbgMobileF(DebugAlways, "", "unverschlüsselte Kommunikation (Port 80, TCP)");
	}
	addCmd4Config(set_destination_port, port_param, &PORT_reply);
	addCmd4Config(set_IP_protocol, prot_param, &IP_PROTOCOL_reply);   // TCP oder TLS over TCP

	printDbgLevel(DebugAlways, s_module, "Initialisierung fertig. Nun senden der Konfiguration");
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		addCmd4Config(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer)
//						Fuegt ein Kommando, das fuer die Konfiguration noetig ist, in den cmd_buffer
//						ein und setzt konfig_replies
//						
//Aktualisierte Var: konfig_replies, cmd_buffer
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void addCmd4Config(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer) {
	sendLTECmd(cmd, param, reply_buffer);   // Kommando in Puffer
	uint8_t i = 0;
	// Zeiger auf Antwort-Puffer an freier Stelle in konfig_replies speichern
	do {
		if (konfig_replies[i] == NULL) {
			konfig_replies[i] = reply_buffer;
			return;
		}	
	} while (i++ < MAX_CONFIG_CMDS);
	return;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		checkIfConfigIsDone()
//						Preuft ob die Konfiguration fertig ist und setzt ggf.
//            CONFIG_STILL_RUNNING zurueck bei Erfolg bzw. t_IfConfError
//            bei Fehler
//						
//Aktualisierte Var: mobileFInterface, cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void checkIfConfigIsDone() {
	bool is_success = true;
	// Schauen ob ein Kommando mit Fehler abgebrochen wurde
	for (int i = 0; i < MAX_CONFIG_CMDS; i++) {
		// Kein Kommando an dieser Stelle
		if (konfig_replies[i] == NULL)
			break;

		// Kommando erfolglos -> Konfig erfolglos
		if (konfig_replies[i]->state == REPLY_ERROR)
			is_success = false;
	}

	// Schauen ob alle Kommandos fertig sind
	for (int i = 0; i < MAX_CONFIG_CMDS; i++) {
		// Kein Kommando ohne REPLY_FINISHED -> Konfig fertig
		if (konfig_replies[i] == NULL) {
			is_success = true;
			break;
		}

		// Konfig noch nicht fertig
		if (konfig_replies[i]->state != REPLY_FINISHED)
			return;
	}

	setcFlagMobileF(CONFIG_STILL_RUNNING, UNSET_FLAG);
	// Konfig fehlgeschlagen
	if (!is_success) {
		mobileFInterface = t_IfConfError;

		printDbgLevel(DebugError, s_module, "Fehler beim Senden der Konfiguration");
		if (!lte_err_state)
			ReStartTimer(m_Timer_mobileF);		// Konfig mit Fehler fertig, mobileF los
	// Konfig erfolgreich -> mobileF los
	} else {
		mobileFInterface = t_IfRunning;

		printDbgLevel(DebugAlways, s_module, "Konfiguration erfolgreich");

		if (!lte_err_state)
			ReStartTimer(m_Timer_mobileF);		// Konfig ohne Fehler fertig, mobileF los
		ReStartTimer(m_Timer_send_periodic_cmds);
		strcpy(szCurrentModem, "XBee3-NBIoT"); // hinzu für HB
	}
}


void sendLTECmd(t_lte_cmd cmd, char *param, t_lte_cmd_reply *reply_buffer) {
	cmd_buffer.add(cmd, param, reply_buffer);
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		cmdReadFromLTE()
//            bearbeitet die Kommunikation mit dem Modem im AT-Modus
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void cmdReadFromLTE(void) {
	// Timeout
	if (getcFlagMobileF(IS_CONFIG_REPLY_TIMEOUT)) {
		if (!lte_err_state)
			ReStartTimer(m_Timer_mobileF);
		DbgMobileF(DebugError, "Antwort-Timeout", "Zurücksetzen der Nachricht");
		setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
		if (!getcFlagMobileF(TCP_MODE)) {			// Wenn AT-Modus
			current_cmd_to_send.num_tries++;
			current_cmd_to_send.state = nothing;
			// Schon zu oft gesendet -> Fehler
			if (current_cmd_to_send.num_tries >= MAX_TRIES_TO_SEND_CMD) {
				resetCurrentCmdToSend();
				current_cmd_to_send.cmd_and_param_and_reply.reply->state = REPLY_ERROR;
			}
			setcFlagMobileF(TCP_MODE, SET_FLAG);	// Jetzt nicht mehr AT-Modus
			reset_rx_buffer();
		} else {
			DbgMobileF(DebugError, "", "AT-Kommando Antwort-Timeout obwohl nicht in Kommandomodus");
		}
		setcFlagMobileF(IS_CONFIG_REPLY_TIMEOUT, UNSET_FLAG);
		return;
	}

	// Konfig laeuft noch -> pruefen ob fertig
	if (getcFlagMobileF(CONFIG_STILL_RUNNING))
		checkIfConfigIsDone();

	static bool is_periodic_cmd;
	uint8_t c;
	while (SCI_SUCCESS == R_SCI_Receive(SCI_mobileF_handle, &c, 1)) {
		mobF_rx_buffer[mobF_rx_buffer_idx] = c;
		mobF_rx_buffer_idx++;

		// Sollte nicht passieren
		if (current_cmd_to_send.state == nothing) {
			DbgMobileF(DebugError, "", "Fehler: Kommandoantwort erhalten obwohl kein Kommando gesendet wurde");
			StoppTimer(m_Timer_config_reply_timeout);
			if (!lte_err_state)
				ReStartTimer(m_Timer_mobileF);
			setcFlagMobileF(TCP_MODE, SET_FLAG);
			ReadFromServer();

			reset_rx_buffer();
			return;
		}
		// Antwort fertig erhalten
		if (DELIMITER == c) {
			StoppTimer(m_Timer_config_reply_timeout);
			// OK erhalten
			if (strstr(mobF_rx_buffer, RESPONSE_OK)) {
				reset_rx_buffer();

				switch (current_cmd_to_send.state) {
					case requested_cmd_mode:      // jetzt im Kommandomodus -> Kommando senden
						if (isDebugLevel(DebugExternIf)) {
							strcpy(dbg_msg, (char *)CMD_strings[current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd]);
							if (NULL != current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param
									&& strlen(current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param) > 0)
								strcat(dbg_msg, current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param);
						}
						// Kommando senden
						CommTxString(COM_mobileF, (char *)CMD_strings[current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd]);
						// Parameter vorhanden -> senden
						if (NULL != current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param
								&& strlen(current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param) > 0)
							CommTxString(COM_mobileF, current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.param);
						CommTxChar(COM_mobileF, DELIMITER);
						current_cmd_to_send.state = sent_cmd;
						break;
					case sent_cmd:                // Kommando erfolgreich gesendet -> Kommandomodus verlassen
						CommTxString(COM_mobileF, (char *)CMD_LEAVE_CMDMODE);
						CommTxChar(COM_mobileF, DELIMITER);
						current_cmd_to_send.state = requested_leave_cmd_mode;
						if (checkForPeriodicCmdReply(&current_cmd_to_send, "OK"))
							is_periodic_cmd = true;
						else
							is_periodic_cmd = false;
						break;
					case requested_leave_cmd_mode:// Kommando fertig geschickt und Kommandomodus wieder verlassen
						current_cmd_to_send.cmd_and_param_and_reply.reply->state = REPLY_FINISHED;
						setcFlagMobileF(READY_TO_SEND, UNSET_FLAG);
						ReStartTimer(m_Timer_ready_to_send_again);
						if (!lte_err_state)
							ReStartTimer(m_Timer_mobileF);
						if (!is_periodic_cmd)
							DbgMobileF(DebugExternIfInfo, "Kommando erfolgreich verschickt", (char *)CMD_strings[current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd]);
						else
							is_periodic_cmd = false;

						resetCurrentCmdToSend();
						setcFlagMobileF(TCP_MODE, SET_FLAG); // Nicht mehr im AT-Modus
						setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
						break;
					default:
						is_periodic_cmd = false;
						if (!lte_err_state)
							ReStartTimer(m_Timer_mobileF);
						DbgMobileF(DebugExternIfWarning, "", "Kein Kommando gesendet, aber OK erhalten");
						setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
						break;
				}
			// ERROR erhalten
			} else if (strstr(mobF_rx_buffer, RESPONSE_ERROR)) {
				setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
				setcFlagMobileF(TCP_MODE, SET_FLAG);
				current_cmd_to_send.state = nothing;		// Status des Kommandos zuruecksetzen
				current_cmd_to_send.num_tries++;				// Ein Fehlversuch mehr
				DbgMobileF(DebugError, "ERROR erhalten bei Kommando", (char *)CMD_strings[current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd]);

				if (current_cmd_to_send.num_tries > MAX_TRIES_TO_SEND_CMD) {
					printDbgLevel(DebugError, s_module, "Senden des Kommandos endgültig gescheitert");
					if (!lte_err_state)
						ReStartTimer(m_Timer_mobileF);
					current_cmd_to_send.cmd_and_param_and_reply.reply->state = REPLY_ERROR;
					memset(current_cmd_to_send.cmd_and_param_and_reply.reply->text, 0, strlen(current_cmd_to_send.cmd_and_param_and_reply.reply->text));
					resetCurrentCmdToSend();
					setcFlagMobileF(READY_TO_SEND, UNSET_FLAG);
					ReStartTimer(m_Timer_ready_to_send_again);
				}

				reset_rx_buffer();
			// Text erhalten
			} else {
				if (current_cmd_to_send.state == sent_cmd) {
					if (current_cmd_to_send.cmd_and_param_and_reply.reply != NULL && current_cmd_to_send.cmd_and_param_and_reply.reply->text != NULL)
						strcpy(current_cmd_to_send.cmd_and_param_and_reply.reply->text, mobF_rx_buffer);
					else if (checkForPeriodicCmdReply(&current_cmd_to_send, mobF_rx_buffer))
						is_periodic_cmd = true;
					else
						is_periodic_cmd = false;
					CommTxString(COM_mobileF, (char *)CMD_LEAVE_CMDMODE);
					CommTxChar(COM_mobileF, DELIMITER);
					current_cmd_to_send.state = requested_leave_cmd_mode;
				} else {
					current_cmd_to_send.state = nothing;		// Status des Kommandos zuruecksetzen
					current_cmd_to_send.num_tries++;				// Ein Fehlversuch mehr
					if (current_cmd_to_send.num_tries > MAX_TRIES_TO_SEND_CMD) {
						printDbgLevel(DebugError, s_module, "Senden des Kommandos endgültig gescheitert");
						if (!lte_err_state)
							ReStartTimer(m_Timer_mobileF);
						resetCurrentCmdToSend();
						current_cmd_to_send.cmd_and_param_and_reply.reply->state = REPLY_ERROR;
						memset(current_cmd_to_send.cmd_and_param_and_reply.reply->text, 0, strlen(current_cmd_to_send.cmd_and_param_and_reply.reply->text));
					}

					DbgMobileF(DebugExternIfWarning, "Textantwort erhalten obwohl kein Kommando gesendet wurde", mobF_rx_buffer);
					setcFlagMobileF(READY_TO_SEND, UNSET_FLAG);
					ReStartTimer(m_Timer_ready_to_send_again);
					setcFlagMobileF(TCP_MODE, SET_FLAG);// Nicht mehr im AT-Modus 
					setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
					if (!lte_err_state)
						ReStartTimer(m_Timer_mobileF);
				}
				reset_rx_buffer();
			}
		}
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		convertSignal2Decibel(char *s_val)
//            wandelt die in s_val erhaltene Signalstaerke
//            in einen String mit dB-Wert um.
//						
//Aktualisierte Var: s_val
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void convertSignal2Decibel(char *s_val) {
	s_val[strlen(s_val) - 1] = '\0';
	if (strlen(s_val) < 4)
		return;
	long i_decib = atoibf(s_val, 16);
	i_decib = (i_decib / 0xa);
	itoa(i_decib, &s_val[1], 3);
	s_val[0] = '-';
}

void resetCurrentCmdToSend() {
	current_cmd_to_send.state                                     = nothing;
	current_cmd_to_send.num_tries                                 = 0;
	current_cmd_to_send.cmd_and_param_and_reply.cmd_and_param.cmd = EMPTY;
	current_cmd_to_send.cmd_and_param_and_reply.reply             = NULL;
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ProcessLTE()
//            Fuehrt Konfiguration aus, falls welche laeuft / gestartet
//            werden soll und ruft sonst ProcessServer
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ProcessLTE(void) {
	static t_lte_err_state old_lte_err_state = OK;
	// Konfiguration fehlgeschlagen 
	if (mobileFInterface == t_IfConfError) {
		return;
	} 

	// Fehlerstatus hat sich geaendert
	if (lte_err_state != old_lte_err_state && !getcFlagMobileF(CONFIG_STILL_RUNNING)) {
		if ((lte_err_state & NOT_REGISTERED) && !(old_lte_err_state & NOT_REGISTERED)) {
			printDbgLevel(DebugError, s_module, "ERR006 Kein Netzwerkzugriff");
		} else if (!(lte_err_state & NOT_REGISTERED) && (old_lte_err_state & NOT_REGISTERED)) {
			printDbgLevel(DebugError, s_module, "INF005 Netzwerkzugriff jetzt aktiv");
		}
		if ((lte_err_state & NO_SIGNAL) && !(old_lte_err_state & NO_SIGNAL)) {
			printDbgLevel(DebugError, s_module, "ERR005 Kein Signal");
		} else if (!(lte_err_state & NO_SIGNAL) && (old_lte_err_state & NO_SIGNAL)) {
			printDbgLevel(DebugError, s_module, "INF004 Signal ist jetzt vorhanden");
		}
		if (lte_err_state && !old_lte_err_state) {
			if (lte_err_state & NOT_REGISTERED) {
				strcpy(lte_err_msg.szText2, "SIM-Karte nicht     ");
				strcpy(lte_err_msg.szText3, "aktivierbar         ");
			} else {
				strcpy(lte_err_msg.szText2, "Kein Signal         ");
			}
			lte_err_msg.cModus = SET_FATSTOERUNG;
			MsgAdd(lte_err_msg, sSrcDevice);

			SysEvent2Flash("ERR005 LTE: Kein Signal");

			StoppTimer(m_Timer_mobileF);
			// Bei Fehler oefter nachfragen ob Empfang etc.
			ResetTimerNewEndTime(m_Timer_send_periodic_cmds, FREQ_SEND_PERIODIC_CMDS_ON_ERR);
		} else if (!lte_err_state) {
			lte_err_msg.cModus = RESET_FATSTOERUNG;
			// Ohne Fehler Frequenz der regelmaessigen Kommandoabfragen runterschrauben
			ResetTimerNewEndTime(m_Timer_send_periodic_cmds, FREQ_SEND_PERIODIC_CMDS_NO_ERR);
			MsgDelete(lte_err_msg, sSrcDevice);

			SysEvent2Flash("INF004 LTE: Signal OK");

			ReStartTimer(m_Timer_mobileF);
		}
		old_lte_err_state = lte_err_state;
	}

	// Konfiguration laeuft oder AT-Befehle werden gerade gesendet -> von Modem lesen
	if (getcFlagMobileF(TCP_MODE)) {
		if (getcFlagMobileF(CONFIG_STILL_RUNNING)) {
			StoppTimer(m_Timer_mobileF_Err);
			cmdReadFromLTE();
		}
	} else {
		StoppTimer(m_Timer_mobileF_Err);
		cmdReadFromLTE();
	}

	// Aktuell wird kein Kommando gesendet UND (Kommandomodus ist aktiv oder ein Kommando wartet oder ein Kommando ist fehlgeschlagen und wird nochmal gesendet)
	if (current_cmd_to_send.state == nothing 
		&& (!getcFlagMobileF(TCP_MODE) || ((cmd_buffer.isWaiting() || current_cmd_to_send.num_tries > 0) && !getcFlagMobileF(WAIT_FOR_CMDEND)))) {
		// Wartezeit zwischen Kommandos ist noch nicht rum
		if (!getcFlagMobileF(READY_TO_SEND))
			return;
		setcFlagMobileF(TCP_MODE, UNSET_FLAG); // Jetzt im AT-Modus 
		// Kommando soll gesendet werden (neues Kommando oder vorher fehlgeschlagenes)
		if (getcFlagMobileF(READY_TO_SEND) && (current_cmd_to_send.num_tries > 0 || cmd_buffer.get())) {	// ist jetzt in current_cmd_to_send kopiert
			current_cmd_to_send.state = requested_cmd_mode;
			StoppTimer(m_Timer_mobileF);
			CommTxString(COM_mobileF, (char *)CMD_ENTER_CMDMODE);
			ReStartTimer(m_Timer_config_reply_timeout);
			setcFlagMobileF(WAIT_FOR_CMDEND, SET_FLAG);
		} else {
			setcFlagMobileF(TCP_MODE, SET_FLAG);
			setcFlagMobileF(WAIT_FOR_CMDEND, UNSET_FLAG);
			uint8_t c;
			while (SCI_SUCCESS == R_SCI_Receive(SCI_mobileF_handle, &c, 1));	// Puffer leeren
		}
	// Meldungen/Server kann bearbeitet werden
	} else if (getcFlagMobileF(TCP_MODE)) {
		if (!lte_err_state) {
			ProcessServer();
		}
	}
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		checkForPeriodicCmdReply(struct current_cmd_to_send *cur, char *reply)
//            prueft ob cur zu einem regelmaessigen Kommando passt und verarbeitet 
//            die reply, falls ja
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
bool checkForPeriodicCmdReply(struct current_cmd_to_send *cur, char *reply) {
	t_lte_cmd cur_cmd = cur->cmd_and_param_and_reply.cmd_and_param.cmd;
	for (uint8_t i = 0; i < strct_periodic_cmds_to_send.num_cmds; i++) {
		if (strct_periodic_cmds_to_send.cmds_and_funcs[i].cmd == cur_cmd) {
			strct_periodic_cmds_to_send.cmds_and_funcs[i].func(reply);
			return true;
		}
	}
	return false;
}

void setDNS1Address(char *s_DNS1_addr) {
	if (s_DNS1_addr == NULL || strlen(s_DNS1_addr) == 0) {
		strcpy(szDNS1, "0"); 
		printDbgLevel(DebugExternIfWarning, s_module, "Unerwartete Antwort auf Anfrage des DNS1-Servers");
		return;
	}
	if (strlen(s_DNS1_addr) > 15) {
		strcpy(szDNS1, "0");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage des DNS1-Servers zu lang");
		return;
	}

	if (s_DNS1_addr[strlen(s_DNS1_addr) - 1] != DELIMITER) {
		strcpy(szDNS1, "0");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Unerwartete Antwort auf Frage nach DNS1-Sever ", s_DNS1_addr);
		return;
	} else {
		s_DNS1_addr[strlen(s_DNS1_addr) - 1] = 0x00;
	}

	if (strcmp(s_DNS1_addr, szDNS1)) {
		strcpy(szDNS1, s_DNS1_addr);
		printDbgLevel(DebugAlways, "LTE-Modem: DNS1-Server ", szDNS1);
	}
}

void setDNS2Address(char *s_DNS2_addr) {
	if (s_DNS2_addr == NULL || strlen(s_DNS2_addr) == 0) {
		strcpy(szDNS2, "0"); 
		printDbgLevel(DebugExternIfWarning, s_module, "Unerwartete Antwort auf Anfrage des DNS2-Servers");
		return;
	}
	if (strlen(s_DNS2_addr) > 15) {
		strcpy(szDNS2, "0");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage des DNS2-Servers zu lang");
		return;
	}

	if (s_DNS2_addr[strlen(s_DNS2_addr) - 1] != DELIMITER) {
		strcpy(szDNS2, "0");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Unerwartete Antwort auf Frage nach DNS2-Sever ", s_DNS2_addr);
		return;
	} else {
		s_DNS2_addr[strlen(s_DNS2_addr) - 1] = 0x00;
	}

	if (strcmp(s_DNS2_addr, szDNS2)) {
		strcpy(szDNS2, s_DNS2_addr);
		printDbgLevel(DebugAlways, "LTE-Modem: DNS2-Server ", szDNS2);
	}

}

void setAssociationIndication(char *s_assoc_indic) {
	if (s_assoc_indic == NULL || strlen(s_assoc_indic) == 0) {
		strcpy(szAssociationIndication, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Unerwartete Antwort auf Anfrage des Verbindungsstatus");
		return;
	}
	if (strlen(s_assoc_indic) > 55) {
		strcpy(szAssociationIndication, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage des Verbindungsstatus zu lang");
		return;
	}
	if (strIn(s_assoc_indic, "OK")) {
		strcpy(szAssociationIndication, "EMPTY");
		DbgMobileF(DebugExternIfWarning, "", "Kein Verbindungssatatus konnte gelesen werden");
		return;
	}
	if (s_assoc_indic[strlen(s_assoc_indic) - 1] != DELIMITER) {
		strcpy(szAssociationIndication, "EMPTY");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Verbindungsstatus (eine Zahl) erwartet, aber erhalten ", s_assoc_indic);
		return;
	} else {
		s_assoc_indic[strlen(s_assoc_indic) - 1] = 0x00;
	}
	static long last_hex_assoc_indic = 0xFFFFFFFF;
	long hex_assoc_indic = atoibf(s_assoc_indic, 16);

	if (last_hex_assoc_indic == hex_assoc_indic)
		return;

	lte_err_state |= NOT_REGISTERED;

	switch (hex_assoc_indic) {
		case 0x00:
			lte_err_state &= ~NOT_REGISTERED;
			strcpy(szAssociationIndication, "Connected to the Internet");
			break;
		case 0x22:
			strcpy(szAssociationIndication, "Registering to cellular network");
			break;
		case 0x23:
			strcpy(szAssociationIndication, "Connecting to the Internet");
			break;
		case 0x24:
			strcpy(szAssociationIndication, "The cellular component is missing, corrupt, or otherwise in error. The cellular component requires a new firmware image.");
			break;
		case 0x25:
			strcpy(szAssociationIndication, "Cellular network registration denied.");
			break;
		case 0x2A:
			strcpy(szAssociationIndication, "Airplane mode.");
			break;
		case 0x2B:
			strcpy(szAssociationIndication, "USB Direct active.");
			break;
		case 0x2C:
			strcpy(szAssociationIndication, "Cellular component is in PSM.");
			break;
		case 0x2D:
			strcpy(szAssociationIndication, "Modem shut down.");
			break;
		case 0x2E:
			strcpy(szAssociationIndication, "Low voltage shut down.");
			break;
		case 0x2F:
			strcpy(szAssociationIndication, "Bypass mode active.");
			break;
		case 0x30:
			strcpy(szAssociationIndication, "An update is in process.");
			break;
		case 0x31:
			strcpy(szAssociationIndication, "Regulatory testing has been enabled.");
			break;
		case 0xFF:
			strcpy(szAssociationIndication, "Initializing.");
			break;
		default:
				strcpy(szAssociationIndication, "EMPTY");
				printDbgLevel(DebugExternIfWarning, s_module, "Keinen gültigen Wert auf die Anfrage zum Verbindungsstatus erhalten");
				last_hex_assoc_indic = hex_assoc_indic;
				return;	
	}
	printDbgLevel(DebugAlways, "LTE-Modem: Verbindungsstatus ", szAssociationIndication);
	last_hex_assoc_indic = hex_assoc_indic;
}

void setOperator(char *s_operator) {
	lte_err_state |= NOT_REGISTERED;
	if (s_operator == NULL || strlen(s_operator) == 0) {
		strcpy(szOperator, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Unerwartete Antwort auf Anfrage des Netzwerkbetreibers (NULL oder keine Länge)");
		return;
	}
	if (strlen(s_operator) > 55) {
		strcpy(szOperator, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage des Netzwerkbetreibers zu lang");
		return;
	}
	if (strIn(s_operator, "OK")) {
		strcpy(szOperator, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Kein Netzwerkbetreiber gefunden");
		return;
	}
	if (s_operator[strlen(s_operator) - 1] != DELIMITER) {
		strcpy(szOperator, "EMPTY");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Netzwerkbetreiber erwartet, aber erhalten ", s_operator);
		return;
	} else {
		s_operator[strlen(s_operator) - 1] = 0x00;
		lte_err_state &= ~NOT_REGISTERED;
		if (strcmp(s_operator, szOperator)) {
			strcpy(szOperator, s_operator);
			printDbgLevel(DebugAlways, "LTE-Modem, Netzwerkbetreiber ", szOperator);
		}
	}
}

void setOperatingTechnology(char *s_technology) {
	if (s_technology == NULL || strlen(s_technology) == 0) {
		strcpy(szOperatingAccessTechnology, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage zur Operating Technology NULL oder leer");
		return;
	}
	if (strlen(s_technology) > 15) {
		strcpy(szOperatingAccessTechnology, "EMPTY");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage der Operating Technology zu lang");
		return;
	}
	if (strIn(s_technology, "OK")) {
		strcpy(szOperatingAccessTechnology, "EMPTY");
		printDbgLevel(DebugAlways, s_module, "Keine Operating Technology gefunden");
		return;
	}
	if (s_technology[strlen(s_technology) - 1] != DELIMITER) {
		strcpy(szOperatingAccessTechnology, "EMPTY");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Operating Technology erwartet, aber erhalten ", s_technology);
		return;
	} else {
		s_technology[strlen(s_technology) - 1] = 0x00;
		long hex_signal = atoibf(s_technology, 16);
		if (hex_signal != 7 && hex_signal != 9) {
			strcpy(szOperatingAccessTechnology, "EMPTY");
			printDbgLevel(DebugExternIfWarning, "LTE-Modem: Operating Technology 7 oder 9 erwartet, aber erhalten ", s_technology);
			return;
		} else if (hex_signal == 7 && strcmp(szOperatingAccessTechnology, "LTE (M1)")) {
			strcpy(szOperatingAccessTechnology, "LTE (M1)");
			printDbgLevel(DebugAlways, "LTE-Modem: Operating Technology ", szOperatingAccessTechnology);
		} else if (hex_signal == 9 && strcmp(szOperatingAccessTechnology, "E-UTRAN (NB1)")) {
			strcpy(szOperatingAccessTechnology, "E-UTRAN (NB1)");
			printDbgLevel(DebugAlways, "LTE-Modem: Operating Technology ", szOperatingAccessTechnology);
		}
	}
}

void setSignalStrength(char *s_signal) {
	long hex_signal;
	if (s_signal == NULL || strlen(s_signal) == 0) {
		strcpy(szCSQ, "NaN");
		printDbgLevel(DebugExternIfWarning, s_module, "Signalantwort NULL oder leer");
		return;
	}
	if (strlen(s_signal) > 55) {
		strcpy(szCSQ, "NaN");
		printDbgLevel(DebugExternIfWarning, s_module, "Antwort auf Anfrage der Signalstärke zu lang");
		return;
	}
	if (strIn(s_signal, "OK")) {
		strcpy(szCSQ, "NoSignal");
		printDbgLevel(DebugAlways, s_module, "Kein Signal gefunden");
		return;
	}
	if (s_signal[strlen(s_signal) - 1] != DELIMITER) {
		strcpy(szCSQ, "NaN");
		printDbgLevel(DebugExternIfWarning, "LTE-Modem: Signal erwartet, aber erhalten ", s_signal);
		return;
	} else {
		s_signal[strlen(s_signal) - 1] = 0x00;
		hex_signal = atoibf(s_signal, 16);
		if (hex_signal == 0) {
			printDbgLevel(DebugExternIfWarning, "LTE-Modem: Signal erwartet, ist aber nach Umwandlung 0 ", s_signal);
			strcpy(szCSQ, "NaN");
			return;
		}
	}
	if (hex_signal > 0x71 && strcmp(szCSQ, "NaN")) {
		printDbgLevelHex(DebugExternIfWarning, "LTE-Modem: Signal zwischen 0x33 und 0x71 erwartet, ist aber größer als 0x71", hex_signal);
		strcpy(szCSQ, "NaN");
	} else if (hex_signal >= 0x61 && strcmp(szCSQ, "NoSignal")) {
		if (!(lte_err_state & NO_SIGNAL)) {
			lte_err_state |= NO_SIGNAL;
		}
		printDbgLevel(DebugAlways, s_module, "Kein Signal");
		strcpy(szCSQ, "NoSignal");
	} else if (hex_signal >= 0x5D) {
		if (strcmp(szCSQ, "Sig 1/5")) {
			printDbgLevel(DebugAlways, s_module, "Signalstärke 1/5");
			strcpy(szCSQ, "Sig 1/5");
		}
	} else if (hex_signal >= 0x52) {
		if (strcmp(szCSQ, "Sig 2/5")) {
			printDbgLevel(DebugAlways, s_module, "Signalstärke 2/5");
			strcpy(szCSQ, "Sig 2/5");
		}
	} else if (hex_signal >= 0x4B) {
		if (strcmp(szCSQ, "Sig 3/5")) {
			printDbgLevel(DebugAlways, s_module, "Signalstärke 3/5");
			strcpy(szCSQ, "Sig 3/5");
		}
	} else if (hex_signal >= 0x45) {
		if (strcmp(szCSQ, "Sig 4/5")) {
			printDbgLevel(DebugAlways, s_module, "Signalstärke 4/5");
			strcpy(szCSQ, "Sig 4/5");
		}
	} else if (hex_signal >= 0x33) {
		if (strcmp(szCSQ, "Sig 5/5")) {
			printDbgLevel(DebugAlways, s_module, "Signalstärke 5/5");
			strcpy(szCSQ, "Sig 5/5");
		}
	} else if (strcmp(szCSQ, "NaN")) {
		printDbgLevelHex(DebugAlways, "LTE-Modem: Signal zwischen 0x33 und 0x71 erwartet, ist aber kleiner als 0x33", hex_signal);
		strcpy(szCSQ, "NaN");
	}

	if (lte_err_state & NO_SIGNAL) {
		if (hex_signal < 0x61 && hex_signal >= 0x33) {
			lte_err_state &= ~NO_SIGNAL;
		}
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerSendPeriodicCmds()
//            fuegt das naechste der periodischen AT-Kommandos in cmd_buffer ein
//						
//Aktualisierte Var: cmd_buffer
//Version:		V1.0 M.S.
void OnTimerSendPeriodicCmds() {
	sendLTECmd(strct_periodic_cmds_to_send.cmds_and_funcs[strct_periodic_cmds_to_send.cur_cmd_idx].cmd, NULL, NULL);
	strct_periodic_cmds_to_send.cur_cmd_idx 
		= (strct_periodic_cmds_to_send.cur_cmd_idx + 1) 
		% strct_periodic_cmds_to_send.num_cmds;
}

#endif
