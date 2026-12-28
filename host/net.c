/*
 * net.c - the Mac's network for the programs in the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * SpriNT has the sockets (src/net.c there); behind each of them is one of the Mac's.
 * Nothing here waits: what cannot be done at once is EAGAIN, and the kernel asks with
 * NET_CHANGED when somebody waits. Addresses are IPv4, and are laid out in the machine's
 * memory as on the Internet, with the highest byte first.
 *
 * Names: the C library of the Atari asks a name server at 127.0.0.1, port 53, if
 * nobody has told it another one. We are that server, and ask the Mac: so whatever name
 * the Mac knows, the machine knows, too, without any setting.
 */
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "net.h"
#include "usage.h"

#define MOST 128                /* sockets */

enum { NET_OP = 96 };
enum { NET_THERE, NET_SOCKET, NET_CLOSE, NET_CONNECT, NET_BIND, NET_LISTEN,
       NET_ACCEPT, NET_SEND, NET_RECV, NET_SETOPT, NET_GETOPT, NET_PEER,
       NET_NAME, NET_SHUTDOWN, NET_READY, NET_AVAIL, NET_CHANGED };

#define M_EAGAIN (-326)

static struct
{
	int fd;                         /* 0: free */
	int type;
	short watch;                    /* POLLIN, POLLOUT: somebody waits for that */
	bool connecting;
	bool names;                     /* it talks to our name server ... */
	struct sockaddr_in as;          /* ... and thinks that it is here */
} sock[MOST];
static bool on = true;
static int name_port;

void net_init(bool allowed)
{
	on = allowed;
}

/* ---- numbers that are not the same everywhere ------------------------------ */

static int32_t error(int e)
{
	static const struct { int here; short there; } list[] =
	{
		{ EAGAIN, 326 }, { EWOULDBLOCK, 326 }, { EINTR, 326 }, { EINPROGRESS, 326 },
		{ ENOTSOCK, 300 }, { EDESTADDRREQ, 301 }, { EMSGSIZE, 302 }, { EPROTOTYPE, 303 },
		{ ENOPROTOOPT, 304 }, { EPROTONOSUPPORT, 305 }, { ESOCKTNOSUPPORT, 306 },
		{ EOPNOTSUPP, 307 }, { EPFNOSUPPORT, 308 }, { EAFNOSUPPORT, 309 },
		{ EADDRINUSE, 310 }, { EADDRNOTAVAIL, 311 }, { ENETDOWN, 312 }, { ENETUNREACH, 313 },
		{ ENETRESET, 314 }, { ECONNABORTED, 315 }, { ECONNRESET, 316 }, { EISCONN, 317 },
		{ ENOTCONN, 318 }, { ESHUTDOWN, 319 }, { ETIMEDOUT, 320 }, { ECONNREFUSED, 321 },
		{ EHOSTDOWN, 322 }, { EHOSTUNREACH, 323 }, { EALREADY, 324 }, { ENOBUFS, 327 },
		{ EPIPE, 81 }, { EACCES, 36 }, { EPERM, 36 }, { ENOMEM, 39 }, { EMFILE, 35 },
		{ ENFILE, 35 }, { EINVAL, 25 }, { EBADF, 37 }, { 0, 0 }
	};
	int i;

	for (i = 0; list[i].there; i++)
		if (list[i].here == e)
			return -list[i].there;
	return -65;
}

static int flags_here(uint32_t f)
{
	return (f & 0x01 ? MSG_OOB : 0) | (f & 0x02 ? MSG_PEEK : 0) | (f & 0x04 ? MSG_DONTROUTE : 0)
#ifdef MSG_NOSIGNAL
	       | MSG_NOSIGNAL
#endif
	       ;
}

/* ---- the machine's memory ------------------------------------------------------ */

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static bool get_address(uint32_t from, uint32_t len, struct sockaddr_in *a)
{
	const uint8_t *p = memory(from, 8);

	if (!from || len < 8 || !p || p[0] || p[1] != 2)
		return false;
	memset(a, 0, sizeof(*a));
	a->sin_family = AF_INET;
	memcpy(&a->sin_port, p + 2, 2);
	memcpy(&a->sin_addr, p + 4, 4);
	return true;
}

static void put_address(uint32_t to, uint32_t lenp, const struct sockaddr_in *a)
{
	uint8_t b[16] = { 0, 2 }, *p, *l = lenp ? memory(lenp, 4) : NULL;
	uint32_t n;

	if (!to || !l)
		return;
	n = (uint32_t)l[0] << 24 | l[1] << 16 | l[2] << 8 | l[3];
	memcpy(b + 2, &a->sin_port, 2);
	memcpy(b + 4, &a->sin_addr, 4);
	if (n > 16)
		n = 16;
	p = memory(to, n);
	if (p)
		memcpy(p, b, n);
	l[0] = l[1] = l[2] = 0;
	l[3] = 16;
}

/* ---- the name server ------------------------------------------------------------ */

typedef struct
{
	int fd, len;
	struct sockaddr_in from;
	uint8_t q[512];
} QUESTION;

static int put_answer(uint8_t *r, int at, int type, const uint8_t *data, int n)
{
	static const uint8_t head[] = { 0xc0, 0x0c, 0, 0, 0, 1, 0, 0, 0, 60 };

	if (at + 12 + n > 1024)
		return at;
	memcpy(r + at, head, 10);
	r[at + 3] = type;
	r[at + 10] = n >> 8;
	r[at + 11] = n;
	memcpy(r + at + 12, data, n);
	r[7]++;
	return at + 12 + n;
}

/* a name as the server writes it: each part with its length */
static int put_name(uint8_t *to, const char *s)
{
	int at = 0, n;

	while (*s && at < 240)
	{
		n = (int)strcspn(s, ".");
		if (n > 63)
			n = 63;
		to[at] = n;
		memcpy(to + at + 1, s, n);
		at += n + 1;
		s += n;
		if (*s == '.')
			s++;
	}
	to[at++] = 0;
	return at;
}

static void *answer(void *arg)
{
	QUESTION *q = arg;
	uint8_t r[1100];
	char name[256];
	int at = 12, n = 0, i, type, end, err = 0;

	/* one question: its name, type and class */
	while (at < q->len && q->q[at] && q->q[at] < 64 && n + q->q[at] < 250)
	{
		for (i = 1; i <= q->q[at] && at + i < q->len; i++)
			name[n++] = q->q[at + i];
		name[n++] = '.';
		at += q->q[at] + 1;
	}
	name[n ? n - 1 : 0] = 0;
	end = at + 5;
	if (end <= q->len && q->len >= 17)
	{
		type = q->q[at + 1] << 8 | q->q[at + 2];
		memset(r, 0, sizeof(r));
		memcpy(r, q->q, end);
		r[2] = 0x84 | (q->q[2] & 1);
		r[3] = 0x80;
		r[4] = 0; r[5] = 1;
		r[6] = r[7] = r[8] = r[9] = r[10] = r[11] = 0;
		at = end;
		if (type == 1)
		{
			struct addrinfo want = { 0 }, *list = NULL, *a;

			want.ai_family = AF_INET;
			want.ai_socktype = SOCK_STREAM;
			err = getaddrinfo(name, NULL, &want, &list);
			for (a = list; a && !err; a = a->ai_next)
				at = put_answer(r, at, 1, (uint8_t *)&((struct sockaddr_in *)a->ai_addr)->sin_addr, 4);
			if (list)
				freeaddrinfo(list);
			if (err)
				r[3] |= err == EAI_AGAIN ? 2 : 3;
		}
		else if (type == 12)            /* 4.3.2.1.in-addr.arpa */
		{
			struct sockaddr_in a = { 0 };
			unsigned b[4];
			char host[256];
			uint8_t data[260];

			err = 1;
			if (sscanf(name, "%u.%u.%u.%u.in-addr", b + 3, b + 2, b + 1, b) == 4)
			{
				a.sin_family = AF_INET;
				a.sin_addr.s_addr = htonl(b[0] << 24 | (b[1] & 255) << 16 | (b[2] & 255) << 8 | (b[3] & 255));
				err = getnameinfo((struct sockaddr *)&a, sizeof(a), host, sizeof(host), NULL, 0, NI_NAMEREQD);
			}
			if (!err)
				at = put_answer(r, at, 12, data, put_name(data, host));
			else
				r[3] |= 3;
		}
		sendto(q->fd, r, at, 0, (struct sockaddr *)&q->from, sizeof(q->from));
	}
	free(q);
	return NULL;
}

static void *name_server(void *arg)
{
	int fd = (int)(intptr_t)arg;
	QUESTION *q;
	socklen_t l;
	pthread_t t;

	for (;;)
	{
		q = malloc(sizeof(*q));
		if (!q)
			return NULL;
		l = sizeof(q->from);
		q->fd = fd;
		q->len = (int)recvfrom(fd, q->q, sizeof(q->q), 0, (struct sockaddr *)&q->from, &l);
		if (q->len < 12 || pthread_create(&t, NULL, answer, q))
			free(q);
		else
			pthread_detach(t);
	}
}

static void start_names(void)
{
	struct sockaddr_in a = { 0 };
	socklen_t l = sizeof(a);
	pthread_t t;
	int fd;

	if (name_port)
		return;
	name_port = -1;
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof(a)) || getsockname(fd, (struct sockaddr *)&a, &l))
		return;
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	if (pthread_create(&t, NULL, name_server, (void *)(intptr_t)fd))
		return;
	pthread_detach(t);
	name_port = ntohs(a.sin_port);
}

/* is it for our name server? Then it goes there */
static void names(int n, struct sockaddr_in *a)
{
	uint32_t ip = ntohl(a->sin_addr.s_addr);

	if (sock[n].type != SOCK_DGRAM || ntohs(a->sin_port) != 53 || (ip != 0 && ip >> 24 != 127))
		return;
	start_names();
	if (name_port <= 0)
		return;
	sock[n].names = true;
	sock[n].as = *a;
	a->sin_port = htons(name_port);
	a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
}

/* ---- the calls ---------------------------------------------------------------------- */

static int32_t add(int fd, int type)
{
	int n, one = 1;

	if (fd < 0)
		return error(errno);
	for (n = 1; n < MOST && sock[n].fd; n++)
		;
	if (n == MOST)
	{
		close(fd);
		return error(EMFILE);
	}
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
	setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
	(void)one;
	memset(&sock[n], 0, sizeof(sock[n]));
	sock[n].fd = fd;
	sock[n].type = type;
	return n;
}

static short ready(int fd, short what)
{
	struct pollfd p = { fd, what, 0 };

	return poll(&p, 1, 0) > 0 ? p.revents : 0;
}

static int32_t connect_it(int n, uint32_t addr, uint32_t len)
{
	struct sockaddr_in a;
	socklen_t l;
	int e = 0;

	if (sock[n].connecting)
	{
		if (!ready(sock[n].fd, POLLOUT))
		{
			sock[n].watch |= POLLOUT;
			return M_EAGAIN;
		}
		sock[n].connecting = false;
		l = sizeof(e);
		getsockopt(sock[n].fd, SOL_SOCKET, SO_ERROR, &e, &l);
		return e ? error(e) : 0;
	}
	if (!get_address(addr, len, &a))
		return error(EAFNOSUPPORT);
	names(n, &a);
	if (!connect(sock[n].fd, (struct sockaddr *)&a, sizeof(a)))
		return 0;
	if (errno != EINPROGRESS)
		return error(errno);
	sock[n].connecting = true;
	sock[n].watch |= POLLOUT;
	return M_EAGAIN;
}

/* the options that we know; 0: any other */
static int option(uint32_t level, uint32_t name, int *l)
{
	*l = level == 0xffff ? SOL_SOCKET : level == 6 ? IPPROTO_TCP : level == 0 ? IPPROTO_IP : -1;
	if (level == 0xffff)
		switch (name)
		{
		case 2:  return SO_REUSEADDR;
		case 4:  return SO_ERROR;
		case 5:  return SO_DONTROUTE;
		case 6:  return SO_BROADCAST;
		case 7:  return SO_SNDBUF;
		case 8:  return SO_RCVBUF;
		case 9:  return SO_KEEPALIVE;
		case 10: return SO_OOBINLINE;
		case 11: return SO_LINGER;
		}
	if (level == 6 && name == 1)
		return TCP_NODELAY;
	return 0;
}

static int32_t set_option(int n, uint32_t level, uint32_t name, uint32_t val, uint32_t len)
{
	const uint8_t *p = memory(val, len);
	struct linger g;
	int l, o = option(level, name, &l), v;

	if (!p || len < 4)
		return error(EINVAL);
	if (!o)
		return level == 0xffff ? 0 : error(ENOPROTOOPT);
	v = (int)((uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]);
	if (o == SO_LINGER && l == SOL_SOCKET)
	{
		g.l_onoff = v;
		g.l_linger = len >= 8 ? p[6] << 8 | p[7] : 0;
		return setsockopt(sock[n].fd, l, o, &g, sizeof(g)) ? error(errno) : 0;
	}
	return setsockopt(sock[n].fd, l, o, &v, sizeof(v)) ? error(errno) : 0;
}

static int32_t get_option(int n, uint32_t level, uint32_t name, uint32_t val, uint32_t lenp)
{
	uint8_t *p = memory(val, 4), *q = memory(lenp, 4);
	int l, o, v = 0;
	socklen_t s = sizeof(v);

	if (!p || !q)
		return error(EINVAL);
	if (level == 0xffff && name == 3)       /* SO_STYLE */
	{
		v = sock[n].type;
	}
	else
	{
		o = option(level, name, &l);
		if (!o || (o == SO_LINGER && l == SOL_SOCKET))
			return error(ENOPROTOOPT);
		if (getsockopt(sock[n].fd, l, o, &v, &s))
			return error(errno);
		if (o == SO_ERROR && l == SOL_SOCKET && v)
			v = -error(v);
	}
	p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
	q[0] = q[1] = q[2] = 0; q[3] = 4;
	return 0;
}

static int32_t changed(void)
{
	struct pollfd p[MOST];
	int which[MOST], i, n = 0, some = 0;

	for (i = 1; i < MOST; i++)
	{
		if (!sock[i].fd || !sock[i].watch)
			continue;
		p[n].fd = sock[i].fd;
		p[n].events = sock[i].watch;
		p[n].revents = 0;
		which[n++] = i;
	}
	if (!n)
		return 2;
	if (poll(p, n, 0) <= 0)
		return 0;
	for (i = 0; i < n; i++)
	{
		if (!p[i].revents)
			continue;
		sock[which[i]].watch = 0;       /* whoever still waits asks again */
		some = 1;
	}
	return some;
}

static int32_t call(const uint32_t *o)
{
	struct sockaddr_in a;
	socklen_t l = sizeof(a);
	uint32_t code = o[0], b = o[2], c = o[3];
	int n = (int)o[1], fd;
	uint8_t *p;
	ssize_t r;

	switch (code)
	{
	case NET_THERE:
		return on;
	case NET_CHANGED:
		return changed();
	case NET_SOCKET:
		if (!on)
			return error(ENETDOWN);
		return add(socket(AF_INET, b == 1 ? SOCK_STREAM : b == 2 ? SOCK_DGRAM : SOCK_RAW, (int)c),
		           b == 1 ? SOCK_STREAM : b == 2 ? SOCK_DGRAM : SOCK_RAW);
	}
	if (n < 1 || n >= MOST || !sock[n].fd)
		return error(EBADF);
	fd = sock[n].fd;
	switch (code)
	{
	case NET_CLOSE:
		close(fd);
		sock[n].fd = 0;
		return 0;
	case NET_CONNECT:
		return connect_it(n, b, c);
	case NET_BIND:
		if (!get_address(b, c, &a))
			return error(EAFNOSUPPORT);
		return bind(fd, (struct sockaddr *)&a, sizeof(a)) ? error(errno) : 0;
	case NET_LISTEN:
		return listen(fd, (int)b) ? error(errno) : 0;
	case NET_ACCEPT:
		r = accept(fd, (struct sockaddr *)&a, &l);
		if (r < 0)
			break;
		put_address(b, c, &a);
		return add((int)r, sock[n].type);
	case NET_SEND:
		p = memory(b, c);
		if (!p)
			return error(EINVAL);
		if (o[5])
		{
			if (!get_address(o[5], o[6], &a))
				return error(EAFNOSUPPORT);
			names(n, &a);
			r = sendto(fd, p, c, flags_here(o[4]), (struct sockaddr *)&a, sizeof(a));
		}
		else
		{
			r = send(fd, p, c, flags_here(o[4]));
		}
		if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOBUFS))
		{
			sock[n].watch |= POLLOUT;
			return M_EAGAIN;
		}
		if (r > 0)
			usage_add(USE_OUT, (uint64_t)r);
		return r < 0 ? error(errno) : (int32_t)r;
	case NET_RECV:
		p = memory(b, c);
		if (!p)
			return error(EINVAL);
		memset(&a, 0, sizeof(a));
		r = recvfrom(fd, p, c, flags_here(o[4]), (struct sockaddr *)&a, &l);
		if (r < 0)
			break;
		usage_add(USE_IN, (uint64_t)r);
		if (sock[n].names)
			a = sock[n].as;
		put_address(o[5], o[6], &a);
		return (int32_t)r;
	case NET_SETOPT:
		return set_option(n, b, c, o[4], o[5]);
	case NET_GETOPT:
		return get_option(n, b, c, o[4], o[5]);
	case NET_PEER:
	case NET_NAME:
		if (code == NET_PEER ? getpeername(fd, (struct sockaddr *)&a, &l) : getsockname(fd, (struct sockaddr *)&a, &l))
			return error(errno);
		if (code == NET_PEER && sock[n].names)
			a = sock[n].as;
		put_address(b, c, &a);
		return 0;
	case NET_SHUTDOWN:
		return shutdown(fd, b == 0 ? SHUT_RD : b == 1 ? SHUT_WR : SHUT_RDWR) ? error(errno) : 0;
	case NET_READY:
		if (ready(fd, b ? POLLOUT : POLLIN))
			return 1;
		sock[n].watch |= b ? POLLOUT : POLLIN;
		return 0;
	case NET_AVAIL:
	{
		int v = 0;

		return ioctl(fd, FIONREAD, &v) ? 0 : v;
	}
	default:
		return error(EINVAL);
	}
	if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
	{
		sock[n].watch |= POLLIN;
		return M_EAGAIN;
	}
	return error(errno);
}

int net_sockets(void)
{
	int i, n = 0;

	for (i = 1; i < MOST; i++)
		n += sock[i].fd != 0;
	return n;
}

bool net_native(uint32_t what, uint32_t arg, uint32_t *ret)
{
	uint32_t o[7];
	int i;

	if (what != NET_OP)
		return false;
	for (i = 0; i < 7; i++)
		o[i] = STMemory_ReadLong(arg + i * 4);
	*ret = (uint32_t)call(o);
	return true;
}

void net_stop(void)
{
	int i;

	for (i = 1; i < MOST; i++)
		if (sock[i].fd)
			close(sock[i].fd);
	memset(sock, 0, sizeof(sock));
}
