#!/usr/bin/env python3
"""Pin captured LazyView construction, install delivery and wake placement."""

from window_mutations import main

VIEW = "common/app/nodes/nestable/LazyView.hpp"
STALE_PROPS = "f.r.cards[i] && f.r.cards[i]->props.label.equals(expected)"
NESTED = "testLazyViewNestedDelivery"
DEBT = "        if (this->delivery_ == INTERRUPTED || !this->matches(list))\n        {\n          this->delivery_ = OWED;"
AFTER_CAPTURE = "this->items_.capture(canvas->asNestable()->childrenHead());"

MUTATIONS = [
    ("ignore-source", VIEW, "this->source_ != &list || ", "",
     "testLazyViewEqualRevisionSourceSwap", STALE_PROPS),
    ("last-range-only", VIEW, "first = window.first;\n          end = limit;",
     "first = list.revision().get().change.first;\n          end = first + list.revision().get().change.count;",
     "testLazyViewWarmInstallDelivery", STALE_PROPS),
    ("ack-at-candidate-start", VIEW, "delivery_(FRESH)", "delivery_(SETTLED)",
     "testLazyViewDeliverySurvivesRefusalAndSlotReuse", STALE_PROPS),
    ("ack-failed-pass", VIEW, DEBT, DEBT.replace("= OWED;", "= SETTLED;"),
     NESTED, "rowVisits == partial + 10"),
    ("service-before-outgoing-detach", VIEW, AFTER_CAPTURE,
     AFTER_CAPTURE + "\n        this->serviceDelivery(0, 0, this->componentContext()->scene());",
     "testLazyViewOutgoingDetachDelivery", STALE_PROPS,
     ("        this->serviceDelivery(0, 0);\n", "")),
    ("live-construction", VIEW, "lazy_view_detail::ItemValue<T>(this->source_->at(window.first + i).value)",
     "LazyItem<T>(*this->source_, window.first + i)",
     "testLazyViewBuildsFromCapturedRows", "constructed[i] == 9 + i"),
    ("recursive-delivery", VIEW, "          this->delivery_ = INTERRUPTED;\n          return;",
     "          this->delivery_ = SETTLED;", NESTED, "reentrantBindings == 0"),
    ("skip-last-row-recheck", VIEW, DEBT, DEBT.replace("this->delivery_ == INTERRUPTED || ", ""),
     NESTED, "rowVisits == partial + 10"),
    ("no-stale-wake", VIEW, "          if (scene)\n            scene->requestLayoutAfterRun();\n          return;\n        }\n        if (window.count",
     "          (void)scene;\n          return;\n        }\n        if (window.count",
     "testLazyViewStaleColdCaptureWakes", "f.flex()->childrenHead() && f.r.cards[0]"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-view-catch-up-mutations", __doc__)
