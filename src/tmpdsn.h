/* tmpdsn.h - the names of the temporary data sets of one request (#49) */
#ifndef TMPDSN_H
#define TMPDSN_H

#define TMPDSN_SIZE 10 /* '&', eight characters, NUL */

#define TMPDSN_STDOUT 0
#define TMPDSN_STDERR 1

/* The name for stream (TMPDSN_STDOUT or TMPDSN_STDERR) of the request that
   runs in the address space asid on the task whose TCB is at tcb. */
void tmpdsn(char name[TMPDSN_SIZE], int stream, unsigned asid, unsigned tcb);

#endif /* TMPDSN_H */
