/*
 *  FILE        : ms8607.h
 *	DATE        : 14.02.2021
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: Herlitz
 *
*/

#ifndef MS8607_H_
#define MS8607_H_


#include "stdint.h"
#include "stddef.h"


/*+++++++++++++++++++++++++ module configuration ++++++++++++++++++++++++++++*/
// configure commands for MS8607Control
//#define MS8607_INCLUDE_TEST_COMMANDS                          1

// IIC channel for this module (see r_sci_iic_rx_config.h)
#define MS8607_IIC_CHANNEL                                    10
/*+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++*/


/* public typedefs ----------------------------------------------------------*/
// return codes of public functions
typedef enum
{
  MS8607_OK = 0,
  MS8607_IIC_OPEN_ERROR,
  MS8607_IIC_SEND_ERROR,
  MS8607_IIC_RECEIVE_ERROR,
  MS8607_PARAMETER_ERROR,
} ms8607_err_t;


// control commands for MS8607Control()
typedef enum
{
  MS8607_CMD_SET_OSR_T = 0,
  MS8607_CMD_SET_OSR_P,
  MS8607_CMD_SET_OSR_RH,
  MS8607_CMD_SET_HEATER,
#if (MS8607_INCLUDE_TEST_COMMANDS == 1)
  // commands only for test
  MS8607_CMD_GET_I2C_STATUS,
  MS8607_CMD_RESET_PT,
  MS8607_CMD_RESET_RH,
  MS8607_CMD_READ_PROM_PT,
  MS8607_CMD_READ_PROM_RH,
#endif
} ms8607_ctl_cmd_t;


// parameter values for MS8607Control()
typedef enum
{
  MS8607_PARA_NONE = 0,

  MS8607_PARA_OSR_256,
  MS8607_PARA_OSR_512,      // not valid for humidity
  MS8607_PARA_OSR_1024,
  MS8607_PARA_OSR_2048,
  MS8607_PARA_OSR_4096,
  MS8607_PARA_OSR_8192,     // not valid for humidity

  MS8607_PARA_HEATER_ON,
  MS8607_PARA_HEATER_OFF,
} ms8607_parameter_t;


typedef enum
{
  MS8607_NO_ALARM_HEATER_OFF  = 0x00,
  MS8607_BATTERY_ALARM        = 0x01,
  MS8607_HEATER_ON            = 0x02,
} ms8607_status_t;


/* prototypes for public functions ------------------------------------------*/
ms8607_err_t MS8607Init(void);
ms8607_err_t MS8607Control(ms8607_ctl_cmd_t Cmd, ms8607_parameter_t Parameter);
ms8607_err_t MS8607GetStatus(ms8607_status_t *Status);

ms8607_err_t MS8607ReadTemperatureAndPressure(int32_t *Temp, int32_t *Pressure);
ms8607_err_t MS8607ReadHumidity(int16_t *Humidity);

ms8607_err_t ReadTemperature(int32_t *Temp);
ms8607_err_t ReadPressure(int32_t *Pressure);


#endif /* MS8607_H_ */
