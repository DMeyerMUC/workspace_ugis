/*
 *  FILE        : sm4_pin_config.h
 *  DATE        : 04.02.2021
 *  DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *  Version     : 1.0
 *  Author      : Herlitz
 *
*/

#ifndef SM4_PIN_CONFIG_H_
#define SM4_PIN_CONFIG_H_

#include "r_sci_rx_if.h"
#include "r_gpio_rx_if.h"




/* SM4 port pins  -----------------------------------------------------------*/

// BMZ 1 (COM0)
#define BMZ_1_SCI                  SCI_CH0
#define BMZ_1_SCI_HANDLE           SCI_CH_0_handle
#define BMZ_1_SCI_CALLBACK         SCI_CH0_callback
#define BMZ_1_TX                   GPIO_PORT_2_PIN_0
#define BMZ_1_RX                   GPIO_PORT_2_PIN_1
#define BMZ_1_HD_nFD               GPIO_PORT_3_PIN_2
#define BMZ_1_DxEN                 GPIO_PORT_3_PIN_3
#define BMZ_1_RxEN                 GPIO_PORT_3_PIN_4
#define BMZ_1_485_n232             GPIO_PORT_8_PIN_3
#define BMZ_1_TE485                GPIO_PORT_8_PIN_7
#define BMZ_1_RTS                  GPIO_PORT_2_PIN_3

// USB Debug (COM1)
#define DBG_SCI                    SCI_CH1
#define DBG_SCI_HANDLE             SCI_CH_1_handle
#define DBG_SCI_CALLBACK           SCI_CH1_callback
#define DBG_TX                     GPIO_PORT_F_PIN_0
#define DBG_RX                     GPIO_PORT_F_PIN_2

// BMZ 2 (COM2)
#define BMZ_2_SCI                  SCI_CH2
#define BMZ_2_SCI_HANDLE           SCI_CH_2_handle
#define BMZ_2_SCI_CALLBACK         SCI_CH2_callback
#define BMZ_2_TX                   GPIO_PORT_5_PIN_0
#define BMZ_2_RX                   GPIO_PORT_5_PIN_2
#define BMZ_2_DE_nRE               GPIO_PORT_1_PIN_3

// Bluetooth (COM3)
#define BT_SCI                     SCI_CH3
#define BT_SCI_HANDLE              SCI_CH_3_handle
#define BT_SCI_CALLBACK            SCI_CH3_callback
#define BT_MODE                    GPIO_PORT_3_PIN_0
#define BT_nRESET                  GPIO_PORT_3_PIN_1
#define BT_RX                      GPIO_PORT_1_PIN_6
#define BT_TX                      GPIO_PORT_1_PIN_7

// UGISBus 1 (COM4)
#define RED_1_SCI                  SCI_CH4
#define RED_1_SCI_HANDLE           SCI_CH_4_handle
#define RED_1_SCI_CALLBACK         SCI_CH4_callback
#define RED_1_RX                   GPIO_PORT_B_PIN_0
#define RED_1_TX                   GPIO_PORT_B_PIN_1
#define RED_1_DE_nRE               GPIO_PORT_B_PIN_2
#define RED_1_LED                  GPIO_PORT_B_PIN_3

// UGISBus 2 (COM5)
#define RED_2_SCI                  SCI_CH5
#define RED_2_SCI_HANDLE           SCI_CH_5_handle
#define RED_2_SCI_CALLBACK         SCI_CH5_callback
#define RED_2_RX                   GPIO_PORT_A_PIN_2
#define RED_2_TX                   GPIO_PORT_A_PIN_4
#define RED_2_DE_nRE               GPIO_PORT_7_PIN_1
#define RED_2_LED                  GPIO_PORT_7_PIN_2

// ID-Chip (COM6)
#define ONEWIRE_SCI                SCI_CH6
#define ONEWIRE_SCI_HANDLE         SCI_CH_6_handle
#define ONEWIRE_SCI_CALLBACK       SCI_CH6_callback
#define ONEWIRE_TX                 GPIO_PORT_0_PIN_0
#define ONEWIRE_RX                 GPIO_PORT_0_PIN_1

// ESPA (COM7)
#define ESPA_SCI                   SCI_CH7
#define ESPA_SCI_HANDLE            SCI_CH_7_handle
#define ESPA_SCI_CALLBACK          SCI_CH7_callback
#define ESPA_TX                    GPIO_PORT_9_PIN_0
#define ESPA_RX                    GPIO_PORT_9_PIN_2
#define ESPA_ERR                   GPIO_PORT_9_PIN_1

// Bedienfront SPI (SCI_CH8)
#define BEDIENFRONT_SCI            SCI_CH8
#define BEDIENFRONT_SCI_HANDLE     SCI_CH_8_handle
#define BEDIENFRONT_SCI_CALLBACK   SCI_CH8_callback
#define BEDIENFRONT_nCS            GPIO_PORT_C_PIN_2
#define BEDIENFRONT_CLK            GPIO_PORT_C_PIN_5
#define BEDIENFRONT_RX             GPIO_PORT_C_PIN_6
#define BEDIENFRONT_TX             GPIO_PORT_C_PIN_7

#define DATA0                      GPIO_PORT_5_PIN_1
#define DATA1                      GPIO_PORT_5_PIN_3
#define DATA2                      GPIO_PORT_5_PIN_4
#define DATA3                      GPIO_PORT_5_PIN_5
#define DATA4                      GPIO_PORT_5_PIN_6
#define DATA5                      GPIO_PORT_5_PIN_7
#define DATA6                      GPIO_PORT_1_PIN_0
#define DATA7                      GPIO_PORT_1_PIN_1
#define DLIGHT                     GPIO_PORT_1_PIN_4
#define CSDS                       GPIO_PORT_8_PIN_0  /* used for HW-Rev-Detection */
#define R_nW                       GPIO_PORT_8_PIN_4
#define A0D                        GPIO_PORT_8_PIN_6
#define DIO1                       GPIO_PORT_6_PIN_6  /* used for Power Switch Type */
#define DIO2                       GPIO_PORT_6_PIN_7  /* reserved */

// Erweiterungsschnittstelle RS485 (COM9)
#define EXP_485_SCI                SCI_CH9
#define EXP_485_SCI_HANDLE         SCI_CH_9_handle
#define EXP_485_SCI_CALLBACK       SCI_CH9_callback
#define EXP_485_RX                 GPIO_PORT_B_PIN_6
#define EXP_485_TX                 GPIO_PORT_B_PIN_7
#define EXP_485_DE                 GPIO_PORT_C_PIN_1
#define EXP_485_nRE                GPIO_PORT_C_PIN_0

// Sensor I2C (COM10)
#define I2C_SCI                    SCI_CH10
#define I2C_SCI_HANDLE             SCI_CH_10_handle
#define I2C_SCI_CALLBACK           SCI_CH10_callback
#define I2C_SCL                    GPIO_PORT_8_PIN_1
#define I2C_SDA                    GPIO_PORT_8_PIN_2

// LTE/LAN (COMM11)
#define LTE_LAN_SCI                SCI_CH11
#define LTE_LAN_SCI_HANDLE         SCI_CH_11_handle
#define LTE_LAN_SCI_CALLBACK       SCI_CH11_callback
#define LTE_LAN_RX                 GPIO_PORT_7_PIN_6
#define LTE_LAN_DOUT							 LTE_LAN_RX
#define LTE_LAN_TX                 GPIO_PORT_7_PIN_7
#define LTE_LAN_DIN								 LTE_LAN_TX
#define LTE_LAN_CTS                GPIO_PORT_7_PIN_4
#define LTE_LAN_DTR                GPIO_PORT_7_PIN_5
#define LTE_LAN_nRESET             GPIO_PORT_C_PIN_3
#define LAN_nINIT                  GPIO_PORT_F_PIN_5
#define LAN_DSR                    GPIO_PORT_C_PIN_4    // und MicroUSB connected


// Erweiterungsschnittstelle SPI (SCI_CH12)
#define EXP_SPI_SCI                SCI_CH12
#define EXP_SPI_SCI_HANDLE         SCI_CH_12_handle
#define EXP_SPI_SCI_CALLBACK       SCI_CH12_callback
#define EXP_SPI_SCL                GPIO_PORT_E_PIN_0
#define EXP_SPI_MOSI               GPIO_PORT_E_PIN_1
#define EXP_SPI_MISO               GPIO_PORT_E_PIN_2
#define EXP_SPI_nCS                GPIO_PORT_E_PIN_3

// Diagnose LEDs (DL1-6) / Summer
#define EN_DL                      GPIO_PORT_2_PIN_2
#define LED_DL1                    GPIO_PORT_A_PIN_0
#define LED_DL2                    GPIO_PORT_A_PIN_1
#define LED_DL3                    GPIO_PORT_A_PIN_3
#define LED_DL4                    GPIO_PORT_A_PIN_5
#define LED_DL5                    GPIO_PORT_A_PIN_6
#define LED_DL6                    GPIO_PORT_A_PIN_7
#define OUTPUT_SUMMER              GPIO_PORT_2_PIN_4

// I/O-Interface
#define INPUT_IN1                  GPIO_PORT_4_PIN_6
#define INPUT_IN2                  GPIO_PORT_4_PIN_7
#define OUTPUT_REL1                GPIO_PORT_4_PIN_5

// Spannungsausgaenge
#define OUTPUT_DEN                 GPIO_PORT_4_PIN_4
#define OUTPUT_DSEL                GPIO_PORT_4_PIN_3
#define OUTPUT_IN1SV               GPIO_PORT_4_PIN_2
#define OUTPUT_IN2SV               GPIO_PORT_4_PIN_1
#define INPUT_FK1SV                GPIO_PORT_D_PIN_0
#define INPUT_FK2SV                GPIO_PORT_9_PIN_4
#define IS_ADC                     GPIO_PORT_4_PIN_0  /* 12bit-ADC AN000 */

// sonstige Pins
#define INPUT_SVER                 GPIO_PORT_9_PIN_3
#define IN24_0_ADC                 GPIO_PORT_D_PIN_4  /* 12bit ADC AN012 */
#define IN24_1_ADC                 GPIO_PORT_D_PIN_5  /* 12bit ADC AN013 */

#define END_OF_PIN_LIST            (gpio_port_pin_t)0xFFFF


/* typedefs for SM4 port pins  ----------------------------------------------*/

typedef struct
{
  gpio_port_pin_t PinName;
  gpio_dir_t      PinDir;
  gpio_cmd_t      PinMode;
  gpio_level_t    OutputResetValue;   // only valid for PinMode == GPIO_DIRECTION_OUTPUT
} pin_configuration_t;


/* public variables -------------------------------------------------------*/

extern const pin_configuration_t PinConfigTable[];




#endif /* SM4_PIN_CONFIG_H_ */


