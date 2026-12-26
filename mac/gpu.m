/*
 * gpu.m - see gpu.h, and host/gpu.h: its steps, done by Metal
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * On these Macs the processors and the GPU have the same memory: nothing is copied, the GPU
 * works on what the machine has drawn.
 */
#import <Metal/Metal.h>
#include <pthread.h>
#import "gpu.h"
#import "metalgl.h"
#include "../host/gpu.h"

#define ROOMS 2048

static id<MTLDevice> device;
static id<MTLCommandQueue> queue, screen_queue;
static id<MTLComputePipelineState> program[GPU_STEPS];
static id<MTLRenderPipelineState> show;
static NSString *const name[GPU_STEPS] =
	{ @"plain", @"smaller", @"across", @"downwards", @"glass", @"bar", @"twice", @"once", @"fly", @"keep", @"water" };

/* ---- memory ---- */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static __strong id<MTLBuffer> room[ROOMS];
static int rooms;

static void *new_room(size_t bytes)
{
	void *p = NULL;
	int i;

	@autoreleasepool
	{
		id<MTLBuffer> b = bytes ? [device newBufferWithLength:bytes options:MTLResourceStorageModeShared] : nil;

		pthread_mutex_lock(&lock);
		for (i = 0; b && i < ROOMS && room[i]; i++)
			;
		if (b && i < ROOMS)
		{
			room[i] = b;
			rooms = i >= rooms ? i + 1 : rooms;
			p = b.contents;
		}
		pthread_mutex_unlock(&lock);
	}
	return p;
}

/* the one that p is in */
id<MTLBuffer> metal_find(const void *p, size_t *offset)
{
	id<MTLBuffer> b = nil;
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; p && i < rooms; i++)
	{
		const char *from = room[i] ? room[i].contents : NULL;

		if (from && (const char *)p >= from && (const char *)p < from + room[i].length)
		{
			b = room[i];
			*offset = (const char *)p - from;
			break;
		}
	}
	pthread_mutex_unlock(&lock);
	return b;
}

static void no_room(void *p)
{
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; i < rooms; i++)
		if (room[i] && room[i].contents == p)
		{
			room[i] = nil;
			break;
		}
	pthread_mutex_unlock(&lock);
}

/* ---- the steps ---- */

static id<MTLCommandBuffer> order;
static id<MTLComputeCommandEncoder> steps;

static void begin(void)
{
	@autoreleasepool
	{
		[steps endEncoding];
		order = [queue commandBuffer];
		steps = [order computeCommandEncoder];
	}
}

static bool step(int what, const STEP *o, void *const *r, int n)
{
	int i;

	@autoreleasepool
	{
		id<MTLComputePipelineState> p = program[what];
		NSUInteger w = p.threadExecutionWidth;

		if (!steps)
			return false;
		[steps setComputePipelineState:p];
		[steps setBytes:o length:sizeof(*o) atIndex:0];
		for (i = 0; i < n; i++)
		{
			size_t at = 0;
			id<MTLBuffer> b = metal_find(r[i], &at);

			if (r[i] && !b)
				return false;
			[steps setBuffer:b offset:at atIndex:i + 1];
		}
		[steps dispatchThreads:MTLSizeMake(o->x2 - o->x1, o->y2 - o->y1, 1)
		 threadsPerThreadgroup:MTLSizeMake(w, p.maxTotalThreadsPerThreadgroup / w, 1)];
	}
	return true;
}

static bool finish(void)
{
	bool good;

	@autoreleasepool
	{
		[steps endEncoding];
		[order commit];
		[order waitUntilCompleted];
		good = order.status == MTLCommandBufferStatusCompleted;
		if (!good)
		{
			NSLog(@"GPU: %@: the processor goes on without it", order.error);
			gpu_stop = true;
		}
		steps = nil;
		order = nil;
	}
	return good;
}

static const GPU metal = { new_room, no_room, begin, step, finish };

/* ---- the picture ---- */

typedef struct
{
	int w, h;
	float sx, sy;
	int soft;
} SHOW;

CAMetalLayer *metal_layer(void)
{
	CAMetalLayer *l;

	if (!device)
		return nil;
	l = [CAMetalLayer layer];
	l.device = device;
	l.pixelFormat = MTLPixelFormatBGRA8Unorm;
	l.framebufferOnly = YES;
	l.opaque = YES;
	l.colorspace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
	return l;
}

bool metal_show(CAMetalLayer *l, uint32_t *pixels, int w, int h, NSSize size, bool soft, void (^done)(void))
{
	SHOW s = { w, h, w / size.width, h / size.height, soft };
	size_t at = 0;
	id<MTLBuffer> b = metal_find(pixels, &at);
	id<CAMetalDrawable> d;
	id<MTLCommandBuffer> c;
	id<MTLRenderCommandEncoder> e;
	MTLRenderPassDescriptor *pass;

	if (!b || size.width < 1 || size.height < 1)
		return false;
	if (l.drawableSize.width != size.width || l.drawableSize.height != size.height)
		l.drawableSize = size;
	d = [l nextDrawable];
	if (!d)
		return false;
	pass = [MTLRenderPassDescriptor renderPassDescriptor];
	pass.colorAttachments[0].texture = d.texture;
	pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
	pass.colorAttachments[0].storeAction = MTLStoreActionStore;
	c = [screen_queue commandBuffer];
	e = [c renderCommandEncoderWithDescriptor:pass];
	[e setRenderPipelineState:show];
	[e setFragmentBytes:&s length:sizeof(s) atIndex:0];
	[e setFragmentBuffer:b offset:at atIndex:1];
	[e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[e endEncoding];
	[c addCompletedHandler:^(id<MTLCommandBuffer> x) { (void)x; done(); }];
	[c presentDrawable:d];
	[c commit];
	return true;
}

/* ---- */

static bool give_up(NSString *why)
{
	NSLog(@"GPU: %@: the processor does it", why);
	device = nil;
	return false;
}

bool metal_start(NSString *res)
{
	NSString *a = [NSString stringWithContentsOfFile:[res stringByAppendingPathComponent:@"pixel.h"]
	               encoding:NSUTF8StringEncoding error:nil];
	NSString *b = [NSString stringWithContentsOfFile:[res stringByAppendingPathComponent:@"gpu.metal"]
	               encoding:NSUTF8StringEncoding error:nil];
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	id<MTLLibrary> all;
	NSError *err = nil;
	int i;

	device = MTLCreateSystemDefaultDevice();
	if (!device)
		return give_up(@"there is no Metal");
	if (!device.hasUnifiedMemory || ![device supportsFamily:MTLGPUFamilyApple4])
		return give_up(@"it has its own memory");
	if (!a || !b)
		return give_up(@"pixel.h or gpu.metal is missing");
	all = [device newLibraryWithSource:[a stringByAppendingString:b] options:nil error:&err];
	if (!all)
		return give_up(err.localizedDescription);
	for (i = 0; i < GPU_STEPS; i++)
	{
		id<MTLFunction> f = [all newFunctionWithName:name[i]];

		program[i] = f ? [device newComputePipelineStateWithFunction:f error:&err] : nil;
		if (!program[i])
			return give_up([NSString stringWithFormat:@"%@: %@", name[i], err.localizedDescription]);
	}
	d.vertexFunction = [all newFunctionWithName:@"show_corner"];
	d.fragmentFunction = [all newFunctionWithName:@"show_pixel"];
	d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
	show = [device newRenderPipelineStateWithDescriptor:d error:&err];
	if (!show)
		return give_up(err.localizedDescription);
	queue = [device newCommandQueue];
	screen_queue = [device newCommandQueue];
	NSLog(@"GPU: %@", device.name);
	gpu = &metal;
	if (!metal_gl_start(device, res))
		NSLog(@"GPU: 3D is drawn by the processor");
	return true;
}
