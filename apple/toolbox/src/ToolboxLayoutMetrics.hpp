#ifndef LOKA_TOOLBOX_LAYOUT_METRICS_HPP
#define LOKA_TOOLBOX_LAYOUT_METRICS_HPP

#include "app/layout/RailSpacing.hpp"

/** Toolbox-native geometry shared by layout projections and control painters.
    Each member has its out-of-class definition in
    ToolboxPlatformLayoutHandlers.cpp; a new member adds one there too. */
struct ToolboxLayoutMetrics
{
  /** Both axes use the same native container gap. */
  static const short kDefaultGap = 8;
  static const short kRootInset = 12;
  /** Inherited by plain Text. A future subtree-specific line height must make
      the height query refuse, since it cannot resolve a leaf's ancestry. */
  static const short kRootLineHeight = 14;
  static const short kDefaultLineHeight = 12;
  static const short kImageFallbackHeight = 80;
  /** LayoutState.y is the top edge of the node's box on every rail;
   * baseline nodes draw their text at y + lineHeight - kControlAscentInset. */
  static const short kControlAscentInset = 2;
  static const short kControlDescent = 6;
  /** Horizontal title inset on each side of a native push button. */
  static const short kPushButtonTitleInset = 8;
  static const short kEditTextDescent = 8;
  static const loka::app::layout::RailSpacing &spacing()
  {
    static const loka::app::layout::RailSpacing value(kDefaultGap, kDefaultGap, kRootInset);
    return value;
  }
};

#endif // LOKA_TOOLBOX_LAYOUT_METRICS_HPP
