#ifndef LOKA_SITE_TOUR_HPP
#define LOKA_SITE_TOUR_HPP

#include "Links.hpp"
#include "Shared.hpp"
#include "app/doc/Heading.hpp"
#include "app/doc/Inline.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Paragraph.hpp"
#include "app/doc/Rule.hpp"
#include "app/nodes/boundary/StdComposition.hpp"

namespace loka_site
{
  class Tour : public loka::app::scene::BoundaryNodeFor<Tour>
  {
  public:
    /** Cost: the renderer initializes one boundary per mounted deck. */
    explicit Tour(const loka::app::scene::BoundaryPropsFor<Tour> &props)
        : loka::app::scene::BoundaryNodeFor<Tour>(props)
    {
    }

    /** Cost: the renderer declares the five slides and their contents once per mount. */
    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using namespace loka::app::scene;
      c.declare(
          Column()
          << doc::Heading(1, "Loka") << doc::Paragraph("A declarative UI framework written in C++98.")
          << doc::Paragraph("The core is usable, and the framework is still at the proof-of-concept stage.")
          << doc::Rule()

          << doc::Heading(2, "One model, each native toolkit")
          << (doc::List() << doc::Item("One declarative model is shared across platforms.")
                          << doc::Item("Application logic stays in portable C++98 code.")
                          << doc::Item(
                                 "Each native UI target maps that structure onto native windowing and drawing APIs."))
          << doc::Rule()

          << doc::Heading(2, "A small cast of concepts")
          << doc::Paragraph("Node, Boundary, State, Props and Flow are reused for UI, events and asynchronous work. "
                            "Ownership and cleanup stay visible in the code.")
          << bmiSample() << doc::Rule()

          << doc::Heading(2, "Selected target environments") << targetEnvironments() << doc::Rule()

          << doc::Heading(2, "This deck is a Loka page")
          << doc::Paragraph("These slides are written in C++ with Loka's document vocabulary.")
          << (doc::List() << doc::Item(doc::Link("Get started", "start.html"))
                          << doc::Item(doc::Link("Home", "index.html"))
                          << doc::Item(doc::Link("Source on GitHub", LOKA_SITE_REPOSITORY))));
    }
  };
} // namespace loka_site
#endif
