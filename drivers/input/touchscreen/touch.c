// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) OPPO Mobile Communication Corp., Ltd. */

#include <soc/oppo/oppo_project.h>

#include "oppo_touchscreen/touchpanel_common.h"

int tp_util_get_vendor(struct hw_resource *hw_res, struct panel_info *panel)
{
	unsigned int project = get_project();
	const char *firmware;

	switch (project) {
	case OPPO_16103:
		panel->tp_type = TP_JDI;
		firmware = "S3320_JDI";
		break;
	case OPPO_16051:
	case OPPO_16118:
	case OPPO_17011:
	case OPPO_17021:
		panel->tp_type = TP_SAMSUNG;
		firmware = "S3508_SYNAPTICS";
		break;
	default:
		return -ENODEV;
	}

	snprintf(panel->fw_name, MAX_FW_NAME_LENGTH,
		 "tp/%u/%u_FW_%s.img", project, project, firmware);
	snprintf(panel->test_limit_name, sizeof(panel->test_limit_name),
		 "tp/%u/%u_Limit_data.img", project, project);
	strscpy(panel->manufacture_info.manufacture,
		panel->tp_type == TP_JDI ? "JDI" : "SAMSUNG",
		MAX_DEVICE_MANU_LENGTH);
	return 0;
}
