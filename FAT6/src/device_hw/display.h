/*
 *  FILE        : display.h
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef DEVICE_HW_DISPLAY_H_
#define DEVICE_HW_DISPLAY_H_

#include <stdint.h>


// HD44780 ist ein Steuer-IC für Textdisplays (siehe LCD).
// Praktisch alle Textdisplays werden mit diesem oder
// einem kompatiblen Controller (z.B. KS0066) angesteuert.

#define   displaySetPara	0x38    //	Display Parameter setzen 8 Bit,2 Zeilen 5x7 Font
#define   displayClear	 	0x01    //	Clear Display
#define   display_off   0x08    //	Display off
#define   display_on    0x0c    //	0c->cursor off,blink off

#define   LCD_BUSY 			0x80    		//	Clear Display
#define   LCD_Delay {short i; for(i=0;i<18;i++);}   // 10
                                //	0d->cursor on,blink on
#define   entry_mode    0x06    //	entry mode set increment
#define   maxcols       20      //	Anzahl Spalten
#define   maxrows       4       //	Anzahl Zeilen

extern void HD_ClrScr(void);
extern void HD_Write(char *s);
extern void HD_GotoXY(unsigned char row, unsigned char col);
extern void HD_WriteXY(unsigned char row, unsigned char col,char *s);

extern void DispWait(void);
extern void DispInstWr(unsigned char data);
extern void DispDataWr(unsigned char data);
extern void DispClrScr(void);
extern void InitDisp(void);
extern void DispChar(unsigned char data);
extern void DispCursSet(unsigned char row, unsigned char col);
extern void DispClrLine(unsigned char line);
extern void DispClrLines(unsigned char from, unsigned char to);
extern void DispString(unsigned char row, unsigned char col,char *s);
extern void DispLight(unsigned char on);
extern void SetContrastDefault();  //DM230901 Dummy gibt es bei diesem Display nicht

#endif /* DEVICE_HW_DISPLAY_H_ */
