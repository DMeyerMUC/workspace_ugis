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

#include "stdint.h"
#include "stdbool.h"

#include "init.h"
#include "anzeige.h"

/*! Enum zum uebergeben an \see DispDividingLine, um eine durchgezogene oder eine geteilte Linie zu zeichnen */
enum dividing_line_type {
	DIVIDING_LINE_CONSTANT,		/*!< durchgezogene Linie (3 Pixel) */
	DIVIDING_LINE_SPLIT,			/*!< geteilte Linie (1 Pixel oben, 1 Pixel frei, 1 Pixel unten) */
};



                                //	0d->cursor on,blink on
#define 	CONTRASTDEFAULT 0x0111 	//default ContrastValue(groesser = heller)
//0x00FF Mittelwert Module mit hellem/duklem Display
//0x00FF normale helle Displays optimal			(Grenzen:0x0EF...0x012F) groesser = heller
//0x00E7 inverses dunkles Display optimal 	(Grenzen:0x0D1...0x00FD) groesser = dunkler
#define CONTRAST_MAX 0x012F		//ganz dunkel (dunkler=PfeilRunter) 	//HW:max 18V=0b101101000=0x0168
#define CONTRAST_MIN 0x00C5		//ganz hell   (heller=PfeilHoch)		//HW:min  7V=0b001010101=0x0055

extern const unsigned char font_10x16[256][16];


extern uint8_t czech_unicode_to_hex(uint16_t unicode_idx);

extern void InitDisp(void);

#ifdef VERBOSE_DEBUG_ANZEIGE

	void DispClrLines_Dbg(unsigned char line_from, unsigned char line_to, const char *funcname, const int line);
#define DispClrLines(line_from, line_to) DispClrLines_Dbg(line_from, line_to, __func__, __LINE__)

	void DispClrLine_Dbg(unsigned char line, const char *funcname, const int call_line);
#define DispClrLine(line) DispClrLine_Dbg(line, __func__, __LINE__)

	void DispClrScr_Dbg(const char *funcname, const int line);
#define DispClrScr(void) DispClrScr_Dbg(__func__, __LINE__)

	void DispBlackScr_Dbg(const char *funcname, const int line);
#define DispBlackScr(void) DispBlackScr_Dbg(__func__, __LINE__)

#else

	extern void DispClrLines(unsigned char line_from, unsigned char line_to);
	extern void DispClrLine(unsigned char line);
	extern void DispClrScr(void);
	extern void DispBlackScr(void);

#endif


extern void DispString(unsigned char row, unsigned char col,char *s);
extern void DispDividingLine(uint8_t row, enum dividing_line_type type);

extern void SPI_Init(void);
extern void Display_Test(void);
extern void SetContrast(uint16_t Value);//Contrast 0x0055<Value<0x0168
extern void SetContrastDefault();				//DM230831
extern void OnTimerContrast(void);//Timeout Contrastregelung
extern void Contrast(scroll_t direction);

#endif /* DEVICE_HW_DISPLAY_H_ */

