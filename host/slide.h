/* slide.h - see slide.c.  SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING */
#ifndef SLIDE_H
#define SLIDE_H
#include <stdbool.h>
#include <stdint.h>
void slide_from(const uint32_t *base, int dx, int dy, int w, int h);
void slide_begin(void);
uint32_t *slide_over(uint32_t *p, int w, int h, int scale);
#endif
