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
	{ @"plain", @"smaller", @"across", @"downwards", @"glass", @"bar", @"twice", @"once", @"fly", @"keep", @"water", @"live", @"finer", @"lens" };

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

/* ---- how busy it is ---- */

static _Atomic uint64_t spent[GPU_FOR];

void metal_spent(int what, id<MTLCommandBuffer> o)
{
	double t = o.GPUEndTime - o.GPUStartTime;

	if (t > 0 && t < 10)
		spent[what] += (uint64_t)(t * 1e9);
}

static void use(GPUUSE *u)
{
	int i;

	@autoreleasepool
	{
		for (i = 0; i < GPU_FOR; i++)
			u->ns[i] = spent[i];
		snprintf(u->name, sizeof(u->name), "%s", device.name.UTF8String);
	}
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
		metal_spent(FOR_WINDOWS, order);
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

/* ---- live pictures: host/scenes/ ----
 *
 * Each one is a program of its own, translated when it is asked for the first time.  They have a
 * queue of their own, and nobody waits for them.
 */

#define SCENES 16

static NSString *resources;
static id<MTLCommandQueue> scene_queue;
static __strong id<MTLComputePipelineState> scene_program[SCENES];
static _Atomic int scene_ready[SCENES];                 /* 0: not asked for, 1: being translated, 2: there, -1: it failed */

/*
 * A picture is made in strips of a few ms, one after the other.  The GPU does not leave what it
 * has begun, so while one of 30 ms is made the windows, and the mouse, would stand still.
 */
#define STRIP 0.003                                     /* seconds */
static _Atomic int scene_rows[SCENES];                  /* so many lines take that long */

@interface Ticket : NSObject
{
@public
	int scene, next;                                /* the line that comes next */
	LIVEPIC pic;
	id<MTLBuffer> to;
	size_t at;
	_Atomic int state;                              /* 0: it is being made, 1: complete, -1: it failed */
}
@end

@implementation Ticket
@end

static void translate(int n)
{
	NSString *folder = [resources stringByAppendingPathComponent:@"scenes"], *file = [NSString stringWithUTF8String:live_file(n)];
	NSString *a = [NSString stringWithContentsOfFile:[folder stringByAppendingPathComponent:@"scene.h"] encoding:NSUTF8StringEncoding error:nil];
	NSString *b = [NSString stringWithContentsOfFile:[folder stringByAppendingPathComponent:[file stringByAppendingString:@".h"]]
	               encoding:NSUTF8StringEncoding error:nil];
	NSString *all = @"\nkernel void picture(uint2 at [[thread_position_in_grid]], constant live::LIVE &s [[buffer(0)]], device uint *to [[buffer(1)]],\n"
	                 "                    constant uint &from [[buffer(2)]])\n"
	                 "{\n"
	                 "	uint2 g = uint2(at.x, at.y + from);\n"
	                 "	float2 p = float2((float(g.x) * 2.0f + 1.0f - float(s.w)) / float(s.h), 1.0f - (float(g.y) * 2.0f + 1.0f) / float(s.h));\n"
	                 "	float3 c = clamp(live::scene(p, s), 0.0f, 1.0f) * 255.0f + 0.5f;\n"
	                 "	to[g.y * uint(s.w) + g.x] = 0xff000000u | uint(c.x) << 16 | uint(c.y) << 8 | uint(c.z);\n"
	                 "}\n";

	scene_ready[n] = 1;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
		NSError *e = nil;
		id<MTLLibrary> l = nil;
		id<MTLFunction> k;

		if (a && b)
			l = [device newLibraryWithSource:[NSString stringWithFormat:@"%@\nnamespace live\n{\n%@\n}\n%@", a, b, all] options:nil error:&e];
		k = [l newFunctionWithName:@"picture"];
		if (k)
			scene_program[n] = [device newComputePipelineStateWithFunction:k error:&e];
		if (!scene_program[n])
			NSLog(@"GPU: live picture %@: %@", file, e.localizedDescription);
		scene_ready[n] = scene_program[n] ? 2 : -1;
	});
}

static void strip(Ticket *t)
{
	@autoreleasepool
	{
		id<MTLComputePipelineState> p = scene_program[t->scene];
		id<MTLCommandBuffer> order = [scene_queue commandBuffer];
		id<MTLComputeCommandEncoder> e = [order computeCommandEncoder];
		NSUInteger w = p.threadExecutionWidth;
		uint32_t from = (uint32_t)t->next;
		int rows = scene_rows[t->scene];

		rows = rows < 8 ? 32 : rows;
		rows = rows > t->pic.h - t->next ? t->pic.h - t->next : rows;
		t->next += rows;
		[e setComputePipelineState:p];
		[e setBytes:&t->pic length:sizeof(t->pic) atIndex:0];
		[e setBuffer:t->to offset:t->at atIndex:1];
		[e setBytes:&from length:sizeof(from) atIndex:2];
		[e dispatchThreads:MTLSizeMake(t->pic.w, rows, 1) threadsPerThreadgroup:MTLSizeMake(w, p.maxTotalThreadsPerThreadgroup / w, 1)];
		[e endEncoding];
		[order addCompletedHandler:^(id<MTLCommandBuffer> x)
		{
			double took = x.GPUEndTime - x.GPUStartTime;

			metal_spent(FOR_LIVE, x);
			if (x.status != MTLCommandBufferStatusCompleted)
			{
				NSLog(@"GPU: live picture: %@", x.error);
				t->state = -1;
				return;
			}
			if (took > 0 && took < 1 && rows >= 8)
			{
				double now = rows * STRIP / took, was = scene_rows[t->scene] < 8 ? 32 : scene_rows[t->scene];

				now = now > was * 2 ? was * 2 : now;    /* the sky is quicker than the sea */
				scene_rows[t->scene] = now < 8 ? 8 : now > 4096 ? 4096 : (int)now;
			}
			if (t->next < t->pic.h)
				strip(t);
			else
				t->state = 1;
		}];
		[order commit];
	}
}

static void *new_scene(int n, const LIVEPIC *s, uint32_t *to)
{
	Ticket *t;

	if (n < 0 || n >= SCENES || scene_ready[n] < 0)
		return NULL;
	if (scene_ready[n] < 2)
	{
		/* all of them at once: then the next one is there when the user wants it */
		if (!scene_ready[n])
			for (int i = 0; i < live_scenes() && i < SCENES; i++)
				if (!scene_ready[i])
					translate(i);
		return NULL;
	}
	t = [Ticket new];
	t->to = metal_find(to, &t->at);
	if (!t->to || s->w < 1 || s->h < 1)
		return NULL;
	t->scene = n;
	t->pic = *s;
	strip(t);
	return (void *)CFBridgingRetain(t);
}

static bool no_scene(int n)
{
	return n < 0 || n >= SCENES || scene_ready[n] < 0;
}

static int state_of_scene(void *ticket)
{
	int state = ((__bridge Ticket *)ticket)->state;

	if (state)
		CFBridgingRelease(ticket);
	return state;
}

static const GPU metal = { new_room, no_room, begin, step, finish, new_scene, no_scene, use, state_of_scene };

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
	[c addCompletedHandler:^(id<MTLCommandBuffer> x) { metal_spent(FOR_WINDOWS, x); done(); }];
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
	scene_queue = [device newCommandQueue];
	resources = res;
	NSLog(@"GPU: %@", device.name);
	gpu = &metal;
	if (!metal_gl_start(device, res))
		NSLog(@"GPU: 3D is drawn by the processor");
	return true;
}
