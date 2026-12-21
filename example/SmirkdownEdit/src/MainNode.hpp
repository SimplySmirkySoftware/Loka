#ifndef LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP
#define LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP

#include "Capture.hpp"
#include <cstdio>
#include "app/scene/BorrowedKeys.hpp"
#include "app/scene/KeySnapshot.hpp"
#include "app/scene/node/ComponentNode.hpp"
#include "app/core/DocumentFacts.hpp"
#include "app/core/DocumentRoster.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/controls/TextDocumentEditor.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/Fragment.hpp"
#include "app/nodes/nestable/Match.hpp"
#include "app/nodes/nestable/PolicyScope.hpp"
#include "app/nodes/Text.hpp"
#include "app/Menu.hpp"
#include "app/CommandSet.hpp"
#include "app/OpenFileDialog.hpp"
#include "app/ConfirmDialog.hpp"
#include "app/TextDocumentFile.hpp"

#ifdef TEST_BUILD
class SmirkdownEditTestAccess;
#endif

namespace smirkdown
{
  typedef loka::app::FileChooserResult Choice;

  inline loka::core::String compositionNotice()
  {
    return loka::core::String::Literal("Not now. Finish text composition first.");
  }

  /** Retained by the roster from chooser completion until the replacement lands or the row closes. */
  struct InitialLoad
  {
    loka::file::File file;
    loka::app::TextReplacement replacement;
    loka::core::ItemId opener;
  };

  struct Document : loka::app::DocumentFacts
  {
    Document()
        : DocumentFacts(loka::core::String::Literal("Untitled"), false)
    {
    }
    InitialLoad load;
    loka::core::String message;
  };
  inline Document untitled()
  {
    return Document();
  }
  enum
  {
    kMaxDocuments = 8
  };

  enum FileCommand
  {
    NEW_DOCUMENT,
    OPEN_DOCUMENT,
    CLOSE_DOCUMENT,
    SAVE_DOCUMENT,
    SAVE_AS_DOCUMENT,
    FILE_COMMAND_COUNT
  };

  enum OperationKind
  {
    NONE,
    OPEN,
    SAVE,
    CONFIRM_CLOSE,
    SAVE_FOR_CLOSE,
    POST_INITIAL_REPLACEMENT
  };
  enum DocumentPhase
  {
    LOADING,
    EDITING
  };
  struct Operation
  {
    Operation(OperationKind value = NONE, const loka::app::CloseAsk &request = loka::app::CloseAsk::none())
        : kind(value),
          ask(request)
    {
    }
    bool operator==(const Operation &other) const
    {
      return this->kind == other.kind && this->ask == other.ask;
    }
    bool operator!=(const Operation &other) const
    {
      return !(*this == other);
    }
    OperationKind kind;
    loka::app::CloseAsk ask;
  };

  /** Dialog selection and the initial replacement post follow the settled operation. */
  class OperationProjection : public loka::core::DerivedState<OperationKind>::EvalFn
  {
  public:
    explicit OperationProjection(const loka::app::scene::NodeState<Operation> &operation)
        : operation_(operation)
    {
    }
    virtual OperationKind operator()()
    {
      return this->operation_.get().kind;
    }

  private:
    const loka::app::scene::NodeState<Operation> &operation_;
  };
  /** Last known destination and the revision known to be recoverable there. */
  class SavePoint
  {
  public:
    SavePoint()
        : known_(true)
    {
    }
    explicit SavePoint(const loka::app::TextDocumentOrigin &saved)
        : saved_(saved),
          known_(true)
    {
    }
    void writeFailed(const loka::file::File &target, const loka::app::TextDocumentOrigin &origin)
    {
      loka::file::File current;
      if (this->destination(origin).querySource(current) && current.compare(target) == 0)
        this->known_ = false;
    }
    const loka::app::TextDocumentOrigin &destination(const loka::app::TextDocumentOrigin &origin) const
    {
      return this->saved_.revision() >= origin.revision() ? this->saved_ : origin;
    }
    bool dirty(const loka::app::TextDocumentFact &fact) const
    {
      return !this->known_ || fact.textRevision() != this->destination(fact.origin()).revision();
    }

  private:
    loka::app::TextDocumentOrigin saved_;
    bool known_;
  };
  class MainTypeTag
  {
  };
  class MainNode;

  struct MainProps : loka::app::scene::NodePropsBase<MainProps>
  {
    typedef MainTypeTag TypeTag;
    typedef MainNode NodeType;
    MainProps &platformContext(PlatformContext *value)
    {
      this->keys_.set(PLATFORM, value);
      return *this;
    }
    PlatformContext *platformContext() const
    {
      return static_cast<PlatformContext *>(const_cast<void *>(this->keys_.get(PLATFORM)));
    }
    MainProps &documents(loka::app::DocumentRoster<Document, kMaxDocuments> *value)
    {
      this->keys_.set(DOCUMENTS, value);
      return *this;
    }
    loka::app::DocumentRoster<Document, kMaxDocuments> *documents() const
    {
      return static_cast<loka::app::DocumentRoster<Document, kMaxDocuments> *>(
          const_cast<void *>(this->keys_.get(DOCUMENTS)));
    }
    MainProps &document(loka::core::ItemId value)
    {
      this->document_ = value;
      return *this;
    }
    loka::core::ItemId document() const
    {
      return this->document_;
    }
    void assertInitialized() const
    {
      assert(this->keys_.complete());
    }
    bool operator<(const loka::app::scene::PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const MainProps &other = static_cast<const MainProps &>(rhs);
      if (!(this->keys_ == other.keys_))
        return this->keys_ < other.keys_;
      if (this->document_.generation != other.document_.generation)
        return this->document_.generation < other.document_.generation;
      return this->document_.seq < other.document_.seq;
    }

  private:
    enum Key
    {
      PLATFORM,
      DOCUMENTS,
      KEY_COUNT
    };
    loka::app::scene::BorrowedKeys<KEY_COUNT> keys_;
    loka::core::ItemId document_;
  };

  class ConfirmCloseTypeTag
  {
  };
  class ConfirmCloseNode;

  /** Borrows the document identity and forwards the owner's rail result channel. */
  struct ConfirmCloseProps : loka::app::scene::NodePropsBase<ConfirmCloseProps>
  {
    typedef ConfirmCloseTypeTag TypeTag;
    typedef ConfirmCloseNode NodeType;
    MainProps document;
    loka::app::scene::NodeState<loka::app::ConfirmResult> result;
    ConfirmCloseProps(const MainProps &owner, const loka::app::scene::NodeState<loka::app::ConfirmResult> &channel)
        : document(owner),
          result(channel)
    {
    }
    bool operator<(const loka::app::scene::PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const ConfirmCloseProps &other = static_cast<const ConfirmCloseProps &>(rhs);
      if (this->document < other.document)
        return true;
      if (other.document < this->document)
        return false;
      return this->result.state() < other.result.state();
    }
  };

  /** Captures the current title when the confirmation arm mounts, not at app composition. */
  class ConfirmCloseNode : public loka::app::scene::ComponentNodeWithProps<ConfirmCloseProps>
  {
  public:
    explicit ConfirmCloseNode(const ConfirmCloseProps &props)
        : loka::app::scene::ComponentNodeWithProps<ConfirmCloseProps>(props)
    {
    }

  protected:
    virtual void composeChildren(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using namespace loka::core;
      const Document *entry = this->props.document.documents()->find(this->props.document.document());
      const String title = entry ? entry->title : String::Literal("Untitled");
      c.declare(ConfirmDialog(ConfirmDialogOptions(String::Literal("Save changes to ") + title + "?"))
                    .result(this->props.result)
                    .testId("SmirkdownEdit.ConfirmClose"));
    }
  };

  /** One document owner; chooser facts arrive through separate rail-written channels. */
  class MainNode : public loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>
  {

  public:
    typedef MainTypeTag TypeTag;
    explicit MainNode(const MainProps &props)
        : loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>(props),
          answered_(&props.documents()->closeAsked(), loka::app::CloseAsk::none())
    {
      const Document *entry = props.documents()->find(props.document());
      this->state(this->phase_,
                  entry && entry->load.replacement.stage() != loka::app::TextReplacement::NONE ? LOADING : EDITING);
      this->state(this->operation_, Operation());
      this->derived(this->operationKind_, this->operation_, new (std::nothrow) OperationProjection(this->operation_));
      this->state(this->openResult_, Choice());
      this->state(this->saveResult_, Choice());
      this->state(this->confirmResult_, loka::app::ConfirmResult::none());
      this->document(this->text_);
      this->state(this->attachment_, loka::app::TextViewAttachment());
      this->state(this->snapshot_, Snapshot());
      this->state(this->stale_, true);
      this->state(this->status_, loka::core::String());
    }

    virtual void declareBindings(loka::app::scene::BindingToken &t)
    {
      this->props.assertInitialized();
      t.watch(*this->operationKind_.state(), this, &MainNode::postInitialReplacement);
      t.actions(this->commands_, this, &MainNode::onCommand);
      t.watch(*this->confirmResult_.state(), this, &MainNode::completeConfirm);
      // Immediate: a request published before this node mounted (a document
      // opened and asked to close in one turn, a Quit that reached a row whose
      // window was not admitted yet) is answered at attach, not lost.
      t.watch(const_cast<loka::core::State<loka::app::CloseAsk> &>(this->props.documents()->closeAsked()),
              this,
              &MainNode::onCloseAsked,
              true);
      t.watch(*this->text_.fact(), this, &MainNode::documentChanged, true);
      t.watch(*this->text_.replaceReply(), this, &MainNode::replaceCompleted);
      t.watch(*this->openResult_.state(), this, &MainNode::opened);
      t.watch(*this->saveResult_.state(), this, &MainNode::saved);
      t.watch(*this->attachment_.state(), this, &MainNode::updateStatus);
      t.watch(const_cast<loka::core::State<loka::core::ListRevision> &>(this->props.documents()->revision()),
              this,
              &MainNode::updateStatus);
    }

    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using namespace loka::core;
      c.menuBar(MenuBarDefinition()
                << StandardMenuPresets()
                << (Menu("File")
                    << MenuItem("New").onClick(this->commands_.slot<smirkdown::NEW_DOCUMENT>())
                    << MenuItem("Open...").shortcut('o').onClick(this->commands_.slot<smirkdown::OPEN_DOCUMENT>())
                    << MenuItem("Close").shortcut('w').onClick(this->commands_.slot<smirkdown::CLOSE_DOCUMENT>())
                    << MenuItem("Save").shortcut('s').onClick(this->commands_.slot<smirkdown::SAVE_DOCUMENT>())
                    << MenuItem("Save As...").onClick(this->commands_.slot<smirkdown::SAVE_AS_DOCUMENT>()))
                << EditMenu());
      // One seat on the operation: at most one dialog exists, and none while idle.
      const PolicyScopeDefinition saveDialog = PolicyScopeDefinition().destroyOnDetach()
                                               << SaveFileDialog(String::Literal("untitled.md"))
                                                      .filterPolicy(FILE_DIALOG_FILTER_ALL_FILES_TEXT)
                                                      .result(this->saveResult_)
                                                      .testId("SmirkdownEdit.Save");
      MatchDefinition<OperationKind> dialog = Match(*this->operationKind_.state());
      dialog
          .arm(OPEN,
               PolicyScopeDefinition().destroyOnDetach() << OpenFileDialog()
                                                                .filterPolicy(FILE_DIALOG_FILTER_ALL_FILES_TEXT)
                                                                .result(this->openResult_)
                                                                .testId("SmirkdownEdit.Open"))
          .arm(SAVE, saveDialog)
          .arm(CONFIRM_CLOSE,
               PolicyScopeDefinition().destroyOnDetach()
                   << scene::Component(ConfirmCloseProps(this->props, this->confirmResult_)))
          .arm(SAVE_FOR_CLOSE, saveDialog)
          .otherwise(Fragment());
      MatchDefinition<DocumentPhase> body = Match(*this->phase_.state());
      body.arm(LOADING, Text("Loading...").TEST_ID("SmirkdownEdit.Loading"))
          .arm(EDITING,
               Fragment()
                   << Text(this->status_.state()).TEST_ID("SmirkdownEdit.Status")
                   << TextDocumentEditor(this->text_).attachment(this->attachment_).TEST_ID("SmirkdownEdit.Editor"));
      c.declare(VStack() << body << dialog);
    }

  private:
#ifdef TEST_BUILD
    friend class ::SmirkdownEditTestAccess;
#endif
    const Document *liveRow() const
    {
      return this->props.documents()->find(this->props.document());
    }
    void onCommand(FileCommand command)
    {
      const Document *entry = this->liveRow();
      if (!entry || this->phase_.get() == LOADING || (command != NEW_DOCUMENT && this->marked()))
        return;
      switch (command)
      {
      case smirkdown::NEW_DOCUMENT:
        this->newDocument();
        break;
      case smirkdown::OPEN_DOCUMENT:
        this->openDocument();
        break;
      case smirkdown::CLOSE_DOCUMENT:
        this->decideClose(*entry, loka::app::CloseAsk::none());
        break;
      case smirkdown::SAVE_DOCUMENT:
        this->saveDocument();
        break;
      case smirkdown::SAVE_AS_DOCUMENT:
        this->saveAsDocument();
        break;
      case FILE_COMMAND_COUNT:
        break;
      }
    }

    void newDocument()
    {
      if (this->operation_.get().kind == NONE)
      {
        loka::core::StateTrackerGuard guard(this->tracker());
        if (this->props.documents()->open(untitled()).isNone())
          this->message(loka::core::String::Literal("Cannot open another document window."));
      }
    }
    void onCloseAsked()
    {
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      const loka::app::CloseAsk ask = this->props.documents()->closeAsked().get();
      if (ask.id != this->props.document() || this->answered_.matches())
        return;
      this->answered_ = loka::app::scene::KeySnapshot<loka::app::CloseAsk>(&this->props.documents()->closeAsked());
      if (this->marked())
        this->props.documents()->declineClose(ask);
      else
        this->decideClose(*entry, ask);
    }
    void decideClose(const Document &entry, const loka::app::CloseAsk &ask)
    {
      if (this->operation_.get().kind != NONE)
      {
        if (!ask.id.isNone())
          this->props.documents()->declineClose(ask);
        return;
      }
      if (entry.edited)
      {
        this->operation_.set(Operation(CONFIRM_CLOSE, ask));
        return;
      }
      this->closeDocument();
    }
    void closeDocument()
    {
      loka::core::StateTrackerGuard guard(this->tracker());
      // A second Close before admission finds the document already gone.
      const loka::core::ListEditResult result = this->props.documents()->close(this->props.document());
      assert(result == loka::core::EDIT_OK || result == loka::core::EDIT_ID_NOT_FOUND);
      (void)result;
    }
    void declineConfirmedClose()
    {
      const loka::app::CloseAsk ask = this->operation_.get().ask;
      this->operation_.set(NONE);
      if (!ask.id.isNone())
        this->props.documents()->declineClose(ask);
    }
    void completeConfirm()
    {
      using namespace loka::app;
      if (!this->liveRow())
        return;
      const ConfirmResult result = this->confirmResult_.get();
      if (this->operation_.get().kind != CONFIRM_CLOSE || result.kind == ConfirmResult::CONFIRM_NONE)
        return;
      if ((result.kind == ConfirmResult::CONFIRM_DISCARD || result.kind == ConfirmResult::CONFIRM_SAVE)
          && this->marked())
      {
        this->declineConfirmedClose();
        return;
      }
      switch (result.kind)
      {
      case ConfirmResult::CONFIRM_CANCEL:
        this->declineConfirmedClose();
        break;
      case ConfirmResult::CONFIRM_DISCARD:
        this->closeDocument();
        break;
      case ConfirmResult::CONFIRM_ERROR:
        this->message(loka::core::String::Literal("Confirmation dialog failed."));
        this->declineConfirmedClose();
        break;
      case ConfirmResult::CONFIRM_SAVE:
      {
        this->operation_.set(Operation(SAVE_FOR_CLOSE, this->operation_.get().ask));
        const Choice destination = this->currentFile();
        if (destination.kind == Choice::RESULT_FILE)
          this->completeSaveForClose(this->write(destination.item));
        break;
      }
      case ConfirmResult::CONFIRM_NONE:
        break;
      }
    }
    void completeSaveForClose(bool committed)
    {
      if (committed)
        this->closeDocument();
      else
        this->declineConfirmedClose();
    }
    void openDocument()
    {
      if (this->operation_.get().kind == NONE)
        this->operation_.set(OPEN);
    }
    void saveAsDocument()
    {
      if (this->operation_.get().kind == NONE)
        this->operation_.set(SAVE);
    }
    void saveDocument()
    {
      if (this->operation_.get().kind != NONE)
        return;
      const Choice file = this->currentFile();
      if (file.kind == Choice::RESULT_FILE)
        this->write(file.item);
      else
        this->saveAsDocument();
    }

    void opened()
    {
      if (!this->liveRow())
        return;
      this->completeChooser(OPEN, this->openResult_.get());
    }
    void saved()
    {
      if (!this->liveRow())
        return;
      this->completeChooser(this->operation_.get().kind == SAVE_FOR_CLOSE ? SAVE_FOR_CLOSE : SAVE,
                            this->saveResult_.get());
    }
    void completeChooser(OperationKind expected, const Choice &result)
    {
      if (this->operation_.get().kind != expected || (result.kind == Choice::RESULT_NONE && expected != SAVE_FOR_CLOSE))
        return;
      if (expected != SAVE_FOR_CLOSE)
        this->operation_.set(NONE);
      switch (result.kind)
      {
      case Choice::RESULT_FILE:
        if (this->marked())
        {
          if (expected == SAVE_FOR_CLOSE)
            this->declineConfirmedClose();
          return;
        }
        if (expected == SAVE_FOR_CLOSE)
          this->completeSaveForClose(this->write(result.item));
        else if (expected == OPEN)
          this->openFile(result);
        else
          this->write(result.item);
        return;
      case Choice::RESULT_FOLDER:
      case Choice::RESULT_ERROR:
        this->message(loka::core::String::Literal("File dialog failed."));
        break;
      case Choice::RESULT_CANCELED:
      case Choice::RESULT_NONE:
        break;
      }
      if (expected == SAVE_FOR_CLOSE)
        this->declineConfirmedClose();
    }

    void message(const loka::core::String &value)
    {
      this->messageFor(this->props.document(), value);
    }
    void messageFor(loka::core::ItemId id, const loka::core::String &value)
    {
      const Document *entry = this->props.documents()->find(id);
      if (!entry || entry->message.equals(value))
        return;
      Document next = *entry;
      next.message = value;
      this->props.documents()->update(id, next);
    }
    bool marked()
    {
      if (this->text_.fact()->get().state() != loka::app::TEXT_DOCUMENT_MARKED)
        return false;
      this->message(compositionNotice());
      return true;
    }
    void openFile(const Choice &choice)
    {
      using namespace loka::app;
      Document next;
      if (ReadTextReplacement(
              *this->props.platformContext(), choice.item, TextPlacement::Start(), next.load.replacement)
          != TEXT_DOCUMENT_OK)
      {
        this->message(loka::core::String::Literal("Cannot open the file."));
        return;
      }
      next.load.file = choice.item;
      next.title = next.load.file.name();
      next.load.opener = this->props.document();
      if (this->props.documents()->open(next).isNone())
        this->message(loka::core::String::Literal("Cannot open another document window."));
      else
        this->message(loka::core::String());
    }
    void refuseLoad(const Document &entry)
    {
      const loka::core::ItemId opener = entry.load.opener;
      Document released = entry;
      released.load = InitialLoad();
      this->props.documents()->update(this->props.document(), released);
      this->messageFor(opener, loka::core::String::Literal("Cannot open the file."));
      this->closeDocument();
    }
    void replaceCompleted()
    {
      using namespace loka::app;
      const Document *entry = this->liveRow();
      if (entry && this->phase_.get() == LOADING
          && this->text_.replaceReply()->get().kind() == scene::Reply<TextReplacement>::REFUSED)
        this->refuseLoad(*entry);
    }
    bool write(const loka::file::File &file)
    {
      using namespace loka::app;
      const TextDocumentResult result = WriteTextDocument(this->props.platformContext(), file, this->text_);
      if (result != TEXT_DOCUMENT_OK)
      {
        if (result == TEXT_DOCUMENT_WRITE_FAILED || result == TEXT_DOCUMENT_FLUSH_FAILED
            || result == TEXT_DOCUMENT_CLOSE_FAILED)
        {
          this->saved_.writeFailed(file, this->text_.fact()->get().origin());
          this->publishFacts();
          this->message(loka::core::String::Literal("Save failed. The chosen file may be incomplete: ") + file.name());
        }
        else
          this->message(loka::core::String::Literal("Save failed."));
        return false;
      }
      this->saved_ = SavePoint(TextDocumentOrigin(file, this->text_.fact()->get().textRevision()));
      this->publishFacts();
      this->message(loka::core::String());
      return true;
    }

    Choice currentFile() const
    {
      loka::file::File file;
      return this->saved_.destination(this->text_.fact()->get().origin()).querySource(file) ? Choice::File(file)
                                                                                            : Choice();
    }
    void publishFacts()
    {
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      Document next = *entry;
      const Choice file = this->currentFile();
      next.title = file.kind == Choice::RESULT_FILE ? file.item.name() : loka::core::String();
      if (next.title.empty())
        next.title = loka::core::String::Literal("Untitled");
      next.edited = this->saved_.dirty(this->text_.fact()->get());
      if (next.edited != entry->edited || !next.title.equals(entry->title))
      {
        loka::core::StateTrackerGuard guard(this->tracker());
        this->props.documents()->update(this->props.document(), next);
      }
    }
    // Document publication closes the replace door. The derived operation is delivered at settlement.
    void postInitialReplacement()
    {
      const Document *entry = this->liveRow();
      if (!entry || this->operationKind_.get() != POST_INITIAL_REPLACEMENT)
        return;
      if (this->text_.replace(entry->load.replacement) != loka::app::scene::POST_ACCEPTED)
        this->refuseLoad(*entry);
    }
    void documentChanged()
    {
      using namespace loka::app;
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      const TextDocumentFact &fact = this->text_.fact()->get();
      if (this->phase_.get() == LOADING)
      {
        if (fact.origin().revision() == 0)
        {
          if (fact.state() == TEXT_DOCUMENT_READY)
            this->operation_.set(POST_INITIAL_REPLACEMENT);
          else if (fact.state() == TEXT_DOCUMENT_UNAVAILABLE)
            this->refuseLoad(*entry);
          return;
        }
        Document landed = *entry;
        landed.load = InitialLoad();
        this->props.documents()->update(this->props.document(), landed);
        this->operation_.set(NONE);
        this->phase_.set(EDITING);
      }
      else if (fact.state() != TEXT_DOCUMENT_MARKED && entry->message.equals(compositionNotice()))
        this->message(loka::core::String());
      this->capture_.update(this->text_, this->snapshot_, this->stale_);
      this->publishFacts();
      this->updateStatus();
    }
    void updateStatus()
    {
      using namespace loka::app;
      using loka::core::String;
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      const Snapshot &body = this->snapshot_.get();
      char counts[96];
      ::snprintf(counts, sizeof counts, "Characters %lu, words %lu", body.characters(), body.words());
      String message;
      const TextDocumentState state = this->text_.fact()->get().state();
      const TextViewAttachment::Value view = this->attachment_.get().value();
      if (state == TEXT_DOCUMENT_UNAVAILABLE
          || (view != TextViewAttachment::VIEW_ATTACHED && view != TextViewAttachment::VIEW_DETACHED))
        message = String::Literal("Editor unavailable on this system.");
      if (!entry->message.empty())
        message += message.empty() ? entry->message : String::Literal("   ") + entry->message;
      if (this->stale_.get())
        message += message.empty() ? String::Literal("Counts pending.") : String::Literal("   Counts pending.");
      if (!message.empty())
        message += "   ";
      this->status_.set(message + counts);
    }
    loka::app::TextDocument text_;
    Capture capture_;
    loka::app::scene::NodeState<Snapshot> snapshot_;
    loka::app::scene::NodeState<bool> stale_;
    loka::app::scene::NodeState<loka::app::TextViewAttachment> attachment_;
    SavePoint saved_;
    loka::app::scene::NodeState<DocumentPhase> phase_;
    loka::app::CommandSet<FileCommand, FILE_COMMAND_COUNT> commands_;
    loka::app::scene::KeySnapshot<loka::app::CloseAsk> answered_;
    loka::app::scene::NodeState<Operation> operation_;
    loka::app::scene::DerivedNodeState<OperationKind> operationKind_;
    loka::app::scene::NodeState<Choice> openResult_, saveResult_;
    loka::app::scene::NodeState<loka::app::ConfirmResult> confirmResult_;
    loka::app::scene::NodeState<loka::core::String> status_;
  };
} // namespace smirkdown
#endif
