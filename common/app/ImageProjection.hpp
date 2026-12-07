#ifndef LOKA_APP_IMAGE_PROJECTION_HPP
#define LOKA_APP_IMAGE_PROJECTION_HPP

#include "app/core/Window.hpp"
#include "app/scene/node/ComponentNode.hpp"
#include "core/resource/Image.hpp"

namespace loka
{
  namespace app
  {
    namespace detail
    {
      /** Synchronous image projection. The node owns the state and supplies
          readImage and leaf; the window and decoded candidate are call-local. */
      template <class Node> struct ImageProjection
      {
        static void load(Node &node)
        {
          if (!node.image_.isValid() || node.lifecycleFact() != scene::NODE_FACT_ATTACHED || !node.attachedContext())
            return;
          Window *window = node.attachedContext()->window();
          PlatformContext *context = window->context();
          core::resource::Image next;
          if (context && node.readImage(context, *window, next))
            node.image_.set(next);
        }

        static void project(Node &node)
        {
          if (scene::Node *child = node.childrenHead())
            node.leaf().applyPropsToNode(child);
        }

        static void attach(Node &node)
        {
          if (node.image_.isValid() && !node.image_.get().isValid())
            load(node);
          project(node);
        }

        static void apply(Node &node, bool sourceChanged)
        {
          if (sourceChanged)
            load(node);
          if (node.lifecycleFact() == scene::NODE_FACT_ATTACHED)
            project(node);
        }

        static void drop(Node &node)
        {
          if (node.image_.isValid() && node.image_.get().isValid())
            node.image_.set(core::resource::Image::Empty());
        }

        static void lifecycleChanged(Node &node, scene::NodeLifecycleFact next)
        {
          if (next != scene::NODE_FACT_ATTACHED)
            drop(node);
        }
      };
    } // namespace detail
  } // namespace app
} // namespace loka
#endif
