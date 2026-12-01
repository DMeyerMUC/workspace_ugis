/*
 *  FILE        : sm4_pin_config.c
 *  DATE        : 04.02.2021
 *  DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *  Version     : 1.0
 *  Author      : Herlitz
 *
*/


#include <stdint.h>
#include <string.h>

#include "sm4_pin_config.h"

/* local defines ------------------------------------------------------------*/
// nur fuer die Reduzierung des Tipp-Aufwands
#define OUT                             GPIO_DIRECTION_OUTPUT
#define IN                              GPIO_DIRECTION_INPUT

#define PERIPHERAL                      GPIO_CMD_ASSIGN_TO_PERIPHERAL
#define GPIO                            GPIO_CMD_ASSIGN_TO_GPIO

#define LOW                             GPIO_LEVEL_LOW
#define HIGH                            GPIO_LEVEL_HIGH



/* variables ----------------------------------------------------------------*/

const pin_configuration_t PinConfigTable[] =
{ //PinName           PinDir     PinMode     OutputResetLevel
    // BMZ 1 (COM0)
  { BMZ_1_TX,         OUT,       PERIPHERAL,  LOW },
  { BMZ_1_RX,         IN,        PERIPHERAL,  LOW },
  { BMZ_1_HD_nFD,     OUT,       GPIO,        LOW },
  { BMZ_1_DxEN,       OUT,       GPIO,        LOW },
  { BMZ_1_RxEN,       OUT,       GPIO,        HIGH},
  { BMZ_1_485_n232,   OUT,       GPIO,        LOW },
  { BMZ_1_TE485,      OUT,       GPIO,        LOW },
  { BMZ_1_RTS,        OUT,       GPIO,        LOW },

    // USB Debug (COM1)
  { DBG_TX,           OUT,       PERIPHERAL,  LOW },
  { DBG_RX,           IN,        PERIPHERAL,  LOW },

    // BMZ 2 (COM2)
  { BMZ_2_TX,         OUT,       PERIPHERAL,  LOW },
  { BMZ_2_RX,         IN,        PERIPHERAL,  LOW },
  { BMZ_2_DE_nRE,     OUT,       GPIO,        HIGH},
 
    // Bluetooth (COM3)
  { BT_MODE,          OUT,       GPIO,        LOW },
  { BT_nRESET,        OUT,       GPIO,        HIGH},
  { BT_RX,            IN,        PERIPHERAL,  LOW },
  { BT_TX,            OUT,       PERIPHERAL,  LOW },
 
    // UGISBus 1 (COM4)
  { RED_1_RX,         IN,        PERIPHERAL,  LOW },
  { RED_1_TX,         OUT,       PERIPHERAL,  LOW },
  { RED_1_DE_nRE,     OUT,       GPIO,        HIGH},
  { RED_1_LED,        OUT,       GPIO,        HIGH},

    // UGISBus 2 (COM5)
  { RED_2_RX,         IN,        PERIPHERAL,  LOW },
  { RED_2_TX,         OUT,       PERIPHERAL,  LOW },
  { RED_2_DE_nRE,     OUT,       GPIO,        LOW },
  { RED_2_LED,        OUT,       GPIO,        HIGH},

    // ID-Chip (COM6)
  { ONEWIRE_TX,       OUT,       PERIPHERAL,  LOW },
  { ONEWIRE_RX,       IN,        PERIPHERAL,  LOW },

    // ESPA (COM7)
  { ESPA_TX,          OUT,       PERIPHERAL,  LOW },
  { ESPA_RX,          IN,        PERIPHERAL,  LOW },
  { ESPA_ERR,         IN,        GPIO,        LOW },

    // Bedienfront SPI (SCI_CH8)
  { BEDIENFRONT_nCS,  OUT,       GPIO,        LOW },
  { BEDIENFRONT_CLK,  OUT,       GPIO,        LOW },
  { BEDIENFRONT_RX,   IN,        PERIPHERAL,  LOW },
  { BEDIENFRONT_TX,   OUT,       PERIPHERAL,  LOW },

  { DATA0,            OUT,       GPIO,        LOW },
  { DATA1,            OUT,       GPIO,        LOW },
  { DATA2,            OUT,       GPIO,        LOW },
  { DATA3,            OUT,       GPIO,        LOW },
  { DATA4,            OUT,       GPIO,        LOW },
  { DATA5,            OUT,       GPIO,        LOW },
  { DATA6,            OUT,       GPIO,        LOW },
  { DATA7,            OUT,       GPIO,        LOW },
  { DLIGHT,           OUT,       GPIO,        LOW },
  { CSDS,             IN,        GPIO,        LOW },
  { R_nW,             OUT,       GPIO,        LOW },
  { A0D,              OUT,       GPIO,        LOW },
  { DIO1,             IN,        GPIO,        LOW },
  { DIO2,             IN,        GPIO,        LOW },

    // Erweiterungsschnittstelle RS485 (COM9)
  { EXP_485_RX,       IN,        PERIPHERAL,  LOW },
  { EXP_485_TX,       OUT,       PERIPHERAL,  LOW },
  { EXP_485_DE,       OUT,       GPIO,        LOW },
  { EXP_485_nRE,      OUT,       GPIO,        LOW },

    // SensorI2C(COM10)
  { I2C_SCL,          OUT,       PERIPHERAL,  LOW },
  { I2C_SDA,          OUT,       PERIPHERAL,  LOW },

    // LTE/LAN (COMM11)
  { LTE_LAN_RX,       IN,        PERIPHERAL,  LOW },
  { LTE_LAN_TX,       OUT,       PERIPHERAL,  LOW },
  { LTE_LAN_CTS,      IN,        GPIO,        LOW },
  { LTE_LAN_DTR,      IN,        GPIO,        LOW },
  { LTE_LAN_nRESET,   OUT,       GPIO,        HIGH},
  { LAN_nINIT,        OUT,       GPIO,        HIGH},
  { LAN_DSR,          IN,        GPIO,        LOW },

    // Erweiterungsschnittstelle SPI (SCI_CH12)
  { EXP_SPI_SCL,      OUT,       PERIPHERAL,  LOW },
  { EXP_SPI_MOSI,     OUT,       PERIPHERAL,  LOW },
  { EXP_SPI_MISO,     IN,        PERIPHERAL,  LOW },
  { EXP_SPI_nCS,      OUT,       GPIO,        LOW },

    //Diagnose LEDs (DL1-6) / Summer
  { EN_DL,            OUT,       GPIO,        LOW },
  { LED_DL1,          OUT,       GPIO,        LOW },
  { LED_DL2,          OUT,       GPIO,        LOW },
  { LED_DL3,          OUT,       GPIO,        LOW },
  { LED_DL4,          OUT,       GPIO,        LOW },
  { LED_DL5,          OUT,       GPIO,        LOW },
  { LED_DL6,          OUT,       GPIO,        LOW },
  { OUTPUT_SUMMER,    OUT,       GPIO,        HIGH},

    //I/O-Interface
  { INPUT_IN1,        IN,        GPIO,        LOW },
  { INPUT_IN2,        IN,        GPIO,        LOW },
  { OUTPUT_REL1,      OUT,       GPIO,        HIGH},

    //Spannungsausgaenge
  { OUTPUT_DSEL,      OUT,       GPIO,        HIGH},
  { OUTPUT_DEN,       OUT,       GPIO,        LOW },
  { OUTPUT_IN1SV,     OUT,       GPIO,        LOW },
  { OUTPUT_IN2SV,     OUT,       GPIO,        LOW },
  { INPUT_FK1SV,      IN,        GPIO,        LOW },
  { INPUT_FK2SV,      IN,        GPIO,        LOW },
  { IS_ADC,           IN,        GPIO,        LOW },  // ADC-Eingang AN000

    //sonstigePins
  { INPUT_SVER,       IN,        GPIO,        LOW },
  { IN24_0_ADC,       IN,        GPIO,        LOW },  // ADC-Eingang AN012
  { IN24_1_ADC,       IN,        GPIO,        LOW },  // ADC-Eingang AN013
  /* setting the pins for all ADC as GPIO according note 2.
   * at table 22.1 in datasheet "UM_Hardware_RX63N_V1.8.pdf"
   */

  { END_OF_PIN_LIST, OUT,        GPIO,        LOW },
};








