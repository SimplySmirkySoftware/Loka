#!/usr/bin/env python3
"""Exercise retained dirty registration, union repair and synchronous withdrawal."""

from window_mutations import main

NODE = "common/app/scene/Node.cpp"
BOUNDARY = "common/app/scene/boundary/Boundary.cpp"
REFRESH = "BoundaryNode::refreshDirtySources(*this);"
BIND = "this->bindingsFollowProps();"
ORDER = f"{REFRESH}\n        {BIND}"
OMITTED = "this->ledger_.withdraw(*row);\n                row->source = DirtySourceKey::none();"

LEDGER = "common/app/scene/boundary/detail/BoundaryObservedState.hpp"
REPAIR = "rebuildUnion(entry, chain->boundary->isComposingPhase() ? this->pass.generation : 0, entry.flags);"

MUTATIONS = [
    ("no-refresh", NODE, REFRESH, "", "testDirtyRefreshImageSwap",
     "NodeObservedUsesTestAccess::mark(*f.leaf) & NODE_DIRTY_LAYOUT"),
    ("after-bindings", NODE, ORDER, f"{BIND}\n        {REFRESH}", "testDirtyRefreshBeforeBindings",
     "Item::residents[0]->atBinding == NODE_DIRTY_PROPS"),
    ("keep-omitted", BOUNDARY, OMITTED, "", "testDirtyRefreshImageSwap",
     "NodeObservedUsesTestAccess::storageCount(*f.leaf) == rows"),
    ("stale-union", BOUNDARY, REPAIR,
     "(void)entry;", "testDirtyRefreshShared", "f.rail.onChangeCallCount() == before"),
    ("omit-selectors", BOUNDARY, "boundary->registerBranchSeatDirtySources(*this);", "(void)boundary;",
     "testDirtyRefreshSelector",
     "NodeObservedUsesTestAccess::flagsFor(*root, &shown) == (NODE_DIRTY_CHILD | NODE_DIRTY_LAYOUT)"),
    ("keep-parked", BOUNDARY, "uses.withdraw();\n          return;", "return;", "testDirtyRefreshParked",
     "NodeObservedUsesTestAccess::useCount(*node) == 0"),
    ("keep-partial", BOUNDARY, "uses.withdraw();\n          if (owner->isComposingPhase())",
     "if (owner->isComposingPhase())", "testDirtyRefreshGrowthRefusal",
     "NodeObservedUsesTestAccess::useCount(*f.leaf) == 0"),
    ("always-rebuild", BOUNDARY, "if (oldFlags & ~row->flags)", "if (row->subscription)", "testDirtyRefreshLazyCost",
     "after.unionRowsVisited == before.unionRowsVisited"),
    ("include-unvisited", BOUNDARY, REPAIR,
     "rebuildUnion(entry, 0, entry.flags);",
     "testDirtyRefreshLazyInPass", "SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS"),
    ("keep-pass-union", "common/app/scene/boundary/detail/BoundaryObservedState.hpp",
     "entries[i].flags = binding->chain.prune(this->pass.generation);", "binding->chain.prune(this->pass.generation);",
     "testDirtyRefreshPruneUnion", "SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS"),
    ("no-compose-phase", "common/app/scene/boundary/Boundary.hpp",
     ": BoundaryComposePhaseScope(boundary ? boundary->beginComposePhaseScope() : BoundaryComposePhaseScope(0)),",
     ": BoundaryComposePhaseScope(0),", "testDirtyRefreshDirectRootPass", "this->duringWrite == NODE_DIRTY_PROPS"),
    ("keep-owner", NODE, "this->owner_ = 0;", "", "testDirtyRefreshRetiredOwner",
     "scene::testing::paintBaselineStats().registeredRefreshCalls == before"),
    ("no-refusal-request", BOUNDARY, "owner->requestOwnInputUpdate(NODE_DIRTY_PROPS);", "(void)owner;",
     "testDirtyRefreshGrowthRefusal", "NodeObservedUsesTestAccess::mark(*f.leaf) == NODE_DIRTY_PROPS"),
    ("skip-in-pass-repair", BOUNDARY, REPAIR, "if (!chain->boundary->isComposingPhase()) " + REPAIR,
     "testDirtyRefreshPreviouslyVisited", "SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS"),
    ("no-union-early-stop", LEDGER, "if (previousUnion && (entry.flags & previousUnion) == previousUnion)\n              break;",
     "(void)previousUnion;", "testDirtyRefreshLazyCost",
     "scene::testing::paintBaselineStats().unionRowsVisited - beforeSwap == windowItems - 1"),
    ("repeat-entry-search", BOUNDARY, "!this->ledger_.alreadyContributed(*row, oldFlags)", "row->subscription",
     "testDirtyRefreshLazyCost", "scene::testing::paintBaselineStats().registrationEntryComparisons == beforeDistinct"),
]

if __name__ == "__main__":
    main(MUTATIONS, "props-dirty-refresh-mutations", __doc__)
