#!/usr/bin/env python3
"""Require a distinct owner cost or projection assertion for each window-family mutant."""

from window_mutations import main

LIST = "common/app/nodes/nestable/LazyList.hpp"
VIEW = "common/app/nodes/nestable/LazyView.hpp"
COST = "testLazyListOwnerEntryCosts"
MUTATIONS = [
    ("measurement-only-admission", LIST, "if (!(sample == this->last_))",
     "if (!(sample.measurement == this->last_.measurement))", "testLazyListAllocRetryPerDistinctInput",
     "lokaAllocMatchingAttempts() == 2 && calls == 5"),
    ("rebuild-on-scroll", LIST, "if (previous.list && previous == next)\n            return;",
     "if (previous.list && previous == next) { this->spans_.begin(Stamp(), 0, 0); }",
     COST, "calls == 0"),
    ("rebuild-on-query", LIST, "return this->spans_.extent();",
     "ListGeometry copy(this->props_); EntryChanges changes;\n"
     "          core::MutableState<typename Rows::Key> prior; copy.select(this->last_.viewport, changes, prior); return copy.spans_.extent();",
     "testLazyListExtentPreflightCostsZeroRows", "calls == 0"),
    ("insert-full-build", LIST, "this->spans_.insert(previous, next, sampled, sampledHeight, this->serial_)",
     "Spans::REBUILD", COST, "calls == 1"),
    ("replay-on-rebuild", LIST, "result = this->spans_.begin(next, input.capacity, this->serial_);",
     "changes.setDelivery(DELIVER_WINDOW); result = this->spans_.begin(next, input.capacity, this->serial_);",
     "testLazyListPublicationAndLayoutRequests", "binds == bound"),
    ("omit-layout-request", LIST, "owner.markViewDirty(scene::NODE_DIRTY_LAYOUT);", "(void)owner;",
     "testLazyListPublicationAndLayoutRequests", "owner.layoutOnlyRequests == wake + 1"),
    ("wake-per-change", LIST, "bool layout_;", "unsigned layout_;", COST,
     "calls == 6 && owner.layoutOnlyRequests == wake + 1 && binds == bound + 1",
     ("this->layout_ |= edge;", "this->layout_ += edge;"),
     ("if (this->layout_)", "for (unsigned i = 0; i < this->layout_; ++i)")),
    ("fixed-prefix-allocation", VIEW, "layout::LazyLayout policy = p.layout;",
     'const core::LokaAllocationSite site("LazySpans", "Prefix");\n'
     "          core::LokaFreeRaw(core::LokaAllocRaw((p.list->capacity() + 1) * sizeof(int), site), site);\n"
     "          layout::LazyLayout policy = p.layout;", "testLazyListRecipeAndFixedGridControls",
     "calls == 0 && lokaAllocMatchingAttempts() == 0"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-list-owner-mutations", __doc__)
