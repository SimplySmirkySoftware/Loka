#!/usr/bin/env python3
"""Pin incoming-slot repairs, synchronous resets and direct unlink cost."""

from window_mutations import main

CHAIN = "common/app/scene/boundary/detail/BoundaryObservedState.hpp"
ORDERS = "testObservedUseChainUnlinkOrders"
PRUNE = "testObservedUseChainPruneClear"
UNLINK = "          splice(use);"
PRUNE_SPLICE = "              splice(*use);"
REPLACE = "*use.prevLink = use.nextSubscription;"
OLD_SCAN = """          ObservedUse **slot = &this->uses;
          while (*slot && *slot != &use)
          {
#ifdef TEST_BUILD
            ++testing::paintBaselineStats().unlinkRowsVisited;
#endif
            slot = &(*slot)->nextSubscription;
          }
          assert(*slot == &use);
          *slot = use.nextSubscription;
          if (use.nextSubscription)
            use.nextSubscription->prevLink = slot;"""

MUTATIONS = [
    ("no-old-head-repair", CHAIN,
     "          if (this->uses)\n            this->uses->prevLink = &use.nextSubscription;\n", "",
     ORDERS, 'matches("10")'),
    ("no-interior-successor-repair", CHAIN, UNLINK,
     "          if (use.prevLink == &this->uses) splice(use);\n          else " + REPLACE,
     ORDERS, "matches(remaining)"),
    ("no-prune-successor-repair", CHAIN, PRUNE_SPLICE, "              *use->prevLink = use->nextSubscription;",
     PRUNE, 'f.matches("30")'),
    # Move the reset to splice so only the uninterrupted clear walk loses it.
    ("clear-keeps-slot", CHAIN, "          use.prevLink = 0;\n", "",
     PRUNE, 'f.matches("")',
     ("use.nextSubscription->prevLink = use.prevLink;", "use.nextSubscription->prevLink = use.prevLink;\n          use.prevLink = 0;")),
    ("no-head-replacement", CHAIN, REPLACE,
     "if (use.prevLink != &use.subscription->uses) " + REPLACE, ORDERS, "matches(remaining)"),
    ("prune-bypasses-splice", CHAIN, PRUNE_SPLICE, "", PRUNE, 'f.matches("30")'),
    ("scanning-unlink", CHAIN, UNLINK, OLD_SCAN, "testObservedUseLazyUnlinkCost",
     "stats.unlinkRowsVisited - before == Width"),
]

if __name__ == "__main__":
    main(MUTATIONS, "observed-use-unlink-mutations", __doc__)
