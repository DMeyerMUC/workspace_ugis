/*
 * anzeige.h
 *
 *  Created on: 03.01.2020
 *      Author: DMeyer
 *  Updated on: 15.07.2024
 *      Author: Max Schleifer
 *
 */

#ifndef SHARED_ANZEIGE_H_
#define SHARED_ANZEIGE_H_

/* TODOs
 * - whereis mit einbauen (Taste Ebene?)
 * - Bei Drahtbruchcheck Display immer an
 * - FBF-C: Wenn (mehr als?) eine Meldung in der aktuellen Ebene ansteht, dann letzte Zeile komplett leer lassen, da auch fuer Meldung genutzt
 */

#include <stdint.h>
#include "init.h"
#include "utils.h"

/** 
 * \brief Enum fuer die moeglichen Ebenenen.
 */
typedef enum {
	/* nur struct future_state */
	lvl_none,										/**< Keine Ebene */
	lvl_unknown,								/**< Unbekannte Ebene -> neu berechnen */
	lvl_auto,										/**< Automatischer Wechsel */
	/* nur struct future_state ENDE */
	/* beide */
	lvl_alarm,									/**< Alarmebene */
	lvl_stoerung,								/**< Stoerungsebene */
	lvl_abschaltung,						/**< Abschaltungsebene */
	lvl_brandfallsteuerung,			/**< Nur FBF-C: Brandfallsteuerungsebene */
	/* beide ENDE	*/
	/* nur struct display_state */
	lvl_ruhe,										/**< Ruheebene */
	lvl_letzter_alarm,					/**< Nur FBF-C: Letzter Alarm (History) */
	lvl_voralarm,								/**< WA und SIT: Voralarmebene */
	lvl_revision,								/**< Nur WA: Revisionsebene */
	lvl_lampentest,							/**< Lampentest */
	lvl_history,								/**< History */
	lvl_contrast,								/**< Kontrast */
	lvl_dispfatinformation,			/**< DispFatInformation */
	lvl_generic									/**< Beliebige Display-Ausgabe */
	/* nur struct display_state ENDE */
} level_t;

extern const char * const s_ebene[];

/** 
 * \brief Enum fuer die moeglichen speziellen Zustaende.
 */
typedef enum {
	special_none,								/**< Kein spezieller Zustand */
	special_lampentest,					/**< Lampentest */
	special_dispfatinformation,	/**< DispFatInformation */
	special_contrast,						/**< Kontrast */
	special_history,						/**< History */
	special_next_page,					/**< Blaettern / naechste Anzeige */
	special_generic							/**< Ausgaben ausserhalb von anzeige.c auf dem Display (z.B. bei Verbindung zu SysconPro). Muss wieder explizit beendet werden (stopp_special_generic())! */
} special_state_t;

/** 
 * \brief Enum fuer die moeglichen Scrollrichtungen.
 */
typedef enum {
	scroll_none,								/**< Kein Scrollen */
	scroll_up,									/**< Scrollen nach oben */
	scroll_down,								/**< Scrollen nach unten */
	scroll_both,								/**< Nur genutzt fuer Rueckgabewert History() (Scroll-LED-Zustaende) */
} scroll_t;


/**
 * \brief Strings zu Werten aus scroll_t.
 */
extern const char * const s_scroll[];

/**
 * \brief Wrapper fuer countLogischeEbenenMeldungen()
 *
 * \details Ruft countLogischeEbenenMeldungen auf. Sollte
 * nur in speziellen Faellen aufgerufen werden, wenn anschliessend
 * get_meldungen_in_logischer_ebene aufgerufen wird.
 * Beispielszenario: Eine Zentrale sendet nicht die LED BMZ Rueckstellen mit.
 * Ein UGIS-RM haengt an der Zentrale, ein FAT/FBF ist ueber den UGIS-Bus
 * verbunden. Am FAT/FBF wird die Anpassungsroutine nicht durchlaufen, im SM4
 * aber schon. Da das SM4 aber keine Anzeige hat, wird countLogischeEbenenMeldungen
 * und ein grosser Teil der anzeige.c nicht durchlaufen. Um trotzdem die logischen Meldungen
 * zaehlen zu koennen, kann dieser Wrapper genutzt und anschliessend die Anzahl der logischen
 * Meldungen in den Ebenen ausgelesen werden. Sollte nicht innerhalb eines Geraets mit Anzeige
 * benutzt werden, da die Funktion hier sowieso automatisch aufgerufen wird.
 */
extern void countLogischeMeldungen();


/**
 * \brief Getter fuer aktuelle Ebene.
 *
 * \return die aktuelle Ebene.
 */
extern level_t get_current_ebene();

/** 
 * \brief Ebenen-Wechsel durch Tastendruck oder Display neu aufsetzen.
 *
 * \param switch_ebene Die neue Ebene, auf die gewechselt werden soll.
 *
 * \details
 * - FAT/SIT/WA: lvl_auto (Tastendruck Ebene)
 * - FBF-C: lvl_alarm (Tastendruck Alarm), 
 *					lvl_stoerung (Tastendruck Stoerung), 
 *					lvl_abschaltung (Tastendruck Abschaltung), 
 *					lvl_brandfallsteuerung (Tastendruck Brandfallsteuerung)
 * - alle: neu aufsetzen: lvl_unknown
 */
#ifdef VERBOSE_DEBUG_ANZEIGE
	void switch_ebene_Dbg(level_t switch_ebene, const char *filename, const char *funcname, const int line);
#define switch_ebene(ebene) switch_ebene_Dbg(ebene, __FILE__, __func__, __LINE__)
#else
	extern void switch_ebene(level_t switch_ebene);
#endif

/** 
 * \brief Start eines special_states.
 *
 * \param special_state Special State, der gestartet werden soll.
 *
 * \returns Gibt immer true zurueck, AUSSER: special_state ist special_generic und es gibt
 * einen Lizenzfehler. In diesem Fall darf das Display danach nicht beschrieben werden!
 *
 * \details
 * - FAT/SIT/WA:	special_history
 * - Alles:				special_lampentest,
 *   							special_dispfatinformation,
 *   							special_contrast,
 *   							special_generic
 *   							- Dann beliebige Display-Ausgabe moeglich.
 *   							- Das Display wird automatisch geloescht.
 *   							- Muss explizit mit stopp_special_generic() beendet werden!
 */
extern bool special_state(special_state_t special_state);

/**
 * \brief Die generische Display-Ausgabe (special_state(special_generic)) ist wieder beendet.
 *
 * \param ms_timeout Wenn groesser 0 wird die beliebige Display-Ausgabe erst nach ms_timeout ms gestoppt.
 *
 * \details Muss aufgerufen werden, um die beliebige Display-Ausgabe zu stoppen!
 */
extern void stopp_special_generic(uint32_t ms_timeout);

/** 
 * \brief Scrollen durch Tastendruck.
 *
 * \param direction Scrollrichtung.
 *
 * \details
 * - FAT/SIT/WA:	scroll_up, scroll_down
 * - FBF-C:				scroll_up,
 */
extern void scroll(scroll_t direction);

/** 
 * \brief Summer Ab wurde gedrueckt.
 */
extern void summer_pressed(void);

/**
 * \brief Wenn keineBMZ angeschlossen trotzdem FBF-Tasten abholen: SummerAb auswerten
 */
extern void FbfTastenNoBmz(void);//SH250821

/** 
 * \brief Anzeige initialisieren.
 */
extern void InitAnzeige(void);

/** 
 * \brief Display-Verarbeitung. Regelmaessig in main().
 */
extern void ProcessAnzeige(void);

/**
 * \brief Gibt die erste benutzbare Zeile (0-indiziert) zurueck.
 */
extern uint8_t firstline(void);

/**
 * \brief Gibt die letzte benutzbare Zeile (0-indiziert) zurueck.
 */
extern uint8_t lastline(void);

/**
 * \brief Gibt die Anzahl von Meldungen in einer logischen Ebene zurueck
 *
 * \param logische_ebene Welche logische Ebene?
 * \return Anzahl an Meldungen in der gegebenen, logischen Ebene
 */
extern int16_t get_meldungen_in_logischer_ebene(level_t logische_ebene);

void ResetCounterMeldungen(void);//alles auf ungueltige Werte -> neu zaehlen und LEDs aendern SH251203

typedef enum {
	FOREVER,
	DO_TIMEOUT,
} hgb_timeout_t;
/**
 * \brief Hintergrundbeleuchtung anschalten.
 *
 * \param timeout DO_TIMEOUT: HGB geht wieder aus. FOREVER: HGB bleibt an, bis
 * Timer/Counter (HGB_COUNTER) ueber StoppOrResetCounter wieder gestartet wird.
 */
extern void HGB_on(hgb_timeout_t timeout);

/**
 * \brief Gespeicherten Ruhetext laden.
 */
extern void StoreRuhetext(void);

/**
 * \brief Leitungsstoerung BMZ aktivieren.
 *
 * \details
 * Ruft auch LeitungsstoerungDevOn mit der UGIS-Bus-Adresse.
 */
extern void LeitungsstoerungOn(void);

/**
 * \brief Leitungsstoerung BMZ deaktivieren.
 *
 * \details
 * Ruft auch LeitungsstoerungDevOff mit der UGIS-Bus-Adresse.
 */
extern void LeitungsstoerungOff(void);

/**
 * \brief Geraet x im Bus hat Leitungsstoerung BMZ.
 *
 * \param dev Welches Geraet?
 *
 * \details Setzt Bit dev in BmzIfStatus.
 */
extern void LeitungsstoerungDevOn(uint8_t dev);

/**
 * \brief Geraet x im Bus hat keine Leitungsstoerung BMZ mehr.
 *
 * \param dev Welches Geraet?
 *
 * \details Setzt Bit dev in BmzIfStatus zurueck.
 */
extern void LeitungsstoerungDevOff(uint8_t dev);

void SetResetMeldungLeitungsstoerung(uint8_t dev, bool SetReset);//SH260306 Meldung erstellen dass auch an mobileF versand

#endif /* SHARED_ANZEIGE_H_ */

