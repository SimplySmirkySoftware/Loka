#include "Checklist.hpp"
#include "app/CommandSet.hpp"
#include "app/ConfirmDialog.hpp"
#include "app/Menu.hpp"
#include "app/PlatformContext.hpp"
#include "app/bootstrap/PlatformBootstrap.hpp"
#include "app/core/App.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/AppConfigurable.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/controls/EditText.hpp"
#include "app/nodes/controls/TextDocumentEditor.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Match.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/PolicyScope.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "app/text/TextReader.hpp"
#include "core/util/ScopedPtr.hpp"
#include <cstdio>
#include <cstring>
#include <string>

unsigned long checklistTicks();
bool primePublicScrap();
bool scrapEquals(const char *bytes);

namespace docapp
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using loka::core::String;

  const int FIELD = 1, DOCUMENT = 2;
  enum Command
  {
    DONE,
    REPLACE,
    TOGGLE,
    MODAL,
    QUIT,
    UNDO,
    CUT,
    COPY,
    PASTE,
    SELECT_ALL,
    COMMAND_COUNT
  };
  enum WindowId
  {
    X,
    Y
  };
  class Config;
  class DocumentWindow;

  struct Props : NodePropsBase<Props>
  {
    typedef DocumentWindow NodeType;
    struct TypeTag
    {
    };
    Props(Config &app, WindowId id)
        : app(&app),
          id(id)
    {
    }
    Config *app;
    WindowId id;
    bool operator<(const PropsBase &rhs) const
    {
      return rhs.propsTypeId() == this->propsTypeId() && this->id < static_cast<const Props &>(rhs).id;
    }
  };

  struct Snapshot
  {
    explicit Snapshot(const TextDocument *document = 0);
    bool selection(long a, long b) const
    {
      return this->valid && ((this->anchor == a && this->caret == b) || (this->anchor == b && this->caret == a));
    }
    bool fullySelected() const
    {
      return !this->body.empty() && this->selection(0, static_cast<long>(this->body.size()));
    }
    bool follows(const Snapshot &prior) const
    {
      return this->valid
             && (!prior.valid
                 || (this->body == prior.body ? this->revision == prior.revision : this->revision > prior.revision));
    }
    bool valid;
    std::string body;
    unsigned long revision;
    long anchor, caret;
    void print(FILE *file, char name) const;
  };

  class DocumentWindow : public StdCompositionBoundaryNodeBase<Props>
  {
  public:
    explicit DocumentWindow(const Props &p);
    Snapshot sample() const
    {
      return Snapshot(&this->text);
    }
    TextViewAttachment::Value attachmentValue() const
    {
      return this->attachment.get().value();
    }
    bool focused(int key) const
    {
      return this->focus.state()->get().is(key);
    }
    bool locked() const
    {
      return this->readOnly.get();
    }
    bool fieldEquals(const char *bytes) const
    {
      return this->field.get().equals(String::Literal(bytes));
    }
    bool canceled() const
    {
      return this->answer.get().kind == ConfirmResult::CONFIRM_CANCEL;
    }
    bool seed()
    {
      return this->replace(this->props.id == X ? "X" : "Y");
    }
    bool granted(unsigned length) const
    {
      const Reply<TextReplacement> &reply = this->text.replaceReply()->get();
      return reply.kind() == Reply<TextReplacement>::GRANTED && reply.requested().logicalLength() == length;
    }
    void attachNode(NodeComposition &);
    void detachNode(NodeComposition &);
    void composeNode(NodeComposition &);
    void declareBindings(BindingToken &t)
    {
      t.actions(this->commands_, this, &DocumentWindow::command);
      if (this->props.id == X)
        t.watch(*this->answer.state(), this, &DocumentWindow::dismissDialog);
    }

  private:
    TextDocument text;
    NodeState<TextViewAttachment> attachment;
    Focus<int> focus;
    NodeState<String> field;
    NodeState<bool> readOnly, dialog;
    NodeState<ConfirmResult> answer;
    bool replace(const char *value);
    void dismissDialog()
    {
      this->dialog.set(false);
    }
    void command(Command cmd);
    CommandSet<Command, COMMAND_COUNT> commands_;
  };

  class Config : public AppConfigurable
  {
  public:
    Config(PlatformContext *ctx, FILE *file, bool ime)
        : AppConfigurable(ctx),
          app(0),
          file_(file),
          ime_(ime),
          phase_(FIRST_TURN),
          steps_(0),
          index_(0),
          number_(0),
          passes_(0),
          failures_(0)
    {
      this->windows[X] = this->windows[Y] = 0;
    }
    App *app;
    DocumentWindow *windows[2];
    loka::core::MutableState<String> status;
    void compose(AppComposition &c)
    {
      c << WindowDef(WindowProps()
                         .frame(24, 222, 470, 128)
                         .title("Y")
                         .idlePolicy(this->idlePolicy())
                         .scene(Boundary<DocumentWindow>(Props(*this, Y))))
        << WindowDef(WindowProps()
                         .frame(16, 38, 470, 156)
                         .title("X")
                         .idlePolicy(this->idlePolicy())
                         .scene(Boundary<DocumentWindow>(Props(*this, X))));
    }
    IdlePolicy idlePolicy() const
    {
      return IdlePolicy::interval(0.25);
    }
    void onIdle(double seconds);
    bool handleKeyPress(char key)
    {
      ++this->interval_.keys;
      if (this->phase_ == RUNNING)
        std::fprintf(this->file_, "INFO fallback-key=%02x\r", static_cast<unsigned char>(key));
      return true;
    }
    void command(Command cmd);
    bool running() const
    {
      return this->phase_ == RUNNING;
    }
    bool checking(Check check) const
    {
      return this->running() && this->steps_[this->index_].check == check;
    }
    bool admitReplacement()
    {
      if (!this->checking(REPLACED) || this->interval_.replaceAttempted)
        return false;
      this->interval_.replaceAttempted = true;
      return true;
    }
    void replacementResult(bool posted)
    {
      this->record("post-replace", posted);
    }
    bool openMode() const
    {
      return this->steps_ == open;
    }
    bool returned();

  private:
    enum Phase
    {
      FIRST_TURN,
      START,
      SEEDING,
      RUNNING,
      AWAIT_QUIT_PASS,
      AWAIT_RECORDED_EXIT
    };
    void requestExit(Phase phase)
    {
      this->phase_ = phase;
      std::fflush(this->file_);
      this->app->requestQuitAtCompletion();
    }
    void prompt();
    void evaluate(bool timeout);
    void record(const char *label, bool ok, bool timeout = false)
    {
      if (ok)
        ++this->passes_;
      else
        ++this->failures_;
      std::fprintf(this->file_, "%s %s%s\r", ok ? "PASS" : "FAIL", label, timeout ? " timeout" : "");
    }
    FILE *file_;
    const bool ime_;
    Phase phase_;
    const Step *steps_;
    unsigned index_, number_;
    struct Interval
    {
      Interval()
          : started(checklistTicks()),
            replaceAttempted(false),
            keys(0),
            edits(0),
            lastEdit(COMMAND_COUNT)
      {
      }
      bool expired() const
      {
        return checklistTicks() - this->started >= 180UL * 60;
      }
      unsigned long started;
      bool replaceAttempted;
      unsigned keys, edits;
      Command lastEdit;
    } interval_;
    unsigned passes_, failures_;
    Snapshot previous_[2];
  };

  DocumentWindow::DocumentWindow(const Props &p)
      : StdCompositionBoundaryNodeBase<Props>(p)
  {
    this->document(this->text);
    this->state(this->attachment, TextViewAttachment());
    this->state(this->focus);
    this->state(this->field, String());
    this->state(this->readOnly, false);
    this->state(this->dialog, false);
    this->state(this->answer, ConfirmResult());
  }

  void DocumentWindow::attachNode(NodeComposition &)
  {
    this->props.app->windows[this->props.id] = this;
  }
  void DocumentWindow::detachNode(NodeComposition &c)
  {
    this->props.app->windows[this->props.id] = 0;
    StdCompositionBoundaryNodeBase<Props>::detachNode(c);
  }
  void DocumentWindow::command(Command cmd)
  {
    Config &app = *this->props.app;
    if (cmd == REPLACE)
    {
      if (this->props.id == X && app.admitReplacement())
      {
        const bool selectionReady = !app.openMode() || this->sample().fullySelected();
        app.replacementResult(selectionReady && this->replace("NEW"));
      }
    }
    else if (cmd == TOGGLE)
    {
      if (this->props.id == X && app.running())
      {
        this->readOnly.set(!this->readOnly.get());
        this->focus.post(DOCUMENT);
      }
    }
    else if (cmd == MODAL)
    {
      if (this->props.id == X && app.checking(DIALOG_CANCEL) && this->answer.get().kind == ConfirmResult::CONFIRM_NONE)
        this->dialog.set(true);
    }
    else
      app.command(cmd);
  }

  void DocumentWindow::composeNode(NodeComposition &c)
  {
    MenuDefinition edit = Menu("Edit");
    edit << MenuItem("").actionType(MENU_ACTION_EDIT_UNDO).onClick(this->commands_.slot<UNDO>()) << MenuSeparator()
         << MenuItem("").actionType(MENU_ACTION_EDIT_CUT).onClick(this->commands_.slot<CUT>())
         << MenuItem("").actionType(MENU_ACTION_EDIT_COPY).onClick(this->commands_.slot<COPY>())
         << MenuItem("").actionType(MENU_ACTION_EDIT_PASTE).onClick(this->commands_.slot<PASTE>())
         << MenuItem("").actionType(MENU_ACTION_EDIT_SELECT_ALL).onClick(this->commands_.slot<SELECT_ALL>());
    c.menuBar(
        MenuBarDefinition() << (Menu("File") << MenuItem("Quit").shortcut('q').onClick(this->commands_.slot<QUIT>()))
                            << edit
                            << (Menu("Checklist")
                                << MenuItem("Done").shortcut('j').onClick(this->commands_.slot<DONE>())
                                << MenuItem("Replace X").shortcut('r').onClick(this->commands_.slot<REPLACE>())
                                << MenuItem("Toggle read-only").shortcut('l').onClick(this->commands_.slot<TOGGLE>())
                                << MenuItem("Open dialog").shortcut('m').onClick(this->commands_.slot<MODAL>())));
    TextDocumentEditor editor(this->text);
    editor.attachment(this->attachment).focusedAs(this->focus, DOCUMENT);
    if (this->props.id == X)
    {
      TextDocumentEditor locked(editor);
      locked.presentation(TextViewPresentation(TextStyle(), 0, true));
      c.declare(VStack() << Text(&this->props.app->status)
                         << (Box().width(320).height(24) << EditText(this->field).focusedAs(this->focus, FIELD))
                         << (Box().width(360).height(64)
                             << Match(*this->readOnly.state())
                                    .arm(true, PolicyScopeDefinition().destroyOnDetach() << locked)
                                    .otherwise(PolicyScopeDefinition().destroyOnDetach() << editor))
                         << (Show(*this->dialog.state())
                             << ConfirmDialog(ConfirmDialogOptions(String::Literal("Type z, then click Cancel.")))
                                    .result(this->answer)));
    }
    else
      c.declare(VStack() << Text(&this->props.app->status) << (Box().width(360).height(64) << editor));
  }

  bool DocumentWindow::replace(const char *value)
  {
    loka::core::resource::Blob blob = loka::core::resource::Blob::Create();
    if (!blob.tryAssign(reinterpret_cast<const unsigned char *>(value), std::strlen(value)))
      return false;
    blob.sealBytes();
    TextReplacement replacement;
    return TextReplacement::FromUtf8(blob, TextPlacement::End(), replacement) == TEXT_DOCUMENT_OK
           && this->text.replace(replacement) == POST_ACCEPTED;
  }

  Snapshot::Snapshot(const TextDocument *document)
      : valid(false),
        revision(0),
        anchor(-1),
        caret(-1)
  {
    if (!document || !document->fact())
      return;
    const TextDocumentFact fact = document->fact()->get();
    this->revision = fact.textRevision();
    unsigned long position;
    if (document->queryUtf8Offset(fact.selectionAnchor(), position))
      this->anchor = static_cast<long>(position);
    if (document->queryUtf8Offset(fact.caret(), position))
      this->caret = static_cast<long>(position);
    TextReader reader(*document);
    char bytes[64];
    unsigned long count;
    TextReadResult result;
    while ((result = reader.read(bytes, sizeof(bytes), count)) == TEXT_READ_MORE)
      this->body.append(bytes, count);
    this->valid = result == TEXT_READ_END;
  }

  void Snapshot::print(FILE *file, char name) const
  {
    std::fprintf(file, " %c.body=", name);
    if (!this->valid)
      std::fputs("<unavailable>", file);
    for (std::size_t i = 0; i < this->body.size(); ++i)
    {
      unsigned char ch = static_cast<unsigned char>(this->body[i]);
      if (ch >= 0x20 && ch < 0x7f && ch != '\\')
        std::fputc(ch, file);
      else
        std::fprintf(file, "\\x%02x", ch);
    }
    std::fprintf(file, " sel=%ld,%ld rev=%lu", this->anchor, this->caret, this->revision);
  }

  void Config::onIdle(double)
  {
    DocumentWindow *x = this->windows[X], *y = this->windows[Y];
    // Idle precedes presentation. Give the rail one full completion before choosing a mode.
    if (this->phase_ == FIRST_TURN)
    {
      this->phase_ = START;
      return;
    }
    if (this->phase_ == START)
    {
      TextViewAttachment::Value a = x ? x->attachmentValue() : TextViewAttachment::VIEW_DETACHED;
      this->steps_ = a == TextViewAttachment::VIEW_ATTACHED              ? open
                     : a == TextViewAttachment::VIEW_REFUSED_UNSUPPORTED ? closed
                                                                         : 0;
      if (!y
          || (y->attachmentValue() != TextViewAttachment::VIEW_ATTACHED
              && y->attachmentValue() != TextViewAttachment::VIEW_REFUSED_UNSUPPORTED))
        this->steps_ = 0;
      std::fprintf(this->file_,
                   "INFO mode=%s\r",
                   this->steps_ == open     ? "open"
                   : this->steps_ == closed ? "closed"
                                            : "invalid");
      if (this->interval_.keys)
        std::fprintf(this->file_, "INFO startup-keys=%u\r", this->interval_.keys);
      const bool attached = this->steps_ && y && y->attachmentValue() == a;
      std::fprintf(this->file_,
                   "INFO attachment X=%d Y=%d\r",
                   static_cast<int>(a),
                   y ? static_cast<int>(y->attachmentValue()) : -1);
      this->record("attachments", attached);
      if (!attached)
      {
        this->requestExit(AWAIT_RECORDED_EXIT);
        return;
      }
      const bool seeded = x->seed() && y->seed();
      this->record("post-seeds", seeded);
      if (!seeded)
      {
        this->requestExit(AWAIT_RECORDED_EXIT);
        return;
      }
      this->phase_ = SEEDING;
      return;
    }
    if (this->phase_ == SEEDING)
    {
      const Snapshot sx = x ? x->sample() : Snapshot(), sy = y ? y->sample() : Snapshot();
      const bool ok =
          x && y && x->granted(1) && y->granted(1) && sx.valid && sy.valid && sx.body == "X" && sy.body == "Y";
      this->record("initial-bodies", ok);
      if (!ok)
      {
        this->requestExit(AWAIT_RECORDED_EXIT);
        return;
      }
      this->previous_[X] = sx;
      this->previous_[Y] = sy;
      this->phase_ = RUNNING;
      this->prompt();
    }
    else if (this->running() && this->interval_.expired())
      this->evaluate(true);
  }

  void Config::prompt()
  {
    const Step &step = this->steps_[this->index_];
    const String line = String::FromInt(++this->number_) + " " + step.input + (step.check == FINISH ? "" : "; Cmd-J");
    this->status.set(line);
    std::fprintf(this->file_, "PROMPT %u %s%s\r", this->number_, step.input, step.check == FINISH ? "" : "; Cmd-J");
    this->interval_ = Interval();
    // Both rows judge the public scrap; a known distinct TEXT makes a verb that exports nothing visible.
    if ((step.check == COPY_CONTROL || step.check == WRITABLE_CUT) && !primePublicScrap())
      this->record("prime-public-scrap", false);
    if (step.check == PLACEHOLDER)
      std::fputs("INFO manual placeholder inspect Editor unavailable\r", this->file_);
    if (step.check == HIGHLIGHT)
      std::fputs("INFO manual highlight inspect X for stale highlight\r", this->file_);
    if (step.check == RESUME)
      std::fputs("INFO manual typing-after-finder requires a Finder round trip\r", this->file_);
    std::fflush(this->file_);
  }

  void Config::command(Command cmd)
  {
    if (this->phase_ == AWAIT_QUIT_PASS || this->phase_ == AWAIT_RECORDED_EXIT)
      return;
    if (cmd == QUIT)
    {
      if (this->phase_ == RUNNING && this->steps_[this->index_].check == FINISH)
        this->evaluate(this->interval_.expired());
      else
      {
        this->record("early-quit", false);
        this->requestExit(AWAIT_RECORDED_EXIT);
      }
      return;
    }
    if (this->phase_ != RUNNING)
      return;
    switch (cmd)
    {
    case DONE:
    {
      const bool late = this->interval_.expired();
      if (late || !this->checking(FINISH))
        this->evaluate(late);
      return;
    }
    case REPLACE:
    case TOGGLE:
    case MODAL:
      return; // Handled at the originating DocumentWindow.
    case UNDO:
    case CUT:
    case COPY:
    case PASTE:
    case SELECT_ALL:
      ++this->interval_.edits;
      this->interval_.lastEdit = cmd;
      std::fprintf(this->file_, "INFO fallback-edit=%d\r", static_cast<int>(cmd));
      return;
    case QUIT:
    case COMMAND_COUNT:
      return;
    }
  }

  void Config::evaluate(bool timeout)
  {
    const Step &step = this->steps_[this->index_];
    DocumentWindow *x = this->windows[X], *y = this->windows[Y];
    const Snapshot sx = x ? x->sample() : Snapshot(), sy = y ? y->sample() : Snapshot();
    const char *expected = step.x ? step.x : this->ime_ ? "NEWkfg\xe6\x97\xa5\xe6\x9c\xach" : "NEWkfgh";
    bool ok = x && sx.valid && sx.body == expected && (step.y ? y && sy.valid && sy.body == step.y : y == 0);
    const bool openMode = this->steps_ == open;
    const TextViewAttachment::Value attachment =
        openMode ? TextViewAttachment::VIEW_ATTACHED : TextViewAttachment::VIEW_REFUSED_UNSUPPORTED;
    ok = ok && x->attachmentValue() == attachment && (!y || y->attachmentValue() == attachment);
    ok = ok && sx.follows(this->previous_[X]) && (!y || sy.follows(this->previous_[Y]));
    const DocumentWindow *observed = step.check == Y_FOCUS ? y : x;
    const bool documentFocus = observed && observed->focused(DOCUMENT);
    const bool fieldFocus = observed && observed->focused(FIELD);
    if (step.field)
      ok = ok && x->fieldEquals(step.field);
    if (openMode)
      ok = ok && !this->interval_.keys && !this->interval_.edits;
    switch (step.check)
    {
    case REPLACED:
      ok = ok && this->interval_.replaceAttempted && x->granted(3);
      break;
    case FIELD_TAB:
    case FIELD_Q:
      ok = ok && fieldFocus && !this->interval_.keys && !this->interval_.edits;
      break;
    case Y_FOCUS:
      ok = ok && documentFocus;
      break;
    case CLOSED_COPY:
      ok = ok && this->interval_.edits == 1 && this->interval_.lastEdit == COPY;
      break;
    case READ_ONLY:
    case RO_JAPANESE:
      ok = ok && documentFocus && x->locked();
      break;
    case RO_PASTE:
      ok = ok && documentFocus && x->locked() && sx.selection(sx.body.size(), sx.body.size());
      break;
    case WRITABLE_CUT:
      ok = ok && documentFocus && !x->locked() && this->previous_[X].valid
           && scrapEquals(this->previous_[X].body.c_str());
      break;
    case WRITABLE_PASTE:
    case RESUME:
      ok = ok && documentFocus && !x->locked();
      break;
    case COPY_CONTROL:
      ok = ok && documentFocus && x->locked() && scrapEquals("X") && sx.selection(0, 1);
      break;
    case COPY_SELECTION:
      ok = ok && documentFocus && x->locked() && scrapEquals(expected) && sx.fullySelected();
      break;
    case DIALOG_CANCEL:
      ok = ok && documentFocus && x->canceled();
      break;
    case DOCUMENT_FOCUS:
    case JAPANESE:
    case SURVIVOR:
      ok = ok && documentFocus && !x->locked();
      break;
    case HIGHLIGHT:
      ok = ok && sx.selection(3, 3);
      break;
    case PARKED_TYPING:
      ok = ok && !documentFocus;
      break;
    case PLACEHOLDER:
    case FINISH:
      break;
    }
    const char *label = step.check == HIGHLIGHT ? "replacement-selection" : step.label;
    if (timeout)
      this->record(step.check == PLACEHOLDER ? "placeholder-ack" : label, false, true);
    else if (step.check != PLACEHOLDER && (step.check != FINISH || !ok))
      this->record(label, ok);
    std::fputs("INFO", this->file_);
    sx.print(this->file_, 'X');
    if (y)
      sy.print(this->file_, 'Y');
    else
      std::fputs(" Y=<closed>", this->file_);
    std::fprintf(this->file_,
                 " focus-%c=%s keys=%u edits=%u\r",
                 step.check == Y_FOCUS ? 'Y' : 'X',
                 documentFocus ? "doc"
                 : fieldFocus  ? "field"
                               : "none",
                 this->interval_.keys,
                 this->interval_.edits);
    // A manual pause is not judged, so it must not move the baseline the next judged row compares against.
    if (sx.valid && step.check != PLACEHOLDER)
      this->previous_[X] = sx;
    if (sy.valid && step.check != PLACEHOLDER)
      this->previous_[Y] = sy;
    if (step.check == FINISH)
    {
      this->requestExit(!timeout && ok ? AWAIT_QUIT_PASS : AWAIT_RECORDED_EXIT);
      return;
    }
    ++this->index_;
    if (this->steps_[this->index_].check == JAPANESE && !this->ime_)
    {
      std::fputs("INFO KOTOERI absent: skipping IME steps\r", this->file_);
      while (this->steps_[this->index_].check != SURVIVOR)
        ++this->index_;
    }
    this->prompt();
  }

  bool Config::returned()
  {
    if (this->phase_ == AWAIT_QUIT_PASS)
      this->record("quit", true);
    else if (this->phase_ != AWAIT_RECORDED_EXIT)
    {
      this->record("exited-before-quit", false);
      return false;
    }
    // The runner must validate the expected mode and counts as well as this footer.
    std::fprintf(this->file_,
                 "DOCAPP DONE pass=%u fail=%u mode=%s\r",
                 this->passes_,
                 this->failures_,
                 this->steps_ == open     ? "open"
                 : this->steps_ == closed ? "closed"
                                          : "invalid");
    return this->failures_ == 0;
  }
} // namespace docapp

int main()
{
  loka::platform::InitPlatformRuntime();
  loka::core::ScopedPtr<PlatformContext> ctx(loka::platform::CreatePlatformContext());
  if (!ctx.get())
    return 1;
  FILE *file = std::fopen("DOCAPP.TXT", "wb");
  if (!file)
    return 1;
  FILE *marker = std::fopen("KOTOERI", "rb");
  const bool ime = marker != 0;
  if (marker)
    std::fclose(marker);
  bool passed;
  {
    docapp::Config config(ctx.get(), file, ime);
    loka::core::ScopedPtr<App> app(ctx->createApp(&config, 0, 0));
    if (!app.get())
    {
      std::fclose(file);
      return 1;
    }
    config.app = app.get();
    app->run();
    passed = config.returned();
  }
  const bool written = !std::ferror(file);
  return std::fclose(file) == 0 && written && passed ? 0 : 1;
}
