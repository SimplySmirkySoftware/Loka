#include "MyAppConfig.hpp"
#include "platform/StringUTF8.hpp"
#include "platform/null/NullApp.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include "support/LokaAllocFailure.hpp"
#include <algorithm>
#include "support/TextDocumentAccess.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"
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
};

namespace
{
  typedef SmirkdownEditTestAccess Shell;
  typedef testing::TextDocumentAccess Store;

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
      const DocumentRoster<Document, kMaxDocuments> &documents = *this->root(index).props.documents();
      {
        loka::core::Operation turn;
        this->window(index).simulateCloseAsked();
      }
      this->settle();
      return documents.closeAsked().get();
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

    const unsigned long revisionBeforeComposition = text.fact()->get().textRevision();
    LOKA_VERIFY(prior.at(revisionBeforeComposition));
    testing::failTextChunkReads(1);
    Store::uncommitted(text, "");
    app.settle();
    LOKA_VERIFY(text.fact()->get().state() == TEXT_DOCUMENT_MARKED && Shell::stale(root));
    Store::uncommitted(text, 0);
    app.settle();
    LOKA_VERIFY(text.fact()->get().state() == TEXT_DOCUMENT_READY
                && text.fact()->get().textRevision() == revisionBeforeComposition);
    LOKA_VERIFY(!(Shell::snapshot(root) != prior) && !Shell::stale(root));
    LOKA_VERIFY(testing::consumeTextChunkReadFailure());

    for (unsigned successfulChunks = 0; successfulChunks <= 1; ++successfulChunks)
    {
      prior = Shell::snapshot(root);
      const std::string longBody(700 + successfulChunks, 'a');
      testing::failTextChunkReadsAfter(successfulChunks, 1);
      Store::body(text, longBody);
      app.settle();
      LOKA_VERIFY(!(Shell::snapshot(root) != prior));
      const Snapshot retained = Shell::snapshot(root);
      LOKA_VERIFY(retained.characters() == prior.characters() && retained.words() == prior.words()
                  && retained.lines() == prior.lines() && Shell::stale(root));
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
      LOKA_VERIFY(recovered != prior);
    }

    Store::body(text, "\xe3\x80\x80"); // U+3000 IDEOGRAPHIC SPACE
    app.settle();
    LOKA_VERIFY(status(root) == "Characters 1, words 0");
    Store::body(text, "one\xe3\x80\x80two");
    app.settle();
    LOKA_VERIFY(status(root) == "Characters 7, words 2");
  }

  // Null normally stops before a split scalar. This fixture returns its LF-normalized
  // store bytes in full chunks so the production capture sees continuation bytes first.
  class ByteChunkController : public NullScenePlatformController
  {
  public:
    ByteChunkController()
        : body(0),
          splits(0)
    {
    }
    const std::string *body;
    unsigned splits;
    virtual scene::TextChunkResult readTextChunk(scene::TextStoreRow &row,
                                                 unsigned long &offset,
                                                 unsigned long end,
                                                 char *out,
                                                 unsigned long capacity,
                                                 unsigned long &written)
    {
      if (!this->body)
        return NullScenePlatformController::readTextChunk(row, offset, end, out, capacity, written);
      if (end == scene::kTextNativeEnd)
        end = static_cast<unsigned long>(this->body->size());
      LOKA_VERIFY(offset <= end && end <= this->body->size());
      written = (std::min)(end - offset, capacity);
      if (!written)
        return scene::TEXT_CHUNK_END;
      if (offset == 256 && (static_cast<unsigned char>((*this->body)[offset]) & 0xc0) == 0x80)
        ++this->splits;
      std::memcpy(out, this->body->data() + offset, written);
      offset += written;
      return scene::TEXT_CHUNK_PROGRESS;
    }
  };

  class ByteChunkContext : public NullPlatformContext
  {
  public:
    ByteChunkController chunks;
    virtual Window *createWindow(const WindowProps &props)
    {
      return new NullWindow(this, props, &this->chunks);
    }
  };

  void streamingCapture()
  {
    ByteChunkContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    TextDocument &text = Shell::document(root);
    context.chunks.body = &Store::committedText(text);

    Store::body(text, std::string(253, 'a') + "\xf0\x9f\x98\x80" + "b");
    app.settle();
    LOKA_VERIFY(context.chunks.splits == 1 && status(root) == "Characters 255, words 1");
    Store::body(text, std::string(255, 'a') + "\xe3\x80\x80" + "two");
    app.settle();
    LOKA_VERIFY(context.chunks.splits == 2 && status(root) == "Characters 259, words 2");
    context.chunks.body = 0;

    const unsigned long length = 32768;
    Store::body(text, std::string(length, 'x'));
    app.settle();
    const Snapshot current = Shell::snapshot(root);
    using namespace loka::core::testing;
    failLokaAllocRaw("Blob", "Bytes", 0);
    {
      loka::core::resource::Blob control = loka::core::resource::Blob::Create();
      LOKA_VERIFY(control.tryResize(length));
      LOKA_VERIFY(lokaAllocMatchingAttempts() == 1 && lastMatchingAllocationBytes() == length);
    }
    const int before = lokaAllocRawAttempts();
    const Snapshot measured = current.readNext(text);
    LOKA_VERIFY(measured != current && measured.at(text.fact()->get().textRevision()));
    LOKA_VERIFY(measured.characters() == length && measured.words() == 1 && measured.lines() == 1);
    LOKA_VERIFY(lokaAllocRawAttempts() == before);
    allowLokaAllocRaw();
  }

  void closeAskedBeforeMount()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    DocumentRoster<Document, kMaxDocuments> &documents = *app.root().props.documents();
    const loka::core::ItemId first = documents.idAt(0);
    const loka::core::ItemId next = documents.open(untitled());
    LOKA_VERIFY(!next.isNone() && documents.close(first) == loka::core::EDIT_OK);

    // Quit asks the first roster row even while its window is awaiting admission.
    app.requestQuit();
    const CloseAsk ask = documents.closeAsked().get();
    LOKA_VERIFY(ask.id == next && documents.find(next) && !documents.find(next)->edited);
    LOKA_VERIFY(app.adoptedWindows().size() == 1 && app.root().props.document() == first);
    app.settle();
    LOKA_VERIFY(app.adoptedWindows().size() == 2 && !documents.find(next) && app.liveCount() == 0);
    LOKA_VERIFY(documents.closeAsked().get() == ask);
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

} // namespace

int main()
{
  streamingCapture();
  closeAskedBeforeMount();
  refusedAttachment();
  NullPlatformContext context;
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
  const Document *initial = documents.find(id);
  LOKA_VERIFY(initial && !initial->edited && initial->title.equals(loka::core::String("Untitled")));
  scene::Node *editor = find(&root, "SmirkdownEdit.Editor");
  LOKA_VERIFY(editor && editor->nodeTypeKey() == scene::NodeTypeToken<TextDocumentEditorNode>());
  const TextViewPresentation &presentation = static_cast<TextDocumentEditorNode *>(editor)->props.presentation_;
  LOKA_VERIFY(presentation.wrap() && !presentation.readOnly());
  const MenuDefinition *file = app.window(0).scene()->menuBar()->menusHead();
  while (file && !file->title.equals(loka::core::String("File")))
    file = file->nextInComposition;
  LOKA_VERIFY(file && file->itemsHead() && file->itemsHead()->title.equals(loka::core::String("New")));
  const MenuItemDefinition *close = file->itemsHead()->nextInComposition;
  LOKA_VERIFY(close && close->title.equals(loka::core::String("Close")) && !close->nextInComposition);
  LOKA_VERIFY(file->nextInComposition && file->nextInComposition->title.equals(loka::core::String("Edit")));
  capturePins(root, app);
  LOKA_VERIFY(documents.find(id)->edited);

  LOKA_VERIFY(documents.find(id)->title.equals(loka::core::String("Untitled")));
  app.command(NEW_DOCUMENT);
  LOKA_VERIFY(documents.count() == 2 && app.liveCount() == 2);
  const Document *blank = documents.find(documents.idAt(1));
  LOKA_VERIFY(blank && !blank->edited && blank->title.equals(loka::core::String("Untitled")));
  LOKA_VERIFY(Store::committedText(Shell::document(app.root(1))).empty());
  app.command(CLOSE_DOCUMENT, 1);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);

  app.command(NEW_DOCUMENT);
  const loka::core::ItemId clean = documents.idAt(1);
  LOKA_VERIFY(app.ask(1).id == clean && !documents.find(clean) && app.liveCount() == 1);

  Store::uncommitted(text, "");
  app.settle();
  LOKA_VERIFY(text.fact()->get().state() == TEXT_DOCUMENT_MARKED);
  app.command(CLOSE_DOCUMENT);
  LOKA_VERIFY(!find(&root, "SmirkdownEdit.ConfirmClose") && status(root).find("Not now") != std::string::npos);
  LOKA_VERIFY(status(root).find("Counts pending.") != std::string::npos);
  Store::uncommitted(text, 0);
  app.settle();
  LOKA_VERIFY(status(root).find("Not now") == std::string::npos);
  Store::uncommitted(text, "");
  app.settle();
  const CloseAsk marked = app.ask();
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, marked.seq));
  LOKA_VERIFY(!find(&root, "SmirkdownEdit.ConfirmClose") && status(root).find("Not now") != std::string::npos);
  Store::uncommitted(text, 0);
  app.settle();

  const CloseAsk first = app.ask();
  const CloseAsk second = app.ask();
  LOKA_VERIFY(first.id == id && second.id == id && second.seq != first.seq);
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, second.seq));
  LOKA_VERIFY(find(&root, "SmirkdownEdit.ConfirmClose"));
  app.command(NEW_DOCUMENT);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);
  app.confirm(ConfirmResult::Cancel());
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, first.seq) && documents.find(id)->edited);
  LOKA_VERIFY(!find(&root, "SmirkdownEdit.ConfirmClose"));

  app.command(NEW_DOCUMENT);
  MainNode &other = app.root(1);
  TextDocument &otherText = Shell::document(other);
  Store::body(otherText, "keep this text");
  app.settle();
  const std::string unchangedStatus = status(root);
  for (unsigned composing = 0; composing < 2; ++composing)
  {
    const CloseAsk initiating = app.ask(1);
    const CloseAsk overlapping = app.ask(1);
    LOKA_VERIFY(initiating.seq != overlapping.seq
                && documents.closeAnswer().get() == CloseAnswer(overlapping.id, overlapping.seq));
    if (composing)
    {
      Store::uncommitted(otherText, "");
      app.settle();
      LOKA_VERIFY(otherText.fact()->get().state() == TEXT_DOCUMENT_MARKED);
      app.command(CLOSE_DOCUMENT, 1);
      LOKA_VERIFY(status(other).find("Not now") != std::string::npos);
    }
    app.confirm(ConfirmResult::Save(), 1);
    LOKA_VERIFY(app.liveCount() == 2 && documents.find(initiating.id) && documents.find(initiating.id)->edited);
    LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(initiating.id, initiating.seq));
    LOKA_VERIFY(Store::committedText(otherText) == "keep this text" && !find(&other, "SmirkdownEdit.ConfirmClose"));
    LOKA_VERIFY(status(other).find("Saving is not available in this build.") != std::string::npos);
    LOKA_VERIFY(status(root) == unchangedStatus);
  }
  Store::uncommitted(otherText, 0);
  app.settle();
  app.command(CLOSE_DOCUMENT, 1);
  app.confirm(ConfirmResult::Discard(), 1);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);

  const CloseAsk pending = app.ask();
  Store::uncommitted(text, "");
  app.settle();
  app.confirm(ConfirmResult::Discard());
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(id, pending.seq));
  LOKA_VERIFY(documents.find(id) && !find(&root, "SmirkdownEdit.ConfirmClose"));
  LOKA_VERIFY(status(root).find("Not now") != std::string::npos);
  Store::uncommitted(text, 0);
  app.settle();
  app.command(CLOSE_DOCUMENT);
  app.confirm(ConfirmResult::Cancel());
  LOKA_VERIFY(documents.find(id)->edited && !find(&root, "SmirkdownEdit.ConfirmClose"));

  for (unsigned i = 1; i < kMaxDocuments; ++i)
    app.command(NEW_DOCUMENT);
  app.command(NEW_DOCUMENT);
  LOKA_VERIFY(documents.count() == kMaxDocuments && app.liveCount() == kMaxDocuments);
  LOKA_VERIFY(status(root).find("Cannot open another document window.") != std::string::npos);
  LOKA_VERIFY(status(app.root(1)).find("Cannot open another document window.") == std::string::npos);
  while (documents.count() > 1)
    app.command(CLOSE_DOCUMENT, 1);

  // Deliver through the still-mounted window between withdrawal and admission.
  app.command(NEW_DOCUMENT);
  {
    loka::core::Operation turn;
    LOKA_VERIFY(root.props.documents()->close(documents.idAt(1)) == loka::core::EDIT_OK);
  }
  app.command(NEW_DOCUMENT, 1);
  LOKA_VERIFY(documents.count() == 1 && app.liveCount() == 1);
  app.command(NEW_DOCUMENT);
  Store::body(Shell::document(app.root(1)), "withdraw me");
  app.settle();
  const CloseAsk withdrawn = app.ask(1);
  const CloseAnswer previous = documents.closeAnswer().get();
  LOKA_VERIFY(previous != CloseAnswer(withdrawn.id, withdrawn.seq));
  {
    loka::core::Operation turn;
    LOKA_VERIFY(root.props.documents()->close(withdrawn.id) == loka::core::EDIT_OK);
  }
  app.confirm(ConfirmResult::Cancel(), 1);
  LOKA_VERIFY(documents.closeAnswer().get() == previous && documents.count() == 1 && app.liveCount() == 1);
  app.command(NEW_DOCUMENT);
  const loka::core::ItemId composing = documents.idAt(1);
  TextDocument &cleanText = Shell::document(app.root(1));
  Store::uncommitted(cleanText, "");
  app.settle();
  LOKA_VERIFY(cleanText.fact()->get().state() == TEXT_DOCUMENT_MARKED && !documents.find(composing)->edited);
  app.command(CLOSE_DOCUMENT, 1);
  LOKA_VERIFY(documents.find(composing) && status(app.root(1)).find("Not now") != std::string::npos);
  const CloseAsk composingAsk = app.ask(1);
  LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(composing, composingAsk.seq) && documents.find(composing));
  Store::uncommitted(cleanText, 0);
  app.settle();
  app.command(CLOSE_DOCUMENT, 1);
  LOKA_VERIFY(!documents.find(composing));

  app.command(CLOSE_DOCUMENT);
  app.confirm(ConfirmResult::Discard());
  LOKA_VERIFY(documents.count() == 0 && app.liveCount() == 0);
}
