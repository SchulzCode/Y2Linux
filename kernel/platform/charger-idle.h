/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef Y2_CHARGER_IDLE_H
#define Y2_CHARGER_IDLE_H
#include <linux/types.h>
bool y2_charger_dormant_blocked(void);
/* A 24-bit stream is running: the charger's poll slows and most polls skip the PMIC sampling (mt6323-charger.c). */
void y2_charger_stream_quiet(bool on);
#endif
