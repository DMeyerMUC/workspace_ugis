/*
 *  FILE        : bluetooth.c
 *	DATE        : Wed, Mai 09, 2018
 *	DESCRIPTION : Bluetooth
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

//Hardware
#include "bluetooth.h"
#include "hardware.h"

//shared
#include "seriell.h"
#include "timer.h"
#include "rtc.h"

#include <string.h>
#include <r_gpio_rx_if.h>
#include <r_sci_rx_if.h>


//------------------------------------------------------- BL command
// CommTxString(COM12,"+\r");			// Blue echo on
// CommTxString(COM12,"$$$");			// Blue command mode
// CommTxString(COM12,"V\r");			// Blue AOK, V Firmware

void InitBlue(void)
{
	uint16_t i;

	R_GPIO_PinWrite(GPIO_PORT_G_PIN_5, GPIO_LEVEL_HIGH);		// MODE_B
	for(i=0;i<4000;i++);
	R_GPIO_PinWrite(GPIO_PORT_G_PIN_6, GPIO_LEVEL_LOW);
	for(i=0;i<4000;i++);
	R_GPIO_PinWrite(GPIO_PORT_G_PIN_6, GPIO_LEVEL_HIGH);		// RESET_B END

	// config
}

void ProcessBlue(void)
{

	if(SCI_SUCCESS == R_SCI_Receive(SCI_CH_12_handle, &c12, 1))
	{
		CommTxChar(COM_DBG, c12);
		if(c12 == '?')
			CommTxString(COM12, "\nCMD>");
	}

}

void Config_Test_B(void)
{
	CommTxString(COM12, "$$$");															// command
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

//	CommTxString(COM12, "+\r\n");													// echo on
//	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM12, "V\r\n");
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM12, "ST,0064,0C80,0020,0600\r\n");
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM12, "SS,C0\r\n");												// serial profil
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM12, "---\r\n");													// command end
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

	CommTxString(COM12, "R,1\r\n");													// reboot
	R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

}

void FirwareUpdate_B(void)
{
	R_GPIO_PinWrite(GPIO_PORT_G_PIN_5, GPIO_LEVEL_LOW);			// MODE_B
	R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);

	R_GPIO_PinWrite(GPIO_PORT_G_PIN_6, GPIO_LEVEL_LOW);
	R_BSP_SoftwareDelay(200, BSP_DELAY_MILLISECS);
	R_GPIO_PinWrite(GPIO_PORT_G_PIN_6, GPIO_LEVEL_HIGH);
}




