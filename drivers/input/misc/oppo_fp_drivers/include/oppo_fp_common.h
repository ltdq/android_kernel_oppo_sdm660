/************************************************************************************
** OPPO fingerprint driver
** Copyright (C), 2008-2016, OPPO Mobile Comm Corp., Ltd
**
** Description:
**          fingerprint compatibility configuration
**
** Version: 1.0
** Date created: 18:03:11, 23/07/2016
** Author: Ziqing.guo@Prd.BaseDrv
**
** --------------------------- Revision History: --------------------------------
**  <author>                 <data>                        <desc>
**  Ziqing.guo   2016/07/23           create the file
**  Hongdao.yu   2017/03/09           add FP_FPC gpio_id0 fp_id0
**  Hongdao.yu   2017/03/22           remake ID match code
**  Ziqing.guo   2017/04/29           add for displaying secure boot switch
**  Bin.Li       2017/12/12           remove secure part
**  Ziqing.guo   2019/02/12           modify FP_ID_MAX_LENGTH (20 -> 60)
**  Qing.Guan    2019/04/01           add for egis optical fp
************************************************************************************/

#ifndef _OPPO_FP_COMMON_H_
#define _OPPO_FP_COMMON_H_

#include <linux/platform_device.h>

#define FP_ID_MAX_LENGTH 60 /* Maximum length of /proc/fp_id. */

typedef enum {
	FP_FPC_1022,
	FP_FPC_1023,
	FP_FPC_1140,
	FP_FPC_1260,
	FP_FPC_1270,
	FP_GOODIX_5658,
	FP_FPC_1511,
	FP_GOODIX_3268,
	FP_GOODIX_5288,
	FP_GOODIX_5298,
	FP_GOODIX_5228,
	FP_GOODIX_OPTICAL_95,
	FP_GOODIX_5298_GLASS,
	FP_SILEAD_OPTICAL_70,
	FP_FPC_1023_GLASS,
	FP_EGIS_OPTICAL_ET713,
	FP_UNKNOWN,
} fp_vendor_t;

int get_fpsensor_type(void);

#endif /* _OPPO_FP_COMMON_H_ */
