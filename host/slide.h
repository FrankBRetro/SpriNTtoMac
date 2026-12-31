/* slide.h - see slide.c.  SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING */
#ifndef SLIDE_H
#define SLIDE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* to workspace 'to'; up: it comes up over the one that is shown, else that goes down */
void slide_to(int to, bool up);
void slide_ready(int ws);               /* that one is shown now */
bool slide_on(void);
/* p, the picture that comes next, or one instead of it; old: the one before it */
const uint32_t *slide_over(const uint32_t *p, size_t *pitch, unsigned *w, unsigned *h, int *scale,
                           const uint32_t *old, int old_w, int old_h, int old_scale);
#endif
