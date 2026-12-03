#!/usr/bin/env python3
"""Require the named value assertion for each global or local prefix mutant."""

from window_mutations import main

TABLE = "common/app/layout/LazySpans.hpp"
SLICE = "common/app/layout/LazySlice.hpp"
EDGES = "testLazySpansSelection"
WINDOW = "w.first == first && w.count == count"
PREFIX = "table.base(s, j, out) && out == total"
ORACLE = "testLazySpansOracle"
WALLS = "testLazySpansRefusals"
FRAMES = "testLazySliceFrames"
MUTATIONS = [
    ("near-equality", TABLE, "this->ends_[mid + 1] <= edge", "this->ends_[mid + 1] < edge", EDGES, WINDOW),
    ("far-equality", TABLE, "this->ends_[mid] < edge", "this->ends_[mid] <= edge", EDGES, WINDOW),
    ("margin-on-empty", TABLE, "if (first == last)", "if (first == last && !margin)", EDGES, WINDOW),
    ("stale-predecessor", TABLE, " || !(previous == this->completed_)", "", WALLS,
     "t.update(wrong, wrongNext, 0, 2).action == LazySpans::REBUILD"),
    ("insert-keeps-suffix", TABLE, "this->ends_[j - 1] + delta", "this->ends_[i] + delta",
     ORACLE, PREFIX),
    ("remove-keeps-suffix", TABLE, "this->ends_[j + (kind == REMOVE)]", "this->ends_[j]", ORACLE, PREFIX),
    ("refused-slice-stays-readable", SLICE, "this->phase_ != COMPLETE || j > this->count_",
     "this->phase_ == FILLING || j > this->count_", FRAMES, "!slice.offset(0, out)"),
    ("equal-total-misses-middle-change", SLICE, "|| this->storage_[this->written_] != next",
     "|| (this->written_ == this->count_ && this->storage_[this->written_] != next)", FRAMES,
     "slice.finish() == (pass == 1 ? LazySlice::UNCHANGED : LazySlice::CHANGED)"),
    ("unstamped-base", TABLE, "!(s == this->completed_)", "((void)s, false)", WALLS, "!t.base(b, 0, out) && out == -77"),
    ("unchecked-frame", SLICE, "|| base > INT_MAX - this->storage_[j + 1]", "", FRAMES,
     "!slice.frame(2, INT_MAX - 13, 10, frame)"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-spans-mutations", __doc__)
