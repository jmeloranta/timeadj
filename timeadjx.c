/*
 * System clock adjustment command line tool (atomic kernel offset via clock_adjtime).
 *
 * Needs to be run as root (setuid; chown root timeadjx; chmod 4755 timeadjx).
 */

#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/timex.h>
#include <time.h>
#include <unistd.h>

#define TD_TOOL "/usr/bin/timedatectl"
#define MAX_OFFSET_SEC 3600.0 /* Hard limit: +/- 1 hour */

static void step_time(double offset_sec) {
  struct timex tx;
  long long total_nsec;
  long sec;
  long nsec;

  if (!isfinite(offset_sec) || offset_sec < -MAX_OFFSET_SEC || offset_sec > MAX_OFFSET_SEC) {
    fprintf(stderr, "Offset out of allowed range (+/- %.1f s).\n", MAX_OFFSET_SEC);
    exit(EXIT_FAILURE);
  }

  total_nsec = llround(offset_sec * 1e9);
  sec = (long)(total_nsec / 1000000000LL);
  nsec = (long)(total_nsec % 1000000000LL);

  /* ADJ_SETOFFSET requires tx.time.tv_usec (nanoseconds when ADJ_NANO is set)
   * to be non-negative: 0 <= tv_usec < 1,000,000,000 */
  if (nsec < 0) {
    sec -= 1;
    nsec += 1000000000L;
  }

  memset(&tx, 0, sizeof(tx));
  tx.modes = ADJ_SETOFFSET | ADJ_NANO;
  tx.time.tv_sec = sec;
  tx.time.tv_usec = nsec;

  if (clock_adjtime(CLOCK_REALTIME, &tx) < 0) {
    perror("clock_adjtime");
    exit(EXIT_FAILURE);
  }
}

static void set_ntp_auto(int enable) {
  char *args[] = { TD_TOOL, "set-ntp", enable ? "1" : "0", NULL };
  char *clean_env[] = { "PATH=/usr/bin:/bin", "LC_ALL=C", NULL };

  execve(TD_TOOL, args, clean_env);
  perror("execve");
  exit(EXIT_FAILURE);
}

int main(int argc, char *argv[]) {

  char *endptr = NULL;
  double offset;

  if (argc != 2) {
    fprintf(stderr, "Usage: timeadjx <offset_seconds | o | f>\n");
    return EXIT_FAILURE;
  }

  if (argv[1] == NULL || *argv[1] == '\0') {
    fprintf(stderr, "Usage: timeadjx <offset_seconds | o | f>\n");
    return EXIT_FAILURE;
  }

  if (setresgid(0, 0, 0) < 0 || setresuid(0, 0, 0) < 0) {
    perror("setresuid/setresgid");
    return EXIT_FAILURE;
  }

  if (strcmp(argv[1], "o") == 0) {
    set_ntp_auto(1);
  } else if (strcmp(argv[1], "f") == 0) {
    set_ntp_auto(0);
  } else {
    errno = 0;
    offset = strtod(argv[1], &endptr);
    if (errno != 0 || endptr == argv[1] || *endptr != '\0') {
      fprintf(stderr, "Invalid offset argument: '%s'\n", argv[1]);
      return EXIT_FAILURE;
    }
    step_time(offset);
  }

  return EXIT_SUCCESS;
}
