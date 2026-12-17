#include "support/RefusedScrollViewSeat.hpp"
#include "WebTextDescriptor.hpp"
#include "WebSession.hpp"
#include "WebSkins.hpp"
#include "WebWindow.hpp"
#include "WebPreviewEntry.hpp"
#include "WebTestAccess.hpp"
#include "FakeBoundary.hpp"
#include "WebFixture.hpp"
#include "ScrollFixture.hpp"
#include "WebScrollContext.hpp"
#include "WebInputDoor.hpp"
#include "support/TestVerify.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
#include "app/scene/state/RequestSettlement.hpp"
#include "app/nodes/controls/PopupMenu.hpp"
#include "app/nodes/controls/Card.hpp"
#include "app/nodes/controls/ScrollBar.hpp"
#include "app/nodes/controls/TextEditor.hpp"
#include "app/RectSurface.hpp"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
namespace webtest
{
  Fixture *fixture = 0;
}
namespace
{
  using namespace loka::web;
  using loka::web::testing::Access;
  WebSession *current = 0;
  uint32_t eventToken = 0;
  unsigned nestedCalls = 0, completingCalls = 0, retirementChecks = 0;
  void PreviewWindowSceneTest()
  {
    WindowProps props = PreviewWindow(0);
    loka::core::OwnedDef<loka::app::scene::NodeDefinitionBase> root(props.takeRootDefinition());
    LOKA_VERIFY(root.isSet());
  }
  void Reset(webtest::Fixture &fixture)
  {
    webtest::reset();
    webtest::fixture = &fixture;
    webtest::routeProbes = webtest::commitsRefused = webtest::installationsRefused = webtest::tails =
        webtest::inheritedTails = 0;
    webtest::clickProbe = 0;
    webtest::tailProbe = 0;
  }
  void Shutdown(WebSession &session)
  {
    session.dispose();
    LOKA_VERIFY(webtest::task(SHUTDOWN) != 0);
    webtest::fire(webtest::task(SHUTDOWN), 1000);
    LOKA_VERIFY(webtest::resources.empty());
    LOKA_VERIFY(Access::routesEmpty(session));
    LOKA_VERIFY(Access::disposed(session));
  }
  struct ScrollReposter
  {
    loka::app::scene::Request<loka::app::ScrollTarget> &request;
    int takes;
    explicit ScrollReposter(loka::app::scene::Request<loka::app::ScrollTarget> &value)
        : request(value),
          takes(0)
    {
    }
    static void changed(void *value)
    {
      ScrollReposter &self = *static_cast<ScrollReposter *>(value);
      if (!self.request.get().isNone())
        return;
      ++self.takes;
      if (self.takes <= 2)
        self.request.set(loka::app::ScrollTarget::Origin(0, self.takes));
    }
  };
  void CountScrollWrite(void *value)
  {
    ++*static_cast<int *>(value);
  }
  struct ScrollDuringPublication
  {
    WebScrollContext &context;
    int extentX, extentY;
    static void input(void *value)
    {
      ScrollDuringPublication &probe = *static_cast<ScrollDuringPublication *>(value);
      LOKA_VERIFY(probe.context.active());
      WebInputDoor::scroll(probe.context, probe.extentX, probe.extentY);
      LOKA_VERIFY(webtest::scrollFixture()->viewport.get().x == probe.extentX);
      LOKA_VERIFY(webtest::scrollFixture()->viewport.get().y == probe.extentY - 7);
      probe.extentY = -1;
    }
    static void top(void *value)
    {
      static_cast<webtest::ScrollFixture *>(value)->request.set(loka::app::ScrollTarget::Top());
    }
  };
  void RefusedViewportScrollTest()
  {
    using namespace loka::app;
    loka::testing::RefusedScrollViewSeat seat;
    webtest::Fixture fixture;
    Reset(fixture);
    webtest::scrollMode() = 0;
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateScroll, 0) == WebSession::STARTED);
    const uint32_t token = webtest::token(SCROLL);
    WebScrollContext *ctx = session.routes().find(token)->scroll();
    ctx->owner()->asScrollViewNode()->props = ScrollViewProps(seat.viewport);
    const loka::core::Frame previous = webtest::scrollFixture()->viewport.get();
    webtest::resources[token].originY = 40;
    LOKA_VERIFY(session.scroll(token, 0, 40, 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::resources[token].originY == 40);
    LOKA_VERIFY(session.resize(webtest::token(ROOT), 220, 121, 2) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::resources[token].originY == 0);
    LOKA_VERIFY(!seat.viewport.isValid() && webtest::scrollFixture()->viewport.get() == previous);
    Shutdown(session);
  }

  void CheckNativeScrollEdges(WebScrollContext &ctx, webtest::ScrollFixture &body, webtest::Resource &row)
  {
    using namespace loka::app;
    loka::core::Operation turn;
    scene::LayoutState seat;
    seat.height = 80;
    const ScrollViewVisit axes = ScrollViewVisit::succeededWithNativeAxes(false, true);
    webtest::endAdjustment = 0.7;
    LOKA_VERIFY(ctx.commit(new WebScrollMetrics(seat, 100, 100, 100, 80, axes)));
    LOKA_VERIFY(row.originY == 0 && body.viewport.get().y == -7);
    row.originY = 20.7;
    WebInputDoor::scroll(ctx, 0, 21);
    LOKA_VERIFY(body.viewport.get().y == 14);
    LOKA_VERIFY(ctx.apply(ScrollDestination::origin(loka::core::Frame(0, 0, 0, 0))));
    LOKA_VERIFY(ctx.apply(ScrollDestination::verticalEnd(0)));
    LOKA_VERIFY(row.originY == 20.7 && body.viewport.get().y == 14);
    WebInputDoor::scroll(ctx, 0, 21);
    LOKA_VERIFY(body.viewport.get().y == 14);
    LOKA_VERIFY(ctx.commit(new WebScrollMetrics(seat, 100, 100, 100, 80, axes)));
    LOKA_VERIFY(row.originY == 20.7 && body.viewport.get().y == 14);

    webtest::endAdjustment = 1;
    LOKA_VERIFY(ctx.commit(new WebScrollMetrics(seat, 100, 180, 100, 80, axes)));
    LOKA_VERIFY(ctx.apply(ScrollDestination::origin(loka::core::Frame(0, 200, 0, 0))));
    LOKA_VERIFY(row.originY == 100 && body.viewport.get().y == 93);
    LOKA_VERIFY(ctx.apply(ScrollDestination::verticalEnd(0)));
    LOKA_VERIFY(row.originY == 101 && body.viewport.get().y == 94);

    seat.height = 0;
    LOKA_VERIFY(ctx.commit(new WebScrollMetrics(seat, 100, 32767, 100, 0, axes)));
    LOKA_VERIFY(ctx.apply(ScrollDestination::verticalEnd(0)));
    LOKA_VERIFY(row.originY == 32768 && body.viewport.get().y == 32760);
    WebInputDoor::scroll(ctx, 0, 32768);
    LOKA_VERIFY(row.originY == 32768 && body.viewport.get().y == 32760);
    LOKA_VERIFY(ctx.commit(new WebScrollMetrics(seat, 100, 32767, 100, 0, axes)));
    LOKA_VERIFY(row.originY == 32768 && body.viewport.get().y == 32760);
    LOKA_VERIFY(ctx.apply(ScrollDestination::origin(loka::core::Frame(0, 32767, 0, 0))));
    LOKA_VERIFY(row.originY == 32767 && body.viewport.get().y == 32760);
    webtest::endAdjustment = 0;
  }
  void ScrollTest()
  {
    using namespace loka::app;
    webtest::Fixture fixture;
    Reset(fixture);
    webtest::scrollMode() = 0;
    webtest::gutterVertical = 15;
    webtest::gutterHorizontal = 12;
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateScroll, 0) == WebSession::STARTED);
    if (std::getenv("LOKA_WEB_MUTATION_REVEAL"))
    {
      session.routes().find(webtest::token(ROOT))->root->requestSceneRelayout();
      session.wake(IMMEDIATE, 0);
    }
    webtest::ScrollFixture &body = *webtest::scrollFixture();
    const uint32_t token = webtest::token(SCROLL), root = webtest::token(ROOT);
    LOKA_VERIFY(token != 0);
    WebScrollContext *ctx = session.routes().find(token)->scroll();
    LOKA_VERIFY(ctx != 0);

    const webtest::Resource &row = webtest::resources[token];
    LOKA_VERIFY(row.x == 19 && row.y == 19 && row.width == 182 && row.height == 82);
    LOKA_VERIFY(row.documentWidth == 400 && row.extent > 100);
    LOKA_VERIFY(body.viewport.get() == loka::core::Frame(0, 23, 167, 70));
    LOKA_VERIFY(row.originY == 30);
    for (std::map<uint32_t, webtest::Resource>::const_iterator i = webtest::resources.begin();
         i != webtest::resources.end();
         ++i)
      if (i->second.kind == TEXT)
        LOKA_VERIFY(i->second.parent == token);
    if (std::getenv("LOKA_WEB_CAPTURE_SCROLL"))
      for (unsigned i = 0; i < webtest::calls.size(); ++i)
        std::printf("[scroll-golden] %s\n", webtest::calls[i].c_str());
    else
    {
      const std::string source(__FILE__);
      const std::string path = source.substr(0, source.find_last_of("/\\") + 1) + "scroll.golden";
      FILE *file = std::fopen(path.c_str(), "rb");
      LOKA_VERIFY(file != 0);
      std::string expected, actual;
      char buffer[256];
      std::size_t n;
      while ((n = std::fread(buffer, 1, sizeof(buffer), file)) != 0)
        expected.append(buffer, n);
      LOKA_VERIFY(std::fclose(file) == 0);
      for (unsigned i = 0; i < webtest::calls.size(); ++i)
        actual += webtest::calls[i] + "\n";
      LOKA_VERIFY(actual == expected);
    }
    {
      WebScrollContext refusedContext(*ctx->owner(), ctx->controller());
      webtest::failCreate = 1;
      LOKA_VERIFY(!refusedContext.materialize(SCROLL));
    }
    // Root reveal repairs a deliberately mismatched native origin without other pending work.
    WebWindow *window = session.routes().find(root)->root;
    {
      loka::core::Operation turn;
      window->visibilityState().set(false);
    }
    session.wake(IMMEDIATE, 0.1);
    webtest::resources[token].originY = 80;
    {
      loka::core::Operation turn;
      window->visibilityState().set(true);
    }
    session.wake(IMMEDIATE, 0.2);
    LOKA_VERIFY(row.originY == body.viewport.get().y + 7);
    // Deterministic native read-back differs from the target on both axes.
    int publications = 0;
    body.viewport.state()->bind(&CountScrollWrite, &publications, false);
    webtest::appliedX = 11;
    webtest::appliedY = 19;
    {
      loka::core::Operation turn;
      LOKA_VERIFY(ctx->apply(ScrollDestination::origin(loka::core::Frame(90, 90, 0, 0))));
      LOKA_VERIFY(body.viewport.get().x == 11 && body.viewport.get().y == 12);
    }
    LOKA_VERIFY(publications == 1);
    body.viewport.state()->unbind(&CountScrollWrite, &publications);
    webtest::appliedX = webtest::appliedY = -1;
    session.wake(IMMEDIATE, 1);
    LOKA_VERIFY(session.scroll(token, 9999, row.extent - 70, 2) == WebSession::ACCEPTED);
    LOKA_VERIFY(body.viewport.get().x == 233 && body.viewport.get().y == row.extent - 70 - 7);
    {
      loka::core::Operation turn;
      body.request.set(ScrollTarget::Top());
    }
    session.wake(IMMEDIATE, 3);
    LOKA_VERIFY(body.request.get().isNone());
    LOKA_VERIFY(body.viewport.get().y == -7 && row.originY == 0);
    CheckNativeScrollEdges(*ctx, body, webtest::resources[token]);
    {
      loka::core::Operation turn;
      ScrollReposter reposter(body.request);
      body.request.state()->bind(&ScrollReposter::changed, &reposter, false);
      body.request.set(ScrollTarget::Origin(0, 10));
      loka::app::scene::LayoutState seat;
      seat.x = 10;
      seat.y = 10;
      seat.width = 200;
      seat.height = 100;
      seat.spacing = 4;
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(reposter.takes == 2 && !body.request.get().isNone());
      body.request.state()->unbind(&ScrollReposter::changed, &reposter);
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(body.request.get().isNone());

      body.request.set(ScrollTarget::Origin(37, 12));
      Access::scrollVisit(*ctx, seat);
      webtest::endAdjustment = 1;
      body.request.set(loka::app::testing::scrollEnd());
      Access::scrollVisit(*ctx, seat);
      const int end = row.extent - body.viewport.get().height + 1;
      LOKA_VERIFY(body.request.get().isNone() && row.originY == end);
      LOKA_VERIFY(row.originX == 37 && body.viewport.get().x == 37);
      LOKA_VERIFY(body.viewport.get().y == end - 7);
      ctx->acceptScroll(37, end);
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(row.originY == end && body.viewport.get().y == end - 7);

      const int previousHeight = seat.height;
      --seat.height;
      --seat.width;
      ScrollDuringPublication probe = {*ctx, row.documentWidth - body.viewport.get().width + 1, end + 1};
      body.viewport.state()->bind(&ScrollDuringPublication::input, &probe, false, true);
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(probe.extentY == -1 && body.viewport.get().y == end + 1 - 7);
      seat.height = previousHeight;
      ++seat.width;
      body.viewport.state()->bind(&ScrollDuringPublication::top, &body, false, true);
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(body.request.get().isNone() && row.originY == 0 && body.viewport.get().y == -7);

      // A larger bottom inset grows the document at the same viewport size.
      ctx->owner()->asScrollViewNode()->props.contentInsets(ScrollViewContentInsets::of(7, 45));
      webtest::endAdjustment = -1;
      body.request.set(loka::app::testing::scrollEnd());
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(row.originY > end && row.originY == row.extent - body.viewport.get().height - 1);
      LOKA_VERIFY(body.viewport.get().y == row.originY - 7);
      webtest::appliedY = static_cast<int>(row.originY) - 3;
      body.request.set(loka::app::testing::scrollEnd());
      Access::scrollVisit(*ctx, seat);
      LOKA_VERIFY(body.viewport.get().y == webtest::appliedY - 7);
      webtest::appliedY = -1;
      webtest::endAdjustment = 0;
    }
    const loka::core::Frame before = body.viewport.get();
    const int verifiedEnd = row.extent - before.height - 1;
    webtest::endAdjustment = -20;
    webtest::scrollStatus = BOXLESS;
    {
      loka::core::Operation turn;
      LOKA_VERIFY(!ctx->apply(ScrollDestination::verticalEnd(1)));
    }
    LOKA_VERIFY(body.viewport.get() == before);
#ifdef NDEBUG
    webtest::scrollStatus = PROTOCOL;
    {
      loka::core::Operation turn;
      LOKA_VERIFY(!ctx->apply(ScrollDestination::verticalEnd(1)));
    }
    LOKA_VERIFY(body.viewport.get() == before);
#endif
    {
      loka::core::Operation turn;
      LOKA_VERIFY(!ctx->commit(0));
      WebInputDoor::scroll(*ctx, 1, verifiedEnd);
      LOKA_VERIFY(body.viewport.get().y == verifiedEnd - 7);
    }
    webtest::endAdjustment = 0;
    webtest::scrollStatus = APPLIED;
    {
      loka::core::Operation turn;
      body.width.set(0);
    }
    session.wake(IMMEDIATE, 4);
    LOKA_VERIFY(row.documentWidth == 167 && body.viewport.get().height == 82);
    {
      loka::core::Operation turn;
      body.request.set(loka::app::testing::scrollEnd());
    }
    session.wake(IMMEDIATE, 4);
    LOKA_VERIFY(body.request.get().isNone() && row.originX == 0 && row.originY == row.extent - 82);
    LOKA_VERIFY(body.viewport.get().y == row.originY - 7);
    // A failed traversal preserves the completed native metrics and drops the reached request.
    const int oldExtent = row.extent;
    webtest::failMeasure = -1;
    {
      loka::core::Operation turn;
      body.text.set(loka::core::String::Literal("changed measurement"));
      body.request.set(ScrollTarget::Origin(0, 90));
    }
    session.wake(IMMEDIATE, 5);
    LOKA_VERIFY(body.request.get().isNone() && row.extent == oldExtent);
    {
      loka::core::Operation turn;
      loka::app::scene::LayoutState changedSeat;
      changedSeat.x = 30;
      changedSeat.y = 40;
      changedSeat.width = 170;
      changedSeat.height = 80;
      Access::scrollVisit(*ctx, changedSeat);
      LOKA_VERIFY(ctx->apply(ScrollDestination::origin(loka::core::Frame(0, 20, 0, 0))));
      LOKA_VERIFY(row.x == 19 && row.y == 19 && row.width == 182 && row.height == 82);
    }
    webtest::failMeasure = 0;
    webtest::fire(webtest::task(RETRY), 6);
    // Resize measures before layout; a refused probe keeps the previous geometry.
    webtest::gutterVertical = 9;
    webtest::gutterHorizontal = 8;
    LOKA_VERIFY(session.resize(root, 220, 120, 6.1) == WebSession::ACCEPTED);
    LOKA_VERIFY(body.viewport.get().width == 173);
    webtest::geometryMeasurable = false;
    webtest::gutterVertical = 2;
    LOKA_VERIFY(session.resize(root, 220, 120, 6.2) == WebSession::ACCEPTED);
    LOKA_VERIFY(body.viewport.get().width == 173);
    webtest::geometryMeasurable = true;
    LOKA_VERIFY(session.resize(root, 220, 20, 6.3) == WebSession::ACCEPTED);
    LOKA_VERIFY(body.viewport.get().height == 0 && row.extent > 0);
    LOKA_VERIFY(session.scroll(root, 0, 0, 7) == WebSession::REFUSED_TOKEN);
    {
      loka::core::Operation turn;
      Access::close(session, session.routes().find(root)->root);
      LOKA_VERIFY(session.scroll(token, 0, 0, 8) == WebSession::REFUSED_CLOSED);
    }
    Shutdown(session);
    for (int mode = 1; mode <= 2; ++mode)
    {
      Reset(fixture);
      webtest::scrollMode() = mode;
      WebSession refused;
      LOKA_VERIFY(refused.start(&webtest::CreateScroll, 0) == WebSession::STARTED);
      if (mode == 1)
      {
        LOKA_VERIFY(webtest::scrollFixture()->innerRequest.get().isNone());
        LOKA_VERIFY(webtest::scrollFixture()->innerViewport.get() == loka::core::Frame());
      }
      else
      {
        LOKA_VERIFY(webtest::token(TEXT) == 0);
        LOKA_VERIFY(webtest::scrollFixture()->viewport.get().width == 0);
      }
      Shutdown(refused);
    }
    Reset(fixture);
    webtest::scrollMode() = 3;
    webtest::failMeasure = -1;
    {
      WebSession refused;
      LOKA_VERIFY(refused.start(&webtest::CreateScroll, 0) == WebSession::STARTED);
      unsigned texts = 0;
      for (std::map<uint32_t, webtest::Resource>::const_iterator i = webtest::resources.begin();
           i != webtest::resources.end();
           ++i)
        if (i->second.kind == TEXT)
          ++texts;
      LOKA_VERIFY(texts == 1); // Poisoned channel prevents sibling materialization.
      webtest::ScrollFixture &failedBody = *webtest::scrollFixture();
      LOKA_VERIFY(failedBody.viewport.get() == loka::core::Frame(0, 23, 0, 0));
      LOKA_VERIFY(failedBody.request.get().isNone());
      LOKA_VERIFY(!failedBody.innerRequest.get().isNone());
      WebScrollContext *unmeasured = refused.routes().find(webtest::token(SCROLL))->scroll();
      {
        loka::core::Operation turn;
        LOKA_VERIFY(!unmeasured->apply(ScrollDestination::origin(loka::core::Frame(0, 90, 0, 0))));
      }
      ScrollDuringPublication first = {*unmeasured, 0, 0};
      failedBody.viewport.state()->bind(&ScrollDuringPublication::input, &first, false, true);
      webtest::failMeasure = 0;
      webtest::fire(webtest::task(RETRY), 500);
      LOKA_VERIFY(first.extentY == -1 && failedBody.innerRequest.get().isNone());
      LOKA_VERIFY(failedBody.viewport.get().width > 0);
      Shutdown(refused);
    }
    Reset(fixture);
    fixture.roots = 2;
    webtest::scrollMode() = 0;
    {
      WebSession multiple;
      LOKA_VERIFY(multiple.start(&webtest::CreateScroll, 0) == WebSession::STARTED);
      webtest::gutterVertical = 7;
      LOKA_VERIFY(multiple.resize(webtest::token(ROOT), 220, 120, 1) == WebSession::ACCEPTED);
      unsigned scrollers = 0;
      for (std::map<uint32_t, webtest::Resource>::const_iterator i = webtest::resources.begin();
           i != webtest::resources.end();
           ++i)
        if (i->second.kind == SCROLL)
        {
          ++scrollers;
          LOKA_VERIFY(multiple.routes()
                          .find(i->first)
                          ->scroll()
                          ->owner()
                          ->asScrollViewNode()
                          ->props.viewport_.state()
                          ->get()
                          .width
                      == 175);
        }
      LOKA_VERIFY(scrollers == 2);
      {
        loka::core::Operation turn;
        const uint32_t closing = webtest::token(SCROLL);
        const uint32_t parent = webtest::resources[closing].parent;
        Access::close(multiple, multiple.routes().find(parent)->root);
        LOKA_VERIFY(multiple.scroll(closing, 0, 0, 2) == WebSession::REFUSED_TOKEN);
      }
      Shutdown(multiple);
    }
    for (int parentFirst = 0; parentFirst <= 1; ++parentFirst)
    {
      Reset(fixture);
      WebSession resources;
      WebElement rootElement, scroller, child;
      int width = 100, height = 100;
      LOKA_VERIFY(rootElement.create(resources.routes(), resources.tokens(), ROOT, 0, width, height));
      LOKA_VERIFY(scroller.create(resources.routes(), resources.tokens(), SCROLL, rootElement.token(), width, height));
      LOKA_VERIFY(child.create(resources.routes(), resources.tokens(), TEXT, scroller.token(), width, height));
      WebResource *childRow = child.revoke(resources.routes());
      WebResource *parentRow = scroller.revoke(resources.routes());
      LOKA_VERIFY(web_release(parentFirst ? parentRow->token : childRow->token) == CONSUMED);
      LOKA_VERIFY(web_release(parentFirst ? childRow->token : parentRow->token) == CONSUMED);
      delete childRow;
      delete parentRow;
      WebResource *rootRow = rootElement.revoke(resources.routes());
      LOKA_VERIFY(web_release(rootRow->token) == CONSUMED);
      delete rootRow;
      LOKA_VERIFY(webtest::resources.empty());
    }
    Reset(fixture);
    webtest::geometryMeasurable = false;
    WebSession failed;
    LOKA_VERIFY(failed.start(&webtest::CreateScroll, 0) == WebSession::FAILED);
    Shutdown(failed);
  }
  void CounterTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    uint32_t button = webtest::token(BUTTON), text = webtest::token(TEXT);
    LOKA_VERIFY(button && text);
    LOKA_VERIFY(webtest::resources[text].text == "Count: 0");
    if (std::getenv("LOKA_WEB_CAPTURE_GOLDEN"))
    {
      for (unsigned i = 0; i < webtest::calls.size(); ++i)
        std::printf("[golden] %s\n", webtest::calls[i].c_str());
    }
    else
    {
      const std::string source(__FILE__);
      const std::string path = source.substr(0, source.find_last_of("/\\") + 1) + "counter.golden";
      FILE *file = std::fopen(path.c_str(), "rb");
      LOKA_VERIFY(file != 0);
      std::string expected;
      char buffer[256];
      std::size_t n = 0;
      while ((n = std::fread(buffer, 1, sizeof(buffer), file)) != 0)
        expected.append(buffer, n);
      LOKA_VERIFY(std::fclose(file) == 0);
      std::string actual;
      for (unsigned i = 0; i < webtest::calls.size(); ++i)
        actual += webtest::calls[i] + "\n";
      LOKA_VERIFY(actual == expected);
    }
    webtest::calls.clear();
    const unsigned tails = webtest::tails;
    LOKA_VERIFY(session.click(button, 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::resources[text].text == "Count: 1");
    unsigned writes = 0;
    char expected[40];
    std::sprintf(expected, "text:%u=Count: 1", text);
    for (unsigned i = 0; i < webtest::calls.size(); ++i)
      if (webtest::calls[i] == expected)
        ++writes;
    LOKA_VERIFY(writes == 1 && webtest::tails == tails + 1 && fixture.bodyCalls == 1);
    Shutdown(session);
    session.dispose();
    LOKA_VERIFY(webtest::completed == 1);
  }
  void ParkTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t button = webtest::token(BUTTON);
    {
      loka::core::Operation turn;
      fixture.nodes[0]->enable(false);
    }
    session.wake(IMMEDIATE, 1);
    LOKA_VERIFY(session.click(button, 2) == WebSession::REFUSED_TOKEN);
    {
      loka::core::Operation turn;
      fixture.nodes[0]->enable(true);
      fixture.nodes[0]->show(false);
    }
    session.wake(IMMEDIATE, 3);
    LOKA_VERIFY(session.routes().find(button) != 0 && webtest::resources[button].hidden);
    LOKA_VERIFY(session.click(button, 4) == WebSession::REFUSED_TOKEN);
    {
      loka::core::Operation turn;
      fixture.nodes[0]->show(true);
    }
    webtest::calls.clear();
    session.wake(IMMEDIATE, 5);
    unsigned styles = 0, lineHeights = 0, blocks = 0, texts = 0;
    for (unsigned i = 0; i < webtest::calls.size(); ++i)
    {
      styles += webtest::calls[i].find("style:") == 0;
      lineHeights += webtest::calls[i].find("line-height:") == 0;
      blocks += webtest::calls[i].find("block:") == 0;
      texts += webtest::calls[i].find("text:") == 0;
    }
    LOKA_VERIFY(styles == 2 && lineHeights == 2 && blocks == 2 && texts == 2);
    LOKA_VERIFY(webtest::token(BUTTON) == button && !webtest::resources[button].hidden);
    LOKA_VERIFY(session.click(button, 6) == WebSession::ACCEPTED);
    Shutdown(session);
  }
  void RevokeProbe(const char *call, uint32_t token)
  {
    if (std::strcmp(call, "revoke") != 0)
      return;
    LOKA_VERIFY(current->routes().find(token) == 0);
    LOKA_VERIFY(webtest::resources.find(token) != webtest::resources.end());
    LOKA_VERIFY(webtest::resources[token].hidden);
    LOKA_VERIFY(current->click(token, 1) != WebSession::ACCEPTED);
    ++retirementChecks;
  }
  void RetirementTest()
  {
    webtest::Fixture fixture;
    fixture.destroy = true;
    Reset(fixture);
    WebSession session;
    current = &session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t old = webtest::token(BUTTON);
    retirementChecks = 0;
    webtest::probe = &RevokeProbe;
    {
      loka::core::Operation turn;
      fixture.nodes[0]->show(false);
    }
    // Admission delivers terminal facts; RevokeProbe observes the pre-drain interval.
    LOKA_VERIFY(webtest::resources.find(old) != webtest::resources.end());
    session.wake(IMMEDIATE, 2);
    LOKA_VERIFY(webtest::resources.find(old) == webtest::resources.end());
    {
      loka::core::Operation turn;
      fixture.nodes[0]->show(true);
    }
    session.wake(IMMEDIATE, 3);
    const uint32_t fresh = webtest::token(BUTTON);
    LOKA_VERIFY(fresh != 0);
    // B is installed and its current callback works before replaying A's saved
    // token callback. Under mutation 3 both retired leaf slots are reused, so
    // this fails on stale delivery into live B, not on an allocator collision.
    LOKA_VERIFY(session.click(fresh, 4) == WebSession::ACCEPTED);
    const unsigned beforeStale = fixture.bodyCalls;
    const WebSession::Ingress stale = session.click(old, 5);
    LOKA_VERIFY(fixture.bodyCalls == beforeStale);
    LOKA_VERIFY(stale == WebSession::REFUSED_TOKEN);
    LOKA_VERIFY(fresh != old);
    LOKA_VERIFY(retirementChecks >= 2);
    webtest::probe = 0;
    // Pending retirement is also discharged by teardown without another ordinary tail.
    {
      loka::core::Operation turn;
      fixture.nodes[0]->show(false);
    }
    Shutdown(session);
  }
  void SeatsTest()
  {
    for (unsigned seat = 1; seat <= 2; ++seat)
    {
      webtest::Fixture fixture;
      fixture.seat = seat;
      Reset(fixture);
      WebSession session;
      LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
      const uint32_t old = webtest::token(BUTTON);
      {
        loka::core::Operation turn;
        if (seat == 1)
          fixture.nodes[0]->show(false);
        else
          fixture.nodes[0]->key(1);
      }
      session.wake(IMMEDIATE, 1);
      LOKA_VERIFY(session.click(old, 2) == WebSession::REFUSED_TOKEN);
      {
        loka::core::Operation turn;
        if (seat == 1)
          fixture.nodes[0]->show(true);
        else
          fixture.nodes[0]->key(0);
      }
      session.wake(IMMEDIATE, 3);
      const uint32_t next = webtest::token(BUTTON);
      LOKA_VERIFY(next != 0 && (seat == 1 ? next == old : next != old));
      LOKA_VERIFY(session.click(next, 4) == WebSession::ACCEPTED);
      Shutdown(session);
    }
  }
  class RefusedScrollRoot : public loka::app::scene::BoundaryNodeFor<RefusedScrollRoot>
  {
  public:
    loka::app::scene::NodeState<loka::core::Frame> viewport;
    loka::app::scene::Request<loka::app::ScrollTarget> request;
    explicit RefusedScrollRoot(const loka::app::scene::BoundaryPropsFor<RefusedScrollRoot> &props)
        : loka::app::scene::BoundaryNodeFor<RefusedScrollRoot>(props)
    {
      this->state(this->viewport, loka::core::Frame(1, 2, 80, 30));
      this->state(this->request, loka::app::ScrollTarget::Origin(7, 8));
    }
    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      c.declare(loka::app::ScrollView(this->viewport).scrollTo(this->request) << loka::app::Text("must not project"));
    }
  };
  void RefusalTest()
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    WebElement root;
    int width = 320, height = 200;
    LOKA_VERIFY(root.create(session.routes(), session.tokens(), ROOT, 0, width, height));
    {
      WebScenePlatformController controller(session, root.token(), width, height, 0);
      EditTextNode edit((EditTextProps()));
      TextEditorNode editor((TextEditorProps()));
      RectSurfaceNode surface((RectSurfaceProps()));
      ScrollBarNode bar((ScrollBarProps()));
      // RectSurface is outside Refused[]: its dedicated placement path bypasses preparation.
      Node *nodes[] = {&edit, &editor, &surface, &bar};
      LayoutState layout;
      for (unsigned i = 0; i < sizeof(nodes) / sizeof(nodes[0]); ++i)
      {
        LOKA_VERIFY(!controller.prepareProjectedLayout(nodes[i], layout));
        LOKA_VERIFY(!nodes[i]->getContext());
      }
      {
        CardBandNode band((CardBandProps()));
        LOKA_VERIFY(controller.prepareProjectedLayout(&band, layout));
        NodeContext *retained = band.getContext();
        LOKA_VERIFY(retained && controller.prepareProjectedLayout(&band, layout) && band.getContext() == retained);
      }
      controller.drainNativeRetirements();
      Scene scene((Boundary<RefusedScrollRoot>()));
      LOKA_VERIFY(scene.mount(&controller));
      RefusedScrollRoot *boundary =
          static_cast<RefusedScrollRoot *>(loka::dsl::testing::SceneTestAccess::rootBoundary(scene));
      loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
      for (unsigned i = 0; scene.hasPendingInvalidation() && i < 12; ++i)
        LOKA_VERIFY(scene.flushInvalidation());
      LOKA_VERIFY(!scene.hasPendingInvalidation());
      LOKA_VERIFY(!boundary->request.get().isNone());
      LOKA_VERIFY(boundary->viewport.get() == loka::core::Frame(1, 2, 80, 30));
      LOKA_VERIFY(webtest::resources.size() == 1);
      loka::dsl::testing::SceneTestAccess::unmount(scene);
      controller.destroy();
    }
    WebResource *row = root.revoke(session.routes());
    LOKA_VERIFY(web_release(row->token) == CONSUMED);
    delete row;
  }
  void ResourceTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    WebElement root;
    int width = 320, height = 200;
    LOKA_VERIFY(root.create(session.routes(), session.tokens(), ROOT, 0, width, height));
    {
      WebScenePlatformController controller(session, root.token(), width, height, 0);
      loka::app::ButtonNode node(loka::app::Button("Test").props);
      loka::app::scene::LayoutState state;
      webtest::failCreate = 1;
      LOKA_VERIFY(!controller.prepareProjectedLayout(&node, state));
      LOKA_VERIFY(webtest::resources.size() == 1 && !controller.hasPendingSync());
      webtest::commitsRefused = 1;
      LOKA_VERIFY(!controller.prepareProjectedLayout(&node, state));
      LOKA_VERIFY(webtest::resources.size() == 1);
      webtest::installationsRefused = 1;
      LOKA_VERIFY(!controller.prepareProjectedLayout(&node, state));
      LOKA_VERIFY(controller.hasPendingSync());
      LOKA_VERIFY(webtest::resources.size() == 2);
      controller.drainNativeRetirements();
      LOKA_VERIFY(webtest::resources.size() == 1);
      LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
      const uint32_t button = webtest::token(BUTTON);
      loka::app::scene::LifecycleFactTestAccess::MarkSubtreeRetired(&node);
      node.setContext(0);
      LOKA_VERIFY(!session.routes().find(button));
      LOKA_VERIFY(webtest::resources[button].hidden);
      LOKA_VERIFY(controller.hasPendingSync());
      controller.drainNativeRetirements();
      LOKA_VERIFY(web_release(button) == ABSENT);
    }
    WebResource *row = root.revoke(session.routes());
    LOKA_VERIFY(web_release(row->token) == CONSUMED);
    delete row;
    LOKA_VERIFY(web_release(0) == NO_OWNERSHIP);
    Access::nextToken(session, UINT32_MAX - 1);
    LOKA_VERIFY(session.tokens().take() == UINT32_MAX - 1);
    LOKA_VERIFY(session.tokens().take() == UINT32_MAX);
    LOKA_VERIFY(session.tokens().take() == 0 && session.tokens().take() == 0);
  }
  void RouteBoundTest()
  {
    WebInputRoutes routes;
    for (unsigned i = 1; i <= 4096; ++i)
      LOKA_VERIFY(routes.reserve(i, BUTTON) != 0);
    for (unsigned i = 1; i <= 4096; ++i)
    {
      webtest::routeProbes = 0;
      LOKA_VERIFY(routes.find(i) != 0);
      LOKA_VERIFY(webtest::routeProbes <= 32);
    }
    for (unsigned i = 1; i <= 4096; i += 2)
      delete routes.extract(i);
    for (unsigned i = 2; i <= 4096; i += 2)
    {
      LOKA_VERIFY(routes.find(i) != 0);
      delete routes.extract(i);
    }
  }
  void DeepRouteTest()
  {
    webtest::Fixture fixture;
    fixture.depth = 128;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t button = webtest::token(BUTTON);
    webtest::routeProbes = 0;
    LOKA_VERIFY(session.click(button, 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::routeProbes <= 66);
    Shutdown(session);
  }
  void Nested(WebElementContext &context)
  {
    webtest::clickProbe = 0;
    LOKA_VERIFY(context.controller().borrowPhase().open());
    LOKA_VERIFY(current->click(eventToken, 2) == WebSession::NESTED);
    LOKA_VERIFY(context.controller().borrowPhase().open());
    ++nestedCalls;
  }
  void CompletingProbe(const char *call, uint32_t)
  {
    if (std::strcmp(call, "text") != 0)
      return;
    const unsigned before = webtest::fixture->bodyCalls;
    const WebSession::Ingress result = current->click(eventToken, 3);
    LOKA_VERIFY(webtest::fixture->bodyCalls == before);
    LOKA_VERIFY(result == WebSession::REFUSED_COMPLETING);
    if (!completingCalls)
    {
      const unsigned retry = webtest::task(RETRY);
      LOKA_VERIFY(retry);
      webtest::fire(retry, 3);
      LOKA_VERIFY(webtest::task(RETRY) && webtest::task(RETRY) != retry);
    }
    ++completingCalls;
  }
  void ReentryTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    current = &session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    eventToken = webtest::token(BUTTON);
    nestedCalls = completingCalls = 0;
    const unsigned tails = webtest::tails;
    webtest::clickProbe = &Nested;
    session.armMeasurementRetry();
    webtest::probe = &CompletingProbe;
    LOKA_VERIFY(session.click(eventToken, 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(nestedCalls == 1 && completingCalls > 0 && webtest::tails == tails + 1);
    webtest::probe = 0;
    Shutdown(session);
    LOKA_VERIFY(!webtest::task(RETRY));
  }
  void DisposeInInput(WebElementContext &context)
  {
    webtest::clickProbe = 0;
    current->dispose();
    // Load-bearing lifetime pin: synchronous shutdown leaves this receiver freed.
    LOKA_VERIFY(context.owner()->lifecycleFact() != loka::app::scene::NODE_FACT_RETIRED);
    LOKA_VERIFY(context.controller().borrowPhase().open());
    LOKA_VERIFY(!Access::disposed(*current));
  }
  void DisposeProbe(const char *, uint32_t)
  {
    webtest::probe = 0;
    current->dispose();
  }
  void BootstrapProbe(const char *call, uint32_t token)
  {
    if (std::strcmp(call, "create") == 0)
      LOKA_VERIFY(current->click(token, 0) == WebSession::REFUSED_BOOTSTRAP);
  }
  void DisposeTest()
  {
    for (unsigned location = 0; location < 4; ++location)
    {
      webtest::Fixture fixture;
      Reset(fixture);
      WebSession session;
      current = &session;
      webtest::probe = location == 0 ? &DisposeProbe : &BootstrapProbe;
      LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
      webtest::probe = 0;
      if (location == 1)
      {
        webtest::clickProbe = &DisposeInInput;
        session.click(webtest::token(BUTTON), 1);
      }
      if (location == 2)
      {
        webtest::probe = &DisposeProbe;
        session.click(webtest::token(BUTTON), 1);
      }
      LOKA_VERIFY(!Access::disposed(session));
      webtest::probe = 0;
      Shutdown(session);
    }
  }
  struct Document : loka::app::DocumentFacts
  {
    explicit Document(unsigned n = 0)
        : value(n)
    {
    }
    unsigned value;
  };
  class RosterConfig : public AppConfigurable
  {
  public:
    loka::app::DocumentRoster<Document, 16> roster;
    unsigned limit;
    bool decline;
    explicit RosterConfig(PlatformContext *p)
        : AppConfigurable(p),
          limit(11),
          decline(false)
    {
      this->roster.open(Document());
      this->roster.closeAsked().deferBind(&RosterConfig::Asked, this);
    }
    virtual ~RosterConfig()
    {
      this->roster.closeAsked().deferUnbind(&RosterConfig::Asked, this);
    }
    virtual void compose(AppComposition &c)
    {
      c << loka::app::DocumentWindows(this->roster, &RosterConfig::MakeWindow, this);
    }
    virtual loka::app::IdlePolicy idlePolicy() const
    {
      return webtest::fixture->policy;
    }
    static WindowProps MakeWindow(loka::core::ItemId, const Document &document, void *data)
    {
      RosterConfig &self = *static_cast<RosterConfig *>(data);
      if (document.value < self.limit)
        self.roster.open(Document(document.value + 1));
      return WindowProps()
          .size(320, 200)
          .contentMargin(document.value == 0 ? loka::app::layout::LayoutGap() : loka::app::layout::LayoutGap::of(23))
          .scene(loka::app::scene::Boundary<webtest::Counter>());
    }
    static void Asked(void *data)
    {
      RosterConfig &self = *static_cast<RosterConfig *>(data);
      const loka::app::CloseAsk ask = self.roster.closeAsked().get();
      if (ask.id.isNone())
        return;
      if (self.decline)
        self.roster.declineClose(ask);
      else
        self.roster.close(ask.id);
    }
  };
  RosterConfig *rosterConfig = 0;
  AppConfigurable *CreateRoster(PlatformContext *p)
  {
    rosterConfig = new RosterConfig(p);
    return rosterConfig;
  }
  void DisposeInputOnlyTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    current = &session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    webtest::clickProbe = &DisposeInInput;
    session.click(webtest::token(BUTTON), 1);
    Shutdown(session);
  }
  void RequestOneContinuation()
  {
    webtest::tailProbe = 0;
    current->routes().find(webtest::token(ROOT))->root->requestSceneRelayout();
  }
  void ContinuationTest()
  {
    for (unsigned order = 0; order < 2; ++order)
    {
      webtest::Fixture fixture;
      fixture.policy = loka::app::IdlePolicy::everyTick();
      Reset(fixture);
      WebSession session;
      LOKA_VERIFY(session.start(&CreateRoster, 0) == WebSession::STARTED);
      LOKA_VERIFY(webtest::inheritedTails == 0);
      LOKA_VERIFY(webtest::tails == 5);
      LOKA_VERIFY(webtest::task(IMMEDIATE) != 0 && webtest::task(FRAME) != 0);
      if (order == 0)
        session.click(webtest::token(BUTTON), 1);
      else
        webtest::fire(webtest::task(IMMEDIATE), 1);
      LOKA_VERIFY(webtest::tails == 6);
      Shutdown(session);
    }

    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    current = &session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const unsigned before = webtest::tails;
    {
      loka::core::Operation outer;
      webtest::tailProbe = &RequestOneContinuation;
      session.wake(IMMEDIATE, 1);
      LOKA_VERIFY(webtest::tails == before + 2 && webtest::inheritedTails == 2);
    }
    Shutdown(session);
  }
  void QuitTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&CreateRoster, 0) == WebSession::STARTED);
    session.wake(IMMEDIATE, 1);
    rosterConfig->decline = true;
    LOKA_VERIFY(session.requestQuit(2) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::task(SHUTDOWN) == 0 && !Access::disposed(session));
    LOKA_VERIFY(session.click(webtest::token(BUTTON), 3) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::task(SHUTDOWN) == 0 && webtest::completed == 0);
    rosterConfig->decline = false;
    LOKA_VERIFY(session.requestQuit(4) == WebSession::ACCEPTED);
    for (unsigned i = 0; i < 20 && !webtest::task(SHUTDOWN); ++i)
      session.wake(IMMEDIATE, 5 + i);
    LOKA_VERIFY(webtest::task(SHUTDOWN) != 0);
    webtest::fire(webtest::task(SHUTDOWN), 30);
    LOKA_VERIFY(Access::disposed(session) && webtest::resources.empty() && webtest::completed == 1);
  }
  void BootstrapRetryProbe(const char *call, uint32_t handle)
  {
    if (std::strcmp(call, "arm") == 0 && webtest::tasks[handle].kind == RETRY)
      LOKA_VERIFY(current->wake(RETRY, 0) == WebSession::REFUSED_BOOTSTRAP);
  }
  void MeasurementRetryTest()
  {
    webtest::Fixture fixture;
    fixture.roots = 2;
    Reset(fixture);
    WebSession session;
    webtest::failMeasure = -1;
    current = &session;
    webtest::probe = &BootstrapRetryProbe;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    webtest::probe = 0;
    LOKA_VERIFY(!webtest::task(IMMEDIATE));
    const unsigned retry = webtest::task(RETRY);
    LOKA_VERIFY(retry && webtest::tasks.size() == 1 && webtest::tasks[retry].ms == 500);
    fixture.policy = loka::app::IdlePolicy::everyTick();
    session.wake(IMMEDIATE, 1);
    fixture.policy = loka::app::IdlePolicy::interval(1);
    session.wake(IMMEDIATE, 2);
    fixture.policy = loka::app::IdlePolicy::none();
    session.wake(IMMEDIATE, 3);
    LOKA_VERIFY(webtest::task(RETRY) == retry);
    webtest::failMeasure = 0;
    const unsigned measures = webtest::measureCalls;
    session.wake(RETRY, 4);
    LOKA_VERIFY(webtest::measureCalls == measures && webtest::task(RETRY) == retry);
    webtest::fire(retry, 500);
    unsigned texts = 0;
    for (std::map<uint32_t, webtest::Resource>::const_iterator it = webtest::resources.begin();
         it != webtest::resources.end();
         ++it)
      if (it->second.kind == TEXT)
      {
        LOKA_VERIFY(it->second.text == "Count: 0");
        ++texts;
      }
    LOKA_VERIFY(texts == fixture.roots && !webtest::task(RETRY));
    const unsigned tails = webtest::tails;
    webtest::fire(retry, 501);
    LOKA_VERIFY(webtest::tails == tails);
    Shutdown(session);
  }
  void IdleTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    LOKA_VERIFY(webtest::tasks.empty());
    fixture.policy = loka::app::IdlePolicy::everyTick();
    session.wake(IMMEDIATE, 0);
    const unsigned first = webtest::task(FRAME);
    session.click(webtest::token(BUTTON), 4);
    session.click(webtest::token(BUTTON), 9);
    LOKA_VERIFY(fixture.idleCalls == 0);
    webtest::fire(first, 16);
    LOKA_VERIFY(fixture.idleCalls == 1 && std::fabs(fixture.idleElapsed - 0.016) < 0.000001);
    const unsigned second = webtest::task(FRAME);
    LOKA_VERIFY(second != 0 && second != first);
    const unsigned tails = webtest::tails;
    webtest::fire(first, 17);
    LOKA_VERIFY(webtest::tails == tails);
    fixture.policy = loka::app::IdlePolicy::interval(0.1);
    session.wake(IMMEDIATE, 16);
    webtest::fire(second, 17);
    LOKA_VERIFY(fixture.idleCalls == 1);
    webtest::fire(webtest::task(TIMEOUT), 50);
    LOKA_VERIFY(fixture.idleCalls == 1);
    webtest::fire(webtest::task(TIMEOUT), 116);
    LOKA_VERIFY(fixture.idleCalls == 2);
    LOKA_VERIFY(std::fabs(webtest::tasks[webtest::task(TIMEOUT)].ms - 100) < 0.000001);
    webtest::fire(webtest::task(TIMEOUT), 216);
    LOKA_VERIFY(fixture.idleCalls == 3);
    fixture.policy = loka::app::IdlePolicy::none();
    session.wake(IMMEDIATE, 217);
    LOKA_VERIFY(webtest::task(TIMEOUT) == 0 && webtest::task(FRAME) == 0);
    Shutdown(session);
  }
  AppConfigurable *RefuseConfig(PlatformContext *)
  {
    return 0;
  }
  void TextProtocolRefusalTest()
  {
#ifdef NDEBUG
    webtest::Fixture fixture;
    Reset(fixture);
    webtest::failTextStyle = 1000;
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t text = webtest::token(TEXT);
    LOKA_VERIFY(text != 0 && webtest::resources[text].text.empty());
    LOKA_VERIFY(webtest::failTextStyle < 1000);
    webtest::failTextStyle = 0;
    LOKA_VERIFY(session.click(webtest::token(BUTTON), 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(webtest::resources[text].text == "Count: 1");
    Shutdown(session);
#else
    std::puts("[skip] protocol refusal render: requires NDEBUG; debug intentionally asserts");
#endif
  }
  void TextDescriptorTest()
  {
    using namespace loka::app;
    const WebTextDescriptor absent((TextStyle()));
    const int *words = absent.data();
    LOKA_VERIFY(absent.count() == 9);
    LOKA_VERIFY(words[0] == 2 && words[1] == 9 && words[2] == 0 && words[3] == 0);
    LOKA_VERIFY(words[4] == -1 && words[5] == -1 && words[6] == 0 && words[7] == -1 && words[8] == 0);
    const WebTextDescriptor role(SmallLabel + Bold + Italic + Monospace + Underline + Red);
    words = role.data();
    LOKA_VERIFY(words[2] == 2 && words[3] == TEXT_SIZE_ROLE_SMALL_LABEL);
    LOKA_VERIFY(words[4] == 1 && words[5] == 1 && words[6] == TEXT_FAMILY_MONOSPACE);
    LOKA_VERIFY(words[7] == 1 && words[8] == TEXT_COLOR_RED);
    const int points[] = {-32768, 0, 32767};
    for (unsigned i = 0; i < sizeof(points) / sizeof(points[0]); ++i)
    {
      const WebTextDescriptor value(TextStyle(TextSizeValue::points(points[i])).italic(false).underline(false));
      LOKA_VERIFY(value.data()[2] == 1 && value.data()[3] == points[i]);
      LOKA_VERIFY(value.data()[5] == 0 && value.data()[7] == 0);
    }
    LOKA_VERIFY(!web_text_admit(kWebTextWireFingerprint ^ 1UL, WEB_TEXT_FIELD_COUNT));
    LOKA_VERIFY(!web_text_admit(kWebTextWireFingerprint, WEB_TEXT_FIELD_COUNT + 1));
  }
  AppConfigurable *UnexpectedConfig(PlatformContext *)
  {
    LOKA_VERIFY(false && "admission must precede Config construction");
    return 0;
  }
  loka::app::layout::LayoutGap marginInput;
  class MarginBody : public loka::app::scene::BoundaryNodeFor<MarginBody>
  {
  public:
    loka::app::scene::NodeState<loka::core::Frame> viewport;
    static MarginBody *current;
    explicit MarginBody(const loka::app::scene::BoundaryPropsFor<MarginBody> &props)
        : loka::app::scene::BoundaryNodeFor<MarginBody>(props)
    {
      current = this;
      this->state(this->viewport, loka::core::Frame());
    }
    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      c.declare(ScrollView(this->viewport)
                << (Box().width(webtest::gutterVertical ? 200 : 210).height(150) << Text("local")));
    }
  };
  MarginBody *MarginBody::current = 0;
  class MarginConfig : public AppConfigurable
  {
  public:
    explicit MarginConfig(PlatformContext *platform)
        : AppConfigurable(platform)
    {
    }
    virtual void compose(AppComposition &c)
    {
      c << WindowDef(
          WindowProps().size(220, 120).contentMargin(marginInput).scene(loka::app::scene::Boundary<MarginBody>()));
    }
  };
  AppConfigurable *CreateMargin(PlatformContext *platform)
  {
    return new MarginConfig(platform);
  }
  void VerifyOffer(WebWindow &window, int margin, int width, int height)
  {
    const loka::app::scene::LayoutState &offer = Access::rootOffer(*window.controller());
    LOKA_VERIFY(offer.x == margin && offer.y == margin);
    LOKA_VERIFY(offer.width == (width < 2 * margin ? 0 : width - 2 * margin));
    LOKA_VERIFY(offer.height == (height < 2 * margin ? 0 : height - 2 * margin));
    LOKA_VERIFY(window.nativeFrame().get() == loka::core::Frame(0, 0, width, height));
  }
  void RootMarginTest()
  {
    const int defaults[] = {9, 10, 16, 12};
    for (int skin = 0; skin < 4; ++skin)
      for (int explicitValue = 0; explicitValue < 3; ++explicitValue)
        for (int gutter = 0; gutter < 2; ++gutter)
        {
          webtest::Fixture fixture;
          Reset(fixture);
          webtest::skinSelection = skin;
          webtest::gutterVertical = gutter ? 15 : 0;
          webtest::gutterHorizontal = gutter ? 12 : 0;
          marginInput = explicitValue == 0 ? loka::app::layout::LayoutGap()
                                           : loka::app::layout::LayoutGap::of(explicitValue == 1 ? 0 : 23);
          const int margin = explicitValue == 0 ? defaults[skin] : explicitValue == 1 ? 0 : 23;
          WebSession session;
          LOKA_VERIFY(session.start(&CreateMargin, 0) == WebSession::STARTED);
          const uint32_t root = webtest::token(ROOT);
          WebWindow &window = *session.routes().find(root)->root;
          VerifyOffer(window, margin, 220, 120);
          const webtest::Resource &scroll = webtest::resources[webtest::token(SCROLL)];
          const int seatWidth = 220 - 2 * margin, seatHeight = 120 - 2 * margin;
          const int viewportWidth = seatWidth - webtest::gutterVertical;
          const int contentWidth = gutter ? 200 : 210;
          const bool horizontal = contentWidth > viewportWidth;
          LOKA_VERIFY(scroll.x == margin && scroll.y == margin && scroll.width == seatWidth
                      && scroll.height == seatHeight);
          LOKA_VERIFY(scroll.documentWidth == (viewportWidth > contentWidth ? viewportWidth : contentWidth)
                      && scroll.extent == 150);
          LOKA_VERIFY(
              MarginBody::current->viewport.get()
              == loka::core::Frame(0, 0, viewportWidth, seatHeight - (horizontal ? webtest::gutterHorizontal : 0)));
          const webtest::Resource &text = webtest::resources[webtest::token(TEXT)];
          LOKA_VERIFY(text.x == 0 && text.y == 0 && text.parent == webtest::token(SCROLL));
          LOKA_VERIFY(session.scroll(webtest::token(SCROLL), 999, 999, 1) == WebSession::ACCEPTED);
          LOKA_VERIFY(scroll.originX == scroll.documentWidth - viewportWidth);
          LOKA_VERIFY(scroll.originY == 150 - MarginBody::current->viewport.get().height);
          LOKA_VERIFY(session.resize(root, 173, 91, 2) == WebSession::ACCEPTED);
          VerifyOffer(window, margin, 173, 91);
          WebScenePlatformController *controller = window.controller();
          {
            loka::core::Operation turn;
            LOKA_VERIFY(window.sceneManager()->requestReplacement(
                new loka::app::scene::Scene(loka::app::scene::Boundary<MarginBody>().clone())));
          }
          session.wake(IMMEDIATE, 3);
          LOKA_VERIFY(window.controller() == controller);
          VerifyOffer(window, margin, 173, 91);
          LOKA_VERIFY(webtest::resources[webtest::token(SCROLL)].height == 91 - 2 * margin);
          LOKA_VERIFY(session.resize(root, 7, 11, 4) == WebSession::ACCEPTED);
          VerifyOffer(window, margin, 7, 11);
          Shutdown(session);
        }
    std::puts(
        "RootMargin defaults/zero/23, axes/gutters/local projection, resize/replacement/clamp/nativeFrame passed");
  }
  void SkinStartTest()
  {
    webtest::Fixture fixture;
    for (int invalid = 0; invalid != 2; ++invalid)
    {
      Reset(fixture);
      webtest::skinSelection = invalid ? WEB_SKIN_COUNT : -1;
      WebSession session;
      LOKA_VERIFY(session.spacing().verticalGap() == 12);
      LOKA_VERIFY(session.start(&UnexpectedConfig, 0) == WebSession::FAILED);
      LOKA_VERIFY(webtest::skinPulls == 1 && webtest::resources.empty() && Access::routesEmpty(session));
      LOKA_VERIFY(webtest::textService);
      LOKA_VERIFY(session.click(1, 0) == WebSession::REFUSED_CLOSED);
      LOKA_VERIFY(session.start(&UnexpectedConfig, 1) == WebSession::FAILED);
      Shutdown(session);
      LOKA_VERIFY(webtest::completed == 1 && Access::disposed(session) && !webtest::textService);
    }
    for (int admission = 0; admission != 2; ++admission)
    {
      Reset(fixture);
      webtest::geometryMeasurable = admission != 0;
      webtest::failTextAdmit = admission;
      WebSession session;
      LOKA_VERIFY(session.start(&UnexpectedConfig, 0) == WebSession::FAILED);
      LOKA_VERIFY(webtest::skinPulls == 0);
      Shutdown(session);
    }
    Reset(fixture);
    webtest::skinSelection = 2;
    WebSession selected;
    LOKA_VERIFY(selected.start(&CreateRoster, 0) == WebSession::STARTED);
    const unsigned initialRoots = static_cast<unsigned>(fixture.nodes.size());
    webtest::skinSelection = 3;
    selected.wake(IMMEDIATE, 1);
    LOKA_VERIFY(fixture.nodes.size() > initialRoots && webtest::skinPulls == 1);
    unsigned roots = 0;
    for (std::map<uint32_t, webtest::Resource>::const_iterator i = webtest::resources.begin();
         i != webtest::resources.end();
         ++i)
    {
      if (i->second.kind != ROOT)
        continue;
      ++roots;
      WebWindow *window = selected.routes().find(i->first)->root;
      LOKA_VERIFY(&window->controller()->spacing() == &selected.spacing());
      LOKA_VERIFY(window->controller()->spacing().standardWindowMargin() == 16);
      VerifyOffer(*window, roots == 1 ? 16 : 23, 320, 200);
    }
    LOKA_VERIFY(roots > 1);
    Shutdown(selected);
    std::puts("SkinStart signed bounds/admission ordering/completion passed");
  }
  void BootstrapTest()
  {
    webtest::Fixture fixture;
    fixture.roots = 0;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::WINDOWLESS);
    LOKA_VERIFY(!Access::regime(session));
    LOKA_VERIFY(session.click(1, 0) == WebSession::REFUSED_CLOSED);
    Shutdown(session);
    Reset(fixture);
    webtest::failTextAdmit = 1;
    WebSession refused;
    LOKA_VERIFY(refused.start(&UnexpectedConfig, 0) == WebSession::FAILED);
    LOKA_VERIFY(webtest::resources.empty());
    for (unsigned i = 0; i < webtest::calls.size(); ++i)
      LOKA_VERIFY(webtest::calls[i].find("create:") != 0);
    LOKA_VERIFY(refused.click(1, 0) == WebSession::REFUSED_CLOSED);
    LOKA_VERIFY(!Access::regime(refused));
    Shutdown(refused);
    LOKA_VERIFY(webtest::completed == 1);
    WebSession failed;
    LOKA_VERIFY(failed.start(&RefuseConfig, 0) == WebSession::FAILED);
    Shutdown(failed);
    LOKA_VERIFY(failed.start(&webtest::CreateCounter, 1) == WebSession::FAILED);
  }
  void OldModuleTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession oldSession;
    LOKA_VERIFY(oldSession.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t oldButton = webtest::token(BUTTON);
    oldSession.dispose();
    const webtest::Task callback = webtest::tasks[webtest::task(SHUTDOWN)];
    Shutdown(oldSession);
    WebSession newSession;
    LOKA_VERIFY(newSession.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    LOKA_VERIFY(webtest::token(BUTTON) == oldButton);
    LOKA_VERIFY(oldSession.click(oldButton, 1) == WebSession::REFUSED_CLOSED);
    callback.callback(callback.session, 1, callback.kind, 1);
    LOKA_VERIFY(newSession.click(oldButton, 2) == WebSession::ACCEPTED);
    Shutdown(newSession);
  }
  unsigned closeTail = 0;
  uint32_t closingRoot = 0;
  void CloseProbe(const char *call, uint32_t token)
  {
    if (std::strcmp(call, "text") == 0 && closingRoot)
    {
      WebWindow *window = current->routes().find(closingRoot)->root;
      Access::close(*current, window);
    }
    if (std::strcmp(call, "release") == 0 && token == closingRoot)
      LOKA_VERIFY(webtest::tails == closeTail + 1);
  }
  void CloseDuringTailTest()
  {
    webtest::Fixture fixture;
    fixture.roots = 2;
    Reset(fixture);
    WebSession session;
    current = &session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    closingRoot = webtest::token(ROOT);
    closeTail = webtest::tails;
    const uint32_t button = webtest::token(BUTTON);
    webtest::probe = &CloseProbe;
    LOKA_VERIFY(session.click(button, 1) == WebSession::ACCEPTED);
    webtest::probe = 0;
    LOKA_VERIFY(webtest::tails == closeTail + 2);
    LOKA_VERIFY(session.resize(closingRoot, 10, 10, 2) == WebSession::REFUSED_TOKEN);
    LOKA_VERIFY(session.click(button, 2) == WebSession::REFUSED_TOKEN);
    closingRoot = 0;
    Shutdown(session);
  }
  void RootVisibilityTest()
  {
    webtest::Fixture fixture;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    const uint32_t root = webtest::token(ROOT), button = webtest::token(BUTTON);
    WebWindow *window = session.routes().find(root)->root;
    {
      loka::core::Operation turn;
      loka::core::StateTrackerGuard guard(window->getTracker());
      window->visibilityState().set(false);
    }
    webtest::failHidden = 100;
    session.wake(IMMEDIATE, 1);
    LOKA_VERIFY(!webtest::resources[root].hidden);
    LOKA_VERIFY(session.click(button, 2) == WebSession::REFUSED_TOKEN);
    webtest::failHidden = 0;
    session.wake(IMMEDIATE, 3);
    LOKA_VERIFY(webtest::resources[root].hidden);
    {
      loka::core::Operation turn;
      loka::core::StateTrackerGuard guard(window->getTracker());
      window->visibilityState().set(true);
    }
    session.wake(IMMEDIATE, 4);
    LOKA_VERIFY(!webtest::resources[root].hidden && webtest::token(ROOT) == root);
    LOKA_VERIFY(session.click(button, 5) == WebSession::ACCEPTED);
    Shutdown(session);
  }
  void TwoRootTest()
  {
    webtest::Fixture fixture;
    fixture.roots = 2;
    Reset(fixture);
    WebSession session;
    LOKA_VERIFY(session.start(&webtest::CreateCounter, 0) == WebSession::STARTED);
    std::vector<uint32_t> roots;
    for (std::map<uint32_t, webtest::Resource>::iterator i = webtest::resources.begin(); i != webtest::resources.end();
         ++i)
      if (i->second.kind == ROOT)
        roots.push_back(i->first);
    LOKA_VERIFY(roots.size() == 2);
    LOKA_VERIFY(session.resize(roots[0], 201, 101, 1) == WebSession::ACCEPTED);
    LOKA_VERIFY(session.resize(roots[1], 302, 202, 2) == WebSession::ACCEPTED);
    LOKA_VERIFY(session.routes().find(roots[0])->root->nativeFrame().get().width == 201);
    LOKA_VERIFY(session.routes().find(roots[1])->root->nativeFrame().get().width == 302);
    {
      loka::core::Operation turn;
      Access::close(session, session.routes().find(roots[0])->root);
    }
    LOKA_VERIFY(session.resize(roots[0], 10, 10, 3) == WebSession::REFUSED_TOKEN);
    session.wake(IMMEDIATE, 3);
    LOKA_VERIFY(!session.routes().find(roots[0]));
    LOKA_VERIFY(session.resize(roots[1], 300, 200, 4) == WebSession::ACCEPTED);
    Shutdown(session);
    LOKA_VERIFY(session.resize(roots[0], 10, 10, 3) == WebSession::REFUSED_CLOSED);
  }
} // namespace
void WebAttributedDOMTests();
void WebAttributedDOMProtocolDeath();
void WebAttributedBuildTests();
void WebAttributedProtocolDeath(bool advance);
void WebTextProjectionTests();
void WebStackLayoutTests();
void WebGridLayoutTests();
void WebTextProtocolDeath();
void WebStackProtocolDeath();
void WebNaturalProtocolDeath();
void WebCardFrameTests();
void WebRectSurfaceTests();
void WebImageTests();
void WebPopupTests();
void WebCellTests();
void WebCellProtocolDeath();
int main(int argc, char **argv)
{
  if (argc > 1 && std::strcmp(argv[1], "attributed-dom-protocol-death") == 0)
  {
    WebAttributedDOMProtocolDeath();
    return 0;
  }
  if (argc > 1 && std::strcmp(argv[1], "attributed-dom-only") == 0)
  {
    WebAttributedDOMTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "attributed-only") == 0)
  {
    WebAttributedBuildTests();
    return 0;
  }
  if (argc == 2
      && (std::strcmp(argv[1], "attributed-protocol-death") == 0
          || std::strcmp(argv[1], "attributed-advance-protocol-death") == 0))
  {
    WebAttributedProtocolDeath(std::strcmp(argv[1], "attributed-advance-protocol-death") == 0);
    return 0;
  }

  if (argc == 2 && std::strcmp(argv[1], "natural-protocol-death") == 0)
  {
    WebNaturalProtocolDeath();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "cell-protocol-death") == 0)
  {
    WebCellProtocolDeath();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "card-frame-only") == 0)
  {
    WebCardFrameTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "rect-surface-only") == 0)
  {
    WebRectSurfaceTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "popup-only") == 0)
  {
    WebPopupTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "cell-only") == 0)
  {
    WebCellTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "grid-only") == 0)
  {
    WebGridLayoutTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "stack-only") == 0)
  {
    WebStackLayoutTests();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "stack-protocol-death") == 0)
  {
    WebStackProtocolDeath();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "scroll-only") == 0)
  {
    RefusedViewportScrollTest();
    ScrollTest();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "text-protocol-death") == 0)
  {
    WebTextProtocolDeath();
    return 0;
  }
  if (argc == 2 && std::strcmp(argv[1], "dispose-input") == 0)
  {
    DisposeInputOnlyTest();
    return 0;
  }
#define RUN(name)                                                                                                      \
  do                                                                                                                   \
  {                                                                                                                    \
    std::printf("%s\n", #name);                                                                                        \
    std::fflush(stdout);                                                                                               \
    name();                                                                                                            \
  } while (0)
  RUN(PreviewWindowSceneTest);
  RUN(MeasurementRetryTest);
  RUN(RootMarginTest);
  RUN(WebCardFrameTests);
  RUN(WebRectSurfaceTests);
  RUN(WebImageTests);
  RUN(WebPopupTests);
  RUN(WebCellTests);
  RUN(WebGridLayoutTests);
  RUN(WebStackLayoutTests);
  RUN(WebTextProjectionTests);
  RUN(WebAttributedDOMTests);
  RUN(WebAttributedBuildTests);
  RUN(CounterTest);
  RUN(RefusedViewportScrollTest);
  RUN(ScrollTest);
  RUN(ParkTest);
  RUN(RetirementTest);
  RUN(SeatsTest);
  RUN(ResourceTest);
  RUN(RefusalTest);
  RUN(RouteBoundTest);
  RUN(DeepRouteTest);
  RUN(ReentryTest);
  RUN(DisposeTest);
  RUN(ContinuationTest);
  RUN(QuitTest);
  RUN(IdleTest);
  RUN(TextProtocolRefusalTest);
  RUN(TextDescriptorTest);
  RUN(SkinStartTest);
  RUN(BootstrapTest);
  RUN(OldModuleTest);
  RUN(CloseDuringTailTest);
  RUN(RootVisibilityTest);
  RUN(TwoRootTest);
#undef RUN
  std::puts("35 Web test groups passed");
  return 0;
}
