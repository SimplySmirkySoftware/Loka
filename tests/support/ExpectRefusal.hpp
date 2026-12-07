#ifndef LOKA_TESTS_SUPPORT_EXPECT_REFUSAL_HPP
#define LOKA_TESTS_SUPPORT_EXPECT_REFUSAL_HPP

#include "support/TestVerify.hpp"
#include <string>
#if defined(__linux__)
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#endif

namespace loka_test
{
  inline void expectRefusal(void (*probe)(), const char *diagnostic)
  {
#ifdef NDEBUG
    (void)diagnostic;
    probe();
#elif defined(__linux__)
    int output[2];
    LOKA_VERIFY(pipe(output) == 0);
    const pid_t child = fork();
    LOKA_VERIFY(child >= 0);
    if (!child)
    {
      close(output[0]);
      LOKA_VERIFY(dup2(output[1], STDERR_FILENO) >= 0);
      close(output[1]);
      probe();
      _exit(0);
    }
    close(output[1]);
    std::string message;
    char buffer[512];
    ssize_t count;
    while ((count = read(output[0], buffer, sizeof(buffer))) > 0)
      message.append(buffer, static_cast<size_t>(count));
    close(output[0]);
    int status = 0;
    LOKA_VERIFY(waitpid(child, &status, 0) == child);
    LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    LOKA_VERIFY(message.find(diagnostic) != std::string::npos);
#else
    (void)probe;
    (void)diagnostic;
    std::fprintf(stderr, "[skip] Debug refusal subprocess needs fork\n");
#endif
  }
} // namespace loka_test
#endif
