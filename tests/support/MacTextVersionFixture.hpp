#ifndef LOKA_TESTS_MAC_TEXT_VERSION_FIXTURE_HPP
#define LOKA_TESTS_MAC_TEXT_VERSION_FIXTURE_HPP

#include "MacScenePlatformController.hpp"
#include "context/MacTextContext.hpp"
#include "app/nodes/Text.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "support/TestVerify.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "platform/String.hpp"
#include <AppKit/AppKit.h>

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  class VersionInvalidUtf8 : public loka::platform::String
  {
  public:
    virtual bool appendUtf8(std::string &out) const
    {
      out.append(1, static_cast<char>(0xff));
      return true;
    }
  };

  struct TextVersionNativeScope
  {
    NSAutoreleasePool *pool;
    NSView *root;
    TextVersionNativeScope()
        : pool([[NSAutoreleasePool alloc] init]),
          root([[NSView alloc] initWithFrame:NSMakeRect(0, 0, 500, 500)])
    {
      [NSApplication sharedApplication];
    }
    ~TextVersionNativeScope()
    {
      [root release];
      [pool release];
    }
  };

  class TextVersionFixture : public TextVersionNativeScope
  {
  public:
    MacScenePlatformController controller;
    TextNode node;
    LayoutState state;
    explicit TextVersionFixture(const TextProps &props, const RailMetrics &metrics = RailMetrics())
        : controller(root, metrics),
          node(props)
    {
      [NSApplication sharedApplication];
      node.setPropsTypeId(TextProps::staticTypeId());
      state.width = 100;
      NotifySubtreeNodeAttached(&node);
      LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    }
    ~TextVersionFixture()
    {
      controller.onChange(0, NODE_DIRTY_NONE, false);
      LifecycleFactTestAccess::MarkSubtreeRetired(&node);
      LifecycleFactTestAccess::DeliverFacts(&node);
      node.setContext(0);
    }
    NSTextField *label() const
    {
      return (NSTextField *)[[root subviews] objectAtIndex:0];
    }
    MacTextContext &context() const
    {
      return *static_cast<MacTextContext *>(node.getContext());
    }
    void layout()
    {
      node.layout(&controller, state);
    }
    void installRoot()
    {
      controller.onChange(&node, NODE_DIRTY_NONE, false);
      controller.relayout(120, 500);
    }

  private:
    TextVersionFixture(const TextVersionFixture &);
    TextVersionFixture &operator=(const TextVersionFixture &);
  };
} // namespace
#endif
