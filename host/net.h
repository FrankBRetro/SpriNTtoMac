/*
 * net.h - the Mac's network for the programs in the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef NET_H
#define NET_H

#include <stdint.h>
#include <stdbool.h>

void net_init(bool allowed);            /* the setting network=0 or 1 */
int net_sockets(void);                  /* how many are open */
bool net_native(uint32_t what, uint32_t arg, uint32_t *ret);
void net_stop(void);                    /* the machine starts again */

#endif
