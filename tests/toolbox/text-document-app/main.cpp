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
    explicit Snapshot(DocumentWindow *window);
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
    TextDocument text;
    NodeState<TextViewAttachment> attachment;
    Focus<int> focus;
    NodeState<String> field;
    NodeState<bool> readOnly, dialog;
    NodeState<ConfirmResult> answer;
    bool replace(const char *value);
    bool granted() const
    {
      return this->text.replaceReply()->get().kind() == Reply<TextReplacement>::GRANTED;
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
      this->revision_[X] = this->revision_[Y] = 0;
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
    void command(Command cmd, DocumentWindow &sender);
    void unexpectedExit()
    {
      this->record("exited-before-quit", false);
      this->finish();
    }
    void finish();
    bool complete() const
    {
      return this->phase_ == COMPLETE;
    }

  private:
    enum Phase
    {
      FIRST_TURN,
      START,
      SEEDING,
      RUNNING,
      COMPLETE
    };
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
    /** A fresh interval begins with each prompt. The first idle sample can
        include time before the prompt (for example a blocking modal). */
    struct Interval
    {
      Interval()
          : seconds(-1),
            keys(0),
            edits(0),
            lastEdit(COMMAND_COUNT)
      {
      }
      void tick(double delta)
      {
        this->seconds = this->seconds < 0 ? 0 : this->seconds + delta;
      }
      double seconds;
      unsigned keys, edits;
      Command lastEdit;
    } interval_;
    unsigned passes_, failures_;
    unsigned long revision_[2];
    const char *previous_[2];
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
    this->props.app->command(cmd, *this);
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

  Snapshot::Snapshot(DocumentWindow *window)
      : valid(false),
        revision(0),
        anchor(-1),
        caret(-1)
  {
    if (!window || !window->text.fact())
      return;
    const TextDocumentFact fact = window->text.fact()->get();
    this->revision = fact.textRevision();
    unsigned long position;
    if (window->text.queryUtf8Offset(fact.selectionAnchor(), position))
      this->anchor = static_cast<long>(position);
    if (window->text.queryUtf8Offset(fact.caret(), position))
      this->caret = static_cast<long>(position);
    TextReader reader(window->text);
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

  void Config::onIdle(double seconds)
  {
    if (this->complete())
      return;
    this->interval_.tick(seconds);
    DocumentWindow *x = this->windows[X], *y = this->windows[Y];
    // Idle precedes presentation. Give the rail one full completion before choosing a mode.
    if (this->phase_ == FIRST_TURN)
    {
      this->phase_ = START;
      return;
    }
    if (this->phase_ == START)
    {
      TextViewAttachment::Value a = x ? x->attachment.get().value() : TextViewAttachment::VIEW_DETACHED;
      this->steps_ = a == TextViewAttachment::VIEW_ATTACHED              ? open
                     : a == TextViewAttachment::VIEW_REFUSED_UNSUPPORTED ? closed
                                                                         : 0;
      std::fprintf(this->file_,
                   "INFO mode=%s\r",
                   this->steps_ == open     ? "open"
                   : this->steps_ == closed ? "closed"
                                            : "invalid");
      if (this->interval_.keys)
        std::fprintf(this->file_, "INFO startup-keys=%u\r", this->interval_.keys);
      const bool attached = this->steps_ && y && y->attachment.get().value() == a;
      std::fprintf(this->file_,
                   "INFO attachment X=%d Y=%d\r",
                   static_cast<int>(a),
                   y ? static_cast<int>(y->attachment.get().value()) : -1);
      this->record("attachments", attached);
      if (!attached)
      {
        this->finish();
        return;
      }
      const bool seeded = x->replace("X") && y->replace("Y");
      this->record("post-seeds", seeded);
      if (!seeded)
      {
        this->finish();
        return;
      }
      this->phase_ = SEEDING;
      return;
    }
    if (this->phase_ == SEEDING)
    {
      Snapshot sx(x), sy(y);
      const bool ok =
          x && y && x->granted() && y->granted() && sx.valid && sy.valid && sx.body == "X" && sy.body == "Y";
      this->record("initial-bodies", ok);
      if (!ok)
      {
        this->finish();
        return;
      }
      this->previous_[X] = "X";
      this->previous_[Y] = "Y";
      this->revision_[X] = sx.revision;
      this->revision_[Y] = sy.revision;
      this->phase_ = RUNNING;
      this->prompt();
    }
    else if (this->interval_.seconds >= 180.0)
      this->evaluate(true);
  }

  void Config::prompt()
  {
    const Step &step = this->steps_[this->index_];
    const String line = String::FromInt(++this->number_) + " " + step.input + (step.check == FINISH ? "" : "; Cmd-J");
    this->status.set(line);
    std::fprintf(this->file_, "PROMPT %u %s%s\r", this->number_, step.input, step.check == FINISH ? "" : "; Cmd-J");
    std::fflush(this->file_);
    this->interval_ = Interval();
  }

  void Config::command(Command cmd, DocumentWindow &sender)
  {
    if (this->complete())
      return;
    if (cmd == QUIT)
    {
      if (this->phase_ == RUNNING && this->steps_[this->index_].check == FINISH)
        this->evaluate(false);
      else
      {
        this->record("early-quit", false);
        this->finish();
      }
      return;
    }
    if (this->phase_ != RUNNING)
      return;
    switch (cmd)
    {
    case DONE:
      if (this->steps_[this->index_].check != FINISH)
        this->evaluate(false);
      return;
    case REPLACE:
      if (sender.props.id == X && this->steps_[this->index_].check == REPLACED)
        this->record("post-replace", sender.replace("NEW"));
      return;
    case TOGGLE:
      if (sender.props.id == X)
      {
        sender.readOnly.set(!sender.readOnly.get());
        sender.focus.post(DOCUMENT);
      }
      return;
    case MODAL:
      if (sender.props.id == X && this->steps_[this->index_].check == DIALOG_CANCEL
          && sender.answer.get().kind == ConfirmResult::CONFIRM_NONE)
        sender.dialog.set(true);
      return;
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
    Snapshot sx(x), sy(y);
    const char *expected = step.x ? step.x : this->ime_ ? "NEWkfg\xe6\x97\xa5\xe6\x9c\xach" : "NEWkfgh";
    bool ok = x && sx.valid && sx.body == expected && (step.y ? y && sy.valid && sy.body == step.y : y == 0);
    const bool openMode = this->steps_ == open;
    const TextViewAttachment::Value attachment =
        openMode ? TextViewAttachment::VIEW_ATTACHED : TextViewAttachment::VIEW_REFUSED_UNSUPPORTED;
    ok = ok && x->attachment.get().value() == attachment && (!y || y->attachment.get().value() == attachment);
    ok = ok && (sx.body == this->previous_[X] ? sx.revision == this->revision_[X] : sx.revision > this->revision_[X])
         && (!y
             || (this->previous_[Y] && sy.body == this->previous_[Y] ? sy.revision == this->revision_[Y]
                                                                     : sy.revision > this->revision_[Y]));
    const bool documentFocus = x && x->focus.state()->get().is(DOCUMENT);
    const bool fieldFocus = x && x->focus.state()->get().is(FIELD);
    if (step.field)
      ok = ok && x->field.get().equals(String::Literal(step.field));
    if (openMode)
      ok = ok && !this->interval_.keys && !this->interval_.edits;
    switch (step.check)
    {
    case REPLACED:
      ok = ok && x->granted() && x->text.replaceReply()->get().requested().logicalLength() == 3;
      break;
    case FIELD_TAB:
      ok = ok && fieldFocus;
      break;
    case Y_FOCUS:
      ok = ok && y && y->focus.state()->get().is(DOCUMENT);
      break;
    case FIELD_Q:
      ok = ok && fieldFocus;
      break;
    case CLOSED_COPY:
      ok = ok && this->interval_.edits == 1 && this->interval_.lastEdit == COPY;
      break;
    case READ_ONLY:
    case RO_JAPANESE:
      ok = ok && documentFocus && x->readOnly.get();
      break;
    case COPY_CONTROL:
      ok = ok && documentFocus && x->readOnly.get() && scrapEquals("X")
           && ((sx.anchor == 0 && sx.caret == 1) || (sx.caret == 0 && sx.anchor == 1));
      break;
    case COPY_SELECTION:
      ok = ok && documentFocus && x->readOnly.get() && scrapEquals(expected)
           && ((sx.anchor == 0 && sx.caret == static_cast<long>(sx.body.size()))
               || (sx.caret == 0 && sx.anchor == static_cast<long>(sx.body.size())));
      break;
    case DIALOG_CANCEL:
      ok = ok && documentFocus && x->answer.get().kind == ConfirmResult::CONFIRM_CANCEL;
      break;
    case DOCUMENT_FOCUS:
    case JAPANESE:
    case SURVIVOR:
      ok = ok && documentFocus && !x->readOnly.get();
      break;
    case BODIES:
    case FINISH:
      break;
    }
    this->record(step.label, ok && !timeout, timeout);
    std::fputs("INFO", this->file_);
    sx.print(this->file_, 'X');
    if (y)
      sy.print(this->file_, 'Y');
    else
      std::fputs(" Y=<closed>", this->file_);
    std::fprintf(this->file_,
                 " focus=%s keys=%u edits=%u\r",
                 documentFocus ? "doc"
                 : fieldFocus  ? "field"
                               : "none",
                 this->interval_.keys,
                 this->interval_.edits);
    this->previous_[X] = expected;
    this->previous_[Y] = step.y;
    this->revision_[X] = sx.revision;
    this->revision_[Y] = sy.revision;
    if (step.check == FINISH)
    {
      this->finish();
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

  void Config::finish()
  {
    if (this->complete())
      return;
    this->phase_ = COMPLETE;
    std::fprintf(this->file_,
                 "DOCAPP DONE pass=%u fail=%u mode=%s\r",
                 this->passes_,
                 this->failures_,
                 this->steps_ == open     ? "open"
                 : this->steps_ == closed ? "closed"
                                          : "invalid");
    std::fflush(this->file_);
    this->app->requestQuitAtCompletion();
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
    if (!config.complete())
    {
      config.unexpectedExit();
    }
  }
  return std::fclose(file) == 0 ? 0 : 1;
}
