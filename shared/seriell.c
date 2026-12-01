/*
 *  FILE        : seriell.c
 *	DATE        : Fri, Apr 20, 2018
 *	DESCRIPTION : Seriell
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
 *  DM210614 ESPA Handle Serieller Empfang
 *  DM210414 Seriell.c und seriell.h aus device_hw Verzeichnisen entfernt und zentral nach shared versetzt
 *  DM210622 SM4 Slave  RedBus Ports standen nicht auf Empfang
 *  SH221118 SetCom0_termination() hinzu
 */
#include <string.h>
#include <r_gpio_rx_if.h>
#include <r_mpc_rx_if.h>

#include "init.h"

//device_hw
#include "display.h"
#include "hardware.h"
#include "syscon.h"//zugriff deviceConfig->...
//shared
#include "seriell.h"
#include "if_mobileF.h"
#include "if_espa.h"
#ifndef deviceFAT6
#include "frontend.h"
#endif
#include "utils.h"
#if defined(deviceSM4) || defined(deviceSM4_1a)
#include "../device_hw/measurements/sm4_pin_config.h"
#endif
#ifdef BMZ_TycoRBUS
	#include "BMZ_TycoRBUS.h"
#endif
#ifdef BMZ_FC20
	#include "BMZ_FC20.h"
#endif


#define CH_0_STR_TEST "\nSCI_CH0 COM0 BMZ PORT 1 \n"
#define CH_1_STR_TEST "\nSCI_CH1 COM1 Syscon PORT \n"
#define CH_2_STR_TEST "\nSCI_CH2 COM2 BMZ PORT 2 \n"
#define CH_3_STR_TEST "\nBT SCI_CH3\n"
#define CH_4_STR_TEST "\nSCI_CH4 COM4 RED BUS 1\n"
#define CH_5_STR_TEST "\nSCI_CH5 COM5 RED BUS 2 \n"
#define CH_6_STR_TEST "AT&V\r"
#define CH_7_STR_TEST "\nSCI_CH7 COM7 ESPA PORT\n"
#define CH_9_STR_TEST "\n   \n"
#define CH_11_STR_TEST "\n  \n"
#define CH_12_STR_TEST "\n  \n"

#ifdef BMZ_FC20
	struct rx_buffer fc20_rx_buffer = { {0}, 0 };
#endif


sci_cfg_t config_sci;
sci_hdl_t SCI_CH_0_handle, SCI_CH_1_handle, SCI_CH_2_handle, SCI_CH_3_handle, SCI_CH_4_handle, SCI_CH_5_handle,
SCI_CH_6_handle, SCI_CH_7_handle, SCI_CH_9_handle, SCI_CH_11_handle, SCI_CH_12_handle;
sci_err_t err;
mpc_config_t config_mpc;
unsigned char c0=0, c1=0, c2=0, c3=0, c4=0, c5=0, c6=0, c7=0, c9=0, c11=0, c12=0;

uint8_t dbgInit = 0;
uint8_t Com7_DbgActive = false;

com_t COM_DBG =	COM1; 		// Debug Schnittstelle
com_t COM_TRACE =	COM1;		// Trace Schnittstelle
com_t COM_SYSCON = COM1;	// SysconPro Schnittstelle
com_t COM_BT = COM3;				// Bluetooth Schnittstelle

/*
 * Parameter:	InitCom
 * chanel 	:	SCI_CH0, SCI_CH1, SCI_CH2, SCI_CH4, SCI_CH5, SCi_CH6, SCH_CH7, SCI_CH9, SCI_CH11, SCI_CH12
 * baud		:	br600, br1200, ...., br115200
 * paOn		:	SCI_PARITY_ON, SCI_PARITY_OFF
 * pa		:	SCI_ODD_PARITY, SCI_EVEN_PARITY
 * db		:	SCI_DATA_7BIT, SCI_DATA_8BIT
 * sb		:	SCI_STOPBITS_1, SCI_STOPBITS_2
 */
void InitCom(com_t chanel, baud_t br, TParity pa, TDataBits db, TStopBits sb)
{
	config_sci.async.baud_rate 		= br;
	config_sci.async.clk_src 			= SCI_CLK_INT;

	if (dbgInit == 1) printDbgLevelInt(DebugAlways, "Port ",chanel,2);

	if (db == db7) {
		config_sci.async.data_size 		= SCI_DATA_7BIT;
		if (dbgInit == 1) printDbgLevel(DebugAlways, "Databits ","7");
	} else {
		config_sci.async.data_size 		= SCI_DATA_8BIT;
	}
	if (pa == paNone) {
		config_sci.async.parity_en 		= SCI_PARITY_OFF;
	} else {
		if (dbgInit == 1) printDbgLevel(DebugAlways, "Parity ","ON");
		config_sci.async.parity_en 		= SCI_PARITY_ON;
	}
	if (pa == paOdd) {
		config_sci.async.parity_type	= SCI_ODD_PARITY;
	} else {
		if (dbgInit == 1) printDbgLevel(DebugAlways, "Parity ","EVEN");
		config_sci.async.parity_type	= SCI_EVEN_PARITY;
	}
	if (sb == sb2) {
		config_sci.async.stop_bits		= SCI_STOPBITS_2;
		if (dbgInit == 1) printDbgLevel(DebugAlways, "StoppBits ","2");
	} else {
		config_sci.async.stop_bits		= SCI_STOPBITS_1;
	}

	config_sci.async.int_priority	= 15;	 		//old value 8	// 1=lowest, 15=highest

	config_mpc.analog_enable 	= false;
	config_mpc.irq_enable 		= false;

	if(chanel == SCI_CH12)
		config_mpc.pin_function 	= 0xC;				// Pin for SCI (SCI_CH12) 0x0C
	else
		config_mpc.pin_function 	= 0xA;				// sonst 0x0A

	switch(chanel)
	{
	case	SCI_CH0		:		// BMZ 1
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);										// Use BSP function to unlock the MPC register.
		R_GPIO_PinWrite(GPIO_PORT_2_PIN_0, GPIO_LEVEL_LOW);										// Set P20 TxD state low (power-up default)
		R_MPC_Write(GPIO_PORT_2_PIN_0, &config_mpc);													// Assign P20 to TXD0 function
		R_MPC_Write(GPIO_PORT_2_PIN_1, &config_mpc);													// Assign P21 to RXD0 function
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);											// Re-lock the MPC register

		R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_0, GPIO_DIRECTION_OUTPUT );		//tx Set P20 direction to output (for use as TXD)
		R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_1, GPIO_DIRECTION_INPUT );		//rx Set P21 direction to input (for use as RXD)
		R_GPIO_PinControl(GPIO_PORT_2_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);	// Set P20 mode to peripheral operation
		R_GPIO_PinControl(GPIO_PORT_2_PIN_1, GPIO_CMD_ASSIGN_TO_PERIPHERAL);	// Set P21 mode to peripheral operation

		err = R_SCI_Open(SCI_CH0, SCI_MODE_ASYNC, &config_sci, SCI_CH0_callback, &SCI_CH_0_handle);	// Open Chanel
		// R_SCI_Control(SCI_CH_0_handle, SCI_CMD_EN_NOISE_CANCEL, NULL);
		R_SCI_Control(SCI_CH_0_handle, SCI_CMD_EN_TEI, NULL);									// Enable Transmit End Interrupt

		//CommTxString(COM0, CH_0_STR_TEST);																		// Send Test String
		EN_0_DR(tRECEIVE);																									// Enable HD receive

		//DxEN(Port33) als GPIO -> LOW oder Hi??  wiso in BT gesetzt###??
		//R_GPIO_PinControl(GPIO_PORT_2_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);	// Set P20 mode to peripheral operation
		//R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_0, GPIO_DIRECTION_OUTPUT );		//tx Set P20 direction to output (for use as TXD)
		//R_GPIO_PinWrite(GPIO_PORT_2_PIN_0, GPIO_LEVEL_LOW);		//TXD0 / DY    		HI->5V nio
		//R_GPIO_PinWrite(GPIO_PORT_2_PIN_1, GPIO_LEVEL_HIGH);	//RXD0 / RA
		//R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);		//TE485			1=Termination enabled
		//R_GPIO_PinWrite(GPIO_PORT_8_PIN_3, GPIO_LEVEL_HIGH);	//485/232		0=232|1=485
		//R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_HIGH);	//RxEN			1=receiver enabled
		//R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);		//DxEN 			1=driver enabled(232&485)
		//R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);		//H/F 			1=Hlaf duplex 485(232 no effect)
		//R_GPIO_PinWrite(GPIO_PORT_2_PIN_3, GPIO_LEVEL_HIGH);	//RTS0 / DZ

		if(deviceConfig->cBmzArg1 & 0x02)//SH240801 nur mithören Mode für Dato(Webacc wenn SCI an BMZ belegt
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);		//DxEN 			1=driver enabled(232&485)
		break;

#ifdef deviceFAT6

	case	SCI_CH1		:		// USB DIAG (SM4 Prototyp1 andere Pins=kein Flash)
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_F_PIN_0, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_F_PIN_0, &config_mpc);
		R_MPC_Write(GPIO_PORT_F_PIN_2, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_F_PIN_0, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_F_PIN_2, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_F_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_F_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH1, SCI_MODE_ASYNC, &config_sci, SCI_CH1_callback, &SCI_CH_1_handle);

		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_NOISE_CANCEL, NULL);
		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_TEI, NULL);

		//			CommTxString(COM1, CH_1_STR_TEST);
		break;

	case	SCI_CH2		:		// BMZ 2
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_3, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_1_PIN_3, &config_mpc);
		R_MPC_Write(GPIO_PORT_1_PIN_2, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_3, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_2, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_1_PIN_3, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_1_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH2, SCI_MODE_ASYNC, &config_sci, SCI_CH2_callback, &SCI_CH_2_handle);
		R_SCI_Control(SCI_CH_2_handle, SCI_CMD_EN_TEI, NULL);

		//CommTxString(COM2, CH_2_STR_TEST);
		EN_2_DR(tRECEIVE);
		break;
		//COM3: SM4: BT
	case	SCI_CH3		:		// BT
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_7, GPIO_LEVEL_LOW);//TX
		R_MPC_Write(GPIO_PORT_1_PIN_7, &config_mpc);//TX
		R_MPC_Write(GPIO_PORT_2_PIN_5, &config_mpc);//RX
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_7, GPIO_DIRECTION_OUTPUT );//TX
		R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_5, GPIO_DIRECTION_INPUT );//RX
		R_GPIO_PinControl(GPIO_PORT_1_PIN_7, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//TX
		R_GPIO_PinControl(GPIO_PORT_2_PIN_5, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//RX

		err = R_SCI_Open(SCI_CH3, SCI_MODE_ASYNC, &config_sci, SCI_CH3_callback, &SCI_CH_3_handle);
		CommTxString(COM3, CH_3_STR_TEST);
		break;

#elif defined(deviceSM4_1a)	//1.Prototyp andere Pins

	case	SCI_CH1		:		// USB DIAG (SM4 Prototyp1 andere Pins=kein Flash)
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_6, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_1_PIN_6, &config_mpc);
		R_MPC_Write(GPIO_PORT_1_PIN_5, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_6, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_5, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_1_PIN_6, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_1_PIN_5, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH1, SCI_MODE_ASYNC, &config_sci, SCI_CH1_callback, &SCI_CH_1_handle);

		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_NOISE_CANCEL, NULL);
		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_TEI, NULL);

		//			CommTxString(COM1, CH_1_STR_TEST);
		break;

	case	SCI_CH2		:		// BMZ 2 SM4
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_5_PIN_0, GPIO_LEVEL_LOW);//tx
		R_MPC_Write(GPIO_PORT_5_PIN_0, &config_mpc);//tx 50
		R_MPC_Write(GPIO_PORT_5_PIN_2, &config_mpc);//tx 52
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_5_PIN_0, GPIO_DIRECTION_OUTPUT );//tx
		R_GPIO_PinDirectionSet(GPIO_PORT_5_PIN_2, GPIO_DIRECTION_INPUT );//rx
		R_GPIO_PinControl(GPIO_PORT_5_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//tx
		R_GPIO_PinControl(GPIO_PORT_5_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//tx

		err = R_SCI_Open(SCI_CH2, SCI_MODE_ASYNC, &config_sci, SCI_CH2_callback, &SCI_CH_2_handle);
		R_SCI_Control(SCI_CH_2_handle, SCI_CMD_EN_TEI, NULL);

		//	CommTxString(COM2, CH_2_STR_TEST);
		EN_2_DR(tRECEIVE);
		break;


		//COM3: SM4: BT
	case	SCI_CH3		:		// BT
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_7, GPIO_LEVEL_LOW);//TX
		R_MPC_Write(GPIO_PORT_1_PIN_7, &config_mpc);//TX
		R_MPC_Write(GPIO_PORT_2_PIN_5, &config_mpc);//RX
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_7, GPIO_DIRECTION_OUTPUT );//TX
		R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_5, GPIO_DIRECTION_INPUT );//RX
		R_GPIO_PinControl(GPIO_PORT_1_PIN_7, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//TX
		R_GPIO_PinControl(GPIO_PORT_2_PIN_5, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//RX

		err = R_SCI_Open(SCI_CH3, SCI_MODE_ASYNC, &config_sci, SCI_CH3_callback, &SCI_CH_3_handle);
		CommTxString(COM3, CH_3_STR_TEST);
		break;
#elif defined(deviceSM4) //2.Prototyp HW-Rev. 1b, 1c

	case	SCI_CH1		:		// USB DIAG (SM4 Prototyp1 andere Pins=kein Flash) HWVer. 1b anders! SH200929
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_F_PIN_0, GPIO_LEVEL_LOW);//tx
		R_MPC_Write(GPIO_PORT_F_PIN_0, &config_mpc);//tx
		R_MPC_Write(GPIO_PORT_F_PIN_2, &config_mpc);//rx
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_F_PIN_0, GPIO_DIRECTION_OUTPUT );//tx
		R_GPIO_PinDirectionSet(GPIO_PORT_F_PIN_2, GPIO_DIRECTION_INPUT );//rx
		R_GPIO_PinControl(GPIO_PORT_F_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//tx
		R_GPIO_PinControl(GPIO_PORT_F_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//rx

		err = R_SCI_Open(SCI_CH1, SCI_MODE_ASYNC, &config_sci, SCI_CH1_callback, &SCI_CH_1_handle);

		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_NOISE_CANCEL, NULL);
		//R_SCI_Control(SCI_CH_1_handle, SCI_CMD_EN_TEI, NULL);

//		CommTxString(COM1, CH_1_STR_TEST);
		break;

	case	SCI_CH2		:		// BMZ 2 SM4
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_5_PIN_0, GPIO_LEVEL_LOW);//TX
		R_MPC_Write(GPIO_PORT_5_PIN_0, &config_mpc);//tx 50
		R_MPC_Write(GPIO_PORT_5_PIN_2, &config_mpc);//rx 52
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_5_PIN_0, GPIO_DIRECTION_OUTPUT );//tx
		R_GPIO_PinDirectionSet(GPIO_PORT_5_PIN_2, GPIO_DIRECTION_INPUT );//rx
		R_GPIO_PinControl(GPIO_PORT_5_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//tx
		R_GPIO_PinControl(GPIO_PORT_5_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//rx

		err = R_SCI_Open(SCI_CH2, SCI_MODE_ASYNC, &config_sci, SCI_CH2_callback, &SCI_CH_2_handle);
		R_SCI_Control(SCI_CH_2_handle, SCI_CMD_EN_TEI, NULL);

		//CommTxString(COM2, CH_2_STR_TEST);
		EN_2_DR(tRECEIVE); //81
		break;


		//COM3: SM4: BT HWVer. 1b RX anders SH200929
	case	SCI_CH3		:		// BT
	    config_mpc.pin_function = 0x0B;                     //AN240712 Um die Schnitstelle für Seriell Rx/Tx einzustellen
	    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
        R_GPIO_PinWrite(GPIO_PORT_1_PIN_7, GPIO_LEVEL_LOW);//TX
        R_MPC_Write(GPIO_PORT_1_PIN_7, &config_mpc);//TX
        R_MPC_Write(GPIO_PORT_1_PIN_6, &config_mpc);//RX
        R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

        R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_7, GPIO_DIRECTION_OUTPUT );//TX
        R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_6, GPIO_DIRECTION_INPUT );//RX
        R_GPIO_PinControl(GPIO_PORT_1_PIN_7, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//TX
        R_GPIO_PinControl(GPIO_PORT_1_PIN_6, GPIO_CMD_ASSIGN_TO_PERIPHERAL);//RX

        err = R_SCI_Open(SCI_CH3, SCI_MODE_ASYNC, &config_sci, SCI_CH3_callback, &SCI_CH_3_handle);
        R_SCI_Control(BT_SCI_HANDLE, SCI_CMD_EN_TEI, NULL);
        R_SCI_Control(BT_SCI_HANDLE, SCI_CMD_TX_Q_FLUSH, NULL);
//				printDbgHex("DBG3502 InitCom 3 R_SCI_Open ",err);
		break;


#endif
	case	SCI_CH4		:		// RED BUS 1
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_B_PIN_1, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_B_PIN_1, &config_mpc);
		R_MPC_Write(GPIO_PORT_B_PIN_0, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_1, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_0, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_B_PIN_1, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_B_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH4, SCI_MODE_ASYNC, &config_sci, SCI_CH4_callback, &SCI_CH_4_handle);
		R_SCI_Control(SCI_CH_4_handle, SCI_CMD_EN_TEI, NULL);

		//			CommTxString(COM4, CH_4_STR_TEST);
		EN_4_DR(tRECEIVE);	//DM210622 SM4 Slave  UGISBus Ports standen nicht auf Empfang
		break;

	case	SCI_CH5		:		// RED BUS 2
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_A_PIN_4, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_A_PIN_4, &config_mpc);
		R_MPC_Write(GPIO_PORT_A_PIN_2, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_A_PIN_4, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_A_PIN_2, GPIO_DIRECTION_INPUT );//SH200929 war versehentl. 42 statt A2
		R_GPIO_PinControl(GPIO_PORT_A_PIN_4, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_A_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH5, SCI_MODE_ASYNC, &config_sci, SCI_CH5_callback, &SCI_CH_5_handle);
		R_SCI_Control(SCI_CH_5_handle, SCI_CMD_EN_TEI, NULL);

		//		CommTxString(COM5, CH_5_STR_TEST);
		EN_5_DR(tRECEIVE);		//DM210622 SM4 Slave  UGISBus Ports standen nicht auf Empfang
		break;

	case	SCI_CH6		:		// LAN Digi commect ME | SM4: ID-IC
	/*
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_0_PIN_0, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_0_PIN_0, &config_mpc);
		R_MPC_Write(GPIO_PORT_0_PIN_1, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_0_PIN_0, GPIO_DIRECTION_OUTPUT );//tx
		R_GPIO_PinDirectionSet(GPIO_PORT_0_PIN_1, GPIO_DIRECTION_INPUT );//rx
		R_GPIO_PinControl(GPIO_PORT_0_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_0_PIN_1, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH6, SCI_MODE_ASYNC, &config_sci, SCI_CH6_callback, &SCI_CH_6_handle);
		//CommTxChar(DEBUG, err + 0x30);
		R_GPIO_PinWrite(GPIO_PORT_0_PIN_2, GPIO_LEVEL_HIGH ); 	// LAN
		//CommTxString(COM6, CH_6_STR_TEST);
		break;

	*/
		config_mpc.pin_function = 0x0A;
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
    R_GPIO_PinWrite(GPIO_PORT_0_PIN_0, GPIO_LEVEL_LOW);
    R_MPC_Write(GPIO_PORT_0_PIN_0, &config_mpc);	
    R_MPC_Write(GPIO_PORT_0_PIN_1, &config_mpc);		
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

    R_SCI_Open(SCI_CH6, SCI_MODE_ASYNC, &config_sci, SCI_CH6_callback, &SCI_CH_6_handle);
    R_SCI_Control(SCI_CH_6_handle, SCI_CMD_EN_TEI, NULL);

    R_GPIO_PinControl(GPIO_PORT_0_PIN_0, GPIO_CMD_OUT_OPEN_DRAIN_N_CHAN);
    break;

	case	SCI_CH7		:		// ESPA
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_9_PIN_0, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_9_PIN_0, &config_mpc);
		R_MPC_Write(GPIO_PORT_9_PIN_2, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_9_PIN_0, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_9_PIN_2, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_9_PIN_0, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_9_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH7, SCI_MODE_ASYNC, &config_sci, SCI_CH7_callback, &SCI_CH_7_handle);
//    printDbgHex("DBG3504 InitCom 7 R_SCI_Open ",err);
		break;

		//case SCI_CH8: 	//SPI-Display / Bedienfront
		//86 PC2 /CsF	   

	case	SCI_CH9		:		// FBF, Bedienfront SM4: genauso aber erweitert
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_B_PIN_7, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_B_PIN_7, &config_mpc);
		R_MPC_Write(GPIO_PORT_B_PIN_6, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_7, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_6, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_B_PIN_7, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_B_PIN_6, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH9, SCI_MODE_ASYNC, &config_sci, SCI_CH9_callback, &SCI_CH_9_handle);
		//CommTxChar(DEBUG, err + 0x30);
		break;

		//COM10 I²C Sensor
		//80 P81 SCL
		//79 P82 SDA			
	case	SCI_CH11	:		// SM4: LAN/LTE
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_7_PIN_7, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_7_PIN_7, &config_mpc);
		R_MPC_Write(GPIO_PORT_7_PIN_6, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_7_PIN_7, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_7_PIN_6, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_7_PIN_7, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_7_PIN_6, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH11, SCI_MODE_ASYNC, &config_sci, SCI_CH11_callback, &SCI_CH_11_handle);
		//CommTxChar(DEBUG, err + 0x30);
		//DTR11 87 P75
		//DSR11 bzw FWUpdate Modem 82 PC4
		break;

	case	SCI_CH12	:		// Bluetooth | Front/Erweiterung
		R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
		R_GPIO_PinWrite(GPIO_PORT_E_PIN_1, GPIO_LEVEL_LOW);
		R_MPC_Write(GPIO_PORT_E_PIN_1, &config_mpc);
		R_MPC_Write(GPIO_PORT_E_PIN_2, &config_mpc);
		R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);

		R_GPIO_PinDirectionSet(GPIO_PORT_E_PIN_1, GPIO_DIRECTION_OUTPUT );
		R_GPIO_PinDirectionSet(GPIO_PORT_E_PIN_2, GPIO_DIRECTION_INPUT );
		R_GPIO_PinControl(GPIO_PORT_E_PIN_1, GPIO_CMD_ASSIGN_TO_PERIPHERAL);
		R_GPIO_PinControl(GPIO_PORT_E_PIN_2, GPIO_CMD_ASSIGN_TO_PERIPHERAL);

		err = R_SCI_Open(SCI_CH12, SCI_MODE_ASYNC, &config_sci, SCI_CH12_callback, &SCI_CH_12_handle);
		//CommTxChar(DEBUG, err + 0x30);
		break;

	default		:	break;
	}
}

void SetCom0_termination(void)//SH221118 Terminierung schalten
{
	if( sysconpro_config.BMZSchnittstelleRS485HD() || sysconpro_config.BMZSchnittstelleRS485VD() )//nur RS485 Terminierung schaltbar 	//SH221118
	{
		if (sysconpro_config.BMZSchnittstelleTerminierungAktiv())
		{
			R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_HIGH);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
			//printDbg("DBG4408 BMZ Schnittstelle ","Terminierung 120 Ohm");
		}
		else
		{
			R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
			//printDbg("DBG4408 BMZ Schnittstelle ","Keine Terminierung");
		}
	}
	else R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)//CAN/RS232 nicht schaltbar
}

void SCI_CH0_callback(void *p_args)//is called when the RXIn, ERIn interrupt occurs. Darf kein CommTx... rein!!!! sinst nur 2Zeichen o.ä.
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		// From RXI interrupt; received character data is in args->byte
#ifdef BMZ_TycoRBUS
		uint8_t nodata=0;
		BMZ_Komm(args->byte);
		R_SCI_Receive(SCI_CH_0_handle, &nodata,1);//sinnlos abholen sonst Buffer voll
#elif defined(BMZ_FC20)
		static uint8_t trashcan;
		static uint16_t telegram_length = 0;
		uint8_t c_cur_rx = args->byte;//Zeichen

/*
		//Zeichen->Buffer
		fc20_rx_buffer.bytes[fc20_rx_buffer.idx] = c_cur_rx;
		R_SCI_Receive(SCI_CH_0_handle, &trashcan, 1);  /

		// Telegramm muss immer mit 0x55 0xFF beginnen!
		if (fc20_rx_buffer.idx == 1) {
			if (fc20_rx_buffer.bytes[0] != 0x55 || fc20_rx_buffer.bytes[1] != 0xFF) {
				fc20_rx_buffer.idx = 0;
				return;
			}
		}
*/
		R_SCI_Receive(SCI_CH_0_handle, &trashcan, 1);// sinnlos abholen sonst Buffer voll
		if(fc20_rx_buffer.idx==0)//keine Aufzeichnung: warten auf {0x55, 0xFF}
		{
			if(c_cur_rx==0x55)//oder Zeichen aus trashcan nutzen?
				fc20_rx_buffer.bytes[fc20_rx_buffer.idx++]=c_cur_rx;//oder Zeichen aus trashcan nutzen?###
		}
		else//Aufzeichnung laeuft
		{
			fc20_rx_buffer.bytes[fc20_rx_buffer.idx++]=trashcan;//hier aus Trashcan? oder c_cur_rx###

			// An Index 5+6 steht die Laenge des Telegramms
			if (fc20_rx_buffer.idx == 7)
			{
				telegram_length = fc20_rx_buffer.bytes[6] + (fc20_rx_buffer.bytes[5] << 8);
				//tatsaechliche Laenge des Telegramms ist die gelesene Laenge + 8 Bytes Header + Pad + 2 Bytes Daten-CRC == gelesen + 11

				//ERROR: groesser als buffer(len=0 kann sein)
				if( telegram_length > (467-11) )//ERROR so lang gibts nicht - groesser als buffer
				{
					fc20_rx_buffer.idx = 0;
					telegram_length = 0;
					memset(fc20_rx_buffer.bytes,0,sizeof(fc20_rx_buffer.bytes));//SH260303
					//CommTxChar(COM1, 'A');//
				}
				//StatusMSG: {55 FF 80 01 00 00 00 B6 FF} -> Len==0
			}
			// Auswerten: tatsaechliche Laenge des Telegramms ist die gelesene Laenge + 8 Bytes Header + Pad + 2 Bytes Daten-CRC == gelesen + 11
			else if( fc20_rx_buffer.idx>8 &&(														//nix <9Zeichen
						 (fc20_rx_buffer.idx == telegram_length + 11)					//normale Datagramme telegram_length+11
					|| ( fc20_rx_buffer.idx==9 && telegram_length == 0) ))	// "55 FF 80 01 00 00 00 B6 FF" = Status mit telegram_length=0
				// && fc20_rx_buffer.bytes[fc20_rx_buffer.idx-1 == 0xFF)//Ende immer 0xFF
			{
				fc20_rx_buffer.idx--;//kompatibelmit FC20.c: sucht CRC bei .bytes[idx-2 - idx-1]
				ReadTelegram(&fc20_rx_buffer);//Verarbeitung in FC20.c
				fc20_rx_buffer.idx = 0;
				telegram_length = 0;
				return;
			}

			//ERROR: nach 0x55 fehlt 0xFF ->war kein Datagrammanfang
			else if(fc20_rx_buffer.idx==2 && fc20_rx_buffer.bytes[1] != 0xFF )
			{
				if(fc20_rx_buffer.bytes[1] == 0x55)//2.Zeichen Tatagrammanfang?
				{
					fc20_rx_buffer.bytes[0] = fc20_rx_buffer.bytes[1];//0x55
					fc20_rx_buffer.idx = 1;
				}
				else//ERROR nicht "55 FF..." nix verwertbares
				{
					fc20_rx_buffer.idx = 0;
					telegram_length = 0;
					memset(fc20_rx_buffer.bytes,0,sizeof(fc20_rx_buffer.bytes));//SH260303
				}
				//CommTxChar(COM1, 'C');//
				return;
			}
			//ERROR: weiterer Datagrammanfang in Datagramm erkannt
			else if(fc20_rx_buffer.idx>2 && fc20_rx_buffer.bytes[fc20_rx_buffer.idx-2]==0x55 && fc20_rx_buffer.bytes[fc20_rx_buffer.idx-1]==0xFF )
			{
				fc20_rx_buffer.bytes[0] = fc20_rx_buffer.bytes[fc20_rx_buffer.idx-2];//0x55
				fc20_rx_buffer.bytes[1] = fc20_rx_buffer.bytes[fc20_rx_buffer.idx-1];//0xFF
				fc20_rx_buffer.idx=2;
				//CommTxChar(COM1, 'D');//
				return;
			}
			//ERROR Ueber Ziel hinaus
			else if( (fc20_rx_buffer.idx > 7) &&(
					(fc20_rx_buffer.idx > (telegram_length + 11) ) ||				// >len
					(fc20_rx_buffer.idx >= sizeof(fc20_rx_buffer.bytes)) ) )//Bufferoverflow
			{
				fc20_rx_buffer.idx = 0;
				telegram_length = 0;
				memset(fc20_rx_buffer.bytes,0,sizeof(fc20_rx_buffer.bytes));//SH260303
				//CommTxChar(COM1, 'B');//
				return;
			}
		}
#else
		nop();
#endif

	}
	else if(args->event == SCI_EVT_TEI)
	{
		// from TEI interrupt; transmitter is idle
		// possibly disable external transceiver here
		EN_0_DR(tRECEIVE);
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		// From RXI interrupt; rx queue is full; 'lost' data is in args->byte
		// You will need to increase buffer size or reduce baud rate
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		// From receiver overflow error interrupt; error data is in args->byte
		// Error condition is cleared in calling interrupt routine
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		// From receiver framing error interrupt; error data is in args->byte
		// Error condition is cleared in calling interrupt routine
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		// From receiver parity error interrupt; error data is in args->byte
		// Error condition is cleared in calling interrupt routine
		nop();
	}
}

void SCI_CH1_callback(void *p_args)//is called when the RXIn, ERIn interrupt occurs.
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		//		CommTxString(COM1, "1EVT_RX\r");//2 zeichen das Empfangen
		nop();
	}
	else if(args->event == SCI_EVT_TEI)//Transmitter in idle
	{
		//EN_1_DR(tRECEIVE);
		//		CommTxString(COM1, "1EVT_TEI\r");
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		//	        	CommTxString(COM1, "1RXOV\r");
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		//	    		CommTxString(COM1, "1OvERR\r");
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		//	    			CommTxString(COM1, "1FrERR\r");
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		//	    				CommTxString(COM1, "1ParERR\r");
		nop();
	}
}

void SCI_CH2_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		EN_2_DR(tRECEIVE);
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH3_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		EN_3_DR(tRECEIVE);
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH4_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		EN_4_DR(tRECEIVE);
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH5_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		EN_5_DR(tRECEIVE);
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}


extern void OneWireCallback(uint8_t byte);
void SCI_CH6_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	//CommTxChar(DEBUG, args->event +0x30);

	if (args->event == SCI_EVT_RX_CHAR)
	{
		//nop();
#ifndef deviceFAT6
		OneWireCallback(args->byte);
#else
		nop();
#endif
	}
	else if(args->event == SCI_EVT_TEI)
	{
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH7_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH9_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH11_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

void SCI_CH12_callback(void *p_args)
{
	sci_cb_args_t   *args;
	args = (sci_cb_args_t *)p_args;

	// CommTxChar(DEBUG, args-> event);

	if (args->event == SCI_EVT_RX_CHAR)
	{
		nop();
	}
	else if(args->event == SCI_EVT_TEI)
	{
		nop();
	}
	else if (args->event == SCI_EVT_RXBUF_OVFL)
	{
		nop();
	}
	else if (args->event == SCI_EVT_OVFL_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_FRAMING_ERR)
	{
		nop();
	}
	else if (args->event == SCI_EVT_PARITY_ERR)
	{
		nop();
	}
}

//Senderoutinen nach DM
void CommTxChar(com_t com, uint8_t c)
{
	switch(com)
	{
	case	COM0	:

		if(sysconpro_config.NurDatenverkehrMitBMZAbhoeren())//SH240801 nur mithören Mode für Dato(Webacc wenn SCI an BMZ belegt
		{
			//DxEN(Port33) als GPIO -> LOW oder Hi??  wiso in BT gesetzt??
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);		//DxEN 			1=driver enabled(232&485)
			return;//TX-LED blinkt nicht
		}
		EN_0_DR(tSEND);
		while((SCI0.SSR.BYTE & 0x04) != 0x04);
		SCI0.TDR=c;
		SCI0.SSR.BYTE=0xc4;
		while((SCI0.SSR.BYTE & 0x04) != 0x04);
		EN_0_DR(tRECEIVE);//SH200508 hinzu

		if (traceLevel == TraceBMZ && COM_TRACE != COM0) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
		break;

	case	COM1	:
		while((SCI1.SSR.BYTE & 0x04) != 0x04);
		SCI1.TDR=c;
		SCI1.SSR.BYTE=0xc4;
		while((SCI1.SSR.BYTE & 0x04) != 0x04);
		break;

	case	COM2	:
		EN_2_DR(tSEND);
		while((SCI2.SSR.BYTE & 0x04) != 0x04);
		SCI2.TDR=c;
		SCI2.SSR.BYTE=0xc4;
		while((SCI2.SSR.BYTE & 0x04) != 0x04);
		EN_2_DR(tRECEIVE);//SH200508 hinzu
		break;
	case  COM3  :
	     while((SCI3.SSR.BYTE & 0x04) != 0x04);
	     SCI3.TDR=c;
	     SCI3.SSR.BYTE=0xc4;
	     while((SCI3.SSR.BYTE & 0x04) != 0x04);
	     break;

	case	COM4	:
		EN_4_DR(tSEND);
		while((SCI4.SSR.BYTE & 0x04) != 0x04);
		SCI4.TDR=c;
		SCI4.SSR.BYTE=0xc4;
		while((SCI4.SSR.BYTE & 0x04) != 0x04);
		EN_4_DR(tRECEIVE);//SH200508 hinzu

		if (traceLevel == TraceRED && COM_TRACE != COM4) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
		break;

	case	COM5	:
		EN_5_DR(tSEND);
		while((SCI5.SSR.BYTE & 0x04) != 0x04);
		SCI5.TDR=c;
		SCI5.SSR.BYTE=0xc4;
		while((SCI5.SSR.BYTE & 0x04) != 0x04);
		EN_5_DR(tRECEIVE);//SH200508 hinzu

		if (traceLevel == TraceRED && COM_TRACE != COM5) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
		break;

	case	COM6	:
		while((SCI6.SSR.BYTE & 0x04) != 0x04);
		SCI6.TDR=c;
		SCI6.SSR.BYTE=0xc4;
		while((SCI6.SSR.BYTE & 0x04) != 0x04);
		break;

	case	COM7	:
		while((SCI7.SSR.BYTE & 0x04) != 0x04);
		SCI7.TDR=c;
		SCI7.SSR.BYTE=0xc4;
		while((SCI7.SSR.BYTE & 0x04) != 0x04);
		if (traceLevel == TraceMobileF && COM7 == COM_mobileF && COM_TRACE != COM7) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		} else if (traceLevel == TraceESPA && COM7 == COM_ESPA && COM_TRACE != COM7) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
		break;

		//casse COM8 Display SPI				  
	case	COM9	:
		EN_9_DR(tSEND);//SH221202
		while((SCI9.SSR.BYTE & 0x04) != 0x04);
		SCI9.TDR=c;
		SCI9.SSR.BYTE=0xc4;
		while((SCI9.SSR.BYTE & 0x04) != 0x04);
		EN_9_DR(tRECEIVE);//SH221202 hinzu

		if (traceLevel == TraceFrontend && COM_TRACE != COM9) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
		break;

	case	COM11	:
		while((SCI11.SSR.BYTE & 0x04) != 0x04);
		SCI11.TDR=c;
		SCI11.SSR.BYTE=0xc4;
		while((SCI11.SSR.BYTE & 0x04) != 0x04);
#ifndef deviceFAT6//SH240506 bei FAT6 wirds kein mobileF geben
		if (traceLevel == TraceMobileF && COM11 == COM_mobileF && COM_TRACE != COM11) {
			CommTxChar(COM_TRACE, SM42BMZ);
			CommTxChar(COM_TRACE, c);
		}
#endif
		break;

	case	COM12	:
		while((SCI12.SSR.BYTE & 0x04) != 0x04);
		SCI12.TDR=c;
		SCI12.SSR.BYTE=0xc4;
		while((SCI12.SSR.BYTE & 0x04) != 0x04);
		break;
	}
}

void CommTxShort(com_t com, uint16_t s)//SH240926
{
	CommTxChar(com, (uint8_t)(s>>8));CommTxChar(com, (char)s);
}																							 
void CommTxString(com_t com, char *str)
{
	/* bei CommTxChar SH221202
	switch(com)
	{
	case	COM0: EN_0_DR(tSEND); break;
	case	COM1: break;
	case	COM2:	EN_2_DR(tSEND);	break;
	case	COM4: EN_4_DR(tSEND);	break;
	case	COM5:	EN_5_DR(tSEND);	break;
	case	COM6:	break;
	case	COM7:	break;
	case	COM9: EN_9_DR(tSEND); break;//SH221202
	case	COM11	:	break;
	case	COM12	:	break;
	}
*/
	while(*str)
		CommTxChar(com,*str++);
/* bei CommTxChar
	switch(com)
	{
	case	COM0:	EN_0_DR(tRECEIVE); break;
	case	COM1:	break;
	case	COM2:	EN_2_DR(tRECEIVE); break;
	case	COM4:	EN_4_DR(tRECEIVE); break;
	case	COM5:	EN_5_DR(tRECEIVE); break;
	case	COM6:	break;
	case	COM7:	break;
	case	COM9: EN_9_DR(tRECEIVE); break;//SH221202
	case	COM11:break;
	case	COM12:break;
	}
	*/
}

void CommTxArr(com_t com, uint8_t Arr[], uint16_t Len)
{
	int i;
/* bei CommTxChar SH221202
	switch(com)
	{
	case	COM0:	EN_0_DR(tSEND);	break;
	case	COM1:	break;
	case	COM2:	EN_2_DR(tSEND);	break;
	case	COM4:	EN_4_DR(tSEND);	break;
	case	COM5:	EN_5_DR(tSEND);	break;
	case	COM6:	break;
	case	COM7:	break;
	case	COM9: EN_9_DR(tSEND); break;//SH221202
	case	COM11:	break;
	case	COM12:	break;
	}
*/
	for(i=0;i<Len;i++)
		CommTxChar(com,*Arr++);
	/* bei CommTxChar
	switch(com)
	{
	case	COM0:	EN_0_DR(tRECEIVE); break;
	case	COM1:	break;
	case	COM2:	EN_2_DR(tRECEIVE); break;
	case	COM4:	EN_4_DR(tRECEIVE); break;
	case	COM5:	EN_5_DR(tRECEIVE); break;
	case	COM6:	break;
	case	COM7:	break;
	case	COM9: EN_9_DR(tRECEIVE); break;//SH221202
	case	COM11:	break;
	case	COM12:	break;
	}
	*/
}

void SetBaudRate(com_t myCom, uint32_t bRate)
{
	sci_baud_t baud;
	sci_hdl_t my_SCI_handle;

	switch(myCom)
	{
	case	COM0	: my_SCI_handle = SCI_CH_0_handle; 	break;
	case	COM1	: my_SCI_handle = SCI_CH_1_handle;	break;
	case	COM2	: my_SCI_handle = SCI_CH_2_handle;	break;
	case	COM3	: my_SCI_handle = SCI_CH_3_handle;	break;
	case	COM4	: my_SCI_handle = SCI_CH_4_handle;	break;
	case	COM5	: my_SCI_handle = SCI_CH_5_handle;	break;
	case	COM6	: my_SCI_handle = SCI_CH_6_handle;	break;
	case	COM7	: my_SCI_handle = SCI_CH_7_handle;	break;
	//	case	COM8	: my_SCI_handle = SCI_CH_8_handle;	break;
	case	COM9	: my_SCI_handle = SCI_CH_9_handle;	break;
	//	case	COM10 : my_SCI_handle = SCI_CH_10_handle;	break;
	case	COM11 : my_SCI_handle = SCI_CH_11_handle;	break;
	case	COM12 : my_SCI_handle = SCI_CH_12_handle;	break;
	}
	baud.pclk=48000000;
	baud.rate=bRate;
	R_SCI_Control(my_SCI_handle, SCI_CMD_CHANGE_BAUD, (void *)&baud);
}


/* nach CK Interrupt senden
void CommTxChar(com_t com, uint8_t c)
{
	sci_err_t err_com;

	switch(com)
	{
		case	COM0	:
			EN_0_DR(tSEND);
			do 	{
					err_com = R_SCI_Send(SCI_CH_0_handle, &c, sizeof(c));
				} while(err_com != SCI_SUCCESS);
			EN_0_DR(tRECEIVE);//SH SM4
		break;
	}
}

void CommTxString(com_t com, char *str)
{
	sci_err_t err_com;

	switch(com)
	{
		case	COM0	:
			EN_0_DR(tSEND);
			do 	{
					err_com = R_SCI_Send(SCI_CH_0_handle, (uint8_t *)str, strlen(str));
				} while(err_com != SCI_SUCCESS);
			EN_0_DR(tRECEIVE);//SH SM4
		break;

	}
}

void CommTxArr(com_t com, uint8_t Arr[], uint16_t Len)
{
	sci_err_t err_com;

	switch(com)
	{
		case	COM0	:
			EN_0_DR(tSEND);
			do 	{
					err_com = R_SCI_Send(SCI_CH_0_handle, Arr, Len);
				}  while(err_com != SCI_SUCCESS);
			EN_0_DR(tRECEIVE);//SH SM4
		break;

	}
}
 */
