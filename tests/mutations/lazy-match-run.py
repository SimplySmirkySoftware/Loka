#!/usr/bin/env python3
"""Check LazyMatch selection, capture and actual-resident measurement in Release."""
from pathlib import Path

from window_mutations import main

HEADERS = Path("common/app/nodes/nestable")
MATCH = HEADERS / "LazyMatch.hpp"
LIST = HEADERS / "LazyList.hpp"
VIEW = HEADERS / "LazyView.hpp"
BOUNDARY = Path("common/app/scene/boundary/Boundary.hpp")
IDENTITY = "testLazyMatchEqualHeightIdentity"
PACKED = "testLazyMatchPackedKeyValue"
MAXIMUM = "testLazyMatchMaximumAndSeatSum"
EQUAL = "&& std::memcmp(this->ordinals_, other.ordinals_, sizeof(this->ordinals_)) == 0"
COMPARE = "saved != zeros && !(saved == zeros)"
PACK = "key.pack(j, ordinal);"
SEARCH = """if (this->previous.classify(value, ordinal))
            return true;
          if (value < this->kind)
            return false;
          if (this->kind < value)
            return false;"""


def alias_payload(name, pin, expected):
    return (
        name, MATCH, "unsigned char ordinals_[32];",
        "static unsigned char *shared() { static unsigned char bytes[32]; return bytes; }\n      unsigned char *ordinals_;",
        pin, expected,
        ("LazyMatchKey()\n          : ordinals_()", "LazyMatchKey() : ordinals_(shared())"),
        ("LazyViewKey(prefix),\n            ordinals_()", "LazyViewKey(prefix), ordinals_(shared())"),
        ("sizeof(this->ordinals_)", "32"),
        ("      }\n      void pack(", "        std::memset(ordinals_, 0, 32);\n      }\n      void pack("),
    )


MUTATIONS = [
    ("remove-ordinal-equality", MATCH, EQUAL, "", IDENTITY,
     "m.line<0>()->instance != a && m.line<0>()->local.get() == 0"),
    ("type-in-place-of-ordinal", MATCH, PACK, "key.pack(j, Arms::dispatch(ordinal, TypeOrdinal()));", IDENTITY,
     "m.line<1>(1)->instance != bot",
     ("static int compare(const NoArms &)", "static unsigned firstType(const void *) { return 8; }\n        static int compare(const NoArms &)"),
     ("Previous previous;", """static unsigned firstType(const void *id) {
          const unsigned earlier = Previous::firstType(id);
          return earlier < 8 ? earlier : (id == U::staticTypeId() ? Previous::count : 8);
        }
        Previous previous;"""),
     ("struct SourceHeight", "struct TypeOrdinal { template <class U> int run() const { return Arms::firstType(U::staticTypeId()); } };\n        struct SourceHeight")),
    ("omit-second-batch-ordinal", MATCH, PACK, "key.pack(j, j == 1 ? 0 : ordinal);",
     "testLazyMatchFinalBatchOrdinals", "m.line<0>()->instance != a"),
    alias_payload("alias-payload", PACKED, COMPARE),
    alias_payload("alias-candidate-payload", "testLazyMatchCandidateOnlyRedirect",
                  "node && node->propsTypeId() == Bubble<I>::staticTypeId()"),
    ("reverse-arm-search", MATCH, SEARCH,
     "if (value < this->kind)\n            return this->previous.classify(value, ordinal);\n"
     "          if (this->kind < value)\n            return this->previous.classify(value, ordinal);",
     "testLazyMatchMappingAndClones", "node && node->propsTypeId() == Bubble<I>::staticTypeId()"),
    ("measure-installed-via-source", LIST, "Rows::residentHeight(this->at(i), key, i, width, scene, height, reusable)",
     "Rows::sourceHeight(inputs.liveProps(), inputs.liveProps().list->at(static_cast<unsigned short>(key.window.first+i)).value, width, scene, height, reusable)",
     "testLazyMatchRefusedCandidateMeasuresA", "walk.run(*m.canvas()) == 13 && walk.count == 0",
     ("const Key &key, scene::Scene *scene", "const Key &key, const Inputs &inputs, scene::Scene *scene"),
     ("this->root_->stateOwner_.scene(),", "*this->root_->props.inputs, this->root_->stateOwner_.scene(),")),
    ("drop-M-release-check", MATCH, "maximum >= 1 && maximum <= 64", "maximum >= 1", MAXIMUM,
     "!bad.props.recipe.admitted()"),
    ("omit-owner-state-guard", VIEW, "if (!this->hasWindowStates())\n            return;", "",
     "testLazyWindowOwnerStateRefusals", "classifications == 0 && measurements == 0"),
    ("omit-recipe-admission", MATCH, "!p.recipe.admitted() || ", "", MAXIMUM,
     "Rows::selection(bad.props, prefix, false, prior) == empty && classifications == 0"),
    ("clamp-W-to-M", MATCH, "return Key(prefix);",
     "{ Key clamped(prefix); clamped.window.count = p.recipe.maximum(); return clamped; }", MAXIMUM,
     "key.window.count == 65 && key.structure == 9 && classifications == 0"),
    ("reversed-nibbles", MATCH, "ordinal << (4 * (local % 2))", "ordinal << (4 * (1 - local % 2))",
     PACKED, "Bytes::byte(small, 0) == 0x71 && Bytes::byte(small, 1) == 0x03",
     (">> (4 * (local % 2))", ">> (4 * (1 - local % 2))")),
    ("partial-tail-clearing", MATCH, "Key key(prefix);",
     "Key key(prefix);\n          if (prefix.window.count < prior.getRef().window.count) key.ordinals_[31] = prior.getRef().ordinals_[31];",
     PACKED, "Bytes::byte(small, j) == 0"),
    ("prefix-only-equality", MATCH, EQUAL, "", PACKED, COMPARE),
    ("alias-byte-31", MATCH, "this->ordinals_[local / 2] |=", "this->ordinals_[(local / 2) % 31] |=",
     PACKED, "saved.ordinal(63) == 7 && zeros.ordinal(63) == 0"),
    ("failed-stamp-as-completed", Path("common/app/layout/LazySpans.hpp"),
     "return status() == READY ? &this->completed_ : 0;",
     "return status() == READY ? &this->completed_ : this->failedStamp();",
     "testLazyMatchAllocThenInvalid", "lokaAllocMatchingAttempts() == 2 && classifications == 4 && conversions == 3"),
    ("hoist-walk-match", VIEW, "while (this->hasDebt() && this->matches(list))",
     "while (this->hasDebt())", "testLazyMatchFullWalkBudget", "CountedKey::matches == 67"),
    ("omit-warm-guard", BOUNDARY, " && !candidate->matchesCurrentKey()", " && false",
     "testLazyMatchCandidateOnlyRedirect", "node && node->propsTypeId() == Bubble<I>::staticTypeId()"),
    ("consume-cancelled-debt", VIEW,
     "if (wasPending || delivery == DELIVER_WINDOW)\n            this->serviceDelivery(0, this->props.list->size(), changes);",
     "if (wasPending || delivery == DELIVER_WINDOW)\n            this->serviceDelivery(0, wasPending ? 0 : this->props.list->size(), changes);",
     "testLazyMatchInstalledOnlyReturn", "m.line<0>()->instance == original && m.line<0>()->local.get() == 42 && m.line<0>()->props.text == 77"),
]

if __name__ == "__main__":
    main(MUTATIONS, "lazy-match-mutations", __doc__, preset="testing-release")
