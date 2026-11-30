#include "../../tools/site/SiteWriter.hpp"
#include "app/doc/Image.hpp"
#include "app/doc/Inline.hpp"
#include "app/doc/List.hpp"
#include "app/doc/Quote.hpp"
#include "app/doc/Rule.hpp"
#include "app/doc/Table.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include <csignal>

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;

  const char MapRoomTitle[] = "The map room";
  const char TrailTitle[] = "Above the tide line";

  const char DeckTitle[] = "Reading the ridge";

  /** The first leaf of a pocket guide to a tidal path. */
  class MapRoom : public BoundaryNodeFor<MapRoom>
  {
  public:
    /** Cost: one boundary initialization per mounted guide. */
    explicit MapRoom(const BoundaryPropsFor<MapRoom> &props)
        : loka::app::scene::BoundaryNodeFor<MapRoom>(props)
    {
    }
    /** Cost: one declaration of this page's four blocks and two checklist items per mount. */
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Column() << doc::Heading(1, MapRoomTitle)
                         << doc::Paragraph("On the map room wall, blue pencil marks the reach of the spring tide.")
                         << (doc::List() << doc::Item("Trace the ridge from the old kiln.")
                                         << doc::Item("Mark the steps where the path turns inland."))
                         << doc::Paragraph(doc::Link("Walk the ridge", "trail.html")));
    }
  };

  /** The return leaf records a landmark visible from the ridge. */
  class Trail : public BoundaryNodeFor<Trail>
  {
  public:
    /** Cost: one boundary initialization per mounted trail. */
    explicit Trail(const BoundaryPropsFor<Trail> &props)
        : loka::app::scene::BoundaryNodeFor<Trail>(props)
    {
    }
    /** Cost: one declaration of this page's five blocks and one quoted paragraph per mount. */
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Column() << doc::Heading(1, TrailTitle)
                         << doc::Paragraph("At the top step, look back. The kiln chimney lines up with the bell buoy.")
                         << doc::Image("map.png", "The ridge path above the tidal flats")
                         << (doc::Quote() << doc::Paragraph("From here the blue pencil line looks almost straight."))
                         << doc::Paragraph(doc::Link("Return to the map room", "index.html")));
    }
  };

  /** A field briefing in three slides. */
  class RidgeDeck : public BoundaryNodeFor<RidgeDeck>
  {
  public:
    /** Cost: one boundary initialization per mounted deck. */
    explicit RidgeDeck(const BoundaryPropsFor<RidgeDeck> &props)
        : BoundaryNodeFor<RidgeDeck>(props)
    {
    }

    /** Cost: one declaration per mount of the introduction, checklist and landmark table. */
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Column() << doc::Heading(1, DeckTitle)
                         << doc::Paragraph("From the old kiln, follow the ridge above the flats.") << doc::Rule()
                         << (doc::List() << doc::Item("Find the kiln chimney.") << doc::Item("Look for the bell buoy."))
                         << doc::Rule()
                         << (doc::Table() | doc::Row | "Landmark" | "Location" | doc::Row | "Kiln" | "Ridge" | doc::Row
                             | "Buoy" | "Channel"));
    }
  };
} // namespace

/** Cost: one site of three authored boundaries per invocation. */
int main(int argc, char **argv)
{
  // A file-size limit then fails the write, so the temporaries are removed on return.
  std::signal(SIGXFSZ, SIG_IGN);
  if (argc != 4)
  {
    std::fputs("Usage: DocumentSite <out-dir> <stylesheet-file> <map-image-file>\n", stderr);
    return 2;
  }
  document_site::SiteOutputs outputs;
  return document_site::addPage(outputs, "index.html", MapRoomTitle, Boundary<MapRoom>())
                 && document_site::addPage(outputs, "trail.html", TrailTitle, Boundary<Trail>())
                 && document_site::addDeck(outputs, "deck.html", DeckTitle, Boundary<RidgeDeck>())
                 && outputs.addImage("map.png", argv[3]) && document_site::writeSite(argv[1], argv[2], outputs)
             ? 0
             : 1;
}
