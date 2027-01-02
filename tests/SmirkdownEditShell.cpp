#include "MyAppConfig.hpp"
#include "app/doc/Markdown.hpp"
#include "support/DocumentFixture.hpp"
#include "platform/StringUTF8.hpp"
#include "platform/null/NullApp.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include "support/Headless.hpp"
#include "support/LokaAllocFailure.hpp"
#include <algorithm>
#include <unistd.h>
#include <cerrno>
#include <sys/stat.h>
#include "app/text/Utf8Scan.hpp"
#include "testing/app/TextDocumentFileTestHooks.hpp"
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
  static Focused<int> focus(MainNode &root)
  {
    return root.focus_.state()->get();
  }
  static loka::core::State<Dialog> &dialog(MainNode &root)
  {
    return *root.dialog_.state();
  }
  // The whole Keyed generation retires even if the inner arm loses its policy.
  // Inspect the declaration separately from the presentation-lifetime pins.
  static void checkDialogPolicy(MainNode &root)
  {
    scene::NodeComposition declaration;
    root.declareDialog(declaration);
    scene::IBranchSeatDefinition *seat = declaration.root()->asBranchSeatDefinition();
    unsigned arm;
    LOKA_VERIFY(seat && seat->selectArm(arm));
    scene::IBranchPolicyScopeDefinition *scope = seat->armDefinition(arm)->asBranchPolicyScopeDefinition();
    LOKA_VERIFY(scope && scope->branchPolicies().destroyOnDetach);
  }
  static void complete(MainNode &root, const loka::file::File &file, TextDocumentResult result)
  {
    loka::core::Operation turn;
    loka::core::StateTrackerGuard guard(root.tracker());
    root.completeSave(root.dialog_.get(), *root.liveRow(), file, root.text_.fact()->get().textRevision(), result);
  }
  static void checkpointCurrentRevision(MainNode &root)
  {
    root.saved_ = SavePoint(root.text_.fact()->get().textRevision());
    LOKA_VERIFY(!root.edited());
  }
  static loka::core::String notice(MainNode &root)
  {
    return root.notice_.get();
  }
  static void onNextNotice(MainNode &root, void (*callback)(void *), void *data)
  {
    root.notice_.state()->bind(callback, data, false, true);
  }
  static Snapshot snapshot(MainNode &root)
  {
    return root.snapshot_.get();
  }
  static PageHandle capture(MainNode &root)
  {
    return root.blocks_.get();
  }
  static bool stale(MainNode &root)
  {
    return root.text_.fact()->get().state() != TEXT_DOCUMENT_READY
           || !root.snapshot_.get().at(root.text_.fact()->get().textRevision());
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

  typedef DocumentRoster<Document, kMaxDocuments> Rows;

  class CountingRoster : public Rows
  {
  public:
    CountingRoster()
        : declines(0)
    {
    }
    virtual void declineClose(const CloseAsk &ask)
    {
      ++this->declines;
      Rows::declineClose(ask);
    }
    unsigned declines;
  };

  // The shipping configuration owns a concrete roster. Mount the same root
  // against a forwarding roster for tests that distinguish calls from publications.
  class CountingConfig : public AppConfigurable
  {
  public:
    explicit CountingConfig(PlatformContext *context)
        : AppConfigurable(context)
    {
      this->rows.open(untitled());
    }
    virtual void compose(AppComposition &c)
    {
      c << DocumentWindows(this->rows, &window, this);
    }
    CountingRoster rows;

  private:
    static WindowProps window(loka::core::ItemId id, const Document &, void *data)
    {
      CountingConfig &config = *static_cast<CountingConfig *>(data);
      return WindowProps().visible(true).scene(scene::Boundary<MainNode>(
          MainProps().platformContext(config.getPlatformContext()).documents(&config.rows).document(id)));
    }
  };

  class AppFixture : public NullApp
  {
  public:
    explicit AppFixture(AppConfigurable *config)
        : NullApp(config)
    {
    }
    void admitWithoutReconciliation()
    {
      loka::core::Operation turn;
      turn.settle();
      this->admitAndApplyWindows();
      turn.close();
      this->reclaimWindows();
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
    void dispatch(FileCommand cmd, unsigned index = 0)
    {
      NullWindow *window = &this->window(index);
      NullMenuAttachment &menu = window->scenePlatformController()->menuAttachment();
      if (!menu.connected())
        LOKA_VERIFY(menu.open(*window->scene()->menuBar()));
      {
        loka::core::Operation turn;
        menu.dispatch(3 + cmd, window); // About and Quit precede File.
      }
    }
    void command(FileCommand cmd, unsigned index = 0)
    {
      this->dispatch(cmd, index);
      this->settle();
    }
    OpenFileDialogProps chooser(unsigned index = 0)
    {
      scene::Node *node = find(&this->root(index), "SmirkdownEdit.Save");
      if (!node)
        node = find(&this->root(index), "SmirkdownEdit.Open");
      LOKA_VERIFY(node && node->asOpenFileDialogNode());
      return node->asOpenFileDialogNode()->props;
    }
    DialogResultTransport::Registration *
    seal(const OpenFileDialogProps &props, const FileChooserResult &answer, unsigned index = 0)
    {
      NullWindow &w = this->window(index);
      DialogResultTransport::Registration *registration = w.dialogResults().reserve(props);
      DialogResultTransport::ReturnPort port(registration);
      LOKA_VERIFY(port.seal(answer) == &w);
      return registration;
    }
    void choose(const FileChooserResult &answer, unsigned index = 0)
    {
      DialogResultTransport::Registration *registration = this->seal(this->chooser(index), answer, index);
      this->settle();
      delete registration;
    }
    void confirm(const ConfirmResult &answer, unsigned index = 0)
    {
      scene::Node *node = find(&this->root(index), "SmirkdownEdit.ConfirmClose");
      LOKA_VERIFY(node && node->asConfirmDialogNode());
      NullWindow &w = this->window(index);
      DialogResultTransport::ConfirmRegistration *registration =
          w.dialogResults().reserve(node->asConfirmDialogNode()->props);
      DialogResultTransport::ConfirmReturnPort port(registration);
      LOKA_VERIFY(port.seal(answer) == &w);
      this->settle();
      delete registration;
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

  typedef FileChooserResult Choice;

  Choice target(const char *name)
  {
    return Choice::File(loka::file::File::Application() << loka::file::File(name));
  }

  std::string savedBytes(const std::string &path)
  {
    std::FILE *file = std::fopen(path.c_str(), "rb");
    LOKA_VERIFY(file);
    std::string result;
    int c;
    while ((c = std::fgetc(file)) != EOF)
      result += static_cast<char>(c);
    LOKA_VERIFY(!std::ferror(file) && std::fclose(file) == 0);
    return result;
  }

  // This callback runs inside delivery, before App applies the pending scene.
  void reenterSaveAs(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    LOKA_VERIFY(Shell::dialog(app.root()).get().kind() == Dialog::NONE);
    LOKA_VERIFY(app.chooser().options_.defaultName().equals(loka::core::String("Untitled.md")));
    app.dispatch(SAVE_AS_DOCUMENT);
  }

  void checkPublishingArm(void *data)
  {
    MainNode &root = *static_cast<MainNode *>(data);
    LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::SAVE_AS);
  }

  void beforeFailureNotice(void *data)
  {
    MainNode &root = *static_cast<MainNode *>(data);
    LOKA_VERIFY(root.props.documents()->find(root.props.document())->edited && Shell::notice(root).empty());
    checkPublishingArm(data);
  }
  void afterFailureNotice(void *data)
  {
    MainNode &root = *static_cast<MainNode *>(data);
    LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::NONE
                && Shell::notice(root).equals(loka::core::String("Not saved. The file may be incomplete.")));
  }
  class ChooserRetirement : public scene::NodeContext
  {
  public:
    explicit ChooserRetirement(bool &retired)
        : retired_(retired)
    {
    }
    virtual void onFactChanged(scene::NodeLifecycleFact, scene::NodeLifecycleFact next)
    {
      if (next == scene::NODE_FACT_RETIRED)
      {
        LOKA_VERIFY(this->owner()->lifecycleFact() == next);
        this->retired_ = true;
      }
    }

  private:
    bool &retired_;
  };

  struct CloseDuringSave
  {
    explicit CloseDuringSave(AppFixture &fixture)
        : app(fixture)
    {
    }
    AppFixture &app;
    CloseAsk ask;

    static void raise(void *data)
    {
      CloseDuringSave &probe = *static_cast<CloseDuringSave *>(data);
      MainNode &root = probe.app.root();
      LOKA_VERIFY(Shell::notice(root).equals(loka::core::String("Not saved. The file may be incomplete.")));
      LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::NONE
                  && root.props.documents()->find(root.props.document())->edited);
      probe.app.window(0).simulateCloseAsked();
      probe.ask = root.props.documents()->closeAsked().get();
      LOKA_VERIFY(probe.ask.id == root.props.document() && Shell::dialog(root).get().ask() == probe.ask);
    }
    static void afterChoice(void *data)
    {
      AppFixture &app = static_cast<CloseDuringSave *>(data)->app;
      LOKA_VERIFY(find(&app.root(), "SmirkdownEdit.Save") && !find(&app.root(), "SmirkdownEdit.ConfirmClose"));
      raise(data);
    }
    void cancelMounted()
    {
      MainNode &root = this->app.root();
      LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::CONFIRM && Shell::dialog(root).get().ask() == this->ask);
      this->app.settle();
      LOKA_VERIFY(find(&root, "SmirkdownEdit.ConfirmClose") && !this->ask.id.isNone());
      LOKA_VERIFY(root.props.documents()->closeAnswer().get() != CloseAnswer(this->ask.id, this->ask.seq));
      this->app.confirm(ConfirmResult::Cancel());
      LOKA_VERIFY(root.props.documents()->closeAnswer().get() == CloseAnswer(this->ask.id, this->ask.seq)
                  && !find(&root, "SmirkdownEdit.ConfirmClose") && root.props.documents()->find(this->ask.id));
    }
  };

  // The writer's one-shot between-pass hook lets the fixture change invocation
  // without recursively admitting a window during I/O.
  void cancelBetweenPasses(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    app.chooser().result_.set(Choice::Canceled(), true);
    LOKA_VERIFY(Shell::dialog(app.root()).get().kind() == Dialog::NONE);
  }
  void reopenBetweenPasses(void *data)
  {
    cancelBetweenPasses(data);
    static_cast<AppFixture *>(data)->dispatch(SAVE_AS_DOCUMENT);
  }
  void savePins()
  {
    char directory[] = "smirkdown-save-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string a = std::string(directory) + "/alpha.md";
    const std::string b = std::string(directory) + "/beta.md";
    const Choice alpha = target("alpha.md"), beta = target("beta.md");
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    CountingConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    TextDocument &text = Shell::document(root);
    DocumentRoster<Document, kMaxDocuments> &rows = *root.props.documents();
    const loka::core::ItemId id = root.props.document();
    const std::string body = "before\n\xc3\xa9\n";
    Store::body(text, body);
    app.settle();
    app.command(SAVE_DOCUMENT);
    Shell::checkDialogPolicy(root);
    OpenFileDialogProps props = app.chooser();
    LOKA_VERIFY(props.options_.purpose() == FILE_DIALOG_SAVE
                && props.options_.filter().compare(FileDialogFilter::DocumentType("Markdown", 8, "md", 2)) == 0
                && props.options_.defaultName().equals(loka::core::String("Untitled.md")));
    loka::core::EmitterState reenter;
    reenter.bind(&reenterSaveAs, &app, false);
    bool retired = false;
    scene::Node *chooser = find(&root, "SmirkdownEdit.Save");
    LOKA_VERIFY(!chooser->getContext() && chooser->adoptContext(new ChooserRetirement(retired)));
    props.onResult_ = &reenter;
    DialogResultTransport::Registration *first = app.seal(props, alpha);
    loka::core::State<loka::core::ListRevision> &revision =
        const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision());
    revision.bind(&checkPublishingArm, &root, false);
    app.settle();
    revision.unbind(&checkPublishingArm, &root);
    delete first;
    chooser = find(&root, "SmirkdownEdit.Save");
    LOKA_VERIFY(retired && chooser && chooser->lifecycleFact() == scene::NODE_FACT_ATTACHED);
    LOKA_VERIFY(savedBytes(a) == body && !rows.find(id)->edited && rows.find(id)->destination.compare(alpha.item) == 0
                && rows.find(id)->title.equals(loka::core::String("alpha.md")));
    LOKA_VERIFY(app.chooser().options_.defaultName().equals(rows.find(id)->title));
    // Retained props refresh redeclares root bindings while the delivered choice still occupies its channel.
    {
      loka::core::Operation turn;
      LOKA_VERIFY(scene::Boundary<MainNode>(root.props).applyPropsToNode(&root));
    }
    app.settle();
    LOKA_VERIFY(find(&root, "SmirkdownEdit.Save"));
    app.choose(Choice::Canceled());
    LOKA_VERIFY(!find(&root, "SmirkdownEdit.Save"));

    app.command(SAVE_AS_DOCUMENT);
    app.choose(beta);
    LOKA_VERIFY(rows.find(id)->destination.compare(beta.item) == 0 && savedBytes(b) == body
                && !find(&root, "SmirkdownEdit.Save"));
    app.command(SAVE_AS_DOCUMENT);
    LOKA_VERIFY(app.chooser().options_.defaultName().equals(loka::core::String("beta.md")));
    app.choose(alpha);
    LOKA_VERIFY(std::remove(b.c_str()) == 0);
    const Choice refusals[] = {Choice::Canceled(), Choice(), Choice::Error(17), Choice::Folder(beta.item)};
    for (unsigned i = 0; i < sizeof(refusals) / sizeof(refusals[0]); ++i)
    {
      app.command(SAVE_AS_DOCUMENT);
      app.choose(refusals[i]);
      LOKA_VERIFY(!find(&root, "SmirkdownEdit.Save") && !rows.find(id)->edited
                  && rows.find(id)->destination.compare(alpha.item) == 0 && savedBytes(a) == body
                  && access(b.c_str(), F_OK) == -1);
      if (refusals[i].kind == Choice::RESULT_ERROR)
        LOKA_VERIFY(status(root).find("Save dialog failed.") != std::string::npos);
    }

    for (unsigned i = 0; i < 2; ++i)
    {
      Store::uncommitted(text, "");
      app.settle();
      if (!i)
      {
        app.command(NEW_DOCUMENT);
        LOKA_VERIFY(rows.count() == 2);
        app.command(CLOSE_DOCUMENT, 1);
      }
      if (!i)
      {
        std::FILE *sentinel = std::fopen(a.c_str(), "wb");
        LOKA_VERIFY(sentinel && std::fputs("marked sentinel", sentinel) >= 0 && std::fclose(sentinel) == 0);
      }
      app.command(i ? SAVE_AS_DOCUMENT : SAVE_DOCUMENT);
      LOKA_VERIFY(savedBytes(a) == "marked sentinel");
      LOKA_VERIFY(status(root).find("Not now") != std::string::npos && !find(&root, "SmirkdownEdit.Save"));
      Store::uncommitted(text, 0);
      app.settle();
      LOKA_VERIFY(status(root).find("Not now") == std::string::npos);
    }

    app.command(SAVE_AS_DOCUMENT);
    scene::Node *mounted = find(&root, "SmirkdownEdit.Save");
    Store::uncommitted(text, "");
    app.settle();
    const CloseAsk busy = app.ask();
    app.command(SAVE_DOCUMENT);
    app.command(SAVE_AS_DOCUMENT);
    LOKA_VERIFY(rows.closeAnswer().get() == CloseAnswer(id, busy.seq) && find(&root, "SmirkdownEdit.Save") == mounted
                && status(root).find("Not now") == std::string::npos);
    app.choose(beta);
    LOKA_VERIFY(!find(&root, "SmirkdownEdit.Save") && status(root).find("Not now") != std::string::npos
                && access(b.c_str(), F_OK) == -1 && savedBytes(a) == "marked sentinel" && !rows.find(id)->edited);
    Store::uncommitted(text, 0);
    app.settle();
    app.command(SAVE_AS_DOCUMENT);
    app.choose(alpha); // own destination is allowed
    LOKA_VERIFY(!rows.find(id)->edited && Shell::notice(root).empty());

    // Pass one reads the small document then END. Pass two fails after B was truncated.
    app.command(SAVE_AS_DOCUMENT);
    revision.bind(&beforeFailureNotice, &root, false);
    Shell::dialog(root).bind(&afterFailureNotice, &root, false, true);
    testing::failTextChunkReadsAfter(2, 1);
    const unsigned beforeClose = config.rows.declines;
    CloseDuringSave trailingClose(app);
    loka::core::EmitterState afterChoice;
    afterChoice.bind(&CloseDuringSave::afterChoice, &trailingClose, false);
    OpenFileDialogProps failingChooser = app.chooser();
    failingChooser.onResult_ = &afterChoice;
    DialogResultTransport::Registration *failure = app.seal(failingChooser, beta);
    app.settle();
    delete failure;
    revision.unbind(&beforeFailureNotice, &root);
    LOKA_VERIFY(rows.find(id)->edited && rows.find(id)->destination.compare(alpha.item) == 0
                && rows.find(id)->title.equals(loka::core::String("alpha.md")) && savedBytes(b).empty());
    LOKA_VERIFY(status(root).find("Not saved. The file may be incomplete.") != std::string::npos);
    Shell::checkDialogPolicy(root);
    LOKA_VERIFY(find(&root, "SmirkdownEdit.ConfirmClose")
                    ->asConfirmDialogNode()
                    ->props.options_.message()
                    .equals(loka::core::String("Save changes to alpha.md?")));
    LOKA_VERIFY(config.rows.declines == beforeClose);
    trailingClose.cancelMounted();
    LOKA_VERIFY(config.rows.declines == beforeClose + 1);
    Store::body(text, "fresh");
    app.settle();
    app.command(SAVE_DOCUMENT);
    LOKA_VERIFY(savedBytes(a) == "fresh" && savedBytes(b).empty() && !rows.find(id)->edited
                && status(root).find("Not saved") == std::string::npos);

    // Real first-pass refusal preserves the trusted checkpoint and both destinations.
    app.command(SAVE_AS_DOCUMENT);
    testing::failTextChunkReads(1);
    app.choose(beta);
    LOKA_VERIFY(!rows.find(id)->edited && savedBytes(b).empty() && savedBytes(a) == "fresh"
                && status(root).find("Not saved. Out of memory.") != std::string::npos);

    const TextDocumentResult failures[] = {TEXT_DOCUMENT_OPEN_FAILED,
                                           TEXT_DOCUMENT_FLUSH_FAILED,
                                           TEXT_DOCUMENT_PREPARE_FAILED,
                                           TEXT_DOCUMENT_CLOSE_FAILED};
    for (unsigned i = 0; i < sizeof(failures) / sizeof(failures[0]); ++i)
    {
      if (failures[i] == TEXT_DOCUMENT_FLUSH_FAILED)
      {
        struct stat device;
        if (stat("/dev/full", &device) != 0)
        {
          LOKA_VERIFY(errno == ENOENT);
          std::puts("[skip] /dev/full absent: real SmirkdownEdit FLUSH_FAILED");
          continue;
        }
        LOKA_VERIFY(S_ISCHR(device.st_mode));
      }
      app.command(SAVE_AS_DOCUMENT);
      if (failures[i] == TEXT_DOCUMENT_OPEN_FAILED)
        app.choose(target("missing/child.md"));
      else if (failures[i] == TEXT_DOCUMENT_FLUSH_FAILED)
      {
        LOKA_VERIFY(symlink("/dev/full", (std::string(directory) + "/full").c_str()) == 0);
        app.choose(target("full"));
        LOKA_VERIFY(unlink((std::string(directory) + "/full").c_str()) == 0);
      }
      else
        Shell::complete(root, beta.item, failures[i]); // Generic prepare always succeeds; no fclose failure injector.
      LOKA_VERIFY(rows.find(id)->edited && rows.find(id)->destination.compare(alpha.item) == 0
                  && status(root).find("Not saved. The file may be incomplete.") != std::string::npos);
      app.dispatch(CLOSE_DOCUMENT);
      LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::CONFIRM);
      app.settle();
      app.confirm(ConfirmResult::Cancel());
      app.command(SAVE_DOCUMENT);
      LOKA_VERIFY(!rows.find(id)->edited && status(root).find("Not saved") == std::string::npos);
    }

    app.command(SAVE_AS_DOCUMENT);
    Shell::complete(root, beta.item, TEXT_DOCUMENT_CAPACITY);
    app.settle();
    LOKA_VERIFY(!rows.find(id)->edited && rows.find(id)->destination.compare(alpha.item) == 0
                && !find(&root, "SmirkdownEdit.Save")
                && Shell::notice(root).equals(loka::core::String("Not saved. Document error ")
                                              + loka::core::String::FromInt(TEXT_DOCUMENT_CAPACITY)));

    Store::body(text, "latest");
    app.settle();
    LOKA_VERIFY(rows.find(id)->edited && rows.find(id)->destination.compare(alpha.item) == 0
                && rows.find(id)->title.equals(loka::core::String("alpha.md")));
    app.command(SAVE_DOCUMENT);
    LOKA_VERIFY(savedBytes(a) == "latest" && !rows.find(id)->edited);

    app.command(SAVE_AS_DOCUMENT);
    testing::observeTextDocumentSavePasses(&cancelBetweenPasses, &app);
    app.choose(beta);
    LOKA_VERIFY(rows.find(id)->destination.compare(beta.item) == 0
                && rows.find(id)->title.equals(loka::core::String("beta.md")));
    app.command(SAVE_AS_DOCUMENT);
    const Dialog initiating = Shell::dialog(root).get();
    testing::observeTextDocumentSavePasses(&reopenBetweenPasses, &app);
    app.choose(alpha);
    LOKA_VERIFY(rows.find(id)->destination.compare(alpha.item) == 0
                && Shell::dialog(root).get().kind() == Dialog::SAVE_AS && Shell::dialog(root).get() != initiating
                && find(&root, "SmirkdownEdit.Save"));
    app.choose(Choice::Canceled());
    LOKA_VERIFY(savedBytes(b) == "latest");

    app.command(NEW_DOCUMENT);
    Store::body(Shell::document(app.root(1)), "second");
    app.settle();
    app.command(SAVE_AS_DOCUMENT, 1);
    const OpenFileDialogProps secondProps = app.chooser(1);
    app.choose(target("alpha.md"), 1);
    LOKA_VERIFY(savedBytes(a) == "latest" && rows.find(rows.idAt(1))->edited
                && !rows.find(rows.idAt(1))->hasDestination()
                && status(app.root(1)).find("That file is open in another window.") != std::string::npos
                && !find(&app.root(1), "SmirkdownEdit.Save"));

    // A stale channel delivered under CONFIRM cannot perform Save As or consume the ask.
    app.ask(1);
    DialogResultTransport::Registration *stale = app.seal(secondProps, beta, 1);
    app.settle();
    delete stale;
    LOKA_VERIFY(savedBytes(b) == "latest" && find(&app.root(1), "SmirkdownEdit.ConfirmClose"));
    {
      loka::core::Operation turn;
      LOKA_VERIFY(scene::Boundary<MainNode>(app.root(1).props).applyPropsToNode(&app.root(1)));
    }
    app.settle();
    LOKA_VERIFY(find(&app.root(1), "SmirkdownEdit.ConfirmClose"));
    const ConfirmDialogProps confirm = find(&app.root(1), "SmirkdownEdit.ConfirmClose")->asConfirmDialogNode()->props;
    DialogResultTransport::ConfirmRegistration *noChoice = app.window(1).dialogResults().reserve(confirm);
    {
      DialogResultTransport::ConfirmReturnPort port(noChoice);
      LOKA_VERIFY(!port.seal(ConfirmResult::none()));
    }
    delete noChoice;
    {
      loka::core::Operation turn;
      // Transport rejects NONE. Exercise the defensive exit at the mounted channel.
      ConfirmDialogProps mountedProps = confirm;
      mountedProps.result_.set(ConfirmResult::none(), true);
    }
    app.settle();
    LOKA_VERIFY(!find(&app.root(1), "SmirkdownEdit.ConfirmClose"));
    app.ask(1);
    app.confirm(ConfirmResult::Error(9), 1);
    LOKA_VERIFY(status(app.root(1)).find("Confirmation dialog failed.") != std::string::npos
                && !find(&app.root(1), "SmirkdownEdit.ConfirmClose"));
    app.command(SAVE_AS_DOCUMENT, 1);
    DialogResultTransport::ConfirmRegistration *wrong = app.window(1).dialogResults().reserve(confirm);
    DialogResultTransport::ConfirmReturnPort wrongPort(wrong);
    LOKA_VERIFY(wrongPort.seal(ConfirmResult::Discard()) == &app.window(1));
    app.settle();
    delete wrong;
    LOKA_VERIFY(app.liveCount() == 2 && app.chooser(1).options_.purpose() == FILE_DIALOG_SAVE);

    Store::body(Shell::document(app.root(1)), std::string(1100, 'x') + "\xff");
    app.settle();
    app.choose(beta, 1);
    LOKA_VERIFY(status(app.root(1)).find("Not saved. Not a text file.") != std::string::npos
                && rows.find(rows.idAt(1))->edited && savedBytes(b) == "latest");
    Store::body(Shell::document(app.root(1)), "second");
    app.settle();
    app.command(SAVE_AS_DOCUMENT, 1);
    // H11 seals the real window return port while live, then removes the roster row before admission.
    std::FILE *sentinel = std::fopen(b.c_str(), "wb");
    LOKA_VERIFY(sentinel && std::fputs("withdrawn", sentinel) >= 0 && std::fclose(sentinel) == 0);
    DialogResultTransport::Registration *pending = app.seal(app.chooser(1), beta, 1);
    LOKA_VERIFY(rows.close(rows.idAt(1)) == loka::core::EDIT_OK);
    app.settle();
    delete pending;
    LOKA_VERIFY(savedBytes(b) == "withdrawn" && app.liveCount() == 1 && rows.count() == 1);
    LOKA_VERIFY(std::remove(a.c_str()) == 0 && std::remove(b.c_str()) == 0 && rmdir(directory) == 0);
  }

  struct WriteObservers
  {
    AppFixture &app;
    const CountingRoster &rows;
    bool chooser, fail;
    unsigned busyAsks;
    CloseAsk releaseAsk;

    void askWhileBusy()
    {
      MainNode &root = this->app.root();
      const CloseAsk previous = this->rows.closeAsked().get();
      ++this->busyAsks;
      this->app.window(0).simulateCloseAsked();
      const CloseAsk ask = this->rows.closeAsked().get();
      LOKA_VERIFY(ask.id == root.props.document() && ask.seq != previous.seq);
      LOKA_VERIFY(this->rows.declines == this->busyAsks
                  && this->rows.closeAnswer().get() == CloseAnswer(ask.id, ask.seq) && this->rows.find(ask.id));
    }

    static void row(void *data)
    {
      WriteObservers &probe = *static_cast<WriteObservers *>(data);
      LOKA_VERIFY(probe.busyAsks == 0);
      probe.askWhileBusy();
    }
    static void notice(void *data)
    {
      WriteObservers &probe = *static_cast<WriteObservers *>(data);
      LOKA_VERIFY(probe.busyAsks == 1);
      probe.askWhileBusy();
    }
    static void released(void *data)
    {
      WriteObservers &probe = *static_cast<WriteObservers *>(data);
      MainNode &root = probe.app.root();
      const CountingRoster &rows = probe.rows;
      const loka::core::ItemId id = root.props.document();
      LOKA_VERIFY(probe.busyAsks == 2 && Shell::dialog(root).get().kind() == Dialog::NONE);
      LOKA_VERIFY(rows.find(id)->edited == probe.fail
                  && Shell::notice(root).equals(probe.fail
                                                    ? loka::core::String("Not saved. The file may be incomplete.")
                                                    : loka::core::String()));
      probe.app.dispatch(NEW_DOCUMENT);
      LOKA_VERIFY(rows.count() == 2 && rows.find(id));
      const CloseAsk previous = rows.closeAsked().get();
      probe.app.window(0).simulateCloseAsked();
      probe.releaseAsk = rows.closeAsked().get();
      LOKA_VERIFY(probe.releaseAsk.id == id && probe.releaseAsk.seq != previous.seq && probe.rows.declines == 2);
    }
    static void bindDuringWrite(void *data)
    {
      WriteObservers &probe = *static_cast<WriteObservers *>(data);
      MainNode &root = probe.app.root();
      const Dialog invocation = Shell::dialog(root).get();
      LOKA_VERIFY(invocation.kind() == (probe.chooser ? Dialog::SAVE_AS : Dialog::WRITING));
      probe.app.dispatch(NEW_DOCUMENT);
      LOKA_VERIFY(root.props.documents()->count() == 1 && Shell::dialog(root).get() == invocation);
      const_cast<loka::core::State<loka::core::ListRevision> &>(root.props.documents()->revision())
          .bind(&row, data, false, true);
      Shell::onNextNotice(root, &notice, data);
      Shell::dialog(root).bind(&released, data, false, true);
      if (probe.fail)
        testing::failTextChunkReads(1);
    }
  };

  void asksDuringWrite(bool chooser, bool fail)
  {
    char directory[] = "smirkdown-observers-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string path = std::string(directory) + "/file.md";
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    CountingConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    Store::body(Shell::document(root), "saved body");
    app.settle();
    app.command(SAVE_DOCUMENT);
    app.choose(target("file.md"));
    const DocumentRoster<Document, kMaxDocuments> &rows = *root.props.documents();
    // Ensure both failure and success change the notice and actually notify.
    app.command(SAVE_AS_DOCUMENT);
    app.choose(Choice::Error(1));
    WriteObservers probe = {app, config.rows, chooser, fail, 0, CloseAsk::none()};
    testing::observeTextDocumentSavePasses(&WriteObservers::bindDuringWrite, &probe);
    if (probe.chooser)
    {
      app.command(SAVE_AS_DOCUMENT);
      app.choose(target("file.md"));
    }
    else
      app.command(SAVE_DOCUMENT);
    LOKA_VERIFY(probe.busyAsks == 2 && probe.rows.declines == 2 && !probe.releaseAsk.id.isNone());
    if (fail)
    {
      LOKA_VERIFY(rows.find(probe.releaseAsk.id) && Shell::dialog(root).get().ask() == probe.releaseAsk
                  && find(&root, "SmirkdownEdit.ConfirmClose"));
      app.confirm(ConfirmResult::Cancel());
      LOKA_VERIFY(probe.rows.declines == 3
                  && rows.closeAnswer().get() == CloseAnswer(probe.releaseAsk.id, probe.releaseAsk.seq)
                  && rows.find(probe.releaseAsk.id)->edited && !find(&root, "SmirkdownEdit.ConfirmClose"));
    }
    else
      LOKA_VERIFY(!rows.find(probe.releaseAsk.id) && rows.count() == 1 && app.liveCount() == 1);
    LOKA_VERIFY(savedBytes(path) == (fail ? "" : "saved body"));
    LOKA_VERIFY(std::remove(path.c_str()) == 0 && rmdir(directory) == 0);
  }

  // Section 2.7: keep this window's roster update on the stack solely to exercise
  // the example's refusal branch. Pumping admission here would deliver too late.
  void duringRosterUpdate(MainNode &root, void (*action)(void *), void *data)
  {
    Rows &rows = *root.props.documents();
    const loka::core::ItemId id = root.props.document();
    const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision()).bind(action, data, false, true);
    loka::core::Operation turn;
    LOKA_VERIFY(rows.update(id, *rows.find(id)) == loka::core::EDIT_OK);
  }

  void confirmSaveDuringUpdate(void *data)
  {
    static_cast<AppFixture *>(data)->confirm(ConfirmResult::Save());
  }

  struct BusyClose
  {
    AppFixture &app;
    CountingRoster &rows;
    Dialog carried;

    static void compete(void *data)
    {
      BusyClose &probe = *static_cast<BusyClose *>(data);
      const Dialog invocation = Shell::dialog(probe.app.root()).get();
      const unsigned before = probe.rows.declines;
      const unsigned count = probe.rows.count();
      LOKA_VERIFY(invocation == probe.carried && invocation.busy());
      probe.app.dispatch(NEW_DOCUMENT);
      probe.app.window(0).simulateCloseAsked();
      const CloseAsk busy = probe.rows.closeAsked().get();
      LOKA_VERIFY(busy.id == probe.carried.ask().id && busy.seq != probe.carried.ask().seq
                  && probe.rows.closeAnswer().get() == CloseAnswer(busy.id, busy.seq)
                  && probe.rows.declines == before + 1 && probe.rows.count() == count
                  && Shell::dialog(probe.app.root()).get() == invocation);
    }
  };

  struct SavePublications
  {
    MainNode &root;
    loka::file::File destination;
    const char *oldNotice;
    enum Phase
    {
      WAITING,
      ROW_UPDATED,
      NOTICE_CLEARED
    } phase;

    static void rowUpdated(void *data)
    {
      SavePublications &probe = *static_cast<SavePublications *>(data);
      const Document *row = probe.root.props.documents()->find(probe.root.props.document());
      LOKA_VERIFY(probe.phase == WAITING && row && !row->edited && row->destination.compare(probe.destination) == 0
                  && row->title.equals(probe.destination.name()) && Shell::dialog(probe.root).get().closesAfterSave()
                  && Shell::notice(probe.root).equals(loka::core::String(probe.oldNotice)));
      probe.phase = ROW_UPDATED;
    }

    static void noticeCleared(void *data)
    {
      SavePublications &probe = *static_cast<SavePublications *>(data);
      LOKA_VERIFY(probe.phase == ROW_UPDATED && probe.root.props.documents()->find(probe.root.props.document())
                  && Shell::dialog(probe.root).get().closesAfterSave() && Shell::notice(probe.root).empty());
      probe.phase = NOTICE_CLEARED;
    }

    void observe()
    {
      const_cast<loka::core::State<loka::core::ListRevision> &>(this->root.props.documents()->revision())
          .bind(&rowUpdated, this, false, true);
      Shell::onNextNotice(this->root, &noticeCleared, this);
    }
  };

  void saveForCloseWithDestination()
  {
    char directory[] = "smirkdown-confirm-save-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string path = std::string(directory) + "/saved.md";
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    CountingConfig config(&context);
    CountingRoster &rows = config.rows;
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    const loka::core::ItemId id = root.props.document();
    Store::body(Shell::document(root), "original");
    app.settle();
    app.command(SAVE_DOCUMENT);
    app.choose(target("saved.md"));
    Store::body(Shell::document(root), "changed");
    app.settle();

    const CloseAsk marked = app.ask();
    Store::uncommitted(Shell::document(root), "");
    app.settle();
    app.confirm(ConfirmResult::Save());
    LOKA_VERIFY(rows.declines == 1 && rows.closeAnswer().get() == CloseAnswer(id, marked.seq) && rows.find(id)->edited
                && savedBytes(path) == "original" && Shell::notice(root).equals(compositionNotice()));
    Store::uncommitted(Shell::document(root), 0);
    app.settle();

    const CloseAsk failed = app.ask();
    // Mount the question while edited, then isolate trust from revision mismatch for the failed write.
    Shell::checkpointCurrentRevision(root);
    testing::failTextChunkReadsAfter(2, 1);
    app.confirm(ConfirmResult::Save());
    LOKA_VERIFY(rows.declines == 2 && rows.closeAnswer().get() == CloseAnswer(id, failed.seq) && rows.find(id)
                && savedBytes(path).empty()
                && Shell::notice(root).equals(loka::core::String("Not saved. The file may be incomplete.")));

    const CloseAsk refused = app.ask();
    LOKA_VERIFY(refused != failed && rows.find(id) && rows.find(id)->edited
                && find(&root, "SmirkdownEdit.ConfirmClose"));
    // Hold this row's roster publication across result delivery to force the real removal refusal.
    duringRosterUpdate(root, &confirmSaveDuringUpdate, &app);
    app.settle();
    LOKA_VERIFY(rows.declines == 3 && rows.closeAnswer().get() == CloseAnswer(id, refused.seq) && rows.find(id)
                && savedBytes(path) == "changed" && Shell::notice(root).empty()
                && Shell::dialog(root).get().kind() == Dialog::NONE);

    Store::body(Shell::document(root), "final edit");
    app.settle();
    app.command(SAVE_AS_DOCUMENT);
    app.choose(Choice::Error(1));
    LOKA_VERIFY(!Shell::notice(root).empty());
    const unsigned before = rows.declines;
    const CloseAsk closing = app.ask();
    BusyClose competitor = {app, rows, Shell::dialog(root).get()};
    LOKA_VERIFY(competitor.carried.kind() == Dialog::CONFIRM && competitor.carried.ask() == closing);
    SavePublications publications = {root, target("saved.md").item, "Save dialog failed.", SavePublications::WAITING};
    publications.observe();
    testing::observeTextDocumentSavePasses(&BusyClose::compete, &competitor);
    app.confirm(ConfirmResult::Save());
    LOKA_VERIFY(publications.phase == SavePublications::NOTICE_CLEARED);
    LOKA_VERIFY(!rows.find(id) && app.liveCount() == 0 && rows.declines == before + 1
                && savedBytes(path) == "final edit");
    LOKA_VERIFY(std::remove(path.c_str()) == 0 && rmdir(directory) == 0);
  }

  void saveForCloseThroughChooser()
  {
    char directory[] = "smirkdown-chooser-close-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string path = std::string(directory) + "/draft.md", other = std::string(directory) + "/other.md";
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    CountingConfig config(&context);
    CountingRoster &rows = config.rows;
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    const loka::core::ItemId id = root.props.document();
    app.command(NEW_DOCUMENT);
    Store::body(Shell::document(app.root(1)), "other window");
    app.settle();
    app.command(SAVE_DOCUMENT, 1);
    app.choose(target("other.md"), 1);
    Store::body(Shell::document(root), "untitled edit");
    app.settle();
    const Choice draft = target("draft.md");
    const struct
    {
      Choice choice;
      bool marked;
      const char *notice;
    } refused[] = {{Choice::Canceled(), false, ""},
                   {Choice(), false, ""},
                   {Choice::Error(1), false, "Save dialog failed."},
                   {Choice::Folder(draft.item), false, "Choose a file to save."},
                   {target("other.md"), false, "That file is open in another window."},
                   {draft, true, "Not now. Finish text composition first."},
                   {target("missing/draft.md"), false, "Not saved. The file may be incomplete."}};
    for (unsigned i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i)
    {
      const unsigned before = rows.declines;
      const CloseAsk ask = app.ask();
      const Dialog confirm = Shell::dialog(root).get();
      app.confirm(ConfirmResult::Save());
      LOKA_VERIFY(rows.find(id) && rows.declines == before && app.chooser().options_.purpose() == FILE_DIALOG_SAVE
                  && Shell::dialog(root).get().ask() == ask
                  && Shell::dialog(root).get().next(Dialog::NONE) != confirm.next(Dialog::NONE));
      if (refused[i].marked)
      {
        Store::uncommitted(Shell::document(root), "");
        app.settle();
      }
      app.choose(refused[i].choice);
      LOKA_VERIFY(rows.declines == before + 1 && rows.closeAnswer().get() == CloseAnswer(id, ask.seq) && rows.find(id)
                  && rows.find(id)->edited && !rows.find(id)->hasDestination()
                  && Shell::dialog(root).get().kind() == Dialog::NONE && !find(&root, "SmirkdownEdit.Save")
                  && savedBytes(other) == "other window" && access(path.c_str(), F_OK) == -1 && errno == ENOENT);
      LOKA_VERIFY(Shell::notice(root).equals(loka::core::String(refused[i].notice)));
      if (refused[i].marked)
      {
        Store::uncommitted(Shell::document(root), 0);
        app.settle();
      }
    }

    const unsigned before = rows.declines;
    const CloseAsk closing = app.ask();
    app.confirm(ConfirmResult::Save());
    BusyClose probe = {app, rows, Shell::dialog(root).get()};
    LOKA_VERIFY(probe.carried.kind() == Dialog::SAVE_AS_FOR_CLOSE && probe.carried.ask() == closing);
    SavePublications publications = {
        root, draft.item, "Not saved. The file may be incomplete.", SavePublications::WAITING};
    publications.observe();
    {
      loka::core::Operation turn;
      BusyClose::compete(&probe);
    }
    testing::observeTextDocumentSavePasses(&BusyClose::compete, &probe);
    app.choose(draft);
    LOKA_VERIFY(publications.phase == SavePublications::NOTICE_CLEARED);
    LOKA_VERIFY(rows.declines == before + 2 && !rows.find(id) && rows.count() == 1 && app.liveCount() == 1
                && savedBytes(path) == "untitled edit" && savedBytes(other) == "other window");

    // A menu close has no native sequence, but still carries the close continuation.
    app.command(NEW_DOCUMENT);
    Store::body(Shell::document(app.root(1)), "menu edit");
    app.settle();
    app.command(CLOSE_DOCUMENT, 1);
    app.confirm(ConfirmResult::Save(), 1);
    app.choose(draft, 1);
    LOKA_VERIFY(rows.declines == before + 2 && app.liveCount() == 1 && savedBytes(path) == "menu edit");

    app.command(NEW_DOCUMENT);
    Store::body(Shell::document(app.root(1)), "withdrawn edit");
    app.settle();
    const CloseAsk withdrawn = app.ask(1);
    app.confirm(ConfirmResult::Save(), 1);
    const Dialog pendingDialog = Shell::dialog(app.root(1)).get();
    LOKA_VERIFY(pendingDialog.kind() == Dialog::SAVE_AS_FOR_CLOSE && pendingDialog.ask() == withdrawn);
    const unsigned beforeWithdrawal = rows.declines;
    const CloseAnswer previous = rows.closeAnswer().get();
    DialogResultTransport::Registration *late = app.seal(app.chooser(1), draft, 1);
    LOKA_VERIFY(rows.close(withdrawn.id) == loka::core::EDIT_OK);
    app.settle();
    delete late;
    LOKA_VERIFY(rows.declines == beforeWithdrawal && rows.closeAnswer().get() == previous && !rows.find(withdrawn.id)
                && app.liveCount() == 1 && savedBytes(path) == "menu edit");
    LOKA_VERIFY(std::remove(path.c_str()) == 0 && std::remove(other.c_str()) == 0 && rmdir(directory) == 0);
  }

  void askOnClose(void *data)
  {
    static_cast<AppFixture *>(data)->window(0).simulateCloseAsked();
  }

  void discardDuringUpdate(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    ConfirmDialogProps props = find(&app.root(), "SmirkdownEdit.ConfirmClose")->asConfirmDialogNode()->props;
    props.result_.set(ConfirmResult::Discard(), true);
  }

  void askAtDiscardRelease(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    MainNode &root = app.root();
    Rows &rows = *root.props.documents();
    app.window(0).simulateCloseAsked();
    const CloseAsk fresh = rows.closeAsked().get();
    LOKA_VERIFY(!rows.find(root.props.document())
                || (fresh.id == root.props.document() && rows.closeAnswer().get() == CloseAnswer(fresh.id, fresh.seq)
                    && Shell::dialog(root).get().kind() != Dialog::CONFIRM));
  }

  void confirmDuringRemoval(void *data)
  {
    MainNode &root = *static_cast<MainNode *>(data);
    LOKA_VERIFY(!root.props.documents()->find(root.props.document())
                && Shell::dialog(root).get().kind() == Dialog::CONFIRM);
  }

  void removalPins()
  {
    NullPlatformContext context;
    CountingConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    CountingRoster &rows = config.rows;
    const loka::core::ItemId id = root.props.document();
    const loka::core::State<CloseAnswer> &answer = rows.closeAnswer();
    // A clean native ask has no mounted confirmation from which to recover its sequence.
    duringRosterUpdate(root, &askOnClose, &app);
    const CloseAsk clean = rows.closeAsked().get();
    LOKA_VERIFY(clean.id == id && rows.declines == 1 && answer.get() == CloseAnswer(id, clean.seq) && rows.find(id));

    Store::body(Shell::document(root), "edited");
    app.settle();
    const CloseAsk canceled = app.ask();
    const unsigned beforeCancel = rows.declines;
    app.confirm(ConfirmResult::Cancel());
    LOKA_VERIFY(rows.declines == beforeCancel + 1 && answer.get() == CloseAnswer(id, canceled.seq) && rows.find(id));

    const CloseAsk original = app.ask();
    const unsigned beforeBusy = rows.declines;
    const CloseAsk busy = app.ask(); // The latest ask differs from the one the mounted confirmation carries.
    LOKA_VERIFY(rows.declines == beforeBusy + 1 && answer.get() == CloseAnswer(busy.id, busy.seq));
    const unsigned beforeDiscard = rows.declines;
    duringRosterUpdate(root, &discardDuringUpdate, &app);
    app.settle();
    LOKA_VERIFY(rows.declines == beforeDiscard + 1 && answer.get() == CloseAnswer(original.id, original.seq)
                && rows.find(id) && Shell::dialog(root).get().kind() == Dialog::NONE
                && !find(&root, "SmirkdownEdit.ConfirmClose"));

    const unsigned beforeAccepted = rows.declines;
    app.ask();
    Shell::dialog(root).bind(&askAtDiscardRelease, &app, false, true);
    const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision())
        .bind(&confirmDuringRemoval, &root, false, true);
    app.confirm(ConfirmResult::Discard());
    LOKA_VERIFY(!rows.find(id) && app.liveCount() == 0 && rows.declines == beforeAccepted);
  }

  void withdrawAtWriting(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    MainNode &root = app.root();
    LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::WRITING);
    LOKA_VERIFY(root.props.documents()->close(root.props.document()) == loka::core::EDIT_OK);
  }

  void retargetAtWriting(void *data)
  {
    MainNode &root = static_cast<AppFixture *>(data)->root();
    LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::WRITING);
    Document row = *root.props.documents()->find(root.props.document());
    row.destination = target("other.md").item;
    LOKA_VERIFY(root.props.documents()->update(root.props.document(), row) == loka::core::EDIT_OK);
  }

  void markAtWriting(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    MainNode &root = app.root();
    LOKA_VERIFY(Shell::dialog(root).get().kind() == Dialog::WRITING);
    TextDocument &text = Shell::document(root);
    Store::uncommitted(text, "");
    Store::complete(app.window(0).scene()->textDocuments(), *app.window(0).scenePlatformController());
    LOKA_VERIFY(text.fact()->get().state() == TEXT_DOCUMENT_MARKED);
  }

#ifdef NDEBUG
  void chooseDuringUpdate(void *data)
  {
    // Section 2.7 E1 violation: use the mounted result channel to reach the
    // refused update without recursively admitting the window.
    static_cast<AppFixture *>(data)->chooser().result_.set(target("other.md"), true);
  }
#endif

  void writeEntryPins()
  {
    char directory[] = "smirkdown-entry-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string path = std::string(directory) + "/old.md";
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    Rows &rows = *root.props.documents();
    const loka::core::ItemId id = root.props.document();
    Store::body(Shell::document(root), "sentinel");
    app.settle();
    app.command(SAVE_DOCUMENT);
    app.choose(target("old.md"));
    Store::body(Shell::document(root), "replacement");
    app.settle();
    Shell::dialog(root).bind(&markAtWriting, &app, false, true);
    app.command(SAVE_DOCUMENT);
    LOKA_VERIFY(savedBytes(path) == "sentinel" && status(root).find("Not now") != std::string::npos
                && Shell::dialog(root).get().kind() == Dialog::NONE);
    Store::uncommitted(Shell::document(root), 0);
    app.settle();

#ifdef NDEBUG
    app.command(SAVE_AS_DOCUMENT);
    duringRosterUpdate(root, &chooseDuringUpdate, &app);
    app.settle();
    const std::string other = std::string(directory) + "/other.md";
    LOKA_VERIFY(savedBytes(other) == "replacement" && savedBytes(path) == "sentinel"
                && root.props.documents()->find(root.props.document())->destination.compare(target("old.md").item)
                       == 0);
    LOKA_VERIFY(Shell::notice(root).equals(
        loka::core::String("Saved, but this window could not record the new file. Use Save As again.")));
    app.command(CLOSE_DOCUMENT);
    LOKA_VERIFY(rows.find(id) && find(&root, "SmirkdownEdit.ConfirmClose"));
    app.confirm(ConfirmResult::Cancel());
    LOKA_VERIFY(std::remove(other.c_str()) == 0);
#else
    std::puts("[skip] changed-destination projection refusal asserts in debug; recovery runs in testing-release");
#endif

    Shell::dialog(root).bind(&retargetAtWriting, &app, false, true);
    app.command(SAVE_DOCUMENT);
    LOKA_VERIFY(savedBytes(path) == "sentinel" && Shell::dialog(root).get().kind() == Dialog::NONE);
    Document row = *rows.find(id);
    row.destination = target("old.md").item;
    LOKA_VERIFY(rows.update(id, row) == loka::core::EDIT_OK);
    Shell::dialog(root).bind(&withdrawAtWriting, &app, false, true);
    app.dispatch(SAVE_DOCUMENT);
    LOKA_VERIFY(!rows.find(id) && Shell::dialog(root).get().kind() == Dialog::NONE && savedBytes(path) == "sentinel");
    app.settle();
    LOKA_VERIFY(app.liveCount() == 0 && std::remove(path.c_str()) == 0 && rmdir(directory) == 0);
  }

  // Section 2.7: this existing R-B pin enters B through its mounted menu while A's roster update still owns
  // publication.
  void failOtherWindowSave(void *data)
  {
    AppFixture &app = *static_cast<AppFixture *>(data);
    testing::failTextChunkReadsAfter(2, 1);
    app.dispatch(SAVE_DOCUMENT, 1);
  }

  void nestedSaveProjection()
  {
    char directory[] = "smirkdown-reentrant-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    const std::string a = std::string(directory) + "/a.md", b = std::string(directory) + "/b.md";
    NullPlatformContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    app.command(NEW_DOCUMENT);
    for (unsigned i = 0; i < 2; ++i)
    {
      Store::body(Shell::document(app.root(i)), i ? "B contents" : "A contents");
      app.settle();
      app.command(SAVE_DOCUMENT, i);
      app.choose(target(i ? "b.md" : "a.md"), i);
    }
    MainNode &other = app.root(1);
    const loka::core::ItemId id = other.props.document();
    DocumentRoster<Document, kMaxDocuments> &rows = *other.props.documents();
    LOKA_VERIFY(!rows.find(id)->edited && savedBytes(b) == "B contents");
    Store::body(Shell::document(app.root()), "A changed");
    app.settle();
    const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision())
        .bind(&failOtherWindowSave, &app, false, true);
    app.dispatch(SAVE_DOCUMENT);
    LOKA_VERIFY(savedBytes(a) == "A changed" && savedBytes(b).empty() && !rows.find(id)->edited);
    LOKA_VERIFY(Shell::notice(other).equals(loka::core::String("Not saved. The file may be incomplete.")));
    app.command(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(rows.find(id) && !rows.find(id)->edited && find(&other, "SmirkdownEdit.ConfirmClose"));
    app.confirm(ConfirmResult::Cancel(), 1);
    Store::selection(Shell::document(other), 1, 1);
    app.settle();
    LOKA_VERIFY(rows.find(id)->edited && rows.find(id)->destination.compare(target("b.md").item) == 0);
    LOKA_VERIFY(std::remove(a.c_str()) == 0 && std::remove(b.c_str()) == 0 && rmdir(directory) == 0);
  }

  template <class Props> typename Props::NodeType *resident(scene::Node *node, unsigned &skip)
  {
    if (node->propsTypeId() == Props::staticTypeId() && skip-- == 0)
      return static_cast<typename Props::NodeType *>(node);
    scene::INestable *nest = node->asNestable();
    for (scene::Node *child = nest ? nest->childrenHead() : 0; child; child = child->nextInComposition)
    {
      typename Props::NodeType *found = resident<Props>(child, skip);
      if (found)
        return found;
    }
    return 0;
  }
  template <class Props> typename Props::NodeType *nth(MainNode &root, unsigned index = 0)
  {
    return resident<Props>(&root, index);
  }

  class ScrollGesture : private scene::HeadlessStateOwner
  {
  public:
    scene::Request<ScrollTarget> request;
    ScrollGesture()
    {
      scene::StateBatchBase::CreateImmediateState(this, this->request, ScrollTarget::None());
    }
  };

  void previewStartupRefusal(unsigned successes, const char *message)
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    testing::failTextChunkReadsAfter(successes, 1);
    app.run();
    app.settle();
    MainNode &root = app.root();
    LOKA_VERIFY(!Shell::capture(root).isValid() && status(root).find(message) != std::string::npos);
  }
  void previewPins()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    TextDocument &text = Shell::document(root);
    PageHandle empty = Shell::capture(root);
    LOKA_VERIFY(empty.isValid() && empty->size() == 0 && empty->interval.includesEOF);
    const std::string b = "# B\n";
    std::string input = b + "# A\n" + std::string(10000, 'a') + "tail";
    Store::body(text, input);
    Store::selection(text, 4, 4);
    app.settle();
    PageHandle first = Shell::capture(root);
    LOKA_VERIFY(first->target.ordinal == 2 && first->cut && !first->interval.includesEOF);
    const unsigned cut = 4 + 8192;
    Store::selection(text, cut - 1, cut - 1);
    app.settle();
    LOKA_VERIFY(status(root).find("outside") == std::string::npos);
    Store::selection(text, cut, cut);
    app.settle();
    LOKA_VERIFY(status(root).find("Caret is outside the captured excerpt.") != std::string::npos);
    LOKA_VERIFY(Shell::capture(root) == first);

    testing::failTextChunkReads(1);
    Store::selection(text, 0, 0);
    app.settle();
    LOKA_VERIFY(status(root).find("Section 1 unavailable. Last capture: section 2.") != std::string::npos);
    // Endpoint validation, then one successful chunk. The next payload refuses.
    testing::failTextChunkReadsAfter(3, 1);
    Store::selection(text, 4, 4);
    app.settle();
    LOKA_VERIFY(!testing::consumeTextChunkReadFailure());
    LOKA_VERIFY(Shell::capture(root) == first
                && status(root).find("Section 2 unavailable. Last capture: section 2.") != std::string::npos);
    testing::failTextChunkReads(1);
    Store::selection(text, 6, 6);
    app.settle();
    LOKA_VERIFY(testing::consumeTextChunkReadFailure());

    // Two endpoint validations, B's single payload, and END consume exactly four calls.
    testing::failTextChunkReadsAfter(4, 1);
    Store::selection(text, 0, 0);
    app.settle();
    LOKA_VERIFY(testing::consumeTextChunkReadFailure());
    LOKA_VERIFY(Shell::capture(root)->target.ordinal == 1);
    Store::selection(text, input.size(), input.size());
    app.settle();
    PageHandle last = Shell::capture(root);
    LOKA_VERIFY(last != first && last->target == first->target && last->interval.includesEOF
                && last->interval.first != first->interval.first);
    std::string tail;
    LOKA_VERIFY(last->size() >= 2 && last->at(1).runs.segmentCount() == 1
                && loka::platform::CollectUtf8(last->at(1).runs.segment(0).text, tail));
    LOKA_VERIFY(tail.size() >= 4 && tail.substr(tail.size() - 4) == "tail");
    LOKA_VERIFY(status(root).find("outside") == std::string::npos);
    Store::selection(text, input.size() - 1, 0);
    app.settle();
    Store::selection(text, input.size(), 0);
    app.settle();
    LOKA_VERIFY(Shell::capture(root) == last && status(root).find("outside") == std::string::npos);

    Store::body(text, "|left|right|\n|---|---|\n|one|two|");
    app.settle();
    doc::RowNode *header = nth<doc::RowProps>(root), *row = nth<doc::RowProps>(root, 1);
    LOKA_VERIFY(header && row && header->props.header() && !row->props.header() && row->props.width() == 2);
    LOKA_VERIFY(header->props.cell(0).segment(0).text.equals(loka::core::String("left"))
                && row->props.cell(1).segment(0).text.equals(loka::core::String("two")));

    std::string wide = "|1|2|3|4|5|6|7|8|9|\n|---|---|---|---|---|---|---|---|---|";
    Store::body(text, wide);
    app.settle();
    doc::CodeBlockNode *code = nth<doc::CodeBlockProps>(root);
    LOKA_VERIFY(code && code->props.text.equals(markup::utf(wide)) && !nth<doc::RowProps>(root));
    std::string list;
    for (int i = 0; i < 101; ++i)
      list += "1. item\n";
    Store::body(text, list);
    app.settle();
    LOKA_VERIFY(nth<doc::NumberedItemProps>(root, 100));
    LOKA_VERIFY(nth<doc::NumberedItemProps>(root, 98)->props.ordinal() == 99
                && nth<doc::NumberedItemProps>(root, 99)->props.ordinal() == 1
                && nth<doc::NumberedItemProps>(root, 100)->props.ordinal() == 2);
    list.clear();
    for (int i = 0; i < 18; ++i)
      list += std::string(2 * i, ' ') + "- item\n";
    Store::body(text, list);
    app.settle();
    LOKA_VERIFY(nth<doc::ListProps>(root, 15) && !nth<doc::ListProps>(root, 16) && nth<doc::ItemProps>(root, 17));

    std::string grid = "|a|b|c|d|e|f|g|h|\n|---|---|---|---|---|---|---|---|\n";
    for (int i = 0; i < 48; ++i)
      grid += "|1|2|3|4|5|6|7|8|\n";
    Store::body(text, grid);
    Store::selection(text, 0, 0);
    app.settle();
    PageHandle bounded = Shell::capture(root);
    unsigned cellCount = 0;
    for (unsigned i = 0; doc::RowNode *projected = nth<doc::RowProps>(root, i); ++i)
      cellCount += projected->props.width();
    LOKA_VERIFY(!bounded->cut && cellCount == 256);

    std::string dense;
    for (int i = 0; i < 1400; ++i)
      dense += "x\n\n";
    Store::body(text, dense);
    app.settle();
    bounded = Shell::capture(root);
    LOKA_VERIFY(
        bounded->cut && bounded->size() <= 256
        && bounded->at(bounded->size() - 1).runs.segment(0).text.equals(loka::core::String("preview cut here")));
    ScrollViewNode *scroll = nth<ScrollViewProps>(root);
    NullScenePlatformController &rail = *app.window(0).scenePlatformController();
    LOKA_VERIFY(scroll && nth<doc::ParagraphProps>(root, bounded->size() - 2));
    const unsigned refusals = rail.scrollViewShortRangeRefusalCount();
    scene::LayoutState window;
    window.width = 240;
    window.height = 192;
    rail.projectLayoutForTesting(&root, window);
    const loka::core::Frame viewport = scroll->requestedOrigin();
    LOKA_VERIFY(viewport.width > 0 && viewport.width < window.width && viewport.height > 0);
    scene::LayoutState natural;
    natural.width = viewport.width;
    int bottom = rail.projectLayoutForTesting(scroll, natural);
    LOKA_VERIFY(bottom > viewport.height && bottom <= SHRT_MAX);
    ScrollGesture gesture;
    const ScrollViewProps original = scroll->props;
    ScrollViewProps withGesture = original;
    withGesture.scrollTo(gesture.request);
    LOKA_VERIFY((scene::NodePropsApplier<ScrollViewNode, ScrollViewProps>::apply(scroll, withGesture)));
    gesture.request.set(ScrollTarget::End());
    rail.projectLayoutForTesting(&root, window);
    LOKA_VERIFY(gesture.request.get().isNone());
    LOKA_VERIFY((scene::NodePropsApplier<ScrollViewNode, ScrollViewProps>::apply(scroll, original)));
    LOKA_VERIFY(rail.scrollViewShortRangeRefusalCount() == refusals);
    LOKA_VERIFY(scroll->requestedOrigin().y + scroll->requestedOrigin().height == bottom);
  }

  void indexAndFencePins()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    TextDocument &text = Shell::document(root);
    // Split the three-space heading prefix between whole-pass chunks.
    std::string input = std::string(253, 'p') + "\n   # parent\n    # literal\n   ```\n# fenced\n   ```\n";
    for (unsigned i = 0; i < 127; ++i)
      input += "## child\n";
    const unsigned peer = input.size();
    input += "# overflow\ntail";
    Store::body(text, input);
    Store::selection(text, 254, 0);
    app.settle();
    const Snapshot snapshot = Shell::snapshot(root);
    const SectionIndex &index = snapshot.index();
    LOKA_VERIFY(index.count() == 128 && index.overflow());
    TextPosition close;
    LOKA_VERIFY(text.queryPositionAtUtf8(peer, close));
    LOKA_VERIFY(index.extentEnd(1) == close && index.extentEnd(128) == index.end());
    LOKA_VERIFY(Shell::capture(root)->target.ordinal == 1 && nth<doc::CodeBlockProps>(root));
    Store::selection(text, input.size(), 0);
    app.settle();
    LOKA_VERIFY(Shell::capture(root)->target.ordinal == 128 && Shell::capture(root)->interval.includesEOF);

    input = "```\n" + std::string(8500, 'x') + "\n# literal\n```\n";
    Store::body(text, input);
    Store::selection(text, input.size(), 0);
    app.settle();
    PageHandle page = Shell::capture(root);
    LOKA_VERIFY(page->target.ordinal == 0 && page->cut && nth<doc::CodeBlockProps>(root));
    LOKA_VERIFY(nth<doc::CodeBlockProps>(root)->props.text.equals(loka::core::String("# literal")));
    LOKA_VERIFY(!nth<doc::HeadingProps>(root));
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
      std::size_t scalars = 0;
      if (offset == 0 && !Utf8Scan(this->body->data(), this->body->size(), scalars))
      {
        written = 0;
        return scene::TEXT_CHUNK_REFUSED_MALFORMED;
      }
      const bool whole = end == scene::kTextNativeEnd;
      if (whole)
        end = static_cast<unsigned long>(this->body->size());
      LOKA_VERIFY(offset <= end && end <= this->body->size());
      written = (std::min)(end - offset, capacity);
      if (!written)
        return scene::TEXT_CHUNK_END;
      if (whole && offset == 256 && (static_cast<unsigned char>((*this->body)[offset]) & 0xc0) == 0x80)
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

  struct PreviewFixture
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config;
    AppFixture app;
    PreviewFixture()
        : config(&this->context),
          app(&this->config)
    {
      this->app.run();
      this->app.settle();
    }
    MainNode &root()
    {
      return this->app.root();
    }
    TextDocument &document()
    {
      return Shell::document(this->root());
    }
    void edit(const std::string &body, unsigned long caret = 0)
    {
      Store::body(this->document(), body);
      Store::selection(this->document(), caret, caret);
      this->app.settle();
    }
  };

  void collectPreviewText(scene::Node &node, std::string &out)
  {
    if (node.asAttributedTextNode())
    {
      const AttributedString &runs = node.asAttributedTextNode()->props.text_->getRef();
      out += "[";
      for (size_t i = 0; i < runs.segmentCount(); ++i)
      {
        std::string part;
        LOKA_VERIFY(loka::platform::CollectUtf8(runs.segment(i).text, part));
        out += part;
      }
      out += "]";
    }
    scene::INestable *nest = node.asNestable();
    for (scene::Node *child = nest ? nest->childrenHead() : 0; child; child = child->nextInComposition)
      collectPreviewText(*child, out);
  }
  std::string previewText(PreviewPage &page)
  {
    std::string result;
    collectPreviewText(page, result);
    return result;
  }
  void publishFact(PreviewFixture &f)
  {
    loka::core::Operation publish;
    f.app.reconcileAtCompletion();
  }
  void replacePreview(PreviewFixture &f, const char *expected)
  {
    PreviewPage *page = nth<PageProps>(f.root());
    LOKA_VERIFY(page);
    const PageHandle previous = page->capture;
    const std::string oldText = previewText(*page);
    publishFact(f);
    const PageHandle next = Shell::capture(f.root());
    LOKA_VERIFY(next.isValid() && previous != next);
    for (unsigned turn = 0; turn < 8; ++turn)
    {
      testing::AppTestAccess::completeTurn(f.app);
      page = nth<PageProps>(f.root());
      LOKA_VERIFY(page);
      if (page->capture == next)
      {
        LOKA_VERIFY(previewText(*page) == expected);
        f.app.settle();
        page = nth<PageProps>(f.root());
        LOKA_VERIFY(page && page->capture == next && previewText(*page) == expected);
        return;
      }
      LOKA_VERIFY(page->capture == previous && previewText(*page) == oldText);
    }
    LOKA_VERIFY(page->capture == next);
  }
  void characterHandover()
  {
    PreviewFixture f;
    f.edit("word");
    Store::body(f.document(), "words");
    replacePreview(f, "[words]");
  }
  void structuralHandover()
  {
    PreviewFixture f;
    f.edit("one two");
    Store::body(f.document(), "one\n\ntwo");
    replacePreview(f, "[one][two]");
    LOKA_VERIFY(nth<doc::ParagraphProps>(f.root(), 1) && !nth<doc::ParagraphProps>(f.root(), 2));
  }
  void crossingHandover()
  {
    PreviewFixture f;
    f.edit("# A\na\n# B\nb");
    Store::selection(f.document(), 10, 10);
    replacePreview(f, "[more above][B][b]");
  }
  void emptyHandover()
  {
    PreviewFixture f;
    f.edit("seed");
    Store::body(f.document(), "");
    replacePreview(f, "");
    LOKA_VERIFY(nth<PageProps>(f.root())->capture->size() == 0);
  }
  void burstHandover()
  {
    PreviewFixture f;
    f.edit("seed");
    const PageHandle old = Shell::capture(f.root());
    // Only the intermediate capture is a table. Constructing its generation
    // would declare that table and consume the one-shot draft failure.
    doc::table_detail::testing::failDraftAllocation();
    Store::body(f.document(), "|lost|\n|---|\n|cell|");
    publishFact(f);
    const PageHandle middle = Shell::capture(f.root());
    LOKA_VERIFY(middle != old && middle->at(0).kind == markup::Grid && nth<PageProps>(f.root())->capture == old);
    Store::body(f.document(), "latest");
    replacePreview(f, "[latest]");
    LOKA_VERIFY(Shell::capture(f.root()) != middle && doc::table_detail::testing::refuseDraftAllocation());
  }
  // Characterization (page 2b Q8 = A, #2034): a refused table draft can
  // leave an admitted generation without cells until the capture changes.
  void tableDraftRefusal()
  {
    PreviewFixture f;
    f.edit("old");
    const PageHandle old = Shell::capture(f.root());
    Store::body(f.document(), "|left|right|\n|---|---|\n|one|two|");
    publishFact(f);
    const PageHandle table = Shell::capture(f.root());
    LOKA_VERIFY(table != old && table->at(0).kind == markup::Grid && nth<PageProps>(f.root())->capture == old);
    doc::table_detail::testing::failDraftAllocation();
    f.app.settle();
    PreviewPage *page = nth<PageProps>(f.root());
    LOKA_VERIFY(!doc::table_detail::testing::refuseDraftAllocation());
    LOKA_VERIFY(page->capture == table && previewText(*page).empty() && !nth<doc::RowProps>(f.root()));
    doc::table_detail::testing::failDraftAllocation();
    Store::selection(f.document(), 2, 2);
    f.app.settle();
    LOKA_VERIFY(nth<PageProps>(f.root()) == page && !nth<doc::RowProps>(f.root())
                && doc::table_detail::testing::refuseDraftAllocation());
    Store::body(f.document(), "|left|right|\n|---|---|\n|one|two!|");
    replacePreview(f, "[left][right][one][two!]");
    LOKA_VERIFY(nth<doc::RowProps>(f.root(), 1));
  }
  void scalarCut()
  {
    ByteChunkContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &text = Shell::document(app.root());
    std::string body("x");
    for (unsigned i = 0; i < 2600; ++i)
      body += "\xf0\x9f\x98\x80";
    context.chunks.body = &Store::committedText(text);
    Store::body(text, body);
    Store::selection(text, body.size(), body.size());
    app.settle();
    PageHandle page = Shell::capture(app.root());
    LOKA_VERIFY(page->cut && page->target.revision == text.fact()->get().textRevision() && page->interval.includesEOF);
    std::string fragment;
    LOKA_VERIFY(loka::platform::CollectUtf8(page->at(1).runs.segment(0).text, fragment));
    size_t first = body.size() - fragment.size();
    TextPosition boundary;
    LOKA_VERIFY(first > 0 && first % 4 == 1 && first % SectionWindow::chunkSize != 0
                && fragment.size() <= SectionWindow::sourceLimit && fragment == body.substr(first)
                && text.queryPositionAtUtf8(first, boundary) && boundary == page->interval.first);
    context.chunks.body = 0;
  }

  void physicalLineCut()
  {
    PreviewFixture f;
    std::string body = "```\n";
    for (unsigned i = 0; i < 3999; ++i)
      body += "x\n";
    body += "needle\n```";
    f.edit(body, body.find("needle"));
    PageHandle page = Shell::capture(f.root());
    LOKA_VERIFY(page->cut
                && page->at(page->size() - 1).runs.segment(0).text.equals(loka::core::String("preview cut here")));
    std::string excerpt;
    TextReader reader(f.document(), page->interval.first, page->interval.end);
    char bytes[256];
    unsigned long n;
    TextReadResult result;
    while ((result = reader.read(bytes, sizeof bytes, n)) == TEXT_READ_MORE)
      excerpt.append(bytes, n);
    LOKA_VERIFY(result == TEXT_READ_END && !excerpt.empty());
    LOKA_VERIFY(std::count(excerpt.begin(), excerpt.end(), '\n') + (excerpt[excerpt.size() - 1] != '\n') <= 1024);
    std::string code;
    LOKA_VERIFY(nth<doc::CodeBlockProps>(f.root())
                && loka::platform::CollectUtf8(nth<doc::CodeBlockProps>(f.root())->props.text, code));
    LOKA_VERIFY(code.find("needle") != std::string::npos);
  }

  void writerFence()
  {
    PreviewFixture f;
    PropsReconciliationSupport::Fixture<doc::CodeBlockDefinition> source(doc::CodeBlock("```\n# hidden\n~~~~~"), false);
    std::string body;
    LOKA_VERIFY(doc::WriteMarkdown(source.node(), body) && body.find("````\n") == 0);
    body += "# real\n";
    f.edit(body);
    TextPosition real;
    LOKA_VERIFY(f.document().queryPositionAtUtf8(body.find("# real"), real)
                && Shell::snapshot(f.root()).index().count() == 1
                && Shell::snapshot(f.root()).index().start(1) == real);
    LOKA_VERIFY(nth<doc::CodeBlockProps>(f.root())
                && nth<doc::CodeBlockProps>(f.root())->props.text.equals(loka::core::String("```\n# hidden\n~~~~~")));
    Store::selection(f.document(), body.size(), body.size());
    f.app.settle();
    LOKA_VERIFY(Shell::capture(f.root())->target.ordinal == 1);
    // Trim through the first code line: the remaining run inherits the four-backtick opener.
    body = "````\n" + std::string(8500, 'x') + "\n```\n# literal\n~~~~~\n````\n";
    f.edit(body, body.size());
    LOKA_VERIFY(Shell::capture(f.root())->cut && Shell::capture(f.root())->target.ordinal == 0);
    doc::CodeBlockNode *code = nth<doc::CodeBlockProps>(f.root());
    LOKA_VERIFY(code && code->props.text.equals(loka::core::String("```\n# literal\n~~~~~")));
  }

  void blankLines()
  {
    PreviewFixture f;
    f.edit("one\n \t \ntwo\n```\na\n \t \nb\n```");
    LOKA_VERIFY(nth<doc::ParagraphProps>(f.root(), 1) && !nth<doc::ParagraphProps>(f.root(), 2));
    LOKA_VERIFY(nth<doc::CodeBlockProps>(f.root())->props.text.equals(loka::core::String("a\n \t \nb")));
  }

  void staleRefusal()
  {
    PreviewFixture f;
    f.edit("# A\na\n# B\nb");
    testing::failTextChunkReads(1);
    Store::selection(f.document(), 8, 8);
    f.app.settle();
    LOKA_VERIFY(status(f.root()).find("Section 2 unavailable.") != std::string::npos);
    testing::failTextChunkReads(1);
    f.edit("# A");
    LOKA_VERIFY(status(f.root()).find("Preview behind.") != std::string::npos
                && status(f.root()).find("ection ") == std::string::npos);
  }

  std::string grammarText(const loka::core::String &s)
  {
    std::string text;
    LOKA_VERIFY(loka::platform::CollectUtf8(s, text));
    return text;
  }
  std::string grammarRuns(const AttributedString &runs)
  {
    std::string out;
    for (size_t i = 0; i < runs.segmentCount(); ++i)
    {
      const AttributedString::Segment &s = runs.segment(i);
      if (i)
        LOKA_VERIFY(runs.segment(i - 1).style != s.style || runs.segment(i - 1).link != s.link);
      std::string text = grammarText(s.text);
      if (!s.link.isNone())
        out += "<" + text + "=" + grammarText(s.link.text()) + ">";
      else if (s.style == Bold)
        out += "B{" + text + "}";
      else if (s.style == Italic)
        out += "I{" + text + "}";
      else if (s.style == Monospace)
        out += "M{" + text + "}";
      else
      {
        LOKA_VERIFY(s.style == TextStyle());
        out += text;
      }
    }
    return out;
  }
  template <class Props> typename Props::NodeType *grammarNode(scene::Node &node)
  {
    return node.propsTypeId() == Props::staticTypeId() ? static_cast<typename Props::NodeType *>(&node) : 0;
  }
  std::string grammarForest(scene::Node &node)
  {
    if (doc::ParagraphNode *p = grammarNode<doc::ParagraphProps>(node))
      return "P(" + grammarRuns(p->props.content) + ")";
    if (doc::HeadingNode *p = grammarNode<doc::HeadingProps>(node))
      return "H" + std::string(1, '0' + p->props.level()) + "(" + grammarRuns(p->props.content) + ")";
    if (doc::CodeBlockNode *p = grammarNode<doc::CodeBlockProps>(node))
      return "C(" + grammarText(p->props.text) + ")";
    if (doc::ItemNode *p = grammarNode<doc::ItemProps>(node))
      return "i(" + grammarRuns(p->props.content) + ")";
    if (doc::NumberedItemNode *p = grammarNode<doc::NumberedItemProps>(node))
      return p->props.marker('.') + "(" + grammarRuns(p->props.content) + ")";
    std::string tag;
    if (grammarNode<doc::ListProps>(node))
      tag = "U";
    if (grammarNode<doc::NumberedListProps>(node))
      tag = "N";
    if (grammarNode<doc::QuoteProps>(node))
      tag = "Q";
    if (grammarNode<doc::TableProps>(node))
      tag = "T";
    if (doc::RowNode *p = grammarNode<doc::RowProps>(node))
    {
      std::string row = p->props.header() ? "h" : "r";
      for (unsigned i = 0; i < p->props.width(); ++i)
        row += "(" + grammarRuns(p->props.cell(i)) + ")";
      return row;
    }
    std::string children;
    scene::INestable *nest = node.asNestable();
    for (scene::Node *c = nest ? nest->childrenHead() : 0; c; c = c->nextInComposition)
      children += grammarForest(*c);
    return tag.empty() ? children : tag + "[" + children + "]";
  }
  struct DialectCase
  {
    const char *source, *forest;
    int heading;
  };
  // Specimen 8.1a: syntax [0,2), LF [2,3), payload [3,4), LF [4,5),
  // trivia [5,6), LF [6,7), payload [7,8). In 8.1b the code owns [4,8)
  // including LF. Page question Q-Section: two selections expose the full forest; closer syntax [8,11) precedes the
  // real heading at byte 12. Quote prefixes [0,2) and [4,6) strip; [3,4) joins the two payloads with SP. In the
  // hard-break quote the slash and LF [3,5) become one newline.
  const DialectCase dialectCases[] = {
      {"##\na\n \nb", "H2()P(a)P(b)", 0},
      {"~~~\n# x\n~~~\n# y", "C(# x\n)P(more below)", 12},
      {"> a\n> b", "Q[P(a b)]", -1},
      {"# Install", "H1(Install)", 0},
      {"Build locally\nor use CI.\n\nRun tests.", "P(Build locally or use CI.)P(Run tests.)", -1},
      {"Set build_dir to **out**.", "P(Set build_dir to B{out}.)", -1},
      {"Run `make` then *restart*.", "P(Run M{make} then I{restart}.)", -1},
      {"[build_docs](docs/README.md)", "P(<build_docs=docs/README.md>)", -1},
      {"- Install\n  - Linux\n  Then restart.", "U[i(Install)U[i(Linux)]]P(Then restart.)", -1},
      {"1. Clone\n2. Build", "N[1.(Clone)2.(Build)]", -1},
      {"> Note\n> Run locally.", "Q[P(Note Run locally.)]", -1},
      {"~~~sh\necho ok\n~~~", "C(echo ok\n)", -1},
      {"| Tool | OS |\n| :--- | --- |\n| make | Linux |", "T[h(Tool)(OS)r(make)(Linux)]", -1},
      {"- Test\n  - Linux\n    Use CI.\n  Save logs.", "U[i(Test)U[i(Linux Use CI.)]]P(Save logs.)", -1},
      {"[user_guide](<docs/user guide.md>)", "P(<user_guide=docs/user guide.md>)", -1},
      {"Copy run_ci.sh to bin_dir and **save**.", "P(Copy run_ci.sh to bin_dir and B{save}.)", -1},
      {"Use `make`*now*.", "P(Use M{make}I{now}.)", -1},
      {"|Steps|Time|\n|:----:|----:|\n|Build|2s|", "T[h(Steps)(Time)r(Build)(2s)]", -1},
      {"10. Read the installation notes before continuing\n  and keep the terminal open.",
       "N[1.(Read the installation notes before continuing and keep the terminal open.)]",
       -1},
      {"> Keep **logs**.", "Q[P(Keep B{logs}.)]", -1},
      {"~~~python\nprint(1)\n\n~~~", "C(print(1)\n\n)", -1},
      {"## Options ##", "H2(Options ##)", 0},
      {"See https://example.org/a_b, then retry!", "P(See https://example.org/a_b, then retry!)", -1},
      {"~~~\n~~~x\n# hidden\n~~~\t\n# real", "C(~~~x\n# hidden\n)P(more below)", 23},
      {"\\*x\\* *a\\*b*", "P(*x* I{a*b})", -1},
      {"2 * 3 * 4 *yes*", "P(2 * 3 * 4 I{yes})", -1},
      {"x `` ` `` / ``  x  `` / `   `", "P(x M{`} / M{ x } / M{   })", -1},
      {"|a\\|b|c|\n|---|---|\n|`x\\|y`|[a\\|b](u\\|v)|", "T[h(a|b)(c)r(M{x|y})(<a|b=u|v>)]", -1},
      {"#", "H1()", 0},
      {"- # *tip*\n- ~~~ *tip*", "U[i(# *tip*)i(~~~ *tip*)]", -1},
      {"# [id]: *x*", "H1([id]: I{x})", 0},
      {"|[id]: *x*|\n|---|", "T[h([id]: I{x})]", -1},
      {"[x][a[b] **ok**", "P([x][a[b] B{ok})", -1},
      {"[`x`][id] **ok**", "P([`x`][id] B{ok})", -1},
      {"*`x`* **next**", "P(*M{x}* B{next})", -1},
      {"foo_bar **save**", "P(foo_bar B{save})", -1},
      {"unfinished [ then **ok**", "P(unfinished [ then B{ok})", -1},
      {"[*x*](url) **ok**", "P([*x*](url) B{ok})", -1},
      {"|[a\\|b]|\n|---|", "T[h([a|b])]", -1},
      {"|[a\\|b](u)|\n|---|", "T[h(<a|b=u>)]", -1},
      {"|a\\\\|b|\n|---|", "P(|a\\\\|b|)P(|---|)", -1},
      {"|a\\\\\\|b|\n|---|", "P(|a\\\\\\|b|)P(|---|)", -1},
      {"> a\\\n> b", "Q[P(a\nb)]", -1},
      {"- a\\\n    b", "U[i(a\\   b)]", -1},
      {"- - a\\\n  b", "U[i(- a\\ b)]", -1},
      {"- a\n  ~~~\n  # x\n  ~~~\n# y", "U[i(a ~~~ # x ~~~)]P(more below)", 22},
      {"- a\n  - b\n  # x\n  # y", "U[i(a)U[i(b)]]P(# x)P(more below)", 16},
      {"- a\n  - b\n   - c", "U[i(a)U[i(b)]]P(- c)", -1},
      {"- a\n  - b\n  1.\n  # x", "U[i(a)U[i(b)]]P(1.)P(more below)", 15},
      {"- a\n* b", "U[i(a)]U[i(b)]", -1},
      {"|x|\n|---|\n|one|two|", "T[h(x)]P(|one|two|)", -1}};
  class DialectTransport : public ByteChunkController
  {
  public:
    const unsigned width, initial;
    const unsigned long refuseAt;
    DialectTransport(unsigned n, unsigned first, unsigned long refusal)
        : width(n),
          initial(first),
          refuseAt(refusal)
    {
    }
    virtual scene::TextChunkResult readTextChunk(scene::TextStoreRow &row,
                                                 unsigned long &offset,
                                                 unsigned long end,
                                                 char *out,
                                                 unsigned long capacity,
                                                 unsigned long &written)
    {
      if (this->body && end == this->body->size() && offset >= this->refuseAt && offset < end)
      {
        written = 0;
        return scene::TEXT_CHUNK_REFUSED_MALFORMED;
      }
      return ByteChunkController::readTextChunk(
          row,
          offset,
          end,
          out,
          (std::min)(capacity, offset < initial ? initial - offset : width - (offset - initial) % width),
          written);
    }
  };
  class DialectContext : public NullPlatformContext
  {
  public:
    DialectTransport transport;
    explicit DialectContext(unsigned n, unsigned first = 0, unsigned long refusal = ULONG_MAX)
        : transport(n, first, refusal)
    {
    }
    virtual Window *createWindow(const WindowProps &p)
    {
      return new NullWindow(this, p, &this->transport);
    }
  };
  class IndexCostContext : public NullPlatformContext
  {
    class Transport : public DialectTransport
    {
    public:
      unsigned replays;
      explicit Transport(unsigned width)
          : DialectTransport(width, 0, ULONG_MAX),
            replays(0)
      {
      }
      virtual scene::TextChunkResult readTextChunk(scene::TextStoreRow &row,
                                                   unsigned long &offset,
                                                   unsigned long end,
                                                   char *out,
                                                   unsigned long capacity,
                                                   unsigned long &written)
      {
        // The whole reader uses kTextNativeEnd. An interior lookup replays from
        // the aligned start of its issued chunk; subsequent replay calls start later.
        if (end != scene::kTextNativeEnd && offset % this->width == 0 && offset < end)
          ++this->replays;
        return DialectTransport::readTextChunk(row, offset, end, out, capacity, written);
      }
    };

  public:
    Transport transport;
    explicit IndexCostContext(unsigned width)
        : transport(width)
    {
    }
    virtual Window *createWindow(const WindowProps &p)
    {
      return new NullWindow(this, p, &this->transport);
    }
  };
  void scalarQueryOffsets()
  {
    const char first[] = {'a', char(0xc3)}, second[] = {char(0xa9), 'z'};
    LOKA_VERIFY(ChunkLocation::scalarStart(first, 2, 0) && ChunkLocation::scalarStart(first, 2, 1));
    LOKA_VERIFY(!ChunkLocation::scalarStart(first, 2, 2) && !ChunkLocation::scalarStart(second, 2, 0));
    LOKA_VERIFY(ChunkLocation::scalarStart(second, 2, 1) && !ChunkLocation::scalarStart(second, 2, 2));
  }
  void indexReplayCost(unsigned width)
  {
    IndexCostContext context(width);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &doc = Shell::document(app.root());
    context.transport.body = &Store::committedText(doc);
    std::string input = "x\n# one\n";
    for (unsigned i = 0; i < 4096; ++i)
      input += " \n";
    input += " ## two\n# three";
    Store::body(doc, input);
    app.settle();
    const unsigned start = context.transport.replays;
    const Snapshot snapshot = Snapshot().readNext(doc);
    LOKA_VERIFY(snapshot.at(doc.fact()->get().textRevision()) && snapshot.index().count() == 3);
    unsigned calls = context.transport.replays - start;
    if (calls > 5)
      std::fprintf(stderr, "width %u: %u interior replays for three headings\n", width, calls);
    LOKA_VERIFY(calls <= 5);
    if (width > 1)
    {
      TextReader reader(doc);
      TextChunk chunk;
      unsigned long n;
      char bytes[256];
      TextPosition interior;
      LOKA_VERIFY(reader.read(bytes, sizeof bytes, n, chunk) == TEXT_READ_MORE && n > 1);
      const unsigned before = context.transport.replays;
      LOKA_VERIFY(doc.queryPosition(chunk, 1, interior) && context.transport.replays == before + 1);
    }
  }
  void staleWithoutCapture()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    testing::failTextChunkReadsAfter(1, 1);
    app.run();
    app.settle();
    MainNode &root = app.root();
    LOKA_VERIFY(!Shell::capture(root).isValid() && status(root).find("Section 0 unavailable.") != std::string::npos);
    testing::failTextChunkReads(1);
    Store::body(Shell::document(root), "changed");
    app.settle();
    LOKA_VERIFY(Shell::stale(root) && !Shell::capture(root).isValid()
                && status(root).find("No preview yet.") != std::string::npos);
  }
  void oneByteTrimBounds()
  {
    DialectContext context(1);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &doc = Shell::document(app.root());
    context.transport.body = &Store::committedText(doc);
    std::string dense;
    for (unsigned i = 0; i < 2048; ++i)
      dense += "-\n*\n";
    for (unsigned kind = 0; kind < 2; ++kind)
    {
      Store::body(doc, kind ? dense : std::string(8192, '\n'));
      Store::selection(doc, 0, 0);
      app.settle();
      TextPosition first, end;
      LOKA_VERIFY(doc.queryPositionAtUtf8(0, first) && doc.queryPositionAtUtf8(kind ? 2048 : 1024, end));
      const PageHandle page = Shell::capture(app.root());
      LOKA_VERIFY(page.isValid() && page->cut && page->interval.first == first && page->interval.end == end);
    }
  }
  void finalCodeLF()
  {
    PreviewFixture f;
    f.edit("~~~python\nprint(1)\n\n~~~");
    LOKA_VERIFY(Shell::capture(f.root())->at(0).text == "print(1)\n\n");
    doc::CodeBlockNode *code = nth<doc::CodeBlockProps>(f.root());
    LOKA_VERIFY(code && code->props.text.equals(loka::core::String("print(1)\n")));
  }
  // Independently read the immutable capture before checking the admitted document nodes.
  std::string capturedForest(const SectionPage &page)
  {
    std::string out;
    unsigned depth = 0, ordinals[16] = {0};
    markup::ListIdentity lists[16];
    for (size_t i = 0; i < page.size(); ++i)
    {
      const markup::Block &b = page.at(i);
      bool item = b.kind == markup::Bullet || b.kind == markup::Number;
      unsigned level = item ? b.level + 1 : 0;
      LOKA_VERIFY(level <= 16);
      while (depth > level)
      {
        out += "]";
        --depth;
      }
      if (item)
      {
        if (depth == level && !(lists[level - 1] == b.list))
        {
          out += "]";
          --depth;
        }
        if (depth < level)
        {
          LOKA_VERIFY(depth + 1 == level);
          lists[depth] = b.list;
          ordinals[depth++] = 0;
          out += b.kind == markup::Bullet ? "U[" : "N[";
        }
        char marker[16] = "i";
        if (b.kind == markup::Number)
          std::sprintf(marker, "%u.", ++ordinals[level - 1]);
        out += std::string(marker) + "(" + grammarRuns(b.runs) + ")";
        continue;
      }
      switch (b.kind)
      {
      case markup::Para:
        out += "P(" + grammarRuns(b.runs) + ")";
        break;
      case markup::Head:
        out += "H" + std::string(1, '0' + b.level) + "(" + grammarRuns(b.runs) + ")";
        break;
      case markup::Quote:
        out += "Q[P(" + grammarRuns(b.runs) + ")]";
        break;
      case markup::Fence:
        out += "C(" + b.text + ")";
        break;
      case markup::Rule:
        out += "rule";
        break;
      case markup::Grid:
        out += "T[";
        for (size_t j = 0; j < b.rows.size(); ++j)
        {
          out += j ? "r" : "h";
          for (size_t k = 0; k < b.rows[j].size(); ++k)
            out += "(" + grammarRuns(b.rows[j][k]) + ")";
        }
        out += "]";
        break;
      case markup::Number:
      case markup::Bullet:
        break;
      }
    }
    out.append(depth, ']');
    return out;
  }
  void dialectWriter(unsigned width)
  {
    DialectContext context(width);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &document = Shell::document(app.root());
    context.transport.body = &Store::committedText(document);
    // Authored semantics are the oracle. The writer supplies only the editor input.
    AttributedString::Builder builder(3);
    LOKA_VERIFY(builder.append(loka::core::String("plain *x* "), TextStyle()));
    LOKA_VERIFY(builder.append(loka::core::String("a`b"), Monospace));
    LOKA_VERIFY(builder.appendLink(loka::core::String("docs"), Link, LinkTarget(loka::core::String("u v"))));
    PropsReconciliationSupport::Fixture<doc::ParagraphDefinition> original(doc::Paragraph(builder.build()), false);
    std::string source;
    LOKA_VERIFY(doc::WriteMarkdown(original.node(), source));
    Store::body(document, source);
    Store::selection(document, 0, 0);
    app.settle();
    LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root())) == "P(plain *x* M{a`b}<docs=u v>)");
    Store::body(document, "one\n \t \ntwo\n~~~\na\n \t \nb\n~~~");
    app.settle();
    LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root())) == "P(one)P(two)C(a\n \t \nb)");
    source = "````\n" + std::string(8500, 'x') + "\n```\n# hidden\n````\n# real";
    Store::body(document, source);
    Store::selection(document, source.find("# real") - 1, source.find("# real") - 1);
    app.settle();
    const Snapshot snap = Shell::snapshot(app.root());
    TextPosition real;
    LOKA_VERIFY(snap.index().count() == 1 && document.queryPositionAtUtf8(source.find("# real"), real)
                && snap.index().start(1) == real);
    PageHandle page = Shell::capture(app.root());
    LOKA_VERIFY(page->cut && page->target.ordinal == 0);
    doc::CodeBlockNode *code = nth<doc::CodeBlockProps>(app.root());
    LOKA_VERIFY(code && grammarText(code->props.text).find("# hidden") != std::string::npos);
  }

  void dialectCase(size_t which, unsigned width)
  {
    const DialectCase &test = dialectCases[which];
    DialectContext context(width);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &d = Shell::document(app.root());
    context.transport.body = &Store::committedText(d);
    Store::body(d, test.source);
    Store::selection(d, 0, 0);
    app.settle();
    const Snapshot snapshot = Shell::snapshot(app.root());
    const SectionIndex &index = snapshot.index();
    TextPosition p;
    LOKA_VERIFY(index.count() == (test.heading < 0 ? 0u : 1u));
    if (test.heading >= 0)
      LOKA_VERIFY(d.queryPositionAtUtf8(test.heading, p) && index.start(1) == p);
    PreviewPage *page = nth<PageProps>(app.root());
    LOKA_VERIFY(page && page->capture.isValid() && capturedForest(*page->capture) == test.forest);
    const std::string got = grammarForest(*page);
    const char *mounted = test.forest;
    switch (which)
    {
    case 1:
      mounted = "C(# x)P(more below)";
      break;
    case 11:
      mounted = "C(echo ok)";
      break;
    case 20:
      mounted = "C(print(1)\n)";
      break;
    case 23:
      mounted = "C(~~~x\n# hidden)P(more below)";
      break;
    }
    if (got != mounted)
      std::fprintf(
          stderr, "case %u transport %u expected <%s> got <%s>\n", unsigned(which), width, mounted, got.c_str());
    LOKA_VERIFY(got == mounted);
    if (test.heading > 0)
    {
      Store::selection(d, test.heading, test.heading);
      app.settle();
      const char *title = which == 23 ? "real" : which == 48 ? "x" : "y";
      LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root())) == std::string("P(more above)H1(") + title + ")");
    }
  }

  std::string repeated(const std::string &unit, size_t n)
  {
    std::string result;
    for (size_t i = 0; i < n; ++i)
      result += unit;
    return result;
  }
  // Compare the shortest overflowing input with the same deciding unit and a longer raw tail.
  int parseAllocationAttempts(const std::string &source, int refusal, bool success)
  {
    using namespace loka::core::testing;
    failLokaAllocRaw("AttributedString", "Segments", refusal);
    {
      markup::Markdown page;
      LOKA_VERIFY(page.parse(source, 256, 256, LineReader(), true) == success);
      if (success)
        LOKA_VERIFY(page.size() >= 2 && page.at(page.size() - 1).kind == markup::Fence);
    }
    const int attempts = lokaAllocMatchingAttempts();
    allowLokaAllocRaw();
    return attempts;
  }
  void draftStop(unsigned kind)
  {
    std::string deciding, tail;
    int decidingAllocation;
    if (kind == 0)
    {
      const std::string row = "|||||||||\n";
      deciding = row + "|" + repeated("---|", 8) + "\n" + repeated(row, 32);
      tail = repeated(row, 768);
      decidingAllocation = 264; // Last cell of the first row over budget.
    }
    else if (kind == 1)
    {
      deciding = repeated("x\n\n", 257);
      tail = repeated("y\n\n", 100);
      decidingAllocation = 257;
    }
    else
    {
      deciding = repeated("---\n", 254) + "- p\n  - c\n    - g\n";
      tail = repeated("- q\n", 100);
      decidingAllocation = 3; // The grandchild still belongs to the deciding root item.
    }
    parseAllocationAttempts(deciding, 1, false);
    parseAllocationAttempts(deciding, decidingAllocation, false);
    const int shortest = parseAllocationAttempts(deciding, 0, true);
    LOKA_VERIFY(shortest == decidingAllocation + 1); // The generated notice also has runs.
    LOKA_VERIFY(parseAllocationAttempts(deciding + tail, shortest + 1, true) == shortest);
  }
  const std::string recovery = "P(Too many blocks or table cells. The rest is shown as source.)";
  struct AdmissionCase
  {
    std::string omitted, prefix, suffix;
    size_t blocks, cells;
  };
  std::string nestedChain(unsigned depth)
  {
    std::string source;
    for (unsigned k = 0; k < depth; ++k)
      source += std::string(k * 2, ' ') + "- x\n";
    return source;
  }
  const std::string wideGrid = "||||||||||\n|" + repeated("---|", 9) + "\n" + repeated("||||||||||\n", 600);
  const AdmissionCase admissionCases[] = {
      {"", "", "- p\n  - c\n- q\n", 3, 256},
      {"", "- p\n  - c\n", "- q\n", 4, 256},
      {"", "- p\n  - c\n", "  # t\n- q\n", 4, 256},
      {"", "- p\n  - c\n  # t\n", "- q\n", 6, 256},
      {"", "- p\n\n", "- q\n", 3, 256},
      {"", "> a\n> b\n> \n", "> c\n", 3, 256},
      {"", "|x|\n|---|\n", "|y|\n", 1, 1},
      {"", "", "|x|\n|---|\n|y|\n", 0, 0},
      {"", "|x|\n|---|\n", "|y|z|\n", 1, 256},
      {"~~~\n", "", "abc\n~~~\n", 0, 256},
      {"abc", "\n", "next\n", 0, 256},
      {"- p\n", "  - c\n", "    d\n- q\n", 1, 256},
      {"", wideGrid, "", 1, 0},
      {"", "", nestedChain(17), 32, 256},
      {"", repeated("1. x\n", 99), "1. x\n", 101, 256},
      {"", "", "- root\n" + repeated("  1. x\n", 100), 103, 256},
      {"~~~\nabc\n", "", "~~~\n", 0, 256},
      {"~~~\na", "", "b", 1, 256},
      {"", "# a\n \n", "  # b\n", 1, 256},
      {"", "- p\n  - c\n- q\n", "", 5, 256},
      {"", "- p\n  - c\n  # t\n- q\n", "", 7, 256},
      {"", "", "> a\n> b\n> \n> c\n", 1, 256},
      {"", "> a\n> b\n> \n> c\n", "", 4, 256},
      {"- p\n", "", "  - c\n    d\n- q\n", 0, 256},
      {"- p\n", "  - c\n    d\n", "- q\n", 3, 256},
      {"- p\n", "  - c\n    d\n- q\n", "", 4, 256},
      {"", "", wideGrid, 0, 0},
      {"", nestedChain(17), "", 33, 256},
      {"", repeated("1. x\n", 100), "", 102, 256},
      {"", "- root\n" + repeated("  1. x\n", 100), "", 104, 256},
      {"", "", "|a\\|b|\n|---|\n|[x](y)|\n\n  # next\n", 0, 0},
  };
  // Four trailing rules force overflow, exposing the first rejected unit at the given prefix budget.
  void admissionBoundary(unsigned pin)
  {
    const AdmissionCase &test = admissionCases[pin];
    const std::string tail = repeated("---\n", 4);
    LineReader context;
    for (size_t j = 0; j < test.omitted.size(); ++j)
      context.consume(test.omitted[j]);
    SectionPage page((Target()));
    // The clipped field ends mid-line. Its positive control is the forced [5,6) grammar pin.
    if (pin == 17)
    {
      LOKA_VERIFY(page.parse(test.suffix, 256, 256, context, false) && capturedForest(page) == "P(b)");
      return;
    }
    LOKA_VERIFY(page.parse(test.prefix + test.suffix + tail, test.blocks + 2, test.cells, context, true));
    LOKA_VERIFY(page.size() >= 2 && page.at(page.size() - 1).kind == markup::Fence
                && page.at(page.size() - 1).text == test.suffix + tail);
    if (pin == 6)
      LOKA_VERIFY(page.at(0).kind == markup::Grid && page.at(0).rows.size() == 1);
    if (pin == 12)
      LOKA_VERIFY(page.at(0).kind == markup::Fence && page.at(0).text == test.prefix);
  }
  void soleInterval(bool letters)
  {
    const size_t length = letters ? 8193 : 1025;
    DialectContext context(length);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &doc = Shell::document(app.root());
    context.transport.body = &Store::committedText(doc);
    Store::body(doc, std::string(length, letters ? 'a' : '\n'));
    app.settle();
    const Snapshot snapshot = Shell::snapshot(app.root());
    const SectionIndex &index = snapshot.index();
    const Target target(doc.fact()->get().textRevision(), 0);
    TextPosition caret, after;
    LOKA_VERIFY(doc.queryPositionAtUtf8(letters ? 1 : 0, caret) && doc.queryPositionAtUtf8(letters ? 2 : 1, after));
    SectionWindow window(index.start(0));
    OrdinaryInterval interval;
    interval.start = SourceEdge(index.start(0));
    std::vector<char> buffer(length);
    {
      TextReader reader(doc, index.start(0), index.end());
      unsigned long n;
      LOKA_VERIFY(reader.read(&buffer[0], length, n, interval.chunk) == TEXT_READ_MORE && n == length);
      interval.payload.assign(&buffer[0], n);
      LOKA_VERIFY(reader.read(&buffer[0], length, n) == TEXT_READ_END);
    }
    LOKA_VERIFY(window.append(doc, caret, interval, SourceEdge(index.end(), length, letters ? 0 : length), true)
                == SectionWindow::Drain);
    PageHandle result = window.build(doc, index, target, index.end(), caret);
    LOKA_VERIFY(result.isValid() && result->cut && result->interval.first == caret && result->interval.end == after);
    LOKA_VERIFY(capturedForest(*result)
                == std::string(letters ? "P(more above)P(a)" : "") + "P(more below)P(preview cut here)");
  }
  void dialectBounds(unsigned pin, unsigned width)
  {
    DialectContext context(width, pin == 3 ? 2 : 0);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &d = Shell::document(app.root());
    context.transport.body = &Store::committedText(d);
    std::string s, expected;
    size_t caret = 0, first = 0, end = 0;
    bool clipped = false;
    if (pin == 0)
    {
      s.assign(33 * 256, 'a');
      caret = 4096;
      end = 8192;
      clipped = true;
    }
    if (pin == 1)
    {
      s = "a\xc3\xa9z";
      end = 4;
      expected = "P(" + s + ")";
    }
    if (pin == 2 || pin == 3)
    {
      if (pin == 3)
        s = "z\n";
      for (unsigned i = 0; i < 64; ++i)
        s += "-\n*\n";
      if (pin == 2)
        s += "z";
      else
        caret = s.size();
      end = s.size();
      expected = (pin == 3 ? "P(z)" : "") + repeated("U[i()]", pin == 2 ? 127 : 126) + recovery
                 + (pin == 2 ? "C(*\nz)" : "C(-\n*\n)");
    }
    if (pin >= 4 && pin <= 6)
    {
      size_t n = 8191 + pin - 4;
      s.assign(n, 'a');
      end = (std::min)(n, size_t(8192));
      clipped = n > end;
    }
    if (pin >= 7 && pin <= 9)
    {
      size_t n = 1023 + pin - 7;
      s.assign(n, '\n');
      end = (std::min)(n, size_t(1024));
      clipped = n > end;
    }
    if (pin >= 10 && pin <= 12)
    {
      size_t n = 255 + pin - 10;
      s = repeated("---\n", n);
      end = s.size();
      expected = repeated("rule", n == 257 ? 254 : n);
      if (n == 257)
        expected += recovery + "C(---\n---\n---\n)";
    }
    if (pin >= 13 && pin <= 15)
    {
      size_t n = 255 + pin - 13;
      s = "||\n|---|\n" + repeated("||\n", n - 1);
      end = s.size();
      expected = "T[h()" + repeated("r()", (std::min)(n - 1, size_t(255))) + "]";
      if (n == 257)
        expected += recovery + "C(||\n)";
    }
    if (pin == 43)
    {
      s = repeated("- x\n", 300);
      end = s.size();
      expected = "U[" + repeated("i(x)", 253) + "]" + recovery + "C(" + repeated("- x\n", 47) + ")";
    }
    if (pin == 44)
    {
      s = "|a|b|c|\n|---|---|---|\n" + repeated("|x|y|z|\n", 100);
      end = s.size();
      expected = "T[h(a)(b)(c)" + repeated("r(x)(y)(z)", 84) + "]" + recovery + "C(" + repeated("|x|y|z|\n", 16) + ")";
    }
    if (pin == 45)
    {
      s = "- root\n" + repeated("  - x\n", 255);
      end = s.size();
      expected = recovery + "C(" + s + ")";
    }
    if (pin == 16)
    {
      s.assign(8190, 'a');
      s += "\n##x";
      end = 8192;
      clipped = true;
      expected = "P(" + s.substr(0, 8190) + ")P(#)P(more below)P(preview cut here)";
    }
    if (pin == 17)
    {
      s.assign(8187, 'a');
      s += "\n|x|\n|---|";
      end = 8192;
      clipped = true;
      expected = "P(" + s.substr(0, 8187) + ")P(|x|)P(more below)P(preview cut here)";
    }
    if (pin == 18)
    {
      s = "~~~\n~~~" + std::string(8300, ' ') + "x\n# hidden\n~~~\n# real";
      caret = s.size();
      first = s.find("# real");
      end = s.size();
      expected = "P(more above)H1(real)";
    }
    if (pin >= 19 && pin <= 21)
    {
      size_t n = 511 + pin - 19;
      s = "*" + std::string(n - 2, 'x') + "*";
      end = n;
      expected = n <= 512 ? "P(I{" + std::string(n - 2, 'x') + "})" : "P(" + s + ")";
    }
    if (pin == 22)
    {
      s = "\xe2\x82\xac";
      end = 3;
      expected = "P(" + s + ")";
    }
    if (pin == 23)
    {
      s = "";
      expected = "";
    }
    if (pin >= 24 && pin <= 29)
    {
      unsigned hashes = pin - 23;
      s.assign(hashes, '#');
      s += "\n#######\n" + std::string(hashes, '#');
      caret = s.size();
      first = hashes + 9;
      end = s.size();
      expected = "P(more above)H" + std::string(1, '0' + hashes) + "()";
    }
    if (pin >= 30 && pin <= 32)
    {
      unsigned widthCells = 7 + pin - 30;
      std::string header = "|", divider = "|", shown = "T[h";
      for (unsigned k = 0; k < widthCells; ++k)
      {
        header += "x|";
        divider += "---|";
        shown += "(x)";
      }
      s = header + "\n" + divider;
      end = s.size();
      expected = widthCells <= 8 ? shown + "]" : "C(" + s + ")";
    }
    if (pin >= 33 && pin <= 35)
    {
      unsigned depth = 15 + pin - 33;
      for (unsigned k = 0; k < depth; ++k)
        s += std::string(2 * k, ' ') + "- x\n";
      end = s.size();
    }
    if (pin >= 36 && pin <= 38)
    {
      for (unsigned k = 0; k < 98 + pin - 36; ++k)
        s += "1. x\n";
      end = s.size();
    }
    if (pin >= 39 && pin <= 41)
    {
      for (unsigned i = 0; i < 127 + pin - 39; ++i)
        s += "# x\n";
      end = 4;
    }
    if (pin == 42)
    {
      s = "a";
      for (unsigned i = 0; i < 2050; ++i)
        s += "\xf0\x9f\x98\x80";
      caret = s.size() - 4;
      clipped = true;
      // Label the admissible ordinary edges before looking at the capture.
      std::vector<size_t> edges;
      for (size_t chunk = 0; chunk < s.size(); chunk += width)
      {
        size_t stop = (std::min)(chunk + width, s.size()), byte = chunk;
        while (byte < stop && (static_cast<unsigned char>(s[byte]) & 0xc0) == 0x80)
          ++byte;
        if (byte < stop)
          edges.push_back(byte);
      }
      edges.push_back(s.size());
      size_t k = 0;
      while (caret + 4 - edges[k] > 8192)
        ++k;
      first = edges[k];
      end = s.size();
    }
    Store::body(d, s);
    Store::selection(d, caret, caret);
    app.settle();
    PageHandle page = Shell::capture(app.root());
    LOKA_VERIFY(page.isValid() && page->cut == clipped);
    TextPosition a, b;
    LOKA_VERIFY(d.queryPositionAtUtf8(first, a) && d.queryPositionAtUtf8(end, b));
    LOKA_VERIFY(page->interval.first == a && page->interval.end == b);
    if (pin == 2 || pin == 3 || (pin >= 10 && pin <= 15) || pin >= 43)
      LOKA_VERIFY(page->interval.includesEOF && capturedForest(*page) == expected);
    else if (!expected.empty())
      LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root())) == expected);
    if (pin >= 39 && pin <= 41)
    {
      const Snapshot snap = Shell::snapshot(app.root());
      LOKA_VERIFY(snap.index().count() == (std::min)(128u, 127 + pin - 39) && snap.index().overflow() == (pin == 41));
      if (pin == 41)
      {
        Store::selection(d, s.size(), s.size());
        app.settle();
        LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root()))
                    == "P(more above)H1(x)H1(x)P(Heading index full. Remaining headings share the last section.)");
      }
    }
    if (pin == 18)
      LOKA_VERIFY(Shell::snapshot(app.root()).index().count() == 1);
    if (pin >= 33 && pin <= 35)
    {
      unsigned n = (std::min)(16u, 15 + pin - 33);
      LOKA_VERIFY(nth<doc::ListProps>(app.root(), n - 1) && !nth<doc::ListProps>(app.root(), n));
    }
    if (pin >= 36 && pin <= 38)
    {
      unsigned last = 97 + pin - 36;
      doc::NumberedItemNode *item = nth<doc::NumberedItemProps>(app.root(), last);
      LOKA_VERIFY(item && item->props.ordinal() == 1 + last % 99);
    }
    if (pin >= 24 && pin <= 29)
    {
      const Snapshot snap = Shell::snapshot(app.root());
      TextPosition start;
      LOKA_VERIFY(d.queryPositionAtUtf8(0, start) && snap.index().count() == 2 && snap.index().start(1) == start
                  && snap.index().start(2) == a);
      Store::selection(d, 0, 0);
      app.settle();
      LOKA_VERIFY(grammarForest(*nth<PageProps>(app.root()))
                  == "H" + std::string(1, '0' + pin - 23) + "()P(#######)P(more below)");
    }
  }

  // Isolated intervals from 8.1b and 8.5 precede the document-relative notices.
  void dialectSlice(unsigned pin, unsigned width = 1)
  {
    const char *inputs[] = {"~~~\nabc\n~~~",
                            "~~~\nabc\n~~~",
                            "~~~\n# x\n~~~\n# y",
                            "~~~\nabc\n~~~\n# y",
                            "##x",
                            "|x|\n|---|",
                            "- p\n  - *lost*\n- root"};
    const unsigned left[] = {5, 8, 4, 9, 0, 0, 4}, right[] = {6, 11, 7, 15, 2, 6, 21};
    const char *expected[] = {"P(b)", "C()", "C(# x)", "P(~~)H1(y)", "P(##)", "P(|x|)P(|-)", "P(  - *lost*)i(root)"};
    const std::string source = inputs[pin];
    LineReader context;
    for (unsigned chunk = 0; chunk < left[pin]; chunk += width)
      for (unsigned i = chunk; i < (std::min)(chunk + width, left[pin]); ++i)
        context.consume(source[i]);
    markup::Markdown m;
    const std::string field = source.substr(left[pin], right[pin] - left[pin]);
    LOKA_VERIFY(m.parse(field, 256, 256, context, right[pin] == source.size()));
    std::string got;
    for (size_t i = 0; i < m.size(); ++i)
    {
      const markup::Block &b = m.at(i);
      if (b.kind == markup::Fence)
        got += "C(" + b.text + ")";
      else if (b.kind == markup::Bullet)
        got += "i(" + grammarRuns(b.runs) + ")";
      else if (b.kind == markup::Head)
        got += "H" + std::string(1, '0' + b.level) + "(" + grammarRuns(b.runs) + ")";
      else
        got += "P(" + grammarRuns(b.runs) + ")";
    }
    LOKA_VERIFY(got == expected[pin]);
  }
  void dialectDrain(unsigned width)
  {
    DialectContext context(width, 0, 8900);
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    TextDocument &d = Shell::document(app.root());
    context.transport.body = &Store::committedText(d);
    Store::body(d, "old");
    app.settle();
    PageHandle old = Shell::capture(app.root());
    Store::body(d, std::string(9000, 'x'));
    Store::selection(d, 0, 0);
    app.settle();
    LOKA_VERIFY(Shell::snapshot(app.root()).at(d.fact()->get().textRevision()));
    LOKA_VERIFY(old.isValid() && Shell::capture(app.root()) == old);
  }
  void cleanMalformedChoice()
  {
    char directory[] = "smirkdown-validation-XXXXXX";
    LOKA_VERIFY(mkdtemp(directory));
    ByteChunkContext context;
    context.setApplicationDirectory(loka::core::String(directory));
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    app.run();
    app.settle();
    MainNode &root = app.root();
    const Choice a = target("original.md"), b = target("other.md");
    const std::string original = std::string(directory) + "/original.md";
    const std::string other = std::string(directory) + "/other.md";
    Store::body(Shell::document(root), "keep");
    app.settle();
    app.command(SAVE_DOCUMENT);
    app.choose(a);
    LOKA_VERIFY(!root.props.documents()->find(root.props.document())->edited && savedBytes(original) == "keep");
    std::FILE *sentinel = std::fopen(other.c_str(), "wb");
    LOKA_VERIFY(sentinel && std::fputs("untouched", sentinel) >= 0 && std::fclose(sentinel) == 0);

    const std::string malformed("bad\xff");
    app.command(SAVE_AS_DOCUMENT);
    context.chunks.body = &malformed;
    app.choose(b);
    context.chunks.body = 0;
    const Document *row = root.props.documents()->find(root.props.document());
    LOKA_VERIFY(row && !row->edited && row->destination.compare(a.item) == 0
                && row->title.equals(loka::core::String("original.md")));
    LOKA_VERIFY(status(root).find("Not saved. Not a text file.") != std::string::npos
                && !find(&root, "SmirkdownEdit.Save"));
    LOKA_VERIFY(savedBytes(original) == "keep" && savedBytes(other) == "untouched");
    LOKA_VERIFY(std::remove(original.c_str()) == 0 && std::remove(other.c_str()) == 0 && rmdir(directory) == 0);
  }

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
    {
      const Snapshot measured = current.readNext(text);
      LOKA_VERIFY(measured != current && measured.at(text.fact()->get().textRevision()));
      LOKA_VERIFY(measured.characters() == length && measured.words() == 1 && measured.lines() == 1);
      // The fixed index has one Managed control block. No body-sized Blob is allocated.
      LOKA_VERIFY(lokaAllocRawAttempts() == before + 1 && lokaAllocMatchingAttempts() == 1);
    }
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

  void saveWithoutStore()
  {
    NullPlatformContext context;
    SmirkdownEditAppConfig config(&context);
    AppFixture app(&config);
    testing::failTextStoreCreations(1);
    app.run();
    app.settle();
    MainNode &root = app.root();
    LOKA_VERIFY(!Store::store(Shell::document(root)));
    app.command(SAVE_DOCUMENT);
    app.choose(target("unavailable.md"));
    LOKA_VERIFY(status(root).find("Not saved. The document is unavailable.") != std::string::npos
                && !root.props.documents()->find(root.props.document())->edited && !find(&root, "SmirkdownEdit.Save"));
    app.command(CLOSE_DOCUMENT);
    LOKA_VERIFY(!app.liveCount());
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

  struct OpenFixture
  {
    OpenFixture()
        : config(&context),
          app(&config)
    {
      char pattern[] = "smirkdown-open-XXXXXX";
      LOKA_VERIFY(mkdtemp(pattern));
      directory = pattern;
      context.setApplicationDirectory(loka::core::String(directory.c_str()));
      write("opened.md", "child text");
      app.run();
      app.settle();
    }
    ~OpenFixture()
    {
      LOKA_VERIFY(std::remove(path("opened.md").c_str()) == 0 && rmdir(directory.c_str()) == 0);
    }
    std::string path(const char *name) const
    {
      return directory + "/" + name;
    }
    void write(const char *name, const char *body)
    {
      std::FILE *file = std::fopen(path(name).c_str(), "wb");
      LOKA_VERIFY(file && std::fputs(body, file) >= 0 && std::fclose(file) == 0);
    }
    void open(const char *name, unsigned window = 0)
    {
      app.command(OPEN_DOCUMENT, window);
      app.choose(target(name), window);
    }
    void mountBeforeReply()
    {
      app.command(OPEN_DOCUMENT);
      DialogResultTransport::Registration *delivery = app.seal(app.chooser(), target("opened.md"));
      app.admitWithoutReconciliation();
      delete delivery;
      LOKA_VERIFY(app.liveCount() == 2 && !find(&app.root(1), "SmirkdownEdit.Editor"));
      LOKA_VERIFY(status(app.root(1)).find("Loading.") == 0);
      LOKA_VERIFY(Shell::document(app.root(1)).replaceReply()->get().kind() == scene::Reply<TextReplacement>::NO_REPLY);
    }
    void closeOpenerBeforeReply()
    {
      app.dispatch(CLOSE_DOCUMENT);
      LOKA_VERIFY(config.rows.count() == 1 && status(app.root(1)).find("Loading.") == 0);
      for (unsigned i = 0; app.liveCount() != 1; ++i)
      {
        LOKA_VERIFY(i < 50);
        app.admitWithoutReconciliation();
      }
      LOKA_VERIFY(status(app.root()).find("Loading.") == 0);
    }
    std::string directory;
    NullPlatformContext context;
    CountingConfig config;
    AppFixture app;
  };

  void checkEditorFocus(AppFixture &app, unsigned index)
  {
    MainNode &root = app.root(index);
    scene::Node *editor = find(&root, "SmirkdownEdit.Editor");
    scene::NodeContext *native = 0;
    LOKA_VERIFY(app.window(index).scenePlatformController()->readNativeFocus(native));
    LOKA_VERIFY(editor && native && native == editor->getContext());
    LOKA_VERIFY(Shell::focus(root).is(kEditorKey));
  }

  void openedDocumentFocus()
  {
    OpenFixture f;
    f.mountBeforeReply();
    MainNode &child = f.app.root(1);
    scene::NodeContext *native = 0;
    LOKA_VERIFY(f.app.window(1).scenePlatformController()->readNativeFocus(native) && !native);
    LOKA_VERIFY(!(Shell::focus(child) != Focused<int>::none()));
    f.app.settle();
    LOKA_VERIFY(Shell::document(child).replaceReply()->get().kind() == scene::Reply<TextReplacement>::GRANTED);
    checkEditorFocus(f.app, 1);
  }

  struct CleanPublications
  {
    Rows &rows;
    unsigned seen;
    static void check(void *data)
    {
      CleanPublications &watch = *static_cast<CleanPublications *>(data);
      if (watch.rows.count() > 1)
      {
        ++watch.seen;
        LOKA_VERIFY(!watch.rows.find(watch.rows.idAt(1))->edited);
      }
    }
  };

  void openedDocument()
  {
    OpenFixture f;
    Rows &rows = f.config.rows;
    CleanPublications watch = {rows, 0};
    loka::core::State<loka::core::ListRevision> &revision =
        const_cast<loka::core::State<loka::core::ListRevision> &>(rows.revision());
    revision.bind(&CleanPublications::check, &watch, false);
    f.open("opened.md");
    revision.unbind(&CleanPublications::check, &watch);
    MainNode &child = f.app.root(1);
    const Document *row = rows.find(child.props.document());
    LOKA_VERIFY(watch.seen && row && !row->edited && row->title.equals(loka::core::String("opened.md"))
                && row->destination.compare(target("opened.md").item) == 0);
    LOKA_VERIFY(find(&child, "SmirkdownEdit.Editor") && status(child) == "Characters 10, words 2");
    LOKA_VERIFY(Store::committedText(Shell::document(f.app.root())).empty());
    f.open("opened.md");
    LOKA_VERIFY(rows.count() == 2 && status(f.app.root()).find("Already open.") != std::string::npos
                && status(child) == "Characters 10, words 2");
    testing::failTextChunkReads(1);
    Store::body(Shell::document(f.app.root()), "fresh");
    f.app.settle();
    LOKA_VERIFY(status(f.app.root()) == "Already open.   Counts pending.   Preview behind.   Characters 0, words 0"
                && status(child) == "Characters 10, words 2");
    f.open("opened.md", 1);
    LOKA_VERIFY(rows.count() == 2 && status(child).find("Already open.") != std::string::npos);
    f.app.command(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(rows.count() == 1); // Untouched landed revision is the save point.
    f.open("opened.md");
    LOKA_VERIFY(Shell::notice(f.app.root()).empty());
    // H2: a successful Open leaves the invoking window's unsaved text and its edited row alone.
    LOKA_VERIFY(Store::committedText(Shell::document(f.app.root())) == "fresh"
                && rows.find(f.app.root().props.document())->edited);
    MainNode &second = f.app.root(1);
    Store::body(Shell::document(second), "edited child");
    f.app.settle();
    LOKA_VERIFY(rows.find(second.props.document())->edited);
    f.app.command(SAVE_DOCUMENT, 1);
    LOKA_VERIFY(!find(&second, "SmirkdownEdit.Save") && savedBytes(f.path("opened.md")) == "edited child");
    f.app.command(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(rows.count() == 1);
  }

  // The transport emits after publishing the choice and before App admits the child.
  void changeFileAfterChoice(void *data)
  {
    static_cast<OpenFixture *>(data)->write("opened.md", "after choice");
  }

  void childReadsAtAttach()
  {
    OpenFixture f;
    f.app.command(OPEN_DOCUMENT);
    OpenFileDialogProps props = f.app.chooser();
    loka::core::EmitterState delivered;
    delivered.bind(&changeFileAfterChoice, &f, false);
    props.onResult_ = &delivered;
    DialogResultTransport::Registration *registration = f.app.seal(props, target("opened.md"));
    f.app.settle();
    delete registration;
    MainNode &child = f.app.root(1);
    LOKA_VERIFY(Store::committedText(Shell::document(child)) == "after choice");
    f.app.command(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(f.config.rows.count() == 1);
  }

  void failedSaveToAlias()
  {
    OpenFixture f;
    LOKA_VERIFY(link(f.path("opened.md").c_str(), f.path("alias.md").c_str()) == 0);
    f.open("opened.md");
    MainNode &child = f.app.root(1);
    f.app.command(SAVE_AS_DOCUMENT, 1);
    testing::failTextChunkReadsAfter(2, 1);
    DialogResultTransport::Registration *delivery = f.app.seal(f.app.chooser(1), target("alias.md"), 1);
    f.app.admitWithoutReconciliation();
    delete delivery;
    LOKA_VERIFY(f.config.rows.find(child.props.document())->edited && savedBytes(f.path("opened.md")).empty()
                && status(child).find("Not saved. The file may be incomplete.") != std::string::npos);
    f.app.dispatch(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(Shell::dialog(child).get().kind() == Dialog::CONFIRM);
    f.app.settle();
    LOKA_VERIFY(find(&child, "SmirkdownEdit.ConfirmClose"));
    LOKA_VERIFY(unlink(f.path("alias.md").c_str()) == 0);
  }

  void markedOpen()
  {
    OpenFixture f;
    MainNode &root = f.app.root();
    TextDocument &text = Shell::document(root);
    Store::uncommitted(text, "mark");
    f.app.settle();
    f.app.command(OPEN_DOCUMENT);
    LOKA_VERIFY(!find(&root, "SmirkdownEdit.Open") && Shell::notice(root).equals(compositionNotice()));
    Store::uncommitted(text, 0);
    f.app.settle();
    f.app.command(OPEN_DOCUMENT);
    Store::uncommitted(text, "new mark");
    f.app.settle();
    f.app.choose(target("opened.md"));
    LOKA_VERIFY(!find(&root, "SmirkdownEdit.Open") && Shell::notice(root).equals(compositionNotice())
                && f.config.rows.count() == 1);
  }

  void openReadFailure()
  {
    OpenFixture f;
    f.open("missing.md");
    MainNode &failed = f.app.root(1);
    const std::string message = status(failed);
    LOKA_VERIFY(message == "Could not open missing.md. File read failed." && !find(&failed, "SmirkdownEdit.Editor"));
    LOKA_VERIFY(Shell::notice(f.app.root()).empty());
    f.app.command(SAVE_AS_DOCUMENT, 1);
    LOKA_VERIFY(!find(&failed, "SmirkdownEdit.Save"));
    f.app.command(SAVE_DOCUMENT, 1);
    LOKA_VERIFY(access(f.path("missing.md").c_str(), F_OK) != 0 && status(failed) == message);
    f.open("missing.md", 1);
    LOKA_VERIFY(status(failed).find("Already open.") != std::string::npos && f.config.rows.count() == 2);
    f.open("opened.md", 1);
    LOKA_VERIFY(f.config.rows.count() == 3 && status(failed) == message
                && status(f.app.root(2)) == "Characters 10, words 2");
    f.app.ask(1);
    LOKA_VERIFY(f.config.rows.count() == 2);
  }

  void initialStoreRefused(bool closeOpener)
  {
    typedef scene::Reply<TextReplacement> Reply;
    OpenFixture f;
    testing::failTextStoreCreations(1);
    f.mountBeforeReply();
    MainNode &child = f.app.root(1);
    TextDocument &doc = Shell::document(child);
    if (closeOpener)
      f.closeOpenerBeforeReply();

    // Command refresh publishes the store fact while preserving the pending replacement.
    LOKA_VERIFY(f.app.commitTextInput() == TEXT_INPUT_SETTLED);
    LOKA_VERIFY(!Store::store(doc) && doc.fact()->get().state() == TEXT_DOCUMENT_UNAVAILABLE
                && doc.replaceReply()->get().kind() == Reply::NO_REPLY);
    const std::string diagnosis = "Could not open opened.md. The document is unavailable.";
    LOKA_VERIFY(status(child) == diagnosis && !find(&child, "SmirkdownEdit.Editor"));
    f.app.settle();
    LOKA_VERIFY(doc.replaceReply()->get().kind() == Reply::REFUSED
                && doc.replaceReply()->get().reason() == TEXT_REPLACE_UNAVAILABLE);
    LOKA_VERIFY(status(child) == diagnosis && !find(&child, "SmirkdownEdit.Editor"));
  }

  void replacementStoreRefused(bool closeOpener)
  {
    typedef scene::Reply<TextReplacement> Reply;
    OpenFixture f;
    f.mountBeforeReply();
    MainNode &child = f.app.root(1);
    if (closeOpener)
      f.closeOpenerBeforeReply();
    TextDocument &doc = Shell::document(child);
    LOKA_VERIFY(Store::store(doc) && doc.replace(TextReplacement::Empty()) == scene::POST_QUEUE_FULL);
    testing::failTextStoreBirths(scene::TEXT_STORE_REFUSED_ALLOCATION, 1);
    f.app.settle();
    LOKA_VERIFY(doc.replaceReply()->get().kind() == Reply::REFUSED
                && doc.replaceReply()->get().reason() == TEXT_REPLACE_ALLOCATION);
    const std::string failed = status(child);
    LOKA_VERIFY(failed == "Could not open opened.md. Out of memory." && !find(&child, "SmirkdownEdit.Editor"));
    LOKA_VERIFY(doc.replace(TextReplacement::Empty()) == scene::POST_ACCEPTED);
    f.app.settle();
    LOKA_VERIFY(doc.replaceReply()->get().kind() == Reply::GRANTED && status(child) == failed
                && !find(&child, "SmirkdownEdit.Editor"));
    f.app.ask(closeOpener ? 0 : 1);
    LOKA_VERIFY(f.config.rows.count() == (closeOpener ? 0 : 1));
  }

  void openWhileLoading()
  {
    OpenFixture f;
    f.mountBeforeReply();
    MainNode &child = f.app.root(1);
    TextDocument &doc = Shell::document(child);
    scene::NodeComposition repeat;
    child.attachNode(repeat);
    LOKA_VERIFY(status(child).find("Loading.") == 0);
    f.app.dispatch(SAVE_DOCUMENT, 1);
    f.app.dispatch(SAVE_AS_DOCUMENT, 1);
    LOKA_VERIFY(!Shell::dialog(child).get().busy() && savedBytes(f.path("opened.md")) == "child text");
    f.app.dispatch(OPEN_DOCUMENT, 1);
    LOKA_VERIFY(Shell::dialog(child).get().kind() == Dialog::OPEN);
    for (unsigned i = 0; !find(&child, "SmirkdownEdit.Open"); ++i)
    {
      LOKA_VERIFY(i < 50);
      f.app.admitWithoutReconciliation();
    }
    f.app.choose(target("missing.md"), 1);
    LOKA_VERIFY(f.config.rows.count() == 3 && status(f.app.root(2)).find("Could not open missing.md.") == 0);
    LOKA_VERIFY(doc.replaceReply()->get().kind() == scene::Reply<TextReplacement>::GRANTED);
    testing::failTextStoreBirths(scene::TEXT_STORE_REFUSED_ALLOCATION, 1);
    LOKA_VERIFY(doc.replace(TextReplacement::Empty()) == scene::POST_ACCEPTED);
    f.app.settle();
    LOKA_VERIFY(doc.replaceReply()->get().kind() == scene::Reply<TextReplacement>::REFUSED
                && status(child) == "Characters 10, words 2" && find(&child, "SmirkdownEdit.Editor"));
  }

  void newAndCloseDuringLoad()
  {
    OpenFixture f;
    f.mountBeforeReply();
    f.app.dispatch(NEW_DOCUMENT, 1);
    LOKA_VERIFY(f.config.rows.count() == 3);
    f.app.dispatch(CLOSE_DOCUMENT, 1);
    LOKA_VERIFY(f.config.rows.count() == 2);
    f.app.settle();
    LOKA_VERIFY(f.app.liveCount() == 2 && status(f.app.root(1)) == "Characters 0, words 0");
  }

  void nativeCloseOfPendingReadyStore()
  {
    OpenFixture f;
    f.mountBeforeReply();
    MainNode &child = f.app.root(1);
    TextDocument &doc = Shell::document(child);
    LOKA_VERIFY(doc.fact()->get().state() == TEXT_DOCUMENT_AWAITING_STORE);
    LOKA_VERIFY(f.app.commitTextInput() == TEXT_INPUT_SETTLED);
    LOKA_VERIFY(doc.fact()->get().state() == TEXT_DOCUMENT_READY && doc.fact()->get().textRevision() == 0
                && Store::committedText(doc).empty());
    LOKA_VERIFY(doc.replaceReply()->get().kind() == scene::Reply<TextReplacement>::NO_REPLY
                && doc.replace(TextReplacement::Empty()) == scene::POST_QUEUE_FULL);
    LOKA_VERIFY(status(child).find("Loading.") == 0 && !find(&child, "SmirkdownEdit.Editor"));
    const loka::core::ItemId id = child.props.document();
    {
      loka::core::Operation turn;
      f.app.window(1).simulateCloseAsked();
    }
    LOKA_VERIFY(f.config.rows.closeAsked().get().id == id && !f.config.rows.find(id)
                && !Shell::dialog(child).get().busy());
    f.app.settle();
    LOKA_VERIFY(f.app.liveCount() == 1);
  }

  void openerGone()
  {
    OpenFixture f;
    f.mountBeforeReply();
    f.closeOpenerBeforeReply();
    f.app.settle();
    MainNode &child = f.app.root();
    LOKA_VERIFY(Store::committedText(Shell::document(child)) == "child text");
    LOKA_VERIFY(find(&child, "SmirkdownEdit.Editor") && status(child) == "Characters 10, words 2");
  }

  void reenterOpen(void *data)
  {
    static_cast<AppFixture *>(data)->dispatch(OPEN_DOCUMENT);
  }

  void openDialogPins()
  {
    OpenFixture f;
    AppFixture &app = f.app;
    app.command(SAVE_AS_DOCUMENT);
    app.command(OPEN_DOCUMENT);
    LOKA_VERIFY(find(&app.root(), "SmirkdownEdit.Save") && !find(&app.root(), "SmirkdownEdit.Open"));
    app.choose(Choice::Canceled());
    app.command(OPEN_DOCUMENT);
    Shell::checkDialogPolicy(app.root());
    OpenFileDialogProps props = app.chooser();
    LOKA_VERIFY(props.options_.purpose() == FILE_DIALOG_OPEN
                && props.options_.filter().compare(FileDialogFilter::DocumentType("Markdown", 8, "md", 2)) == 0);
    bool retired = false;
    LOKA_VERIFY(find(&app.root(), "SmirkdownEdit.Open")->adoptContext(new ChooserRetirement(retired)));
    loka::core::EmitterState reenter;
    reenter.bind(&reenterOpen, &app, false);
    props.onResult_ = &reenter;
    DialogResultTransport::Registration *registration = app.seal(props, Choice::Canceled());
    app.settle();
    delete registration;
    LOKA_VERIFY(retired && find(&app.root(), "SmirkdownEdit.Open"));
    app.choose(Choice());
    LOKA_VERIFY(!find(&app.root(), "SmirkdownEdit.Open") && f.config.rows.count() == 1);
    const Choice answers[] = {Choice::Canceled(), Choice::Error(1), Choice::Folder(target("dir").item)};
    const char *messages[] = {"", "Open dialog failed.", "Choose a file to open."};
    for (unsigned i = 0; i < 3; ++i)
    {
      app.command(OPEN_DOCUMENT);
      app.choose(answers[i]);
      LOKA_VERIFY(!find(&app.root(), "SmirkdownEdit.Open") && f.config.rows.count() == 1
                  && Shell::notice(app.root()).equals(loka::core::String(messages[i])));
    }
    for (unsigned i = 1; i < kMaxDocuments; ++i)
      app.command(NEW_DOCUMENT);
    f.open("opened.md", 2);
    LOKA_VERIFY(f.config.rows.count() == kMaxDocuments
                && status(app.root(2)).find("Cannot open another document window.") != std::string::npos
                && Shell::notice(app.root()).empty());
  }

} // namespace

int main()
{
  for (unsigned kind = 0; kind < 3; ++kind)
    draftStop(kind);
  for (unsigned pin = 0; pin < sizeof admissionCases / sizeof *admissionCases; ++pin)
    admissionBoundary(pin);
  soleInterval(false);
  soleInterval(true);
  oneByteTrimBounds();
  scalarQueryOffsets();
  indexReplayCost(1);
  indexReplayCost(256);
  staleWithoutCapture();
  finalCodeLF();
  for (size_t i = 0; i < sizeof dialectCases / sizeof *dialectCases; ++i)
    for (unsigned width = 1; width <= 256; width *= 2)
      dialectCase(i, width);
  for (unsigned i = 0; i < 46; ++i)
    for (unsigned width = 1; width <= 256; width *= 2)
      dialectBounds(i, width);
  for (unsigned i = 0; i < 7; ++i)
    for (unsigned width = 1; width <= 256; width *= 2)
      dialectSlice(i, width);
  for (unsigned width = 1; width <= 256; width *= 2)
  {
    dialectDrain(width);
    dialectWriter(width);
  }
  for (unsigned i = 45; i <= 46; ++i)
    for (size_t split = 1; split < std::strlen(dialectCases[i].source); ++split)
      dialectCase(i, static_cast<unsigned>(split));
  characterHandover();
  structuralHandover();
  crossingHandover();
  burstHandover();
  emptyHandover();
  tableDraftRefusal();
  scalarCut();
  physicalLineCut();
  writerFence();
  blankLines();
  staleRefusal();
  previewStartupRefusal(0, "No preview yet.");
  previewStartupRefusal(1, "Section 0 unavailable.");
  indexAndFencePins();
  previewPins();
  childReadsAtAttach();
  openedDocumentFocus();
  openedDocument();
  failedSaveToAlias();
  markedOpen();
  openReadFailure();
  initialStoreRefused(false);
  replacementStoreRefused(false);
  openWhileLoading();
  newAndCloseDuringLoad();
  nativeCloseOfPendingReadyStore();
  openerGone();
  initialStoreRefused(true);
  replacementStoreRefused(true);
  openDialogPins();
  saveForCloseWithDestination();
  saveForCloseThroughChooser();
  removalPins();
  writeEntryPins();
  nestedSaveProjection();
  cleanMalformedChoice();
  saveWithoutStore();
  asksDuringWrite(false, true);
  asksDuringWrite(false, false);
  asksDuringWrite(true, true);
  asksDuringWrite(true, false);
  savePins();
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
  checkEditorFocus(app, 0);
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
  const MenuItemDefinition *open = file->itemsHead()->nextInComposition;
  LOKA_VERIFY(open && open->title.equals(loka::core::String("Open...")) && open->shortcutKey == 'o');
  const MenuItemDefinition *save = open->nextInComposition;
  LOKA_VERIFY(save && save->title.equals(loka::core::String("Save")) && save->shortcutKey == 's');
  const MenuItemDefinition *saveAs = save->nextInComposition;
  LOKA_VERIFY(saveAs && saveAs->title.equals(loka::core::String("Save As...")) && !saveAs->shortcutKey);
  const MenuItemDefinition *close = saveAs->nextInComposition;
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
  LOKA_VERIFY(status(root).find("Counts and preview unavailable.") != std::string::npos);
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
      LOKA_VERIFY(status(other).find("Not now") == std::string::npos);
    }
    app.confirm(ConfirmResult::Save(), 1);
    if (!composing)
    {
      LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(overlapping.id, overlapping.seq));
      app.choose(Choice::Canceled(), 1);
    }
    LOKA_VERIFY(app.liveCount() == 2 && documents.find(initiating.id) && documents.find(initiating.id)->edited);
    LOKA_VERIFY(documents.closeAnswer().get() == CloseAnswer(initiating.id, initiating.seq));
    LOKA_VERIFY(Store::committedText(otherText) == "keep this text" && !find(&other, "SmirkdownEdit.ConfirmClose"));
    if (composing)
      LOKA_VERIFY(status(other).find("Not now") != std::string::npos);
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
