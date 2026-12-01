/*
 * string_constants.c
 *
 *  Created on: 02.07.2024
 *      Author: max.schleifer
 *
 *  SH240819 FR hinzu:  google-uebersetzer
 */
 
 /*Noch hinzu: 
 * "ANSTEUERUNG" fuer Brandfall
 * Gruppe UeE: "000000AUEET"
 */
 

#include <stdio.h>
#include <string.h>

#include "strings.h"

#include "utils.h"
#include "rtc.h"

/// -----------------------------------------------------------------------------
/// 1. Sprachen definieren
/// -----------------------------------------------------------------------------


enum language_t currentLanguage = DE;

extern const char *const s_language[] = {
	[DE] = "Deutsch",
	[EN] = "English",
	[CZ] = "Czech",
	[FR] = "French",
};


/// -----------------------------------------------------------------------------
/// 2. Strings fuer szGruppe einer Meldung (Systemstoerung, Systemabschaltung, ...)
/// -----------------------------------------------------------------------------


// 2.1 Systemabschaltungen
// 2.1.1 Konstanten
const char *const s_gruppe_abschaltung_akustik 						= "000000AAKUS";
const char *const s_gruppe_abschaltung_brandfallsteuerung = "000000ABFST";
const char *const s_gruppe_abschaltung_deckel 						= "000000ADECK";
const char *const s_gruppe_abschaltung_steuergruppe				= "000000ASTGR";
const char *const s_gruppe_abschaltung_tastatur						= "000000ATAST";

// 2.1.2 Funktionen
// 2.1.2.1 Mit Argumenten
char s_gruppe_abschaltung_loescheinrichtung[12];
char *get_s_gruppe_abschaltung_loescheinrichtung(uint8_t loescheinrichtungs_number) {
	memset(s_gruppe_abschaltung_loescheinrichtung, 0, sizeof(s_gruppe_abschaltung_loescheinrichtung));
	snprintf(s_gruppe_abschaltung_loescheinrichtung, sizeof(s_gruppe_abschaltung_loescheinrichtung), "000000ALOE%u", loescheinrichtungs_number % 10);
	return s_gruppe_abschaltung_loescheinrichtung;
}

char s_gruppe_abschaltung_uee[12];
char *get_s_gruppe_abschaltung_uee(uint8_t uee_number) {
	memset(s_gruppe_abschaltung_uee, 0, sizeof(s_gruppe_abschaltung_uee));
	snprintf(s_gruppe_abschaltung_uee, sizeof(s_gruppe_abschaltung_uee), "000000AUEE%u", uee_number % 10);
	return s_gruppe_abschaltung_uee;
}


// 2.2 Systemstoerungen
// 2.2.1 Konstanten
const char *const s_gruppe_sammelstoerung									= "000000SALLG";
const char *const s_gruppe_stoerung_akustik               = "000000SAKUS";
const char *const s_gruppe_stoerung_batterie							= "000000SAKKU";
const char *const s_gruppe_stoerung_brandfallsteuerung    = "000000SBFST";
const char *const s_gruppe_stoerung_erde               		= "000000SERDE";
const char *const s_gruppe_stoerung_espa									= "000000SESPA";
const char *const s_gruppe_stoerung_flash									= "000000SFLAS";
const char *const s_gruppe_stoerung_loop									= "000000SLOOP";
const char *const s_gruppe_stoerung_mobilef  							= "000000SMOBF";
const char *const s_gruppe_stoerung_netz									= "000000SNETZ";
const char *const s_gruppe_stoerung_sabotage              = "000000SSABO";
const char *const s_gruppe_stoerung_schnittstelle					= "000000SSCHN";
const char *const s_gruppe_stoerung_spannungsversorgung		= "000000SSTRV";
const char *const s_gruppe_stoerung_drahtbruch						= "000000SDRTB";


const char *const s_gruppe_fat_fehlt 											= "000000SFAT0";
const char *const s_gruppe_fbf_fehlt 											= "000000SFBF0";
const char *const s_gruppe_fbfc_fehlt 										= "000000SFBFC";
const char *const s_gruppe_sit_fehlt 											= "000000SSIT0";
const char *const s_gruppe_webaccessor_fehlt 							= "000000SYXSB";
const char *const s_gruppe_fba_fehlt 											= "000000SFBA0";

// 2.2.2 Funktionen
// 2.2.2.1 Mit Argumenten
char s_gruppe_stoerung_com[12];
char *get_s_gruppe_stoerung_com(uint8_t com_number) {
	memset(s_gruppe_stoerung_com, 0, sizeof(s_gruppe_stoerung_com));
	snprintf(s_gruppe_stoerung_com, sizeof(s_gruppe_stoerung_com), "000000SCOM%u", com_number % 10);
	return s_gruppe_stoerung_com;
}

char s_gruppe_stoerung_loescheinrichtung[12];
char *get_s_gruppe_stoerung_loescheinrichtung(uint8_t loescheinrichtungs_number) {
	memset(s_gruppe_stoerung_loescheinrichtung, 0, sizeof(s_gruppe_stoerung_loescheinrichtung));
	snprintf(s_gruppe_stoerung_loescheinrichtung, sizeof(s_gruppe_stoerung_loescheinrichtung), "000000SLOE%u", loescheinrichtungs_number % 10);
	return s_gruppe_stoerung_loescheinrichtung;
}

char s_gruppe_stoerung_schleichender_drahtbruch[12];
char *get_s_gruppe_stoerung_schleichender_drahtbruch(uint8_t device, bool is_channel1) {
	memset(s_gruppe_stoerung_schleichender_drahtbruch, 0, sizeof(s_gruppe_stoerung_schleichender_drahtbruch));
	snprintf(s_gruppe_stoerung_schleichender_drahtbruch, sizeof(s_gruppe_stoerung_schleichender_drahtbruch), "%02uSDRAHTBR%s", device, is_channel1 ? "1" : "2");
	return s_gruppe_stoerung_schleichender_drahtbruch;
}

char s_gruppe_stoerung_stromausgang[12];
char *get_s_gruppe_stoerung_stromausgang(uint8_t ausgang) {
	memset(s_gruppe_stoerung_stromausgang, 0, sizeof(s_gruppe_stoerung_stromausgang));
	snprintf(s_gruppe_stoerung_stromausgang, sizeof(s_gruppe_stoerung_stromausgang), "000000SSTA%u", ausgang % 10);
	return s_gruppe_stoerung_stromausgang;
}

char s_gruppe_stoerung_spannung[12];
char *get_s_gruppe_stoerung_spannung(uint8_t device, uint8_t kanal) {
	memset(s_gruppe_stoerung_spannung, 0, sizeof(s_gruppe_stoerung_spannung));
	snprintf(s_gruppe_stoerung_spannung, sizeof(s_gruppe_stoerung_spannung), "%01uSVOLTAGE%02u", kanal, device);
	return s_gruppe_stoerung_spannung;
}

char s_gruppe_stoerung_system[12];
char *get_s_gruppe_stoerung_system(uint8_t system_number) {
	memset(s_gruppe_stoerung_system, 0, sizeof(s_gruppe_stoerung_system));
	snprintf(s_gruppe_stoerung_system, sizeof(s_gruppe_stoerung_system), "000000SSYS%u", system_number % 10);
	return s_gruppe_stoerung_system;
}

char s_gruppe_stoerung_uee[12];
char *get_s_gruppe_stoerung_uee(uint8_t uee_number) {
	memset(s_gruppe_stoerung_uee, 0, sizeof(s_gruppe_stoerung_uee));
	snprintf(s_gruppe_stoerung_uee, sizeof(s_gruppe_stoerung_uee), "000000SUEE%u", uee_number % 10);
	return s_gruppe_stoerung_uee;
}

char s_gruppe_stoerung_ugis[12];
char *get_s_gruppe_stoerung_ugis(char channel) {
	memset(s_gruppe_stoerung_ugis, 0, sizeof(s_gruppe_stoerung_ugis));
	snprintf(s_gruppe_stoerung_ugis, sizeof(s_gruppe_stoerung_ugis), "000000SRED%c", channel);
	return s_gruppe_stoerung_ugis;
}



/// -----------------------------------------------------------------------------
/// 3. Strings fuer Meldungsarten
/// -----------------------------------------------------------------------------


// 3.1 Laenge 12
// 3.1.1 Konstanten
const char *const s_feuer_12[LANG_COUNT] = {
		[DE] = "FEUER      ",
		[EN] = "FIRE       ",
		[CZ] = "POPLACH    ",
		[FR] = "FEU        ",
};
const char *const s_revision_12[LANG_COUNT] = {
		[DE] = "Revision   ",
		[EN] = "Revision   ",
		[CZ] = "Revize     ",
		[FR] = "r\xE9vision   ",	// révision
};
const char *const s_techalarm_12[LANG_COUNT] = {
		[DE] = "techn.Alarm",
		[EN] = "techn.alarm",//technical alarm
		[CZ] = "techn.alarm",//technický alarm
		[FR] = "alarme tech",//alarme technique
};
const char *const s_voralarm_12[LANG_COUNT] = {
		[DE] = "VORALARM   ",
		[EN] = "PRE-ALARM  ",
		[CZ] = "PREDPOPL.  ",//eigentlich ueber "R" noch Haken
		[FR] = "pr\xE9 alarme",//pré-alarme
};


// 3.1.2 Funktionen
// 3.1.2.1 Ohne Argumente
char s_bfsteuerung_12[12];
char *get_s_bfsteuerung_12() {
	memset(s_bfsteuerung_12, 0, sizeof(s_bfsteuerung_12));
	switch (currentLanguage) {
	case DE:
		strncpy(s_bfsteuerung_12, "BFSteuerung", 11);
		break;
	case EN:
		strncpy(s_bfsteuerung_12, "FACP contr.", 11);
		break;
	case CZ:
		sprintf(s_bfsteuerung_12, "BF-ovládán%c", 0xED);    // == í
		break;
	case FR:
		strncpy(s_bfsteuerung_12, "contr. CAI ", 11);
		break;
	}
	return s_bfsteuerung_12;
}

// 3.2 Variable Laenge (12 oder 21)
char *get_s_stoerung(t_textlength len, t_stoerungsart stoerungsart) {
	switch (len) {
		case LEN_12:
			switch (currentLanguage) {
				case DE:
					return "STÖRUNG    ";
				case EN:
					return "FAULT      ";
				case CZ:
					return "PORUCHA    ";
				case FR:
					return "Perturbat. ";
				default:
					return "ERROR      ";
			}
			break;
		case LEN_21:
			switch (currentLanguage) {
				case DE:
					if (enFATSTOERUNG == stoerungsart)
						return "       STÖRUNG FP   ";
					else
						return "         STÖRUNG    ";
				case EN:
					if (enFATSTOERUNG == stoerungsart)
						return "          FAULT FP  ";
					else
						return "          FAULT     ";
				case CZ:
					if (enFATSTOERUNG == stoerungsart)
						return "       PORUCHA FP   ";
					else
						return "         PORUCHA    ";
				case FR:
					if (enFATSTOERUNG == stoerungsart)
						return "     perturbation FP";
					else
						return "       perturbation ";
				default:
					return "ERROR               ";
			}
			break;
		default:
			return "ERROR";
	}
}
char *get_s_abschaltung(t_textlength len) {
	switch (len) {
		case LEN_12:
			switch (currentLanguage) {
				case DE:
					return "ABSCHALTUNG";
				case EN:
					return "DISABLEMENT";
				case CZ:
					return "VYPNUTI    ";
				case FR:
					return "H.SERVICE  ";
				default:
					return "ERROR STERZ";
			}
			break;
		case LEN_21:
			switch (currentLanguage) {
				case DE:
					return "       ABSCHALTUNG  ";
				case EN:
					return "       DISABLEMENT  ";
				case CZ:
					return "         VYPNUTI    ";
				case FR:
					return "   MISE HORS SERVICE";
				default:
					return "ERROR STRINGERZ.    ";
			}
			break;
		default:
			return "ERROR";
	}
}

char *get_s_aktivierung(t_textlength len) {//aktivierung Ansteuerung - nicht unbedingt Brandfallsteuerung	SH250523
	switch (len) {
		case LEN_12:
			switch (currentLanguage) {
				case DE:
					return "AKTIVIERUNG";
				case EN:
					return "ACTIVATION ";
				case CZ:
					return "AKTIVACE   ";
				case FR:
					return "ACTIVATION ";
				default:
					return "ERROR      ";
			}
			break;
		case LEN_21:
			switch (currentLanguage) {
				case DE:
					return "         AKTIVIERUNG";
				case EN:
					return "         ACTIVATION ";
				case CZ:
					return "         AKTIVACE   ";
				case FR:
					return "         ACTIVATION ";
				default:
					return "ERROR               ";
			}
			break;
		default:
			return "ERROR";
	}
}




/// -----------------------------------------------------------------------------
/// 4. Strings fuer szText1
/// -----------------------------------------------------------------------------


// 4.1 Konstanten Laenge 21
const char *const s_abschaltungTeilweise_21[LANG_COUNT] = {
		[DE] = "MGR teilw. abgesch. ",
		[EN] = "partially disablem. ",
		[CZ] = "Cast skup. Vypnuta  ",
		[FR] = "part. H. SERVICE    ",
};
const char *const s_espa_schnittstelle_21[LANG_COUNT] = {
		[DE] = "ESPA-Schnittstelle  ",
		[EN] = "ESPA interface      ",
		[CZ] = "ESPA rozhran\xED       ",		// 0xED == í
		[FR] = "interface ESPA      ",
};
const char *const s_mobilef_schnittstelle_21[LANG_COUNT] = {
	[DE] = "mobileF-Schnittst.  ",
	[EN] = "mobileF interface   ",
	[CZ] = "mobileF rozhran\xED    ",		// 0xED == í
	[FR] = "interface mobileF   ",
};
const char *const s_redundante_spannungsversorgung_21[LANG_COUNT] = {
		[DE] = "red. Spannungsvers. ",
		[EN] = "redundant power sup.",
		[CZ] = "Red. napajeni       ",
		[FR] = "alim. redondante    ",
};



// 4.2 Funktionen Laenge 21
// 4.2.1 Ohne Argumente
char s_schnittstelle_bmz_uee_21[21];//SH250528 20->21 Zeichen in sprintf()
char *get_s_schnittstelle_bmz_uee_21() {
	memset(s_schnittstelle_bmz_uee_21, 0, sizeof(s_schnittstelle_bmz_uee_21));
	switch (currentLanguage) {
		case DE:
			snprintf(s_schnittstelle_bmz_uee_21, 21, "Schnittstelle BMZ%cÜE", 0x13);   // 0x13 == Pfeil nach rechts
			break;
		case EN:
			snprintf(s_schnittstelle_bmz_uee_21, 21, "int. ACAP%ctrans.dev.", 0x13);  // 0x13 == Pfeil nach rechts
			break;
		case CZ:
			strncpy(s_schnittstelle_bmz_uee_21, "chyba prip. vysilace", 20);
			break;
		case FR:
			snprintf(s_schnittstelle_bmz_uee_21, 21, "Int. CAI%cdisp.trans.", 0x13);  // 0x13 == Pfeil nach rechts
			break;
	}
	return s_schnittstelle_bmz_uee_21;
}

// 4.2.2 Mit Argumenten
char s_stoerung_ugisbus[21];
char *get_s_stoerung_ugisbus_21(char channel, uint8_t device) {
	memset(s_stoerung_ugisbus, 0, sizeof(s_stoerung_ugisbus));
	if (device == 0) {
		snprintf(s_stoerung_ugisbus, sizeof(s_stoerung_ugisbus), "     UGISBUS %c      ", channel);
	} else {
		snprintf(s_stoerung_ugisbus, sizeof(s_stoerung_ugisbus), "UGISBUS %c", channel);			// Laenge 9
		switch (currentLanguage) {
			case DE:
				snprintf(&s_stoerung_ugisbus[strlen(s_stoerung_ugisbus)], sizeof(s_stoerung_ugisbus) - strlen(s_stoerung_ugisbus)
						, "   Gerät %2u", device % 100);			// Laenge 11
				break;
			case EN:
				snprintf(&s_stoerung_ugisbus[strlen(s_stoerung_ugisbus)], sizeof(s_stoerung_ugisbus) - strlen(s_stoerung_ugisbus)
						, "  Device %2u", device % 100);			// Laenge 11
				break;
			case CZ:
				snprintf(&s_stoerung_ugisbus[strlen(s_stoerung_ugisbus)], sizeof(s_stoerung_ugisbus) - strlen(s_stoerung_ugisbus)
						, " Zar%czen%c%2u", 0xED, 0xED, device % 100);			// Laenge 11, 0xED = í
				break;
			case FR:
				snprintf(&s_stoerung_ugisbus[strlen(s_stoerung_ugisbus)], sizeof(s_stoerung_ugisbus) - strlen(s_stoerung_ugisbus)
						, " Appareil%2u", device % 100);			// Laenge 11
				break;
		}
	}
	return s_stoerung_ugisbus;
}


char s_reset_modul_notwendig_21[21];
char *get_s_reset_modul_notwendig_21(uint8_t device) {
    memset(s_reset_modul_notwendig_21, 0, sizeof(s_reset_modul_notwendig_21));
    unsigned int device_2digit = (unsigned int)(device % 100U);
    switch (currentLanguage) {
        case DE:
            snprintf(s_reset_modul_notwendig_21, sizeof(s_reset_modul_notwendig_21), "Reset Adr. %02u nötig ", device_2digit);
            break;
        case EN:
            snprintf(s_reset_modul_notwendig_21, sizeof(s_reset_modul_notwendig_21), "Reset Adr. %02u needed", device_2digit);
            break;
        case CZ:
            snprintf(s_reset_modul_notwendig_21, sizeof(s_reset_modul_notwendig_21), "Reset adr. %02u nutny ", device_2digit);
            break;
        case FR:
            snprintf(s_reset_modul_notwendig_21, sizeof(s_reset_modul_notwendig_21), "RAZ Adr. %02u requise ", device_2digit);
            break;
        default:
            snprintf(s_reset_modul_notwendig_21, sizeof(s_reset_modul_notwendig_21), "Reset Adr. %02u nötig ", device_2digit);
            break;
    }
    return s_reset_modul_notwendig_21;
}

// 4.3 Konstanten Laenge <= 21
const char *const s_akustik[LANG_COUNT] = {
		[DE] = "Räumungsalarm", //SH260811 anstatt "Akustik"
		[EN] = "Acoustic",
		[CZ] = "Akustika",
		[FR] = "sir\xE8nes",//sirènes
};
const char *const s_allgemein_netzteil[LANG_COUNT] = {
		[DE] = "Allgemein / Netzteil",
		[EN] = "General / Power sup.",
		[CZ] = "Obecne / Napajeni",
		[FR] = "Général / Alimentat.",
};
const char *const s_batterie[LANG_COUNT] = {
		[DE] = "Batterie",
		[EN] = "Battery",
		[CZ] = "Baterie",
		[FR] = "Batterie",
};
const char *const s_deckel[LANG_COUNT] = {
		[DE] = "Deckelkontakt",
		[EN] = "Cover contact",
		[CZ] = "Kontakt krytu",
		[FR] = "contact du couvercle",
};
const char *const s_drahtbruch[LANG_COUNT] = {
		[DE] = "Drahtbruch",
		[EN] = "Wire break",
		[CZ] = "Preruseni dratu",
		[FR] = "rupture de fil",
};
const char *const s_drucker[LANG_COUNT] = {
		[DE] = "Drucker",
		[EN] = "Printer",
		[CZ] = "tiskárna",
		[FR] = "Imprimante",
};
const char *const s_flash_speicher[LANG_COUNT] = {
		[DE] = "Flash-Speicher",
		[EN] = "Flash memory",
		[CZ] = "Flash pamet",
		[FR] = "mémoire flash",
};
const char *const s_prog_speicher[LANG_COUNT] = {
		[DE] = "Programm-Speicher",
		[EN] = "Program memory",
		[CZ] = "programu pamet",
		[FR] = "mémoire programme",
};
const char *const s_kommunikation[LANG_COUNT] = {
		[DE] = "Kommunikation",
		[EN] = "Communication",
		[CZ] = "Komunikace",
		[FR] = "communication",
};
const char *const s_kurzschluss[LANG_COUNT] = {
		[DE] = "Kurzschluss",
		[EN] = "Short circuit",
		[CZ] = "Zkrat",
		[FR] = "court-circuit",
};
const char *const s_loop[LANG_COUNT] = {
		[DE] = "Ring",
		[EN] = "Loop",
		[CZ] = "SMYCKA",
		[FR] = "boucle",
};
const char *const s_netz[LANG_COUNT] = {
		[DE] = "Netz",
		[EN] = "Power supply",
		[CZ] = "Napajeni",						// Energieversorgung
		[FR] = "Alimentation",
};
const char *const s_sammelstoerung[LANG_COUNT] = {
		[DE] = "Sammelstörung",
		[EN] = "General fault",
		[CZ] = "Sbírka poruch",
		[FR] = "Perturb. générale",
};
const char *const s_schnittstelle[LANG_COUNT] = {
		[DE] = "Schnittstelle",
		[EN] = "Interface",
		[CZ] = "Rozhran\xED",			// 0xED == í
		[FR] = "Interface",
};
const char *const s_spannungsversorgung[LANG_COUNT] = {
		[DE] = "Spannungsversorgung",
		[EN] = "Power supply",
		[CZ] = "Napajeni",
		[FR] = "Alimentation",
};
const char *const s_system[LANG_COUNT] = {
		[DE] = "System",
		[EN] = "System",
		[CZ] = "Systém",
		[FR] = "Système",
};
const char *const s_tastatur[LANG_COUNT] = {
		[DE] = "Tastatur",
		[EN] = "Keyboard",
		[CZ] = "Klávesnice",
		[FR] = "clavier",
};
/*
const char *const s_UeE[LANG_COUNT] = {
		[DE] = "Übertragungseinrich.",
		[EN] = "Transmission Unit",
		[CZ] = "ZDP",
		[FR] = "dispositif de trans.",
}; -> get_s_schnittstelle_bmz_uee_21()
*/


// 4.4 Funktionen Laenge <= 21
// 4.4.1 Ohne Argumente
char s_brandfallsteuerung[21];
char *get_s_brandfallsteuerung() {
	memset(s_brandfallsteuerung, 0, sizeof(s_brandfallsteuerung));
	switch (currentLanguage) {
		case DE:
			snprintf(s_brandfallsteuerung, sizeof(s_brandfallsteuerung), "Brandfallsteuerungen");//SH260811 Mehrzahl
			break;
		case EN:
			snprintf(s_brandfallsteuerung, sizeof(s_brandfallsteuerung), "Fire alarm control");
			break;
		case CZ:
			snprintf(s_brandfallsteuerung, sizeof(s_brandfallsteuerung), "Ovládán%c po%cáru", 0xED, 0x90);	// 0xED == í, 0x90 == z mit umgedrehtem Dach mit umgedrehtem Dach
			break;
		case FR:
			snprintf(s_brandfallsteuerung, sizeof(s_brandfallsteuerung), "Contrôle d'incendie");
			break;
	}

	return s_brandfallsteuerung;
}
char s_erdschluss[21];
char *get_s_erdschluss() {
	memset(s_erdschluss, 0, sizeof(s_erdschluss));
	switch (currentLanguage) {
		case DE:
			strncpy(s_erdschluss, "Erdschluss", sizeof(s_erdschluss));
			break;
		case EN:
			strncpy(s_erdschluss, "Ground fault", sizeof(s_erdschluss));
			break;
		case CZ:
			strncpy(s_erdschluss, "ZEMNI SVOD", sizeof(s_erdschluss));
			break;
		case FR:
			snprintf(s_erdschluss, sizeof(s_erdschluss), "D%cfaut %c la terre", 0xE9, 0xE0);	// 0xE9 == é, 0xE0 == à
			break;
	}
	return s_erdschluss;
}
char s_loescheinrichtung[21];
char *get_s_loescheinrichtung() {
	memset(s_loescheinrichtung, 0, sizeof(s_loescheinrichtung));
	switch (currentLanguage) {
		case DE:
			strncpy(s_loescheinrichtung, "Löscheinrichtung", sizeof(s_loescheinrichtung));
			break;
		case EN:
			strncpy(s_loescheinrichtung, "fire suppr. system", sizeof(s_loescheinrichtung));
			break;
		case CZ:
			snprintf(s_loescheinrichtung, sizeof(s_loescheinrichtung), "hasic%c za%c%czen%c", 0xED, 0x88, 0xED, 0xED);	// 0xED == í, 0x88 == r mit umgedrehtem Dach
			break;
		case FR:
			strncpy(s_loescheinrichtung, "dispos. d'extinction", sizeof(s_loescheinrichtung));
			break;
	}

	return s_loescheinrichtung;
}
char s_ausfall[21];		/* Wird genutzt fuer Unterbrechung, Komplettausfall, Teilausfall */
char *get_s_komplettausfall() {
	memset(s_ausfall, 0, sizeof(s_ausfall));
	switch (currentLanguage) {
	case DE:
		strncpy(s_ausfall, "Komplettausfall", sizeof(s_ausfall));
		break;
	case EN:
		strncpy(s_ausfall, "Total failure", sizeof(s_ausfall));
		break;
	case CZ:
		snprintf(s_ausfall, sizeof(s_ausfall), "Celkový výpadek");
		break;
	case FR:
		strncpy(s_ausfall, "Panne totale", sizeof(s_ausfall));
		break;
	}
	return s_ausfall;
}
char *get_s_teilausfall() {
	memset(s_ausfall, 0, sizeof(s_ausfall));
	switch (currentLanguage) {
	case DE:
		strncpy(s_ausfall, "Teilausfall", sizeof(s_ausfall));
		break;
	case EN:
		strncpy(s_ausfall, "Partial failure", sizeof(s_ausfall));
		break;
	case CZ:
		snprintf(s_ausfall, sizeof(s_ausfall), "%cáste%cný výpadek", 0x7F, 0x80);		// 0x7F == C mit umgedrehtem Dach, 0x80 == c mit umgedrehtem Dach
		break;
	case FR:
		strncpy(s_ausfall, "Panne partielle", sizeof(s_ausfall));
		break;
	}
	return s_ausfall;
}
char *get_s_unterbrechung() {
	memset(s_ausfall, 0, sizeof(s_ausfall));
	switch (currentLanguage) {
	case DE:
		strncpy(s_ausfall, "Unterbrechung", sizeof(s_ausfall));
		break;
	case EN:
	case FR:
		strncpy(s_ausfall, "Interruption", sizeof(s_ausfall));
		break;
	case CZ:
		snprintf(s_ausfall, sizeof(s_ausfall), "P%ceru%cen%c", 0x88, 0x8A, 0xED);		// 0x88 == r mit umgedrehtem Dach, 0x8A == s mit umgedrehem Dach, 0xED == í
		break;
	}
	return s_ausfall;
}


// 4.4.2 Mit Argumenten
char s_bmz_x_loop_y[21];
char *get_s_bmz_x_loop_y(uint8_t bmz, uint8_t loop) {
	memset(s_bmz_x_loop_y, 0, sizeof(s_bmz_x_loop_y));
	char *s_bmz[] = {
		[DE] = "BMZ",
		[EN] = "FACP",
		[CZ] = "ÚPS",
		[FR] = "CAI",
	};
	snprintf(s_bmz_x_loop_y, sizeof(s_bmz_x_loop_y), "%s %u, %s %u", s_bmz[currentLanguage], bmz, s_loop[currentLanguage], loop);
	return s_bmz_x_loop_y;
}
char s_keine_spannung[21];
char *get_s_keine_spannung(uint8_t which_spannung) {
	memset(s_keine_spannung, 0, sizeof(s_keine_spannung));
	switch (currentLanguage) {
		case DE:
			snprintf(s_keine_spannung, sizeof(s_keine_spannung), "Keine Spannung %u", which_spannung);
			break;
		case EN:
			snprintf(s_keine_spannung, sizeof(s_keine_spannung), "No voltage %u", which_spannung);
			break;
		case CZ:
			snprintf(s_keine_spannung, sizeof(s_keine_spannung), "Zadne nap%ct%c %u", 0x84, 0xED, which_spannung);	// 0x84 == e mit umgedrehten Dach, 0xED == í
			break;
		case FR:
			snprintf(s_keine_spannung, sizeof(s_keine_spannung), "Aucune tension %u", which_spannung);
			break;
	}

	return s_keine_spannung;
}
char s_schleichender_drahtbruch[21];
char *get_s_schleichender_drahtbruch(uint8_t which_device, uint8_t which_spannung) {
	memset(s_schleichender_drahtbruch, 0, sizeof(s_schleichender_drahtbruch));
	switch (currentLanguage) {
		case DE:	// Schleichender Drahtbruch
			snprintf(s_schleichender_drahtbruch, sizeof(s_schleichender_drahtbruch), "Schl. Drahtbr. M%uK%u", which_device, which_spannung);
			break;
		case EN:	// Intermittent wire break
			snprintf(s_schleichender_drahtbruch, sizeof(s_schleichender_drahtbruch), "Interm. wi. br.M%uK%u", which_device, which_spannung);
			break;
		case CZ:	// Postupné praskání drátu
			snprintf(s_schleichender_drahtbruch, sizeof(s_schleichender_drahtbruch), "Post. pr. dr. M%uK%u", which_device, which_spannung);
			break;
		case FR:
			snprintf(s_schleichender_drahtbruch, sizeof(s_schleichender_drahtbruch), "Rupt dis. fil. M%uK%u", which_device, which_spannung);
			break;
	}
	return s_schleichender_drahtbruch;
}
char s_schleichender_drahtbruch_werte[21];
char *get_s_schleichender_drahtbruch_werte(value_t master_voltage, value_t slave_voltage) {
	memset(s_schleichender_drahtbruch_werte, 0, sizeof(s_schleichender_drahtbruch_werte));
	value_t limit;
	limit = master_voltage - getWeakDrahtbruchStoerungVoltage(master_voltage > 15000, master_voltage);

	switch (currentLanguage) {
		case DE:
			snprintf(s_schleichender_drahtbruch_werte, sizeof(s_schleichender_drahtbruch_werte), "Span.Leitung prüfen!");
			break;
		case EN:
			snprintf(s_schleichender_drahtbruch_werte, sizeof(s_schleichender_drahtbruch_werte), "Drop %2.1fV %c %2.1fV", (master_voltage - slave_voltage) / 1000.0, 0x92, limit / 1000.0);
			break;
		case CZ:
			snprintf(s_schleichender_drahtbruch_werte, sizeof(s_schleichender_drahtbruch_werte), "Pokles %2.1fV %c %2.1fV", (master_voltage - slave_voltage) / 1000.0, 0x92, limit / 1000.0);
			break;
		case FR:
			snprintf(s_schleichender_drahtbruch_werte, sizeof(s_schleichender_drahtbruch_werte), "Baisse %2.1fV %c %2.1fV", (master_voltage - slave_voltage) / 1000.0, 0x92, limit / 1000.0);
			break;
	}
	return s_schleichender_drahtbruch_werte;
}
char s_spannung_in_modul[21];
char *get_s_spannung_in_modul(uint8_t which_device, uint8_t which_spannung, double voltage) {
	memset(s_spannung_in_modul, 0, sizeof(s_spannung_in_modul));
	if (voltage <= 3) {
		snprintf(s_spannung_in_modul, sizeof(s_spannung_in_modul), "Adresse %u", which_device);
	} else {
		snprintf(s_spannung_in_modul, sizeof(s_spannung_in_modul), "U%u: %.1fV, M%uK%u", which_spannung, voltage, which_device, which_spannung);
	}
	return s_spannung_in_modul;
}
char s_spannung_nicht_okay[21];
char *get_s_spannung_nicht_okay(uint8_t which_spannung, bool is_24V, bool is_master, value_t mV) {
	memset(s_spannung_nicht_okay, 0, sizeof(s_spannung_nicht_okay));

	bool is_low;
	//value_t limit;

	if (is_master) {
		if (is_24V) {
			if (mV < MIDDLE_UPPER_WEAK_LIMIT) {
				is_low = true;
				//limit = MIDDLE_UPPER_WEAK_LIMIT;
			} else if (mV > UPPER_WEAK_LIMIT) {
				is_low = false;
				//limit = UPPER_WEAK_LIMIT;
			} else {
				printDbgLevelInt(DebugError, "Soll Text zu Spannung nicht okay erstellen, obwohl Spannung okay. Spannung [mV] ", mV, 5);
			}
		} else {
			if (mV < LOWER_WEAK_LIMIT) {
				is_low = true;
				//limit = LOWER_WEAK_LIMIT;
			} else if (mV > MIDDLE_LOWER_WEAK_LIMIT) {
				is_low = false;
				//limit = MIDDLE_LOWER_WEAK_LIMIT;
			} else {
				printDbgLevelInt(DebugError, "Soll Text zu Spannung nicht okay erstellen, obwohl Spannung okay. Spannung [mV] ", mV, 5);
			}
		}
	} else {
		if (mV < LOWER_WEAK_LIMIT) {
			is_low = true;
			//limit = LOWER_WEAK_LIMIT;
		} else if (mV > UPPER_WEAK_LIMIT) {
			is_low = false;
			//limit = UPPER_WEAK_LIMIT;
		} else {
			printDbgLevelInt(DebugError, "Soll Text zu Spannung nicht okay erstellen, obwohl Spannung okay. Spannung [mV] ", mV, 5);
		}
	}

	switch (currentLanguage) {
		case DE:
			if (is_low)
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u zu gering (%2.1fV)", which_spannung % 10, mV / 1000.0);
			else
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u zu hoch (%2.1fV)", which_spannung % 10, mV / 1000.0);
			break;
		case EN:
			if (mV <= LOWER_WEAK_LIMIT)
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "V%u too low (%2.1fV)", which_spannung % 10, mV / 1000.0);
			else
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "V%u too high (%2.1fV)", which_spannung % 10, mV / 1000.0);
			break;
		case CZ:
			if (mV <= LOWER_WEAK_LIMIT)
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u pod mezi (%2.1fV)", which_spannung % 10, mV / 1000.0);
			else
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u nad mezi (%2.1fV)", which_spannung % 10, mV / 1000.0);
			break;
		case FR:
			if (mV <= LOWER_WEAK_LIMIT)
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u sous lim (%2.1fV)", which_spannung % 10, mV / 1000.0);
			else
				snprintf(s_spannung_nicht_okay, sizeof(s_spannung_nicht_okay), "U%u trop haut (%2.1fV)", which_spannung % 10, mV / 1000.0);
	}

	return s_spannung_nicht_okay;
}
char s_steuergruppe[21];
char *get_s_steuergruppe(int which_steuergruppe) {
	memset(s_steuergruppe, 0, sizeof(s_steuergruppe));
	switch (currentLanguage) {
		case DE:
			snprintf(s_steuergruppe, sizeof(s_steuergruppe), "Steuergruppe %i", which_steuergruppe);
			break;
		case EN:
			snprintf(s_steuergruppe, sizeof(s_steuergruppe), "Control Group %i", which_steuergruppe);
			break;
		case CZ:
			snprintf(s_steuergruppe, sizeof(s_steuergruppe), "%c%cdic%c skupina %i", 0x87, 0xED, 0xED, which_steuergruppe); // 0x87 == R mit umgedrehtem Dach, 0xED == í
			break;
		case FR:
			snprintf(s_steuergruppe, sizeof(s_steuergruppe), "Groupe de Commande %i", which_steuergruppe);
			break;
	}

	return s_steuergruppe;
}
char s_strom_zu_hoch[21];
char *get_s_strom_zu_hoch(uint8_t which_strom, uint16_t mA_current) {
	memset(s_strom_zu_hoch, 0, sizeof(s_strom_zu_hoch));
	switch (currentLanguage) {
	case DE:
		if (mA_current > 0)
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Ausg. Strom %u: %.1fA", which_strom % 10, mA_current / 1000.0);
		else
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Ausg. Strom %u: aus", which_strom % 10);
		break;
	case EN:
		if (mA_current > 0)
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Outp. Curr. %u: %.1fA", which_strom % 10, mA_current / 1000.0);
		else
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Outp. Curr. %u: off", which_strom % 10);
		break;
	case CZ:
		if (mA_current > 0)
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Výstup %u vys: %.2fA", which_strom % 10, mA_current / 1000.0);
		else
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Výstup %u vys: vyp.", which_strom % 10);
		break;
	case FR:
		if (mA_current > 0)
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Cour. sort. %u: %.1fA", which_strom % 10, mA_current / 1000.0);
		else
			snprintf(s_strom_zu_hoch, sizeof(s_strom_zu_hoch), "Cour. sort. %u: arrêt", which_strom % 10);
		break;
	}

	s_strom_zu_hoch[sizeof(s_strom_zu_hoch) - 1] = '\0';
	return s_strom_zu_hoch;
}
char s_uebertragungseinheit[21];
char* get_s_uebertragungseinheit(int8_t uee_number) {
	//SH260811 "Übertragungseinh." -> "Übertragungseinricht"
	memset(s_uebertragungseinheit, 0, sizeof(s_uebertragungseinheit));
	if (sysconpro_config.SonderTextUEStoerungMuenchen() && currentLanguage == DE) {
		if (uee_number > 0)
			snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "BMZ %c ÜE %u", 0x13, uee_number); // 0x13 == Pfeil nach rechts
		else
			snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "BMZ %c ÜE", 0x13); // 0x13 == Pfeil nach rechts
	} else {
		switch (currentLanguage) {
			case DE:
				if (uee_number > 0)
					snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "Übertragungseinr. %u", uee_number % 100);
				else
					strncpy(s_uebertragungseinheit, "Übertragungseinricht", sizeof(s_uebertragungseinheit));
				break;
			case EN:
				if (uee_number > 0)
					snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "Transmission unit %u", uee_number % 100);
				else
					strncpy(s_uebertragungseinheit, "Transmission unit", sizeof(s_uebertragungseinheit));
				break;
			case CZ:
				if (uee_number > 0)
					snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "ZDP %u", uee_number % 10);
				else
					strncpy(s_uebertragungseinheit, "ZDP", sizeof(s_uebertragungseinheit));
				break;
			case FR:
				if (uee_number > 0)
					snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "Unit%c de transm. %u", 0xE9, uee_number % 100); // 0xE9 == é
				else
					snprintf(s_uebertragungseinheit, sizeof(s_uebertragungseinheit), "Unit%c de transm.", 0xE9); // 0xE9 == é
				break;
		}
	}
	return s_uebertragungseinheit;
}



/// -----------------------------------------------------------------------------
/// 5. Strings fuer die letzte Zeile
/// -----------------------------------------------------------------------------


// 5.1 Konstanten
const char *const s_keine_verbindung_fat[LANG_COUNT] = {
		[DE] = "Keine Verbindung mit FAT",
		[EN] = "No connection to FAT",
		[CZ] = "Nepripojeno k FAT",
		[FR] = "aucun lien avec FAT",
};
const char *const s_keine_verbindung_fatfbf[LANG_COUNT] = {
		[DE] = "K. Verbindung mit FAT/FBF",
		[EN] = "No connection to FAT/FBF",
		[CZ] = "Nepripojeno k FAT/Oppo",
		[FR] = "aucun lien avec FAT/FBF",
};
const char *const s_keine_verbindung_fbf[LANG_COUNT] = {
		[DE] = "Keine Verbindung mit FBF",
		[EN] = "No connection to FBF",
		[CZ] = "Nepripojeno k Oppo",
		[FR] = "aucun lien avec FBF",
};
const char *const s_keine_verbindung_fbfc[LANG_COUNT] = {
		[DE] = "Keine Verbindung mit FBF-C",
		[EN] = "No connection to FBF-C",
		[CZ] = "Nepripojeno k FBF-C",
		[FR] = "aucun lien avec FBF-C",
};
const char *const s_keine_verbindung_sit[LANG_COUNT] = {
		[DE] = "Keine Verbindung mit SIT",
		[EN] = "No connection to SIT",
		[CZ] = "Nepripojeno k SIT",
		[FR] = "aucun lien avec SIT",
};
const char *const s_keine_verbindung_webaccessor[LANG_COUNT] = {
		[DE] = "Keine Verbindung mit WA",
		[EN] = "No connection to WA",
		[CZ] = "Nepripojeno k WA",
		[FR] = "aucun lien avec WA",
};
const char *const s_leitungsstoerung_ugis[LANG_COUNT] = {
		[DE] = "Leitungsstörung UGIS",
		[EN] = "Line fault UGIS",
		[CZ] = "PORUCHA UGIS",
		[FR] = "Défaut de ligne",//Défaut de ligne"D\xE9faut de ligne"
};
const char *const s_master_sendet_nicht[LANG_COUNT] = {
		[DE] = "Master sendet nicht",
		[EN] = "Master does not send",
		[CZ] = "Master neodesila",
		[FR] = "master n'envoie pas",
};
const char *const s_slave_mobilef_stoerung[LANG_COUNT] = {
		[DE] = "Slave-/mobileF-Störung",
		[EN] = "Slave-/mobileF fault",
		[CZ] = "Porucha Slave-/mobileF",
		[FR] = "perturbat. Slave-/mobileF",
};

// 5.2 Funktionen
// 5.2.1 Mit Argumenten
char s_leitungsstoerung_bmz[27];
char *get_s_leitungsstoerung_bmz(uint8_t which_device) {//SH260306 gekuerzt dass auch als szText[21]
	char no_device; //SH260327 Adresse nur anzeigen wenn bekannt

	memset(s_leitungsstoerung_bmz, 0, sizeof(s_leitungsstoerung_bmz));
	no_device = (which_device) ? (which_device +0x30) : ' ';//in ascii oder Leerzeichen

	switch (currentLanguage) {
		case DE:
			snprintf(s_leitungsstoerung_bmz, sizeof(s_leitungsstoerung_bmz), "Leitungsstörung BMZ%c", no_device);//SH260327 nur wenn Adr bekannt
			break;
		case EN:
			snprintf(s_leitungsstoerung_bmz, sizeof(s_leitungsstoerung_bmz), "Line fault in FACP%c", no_device);
			break;
		case CZ:
			snprintf(s_leitungsstoerung_bmz, sizeof(s_leitungsstoerung_bmz), "Porucha Rozhrani %c", no_device);
			break;
		case FR:
			snprintf(s_leitungsstoerung_bmz, sizeof(s_leitungsstoerung_bmz), "Perturb. ligne CAI %c", no_device);
			break;
	}
	s_leitungsstoerung_bmz[20]=0;//Terminierung
	return s_leitungsstoerung_bmz;
}
char *get_s_no_connection(uint8_t which_ft) {
	if (which_ft == 0xFF)
		return (char *)s_keine_verbindung_fatfbf[currentLanguage];

	if (is_device(devFBT_FT)) {
		if (which_ft == 1)
			return (char *)s_keine_verbindung_fat[currentLanguage];
		else
			return (char *)s_keine_verbindung_fbf[currentLanguage];
	}
	else if (is_device(devFAT_FT))
		return (char *)s_keine_verbindung_fat[currentLanguage];
	else if (is_device(devFBF_FT))
		return (char *)s_keine_verbindung_fbf[currentLanguage];
	else if (is_device(devSIT_FT))
		return (char *)s_keine_verbindung_sit[currentLanguage];
	else if (is_device(devWA_FT))
		return (char *)s_keine_verbindung_webaccessor[currentLanguage];
	else	// FBF-C
		return (char *)s_keine_verbindung_fbfc[currentLanguage];
}
char s_smartryx_revision[27];
char *get_s_smartryx_revision(tmUnix_t timeout) {
	memset(s_smartryx_revision, 0, sizeof(s_smartryx_revision));
	char s_timeout[21] = {0};
	GetStrFromUxTime(&timeout, s_timeout);

	// Deutsch:     "YX-Rev. b. 01.12. 13:45:12"
	// Englisch:    "YX-Rev. u. 01/12 13:45:12"
	// Tschechisch: "YX-Rev. do 01.12. 13:45:12"
	switch (currentLanguage) {
		case DE:
			snprintf(s_smartryx_revision, sizeof(s_smartryx_revision), "YX-Rev. b. %.6s %.8s", s_timeout, &s_timeout[12]);
			break;
		case EN:
			snprintf(s_smartryx_revision, sizeof(s_smartryx_revision), "YX-Rev. u. %.2s/%.2s %.8s", s_timeout, &s_timeout[3], &s_timeout[12]);
			break;
		case CZ:
			snprintf(s_smartryx_revision, sizeof(s_smartryx_revision), "YX-Rev. do %.6s %.8s", s_timeout, &s_timeout[12]);
			break;
		case FR:
			snprintf(s_smartryx_revision, sizeof(s_smartryx_revision), "Rév. YX %c %.6s %.8s", 0xE0, s_timeout, &s_timeout[12]); // 0xE0 == à
			break;
	}

	return s_smartryx_revision;
}
char s_ugis_adresse_doppelt[27];
char *get_s_ugis_adresse_doppelt(uint8_t which_module) {
	memset(s_ugis_adresse_doppelt, 0, sizeof(s_ugis_adresse_doppelt));
	switch (currentLanguage) {
		case DE:
			snprintf(s_ugis_adresse_doppelt, sizeof(s_ugis_adresse_doppelt), "Adresse %02u doppelt UGIS", which_module);
			break;
		case EN:
			snprintf(s_ugis_adresse_doppelt, sizeof(s_ugis_adresse_doppelt), "Duplicate address %02u UGIS", which_module);
			break;
		case CZ:
			snprintf(s_ugis_adresse_doppelt, sizeof(s_ugis_adresse_doppelt), "Duplicitni adresa %02u UGIS", which_module);
			break;
		case FR:
			snprintf(s_ugis_adresse_doppelt, sizeof(s_ugis_adresse_doppelt), "adresse %02u en double UGIS", which_module);
	}
	return s_ugis_adresse_doppelt;
}
char s_ugis_adresse_fehlerhaft[27];
char *get_s_ugis_adresse_fehlerhaft(uint8_t which_module) {
	memset(s_ugis_adresse_fehlerhaft, 0, sizeof(s_ugis_adresse_fehlerhaft));
	switch (currentLanguage) {
		case DE:
			snprintf(s_ugis_adresse_fehlerhaft, sizeof(s_ugis_adresse_fehlerhaft), "Adresse %02u fehlerhaft UGIS", which_module);
			break;
		case EN:
			snprintf(s_ugis_adresse_fehlerhaft, sizeof(s_ugis_adresse_fehlerhaft), "Address %02u incorrect UGIS", which_module);
			break;
		case CZ:
			snprintf(s_ugis_adresse_fehlerhaft, sizeof(s_ugis_adresse_fehlerhaft), "Adresa %02u chybna UGIS", which_module);
			break;
		case FR:
			snprintf(s_ugis_adresse_fehlerhaft, sizeof(s_ugis_adresse_fehlerhaft), "Adresse %02u erronée UGIS", which_module);
			break;
	}
	return s_ugis_adresse_fehlerhaft;
}
char s_wartungsmodus_aktiv[27];
char *get_s_wartungsmodus_aktiv(tmUnix_t timeout) {
	memset(s_wartungsmodus_aktiv, 0, sizeof(s_wartungsmodus_aktiv));
	char s_timeout[21] = {0};
	GetStrFromUxTime(&timeout, s_timeout);

	// Deutsch:    "Wartungsm. b. 01.12. 13:45"
	// Englisch:   "Maint. mode u. 01/12 13:45"
	// Tschechisch:"Údr\x90ba akt do 01.12. 13:45"
	switch (currentLanguage) {
		case DE:
			snprintf(s_wartungsmodus_aktiv, sizeof(s_wartungsmodus_aktiv), "Wartungsm. b. %.6s %.5s", s_timeout, &s_timeout[12]);
			break;
		case EN:
			snprintf(s_wartungsmodus_aktiv, sizeof(s_wartungsmodus_aktiv), "Maint. mode u. %.2s/%.2s %.5s", s_timeout, &s_timeout[3], &s_timeout[12]);
			break;
		case CZ:
			snprintf(s_wartungsmodus_aktiv, sizeof(s_wartungsmodus_aktiv), "Údr%cba akt do %.6s %.5s", 0x90, s_timeout, &s_timeout[12]);	// 0x90: z mit umgedrehtem Dach
			break;
		case FR:
			snprintf(s_wartungsmodus_aktiv, sizeof(s_wartungsmodus_aktiv), "Maintenance %c %.6s %.5s", 0xE0, s_timeout, &s_timeout[12]); // 0xE0 == à
			break;
	}

	return s_wartungsmodus_aktiv;
}



/// -----------------------------------------------------------------------------
/// 6. Sonstiges
/// -----------------------------------------------------------------------------

// 6.1 Fuer Lampentest und/oder DispFatInformation
const char *const s_lampentest[LANG_COUNT] = {
		[DE] = "LAMPENTEST",
		[EN] = "LAMP TEST",
		[CZ] = "TEST LAMP",
		[FR] = "TEST DE LA LAMPE",
};
char s_build[sizeof(szBuild)];
char *get_s_build() {
	memset(s_build, 0, sizeof(s_build));
	strcpy(s_build, szBuild);
	if (currentLanguage == EN) {
		s_build[2] = '/';
		s_build[5] = '/';
	}
	return s_build;
}
char s_meldergruppen_offset[27];
char *get_s_meldergruppen_offset() {
	memset(s_meldergruppen_offset, 0, sizeof(s_meldergruppen_offset));

	if (strncmp(deviceConfig->szTxtOffset, "\0\0\0\0\0", 5)) {
		switch (currentLanguage) {
			case DE:
				snprintf(s_meldergruppen_offset, sizeof(s_meldergruppen_offset), "Meldergr.-Offset: %s", deviceConfig->szTxtOffset);
				break;
			case EN:
				snprintf(s_meldergruppen_offset, sizeof(s_meldergruppen_offset), "Det. group offset: %s", deviceConfig->szTxtOffset);
				break;
			case CZ:
				snprintf(s_meldergruppen_offset, sizeof(s_meldergruppen_offset), "Offset skupiny det.: %s", deviceConfig->szTxtOffset);
				break;
			case FR:
				snprintf(s_meldergruppen_offset, sizeof(s_meldergruppen_offset), "Décalage groupe: %s", deviceConfig->szTxtOffset);
				break;
		}
	} else {
		switch (currentLanguage) {
			case DE:
				strncpy(s_meldergruppen_offset, "Kein Meldergruppen-Offset", sizeof(s_meldergruppen_offset));
				break;
			case EN:
				strncpy(s_meldergruppen_offset, "No detector group offset", sizeof(s_meldergruppen_offset));
				break;
			case CZ:
				snprintf(s_meldergruppen_offset, sizeof(s_meldergruppen_offset), "%cádný offset skupiny det.", 0x8F); // 0x8F == Z mit umgedrehtem Dach
				break;
			case FR:
				strncpy(s_meldergruppen_offset, "Aucun décalage groupe", sizeof(s_meldergruppen_offset));
				break;
		}
	}
	return s_meldergruppen_offset;
}
char s_terminierung_bmz[27];
char *get_s_terminierung_bmz(bool is_active) {
	memset(s_terminierung_bmz, 0, sizeof(s_terminierung_bmz));

	switch (currentLanguage) {
		case DE:
			snprintf(s_terminierung_bmz, sizeof(s_terminierung_bmz), "Terminierung BMZ %s", is_active ? "aktiv" : "inaktiv");
			break;
		case EN:
			snprintf(s_terminierung_bmz, sizeof(s_terminierung_bmz), "Termination FACP %s", is_active ? "active" : "inactive");
			break;
		case CZ:
			if (is_active)
				snprintf(s_terminierung_bmz, sizeof(s_terminierung_bmz), "Terminace ÚMC aktivn%c", 0xED); 	    // 0xED == í
			else
				snprintf(s_terminierung_bmz, sizeof(s_terminierung_bmz), "Terminace ÚMC neaktivn%c", 0xED);     // 0xED == í
			break;
		case FR:
			snprintf(s_terminierung_bmz, sizeof(s_terminierung_bmz), "Term. CAI %s", is_active ? "actif" : "inactif");
			break;
	}
	return s_terminierung_bmz;
}
char s_textformat_info[27];
char *get_s_textformat_info() {
	memset(s_textformat_info, 0, sizeof(s_textformat_info));

	if (strncmp("TXT", fatTextConfig->sz_Identify, 3)) {
		switch (currentLanguage) {
			case DE:
				strncpy(s_textformat_info, "Keine Texte hinterlegt", sizeof(s_textformat_info));
				break;
			case EN:
				strncpy(s_textformat_info, "No texts configured", sizeof(s_textformat_info));
				break;
			case CZ:
				strncpy(s_textformat_info, "Texty nejsou nastaveny", sizeof(s_textformat_info));
				break;
			case FR:
				snprintf(s_textformat_info, sizeof(s_textformat_info), "Aucun texte enregistr%c", 0xE9);	// 0xE9 == é
				break;
		}
	} else {
		strcpy(s_textformat_info, "Textformat ");
		if (sysconpro_config.TextformatStandard() || sysconpro_config.Textformat3ZeilenStandard()) {
			switch (currentLanguage) {
				case DE:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "%s-zeilig Std.", sysconpro_config.TextformatStandard() ? "2" : "3");
					break;
				case EN:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "%s-line std.", sysconpro_config.TextformatStandard() ? "2" : "3");
					break;
				case CZ:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "std. %s%cádkový", sysconpro_config.TextformatStandard() ? "2" : "3", 0x88); 	    // 0x88 == r mit umgedrehtem Dach
					break;
				case FR:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "%s-lignes Std.", sysconpro_config.TextformatStandard() ? "2" : "3");
					break;
			}
		} else if (sysconpro_config.Textformat2x20Zeichen() || sysconpro_config.Textformat3x20Zeichen()) {
			sprintf(&s_textformat_info[strlen(s_textformat_info)], "%sx20 ", sysconpro_config.Textformat2x20Zeichen() ? "2" : "3");
			switch (currentLanguage) {
				case DE:
					strncat(s_textformat_info, "Zeichen", sizeof(s_textformat_info) - strlen(s_textformat_info) - 1);
					break;
				case EN:
					strncat(s_textformat_info, "characters", sizeof(s_textformat_info) - strlen(s_textformat_info) - 1);
					break;
				case CZ:
					strncat(s_textformat_info, "znaky", sizeof(s_textformat_info) - strlen(s_textformat_info) - 1);
					break;
				case FR:
					strncat(s_textformat_info, "caractères", sizeof(s_textformat_info) - strlen(s_textformat_info) - 1);
					break;
			}
		} else {
			switch (currentLanguage) {
				case DE:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "unbekannt: %X", fatTextConfig->cFatTextFormat);
					break;
				case EN:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "unknown: %X", fatTextConfig->cFatTextFormat);
					break;
				case CZ:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "neznámý: %X", fatTextConfig->cFatTextFormat);
					break;
				case FR:
					snprintf(&s_textformat_info[strlen(s_textformat_info)], sizeof(s_textformat_info) - strlen(s_textformat_info) - 1
							, "inconnu: %X", fatTextConfig->cFatTextFormat);
					break;
			}
		}
	}
	return s_textformat_info;
}
char s_ugis_info[27];
char *get_s_ugis_info() {
	memset(s_ugis_info, 0, sizeof(s_ugis_info));
	switch (devOperatingMode) {
		case opMaster:
			strcpy(s_ugis_info, "UGIS Master, Ad");
			switch (currentLanguage) {
				case DE:
				case CZ:
				case FR:
					snprintf(&s_ugis_info[strlen(s_ugis_info)], sizeof(s_ugis_info) - strlen(s_ugis_info) - 1, "r. %d%s", deviceConfig->cUGISAdr
							, sysconpro_config.UGISSendenNurUeberKanal1()
								? (currentLanguage == FR ? ", 1can" : ", 1Kan")
								: "");
					break;
				case EN:
					snprintf(&s_ugis_info[strlen(s_ugis_info)], sizeof(s_ugis_info) - strlen(s_ugis_info) - 1, "dr. %d%s", deviceConfig->cUGISAdr
							, sysconpro_config.UGISSendenNurUeberKanal1()
								? " 1Chn"
								: "");
					break;
			}
			break;
		case opSlave:
			strcpy(s_ugis_info, "UGIS Slave, Ad");
			switch (currentLanguage) {
				case DE:
				case CZ:
				case FR:
					snprintf(&s_ugis_info[strlen(s_ugis_info)], sizeof(s_ugis_info) - strlen(s_ugis_info) - 1, "r. %d%s", deviceConfig->cUGISAdr
							, sysconpro_config.UGISSendenNurUeberKanal1() ? (currentLanguage == FR ? ", 1can" : ", 1Kan") : "");
					break;
				 case EN:
					snprintf(&s_ugis_info[strlen(s_ugis_info)], sizeof(s_ugis_info) - strlen(s_ugis_info) - 1, "dr. %d%s", deviceConfig->cUGISAdr
							, sysconpro_config.UGISSendenNurUeberKanal1() ? " 1Chan" : "");
					break;
			}
			break;
		case opStandAlone:
			strcpy(s_ugis_info, "UGIS-Bus ");
			switch (currentLanguage) {
				case DE:
					strncat(s_ugis_info, "nicht aktiv", sizeof(s_ugis_info) - strlen(s_ugis_info) - 1);
					break;
				case EN:
					strncat(s_ugis_info, "not active", sizeof(s_ugis_info) - strlen(s_ugis_info) - 1);
					break;
				case CZ:
					snprintf(&s_ugis_info[strlen(s_ugis_info)], sizeof(s_ugis_info) - strlen(s_ugis_info), "neaktivn%c", 0xED);	// 0xED == í
					break;
				case FR:
					strncat(s_ugis_info, "inactif", sizeof(s_ugis_info) - strlen(s_ugis_info) - 1);
					break;
			}
			break;
		case opOnlySlave:
#ifndef	BMZ_AlterRedBus		//SH260624 in Display nur REdBusAdr anzeigen (Zeile4) - kein UGISBus
			switch (currentLanguage) {
				case DE:
					snprintf(s_ugis_info, sizeof(s_ugis_info), "Nur Slave, Adr. %d%s", deviceConfig->cUGISAdr, sysconpro_config.UGISSendenNurUeberKanal1() ? ", 1Kan" : "");
					break;
				case EN:
					snprintf(s_ugis_info, sizeof(s_ugis_info), "Only Slave, Addr. %d%s", deviceConfig->cUGISAdr, sysconpro_config.UGISSendenNurUeberKanal1() ? " 1Chan" : "");
					break;
				case CZ:
					snprintf(s_ugis_info, sizeof(s_ugis_info), "Pouze Slave, Adr. %d%s", deviceConfig->cUGISAdr, sysconpro_config.UGISSendenNurUeberKanal1() ? ", 1Kan" : "");
					break;
				case FR:
					snprintf(s_ugis_info, sizeof(s_ugis_info), "Seul. Esclave, Adr. %d%s", deviceConfig->cUGISAdr, sysconpro_config.UGISSendenNurUeberKanal1() ? " 1can" : "");
			}
#endif

			break;
	}

	return s_ugis_info;
}

// 6.2 Fuer History
const char *const s_keine_meldungen[LANG_COUNT] = {
		[DE] = "keine Meldungen",
		[EN] = "no messages",
		[CZ] = "zadne zpravy",
		[FR] = "aucun message",
};
char s_history_buf[21];
char *get_s_history(int8_t idx) {
	const char *const s_history[LANG_COUNT] = {
			[DE] = "Historie",
			[EN] = "History",
			[CZ] = "Historie",
			[FR] = "Historique",
	};
	memset(s_history_buf, 0, sizeof(s_history_buf));
	char *text = (char *)s_history[currentLanguage];
	// %*s schreibt den String rechtsbündig, d.h. mit Leerzeichen, sodass er auf die nachfolgende Laenge kommt
	if (idx < 0) {
		snprintf(s_history_buf, sizeof(s_history_buf), "%*s", sizeof(s_history_buf) - 1, text);
	} else if (idx < 10) {
		snprintf(s_history_buf, sizeof(s_history_buf), "%*s %d", sizeof(s_history_buf) - 3, text, idx);
	} else {
		snprintf(s_history_buf, sizeof(s_history_buf), "%*s %02d", sizeof(s_history_buf) - 4, text, idx);
	}

	return s_history_buf;
}

// 6.3 Weitere Nuetzlichkeiten
const char *const s_melder_000 = "000";

// 6.4 Strings fuer Debug
char s_lizenz_nicht_ok[44];
const char *get_s_lizenz_nicht_ok(int *split_index) {
	memset(s_lizenz_nicht_ok, 0, sizeof(s_lizenz_nicht_ok));
	switch (currentLanguage) {
	case DE:
		strncpy(s_lizenz_nicht_ok, "LIZENZFEHLER! Folg. Berechtigungen fehlen: ", sizeof(s_lizenz_nicht_ok));
		*split_index = 14;
		break;
	case EN:
		strncpy(s_lizenz_nicht_ok, "LICENSE ERROR! Missing permissions: ", sizeof(s_lizenz_nicht_ok));
		*split_index = 15;
		break;
	case CZ:
		snprintf(s_lizenz_nicht_ok, sizeof(s_lizenz_nicht_ok), "CHYBA LICENSE! Chyb%c oprávn%cn%c: ", 0xED, 0x84, 0xED); 		// 0x84 == e mit umgedrehten Dach, 0xED == í
		*split_index = 15;
		break;
	case FR:
		strncpy(s_lizenz_nicht_ok, "ERREUR DE LICENCE. Droits manquants: ", sizeof(s_lizenz_nicht_ok));
		*split_index = 19;
		break;
	}

	s_lizenz_nicht_ok[sizeof(s_lizenz_nicht_ok) - 1] = '\0';
	return s_lizenz_nicht_ok;
}
