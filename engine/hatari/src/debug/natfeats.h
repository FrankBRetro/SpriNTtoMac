/*
  Hatari - natfeats.h

  This file is distributed under the GNU General Public License, version 2
  or at your option any later version. Read the file gpl.txt for details.
*/

#ifndef HATARI_NATFEATS_H
#define HATARI_NATFEATS_H

extern bool NatFeat_ID(uint32_t, uint32_t *retval);
extern bool NatFeat_Call(uint32_t, bool isSuper, uint32_t *retval);

#if SPRINT_HOST
/* SpriNTtoMac: its own feature, see host/macvdi.c */
extern bool (*SprintHost_NatFeat)(uint32_t stack, uint32_t subid, uint32_t *retval);
#endif

#endif /* HATARI_NATFEATS_H */
