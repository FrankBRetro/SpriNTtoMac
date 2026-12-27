/*
 * shared.h - what the other processors must know of the kernel, to do some system
 * calls themselves (host/smp.c, do_call()).  smp.c makes a table of longs, in this order: an
 * address, or where a part is in its structure.
 */
enum {
    SH_CURPROC, SH_DEBUG,
    SH_TK, SH_TGID, SH_LEADER, SH_PPID, SH_PGRP, SH_UID, SH_GID, SH_EUID, SH_EGID, SH_SIGMASK,
    SH_AHEAD, SH_GNEXT, SH_WCHAN, SH_STATE,
    SH_USERS, SH_FD, SH_FDFLAGS, SH_BASE, SH_CURDRV, SH_UMASK,
    SH_FIRST_FD, SH_LAST_FD,
    SH_OPS, SH_DATA, SH_FLAGS,
    SH_DIR_MAGIC, SH_DIR_FLAG, SH_DIR_AHEAD,
    SH_PIPE_OPS, SH_PIPE, SH_CLIENT,
    SH_NAMED, SH_ONEWAY, SH_TTY, SH_FIFO_A, SH_FIFO_B, SH_SG, SH_TPGRP, SH_STOPPED, SH_READYLEN, SH_READYPOS,
    SH_READERS, SH_WRITERS, SH_UNOPENED, SH_HOLD, SH_RWAIT, SH_WWAIT, SH_SEL,
    SH_HEAD, SH_TAIL, SH_COUNT, SH_BUF, SH_PIPESIZ,
    SH_MOST
};
