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

namespace fieldguide
{
  using namespace loka::app;
  using namespace loka::app::scene;

  class FieldGuide : public BoundaryNodeFor<FieldGuide>
  {
    NodeState<bool> showNotes_;

  public:
    /** Cost: one notes setting per mounted guide. */
    explicit FieldGuide(const BoundaryPropsFor<FieldGuide> &props)
        : loka::app::scene::BoundaryNodeFor<FieldGuide>(props)
    {
      this->state(this->showNotes_, true);
    }

    /** Cost: once per mount, declares the guide and both checklist rows. */
    virtual void composeNode(NodeComposition &c)
    {
      if (!this->showNotes_.isValid())
        return; // state storage refused; the render reports the recorded refusal
      const doc::ItemProps checklist[] = {doc::ItemProps("Pack a notebook."), doc::ItemProps("Bring water.")};
      c.declare(Column() << doc::Heading(1, "Field guide")
                         << doc::Paragraph(Styled("Download the ", loka::app::TextStyle())
                                           + doc::Link("map", "https://example.org/map"))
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
