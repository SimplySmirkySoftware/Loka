#include "MyAppConfig.hpp"
#include "platform/StringUTF8.hpp"
#include "platform/null/NullApp.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include "support/TextDocumentAccess.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include <cerrno>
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
  static bool hasSaveCheckpoint(MainNode &root)
  {
    return root.saved_.destination(TextDocumentOrigin()).revision() != 0;
  }
};

namespace
{
  typedef SmirkdownEditTestAccess Shell;
  typedef testing::TextDocumentAccess Store;
  using loka::file::File;

  scene::Node *find(scene::Node *node, const char *id)
  {
    if (node->testId() == id)
      return node;
    scene::INestable *nest = node->asNestable();
    for (scene::Node *child = nest ? nest->childrenHead() : 0; child; child = child->nextInComposition)
    {
      scene::Node *found = find(child, id);
      if (found)
        return found;
    }
    return 0;
  }
  std::string status(MainNode &root)
  {
    scene::Node *node = find(&root, "SmirkdownEdit.Status");
    LOKA_VERIFY(node && node->asTextNode() && node->asTextNode()->props.text_);
    std::string bytes;
    LOKA_VERIFY(loka::platform::CollectUtf8(node->asTextNode()->props.text_->get(), bytes));
    return bytes;
  }

  // Observe every synchronous list publication, including the insertion before admission.
  struct OpenFacts
  {
    typedef DocumentRoster<Document, kMaxDocuments> Roster;
    const Roster &rows;
    unsigned seen;
    explicit OpenFacts(const Roster &roster)
        : rows(roster),
          seen(0)
    {
      const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision()).bind(&observe, this, false);
    }
    ~OpenFacts()
    {
      const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision()).unbind(&observe, this);
    }
    static void observe(void *context)
    {
      OpenFacts &probe = *static_cast<OpenFacts *>(context);
      if (probe.rows.count() == 2)
      {
        const Document *row = probe.rows.find(probe.rows.idAt(1));
        LOKA_VERIFY(row && !row->edited && row->title.equals(loka::core::String("sample.md")));
        ++probe.seen;
      }
    }
  };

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
    NullWindow &window(unsigned index)
    {
      LOKA_VERIFY(index < this->liveCount());
      return *static_cast<NullWindow *>(this->group_->getComponents()[index]->asWindow());
    }
    MainNode &root(unsigned index = 0)
    {
      return *static_cast<MainNode *>(loka::dsl::testing::SceneTestAccess::rootBoundary(*this->window(index).scene()));
    }
    void command(FileCommand cmd, unsigned index = 0)
    {
      NullWindow *window = &this->window(index);
      NullMenuAttachment &menu = window->scenePlatformController()->menuAttachment();
      if (!menu.connected())
        LOKA_VERIFY(menu.open(*window->scene()->menuBar()));
      {
        loka::core::Operation turn;
        menu.dispatch(3 + cmd, window); // About and Quit precede File.
      }
      this->settle();
    }
    void deliverChoice(bool saving, const Choice &choice, unsigned index = 0)
    {
      scene::Node *node = find(&this->root(index), saving ? "SmirkdownEdit.Save" : "SmirkdownEdit.Open");
      LOKA_VERIFY(node && node->asOpenFileDialogNode() && node->asOpenFileDialogNode()->props.result_.isValid());
      {
        loka::core::Operation turn;
        loka::core::StateTrackerGuard guard(this->root(index).tracker());
        node->asOpenFileDialogNode()->props.result_.set(choice, true);
      }
    }
    void choose(bool saving, const Choice &choice, unsigned index = 0)
    {
      this->deliverChoice(saving, choice, index);
      this->settle();
    }
    void confirm(const ConfirmResult &answer, unsigned index = 0)
    {
      scene::Node *node = find(&this->root(index), "SmirkdownEdit.ConfirmClose");
      LOKA_VERIFY(node && node->asConfirmDialogNode());
      {
        loka::core::Operation turn;
        loka::core::StateTrackerGuard guard(this->root(index).tracker());
        node->asConfirmDialogNode()->props.result_.set(answer, true);
      }
      this->settle();
    }
    CloseAsk ask(unsigned index = 0)
    {
      {
        loka::core::Operation turn;
        this->window(index).simulateCloseAsked();
      }
      this->settle();
      return this->root(index).props.documents()->closeAsked().get();
    }
  };

  void readyWithoutEditor(AppFixture &app, unsigned index)
  {
    for (unsigned turns = 0;; ++turns)
    {
      LOKA_VERIFY(turns < 10);
      if (app.liveCount() > index)
      {
        MainNode &root = app.root(index);
        LOKA_VERIFY(!find(&root, "SmirkdownEdit.Editor") && find(&root, "SmirkdownEdit.Loading"));
        TextDocument &doc = Shell::document(root);
        if (doc.fact()->get().state() == TEXT_DOCUMENT_READY)
        {
          LOKA_VERIFY(doc.fact()->get().origin().revision() == 0 && Store::store(doc));
          return;
        }
      }
      testing::AppTestAccess::completeTurn(app);
    }
  }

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
    LOKA_VERIFY(status(root).find("Characters 9, words 3") != std::string::npos);
    // The one-shot read budget detects even one native chunk. A real reader consumes it.
    testing::failTextChunkReads(1);
    {
      TextReader reader(text);
      char chunk[16];
      unsigned long n;
      LOKA_VERIFY(reader.read(chunk, sizeof chunk, n) == TEXT_READ_REFUSED);
    }
    LOKA_VERIFY(!testing::consumeTextChunkReadFailure());
    const TextPosition before = text.fact()->get().caret();
    testing::failTextChunkReads(1);
    Store::selection(text, 6, 6);
    app.settle();
    LOKA_VERIFY(!(Shell::snapshot(root) != prior) && !Shell::stale(root));
    LOKA_VERIFY(before != text.fact()->get().caret());
    LOKA_VERIFY(testing::consumeTextChunkReadFailure()); // zero of one reads consumed

    for (unsigned successfulChunks = 0; successfulChunks <= 1; ++successfulChunks)
    {
      prior = Shell::snapshot(root);
      const std::string longBody(700 + successfulChunks, 'a');
      testing::failTextChunkReadsAfter(successfulChunks, 1);
      Store::body(text, longBody);
      app.settle();
      LOKA_VERIFY(!(Shell::snapshot(root) != prior));
      LOKA_VERIFY(Shell::stale(root));
      if (successfulChunks == 0)
      {
        const std::string visible = status(root);
        LOKA_VERIFY(visible.find("Counts pending.") != std::string::npos
                    && visible.find("Characters 9, words 3") != std::string::npos);
      }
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
    LOKA_VERIFY(status(root).find("Editor unavailable on this system.") == 0);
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
  app.command(SAVE_AS_DOCUMENT);
  app.choose(true, target);
  const std::string written = savedBytes(path);
  LOKA_VERIFY(written == std::string(701, 'a'));
  LOKA_VERIFY(!documents.find(id)->edited && documents.find(id)->title.equals(loka::core::String("sample.md")));

  Store::body(text, "changed");
  app.settle();
  app.command(SAVE_AS_DOCUMENT);
  app.choose(true, Choice::Canceled());
  app.command(SAVE_DOCUMENT);
  LOKA_VERIFY(savedBytes(path) == "changed" && !documents.find(id)->edited);

  // Validation reads the seven bytes and END. The next read follows truncation.
  testing::failTextChunkReadsAfter(2, 1);
  app.command(SAVE_DOCUMENT);
  LOKA_VERIFY(savedBytes(path).empty() && documents.find(id)->edited);
  LOKA_VERIFY(status(root).find("file may be incomplete") != std::string::npos);
  app.command(CLOSE_DOCUMENT);
  app.confirm(ConfirmResult::Cancel());
  app.command(SAVE_DOCUMENT);
  LOKA_VERIFY(savedBytes(path) == "changed" && !documents.find(id)->edited);

  const Choice other = Choice::File(File::Application() << File("other.md"));
  const std::string otherPath = std::string(directory) + "/other.md";
  app.command(SAVE_AS_DOCUMENT);
  testing::failTextChunkReadsAfter(2, 1);
  app.choose(true, other);
  LOKA_VERIFY(savedBytes(otherPath).empty() && savedBytes(path) == "changed");
  LOKA_VERIFY(!documents.find(id)->edited && documents.find(id)->title.equals(loka::core::String("sample.md")));
  LOKA_VERIFY(status(root).find("other.md") != std::string::npos
              && status(root).find("may be incomplete") != std::string::npos);
  app.command(SAVE_DOCUMENT);
  LOKA_VERIFY(savedBytes(otherPath).empty() && std::remove(otherPath.c_str()) == 0);

  Store::uncommitted(text, "");
  app.settle();
  LOKA_VERIFY(!documents.find(id)->edited && text.fact()->get().state() == TEXT_DOCUMENT_MARKED);
  app.command(CLOSE_DOCUMENT);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1 && status(root).find("Not now") != std::string::npos);
  Store::uncommitted(text, 0);
  app.settle();
  Store::uncommitted(text, "");
  app.settle();
  LOKA_VERIFY(status(root).find("Not now") == std::string::npos);
  const CloseAsk markedAsk = app.ask();
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, markedAsk.seq));
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1 && status(root).find("Not now") != std::string::npos);
  Store::uncommitted(text, 0);
  app.settle();

  Store::body(text, "unsaved");
  Store::uncommitted(text, "");
  app.settle();
  LOKA_VERIFY(status(root).find("Not now") == std::string::npos);
  app.command(SAVE_DOCUMENT);
  LOKA_VERIFY(status(root).find("Not now. Finish text composition first.") != std::string::npos);
  LOKA_VERIFY(savedBytes(path) == "changed" && documents.find(id)->edited);
  Store::uncommitted(text, 0);
  app.settle();
  LOKA_VERIFY(status(root).find("Not now") == std::string::npos);

  const NullTextStore *openerStore = Store::store(text);
  const unsigned long openerRevision = text.fact()->get().textRevision();
  app.command(OPEN_DOCUMENT);
  {
    OpenFacts publications(documents);
    app.deliverChoice(false, target);
    const std::string moved = path + ".moved";
    LOKA_VERIFY(app.liveCount() == 1 && std::rename(path.c_str(), moved.c_str()) == 0);
    readyWithoutEditor(app, 1);
    app.settle();
    LOKA_VERIFY(std::rename(moved.c_str(), path.c_str()) == 0);
    LOKA_VERIFY(publications.seen > 0);
  }
  LOKA_VERIFY(documents.count() == 2 && app.liveCount() == 2);
  LOKA_VERIFY(documents.find(id)->edited && Store::committedText(text) == "unsaved");
  LOKA_VERIFY(Store::store(text) == openerStore && text.fact()->get().textRevision() == openerRevision);
  LOKA_VERIFY(!documents.find(documents.idAt(1))->edited
              && Store::committedText(Shell::document(app.root(1))) == "changed");
  LOKA_VERIFY(find(&app.root(1), "SmirkdownEdit.Editor") && !Shell::hasSaveCheckpoint(app.root(1)));
  // Saving a newly opened document under a different name at the origin revision wins the tie.
  const std::string copy = std::string(directory) + "/copy.md";
  app.command(SAVE_AS_DOCUMENT, 1);
  app.choose(true, Choice::File(File::Application() << File("copy.md")), 1);
  LOKA_VERIFY(documents.find(documents.idAt(1))->title.equals(loka::core::String("copy.md")));
  Store::body(Shell::document(app.root(1)), "copy only");
  app.settle();
  app.command(SAVE_DOCUMENT, 1);
  LOKA_VERIFY(savedBytes(copy) == "copy only" && savedBytes(path) == "changed");
  LOKA_VERIFY(std::remove(copy.c_str()) == 0);
  app.command(CLOSE_DOCUMENT, 1);
  // Remove the invoking window before the child's replacement completion.
  app.command(NEW_DOCUMENT);
  app.command(OPEN_DOCUMENT, 1);
  app.deliverChoice(false, target, 1);
  readyWithoutEditor(app, 2);
  {
    loka::core::Operation turn;
    app.requestWindowClose(&app.window(1));
  }
  LOKA_VERIFY(documents.count() == 2);
  const std::string previousStatus = status(root);
  LOKA_VERIFY(previousStatus.find("Cannot open the file.") == std::string::npos);
  testing::failTextStoreBirths(scene::TEXT_STORE_REFUSED_ALLOCATION, 1);
  app.settle();
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1 && status(root) == previousStatus);

  app.command(OPEN_DOCUMENT);
  const unsigned long structure = documents.revision().get().structure;
  app.choose(false, Choice::File(File::Application() << File("missing.md")));
  LOKA_VERIFY(documents.revision().get().structure == structure);
  LOKA_VERIFY(documents.count() == 1 && Store::committedText(text) == "unsaved");
  LOKA_VERIFY(status(root).find("Cannot open the file.") != std::string::npos);

  testing::failTextChunkReads(1);
  Store::body(text, "temporary edit");
  app.settle();
  LOKA_VERIFY(status(root).find("Counts pending.") != std::string::npos
              && status(root).find("Cannot open the file.") != std::string::npos);
  Store::body(text, "unsaved");
  app.settle();

  app.command(OPEN_DOCUMENT);
  app.deliverChoice(false, target);
  readyWithoutEditor(app, 1);
  LOKA_VERIFY(status(root).find("Cannot open the file.") == std::string::npos);
  const loka::core::Managed<loka::core::resource::BlobRecord> payload =
      documents.find(documents.idAt(1))->load.replacement.bytes().handle();
  LOKA_VERIFY(payload.useCount() > 1);
  testing::failTextStoreBirths(scene::TEXT_STORE_REFUSED_ALLOCATION, 1);
  app.settle();
  LOKA_VERIFY(payload.useCount() == 1);
  LOKA_VERIFY(documents.count() == 1 && Store::committedText(text) == "unsaved");
  LOKA_VERIFY(status(root).find("Cannot open the file.") != std::string::npos);

  // The initial birth can also refuse, before there is a replacement reply.
  app.command(OPEN_DOCUMENT);
  app.deliverChoice(false, target);
  testing::failTextStoreBirths(scene::TEXT_STORE_REFUSED_ALLOCATION, 1);
  app.settle();
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);
  LOKA_VERIFY(status(root).find("Cannot open the file.") != std::string::npos);

  const CloseAsk first = app.ask();
  const CloseAsk second = app.ask();
  LOKA_VERIFY(first.id == id && second.id == id && second.seq != first.seq);
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, second.seq));
  app.confirm(ConfirmResult::Cancel());
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, first.seq) && documents.find(id)->edited);

  app.command(NEW_DOCUMENT);
  const loka::core::ItemId blank = documents.idAt(1);
  app.command(OPEN_DOCUMENT, 1);
  app.choose(false, target, 1);
  LOKA_VERIFY(documents.count() == 3 && documents.find(blank)->title.equals(loka::core::String("Untitled")));
  LOKA_VERIFY(Store::committedText(Shell::document(app.root(1))).empty());
  LOKA_VERIFY(Store::committedText(Shell::document(app.root(2))) == "changed");
  app.command(CLOSE_DOCUMENT, 2);
  Store::body(Shell::document(app.root(1)), "discard me");
  app.settle();
  app.command(CLOSE_DOCUMENT, 1);
  app.confirm(ConfirmResult::Discard(), 1);
  LOKA_VERIFY(documents.count() == 1 && savedBytes(path) == "changed");
  app.command(NEW_DOCUMENT);
  app.command(OPEN_DOCUMENT, 1);
  Store::body(Shell::document(app.root(1)), "untitled recovery");
  app.choose(false, target, 1); // The chooser returns ahead of the native edit publication.
  LOKA_VERIFY(documents.count() == 3 && Store::committedText(Shell::document(app.root(1))) == "untitled recovery");
  app.command(CLOSE_DOCUMENT, 2);
  const CloseAsk saveAsk = app.ask(1);
  app.confirm(ConfirmResult::Save(), 1);
  const CloseAsk busyAsk = app.ask(1);
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(busyAsk.id, busyAsk.seq));
  app.choose(true, Choice::Canceled(), 1);
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(saveAsk.id, saveAsk.seq));
  LOKA_VERIFY(documents.count() == 2 && documents.find(documents.idAt(1))->edited);
  app.command(CLOSE_DOCUMENT, 1);
  app.confirm(ConfirmResult::Save(), 1);
  app.choose(true, Choice::File(File::Application() << File("recovery.md")), 1);
  const std::string recovery = std::string(directory) + "/recovery.md";
  LOKA_VERIFY(documents.count() == 1 && savedBytes(recovery) == "untitled recovery");
  LOKA_VERIFY(std::remove(recovery.c_str()) == 0);
  for (unsigned i = 1; i < kMaxDocuments; ++i)
    app.command(NEW_DOCUMENT);
  app.command(OPEN_DOCUMENT);
  app.choose(false, target);
  LOKA_VERIFY(documents.count() == kMaxDocuments && Store::committedText(text) == "unsaved");
  LOKA_VERIFY(status(root).find("Cannot open another document window.") != std::string::npos);
  while (documents.count() > 1)
    app.command(CLOSE_DOCUMENT, 1);
  // A result can arrive after roster withdrawal but before the next window admission.
  app.command(NEW_DOCUMENT);
  app.command(OPEN_DOCUMENT, 1);
  {
    loka::core::Operation turn;
    LOKA_VERIFY(root.props.documents()->close(documents.idAt(1)) == loka::core::EDIT_OK);
  }
  app.choose(false, target, 1);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);
  for (unsigned existing = 0; existing < 2; ++existing)
  {
    app.command(NEW_DOCUMENT);
    app.command(SAVE_AS_DOCUMENT, 1);
    {
      loka::core::Operation turn;
      LOKA_VERIFY(root.props.documents()->close(documents.idAt(1)) == loka::core::EDIT_OK);
    }
    app.choose(true, existing ? target : other, 1);
    LOKA_VERIFY(savedBytes(path) == "changed" && access(otherPath.c_str(), F_OK) == -1 && errno == ENOENT);
    LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);
  }
  app.command(CLOSE_DOCUMENT);
  app.confirm(ConfirmResult::Save());
  LOKA_VERIFY(savedBytes(path) == "unsaved" && documents.count() == 0 && app.liveCount() == 0);
  LOKA_VERIFY(std::remove(path.c_str()) == 0 && rmdir(directory) == 0);
}
