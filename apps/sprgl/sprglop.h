/*
 * sprglop.h - what a program with SprGL sends to SpriNTtoMac.  Only sprgl.c and the Mac's side
 * (host/gl.c) need this; programs want sprgl.h.
 *
 * SprGL.  Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The native feature SPRINTTOMAC + GL_FEATURE, in supervisor mode, with these long words:
 *   GLN_THERE                          the version of this, or 0
 *   GLN_OPEN                           a context for the program: its number, or 0
 *   GLN_RUN, context, address, longs   commands, see below.  0: something was wrong
 *   GLN_SHOW, context, w, h            draw what has come since the last time, w x h pixels.  1: there is a
 *                                      picture for GLN_COPY, that of the last time (the GPU
 *                                      works while the program goes on); 0: not yet
 *   GLN_COPY, context, screen, x << 16 | y (of the picture), x1 << 16 | y1, x2 << 16 | y2 (what part)
 *   GLN_CLOSE, context
 *   GLN_INFO, context, 0               1: a GPU draws; 0: the processor.  1: triangles of the last picture
 *   GLN_SCENE, context, address        a live picture (host/scenes) in place of a drawing: nine longs, the scene,
 *                                      w, h, time in ms, time of day 0 to 1000 or -1, quality 1 to 3, turn and
 *                                      look -1000 to 1000, 1: by the processor.  0: not yet; 1: there is a
 *                                      picture for GLN_COPY, 2: and it is a new one
 *   GLN_BY, context, 0 or 1            1: by the GPU, if there is one; 0: by the processor
 *
 * A command is a long, its number << 16 | how many longs follow, and these.  f: a float, as the 68k has it.
 */
#ifndef SPRGLOP_H
#define SPRGLOP_H

#define GL_FEATURE 112

enum { GLN_THERE, GLN_OPEN, GLN_RUN, GLN_SHOW, GLN_COPY, GLN_CLOSE, GLN_INFO, GLN_BY, GLN_SCENE };

enum
{
    GLC_BEGIN = 1,      /* mode */
    GLC_END,
    GLC_VERTEX,         /* f x, y, z */
    GLC_NORMAL,         /* f x, y, z */
    GLC_COLOR,          /* f r, g, b, a */
    GLC_TEXCOORD,       /* f u, v */
    GLC_MATRIXMODE,     /* mode */
    GLC_LOADMATRIX,     /* 16 f */
    GLC_MULTMATRIX,     /* 16 f */
    GLC_PUSH,
    GLC_POP,
    GLC_TRANSLATE,      /* f x, y, z */
    GLC_ROTATE,         /* f angle, x, y, z */
    GLC_SCALE,          /* f x, y, z */
    GLC_ENABLE,         /* what, 0 or 1 */
    GLC_LIGHT,          /* 0..., what, 4 f */
    GLC_MATERIAL,       /* what, 4 f */
    GLC_LIGHTMODEL,     /* what, 4 f */
    GLC_FOG,            /* what, 4 f */
    GLC_BLENDFUNC,      /* source, destination */
    GLC_DEPTHFUNC,      /* what */
    GLC_DEPTHMASK,      /* 0 or 1 */
    GLC_CULLFACE,       /* which */
    GLC_FRONTFACE,      /* which */
    GLC_SHADEMODEL,     /* what */
    GLC_POINTSIZE,      /* f */
    GLC_CLEARCOLOR,     /* 4 f */
    GLC_CLEAR,          /* mask */
    GLC_VIEWPORT,       /* x, y, w, h */
    GLC_BINDTEXTURE,    /* number */
    GLC_TEXIMAGE,       /* w, h, 3 or 4 bytes a pixel, address */
    GLC_DELTEXTURE,     /* number */
    GLC_NEWLIST,        /* number, mode */
    GLC_ENDLIST,
    GLC_CALLLIST,       /* number */
    GLC_DELLIST,        /* number */
    GLC_ARRAYS,         /* mode, first, count, type of the indices or 0, their address, and */
                        /* address, bytes to the next one of: vertices, normals, colours (4 f), texture coordinates */
    GLC_LAST
};

#endif
