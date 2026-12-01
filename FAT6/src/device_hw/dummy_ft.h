/*
 * dummy_ft.h
 *
 *  Created on: 31.05.2023
 *      Author: Dieter Meyer
 *	Funktionen die nur in der SM4 Hardware benutzt werden
 *   
 */

#ifndef MODUL_DUMMY_FT_H_
#define MODUL_DUMMY_FT_H_

#include <stdbool.h>
#include "init.h"

#include "hardware.h"

//
struct ft_states {
	uint16_t ContrastValue;
	bool is_contrast;
	bool shall_lampentest_stop;							// Soll der Lampentest beendet werden?
	bool is_lampentest;
	volatile bool is_dispfatinformation;
	struct led {
		zus_t ist;
		uint8_t repcount;
		zus_t soll;
		zus_t stored;
	} leds[6][16];
	//uint8_t fbf_leds[LED_FAT_Anz];			// LED-Zustand FBF
	//uint8_t fat_leds[LED_FBF_Anz];			// LED-Zustand FAT
};
extern struct ft_states ft;


extern void SIT_Input1(uint8_t OnOff);
extern void SIT_Input2(uint8_t OnOff);



#endif

