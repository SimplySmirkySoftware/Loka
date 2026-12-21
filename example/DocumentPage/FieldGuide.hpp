#ifndef DOCUMENTPAGE_FIELDGUIDE_HPP
#define DOCUMENTPAGE_FIELDGUIDE_HPP

#include "app/doc/List.hpp"
#include "app/doc/Table.hpp"
#include "app/doc/Image.hpp"
#include "app/doc/Quote.hpp"
#include "app/doc/CodeBlock.hpp"
#include "app/doc/Heading.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Rule.hpp"
#include "app/doc/Inline.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/For.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "app/scene/state/FlowSlot.hpp"
#include "app/url/OpenWebLink.hpp"
#include "app/url/URLOpener.hpp"
#include <functional>

namespace fieldguide
{
  using namespace loka::app;
  using namespace loka::app::scene;

  /** Both guide boundaries borrow the opener from the application config. */
  template <class NodeT> struct GuideProps : NodePropsBase<GuideProps<NodeT> >
  {
    typedef NodeT NodeType;
    typedef NodeT TypeTag;
    URLOpenerBase *opener;

    explicit GuideProps(URLOpenerBase *value = 0)
        : opener(value)
    {
    }
    bool operator<(const PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      return std::less<URLOpenerBase *>()(this->opener, static_cast<const GuideProps &>(rhs).opener);
    }
  };

  class FieldGuide : public StdCompositionBoundaryNodeBase<GuideProps<FieldGuide> >
  {
    NodeState<bool> showNotes_;
    NodeState<LinkTarget> activated_;
    FlowSlot<loka::dsl::FlowChain<LinkTarget, bool> > open_;

  public:
    /** Cost: notes and link state per mounted guide. */
    explicit FieldGuide(const GuideProps<FieldGuide> &props)
        : StdCompositionBoundaryNodeBase<GuideProps<FieldGuide> >(props),
          open_(*this)
    {
      this->state(this->showNotes_, true);
      this->state(this->activated_, LinkTarget());
    }

    /** Cost: once per mount, declares the guide and both checklist rows. */
    virtual void composeNode(NodeComposition &c)
    {
      if (!this->showNotes_.isValid() || !this->activated_.isValid())
        return; // state storage refused; the render reports the recorded refusal
      this->open_
          .set(loka::dsl::Flow() | loka::dsl::Match<LinkTarget, bool>(0).otherwise(&OpenWebLink, this->props.opener))
          .bindTrigger(this->activated_.state())
          .withTracker(this->tracker());
      const doc::ItemProps checklist[] = {doc::ItemProps("Pack a notebook."), doc::ItemProps("Bring water.")};
      c.declare(Column() << doc::Heading(1, "Field guide")
                         << doc::Paragraph(Styled("Download the ", loka::app::TextStyle())
                                           + doc::Link("map", "https://example.org/map"))
                                .activatedLink(this->activated_)
                         << (doc::List() << (Column() << For(32, checklist, ComponentItemFactory<doc::ItemProps>())))
                         << (doc::NumberedList()
                             << (doc::Item("Find the trail.") << doc::CodeBlock("survey --offline"))
                             << (doc::Item("Follow the signs.") << (doc::List() << doc::Item("Look for blue posts."))))
                         << (doc::Table() | doc::Row | "Trail" | "Distance" | doc::Row | "Ridge" | "3 km")
                         << doc::Rule()
                         << (Show(*this->showNotes_.state())
                             << (doc::Quote() << doc::Image("map.png", "Trail & ridge", doc::ImageSize(480, 320))
                                              << doc::Paragraph("Record the trail conditions."))));
    }
  };
} // namespace fieldguide

#endif
