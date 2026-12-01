/*
 * mobileF_LAN.c
 *
 *  Created on: 08.03.2023
 *      Author: max.schleifer
 */

#include "init.h"

#ifdef deviceFAT6
#else


#include <string.h>

#include "hardware.h"
#include "timer.h"
#include "measurements/sm4_pin_config.h"
#include "seriell.h"
#include "utils.h"
#include "if_mobileF.h"
#include "syscon.h"


// Schritte, die fuer die Konfiguration erledigt werden sollen
// zur Sicherheit nummerieren, um zu imkrementieren
enum config_steps {
	no_config_steps_yet = 0,
	serial              = 1,
	autoconnect         = 2,
	telnet              = 3,
	https               = 4,
	secure_realport     = 5,
	telnet_server       = 6,
	tcp_server          = 7,
	ssh_server          = 8,
	securesocket        = 9,
	realport            = 10,
	lpd                 = 11,
	rlogin              = 12,
	rsh                 = 13,
	system              = 14,
	router              = 15,
	host                = 16,
	dns                 = 17,
	boot                = 18,
	restart							= 19,
	config_steps_done   = 20,
} config_step = no_config_steps_yet;

// Schritte innerhalb eines Konfigurationsschrittes
enum config_inner_step {
	no_config_inner_step = 0,
	asked_for_config     = 1,
	received_config      = 2,
	sent_config          = 3,
	config_step_done     = 4,
} config_inner_step;

// Anzahl an Versuchen, den aktuellen Konfigurationsschritt zu senden
uint8_t tries_in_config_step = 0;
// maximale Anzahl an Versuchen, einen Konfigurationsschritt zu senden
const uint8_t MAX_TRIES_IN_CONFIG_STEP = 3;

// ist nach Konfig reboot noetig? (Falls die Konfig geaendert werden musste)
bool is_reboot_necessary = false;			

// Zum Warten nach Reboot bis LAN-Modul sicher wieder hochgefahren ist
uint8_t m_Timer_wait_for_reboot;
void OnTimerWaitForReboot();

// Zeichenketten, die bei der Konfiguration immer gesendet werden
const char rci_request_start[]       = "<rci_request version=\"1.1\">";
const char rci_request_end[]         = "</rci_request>";
const char rci_query_setting_start[] = "<query_setting>";
const char rci_query_setting_end[]   = "</query_setting>";
const char rci_set_setting_start[]   = "<set_setting>";
const char rci_set_setting_end[]     = "</set_setting>";

// Wird ueber Syscon konfiguriert
struct config_to_set {
	struct autoconnect {
		char service[4];
		char address[81];
		char port[5];	
	} autoconnect;
	struct dns {
		char dns1[21];
		char dns2[21];
	} dns;
	struct boot {
		char is_autoip[4];
		char is_static[4];
		char is_dhcp[4];
		char ip[21];
		char subnet[21];
		char gateway[21];
	} boot;
} config_to_set = { 0 };

// zeigt an ob der Konfig-Modus angefragt wurde
bool config_mode_requested = false;

// gibt eine Debug-Ausgabe mit dem Text und dem Schritt aus
void printDbgConfigStep(t_DebugLevel level, char *text, enum config_steps step);
// Sendet Text ans LAN-Modul
void sendConfigToLAN(char *text);
// liest Zeichen vom LAN-Modul im Konfig-Mode
void readInConfigMode();
// fuehrt die Konfig-Schritte aus
void doConfig();
// fraegt nach der Konfiguration fuer step
void askForConfig(enum config_steps step);
void sendConfig(enum config_steps step);
void interpretConfigReply();

void LANtryConfigMode(bool on);



//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		ProcessLAN()
//						Fuehrt Konfig oder Kommunikation mit Server aus
//						Wird regelmaessig in ProcessMobileFInterface aufgerufen
//						
//Aktualisierte Var: 
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void ProcessLAN() {
	if (getcFlagMobileF(CONFIG_STILL_RUNNING)) {
		readInConfigMode();
		doConfig();
		return;
	}
	if (getcFlagMobileF(IS_REBOOTING))
		return;

	ProcessServer();

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		InitLAN()
//						Initialisiert das LAN-Modul und setzt die Konfig auf
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void InitLAN() {
	InitCom(COM_mobileF, br9600, paNone, db8, sb1);
	// DSR als Ausgang setzen, um Config Mode aktivieren zu koennen
	R_GPIO_PinDirectionSet(LAN_DSR, GPIO_DIRECTION_OUTPUT);
	// Konfig-Modus an
	LANtryConfigMode(true);
	StoppTimer(m_Timer_mobileF);
	// Reboot ist nach 60s sicher rum
	m_Timer_wait_for_reboot = SetTimer(60 * 1000, OnTimerWaitForReboot);
	StoppTimer(m_Timer_wait_for_reboot);

	tries_in_config_step = 0;

	setcFlagMobileF(CONFIG_STILL_RUNNING, SET_FLAG);

	/// MobileF ueber Syscon konfiguriert?
	if (t_IfNo == mobileFInterface) {
		printDbgLevel(DebugError, s_module, "mobileF Interface (LAN) nicht aktiv");
		return;
	}
	if (NULL == strstr(mobilefConfig->sz_mobilefId, "mobileF")) {
		printDbgLevel(DebugError, s_module, "mobileF nicht konfiguriert");
		mobileFInterface = t_IfConfError;
		return;
	}

	// Server setzen
	strncpy(config_to_set.autoconnect.address, mobilefConfig->sz_Server, strlen(mobilefConfig->sz_Server));
	// hat das Auslesen funktioniert?
	if (config_to_set.autoconnect.address[80] == '\0' && strlen(config_to_set.autoconnect.address) > 0) {
		DbgMobileF(DebugAlways, "Server", config_to_set.autoconnect.address);
	} else {
		printDbgLevel(DebugError, s_module, "Server konnte nicht aus SysconPro ausgelesen werden!");
		mobileFInterface = t_IfConfError;
		return;
	}

	// Port und Protokoll (http/https, 80/443) setzen
	is_encryption = !mobilefConfig->IpOptionA ? false : true;
	if (is_encryption) {
		// TODO: Wenn Verschluesselung moeglich ist, hier aendern
		is_encryption = false;
		printDbgLevel(DebugError, s_module, "Verschlüsselung ausgewählt, aber nicht möglich. Wird nicht aktiviert");
	}
	strcpy(config_to_set.autoconnect.port,    (is_encryption ? "443" : "80"));
	strcpy(config_to_set.autoconnect.service, (is_encryption ? "ssl" : "raw"));
	if (is_encryption) {
		DbgMobileF(DebugAlways, "", "verschlüsselte Kommunikation (Port 443, SSL)");
	} else {
		DbgMobileF(DebugAlways, "", "unverschlüsselte Kommunikation (Port 80, TCP)");
	}

	bool is_dhcp = mobilefConfig->IpUseDhcp;
	if (is_dhcp) {
		strcpy(config_to_set.boot.is_static, "off");
		strcpy(config_to_set.boot.is_dhcp,   "on");
		strcpy(config_to_set.boot.is_autoip, "on");
		strcpy(config_to_set.boot.ip,        "0.0.0.0");
		strcpy(config_to_set.boot.subnet,    "0.0.0.0");
		strcpy(config_to_set.boot.gateway,   "0.0.0.0");
		DbgMobileF(DebugAlways, "", "DHCP aktiv");
	} else {
		DbgMobileF(DebugAlways, "", "DHCP nicht aktiv");
		strcpy(config_to_set.boot.is_static, "on");
		strcpy(config_to_set.boot.is_dhcp,   "off");
		strcpy(config_to_set.boot.is_autoip, "on");
		// IP setzen
		strncpy(config_to_set.boot.ip, mobilefConfig->sz_IpAdr, strlen(mobilefConfig->sz_IpAdr));
		// hat das Auslesen funktioniert?
		if ('\0' == config_to_set.boot.ip[20] && strlen(config_to_set.boot.ip) > 0) {
			DbgMobileF(DebugAlways, "IP", config_to_set.boot.ip);
		} else {
			printDbgLevel(DebugError, s_module, "DHCP deaktiviert, aber IP konnte nicht eingelesen werden");
			mobileFInterface = t_IfConfError;
			return;
		}
		// Submask 
		strncpy(config_to_set.boot.subnet, mobilefConfig->sz_IpSubnetMask, strlen(mobilefConfig->sz_IpSubnetMask));
		// hat das Auslesen funktioniert?
		if ('\0' == config_to_set.boot.subnet[20] && strlen(config_to_set.boot.subnet) > 0) {
			DbgMobileF(DebugAlways, "Submask", config_to_set.boot.subnet);
		} else {
			printDbgLevel(DebugError, s_module, "DHCP deaktiviert, aber Submask konnte nicht eingelesen werden");
			mobileFInterface = t_IfConfError;
			return;
		}
		// Gateway setzen
		strncpy(config_to_set.boot.gateway, mobilefConfig->sz_IpGateWay, strlen(mobilefConfig->sz_IpGateWay));
		// hat das Auslesen funktioniert?
		if ('\0' == config_to_set.boot.gateway[20] && strlen(config_to_set.boot.gateway) > 0) {
			DbgMobileF(DebugAlways, "Gateway", config_to_set.boot.gateway);
		} else if ('\0' != config_to_set.boot.gateway[20]) {
			printDbgLevel(DebugError, s_module, "DHCP deaktiviert, aber Gateway konnte nicht eingelesen werden");
			mobileFInterface = t_IfConfError;
			return;
		} 
	}

	// DNS1
	strncpy(config_to_set.dns.dns1, mobilefConfig->sz_DNS1, strlen(mobilefConfig->sz_DNS1));
	// hat das Auslesen funktioniert?
	if ('\0' == config_to_set.dns.dns1[20] && strlen(config_to_set.dns.dns1) > 0) {
		DbgMobileF(DebugAlways, "DNS1", config_to_set.dns.dns1);
	} else if ('\0' != config_to_set.dns.dns1[20] || (!is_dhcp && 0 == strlen(config_to_set.dns.dns1))) {
		printDbgLevel(DebugError, s_module, "Fehler beim DNS1 Auslesen");
		mobileFInterface = t_IfConfError;
		return;
	} else {
		strcpy(config_to_set.dns.dns1, "0.0.0.0");
		DbgMobileF(DebugAlways, "", "Kein DNS1 angegeben");
	}

	// DNS2
	strncpy(config_to_set.dns.dns2, mobilefConfig->sz_DNS2, strlen(mobilefConfig->sz_DNS2));
	// hat das Auslesen funktioniert?
	if ('\0' == config_to_set.dns.dns2[20] && strlen(config_to_set.dns.dns2) > 0) {
		DbgMobileF(DebugAlways, "DNS2", config_to_set.dns.dns2);
	} else if (('\0' != config_to_set.dns.dns2[20]) || (!is_dhcp && 0 == strlen(config_to_set.dns.dns2))) {
		printDbgLevel(DebugError, s_module, "Fehler beim DNS2 Auslesen");
		mobileFInterface = t_IfConfError;
		return;
	} else {
		strcpy(config_to_set.dns.dns2, "0.0.0.0");
		DbgMobileF(DebugAlways, "", "Kein DNS2 angegeben");
	}
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		doConfig()
//						Fuehrt die Konfig-Schritte aus, um das Modul
//						in Betrieb zu setzen. Falls die Konfiguration
//						geaendert wurde, wird das Modul neugestartet und 
//						die Kommunikation mit dem Server beginnt nach 60s
//						
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void doConfig() {
	// Auf letzte Konfig-Nachricht keine Antwort erhalten
	if (getcFlagMobileF(IS_CONFIG_REPLY_TIMEOUT)) {
		// Nochmal probieren
		if (tries_in_config_step < MAX_TRIES_IN_CONFIG_STEP) {
			printDbgLevel(DebugExternIfWarning, s_module, "Timeout: Ein Konfig-Schritt fehlgeschlagen. Wiederholung wird gestartet");
			tries_in_config_step++;
		// Aufgeben
		} else {
			printDbgLevel(DebugError, s_module, "Fehler: Ein Konfig-Schritt endgültig fehlgeschlagen. Stopp MobileF!");
			mobileFInterface = t_IfConfError;
			config_step = no_config_steps_yet;
			tries_in_config_step = 0;
		}
		config_inner_step = no_config_inner_step;
		reset_rx_buffer();
		setcFlagMobileF(IS_CONFIG_REPLY_TIMEOUT, UNSET_FLAG);
		return;
	}

	if (!config_mode_requested && getcFlagMobileF(TCP_MODE))
		printDbgLevel(DebugExternIfWarning, s_module, "Konfiguration nicht fertig, aber Konfigurationsmodus nicht aktiv und nicht angefragt (doConfig)");
	else if (getcFlagMobileF(TCP_MODE))
		return;

	if (!getcFlagMobileF(READY_TO_SEND_AGAIN))
		return;

	// Konfig startet jetzt mit serial
	if (config_step == no_config_steps_yet)
		config_step = serial;
	// Konfig ist durch
	else if (config_step == restart) {
		// Neustart noetig
		if (is_reboot_necessary) {
			printDbgLevel(DebugAlways, s_module, "Änderung in Konfig, Reboot wird gestartet (60s)");
			sendConfigToLAN((char *)rci_request_start);
			sendConfigToLAN("<reboot></reboot>");
			sendConfigToLAN((char *)rci_request_end);
			ReStartTimer(m_Timer_wait_for_reboot);
			setcFlagMobileF(IS_REBOOTING, SET_FLAG);
		// direkt los
		} else {
			printDbgLevel(DebugExternIfInfo, s_module, "Keine Ä„nderung in Konfig, kein Reboot, MobileF-Timer los");
			setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
			ReStartTimer(m_Timer_ready_to_send_again);
			ReStartTimer(m_Timer_mobileF);
		}
		config_step++;
		config_inner_step = no_config_inner_step;
	// Es kann losgehen
	} else if (config_step > restart) {
		printDbgLevel(DebugAlways, s_module, "Konfig erfolgreich");
		strcpy(szCurrentModem, "Connect-ME");
		LANtryConfigMode(false);
		setcFlagMobileF(CONFIG_STILL_RUNNING, UNSET_FLAG);
		config_step = no_config_steps_yet;
		config_inner_step = no_config_inner_step;
	// Konfig laeuft noch
	} else {
		// naechster Schritt startet
		if (no_config_inner_step == config_inner_step) {
			printDbgConfigStep(DebugExternIfInfo, "Konfig-Step starten ", config_step);
			ReStartTimer(m_Timer_config_reply_timeout);
			askForConfig(config_step);
			config_inner_step = asked_for_config;	
		// Konfig senden
		} else if (received_config == config_inner_step) {
			ReStartTimer(m_Timer_config_reply_timeout);
			printDbgConfigStep(DebugExternIfInfo, "Konfig senden       ", config_step);
			sendConfig(config_step);	
			config_inner_step = sent_config;	
		// Schritt fertig -> naechster folgt
		} else if (config_step_done == config_inner_step) {
			printDbgConfigStep(DebugExternIfInfo, "Konfig-Step fertig  ", config_step);
			config_inner_step = no_config_inner_step;
			config_step++;
			tries_in_config_step = 0;
		}
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		sendConfig(enum config_steps step)
//						sendet den Konfig-Step step an das LAN-Modul
//						
//Aktualisierte Var: config_inner_step
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void sendConfig(enum config_steps step) {
	config_inner_step = sent_config;
	sendConfigToLAN((char *)rci_request_start);
	sendConfigToLAN((char *)rci_set_setting_start);
	switch (step) {
		case serial:
			sendConfigToLAN("<serial><desc>COM11</desc></serial>");
			break;
		case autoconnect:
			sendConfigToLAN("<autoconnect>");
			sendConfigToLAN("<state>on</state><trigger>data</trigger>");
			sendConfigToLAN("<service>");
			sendConfigToLAN(config_to_set.autoconnect.service);
			sendConfigToLAN("</service>");
			sendConfigToLAN("<address>");
			sendConfigToLAN(config_to_set.autoconnect.address);
			sendConfigToLAN("</address>");
			sendConfigToLAN("<port>");
			sendConfigToLAN(config_to_set.autoconnect.port);
			sendConfigToLAN("</port>");
			sendConfigToLAN("<keepalive>off</keepalive>");
			sendConfigToLAN("</autoconnect>");
			break;
		case telnet:
			sendConfigToLAN("<telnet><state>off</state></telnet>");
			break;
		case https:
			sendConfigToLAN("<https><state>off</state></https>");
			break;
		case secure_realport:
			sendConfigToLAN("<secure_realport><state>off</state></secure_realport>");
			break;
		case telnet_server:
			sendConfigToLAN("<telnet_server><state>off</state></telnet_server>");
			break;
		case tcp_server:
			sendConfigToLAN("<tcp_server><state>off</state></tcp_server>");
			break;
		case ssh_server:
			sendConfigToLAN("<ssh_server><state>off</state></ssh_server>");
			break;
		case securesocket:
			sendConfigToLAN("<securesocket><state>off</state></securesocket>");
			break;
		case realport:
			sendConfigToLAN("<realport><state>off</state></realport>");
			break;
		case lpd:
			sendConfigToLAN("<lpd><state>off</state></lpd>");
			break;
		case rlogin:
			sendConfigToLAN("<rlogin><state>off</state></rlogin>");
			break;
		case rsh:
			sendConfigToLAN("<rsh><state>off</state></rsh>");
			break;
		case system:
			sendConfigToLAN("<system>");
			sendConfigToLAN("<contact>Schraner GmbH</contact>");
			sendConfigToLAN("<location>Eltersdorf</location>");
			sendConfigToLAN("<description>SM4</description>");
			sendConfigToLAN("</system>");
			break;
		case router:
			sendConfigToLAN("<router><ipForwardingEnabled>off</ipForwardingEnabled></router>");
			break;
		case host:
			sendConfigToLAN("<host><name>WebAccessor</name></host>");
			break;
		case dns:
			sendConfigToLAN("<dns>");
			sendConfigToLAN("<dns1>");
			sendConfigToLAN(config_to_set.dns.dns1);
			sendConfigToLAN("</dns1>");
			sendConfigToLAN("<dns2>");
			sendConfigToLAN(config_to_set.dns.dns2);
			sendConfigToLAN("</dns2>");
			sendConfigToLAN("</dns>");
			break;
		case boot:
			sendConfigToLAN("<boot>");
			sendConfigToLAN("<autoip>");
			sendConfigToLAN(config_to_set.boot.is_autoip);
			sendConfigToLAN("</autoip>");
			sendConfigToLAN("<static>");
			sendConfigToLAN(config_to_set.boot.is_static);
			sendConfigToLAN("</static>");
			sendConfigToLAN("<dhcp>");
			sendConfigToLAN(config_to_set.boot.is_dhcp);
			sendConfigToLAN("</dhcp>");
			sendConfigToLAN("<ip>");
			sendConfigToLAN(config_to_set.boot.ip);
			sendConfigToLAN("</ip>");
			sendConfigToLAN("<subnet>");
			sendConfigToLAN(config_to_set.boot.subnet);
			sendConfigToLAN("</subnet>");
			sendConfigToLAN("<gateway>");
			sendConfigToLAN(config_to_set.boot.gateway);
			sendConfigToLAN("</gateway>");
			sendConfigToLAN("</boot>");
			break;
	}
	sendConfigToLAN((char *)rci_set_setting_end);
	sendConfigToLAN((char *)rci_request_end);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		askForConfig(enum config_steps step)
//						fragt das LAN-Modul nach der Konfig fuer step
//						
//Aktualisierte Var: config_inner_step
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void askForConfig(enum config_steps step) {
	config_inner_step = asked_for_config;
	sendConfigToLAN((char *)rci_request_start);
	sendConfigToLAN((char *)rci_query_setting_start);
	switch (step) {
		case serial:
			sendConfigToLAN("<serial></serial>");
			break;
		case autoconnect:
			sendConfigToLAN("<autoconnect></autoconnect>");
			break;
		case telnet:
			sendConfigToLAN("<telnet></telnet>");
			break;
		case https:
			sendConfigToLAN("<https></https>");
			break;
		case secure_realport:
			sendConfigToLAN("<secure_realport></secure_realport>");
			break;
		case telnet_server:
			sendConfigToLAN("<telnet_server></telnet_server>");
			break;
		case tcp_server:
			sendConfigToLAN("<tcp_server></tcp_server>");
			break;
		case ssh_server:
			sendConfigToLAN("<ssh_server></ssh_server>");
			break;
		case securesocket:
			sendConfigToLAN("<securesocket></securesocket>");
			break;
		case realport:
			sendConfigToLAN("<realport></realport>");
			break;
		case lpd:
			sendConfigToLAN("<lpd></lpd>");
			break;
		case rlogin:
			sendConfigToLAN("<rlogin></rlogin>");
			break;
		case rsh:
			sendConfigToLAN("<rsh></rsh>");
			break;
		case system:
			sendConfigToLAN("<system></system>");
			break;
		case router:
			sendConfigToLAN("<router></router>");
			break;
		case host:
			sendConfigToLAN("<host></host>");
			break;
		case dns:
			sendConfigToLAN("<dns></dns>");
			break;
		case boot:
			sendConfigToLAN("<boot></boot>");
			break;
	}
	sendConfigToLAN((char *)rci_query_setting_end);
	sendConfigToLAN((char *)rci_request_end);
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		interpretConfigReply()
//						Interpretiert die in rx_buffer enthaltene Konfig-Antwort
//						vom LAN-Modul und setzt je nach vorherigem Status von
//						config_inner_step und erhaltener Antwort config_inner_step
//						und is_reboot_necessary
//						
//Aktualisierte Var: config_inner_step, is_reboot_necessary
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void interpretConfigReply() {
	/* System:
	 * - Wenn nach Konfig gefragt wurde, wird entschieden ob die so passt
	 *   oder ob die richtige Konfig gesendet werden muss
	 *   (config_inner_step direkt = config_step_done oder config_inner_step
	 *   = received_config und is_reboot_necessary = true)
	 * - Wenn die Konfig gesendet wurde und die Bestaetigung zurueckkommt, 
	 *   dann config_inner_step = config_step_done
	 * - Wenn Unerwartetes passiert: Fehlermeldung
	 */
	// TODO: Warum manchmal 0 vorne?
	if (mobF_rx_buffer[0] == 0)
		mobF_rx_buffer[0] = ' ';
	char s_buf[128] = {0};
	switch (config_step) {
		case serial:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "></desc")) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == asked_for_config)
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "serial /"))
					config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
					printDbgLevel(DebugExternIfWarning, "LAN-Modul: Serial-Konfig n. erfolgreich ", mobF_rx_buffer);
			else 
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (serial)");
			break;
		case autoconnect:
			if (config_inner_step == asked_for_config) {
				if (strstr(mobF_rx_buffer, "<state>on</state>")
						&& strstr(mobF_rx_buffer, "<trigger>data</trigger>")
						&& strstr(mobF_rx_buffer, config_to_set.autoconnect.service)
						&& strstr(mobF_rx_buffer, config_to_set.autoconnect.address)
						&& strstr(mobF_rx_buffer, "<keepalive>off</keepalive>")
						&& strstr(mobF_rx_buffer, config_to_set.autoconnect.port))
					config_inner_step = config_step_done;
				else {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
				}
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "<autoconnect />"))
					config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
					printDbgLevel(DebugExternIfWarning, "LAN-Modul: Autoconnect-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (autoconnect)");
			break;
		case telnet:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "telnet /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: Telnet-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (telnet)");
			break;
		case https:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "https /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: https-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (https)");
			break;
		case secure_realport:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "secure_realport /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: secure_realport-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (secure_realport)");
			break;
		case telnet_server:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "telnet_server /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: telnet_server-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (telnet_server)");
			break;
		case tcp_server:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "tcp_server /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: tcp_server-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (tcp_server)");
			break;
		case ssh_server:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "ssh_server /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: ssh_server-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (ssh_server)");
			break;
		case securesocket:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "securesocket /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: securesocket-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (securesocket)");
			break;
		case realport:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "realport /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: realport-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (realport)");
			break;
		case lpd:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "lpd /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: lpd-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (lpd)");
			break;
		case rlogin:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "rlogin /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: rlogin-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (rlogin)");
			break;
		case rsh:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "<state>off</state>"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "rsh /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: rsh-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (rsh)");
			break;
		case system:
			if (config_inner_step == asked_for_config 
					&& (strstr(mobF_rx_buffer, "></contact") || strstr(mobF_rx_buffer, "></location")
						|| strstr(mobF_rx_buffer, "></description"))) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == asked_for_config)
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "system /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: system-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (system)");
			break;
		case router:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "off"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "router /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: router-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (router)");
			break;
		case host:
			if (config_inner_step == asked_for_config && strstr(mobF_rx_buffer, "WebAccessor"))
				config_inner_step = config_step_done;
			else if (config_inner_step == asked_for_config) {
				is_reboot_necessary = true;	
				config_inner_step = received_config;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "host /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: host-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (host)");
			break;
		case dns:
			if (config_inner_step == asked_for_config) {
				strcat(s_buf, "1>");
				strcat(s_buf, config_to_set.dns.dns1);
		 		if (!strstr(mobF_rx_buffer, s_buf)) {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
					return;
				}
				memset(s_buf, 0, 128);
				strcat(s_buf, "2>");
				strcat(s_buf, config_to_set.dns.dns2);
				if (!strstr(mobF_rx_buffer, s_buf)) {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
					return;
				}
				config_inner_step = config_step_done;
				return;
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "dns /"))
				config_inner_step = config_step_done;
			else if (config_inner_step == sent_config)
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: DNS-Konfig n. erfolgreich ", mobF_rx_buffer);
			else
				printDbgLevel(DebugExternIfWarning, s_module, "Konfigantwort erhalten, aber n. erwartet (dns)");
			break;
		case boot:
			if (config_inner_step == asked_for_config) {
				// static Parameter pruefen
				strcat(s_buf, "<static>");
				strcat(s_buf, config_to_set.boot.is_static);
				if (!strstr(mobF_rx_buffer, s_buf)) {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
					return;
				}
				// dhcp aktiv Parameter pruefen
				memset(s_buf, 0, 128);
				strcat(s_buf, "<dhcp>");
				strcat(s_buf, config_to_set.boot.is_dhcp);
				if (!strstr(mobF_rx_buffer, s_buf)) {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
					return;
				}
				// autoip aktiv Parameter pruefen
				memset(s_buf, 0, 128);
				strcat(s_buf, "<autoip>");
				strcat(s_buf, config_to_set.boot.is_autoip);
				if (!strstr(mobF_rx_buffer, s_buf)) {
					is_reboot_necessary = true;	
					config_inner_step = received_config;
					return;
				}
				// selbst gewaehlte IP
				if (!strcmp(config_to_set.boot.is_static, "off")) {
					char *ip_ptr;
					char *ip_end_ptr;
					uint8_t ip_len = 0;
					// IP auslesen
					ip_ptr = strstr(mobF_rx_buffer, "<ip>");
					ip_end_ptr = strstr(mobF_rx_buffer, "</ip>");
					if (ip_ptr && ip_end_ptr) {
						ip_ptr += 4;
						ip_len = ip_end_ptr - ip_ptr;
						CommTxString(COM1, "IP: ");
						for (int i = 0; i < ip_len; i++) {
							CommTxChar(COM1, *ip_ptr);
							ip_ptr++;
						}
						CommTxChar(COM1, '\n');
						strncpy(mobilefConfig->sz_IpAdr, ip_ptr, ip_len);
						strncpy(config_to_set.boot.ip, ip_ptr, ip_len);
					} else {
						printDbgLevel(DebugExternIfWarning, "LAN-Modul: IP-Adresse konnte nicht aus Konfig gelesen werden ", mobF_rx_buffer);
					}
					// subnet auslesen
					ip_ptr = strstr(mobF_rx_buffer, "<subnet>");
					ip_end_ptr = strstr(mobF_rx_buffer, "</subnet>");
					if (ip_ptr && ip_end_ptr) {
						ip_ptr += 8;
						ip_len = ip_end_ptr - ip_ptr;
						CommTxString(COM1, "Subnet: ");
						for (int i = 0; i < ip_len; i++) {
							CommTxChar(COM1, *ip_ptr);
							ip_ptr++;
						}
						CommTxChar(COM1, '\n');
						strncpy(mobilefConfig->sz_IpSubnetMask, ip_ptr, ip_len);
						strncpy(config_to_set.boot.subnet, ip_ptr, ip_len);
					} else {
						printDbgLevel(DebugExternIfWarning, "LAN-Modul: Submask-Adresse konnte nicht aus Konfig gelesen werden ", mobF_rx_buffer);
					}
					// gateway auslesen
					ip_ptr = strstr(mobF_rx_buffer, "<gateway>");
					ip_end_ptr = strstr(mobF_rx_buffer, "</gateway>");
					if (ip_ptr && ip_end_ptr) {
						ip_ptr += 9;
						ip_len = ip_end_ptr - ip_ptr;
						CommTxString(COM1, "Gateway: ");
						for (int i = 0; i < ip_len; i++) {
							CommTxChar(COM1, *ip_ptr);
							ip_ptr++;
						}
						CommTxChar(COM1, '\n');
						strncpy(mobilefConfig->sz_IpGateWay, ip_ptr, ip_len);
						strncpy(config_to_set.boot.subnet, ip_ptr, ip_len);
					} else {
						printDbgLevel(DebugExternIfWarning, "LAN-Modul: Gateway-Adresse konnte nicht aus Konfig gelesen werden ", mobF_rx_buffer);
					}
					// Boot-Konfig schon korrekt
					config_inner_step = config_step_done;
				} else {
					// IP Parameter pruefen
					memset(s_buf, 0, 128);
					strcat(s_buf, "<ip>");
					strcat(s_buf, config_to_set.boot.ip);
					if (!strstr(mobF_rx_buffer, s_buf)) {
						is_reboot_necessary = true;	
						config_inner_step = received_config;
						return;
					}
					// Subnet Parameter pruefen
					memset(s_buf, 0, 128);
					strcat(s_buf, "<subnet>");
					strcat(s_buf, config_to_set.boot.subnet);
					if (!strstr(mobF_rx_buffer, s_buf)) {
						is_reboot_necessary = true;	
						config_inner_step = received_config;
						return;
					}
					// Gateway Parameter pruefen
					memset(s_buf, 0, 128);
					strcat(s_buf, "<gateway>");
					strcat(s_buf, config_to_set.boot.gateway);
					if (!strstr(mobF_rx_buffer, s_buf)) {
						is_reboot_necessary = true;	
						config_inner_step = received_config;
						return;
					}
					// Boot-Konfig schon korrekt
					config_inner_step = config_step_done;
				}
			} else if (config_inner_step == sent_config && strstr(mobF_rx_buffer, "boot /")) {
					config_inner_step = config_step_done;
			} else {
				printDbgLevel(DebugExternIfWarning, "LAN-Modul: Konfigantwort erhalten, aber nicht erwartet (boot) ", mobF_rx_buffer);
			}
			break;
		default:
				printDbgLevel(DebugExternIfWarning, s_module, "interpretKonfigReply, aber Konfig schon fertig");
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		sendConfigToLAN()
//						sendet die Konfig text ans LAN-Modul
//						
//Aktualisierte Var: 
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void sendConfigToLAN(char *text) {
	if (TraceMobileF == traceLevel) {
		CommTxString(COM1, text);
		CommTxChar(COM1, '\n');
	}
	CommTxString(COM_mobileF, text);
}


//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		readInConfigMode()
//						Liest Zeichen vom LAN-Modul im Konfig-Modus.
//						Macht nichts, wenn nicht CONFIG_STILL_RUNNING.
//						Startet die Interpretation der Nachricht, wenn 
//						sie vollstaendig ist 
//						
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void readInConfigMode() {
	// Konfig schon durch -> zurueck
	if (!getcFlagMobileF(CONFIG_STILL_RUNNING))
		return;
	uint8_t c;
	while (SCI_SUCCESS == R_SCI_Receive(SCI_mobileF_handle, &c, 1)) {
		mobF_rx_buffer[mobF_rx_buffer_idx] = c;

		if (!config_mode_requested && getcFlagMobileF(TCP_MODE)) {
			printDbgLevel(DebugExternIfWarning, s_module, "Konfiguration nicht fertig, aber Konfigurationsmodus nicht aktiv und nicht angefragt (readInConfigMode)");
		// LANtryConfigMode(true) wurde ausgefuehrt und jetzt wird die Bestaetigung erwartet
		} else if (config_mode_requested && getcFlagMobileF(TCP_MODE)) {
			if (strstr(mobF_rx_buffer, "</rci_request>")) {
				// Konfig-Modus aktiv
				setcFlagMobileF(TCP_MODE, UNSET_FLAG);
				reset_rx_buffer();
			}
		// Bin schon im Konfig-Modus
		} else if (!getcFlagMobileF(TCP_MODE)) {
			// Nachricht fertig empfangen -> interpretieren
			if (!strncmp(&mobF_rx_buffer[mobF_rx_buffer_idx - 11], "</rci_reply>", 12)) {
				ReStartTimer(m_Timer_ready_to_send_again);
				setcFlagMobileF(READY_TO_SEND_AGAIN, UNSET_FLAG);
				interpretConfigReply();
				reset_rx_buffer();
			}
		}

		mobF_rx_buffer_idx++;
		if ((MOBF_RX_BUFFER_SIZE - 1) == mobF_rx_buffer_idx) {
			reset_rx_buffer();
			printDbgLevel(DebugError, s_module, "Pufferüberlauf im Eingangspuffer");
			LANtryConfigMode(false);		// sicherheitshalber
		}
	}

}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		LANtryConfigMode(bool on)
//						Setzt Pin LAN_DSR je nach on, um Konfig-Mode zu
//						betreten/verlassen. Wenn Konfig-Modus betreten wird,
//						schickt das Modul eine Nachricht als Bestaetigung.
//						
//Aktualisierte Var: cFlagMobileF, Pin LAN_DSR, config_mode_requested
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void LANtryConfigMode(bool on) {
	if (on) {
		DbgMobileF(DebugExternIfInfo, "", "Konfig-Modus an");
		R_GPIO_PinWrite(LAN_DSR, GPIO_LEVEL_LOW);
		config_mode_requested = true;
	} else {
		DbgMobileF(DebugExternIfInfo, "", "Konfig-Modus aus");
		R_GPIO_PinWrite(LAN_DSR, GPIO_LEVEL_HIGH);
		config_mode_requested = false;
	}
	// Wird auf UNSET gesetzt, wenn die Bestaetigung vom Modul kommt (im Falle von on)
	setcFlagMobileF(TCP_MODE, SET_FLAG);
}



//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		printDbgConfigStep(t_DebugLevel level, char *text, enum config_steps step)
//						fuehrt printDbgLevel(level, ...) mit text und dem Namen des steps aus
//						
//Aktualisierte Var:
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void printDbgConfigStep(t_DebugLevel level, char *text, enum config_steps step) {
	switch (step) {
		case no_config_steps_yet:
			printDbgLevel(level, text, "Noch keine Konfig begonnen");
			break;	
		case serial:
			printDbgLevel(level, text, "Serial");
			break;	
		case autoconnect:
			printDbgLevel(level, text, "Autoconnect");
			break;
		case telnet:
			printDbgLevel(level, text, "Telnet");
			break;
		case https:
			printDbgLevel(level, text, "https");
			break;
		case secure_realport:
			printDbgLevel(level, text, "secure realport");
			break;
		case telnet_server:
			printDbgLevel(level, text, "telnet server");
			break;
		case tcp_server:
			printDbgLevel(level, text, "tcp server");
			break;
		case ssh_server:
			printDbgLevel(level, text, "ssh server");
			break;
		case securesocket:
			printDbgLevel(level, text, "securesocket");
			break;
		case realport:
			printDbgLevel(level, text, "realport");
			break;
		case lpd:
			printDbgLevel(level, text, "lpd");
			break;
		case rlogin:
			printDbgLevel(level, text, "rlogin");
			break;
		case rsh:
			printDbgLevel(level, text, "rsh");
			break;
		case system:
			printDbgLevel(level, text, "system");
			break;
		case router:
			printDbgLevel(level, text, "router");
			break;
		case host:
			printDbgLevel(level, text, "host");
			break;
		case dns:
			printDbgLevel(level, text, "dns");
			break;
		case boot:
			printDbgLevel(level, text, "boot");
			break;
		case restart:
			printDbgLevel(level, text, "Neustart");
			break;
		case config_steps_done:
			printDbgLevel(level, text, "Alle Konfig-Schritte durch");
			break;
	}
}

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//Funktion:		OnTimerWaitForReboot()
//						Zeigt an, wenn die Zeit, die fuer das Rebooten nach 
//						einer Konfig-Aenderung eingeplant wird, rum ist.
//						Startet den mobileF-Timer
//						
//Aktualisierte Var: cFlagMobileF
//Version:		V1.0 M.S.
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
void OnTimerWaitForReboot() {
	setcFlagMobileF(IS_REBOOTING, UNSET_FLAG);
	printDbgLevel(DebugAlways, s_module, "MobileF-Timer los nach Reboot");
	StoppTimer(m_Timer_wait_for_reboot);
	ReStartTimer(m_Timer_mobileF);
}
#endif
