/*
 *  FILE        : watchdog.h
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef HW_WATCHDOG_H_
#define HW_WATCHDOG_H_

#include <r_iwdt_rx_if.h>

extern iwdt_config_t wdt_config;
extern iwdt_err_t wdt_error;

extern void InitWatchdog(void);
extern void ResetWatchdog(void);
extern void ResetBoard(void);

#endif /* HW_WATCHDOG_H_ */
