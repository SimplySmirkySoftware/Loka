#ifndef LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP
#define LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP

#include "Capture.hpp"
#include <cstdio>
#include "app/scene/BorrowedKeys.hpp"
#include "app/scene/KeySnapshot.hpp"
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
#include "app/ConfirmDialog.hpp"

#ifdef TEST_BUILD
class SmirkdownEditTestAccess;
#endif

namespace smirkdown
{
  inline loka::core::String compositionNotice()
  {
    return loka::core::String::Literal("Not now. Finish text composition first.");
  }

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
    CLOSE_DOCUMENT,
    FILE_COMMAND_COUNT
  };

  /** A mounted question can originate from the menu (no ask) or a specific native ask. */
  class PendingClose
  {
  public:
    PendingClose()
        : pending_(false)
    {
    }
    explicit PendingClose(const loka::app::CloseAsk &ask)
        : pending_(true),
          ask_(ask)
    {
    }
    bool operator==(const PendingClose &other) const
    {
      return this->pending_ == other.pending_ && this->ask_ == other.ask_;
    }
    bool operator!=(const PendingClose &other) const
    {
      return !(*this == other);
    }
    const loka::app::CloseAsk &ask() const
    {
      return this->ask_;
    }

  private:
    bool pending_;
    loka::app::CloseAsk ask_;
  };
  class MainTypeTag
  {
  };
  class MainNode;

  struct MainProps : loka::app::scene::NodePropsBase<MainProps>
  {
    typedef MainTypeTag TypeTag;
    typedef MainNode NodeType;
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
      DOCUMENTS,
      KEY_COUNT
    };
    loka::app::scene::BorrowedKeys<KEY_COUNT> keys_;
    loka::core::ItemId document_;
  };

  class MainNode : public loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>
  {

  public:
    typedef MainTypeTag TypeTag;
    explicit MainNode(const MainProps &props)
        : loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>(props),
          answered_(&props.documents()->closeAsked(), loka::app::CloseAsk::none())
    {
      this->state(this->pending_, PendingClose());
      this->state(this->notice_, loka::core::String());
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
      t.watch(*this->attachment_.state(), this, &MainNode::updateStatus);
      t.watch(*this->notice_.state(), this, &MainNode::updateStatus);
    }

    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using namespace loka::core;
      c.menuBar(MenuBarDefinition() << StandardMenuPresets()
                                    << (Menu("File")
                                        << MenuItem("New").onClick(this->commands_.slot<smirkdown::NEW_DOCUMENT>())
                                        << MenuItem("Close").shortcut('w').onClick(
                                               this->commands_.slot<smirkdown::CLOSE_DOCUMENT>()))
                                    << EditMenu());
      MatchDefinition<PendingClose> dialog = Match(*this->pending_.state());
      dialog.arm(PendingClose(), Fragment())
          .otherwise(
              PolicyScopeDefinition().destroyOnDetach()
              << ConfirmDialog(ConfirmDialogOptions(String::Literal("Save changes before closing this document?")))
                     .result(this->confirmResult_)
                     .TEST_ID("SmirkdownEdit.ConfirmClose"));
      c.declare(
          VStack() << Text(this->status_.state()).TEST_ID("SmirkdownEdit.Status")
                   << TextDocumentEditor(this->text_).attachment(this->attachment_).TEST_ID("SmirkdownEdit.Editor")
                   << dialog);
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
      if (!entry)
        return;
      switch (command)
      {
      case smirkdown::NEW_DOCUMENT:
        if (this->pending_.get() == PendingClose())
        {
          const bool full = this->props.documents()->open(untitled()).isNone();
          this->notice_.set(full ? loka::core::String::Literal("Cannot open another document window.")
                                 : loka::core::String());
        }
        break;
      case smirkdown::CLOSE_DOCUMENT:
        this->decideClose(*entry, loka::app::CloseAsk::none());
        break;
      case FILE_COMMAND_COUNT:
        break;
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
      this->decideClose(*entry, ask);
    }
    void decideClose(const Document &entry, const loka::app::CloseAsk &ask)
    {
      if (this->marked() || this->pending_.get() != PendingClose())
      {
        if (!ask.id.isNone())
          this->props.documents()->declineClose(ask);
        return;
      }
      if (entry.edited)
      {
        this->pending_.set(PendingClose(ask));
        return;
      }
      this->closeDocument();
    }
    void closeDocument()
    {
      const loka::core::ListEditResult result = this->props.documents()->close(this->props.document());
      assert(result == loka::core::EDIT_OK || result == loka::core::EDIT_ID_NOT_FOUND);
      (void)result;
    }
    void declineConfirmedClose()
    {
      const loka::app::CloseAsk ask = this->pending_.get().ask();
      this->pending_.set(PendingClose());
      if (!ask.id.isNone())
        this->props.documents()->declineClose(ask);
    }
    void completeConfirm()
    {
      using namespace loka::app;
      if (!this->liveRow())
        return;
      const ConfirmResult result = this->confirmResult_.get();
      if (this->pending_.get() == PendingClose() || result.kind == ConfirmResult::CONFIRM_NONE)
        return;
      const bool composing = this->marked();
      if (!composing && result.kind == ConfirmResult::CONFIRM_DISCARD)
      {
        this->closeDocument();
        return;
      }
      if (result.kind == ConfirmResult::CONFIRM_SAVE)
        this->notice_.set(loka::core::String::Literal("Saving is not available in this build."));
      else if (!composing && result.kind == ConfirmResult::CONFIRM_ERROR)
        this->notice_.set(loka::core::String::Literal("Confirmation dialog failed."));
      this->declineConfirmedClose();
    }
    bool marked()
    {
      if (this->text_.fact()->get().state() != loka::app::TEXT_DOCUMENT_MARKED)
        return false;
      this->notice_.set(compositionNotice());
      return true;
    }
    void documentChanged()
    {
      using namespace loka::app;
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      const TextDocumentFact &fact = this->text_.fact()->get();
      if (fact.state() != TEXT_DOCUMENT_MARKED && this->notice_.get().equals(compositionNotice()))
        this->notice_.set(loka::core::String());
      const bool edited = fact.textRevision() != 0; // A new TextDocument starts at revision zero.
      if (entry->edited != edited)
        this->props.documents()->update(this->props.document(), Document(entry->title, edited));
      this->capture_.update(this->text_, this->snapshot_, this->stale_);
      this->projectStatus();
    }
    void updateStatus()
    {
      if (this->liveRow())
        this->projectStatus();
    }
    void projectStatus()
    {
      using namespace loka::app;
      using loka::core::String;
      const Snapshot &body = this->snapshot_.get();
      char counts[96];
      ::snprintf(counts, sizeof counts, "Characters %lu, words %lu", body.characters(), body.words());
      String message;
      const TextDocumentState state = this->text_.fact()->get().state();
      const TextViewAttachment::Value view = this->attachment_.get().value();
      if (state == TEXT_DOCUMENT_UNAVAILABLE
          || (view != TextViewAttachment::VIEW_ATTACHED && view != TextViewAttachment::VIEW_DETACHED))
        message = String::Literal("Editor unavailable on this system.");
      if (!this->notice_.get().empty())
        message += message.empty() ? this->notice_.get() : String::Literal("   ") + this->notice_.get();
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
    loka::app::CommandSet<FileCommand, FILE_COMMAND_COUNT> commands_;
    loka::app::scene::KeySnapshot<loka::app::CloseAsk> answered_;
    loka::app::scene::NodeState<PendingClose> pending_;
    loka::app::scene::NodeState<loka::core::String> notice_;
    loka::app::scene::NodeState<loka::app::ConfirmResult> confirmResult_;
    loka::app::scene::NodeState<loka::core::String> status_;
  };
} // namespace smirkdown
#endif
