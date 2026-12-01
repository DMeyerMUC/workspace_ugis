/*
 *  FILE        : watchdog.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#include "watchdog.h"

#include "utils.h"

iwdt_config_t wdt_config;
iwdt_err_t wdt_error;


// TODO:
// Watchdog laeuft schon los bei InitWatchdog -> das ist so nicht gedacht, oder?
// StartWatchdog und ResetWatchdog machen das gleiche -> irritierend

void InitWatchdog(void)
{
	R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_CGC);	// Register protect off
	SYSTEM.ILOCOCR.BIT.ILCSTP = 0; 											// Enable IWDT oscillator
	R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_CGC);		// Register protect on

	wdt_config.timeout = IWDT_TIMEOUT_4096;							// config Watchdog 1024 1 Sek / 4096 4 Sek
	//wdt_config.timeout = IWDT_TIMEOUT_16384;
	wdt_config.iwdtclk_div = IWDT_CLOCK_DIV_128;
	wdt_config.window_start = IWDT_WINDOW_START_100;
	wdt_config.window_end = IWDT_WINDOW_END_0;
	wdt_config.timeout_control = IWDT_TIMEOUT_RESET;
	wdt_config.count_stop_enable = IWDT_COUNT_STOP_ENABLE;

	wdt_error = R_IWDT_Open(&wdt_config);
	if(!wdt_error)
	{
		// handle error
	}
}


void ResetWatchdog(void)
{
	wdt_error = R_IWDT_Control(IWDT_CMD_REFRESH_COUNTING, NULL);
	char txt[] = "ResetWatchdog: Fehler beim Zurücksetzen des Watchdog-Timers ";
	if(wdt_error)	// noch machen
	{
		switch (wdt_error) {
			case IWDT_ERR_INVALID_ARG:
				printDbgLevel(DebugAlways, txt, "Argument is not valid for parameter");
				break;
			case IWDT_ERR_NULL_PTR:
				printDbgLevel(DebugAlways, txt, "Received null pointer or missing required argument");
				break;
			case IWDT_ERR_NOT_OPENED:
				printDbgLevel(DebugAlways, txt, "Open function has not yet been called");
				break;
			case IWDT_ERR_BUSY:
				printDbgLevel(DebugAlways, txt, "IWDT resource locked");
				break;
			default:
				printDbgLevelInt(DebugAlways, txt, wdt_error, 4);
				break;
		// handle error
		}
	}
}

void ResetBoard(void)
{
	R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_LPC_CGC_SWR);	// Enable writing to the Software Reset
	SYSTEM.SWRR = 0xA501;            														// Software Reset
	R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_LPC_CGC_SWR);		// Disable writing to the Software Reset
}




