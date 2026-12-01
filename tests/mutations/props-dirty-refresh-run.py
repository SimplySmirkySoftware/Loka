#!/usr/bin/env python3
"""Exercise retained dirty registration, union repair and synchronous withdrawal."""

from window_mutations import main

NODE = "common/app/scene/Node.cpp"
BOUNDARY = "common/app/scene/boundary/Boundary.cpp"
REFRESH = "BoundaryNode::refreshDirtySources(*this);"
BIND = "this->bindingsFollowProps();"
ORDER = f"{REFRESH}\n        {BIND}"
OMITTED = "this->ledger_.withdraw(*row);\n                row->source = DirtySourceKey::none();"

MUTATIONS = [
    ("no-refresh", NODE, REFRESH, "", "testDirtyRefreshImageSwap",
     "NodeObservedUsesTestAccess::mark(*f.leaf) & NODE_DIRTY_LAYOUT"),
    ("after-bindings", NODE, ORDER, f"{BIND}\n        {REFRESH}", "testDirtyRefreshBeforeBindings",
     "Item::residents[0]->atBinding == NODE_DIRTY_PROPS"),
    ("keep-omitted", BOUNDARY, OMITTED, "", "testDirtyRefreshImageSwap",
     "NodeObservedUsesTestAccess::storageCount(*f.leaf) == rows"),
    ("stale-union", BOUNDARY, "else if (!chain->boundary->isComposingPhase())\n            rebuildUnion(entry);",
     "", "testDirtyRefreshShared", "f.rail.onChangeCallCount() == before"),
    ("omit-selectors", BOUNDARY, "boundary->registerBranchSeatDirtySources(*this);", "(void)boundary;",
     "testDirtyRefreshSelector",
     "NodeObservedUsesTestAccess::flagsFor(*root, &shown) == (NODE_DIRTY_CHILD | NODE_DIRTY_LAYOUT)"),
    ("keep-parked", BOUNDARY, "uses.withdraw();\n          return;", "return;", "testDirtyRefreshParked",
     "NodeObservedUsesTestAccess::useCount(*node) == 0"),
    ("keep-partial", BOUNDARY, "uses.withdraw();\n          owner->noteComposeAllocationFailure();",
     "owner->noteComposeAllocationFailure();", "testDirtyRefreshGrowthRefusal",
     "NodeObservedUsesTestAccess::useCount(*f.leaf) == 0"),
    ("always-rebuild", BOUNDARY, "else if (oldFlags & ~row->flags)", "else", "testDirtyRefreshLazyCost",
     "after.unionRowsVisited == before.unionRowsVisited"),
    ("include-unvisited", BOUNDARY, "else if (!chain->boundary->isComposingPhase())", "else",
     "testDirtyRefreshLazyInPass", "SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS"),
    ("keep-pass-union", "common/app/scene/boundary/detail/BoundaryObservedState.hpp",
     "entries[i].flags = binding->chain.prune(this->pass.generation);", "binding->chain.prune(this->pass.generation);",
     "testDirtyRefreshPreviouslyVisited", "SceneTestAccess::accumulatedBoundaryDirtyFlags(f.scene, owner) == NODE_DIRTY_PROPS"),
    ("no-compose-phase", "common/app/scene/boundary/Boundary.hpp",
     ": BoundaryComposePhaseScope(boundary ? boundary->beginComposePhaseScope() : BoundaryComposePhaseScope(0)),",
     ": BoundaryComposePhaseScope(0),", "testDirtyRefreshDirectRootPass", "this->duringWrite == NODE_DIRTY_PROPS"),
    ("keep-owner", NODE, "this->owner_ = 0;", "", "testDirtyRefreshRetiredOwner",
     "scene::testing::paintBaselineStats().registeredRefreshCalls == before"),
]

if __name__ == "__main__":
    main(MUTATIONS, "props-dirty-refresh-mutations", __doc__)
