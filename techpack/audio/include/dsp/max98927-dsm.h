/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _MAX98927_DSM_H
#define _MAX98927_DSM_H

#include <linux/types.h>

#define DSM_CFG_WORDS		110
#define DSM_CALIB_WORDS		14
#define DSM_INFO_WORDS		8

int afe_dsm_rx_set_params(u8 *payload, int size);
int afe_dsm_rx_get_params(u8 *payload, int size);
int afe_dsm_set_calib(u8 *payload);
int afe_dsm_pre_calib(u8 *payload);
int afe_dsm_post_calib(u8 *payload);
int afe_dsm_get_calib(u8 *payload);
int afe_dsm_ramp_dn_cfg(u8 *payload, int delay_in_ms);
int afe_dsm_get_library_info(u8 *payload);

#endif
