#include "FieldGuideConfig.hpp"
#include "platform/null/NullApp.hpp"
#include "platform/null/NullInputDoor.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using loka::core::String;

  AttributedTextNode *findMapParagraph(Node *node)
  {
    AttributedTextNode *text = node->asAttributedTextNode();
    if (text && text->props.text_)
    {
      const AttributedString &content = text->props.text_->get();
      if (content.segmentCount() > 1 && content.segment(1).text.equals(String("map")))
        return text;
    }
    INestable *children = node->asNestable();
    for (Node *child = children ? children->childrenHead() : 0; child; child = child->nextInComposition)
      if (AttributedTextNode *found = findMapParagraph(child))
        return found;
    return 0;
  }
} // namespace

int main()
{
  NullPlatformContext context;
  fieldguide::FieldGuideConfig config(&context);
  NullApp app(&config);
  app.run();
  loka::app::testing::AppTestAccess::completeTurn(app);
  LOKA_VERIFY(app.adoptedWindows().size() == 1);
  NullWindow *window = static_cast<NullWindow *>(app.adoptedWindows()[0]);
  AttributedTextNode *paragraph = findMapParagraph(loka::dsl::testing::SceneTestAccess::rootBoundary(*window->scene()));
  LOKA_VERIFY(paragraph);
  NullAttributedTextContext *input = static_cast<NullAttributedTextContext *>(paragraph->getContext());
  LOKA_VERIFY(input);
  loka::core::Operation::Regime regime;
  {
    loka::core::Operation turn;
    LOKA_VERIFY(NullInputDoor::activateLink(*input, 1));
    LOKA_VERIFY(context.openedURLs().empty());
  }
  loka::app::testing::AppTestAccess::completeTurn(app);
  LOKA_VERIFY(context.openedURLs().size() == 1);
  LOKA_VERIFY(context.openedURLs()[0].text().equals(String("https://example.org/map")));
  return 0;
}
