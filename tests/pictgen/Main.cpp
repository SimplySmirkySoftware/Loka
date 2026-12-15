#include "Fixtures.hpp"
#include <cstddef>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#endif
#if defined(__SANITIZE_ADDRESS__)
#define PICTGEN_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define PICTGEN_TEST_ASAN 1
#endif
#endif
const char *tool;
namespace
{
  void limit(int resource, rlim_t n)
  {
    struct rlimit r = {n, n};
    CHECK(setrlimit(resource, &r) == 0);
  }
#ifdef __linux__
  template <size_t N> void install(struct sock_filter (&rules)[N])
  {
    struct sock_fprog program = {N, rules};
    CHECK(!prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0));
    CHECK(!prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program));
  }
  // seccomp exposes syscall arguments as 64-bit slots on all Linux ABIs.
  const unsigned lowWordOffset = __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ ? 4 : 0;
#endif
  void inject(Fault fault)
  {
    if (fault == WriteLimit)
    {
      std::signal(SIGXFSZ, SIG_DFL);
      limit(RLIMIT_FSIZE, 64);
    }
    if (fault == MemoryLimit)
    {
#ifndef PICTGEN_TEST_ASAN
      limit(RLIMIT_AS, 32 * 1024 * 1024);
#endif
    }
#ifdef __linux__
    if (fault == ExclusiveCreate)
    {
      // Only an exclusive open can create a file during this conversion.
      struct sock_filter rules[] = {
          BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
#ifdef SYS_open
          BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_open, 0, 2),
          BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[1]) + lowWordOffset),
          BPF_STMT(BPF_JMP | BPF_JA, 2),
#endif
          BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_openat, 0, 3),
          BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[2]) + lowWordOffset),
          BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, O_CREAT, 0, 1),
          BPF_JUMP(BPF_JMP | BPF_JSET | BPF_K, O_EXCL, 0, 1),
          BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
          BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EEXIST)};
      install(rules);
    }
    if (fault == RenameFailure)
    {
      struct sock_filter rules[] = {BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
#ifdef SYS_rename
                                    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_rename, 0, 1),
                                    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EIO),
#endif
#ifdef SYS_renameat
                                    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_renameat, 0, 1),
                                    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EIO),
#endif
#ifdef SYS_renameat2
                                    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_renameat2, 0, 1),
                                    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EIO),
#endif
                                    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW)};
      install(rules);
    }
    if (fault == CloseFailure)
    {
      // The loader and sanitizer may close other descriptors during startup.
      struct sock_filter rules[] = {
          BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
          BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_close, 0, 3),
          BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0]) + lowWordOffset),
          BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 4, 0, 1),
          BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EIO),
          BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW)};
      install(rules);
    }
#endif
  }
} // namespace
int run(const char *source, const char *out, const char *w, const char *h, Fault fault)
{
  const pid_t child = fork();
  CHECK(child >= 0);
  if (!child)
  {
    int log = open("stderr.log", O_WRONLY | O_CREAT | O_TRUNC, 0600);
    CHECK(log >= 0 && dup2(log, 2) >= 0);
    close(log);
    // CTest can pass its log fd to children. Keep the CLI descriptor
    // layout deterministic for the close-failure pin.
    for (int fd = 3; fd < 64; ++fd)
      close(fd);
    inject(fault);
    if (w)
      execl(tool, tool, source, out, "--size", w, h, static_cast<char *>(0));
    else
      execl(tool, tool, source, out, static_cast<char *>(0));
    _exit(126);
  }
  int status;
  struct rusage usage;
  CHECK(wait4(child, &status, 0, &usage) == child);
  if (fault == MemoryLimit)
  {
#ifdef PICTGEN_TEST_ASAN
    std::fprintf(stderr, "[skip] ASan reserves shadow address space; RLIMIT_AS omitted for this run\n");
#endif
    std::fprintf(stderr, "largest source: peak RSS %ld (host ru_maxrss units)\n", usage.ru_maxrss);
  }
  CHECK(WIFEXITED(status));
  return WEXITSTATUS(status);
}
int main(int argc, char **argv)
{
  CHECK(argc >= 3);
  tool = argv[1];
  fixture = argv[2];
  if (!std::strcmp(fixture, "FieldGuide"))
  {
    CHECK(argc == 4);
    CHECK(run(argv[3]) == 0);
    const Bytes picture = load("out.pict");
    CHECK(picture.size() <= 20436); // whole file: 512 + 82 + 320 * 62 + 2
    walk(picture, 480, 320);
    return 0;
  }
  CHECK(argc == 3);
  if (!std::strcmp(fixture, "Pixels"))
    pixels();
  else if (!std::strcmp(fixture, "Pack"))
    packing();
  else if (!std::strcmp(fixture, "Refusals"))
    refusals();
  else if (!std::strcmp(fixture, "FileBudget"))
    fileBudget();
  else if (!std::strcmp(fixture, "Largest"))
    largest();
  else if (!std::strcmp(fixture, "Limits"))
    limits();
  else if (!std::strcmp(fixture, "Publication"))
    publication();
  else if (!std::strcmp(fixture, "Rig"))
    rig();
  else
    CHECK(false);
  return 0;
}
