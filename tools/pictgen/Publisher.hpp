#ifndef PICTGEN_PUBLISHER_HPP
#define PICTGEN_PUBLISHER_HPP
#include <cstdio>
namespace pictgen
{
  /** A sibling temporary belongs to this publisher through close and rename. */
  class Publisher
  {
    const char *destination_;
    char *temporary_;
    FILE *stream_;
    Publisher(const Publisher &);
    Publisher &operator=(const Publisher &);

  public:
    explicit Publisher(const char *destination)
        : destination_(destination),
          temporary_(0),
          stream_(0)
    {
    }
    ~Publisher();
    FILE *create();
    bool commit();
  };
} // namespace pictgen
#endif
