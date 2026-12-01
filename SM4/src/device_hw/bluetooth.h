/*
 *  FILE        : bluetooth.h
 *	DATE        : Wed, Mai 09, 2018
 *	DESCRIPTION : Bluetooth
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef DEVICE_HW_BLUETOOTH_H_
#define DEVICE_HW_BLUETOOTH_H_

#include <stdint.h>

extern uint8_t bluetoothSessionValid; 		//  DM250729 Bluetooth nur nach erfolgreicher Anmeldung

extern void ResetBlueTooth(void);
extern void InitBlue(void);
extern void ProcessBlue(void);
extern void ProcessDataFromBlue(char* sz_Receive);


typedef enum
	{
		FUP = (uint8_t) 0x00,
		APP = (uint8_t)	0x01
	} modeb_t;

	/*
extern void Config_Test_B(void);
extern void FirwareUpdate_B(void);
extern void CmdTest(void);
*/

#endif /* DEVICE_HW_BLUETOOTH_H_ */
