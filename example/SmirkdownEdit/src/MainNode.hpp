#ifndef LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP
#define LOKA_SMIRKDOWN_EDIT_MAIN_NODE_HPP

#include "Preview.hpp"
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
#include "app/OpenFileDialog.hpp"
#include "app/TextDocumentFile.hpp"
#include "app/nodes/nestable/Keyed.hpp"

#ifdef TEST_BUILD
class SmirkdownEditTestAccess;
#endif

namespace smirkdown
{
  inline loka::core::String compositionNotice()
  {
    return loka::core::String::Literal("Not now. Finish text composition first.");
  }

  struct Document : public loka::app::DocumentFacts
  {
    loka::file::File destination;
    bool hasDestination() const
    {
      return this->destination.base() != loka::file::File::BASE_NONE || !this->destination.locator().empty()
             || !this->destination.relativePath().empty();
    }
  };
  inline Document untitled()
  {
    Document row;
    row.title = loka::core::String::Literal("Untitled");
    return row;
  }
  enum
  {
    kMaxDocuments = 8
  };

  enum FileCommand
  {
    NEW_DOCUMENT,
    OPEN_DOCUMENT,
    SAVE_DOCUMENT,
    SAVE_AS_DOCUMENT,
    CLOSE_DOCUMENT,
    FILE_COMMAND_COUNT
  };

  /** A successful write establishes the revision. A possibly destructive failure revokes trust. */
  class SavePoint
  {
  public:
    explicit SavePoint(unsigned long revision = 0)
        : revision_(revision),
          trusted_(true)
    {
    }
    void distrust()
    {
      this->trusted_ = false;
    }
    bool edited(unsigned long revision) const
    {
      return !this->trusted_ || this->revision_ != revision;
    }

  private:
    unsigned long revision_;
    bool trusted_;
  };

  /** A failed load keeps its diagnosis even when a later command changes the notice. */
  class Phase
  {
  public:
    enum Kind
    {
      NEEDS_READ,
      AWAITING_REPLY,
      EDITING,
      FAILED
    };
    static Phase editing()
    {
      return Phase(EDITING);
    }
    static Phase needsRead()
    {
      return Phase(NEEDS_READ);
    }
    static Phase awaitingReply()
    {
      return Phase(AWAITING_REPLY);
    }
    static Phase failed(const loka::core::String &message)
    {
      return Phase(message);
    }
    Kind kind() const
    {
      return this->kind_;
    }
    const loka::core::String &failure() const
    {
      return this->failure_;
    }
    bool loading() const
    {
      return this->kind_ == NEEDS_READ || this->kind_ == AWAITING_REPLY;
    }
    bool operator==(const Phase &other) const
    {
      return this->kind_ == other.kind_ && this->failure_.equals(other.failure_);
    }
    bool operator!=(const Phase &other) const
    {
      return !(*this == other);
    }

  private:
    explicit Phase(Kind kind)
        : kind_(kind)
    {
    }
    explicit Phase(const loka::core::String &message)
        : kind_(FAILED),
          failure_(message)
    {
    }
    Kind kind_;
    loka::core::String failure_;
  };

  /** The serial distinguishes consecutive presentations even when idle was never applied. */
  class Dialog
  {
  public:
    enum Kind
    {
      NONE,
      CONFIRM,
      WRITING,
      OPEN,
      SAVE_AS,
      SAVE_AS_FOR_CLOSE
    };
    Dialog()
        : kind_(NONE),
          serial_(0)
    {
    }
    Dialog next(Kind kind, const loka::app::CloseAsk &ask = loka::app::CloseAsk::none()) const
    {
      Dialog value;
      value.serial_ = this->serial_ + (kind != NONE);
      value.kind_ = kind;
      value.ask_ = ask;
      return value;
    }
    Kind kind() const
    {
      return this->kind_;
    }
    bool savingAs() const
    {
      return this->kind_ == SAVE_AS || this->kind_ == SAVE_AS_FOR_CLOSE;
    }
    bool closesAfterSave() const
    {
      return this->kind_ == CONFIRM || this->kind_ == SAVE_AS_FOR_CLOSE;
    }
    bool busy() const
    {
      return this->kind_ != NONE;
    }
    const loka::app::CloseAsk &ask() const
    {
      return this->ask_;
    }
    bool operator==(const Dialog &other) const
    {
      return this->kind_ == other.kind_ && this->serial_ == other.serial_ && this->ask_ == other.ask_;
    }
    bool operator!=(const Dialog &other) const
    {
      return !(*this == other);
    }

  private:
    Kind kind_;
    unsigned long serial_;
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

  class MainNode : public loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>
  {

  public:
    typedef MainTypeTag TypeTag;
    explicit MainNode(const MainProps &props)
        : loka::app::scene::StdCompositionBoundaryNodeBase<MainProps>(props),
          answered_(&props.documents()->closeAsked(), loka::app::CloseAsk::none())
    {
      const Document *row = this->liveRow();
      this->state(this->phase_, row && row->hasDestination() ? Phase::needsRead() : Phase::editing());
      this->state(this->openResult_, loka::app::FileChooserResult());
      this->state(this->dialog_, Dialog());
      this->state(this->saveResult_, loka::app::FileChooserResult());
      this->state(this->notice_, loka::core::String());
      this->state(this->confirmResult_, loka::app::ConfirmResult::none());
      this->document(this->text_);
      this->state(this->attachment_, loka::app::TextViewAttachment());
      this->state(this->blocks_, PageHandle());
      this->state(this->viewport_, loka::core::Frame());
      this->state(this->previewStatus_, loka::core::String::Literal("No preview yet."));
      this->state(this->snapshot_, Snapshot());
      this->state(this->status_, loka::core::String());
    }

    virtual void declareBindings(loka::app::scene::BindingToken &t)
    {
      this->props.assertInitialized();
      t.actions(this->commands_, this, &MainNode::onCommand);
      t.watch(*this->text_.replaceReply(), this, &MainNode::replacementAnswered);
      t.watch(*this->openResult_.state(), this, &MainNode::completeOpen);
      t.watch(*this->saveResult_.state(), this, &MainNode::completeChoice);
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

    virtual void attachNode(loka::app::scene::NodeComposition &)
    {
      using namespace loka::app;
      using loka::core::String;
      const Document *row = this->liveRow();
      if (!row || this->phase_.get().kind() != Phase::NEEDS_READ)
        return;
      TextReplacement replacement;
      const TextDocumentResult read =
          ReadTextReplacement(*this->props.platformContext(), row->destination, TextPlacement::Start(), replacement);
      if (read != TEXT_DOCUMENT_OK)
      {
        const char *reason = "File read failed.";
        if (read == TEXT_DOCUMENT_ALLOCATION)
          reason = "Out of memory.";
        else if (read == TEXT_DOCUMENT_TOO_LARGE)
          reason = "File too large.";
        else if (read == TEXT_DOCUMENT_NOT_TEXT)
          reason = "Not a text file.";
        this->failLoad(*row, String(reason));
        return;
      }
      const scene::PostResult post = this->text_.replace(replacement);
      if (post == scene::POST_ACCEPTED)
        this->phase_.set(Phase::awaitingReply());
      else
        this->failLoad(*row,
                       String(post == scene::POST_QUEUE_FULL ? "Replacement queue full." : "Invalid replacement."));
    }

    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using namespace loka::core;
      c.menuBar(
          MenuBarDefinition() << StandardMenuPresets()
                              << (Menu("File")
                                  << MenuItem("New").onClick(this->commands_.slot<smirkdown::NEW_DOCUMENT>())
                                  << MenuItem("Open...").shortcut('o').onClick(this->commands_.slot<OPEN_DOCUMENT>())
                                  << MenuItem("Save").shortcut('s').onClick(this->commands_.slot<SAVE_DOCUMENT>())
                                  << MenuItem("Save As...").onClick(this->commands_.slot<SAVE_AS_DOCUMENT>())
                                  << MenuItem("Close").shortcut('w').onClick(
                                         this->commands_.slot<smirkdown::CLOSE_DOCUMENT>()))
                              << EditMenu());
      typedef reservation::SeatNodes<
          reservation::Nodes<ConfirmDialogNode,
                             1,
                             reservation::Nodes<OpenFileDialogNode, 1, reservation::Nodes<FragmentNode, 1> > > >
          DialogNodes;
      // Keep Keyed outside Match: a previously detached inner Keyed can stay vacant (#2027).
      c.declare(VStack() << Text(this->status_.state()).TEST_ID("SmirkdownEdit.Status")
                         << (HStack() << Match(*this->phase_.state())
                                             .arm(Phase::editing(),
                                                  TextDocumentEditor(this->text_)
                                                      .attachment(this->attachment_)
                                                      .TEST_ID("SmirkdownEdit.Editor"))
                                      << (ScrollView(this->viewport_)
                                          << Keyed(*this->blocks_.state(), this, &MainNode::previewPage, PageSeats())))
                         << Keyed(*this->dialog_.state(), this, &MainNode::declareDialog, DialogNodes()));
    }

  private:
#ifdef TEST_BUILD
    friend class ::SmirkdownEditTestAccess;
#endif
    const Document *liveRow() const
    {
      return this->props.documents()->find(this->props.document());
    }
    void previewPage(loka::app::scene::NodeComposition &c)
    {
      c.declare(loka::app::scene::Boundary<PreviewPage>(PageProps(this->blocks_.get())));
    }
    void declareDialog(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      using loka::core::String;
      const Document *row = this->liveRow();
      const Dialog invocation = this->dialog_.get();
      if (!row || invocation.kind() == Dialog::NONE || invocation.kind() == Dialog::WRITING)
      {
        c.declare(Fragment());
        return;
      }
      PolicyScopeDefinition presentation;
      presentation.destroyOnDetach();
      if (invocation.kind() == Dialog::CONFIRM)
        presentation << ConfirmDialog(ConfirmDialogOptions(String::Literal("Save changes to ") + row->title + "?"))
                            .result(this->confirmResult_)
                            .TEST_ID("SmirkdownEdit.ConfirmClose");
      else if (invocation.kind() == Dialog::OPEN)
        presentation << OpenFileDialog()
                            .filterPolicy(FILE_DIALOG_FILTER_ALL_FILES_TEXT)
                            .result(this->openResult_)
                            .TEST_ID("SmirkdownEdit.Open");
      else
        presentation << SaveFileDialog(row->hasDestination() ? row->title : String::Literal("Untitled.md"))
                            .filterPolicy(FILE_DIALOG_FILTER_ALL_FILES_TEXT)
                            .result(this->saveResult_)
                            .TEST_ID("SmirkdownEdit.Save");
      c.declare(Match(*this->dialog_.state()).arm(invocation, presentation));
    }
    void onCommand(FileCommand command)
    {
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      switch (command)
      {
      case smirkdown::NEW_DOCUMENT:
        if (!this->dialog_.get().busy())
          this->openWindow(untitled());
        break;
      case OPEN_DOCUMENT:
        if (!this->commandBlocked(loka::app::CloseAsk::none()))
          this->dialog_.set(this->dialog_.get().next(Dialog::OPEN));
        break;
      case SAVE_DOCUMENT:
      case SAVE_AS_DOCUMENT:
        if (this->commandBlocked(loka::app::CloseAsk::none()) || this->phase_.get().kind() != Phase::EDITING)
          return;
        if (command == SAVE_DOCUMENT && entry->hasDestination())
          this->save(*entry, entry->destination);
        else
          this->dialog_.set(this->dialog_.get().next(Dialog::SAVE_AS));
        break;
      case smirkdown::CLOSE_DOCUMENT:
        this->decideClose(loka::app::CloseAsk::none());
        break;
      case FILE_COMMAND_COUNT:
        break;
      }
    }

    void onCloseAsked()
    {
      if (!this->liveRow())
        return;
      const loka::app::CloseAsk ask = this->props.documents()->closeAsked().get();
      if (ask.id != this->props.document() || this->answered_.matches())
        return;
      this->answered_ = loka::app::scene::KeySnapshot<loka::app::CloseAsk>(&this->props.documents()->closeAsked());
      this->decideClose(ask);
    }
    bool commandBlocked(const loka::app::CloseAsk &ask)
    {
      if (!this->dialog_.get().busy() && !this->marked())
        return false;
      if (!ask.id.isNone())
        this->props.documents()->declineClose(ask);
      return true;
    }
    bool edited() const
    {
      return this->saved_.edited(this->text_.fact()->get().textRevision());
    }
    void decideClose(const loka::app::CloseAsk &ask)
    {
      if (this->commandBlocked(ask))
        return;
      if (this->phase_.get().kind() == Phase::EDITING && this->edited())
      {
        this->dialog_.set(this->dialog_.get().next(Dialog::CONFIRM, ask));
        return;
      }
      this->closeDocument(ask);
    }
    void closeDocument(loka::app::CloseAsk ask)
    {
      const Dialog invocation = this->dialog_.get();
      if (this->props.documents()->close(this->props.document()) == loka::core::EDIT_OK || !this->liveRow())
        return;
      if (!ask.id.isNone())
        this->props.documents()->declineClose(ask);
      if (invocation.busy())
        this->releaseDialog(invocation);
    }
    void leaveWithoutClosing(Dialog invocation)
    {
      if (this->releaseDialog(invocation) && !invocation.ask().id.isNone())
        this->props.documents()->declineClose(invocation.ask());
    }
    void completeConfirm()
    {
      using namespace loka::app;
      const Document *row = this->liveRow();
      if (!row)
        return;
      const ConfirmResult result = this->confirmResult_.get();
      const Dialog invocation = this->dialog_.get();
      if (invocation.kind() != Dialog::CONFIRM)
        return;
      const bool affirmative =
          result.kind == ConfirmResult::CONFIRM_DISCARD || result.kind == ConfirmResult::CONFIRM_SAVE;
      const bool composing = affirmative && this->marked();
      if (!composing && result.kind == ConfirmResult::CONFIRM_DISCARD)
      {
        this->closeDocument(invocation.ask());
        return;
      }
      if (!composing && result.kind == ConfirmResult::CONFIRM_SAVE)
      {
        if (row->hasDestination())
          this->save(*row, row->destination);
        else
          this->dialog_.set(invocation.next(Dialog::SAVE_AS_FOR_CLOSE, invocation.ask()));
        return;
      }
      if (!composing && result.kind == ConfirmResult::CONFIRM_ERROR)
        this->notice_.set(loka::core::String::Literal("Confirmation dialog failed."));
      this->leaveWithoutClosing(invocation);
    }
    bool alreadyOpen(const loka::file::File &file, loka::core::ItemId except) const
    {
      const loka::app::DocumentRoster<Document, kMaxDocuments> &rows = *this->props.documents();
      for (unsigned short i = 0; i < rows.count(); ++i)
      {
        const loka::core::ItemId id = rows.idAt(i);
        if (id == except)
          continue;
        const Document *other = rows.find(id);
        if (other && other->hasDestination() && other->destination.compare(file) == 0)
          return true;
      }
      return false;
    }
    void openWindow(const Document &row)
    {
      const bool full = this->props.documents()->open(row).isNone();
      this->notice_.set(full ? loka::core::String::Literal("Cannot open another document window.")
                             : loka::core::String());
    }
    void completeOpen()
    {
      using loka::app::FileChooserResult;
      using loka::core::String;
      const Dialog invocation = this->dialog_.get();
      if (!this->liveRow() || invocation.kind() != Dialog::OPEN)
        return;
      const FileChooserResult choice = this->openResult_.get();
      switch (choice.kind)
      {
      case FileChooserResult::RESULT_FILE:
        if (this->marked())
          break;
        if (this->alreadyOpen(choice.item, loka::core::ItemId::none()))
          this->notice_.set(String::Literal("Already open."));
        else
        {
          Document row;
          row.destination = choice.item;
          row.title = choice.item.name();
          this->openWindow(row);
        }
        break;
      case FileChooserResult::RESULT_ERROR:
        this->notice_.set(String::Literal("Open dialog failed."));
        break;
      case FileChooserResult::RESULT_FOLDER:
        this->notice_.set(String::Literal("Choose a file to open."));
        break;
      case FileChooserResult::RESULT_NONE:
      case FileChooserResult::RESULT_CANCELED:
        break;
      }
      this->leaveWithoutClosing(invocation);
    }
    void completeChoice()
    {
      using loka::app::FileChooserResult;
      using loka::core::String;
      const Document *row = this->liveRow();
      const Dialog invocation = this->dialog_.get();
      if (!row || !invocation.savingAs())
        return;
      const FileChooserResult choice = this->saveResult_.get();
      switch (choice.kind)
      {
      case FileChooserResult::RESULT_FILE:
        if (this->marked())
          break;
        if (this->alreadyOpen(choice.item, this->props.document()))
          this->notice_.set(String::Literal("That file is open in another window."));
        else
        {
          this->save(*row, choice.item);
          return;
        }
        break;
      case FileChooserResult::RESULT_ERROR:
        this->notice_.set(String::Literal("Save dialog failed."));
        break;
      case FileChooserResult::RESULT_FOLDER:
        this->notice_.set(String::Literal("Choose a file to save."));
        break;
      case FileChooserResult::RESULT_NONE:
      case FileChooserResult::RESULT_CANCELED:
        break;
      }
      this->leaveWithoutClosing(invocation);
    }
    void save(Document row, loka::file::File target)
    {
      using namespace loka::app;
      Dialog invocation = this->dialog_.get();
      if (invocation.kind() == Dialog::NONE)
      {
        invocation = invocation.next(Dialog::WRITING);
        this->dialog_.set(invocation);
        const Document *current = this->liveRow();
        if (!current || current->destination.compare(target) != 0 || this->marked())
        {
          this->releaseDialog(invocation);
          return;
        }
        row = *current;
      }
      const unsigned long revision = this->text_.fact()->get().textRevision();
      const TextDocumentResult result = WriteTextDocument(this->props.platformContext(), target, this->text_);
      this->completeSave(invocation, row, target, revision, result);
    }
    void completeSave(const Dialog &invocation,
                      Document row,
                      const loka::file::File &target,
                      unsigned long revision,
                      loka::app::TextDocumentResult result)
    {
      using namespace loka::app;
      using loka::core::String;
      String notice;
      bool destinationChanged = false;
      switch (result)
      {
      case TEXT_DOCUMENT_OK:
        this->saved_ = SavePoint(revision);
        if (invocation.savingAs())
        {
          destinationChanged = row.destination.compare(target) != 0;
          row.destination = target;
          row.title = target.name();
          if (row.title.empty())
            row.title = String::Literal("Untitled");
        }
        break;
      case TEXT_DOCUMENT_OPEN_FAILED:
      case TEXT_DOCUMENT_WRITE_FAILED:
      case TEXT_DOCUMENT_FLUSH_FAILED:
      case TEXT_DOCUMENT_CLOSE_FAILED:
      case TEXT_DOCUMENT_PREPARE_FAILED:
        this->saved_.distrust();
        notice = String::Literal("Not saved. The file may be incomplete.");
        break;
      case TEXT_DOCUMENT_UNATTACHED:
        notice = String::Literal("Not saved. The document is unavailable.");
        break;
      case TEXT_DOCUMENT_NOT_TEXT:
        notice = String::Literal("Not saved. Not a text file.");
        break;
      case TEXT_DOCUMENT_ALLOCATION:
        notice = String::Literal("Not saved. Out of memory.");
        break;
      case TEXT_DOCUMENT_READ_FAILED:
      case TEXT_DOCUMENT_TOO_LARGE:
      case TEXT_DOCUMENT_CAPACITY:
      case TEXT_DOCUMENT_NON_ASCII:
      case TEXT_DOCUMENT_STALE_ID:
      case TEXT_DOCUMENT_INVALID_INDEX:
      case TEXT_DOCUMENT_ID_EXHAUSTED:
      case TEXT_DOCUMENT_REENTRANT:
        notice = String::Literal("Not saved. Document error ") + String::FromInt(result);
        break;
      }
      row.edited = this->edited();
      const loka::core::ListEditResult projection = this->props.documents()->update(this->props.document(), row);
      // Another window can own roster publication. The next fact refreshes chrome from the checkpoint.
      assert(projection == loka::core::EDIT_OK || projection == loka::core::EDIT_REENTRANT
             || projection == loka::core::EDIT_ID_NOT_FOUND);
      const bool destinationUnrecorded = destinationChanged && projection != loka::core::EDIT_OK;
      if (destinationUnrecorded)
      {
        // The example assumes entry outside any earlier independent publication (section 2.7, E1).
        assert(false && "Save As could not publish its changed destination");
        this->saved_.distrust();
        notice = String::Literal("Saved, but this window could not record the new file. Use Save As again.");
      }
      this->notice_.set(notice);
      if (invocation.closesAfterSave() && result == TEXT_DOCUMENT_OK && !destinationUnrecorded)
      {
        if (this->dialog_.get() == invocation)
          this->closeDocument(invocation.ask());
      }
      else
        this->leaveWithoutClosing(invocation);
    }
    bool releaseDialog(const Dialog &invocation)
    {
      if (this->dialog_.get() != invocation)
        return false;
      // Publishing NONE admits ordinary commands and close asks synchronously.
      this->dialog_.set(invocation.next(Dialog::NONE));
      return true;
    }
    bool marked()
    {
      if (this->text_.fact()->get().state() != loka::app::TEXT_DOCUMENT_MARKED)
        return false;
      this->notice_.set(compositionNotice());
      return true;
    }
    void failLoad(const Document &row, const loka::core::String &reason)
    {
      this->phase_.set(Phase::failed(loka::core::String::Literal("Could not open ") + row.title + ". " + reason));
      this->projectStatus();
    }
    static const char *replacementRefusal(loka::app::TextReplaceResult reason)
    {
      using namespace loka::app;
      switch (reason)
      {
      case TEXT_REPLACE_UNAVAILABLE:
        return "The document is unavailable.";
      case TEXT_REPLACE_COMPOSING:
        return "Text composition is active.";
      case TEXT_REPLACE_NOT_REPRESENTABLE:
        return "The editor cannot represent this text.";
      case TEXT_REPLACE_ALLOCATION:
        return "Out of memory.";
      case TEXT_REPLACE_CAPACITY:
        return "The text exceeds the editor's capacity.";
      case TEXT_REPLACE_OK:
        break;
      }
      return "Replacement refused.";
    }
    void replacementAnswered()
    {
      using namespace loka::app;
      typedef scene::Reply<TextReplacement> Reply;
      const Document *row = this->liveRow();
      if (!row || this->phase_.get().kind() != Phase::AWAITING_REPLY)
        return;
      const Reply reply = this->text_.replaceReply()->get();
      switch (reply.kind())
      {
      case Reply::NO_REPLY:
        return;
      case Reply::GRANTED:
      case Reply::CLAMPED:
        this->saved_ = SavePoint(this->text_.fact()->get().textRevision());
        this->phase_.set(Phase::editing());
        this->documentChanged();
        return;
      case Reply::REFUSED:
        this->failLoad(*row, loka::core::String(replacementRefusal(reply.reason())));
        return;
      }
    }
    void documentChanged()
    {
      using namespace loka::app;
      const Document *entry = this->liveRow();
      if (!entry)
        return;
      const TextDocumentFact &fact = this->text_.fact()->get();
      if (this->phase_.get().kind() != Phase::EDITING)
      {
        if (this->phase_.get().loading() && fact.state() == TEXT_DOCUMENT_UNAVAILABLE)
          this->failLoad(*entry, loka::core::String::Literal("The document is unavailable."));
        else
          this->projectStatus();
        return;
      }
      if (fact.state() != TEXT_DOCUMENT_MARKED && this->notice_.get().equals(compositionNotice()))
        this->notice_.set(loka::core::String());
      const bool edited = this->edited();
      if (entry->edited != edited)
      {
        Document row = *entry;
        row.edited = edited;
        this->props.documents()->update(this->props.document(), row);
      }
      this->capture_.update(this->text_, this->snapshot_);
      this->previewStatus_.set(this->enterSection(fact));
      this->projectStatus();
    }
    loka::core::String enterSection(const loka::app::TextDocumentFact &fact)
    {
      using loka::core::String;
      if (fact.state() != loka::app::TEXT_DOCUMENT_READY)
        return String();
      const Snapshot &body = this->snapshot_.state()->getRef();
      if (!body.at(fact.textRevision()))
      {
        if (this->attempt_.outcome == EntryAttempt::None)
          return String::Literal("No preview yet.");
        if (this->attempt_.outcome == EntryAttempt::Captured)
          return String::Literal("Preview behind.");
        return this->refusedSection();
      }
      const SectionIndex &index = body.index();
      unsigned ordinal = this->attempt_.target.ordinal;
      if (!index.resolve(this->text_, fact.caret(), ordinal))
        return String::Literal("Preview target unknown.");
      const Target target(fact.textRevision(), ordinal);
      if (this->attempt_.outcome == EntryAttempt::None || !(this->attempt_.target == target))
      {
        const PageHandle page = captureSection(this->text_, index, target, fact.caret());
        this->attempt_ = EntryAttempt(target, page);
        if (page.isValid())
          this->blocks_.set(page);
      }
      const PageHandle retained = this->blocks_.get();
      if (this->attempt_.outcome == EntryAttempt::Refused)
        return this->refusedSection();
      if (!retained.isValid() || this->attempt_.captured != retained)
        return String::Literal("No preview yet.");
      if (retained->cut && !fact.caret().isNone())
      {
        bool outside;
        if (!retained->interval.queryOutside(this->text_, fact.caret(), outside))
          return String::Literal("Preview target unknown.");
        if (outside)
          return String::Literal("Caret is outside the captured excerpt.");
      }
      return String();
    }
    loka::core::String refusedSection() const
    {
      const PageHandle retained = this->blocks_.get();
      const unsigned ordinal = this->attempt_.target.ordinal;
      char message[96];
      if (retained.isValid())
        ::snprintf(message,
                   sizeof message,
                   "Section %u unavailable. Last capture: section %u.",
                   ordinal,
                   retained->target.ordinal);
      else
        ::snprintf(message, sizeof message, "Section %u unavailable.", ordinal);
      return loka::core::String(message);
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
      const Phase phase = this->phase_.get();
      if (phase.kind() != Phase::EDITING)
      {
        String message = phase.loading() ? String::Literal("Loading. Counts pending.") : phase.failure();
        if (!this->notice_.get().empty())
          message += String::Literal("   ") + this->notice_.get();
        this->status_.set(message);
        return;
      }
      const Snapshot &body = this->snapshot_.state()->getRef();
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
      if (state != TEXT_DOCUMENT_READY)
      {
        if (!message.empty())
          message += "   ";
        this->status_.set(message + String::Literal("Counts and preview unavailable."));
        return;
      }
      if (!body.at(this->text_.fact()->get().textRevision()))
        message += message.empty() ? String::Literal("Counts pending.") : String::Literal("   Counts pending.");
      if (!message.empty())
        message += "   ";
      if (!this->previewStatus_.get().empty())
        message += this->previewStatus_.get() + String::Literal("   ");
      this->status_.set(message + counts);
    }
    loka::app::TextDocument text_;
    Capture capture_;
    EntryAttempt attempt_;
    loka::app::scene::NodeState<PageHandle> blocks_;
    loka::app::scene::NodeState<loka::core::Frame> viewport_;
    loka::app::scene::NodeState<loka::core::String> previewStatus_;
    loka::app::scene::NodeState<Snapshot> snapshot_;
    loka::app::scene::NodeState<loka::app::TextViewAttachment> attachment_;
    loka::app::CommandSet<FileCommand, FILE_COMMAND_COUNT> commands_;
    loka::app::scene::KeySnapshot<loka::app::CloseAsk> answered_;
    SavePoint saved_;
    loka::app::scene::NodeState<Phase> phase_;
    loka::app::scene::NodeState<loka::app::FileChooserResult> openResult_;
    loka::app::scene::NodeState<Dialog> dialog_;
    loka::app::scene::NodeState<loka::app::FileChooserResult> saveResult_;
    loka::app::scene::NodeState<loka::core::String> notice_;
    loka::app::scene::NodeState<loka::app::ConfirmResult> confirmResult_;
    loka::app::scene::NodeState<loka::core::String> status_;
  };
} // namespace smirkdown
#endif
