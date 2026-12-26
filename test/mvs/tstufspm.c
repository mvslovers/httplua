/*
 * tstufspm.c - #43: the files test/live/ufs-user.py works on.
 *
 * A script cannot set a mode, so this program does it.  It makes two files in
 * /luatest as the user of the job, who becomes their owner:
 *
 *   /luatest/priv.lua   0600   the owner only
 *   /luatest/open.lua   0666   everybody
 *
 * /luatest is a file system mounted for this test (test/live/README.md).
 * Where it does not exist, nothing is made and the program ends with 0.
 */
#include <stdio.h>

#include <mbtcheck.h>

#include "libufs.h"

#define DIR "/luatest"

static void make(UFS *ufs, const char *path, UINT32 mode)
{
  static char text[] = "return \"new\"\n";
  UINT32 len = (UINT32)(sizeof(text) - 1);
  UFSFILE *fp;

  fp = ufs_fopen(ufs, path, "w");
  CHECK(fp != NULL, path);
  if (!fp) {
    printf("  %s: libufs rc %d\n", path, ufs_last_rc(ufs));
    return;
  }
  CHECK_EQ(ufs_fwrite(text, 1, len, fp), len, "content written");
  ufs_fclose(&fp);
  CHECK_EQ(ufs_chmod(ufs, path, mode), 0, "mode set");
}

int main(void)
{
  UFS *ufs = ufsnew();
  UFSDDESC *dir;

  if (!ufs) {
    printf("TSTUFSPM skipped: UFSD does not answer\n");
    return 0;
  }
  dir = ufs_diropen(ufs, DIR, NULL);
  if (!dir) {
    printf("TSTUFSPM skipped: no directory " DIR "\n");
    ufsfree(&ufs);
    return 0;
  }
  ufs_dirclose(&dir);

  make(ufs, DIR "/priv.lua", 0600);
  make(ufs, DIR "/open.lua", 0666);

  ufsfree(&ufs);
  return mbt_test_summary("TSTUFSPM");
}
