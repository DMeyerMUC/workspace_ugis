#include <platform.h>
#include "init.h"
#include "long_reset.h"
#include "utils.h"
#include "syscon.h"
#include "flashprog.h"

const uint32_t LONG_RESET_MIN_SECONDS = 5;
const uint32_t LONG_RESET_MAX_SECONDS = 15;
static const uint32_t LONG_RESET_MIN_WIDTH_SECONDS = 10;
static const uint32_t LONG_RESET_VALID = 0x4C525301UL;

typedef struct {
	uint32_t seconds;
	uint32_t inverse_seconds;
	uint32_t ticks;
	uint32_t inverse_ticks;
	uint32_t valid;
} long_reset_timestamp_t;

/* CCRX: wie beim RAM-Test hinter den Stacks; nicht in _BTBL oder _DTBL. */
#pragma section B BLongReset
static volatile long_reset_timestamp_t long_reset_timestamp;
#pragma section

static bool long_reset_requested;
static volatile bool long_reset_ready;
//static long_reset_diagnostic_t long_reset_diagnostic;
static bool long_reset_detected;
static bool LongResetWindowIsValid(void)
{
	return LONG_RESET_MAX_SECONDS >= LONG_RESET_MIN_SECONDS
			&& LONG_RESET_MAX_SECONDS - LONG_RESET_MIN_SECONDS >= LONG_RESET_MIN_WIDTH_SECONDS;
}

/* Unveraenderte RTC lesen: keine Sommerzeit-/BMZ-Korrektur und kein FIT-Open noetig.
 * Aufrufer serialisieren den Zugriff mit R_RTC_Read und dem Stellen der Uhr.
 * R64CNT zaehlt 128 Schritte pro Sekunde, trotz des Namens "64-Hz Counter".
 */
static bool ReadLongResetTime(uint32_t *seconds, uint32_t *ticks)
{
	static const uint8_t month_days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
	uint8_t raw[6];
	uint8_t value[6];
	uint8_t attempt, i, cie, carry, max_day;
	uint16_t year;
	uint32_t days;

	if (!RTC.RCR3.BIT.RTCEN || RTC.RCR4.BIT.RCKSEL
			|| !RTC.RCR2.BIT.START || !RTC.RCR2.BIT.HR24
			|| RTC.RCR2.BIT.RESET || RTC.RCR2.BIT.ADJ30)
		return false;

	cie = RTC.RCR1.BIT.CIE;
	RTC.RCR1.BIT.CIE = 1;
	/* Handbuch 29.3.5: bei einem Uebertrag die gesamte Probe verwerfen. */
	for (attempt = 0; attempt < 3; attempt++) {
		IR(RTC, CUP) = 0;
		*ticks = RTC.R64CNT.BYTE;
		raw[0] = RTC.RSECCNT.BYTE & 0x7Fu;
		raw[1] = RTC.RMINCNT.BYTE & 0x7Fu;
		raw[2] = RTC.RHRCNT.BYTE & 0x3Fu;
		raw[3] = RTC.RDAYCNT.BYTE;
		raw[4] = RTC.RMONCNT.BYTE;
		year = RTC.RYRCNT.WORD;
		raw[5] = (uint8_t)year;
		carry = IR(RTC, CUP);
		if (!carry)
			break;
	}
	RTC.RCR1.BIT.CIE = cie;
	if (carry || *ticks > 127 || year > 0x99)
		return false;

	for (i = 0; i < 6; i++) {
		if ((raw[i] & 0x0F) > 9 || (raw[i] >> 4) > 9)
			return false;
		value[i] = (raw[i] >> 4) * 10 + (raw[i] & 0x0F);
	}
	if (value[0] > 59 || value[1] > 59 || value[2] > 23
			|| value[4] < 1 || value[4] > 12 || value[5] < 20)
		return false;
	max_day = month_days[value[4] - 1];
	if (value[4] == 2 && value[5] % 4 == 0)
		max_day++;
	if (value[3] < 1 || value[3] > max_day)
		return false;

	/* Sekunden seit 2000: gueltig fuer die RTC-Jahre 2020 bis 2099, ohne 2038-Ueberlauf. */
	days = (uint32_t)value[5] * 365 + (value[5] + 3) / 4 + value[3] - 1;
	for (i = 1; i < value[4]; i++)
		days += month_days[i - 1];
	if (value[4] > 2 && value[5] % 4 == 0)
		days++;
	*seconds = ((days * 24 + value[2]) * 60 + value[1]) * 60 + value[0];
	return true;
}

void InvalidateLongResetTimestamp(void)
{
	long_reset_timestamp.valid = 0;
}

void SaveLongResetTimestamp(void)
{
	uint32_t seconds, ticks;

	if (!long_reset_ready)
		return;
	/* Erst nach erfolgreicher Probe invalidieren: ein einzelner fehlerhafter
	 * RTC-Leseversuch darf den zuletzt gueltigen Datensatz nicht verlieren. */
	if (!ReadLongResetTime(&seconds, &ticks)) {
		return;
	}
	InvalidateLongResetTimestamp();
	long_reset_timestamp.seconds = seconds;
	long_reset_timestamp.inverse_seconds = ~seconds;
	long_reset_timestamp.ticks = ticks;
	long_reset_timestamp.inverse_ticks = ~ticks;
	/* Zuletzt freigeben: Reset waehrend des Schreibens ergibt keine gueltige Probe. */
	long_reset_timestamp.valid = LONG_RESET_VALID;
}

bool CheckLongResetOnStartup(long_reset_diagnostic_t *diagnostic)
{
	long_reset_timestamp_t previous;
	uint32_t seconds, ticks;
	uint64_t old_ticks, new_ticks, elapsed_ticks;
	bool warm;

	diagnostic->elapsed_ticks = 0;
	diagnostic->elapsed_valid = false;
	diagnostic->reason = NULL;
	diagnostic->reset0 = SYSTEM.RSTSR0.BYTE;
	diagnostic->reset1 = SYSTEM.RSTSR1.BYTE;
	diagnostic->reset2 = SYSTEM.RSTSR2.BYTE;
	diagnostic->rtc2 = RTC.RCR2.BYTE;
	diagnostic->rtc3 = RTC.RCR3.BYTE;
	diagnostic->rtc4 = RTC.RCR4.BYTE;
	warm = SYSTEM.RSTSR1.BIT.CWSF != 0;

	previous.seconds = long_reset_timestamp.seconds;
	previous.inverse_seconds = long_reset_timestamp.inverse_seconds;
	previous.ticks = long_reset_timestamp.ticks;
	previous.inverse_ticks = long_reset_timestamp.inverse_ticks;
	previous.valid = long_reset_timestamp.valid;
	diagnostic->signature = previous.valid;
	/* Vor jeder weiteren Arbeit verbrauchen, auch bei ungueltigem Reset/Datensatz. */
	InvalidateLongResetTimestamp();
	SYSTEM.RSTSR1.BIT.CWSF = 1;
	if (!warm)
		diagnostic->reason = "Kaltstart";
	else if (diagnostic->reset0 != 0 || diagnostic->reset2 != 0)
		diagnostic->reason = "Interne Resetursache";
	else if (!LongResetWindowIsValid())
		diagnostic->reason = "Fenster ungueltig";

	/* Fuer die Diagnose die Zeit auch bei abgelehnter Resetursache ermitteln,
	 * sofern Datensatz und RTC gueltig sind. Das erteilt keine Freigabe.
	 */
	if (previous.valid != LONG_RESET_VALID) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "Kein gueltiger RAM-Zeitstempel";
		return false;
	}
	if (previous.inverse_seconds != (uint32_t)~previous.seconds
			|| previous.inverse_ticks != (uint32_t)~previous.ticks || previous.ticks > 127) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "RAM-Zeitstempel beschaedigt";
		return false;
	}

	/* RX63N-Handbuch 29.5.5: nach Reset mindestens 1/128 s bei laufender RTC.
	 * Die Projekt-Timer sind vor _INITSCT noch nicht verfuegbar. Der BSP-Aufruf
	 * verwendet nach operating_frequency_set() nur Taktregister und lokale Daten.
	 */
	if (!RTC.RCR2.BIT.START) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "RTC gestoppt";
		return false;
	}
	if (!R_BSP_SoftwareDelay(10, BSP_DELAY_MILLISECS)) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "RTC-Wartezeit fehlgeschlagen";
		return false;
	}
	if (!ReadLongResetTime(&seconds, &ticks)) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "RTC-Zustand, Probe oder Datum ungueltig";
		return false;
	}
	old_ticks = (uint64_t)previous.seconds * 128 + previous.ticks;
	new_ticks = (uint64_t)seconds * 128 + ticks;
	if (new_ticks < old_ticks) {
		if (diagnostic->reason == NULL)
			diagnostic->reason = "RTC-Zeit ruecklaeufig";
		return false;
	}
	elapsed_ticks = new_ticks - old_ticks;
	diagnostic->elapsed_ticks = elapsed_ticks;
	diagnostic->elapsed_valid = true;
	if (diagnostic->reason != NULL)
		return false;
	if (elapsed_ticks < (uint64_t)LONG_RESET_MIN_SECONDS * 128) {
		diagnostic->reason = "Pause zu kurz";
		return false;
	}
	if (elapsed_ticks > (uint64_t)LONG_RESET_MAX_SECONDS * 128) {
		diagnostic->reason = "Pause zu lang";
		return false;
	}
	diagnostic->reason = "Im Messfenster";
	return true;
}

void SetLongResetRequest(bool requested, const long_reset_diagnostic_t *diagnostic)
{
	long_reset_requested = requested;
	//long_reset_diagnostic = *diagnostic;
}

void ResetExtendedSettings(void)
{
	/* Diese Funktion wird sowohl nach einem echten Langreset als auch vor
	 * einem gezielten Neustart nach einer Umkonfiguration ausgefuehrt.
	 * Deshalb duerfen hier nur, dauerhafte Ruecksetzungen stehen. */
	if (!WriteOutputStartMarkers(0))
		printDbgLevel(DebugError, "Ausgangsmarker", "Erweiterter Reset: Loeschen fehlgeschlagen");
	printDbgLevel(DebugAlways, "Erweiterter Reset", "Ruecksetzfunktion ausgefuehrt");
	SysEvent2Flash("Erweiterter Reset");
}

void InitLongReset(void)
{
	bool requested = long_reset_requested;
	long_reset_requested = false;
	long_reset_ready = false;
	long_reset_detected = false;
	if (!LongResetWindowIsValid()) {
		printDbgLevel(DebugError, "Langreset deaktiviert", "Zeitfenster muss mindestens 20 s breit sein");
		return;
	}
	printDbgLevelFormat(DebugAlways, "Langreset: Reset %lu-%lu s halten (Messfenster).\n",
			(unsigned long)LONG_RESET_MIN_SECONDS, (unsigned long)LONG_RESET_MAX_SECONDS);
	long_reset_detected = requested;
	if (requested) {
		ResetExtendedSettings();
	}
	long_reset_ready = true;
}


bool LongResetWasDetected(void)
{
	return long_reset_detected;
}
