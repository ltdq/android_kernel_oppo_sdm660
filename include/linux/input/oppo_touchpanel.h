/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_INPUT_OPPO_TOUCHPANEL_H
#define _LINUX_INPUT_OPPO_TOUCHPANEL_H

#ifdef CONFIG_TOUCHPANEL_OPPO
int tp_gesture_enable_flag(void);
#else
static inline int tp_gesture_enable_flag(void)
{
	return 0;
}
#endif

#endif
