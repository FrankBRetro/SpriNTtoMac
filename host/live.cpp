/*
 * live.cpp - see live.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>
#include <cstring>
#include "live.h"
extern "C" {
#include "gpu.h"
}
#include "scenes/scene.h"

namespace sea {
#include "scenes/sea.h"
}
namespace glen {
#include "scenes/glen.h"
}
namespace lights {
#include "scenes/lights.h"
}
namespace space {
#include "scenes/space.h"
}
namespace rain {
#include "scenes/rain.h"
}
namespace deck {
#include "scenes/deck.h"
}

static const struct
{
	const char *name, *file;
	float3 (*scene)(float2, LIVE);
	float size;                     /* of a background, for one of the screen's pixels: some are a lot of work */
} known[] =
{
	{ "Live: Wreck in the sea", "sea", sea::scene, 0.75f },
	{ "Live: Highland glen", "glen", glen::scene, 0.6f },
	{ "Live: Northern lights", "lights", lights::scene, 1 },
	{ "Live: Past the planets", "space", space::scene, 1 },
	{ "Live: Rain on the window", "rain", rain::scene, 1 },
	{ "", "deck", deck::scene, 1 },
};

bool live_slow;

int live_all(void) { return sizeof(known) / sizeof(*known); }
int live_scenes(void) { return live_all() - 1; }
const char *live_name(int n) { return n >= 0 && n < live_scenes() ? known[n].name : ""; }
const char *live_file(int n) { return n >= 0 && n < live_all() ? known[n].file : ""; }

void live_soft(int n, const LIVEPIC *l, uint32_t *to)
{
	std::vector<std::thread> crew;
	std::atomic<int> next(0);
	unsigned i, all = std::thread::hardware_concurrency();
	LIVE s = { l->w, l->h, l->time, l->day, l->quality, l->turn, l->look };

	if (n < 0 || n >= live_all())
		return;
	auto work = [&]
	{
		int x, y;

		while ((y = next++) < s.h)
			for (x = 0; x < s.w; x++)
			{
				float3 c = clamp(known[n].scene(float2(((float)x * 2 + 1 - (float)s.w) / (float)s.h, 1 - ((float)y * 2 + 1) / (float)s.h), s), 0, 1);

				to[(size_t)y * s.w + x] = 0xff000000u | (uint32_t)(c.x * 255 + 0.5f) << 16 | (uint32_t)(c.y * 255 + 0.5f) << 8 | (uint32_t)(c.z * 255 + 0.5f);
			}
	};
	all = all > 8 ? 8 : all;
	for (i = 1; i < all; i++)
		crew.emplace_back(work);
	work();
	for (auto &t : crew)
		t.join();
}

/* ---- two pictures in turn: one is shown, the GPU makes the other one ---- */

typedef struct
{
	uint32_t *pic[2];
	size_t room[2];
	int w[2], h[2];
	int shown;                      /* -1: none yet */
	void *ticket;                   /* the GPU is at the other one */
	int scene;
	double begun;
	double took;                    /* a background: how long the GPU needs for it, */
	double clock;                   /* and its own time, which stands still while nobody sees it: then it goes on where it was */
} PAIR;

static const PAIR none = { { NULL, NULL }, { 0, 0 }, { 0, 0 }, { 0, 0 }, -1, NULL, -1, 0, 0, LIVE_BEGINS };
/* each scene has its own: workspaces can have different ones, and in the views several are seen at once */
static PAIR background[sizeof(known) / sizeof(*known)];
#define USERS LIVE_DECK
static PAIR *user[USERS + 1];

static double now(void)
{
	static const auto start = std::chrono::steady_clock::now();

	return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/* has the GPU finished it? */
static void look(PAIR *p)
{
	int state;

	if (!p->ticket)
		return;
	state = gpu ? gpu->scene_state(p->ticket) : -1;
	if (state == 0)
		return;
	p->ticket = NULL;
	if (state > 0)
		p->shown = p->shown == 0 ? 1 : 0;
}

static bool begin(PAIR *p, int n, const LIVEPIC *s)
{
	int k = p->shown == 0 ? 1 : 0;
	size_t all = (size_t)s->w * s->h;

	if (!gpu || gpu_stop || p->ticket || s->w < 1 || s->h < 1)
		return false;
	if (p->room[k] < all)
	{
		gpu_drop(p->pic[k]);
		p->pic[k] = (uint32_t *)gpu_room(all * 4);
		p->room[k] = p->pic[k] ? all : 0;
		if (!p->pic[k])
			return false;
	}
	p->w[k] = s->w;
	p->h[k] = s->h;
	p->begun = now();
	p->ticket = gpu->scene(n, s, p->pic[k]);
	return p->ticket != NULL;
}

const uint32_t *live_background(int n, int w, int h, int *pw, int *ph)
{
	static bool begun;
	PAIR *p;
	double t = now();
	bool was;
	int i;

	if (n < 0 || n >= live_scenes())
		return NULL;
	for (i = 0; i < live_scenes(); i++)
	{
		p = &background[i];
		if (!begun)
			*p = none;
	}
	begun = true;
	p = &background[n];
	was = p->ticket != NULL;
	look(p);
	if (was && !p->ticket)
		p->took = t - p->begun;         /* it shall not keep the GPU busy all the time */
	if (n != p->scene && !p->ticket)
	{
		p->scene = n;
		p->shown = -1;
	}
	if (!p->ticket && p->scene == n)
	{
		double pause = live_slow ? 1 / 12.0 : 1 / 31.0;

		pause = pause < p->took * 2 ? p->took * 2 : pause;
		if (p->shown < 0 || t - p->begun > (pause > 0.25 ? 0.25 : pause))
		{
			LIVEPIC s = { (int)(w * known[n].size), (int)(h * known[n].size), 0, -1, 1, 0, 0 };

			if (p->shown >= 0)
				p->clock += t - p->begun < 0.3 ? t - p->begun : 0.03;
			s.time = (float)p->clock;
			begin(p, n, &s);
			look(p);                /* (for the tests: that is complete at once) */
		}
	}
	if (p->shown < 0 || p->scene != n)
		return NULL;
	*pw = p->w[p->shown];
	*ph = p->h[p->shown];
	return p->pic[p->shown];
}

const uint32_t *live_program(int u, int n, const LIVEPIC *s, bool soft, int *pw, int *ph)
{
	PAIR *p;

	if (u < 1 || u > USERS || n < 0 || n >= (u == LIVE_DECK ? live_all() : live_scenes()))
		return NULL;
	if (!user[u])
	{
		user[u] = new PAIR(none);
		user[u]->scene = 0;
	}
	p = user[u];
	look(p);
	if (n != p->scene && !p->ticket)
	{
		p->scene = n;
		p->shown = -1;
	}
	if (soft || !gpu || gpu_stop || gpu->no_scene(n))
	{
		LIVEPIC small;

		int k = p->shown == 0 ? 1 : 0;

		if (p->ticket)
			return NULL;
		if (!soft && s->h > 220)        /* meant for the GPU, which can not: smaller, so that it moves */
		{
			small = *s;
			small.w = s->w * 220 / s->h;
			small.h = 220;
			small.quality = 1;
			s = &small;
		}
		if (p->room[k] < (size_t)s->w * s->h)
		{
			gpu_drop(p->pic[k]);
			p->pic[k] = (uint32_t *)gpu_room((size_t)s->w * s->h * 4);
			p->room[k] = p->pic[k] ? (size_t)s->w * s->h : 0;
			if (!p->pic[k])
				return NULL;
		}
		p->w[k] = s->w;
		p->h[k] = s->h;
		live_soft(n, s, p->pic[k]);
		p->shown = k;
	}
	else if (!p->ticket && (p->shown < 0 || now() - p->begun > 1 / 61.0))
	{
		begin(p, n, s);
		look(p);
	}
	if (p->shown < 0)
		return NULL;
	*pw = p->w[p->shown];
	*ph = p->h[p->shown];
	return p->pic[p->shown];
}

/* the GPU has to translate it first: that is begun by asking for a picture */
void live_ready(int n)
{
	static uint32_t *one;
	LIVEPIC s = { 1, 1, 0, 0, 1, 0, 0 };
	void *t;

	if (!gpu || gpu_stop || one)
		return;
	one = (uint32_t *)gpu_room(4);
	t = one ? gpu->scene(n, &s, one) : NULL;
	/* (it was there already: one pixel, and its memory stays.)  Nobody waits long for the GPU */
	for (int i = 0; t && i < 100 && !gpu->scene_state(t); i++)
		std::this_thread::sleep_for(std::chrono::microseconds(200));
}

static std::vector<PAIR *> late;               /* no longer wanted, but the GPU is still at them */

void live_forget(int u)
{
	PAIR *p = u > 0 && u <= USERS ? user[u] : NULL;
	int i;

	for (size_t k = late.size(); k-- > 0; )
	{
		look(late[k]);
		if (late[k]->ticket)
			continue;
		for (i = 0; i < 2; i++)
			gpu_drop(late[k]->pic[i]);
		delete late[k];
		late.erase(late.begin() + k);
	}

	if (!p)
		return;
	user[u] = NULL;
	look(p);
	if (p->ticket)                          /* it still writes there: later, as this is the machine's own thread */
	{
		late.push_back(p);
		return;
	}
	for (i = 0; i < 2; i++)
		gpu_drop(p->pic[i]);
	delete p;
}
