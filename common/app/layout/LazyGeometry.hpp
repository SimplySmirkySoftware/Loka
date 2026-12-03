#ifndef LOKA_APP_LAYOUT_LAZY_GEOMETRY_HPP
#define LOKA_APP_LAYOUT_LAZY_GEOMETRY_HPP

#include "core/Frame.hpp"

namespace loka
{
  namespace app
  {
    namespace layout
    {
      /** A completed half-open interval in declaration order. */
      struct LazyWindow
      {
        unsigned first;
        unsigned count;
      };

      enum LazyExtentStatus
      {
        LAZY_EXTENT_READY,
        LAZY_EXTENT_INVALID_INPUT,
        LAZY_EXTENT_INT_RANGE_REFUSED
      };

      /** Extent and refusal travel together; an empty list has a valid 0x0 extent. */
      struct LazyExtent
      {
        LazyExtentStatus status;
        loka::core::Frame frame;
      };

    } // namespace layout
  } // namespace app
} // namespace loka
#endif
