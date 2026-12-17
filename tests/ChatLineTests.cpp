#include "LazyMatchTests.hpp"
// Isolate the chat configuration from the fixed-row example in LazyListTests.cpp.
#define LAZYLIST_VARIABLE_ROWS
#define lazylist lazylist_chat_test
#include "../example/LazyList/src/MainNode.hpp"
#undef lazylist
#include "app/scene/state/RequestSettlement.hpp"
#include "platform/null/NullScenePlatformController.hpp"
#include "platform/null/context/NullTextContext.hpp"
#include "support/TestVerify.hpp"
#include "testing/scene/SceneTestFlow.hpp"

namespace lazylist_chat_test
{
  namespace testing
  {
    void cardConstructed(short)
    {
      LOKA_VERIFY(false); // The chat builds ChatLine nodes for all three arms.
    }
  } // namespace testing
} // namespace lazylist_chat_test

namespace
{
  using namespace lazylist_chat_test;
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core;
  using loka::dsl::testing::SceneTestAccess;

  struct HeightQuery
  {
    String text;
    TextStyle style;
    BlockStyle block;
    int width;
  };

  class ChatProjection : public NullScenePlatformController
  {
  public:
    ChatProjection()
        : capture(0)
    {
    }

    virtual bool
    queryTextHeight(const String &text, const TextStyle &style, const BlockStyle &block, int width, int &out) const
    {
      if (!this->capture)
        return NullScenePlatformController::queryTextHeight(text, style, block, width, out);
      this->capture->text = text;
      this->capture->style = style;
      this->capture->block = block;
      this->capture->width = width;
      out = 1;
      return true;
    }

    HeightQuery *capture;
  };

  template <class Line> struct MessageBody
  {
    const String &text;
    int lazyHeight(const LazyItemOffer &offer) const
    {
      int body = 0;
      LOKA_VERIFY(
          offer.queryTextHeight(this->text, Line::bodyStyle(), Line::bodyBlock(), offer.width - 2 * kPad, body));
      return body;
    }
  };

  template <CardProps::Kind Kind> int checkChatRow(const CardProps &card)
  {
    typedef ChatLine<Kind> Line;
    PushStateTracker tracker;
    ObservableList<CardProps> rows;
    LOKA_VERIFY(rows.attach(&tracker, 1) == ATTACH_OK && rows.insert(0, card) == EDIT_OK);
    MutableState<Frame> view(Frame(0, 0, kCellWidth, kViewportHeight));
    ChatProjection platform;
    Scene scene(LazyMatch(rows, ChatSeats(), 13)
                    .arm<ChatLine<CardProps::USER> >(CardProps::USER)
                    .arm<ChatLine<CardProps::BOT> >(CardProps::BOT)
                    .otherwise<ChatLine<CardProps::DAY> >()
                    .viewport(view)
                    .clone());
    scene.mount(&platform);
    SceneTestAccess::updateAttached(scene, true);
    scene.flushInvalidation();

    Node *node = SceneTestAccess::rootBoundary(scene);
    while (node && !node->asCanvasNode())
      node = node->asNestable() ? node->asNestable()->childrenHead() : 0;
    LOKA_VERIFY(node && node->asCanvasNode()->childrenCount() == 1);
    CanvasNode &canvas = *node->asCanvasNode();
    const int height = canvas.placement().extent.frame.height; // The only row spans the whole canvas.
    int body = 0;
    const MessageBody<Line> message = {card.label};
    LOKA_VERIFY(lazy_view_detail::ItemHeight<MessageBody<Line> >::read(message, kCellWidth, &scene, body));
    LOKA_VERIFY(height == std::max<int>(kMinRowHeight, kPad + body + kPad));

    LayoutState state;
    state.width = kCellWidth;
    state.height = kViewportHeight;
    LOKA_VERIFY(platform.projectLayoutForTesting(&canvas, state) == height);
    Node *row = canvas.childrenHead();
    LOKA_VERIFY(row->propsTypeId() == Line::staticTypeId());
    Node *box = row->asNestable()->childrenHead();
    LOKA_VERIFY(box && box->asBoxNode() && box->asBoxNode()->childrenCount() == 1);
    LOKA_VERIFY(box->asBoxNode()->props.padding == layout::LayoutGap::of(kPad));
    TextNode *leaf = box->asBoxNode()->childrenHead()->asTextNode();
    LOKA_VERIFY(leaf && leaf->getContext());
    // Null's default and explicit 12-point style have identical metrics.
    LOKA_VERIFY(leaf->props.resolvedTextStyle() == Line::bodyStyle());
    const NullTextMeasurement &layout = static_cast<NullTextContext *>(leaf->getContext())->measurement();
    LOKA_VERIFY(layout.height() == body);
    if (height > kMinRowHeight)
      LOKA_VERIFY(layout.height() == height - 2 * kPad);

    HeightQuery query = {};
    platform.capture = &query;
    int measured = -1;
    LOKA_VERIFY(lazy_view_detail::ItemHeight<Line>::read(Line(card), kCellWidth, &scene, measured));
    platform.capture = 0;
    LOKA_VERIFY(leaf->props.text_ && query.text.equals(leaf->props.text_->get()));
    LOKA_VERIFY(query.style == leaf->props.resolvedTextStyle());
    LOKA_VERIFY(query.block == leaf->props.blockStyle_);
    LOKA_VERIFY(query.width == kCellWidth - 2 * kPad);
    LOKA_VERIFY(measured == kMinRowHeight);

    SceneTestAccess::unmount(scene);
    scene.flushInvalidation();
    platform.drainNativeRetirements();
    return height;
  }
} // namespace

void testChatLineMeasuresWrappedText()
{
  const CardProps shortMessage(String::Literal("You: Ready to start?"), 1);
  const CardProps longMessage(String::Literal("Bot: We can take the afternoon train and follow the river from the "
                                              "station to the old bridge. There is time to stop for lunch on the way, "
                                              "and we can watch the evening ferry before we head home."),
                              2);
  const int single = checkChatRow<CardProps::USER>(shortMessage);
  LOKA_VERIFY(single == std::max<int>(kMinRowHeight, kPad + 12 + kPad));
  LOKA_VERIFY(checkChatRow<CardProps::BOT>(longMessage) > single);
  LOKA_VERIFY(checkChatRow<CardProps::DAY>(CardProps(String::Literal("Day 1"), 0)) == single);

  int height = -1;
  typedef ChatLine<CardProps::USER> User;
  LOKA_VERIFY(!lazy_view_detail::ItemHeight<User>::read(User(shortMessage), kCellWidth, 0, height) && height == -1);
}

void testChatPostsEndOnOpen()
{
  LazyListModel model;
  NullScenePlatformController platform;
  Scene scene(Boundary<MainNode>(MainProps(&model)));
  typedef loka::app::testing::SettleTrace<ScrollTarget, Frame> Trace;
  Trace &trace = Trace::instance();
  trace.clear();
  scene.mount(&platform);
  SceneTestAccess::updateAttached(scene, true);
  scene.flushInvalidation();
  LOKA_VERIFY(trace.size() > 0);
  LOKA_VERIFY(trace.at(0).count == 1 && trace.at(0).takes[0].requested() == ScrollTarget::End());
  SceneTestAccess::unmount(scene);
  scene.flushInvalidation();
  platform.drainNativeRetirements();
}
