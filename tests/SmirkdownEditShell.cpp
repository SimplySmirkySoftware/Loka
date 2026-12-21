#include "MyAppConfig.hpp"
#include "platform/StringUTF8.hpp"
#include "platform/null/NullApp.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include "support/TextDocumentAccess.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <unistd.h>

using namespace loka::app;
using namespace smirkdown;

class SmirkdownEditTestAccess
{
public:
  static TextDocument &document(MainNode &root)
  {
    return root.text_;
  }
  static Snapshot snapshot(MainNode &root)
  {
    return root.snapshot_.get();
  }
  static bool stale(MainNode &root)
  {
    return root.stale_.get();
  }
  static std::string status(MainNode &root)
  {
    std::string bytes;
    LOKA_VERIFY(loka::platform::CollectUtf8(root.status_.get(), bytes));
    return bytes;
  }
  template <FileCommand cmd> static void command(MainNode &root)
  {
    loka::core::Operation turn;
    root.commands_.slot<cmd>()->emit();
  }
  static void choose(MainNode &root, bool saving, const Choice &choice)
  {
    loka::core::Operation turn;
    (saving ? root.saveResult_ : root.openResult_).set(choice, true);
  }
};

namespace
{
  typedef SmirkdownEditTestAccess Shell;
  typedef testing::TextDocumentAccess Store;
  using loka::file::File;

  class AppFixture : public NullApp
  {
  public:
    explicit AppFixture(AppConfigurable *config)
        : NullApp(config)
    {
    }
    void settle()
    {
      unsigned turns = 0;
      do
      {
        testing::AppTestAccess::completeTurn(*this);
        LOKA_VERIFY(++turns < 50);
      } while (this->hasPendingWindowAdmission());
    }
    std::size_t liveCount() const
    {
      return this->group_->getComponents().size();
    }
    MainNode &root()
    {
      return *static_cast<MainNode *>(
          loka::dsl::testing::SceneTestAccess::rootBoundary(*this->adoptedWindows()[0]->scene()));
    }
  };

  void capturePins(MainNode &root, AppFixture &app)
  {
    TextDocument &text = Shell::document(root);
    LOKA_VERIFY(text.fact()->get().textRevision() == 0 && Shell::snapshot(root).at(0) && !Shell::stale(root));
    const std::string body = "one\n\xc3\xa9 two";
    loka::core::resource::Blob bytes = loka::core::resource::Blob::Create();
    LOKA_VERIFY(bytes.tryAssign(reinterpret_cast<const unsigned char *>(body.data()), body.size()));
    bytes.sealBytes();
    TextReplacement replacement;
    LOKA_VERIFY(TextReplacement::FromUtf8(bytes, TextPlacement::End(), replacement) == TEXT_DOCUMENT_OK);
    {
      loka::core::Operation turn;
      LOKA_VERIFY(text.replace(replacement) == scene::POST_ACCEPTED);
    }
    LOKA_VERIFY(Shell::snapshot(root).characters() == 0);
    app.settle();
    Snapshot prior = Shell::snapshot(root);
    LOKA_VERIFY(prior.characters() == 9 && prior.words() == 3 && prior.lines() == 2);
    LOKA_VERIFY(Shell::status(root).find("Line 2, column 6") != std::string::npos);
    Store::selection(text, 6, 6);
    app.settle();
    LOKA_VERIFY(!(Shell::snapshot(root) != prior) && !Shell::stale(root));
    LOKA_VERIFY(Shell::status(root).find("Line 2, column 2") != std::string::npos);

    for (unsigned successfulChunks = 0; successfulChunks <= 1; ++successfulChunks)
    {
      prior = Shell::snapshot(root);
      const std::string longBody(700 + successfulChunks, 'a');
      testing::failTextChunkReadsAfter(successfulChunks, 1);
      Store::body(text, longBody);
      app.settle();
      LOKA_VERIFY(!(Shell::snapshot(root) != prior));
      LOKA_VERIFY(Shell::stale(root));
      Store::selection(text, 10 + successfulChunks, 0);
      app.settle();
      LOKA_VERIFY(Shell::stale(root) && !(Shell::snapshot(root) != prior));

      Store::uncommitted(text, "");
      app.settle();
      const unsigned long revision = text.fact()->get().textRevision();
      LOKA_VERIFY(text.fact()->get().state() == TEXT_DOCUMENT_MARKED && Shell::stale(root));
      Store::uncommitted(text, 0);
      app.settle();
      const Snapshot recovered = Shell::snapshot(root);
      LOKA_VERIFY(recovered.at(revision) && !Shell::stale(root));
      LOKA_VERIFY(recovered.characters() == longBody.size() && recovered.words() == 1 && recovered.lines() == 1);
      LOKA_VERIFY(recovered.body().size() == longBody.size()
                  && !std::memcmp(recovered.body().data(), longBody.data(), longBody.size()));
    }
  }

  void refusedAttachment()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    testing::failTextViewAttaches(1);
    app.run();
    app.settle();
    MainNode &root = app.root();
    scene::LayoutState bounds;
    bounds.width = 480;
    bounds.height = 320;
    bounds.lineHeight = 16;
    static_cast<NullWindow *>(app.adoptedWindows()[0])
        ->scenePlatformController()
        ->projectLayoutForTesting(&root, bounds);
    app.settle();
    LOKA_VERIFY(Shell::status(root).find("Editor unavailable on this system.") == 0);
  }

  std::string savedBytes(const std::string &path)
  {
    std::FILE *file = std::fopen(path.c_str(), "rb");
    LOKA_VERIFY(file);
    std::string result;
    int c;
    while ((c = std::fgetc(file)) != EOF)
      result += static_cast<char>(c);
    LOKA_VERIFY(!std::ferror(file));
    LOKA_VERIFY(std::fclose(file) == 0);
    return result;
  }
} // namespace

int main()
{
  refusedAttachment();
  char directory[] = "/tmp/loka-smirkdown-XXXXXX";
  LOKA_VERIFY(mkdtemp(directory));
  const std::string path = std::string(directory) + "/sample.md";
  NullPlatformContext context;
  context.setApplicationDirectory(loka::core::String(directory));
  SmirkdownEditAppConfig config(&context);
  AppFixture app(&config);
  app.run();
  loka::core::Operation::Regime regime;
  app.settle();
  LOKA_VERIFY(app.adoptedWindows().size() == 1);
  MainNode &root = app.root();
  const DocumentRoster<Document, kMaxDocuments> &documents = *root.props.documents();
  LOKA_VERIFY(documents.count() == 1);
  TextDocument &text = Shell::document(root);
  const loka::core::ItemId id = documents.idAt(0);
  capturePins(root, app);
  LOKA_VERIFY(documents.find(id)->edited);

  const Choice target = Choice::File(File::Application() << File("sample.md"));
  Shell::command<SAVE_AS_DOCUMENT>(root);
  app.settle();
  Shell::choose(root, true, target);
  app.settle();
  const std::string written = savedBytes(path);
  LOKA_VERIFY(written == std::string(701, 'a'));
  LOKA_VERIFY(!documents.find(id)->edited && documents.find(id)->title.equals(loka::core::String("sample.md")));

  Store::body(text, "changed");
  Store::uncommitted(text, "");
  app.settle();
  LOKA_VERIFY(documents.find(id)->edited);
  Shell::command<SAVE_DOCUMENT>(root);
  app.settle();
  LOKA_VERIFY(Shell::status(root).find("Not now. Finish text composition first.") != std::string::npos);
  LOKA_VERIFY(savedBytes(path) == written && documents.find(id)->edited);
  Store::uncommitted(text, 0);
  app.settle();

  LOKA_VERIFY(Shell::status(root).find("Not now") == std::string::npos);

  const std::string openedPath = std::string(directory) + "/opened.md";
  LOKA_VERIFY(std::rename(path.c_str(), openedPath.c_str()) == 0);
  Shell::command<OPEN_DOCUMENT>(root);
  app.settle();
  Shell::choose(root, false, Choice::File(File::Application() << File("opened.md")));
  app.settle();
  LOKA_VERIFY(!documents.find(id)->edited && Shell::snapshot(root).characters() == written.size());
  LOKA_VERIFY(documents.find(id)->title.equals(loka::core::String("opened.md")));
  Store::body(text, "final");
  app.settle();
  LOKA_VERIFY(documents.find(id)->edited);
  Shell::command<SAVE_DOCUMENT>(root);
  app.settle();
  LOKA_VERIFY(savedBytes(openedPath) == "final" && !documents.find(id)->edited);
  Shell::command<NEW_DOCUMENT>(root);
  app.settle();
  LOKA_VERIFY(documents.count() == 2 && app.liveCount() == 2);
  MainNode &second =
      *static_cast<MainNode *>(loka::dsl::testing::SceneTestAccess::rootBoundary(*app.adoptedWindows()[1]->scene()));
  LOKA_VERIFY(Shell::snapshot(second).characters() == 0 && Shell::snapshot(root).characters() == 5);
  Shell::command<CLOSE_DOCUMENT>(second);
  app.settle();
  LOKA_VERIFY(documents.count() == 1 && documents.find(id));
  Shell::command<CLOSE_DOCUMENT>(root);
  app.settle();
  LOKA_VERIFY(documents.count() == 0 && app.liveCount() == 0);
  LOKA_VERIFY(std::remove(openedPath.c_str()) == 0 && rmdir(directory) == 0);
}
