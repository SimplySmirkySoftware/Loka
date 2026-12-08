#include "Publisher.hpp"
#include "PngReader.hpp"
#include <csignal>
#include <cstring>
namespace
{
  const char usage[] = "Usage: LokaPictGen <in.png> <out.pict> [--size W H]";
  bool dimension(const char *s, unsigned &value)
  {
    for (; *s; ++s)
    {
      if (*s < '0' || *s > '9')
        return false;
      const unsigned digit = static_cast<unsigned>(*s - '0');
      if (value > (4096 - digit) / 10)
        return false;
      value = 10 * value + digit;
    }
    return value != 0;
  }
  const char *run(int argc, char **argv)
  {
    unsigned w = 0, h = 0;
    if (argc != 3 && argc != 6)
      return usage;
    if (argc == 6 && (std::strcmp(argv[3], "--size") || !dimension(argv[4], w) || !dimension(argv[5], h)))
      return "expected --size W H with decimal dimensions from 1 to 4096";
    pictgen::PngReader reader;
    const char *error = reader.open(argv[1], argv[2]);
    if (error)
      return error;
    pictgen::Publisher publisher(argv[2]);
    FILE *out = publisher.create();
    if (!out)
      return "cannot create sibling temporary";
    error = reader.convert(out, w, h);
    if (error)
      return error;
    return publisher.commit() ? 0 : "cannot publish picture";
  }
} // namespace
int main(int argc, char **argv)
{
  if (argc == 2 && !std::strcmp(argv[1], "--help"))
  {
    std::puts(usage);
    std::puts("Convert non-interlaced PNG to 1-bit PICT. Source limit: 8192 x 8192 and 64 MiB. Output limit: 4096 x "
              "4096.\nStored samples are used directly; gAMA, sRGB, iCCP and sBIT are ignored.");
    return 0;
  }
  // Let stdio report a file-size limit through the publisher's cleanup path.
  const char *error = std::signal(SIGXFSZ, SIG_IGN) == SIG_ERR ? "cannot handle output size limits" : run(argc, argv);
  if (!error)
    return 0;
  std::fprintf(stderr, "%s\n", error);
  return 1;
}
