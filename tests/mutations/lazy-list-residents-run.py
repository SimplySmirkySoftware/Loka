#!/usr/bin/env python3
"""Run on testing-release to include retained-Props refusal and local INVALID."""

from window_mutations import main

VIEW = "common/app/nodes/nestable/LazyView.hpp"
LIST = "common/app/nodes/nestable/LazyList.hpp"
CANVAS = "common/app/nodes/nestable/Canvas.hpp"
HANDLER = "common/app/layout/CanvasLayout.hpp"
EXTENT = "testLazyListExtentReadDuringResidentPass"
INVALID = "testLazyListInvalidResidentPreservesReadyBottom"
POSITION = "s.x == expected.x && s.y == origin + expected.y"
OFFER = "s.width == expected.width && s.height == expected.height"
OPEN = "pass.open(this->active_, scene, this->slice_, this->base_, placement, count);"
PLACEMENT = "Family::placement(*this->props.inputs, this->props.window.first, this->props.viewport->get())"
PREPARE = "canvas->prepareResidents(placement, pass);"
MUTATIONS = [
    ("prepare-in-placement", VIEW, "return " + PLACEMENT + ";",
     "const CanvasPlacement p = " + PLACEMENT + "; ResidentPass pass; this->props.prepare(p, pass); return p;",
     "testLazyListExtentPreflightCostsZeroRows", "residentCalls == before"),
    ("clear-marks-on-release", LIST, OPEN, OPEN + " pass.offer = &this->preparedWidth_;", EXTENT, OFFER,
     (CANVAS, "      ~ResidentPass()", "      int *offer;\n      ~ResidentPass()"),
     (CANVAS, "*this->slot_ = 0;", "*offer = this->width_; *this->slot_ = 0;")),
    ("live-sibling-lookup", HANDLER, "          ResidentPass pass;\n", "", EXTENT, POSITION,
     (PREPARE, "ResidentPass pass; " + PREPARE),
     ("if (!pass.frame", "ResidentPass pass; canvas->prepareResidents(canvas->placement(), pass); if (!pass.frame")),
    ("nested-rebuild", LIST, "if (this->active_)", "if (false && this->active_)",
     "testLazyListNestedLayoutBorrowsOuterFrames", "original.run(*f.canvas()) == 15 && f.scene.hasPendingInvalidation()"),
    ("rebase-on-extent-only", LIST, "changes.applied(result.extentChanged);",
     "extentChanged_ = result.extentChanged; changes.applied(result.extentChanged);",
     "testLazyListBaseMovesWithoutLocalMeasurement", POSITION,
     ("const Stamp *s = this->spans_.completedStamp();", "if (!extentChanged_) { return false; } const Stamp *s = this->spans_.completedStamp();"),
     ("Spans spans_;", "bool extentChanged_; Spans spans_;"),
     ("last_(),", "extentChanged_(false), last_(),")),
    ("adopt-on-first-apply", VIEW, "const AcceptedRow receipt = {*this};",
     "changes.applied(this->reconcile(*this->props.inputs, this->key_, true)); const AcceptedRow receipt = {*this};",
     "testLazyListAdoptsSourceAfterReplay", POSITION),
    ("measure-refused-from-list", LIST, "ItemHeight<T>::read(row->props, width)",
     "ItemHeight<T>::read(live_->at(static_cast<unsigned short>(placement.firstIndex + i)).value, width)",
     INVALID, "invalid.run(*f.canvas(), 2) == 17 && invalid.visited == 0",
     ("this->adopted_ = inputs.liveProps().list;", "live_ = inputs.liveProps().list; this->adopted_ = live_;"),
     ("if (source != this->adopted_)", "live_ = source; if (source != this->adopted_)"),
     ("const core::ObservableList<T> *adopted_;", "const core::ObservableList<T> *live_; const core::ObservableList<T> *adopted_;"),
     ("if (!this->slice_.append", "(void)row; if (!this->slice_.append")),
    ("partial-local-invalid", LIST, "if (!this->slice_.append(ItemHeight<T>::read(row->props, width)))\n                  break;",
     "if (!this->slice_.append(ItemHeight<T>::read(row->props, width))) { count = i; this->slice_.begin(i); "
     "for (unsigned j = 0; j < i; ++j) this->slice_.append(ItemHeight<T>::read("
     "static_cast<typename T::NodeType *>(this->at(j))->props, width)); break; }",
     INVALID, "invalid.run(*f.canvas(), 2) == 17 && invalid.visited == 0"),
    ("fixed-slice-tail", VIEW, "this->allocate(count, 0);",
     "layout::LazySlice slice; this->allocate(count, &slice);", "testLazyListRecipeAndFixedGridControls",
     "lastMatchingAllocationBytes() == fixed.canvas()->childrenCount() * sizeof(IndexRow)"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-list-resident-mutations", __doc__, preset="testing-release")
