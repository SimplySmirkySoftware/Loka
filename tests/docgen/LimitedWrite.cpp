#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

/** Run one generator with a short write budget so buffered writes can fail at close. */
int main(int argc, char **argv)
{
  if (argc != 5)
    return 2;
  const struct rlimit limit = {16, 16};
  if (std::signal(SIGXFSZ, SIG_IGN) == SIG_ERR || setrlimit(RLIMIT_FSIZE, &limit) != 0)
    return 2;
  execv(argv[1], argv + 1);
  return 2;
}
