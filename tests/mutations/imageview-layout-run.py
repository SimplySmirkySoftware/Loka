#!/usr/bin/env python3
"""Verify live ImageView dirty routing in a mounted natural Row."""

from window_mutations import main

HEADER = "common/app/nodes/ImageView.hpp"
PROPS = "scene::NODE_DIRTY_PROPS"
LAYOUT = "scene::NODE_DIRTY_LAYOUT"
MASK = f"{PROPS} | {LAYOUT}"
MOVED = "following.state.x == initialX + (step == 1 ? 36 : 0)"
INTRINSIC_WIDTH = ("this->props.hasAttr_ && this->props.attr_.hasSizePolicyValue_ && "
                   "this->props.attr_.sizePolicyValue_ == IMAGE_VIEW_SIZE_INTRINSIC && "
                   "this->props.width_ <= 0")

MUTATIONS = [
    ("props-only", HEADER, MASK, PROPS, "testLiveImageIntrinsicRowMovesSibling", MOVED),
    ("height-only", HEADER, MASK, f"this->props.height_ <= 0 ? ({MASK}) : {PROPS}",
     "testLiveImageFixedHeightRowMovesSibling", MOVED),
    ("intrinsic-width-only", HEADER, MASK, f"{INTRINSIC_WIDTH} ? ({MASK}) : {PROPS}",
     "testLiveImageFixedSeatRelayout", "controller.onChangeCallCount() == before + 1"),
    ("layout-only", HEADER, MASK, LAYOUT, "testLiveImageIntrinsicRowMovesSibling",
     "controller.lastOnChangeFlags() & NODE_DIRTY_PROPS"),
]

if __name__ == "__main__":
    main(MUTATIONS, "imageview-layout-mutations", __doc__)
