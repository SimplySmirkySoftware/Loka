#ifndef LOKA_TESTS_SUPPORT_MAC_DRAWN_IMAGE_HPP
#define LOKA_TESTS_SUPPORT_MAC_DRAWN_IMAGE_HPP

#include "TestVerify.hpp"
#include <AppKit/AppKit.h>
#include <objc/runtime.h>

namespace loka
{
  namespace testing
  {
    /** Borrows the NSImage installed by LokaImageView without adding a production getter. */
    inline NSImage *drawnImage(NSView *view)
    {
      Ivar ivar = class_getInstanceVariable([view class], "image_");
      LOKA_VERIFY(ivar != 0);
      return (NSImage *)object_getIvar(view, ivar);
    }
  } // namespace testing
} // namespace loka
#endif
