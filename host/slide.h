/* slide.h - see slide.c.  SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING */
#ifndef SLIDE_H
#define SLIDE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* to that workspace, which lies there on the map (0, 0: the picture does not glide).  Across, base has the
 * screens that it passes over: the one beside the old one, and the one above or below that; and
 * their width << 16 | height */
void slide_to(int to, int dx, int dy, const uint32_t *base);
void slide_ready(int ws);               /* that one is shown now */
bool slide_on(void);
/* p, the picture that comes next, or the old one, the one before it */
const uint32_t *slide_over(const uint32_t *p, size_t *pitch, unsigned *w, unsigned *h, int *scale,
                           const uint32_t *old, int old_w, int old_h, int old_scale);
#endif
