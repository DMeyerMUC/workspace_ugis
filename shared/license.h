/*
 * license.h
 *
 *  Created on: 22.12.2025
 *      Author: max.schleifer
 */

#ifndef SHARED_LICENSE_H_
#define SHARED_LICENSE_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    /* Bit 0-19: BMZ-Anpassungen */
    PERM_BMZ_PROTEC             = 0,
    PERM_BMZ_DAITEM_BEKA        = 1,
    PERM_BMZ_C_TEC              = 2,
    PERM_BMZ_BOSCH              = 3,
    PERM_BMZ_HEKATRON_INTEGRAL  = 4,
    PERM_BMZ_SIEMENS_FX20XX     = 5,
    PERM_BMZ_ESSER_IQ8XXX       = 6,
    PERM_BMZ_DETECTOMAT_DC3500 	= 7,
    PERM_BMZ_NOTIFIER_NFXX00    = 8,
    PERM_BMZ_UGIS								= 9,
    PERM_BMZ_ESSER_FLEX					= 10,
    PERM_BMZ_TYCO_RBUS					= 11,
    PERM_BMZ_TELETEK						= 12,
    PERM_BMZ_BC600							= 13,
    PERM_BMZ_TYCO_PROFILE				= 14,
    PERM_BMZ_HERTEK_PENTA				= 15,
    PERM_BMZ_NSC_SOLUTION				= 16,
    PERM_BMZ_SCHRANER_REDBUS		= 17,
    PERM_BMZ_SIEMENS_SIGMASYS		= 18,
    PERM_BMZ_FPG_INTERFACE			= 19,

    /* 20-36 ungenutzt BMZ-Anpassung und Geraetewahl */

    /* Bit 37-47: Geräteauswahl */
    PERM_DEVICE_NETACCESSOR			= 37,
    PERM_DEVICE_BMZ_INTERFACE		= 38,
    PERM_DEVICE_BFBT 						= 39,
    PERM_DEVICE_UGIS_ESPA				= 40,
    PERM_DEVICE_FBT							= 41,
    PERM_DEVICE_FBF_C           = 42,
    PERM_DEVICE_WEBACCESSOR     = 43,
    PERM_DEVICE_SIT             = 44,
    PERM_DEVICE_FBF             = 45,
    PERM_DEVICE_FAT             = 46,
    PERM_DEVICE_UGIS_RM         = 47,

    /* Bit 48: Konfiguration */
    PERM_CONFIG_IN_1_2         = 48,

    /* 49-57 ungenutzt Konfiguration und Datenweitergabe */

    /* Bit 58-63: Datenweitergabe */
    PERM_DATA_BLUETOOTH         = 58,
    PERM_DATA_UGIS_MASTER       = 59,
    PERM_DATA_UGIS_TEILNEHMER   = 60,
    PERM_DATA_FORWARD_BMZ       = 61,
    PERM_DATA_MOBILEF           = 62,
    PERM_DATA_ESPA              = 63

} permission_bit_t;


bool checkLicence(void);


#endif /* SHARED_LICENSE_H_ */
