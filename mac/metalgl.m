/*
 * metalgl.m - see metalgl.h, and host/gl.h: a PAINTER that is the Mac's GPU
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each program has two pictures in turn: while the GPU draws one, the program gets the other.
 * The edges are smooth, 4 samples for a pixel; those never leave the GPU's own tile memory.
 */
#import <Foundation/Foundation.h>
#import "metalgl.h"
#include "../host/gpu.h"
#include "../host/gl.h"

#define SAMPLES 4

static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static id<MTLRenderPipelineState> solid, dots;
static id<MTLDepthStencilState> depth[2][2][2];         /* look, change, equal too */
static id<MTLSamplerState> sampler;
static id<MTLTexture> white;                            /* for what has no texture */

@interface Drawing : NSObject
{
@public
	int w, h, turn;
	id<MTLTexture> many, deep, flat[2];
	id<MTLBuffer> out[2];
	id<MTLCommandBuffer> order[2];
}
@end

@implementation Drawing
@end

static void *metal_open(void)
{
	return (void *)CFBridgingRetain([Drawing new]);
}

static void metal_close(void *own)
{
	@autoreleasepool
	{
		Drawing *g = CFBridgingRelease(own);

		[g->order[0] waitUntilCompleted];
		[g->order[1] waitUntilCompleted];
	}
}

static id<MTLTexture> target(MTLPixelFormat f, int w, int h, int samples, MTLStorageMode mode)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:NO];

	if (samples > 1)
	{
		d.textureType = MTLTextureType2DMultisample;
		d.sampleCount = samples;
	}
	d.usage = MTLTextureUsageRenderTarget;
	d.storageMode = mode;
	return [device newTextureWithDescriptor:d];
}

static bool sized(Drawing *g, int w, int h)
{
	int i;

	if (g->w == w && g->h == h)
		return true;
	[g->order[0] waitUntilCompleted];
	[g->order[1] waitUntilCompleted];
	g->order[0] = g->order[1] = nil;
	g->w = g->h = 0;
	g->many = target(MTLPixelFormatBGRA8Unorm, w, h, SAMPLES, MTLStorageModeMemoryless);
	g->deep = target(MTLPixelFormatDepth32Float, w, h, SAMPLES, MTLStorageModeMemoryless);
	for (i = 0; i < 2; i++)
	{
		g->flat[i] = target(MTLPixelFormatBGRA8Unorm, w, h, 1, MTLStorageModePrivate);
		g->out[i] = [device newBufferWithLength:(NSUInteger)w * h * 4 options:MTLResourceStorageModeShared];
	}
	if (!g->many || !g->deep || !g->flat[0] || !g->flat[1] || !g->out[0] || !g->out[1])
		return false;
	g->w = w;
	g->h = h;
	return true;
}

static id<MTLTexture> skin(TEXTURE *t, id<MTLCommandBuffer> order)
{
	id<MTLTexture> x = (__bridge id<MTLTexture>)t->own;
	id<MTLBlitCommandEncoder> b;

	if (x && !t->changed)
		return x;
	if (!t->p || t->w < 1 || t->h < 1)
		return nil;
	/* a new one each time: the GPU may still draw with the old one, and keeps it until then */
	if (t->own)
		CFBridgingRelease(t->own);
	t->own = NULL;
	x = [device newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
	     width:t->w height:t->h mipmapped:t->w > 1 || t->h > 1]];
	if (!x)
		return nil;
	/* copied now, as the program may give it another picture before the GPU comes to this one */
	[x replaceRegion:MTLRegionMake2D(0, 0, t->w, t->h) mipmapLevel:0 withBytes:t->p bytesPerRow:(NSUInteger)t->w * 4];
	if (x.mipmapLevelCount > 1)
	{
		b = [order blitCommandEncoder];
		[b generateMipmapsForTexture:x];
		[b endEncoding];
	}
	t->own = (void *)CFBridgingRetain(x);
	t->changed = false;
	return x;
}

static void metal_forget(TEXTURE *t)
{
	if (t->own)
		CFBridgingRelease(t->own);
	t->own = NULL;
}

static bool metal_draw(void *own, const SCENE *s)
{
	Drawing *g = (__bridge Drawing *)own;
	bool good = true;

	@autoreleasepool
	{
		MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
		id<MTLCommandBuffer> order;
		id<MTLRenderCommandEncoder> e;
		id<MTLBlitCommandEncoder> b;
		int i, turn;

		if (!sized(g, s->w, s->h))
			return false;
		turn = g->turn = !g->turn;
		[g->order[turn] waitUntilCompleted];
		order = [queue commandBuffer];
		if (!order)
			return false;
		for (i = 0; i < s->draws; i++)
			if (s->draw[i].texture)
				skin(s->draw[i].texture, order);

		pass.colorAttachments[0].texture = g->many;
		pass.colorAttachments[0].resolveTexture = g->flat[turn];
		pass.colorAttachments[0].loadAction = MTLLoadActionClear;
		pass.colorAttachments[0].storeAction = MTLStoreActionMultisampleResolve;
		pass.colorAttachments[0].clearColor = MTLClearColorMake(s->clear[0] * s->clear[3], s->clear[1] * s->clear[3],
		                                                       s->clear[2] * s->clear[3], s->clear[3]);
		pass.depthAttachment.texture = g->deep;
		pass.depthAttachment.loadAction = MTLLoadActionClear;
		pass.depthAttachment.storeAction = MTLStoreActionDontCare;
		pass.depthAttachment.clearDepth = 1.0;
		e = [order renderCommandEncoderWithDescriptor:pass];
		[e setFragmentSamplerState:sampler atIndex:0];

		for (i = 0; i < s->draws && good; i++)
		{
			const DRAW *d = &s->draw[i];
			size_t at = 0;
			id<MTLBuffer> c = metal_find(d->corner, &at);
			id<MTLTexture> x = d->texture ? (__bridge id<MTLTexture>)d->texture->own : nil;
			WORLD w = d->world;
			int blend = d->blend, vw = d->vw ? d->vw : s->w, vh = d->vw ? d->vh : s->h;
			MTLViewport v = { d->vx, s->h - (d->vy + vh), vw, vh, 0, 1 };

			if (!c)
			{
				good = false;
				break;
			}
			if (!d->count)
				continue;
			if (!x)
				w.flags &= ~W_TEXTURE;
			[e setRenderPipelineState:d->what == D_POINTS ? dots : solid];
			[e setDepthStencilState:depth[d->depth][d->write][d->equal]];
			[e setCullMode:d->cull == 1 ? MTLCullModeBack : d->cull == 2 ? MTLCullModeFront : MTLCullModeNone];
			[e setFrontFacingWinding:d->clockwise ? MTLWindingClockwise : MTLWindingCounterClockwise];
			[e setViewport:v];
			[e setVertexBuffer:c offset:at atIndex:0];
			[e setVertexBytes:&w length:sizeof(w) atIndex:1];
			[e setFragmentBytes:&w length:sizeof(w) atIndex:0];
			[e setFragmentBytes:&blend length:sizeof(blend) atIndex:1];
			[e setFragmentTexture:x ? x : white atIndex:0];
			[e drawPrimitives:d->what == D_TRIANGLES ? MTLPrimitiveTypeTriangle : d->what == D_LINES ?
			 MTLPrimitiveTypeLine : MTLPrimitiveTypePoint vertexStart:d->first vertexCount:d->count];
		}
		[e endEncoding];
		if (!good)
			return false;                   /* never committed */

		b = [order blitCommandEncoder];
		[b copyFromTexture:g->flat[turn] sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
		 sourceSize:MTLSizeMake(s->w, s->h, 1) toBuffer:g->out[turn] destinationOffset:0
		 destinationBytesPerRow:(NSUInteger)s->w * 4 destinationBytesPerImage:(NSUInteger)s->w * s->h * 4];
		[b endEncoding];
		[order addCompletedHandler:^(id<MTLCommandBuffer> x) { metal_spent(FOR_3D, x); }];
		[order commit];
		g->order[turn] = order;
	}
	return true;
}

static const uint32_t *metal_ready(void *own, int *w, int *h)
{
	Drawing *g = (__bridge Drawing *)own;
	id<MTLCommandBuffer> o = g->order[g->turn];

	*w = g->w;
	*h = g->h;
	if (!o)
		return NULL;
	[o waitUntilCompleted];
	if (o.status != MTLCommandBufferStatusCompleted)
	{
		NSLog(@"GPU: 3D: %@", o.error);
		return NULL;
	}
	return g->out[g->turn].contents;        /* 0xAARRGGBB, as BGRA is in memory */
}

static const PAINTER metal = { metal_open, metal_close, metal_draw, metal_ready, metal_forget, true };

static id<MTLRenderPipelineState> pipeline(id<MTLLibrary> all, NSString *corner, NSString *pixel, NSError **err)
{
	MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
	MTLRenderPipelineColorAttachmentDescriptor *c = d.colorAttachments[0];

	d.vertexFunction = [all newFunctionWithName:corner];
	d.fragmentFunction = [all newFunctionWithName:pixel];
	d.rasterSampleCount = SAMPLES;
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
	/* the pixels come with their alpha in them: this is right for all of B_xxx */
	c.pixelFormat = MTLPixelFormatBGRA8Unorm;
	c.blendingEnabled = YES;
	c.sourceRGBBlendFactor = MTLBlendFactorOne;
	c.sourceAlphaBlendFactor = MTLBlendFactorOne;
	c.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	c.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	return [device newRenderPipelineStateWithDescriptor:d error:err];
}

bool metal_gl_start(id<MTLDevice> dev, NSString *res)
{
	NSString *a = [NSString stringWithContentsOfFile:[res stringByAppendingPathComponent:@"shade.h"]
	               encoding:NSUTF8StringEncoding error:nil];
	NSString *b = [NSString stringWithContentsOfFile:[res stringByAppendingPathComponent:@"gl.metal"]
	               encoding:NSUTF8StringEncoding error:nil];
	MTLSamplerDescriptor *s = [MTLSamplerDescriptor new];
	id<MTLLibrary> all;
	NSError *err = nil;
	int i, j, k;

	if (!a || !b)
		return false;
	device = dev;
	all = [device newLibraryWithSource:[a stringByAppendingString:b] options:nil error:&err];
	if (all)
		solid = pipeline(all, @"gl_corner", @"gl_pixel", &err);
	if (solid)
		dots = pipeline(all, @"gl_dot", @"gl_round", &err);
	if (!dots)
	{
		NSLog(@"GPU: 3D: %@", err.localizedDescription);
		return false;
	}
	for (i = 0; i < 2; i++)
		for (j = 0; j < 2; j++)
			for (k = 0; k < 2; k++)
			{
				MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];

				d.depthCompareFunction = !i ? MTLCompareFunctionAlways : k ? MTLCompareFunctionLessEqual : MTLCompareFunctionLess;
				d.depthWriteEnabled = j;
				depth[i][j][k] = [device newDepthStencilStateWithDescriptor:d];
			}
	s.minFilter = s.magFilter = MTLSamplerMinMagFilterLinear;
	s.mipFilter = MTLSamplerMipFilterLinear;
	s.sAddressMode = s.tAddressMode = MTLSamplerAddressModeRepeat;
	s.maxAnisotropy = 8;
	sampler = [device newSamplerStateWithDescriptor:s];
	white = [device newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
	         width:1 height:1 mipmapped:NO]];
	queue = [device newCommandQueue];
	if (!queue || !sampler || !white)
		return false;
	gl_gpu = &metal;
	return true;
}
