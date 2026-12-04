#!/usr/bin/env python3
"""Pin captured LazyView construction, install delivery and wake placement."""

from window_mutations import main

VIEW = "common/app/nodes/nestable/LazyView.hpp"
STALE_PROPS = "f.r.cards[i] && f.r.cards[i]->props.label.equals(expected)"
NESTED = "testLazyViewNestedDelivery"
AFTER_CAPTURE = "this->items_.capture(canvas->asNestable()->childrenHead());"
OWE_RANGE = "        if (first < end)\n          this->items_.owe(first - window.first, end - window.first);"
NESTED_GUARD = "        if (this->delivery_ == WALKING || (carried && !composeTail))\n          return;"
LAST_ROW = "          if (local == last)\n            break;"
DISCARD = "while (this->items_.hasDebt()) this->items_.takeOwed();"


def interrupt_nested(condition, snapshot=""):
    # Reproduce the old restart from window.first on the following compose.
    return (
        OWE_RANGE, snapshot + OWE_RANGE + "\n        if (this->delivery_ == WALKING && " + condition + ")"
        + "\n        {\n          this->delivery_ = FRESH;\n          return;\n        }",
        (LAST_ROW, "          if (this->delivery_ == FRESH)\n          {\n            " + DISCARD
         + "\n            this->items_.owe(0, window.count);\n            break;\n          }\n" + LAST_ROW),
    )


OFF_OLD, OFF_NEW, OFF_STOP = interrupt_nested("first >= end")
UNREAD_OLD, UNREAD_NEW, UNREAD_STOP = interrupt_nested(
    "first < end && before == this->items_.lastOwed()", "        const unsigned before = this->items_.lastOwed();\n")

MUTATIONS = [
    ("ignore-source", VIEW, "this->source_ != &list || ", "",
     "testLazyViewEqualRevisionSourceSwap", STALE_PROPS),
    ("last-range-only", VIEW, "first = window.first;\n          end = limit;",
     "first = list.revision().get().change.first;\n          end = first + list.revision().get().change.count;",
     "testLazyViewWarmInstallDelivery", STALE_PROPS),
    ("ack-at-candidate-start", VIEW, "delivery_(FRESH)", "delivery_(READY)",
     "testLazyViewCleanInstallAppliesNoRows", "cleanBinds == 10"),
    ("ack-failed-pass", VIEW, "if (!this->matches(list))\n          this->items_.owe(0, window.count);",
     "if (!this->matches(list))\n          " + DISCARD, "testLazyViewEqualRevisionSourceSwap", STALE_PROPS),
    ("service-before-outgoing-detach", VIEW, AFTER_CAPTURE,
     AFTER_CAPTURE + "\n        typename Family::EntryChanges changes;\n"
     "        this->serviceDelivery(0, 0, this->componentContext()->scene(), changes);",
     "testLazyViewOutgoingDetachDelivery", STALE_PROPS,
     ("          this->serviceDelivery(0, 0);\n", "")),
    ("live-construction", VIEW, "lazy_view_detail::ItemValue<T>(\n              this->source_->at(static_cast<unsigned short>(window.first + i)).value)",
     "LazyItem<T>(*this->source_, static_cast<unsigned short>(window.first + i))",
     "testLazyViewBuildsFromCapturedRows", "constructed[i] == 9 + i"),
    ("recursive-delivery", VIEW, NESTED_GUARD, "        if (this->delivery_ != WALKING && carried && !composeTail) return;",
     NESTED, "reentrantBindings == 0"),
    ("skip-last-row-recheck", VIEW, OWE_RANGE,
     "        if (this->delivery_ == WALKING && !this->items_.hasDebt()) return;\n" + OWE_RANGE,
     NESTED, "rowVisits == 13"),
    ("no-stale-wake", VIEW, "          if (scene)\n            scene->requestLayoutAfterRun();\n          return;\n        }\n        if (window.count",
     "          (void)scene;\n          return;\n        }\n        if (window.count",
     "testLazyViewStaleColdCaptureWakes", "f.flex()->childrenHead() && f.r.cards[0]"),
    ("interrupt-off-window", VIEW, OFF_OLD, OFF_NEW, "testLazyViewNestedOffWindowEdit", STALE_PROPS, OFF_STOP),
    ("interrupt-unread-suffix", VIEW, UNREAD_OLD, UNREAD_NEW, "testLazyViewNestedUnreadEdit", STALE_PROPS, UNREAD_STOP),
    ("widen-owed-range", VIEW, OWE_RANGE,
     OWE_RANGE + "\n        if (carried && composeTail) this->items_.owe(0, window.count);",
     NESTED, "rowVisits == 13"),
    ("reattach-without-resample", VIEW,
     "        if (this->delivery_ != FRESH)\n          this->items_.owe(0, this->key_.window.count);\n", "",
     "testLazyViewParkedGenerationWithDebtReattaches", STALE_PROPS),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-view-catch-up-mutations", __doc__)
