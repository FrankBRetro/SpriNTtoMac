/*
 * soft3d.c - see soft3d.h
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include <stdlib.h>
#include <string.h>
#include "soft3d.h"

MESH *mesh_new(int points, int faces)
{
    MESH *m = calloc(1, sizeof(MESH));

    if (!m)
        exit(1);
    m->points = points;
    m->faces = faces;
    m->p = calloc(points, sizeof(VEC));
    m->n = calloc(points, sizeof(VEC));
    m->f = calloc(faces, sizeof(*m->f));
    m->sx = calloc(points, sizeof(float) * 5);
    if (!m->p || !m->n || !m->f || !m->sx)
        exit(1);
    m->sy = m->sx + points;
    m->sz = m->sy + points;
    m->l = m->sz + points;
    m->s = m->l + points;

    return m;
}


static VEC cross_of(const VEC *a, const VEC *b, const VEC *c)
{
    VEC u, v, n;

    u.x = b->x - a->x; u.y = b->y - a->y; u.z = b->z - a->z;
    v.x = c->x - a->x; v.y = c->y - a->y; v.z = c->z - a->z;
    n.x = u.y * v.z - u.z * v.y;
    n.y = u.z * v.x - u.x * v.z;
    n.z = u.x * v.y - u.y * v.x;

    return n;
}


static void unit(VEC *n)
{
    float l = sqrtf(n->x * n->x + n->y * n->y + n->z * n->z);

    if (l > 1e-9f)
    {
        n->x /= l;
        n->y /= l;
        n->z /= l;
    }
}


#define PLACES 4096

static unsigned int place(const VEC *p)
{
    long x = (long)floorf(p->x * 512 + 0.5f), y = (long)floorf(p->y * 512 + 0.5f), z = (long)floorf(p->z * 512 + 0.5f);

    return (unsigned long)(x * 73856093L ^ y * 19349663L ^ z * 83492791L) % PLACES;
}


void mesh_normals(MESH *m)
{
    int *first = malloc(PLACES * sizeof(int)), *next = malloc(m->points * sizeof(int));
    int i, k, h;
    VEC n, *sum = calloc(m->points, sizeof(VEC));

    if (!first || !next || !sum)
        exit(1);
    for (i = 0; i < m->faces; i++)
    {
        n = cross_of(&m->p[m->f[i][0]], &m->p[m->f[i][1]], &m->p[m->f[i][2]]);
        for (k = 0; k < 3; k++)
        {
            VEC *s = &sum[m->f[i][k]];

            s->x += n.x;
            s->y += n.y;
            s->z += n.z;
        }
    }
    /* where two patches meet, each has points of its own: they get the same */
    for (i = 0; i < PLACES; i++)
        first[i] = -1;
    for (i = 0; i < m->points; i++)
    {
        h = place(&m->p[i]);
        next[i] = first[h];
        first[h] = i;
    }
    for (i = 0; i < m->points; i++)
    {
        n.x = n.y = n.z = 0;
        for (k = first[place(&m->p[i])]; k >= 0; k = next[k])
            if (fabsf(m->p[k].x - m->p[i].x) + fabsf(m->p[k].y - m->p[i].y) + fabsf(m->p[k].z - m->p[i].z) < 0.002f)
            {
                n.x += sum[k].x;
                n.y += sum[k].y;
                n.z += sum[k].z;
            }
        unit(&n);
        m->n[i] = n;
    }
    free(first);
    free(next);
    free(sum);
}


MESH *mesh_grid(int u, int v, void (*at)(float u, float v, VEC *p))
{
    MESH *m = mesh_new((u + 1) * (v + 1), u * v * 2);
    int i, k, f = 0, a;

    for (i = 0; i <= u; i++)
        for (k = 0; k <= v; k++)
            at((float)(i % u == 0 && i ? u : i) / u, (float)k / v, &m->p[i * (v + 1) + k]);
    for (i = 0; i < u; i++)
        for (k = 0; k < v; k++)
        {
            a = i * (v + 1) + k;
            m->f[f][0] = a;
            m->f[f][1] = a + v + 1;
            m->f[f++][2] = a + 1;
            m->f[f][0] = a + 1;
            m->f[f][1] = a + v + 1;
            m->f[f++][2] = a + v + 2;
        }
    mesh_normals(m);

    return m;
}


void pose_turn(POSE *p, float ax, float ay, float az)
{
    float cx = cosf(ax), sx = sinf(ax), cy = cosf(ay), sy = sinf(ay), cz = cosf(az), sz = sinf(az);

    p->m[0][0] = cy * cz;
    p->m[0][1] = -cy * sz;
    p->m[0][2] = sy;
    p->m[1][0] = sx * sy * cz + cx * sz;
    p->m[1][1] = -sx * sy * sz + cx * cz;
    p->m[1][2] = -sx * cy;
    p->m[2][0] = -cx * sy * cz + sx * sz;
    p->m[2][1] = cx * sy * sz + sx * cz;
    p->m[2][2] = cx * cy;
}


void s3_begin(VIEW *v)
{
    long i, n = (long)v->line * v->h;

    memset(v->pix, 0, n * sizeof(pixel));
    for (i = 0; i < n; i++)
        v->z[i] = 0;                    /* 1 / distance: 0 is far away */
}


/* one triangle: the light goes evenly from corner to corner */
static void triangle(VIEW *v, const float *x, const float *y, const float *z, const float *l, const float *s, const PAINT *c)
{
    float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    float ax, ay, bx, by, wa, wb, zz, dz, ll, dl, ss, ds, top, bottom, left, right;
    int x1, x2, y1, y2, px, py, r, g, b, li, dli, si, dsi;
    pixel *d;
    float *depth;

    if (fabsf(area) < 0.01f)
        return;
    left = fminf(x[0], fminf(x[1], x[2]));
    right = fmaxf(x[0], fmaxf(x[1], x[2]));
    top = fminf(y[0], fminf(y[1], y[2]));
    bottom = fmaxf(y[0], fmaxf(y[1], y[2]));
    y1 = top < 0 ? 0 : (int)top;
    y2 = bottom > v->h - 1 ? v->h - 1 : (int)bottom;
    if ((right < 0) || (left > v->w - 1) || (y1 > y2))
        return;

    /* wa and wb: how much of corner 1 and 2; what they change by for one pixel */
    ax = (y[2] - y[0]) / area;
    ay = -(x[2] - x[0]) / area;
    bx = -(y[1] - y[0]) / area;
    by = (x[1] - x[0]) / area;
    dz = (z[1] - z[0]) * ax + (z[2] - z[0]) * bx;
    dl = (l[1] - l[0]) * ax + (l[2] - l[0]) * bx;
    ds = (s[1] - s[0]) * ax + (s[2] - s[0]) * bx;
    dli = (int)(dl * 65536);
    dsi = (int)(ds * 65536);
    r = (int)(c->r * 255);
    g = (int)(c->g * 255);
    b = (int)(c->b * 255);

    for (py = y1; py <= y2; py++)
    {
        /* from where to where on this line: where all three parts are not negative */
        float lo = left < 0.5f ? 0 : left - 0.5f, hi = right > v->w - 0.5f ? v->w - 1 : right - 0.5f, at;
        float ya = py + 0.5f - y[0];

        wa = ay * ya + ax * (0.5f - x[0]);
        wb = by * ya + bx * (0.5f - x[0]);
        /* wa + ax * px >= 0, wb + bx * px >= 0, 1 - both >= 0 */
        if (ax > 0) { at = -wa / ax; if (at > lo) lo = at; }
        else if (ax < 0) { at = -wa / ax; if (at < hi) hi = at; }
        else if (wa < 0) continue;
        if (bx > 0) { at = -wb / bx; if (at > lo) lo = at; }
        else if (bx < 0) { at = -wb / bx; if (at < hi) hi = at; }
        else if (wb < 0) continue;
        at = ax + bx;
        if (at > 0) { at = (1 - wa - wb) / at; if (at < hi) hi = at; }
        else if (at < 0) { at = (1 - wa - wb) / at; if (at > lo) lo = at; }
        else if (wa + wb > 1) continue;
        x1 = (int)ceilf(lo - 0.02f);       /* (rather twice than a gap) */
        x2 = (int)floorf(hi + 0.02f);
        if (x1 < 0)
            x1 = 0;
        if (x2 > v->w - 1)
            x2 = v->w - 1;
        if (x1 > x2)
            continue;
        wa += ax * x1;
        wb += bx * x1;
        zz = z[0] + (z[1] - z[0]) * wa + (z[2] - z[0]) * wb;
        ll = l[0] + (l[1] - l[0]) * wa + (l[2] - l[0]) * wb;
        ss = s[0] + (s[1] - s[0]) * wa + (s[2] - s[0]) * wb;
        li = (int)(ll * 65536);
        si = (int)(ss * 65536);
        d = v->pix + (long)py * v->line + x1;
        depth = v->z + (long)py * v->line + x1;
        for (px = x1; px <= x2; px++, d++, depth++)
        {
            if (zz > *depth)
            {
                int k = li < 0 ? 0 : li >> 8, h = si < 0 ? 0 : si >> 8, cr, cg, cb;

                *depth = zz;
                cr = (r * k >> 8) + h;
                cg = (g * k >> 8) + h;
                cb = (b * k >> 8) + h;
                *d = (pixel)(cr > 255 ? 255 : cr) << 16 | (pixel)(cg > 255 ? 255 : cg) << 8 | (cb > 255 ? 255 : cb < 1 ? 1 : cb);
            }
            zz += dz;
            li += dli;
            si += dsi;
        }
    }
}


/* the light is over the left shoulder; the eye is at 0, looking along z */
void s3_draw(VIEW *v, MESH *m, const POSE *p, const PAINT *c, int flat)
{
    static const VEC sun = { -0.48f, -0.62f, -0.62f };
    float size = (v->w < v->h ? v->w : v->h) * 1.5f, q, d, e, mx = v->w * 0.5f, my = v->h * 0.5f;
    int i, k;
    VEC a, n, half;

    for (i = 0; i < m->points; i++)
    {
        const VEC *o = &m->p[i];

        a.x = p->m[0][0] * o->x + p->m[0][1] * o->y + p->m[0][2] * o->z + p->at.x;
        a.y = p->m[1][0] * o->x + p->m[1][1] * o->y + p->m[1][2] * o->z + p->at.y;
        a.z = p->m[2][0] * o->x + p->m[2][1] * o->y + p->m[2][2] * o->z + p->at.z;
        q = 1.0f / (a.z < 0.2f ? 0.2f : a.z);
        m->sx[i] = mx + a.x * size * q;
        m->sy[i] = my + a.y * size * q;
        m->sz[i] = q;
        if (flat)
            continue;
        o = &m->n[i];
        n.x = p->m[0][0] * o->x + p->m[0][1] * o->y + p->m[0][2] * o->z;
        n.y = p->m[1][0] * o->x + p->m[1][1] * o->y + p->m[1][2] * o->z;
        n.z = p->m[2][0] * o->x + p->m[2][1] * o->y + p->m[2][2] * o->z;
        if (n.x * a.x + n.y * a.y + n.z * a.z > 0)      /* the side that one sees */
        {
            n.x = -n.x;
            n.y = -n.y;
            n.z = -n.z;
        }
        d = n.x * sun.x + n.y * sun.y + n.z * sun.z;
        m->l[i] = 0.16f + (d > 0 ? d * 0.84f : -d * 0.12f);
        half.x = sun.x - a.x * q;
        half.y = sun.y - a.y * q;
        half.z = sun.z - 1;
        unit(&half);
        e = n.x * half.x + n.y * half.y + n.z * half.z;
        if (e > 0)
        {
            e *= e;
            e *= e;
            e *= e;
            e *= e;
            e *= e;                     /* to the power of 32 */
        }
        else
            e = 0;
        m->s[i] = e * c->shine;
    }

    for (i = 0; i < m->faces; i++)
    {
        const int *f = m->f[i];
        float x[3], y[3], z[3], l[3], s[3];

        for (k = 0; k < 3; k++)
        {
            x[k] = m->sx[f[k]];
            y[k] = m->sy[f[k]];
            z[k] = m->sz[f[k]];
            l[k] = m->l[f[k]];
            s[k] = m->s[f[k]];
        }
        if (flat)
        {
            VEC w[3];

            for (k = 0; k < 3; k++)
            {
                const VEC *o = &m->p[f[k]];

                w[k].x = p->m[0][0] * o->x + p->m[0][1] * o->y + p->m[0][2] * o->z + p->at.x;
                w[k].y = p->m[1][0] * o->x + p->m[1][1] * o->y + p->m[1][2] * o->z + p->at.y;
                w[k].z = p->m[2][0] * o->x + p->m[2][1] * o->y + p->m[2][2] * o->z + p->at.z;
            }
            n = cross_of(&w[0], &w[1], &w[2]);
            unit(&n);
            if (n.x * w[0].x + n.y * w[0].y + n.z * w[0].z > 0)
            {
                n.x = -n.x;
                n.y = -n.y;
                n.z = -n.z;
            }
            d = n.x * sun.x + n.y * sun.y + n.z * sun.z;
            e = d > 0.9f ? (d - 0.9f) * 6 * c->shine : 0;
            for (k = 0; k < 3; k++)
            {
                l[k] = 0.2f + (d > 0 ? d * 0.8f : -d * 0.12f);
                s[k] = e;
            }
        }
        triangle(v, x, y, z, l, s, c);
    }
}
