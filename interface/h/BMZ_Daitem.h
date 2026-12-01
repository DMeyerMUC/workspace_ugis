/*
 *  FILE        :
 *	DATE        : Fri, Nov 16, 2018
 *	DESCRIPTION : CAN BUS
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
*/

#ifndef BMZ_Daitem_H_
#define BMZ_Daitem_H_

//#include "meldungen.h"
#include "syscon.h" //MZ210526




//uint8_t m_Timer_BMZ;
extern void InitBMZ(void);
extern void InitBMZInfo(void);
extern void ProcessBMZ(void);



char FesterText[101][21]=//SH240502 mit Umlauten
{
		{"leerer Text 0    \0"},//0
		{"Abstellraum\0"},			//1
		{"Appartement\0"},			//2
		{"Appartementtür\0"},
		{"Arbeitszimmer\0"},
		{"Archiv\0"},
		{"Aufenthaltsraum\0"},
		{"Ausgang\0"},
		{"Ausstellungsr.\0"},
		{"Bad\0"},
		{"Balkonfenster\0"},
		{"Balkontür\0"},
		{"Bar\0"},
		{"Behandlungsraum\0"},
		{"Besprechungsraum\0"},
		{"Bibliothek\0"},
		{"Bügelzimmer\0"},
		{"Büro\0"},
		{"Bürofenster\0"},
		{"Bürotür\0"},
		{"Buchhaltung\0"},
		{"Chefzimmer\0"},
		{"Computerraum\0"},
		{"Dachfenster\0"},
		{"Direktor\0"},
		{"Dusche\0"},
		{"Eingang\0"},
		{"Einliegerwohn.\0"},
		{"Empfang\0"},
		{"Entwicklung\0"},
		{"Esszimmer\0"},
		{"Esszimmerfenster\0"},
		{"Esszimmertür\0"},
		{"Fahrradkeller\0"},
		{"Fitnessraum\0"},
		{"Fernsehraum\0"},
		{"Flur\0"},
		{"Flurtür\0"},
		{"Gastzimmer\0"},
		{"Gartenhaus\0"},
		{"Garage\0"},
		{"Gerätehaus\0"},
		{"Geschäftsz.\0"},
		{"Halle\0"},
		{"Haupteingang\0"},
		{"Haustür\0"},
		{"Heizung\0"},
		{"Hintereingang\0"},
		{"Hobbyraum\0"},
		{"Kaminzimmer\0"},
		{"Keller\0"},
		{"Kellerfenster\0"},
		{"Kellertür\0"},
		{"Kinderfenster\0"},
		{"Kindertür\0"},
		{"Kinderzimmer\0"},
		{"Küche\0"},
		{"Küchenfenster\0"},
		{"Küchentür\0"},
		{"Labor\0"},
		{"Laden\0"},
		{"Ladenfenster\0"},
		{"Ladentür\0"},
		{"Lesezimmer\0"},
		{"Lagerfenster\0"},
		{"Lagertür\0"},
		{"Lesezimmer\0"},
		{"Musikzimmer\0"},
		{"Nähzimmer\0"},
		{"Pavillon\0"},
		{"Personalabteilung\0"},
		{"Pförtner\0"},
		{"Praxis\0"},
		{"Rezeption\0"},
		{"Sauna\0"},
		{"Schlafzimmer\0"},
		{"Schlafz.fenster\0"},
		{"Schlafz.tür\0"},
		{"Schulungsraum\0"},
		{"Schwimmbad\0"},
		{"Sekretariat\0"},
		{"Technik\0"},
		{"Terrassenfenster\0"},
		{"Terrassentür\0"},
		{"Toilette\0"},
		{"Treppenhaus\0"},
		{"Umkleideraum\0"},
		{"Verkaufsraum\0"},
		{"Verandatür\0"},
		{"Verteilerraum\0"},
		{"Vertrieb\0"},
		{"Vorratsraum\0"},
		{"Wartezimmer\0"},
		{"Waschküche\0"},
		{"Weinkeller\0"},
		{"Werkstatt\0"},
		{"Wintergarten\0"},
		{"Wohnzimmer\0"},
		{"Wohnzimmerfenster\0"},
		{"Wohnzimmertür\0"},
		{"Zimmer\0"}
};







#endif /* BMZ_Daitem_H_ */
