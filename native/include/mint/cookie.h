/*
 * mint/cookie.h - the cookies, for native programs
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#ifndef NV_COOKIE_H
#define NV_COOKIE_H
#ifdef __cplusplus
extern "C" {
#endif
enum { C_FOUND = 0, C_NOTFOUND = 1 };
#define C__SND 0x5f534e44L
#define C_MiNT 0x4d694e54L
#define C_SprT 0x53707254L
int Getcookie(long cookie, long *value);
#ifdef __cplusplus
}
#endif
#endif
