#ifndef LOKA_MAC_NATIVE_GEOMETRY_HPP
#define LOKA_MAC_NATIVE_GEOMETRY_HPP

#include "MacProjection.hpp"

namespace loka
{
  namespace macos
  {
    /** Typed AppKit frame write; callers must project layout before entry.
        It marks nothing for display, and Tiger's AppKit does not mark the vacated
        rect either (measured, #1889). ZStack and ClipBox mark the old rect on the
        superview themselves; every other caller relies, where MacTextLayerCapable()
        is false, on MacScenePlatformController::repaintAfterPlacement at the end of
        the layout pass. Rail placement writes frames only inside that pass; a frame
        write outside it must mark the old and the new rects itself. */
    inline void SetMacFrame(NSView *view, const MacRect &frame)
    {
      [view setFrame:frame.r];
    }

    /** Apply a projected frame only when native geometry changes; report whether it changed. */
    inline bool ApplyMacFrame(NSView *view, const MacRect &frame)
    {
      if (NSEqualRects([view frame], frame.r))
        return false;
      SetMacFrame(view, frame);
      return true;
    }

    /** Native-to-native frame transfer (a replacement view takes its predecessor's place); nothing is projected. */
    inline void CopyMacFrame(NSView *to, NSView *from)
    {
      [to setFrame:[from frame]];
    }

    /** Width is projected; AppKit's unbounded measurement height stays native. */
    inline NSRect MacMeasurementBounds(const MacLength &width)
    {
      return NSMakeRect(0, 0, width.pt, CGFLOAT_MAX);
    }

    /** One-line natural measurement: neither axis is bounded, so nothing is projected. */
    inline NSRect MacUnboundedMeasurementBounds()
    {
      return NSMakeRect(0, 0, CGFLOAT_MAX, CGFLOAT_MAX);
    }

    /** Native document width includes at least the clip width; height is projected layout. */
    inline void SetMacDocumentSize(NSScrollView *scrollView, CGFloat width, const MacLength &height)
    {
      [[scrollView documentView] setFrame:NSMakeRect(0, 0, width, height.pt)];
    }

    /** Clip translation is applied by AppKit, never repeated for child frames. */
    inline void ScrollMacDocument(NSView *documentView, NSPoint origin)
    {
      [documentView scrollPoint:origin];
    }

    inline void ScrollMacDocument(NSView *documentView, const MacEdge &x, const MacEdge &y)
    {
      ScrollMacDocument(documentView, NSMakePoint(x.pt, y.pt));
    }

    /** Shortens a scroller's frame, fresh from AppKit tiling, by native clearance
        at its top and bottom edges in the scroll view's flippedness; clamps at zero. */
    inline void InsetMacScrollerFrame(NSView *scroller, bool flipped, CGFloat top, CGFloat bottom)
    {
      NSRect frame = [scroller frame];
      frame.origin.y += flipped ? top : bottom;
      frame.size.height -= top + bottom;
      if (frame.size.height < 0)
        frame.size.height = 0;
      [scroller setFrame:frame];
    }
  }
}
#endif
