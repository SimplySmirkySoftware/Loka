#include "FieldGuide.hpp"
#include "app/doc/Render.hpp"
#include <cstdio>
#include <cstring>

#if defined(TEST_BUILD) || defined(LOKA_DIAG)
#error DocumentPage requires the common shipping configuration
#endif

/** Cost: renders one guide and writes its bytes once per invocation. */
int main(int argc, char **argv)
{
  if (argc > 2 || (argc == 2 && std::strcmp(argv[1], "--html") != 0))
  {
    std::fputs("Usage: DocumentPage [--html]\n", stderr);
    return 2;
  }
  using fieldguide::FieldGuide;
  using namespace loka::app;
  std::string out;
  const fieldguide::GuideProps<FieldGuide> props;
  const bool written = argc == 2 ? doc::RenderHtml(scene::Boundary<FieldGuide>(props), out)
                                 : doc::RenderMarkdown(scene::Boundary<FieldGuide>(props), out);
  if (!written)
    return 1;
  return std::fwrite(out.data(), 1, out.size(), stdout) == out.size() && std::fflush(stdout) == 0 ? 0 : 1;
}
