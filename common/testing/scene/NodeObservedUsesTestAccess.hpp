#ifndef LOKA_TESTING_SCENE_NODE_OBSERVED_USES_TEST_ACCESS_HPP
#define LOKA_TESTING_SCENE_NODE_OBSERVED_USES_TEST_ACCESS_HPP

#include "app/scene/boundary/detail/BoundaryObservedState.hpp"

namespace loka { namespace app { namespace testing {
/** Read-only observation facts for contract pins and snapshots. */
class NodeObservedUsesTestAccess
{
public:
  /** An exact, bounded walk also rejects cycles and extra reachable rows. */
  static bool
  matchesChain(const scene::ObservedUseChain &chain, const scene::ObservedUse *const *expected, unsigned count)
  {
    scene::ObservedUse *const *slot = &chain.uses;
    for (unsigned i = 0; i < count; ++i)
    {
      const scene::ObservedUse *row = expected[i];
      if (*slot != row || row->prevLink != slot || row->subscription != &chain)
        return false;
      slot = &row->nextSubscription;
    }
    return *slot == 0;
  }
  static bool unlinked(const scene::ObservedUse &row, scene::DirtySourceKey source = scene::DirtySourceKey::none())
  {
    return row.source == source && row.flags == scene::NODE_DIRTY_NONE && row.generation == 0 && !row.subscription
           && !row.nextSubscription && !row.prevLink;
  }
  static scene::NodeDirtyFlags mark(const scene::Node &node)
  { return node.uses_.mark; }
  static scene::NodeDirtyFlags flagsFor(const scene::Node &node, core::StateBase *state)
  {
    for (const scene::ObservedUse *row = node.uses_.head; row; row = row->next)
      if (row->subscription && row->source == scene::DirtySourceKey::ofState(state))
        return row->flags;
    return scene::NODE_DIRTY_NONE;
  }
  static unsigned useCount(const scene::Node &node)
  {
    unsigned count = 0;
    for (const scene::ObservedUse *row = node.uses_.head; row; row = row->next)
      if (row->subscription) ++count;
    return count;
  }
  static unsigned reservedCount(const scene::Node &node)
  {
    unsigned count = 0;
    for (const scene::ObservedUse *row = node.uses_.head; row; row = row->next)
      if (!row->source.isFree())
        ++count;
    return count;
  }
  static unsigned storageCount(const scene::Node &node)
  {
    unsigned count = 0;
    for (const scene::ObservedUse *row = node.uses_.head; row; row = row->next) ++count;
    return count;
  }
};
} } }
#endif
