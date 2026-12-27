/*
 * metalgl.h - 3D by the Mac's GPU
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import <Metal/Metal.h>

/* the buffer of gpu_room() that p is in (gpu.m) */
id<MTLBuffer> metal_find(const void *p, size_t *offset);
/* it has worked for this: FOR_xxx of host/gpu.h */
void metal_spent(int what, id<MTLCommandBuffer> order);
/* sets gl_gpu, if all goes well */
bool metal_gl_start(id<MTLDevice> device, NSString *resources);
