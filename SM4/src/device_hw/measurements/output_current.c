/*
 * output_current.c
 *
 *  Created on: 16.11.2022
 *      Author: max.schleifer
 */

#include "output_current.h"

#include <stdio.h>
#include <string.h>
#include <r_gpio_rx_if.h>

#include "long_reset.h"
#include "input_voltage.h"

#include "value_handler.h"

#include "utils.h"
#include "sm4_pin_config.h"
#include "adc.h"
#include "display.h"
#include "UGISbus.h"
#include "syscon.h"
#include "moduldata.h"//is_FK2SV_on
#include "strings.h"

#include "meldungen.h"




// die gelesenen Ausgangsströme werden je nach Power Switch Type
// unterschiedlich zu A umgerechnet
enum POWER_SWITCH_TYPE {
	NOT_SELECTED,
	h_BTS5045,
	h_BTT6100,
} power_switch_type = NOT_SELECTED;

int BTS_CHAN1_SHUTDOWN_ADC_VALUE;
int BTT_CHAN1_SHUTDOWN_ADC_VALUE;
int BTS_CHAN2_SHUTDOWN_ADC_VALUE;
int BTT_CHAN2_SHUTDOWN_ADC_VALUE;
int CHAN1_SHUTDOWN_ADC_VALUE;
int CHAN2_SHUTDOWN_ADC_VALUE;

struct too_high_adc_val too_high_adc_val = { 0, 0, false, false };

// Nur Proben derselben Einschaltphase fuer die Zweifachpruefung verwenden.
static volatile bool previous_current1_valid = false;
static volatile bool previous_current2_valid = false;
// Wird vor dem ADC-Start gesetzt und beim Abschalten des Messkanals verworfen.
static volatile bool current_scan_valid = false;
static volatile bool output_startup_active = false;
static uint8_t output_startup_markers = 0;
static uint8_t output_startup_blocked = 0;
static volatile uint8_t output_startup_channel = 0;
static volatile uint8_t output_startup_valid_samples = 0;

// Störungen für zu hohen Ausgangsstrom
MELDUNG_T meldung_over_current1;
MELDUNG_T meldung_over_current2;

// Zeigt Fehler beim Messen an. Wird aktuell nur gesetzt und nicht gelesen
measurement_err_t output_current1_err;
measurement_err_t output_current2_err;

// Verwaltet gemessene Werte, z.B. um Durchschnitt zu erhalten
measured_values_t current_measures1;
measured_values_t current_measures2;

// Ist der Ausgangsstrom zu hoch? Wird verwendet fuer die Meldungserzeugung
bool is_over_current1 = false;
bool is_over_current2 = false;

// liegt eine Störung wegen zu hohem Ausgangsstrom an?
bool is_stoerung_over_current1 = false;
bool is_stoerung_over_current2 = false;

// Ist Ausgang eingeschaltet?
//volatile bool is_output1_on = false; SH250731 Unzuverlaessig! -> getOutput2()
//volatile bool is_output2_on = false; SH250731 Unzuverlaessig! -> getOutput2()





// gemessener ADC-Wert nach mA
value_t adc2a(uint16_t acd_value);

bool setupCurrentMeasuring1();
bool setupCurrentMeasuring2();
static void startOutputStartupChannel(uint8_t channel);
static void outputStartupFault(uint8_t channel);



bool setupCurrentMeasuring() {
	// Ohne funktionsfaehige Messausloesung die Ausgaenge nicht aktivieren.
	if (!AdcIsReady())
		return false;

	BTS_CHAN1_SHUTDOWN_ADC_VALUE = output_current1_limits.UPPER_LIMIT;
	BTT_CHAN1_SHUTDOWN_ADC_VALUE = output_current1_limits.UPPER_LIMIT * 2.5;
	BTS_CHAN2_SHUTDOWN_ADC_VALUE = output_current2_limits.UPPER_LIMIT;
	BTT_CHAN2_SHUTDOWN_ADC_VALUE = output_current2_limits.UPPER_LIMIT * 2.5;

	if (R_GPIO_PinRead(DIO1) == GPIO_LEVEL_LOW)
		power_switch_type = h_BTS5045;
	else
		power_switch_type = h_BTT6100;

	CHAN1_SHUTDOWN_ADC_VALUE = power_switch_type == h_BTS5045 ? BTS_CHAN1_SHUTDOWN_ADC_VALUE : BTT_CHAN1_SHUTDOWN_ADC_VALUE;
	CHAN2_SHUTDOWN_ADC_VALUE = power_switch_type == h_BTS5045 ? BTS_CHAN2_SHUTDOWN_ADC_VALUE : BTT_CHAN2_SHUTDOWN_ADC_VALUE;

	memset(&meldung_over_current1, 0, sizeof(meldung_over_current1));
	memset(&meldung_over_current2, 0, sizeof(meldung_over_current2));

	// Stoerungsmeldungen aufsetzen
	meldung_over_current1.cModus = SET_FATSTOERUNG;
	strcpy(meldung_over_current1.szGruppe, get_s_gruppe_stoerung_stromausgang(1));
	strcpy(meldung_over_current1.szMelder, (char *)s_melder_000);
	strcpy(meldung_over_current1.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	fb20(meldung_over_current1.szText2);
	//sprintf(meldung_over_current1.szText3, "Limit: %umA", output_current1_limits.UPPER_LIMIT);
	sprintf(meldung_over_current1.szText3, "%is Reset (Adr. %i)", (uint32_t)((LONG_RESET_MAX_SECONDS + LONG_RESET_MIN_SECONDS) / 2) % 100, cMyAdr);
	meldung_over_current1.szText3[sizeof(meldung_over_current1.szText3) - 1] = '\0';

	meldung_over_current2.cModus = SET_FATSTOERUNG;
	strcpy(meldung_over_current2.szGruppe, get_s_gruppe_stoerung_stromausgang(2));
	strcpy(meldung_over_current2.szMelder, (char *)s_melder_000);
	strcpy(meldung_over_current2.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	fb20(meldung_over_current2.szText2);
	//sprintf(meldung_over_current2.szText3, "Limit: %umA", output_current2_limits.UPPER_LIMIT);
	sprintf(meldung_over_current2.szText3, "%is Reset (Adr. %i)", (uint32_t)((LONG_RESET_MAX_SECONDS + LONG_RESET_MIN_SECONDS) / 2) % 1000, cMyAdr);
	meldung_over_current2.szText3[sizeof(meldung_over_current2.szText3) - 1] = '\0';

	bool fin1 = setupCurrentMeasuring1();
	bool fin2 = setupCurrentMeasuring2();

	R_GPIO_PinWrite(OUTPUT_DEN, GPIO_LEVEL_HIGH);
	setOutput1(OFF);
	setOutput2(OFF);

	if (!ReadOutputStartMarkers(&output_startup_markers))
		output_startup_markers = 0;
	if (LongResetWasDetected()) {
		output_startup_markers = 0;
		MsgDelete(meldung_over_current1, sSrcDevice);
		MsgDelete(meldung_over_current2, sSrcDevice);
		is_stoerung_over_current1 = false;
		is_stoerung_over_current2 = false;
	}
	output_startup_blocked = 0;
	if (output_startup_markers & 0x01)
		outputStartupFault(1);
	else {
		MsgDelete(meldung_over_current1, sSrcDevice);
		is_stoerung_over_current1 = false;
	}
	if (output_startup_markers & 0x02)
		outputStartupFault(2);
	else {
		MsgDelete(meldung_over_current2, sSrcDevice);
		is_stoerung_over_current2 = false;
	}
	output_startup_channel = 1;
	output_startup_valid_samples = 0;
	output_startup_active = true;
	startOutputStartupChannel(1);

	printDbgLevel(DebugAlways, "Strommessung           ", "initialisiert");
	return fin1 && fin2;
}

bool setupCurrentMeasuring1() {
	return setupValues(&current_measures1, entity_output_current1);
}

bool setupCurrentMeasuring2() {
	return setupValues(&current_measures2, entity_output_current2);
}

static void outputStartupFault(uint8_t channel)
{
	MELDUNG_T *meldung = channel == 1 ? &meldung_over_current1 : &meldung_over_current2;
	if (channel == 1) {
		output_startup_blocked |= 0x01;
		is_stoerung_over_current1 = true;
	} else {
		output_startup_blocked |= 0x02;
		is_stoerung_over_current2 = true;
	}
	if (!SuchMsg(*meldung, AnfangStoerung)) {
		strncpy(meldung->szText2, get_s_strom_zu_hoch(channel, 0), sizeof(meldung->szText2));
		MsgAdd(*meldung, sSrcDevice);
	}
}

static void persistOutputMarker(uint8_t channel)
{
	uint8_t bit = channel == 1 ? 0x01 : 0x02;
	uint8_t markers = output_startup_markers;
	output_startup_blocked |= bit;
	if (!ReadOutputStartMarkers(&markers))
		markers = 0;
	if (WriteOutputStartMarkers((uint8_t)(markers | bit)))
		output_startup_markers = (uint8_t)(markers | bit);
	else
		printDbgLevel(DebugError, "Ausgangsmarker", "Ueberstrom: Speichern fehlgeschlagen");
}

static void startOutputStartupChannel(uint8_t channel)
{
	uint8_t bit = channel == 1 ? 0x01 : 0x02;
	if (output_startup_markers & bit) {
		setOutput1(channel == 1 ? OFF : getOutput1());
		setOutput2(channel == 2 ? OFF : getOutput2());
		outputStartupFault(channel);
		return;
	}
	if (!WriteOutputStartMarkers((uint8_t)(output_startup_markers | bit))) {
		setOutput1(channel == 1 ? OFF : getOutput1());
		setOutput2(channel == 2 ? OFF : getOutput2());
		outputStartupFault(channel);
		return;
	}
	output_startup_markers |= bit;
	output_startup_channel = channel;
	output_startup_valid_samples = 0;
	if (channel == 1) {
		previous_current1_valid = false;
		too_high_adc_val.is_chan1 = false;
		setOutput1(ON);
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);
	} else {
		previous_current2_valid = false;
		too_high_adc_val.is_chan2 = false;
		setOutput2(ON);
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_2);
	}
}

void processOutputStartup(void)
{
	uint8_t bit;
	bool over_current;
	if (!output_startup_active)
		return;
	if (output_startup_channel == 0) {
		output_startup_active = false;
		return;
	}
	bit = output_startup_channel == 1 ? 0x01 : 0x02;
	over_current = output_startup_channel == 1 ? is_over_current1 : is_over_current2;
	if (over_current || (output_startup_channel == 1 ? is_stoerung_over_current1 : is_stoerung_over_current2)) {
		AbortDrahtbruchcheck(output_startup_channel == 1, output_startup_channel == 2);
		outputStartupFault(output_startup_channel);
		if (output_startup_channel == 1)
			is_over_current1 = false;
		else
			is_over_current2 = false;
		output_startup_channel = output_startup_channel == 1 ? 2 : 0;
		output_startup_valid_samples = 0;
		if (output_startup_channel != 0)
			startOutputStartupChannel(output_startup_channel);
		else
			output_startup_active = false;
		return;
	}
	if (output_startup_valid_samples < 2)
		return;
	if (!WriteOutputStartMarkers((uint8_t)(output_startup_markers & (uint8_t)~bit))) {
		setOutput1(output_startup_channel == 1 ? OFF : getOutput1());
		setOutput2(output_startup_channel == 2 ? OFF : getOutput2());
		outputStartupFault(output_startup_channel);
	} else {
		output_startup_markers &= (uint8_t)~bit;
	}
	output_startup_channel = output_startup_channel == 1 ? 2 : 0;
	output_startup_valid_samples = 0;
	if (output_startup_channel != 0)
		startOutputStartupChannel(output_startup_channel);
	else
		output_startup_active = false;
}

void checkOutputCurrentsAndResetIfNecessary() {
	uint16_t adc_value = 0;
	value_t converted_value;

	bool is_over_current = false;
	NO_INTERRUPTS { is_over_current = is_over_current1; }

	// Kanal 1: zu hoher Strom -> Meldung erstellen
	if (is_over_current) {
		AbortDrahtbruchcheck(true, false);
		persistOutputMarker(1);
		NO_INTERRUPTS { adc_value = too_high_adc_val.chan1_value; }
		converted_value = adc2a(adc_value);
		printDbgLevelInt(DebugError, "§ ERR010 Strommmessung: Kanal 1 zu hoch [mA]: ", converted_value, 4);
		is_stoerung_over_current1 = true;
		meldung_over_current1.cModus = SET_FATSTOERUNG;
		strncpy(meldung_over_current1.szText2, get_s_strom_zu_hoch(1, converted_value), sizeof(meldung_over_current1.szText2));
		MsgAdd(meldung_over_current1, sSrcDevice);

		SysEvent2FlashFormat("ERR010 Ausg.str1 [mA] %i", converted_value);

    NO_INTERRUPTS { is_over_current1 = false; }
	}

	NO_INTERRUPTS { is_over_current = is_over_current2; }
	// Kanal 2: zu hoher Strom -> Meldung erstellen
	if (is_over_current) {
		AbortDrahtbruchcheck(false, true);
		persistOutputMarker(2);
		NO_INTERRUPTS { adc_value = too_high_adc_val.chan2_value; }
		converted_value = adc2a(adc_value);
		printDbgLevelInt(DebugError, "§ ERR011 Strommmessung: Kanal 2 zu hoch [mA]: ", converted_value, 4);
		is_stoerung_over_current2 = true;
		meldung_over_current2.cModus = SET_FATSTOERUNG;
		strncpy(meldung_over_current2.szText2, get_s_strom_zu_hoch(2, converted_value), sizeof(meldung_over_current2.szText2));
		MsgAdd(meldung_over_current2, sSrcDevice);

		SysEvent2FlashFormat("ERR011 Ausg.str2 [mA] %i", converted_value);

		NO_INTERRUPTS { is_over_current2 = false; }
	}

	bool too_high = false;
	NO_INTERRUPTS { too_high = too_high_adc_val.is_chan1; }
	// Kanal 1: Wert okay. Stoerung zuruecksetzen, falls vorhanden. Sonst Timer fuer Ueberstrommeldung stoppen
	if (!too_high && !(output_startup_blocked & 0x01)) {
		if (is_stoerung_over_current1) {
			MsgDelete(meldung_over_current1, sSrcDevice);
			is_stoerung_over_current1 = false;
		}
	}

	NO_INTERRUPTS { too_high = too_high_adc_val.is_chan2; }
	// Kanal 2: Wert okay. Stoerung zuruecksetzen, falls vorhanden. Sonst Timer fuer Ueberstrommeldung stoppen
	if (!too_high && !(output_startup_blocked & 0x02)) {
		if (is_stoerung_over_current2) {
			MsgDelete(meldung_over_current2, sSrcDevice);
			is_stoerung_over_current2 = false;
		}
	}
}


void prepareCurrentMeasurement(void) {
	current_scan_valid = R_GPIO_PinRead(OUTPUT_DSEL) == READ_CHANNEL_1
		? getOutput1() : getOutput2();
}

void adc_current_callback(void *args) {
	adc_cb_args_t *cb_args = (adc_cb_args_t *)args;
	if (cb_args->event != ADC_EVT_SCAN_COMPLETE)
		return;

	// DSEL bleibt vom Scanstart bis hier unveraendert; kein separater Kanalzaehler.
	bool is_channel1 = R_GPIO_PinRead(OUTPUT_DSEL) == READ_CHANNEL_1;


	// Bei einigen Geraeten ist Stromausgang gar nicht aktiv. In diesen Faellen so schnell wie moeglich wieder weg
	//if (!is_output1_on && !is_output2_on)
	if(!getOutput1() && !getOutput2())//SH250731
		return;

	// Ausgang 1 war/ist aus oder wurde waehrend der Messung abgeschaltet.
	//if (is_channel1 && !is_output1_on)
	if(is_channel1 && (!getOutput1() || !current_scan_valid))
	{
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_2);
		return;
	// Ausgang 2 war/ist aus oder wurde waehrend der Messung abgeschaltet.
	}
	//else if (!is_channel1 && !is_output2_on)
	else if(!is_channel1 && (!getOutput2() || !current_scan_valid))
	{
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);
		return;
	}

	uint16_t adc_value = 0;

	adc_err_t Error = R_ADC_Read(0, ADC_REG_CH0, &adc_value);
	if (is_channel1)
		output_current1_err.adc_err = Error;
	else
		output_current2_err.adc_err = Error;
	// Fehlerhafte Messungen weder als Nullstrom werten noch zur Abschaltung nutzen.
	if (Error != ADC_SUCCESS)
		return;

	if (is_channel1) {
		if (output_startup_active && output_startup_channel == 1
				&& adc_value <= CHAN1_SHUTDOWN_ADC_VALUE && output_startup_valid_samples < 2)
			output_startup_valid_samples++;
		if (previous_current1_valid
				&& too_high_adc_val.chan1_value > CHAN1_SHUTDOWN_ADC_VALUE
				&& adc_value > CHAN1_SHUTDOWN_ADC_VALUE) {
			setOutput1(OFF);
			NO_INTERRUPTS { is_over_current1 = true; }
			too_high_adc_val.is_chan1 = true;
		} else {
			// Ein erster hoher Wert nach einer Pause bestaetigt keine Entwarnung.
			if (adc_value <= CHAN1_SHUTDOWN_ADC_VALUE)
				too_high_adc_val.is_chan1 = false;
			previous_current1_valid = true;
		}
		too_high_adc_val.chan1_value = adc_value;
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_2);
	} else {
		if (output_startup_active && output_startup_channel == 2
				&& adc_value <= CHAN2_SHUTDOWN_ADC_VALUE && output_startup_valid_samples < 2)
			output_startup_valid_samples++;
		if (previous_current2_valid
				&& too_high_adc_val.chan2_value > CHAN2_SHUTDOWN_ADC_VALUE
				&& adc_value > CHAN2_SHUTDOWN_ADC_VALUE) {
			setOutput2(OFF);
			NO_INTERRUPTS { is_over_current2 = true; }
			too_high_adc_val.is_chan2 = true;
		} else {
			// Ein erster hoher Wert nach einer Pause bestaetigt keine Entwarnung.
			if (adc_value <= CHAN2_SHUTDOWN_ADC_VALUE)
				too_high_adc_val.is_chan2 = false;
			previous_current2_valid = true;
		}
		too_high_adc_val.chan2_value = adc_value;
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);
	}
}


value_t adc2a(uint16_t acd_value) {
	switch (power_switch_type) {
		case h_BTS5045:
			return acd_value;
		case h_BTT6100:
			return (acd_value * 10) / 25;
		default:
			printDbgLevel(DebugError, "Power Switch Type noch nicht oder falsch gesetzt", "Kann Strom nicht messen");
			return VALUE_NO_INPUT;
	}
}


void setOutput1(bool is_on)
{
	uint8_t counter=0;//SH250801 pruefen ob geschaltet
	if (is_on && ((output_startup_blocked & 0x01) || ((output_startup_markers & 0x01) && !(output_startup_active && output_startup_channel == 1))))
		return;
	while(counter<5){
		if (is_on) {
			R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_HIGH);
			//CommTxString(COM1, "\tRelais1 UE test ON");//BWA
			//is_output1_on = true;SH250731 unzuverlaessig -> getOutput1()
			R_BSP_SoftwareDelay(3, BSP_DELAY_MILLISECS);
		} else {
			R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_LOW);
			// Nach LOW kann der ADC-Interrupt keine gueltige Probe mehr hinzufuegen.
			previous_current1_valid = false;
			if (R_GPIO_PinRead(OUTPUT_DSEL) == READ_CHANNEL_1)
				current_scan_valid = false;
			//CommTxString(COM1, "\tRelais1 UE test OFF");//BWA
			//is_output1_on = false;SH250731 unzuverlaessig -> getOutput1()
		}
		if(R_GPIO_PinRead(OUTPUT_IN1SV)==is_on)return;//SH250728 schaltet manchmal nicht wirklich ein obwohl durchlaufen!! -> pruefen ob geschaltet!
		counter++;
	}
	if(counter)printDbgLevelInt(DebugError, "ERR setOutput1() Versuche:",counter,1);//###
}

void setOutput2(bool is_on) {
	uint8_t counter=0;//SH250801 pruefen ob geschaltet
	if (is_on && ((output_startup_blocked & 0x02) || ((output_startup_markers & 0x02) && !(output_startup_active && output_startup_channel == 2))))
		return;
	while(counter<5){
		if (is_on) {
			R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_HIGH);
			//CommTxString(COM1, "\tRelais1 UE ab ON");//
			//is_output2_on = true;SH250731 unzuverlaessig -> getOutput2()
			R_BSP_SoftwareDelay(3, BSP_DELAY_MILLISECS);
		} else {
			R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_LOW);
			// Nach LOW kann der ADC-Interrupt keine gueltige Probe mehr hinzufuegen.
			previous_current2_valid = false;
			if (R_GPIO_PinRead(OUTPUT_DSEL) == READ_CHANNEL_2)
				current_scan_valid = false;
			//CommTxString(COM1, "\tRelais1 UE ab OFF");//
			//is_output2_on = false;SH250731 unzuverlaessig -> getOutput2()
		}
		if(R_GPIO_PinRead(OUTPUT_IN2SV)==is_on)return;//SH250728 schaltet manchmal nicht wirklich ein obwohl durchlaufen!! -> pruefen ob geschaltet!
		counter++;
	}
	if(counter)printDbgLevelInt(DebugError, "ERR setOutput2() Versuche:",counter,1);//###
}
bool getOutput1() {
	//return is_FK1SV_on;//OK
	return R_GPIO_PinRead(OUTPUT_IN1SV);//OK
	//return is_output1_on;//gesetzte Variable aus setOutput1()  geht/reicht nicht zuverlaessig
}
bool getOutput2() {
	//return is_FK2SV_on;
	return R_GPIO_PinRead(OUTPUT_IN2SV);//OK
	//return is_output2_on;//gesetzte Variable aus setOutput2()  geht/reicht nicht zuverlaessig
}


bool isOverCurrent() {
	// Eine bestehende kanalbezogene Stoerung bleibt auch bei ausgeschaltetem Ausgang aktiv.
	if (is_stoerung_over_current1 || is_stoerung_over_current2)
		return true;

	// Ausgaenge aus und keine gespeicherte Ueberstromanzeige: alte ADC-Werte ignorieren.
	if (!getOutput1() && !getOutput2())
		return false;

	// Einer der letzten Messwerte war zu hoch -> Ueberstrom zurueckgeben.
	if (too_high_adc_val.chan1_value > CHAN1_SHUTDOWN_ADC_VALUE
			|| too_high_adc_val.chan2_value > CHAN2_SHUTDOWN_ADC_VALUE)
		return true;

	return false;
}
