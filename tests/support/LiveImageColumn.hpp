#ifndef LOKA_TESTS_SUPPORT_LIVE_IMAGE_COLUMN_HPP
#define LOKA_TESTS_SUPPORT_LIVE_IMAGE_COLUMN_HPP

#include "support/PropsReconciliation.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "core/util/StateTrackerGuard.hpp"

namespace loka
{
  namespace testing
  {
    /** Both native rails observe the same three settled frames, with only the image written. */
    template <class Controller>
    void verifyLiveImageColumn(Controller &controller,
                               const core::resource::Image &wide,
                               const core::resource::Image &square,
                               void (*checkFrames)(Controller &, int))
    {
      using namespace app;
      using namespace app::scene;
      using namespace PropsReconciliationSupport;
      typedef dsl::testing::SceneTestAccess Access;
      LOKA_VERIFY(wide.isValid() && square.isValid());
      core::MutableState<core::resource::Image> image(wide);
      core::PushStateTracker tracker;
      tracker.addState(&image);
      Column column;
      column.naturalHeight().gap(4) << ImageView().size(80, 0).image(&image) << Text("Following");
      Scene scene((Boundary<Tree<Column> >(Props<Column>(&column))));
      LOKA_VERIFY(scene.mount(&controller));
      Access::updateAttached(scene, true);
      for (int step = 0; step < 3; ++step)
      {
        if (step)
        {
          core::StateTrackerGuard transaction(&tracker);
          image.set(step == 1 ? square : wide);
        }
        settle(scene);
        LOKA_VERIFY(!scene.hasPendingInvalidation());
        checkFrames(controller, step == 1 ? 80 : 40);
      }
      Access::unmount(scene);
      controller.drainNativeRetirements();
    }
  } // namespace testing
} // namespace loka

#endif
