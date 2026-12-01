/*
 *  FILE        : seriell.h
 *	DATE        : Fri, Apr 20, 2018
 *	DESCRIPTION : Seriell
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
 * DM230412  Programm bleibt haengen, bei DEBUG Ausgaben auf COM7 wenn COM7 nicht initialisiert
 *
 *
*/


#ifndef DEVICE_HW_SERIELL_H_
#define DEVICE_HW_SERIELL_H_

#include <r_sci_rx_if.h>

// Buffer Size #define SCI_CFG_CH0_RX_BUFSIZ   (80)

typedef enum {paNone,paEven,paOdd} TParity;
typedef enum {db7,db8} TDataBits;
typedef enum {sb1,sb2} TStopBits;

typedef enum
{
	br300			= (uint32_t) 300,
	br600			=	(uint32_t) 600,
	br1200		=	(uint32_t) 1200,
	br2400		=	(uint32_t) 2400,
	br4800		=	(uint32_t) 4800,
	br9600		=	(uint32_t) 9600,
	br19200		=	(uint32_t) 19200,
	br38400		=	(uint32_t) 38400,
	br56000		=	(uint32_t) 56000,
	br57600		=	(uint32_t) 57600,
	br115200	=	(uint32_t) 115200,
	br230400	=	(uint32_t) 230400,
	br256000	=	(uint32_t) 256000,
	br345600	= (uint32_t) 345600
 } baud_t;

typedef enum        // für alte routinen
{
    COM0 	=	SCI_CH0,		// BMZ 1
    COM1	=	SCI_CH1,		// USB DIAGNOSE
    COM2	=	SCI_CH2,		// BMZ 2
		COM3	= SCI_CH3,		// BT
    COM4	= SCI_CH4,		// RED BUS 1
    COM5	=	SCI_CH5,		// RED BUS 2
    COM6	=	SCI_CH6,		// LAN
    COM7	=	SCI_CH7,		// ESPA
    COM9	=	SCI_CH9,		// FBF Interface, Bedienfront
    COM11	=	SCI_CH11,		// uLCD35
    COM12	=	SCI_CH12,		// Bluetooth, SDcard
		COM_CAN		= 0xFF		//SH230112 hinzu Daitem

} com_t;

extern com_t COM_DBG;			// Debug Schnittstelle
extern com_t COM_TRACE;		// Trace Schnittstelle
extern com_t COM_SYSCON;	// SysconPro Schnittstelle
extern com_t COM_BT; 			// Bluetooth Schnittstelle

struct rx_buffer {
	uint8_t bytes[467];
	uint16_t idx;
};

typedef enum TraceDirection {
	SM42BMZ = 'A',
	BMZ2SM4 = 'B'
} t_TraceDirection;

extern uint8_t dbgInit;
extern uint8_t Com7_DbgActive;  //DM230412  Programm bleibt haengen, bei DEBUG Ausgaben auf COM7 wenn COM7 nicht initialisiert

extern sci_cfg_t config_sci;
extern sci_hdl_t SCI_CH_0_handle, SCI_CH_1_handle, SCI_CH_2_handle,SCI_CH_3_handle, SCI_CH_4_handle, SCI_CH_5_handle,
				 SCI_CH_6_handle, SCI_CH_7_handle, SCI_CH_9_handle, SCI_CH_11_handle, SCI_CH_12_handle,
         SCI_ESPA_handle;  //DM210614 ESPA Handle
extern sci_err_t err;
extern unsigned char c0, c1, c2, c4, c5, c6, c7, c9, c11, c12;

//extern void InitCom(sci_ch_t chanel, baud_t baud, uint8_t paOn, uint8_t pa, uint8_t db, uint8_t sb);
extern void InitCom(com_t chanel, baud_t br, TParity pa, TDataBits db, TStopBits sb);
extern void SetBaudRate(com_t myCom, uint32_t bRate);
extern void SetCom0_termination(void);//SH221118 Terminierung schalten
extern void SCI_CH0_callback(void *p_args);
extern void SCI_CH1_callback(void *P_args);
extern void SCI_CH2_callback(void *p_args);
extern void SCI_CH3_callback(void *p_args);
extern void SCI_CH4_callback(void *p_args);
extern void SCI_CH5_callback(void *p_args);
extern void SCI_CH6_callback(void *p_args);
extern void SCI_CH7_callback(void *p_args);
extern void SCI_CH9_callback(void *p_args);
extern void SCI_CH11_callback(void *p_args);
extern void SCI_CH12_callback(void *p_args);

extern void CommTxChar(com_t com, uint8_t c);
extern void CommTxShort(com_t com, uint16_t s);//SH240926																												 
extern void CommTxString(com_t com, char *str);
extern void CommTxArr(com_t com, uint8_t Arr[], uint16_t Len);

#endif /* DEVICE_HW_SERIELL_H_ */
