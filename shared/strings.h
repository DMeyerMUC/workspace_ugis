/*
 * string_constants.h
 *
 *  Created on: 02.07.2024
 *      Author: max.schleifer
 */

#ifndef SHARED_STRINGS_H_
#define SHARED_STRINGS_H_
//#define SHARED_STRING_CONSTANTS_H_

#include <stdint.h>

#include "timeUTC.h"
#include "measurements/input_voltage.h"

/* ============================================================================
 *     Header: strings.h
 * Created on: 02.07.2024
 *     Author: Max Schleifer
 *
 * Inhalt:
 *  	1. Sprachen definieren
 *  	2. Strings fuer szGruppe einer Meldung (Systemstoerung, Systemabschaltung, ...)
 *  		2.1. Systemabschaltungen
 *     		2.1.1 Konstanten
 *     		2.1.2 Funktionen
 *     			2.1.2.1 Mit Argumenten
 *     	2.2 Systemstoerungen
 *     		2.2.1 Konstanten
 *     		2.2.2 Funktionen
 *     			2.2.2.1 Mit Argumenten
 *  	3. Strings fuer Meldungsarten
 *  		3.1 Laenge 12
 *  			3.1.1 Konstanten
 *  			3.1.2 Funktionen
 *  				3.1.2.1 Ohne Argumente
 *  		3.2 Variable Laenge (12 oder 21)
 *  	4. Strings fuer szText1
 *  		4.1 Konstanten Laenge 21
 *  		4.2 Funktionen Laenge 21
 *  			4.2.1 Ohne Argumente
 *  			4.2.2 Mit Argumenten
 *  		4.3 Konstanten Laenge <= 21
 *  		4.4 Funktionen Laenge <= 21
 *  			4.4.1 Ohne Argumente
 *  			4.4.2 Mit Argumenten
 *  	5. Strings fuer die letzte Zeile
 *  		5.1 Konstanten
 *  		5.2 Funktionen
 *  			5.2.1 Mit Argumenten
 *  	6. Sonstiges
 *  		6.1 Fuer Lampentest und/oder DispFatInformatio
 *  		6.2 Fuer History
 *  		6.3 Weitere Nuetzlichkeiten
 *  		6.4 Strings fuer Debug
 * ============================================================================
 */

/**
 * Hier koennen Strings genutzt und hinzugefuegt werden,
 * die an verschiedenen Stellen benutzt oder fuer unterschiedliche
 * Sprachen angepasst werden muessen.
 *
 * Konstanten koennen direkt aus dem entsprechenden Array mit Index currentLanguage
 * genutzt werden.
 *
 * Auf Strings, in denen Aenderungen vorgenommen werden muessen, wird ueber
 * Funktionen zugegriffen. Z.B. wird bei Leitungsstoerung BMZ die Adresse der
 * Zentrale an den String hinzugefuegt. Aus diesem Grund ist s_leitungsstoerung_bmz
 * auch nicht oeffentlich zugreifbar (nicht im Header), sondern nur die entsprechende
 * Funktion get_s_leitungsstoerung_bmz(which_bmz).
 * Das betrifft auch an sich konstante Strings, die beim Uebersetzen aber einen Fehler
 * ausgeben wegen Zeichen ausserhalb unserer genutzten Character-Range. Deshalb hier
 * die Sonderzeichen extra behandeln.
 */

/// -----------------------------------------------------------------------------
/// 1. Sprachen definieren
/// -----------------------------------------------------------------------------


extern enum language_t{
	DE,        		/**< DE */
	CZ,        		/**< CZ */
	EN,        		/**< EN */
	FR,				 		/**< FR */ //SH240819 hinzu siehe TycoExpert
	LANG_COUNT,		/**< LANG_COUNT */
	NO_LANG = DE,	/**< Default */
} language_t;

extern enum language_t currentLanguage;

extern const char *const s_language[LANG_COUNT];


/// -----------------------------------------------------------------------------
/// 2. Strings fuer szGruppe einer Meldung (Systemstoerung, Systemabschaltung, ...)
/// -----------------------------------------------------------------------------


// 2.1 Systemabschaltungen
// 2.1.1 Konstanten
extern const char *const s_gruppe_abschaltung_akustik;
extern const char *const s_gruppe_abschaltung_brandfallsteuerung;
extern const char *const s_gruppe_abschaltung_deckel;
extern const char *const s_gruppe_abschaltung_steuergruppe;
extern const char *const s_gruppe_abschaltung_tastatur;


// 2.1.2 Funktionen
// 2.1.2.1 Mit Argumenten
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Abschaltung Loescheinrichtung zurueck.
 * \param loescheinrichtungs_number Welche Loescheinrichtung?
 * \return String \"000000ALOE1\" fuer get_s_gruppe_abschaltung_loescheinrichtung(1) z.B.
 */
extern char *get_s_gruppe_abschaltung_loescheinrichtung(uint8_t loescheinrichtungs_number);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Abschaltung UEE zurueck.
 * \param ue_number Welche UEE?
 * \return String \"000000AUEE1\" fuer get_s_gruppe_abschaltung_uee(1) z.B.
 */
extern char *get_s_gruppe_abschaltung_uee(uint8_t uee_number);


// 2.2 Systemstoerungen
// 2.2.1 Konstanten
extern const char *const s_gruppe_sammelstoerung;
extern const char *const s_gruppe_stoerung_akustik;
extern const char *const s_gruppe_stoerung_batterie;
extern const char *const s_gruppe_stoerung_brandfallsteuerung;
extern const char *const s_gruppe_stoerung_erde;
extern const char *const s_gruppe_stoerung_espa;
extern const char *const s_gruppe_stoerung_flash;
extern const char *const s_gruppe_stoerung_loop;
extern const char *const s_gruppe_stoerung_mobilef;
extern const char *const s_gruppe_stoerung_netz;
extern const char *const s_gruppe_stoerung_sabotage;
extern const char *const s_gruppe_stoerung_schnittstelle;
extern const char *const s_gruppe_stoerung_spannungsversorgung;
extern const char *const s_gruppe_stoerung_drahtbruch;

extern const char *const s_gruppe_fat_fehlt;
extern const char *const s_gruppe_fbf_fehlt;
extern const char *const s_gruppe_fbfc_fehlt;
extern const char *const s_gruppe_sit_fehlt;
extern const char *const s_gruppe_webaccessor_fehlt;
extern const char *const s_gruppe_fba_fehlt;

// 2.2.2 Funktionen
// 2.2.2.1 Mit Argumenten
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung COM zurueck.
 * \param ue_number Welche COM?
 * \return String \"000000SCOM1\" fuer get_s_gruppe_stoerung_com(1) z.B.
 */
extern char *get_s_gruppe_stoerung_com(uint8_t com_number);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung Loescheinrichtung zurueck.
 * \param loescheinrichtungs_number Welche Loescheinrichtung?
 * \return String \"000000SLOE1\" fuer get_s_gruppe_stoerung_loescheinrichtung(1) z.B.
 */
extern char *get_s_gruppe_stoerung_loescheinrichtung(uint8_t loescheinrichtungs_number);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung schleichender Drahtbruch zurueck.
 * \param device Welches Geraet?
 * \param is_channel1 true, wenn Kanal 1. False, wenn Kanal 2
 * \return String \"000000SLOE1\" fuer get_s_gruppe_stoerung_loescheinrichtung(1) z.B.
 */
extern char *get_s_gruppe_stoerung_schleichender_drahtbruch(uint8_t device, bool is_channe1);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei einer Stoerungsmeldung zu einem Stromausgang zurueck.
 * \param ausgang Welcher Ausgang?
 * \return String \"000000SSTA1\" fuer get_s_gruppe_stoerung_stromausgang(1) z.B.
 */
extern char *get_s_gruppe_stoerung_stromausgang(uint8_t ausgang);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung Spannung zurueck.
 * \param device welche Geraete-Adresse?
 * \param kanal Welche Spannung?
 * \return String \"1SVOLTAGE23\" fuer get_s_gruppe_stoerung_spannung(23, 1) z.B.
 */
extern char *get_s_gruppe_stoerung_spannung(uint8_t device, uint8_t kanal);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung System zurueck.
 * \param ue_number Welches System?
 * \return String \"000000SSYS1\" fuer get_s_gruppe_stoerung_system(1) z.B.
 */
extern char *get_s_gruppe_stoerung_system(uint8_t system_number);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei Stoerung UEE zurueck.
 * \param ue_number Welche UEE?
 * \return String \"000000SUEE1\" fuer get_s_gruppe_stoerung_uee(1) z.B.
 */
extern char *get_s_gruppe_stoerung_uee(uint8_t uee_number);
/**
 * \brief Gibt nullterminierten String mit Laenge 12 (inkl. Nullterminierung) fuer szGruppe bei einer Stoerungsmeldung UGIS zurueck.
 * \param ue_number Welcher Kanal (z.B. 'A' oder 'B')?
 * \return String \"000000SREDA\" fuer get_s_gruppe_stoerung_ugis('A') z.B.
 */
extern char *get_s_gruppe_stoerung_ugis(char channel);



/// -----------------------------------------------------------------------------
/// 3. Strings fuer Meldungsarten
/// -----------------------------------------------------------------------------


// 3.1 Laenge 12
// 3.1.1 Konstanten
extern const char *const s_feuer_12[LANG_COUNT];
extern const char *const s_revision_12[LANG_COUNT];
extern const char *const s_techalarm_12[LANG_COUNT];
extern const char *const s_voralarm_12[LANG_COUNT];


// 3.1.2 Funktionen
// 3.1.2.1 Ohne Argumente
/**
 * \brief Gibt den String BFSteuerung in der richtigen Sprache mit Laenge 12 inkl. Nullterminierung zurueck.
 *
 * \return der passende String
 *
 * \details Getter noetig wegen Sonderzeichen
 */
extern char *get_s_bfsteuerung_12();

// 3.2 Variable Laenge (12 oder 21)
typedef enum {
	LEN_12,
	LEN_21,
} t_textlength;
typedef enum {
	enFATSTOERUNG,			//DM250625 Bei FATSTOERUNG laesst sich die Bosch Anpassung nicht kompilieren
	BMZSTOERUNG
} t_stoerungsart;
extern char *get_s_stoerung(t_textlength len, t_stoerungsart stoerungsart);
extern char *get_s_abschaltung(t_textlength len);
extern char *get_s_aktivierung(t_textlength len); //aktivierung Ansteuerung - nicht unbedingt Brandfallsteuerung	SH250523



/// -----------------------------------------------------------------------------
/// 4. Strings fuer szText1
/// -----------------------------------------------------------------------------


// 4.1 Konstanten Laenge 21
extern const char *const s_abschaltungTeilweise_21[LANG_COUNT];
extern const char *const s_espa_schnittstelle_21[LANG_COUNT];
extern const char *const s_mobilef_schnittstelle_21[LANG_COUNT];
extern const char *const s_redundante_spannungsversorgung_21[LANG_COUNT];

// 4.2 Funktionen Laenge 21
// 4.2.1 Ohne Argumente
/**
 * \brief Gibt einen String in der Art \"Schnittst. BMZ->ÜE\" in der passenden Sprache mit 21 Zeichen inkl. Nullterminierung zurueck.
 *
 * \return Der String in der passenden Sprache mit 21 Zeichen (inkl. Nullterminierung)
 */
extern char *get_s_schnittstelle_bmz_uee_21();

// 4.2.2 Mit Argumenten
/**
 * \brief Gibt den String zur Fehlermeldung im UGISBUS zurueck (szText2)
 *
 * \param channel Welcher Kanal? (z.B. 'A' oder 'B')
 * \param device Welches Geraet? Falls kein spezifisches Geraet betroffen ist, dann 0
 *
 * \return Den passenden String zur Stoerung im UGISBUS mit Channel, ggf. Geraet in richtiger Sprache
 *
 * \details z.B.
 * - get_s_stoerung_ugisbus_21('A', 0) und Sprache deutsch 			-> \"     UGISBUS A      \"
 * - get_s_stoerung_ugisbus_21('B', 3) und Sprache deutsch 			-> \"UGISBUS B   Gerät 3 \"
 * - get_s_stoerung_ugisbus_21('A', 0) und Sprache tschechisch 	-> \"     UGISBUS A      \"
 * - get_s_stoerung_ugisbus_21('A', 4) und Sprache tschechisch 	-> \"UGISBUS A Zarízení 4\"
 */
extern char *get_s_stoerung_ugisbus_21(char channel, uint8_t device);

/**
 * \brief Gibt den String zum noetigen Reset eines Geraets zurueck (mit 21 Zeichen, inkl. Nullterminierung)
 *
 * \param device Welche Adresse?
 *
 * \return Den passenden String zum noetigen Reset eines Geraets mit Adresse in richtiger Sprache
 */
extern char *get_s_reset_modul_notwendig_21(uint8_t device);

// 4.3 Konstanten Laenge <= 21
extern const char *const s_akustik[LANG_COUNT];
extern const char *const s_allgemein_netzteil[LANG_COUNT];
extern const char *const s_batterie[LANG_COUNT];
extern const char *const s_deckel[LANG_COUNT];
extern const char *const s_drahtbruch[LANG_COUNT];
extern const char *const s_drucker[LANG_COUNT];
extern const char *const s_flash_speicher[LANG_COUNT];
extern const char *const s_prog_speicher[LANG_COUNT];
extern const char *const s_kommunikation[LANG_COUNT];
extern const char *const s_kurzschluss[LANG_COUNT];
extern const char *const s_loop[LANG_COUNT];
extern const char *const s_netz[LANG_COUNT];
extern const char *const s_sammelstoerung[LANG_COUNT];
extern const char *const s_schnittstelle[LANG_COUNT];
extern const char *const s_spannungsversorgung[LANG_COUNT];
extern const char *const s_system[LANG_COUNT];
extern const char *const s_tastatur[LANG_COUNT];
//extern const char *const s_UeE[LANG_COUNT]; -> get_s_schnittstelle_bmz_uee_21()

// 4.4 Funktionen Laenge <= 21
// 4.4.1 Ohne Argumente
/**
 * Gibt den zur Sprache passenden String Brandfallsteuerung zurueck.
 *
 * \return String Brandfallsteuerung in korrekter Sprache.
 *
 * \details Getter noetig wegen franzoesischen und tschechischen Sonderzeichen.
 */
extern char *get_s_brandfallsteuerung();
/**
 * Gibt den zur Sprache passenden String Erdschluss zurueck.
 *
 * \return String Erdschluss in korrekter Sprache.
 *
 * \details Getter noetig wegen franzoesischen Sonderzeichen.
 */
extern char *get_s_erdschluss();
/**
 * \brief Gibt den String Loescheinrichtung je nach Sprache zurueck.
 *
 * \return String Loescheinrichtung in der gewaehlten Sprache
 *
 * \details Getter ist noetig, um eine Compilerwarnung bei explizitem Einfuegen von
 * Sonderzeichen in den String zu vermeiden. Durch den Getter koennen
 * Bytes des Strings auf einen beliebigen Hex-Wert gesetzt werden, ohne eine Warnung
 * zu erzeugen.
 */
extern char *get_s_loescheinrichtung(void);
/**
 * \brief Gibt den String Komplettausfall je nach Sprache zurueck.
 *
 * \return String Komplettausfall in der gewaehlten Sprache
 *
 * \details Getter ist noetig, um eine Compilerwarnung bei explizitem Einfuegen von
 * Sonderzeichen in den String zu vermeiden. Durch den Getter koennen
 * Bytes des Strings auf einen beliebigen Hex-Wert gesetzt werden, ohne eine Warnung
 * zu erzeugen.
 */
extern char *get_s_komplettausfall(void);
/**
 * \brief Gibt den String Teilausfall je nach Sprache zurueck.
 *
 * \return String Teilausfall in der gewaehlten Sprache
 *
 * \details Getter ist noetig, um eine Compilerwarnung bei explizitem Einfuegen von
 * Sonderzeichen in den String zu vermeiden. Durch den Getter koennen
 * Bytes des Strings auf einen beliebigen Hex-Wert gesetzt werden, ohne eine Warnung
 * zu erzeugen.
 */
extern char *get_s_teilausfall(void);
/**
 * \brief Gibt den String Unterbrechung je nach Sprache zurueck.
 *
 * \return String Unterbrechnung in der gewaehlten Sprache
 *
 * \details Getter ist noetig, um eine Compilerwarnung bei explizitem Einfuegen von
 * Sonderzeichen in den String zu vermeiden. Durch den Getter koennen
 * Bytes des Strings auf einen beliebigen Hex-Wert gesetzt werden, ohne eine Warnung
 * zu erzeugen.
 */
extern char *get_s_unterbrechung(void);

// 4.4.2 Mit Argumenten
/**
 * \brief Gibt den String BMZ x, Loop y in der richtigen Sprache zurueck.
 *
 * \param bmz Welche BMZ?
 * \param loop Welcher Loop?
 * \return String BMZ x, Loop y in korrekter Sprache.
 */
extern char *get_s_bmz_x_loop_y(uint8_t bmz, uint8_t loop);
/**
 * \brief Gibt den String Keine Spannung mit dem gegebenen Eingang zurueck.
 *
 * \param which_spannung Welche Spannung ist nicht vorhanden?
 * \return String Keine Spannung x in korrekter Sprache und mit Spannung statt x.
 *
 * \details which_spannung muss kleiner 10 sein, sollte aber sowieso nur 1 oder 2 sein.
 */
extern char *get_s_keine_spannung(uint8_t which_spannung);
/**
 * \brief Gibt den String schleichender Drahtbruch in Sprache mit Geraet und Kanal zurueck.
 *
 * \param which_device Um welches Geraet geht es?
 * \param which_spannung Um welche Spannung geht es?
 * \return Der passende String.
 *
 * \details Gibt fuer language == DE, which_device == 2, which_spannung == 1
 * "Schl. Drahtbr. M2K1" zurueck.
 * which_device sollte zwischen 0 und 100 liegen, which_spannung sollte < 10 sein, wobei sowieso nur 1 oder 2.
 */
extern char *get_s_schleichender_drahtbruch(uint8_t which_device, uint8_t which_spannung);
/**
 * \brief Gibt den String schleichender Drahtbruch in Sprache den Werten und dem Spannungsabfall zurueck.
 *
 * \param master_voltage Spannung des Masters
 * \param slave_voltage Spannung des Slaves
 * \return Der passende String.
 *
 * \details Gibt fuer language == DE, master_voltage 12000, slave_voltage 9000
 * Abfall 3.0V > 2.76V
 * zurueck. Fuer Grenzwerte siehe const float ... in input_voltage.c
 */
extern char *get_s_schleichender_drahtbruch_werte(value_t master_voltage, value_t slave_voltage);
/**
 * Gibt den String passend zu Spannung und Geraet zurueck.
 *
 * \param which_device Um welches Modul geht es?
 * \param which_spannung Um welche Spannung geht es?
 * \param voltage Wie gross ist die Spannung?
 * \return Den String mit den Werten befuellt.
 *
 * \details Gibt folgendes Muster zurueck: "Ux: fV, MdKx", wobei x == which_spannung,
 * f == voltage, d == which_device.
 */
extern char *get_s_spannung_in_modul(uint8_t which_device, uint8_t which_spannung, double voltage);
/**
 * \brief Gibt den String zum Fehler Spannung zu gering mit dem gegebenen Eingang zurueck.
 *
 * \param which_spannung Welche Spannung ist zu gering?
 * \param is_24v Handelt es sich um 24V-Betrieb?
 * \param is_master handelt es sich um den Master?
 * \param mV Spannung in mV
 * \return String Spannung x zu gering in korrekter Sprache und mit Spannung statt x.
 */
extern char *get_s_spannung_nicht_okay(uint8_t which_spannung, bool is_24v, bool is_master, value_t mV);
/**
 * \brief Gibt den String zum Steuergruppe x mit der gegebenen Steuergruppe zurueck.
 *
 * \param which_steuergruppe Welche Steuergruppe?
 * \return String Steuergruppe x in korrekter Sprache und mit Steuergruppe which_steuergruppe
 */
extern char *get_s_steuergruppe(int which_steuergruppe);
/**
 * \brief Gibt den String zum Fehler Strom zu hoch zurueck.
 *
 * \param which_strom Welcher Strom ist zu hoch?
 * \param mA_current Wie viel mA?
 *
 * \return String Strom zu hoch in korrekter Sprache.
 */
extern char *get_s_strom_zu_hoch(uint8_t which_strom, uint16_t mA_current);
/**
 * \brief Gibt den String zur Uebertragungseinheit zurueck (szText2)
 *
 * \param uee_number Welche UEE? -1 erzeugt keine UEE-Nummer
 *
 * \return Den passenden String mit korrekter Sprache, SonderTextUEStoerungMuenchen und UEE-Nummber.
 *
 * \details Falls Deutsch und syconpro_config.SonderTextUEStoerungMuenchen(), dann wird der String
 * auch korrekt befuellt. Die Option hat keine Auswirkungen, wenn die Sprache anders als Deutsch ist.
 * Bsp.:
 * - get_s_uebertragungseinheit(1) (deutsch und Option nicht aktiv) -> \"Übertragungseinh. 1\"
 * - get_s_uebertragungseinheit(1) (deutsch und Option aktiv)				-> \"BMZ _ ÜE 1\", wobei der Unterstrich durch einen Rechtspfeil ersetzt wird
 * - get_s_uebertragungseinehit(-1) (deutch und Option aktiv)				-> \"BMZ _ ÜE\", wobei der Unterstrich durch einen Rechtspfeil ersetzt wird
 * - get_s_uebertragungseinheit(-1) (englisch)											-> \"Transmission unit\"
 * - get_s_uebertragungseinheit(1) (englisch)												-> \"Transmission unit 1\"
 */
extern char* get_s_uebertragungseinheit(int8_t uee_number);



/// -----------------------------------------------------------------------------
/// 5. Strings fuer die letzte Zeile
/// -----------------------------------------------------------------------------


// 5.1 Konstanten
extern const char *const s_keine_verbindung_fat[LANG_COUNT];
extern const char *const s_keine_verbindung_fatfbf[LANG_COUNT];
extern const char *const s_keine_verbindung_fbf[LANG_COUNT];
extern const char *const s_keine_verbindung_fbfc[LANG_COUNT];
extern const char *const s_keine_verbindung_sit[LANG_COUNT];
extern const char *const s_keine_verbindung_webaccessor[LANG_COUNT];
extern const char *const s_leitungsstoerung_ugis[LANG_COUNT];
extern const char *const s_master_sendet_nicht[LANG_COUNT];
extern const char *const s_slave_mobilef_stoerung[LANG_COUNT];

// 5.2 Funktionen
// 5.2.1 Mit Argumenten
/**
 * Gibt den zur Sprache passenden Leitungsstoerung-BMZ-String inkl. der Geraete-Adresse zurueck.
 *
 * \param which_bmz Welches UGIS-Bus-Geraet hat die Stoerung?
 * \return String Leitungsstoerung BMZ in korrekter Sprache und mit Geraete-Nummer
 */
extern char *get_s_leitungsstoerung_bmz(uint8_t which_device);
/**
 * \brief Gibt den String Keine Verbindung mit FT zurueck, je nach ft). Bei which_ft == 0xFF wird s_keine_verbindung_fatfbf zurueckgegeben.
 *
 * \param which_ft FT2 (FBF bei FAT/FBF) oder FT1 (alles andere) oder 0xFF fuer FAT und FBF.
 * \return Der passende String.
 *
 * Gibt je nach welches Geraet bin ich und which_ft s_keine_verbindung_fat, s_keine_verbindung_fbf ... zurueck.
 */
extern char *get_s_no_connection(uint8_t which_ft);
/**
 * \brief Gibt den String Smartryx-Revision mit Timeout zurueck.
 *
 * \param timeout Timeout der Revision
 * \return Der passende String.
 */
extern char *get_s_smartryx_revision(tmUnix_t timeout);
/**
 * Gibt den zur Sprache passenden UGIS-Adresse-Doppelt-String inkl. der UGIS-Adresse zurueck.
 *
 * \param which_module Um welche UGIS-Adresse gehts?
 * \return String UGIS-Adresse doppelt in korrekter Sprache und mit UGIS-Adresse
 */
extern char *get_s_ugis_adresse_doppelt(uint8_t which_module);
/**
 * Gibt den zur Sprache passenden UGIS-Adresse-fehlerhaft-String inkl. der UGIS-Adresse zurueck.
 *
 * \param which_module Um welche UGIS-Adresse gehts?
 * \return String UGIS-Adresse fehlerhaft in korrekter Sprache und mit UGIS-Adresse
 */
extern char *get_s_ugis_adresse_fehlerhaft(uint8_t which_module);
/**
 * \brief Gibt den String Wartungsmodus mit Timeout zurueck.
 *
 * \param timeout Timeout des Wartungsmodus
 * \return Der passende String.
 */
extern char *get_s_wartungsmodus_aktiv(tmUnix_t timeout);


/// -----------------------------------------------------------------------------
/// 6. Sonstiges
/// -----------------------------------------------------------------------------

// 6.1 Fuer Lampentest und/oder DispFatInformation
extern const char *const s_lampentest[LANG_COUNT];
/**
 * \brief Gibt den szBuild-String zurueck. Falls Englisch: Datumspunkte durch '/' ersetzt.
 *
 * \return Eine Kopie von szBuild mit ggf. '/' zwischen Tag/Monat Monat/Jahr
 */
extern char *get_s_build();
/**
 * \brief Gibt einen String mit Informationen ueber den Meldergruppen-Offset zurueck (z.B. fuer DispFatInformation)
 *
 * \return Den String mit Infos in der passenden Sprache.
 */
extern char *get_s_meldergruppen_offset();
/**
 * \brief Gibt den String Terminierung BMZ aktiv/inaktiv je nach Sprache und is_active zurueck.
 *
 * \param is_active Terminierung aktiv?
 * \return Den passenden String (z.B. fuer Lampentest/DispFatInformation)
 */
extern char *get_s_terminierung_bmz(bool is_active);
/**
 * \brief Info-String zum Textformat zurueckgeben (z.B. fuer DispFatInformation)
 *
 * \return Den passenden String in der passenden Sprache.
 */
extern char *get_s_textformat_info();
/**
 * \brief Gibt einen String mit Informationen ueber die UGIS-Konfig zurueck.
 *
 * \return Den String mit Infos in der passenden Sprache.
 *
 * \details
 * Kann zum Beispiel in DispFatInformation/Lampentest benutzt werden.
 * Beinhaltet Infos ueber UGIS aktiv/inaktiv/Adresse/Slave/Master und Einkanalbetrieb.
 */
extern char *get_s_ugis_info();

// 6.2 Fuer History
extern const char *const s_keine_meldungen[LANG_COUNT];
/**
 * \brief Gibt den String fuer die erste Zeile der History zurueck.
 *
 * \param idx Welcher History-Idx? Bei negativen idx wird kein Index zurueckgegeben (im Falle von "keine Meldungen")
 * \return Der passende String.
 */
extern char *get_s_history(int8_t idx);

// 6.3 Weitere Nuetzlichkeiten
/**
 * \brief String "000", da das in szMelder sehr oft verwendet wird.
 */
extern const char *const s_melder_000;

// 6.4 Strings fuer Debug
/**
 * \brief Gibt den String (in der Art) "Lizenz passt nicht, folgendes fehlt:" je nach Sprache zurueck.
 *
 * \param split_index Ausgabeparameter, der anzeigt, an welchem Index gut eine Zeilentrennung gemacht werden koennte.
 * \return Den passenden String, an den die fehlenden Berechtigungen gehaengt werden koennen.
 */
 extern const char *get_s_lizenz_nicht_ok(int *split_index);


#endif /* SHARED_STRINGS_H_ */
