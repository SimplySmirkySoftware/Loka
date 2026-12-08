#ifndef LOKA_WIN32_PLATFORM_LAYOUT_TRAVERSAL_HPP
#define LOKA_WIN32_PLATFORM_LAYOUT_TRAVERSAL_HPP

#include "Win32ScenePlatformController.hpp"

namespace loka
{
  namespace app
  {
    namespace scene
    {
      class Win32PlatformLayoutTraversal : public IPlatformLayoutTraversal
      {
      public:
        explicit Win32PlatformLayoutTraversal(Win32ScenePlatformController *controller)
            : controller_(controller),
              layoutResultY_(0)
        {
        }

        virtual bool queryNaturalWidth(Node *child, short &width) const
        {
          return this->controller_
                 && this->controller_->answerLayoutNatural(this->controller_->measureNaturalWidth(child, width));
        }

        virtual bool queryNaturalHeight(Node *child, short &height) const
        {
          return this->controller_
                 && this->controller_->answerLayoutNatural(this->controller_->measureNaturalHeight(child, height));
        }

        virtual int layoutChild(Node *child, const LayoutState &state)
        {
          if (!this->controller_)
          {
            return state.y;
          }
          const int result = this->controller_->layoutNodeFromSceneState(child, state);
          if (this->controller_->refuseNarrowingInScrollScope(result))
          {
            return state.y;
          }
          this->layoutResultY_ = static_cast<short>(result);
          return result;
        }

        // Deliberate twin of MacPlatformLayoutTraversal::refuseLayoutResultY
        // in apple/macos/src/MacScenePlatformController.mm. Like Null, refusal must reach
        // the viewport channel even when no projected child is dispatched.
        // Constant work per handler admission; no rows are walked here.
        virtual bool refuseLayoutResultY(int y)
        {
          if (this->controller_ && this->controller_->refuseNarrowingInScrollScope(y))
            return true;
          return IPlatformLayoutTraversal::refuseLayoutResultY(y);
        }

        virtual void setLayoutResultY(short y)
        {
          this->layoutResultY_ = y;
        }

        virtual short layoutResultY() const
        {
          return this->layoutResultY_;
        }

      private:
        Win32ScenePlatformController *controller_;
        short layoutResultY_;
      };
    } // namespace scene
  } // namespace app
} // namespace loka

#endif
