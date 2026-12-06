#!/usr/bin/env python3
"""Verify publication order and retained delivery on successful warm ATTACH."""

from window_mutations import main

BOUNDARY = "common/app/scene/boundary/Boundary.hpp"
VIEW = "common/app/nodes/nestable/LazyView.hpp"
PIN = "testLazyWindowSuccessfulAttachRedirects"
GUARD = (
    "            if (context.nodeStorage())\n"
    "            {\n"
    "              const detail::SeatReservation *seat = plan.seat()->seatReservation();\n"
    "              if (seat && seat->replacementPolicy() == detail::PRESERVE_INSTALLED && !candidate->matchesCurrentKey())\n"
    "                return false;\n"
    "            }\n"
)
ATTACH = "              this->composeTree(accepted.root, declarationContext, COMPOSE_EVENT_ATTACH, this);"
HANDOFF = "          pending.take();"
OUTGOING = "published->instance == (commitB ? 2 : 3)"
MUTATIONS = [
    ("keep-discarded-requests", "common/app/scene/boundary/detail/BranchSeatDeclaration.hpp",
     "          if (this->isSet())\n            this->get()->seats.cancelReservationRequests();\n", "",
     "testLazyScopeDiscardedNestedRequests", "RequestAccess::requestsObserving(owner, owner.discarded) == 0"),
    ("omit-check", BOUNDARY, GUARD, "", PIN, OUTGOING),
    ("before-attach", BOUNDARY, GUARD, "", PIN, OUTGOING, (ATTACH, GUARD + ATTACH)),
    ("after-replace-child", BOUNDARY, GUARD, "", PIN,
     "published->instance == 1 && published->local.get() == 42",
     (HANDOFF, GUARD.replace("context.nodeStorage()", "candidate.isSet() && context.nodeStorage()") + HANDOFF)),
    ("compare-installed", BOUNDARY, "!candidate->matchesCurrentKey()", "!plan.seat()->needsBranchDeclaration()",
     PIN, OUTGOING),
    ("consume-cancelled-delivery", VIEW,
     "if (wasPending || delivery == DELIVER_WINDOW)\n            this->serviceDelivery(0, this->props.list->size(), changes);",
     "if (wasPending || delivery == DELIVER_WINDOW)\n            this->serviceDelivery(0, wasPending ? 0 : this->props.list->size(), changes);",
     PIN, 'row->props.text == "edited A"'),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-warm-commit-mutations", __doc__)
