#include DOCGEN_HEADER
#include "app/doc/Render.hpp"
#include <cstdio>
#include <cstring>

#if defined(TEST_BUILD) || defined(LOKA_DIAG)
#error DocGen render fixtures require shipping common objects
#endif

/** Cost: render one generated page and write its bytes once per comparison. */
int main(int argc, char **argv)
{
  if (argc > 2 || (argc == 2 && std::strcmp(argv[1], "--html") != 0))
    return 2;
  using namespace loka::app;
  typedef loka_generated::DOCGEN_PAGE Page;
  std::string out;
  const bool ok =
      argc == 2 ? doc::RenderHtml(scene::Boundary<Page>(), out) : doc::RenderMarkdown(scene::Boundary<Page>(), out);
  return ok && std::fwrite(out.data(), 1, out.size(), stdout) == out.size() && std::fflush(stdout) == 0 ? 0 : 1;
}
