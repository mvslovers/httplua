/*
 * tsttmpds.c - #49: the temporary data set names of two requests that run at
 * the same time must differ, between address spaces and within one, and
 * between STDOUT and STDERR.
 *
 * This test drives the REAL function: src/tmpdsn.c is #included below.  A name
 * that can be read back into stream, ASID and TCB cannot be the name of two
 * of them, so the test reads it back.
 */
#include <stdio.h>
#include <string.h>

#include <mbtcheck.h>

#include "../../src/tmpdsn.c"

/* the reverse of tmpdsn(); 0 when name is not one it can make */
static int readback(const char *name, int *stream, unsigned *asid,
                    unsigned *tcb) {
  unsigned v[8];
  unsigned high, low = 0;
  int i;

  if (strlen(name) != 9 || name[0] != '&')
    return 0;
  for (i = 0; i < 8; i++) {
    const char *p = strchr(digit, name[i + 1]);
    if (!p)
      return 0;
    v[i] = (unsigned)(p - digit);
  }
  if (v[0] > 7)
    return 0;
  *stream = v[0] >= 4 ? TMPDSN_STDERR : TMPDSN_STDOUT;
  high = ((v[0] & 3) << 3) | (v[1] >> 2);
  low = (v[1] & 3) << 30;
  for (i = 2; i < 8; i++)
    low |= v[i] << (5 * (7 - i));
  *asid = (high << 11) | (low >> 21);
  *tcb = (low & 0x001FFFFF) << 3;
  return 1;
}

static int survives(int stream, unsigned asid, unsigned tcb) {
  char name[TMPDSN_SIZE + 4];
  int s;
  unsigned a, t;

  memset(name, '?', sizeof(name));
  tmpdsn(name, stream, asid, tcb);
  if (name[TMPDSN_SIZE] != '?')
    return 0;
  if (!strchr("ABCDEFGH", name[1]))
    return 0;
  return readback(name, &s, &a, &t) && s == stream && a == asid && t == tcb;
}

static const unsigned tcbs[] = {
  0x000008, 0x009E88, 0x5FE0A0, 0x7FFFF8, 0x800000, 0xAAAAA8, 0x555550,
  0xFFFFF8,
};
#define NTCBS (sizeof(tcbs) / sizeof(tcbs[0]))

int main(void) {
  char out[TMPDSN_SIZE], err[TMPDSN_SIZE];
  unsigned asid, i, bit;
  int bad;

  /* every ASID there is */
  bad = 0;
  for (asid = 0; asid <= 0xFFFF; asid++)
    for (i = 0; i < NTCBS; i++)
      if (!survives(TMPDSN_STDOUT, asid, tcbs[i]) ||
          !survives(TMPDSN_STDERR, asid, tcbs[i]))
        bad++;
  CHECK_EQ(bad, 0, "every ASID reads back from its names");

  /* every TCB address bit on its own, and all but that one */
  bad = 0;
  for (bit = 3; bit < 24; bit++) {
    if (!survives(TMPDSN_STDOUT, 1, 1u << bit))
      bad++;
    if (!survives(TMPDSN_STDERR, 0xFFFF, 0xFFFFF8 & ~(1u << bit)))
      bad++;
  }
  CHECK_EQ(bad, 0, "every TCB address bit reads back");

  tmpdsn(out, TMPDSN_STDOUT, 7, 0x5FE0A0);
  tmpdsn(err, TMPDSN_STDERR, 7, 0x5FE0A0);
  CHECK(strcmp(out, err) != 0, "STDOUT and STDERR of one request differ");

  return mbt_test_summary("TSTTMPDS");
}
