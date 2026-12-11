#ifndef LONG_RESET_H_
#define LONG_RESET_H_

#include <stdbool.h>
#include <stdint.h>

extern const uint32_t LONG_RESET_MIN_SECONDS;
extern const uint32_t LONG_RESET_MAX_SECONDS;

/* Voruebergehende Startdiagnose: vor _INITSCT lokal, danach im normalen RAM. */
typedef struct {
	uint64_t elapsed_ticks;
	uint32_t signature;
	const char *reason;
	uint8_t reset0, reset1, reset2;
	uint8_t rtc2, rtc3, rtc4;
	bool elapsed_valid;
} long_reset_diagnostic_t;

/* Nach Taktinitialisierung, aber vor _INITSCT aufrufen. */
bool CheckLongResetOnStartup(long_reset_diagnostic_t *diagnostic);
/* Ergebnis nach _INITSCT in das normale RAM uebernehmen. */
void SetLongResetRequest(bool requested, const long_reset_diagnostic_t *diagnostic);
/* Nach InitRtc: einmalig ausfuehren und sekundenweise Erfassung freigeben. */
void InitLongReset(void);
void SaveLongResetTimestamp(void);
/* RTC-Periodeninterrupt muss beim Aendern der Uhrzeit gesperrt sein. */
void InvalidateLongResetTimestamp(void);
/* Gemeinsame Ruecksetzung fuer echten Langreset und gezielten Neustart. */
void ResetExtendedSettings(void);
bool LongResetWasDetected(void);

#endif
