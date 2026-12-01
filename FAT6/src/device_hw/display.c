/*
 *  FILE        : display.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/
#include "init.h"
#include <string.h>

#include <r_gpio_rx_if.h>


//Hardware
#include "display.h"

//shared
#include "seriell.h"

short HD_InstRe()								// Read Instruction Register
{
	short data = 0;

	R_GPIO_PortDirectionSet(GPIO_PORT_5, GPIO_DIRECTION_INPUT, 0xff);	// Data Direction Register 0 ==> Lesen
	R_GPIO_PinControl(GPIO_PORT_5_PIN_0, GPIO_CMD_IN_PULL_UP_ENABLE);	// Pullup Widerstaende ein
	R_GPIO_PinControl(GPIO_PORT_5_PIN_1, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_2, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_3, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_4, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_5, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_6, GPIO_CMD_IN_PULL_UP_ENABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_7, GPIO_CMD_IN_PULL_UP_ENABLE);

	R_GPIO_PinWrite(GPIO_PORT_8_PIN_6, GPIO_LEVEL_LOW);					// BIT 3 ==> 0 ==> A0=0 Instruction
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_4, GPIO_LEVEL_HIGH);				// BIT 0 ==> 1 ==> Read write /RD  schreiben

	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_HIGH);				// cs chip select

	LCD_Delay;
	data = R_GPIO_PortRead(GPIO_PORT_5);								// daten lesen

	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_LOW);					// cs ende
	LCD_Delay;

	R_GPIO_PinControl(GPIO_PORT_5_PIN_0, GPIO_CMD_IN_PULL_UP_DISABLE);	// Pullup Widerstaende aus
	R_GPIO_PinControl(GPIO_PORT_5_PIN_1, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_2, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_3, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_4, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_5, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_6, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PinControl(GPIO_PORT_5_PIN_7, GPIO_CMD_IN_PULL_UP_DISABLE);
	R_GPIO_PortDirectionSet(GPIO_PORT_5, GPIO_DIRECTION_OUTPUT, 0xff);	// Data Direction Register 1 ==> Schreiben
	return data;
}

void HD_Wait_Init()
{
	short i = 0;        						// Abbruchbedingung
	short r = 0;

	short MaxWait = 400;	// 600 120
	r = HD_InstRe();

  while((r & LCD_BUSY) && (i < MaxWait))		// BIT8 ==>  Busy Flag = 1: Internal Operation
	{											// Busy Flag = 0: Ready for Instruction
		r = HD_InstRe();
		i++;                					// Abbruch Bedingung z.B. wenn Display fehlt oder defekt ist
	}

}

void HD_Wait()
{
	short i = 0;        						// Abbruchbedingung
	short r = 0;

	short MaxWait = 120;	// 120
	r = HD_InstRe();

  while((r & LCD_BUSY) && (i < MaxWait))		// BIT8 ==>  Busy Flag = 1: Internal Operation
	{											// Busy Flag = 0: Ready for Instruction
		r = HD_InstRe();
		i++;                					// Abbruch Bedingung z.B. wenn Display fehlt oder defekt ist
	}

}

void HD_InstWr(unsigned char data)
{
	HD_Wait(); HD_Wait(); HD_Wait();
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_6, GPIO_LEVEL_LOW);		// A0=0 Instruction
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_4, GPIO_LEVEL_LOW);		// write /RD schreiben
	R_GPIO_PortWrite(GPIO_PORT_5, data);					// data
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_HIGH);	// cs chip select
	LCD_Delay;
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_LOW);		// cs ende
}

void HD_DataWr(unsigned char data)
{
	HD_Wait(); HD_Wait();
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_6, GPIO_LEVEL_HIGH);	//	A0=1 Data
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_4, GPIO_LEVEL_LOW);		// 	write/RD  schreiben
	R_GPIO_PortWrite(GPIO_PORT_5, data);					//  data
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_HIGH);	// 	cs chip select
	LCD_Delay;
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_LOW);		//  cs ende
}

void HD_ClrScr(void)
{
	HD_Wait();
	HD_InstWr(displayClear);
	HD_Wait();
}

void HD_GotoXY(unsigned char row, unsigned char col)
{
  switch(row)
    {
      case 0  : HD_InstWr(0x80+col);  break;
      case 1  : HD_InstWr(0xc0+col);  break;
      case 2  : HD_InstWr(0x94+col);  break;
      case 3  : HD_InstWr(0xd4+col);  break;
    }
}

void HD_WriteChar(unsigned char data)
{
  switch (data)
    {
						//case 'Ä'   : HD_DataWr(0xe1); break;
      case 0xe4  : HD_DataWr(0xe1); break;
      case 0x8e  : HD_DataWr(0xe1); break;
      case 0xc4  : HD_DataWr(0xe1); break;
      case 0x84  : HD_DataWr(0xe1); break;
      case 0x5b  : HD_DataWr(0xe1); break;    // nur effeff
      case 0x7b  : HD_DataWr(0xe1); break;    // nur effeff

						//case 'Ö'   : HD_DataWr(0xef); break;
      case 0xef  : HD_DataWr(0xef); break;
      case 0x99  : HD_DataWr(0xef); break;
      case 0xd6  : HD_DataWr(0xef); break;
      case 0xf6  : HD_DataWr(0xef); break;
      case 0x94  : HD_DataWr(0xef); break;
      case 0x5c  : HD_DataWr(0xef); break;		// nur effeff
      case 0x7c  : HD_DataWr(0xef); break;   	// nur effeff

						//case 'Ü'   : HD_DataWr(0xf5); break;
      case 0xf5  : HD_DataWr(0xf5); break;
      case 0x9a  : HD_DataWr(0xf5); break;
      case 0xdc  : HD_DataWr(0xf5); break;
      case 0xfc  : HD_DataWr(0xf5); break;
      case 0x5d  : HD_DataWr(0xf5); break;    // nur effeff
      case 0x7d  : HD_DataWr(0xf5); break;    // nur effeff
      case 0x81  : HD_DataWr(0xf5); break;

      // case 'ß'   : HD_DataWr(0xe2); break;
      // case 0xdf  : HD_DataWr(0xe2); break;    // DF => ß aus SYSCON 0xdf -> temp Celsius Zeichen
      case 0xe0  : HD_DataWr(0xe2); break;
      case 0x7e  : HD_DataWr(0xe2); break;    // nur effeff
#ifdef BMZ_Flex
			case 0xe1  : HD_DataWr(0xe2); break;		// flex ß
#endif
      case 0x0b  : HD_DataWr(0x20); break;
//---------------------------------------- France
      case 0x82	: HD_DataWr(0x65); break;
      case 0x85	: HD_DataWr(0x61); break;
      case 0x8a	: HD_DataWr(0x65); break;
      case 0x83	: HD_DataWr(0x61); break;
//----------------------------------------
      default   : HD_DataWr(data);
    }
}

void HD_Write(char *s)
{
	while(*s)
	{
	  HD_WriteChar(*s++);
	}
}

void HD_WriteXY(unsigned char row, unsigned char col,char *s)
{
	HD_GotoXY(row,col);
	HD_Write(s);
}

void HD_Init(void)
{
	HD_Wait_Init();
	HD_InstWr(displaySetPara);
	HD_Wait_Init();  HD_InstWr(display_off);
	HD_Wait_Init();  HD_ClrScr();
	HD_Wait_Init();  HD_InstWr(display_on);
	HD_Wait_Init();  HD_InstWr(entry_mode);
}

void DispClrScr(void)
{
	HD_ClrScr();
}

void DispCursSet(unsigned char row, unsigned char col)
{
	HD_GotoXY(row,col);
}

void InitDisp(void)
{
	HD_Init();
}

void DispClrLines(unsigned char from, unsigned char to) {
	for (unsigned char i = from; i <= to; i++)
		DispClrLine(i);
}

void DispClrLine(unsigned char line)
{
#ifdef deviceFAT6//SH240117
	if(line>3)return;
#else
	if(line>7)return;
#endif
	HD_WriteXY(line, 0, "                    ");
}

void DispChar(unsigned char data)
{
	HD_WriteChar(data);
}

void DispString(unsigned char row, unsigned char col,char *s)
{
#ifdef deviceFAT6//SH240117
	if(row>3)return;
#else
	if(row>7)return;
#endif
	if ((strlen(s)+col) > 20)
		s[20-col] = 0;
//	printDbgLevel(DebugAlways, "Zeile",s);
	HD_WriteXY(row, col, s);
}

void DispLight(unsigned char on)
{
	if(on == 1)
		R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_HIGH);
	else
		R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);
}

void SetContrastDefault() {}  //DM230901 Dummy gibt es bei diesem Display nicht






