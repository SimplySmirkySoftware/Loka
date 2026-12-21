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

  typedef loka::app::DocumentFacts Document;
  inline Document untitled()
  {
    return Document(loka::core::String::Literal("Untitled"), false);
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

  enum Operation
  {
    NONE,
    OPEN,
    SAVE,
    CONFIRM_CLOSE,
    SAVE_FOR_CLOSE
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
      this->state(this->operation_, NONE);
      this->state(this->openResult_, Choice());
      this->state(this->saveResult_, Choice());
      this->state(this->confirmResult_, loka::app::ConfirmResult::none());
      this->state(this->error_, loka::core::String());
      this->document(this->text_);
      this->state(this->attachment_, loka::app::TextViewAttachment());
      this->state(this->snapshot_, Snapshot());
      this->state(this->stale_, true);
      this->state(this->status_, loka::core::String());
    }

    virtual void declareBindings(loka::app::scene::BindingToken &t)
    {
      this->props.assertInitialized();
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
      t.watch(*this->error_.state(), this, &MainNode::updateStatus);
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
      MatchDefinition<Operation> dialog = Match(*this->operation_.state());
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
      c.declare(
          VStack() << Text(this->status_.state()).TEST_ID("SmirkdownEdit.Status")
                   << TextDocumentEditor(this->text_).attachment(this->attachment_).TEST_ID("SmirkdownEdit.Editor")
                   << dialog);
    }

  private:
#ifdef TEST_BUILD
    friend class ::SmirkdownEditTestAccess;
#endif
    void onCommand(FileCommand command)
    {
      switch (command)
      {
      case smirkdown::NEW_DOCUMENT:
        this->newDocument();
        break;
      case smirkdown::OPEN_DOCUMENT:
        this->openDocument();
        break;
      case smirkdown::CLOSE_DOCUMENT:
        this->decideClose(loka::app::CloseAsk::none());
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
      if (this->operation_.get() == NONE)
      {
        loka::core::StateTrackerGuard guard(this->tracker());
        if (this->props.documents()->open(untitled()).isNone())
          this->error_.set(loka::core::String::Literal("Cannot open another document window."));
      }
    }
    void onCloseAsked()
    {
      const loka::app::CloseAsk ask = this->props.documents()->closeAsked().get();
      if (ask.id != this->props.document() || this->answered_.matches())
        return;
      this->answered_ = loka::app::scene::KeySnapshot<loka::app::CloseAsk>(&this->props.documents()->closeAsked());
      this->decideClose(ask);
    }
    void decideClose(const loka::app::CloseAsk &ask)
    {
      if (this->operation_.get() != NONE)
      {
        if (!ask.id.isNone())
          this->props.documents()->declineClose(ask);
        return;
      }
      const Document *entry = this->props.documents()->find(this->props.document());
      if (entry && entry->edited)
      {
        this->operation_.set(CONFIRM_CLOSE);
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
      this->operation_.set(NONE);
      const loka::app::CloseAsk &ask = this->answered_.value();
      if (!ask.id.isNone())
        this->props.documents()->declineClose(ask);
    }
    void completeConfirm()
    {
      using namespace loka::app;
      const ConfirmResult result = this->confirmResult_.get();
      if (this->operation_.get() != CONFIRM_CLOSE || result.kind == ConfirmResult::CONFIRM_NONE)
        return;
      switch (result.kind)
      {
      case ConfirmResult::CONFIRM_CANCEL:
        this->declineConfirmedClose();
        break;
      case ConfirmResult::CONFIRM_DISCARD:
        this->closeDocument();
        break;
      case ConfirmResult::CONFIRM_ERROR:
        this->error_.set(loka::core::String::Literal("Confirmation dialog failed."));
        this->declineConfirmedClose();
        break;
      case ConfirmResult::CONFIRM_SAVE:
      {
        if (this->marked())
        {
          this->declineConfirmedClose();
          return;
        }
        this->operation_.set(SAVE_FOR_CLOSE);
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
      if (this->operation_.get() == NONE && !this->marked())
        this->operation_.set(OPEN);
    }
    void saveAsDocument()
    {
      if (this->operation_.get() == NONE && !this->marked())
        this->operation_.set(SAVE);
    }
    void saveDocument()
    {
      if (this->operation_.get() != NONE)
        return;
      const Choice file = this->currentFile();
      if (file.kind == Choice::RESULT_FILE)
        this->write(file.item);
      else
        this->saveAsDocument();
    }

    void opened()
    {
      this->completeChooser(OPEN, this->openResult_.get());
    }
    void saved()
    {
      this->completeChooser(this->operation_.get() == SAVE_FOR_CLOSE ? SAVE_FOR_CLOSE : SAVE, this->saveResult_.get());
    }
    void completeChooser(Operation expected, const Choice &result)
    {
      if (this->operation_.get() != expected || (result.kind == Choice::RESULT_NONE && expected != SAVE_FOR_CLOSE))
        return;
      this->operation_.set(NONE);
      switch (result.kind)
      {
      case Choice::RESULT_FILE:
        if (expected == SAVE_FOR_CLOSE)
          this->completeSaveForClose(this->write(result.item));
        else if (expected == OPEN)
          this->read(result.item);
        else
          this->write(result.item);
        return;
      case Choice::RESULT_FOLDER:
      case Choice::RESULT_ERROR:
        this->error_.set(loka::core::String::Literal("File dialog failed."));
        break;
      case Choice::RESULT_CANCELED:
      case Choice::RESULT_NONE:
        break;
      }
      if (expected == SAVE_FOR_CLOSE)
        this->declineConfirmedClose();
    }

    bool marked()
    {
      if (this->text_.fact()->get().state() != loka::app::TEXT_DOCUMENT_MARKED)
        return false;
      this->error_.set(loka::core::String());
      return true;
    }
    void read(const loka::file::File &file)
    {
      using namespace loka::app;
      if (this->marked())
        return;
      TextReplacement body;
      if (ReadTextReplacement(*this->props.platformContext(), file, TextPlacement::Start(), body) != TEXT_DOCUMENT_OK
          || this->text_.replace(body) != scene::POST_ACCEPTED)
        this->error_.set(loka::core::String::Literal("Cannot open the file."));
      else
        this->error_.set(loka::core::String());
    }
    void replaceCompleted()
    {
      using namespace loka::app;
      const scene::Reply<TextReplacement> &reply = this->text_.replaceReply()->get();
      if (reply.kind() == scene::Reply<TextReplacement>::REFUSED)
      {
        if (reply.reason() == TEXT_REPLACE_COMPOSING)
          this->error_.set(loka::core::String());
        else
          this->error_.set(loka::core::String::Literal("Cannot replace the document."));
      }
    }
    bool write(const loka::file::File &file)
    {
      using namespace loka::app;
      if (this->marked())
        return false;
      if (WriteTextDocument(this->props.platformContext(), file, this->text_) != TEXT_DOCUMENT_OK)
      {
        this->error_.set(loka::core::String::Literal("Save failed."));
        return false;
      }
      this->saved_ = TextDocumentOrigin(file, this->text_.fact()->get().textRevision());
      this->publishFacts();
      this->error_.set(loka::core::String());
      return true;
    }

    loka::app::TextDocumentOrigin baseline() const
    {
      const loka::app::TextDocumentOrigin origin = this->text_.fact()->get().origin();
      return this->saved_.revision() >= origin.revision() ? this->saved_ : origin;
    }
    Choice currentFile() const
    {
      loka::file::File file;
      return this->baseline().querySource(file) ? Choice::File(file) : Choice();
    }
    void publishFacts()
    {
      const Document *entry = this->props.documents()->find(this->props.document());
      if (!entry)
        return;
      const loka::app::TextDocumentOrigin base = this->baseline();
      loka::file::File file;
      Document next = untitled();
      if (base.querySource(file))
      {
        const loka::core::String name = file.name();
        if (!name.empty())
          next.title = name;
      }
      next.edited = this->text_.fact()->get().textRevision() != base.revision();
      if (next.edited != entry->edited || !next.title.equals(entry->title))
      {
        loka::core::StateTrackerGuard guard(this->tracker());
        this->props.documents()->update(this->props.document(), next);
      }
    }
    void documentChanged()
    {
      this->capture_.update(this->text_, this->snapshot_, this->stale_);
      this->publishFacts();
      this->updateStatus();
    }
    void updateStatus()
    {
      using namespace loka::app;
      using loka::core::String;
      const Snapshot &body = this->snapshot_.get();
      unsigned long line, column;
      char position[80], counts[96];
      if (!this->stale_.get() && body.caret(this->text_, line, column))
        ::snprintf(position, sizeof position, "Line %lu, column %lu", line, column);
      else
        std::strcpy(position, "Line -, column -");
      ::snprintf(counts, sizeof counts, "   Characters %lu, words %lu", body.characters(), body.words());
      String message;
      const TextDocumentState state = this->text_.fact()->get().state();
      const TextViewAttachment::Value view = this->attachment_.get().value();
      if (state == TEXT_DOCUMENT_UNAVAILABLE
          || (view != TextViewAttachment::VIEW_ATTACHED && view != TextViewAttachment::VIEW_DETACHED))
        message = String::Literal("Editor unavailable on this system.");
      if (!this->error_.get().empty())
        message += message.empty() ? this->error_.get() : String::Literal("   ") + this->error_.get();
      else if (message.empty() && this->stale_.get())
        message = String(state == TEXT_DOCUMENT_MARKED ? "Not now. Finish text composition first." : "Counts pending.");
      if (!message.empty())
        message += "   ";
      this->status_.set(message + position + counts);
    }
    loka::app::TextDocument text_;
    Capture capture_;
    loka::app::scene::NodeState<Snapshot> snapshot_;
    loka::app::scene::NodeState<bool> stale_;
    loka::app::scene::NodeState<loka::app::TextViewAttachment> attachment_;
    loka::app::TextDocumentOrigin saved_;
    loka::app::CommandSet<FileCommand, FILE_COMMAND_COUNT> commands_;
    loka::app::scene::KeySnapshot<loka::app::CloseAsk> answered_;
    loka::app::scene::NodeState<Operation> operation_;
    loka::app::scene::NodeState<Choice> openResult_, saveResult_;
    loka::app::scene::NodeState<loka::app::ConfirmResult> confirmResult_;
    loka::app::scene::NodeState<loka::core::String> error_;
    loka::app::scene::NodeState<loka::core::String> status_;
  };
} // namespace smirkdown
#endif
