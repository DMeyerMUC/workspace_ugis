/*
 *  FILE        : ms8607.c
 *  DATE        : 14.02.2021
 *  DESCRIPTION : routines for the multi sensor MS8607
 *  Version	: 1.0
 *  Author	: Herlitz
 *
*/


/* includes -----------------------------------------------------------------*/
//#include "r_sci_iic_rx_config.h"
#include "r_sci_iic_rx_if.h"	//D:\workspace e2studio\SM4FAT6\workspace_Prod\SM4\r_sci_iic_rx

#include "sm4_pin_config.h"
#include "ms8607.h"

// TODO:
// - CRC check after reading P&T PROM data
// - implementation of control commands (OSR, heater)
// - implementation of pressure compensation (second order over temperature)


/* private defines ----------------------------------------------------------*/

// function mapping



// device address for pressure and temperature sensor
#define DEVICE_ADDRESS_PT                    0x76
// device address for humidity sensor
#define DEVICE_ADDRESS_RH                    0x40

// command bytes for pressure and temperature
#define CMD_RESET_PT                         0x1E
// D1 = conversion for pressure
#define CMD_P_CONVERT_256                    0x40
#define CMD_P_CONVERT_512                    0x42
#define CMD_P_CONVERT_1024                   0x44
#define CMD_P_CONVERT_2048                   0x46
#define CMD_P_CONVERT_4096                   0x48
#define CMD_P_CONVERT_8192                   0x4A
// D2 = conversion for temperature
#define CMD_T_CONVERT_256                    0x50
#define CMD_T_CONVERT_512                    0x52
#define CMD_T_CONVERT_1024                   0x54
#define CMD_T_CONVERT_2048                   0x56
#define CMD_T_CONVERT_4096                   0x58
#define CMD_T_CONVERT_8192                   0x5A
#define CMD_ADC_READ                         0x00
#define CMD_READ_PROM_PT(offset)            (0xA0+offset*2)
// humidity sensor
#define CMD_RESET_RH                         0xFE
#define CMD_WRITE_USER_REG                   0xE6
#define CMD_READ_USER_REG                    0xE7
#define CMD_MEASURE_RH_WITH_HOLD             0xE5
#define CMD_MEASURE_RH_NO_HOLD               0xF5
#define CMD_READ_PROM_RH(offset)            (0xA0+offset*2)
// user register bits
#define RH_OSR_4096                          0x00
#define RH_OSR_2048                          0x01    // bit 0
#define RH_OSR_1024                          0x80    // bit 7
#define RH_OSR_256                           0x81
#define BATTERY_ALARM                        0x40    // bit 6
#define HEATER_ENABLED                       0x04    // bit 2
#define RESERVED_BITS                        0x3A    // bits 5, 4, 3, 1 reserved

#define INVALID_USER_REG_VAL                 0xFF    // indicator for invalid user register


// default values
#define DEFAULT_OSR_P                        CMD_P_CONVERT_512
#define DEFAULT_OSR_T                        CMD_T_CONVERT_512
// OSR for RH is not a command but set in user register
#define DEFAULT_OSR_RH                       RH_OSR_4096

// I2C status bits (from FIT functions)
#define I2C_SCLI_BIT                         0x10
#define I2C_SDAI_BIT                         0x08
#define I2C_NAK_BIT                          0x04
#define I2C_TRS_BIT                          0x02
#define I2C_BUSY_BIT                         0x01

// additional status bits
#define I2C_STATUS_UNKNOWN                   0x80
#define I2C_STATUS_ERROR                     0x40


/* private ypedefs  ---------------------------------------------------------*/
typedef enum
{
  iic_state_ready,
  iic_state_timeout,
} I2cState_t;

typedef enum
{
  iic_tx,
  iic_rx,
} iic_tx_rx_t;


/* prifate variables --------------------------------------------------------*/
sci_iic_info_t iic_info;
sci_iic_mcu_status_t iic_status;

uint8_t DeviceAddress[1];
uint8_t MsSendData[2];
uint8_t MsReceiveData[3];

uint8_t OsrForP;
uint8_t OsrForT;
uint8_t OsrForRH;

uint16_t C[7];    // calibration values in P&T PROM
uint16_t PromDataRH[7];
uint8_t UserReg;
int32_t dT;
bool I2cIsOpen = false;
volatile uint32_t I2cStatus;


/* private functions --------------------------------------------------------*/


//****************************************************************************
/* @brief : callback function after I2C communication
 * @param : none
 * @retval: none
******************************************************************************/
void I2cCallbackChannel10(void)
{
  volatile sci_iic_return_t ret;
  sci_iic_mcu_status_t      iic_status;
  sci_iic_info_t            iic_info_ch;

  iic_info_ch.ch_no = MS8607_IIC_CHANNEL;
  ret = R_SCI_IIC_GetStatus(&iic_info_ch, &iic_status);
  if (ret != SCI_IIC_SUCCESS)
  {
    I2cStatus = I2C_STATUS_ERROR;
  }
  else
  {
    I2cStatus = iic_status.LONG;
  }
}


//****************************************************************************
/* @brief : wait until I2C communication is finished
 * @param : TxOrRx = wait after transmission or reception
 * @retval: I2C state
******************************************************************************/
I2cState_t WaitUntilI2cIsReady(iic_tx_rx_t TxOrRx)
{
  volatile uint32_t TimeoutCnt;
  I2cState_t State;

  TimeoutCnt = 10;
  State = iic_state_timeout;
  while ((TimeoutCnt) && (State == iic_state_timeout))
  {
    R_BSP_SoftwareDelay(200, BSP_DELAY_MICROSECS);
    TimeoutCnt--;
    if (I2cStatus != I2C_STATUS_UNKNOWN)
    {
      // in case of I2C TX the NAK bit has to be 0
      if ((TxOrRx == iic_tx) && ((I2cStatus & I2C_NAK_BIT) == 0))
        State = iic_state_ready;

      // in case of I2C RX the NAK bit is always 1
      if ((TxOrRx == iic_rx) && (I2cStatus == (I2C_SCLI_BIT | I2C_SDAI_BIT | I2C_NAK_BIT)))
        State = iic_state_ready;
    }
  }

  return (State);
}


//****************************************************************************
/* @brief :
 * @param :
 * @retval: communication status
******************************************************************************/
ms8607_err_t I2cSend(uint8_t DevAddr, uint8_t *WrData, uint8_t WrLen)
{
  volatile sci_iic_return_t ret;
  ms8607_err_t Error;

  Error = MS8607_IIC_SEND_ERROR;

  DeviceAddress[0] = DevAddr;
  /* Sets IIC Information for RESET command */
  iic_info.p_slv_adr    = DeviceAddress;
  iic_info.p_data1st    = WrData;
  iic_info.p_data2nd    = NULL;
  iic_info.dev_sts      = SCI_IIC_NO_INIT;
  iic_info.cnt1st       = WrLen;
  iic_info.cnt2nd       = 0;
  iic_info.callbackfunc = &I2cCallbackChannel10;
  iic_info.ch_no        = MS8607_IIC_CHANNEL;

  I2cStatus = I2C_STATUS_UNKNOWN;
  ret = R_SCI_IIC_MasterSend(&iic_info);
  if (ret == SCI_IIC_SUCCESS)
  {
    if (WaitUntilI2cIsReady(iic_tx) == iic_state_ready)
    {
      Error = MS8607_OK;
    }
  }

  return (Error);
}

//****************************************************************************
/* @brief :
 * @param :
 * @retval: communication status
******************************************************************************/
ms8607_err_t I2cReceive(uint8_t DevAddr, uint8_t *RdData, uint8_t RdLen)
{
  volatile sci_iic_return_t ret;
  ms8607_err_t Error;
  uint8_t i;

  Error = MS8607_IIC_RECEIVE_ERROR;
  for (i = 0; i < 3; i++)
    RdData[i] = 0xFF;

  DeviceAddress[0] = DevAddr;
  /* Sets IIC Information for RESET command */
  iic_info.p_slv_adr    = DeviceAddress;
  iic_info.p_data1st    = NULL;
  iic_info.p_data2nd    = RdData;
  iic_info.dev_sts      = SCI_IIC_NO_INIT;
  iic_info.cnt1st       = 0;
  iic_info.cnt2nd       = RdLen;
  iic_info.callbackfunc = &I2cCallbackChannel10;
  iic_info.ch_no        = MS8607_IIC_CHANNEL;

  I2cStatus = I2C_STATUS_UNKNOWN;
  ret = R_SCI_IIC_MasterReceive(&iic_info);
  if (ret != SCI_IIC_SUCCESS)
  {
    Error = MS8607_IIC_RECEIVE_ERROR;
  }
  else
  {
    if (WaitUntilI2cIsReady(iic_rx) == iic_state_ready)
    {
      if ((RdData[0] == 0xFF) && (RdData[1] == 0xFF) && (RdData[2] == 0xFF))
   	    Error = MS8607_IIC_RECEIVE_ERROR;
      else
        Error = MS8607_OK;
    }
  }

  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : DevAdr = device address
 * @retval: communication status
******************************************************************************/
ms8607_err_t SensorReset(uint8_t DevAddr)
{
  ms8607_err_t Error;

  if (DevAddr == DEVICE_ADDRESS_PT)
  {
    MsSendData[0] = CMD_RESET_PT;
    Error = I2cSend(DEVICE_ADDRESS_PT, MsSendData, 1);
  }
  else if (DevAddr == DEVICE_ADDRESS_RH)
  {
     MsSendData[0] = CMD_RESET_RH;
     Error = I2cSend(DEVICE_ADDRESS_RH, MsSendData, 1);
  }
  else
  {
    Error = MS8607_PARAMETER_ERROR;
  }
  R_BSP_SoftwareDelay(10, BSP_DELAY_MILLISECS);

  return (Error);
}

//****************************************************************************
/* @brief :
 * @param : Reg = pointer for storing the register value
 * @retval: communication status
******************************************************************************/
ms8607_err_t ReadUserReg(uint8_t *Reg)
{
  ms8607_err_t Error;

  // send: Read User Reg Cmd
  MsSendData[0] = CMD_READ_USER_REG;
  Error = I2cSend(DEVICE_ADDRESS_RH, MsSendData, 1);

  Error = I2cReceive(DEVICE_ADDRESS_RH, MsReceiveData, 1);
  if (Error != MS8607_OK)
  {
    *Reg = INVALID_USER_REG_VAL;
  }
  else
  {
    *Reg = MsReceiveData[0] & ~RESERVED_BITS;
  }
  return (Error);
}

//****************************************************************************
/* @brief : reads the data from the PROM for P&T
 * @param : none
 * @retval: communication status
******************************************************************************/
/*
 * C1 = Pressure sensitivity (SENS T1)
 * C2 = Pressure offset (OFF T1)
 * C3 = Temperature coefficient of pressure sensitivity (TCS)
 * C4 = Temperature coefficient of pressure offset (TCO)
 * C5 = Reference temperature (T REF)
 * C6 = Temperature coefficient of the temperature (TEMPSENS)
 */
ms8607_err_t ReadPromDataPT(void)
{
  ms8607_err_t Error;
  uint8_t i;

  Error = MS8607_OK;
  i = 0;
  while ((i < 7) && (Error == MS8607_OK))
  {
    R_BSP_SoftwareDelay(5, BSP_DELAY_MILLISECS);
    MsSendData[0] = CMD_READ_PROM_PT(i);
    if (I2cSend(DEVICE_ADDRESS_PT, MsSendData, 1) == MS8607_OK)
    {
      if (I2cReceive(DEVICE_ADDRESS_PT, MsReceiveData, 2) == MS8607_OK)
      {
        C[i] = (MsReceiveData[0] << 8) + MsReceiveData[1];
        // TODO: after reading check the CRC
      }
      else
      {
        Error = MS8607_IIC_RECEIVE_ERROR;
      }
    }
    else
    {
      Error = MS8607_IIC_SEND_ERROR;
    }
    i++;
  }

  return (Error);
}


//****************************************************************************
/* @brief :
 * @param :
 * @retval: communication status
******************************************************************************/
ms8607_err_t ReadPromDataRH(void)
{
  ms8607_err_t Error;
  uint8_t i;

  Error = MS8607_OK;
  i = 0;
  while ((i < 7) && (Error == MS8607_OK))
  {
    R_BSP_SoftwareDelay(5, BSP_DELAY_MILLISECS);
    MsSendData[0] = CMD_READ_PROM_RH(i);
    if (I2cSend(DEVICE_ADDRESS_RH, MsSendData, 1) == MS8607_OK)
    {
      if (I2cReceive(DEVICE_ADDRESS_RH, MsReceiveData, 2) == MS8607_OK)
      {
        PromDataRH[i] = (MsReceiveData[0] << 8) + MsReceiveData[1];
        // TODO: after reading check the CRC
      }
      else
      {
        Error = MS8607_IIC_RECEIVE_ERROR ;
      }
    }
    else
    {
      Error = MS8607_IIC_SEND_ERROR;
    }
    i++;
  }

  return (Error);
}

//****************************************************************************
/* @brief : reading the temperature
 * @param : *Temp = pointer for storing the temperature
 * @retval: communication status
******************************************************************************/
ms8607_err_t ReadTemperature(int32_t *Temp)
{
  ms8607_err_t Error;
  uint32_t D2;
  int64_t i64Val;

  Error = MS8607_OK;
  *Temp = 0;

  /* 1. command for start conversion */
  MsSendData[0] = OsrForT;
  if (I2cSend(DEVICE_ADDRESS_PT, MsSendData,1) == MS8607_OK)
  {
    /* wait for conversion end (max. conversion time P&T = 17,2ms, see data sheet) */
    R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);

    /* 2. command for read ADC */
    MsSendData[0]   = CMD_ADC_READ;
    if (I2cSend(DEVICE_ADDRESS_PT, MsSendData, 1) == MS8607_OK)
    {
      /* 3. command get ADC data */
      if (I2cReceive(DEVICE_ADDRESS_PT, MsReceiveData, 3) == MS8607_OK)
      {
        /*
         * Difference between actual and reference temperature
         * dT  = D2 - T REF  = D2  - C5 * 2^8
         *
         * Actual temperature (-40…85°C with 0.01°C resolution)
         * TEMP = 2000 + dT * C6 / 2^23
         *
         * D2 = value read out from ADC
         */
        D2 =  (MsReceiveData[0] << 16);
        D2 += (MsReceiveData[1] << 8);
        D2 += (MsReceiveData[2]);
        dT = D2 - (C[5] << 8);
        i64Val = dT;
        i64Val *= C[6];
        i64Val >>= 23;
        *Temp = 2000 + i64Val;
      }
      else
      {
        Error = MS8607_IIC_RECEIVE_ERROR;
      }
    }
    else
    {
      Error = MS8607_IIC_SEND_ERROR;
    }
  }
  else
  {
    Error = MS8607_IIC_SEND_ERROR;
  }

  return (Error);
}


//****************************************************************************
/* @brief : reading the pressure
 *          ATTENTION:
 *          before reading pressure the temperature has to be read!!
 *          because of temperature compensated pressure!
 * @param : *Pressure = pointer for storing the pressure
 * @retval: communication status
******************************************************************************/
ms8607_err_t ReadPressure(int32_t *Pressure)
{
  ms8607_err_t Error;
  uint32_t D1;
  int64_t OFF, SENS, i64Val;

  Error = MS8607_OK;
  *Pressure = 0;

  /* 1. command for start conversion */
  MsSendData[0] = OsrForP;
  if (I2cSend(DEVICE_ADDRESS_PT, MsSendData,1) == MS8607_OK)
  {
    /* wait for conversion end (max. conversion time P&T = 17,2ms, see data sheet) */
    R_BSP_SoftwareDelay(100, BSP_DELAY_MILLISECS);

    /* 2. command for read ADC */
    MsSendData[0]   = CMD_ADC_READ;
    if (I2cSend(DEVICE_ADDRESS_PT, MsSendData, 1) == MS8607_OK)
    {
      /* 3. command get ADC data */
      if (I2cReceive(DEVICE_ADDRESS_PT, MsReceiveData, 3) == MS8607_OK)
      {
        /*
         * Offset at actual temperature
         * OFF  = OFF(T1) + TCO * dT  = C2 * 2^17 + (C4 * dT) / 2^6
         *
         * Sensitivity at actual temperature
         * SENS = SENS(T1) + TCS * dT = C1 * 2^16 + (C3 * dT) / 2^7
         *
         * Temperature compensated pressure (10…1200mbar with 0.01mbar resolution)
         * P = D1 * SENS - OFF = (D1 * SENS / 2^21 - OFF) / 2^15
         * D1 = value read out form ADC
         */
        D1 =  (MsReceiveData[0] << 16);
        D1 += (MsReceiveData[1] << 8);
        D1 += (MsReceiveData[2]);
        i64Val  = C[2];
        i64Val <<= 17;
        OFF  = C[4];
        OFF *= dT;
        OFF >>= 6;
        OFF += i64Val;

        i64Val  = C[1];
        i64Val <<= 16;
        SENS  = C[3];
        SENS *= dT;
        SENS >>= 7;
        SENS += i64Val;

        i64Val  = D1;
        i64Val *= SENS;
        i64Val >>= 21;
        i64Val -= OFF;
        *Pressure = i64Val >> 15;
      }
      else
      {
        Error = MS8607_IIC_RECEIVE_ERROR;
      }
    }
    else
    {
      Error = MS8607_IIC_SEND_ERROR;
    }
  }
  else
  {
    Error = MS8607_IIC_SEND_ERROR;
  }

  return (Error);
}


/* public functions ---------------------------------------------------------*/

//****************************************************************************
/* @brief :
 * @param : none
 * @retval: communication status
******************************************************************************/
ms8607_err_t MS8607Init(void)
{
  ms8607_err_t Error;
  volatile sci_iic_return_t ret;

  Error = MS8607_OK;

  DeviceAddress[0] = DEVICE_ADDRESS_PT;
  /* Sets IIC Information */
  iic_info.p_slv_adr    = DeviceAddress;
  iic_info.p_data1st    = MsSendData;
  iic_info.p_data2nd    = MsReceiveData;
  iic_info.cnt1st       = 1;
  iic_info.cnt2nd       = 0;
  iic_info.dev_sts      = SCI_IIC_NO_INIT;
  iic_info.callbackfunc = &I2cCallbackChannel10;
  iic_info.ch_no        = 10;

  /* SCI open */
  if (I2cIsOpen)
  {
    ret = R_SCI_IIC_Close(&iic_info);
    I2cIsOpen = false;
  }

  ret = R_SCI_IIC_Open(&iic_info);
  if (ret != SCI_IIC_SUCCESS)
  {
    Error = MS8607_IIC_OPEN_ERROR;
  }
  else
  {
    I2cIsOpen = true;

    Error = SensorReset(DEVICE_ADDRESS_PT);

//    if (Error == MS8607_OK)
      Error = ReadPromDataPT();

//    if (Error == MS8607_OK)
      Error = SensorReset(DEVICE_ADDRESS_RH);

// TODO: check for what are the RH prom data are necessary ?
//    if (Error == MS8607_OK)
//        Error = ReadPromDataRH();
  }

  // set variables with default values
  OsrForP = DEFAULT_OSR_P;
  OsrForT = DEFAULT_OSR_T;
  OsrForRH = DEFAULT_OSR_RH;

  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : Cmd = control command
 *          Parameter = parameter value
 * @retval: communication status
******************************************************************************/
ms8607_err_t MS8607Control(ms8607_ctl_cmd_t Cmd, ms8607_parameter_t Parameter)
{
  ms8607_err_t Error;

  Error = MS8607_OK;
  switch(Cmd)
  {
    // TODO: cmd implementation
    case MS8607_CMD_SET_OSR_T:
           ;
         break;
    case MS8607_CMD_SET_OSR_P:
           ;
         break;
    case MS8607_CMD_SET_OSR_RH:
           ;
         break;
    case MS8607_CMD_SET_HEATER:
           ;
         break;

#if (MS8607_INCLUDE_TEST_COMMANDS == 1)    // test commands only
    case MS8607_CMD_GET_I2C_STATUS:
         break;
    case MS8607_CMD_RESET_PT:
           Error = SensorReset(DEVICE_ADDRESS_PT);
         break;
    case MS8607_CMD_RESET_RH:
           Error = SensorReset(DEVICE_ADDRESS_RH);
         break;
    case MS8607_CMD_READ_PROM_PT:
           Error = ReadPromDataPT();
         break;
    case MS8607_CMD_READ_PROM_RH:
           Error = ReadPromDataRH();
         break;
#endif

   default:
         break;
  }
  return (Error);
}


//****************************************************************************
/* @brief : read user register for setting the status information
 * @param : *Temp = pointer for storing the temperature
 * @retval: communication status
******************************************************************************/
ms8607_err_t MS8607GetStatus(ms8607_status_t *Status)
{
  ms8607_err_t Error;
  uint8_t Reg;

  Error = ReadUserReg(&Reg);
  *Status = MS8607_NO_ALARM_HEATER_OFF;
  if ((Reg & BATTERY_ALARM) == BATTERY_ALARM)
    *Status += MS8607_BATTERY_ALARM;
  if ((Reg & HEATER_ENABLED) == HEATER_ENABLED)
    *Status += MS8607_HEATER_ON;
  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : *Temp = pointer for storing the temperature
 *          *Pressure = pointer for storing the pressure
 * @retval: communication status
******************************************************************************/
ms8607_err_t MS8607ReadTemperatureAndPressure(int32_t *Temp, int32_t *Pressure)
{
  ms8607_err_t Error;

  *Temp = 0;
  *Pressure = 0;

  Error = ReadTemperature(Temp);
  if (Error == MS8607_OK)
    Error = ReadPressure(Pressure);

  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : *Humidity = pointer for storing the humidity
 * @retval: communication status
******************************************************************************/
ms8607_err_t MS8607ReadHumidity(int16_t *Humidity)
{
  ms8607_err_t Error;
  uint16_t D3;
  uint32_t ui32Val;

  Error = MS8607_OK;
  *Humidity = 0;

  /* 1. command for start conversion */
  MsSendData[0] = CMD_MEASURE_RH_NO_HOLD;
  if (I2cSend(DEVICE_ADDRESS_RH, MsSendData, 1) == MS8607_OK)
  {
    /* wait for conversion end (max. conversion time P&T = 17,2ms, see data sheet) */
    R_BSP_SoftwareDelay(50, BSP_DELAY_MILLISECS);

    /* 2. command get ADC data */
    if (I2cReceive(DEVICE_ADDRESS_RH, MsReceiveData, 3) == MS8607_OK)
    {
      /*
      * Actual relative humidity  (-6% RH...118% RH with 0.01% RH resolution)
      * RH = - 600 + 12500 * D3 / 2^16  (e.g. 5480= 54.8% RH)
      * D3 = value read out form ADC
      */
      D3 =  (MsReceiveData[0] << 8);
      D3 += (MsReceiveData[1] & 0xFC);   // set status bits to 00
      ui32Val = 12500;
      ui32Val *= D3;
      ui32Val >>= 16;
      *Humidity = (int16_t)ui32Val;
      *Humidity -= 600;
    }
    else
    {
      Error = MS8607_IIC_RECEIVE_ERROR;
    }
  }
  else
  {
    Error = MS8607_IIC_SEND_ERROR;
  }

  return (Error);
}

