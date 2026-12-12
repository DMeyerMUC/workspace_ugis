/*
 * input_voltage.c
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 *SH240613 checkSVER() hinzu
 *SH241029 checkInputVoltages() und checkSchleichenderDrahtbruch() -> Jetzt ueber ERR_FATSTOERUNG (wird bei CountMessages gesetzt)
 *SH250729 Ausschalten: nicht auf beim einschalten gesetzte Variable verlasssen: Register/FK1SV druefen ob anderer ==an
 *SH250801 Scalten+Debug nicht mehr in Timer: erst in checkInputVoltages() - in Timer nur Flag setzen
 */



#include "input_voltage.h"
#include "hardware.h"//SH240118 Detrieb-Led blink bei nur eine Spannung
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "anzeige.h"//SetIFStoerung()
#include "value_handler.h"
#include "timer.h"
#include "meldungen.h"
#include "measurements/output_current.h"
#include "UGISbus.h"
#include "utils.h"
#include "adc.h"
#include "syscon.h"
#include "strings.h"

#include "moduldata.h"
#include "fbf.h"

// TODO: Mehrfache Divisionen des gleichen Werts mit 1000.0 auslagern (wenn ausserhalb von Debug-Nachrichten)


const float WEAK_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE = 0.805f;
const float WEAK_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE = 0.85f;
const float STRICT_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE = 0.767f;
const float STRICT_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE = 0.77f;

measured_values_t voltage_measures1;
measured_values_t voltage_measures2;

timer_t m_Timer_slave_initiates_drahtbruchmessung = INIT_TIMER;
static bool voltage_measuring_initialized = false;
static bool drahtbruch_config_enabled = false;
static uint8_t drahtbruch_config_address = 0;
static bool drahtbruch_config_requested = false;
static volatile bool drahtbruch_request_due = false;
static void startDrahtbruchcheck(uint8_t device);

/* Aktive FBF-Anzeigen inklusive Raster, ohne Betriebs-LED; Blinken zaehlt als aktiv (0..9). */
uint8_t getActiveFatFbfLedCount(void);

bool isDrahtbruchConfigured(void)
{
	return voltage_measuring_initialized && HardwareRevision > V1C
			&& (cMyAdr == 1 || cMyAdr == 2)
			&& sysconpro_config.UGISBusAktiv() && sysconpro_config.DrahtbruchcheckAktiv();
}

/*
 * Zaehlt die am Master bekannten FBF-Anzeigen einschliesslich der drei Raster-LEDs.
 * Blinkende LEDs zaehlen als aktiv, unabhaengig von ihrer momentanen Blinkphase.
 * Die lokal gesteuerte Betriebs-LED ist hier nicht bekannt und wird nicht mitgezaehlt.
 */
uint8_t getActiveFatFbfLedCount(void)
{
	uint8_t led;
	uint8_t state;
	uint8_t count = 0;

	/* UGIS-LED-IDs aus moduldata.h: sechs Anzeigen und drei Raster-LEDs. */
	for (led = LED_LoeschAnlage; led <= LED_Key_BF; led++) {
		state = StateFbfLed[led];
		if (state == tLED_ON || state == tLED_1HZ || state == tLED_2HZ)
			count++;
	}

	bool is_alarm = get_meldungen_in_logischer_ebene(lvl_alarm) > 0;
	bool is_stoerung = get_meldungen_in_logischer_ebene(lvl_stoerung) > 0;
	bool is_abschaltung = get_meldungen_in_logischer_ebene(lvl_abschaltung) > 0;

	if (is_alarm)
		count++;
	if (is_stoerung || is_abschaltung)
		count++;

	return count;
}

value_t getWeakDrahtbruchResetStoerungVoltage(bool is_24V, value_t mean_master_voltage) {
	if (is_24V) {
		if (mean_master_voltage < 28000 && mean_master_voltage >= 26000) {
			return getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage) + 200;
		} else if (mean_master_voltage < 26000 && mean_master_voltage >= 24000) {
			return getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage) + 200;
		} else if (mean_master_voltage < 24000 && mean_master_voltage >= 22000) {
			return getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage) + 250;
		} else if (mean_master_voltage < 22000 && mean_master_voltage >= 20000) {
			return getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage) + 250;
		} else if (mean_master_voltage < 20000 && mean_master_voltage >= 18000) {
			return getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage) + 300;
		} else {
			return WEAK_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE * mean_master_voltage + 200;
		}
	} else {
			return WEAK_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE * mean_master_voltage + 200;
	}
}

value_t getWeakDrahtbruchStoerungVoltage(bool is_24V, value_t mean_master_voltage) {
	typedef struct
	{
    value_t voltage_mv;
    value_t voltage_drop_mv;
	} VoltageDropPoint_t;

	if (is_24V) {
	    static const VoltageDropPoint_t points[] =
    {
        { 27000u, 11800u },	// Master-Ist: 26,6. FBT 54,8 Ohm: 22,7 - 22,9. FBT 62 Ohm: 22,2 - 22,4
        { 25000u, 9800u },	// Master-Ist: 24,7. FBT 54,8 Ohm: 20,5 - 20,7. FBT 62 Ohm: 20,0 - 20,2
        { 23000u, 7800u },	// Master-Ist: 22,8. FBT 54,8 Ohm: 18,2 - 18,5. FBT 62 Ohm: 17,7 - 17,9
        { 21000u, 5800u },	// Master-Ist: 20,9. FBT 54,8 Ohm: 15,8 - 16,1. FBT 62 Ohm: 15,1 - 15,4
        { 19000u, 3800u }		// Master-Ist: 18,9. FBT 54,8 Ohm: 13,1 - 13,5. FBT 62 Ohm: 12,1 - 12,5
    };

    uint16_t i;
    value_t voltage_drop;

    /*
     * Oberhalb des höchsten Messpunktes zunächst den Wert
     * des höchsten Messpunktes verwenden.
     */
    if (mean_master_voltage >= points[0].voltage_mv)
    {
        voltage_drop = points[0].voltage_drop_mv;
    }
    else
    {
        for (i = 0u; i < 4u; i++)
        {
            if (mean_master_voltage >= points[i + 1u].voltage_mv)
            {
                value_t voltage_difference;
                uint16_t position;
                value_t drop_difference;

                voltage_difference =
                    points[i].voltage_mv -
                    points[i + 1u].voltage_mv;

                position =
                    points[i].voltage_mv -
                    mean_master_voltage;

                drop_difference =
                    points[i + 1u].voltage_drop_mv -
                    points[i].voltage_drop_mv;

                voltage_drop =
                    points[i].voltage_drop_mv +
                    ((value_t)position * drop_difference) /
                    voltage_difference;

                return mean_master_voltage - voltage_drop - getActiveFatFbfLedCount() * 100;
            }
        }

        /*
         * Unterhalb des niedrigsten Messpunktes wie bisher
         * das prozentuale Modell verwenden.
         */
        return WEAK_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE
               * mean_master_voltage - getActiveFatFbfLedCount() * 100;
    }

    return mean_master_voltage - voltage_drop - getActiveFatFbfLedCount() * 100;
	} else {
			return WEAK_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE * mean_master_voltage - getActiveFatFbfLedCount() * 100;
	}
}

value_t getStrictDrahtbruchStoerungVoltage(bool is_24V, value_t mean_master_voltage) {
	return getWeakDrahtbruchResetStoerungVoltage(is_24V, mean_master_voltage) - 3000;		// FIXME Das hier auch noch variabel (je nach Spannung) machen, anders anpassen oder rauswerfen
}

bool GetSetIsVdSSpannungsueberwachung(enum GET_SET_RESET direction, bool set) {
	static bool is_vds_spannungsueberwachung = false;

	if (direction == GET_STATUS) {
		return is_vds_spannungsueberwachung;
	} else {
		is_vds_spannungsueberwachung = set;
		return true;
	}
}

// Eingangsspannung 10.0V: Messung Ausgang 1: 11.1, Messung Ausgang 2: 11.0
// Eingangsspannung 25.0V: Messung Ausgang 1: 25.7, Messung Ausgang 2: 25.5
// -> Kompromiss: Immer 0.8V abziehen
const int16_t VOLTAGE_CORRECTION = -800;

static bool setupVoltageMeasuring1();
static bool setupVoltageMeasuring2();

bool checkSlaveVoltageWithVdSSpannungsmessung();

static adc_err_t readVoltagePair(value_t *voltage1, value_t *voltage2);
static bool slave_voltage_scan_retry_required = false;
static const uint8_t DRAHTBRUCH_SLAVE_SAMPLES = 3;

enum slave_drahtbruch_state {
	NOTHING_NEXT,
	CHAN1_NEXT,
	CHAN2_NEXT,
	CHAN12_NEXT_AFTER_CHAN1_OFF,
	CHAN12_NEXT_AFTER_CHAN2_OFF
};

static value_t last_voltage1 = VALUE_T_MIN;
static value_t last_voltage2 = VALUE_T_MIN;
static enum slave_drahtbruch_state which_next = NOTHING_NEXT;
static uint32_t channel1_sample_sum = 0;
static uint32_t channel2_sample_sum = 0;
static uint8_t channel1_sample_count = 0;
static uint8_t channel2_sample_count = 0;
static bool channel1_sample_sent = false;
static bool channel2_sample_sent = false;
static bool slave_voltage_measurement_initialized = false;
static void resetSlaveDrahtbruchMessung(void);

value_t adc2v(uint16_t adc_value);

MELDUNG_T drahtbruch_ausgesetzt_meldung;

/** Meldung fuer Spannung passt nicht + Spannungswert und strikt-Angabe */
struct voltage_meldung {
	MELDUNG_T meldung;
	value_t voltage;
	bool is_strict;
};

/** Eine Meldung fuer schleichender Drahtbruch + Spannungswerte und strikt-Angaben fuer alle Geraete einzeln */
struct voltage_schleichender_drahtbruch_meldung {
	MELDUNG_T meldung;
	struct {
		value_t voltage;
		bool is_strict;
	} states[MaxDeviceAnz + 1];
};

enum drahtbruch_switch_flag {
	DRAHTBRUCH_SWITCH_CHANNEL_OFF = 0x01,
	DRAHTBRUCH_SWITCH_CHANNEL_ON = 0x02
};

enum drahtbruch_channel_mask {
	DRAHTBRUCH_CHANNEL1_OFF = 0x01,
	DRAHTBRUCH_CHANNEL2_OFF = 0x02
};

/** Flag wird gesetzt wenn eine Stoerung geloescht wird. Anschliessend kann geschaut werden ob keine mehr existiert und dann LED auf SM4 wieder an, statt blinken */
bool msg_deleted = false;
uint8_t FlagSwitchDrahtbruchcheck=0;
static uint8_t drahtbruch_channel_off_mask=0;

bool isDrahtbruchcheckChannelOff(void)
{
	return drahtbruch_channel_off_mask != 0;
}


measurement_err_t input_voltage1_err;
measurement_err_t input_voltage2_err;

struct voltage_schleichender_drahtbruch_meldung vsdm_schleichender_drahtbruch1 = { 0 };	/** Verwaltung der Meldungen fuer schleichender Drahtbruch Kanal 1 */
struct voltage_schleichender_drahtbruch_meldung vsdm_schleichender_drahtbruch2 = { 0 };	/** Verwaltung der Meldungen fuer schleichender Drahtbruch Kanal 2 */
struct voltage_meldung vm_eingangsspannung1 = { { 0 }, VALUE_T_MIN, false};							/** Verwaltung der Meldung Eingangsspannung passt nicht Kanal 1 */
struct voltage_meldung vm_eingangsspannung2 = { { 0 }, VALUE_T_MIN, false};							/** Verwaltung der Meldung Eingangsspannung passt nicht Kanal 2 */

uint8_t SollEingagsSpannung=12;//SH250722 Eingangsspannung 12 oder 24

typedef enum {
	NO_ERROR,			/** kein Fehler */
	ERROR_WEAK,		/** schwacher Fehler (ist selbststaendig ruecksetzbar) */
	ERROR_STRICT,	/** strikte Fehler (Reboot notwendig) */
} t_voltage_state;

t_voltage_state arr_drahtbruch_chan1[MaxDeviceAnz + 1] = { NO_ERROR };		/** Schleichender Drahtbruch Zustaende der Slaves Kanal 1 */	// FIXME: Mit mit struct voltage_schleichender_drahtbruch mergen
t_voltage_state arr_drahtbruch_chan2[MaxDeviceAnz + 1] = { NO_ERROR };		/** Schleichender Drahtbruch Zustaende der Slaves Kanal 2 */	// FIXME: Mit mit struct voltage_schleichender_drahtbruch mergen
static t_voltage_state prev_arr_drahtbruch_chan1[MaxDeviceAnz + 1] = { NO_ERROR };
static t_voltage_state prev_arr_drahtbruch_chan2[MaxDeviceAnz + 1] = { NO_ERROR };

t_voltage_state interpretVoltage(value_t voltage, bool is_24V, bool is_master);
bool isResetVoltage(value_t voltage, bool is_24V, bool is_master);

timer_t m_TimerDrahtbruchcheckKanalAus = INIT_TIMER;		/** Master: Timer, der ansagt, wenn ein Kanal ausgeschaltet werden soll fuer Drahtbruchmessung */
timer_t m_TimerDrahtbruchcheckKanalEin = INIT_TIMER;		/** Master: Timer, der ansagt, wenn ein Kanal wieder eingeschaltet werden soll (Drahtbruchmessung durch) */
const int DRAHTBRUCHCHECK_INTERVAL = 5000;							/** Master: Alle x ms einen Kanal ausmachen fuer Drahtbruchmessung */
const int VOLTAGE_MEASURE_INTERVAL = 5000;							/** Alle x ms eigene Eingangsspannung messen */
const int DRAHTBRUCHCHECK_RESET = 500;									/** Master": Nach x ms Ausgang wieder aus, wenn Drahtbruchmessung gestartet wurde */

void OnTimerSlaveInitiatesDrahtbruchmessung() {
	StoppTimer(m_Timer_slave_initiates_drahtbruchmessung);
	KillTimer(&m_Timer_slave_initiates_drahtbruchmessung);
	drahtbruch_request_due = true;
}

void OnTimerDrahtbruchcheckKanalAus(void)
{
	FlagSwitchDrahtbruchcheck |= DRAHTBRUCH_SWITCH_CHANNEL_OFF;//Bit1 = soll ausschalten
}
void ShallDrahtbruchcheckKanalAus(void)//SH250801 aus OnTimer... raus
{
	static bool is_channel1 = true;//auszuschaltender Kanal
	if (cMyAdr != 1 || !isDrahtbruchConfigured())
		return;
	printDbgLevelFormat(DebugSensorInfo, "  %s\n", " ");

	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & (ERR_UGIS | ERR_ADR_DBL | ERR_ADR_FAIL))
	{
		printDbgLevelFormat(DebugSensorWarning, "§ Drahtbruchcheck: ###ERR keinen Kanal ausschalten, da UGIS-Bus-Störung\n");//"###"
		return;
	}

	if (isOverCurrent()) {
		printDbgLevelFormat(DebugSensorWarning, "§ Drahtbruchcheck: Kein Kanal aus wegen Überstrom im Ausgang\n");
		return;
	}

	if (!GetSetIsVdSSpannungsueberwachung(GET_STATUS, true)) {
		printDbgLevelFormat(DebugSensorWarning, "§ Drahtbruchcheck: Kein Kanal aus wegen VdS-Spannungsüberwachung deaktiviert\n");
		return;
	}

	printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: %s\n", is_channel1 ? "Kanal 1 aus" : "Kanal 2 aus");
	//soll Kanal1 ausschalten - 2 muss an sein
	if (is_channel1 && getOutput2() == ON) {
			setOutput1(OFF);
			drahtbruch_channel_off_mask |= DRAHTBRUCH_CHANNEL1_OFF;
	}
	//soll Kanal2 ausschalten - 1 muss an sein
	else if (!is_channel1 && getOutput1() == ON) {
			setOutput2(OFF);
			drahtbruch_channel_off_mask |= DRAHTBRUCH_CHANNEL2_OFF;
	}
	else
		printDbgLevelFormat(DebugError, "§ Drahtbruchcheck: ###ERR Kanal nicht aus weil der andere nicht an war\n");//### sollte eigentlich hier auffliegen?!
	is_channel1 = !is_channel1;//next anderer Kanal
	ReStartTimer(m_TimerDrahtbruchcheckKanalEin);
}

void OnTimerDrahtbruchcheckKanalEin(void)//SH250801 aus OnTimer... raus
{
	FlagSwitchDrahtbruchcheck |= DRAHTBRUCH_SWITCH_CHANNEL_ON;//Bit2 = soll einschalten
}

void ShallDrahtbruchcheckKanalEin(void)//SH250801 aus Timer raus
{
	StoppTimer(m_TimerDrahtbruchcheckKanalEin);
	//### wiso pruefen ob anderer Kanal an?? -> pruefen ob dieser Kanal aus war??
	if (getOutput1() == ON)
	{
		setOutput2(ON);
		if (getOutput2() == ON) {
			drahtbruch_channel_off_mask &= (uint8_t)~DRAHTBRUCH_CHANNEL2_OFF;
			printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Kanal 2 wieder an\n");
		}
	}
	else if (getOutput2() == ON)
	{
		setOutput1(ON);
		if (getOutput1() == ON) {
			drahtbruch_channel_off_mask &= (uint8_t)~DRAHTBRUCH_CHANNEL1_OFF;
			printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Kanal 1 wieder an\n");
		}
	}
	else
		printDbgLevelFormat(DebugError, "§ Drahtbruchcheck: ###ERR Beide Kanäle sind aus. Schalte keinen ein\n");//### wie/wann dann wieder?
		//geht anscheinendt eh nicht: wenn einen Kanal nicht wirklich eingeschaltet: schaltet diesen nun
}


/** Struktur, in der die Messwerte fuer den schleichenden Drahtbruch gespeichert werden, die von den Slaves kommen */
typedef struct {	// FIXME: Mit struct voltage_schleichender_drahtbruch_meldung mergen
	measured_values_t c1;				/** Kanal 1 */
	measured_values_t c2;				/** Kanal 2 */
} t_schleichender_drahtbruch_values;
t_schleichender_drahtbruch_values schleichender_drahtbruch_values[MaxDeviceAnz + 1];

static void resetDrahtbruchValues(measured_values_t *values)
{
	values->next_index_to_fill = 0;
	values->is_ready = false;
	if (values->values != NULL)
		memset(values->values, 0, values->num_values * sizeof(value_t));
}

void resetDrahtbruchDevice(uint8_t device)
{
	if (device > MaxDeviceAnz)
		return;
	resetDrahtbruchValues(&schleichender_drahtbruch_values[device].c1);
	resetDrahtbruchValues(&schleichender_drahtbruch_values[device].c2);
	arr_drahtbruch_chan1[device] = NO_ERROR;
	arr_drahtbruch_chan2[device] = NO_ERROR;
	prev_arr_drahtbruch_chan1[device] = NO_ERROR;
	prev_arr_drahtbruch_chan2[device] = NO_ERROR;
}


/** Das Spannungsbyte, das vom UGIS-Bus kommt, in einen mV-Wert umrechnen */
value_t getVoltageFromUGISData(uint8_t value) {
	// Keine Spannung
	if (value == 1)
		return 0;
	// 5V + value * 100mV
	else
		return 5000 + value * 100;
}

/** Ein mV-Wert in das Spannungsbyte, das ueber den UGIS-Bus gesendet wird, umrechnen */
void getUGISDataFromVoltage(value_t voltage, char *s_ugisdata) {
	// 10 000 -> 50 (5V + 50 * 100 mV)
	if (voltage <= 5000)
		s_ugisdata[0] = 1;					// Wird als string gesendet. Deshalb 0 nicht belegbar
	else if (((voltage - 5000) / 100 ) > 255)
		s_ugisdata[0] = UINT8_MAX;	// Ueberlauf verhindern
	else
		s_ugisdata[0] = (uint8_t)((voltage - 5000) / 100);	// 5V untere Grenze abziehen und dann entspricht jeder Wert von 2 - 255 100mV zusaetzlich
}

static void resetSlaveDrahtbruchMessung(void)
{
	last_voltage1 = VALUE_T_MIN;
	last_voltage2 = VALUE_T_MIN;
	which_next = NOTHING_NEXT;
	channel1_sample_sum = 0;
	channel2_sample_sum = 0;
	channel1_sample_count = 0;
	channel2_sample_count = 0;
	channel1_sample_sent = false;
	channel2_sample_sent = false;
	slave_voltage_measurement_initialized = false;
}

/** Setze Status der VdS-Spannungsueberwachung */
void setVdSSpannungsueberwachung(char status, bool is_haken_from_master) {
	if (cMyAdr == 2 && is_haken_from_master && status == '1') {
		if (!isDrahtbruchConfigured()) {
			// Bis der Master inaktiv meldet, bei jedem aktiven Heartbeat erneut abmelden.
			// Einen bereits wartenden Slave-Befehl dabei nicht ueberschreiben.
			if (ugisReturnCmd.cmd2Execute != T_CMDRETURN)
				sendDrahtbruchConfig();
			return;
		}
		// Master hat gestartet: den einmaligen Slave-Start vollstaendig entwerten.
		StoppTimer(m_Timer_slave_initiates_drahtbruchmessung);
		KillTimer(&m_Timer_slave_initiates_drahtbruchmessung);
		drahtbruch_request_due = false;
		if (ugisReturnCmd.cmd2Execute == T_CMDRETURN && ugisReturnCmd.cmdSub == T_SubCmdStartDrahtbruch)
			ugisReturnCmd.cmd2Execute = T_IDLE;
	}
	// Aktivieren darf nur der freigegebene Slave aufgrund des Masterstatus.
	if (status == '1' && (cMyAdr != 2 || !isDrahtbruchConfigured() || !is_haken_from_master))
		return;
	// Bei deaktivierter Konfiguration entstehen keine Messabbruchstoerungen.
	if (!isDrahtbruchConfigured())
		return;
	// keine Aenderung -> nix tun (wird mit jedem UGIS-Poll aufgerufen)
	if ((status == '1' && GetSetIsVdSSpannungsueberwachung(GET_STATUS, true)) || (status == '0' && !GetSetIsVdSSpannungsueberwachung(GET_STATUS, true)))
		return;

	if (is_haken_from_master)
		printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Information vom Master: Drahtbruchmessung %s\n", status == '1' ? "aktiv" : "nicht aktiv");

	// Nur Master kann die VdS-Spannungsueberwachung aktivieren
	if (is_haken_from_master && status == '1') {
		GetSetIsVdSSpannungsueberwachung(SET_STATUS, true);
		resetSlaveDrahtbruchMessung();
	} else if (status == '0') {
		GetSetIsVdSSpannungsueberwachung(SET_STATUS, false);
		resetSlaveDrahtbruchMessung();
		if (!SuchMsg(drahtbruch_ausgesetzt_meldung, AnfangStoerung) && cMyAdr == 1) {
			MsgAdd(drahtbruch_ausgesetzt_meldung, sSrcDevice);
			SysEvent2Flash("ERR123: Master setzt Ausschalten der Spannungen für Drahtbruchcheck aus");
		}
	}

	// VdS-Spannungsueberwachung stoppen! Keine Kanaele mehr ausschalten
	if (!GetSetIsVdSSpannungsueberwachung(GET_STATUS, true) && cMyAdr == 1) {
		StoppTimer(m_TimerDrahtbruchcheckKanalAus);
		StoppTimer(m_TimerDrahtbruchcheckKanalEin);
		FlagSwitchDrahtbruchcheck = 0;
		OnTimerDrahtbruchcheckKanalEin();		// Falls ein Kanal aus ist, wieder einschalten
	}
}

void addSchleichenderDrahtbruchValue(bool is_channel1, uint8_t source, uint8_t ugis_value)//in UGISbus.c Master&Slave
{
	measured_values_t *values;
	value_t voltage;
	if (cMyAdr != 1 || source != 2 || !isDrahtbruchConfigured()
			|| !GetSetIsVdSSpannungsueberwachung(GET_STATUS, false)
			|| m_TimerDrahtbruchcheckKanalAus == INIT_TIMER
			|| m_TimerDrahtbruchcheckKanalAus >= TIMER_MAX
			|| GetTimerState(m_TimerDrahtbruchcheckKanalAus) != TIMER_RUNNING || ugis_value == 0)
		return;
	values = is_channel1 ? &schleichender_drahtbruch_values[source].c1 : &schleichender_drahtbruch_values[source].c2;
	if (values->values == NULL || values->num_values == 0)
		return;
	voltage = getVoltageFromUGISData(ugis_value);
	printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Gerät %i hat %2.1fV für U%s gesendet.\n\n", source, voltage / 1000.0f, is_channel1 ? "1" : "2");
	if (is_channel1)
		addValue(&schleichender_drahtbruch_values[source].c1, entity_schleichender_drahtbruch1, voltage);
	else
		addValue(&schleichender_drahtbruch_values[source].c2, entity_schleichender_drahtbruch2, voltage);
}

/** Liegt ein schleichender Drahtbruch vor? */
t_voltage_state isSchleichenderDrahtbruch(bool is_channel1, value_t mean_slave_voltage, value_t *limit) {
	value_t mean_master_voltage;
	if (is_channel1) {
		mean_master_voltage = readMean(&voltage_measures1);
		// Wenn nur eine Spannung anliegt, dann ggf. die andere als Referenz nutzen
		if (mean_master_voltage <= NO_VOLTAGE_LIMIT)
			mean_master_voltage = readMean(&voltage_measures2);
	} else {
		mean_master_voltage = readMean(&voltage_measures2);
		// Wenn nur eine Spannung anliegt, dann ggf. die andere als Referenz nutzen
		if (mean_master_voltage <= NO_VOLTAGE_LIMIT)
			mean_master_voltage = readMean(&voltage_measures1);
	}

	if (mean_master_voltage == NOT_ENOUGH_VALUES)
		return NO_ERROR;

	value_t limit_calculation_buffer;

	// 24V-Betrieb
	if (mean_master_voltage > BORDER_12V_24V) {
		SollEingagsSpannung=24;//SH250722
		if ((limit_calculation_buffer = getStrictDrahtbruchStoerungVoltage(true, mean_master_voltage)) > mean_slave_voltage) {
			*limit = limit_calculation_buffer;
			return ERROR_STRICT;
		} else {
			limit_calculation_buffer = getWeakDrahtbruchStoerungVoltage(true, mean_master_voltage);
			*limit = limit_calculation_buffer;
			if (limit_calculation_buffer > mean_slave_voltage)
				return ERROR_WEAK;
			else
				return NO_ERROR;
		}
	// 12V-Betrieb
	} else {
		SollEingagsSpannung=12;//SH250722
		if ((limit_calculation_buffer = getStrictDrahtbruchStoerungVoltage(false, mean_master_voltage)) > mean_slave_voltage) {
			*limit = limit_calculation_buffer;
			return ERROR_STRICT;
		} else {
			limit_calculation_buffer = getWeakDrahtbruchStoerungVoltage(false, mean_master_voltage);
			*limit = limit_calculation_buffer;
			if (limit_calculation_buffer > mean_slave_voltage)
				return ERROR_WEAK;
			else
				return NO_ERROR;
		}
	}
}

/** Kann ein schleichender Drahtbruch wieder zurueckgesetzt werden? */
bool isSchleichenderDrahtbruchReset(uint8_t device, bool is_channel1)//nur Master
{
	value_t mean_slave_voltage;
	value_t mean_master_voltage;
	if (is_channel1) {
		mean_slave_voltage = readMean(&schleichender_drahtbruch_values[device].c1);
		mean_master_voltage = readMean(&voltage_measures1);
		// Wenn Master eine Spannung fehlt, dann ggf. die andere als Referenz nehmen
		if (mean_master_voltage <= NO_VOLTAGE_LIMIT)
			mean_master_voltage = readMean(&voltage_measures2);
	} else {
		mean_slave_voltage = readMean(&schleichender_drahtbruch_values[device].c2);
		mean_master_voltage = readMean(&voltage_measures2);
		// Wenn Master eine Spannung fehlt, dann ggf. die andere als Referenz nehmen
		if (mean_master_voltage <= NO_VOLTAGE_LIMIT)
			mean_master_voltage = readMean(&voltage_measures1);
	}

	if (mean_master_voltage == NOT_ENOUGH_VALUES) {
		printDbgLevel(DebugSensorInfo, "§ isSchleichenderDrahtbruchReset ", "return false, weil nicht genügend Werte vorhanden sind");
		return false;
	}

	value_t reset_voltage = getWeakDrahtbruchResetStoerungVoltage(mean_master_voltage > BORDER_12V_24V, mean_master_voltage);

	printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Gerät %i, U%s %2.1fV, Reset-Grenze %2.1fV. ", device, is_channel1 ? "1" : "2", mean_slave_voltage / 1000.0, reset_voltage / 1000.0);
	if (reset_voltage < mean_slave_voltage) {
		printDbgLevelFormat(DebugSensorInfo, "Reset schleichender Drahtbruch\n");
		return true;
	} else {
		printDbgLevelFormat(DebugSensorInfo, "Kein reset schleichender Drahtbruch\n");
		return false;
	}
}

void checkDrahtbruch()//nur im Master
{
	value_t buf;
	value_t limit;	// 12.7 z.B.
	value_t DiffDrahtbruchReset=0;//SH250722

	if (SollEingagsSpannung==12) DiffDrahtbruchReset=DIFF_FOR_12V_SCHLEICHENDER_DRAHTBRUCH_RESET;//SH250722 bei 12V 24V unterschiedliche Diff im Debug (war fix ...+1000)
	else  DiffDrahtbruchReset=DIFF_FOR_24V_SCHLEICHENDER_DRAHTBRUCH_RESET;

	for (int i = 2; i <= deviceAnz; i++) {
		//Kanal 1
		buf = readMean(&schleichender_drahtbruch_values[i].c1);
		if (buf != NOT_ENOUGH_VALUES && arr_drahtbruch_chan1[i] != ERROR_STRICT) {
			arr_drahtbruch_chan1[i] = isSchleichenderDrahtbruch(true, buf, &limit);
			printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Gerät %i, U1: Schnitt %2.1fV, Limit %2.1fV", i, buf / 1000.0, limit / 1000.0);

			if (arr_drahtbruch_chan1[i] == NO_ERROR)
				printDbgLevelFormat(DebugSensorInfo, ". Kein schl. Drahtbruch\n");
			else if (arr_drahtbruch_chan1[i] == ERROR_WEAK)
				printDbgLevelFormat(DebugSensorInfo, ", Reset-Grenze %2.1fV. Schwacher schl. Drahtbruch\n", (limit + DiffDrahtbruchReset) / 1000.0);
			else
				printDbgLevelFormat(DebugSensorInfo, ". Starker schl. Drahtbruch\n");
		}
		//Kanal 2
		buf = readMean(&schleichender_drahtbruch_values[i].c2);
		if (buf != NOT_ENOUGH_VALUES && arr_drahtbruch_chan2[i] != ERROR_STRICT) {
			arr_drahtbruch_chan2[i] = isSchleichenderDrahtbruch(false, buf, &limit);
			printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: Gerät %i, U2: Schnitt %2.1fV, Limit %2.1fV", i, buf / 1000.0, limit / 1000.0);

			if (arr_drahtbruch_chan2[i] == NO_ERROR)
				printDbgLevelFormat(DebugSensorInfo, ". Kein schl. Drahtbruch\n");
			else if (arr_drahtbruch_chan2[i] == ERROR_WEAK)
				printDbgLevelFormat(DebugSensorInfo, ", Reset-Grenze %2.1fV. Schwacher schl. Drahtbruch\n", (limit + DiffDrahtbruchReset) / 1000.0);
			else
				printDbgLevelFormat(DebugSensorInfo, ". Starker schl. Drahtbruch\n");
		}
	}

	// Aenderungen Kanal 1
	if (memcmp(arr_drahtbruch_chan1, prev_arr_drahtbruch_chan1, sizeof(arr_drahtbruch_chan1))) {
		for (int i = 2; i <= deviceAnz; i++) {
		/*
			printDbgLevelFormat(DebugSensorInfo
					, "arr_drahtbruch_chan1[%i]: %s, prev_arr_drahtbruch_chan1[%i]: %s\n"
					, i
					, arr_drahtbruch_chan1[i] == NO_ERROR ? "NO_ERROR" : (arr_drahtbruch_chan1[i] == ERROR_WEAK ? "ERROR_WEAK" : "ERROR_STRICT")
					, i
					, prev_arr_drahtbruch_chan1[i] == NO_ERROR ? "NO_ERROR" : (prev_arr_drahtbruch_chan1[i] == ERROR_WEAK ? "ERROR_WEAK" : "ERROR_STRICT")
			);
		*/
			if (arr_drahtbruch_chan1[i] == ERROR_STRICT && prev_arr_drahtbruch_chan1[i] != ERROR_STRICT) {
				printDbgLevelFormat(DebugSensorInfo, "§ ERR016 Drahtbruchcheck: Zu niedrige U1 (%2.1fV) von Gerät %i. Keine Drahtbruchmessung mehr.\n", readMean(&schleichender_drahtbruch_values[i].c1) / 1000.0, i);
				setVdSSpannungsueberwachung('0', false);
				vsdm_schleichender_drahtbruch1.meldung.cModus = SET_FATSTOERUNG;
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, true));
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szText2, get_s_schleichender_drahtbruch(i, 1));
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szText3, get_s_reset_modul_notwendig_21((uint8_t)i));
				if (vsdm_schleichender_drahtbruch1.states[i].voltage != VALUE_T_MIN)
					MsgUpDate(vsdm_schleichender_drahtbruch1.meldung, sSrcDevice);
				else
					MsgAdd(vsdm_schleichender_drahtbruch1.meldung, sSrcDevice);

				SysEvent2FlashFormat("ERR016 %i %2.1f", i, readMean(&schleichender_drahtbruch_values[i].c1) / 1000.0);

				vsdm_schleichender_drahtbruch1.states[i].is_strict = true;
				vsdm_schleichender_drahtbruch1.states[i].voltage = readMean(&schleichender_drahtbruch_values[i].c1);
				memcpy(prev_arr_drahtbruch_chan1, arr_drahtbruch_chan1, sizeof(arr_drahtbruch_chan1));
				// Meldung erstellen, Messungen stoppen
			} else if (arr_drahtbruch_chan1[i] == ERROR_WEAK && prev_arr_drahtbruch_chan1[i] == NO_ERROR) {
				printDbgLevelFormat(DebugSensorInfo, "§ ERR018 Drahtbruchcheck: Schleichender Drahtbruch! Zu niedrige U1 (%2.1fV) von Gerät %i\n", readMean(&schleichender_drahtbruch_values[i].c1) / 1000.0, i);
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, true));
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szText2, get_s_schleichender_drahtbruch(i, 1));
				buf = readMean(&voltage_measures1);
				if (buf <= NO_VOLTAGE_LIMIT)
					buf = readMean(&voltage_measures2);
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szText3, get_s_schleichender_drahtbruch_werte(buf, readMean(&schleichender_drahtbruch_values[i].c1)));
				vsdm_schleichender_drahtbruch1.meldung.cModus = SET_FATSTOERUNG;
				vsdm_schleichender_drahtbruch1.states[i].is_strict = false;
				vsdm_schleichender_drahtbruch1.states[i].voltage = readMean(&schleichender_drahtbruch_values[i].c1);
				MsgAdd(vsdm_schleichender_drahtbruch1.meldung, sSrcDevice);

				SysEvent2FlashFormat("ERR018 %i, %2.1f", i, readMean(&schleichender_drahtbruch_values[i].c1) / 1000.0);

				memcpy(prev_arr_drahtbruch_chan1, arr_drahtbruch_chan1, sizeof(arr_drahtbruch_chan1));
				// Meldung erstellen, Messungen weiter
			} else if (arr_drahtbruch_chan1[i] == NO_ERROR
					&& isSchleichenderDrahtbruchReset(i, true)
					&& vsdm_schleichender_drahtbruch1.states[i].voltage != VALUE_T_MIN) {
				strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, true));
				vsdm_schleichender_drahtbruch1.meldung.cModus = RESET_FATSTOERUNG;
				MsgDelete(vsdm_schleichender_drahtbruch1.meldung, sSrcDevice);
				msg_deleted = true;
				vsdm_schleichender_drahtbruch1.states[i].voltage = VALUE_T_MIN;
				printDbgLevelFormat(DebugSensorInfo, "§ INF010 Drahtbruchcheck: Schleichender Drahtbruch zurückgesetzt. U1 (%2.1fV) von Gerät %i wieder okay.\n", readMean(&schleichender_drahtbruch_values[i].c1) / 1000.0, i);

				SysEvent2FlashFormat("INF010 Kein Drahtbr. K1M%i", i);

				memcpy(prev_arr_drahtbruch_chan1, arr_drahtbruch_chan1, sizeof(arr_drahtbruch_chan1));
				// Meldung wieder weg
			}
		}
	}

	// Aenderungen Kanal 2
	if (memcmp(arr_drahtbruch_chan2, prev_arr_drahtbruch_chan2, sizeof(arr_drahtbruch_chan2))) {
		for (int i = 2; i <= deviceAnz; i++) {
		/*
			printDbgLevelFormat(DebugSensorInfo
					, "arr_drahtbruch_chan2[%i]: %s, prev_arr_drahtbruch_chan2[%i]: %s\n"
					, i
					, arr_drahtbruch_chan2[i] == NO_ERROR ? "NO_ERROR" : (arr_drahtbruch_chan2[i] == ERROR_WEAK ? "ERROR_WEAK" : "ERROR_STRICT")
					, i
					, prev_arr_drahtbruch_chan2[i] == NO_ERROR ? "NO_ERROR" : (prev_arr_drahtbruch_chan2[i] == ERROR_WEAK ? "ERROR_WEAK" : "ERROR_STRICT")
			);
		*/
			if (arr_drahtbruch_chan2[i] == ERROR_STRICT && prev_arr_drahtbruch_chan2[i] != ERROR_STRICT) {
				printDbgLevelFormat(DebugSensorInfo, "§ ERR017 Drahtbruchcheck: Zu niedrige U2 (%2.1fV) von Gerät %i. Keine Drahtbruchmessung mehr.\n", readMean(&schleichender_drahtbruch_values[i].c2) / 1000.0, i);
				setVdSSpannungsueberwachung('0', false);
				vsdm_schleichender_drahtbruch2.meldung.cModus = SET_FATSTOERUNG;
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, false));
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szText2, get_s_schleichender_drahtbruch(i, 2));
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szText3, get_s_reset_modul_notwendig_21((uint8_t)i));
				if (vsdm_schleichender_drahtbruch2.states[i].voltage != VALUE_T_MIN)
					MsgUpDate(vsdm_schleichender_drahtbruch2.meldung, sSrcDevice);
				else
					MsgAdd(vsdm_schleichender_drahtbruch2.meldung, sSrcDevice);

				SysEvent2FlashFormat("ERR017 %i %2.1f", i, readMean(&schleichender_drahtbruch_values[i].c2) / 1000.0);

				// Meldung erstellen, Messungen stoppen
				vsdm_schleichender_drahtbruch2.states[i].is_strict = true;
				vsdm_schleichender_drahtbruch2.states[i].voltage = readMean(&schleichender_drahtbruch_values[i].c2);
				memcpy(prev_arr_drahtbruch_chan2, arr_drahtbruch_chan2, sizeof(arr_drahtbruch_chan2));
			} else if (arr_drahtbruch_chan2[i] == ERROR_WEAK && prev_arr_drahtbruch_chan2[i] == NO_ERROR) {
				printDbgLevelFormat(DebugSensorInfo, "§ ERR019 Drahtbruchcheck: Schleichender Drahtbruch! Zu niedrige U2 (%2.1fV) von Gerät %i\n", readMean(&schleichender_drahtbruch_values[i].c2) / 1000.0, i);
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, false));
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szText2, get_s_schleichender_drahtbruch(i, 2));
				buf = readMean(&voltage_measures2);
				if (buf <= NO_VOLTAGE_LIMIT)
					buf = readMean(&voltage_measures1);
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szText3, get_s_schleichender_drahtbruch_werte(buf, readMean(&schleichender_drahtbruch_values[i].c2)));
				vsdm_schleichender_drahtbruch2.meldung.cModus = SET_FATSTOERUNG;
				vsdm_schleichender_drahtbruch2.states[i].is_strict = false;
				vsdm_schleichender_drahtbruch2.states[i].voltage = readMean(&schleichender_drahtbruch_values[i].c2);
				MsgAdd(vsdm_schleichender_drahtbruch2.meldung, sSrcDevice);

				SysEvent2FlashFormat("ERR019 %i, %2.1f", i, readMean(&schleichender_drahtbruch_values[i].c2) / 1000.0);

				memcpy(prev_arr_drahtbruch_chan2, arr_drahtbruch_chan2, sizeof(arr_drahtbruch_chan2));
				// Meldung erstellen, Messungen weiter
			} else if (arr_drahtbruch_chan2[i] == NO_ERROR
					&& isSchleichenderDrahtbruchReset(i, false)
					&& vsdm_schleichender_drahtbruch2.states[i].voltage != VALUE_T_MIN) {
				strcpy(vsdm_schleichender_drahtbruch2.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(i, false));
				vsdm_schleichender_drahtbruch2.meldung.cModus = RESET_FATSTOERUNG;
				MsgDelete(vsdm_schleichender_drahtbruch2.meldung, sSrcDevice);
				msg_deleted = true;
				vsdm_schleichender_drahtbruch2.states[i].voltage = VALUE_T_MIN;
				printDbgLevelFormat(DebugSensorInfo, "§ INF011 Drahtbruchcheck: Schleichender Drahtbruch zurückgesetzt. U2 (%2.1fV) von Gerät %i wieder okay.\n", readMean(&schleichender_drahtbruch_values[i].c2) / 1000.0, i);

				SysEvent2FlashFormat("INF011 Kein Drahtbr. K2M%i", i);

				// Meldung wieder weg
				memcpy(prev_arr_drahtbruch_chan2, arr_drahtbruch_chan2, sizeof(arr_drahtbruch_chan2));
			}
		}
	}
}

void checkInputVoltages() {
	t_voltage_state voltage_state;
	value_t voltage1, voltage2;
	value_t max_voltage1, max_voltage2;
	value_t min_voltage1, min_voltage2;
	value_t mean_voltage1, mean_voltage2;
	adc_err_t voltage_pair_error;

	static bool lastcheckSlaveVoltageWithVdSSpannungsmessungReturnValue = false;

	if (drahtbruch_request_due) {
		drahtbruch_request_due = false;
		if (isDrahtbruchConfigured()) {
			if (cMyAdr == 1)
				requestDrahtbruchcheck(2);
			else {
				initUgisCmdSingleAdr(&ugisReturnCmd, 1);
				ugisReturnCmd.cmd2Execute = T_CMDRETURN;
				ugisReturnCmd.cmdSub = T_SubCmdStartDrahtbruch;
			}
		}
	}

	//SH250801 Shalten nicht mehr direkt in Timer
	if(FlagSwitchDrahtbruchcheck & DRAHTBRUCH_SWITCH_CHANNEL_OFF)
		ShallDrahtbruchcheckKanalAus();
	if(FlagSwitchDrahtbruchcheck & DRAHTBRUCH_SWITCH_CHANNEL_ON)
		ShallDrahtbruchcheckKanalEin();
	FlagSwitchDrahtbruchcheck=0;

	if (msg_deleted) {
		msg_deleted = false;
		if (vm_eingangsspannung1.voltage == VALUE_T_MIN && vm_eingangsspannung2.voltage == VALUE_T_MIN) {
			bool is_meldung = false;
			for (int i = 0; i < sizeof(arr_drahtbruch_chan1) / sizeof(arr_drahtbruch_chan1[0]); i++) {
				if (arr_drahtbruch_chan1[i] != NO_ERROR || arr_drahtbruch_chan2[i] != NO_ERROR) {
					is_meldung = true;
					break;
				}
			}
			if (!is_meldung) {
				SetLed(LED_BETRIEB_GN, tLED_ON);
				printDbgLevel(DebugSensorInfo, "Spannungsmessung ", "LED_BETRIEB_GN wieder an, da keine Störung mehr");
			}
		}
	}

	// Master
	if (cMyAdr == 1) {
		if (voltage_measure_ms_tick >= VOLTAGE_MEASURE_INTERVAL) {
			voltage_pair_error = readVoltagePair(&voltage1, &voltage2);
			if (voltage_pair_error != ADC_SUCCESS) {
				/* Ein laufender ADC-Scan ist nur ein kurzzeitiger Zustand. */
				if (voltage_pair_error != ADC_ERR_SCAN_NOT_DONE)
					NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
				return;
			}
			input_voltage1_err.value_err = addValue(&voltage_measures1, entity_input_voltage1, voltage1);
			input_voltage2_err.value_err = addValue(&voltage_measures2, entity_input_voltage2, voltage2);
			mean_voltage1 = readMean(&voltage_measures1);
			mean_voltage2 = readMean(&voltage_measures2);
			printDbgLevelFormat(DebugSensorInfo, "§ Master: U1: %2.1fV, Schnitt %2.1fV. U2: %2.1fV, Schnitt %2.1fV\n", voltage1 / 1000.0, mean_voltage1 / 1000.0, voltage2 / 1000.0, mean_voltage2 / 1000.0);

			SollEingagsSpannung=12;//SH250722 eine >17V? (bei Master nur eine angeschlossen -> andere==0
			if ((mean_voltage1 != NOT_ENOUGH_VALUES && mean_voltage1 > BORDER_12V_24V)
					|| (mean_voltage2 != NOT_ENOUGH_VALUES && mean_voltage2 > BORDER_12V_24V))
				SollEingagsSpannung=24;//SH250722

			// ToDo: Spannung pruefen
			if (GetSetIsVdSSpannungsueberwachung(GET_STATUS, true))
				checkDrahtbruch();

			if (mean_voltage1 != NOT_ENOUGH_VALUES && mean_voltage1 > NO_VOLTAGE_LIMIT) {
				voltage_state = interpretVoltage(mean_voltage1, mean_voltage1 > BORDER_12V_24V, true);

				if (voltage_state == ERROR_WEAK && !vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage == VALUE_T_MIN) {
					strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, mean_voltage1 > BORDER_12V_24V, true, mean_voltage1));
					strcpy(vm_eingangsspannung1.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 1, mean_voltage1 / 1000.0));
					vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
					vm_eingangsspannung1.voltage = mean_voltage1;
					vm_eingangsspannung1.is_strict = false;
					SetLed(LED_BETRIEB_GN, tBLINK);
					MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);

					SysEvent2FlashFormat("ERR012 %2.1f", mean_voltage1 / 1000.0);

					printDbgLevelFormat(DebugSensorInfo, "ERR012 Master: Störung Spannung: %s\n", get_s_spannung_nicht_okay(1, mean_voltage1 > BORDER_12V_24V, true, mean_voltage1));
				} else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung1.is_strict) {
					strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, mean_voltage1 > BORDER_12V_24V, true, mean_voltage1));
					strcpy(vm_eingangsspannung1.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
					vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
					vm_eingangsspannung1.is_strict = true;
					if (vm_eingangsspannung1.voltage != VALUE_T_MIN)
						MsgUpDate(vm_eingangsspannung1.meldung, sSrcDevice);
					else
						MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);

					SysEvent2FlashFormat("ERR014 %2.1f", mean_voltage1 / 1000.0);

					SetLed(LED_BETRIEB_GN, tBLINK);
					vm_eingangsspannung1.voltage = mean_voltage1;
					printDbgLevelFormat(DebugSensorInfo, "ERR014 Master: STRIKTE Störung Spannung zu gering auf Kanal 1 (%2.1f[V]).\n", mean_voltage1 / 1000.0);
				} else if (!vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage != VALUE_T_MIN && isResetVoltage(mean_voltage1, mean_voltage1 > BORDER_12V_24V, true)) {
					vm_eingangsspannung1.meldung.cModus = RESET_FATSTOERUNG;
					vm_eingangsspannung1.voltage = VALUE_T_MIN;
					MsgDelete(vm_eingangsspannung1.meldung, sSrcDevice);
					msg_deleted = true;

					SysEvent2Flash("INF008 Spannung Kanal 1 OK");

					printDbgLevelFormat(DebugSensorInfo, "INF008 Master: Störung Spannung wieder zurückgesetzt auf Kanal 1 (%2.1f[V]).\n", mean_voltage1 / 1000.0);
				}
			}

			if (mean_voltage2 != NOT_ENOUGH_VALUES && mean_voltage2 > NO_VOLTAGE_LIMIT) {
				voltage_state = interpretVoltage(mean_voltage2, mean_voltage2 > BORDER_12V_24V, true);

				if (voltage_state == ERROR_WEAK && !vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage == VALUE_T_MIN) {
					strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, mean_voltage2 > BORDER_12V_24V, true, mean_voltage2));
					strcpy(vm_eingangsspannung2.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 2, mean_voltage2 / 1000.0));
					vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
					vm_eingangsspannung2.voltage = mean_voltage2;
					vm_eingangsspannung2.is_strict = false;
					SetLed(LED_BETRIEB_GN, tBLINK);
					MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);

					SysEvent2FlashFormat("ERR013 %2.1f", mean_voltage2 / 1000.0);

					printDbgLevelFormat(DebugSensorInfo, "ERR013 Master: Störung Spannung: %s\n", get_s_spannung_nicht_okay(2, mean_voltage2 > BORDER_12V_24V, true, mean_voltage2));
				} else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung2.is_strict) {
					strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, mean_voltage2 > BORDER_12V_24V, true, mean_voltage2));
					strcpy(vm_eingangsspannung2.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
					vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
					vm_eingangsspannung2.is_strict = true;
					if (vm_eingangsspannung2.voltage != VALUE_T_MIN)
						MsgUpDate(vm_eingangsspannung2.meldung, sSrcDevice);
					else
						MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);

					SysEvent2FlashFormat("ERR015 %2.1f", mean_voltage2 / 1000.0);

					SetLed(LED_BETRIEB_GN, tBLINK);
					vm_eingangsspannung2.voltage = mean_voltage2;
					printDbgLevelFormat(DebugSensorInfo, "ERR015 Master: STRIKTE Störung Spannung zu gering auf Kanal 2 (%2.1f[V]).\n", mean_voltage2 / 1000.0);
				} else if (!vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage != VALUE_T_MIN && isResetVoltage(mean_voltage2, mean_voltage2 > BORDER_12V_24V, true)) {
					vm_eingangsspannung2.meldung.cModus = RESET_FATSTOERUNG;
					vm_eingangsspannung2.voltage = VALUE_T_MIN;
					MsgDelete(vm_eingangsspannung2.meldung, sSrcDevice);
					msg_deleted = true;

					SysEvent2Flash("INF009 Spannung Kanal 2 OK");

					printDbgLevelFormat(DebugSensorInfo, "INF009 Master: Störung Spannung zu gering wieder zurückgesetzt auf Kanal 2 (%2.1f[V]).\n", mean_voltage2 / 1000.0);
				}
			}
			NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
		}
	// Slave
	} else {
		// TODO: In manchen Faellen auch Stoerung, wenn nur eine Spannung da ist
		if (!GetSetIsVdSSpannungsueberwachung(GET_STATUS, true)) {
			if (voltage_measure_ms_tick >= VOLTAGE_MEASURE_INTERVAL) {
				voltage_pair_error = readVoltagePair(&voltage1, &voltage2);
				if (voltage_pair_error != ADC_SUCCESS) {
					/* Ein laufender ADC-Scan ist nur ein kurzzeitiger Zustand. */
					if (voltage_pair_error != ADC_ERR_SCAN_NOT_DONE)
						NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
					return;
				}
				input_voltage1_err.value_err = addValue(&voltage_measures1, entity_input_voltage1, voltage1);
				input_voltage2_err.value_err = addValue(&voltage_measures2, entity_input_voltage2, voltage2);

				max_voltage1 = readMax(&voltage_measures1);
				max_voltage2 = readMax(&voltage_measures2);
				min_voltage1 = readMin(&voltage_measures1);
				min_voltage2 = readMin(&voltage_measures2);
				mean_voltage1 = readMean(&voltage_measures1);
				mean_voltage2 = readMean(&voltage_measures2);
				printDbgLevelFormat(DebugSensorInfo
						, "Aktuell/Schnitt/Min/Max. U1: %2.1fV/%2.1fV/%2.1fV/%2.1fV. U2: %2.1fV/%2.1fV/%2.1fV/%2.1fV\n"
						, voltage1 / 1000.0, mean_voltage1 / 1000.0, min_voltage1 / 1000.0, max_voltage1 / 1000.0
						, voltage2 / 1000.0, mean_voltage2 / 1000.0, min_voltage2 / 1000.0, max_voltage2 / 1000.0
				);

				if (mean_voltage1 != NOT_ENOUGH_VALUES && mean_voltage1 > NO_VOLTAGE_LIMIT) {
					voltage_state = interpretVoltage(mean_voltage1, mean_voltage1 > BORDER_12V_24V, false);

					if (voltage_state == ERROR_WEAK && !vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage == VALUE_T_MIN) {
						strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, mean_voltage1 > BORDER_12V_24V, false, mean_voltage1));
						strcpy(vm_eingangsspannung1.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 1, mean_voltage1 / 1000.0));
						vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
						vm_eingangsspannung1.voltage = mean_voltage1;
						vm_eingangsspannung1.is_strict = false;
						MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);

						SysEvent2FlashFormat("ERR020 U1 nicht OK. %2.1fV", mean_voltage1 / 1000.0);

						SetLed(LED_BETRIEB_GN, tBLINK);
						printDbgLevelFormat(DebugSensorInfo, "ERR020 Störung. U1 zu gering (%2.1f[V]).\n", mean_voltage1 / 1000.0);
					} else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung1.is_strict && min_voltage1 > NO_VOLTAGE_LIMIT) {
						strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, mean_voltage1 > BORDER_12V_24V, false, mean_voltage1));
						strcpy(vm_eingangsspannung1.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
						vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
						vm_eingangsspannung1.is_strict = true;
						if (vm_eingangsspannung1.voltage != VALUE_T_MIN)
							MsgUpDate(vm_eingangsspannung1.meldung, sSrcDevice);
						else
							MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);
						vm_eingangsspannung1.voltage = mean_voltage1;

						SysEvent2FlashFormat("ERR022 %2.1f", mean_voltage1 / 1000.0);

						SetLed(LED_BETRIEB_GN, tBLINK);
						printDbgLevelFormat(DebugSensorInfo, "ERR022 Strikte Störung. U1 zu gering (%2.1f[V]).\n", mean_voltage1 / 1000.0);
					} else if (!vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage != VALUE_T_MIN && isResetVoltage(mean_voltage1, mean_voltage1 > BORDER_12V_24V, false)) {
						vm_eingangsspannung1.meldung.cModus = RESET_FATSTOERUNG;
						vm_eingangsspannung1.voltage = VALUE_T_MIN;
						MsgDelete(vm_eingangsspannung1.meldung, sSrcDevice);
						msg_deleted = true;

						SysEvent2Flash("INF014 U1 wieder OK");

						printDbgLevelFormat(DebugSensorInfo, "INF014 Störung U1 zu gering. Zurückgesetzt (%2.1f[V]).\n", mean_voltage1 / 1000.0);
					}
				} else if (mean_voltage1 != NOT_ENOUGH_VALUES && !is_device(devSIT_FT) && !is_device(devWA_FT)
						&& max_voltage1 <= NO_VOLTAGE_LIMIT && vm_eingangsspannung1.voltage != 0) {
					printDbgLevelFormat(DebugSensorInfo, "ERR025 Störung. Keine U1\n");
					strcpy(vm_eingangsspannung1.meldung.szText2, get_s_keine_spannung(1));
					strcpy(vm_eingangsspannung1.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 1, mean_voltage1 / 1000.0));
					vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
					if (vm_eingangsspannung1.voltage != VALUE_T_MIN) {
						MsgUpDate(vm_eingangsspannung1.meldung, sSrcDevice);
					} else {
						MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);
					}

					SysEvent2Flash("ERR025 U1 nicht vorhanden");

					SetLed(LED_BETRIEB_GN, tBLINK);
					vm_eingangsspannung1.is_strict = false;
					vm_eingangsspannung1.voltage = 0;
				} else if (mean_voltage1 != NOT_ENOUGH_VALUES && vm_eingangsspannung1.voltage == 0 && min_voltage1 > NO_VOLTAGE_LIMIT) {
					printDbgLevelFormat(DebugSensorInfo, "INF012 Störung U1 nicht vorhanden. Zurückgesetzt (%2.1fV[V]).\n", mean_voltage1 / 1000.0);
					vm_eingangsspannung1.meldung.cModus = RESET_FATSTOERUNG;
					vm_eingangsspannung1.is_strict = false;
					vm_eingangsspannung1.voltage = VALUE_T_MIN;
					MsgDelete(vm_eingangsspannung1.meldung, sSrcDevice);

					SysEvent2Flash("INF012 U1 wieder vorhanden");

					msg_deleted = true;
				}

				if (mean_voltage2 != NOT_ENOUGH_VALUES && mean_voltage2 > NO_VOLTAGE_LIMIT) {
					voltage_state = interpretVoltage(mean_voltage2, mean_voltage2 > BORDER_12V_24V, false);

					if (voltage_state == ERROR_WEAK && !vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage == VALUE_T_MIN) {
						strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, mean_voltage2 > BORDER_12V_24V, false, mean_voltage2));
						strcpy(vm_eingangsspannung2.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 2, mean_voltage2 / 1000.0));
						vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
						vm_eingangsspannung2.voltage = mean_voltage2;
						vm_eingangsspannung2.is_strict = false;
						MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);

						SysEvent2FlashFormat("ERR021 U2 nicht OK. %2.1fV", mean_voltage2 / 1000.0);

						SetLed(LED_BETRIEB_GN, tBLINK);
						printDbgLevelFormat(DebugSensorInfo, "ERR021 Störung. U2 zu gering (%2.1f[V]).\n", mean_voltage2 / 1000.0);
					} else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung2.is_strict && min_voltage2 > NO_VOLTAGE_LIMIT) {
						strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, mean_voltage2 > BORDER_12V_24V, false, mean_voltage2));
						strcpy(vm_eingangsspannung2.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
						vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
						vm_eingangsspannung2.is_strict = true;
						if (vm_eingangsspannung2.voltage != VALUE_T_MIN)
							MsgUpDate(vm_eingangsspannung2.meldung, sSrcDevice);
						else
							MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);
						vm_eingangsspannung2.voltage = mean_voltage2;

						SysEvent2FlashFormat("ERR023 %2.1f", mean_voltage2 / 1000.0);

						SetLed(LED_BETRIEB_GN, tBLINK);
						printDbgLevelFormat(DebugSensorInfo, "ERR023 Strikte Störung. U2 zu gering (%2.1f[V]).\n", mean_voltage2 / 1000.0);
					} else if (!vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage != VALUE_T_MIN && isResetVoltage(mean_voltage2, mean_voltage2 > BORDER_12V_24V, false)) {
						vm_eingangsspannung2.meldung.cModus = RESET_FATSTOERUNG;
						vm_eingangsspannung2.voltage = VALUE_T_MIN;
						MsgDelete(vm_eingangsspannung2.meldung, sSrcDevice);
						msg_deleted = true;

						SysEvent2Flash("INF015 U2 wieder OK");

						printDbgLevelFormat(DebugSensorInfo, "INF015 Störung U2 zu gering. Zurückgesetzt (%2.1f[V]).\n", mean_voltage2 / 1000.0);
					}
				} else if (mean_voltage2 != NOT_ENOUGH_VALUES && !is_device(devSIT_FT) && !is_device(devWA_FT)
						&& max_voltage2 <= NO_VOLTAGE_LIMIT && vm_eingangsspannung2.voltage != 0) {
					printDbgLevelFormat(DebugSensorInfo, "ERR026 Störung. Keine U2\n");
					strcpy(vm_eingangsspannung2.meldung.szText2, get_s_keine_spannung(2));
					strcpy(vm_eingangsspannung2.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 2, mean_voltage2 / 1000.0));
					vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
					if (vm_eingangsspannung2.voltage != VALUE_T_MIN) {
						MsgUpDate(vm_eingangsspannung2.meldung, sSrcDevice);
					} else {
						MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);
					}

					SysEvent2Flash("ERR026 U2 nicht vorhanden");

					SetLed(LED_BETRIEB_GN, tBLINK);
					vm_eingangsspannung2.is_strict = false;
					vm_eingangsspannung2.voltage = 0;
				} else if (mean_voltage2 != NOT_ENOUGH_VALUES && vm_eingangsspannung2.voltage == 0 && min_voltage2 > NO_VOLTAGE_LIMIT) {
					vm_eingangsspannung2.meldung.cModus = RESET_FATSTOERUNG;
					vm_eingangsspannung2.is_strict = false;
					vm_eingangsspannung2.voltage = VALUE_T_MIN;
					MsgDelete(vm_eingangsspannung2.meldung, sSrcDevice);

					SysEvent2Flash("INF013 U2 wieder vorhanden");

					msg_deleted = true;
					printDbgLevelFormat(DebugSensorInfo, "INF013 Störung U2 nicht vorhanden. Zurückgesetzt (%2.1fV[V]).\n", mean_voltage2 / 1000.0);
				}
				NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
			}
		} else {
			if (lastcheckSlaveVoltageWithVdSSpannungsmessungReturnValue && voltage_measure_ms_tick > /*20*/100) {
				lastcheckSlaveVoltageWithVdSSpannungsmessungReturnValue = checkSlaveVoltageWithVdSSpannungsmessung();
				if (!slave_voltage_scan_retry_required)
					NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
			} else if (!lastcheckSlaveVoltageWithVdSSpannungsmessungReturnValue && voltage_measure_ms_tick > 50) {
				lastcheckSlaveVoltageWithVdSSpannungsmessungReturnValue = checkSlaveVoltageWithVdSSpannungsmessung();
				if (!slave_voltage_scan_retry_required)
					NO_INTERRUPTS { voltage_measure_ms_tick = 0; }
			}
		}
	}
}

bool checkSlaveVoltageWithVdSSpannungsmessung() {
	value_t voltage1;
	value_t voltage2;
	value_t measured_voltage;
	adc_err_t voltage_pair_error;
	value_t meanVoltage;
	t_voltage_state voltage_state;
	bool channel1_turned_off;
	bool channel1_turned_on;
	bool channel2_turned_off;
	bool channel2_turned_on;

	slave_voltage_scan_retry_required = false;
	voltage_pair_error = readVoltagePair(&voltage1, &voltage2);
	if (voltage_pair_error != ADC_SUCCESS) {
		slave_voltage_scan_retry_required = (voltage_pair_error == ADC_ERR_SCAN_NOT_DONE);
		return false;
	}

	//printDbgLevelFormat(DebugSensorInfo, "v1: %i\nv2: %i\nlv1: %i\nlv2: %i\n", voltage1, voltage2, last_voltage1, last_voltage2);

	if (!slave_voltage_measurement_initialized) {
		last_voltage1 = voltage1;
		last_voltage2 = voltage2;
		slave_voltage_measurement_initialized = true;
	}

	channel1_turned_off = last_voltage1 > NO_VOLTAGE_LIMIT && voltage1 <= NO_VOLTAGE_LIMIT;
	channel1_turned_on = last_voltage1 <= NO_VOLTAGE_LIMIT && voltage1 > NO_VOLTAGE_LIMIT;
	channel2_turned_off = last_voltage2 > NO_VOLTAGE_LIMIT && voltage2 <= NO_VOLTAGE_LIMIT;
	channel2_turned_on = last_voltage2 <= NO_VOLTAGE_LIMIT && voltage2 > NO_VOLTAGE_LIMIT;

	// Wenn beide Kanaele gleichzeitig ausfallen, ist keine Kanalzuordnung moeglich.
	if (channel1_turned_off && channel2_turned_off) {
		resetSlaveDrahtbruchMessung();
		last_voltage1 = voltage1;
		last_voltage2 = voltage2;
		slave_voltage_measurement_initialized = true;
		return true;
	}

	if (which_next == CHAN1_NEXT)
	{
		if (voltage2 >= NO_VOLTAGE_LIMIT)
		{
			resetSlaveDrahtbruchMessung();
			last_voltage1 = voltage1;
			last_voltage2 = voltage2;
			slave_voltage_measurement_initialized = true;
			return false;
		}

		if (!channel1_sample_sent)
		{
			channel1_sample_sum += voltage1;
			channel1_sample_count++;
			if (channel1_sample_count >= DRAHTBRUCH_SLAVE_SAMPLES)
			{
				measured_voltage = (value_t)(channel1_sample_sum / channel1_sample_count);
				char ugisdata[2] = { 0 };
				getUGISDataFromVoltage(measured_voltage, ugisdata);
				printDbgLevelFormat(DebugSensorInfo, "Drahtbruchcheck: Sende U1 Mittelwert (%2.1fV) an Master\n", measured_voltage / 1000.0);
				addUgisReturnCmd(T_SubCmdMesswertSchleichenderDrahtbruchKanal1, ugisdata);
				channel1_sample_sent = true;
			}
		}
	}
	else if (which_next == CHAN2_NEXT)
	{
		if (voltage1 >= NO_VOLTAGE_LIMIT)
		{
			resetSlaveDrahtbruchMessung();
			last_voltage1 = voltage1;
			last_voltage2 = voltage2;
			slave_voltage_measurement_initialized = true;
			return false;
		}

		if (!channel2_sample_sent)
		{
			channel2_sample_sum += voltage2;
			channel2_sample_count++;
			if (channel2_sample_count >= DRAHTBRUCH_SLAVE_SAMPLES)
			{
				measured_voltage = (value_t)(channel2_sample_sum / channel2_sample_count);
				char ugisdata[2] = { 0 };
				getUGISDataFromVoltage(measured_voltage, ugisdata);
				printDbgLevelFormat(DebugSensorInfo, "Drahtbruchcheck: Sende U2 Mittelwert (%2.1fV) an Master\n", measured_voltage / 1000.0);
				addUgisReturnCmd(T_SubCmdMesswertSchleichenderDrahtbruchKanal2, ugisdata);
				channel2_sample_sent = true;
			}
		}
	}
	else if (which_next == CHAN12_NEXT_AFTER_CHAN1_OFF || which_next == CHAN12_NEXT_AFTER_CHAN2_OFF)
	{
		if (voltage1 <= NO_VOLTAGE_LIMIT || voltage2 <= NO_VOLTAGE_LIMIT)
		{
			printDbgLevel(DebugSensorInfo, "§ Soll beide Spannungen messen ", "aber nur eine da");//kommt am Slave
			resetSlaveDrahtbruchMessung();
			last_voltage1 = voltage1;
			last_voltage2 = voltage2;
			slave_voltage_measurement_initialized = true;
			return false;
		}
		// Kanal 1
		addValue(&voltage_measures1, entity_input_voltage1, voltage1);
		meanVoltage = readMean(&voltage_measures1);
		printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: U1%s. Gemessen %2.1fV, Schnitt %2.1fV\n", which_next == CHAN12_NEXT_AFTER_CHAN1_OFF ? " wieder da" : "          ", voltage1 / 1000.0, meanVoltage / 1000.0);
		voltage_state = interpretVoltage(meanVoltage, false, false);

		if (voltage_state == ERROR_WEAK && !vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage == VALUE_T_MIN) {
			strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, meanVoltage > BORDER_12V_24V, false, meanVoltage));
			strcpy(vm_eingangsspannung1.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 1, meanVoltage / 1000.0));
			vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
			vm_eingangsspannung1.voltage = meanVoltage;
			vm_eingangsspannung1.is_strict = false;
			SetLed(LED_BETRIEB_GN, tBLINK);
			MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);

			SysEvent2FlashFormat("ERR027 U1 zu gering (%2.1fV)", meanVoltage / 1000.0);

			printDbgLevelFormat(DebugSensorInfo, "§ ERR027 Störung, da U1 zu gering (%2.1fV)\n", meanVoltage / 1000.0);
		} else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung1.is_strict) {
			strcpy(vm_eingangsspannung1.meldung.szText2, get_s_spannung_nicht_okay(1, meanVoltage > BORDER_12V_24V, false, meanVoltage));
			strcpy(vm_eingangsspannung1.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
			vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
			vm_eingangsspannung1.is_strict = true;
			if (vm_eingangsspannung1.voltage != VALUE_T_MIN)
				MsgUpDate(vm_eingangsspannung1.meldung, sSrcDevice);
			else
				MsgAdd(vm_eingangsspannung1.meldung, sSrcDevice);
			SetLed(LED_BETRIEB_GN, tBLINK);
			vm_eingangsspannung1.voltage = meanVoltage;
			addUgisReturnCmd(T_SubCmdSpannungZuGering, "");

			SysEvent2FlashFormat("ERR029 %2.1f", meanVoltage / 1000.0);

			printDbgLevelFormat(DebugSensorInfo, "ERR029 Störung, da U1 zu gering (%2.1fV). Sende Information an Master\n", meanVoltage / 1000.0);
		} else if (!vm_eingangsspannung1.is_strict && vm_eingangsspannung1.voltage != VALUE_T_MIN && isResetVoltage(meanVoltage, meanVoltage > BORDER_12V_24V, false)) {
			vm_eingangsspannung1.meldung.cModus = RESET_FATSTOERUNG;
			vm_eingangsspannung1.voltage = VALUE_T_MIN;
			MsgDelete(vm_eingangsspannung1.meldung, sSrcDevice);
			msg_deleted = true;

			SysEvent2Flash("INF016 U1 wieder OK");

			printDbgLevelFormat(DebugSensorInfo, "INF016 Störung U1 zurückgesetzt, da %2.1fV okay\n", meanVoltage / 1000.0);
		}
		// Kanal 2
		addValue(&voltage_measures2, entity_input_voltage2, voltage2);
		meanVoltage = readMean(&voltage_measures2);
		voltage_state = interpretVoltage(meanVoltage, false, false);
		printDbgLevelFormat(DebugSensorInfo, "§ Drahtbruchcheck: U2%s. Gemessen %2.1fV, Schnitt %2.1fV\n", which_next == CHAN12_NEXT_AFTER_CHAN2_OFF ? " wieder da" : "          ", voltage2 / 1000.0, meanVoltage / 1000.0);
		if (voltage_state == ERROR_WEAK && !vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage == VALUE_T_MIN)
		{
			strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, meanVoltage > BORDER_12V_24V, false, meanVoltage));
			strcpy(vm_eingangsspannung2.meldung.szText3, get_s_spannung_in_modul(cMyAdr, 2, meanVoltage / 1000.0));
			vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
			vm_eingangsspannung2.voltage = meanVoltage;
			vm_eingangsspannung2.is_strict = false;
			MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);
			SetLed(LED_BETRIEB_GN, tBLINK);

			SysEvent2FlashFormat("ERR028 U2 zu gering (%2.1fV)", meanVoltage / 1000.0);

			printDbgLevelFormat(DebugSensorInfo, "ERR028 Störung, da U2 zu gering (%2.1fV)\n", meanVoltage / 1000.0);
		}
		else if (voltage_state == ERROR_STRICT && !vm_eingangsspannung2.is_strict)
		{
			strcpy(vm_eingangsspannung2.meldung.szText2, get_s_spannung_nicht_okay(2, meanVoltage > BORDER_12V_24V, false, meanVoltage));
			strcpy(vm_eingangsspannung2.meldung.szText3, get_s_reset_modul_notwendig_21(cMyAdr));
			vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
			vm_eingangsspannung2.is_strict = true;
			if (vm_eingangsspannung2.voltage != VALUE_T_MIN)
				MsgUpDate(vm_eingangsspannung2.meldung, sSrcDevice);
			else
				MsgAdd(vm_eingangsspannung2.meldung, sSrcDevice);
			SetLed(LED_BETRIEB_GN, tBLINK);
			vm_eingangsspannung2.voltage = meanVoltage;
			addUgisReturnCmd(T_SubCmdSpannungZuGering, "");

			SysEvent2FlashFormat("ERR030 %2.1f", meanVoltage / 1000.0);

			printDbgLevelFormat(DebugSensorInfo, "ERR030 Störung, da U2 zu gering (%2.1fV). Sende Information an Master\n", meanVoltage / 1000.0);
		} else if (!vm_eingangsspannung2.is_strict && vm_eingangsspannung2.voltage != VALUE_T_MIN && isResetVoltage(meanVoltage, meanVoltage > BORDER_12V_24V, false)) {
			vm_eingangsspannung2.meldung.cModus = RESET_FATSTOERUNG;
			vm_eingangsspannung2.voltage = VALUE_T_MIN;
			MsgDelete(vm_eingangsspannung2.meldung, sSrcDevice);
			msg_deleted = true;

			SysEvent2Flash("INF017 U2 wieder OK");

			printDbgLevelFormat(DebugSensorInfo, "INF017 Störung U2 zurückgesetzt, da %2.1fV okay\n", meanVoltage / 1000.0);
		}

		printDbgLevelFormat(DebugSensorInfo, "%s\n", " ");
	}

	if (which_next != CHAN1_NEXT && which_next != CHAN2_NEXT)
		which_next = NOTHING_NEXT;

	// Drahtbruchmessung Kanal 2
	if (channel1_turned_off) {
		which_next = CHAN2_NEXT;
		channel2_sample_sum = 0;
		channel2_sample_count = 0;
		channel2_sample_sent = false;
	// Drahtbruchmessung Kanal 2 fertig -> normal messen
	} else if (channel1_turned_on) {
		which_next = CHAN12_NEXT_AFTER_CHAN1_OFF;
	}
	// Drahtbruchmessung Kanal 1
	if (channel2_turned_off) {
		which_next = CHAN1_NEXT;
		channel1_sample_sum = 0;
		channel1_sample_count = 0;
		channel1_sample_sent = false;
	// Drahtbruchmessung Kanal 1 fertig
	} else if (channel2_turned_on) {
		which_next = CHAN12_NEXT_AFTER_CHAN2_OFF;
	}

	last_voltage1 = voltage1;
	last_voltage2 = voltage2;

	return true;
}



static bool setupVoltageMeasuring1() {
	return setupValues(&voltage_measures1, entity_input_voltage1);
}


static bool setupVoltageMeasuring2() {
	return setupValues(&voltage_measures2, entity_input_voltage2);
}

void AbortDrahtbruchcheck(bool keep_channel1_off, bool keep_channel2_off)
{
	GetSetIsVdSSpannungsueberwachung(SET_STATUS, false);
	StoppTimer(m_TimerDrahtbruchcheckKanalAus);
	StoppTimer(m_TimerDrahtbruchcheckKanalEin);
	FlagSwitchDrahtbruchcheck = 0;

	if ((drahtbruch_channel_off_mask & DRAHTBRUCH_CHANNEL1_OFF) && !keep_channel1_off
			&& !getOutput1() && getOutput2())
		setOutput1(ON);
	if ((drahtbruch_channel_off_mask & DRAHTBRUCH_CHANNEL2_OFF) && !keep_channel2_off
			&& !getOutput2() && getOutput1())
		setOutput2(ON);
	drahtbruch_channel_off_mask = 0;
}

/* Absichtliche Deaktivierung: nur Messabschaltungen beenden, keine Stoerung erzeugen. */
static void stopDrahtbruchByConfig(void)
{
	drahtbruch_config_requested = false;
	AbortDrahtbruchcheck(false, false);
	resetSlaveDrahtbruchMessung();
}

void sendDrahtbruchConfig(void)
{
	if (cMyAdr != 2 || !voltage_measuring_initialized)
		return;
	// Fest an Master 1, auch ohne zuvor empfangenes Telegramm.
	initUgisCmdSingleAdr(&ugisReturnCmd, 1);
	ugisReturnCmd.cmd2Execute = T_CMDRETURN;
	ugisReturnCmd.cmdSub = T_SubCmdHakenSpannungsueberwachung;
	ugisReturnCmd.szCmdData[0] = isDrahtbruchConfigured() ? '1' : '0';
	ugisReturnCmd.szCmdDataLen = 1;
}

void applyDrahtbruchConfig(void)
{
	bool enabled;
	if (!voltage_measuring_initialized)
		return; // InitDevice wird beim Hochfahren vor der Hardwareinitialisierung aufgerufen.
	enabled = isDrahtbruchConfigured();
	if (enabled == drahtbruch_config_enabled && cMyAdr == drahtbruch_config_address)
		return;
	drahtbruch_config_enabled = enabled;
	drahtbruch_config_address = cMyAdr;
	StoppTimer(m_Timer_slave_initiates_drahtbruchmessung);
	KillTimer(&m_Timer_slave_initiates_drahtbruchmessung);
	drahtbruch_request_due = false;
	stopDrahtbruchByConfig();

	if (enabled)
		m_Timer_slave_initiates_drahtbruchmessung = SetTimer(20000, OnTimerSlaveInitiatesDrahtbruchmessung);
	else if (cMyAdr == 2 && sysconpro_config.UGISBusAktiv())
		sendDrahtbruchConfig();
}

void requestDrahtbruchcheck(uint8_t device)
{
	if (cMyAdr != 1 || device != 2 || !isDrahtbruchConfigured() || isOverCurrent())
		return;
	if (m_TimerDrahtbruchcheckKanalAus != INIT_TIMER && m_TimerDrahtbruchcheckKanalAus < TIMER_MAX
			&& GetTimerState(m_TimerDrahtbruchcheckKanalAus) == TIMER_RUNNING)
		return;
	// Auch einen verspaeteten Startauftrag erst nach aktueller Slave-Freigabe ausfuehren.
	drahtbruch_config_requested = true;
	addUgisUserCmd(2, T_SubCmdHakenSpannungsueberwachung, "");
}

void receiveDrahtbruchConfig(uint8_t device, char enabled)
{
	if (cMyAdr != 1 || device != 2 || !isDrahtbruchConfigured())
		return;
	if (enabled == '0') {
		stopDrahtbruchByConfig();
	} else if (enabled == '1' && drahtbruch_config_requested) {
		drahtbruch_config_requested = false;
		startDrahtbruchcheck(device);
	}
}

static void startDrahtbruchcheck(uint8_t device) {
	measured_values_t *c1;
	measured_values_t *c2;
	if (cMyAdr != 1 || device != 2 || !isDrahtbruchConfigured() || isOverCurrent())
		return;
	if (m_TimerDrahtbruchcheckKanalAus != INIT_TIMER && m_TimerDrahtbruchcheckKanalAus < TIMER_MAX
			&& GetTimerState(m_TimerDrahtbruchcheckKanalAus) == TIMER_RUNNING)
		return;
	c1 = &schleichender_drahtbruch_values[device].c1;
	c2 = &schleichender_drahtbruch_values[device].c2;
	// Auch nach nachtraeglicher Aktivierung initialisieren; vorhandene Puffer wiederverwenden.
	if (c1->values == NULL && !setupValues(c1, entity_schleichender_drahtbruch1))
		return;
	if (c2->values == NULL && !setupValues(c2, entity_schleichender_drahtbruch2))
		return;
	if (c1->num_values == 0 || c2->num_values == 0)
		return;

	StoppTimer(m_TimerDrahtbruchcheckKanalAus);
	KillTimer(&m_TimerDrahtbruchcheckKanalAus);
	StoppTimer(m_TimerDrahtbruchcheckKanalEin);
	KillTimer(&m_TimerDrahtbruchcheckKanalEin);
	m_TimerDrahtbruchcheckKanalAus = SetTimer(DRAHTBRUCHCHECK_INTERVAL, OnTimerDrahtbruchcheckKanalAus);
	StoppTimer(m_TimerDrahtbruchcheckKanalAus);
	m_TimerDrahtbruchcheckKanalEin = SetTimer(DRAHTBRUCHCHECK_RESET, OnTimerDrahtbruchcheckKanalEin);
	StoppTimer(m_TimerDrahtbruchcheckKanalEin);
	if (m_TimerDrahtbruchcheckKanalAus >= TIMER_MAX || m_TimerDrahtbruchcheckKanalEin >= TIMER_MAX) {
		KillTimer(&m_TimerDrahtbruchcheckKanalAus);
		KillTimer(&m_TimerDrahtbruchcheckKanalEin);
		return;
	}
	resetDrahtbruchDevice(device);
	GetSetIsVdSSpannungsueberwachung(SET_STATUS, true);
	ReStartTimer(m_TimerDrahtbruchcheckKanalAus);
	StoppTimer(m_Timer_slave_initiates_drahtbruchmessung);
	KillTimer(&m_Timer_slave_initiates_drahtbruchmessung);
	drahtbruch_request_due = false;
	printDbgLevel(DebugSensorInfo, "startDrahtbruchcheck ", "in 5 Sekunden");

	if (!SuchMsg(drahtbruch_ausgesetzt_meldung, AnfangStoerung))
		return;
	MsgDelete(drahtbruch_ausgesetzt_meldung, sSrcDevice);
}

bool setupVoltageMeasuring()//einmalig in initHardware(), nur aufgerufen bei > V1c
{
	bool fin1 = setupVoltageMeasuring1();
	bool fin2 = setupVoltageMeasuring2();

	value_t voltage1;
	value_t voltage2;
	bool initial_voltage_pair_valid = (readVoltagePair(&voltage1, &voltage2) == ADC_SUCCESS);

	if (initial_voltage_pair_valid) {
		for (int i = 0; i < NUM_VALUES_INPUT_VOLTAGE1; i++) {
			addValue(&voltage_measures1, entity_input_voltage1, voltage1);
		}
		for (int i = 0; i < NUM_VALUES_INPUT_VOLTAGE2; i++) {
			addValue(&voltage_measures2, entity_input_voltage2, voltage2);
		}
	}

	memset(&vsdm_schleichender_drahtbruch1, 0, sizeof(vsdm_schleichender_drahtbruch1));
	memset(&vsdm_schleichender_drahtbruch2, 0, sizeof(vsdm_schleichender_drahtbruch2));
	memset(&vm_eingangsspannung1, 0, sizeof(vm_eingangsspannung1));
	memset(&vm_eingangsspannung2, 0, sizeof(vm_eingangsspannung2));

	vsdm_schleichender_drahtbruch1.meldung.cModus = SET_FATSTOERUNG;
	strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(0, true));
	strcpy(vsdm_schleichender_drahtbruch1.meldung.szMelder, s_melder_000);
	strcpy(vsdm_schleichender_drahtbruch1.meldung.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	strcpy(vsdm_schleichender_drahtbruch1.meldung.szText2, get_s_schleichender_drahtbruch(cMyAdr, 1));

	for (int i = 0; i < sizeof(vsdm_schleichender_drahtbruch1.states) / sizeof(vsdm_schleichender_drahtbruch1.states[0]); i++) {
		vsdm_schleichender_drahtbruch1.states[i].is_strict = false;
		vsdm_schleichender_drahtbruch1.states[i].voltage = VALUE_T_MIN;
	}

	vsdm_schleichender_drahtbruch2.meldung.cModus = SET_FATSTOERUNG;
	strcpy(vsdm_schleichender_drahtbruch2.meldung.szGruppe, (char *)get_s_gruppe_stoerung_schleichender_drahtbruch(0, false));
	strcpy(vsdm_schleichender_drahtbruch2.meldung.szMelder, s_melder_000);
	strcpy(vsdm_schleichender_drahtbruch2.meldung.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	strcpy(vsdm_schleichender_drahtbruch2.meldung.szText2, get_s_schleichender_drahtbruch(cMyAdr, 2));

	for (int i = 0; i < sizeof(vsdm_schleichender_drahtbruch2.states) / sizeof(vsdm_schleichender_drahtbruch2.states[0]); i++) {
		vsdm_schleichender_drahtbruch2.states[i].is_strict = false;
		vsdm_schleichender_drahtbruch2.states[i].voltage = VALUE_T_MIN;
	}

	vm_eingangsspannung1.meldung.cModus = SET_FATSTOERUNG;
	strcpy(vm_eingangsspannung1.meldung.szGruppe, get_s_gruppe_stoerung_spannung(cMyAdr, 1));//
	strcpy(vm_eingangsspannung1.meldung.szMelder, s_melder_000);
	strcpy(vm_eingangsspannung1.meldung.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	vm_eingangsspannung1.voltage = VALUE_T_MIN;

	vm_eingangsspannung2.meldung.cModus = SET_FATSTOERUNG;
	strcpy(vm_eingangsspannung2.meldung.szGruppe, get_s_gruppe_stoerung_spannung(cMyAdr, 2));
	strcpy(vm_eingangsspannung2.meldung.szMelder, s_melder_000);
	strcpy(vm_eingangsspannung2.meldung.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	vm_eingangsspannung2.voltage = VALUE_T_MIN;

	InitMsg(&drahtbruch_ausgesetzt_meldung);
	drahtbruch_ausgesetzt_meldung.cModus = SET_FATSTOERUNG;
	strcpy(drahtbruch_ausgesetzt_meldung.szGruppe, s_gruppe_stoerung_drahtbruch);
	strcpy(drahtbruch_ausgesetzt_meldung.szMelder, s_melder_000);
	strcpy(drahtbruch_ausgesetzt_meldung.szText1, get_s_stoerung(LEN_21, enFATSTOERUNG));
	strcpy(drahtbruch_ausgesetzt_meldung.szText2, "Stop Drahtbr.messung");
	strcpy(drahtbruch_ausgesetzt_meldung.szText3, "Neustart Slave nötig");


	voltage_measuring_initialized = fin1 && fin2;
	applyDrahtbruchConfig();
	return fin1 && fin2;
}

t_voltage_state interpretVoltage(value_t voltage, bool is_24V, bool is_master) {
	if (is_master) {
		if (is_24V) {
			if (voltage < MIDDLE_UPPER_STRICT_LIMIT)
				return ERROR_STRICT;
			if (voltage > UPPER_WEAK_LIMIT || voltage < MIDDLE_UPPER_WEAK_LIMIT)
				return ERROR_WEAK;
			return NO_ERROR;
		} else { // 12V master
			if (voltage < LOWER_STRICT_LIMIT || voltage > MIDDLE_LOWER_STRICT_LIMIT)
				return ERROR_STRICT;
			if (voltage < LOWER_WEAK_LIMIT || voltage > MIDDLE_LOWER_WEAK_LIMIT)
				return ERROR_WEAK;
			return NO_ERROR;
		}
	} else { // slave (egal ob 12V oder 24V)
		if (voltage < LOWER_STRICT_LIMIT)
			return ERROR_STRICT;
		if (voltage < LOWER_WEAK_LIMIT || voltage > UPPER_WEAK_LIMIT)
			return ERROR_WEAK;
		return NO_ERROR;
	}
}

bool isResetVoltage(value_t voltage, bool is_24V, bool is_master) {
	if (is_master) {
		if (is_24V) {
			return (voltage < UPPER_RESET_LIMIT && voltage > MIDDLE_UPPER_RESET_LIMIT);
		} else {
			return (voltage > LOWER_RESET_LIMIT && voltage < MIDDLE_LOWER_RESET_LIMIT);
		}
	} else {
		return (voltage < UPPER_RESET_LIMIT && voltage > LOWER_RESET_LIMIT);
	}
}


static value_t convertInputVoltage(uint16_t read_value, bool is_channel2)
{
	if (is_channel2)
		read_value += 30;		// Kanal 2 misst immer etwas weniger als Kanal 1

	value_t converted_value = adc2v(read_value);
	converted_value *= 100;		// Spannung jetzt in mV

	if (VOLTAGE_CORRECTION + converted_value > 0)
		converted_value += VOLTAGE_CORRECTION;

	if (converted_value < NO_VOLTAGE_LIMIT)
		converted_value = 0;

	return converted_value;
}

static adc_err_t readVoltagePair(value_t *voltage1, value_t *voltage2)
{
	uint16_t read_value1 = 0;
	uint16_t read_value2 = 0;
	adc_err_t error;

	*voltage1 = NOT_ENOUGH_VALUES;
	*voltage2 = NOT_ENOUGH_VALUES;
	NO_INTERRUPTS {
		error = R_ADC_Control(0, ADC_CMD_CHECK_SCAN_DONE, NULL);
		if (error == ADC_SUCCESS)
			error = R_ADC_Read(0, ADC_CHANNEL_IN24_0, &read_value1);
		if (error == ADC_SUCCESS)
			error = R_ADC_Read(0, ADC_CHANNEL_IN24_1, &read_value2);
	}
	if (error != ADC_SUCCESS)
		return error;

	// Im ADC-Additionsmodus stehen die vierfach addierten Spannungswerte
	// linksbuendig im Register. Deshalb korrigiert der Shift sowohl die
	// Linksbuendigkeit als auch die vierfache Addition.
	read_value1 >>= 4;
	read_value2 >>= 4;

	*voltage1 = convertInputVoltage(read_value1, false);
	*voltage2 = convertInputVoltage(read_value2, true);
	return ADC_SUCCESS;
}

value_t adc2v(uint16_t adc_value) {
	return (value_t)(((adc_value * 10) - (adc_value - 2000)) / 114);
}

void checkSVER(void)//SH240613 zumindest 2x irgendeine Spannung da bei SM4 <V2a
{
	//CommTxString(COM1, "	checkSVER");//
	//siehe auch "void sver_on(void)" in tastenfunktionen.c
	//geht nur bei <=V1c; bei V2a kommt nix aus ReadInputKey()!!
#if defined(deviceFAT_FT)	|| defined(deviceFBF_FT) || defined(deviceFBT_FT)	//(defined(deviceSIT_FT) || defined(deviceFBF_C)  || defined(deviceSIT_WA
	if(cMyAdr<2 || sysconpro_config.UGISSendenNurUeberKanal1() || (cSingleUGISBusA) || !sysconpro_config.UGISBusAktiv())//nur wenn redundanter Slave //SH260310 cSingleUGISBusA hinzu
		return;//TODO: auch alle nicht-VdS??? (SIT, Webacc, FBA, ...)

	uint8_t value=	(ReadInputKey()&0x04)>>2;//0=OK; 1=gestoert
	static uint8_t LastValue=5;
	static uint8_t counter=0;
	static uint8_t FaultActive=0;
	char s_buf[21] = {0};
	char s_my_addr[3] = {0};
	itoa(cMyAdr, s_my_addr, 10);
	//CommTxString(COM1, "	checkSVER:");CommTxChar(COM1, counter+0x30);CommTxChar(COM1, value);//

	//gleiche Wete zaehlen
	if( LastValue == value)
		counter++;
	else
		counter=0;//letzten waren ungleich
	LastValue=value;

	//wenn alle gleich : Aktion aber nicht bei Einkanalbetrieb
	if( (counter>7)&&(FaultActive==false) && (value) ) //alle 8x5sec = 40sec Stoerung melden
	{
		InitMsg(&vsdm_schleichender_drahtbruch1.meldung);												// DM240906
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, "000000SSVER");
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szMelder, (char *)s_melder_000);
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText1,  get_s_stoerung(LEN_21, enFATSTOERUNG));
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText2,  (char *)s_redundante_spannungsversorgung_21[currentLanguage]);
		strcpy(s_buf, "UGIS-Adr: ");
		strcat(s_buf, s_my_addr);
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText3, s_buf);
		fb20(vsdm_schleichender_drahtbruch1.meldung.szText3);
		vsdm_schleichender_drahtbruch1.meldung.cModus = SET_FATSTOERUNG;
		printDbgLevel(DebugSensorInfo, "§ ERR031 SVER-check ",  "nur eine Spannung angelegt - red.Spannung pruefen");//siehe auch "void sver_on(void)" in tastenfunktionen.c

		MsgAdd(vsdm_schleichender_drahtbruch1.meldung,sSrcDevice);

		SysEvent2Flash("ERR031 nur 1 Spannung");

		//SetByte(&RelErrStatus, RelErrAllg, ON);
		// TODO: Beide Kanaele?
		FaultActive=true;
		counter=0;
		//CommTxString(COM1, "	Set Stoerung SVER");//
	}

	if( (FaultActive==true) && (value==0) && (counter>1) )//nach 2x5sec=10sec OK-> Stoerung ruecksetzen
	{
		InitMsg(& vsdm_schleichender_drahtbruch1.meldung);  											// DM240906
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szGruppe, "000000SSVER");
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szMelder, (char *)s_melder_000);
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText1,  get_s_stoerung(LEN_21, enFATSTOERUNG));
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText2,  (char *)s_redundante_spannungsversorgung_21[currentLanguage]);
		strcpy(s_buf, "UGIS-Adr: ");
		strcat(s_buf, s_my_addr);
		strcpy(vsdm_schleichender_drahtbruch1.meldung.szText3, s_buf);
		fb20(vsdm_schleichender_drahtbruch1.meldung.szText3);
		vsdm_schleichender_drahtbruch1.meldung.cModus = RESET_FATSTOERUNG;
		printDbgLevel(DebugSensorInfo, "§ INF018 SVER-check ",  "red.Spannung wieder OK");//siehe auch "void sver_on(void)" in tastenfunktionen.c

		MsgDelete(vsdm_schleichender_drahtbruch1.meldung,sSrcDevice);

		SysEvent2Flash("INF018 Beide Span. vorh.");

		//SetByte(&RelErrStatus, RelErrAllg, OFF);
		// TODO: Beide Kanaele?
		FaultActive=false;
		counter=0;
		//CommTxString(COM1, "	RESet Stoerung SVER");//
	}
//=> Relais zieht an Master und Slave an, Störung: "red. Spannungsvers. UGIS-Adr: 2"; (Unterste Zeile "Leitungsstörung UGIS"nur wenn auf diesem ältere FW)
#endif

}
