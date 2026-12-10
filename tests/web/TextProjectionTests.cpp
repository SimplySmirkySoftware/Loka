#include "WebTextLayout.hpp"
#include "WebSession.hpp"
#include "WebScenePlatformController.hpp"
#include "FakeBoundary.hpp"
#include "WebTestAccess.hpp"
#include "support/TestVerify.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "platform/String.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <climits>
#include <cstring>
#include <cstdio>
#include <new>
#include <sstream>
using namespace loka::app;
using namespace loka::app::scene;
namespace
{
  class Rig
  {
  public:
    WebSession session;
    WebElement root;
    WebScenePlatformController *controller;
    TextNode node;
    LayoutState state;
    Rig()
        : controller(0),
          node(Text("old").props)
    {
      webtest::reset();
      int width = 320, height = 200;
      LOKA_VERIFY(this->root.create(this->session.routes(), this->session.tokens(), loka::web::ROOT, 0, width, height));
      this->controller = new WebScenePlatformController(this->session, this->root.token(), width, height, 0);
      this->node.setPropsTypeId(TextProps::staticTypeId());
      this->state.width = 100;
      LOKA_VERIFY(this->controller->prepareProjectedLayout(&this->node, this->state));
    }
    ~Rig()
    {
      LifecycleFactTestAccess::MarkSubtreeRetired(&this->node);
      this->node.setContext(0);
      delete this->controller;
      WebResource *row = this->root.revoke(this->session.routes());
      LOKA_VERIFY(web_release(row->token) == loka::web::CONSUMED);
      delete row;
    }
    void visit()
    {
      WebElementContext *context = static_cast<WebElementContext *>(this->node.getContext());
      context->layout(this->controller, this->state);
      context->render(this->controller);
    }
    const std::string &text() const
    {
      return webtest::resources[webtest::token(loka::web::TEXT)].text;
    }
    void apply(const char *value, const TextStyle &style = TextStyle(), const BlockStyle &block = BlockStyle())
    {
      TextProps props(value);
      props.textStyle_ = style;
      props.blockStyle_ = block;
      LOKA_VERIFY(Text(props).applyPropsToNode(&this->node));
    }
  };

  class LiveText : public BoundaryNodeFor<LiveText>
  {
  public:
    NodeState<loka::core::String> first, second, sibling;
    explicit LiveText(const BoundaryPropsFor<LiveText> &p)
        : BoundaryNodeFor<LiveText>(p)
    {
      this->state(this->first, loka::core::String::Literal("live"));
      this->state(this->second, loka::core::String::Literal("live"));
      this->state(this->sibling, loka::core::String::Literal("sibling"));
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(VStack() << Text(this->first.state()) << Text(this->sibling.state()));
    }
  };
  void SceneRouting()
  {
    using loka::dsl::testing::SceneTestAccess;
    webtest::reset();
    WebSession session;
    WebElement root;
    int width = 320, height = 200;
    LOKA_VERIFY(root.create(session.routes(), session.tokens(), loka::web::ROOT, 0, width, height));
    {
      WebScenePlatformController controller(session, root.token(), width, height, 0);
      Scene scene((Boundary<LiveText>()));
      LOKA_VERIFY(scene.mount(&controller));
      SceneTestAccess::updateAttached(scene, true);
      scene.flushInvalidation();
      LiveText *boundary = static_cast<LiveText *>(SceneTestAccess::rootBoundary(scene));
      Node *text = 0;
      // The scene's own declaration tree, inspected only by this test.
      Node *column = boundary->asNestable()->childrenHead();
      text = column->asNestable()->childrenHead();
      unsigned builds = webtest::textBuilds;
      LOKA_VERIFY(Text(boundary->second.state()).applyPropsToNode(text));
      boundary->markViewDirty(NODE_DIRTY_PROPS);
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds); // New handle, equal normalized value.
      {
        loka::core::Operation turn;
        boundary->first.set(loka::core::String::Literal("ignored"));
      }
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds);
      {
        loka::core::Operation turn;
        boundary->second.set(loka::core::String::Literal("changed"));
      }
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1); // NONE still layouts through Web onChange.
      {
        loka::core::Operation turn;
        boundary->second.set(loka::core::String(std::string(2048, 'a')));
      }
      scene.flushInvalidation();
      builds = webtest::textBuilds;
      webtest::textScans = 0;
      {
        loka::core::Operation turn;
        boundary->sibling.set(loka::core::String::Literal("other"));
      }
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1 && webtest::textScans == 2);
      // One comparison for the unchanged large text; sibling comparison misses and builds.
      builds = webtest::textBuilds;
      LOKA_VERIFY(Text(boundary->first.state()).applyPropsToNode(text));
      boundary->markViewDirty(NODE_DIRTY_PROPS);
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1);
      LOKA_VERIFY(Text(boundary->second.state()).applyPropsToNode(text));
      boundary->markViewDirty(NODE_DIRTY_PROPS);
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 2);
      webtest::failMeasure = -1;
      {
        loka::core::Operation turn;
        boundary->second.set(loka::core::String::Literal("refused"));
      }
      builds = webtest::textBuilds;
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1);
      builds = webtest::textBuilds;
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds && webtest::task(loka::web::RETRY));
      webtest::failMeasure = 0;
      controller.requestRelayout();
      scene.flushInvalidation();
#ifdef NDEBUG
      webtest::measureStatus = WEB_MEASURE_PROTOCOL;
      webtest::failMeasure = 1;
      {
        loka::core::Operation turn;
        boundary->second.set(loka::core::String::Literal("protocol"));
      }
      builds = webtest::textBuilds;
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1 && !scene.hasPendingInvalidation());
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 1);
      {
        loka::core::Operation turn;
        boundary->second.set(loka::core::String::Literal("recovery"));
      }
      scene.flushInvalidation();
      LOKA_VERIFY(webtest::textBuilds == builds + 2);
      webtest::measureStatus = WEB_MEASURE_REFUSED;
#endif
      SceneTestAccess::unmount(scene);
      controller.destroy();
    }
    WebResource *row = root.revoke(session.routes());
    LOKA_VERIFY(web_release(row->token) == loka::web::CONSUMED);
    delete row;
  }
  void Normalization()
  {
    const char *inputs[] = {"a\r\nb",
                            "a\rb",
                            "a\tb",
                            "a\fb",
                            "a\0b",
                            "\x80\x80"
                            "a",
                            "\xc0\x80",
                            "\xed\xa0\x80",
                            "\xe3\x81"
                            "a",
                            "\xe3\x81",
                            "a\xe3\x81\x82\xf0\x9f\x98\x80"
                            "b"};
    const unsigned sizes[] = {4, 3, 3, 3, 3, 3, 2, 3, 3, 2, 9};
    const char *expected[] = {"a\nb",
                              "a\nb",
                              "a b",
                              "a b",
                              "a\xef\xbf\xbd"
                              "b",
                              "\xef\xbf\xbd\xef\xbf\xbd"
                              "a",
                              "\xef\xbf\xbd\xef\xbf\xbd",
                              "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd",
                              "\xef\xbf\xbd"
                              "a",
                              "\xef\xbf\xbd",
                              "a\xe3\x81\x82\xf0\x9f\x98\x80"
                              "b"};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
    {
      const loka::core::String value = loka::core::String::Utf8(inputs[i], sizes[i]);
      WebTextSnapshot *built = 0;
      LOKA_VERIFY(WebTextLayout::build(value, WebTextConstraint(16, BlockStyle(), 100), false, built)
                  == WEB_MEASURE_OK);
      WebTextSlot slot;
      slot.replace(built);
      LOKA_VERIFY(std::string(built->prepared(), built->preparedLength()) == expected[i]);
      bool equal = false;
      LOKA_VERIFY(built->matches(value, false, equal) == WEB_MEASURE_OK && equal);
    }
    const loka::core::String value = loka::core::String::Literal("a\xe3\x81\x82"
                                                                 "b");
    WebTextSnapshot *built = 0;
    LOKA_VERIFY(WebTextLayout::build(value, WebTextConstraint(16, BlockStyle().wrap(TEXT_WRAP_CHAR), 7), false, built)
                == WEB_MEASURE_OK);
    WebTextSlot slot;
    slot.replace(built);
    LOKA_VERIFY(std::string(built->joined(), built->joinedLength()) == "a\n\xe3\x81\x82\nb");
  }
  void ReuseAndKeepLast()
  {
    Rig rig;
    rig.visit();
    LOKA_VERIFY(rig.text() == "old" && rig.state.height == 13);
    const unsigned builds = webtest::textBuilds;
    webtest::calls.clear();
    rig.visit();
    LOKA_VERIFY(webtest::textBuilds == builds && webtest::textScans == 1);
    LOKA_VERIFY(webtest::calls.size() == 6);
    LOKA_VERIFY(webtest::calls[1].find("projected:") == 0 && webtest::calls[2].find("style:") == 0
                && webtest::calls[3].find("line-height:") == 0 && webtest::calls[4].find("block:") == 0
                && webtest::calls[5].find("text:") == 0);
    rig.state.width = 90;
    rig.visit();
    LOKA_VERIFY(webtest::textBuilds == builds + 1);
    rig.apply("old", Red);
    rig.visit();
    LOKA_VERIFY(webtest::textBuilds == builds + 1);
    rig.apply("old", Blue + Underline);
    rig.visit();
    LOKA_VERIFY(webtest::textBuilds == builds + 1);
    bool blueUnderline = false;
    for (unsigned i = 0; i < webtest::calls.size(); ++i)
      if (webtest::calls[i].find(",1,7") != std::string::npos)
        blueUnderline = true;
    LOKA_VERIFY(blueUnderline);
    rig.apply("new\ntext", FontSize<24>() + Red, BlockStyle().align(TEXT_ALIGN_RIGHT));
    webtest::failMeasure = 1;
    webtest::calls.clear();
    rig.visit();
    LOKA_VERIFY(rig.text() == "old" && rig.state.height == 13 && webtest::task(loka::web::RETRY));
    bool oldFont = false, oldBlock = false;
    for (unsigned i = 0; i < webtest::calls.size(); ++i)
    {
      if (webtest::calls[i].find("=2,9,1,12,") != std::string::npos)
        oldFont = true;
      if (webtest::calls[i].find("block:") == 0 && webtest::calls[i].find("=0,0") != std::string::npos)
        oldBlock = true;
    }
    LOKA_VERIFY(oldFont && oldBlock);
    rig.visit();
    LOKA_VERIFY(rig.text() == "new\ntext" && rig.state.height == 26);
    rig.apply("a\nb", TextStyle(), BlockStyle().wrap(TEXT_WRAP_CHAR).truncation(TEXT_TRUNCATION_ELLIPSIS));
    rig.visit();
    LOKA_VERIFY(rig.text() == "a" && rig.state.height == 13);
    rig.apply("a\nb");
    rig.visit();
    LOKA_VERIFY(rig.text() == "a\nb" && rig.state.height == 26);
  }
  void ButtonFailureExits()
  {
    Rig rig;
    ButtonNode button(Button("old").props);
    button.setPropsTypeId(ButtonProps::staticTypeId());
    LOKA_VERIFY(rig.controller->prepareProjectedLayout(&button, rig.state));
    WebElementContext *context = static_cast<WebElementContext *>(button.getContext());
    const uint32_t token = webtest::token(loka::web::BUTTON);
    std::ostringstream hidden, visible;
    hidden << "projected:" << token << "=0";
    visible << "projected:" << token << "=1";
    for (int phase = 0; phase < 4; ++phase)
    {
#ifndef NDEBUG
      if (phase == 3)
        break;
#endif
      if (phase >= 2)
        LOKA_VERIFY(Button("new").applyPropsToNode(&button));
      webtest::failMeasure = phase == 1 ? 0 : 1;
      webtest::measureStatus = phase == 3 ? WEB_MEASURE_PROTOCOL : WEB_MEASURE_REFUSED;
      webtest::calls.clear();
      context->layout(rig.controller, rig.state);
      context->render(rig.controller);
      const bool empty = phase == 0;
      LOKA_VERIFY(webtest::resources[token].projected == !empty);
      LOKA_VERIFY(webtest::resources[token].height == (empty ? 0 : 23));
      LOKA_VERIFY(webtest::resources[token].text == (empty ? "" : "old"));
      bool wroteHidden = false, wroteVisible = false;
      for (unsigned i = 0; i < webtest::calls.size(); ++i)
      {
        wroteHidden = wroteHidden || webtest::calls[i] == hidden.str();
        wroteVisible = wroteVisible || webtest::calls[i] == visible.str();
      }
      LOKA_VERIFY(wroteHidden == empty && wroteVisible == !empty);
    }
    webtest::measureStatus = WEB_MEASURE_REFUSED;
    LifecycleFactTestAccess::MarkSubtreeRetired(&button);
    button.setContext(0);
  }
  void FailureExits()
  {
    ButtonFailureExits();
    {
      Rig rig;
      webtest::failMeasure = 1;
      rig.visit();
      LOKA_VERIFY(rig.text().empty() && rig.state.height == 0 && webtest::task(loka::web::RETRY));
      rig.visit();
      LOKA_VERIFY(rig.text() == "old");
    }
    // Each injected service stage fails once, then identical input succeeds.
    for (int stage = 1; stage <= 4; ++stage)
    {
      Rig rig;
      rig.apply("abc");
      rig.visit();
      rig.apply("def");
      webtest::failMeasure = stage;
      rig.visit();
      LOKA_VERIFY(rig.text() == "abc" && webtest::task(loka::web::RETRY));
      rig.visit();
      LOKA_VERIFY(rig.text() == "def");
    }
#ifdef NDEBUG
    Rig rig;
    rig.apply("def");
    rig.visit();
    rig.apply("protocol");
    webtest::measureStatus = WEB_MEASURE_PROTOCOL;
    webtest::failMeasure = 1;
    rig.visit();
    LOKA_VERIFY(rig.text() == "def" && !webtest::task(loka::web::RETRY));
    rig.apply("recovered");
    rig.visit();
    LOKA_VERIFY(rig.text() == "recovered");
#else
    std::puts("[skip] measurement protocol keep-last: NDEBUG only; separate death invocation checks debug assert");
#endif
    webtest::measureStatus = WEB_MEASURE_REFUSED;
  }
  int failAllocation = 0;
  // Live WebTextSnapshot-tagged blocks taken from this backend; a balanced scope returns to its entry count.
  int outstandingSnapshotBlocks = 0;
  void *Allocate(std::size_t size, const loka::core::LokaAllocationSite &site)
  {
    const bool snapshot = std::strcmp(site.ownerTag, "WebTextSnapshot") == 0;
    if (snapshot && failAllocation > 0 && --failAllocation == 0)
      return 0;
    void *p = ::operator new(size, std::nothrow);
    if (p && snapshot)
      ++outstandingSnapshotBlocks;
    return p;
  }
  void Free(void *p, const loka::core::LokaAllocationSite &site)
  {
    if (p && std::strcmp(site.ownerTag, "WebTextSnapshot") == 0)
      --outstandingSnapshotBlocks;
    ::operator delete(p);
  }
  void SweepTextHeight(Rig &rig, const TextStyle &style, const BlockStyle &block)
  {
    const char *labels[] = {"", "x", "abc", "a\nb", "ab\n", "aa bb cc", "a\n\nb c"};
    const TextStyle paintedStyle = style + Red;
    for (unsigned i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i)
    {
      const loka::core::String value(labels[i]);
      rig.apply(labels[i], style, block);
      for (short width = 0; width <= 40; ++width)
      {
        rig.state.width = width;
        rig.visit();
        int answer = -1;
        LOKA_VERIFY(rig.controller->queryTextHeight(value, style, block, width, answer));
        LOKA_VERIFY(answer == rig.state.height);
        int painted = -1;
        LOKA_VERIFY(rig.controller->queryTextHeight(value, paintedStyle, block, width, painted));
        LOKA_VERIFY(painted == answer);
      }
    }
  }
  void TextHeightAgreement()
  {
    Rig rig;
    const TextStyle styles[] = {TextStyle(), Monospace, FontSize<24>() + Bold};
    const TextWrap wraps[] = {TEXT_WRAP_NONE, TEXT_WRAP_CHAR, TEXT_WRAP_WORD};
    for (unsigned key = 0; key < sizeof(styles) / sizeof(styles[0]); ++key)
    {
      const WebTextDescriptor descriptor = WebMetricDescriptor(WebFontKey(styles[key]));
      const int ascent = 10 + key * 3;
      webtest::descriptorMetrics[webtest::MetricKey(descriptor.data(), descriptor.data() + descriptor.count())] =
          std::make_pair(ascent, 3);
      for (unsigned i = 0; i < sizeof(wraps) / sizeof(wraps[0]); ++i)
      {
        BlockStyle block;
        block.wrap(wraps[i]);
        SweepTextHeight(rig, styles[key], block);
        SweepTextHeight(rig, styles[key], block.truncation(TEXT_TRUNCATION_ELLIPSIS));
      }
    }

    // The fake system font advances 7 pixels per character and 13 per line.
    const TextStyle system;
    BlockStyle chars = BlockStyle().wrap(TEXT_WRAP_CHAR);
    const BlockStyle words = BlockStyle().wrap(TEXT_WRAP_WORD);
    int answer = -1;
    LOKA_VERIFY(rig.controller->queryTextHeight(loka::core::String("ab\n"), system, chars, 0, answer)
                && answer == 2 * 13);
    // Width 257 keeps one line; a query that lost the width's high byte would wrap at 1.
    LOKA_VERIFY(rig.controller->queryTextHeight(loka::core::String("abc"), system, chars, 257, answer) && answer == 13);
    const loka::core::String phrase("aa bb cc");
    LOKA_VERIFY(rig.controller->queryTextHeight(phrase, system, words, 28, answer) && answer == 3 * 13);
    LOKA_VERIFY(rig.controller->queryTextHeight(phrase, system, chars, 28, answer) && answer == 2 * 13);
    const BlockStyle ellipsis = chars.truncation(TEXT_TRUNCATION_ELLIPSIS);
    LOKA_VERIFY(rig.controller->queryTextHeight(loka::core::String("a\nb"), system, ellipsis, SHRT_MAX, answer)
                && answer == 13);
  }
  void TextHeightRefusals()
  {
    Rig rig;
    rig.visit();
    const loka::core::String value("other");
    const unsigned probes = webtest::routeProbes;
    const uint32_t tokenBefore = rig.session.tokens().take();
    webtest::calls.clear();
    int out = -77;
    const unsigned builds = webtest::textBuilds;
    LOKA_VERIFY(!rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), -1, out) && out == -77);
    LOKA_VERIFY(!rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), SHRT_MAX + 1, out) && out == -77);
    LOKA_VERIFY(webtest::textBuilds == builds);
    // A protocol break asserts inside the shared builder, as for a leaf build; only NDEBUG reaches the false.
#ifdef NDEBUG
    const int statuses[] = {WEB_MEASURE_REFUSED, WEB_MEASURE_PROTOCOL};
#else
    const int statuses[] = {WEB_MEASURE_REFUSED};
    std::puts("[skip] query PROTOCOL release: requires NDEBUG; debug death tested by text-protocol-death");
#endif
    for (unsigned i = 0; i < sizeof(statuses) / sizeof(statuses[0]); ++i)
    {
      webtest::measureStatus = statuses[i];
      webtest::failMetrics = 1;
      LOKA_VERIFY(!rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), 21, out) && out == -77);
      webtest::failAdvance = 1;
      LOKA_VERIFY(!rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), 21, out) && out == -77);
    }
    webtest::measureStatus = WEB_MEASURE_REFUSED;
    loka::core::LokaAllocSetBackend(&Allocate, &Free);
    const int entryBlocks = outstandingSnapshotBlocks;
    for (int stage = 1; stage <= 5; ++stage)
    {
      failAllocation = stage;
      LOKA_VERIFY(!rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), 21, out) && out == -77);
      LOKA_VERIFY(outstandingSnapshotBlocks == entryBlocks);
    }
    LOKA_VERIFY(rig.controller->queryTextHeight(value, TextStyle(), BlockStyle(), 21, out) && out > 0);
    LOKA_VERIFY(outstandingSnapshotBlocks == entryBlocks);
    loka::core::LokaAllocSetBackend(0, 0);
    LOKA_VERIFY(webtest::calls.empty() && webtest::routeProbes == probes && !webtest::task(loka::web::RETRY));
    LOKA_VERIFY(rig.session.tokens().take() == tokenBefore + 1);
    const unsigned afterQueries = webtest::textBuilds;
    rig.visit();
    LOKA_VERIFY(webtest::textBuilds == afterQueries && rig.text() == "old");
  }
  void AllocationStages()
  {
    // Backend is installed only across allocation-balanced build scopes.
    const loka::core::String value = loka::core::String::Literal("abc");
    for (int stage = 1; stage <= 5; ++stage)
    {
      loka::core::LokaAllocSetBackend(&Allocate, &Free);
      {
        failAllocation = stage;
        WebTextSnapshot *built = 0;
        LOKA_VERIFY(WebTextLayout::build(value, WebTextConstraint(16, BlockStyle(), 100), false, built)
                    == WEB_MEASURE_REFUSED);
        LOKA_VERIFY(!built);
        LOKA_VERIFY(WebTextLayout::build(value, WebTextConstraint(16, BlockStyle(), 100), false, built)
                    == WEB_MEASURE_OK);
        WebTextSlot slot;
        slot.replace(built);
      }
      loka::core::LokaAllocSetBackend(0, 0);
    }
  }
  class RefusedBytes : public loka::platform::String
  {
  public:
    virtual bool appendUtf8(std::string &) const
    {
      return false;
    }
  };
  void NaturalCharacterization()
  {
    webtest::reset();
    const WebTextConstraint constraint(WebFontKey(FontSize<24>() + Bold), BlockStyle(), 100);
    const WebTextDescriptor descriptor = WebMetricDescriptor(constraint.fontKey);
    short out = 123;
    const loka::core::String value = loka::core::String::Literal("a\tb");
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, true, out) == WEB_NATURAL_ANSWERED && out == 13);
    LOKA_VERIFY(webtest::measurementOrder.size() == 1 && webtest::measurementOrder[0] == "metrics");
    LOKA_VERIFY(webtest::metricDescriptors.back() == std::vector<int>(descriptor.data(), descriptor.data() + 9));
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, false, out) == WEB_NATURAL_ANSWERED && out == 21);
    LOKA_VERIFY(webtest::measurementOrder.size() == 2 && webtest::measurementOrder[1] == "advance");
    LOKA_VERIFY(webtest::measuredText.back() == "a b");
    LOKA_VERIFY(webtest::advanceDescriptors.back() == webtest::metricDescriptors.back());
    webtest::metricAscent = 32757;
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, true, out) == WEB_NATURAL_ANSWERED && out == 32760);
    out = 123;
    // Out of range only with chrome: the same on every probe, so nothing to retry.
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, true, true, out) == WEB_NATURAL_DECLINED && out == 123);
    webtest::failMetrics = 1;
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, true, out) == WEB_NATURAL_REFUSED && out == 123);
    const unsigned calls = webtest::metricCalls + webtest::measureCalls;
    const loka::core::String lines = loka::core::String::Literal("a\nb");
    LOKA_VERIFY(WebTextLayout::natural(lines, constraint, false, true, out) == WEB_NATURAL_DECLINED && out == 123);
    LOKA_VERIFY(WebTextLayout::natural(lines, constraint, false, false, out) == WEB_NATURAL_DECLINED && out == 123);
    LOKA_VERIFY(webtest::metricCalls + webtest::measureCalls == calls);
    loka::core::LokaAllocSetBackend(&Allocate, &Free);
    failAllocation = 1;
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, true, out) == WEB_NATURAL_REFUSED && out == 123);
    loka::core::LokaAllocSetBackend(0, 0);
    LOKA_VERIFY(webtest::metricCalls + webtest::measureCalls == calls);
    // Bytes the source could not hand over may arrive next time, as for a leaf build.
    const loka::core::String refused =
        loka::core::String::FromPlatform(loka::core::Managed<loka::platform::String>::Wrap(new RefusedBytes()));
    LOKA_VERIFY(WebTextLayout::natural(refused, constraint, false, false, out) == WEB_NATURAL_REFUSED && out == 123);
    LOKA_VERIFY(webtest::metricCalls + webtest::measureCalls == calls);
#ifdef NDEBUG
    webtest::measureStatus = WEB_MEASURE_PROTOCOL;
    webtest::failMetrics = 1;
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, true, out) == WEB_NATURAL_DECLINED && out == 123);
    webtest::failAdvance = 1;
    LOKA_VERIFY(WebTextLayout::natural(value, constraint, false, false, out) == WEB_NATURAL_DECLINED && out == 123);
#else
    std::puts("[skip] natural PROTOCOL release: requires NDEBUG; debug death tested separately");
#endif
    webtest::reset();
    std::puts("NaturalCharacterization passed");
  }
  void NaturalAndMemo()
  {
    const int points[] = {-32768, 0, 9, 11, 16, 21, 24, 32767};
    const int keys[] = {0, 0, 0, 8, 24, 32, 40, 40};
    for (unsigned i = 0; i < sizeof(points) / sizeof(points[0]); ++i)
      LOKA_VERIFY(WebFontKey(TextStyle(TextSizeValue::points(points[i]))) == keys[i]);
    LOKA_VERIFY(WebFontKey(SmallLabel) == 8);
    LOKA_VERIFY(WebFontKey(TextStyle()) == 16 && WebFontKey(Red + Underline) == 16);
    LOKA_VERIFY(WebFontKey(FontSize<24>() + Bold + Italic + Monospace) == 47);
    Rig rig;
    short out = 123;
    rig.apply("");
    LOKA_VERIFY(!rig.controller->queryNaturalWidth(&rig.node, out) && out == 123);
    rig.apply("a\nb");
    LOKA_VERIFY(!rig.controller->queryNaturalWidth(&rig.node, out) && out == 123);
    LOKA_VERIFY(!rig.controller->queryNaturalHeight(&rig.node, out) && out == 123);
    rig.apply("a", TextStyle(), BlockStyle().wrap(TEXT_WRAP_CHAR));
    LOKA_VERIFY(!rig.controller->queryNaturalHeight(&rig.node, out) && out == 123);
    // Declined shapes owe nothing: the same text never answers a natural size.
    LOKA_VERIFY(!webtest::task(loka::web::RETRY));
    rig.apply("a");
    webtest::measuredWidth = SHRT_MAX - 1;
    LOKA_VERIFY(rig.controller->queryNaturalWidth(&rig.node, out) && out == SHRT_MAX - 1);
    webtest::measuredWidth = SHRT_MAX;
    LOKA_VERIFY(rig.controller->queryNaturalWidth(&rig.node, out) && out == SHRT_MAX);
    webtest::measuredWidth = -1;
    const unsigned builds = webtest::textBuilds, resources = webtest::resources.size();
    const uint32_t tokenBefore = rig.session.tokens().take();
    LOKA_VERIFY(rig.controller->queryNaturalWidth(&rig.node, out) && out == 7);
    LOKA_VERIFY(rig.controller->queryNaturalWidth(&rig.node, out) && out == 7);
    LOKA_VERIFY(webtest::textBuilds == builds && webtest::resources.size() == resources
                && !webtest::task(loka::web::RETRY));
    LOKA_VERIFY(rig.session.tokens().take() == tokenBefore + 1);
    // An out-of-range answer is the same on every probe and owes nothing.
    webtest::measuredWidth = SHRT_MAX + 1;
    LOKA_VERIFY(!rig.controller->queryNaturalWidth(&rig.node, out) && out == 7);
    webtest::measuredWidth = -1;
    LOKA_VERIFY(!webtest::task(loka::web::RETRY));
    // A refused height probe owes one retry on the session clock.
    webtest::failMetrics = 1;
    LOKA_VERIFY(!rig.controller->queryNaturalHeight(&rig.node, out) && out == 7);
    const unsigned retry = webtest::task(loka::web::RETRY);
    LOKA_VERIFY(retry && webtest::tasks[retry].ms == 500 && !webtest::task(loka::web::IMMEDIATE));
    // So does a refused width probe; the armed timer is kept, not replaced.
    webtest::failAdvance = 1;
    LOKA_VERIFY(!rig.controller->queryNaturalWidth(&rig.node, out) && out == 7);
    LOKA_VERIFY(webtest::failAdvance == 0 && webtest::task(loka::web::RETRY) == retry);
    const char *labels[] = {"", "abc", "a\nb"};
    for (unsigned i = 0; i < 3; ++i)
    {
      ButtonNode button(Button(labels[i]).props);
      LOKA_VERIFY(rig.controller->queryNaturalWidth(&button, out)
                  && out == static_cast<int>(std::strlen(labels[i]) * 7 + 18));
      LOKA_VERIFY(rig.controller->queryNaturalHeight(&button, out) && out == 23);
      webtest::measuredWidth = SHRT_MAX - 17;
      out = 123;
      LOKA_VERIFY(!rig.controller->queryNaturalWidth(&button, out) && out == 123);
      webtest::measuredWidth = -1;
      WebTextSnapshot *label = 0;
      LOKA_VERIFY(WebTextLayout::build(loka::core::String::Literal(labels[i]),
                                       WebTextConstraint(16, BlockStyle().wrap(TEXT_WRAP_WORD), 7),
                                       true,
                                       label)
                  == WEB_MEASURE_OK);
      WebTextSlot labelSlot;
      labelSlot.replace(label);
      LOKA_VERIFY(std::string(label->joined(), label->joinedLength()) == (i == 2 ? "a b" : labels[i]));
      LOKA_VERIFY(label->extent().height == 13);
    }
    webtest::measureCalls = 0;
    WebTextSnapshot *built = 0;
    LOKA_VERIFY(
        WebTextLayout::build(loka::core::String::Literal("abc"), WebTextConstraint(16, BlockStyle(), 100), false, built)
        == WEB_MEASURE_OK);
    WebTextSlot slot;
    slot.replace(built);
    LOKA_VERIFY(webtest::measureCalls == 3); // Count/fill and final fragment all share range memo.
  }
} // namespace
void WebTextProjectionTests()
{
  webtest::reset();
  Normalization();
  ReuseAndKeepLast();
  FailureExits();
  AllocationStages();
  TextHeightAgreement();
  TextHeightRefusals();
  NaturalCharacterization();
  NaturalAndMemo();
  SceneRouting();
  std::puts("9 Web text projection groups passed");
}
void WebTextProtocolDeath()
{
  Rig rig;
  webtest::measureStatus = WEB_MEASURE_PROTOCOL;
  webtest::failMeasure = 1;
  rig.visit();
}

void WebNaturalProtocolDeath()
{
  webtest::reset();
  webtest::measureStatus = WEB_MEASURE_PROTOCOL;
  webtest::failMetrics = 1;
  short out = 123;
  WebTextLayout::natural(loka::core::String::Literal("x"),
                         WebTextConstraint(WebFontKey(loka::app::TextStyle()), loka::app::BlockStyle(), 100),
                         false,
                         true,
                         out);
}
