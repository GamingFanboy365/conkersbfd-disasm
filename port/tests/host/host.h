#ifndef HOST_H
#define HOST_H
#include "rt.h"
extern u32 host_tasks[8], host_presents;    /* tasks run, by type */
u32  host_env(const char *name, u32 def);
void host_advance(u64 us);
void host_poke(void);
int host_listed(const char *list, u32 n);
void host_status(void);
void host_end(int code);
void host_backtrace(char *out, int size, int skip);
#endif
