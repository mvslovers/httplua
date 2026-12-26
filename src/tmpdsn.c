/* tmpdsn.c - the names of the temporary data sets of one request (#49)
 *
 * MVS completes "&name" to SYSyyddd.Thhmmss.RA000.<jobname>.name.  Date,
 * second and job name are the same for every server of that job name, so
 * name alone has to tell the requests of the system apart.
 *
 * It holds the stream, the ASID and the TCB address, nothing shortened:
 * no two address spaces of a system share an ASID and no two tasks of an
 * address space share a TCB at the same time.  A TCB is below 16 MB and on
 * a doubleword, so 21 bits say all of its address; with 16 bits of ASID and
 * one for the stream that is 38 bits, and eight characters of five bits each
 * have room for 40.
 */
#include "tmpdsn.h"

/* 32 characters, each valid in a data set name */
static const char digit[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345";

void tmpdsn(char name[TMPDSN_SIZE], int stream, unsigned asid, unsigned tcb)
{
  /* ASID and TCB are 37 bits: 5 in high, 32 in low */
  unsigned high = (asid & 0xFFFF) >> 11;
  unsigned low = (asid << 21) | ((tcb & 0x00FFFFF8) >> 3);
  int i;

  name[0] = '&';
  /* the first character has to be a letter: A-D STDOUT, E-H STDERR */
  name[1] = digit[(stream == TMPDSN_STDERR ? 4 : 0) + (high >> 3)];
  name[2] = digit[((high & 7) << 2) | (low >> 30)];
  for (i = 8; i > 2; i--) {
    name[i] = digit[low & 31];
    low >>= 5;
  }
  name[9] = 0;
}
