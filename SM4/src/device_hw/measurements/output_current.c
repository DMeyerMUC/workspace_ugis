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

#include "value_handler.h"

#include "utils.h"
#include "sm4_pin_config.h"
#include "adc.h"
#include "display.h"
#include "timer.h"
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

uint8_t m_TimerOutput1Reset = INIT_TIMER;
uint8_t m_TimerOutput2Reset = INIT_TIMER;


timer_t m_TimerOverCurrent1 = INIT_TIMER;
timer_t m_TimerOverCurrent2 = INIT_TIMER;

// Ist Ausgang gerade aus und es wird auf den Timer gewartet um ihn wieder anzustellen?
volatile bool is_waiting_for_output1_current_reset = false;
volatile bool is_waiting_for_output2_current_reset = false;
// Ist Ausgang noch aus, der Timer ist aber abgelaufen? -> wieder anstellen
volatile bool is_output1_current_ready_to_be_switched_on = false;
volatile bool is_output2_current_ready_to_be_switched_on = false;

// gemessener ADC-Wert nach mA
value_t adc2a(uint16_t acd_value);

bool setupCurrentMeasuring1();
bool setupCurrentMeasuring2();

void onTimerOverCurrent1(void);
void onTimerOverCurrent2(void);

void onTimerOutput1Reset(void);
void onTimerOutput2Reset(void);

bool setupCurrentMeasuring() {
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
	sprintf(meldung_over_current1.szText3, "Limit: %umA", output_current1_limits.UPPER_LIMIT);
	meldung_over_current1.szText3[sizeof(meldung_over_current1.szText3) - 1] = '\0';

	meldung_over_current2.cModus = SET_FATSTOERUNG;
	strcpy(meldung_over_current2.szGruppe, get_s_gruppe_stoerung_stromausgang(2));
	strcpy(meldung_over_current2.szMelder, (char *)s_melder_000);
	strcpy(meldung_over_current2.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	fb20(meldung_over_current2.szText2);
	sprintf(meldung_over_current2.szText3, "Limit: %umA", output_current2_limits.UPPER_LIMIT);
	meldung_over_current2.szText3[sizeof(meldung_over_current2.szText3) - 1] = '\0';

	bool fin1 = setupCurrentMeasuring1();
	bool fin2 = setupCurrentMeasuring2();

	// ersten Kanal zuerst lesen
	R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);

	// Diagnostik immer an
	R_GPIO_PinWrite(OUTPUT_DEN, GPIO_LEVEL_HIGH);

	printDbgLevel(DebugAlways, "Strommessung           ", "Ausgänge an");
	setOutput1(ON);
	setOutput2(ON);

	printDbgLevel(DebugAlways, "Strommessung           ", "initialisiert");

	return fin1 && fin2;
}


bool setupCurrentMeasuring1() {
  m_TimerOutput1Reset = SetTimer(RETRY_CURRENT_OUTPUT_DELAY, onTimerOutput1Reset);
  StoppTimer(m_TimerOutput1Reset);

	m_TimerOverCurrent1 = SetTimer(OVER_CURRENT_TIMEOUT, onTimerOverCurrent1);
	StoppTimer(m_TimerOverCurrent1);

	return setupValues(&current_measures1, entity_output_current1);
}

bool setupCurrentMeasuring2() {
  m_TimerOutput2Reset = SetTimer(RETRY_CURRENT_OUTPUT_DELAY, onTimerOutput2Reset);
  StoppTimer(m_TimerOutput2Reset);

	m_TimerOverCurrent2 = SetTimer(OVER_CURRENT_TIMEOUT, onTimerOverCurrent2);
	StoppTimer(m_TimerOverCurrent2);

	return setupValues(&current_measures2, entity_output_current2);
}

void checkOutputCurrentsAndResetIfNecessary() {
	uint16_t adc_value = 0;
	value_t converted_value;

	bool is_over_current = false;
	NO_INTERRUPTS { is_over_current = is_over_current1; }

	// Kanal 1: zu hoher Strom -> Meldung erstellen
	if (is_over_current) {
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

	bool is_output_current_ready_to_be_switched_on = false;
	NO_INTERRUPTS { is_output_current_ready_to_be_switched_on = is_output1_current_ready_to_be_switched_on; }
	// Ausgang 1 wieder an fuer neuen Versuch
	if (is_output_current_ready_to_be_switched_on) {
		NO_INTERRUPTS { is_output1_current_ready_to_be_switched_on = false; }
		setOutput1(ON);
		printDbgLevel(DebugSensorInfo, "§ Strommmessung ", "Kanal 1 wieder an");
	}

	NO_INTERRUPTS { is_output_current_ready_to_be_switched_on = is_output2_current_ready_to_be_switched_on; }
	// Ausgang 2 wieder an fuer neuen Versuch
	if (is_output_current_ready_to_be_switched_on) {
		NO_INTERRUPTS { is_output2_current_ready_to_be_switched_on = false; }
		setOutput2(ON);
		printDbgLevel(DebugSensorInfo, "§ Strommmessung ", "Kanal 2 wieder an");
	}

	bool too_high = false;
	NO_INTERRUPTS { too_high = too_high_adc_val.is_chan1; }
	// Kanal 1: Wert okay. Stoerung zuruecksetzen, falls vorhanden. Sonst Timer fuer Ueberstrommeldung stoppen
	if (!too_high) {
		if (is_stoerung_over_current1) {
			MsgDelete(meldung_over_current1, sSrcDevice);
			is_stoerung_over_current1 = false;
		} else if (TIMER_RUNNING == GetTimerState(m_TimerOverCurrent1)) {
			StoppTimer(m_TimerOverCurrent1);
		}
	}

	NO_INTERRUPTS { too_high = too_high_adc_val.is_chan2; }
	// Kanal 2: Wert okay. Stoerung zuruecksetzen, falls vorhanden. Sonst Timer fuer Ueberstrommeldung stoppen
	if (!too_high) {
		if (is_stoerung_over_current2) {
			MsgDelete(meldung_over_current2, sSrcDevice);
			is_stoerung_over_current2 = false;
		} else if (TIMER_RUNNING == GetTimerState(m_TimerOverCurrent2)) {
			StoppTimer(m_TimerOverCurrent2);
		}
	}
}


void adc_current_callback(void *args) {
	static bool is_channel1 = true;
	static int jumper = 0;


	// Bei einigen Geraeten ist Stromausgang gar nicht aktiv. In diesen Faellen so schnell wie moeglich wieder weg
	//if (!is_output1_on && !is_output2_on)
	if(!getOutput1() && !getOutput2())//SH250731
		return;

	// Ausgang 1 ist aus und soll gemessen werden. Nur umschalten und weg
	//if (is_channel1 && !is_output1_on)
	if(is_channel1 && !getOutput1())//SH250731
	{
		is_channel1 = !is_channel1;
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_2);
		return;
	// Ausgang 2 ist aus und soll gemessen werden. Nur umschalten und weg
	}
	//else if (!is_channel1 && !is_output2_on)
	else if(!is_channel1 && !getOutput2())//SH250731
	{
		is_channel1 = !is_channel1;
		R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);
		return;
	}

	uint16_t adc_value = 0;

	// Nur alle 5 mal messen. Sonst wird nicht schnell genug umgeschaltet und zu viel Overhead
	jumper++;
	if (jumper >= 5)
		jumper = 0;
	else
		return;

	adc_cb_args_t *cb_args = (adc_cb_args_t *)args;
	if (cb_args->event == ADC_EVT_SCAN_COMPLETE) {
		if (R_ADC_Read(0, ADC_REG_CH0, &adc_value))
			printDbgLevel(DebugError, "ADC Fehler", "Kanal 0 nicht lesbar");
		if (is_channel1) {
			if (too_high_adc_val.chan1_value > CHAN1_SHUTDOWN_ADC_VALUE && adc_value > CHAN1_SHUTDOWN_ADC_VALUE) {
				setOutput1(OFF);
				if (TIMER_RUNNING != GetTimerState(m_TimerOverCurrent1))
					ReStartTimer(m_TimerOverCurrent1);
				ReStartTimer(m_TimerOutput1Reset);
				too_high_adc_val.is_chan1 = true;
			} else {
				too_high_adc_val.is_chan1 = false;
			}
			too_high_adc_val.chan1_value = adc_value;
			R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_2);
		} else {
			if (too_high_adc_val.chan2_value > CHAN2_SHUTDOWN_ADC_VALUE && adc_value > CHAN2_SHUTDOWN_ADC_VALUE) {
				setOutput2(OFF);
				if (TIMER_RUNNING != GetTimerState(m_TimerOverCurrent2))
					ReStartTimer(m_TimerOverCurrent2);
				ReStartTimer(m_TimerOutput2Reset);
				too_high_adc_val.is_chan2 = true;
			} else {
				too_high_adc_val.is_chan2 = false;
			}
			too_high_adc_val.chan2_value = adc_value;
			R_GPIO_PinWrite(OUTPUT_DSEL, READ_CHANNEL_1);
		}
		is_channel1 = !is_channel1;
	}
	IR(S12AD, S12ADI0) = 0;			// Interrupt wieder freigeben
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
	while(counter<5){
		if (is_on) {
			R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_HIGH);
			//CommTxString(COM1, "\tRelais1 UE test ON");//BWA
			//is_output1_on = true;SH250731 unzuverlaessig -> getOutput1()
			R_BSP_SoftwareDelay(3, BSP_DELAY_MILLISECS);
		} else {
			R_GPIO_PinWrite(OUTPUT_IN1SV, GPIO_LEVEL_LOW);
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
	while(counter<5){
		if (is_on) {
			R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_HIGH);
			//CommTxString(COM1, "\tRelais1 UE ab ON");//
			//is_output2_on = true;SH250731 unzuverlaessig -> getOutput2()
			R_BSP_SoftwareDelay(3, BSP_DELAY_MILLISECS);
		} else {
			R_GPIO_PinWrite(OUTPUT_IN2SV, GPIO_LEVEL_LOW);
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


void onTimerOutput1Reset(void) {
	StoppTimer(m_TimerOutput1Reset);
	is_output1_current_ready_to_be_switched_on = true;
}

void onTimerOutput2Reset(void) {
	StoppTimer(m_TimerOutput2Reset);
	is_output2_current_ready_to_be_switched_on = true;
}

void onTimerOverCurrent1(void) {
	// Stoerung liegt bereits an -> zurueck
	if (is_stoerung_over_current1)
		return;
	is_over_current1 = true;
	StoppTimer(m_TimerOverCurrent1);
}

void onTimerOverCurrent2(void) {
	// Stoerung liegt bereits an -> zurueck
	if (is_stoerung_over_current2)
		return;
	is_over_current2 = true;
	StoppTimer(m_TimerOverCurrent2);
}

bool isOverCurrent() {
	// Ausgaenge aus, sicher kein Ueberstrom
	if (!getOutput1() && !getOutput2())
		return false;

	// Stoerung bereits erstellt -> auf jeden Fall Ueberstrom
	if (is_stoerung_over_current1 || is_stoerung_over_current2)
		return true;

	// War Ueberstrom, wird gleich wieder gemessen -> Ueberstrom zurueckgeben
	if ((TIMER_RUNNING == GetTimerState(m_TimerOutput1Reset) || (TIMER_RUNNING == GetTimerState(m_TimerOutput2Reset))))
		return true;

	// Einer der letzten Messwerte war zu hoch -> Ueberstrom zurueckgeben
	if (too_high_adc_val.chan1_value > CHAN1_SHUTDOWN_ADC_VALUE
			|| too_high_adc_val.chan2_value > CHAN2_SHUTDOWN_ADC_VALUE)
		return true;

	return false;
}
