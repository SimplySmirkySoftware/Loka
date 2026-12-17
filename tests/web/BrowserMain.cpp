#include "WebAppEntry.hpp"
#include "WebSession.hpp"
#include "WebFixture.hpp"
#include "ScrollFixture.hpp"
#include "LayoutFixture.hpp"
#include "GridFixture.hpp"
#include "CellFixture.hpp"
#include "PopupFixture.hpp"
#include "RectSurfaceFixture.hpp"
#include "AttributedFixture.hpp"
#include "DocumentFixture.hpp"
#include "CardFixture.hpp"
#include "ImageFixture.hpp"
#include "WebTestHooks.hpp"
#include "WebTestAccess.hpp"
#include "WebWindow.hpp"
#include "WebScrollContext.hpp"
#include "WebTextLayout.hpp"
#include <emscripten.h>
namespace webtest
{
  Fixture *fixture = 0;
  struct Staged
  {
    int roots;
    bool destroy;
    Staged()
        : roots(1),
          destroy(false)
    {
    }
  };
  Staged staged;
} // namespace webtest
namespace
{
  webtest::Fixture vehicle;
  WebSession *session = 0;
} // namespace
namespace loka
{
  namespace web
  {
    AppConfigurable *CreateAppConfig(PlatformContext *platform)
    {
      webtest::fixture = &vehicle;
      vehicle.roots = webtest::staged.roots;
      vehicle.destroy = webtest::staged.destroy;
      session = &testing::Access::session(static_cast<WebPlatformContext &>(*platform));
      if (webtest::staged.roots == -900)
        return new webtest::PictureConfig(platform);
      // Cost: once per Card fixture bootstrap; allocates one config, no row walk.
      if (webtest::staged.roots == -800)
        return new webtest::CardConfig<app::CARD_SHADOW_DROP, true>(platform);
      if (webtest::staged.roots == -801)
        return new webtest::CardConfig<app::CARD_SHADOW_DROP, false>(platform);
      if (webtest::staged.roots == -802)
        return new webtest::CardConfig<app::CARD_SHADOW_WIDE, true>(platform);
      if (webtest::staged.roots == -803)
        return new webtest::CardConfig<app::CARD_SHADOW_WIDE, false>(platform);
      if (webtest::staged.roots == -804)
        return new webtest::CardConfig<app::CARD_SHADOW_NONE, false>(platform);
      if (webtest::staged.roots == -700)
        return webtest::CreateDocument(platform);
      if (webtest::staged.roots == -600)
        return webtest::CreateAttributed(platform);
      if (webtest::staged.roots == -500)
      {
        webtest::surfaceSetup().parent = webtest::SURFACE_DIRECT;
        webtest::surfaceSetup().width = 1;
        webtest::surfaceSetup().height = 1;
        return webtest::CreateSurfaces(platform);
      }
      if (webtest::staged.roots == -400)
        return webtest::CreatePopups(platform);
      if (webtest::staged.roots == -301)
        return webtest::CreateSeededMine(platform);
      if (webtest::staged.roots <= -200)
      {
        webtest::cellMode() = -200 - webtest::staged.roots;
        return webtest::CreateCells(platform);
      }
      if (webtest::staged.roots <= -100)
      {
        webtest::gridCell() = static_cast<webtest::GridCell>(-100 - webtest::staged.roots);
        return webtest::CreateGrid(platform);
      }
      if (webtest::staged.roots <= -10)
      {
        webtest::layoutCell() = static_cast<webtest::LayoutCell>(-10 - webtest::staged.roots);
        webtest::layoutVariant() = 0;
        return webtest::CreateLayout(platform);
      }
      if (webtest::staged.roots < 0)
        vehicle.roots = -webtest::staged.roots;
      return webtest::staged.roots < 0 ? webtest::CreateScroll(platform) : webtest::CreateCounter(platform);
    }
    namespace testing
    {
      void beforeClick(WebElementContext &) {}
      void routeProbe() {}
      bool refuseCommit()
      {
        return false;
      }
      bool refuseInstallation()
      {
        return false;
      }
      void tailCompleted(bool) {}
    } // namespace testing
  } // namespace web
} // namespace loka
extern "C" int web_wake(int kind, double now);
extern "C"
{
  /** Cost: driver command once; writes only the fixture's content, then one completion. */
  EMSCRIPTEN_KEEPALIVE void fixture_attributed_value(int kind)
  {
    using namespace loka::app;
    {
      loka::core::Operation turn;
      AttributedString value;
      if (kind == 0)
        value = Styled("red", Red) + Styled("blue", Blue + Underline);
      else if (kind == 1)
        value = Styled("large", FontSize<24>() + Red) + Styled(" small\nnext", FontSize<9>() + Blue + Underline);
      else if (kind == 2)
        value = Styled("\n", Bold);
      webtest::attributedFixture()->content.set(value);
    }
    session->wake(loka::web::IMMEDIATE, 0);
  }
  /** Cost: driver observation once; fixture walks its own composition, reads one context token. */
  EMSCRIPTEN_KEEPALIVE uint32_t fixture_surface_token()
  {
    loka::app::scene::Node *node = webtest::FindSurfaceNode(webtest::surfaceFixture());
    return node && node->getContext() ? static_cast<WebResourceContext *>(node->getContext())->token() : 0;
  }
  /** Cost: driver command once; own fixture tree and props, one layout request. */
  EMSCRIPTEN_KEEPALIVE void fixture_surface_size(int width, int height)
  {
    {
      loka::core::Operation turn;
      webtest::SurfaceFixture &f = *webtest::surfaceFixture();
      loka::app::RectSurface()
          .size(static_cast<short>(width), static_cast<short>(height))
          .model(f.model.state())
          .laidOutExtent(f.extent)
          .applyPropsToNode(webtest::FindSurfaceNode(&f));
      f.scene()->requestLayoutAfterRun();
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver command once; one fixture state or its Scene layout request, no rows. */
  EMSCRIPTEN_KEEPALIVE int fixture_image_command(int action)
  {
    loka::core::Operation turn;
    return webtest::pictureFixture()->command(action);
  }
  /** Cost: driver once per image transition; advances one ordinary outer completion. */
  EMSCRIPTEN_KEEPALIVE void fixture_image_flush()
  {
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver command once; one fixture state or its Scene layout request, no rows. */
  EMSCRIPTEN_KEEPALIVE void fixture_popup_command(int command)
  {
    {
      loka::core::Operation turn;
      if (command == 0)
        webtest::popupFixture()->scene()->requestLayoutAfterRun();
      else
        webtest::popupFixture()->enabled.set(command != 1);
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver observation once; reads only the fixture's selected state. */
  EMSCRIPTEN_KEEPALIVE int fixture_popup_selected()
  {
    return webtest::popupFixture()->selected.get();
  }
  /** Cost: driver observation once; one fixture-owned identity counter. */
  EMSCRIPTEN_KEEPALIVE int fixture_cell_hits(int index)
  {
    if (index == -1)
      return webtest::cellFixture()->buttonHits;
    return index >= 0 && index < 64 ? webtest::cellFixture()->hits[index].count : -1;
  }
  /** Cost: driver focus observation; one owned route lookup and its controller native-focus query. */
  EMSCRIPTEN_KEEPALIVE int fixture_leaf_focused(uint32_t token)
  {
    WebResource *row = session ? session->routes().find(token) : 0;
    if (!row || !row->leaf())
      return 0;
    loka::app::scene::NodeContext *focused = 0;
    return row->leaf()->controller().readNativeFocus(focused) && focused == row->leaf();
  }
  /** Cost: driver command once; updates one fixture state or requests its Scene layout. */
  EMSCRIPTEN_KEEPALIVE void fixture_cell_command(int command)
  {
    {
      loka::core::Operation turn;
      if (command == 0)
        webtest::cellFixture()->reset();
      if (command == 1)
        webtest::cellFixture()->scene()->requestLayoutAfterRun();
      if (command == 3 || command == 4)
        webtest::cellFixture()->enabled.set(command == 4);
      if (command == 5 || command == 6)
        webtest::cellFixture()->shown.set(command == 6);
      if (command == 2)
        webtest::cellFixture()->text.set(loka::core::String::Literal("changed"));
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver once per capacity transition; fixture walks its own tree once. */
  EMSCRIPTEN_KEEPALIVE void fixture_grid_capacity(int rows, int cols)
  {
    if (!session || !webtest::gridFixture())
      return;
    {
      loka::core::Operation turn;
      loka::app::GridNode *grid = webtest::FindGrid(webtest::gridFixture());
      if (grid)
        loka::app::Grid().rows(static_cast<short>(rows)).cols(static_cast<short>(cols)).applyPropsToNode(grid);
      webtest::gridFixture()->scene()->requestLayoutAfterRun();
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver observation once; reads one fixture counter, no rows. */
  EMSCRIPTEN_KEEPALIVE int fixture_grid_clicks()
  {
    return webtest::gridFixture() ? static_cast<int>(webtest::gridFixture()->clicks) : -1;
  }

  /** Cost: driver once per transition; one fixture state or its existing Scene request. */
  EMSCRIPTEN_KEEPALIVE void fixture_layout_command(int command, int value)
  {
    if (!session || !webtest::layoutFixture())
      return;
    {
      loka::core::Operation turn;
      webtest::LayoutFixture &body = *webtest::layoutFixture();
      if (command == 0)
        body.axis.set(value ? loka::app::STACK_AXIS_COLUMN : loka::app::STACK_AXIS_ROW);
      if (command == 1)
        body.shown.set(value != 0);
      if (command == 2)
        body.request.set(loka::app::ScrollTarget::Origin(value, 0));
      if (command == 4)
        body.request.set(loka::app::ScrollTarget::Origin(0, value));
      if (command == 3)
        body.scene()->requestLayoutAfterRun();
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Cost: driver observation once; copies one fixture fact, no tree walk. */
  EMSCRIPTEN_KEEPALIVE int fixture_layout_fact(int field)
  {
    if (!webtest::layoutFixture())
      return -999;
    const loka::core::Frame value = webtest::layoutFixture()->viewport.get();
    return field == 0 ? value.x : field == 1 ? value.y : field == 2 ? value.width : value.height;
  }
  EMSCRIPTEN_KEEPALIVE int fixture_scroll_close(uint32_t root, uint32_t token)
  {
    loka::core::Operation turn;
    WebResource *row = session->routes().find(root);
    if (!row || !row->root)
      return -1;
    loka::web::testing::Access::close(*session, row->root);
    return session->scroll(token, 0, 0, emscripten_get_now());
  }
  EMSCRIPTEN_KEEPALIVE int fixture_scroll_fact(int field)
  {
    if (!webtest::scrollFixture())
      return -999;
    const loka::core::Frame value = webtest::scrollFixture()->viewport.get();
    return field == 0 ? value.x : field == 1 ? value.y : field == 2 ? value.width : value.height;
  }
  EMSCRIPTEN_KEEPALIVE void fixture_scroll_command(int command, int value, uint32_t root)
  {
    if (!session || !webtest::scrollFixture())
      return;
    {
      loka::core::Operation turn;
      webtest::ScrollFixture &body = *webtest::scrollFixture();
      if (command == 0)
        body.request.set(loka::app::ScrollTarget::Top());
      if (command == 1)
        body.width.set(value);
      if (command == 2)
        body.shown.set(value != 0);
      if (command == 3)
      {
        WebResource *row = session->routes().find(root);
        if (row && row->root)
          row->root->visibilityState().set(value != 0);
      }
      if (command == 4)
        body.text.set(loka::core::String::FromInt(value));
      // This shipping-mode fixture enters at the validated rail destination.
      if (command == 5)
      {
        WebResource *row = session->routes().find(root);
        if (row && row->scroll())
          row->scroll()->apply(loka::app::ScrollDestination::verticalEnd(body.viewport.get().x));
      }
      if (command == 7)
        body.request.set(loka::app::ScrollTarget::Origin(body.viewport.get().x, value));
      if (command == 6)
      {
        WebResource *row = session->routes().find(root);
        if (row && row->root)
          row->root->requestSceneRelayout();
      }
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
  /** Fixture-only projection exercise. Cost: driver once per cell, its own temporary rows. */
  EMSCRIPTEN_KEEPALIVE int fixture_text_probe(int kind, int width, uint32_t token)
  {
    using namespace loka::app;
    if (kind == 5)
    {
      WebResource *row = session->routes().find(token);
      WebElementContext *leaf = row && row->kind == loka::web::TEXT ? row->leaf() : 0;
      TextNode *text = leaf ? leaf->owner()->asTextNode() : 0;
      int height;
      return text
                     && leaf->controller().queryTextHeight(text->props.text_->get(),
                                                           text->props.resolvedTextStyle(),
                                                           text->props.blockStyle_,
                                                           width,
                                                           height)
                 ? height
                 : -1;
    }
    const std::string prose = "The quick brown fox jumps over the lazy dog. ";
    const std::string value = kind == 0   ? "AVx"
                              : kind == 1 ? "a\nb"
                              : kind == 2 ? "漢字😀"
                              : kind == 3 ? (prose + prose + prose + prose + prose).substr(0, 200)
                              : kind == 4 ? "x " + std::string(198, 'a')
                                          : "";
    const loka::core::String text(value);
    const BlockStyle block = BlockStyle().wrap(TEXT_WRAP_WORD);
    WebTextSnapshot *snapshot = 0;
    const int status =
        WebTextLayout::build(text, WebTextConstraint(16, block, static_cast<short>(width)), false, snapshot);
    if (status != WEB_MEASURE_OK)
      return -1;
    WebTextSlot slot;
    slot.replace(snapshot);
    const WebTextDescriptor d = WebMetricDescriptor(16);
    web_set_text_style(token, d.data(), d.count());
    web_set_line_height(token, snapshot->metrics().ascent + snapshot->metrics().descent);
    web_set_block(token, TEXT_ALIGN_LEFT, TEXT_TRUNCATION_CLIP);
    web_set_text(token, snapshot->joined(), snapshot->joinedLength());
    web_set_rect(token, 0, 0, width, snapshot->extent().height);
    return snapshot->extent().height;
  }
  EMSCRIPTEN_KEEPALIVE void fixture_configure(int roots, int destroy)
  {
    webtest::staged.roots = roots;
    webtest::staged.destroy = destroy != 0;
  }
  EMSCRIPTEN_KEEPALIVE int fixture_configured()
  {
    return vehicle.roots * 10 + vehicle.destroy;
  }
  /** Fixture-only control; not a Web rail export. Own Boundary state through a turn. */
  EMSCRIPTEN_KEEPALIVE void fixture_command(int command, int value)
  {
    if (!session || vehicle.nodes.empty())
      return;
    {
      loka::core::Operation turn;
      if (command == 0)
        vehicle.nodes[0]->show(value != 0);
      if (command == 1)
        vehicle.nodes[0]->enable(value != 0);
      if (command == 2)
      {
        WebResource *row = session->routes().find(static_cast<uint32_t>(value));
        if (row && row->root)
          loka::web::testing::Access::close(*session, row->root);
      }
    }
    web_wake(loka::web::IMMEDIATE, emscripten_get_now());
  }
}
