#!/usr/bin/env python3
"""Discriminate the row loan and the two independent refusal paths in Release."""
from pathlib import Path

from window_mutations import main

LIST = Path("common/app/nodes/nestable/LazyList.hpp")
VIEW = Path("common/app/nodes/nestable/LazyView.hpp")
SCENE = Path("common/app/scene/Scene.hpp")
APP = Path("common/app/core/App.cpp")
WINDOW = Path("common/app/core/Window.cpp")
SPANS = Path("common/app/layout/LazySpans.hpp")
OWNER = "testLazyTextOwnerRefusal"
REFUSAL = "calls == 3 && f.canvas()->placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT"
SAMPLE = """if (!this->height(sampled, next.width, scene, sampledHeight))
                result = this->spans_.measurementRefused(next, this->serial_);
              else if"""
UPDATE = "result = this->spans_.update(previous, next, sampled, sampledHeight, this->serial_);"

MUTATIONS = [
    ("skip-environment-comparison", WINDOW, "if (!(effective == this->window_->publishedTextEnvironment_))\n      return false;",
     "", "testLazyTextEnvironmentRoundTrip", "canvas.placement().extent.status == layout::LAZY_EXTENT_INVALID_INPUT"),
    ("drop-generation-seed-scene", VIEW, "this->content_, this->componentContext()->scene())", "this->content_, 0)",
     "testLazyTextEnvironmentGenerationSeed", "canvas.placement().firstIndex == 1 && canvas.childrenCount() == 1"),
    ("drop-owner-environment", LIST, "p.list->size(), environment(scene)", "p.list->size(), (void(scene), 0UL)",
     "testLazyTextEnvironmentLayout", "calls == 4 && canvas.placement().extent.frame.height == 12"),
    ("drop-resident-environment", LIST, " && this->revision_ == other.revision_", "",
     "testLazyTextEnvironmentLayout", "visits.run(canvas) == 12 && residentCalls == 2"),
    ("publish-equal-environment", WINDOW, "|| effective == this->publishedTextEnvironment_", "",
     "testWindowTextEnvironmentCompletion", "first.reads == 3 && second.reads == 4 && observer.writes == 1"),
    ("skip-environment-layout", LIST, "!this->last_.measurement.sameConstraints(sample.measurement)",
     "this->last_.measurement.width != view.width", "testLazyTextEnvironmentLayout",
     "owner.layoutOnlyRequests == wake + 1 && owner.childrenHead() == generation"),
    ("read-environment-in-layout", APP,
     "  if (!this->isWindowClosePending(&window))\n    window.reconcileTextEnvironment();", "",
     "testLazyTextEnvironmentLayout", "rail.reads == 0",
     (LIST, "const Preparation offered(width, Inputs::environment(scene));",
      "if (scene) scene->sampleEnvironmentInLayout();\n            const Preparation offered(width, Inputs::environment(scene));"),
     (SCENE, "core::State<unsigned long> *textEnvironmentRevision() const;",
      "core::State<unsigned long> *textEnvironmentRevision() const;\n"
      "        void sampleEnvironmentInLayout() const { TextEnvironmentStamp stamp; "
      "if (this->platformController_) this->platformController_->readTextEnvironment(stamp); }")),
    ("skip-environment-watch", VIEW, "if (revision)\n            token.watch(*revision,",
     "if (revision && false)\n            token.watch(*revision,",
     "testLazyTextEnvironmentBindingLifetime", "rows.viewport.reads == 1"),
    ("drop-latch", LIST, "this->outcome_ = REFUSED;", "this->outcome_ = AVAILABLE;", OWNER, REFUSAL),
    ("use-fallback", LIST, "if (this->outcome_ == REFUSED)", "if (false)", OWNER, REFUSAL),
    ("keep-damaged-baseline", SPANS,
     "this->completed_ = Stamp();\n          return this->publishFailure(INVALID",
     "return this->publishFailure(INVALID",
     "testLazyTextDamagedBaseline", "table.begin(before, 3, 9).action == LazySpans::BUILDING"),
    ("permanent-refusal", SPANS, "this->publishFailure(INVALID, TRANSIENT_FAILURE)",
     "this->publishFailure(INVALID, FAILED)", OWNER, "calls == 8 && f.canvas()->placement().extent.frame.height == 120"),
    ("cache-refused-slice", LIST, "reusable = false;\n                  break;", "break;", "testLazyTextResidentRefusal",
     "visits.run(*f.canvas()) == 120 && visits.visited == 1"),
    ("late-delta-check", LIST, SAMPLE,
     "const bool measured = this->height(sampled, next.width, scene, sampledHeight);\n              if",
     "testLazyTextDeltaRefusal", "owner.layoutOnlyRequests == wake + 1",
     (UPDATE, UPDATE + "\n              if (!measured) result = this->spans_.measurementRefused(next, this->serial_);")),
    ("drop-scene-loan", LIST, "offer(width, scene);", "offer(width, 0); (void)scene;", OWNER,
     "f.canvas()->placement().extent.frame.height == 120"),
    ("invalid-overrides-refusal", LIST, "if (this->outcome_ == AVAILABLE)", "",
     "testLazyTextMixedOutcomes", "calls == before + 1 && f.canvas()->placement().extent.frame.height == 24"),
    ("non-const-source-binding", Path("common/app/nodes/nestable/LazyMatch.hpp"),
     "const U projected(this->row);", "U projected(this->row);", "testLazyMatchEqualHeightIdentity",
     "extent == 3 && walk.run(*m.canvas()) == extent && walk.count == 1 && walk.frames[0].height == extent"),
    ("scene-ignores-unmount", WINDOW,
     "this->mountPhase_ == PROJECTION_AVAILABLE && this->platformController_",
     "(this->mountPhase_ == PROJECTION_AVAILABLE || this->attached_.get()) && this->platformController_",
     "testLazyTextSceneLifetime", "!answered && out == -77"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-text-measure-mutations", __doc__, preset="testing-release")
