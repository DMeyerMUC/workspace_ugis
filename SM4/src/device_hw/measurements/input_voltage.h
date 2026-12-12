/*
 * input_voltage.h
 *
 *  Created on: 15.11.2022
 *      Author: max.schleifer
 */

#ifndef DEVICE_HW_MEASUREMENTS_INPUT_VOLTAGE_H_
#define DEVICE_HW_MEASUREMENTS_INPUT_VOLTAGE_H_


#include "value_handler.h"
#include <stdbool.h>

extern const float WEAK_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE;		/** Wenn Slave-Drahtbruchspannung unter diesen Wert * Eingangsspannung Master faellt, dann schwache Stoerung Drahtbruch (24V-Betrieb) */
extern const float WEAK_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE;		/** Wenn Slave-Drahtbruchspannung unter diesen Wert * Eingangsspannung Master faellt, dann schwache Stoerung Drahtbruch (12V-Betrieb) */
extern const float STRICT_24V_DRAHTBRUCH_STOERUNG_PERCENTAGE;	/** Wenn Slave-Drahtbruchspannung unter diesen Wert * Eingangsspannung Master faellt, dann strikte Stoerung Drahtbruch (24V-Betrieb) */
extern const float STRICT_12V_DRAHTBRUCH_STOERUNG_PERCENTAGE;	/** Wenn Slave-Drahtbruchspannung unter diesen Wert * Eingangsspannung Master faellt, dann strike Stoerung Drahtbruch (12V-Betrieb) */


enum border_values {
	//SH250722 bei 12V war auch 1000 = 1V -> geae 200mV
	DIFF_FOR_12V_SCHLEICHENDER_DRAHTBRUCH_RESET = 200,		/** Wenn Spannung x mV ueber dem Limit ist, bei dem eine schwache Stoerung schleichender Drahtbruch ausgeloest wurde, wird sie zurueckgesetzt (12V-Betrieb) */
	DIFF_FOR_24V_SCHLEICHENDER_DRAHTBRUCH_RESET = 200,		/** Wenn Spannung x mV ueber dem Limit ist, bei dem eine schwache Stoerung schleichender Drahtbruch ausgeloest wurde, wird sie zurueckgesetzt (24V-Betrieb) */

	BORDER_12V_24V = 17000,																/** Grenze zwischen 12V-Betrieb und 24V-Betrieb */

	NO_VOLTAGE_LIMIT = 3000,															/** Wenn kleiner gleich 3V wird angenommen, dass keine Spannung vorhanden ist */

	LOWER_STRICT_LIMIT = 9000,														/** Wenn Spannung hier drunter faellt, dann Stoerung und Reset notwendig (12V-Betrieb oder Slave) */
	LOWER_WEAK_LIMIT = 9600,															/** Wenn Spannung hier drunter faellt, dann Stoerung, die ab LOWER_RESET_LIMIT wieder zurueckgesetzt wird (12V-Betrieb oder Slave) */
	LOWER_RESET_LIMIT = 10200,														/** Wenn Spannung hier drueber geht, dann geht die Stoerung WEAK_LOWER_LIMIT wieder weg (12V-Betrieb oder Slave) */

	MIDDLE_LOWER_RESET_LIMIT = 13800,											/** Wenn Spannung hier drunter geht, dann geht die Stoerung MIDDLE_LOWER_WEAK_LIMIT wieder weg (12V-Betrieb Master) */
	MIDDLE_LOWER_WEAK_LIMIT = 14400,											/** Wenn Spannung hier drueber geht, dann Stoerung, die wieder zurueckgesetzt wird, wenn < MIDDLE_LOWER_RESET_LIMIT (12V-Betrieb Master) */
	MIDDLE_LOWER_STRICT_LIMIT = 16000,										/** Wenn Spannung hier drueber geht, dann Stoerung und Reset notwendig (12V-Betrieb Master) */

	MIDDLE_UPPER_STRICT_LIMIT = 18000,										/** Wenn Spannung hier drunter geht, dann Stoerung und Reset notwendig (24V-Betrieb Master) */
	MIDDLE_UPPER_WEAK_LIMIT = 19200,											/** Wenn Spannung hier drunter geht, dann Stoerung, die wieder zurueckgesetzt wird, wenn > MIDDLE_UPPER_RESET_LIMIT (24V-Betrieb Master) */
	MIDDLE_UPPER_RESET_LIMIT = 20400,											/** Wenn Spannung hier drueber geht, dann Soerung MIDDLE_UPPER_WEAK_LIMIT wieder weg (24V-Betrieb Master) */

	UPPER_RESET_LIMIT= 27600,															/** Wenn Spannung hier drunter, dann Stoerung UPPER_WEAK_LIMIT wieder weg (24V-Betrieb oder Slave) */
	UPPER_WEAK_LIMIT = 28800,															/** Wenn Spannung hier drueber geht, dann Stoerung, die wieder zurueckgesetzt wird, wenn < UPPER_RESET_LIMIT (24V-Betrieb oder Slave) */
};

extern measured_values_t voltage_measures1;		/** Messwerte fuer Kanal 1 */
extern measured_values_t voltage_measures2;		/** Messwerte fuer Kanal 2 */

extern value_t getWeakDrahtbruchStoerungVoltage(bool is_24V, value_t mean_master_voltage);

extern bool GetSetIsVdSSpannungsueberwachung(enum GET_SET_RESET direction, bool set);

/* Freigabe fuer Master 1 / Slave 2, einschliesslich Konfigurationswechsel. */
void requestDrahtbruchcheck(uint8_t device);
void receiveDrahtbruchConfig(uint8_t device, char enabled);
void sendDrahtbruchConfig(void);
void applyDrahtbruchConfig(void);
bool isDrahtbruchConfigured(void);
extern void resetDrahtbruchDevice(uint8_t device);
void AbortDrahtbruchcheck(bool keep_channel1_off, bool keep_channel2_off);

bool setupVoltageMeasuring();									/** Spannungsmessung aufsetzen */

void checkInputVoltages(void);								/** Eingangsspannungen pruefen */

/**
 * Ueber UGIS-Bus erhaltenen Spannungswert fuer Drahtbruchmessung verwalten
 *
 * \param is_channel1 Kanal 1 oder 2?
 * \param source Von welchem Geraet?
 * \param ugis_value Welcher Wert?
 *
 * \details ugis_value ist ein uint32_t-Wert auf den Bereich von 0-255 runtergerechnet, um Daten auf dem UGIS-Bus zu sparen
 */
void addSchleichenderDrahtbruchValue(bool is_channel1, uint8_t source, uint8_t ugis_value);

/**
 * Status der VdS-Spannungsueberwachung setzen
 *
 * \param status '0': aus, '1': ein
 * \param is_haken_from_master kommt die Info vom Master?
 */
void setVdSSpannungsueberwachung(char status, bool is_haken_from_master);

/** Liefert true, wenn gerade ein Ausgang fuer die Drahtbruchmessung abgeschaltet ist. */
bool isDrahtbruchcheckChannelOff(void);

extern void checkSVER(void);//SH240613 zumindest 2x irgendeine Spannung da

#endif /* DEVICE_HW_MEASUREMENTS_INPUT_VOLTAGE_H_ */
