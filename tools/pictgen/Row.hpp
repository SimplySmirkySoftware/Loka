#ifndef PICTGEN_ROW_HPP
#define PICTGEN_ROW_HPP
#include <cstddef>
#include <cstdlib>
namespace pictgen
{
  /** Zero-initialized, fallible workspace for one row of scalar samples. */
  template <class T> class Row
  {
    T *data_;
    Row(const Row &);
    Row &operator=(const Row &);

  public:
    explicit Row(std::size_t count)
        : data_(count <= static_cast<std::size_t>(-1) / sizeof(T) ? static_cast<T *>(std::calloc(count, sizeof(T))) : 0)
    {
    }
    ~Row()
    {
      std::free(data_);
    }
    T *data()
    {
      return data_;
    }
  };
} // namespace pictgen
#endif
