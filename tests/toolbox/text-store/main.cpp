#include "Hooks.hpp"
#include "ViewProbe.hpp"
#include "context/ToolboxEditTextContext.hpp"
#include "ToolboxInputDoor.hpp"
#include "ToolboxPortScope.hpp"
#include "context/ToolboxDocumentViewContext.hpp"
#include "ToolboxScenePlatformController.hpp"
#include "ToolboxPlatformContext.hpp"
#include "ToolboxUnicodeStartup.hpp"
#include "unicode/ToolboxUnicodeEditorOptions.hpp"
#include "app/scene/projection/NativeNodeContext.hpp"
#include "ToolboxOutOfMemory.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/text/TextStoreSource.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "support/TestVerify.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "core/util/StateTrackerGuard.hpp"
#include "platform/file/AppLocation.hpp"
#include <MacMemory.h>
#include <Fonts.h>
#include <Menus.h>
#ifndef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
#include <Scrap.h>
#endif
#include <Dialogs.h>
#include <Gestalt.h>
#include <cstring>
#include <cstdio>
#include <cstdarg>

// Route each shared conformance verdict to the Classic transcript.
#undef LOKA_VERIFY
#define LOKA_VERIFY(expr) loka::toolbox::testing::record(#expr, (expr))
#include "support/TextStoreConformance.hpp"

using namespace loka::app;
using namespace loka::app::scene;
using namespace loka::toolbox::testing;
namespace
{
  std::FILE *transcript;
  unsigned passes, failures;
  bool samplingBirth, traceLarge;
  unsigned parkingEvents;
  unsigned long layoutStart;
  bool targetsParking(const EventRecord &event)
  {
    return parkingWindow && (event.what == updateEvt || event.what == activateEvt)
           && reinterpret_cast<WindowPtr>(event.message) == parkingWindow;
  }
  void countParkingEvent(const EventRecord &event)
  {
    if (targetsParking(event))
      ++parkingEvents;
  }
  bool nextVehicleEvent(short mask, EventRecord *event, unsigned long sleep, RgnHandle mouse)
  {
    const bool got = WaitNextEvent(mask, event, sleep, mouse);
    if (got)
      countParkingEvent(*event);
    return got;
  }
} // namespace
void loka::toolbox::testing::sampleParkingEvents()
{
  // Service pending window events while the captured native identity is still live.
  EventRecord event;
  unsigned serviced = 0;
  for (; serviced < 32 && nextVehicleEvent(updateMask | activMask, &event, 0, 0); ++serviced)
    if (event.what == updateEvt)
    {
      WindowPtr window = reinterpret_cast<WindowPtr>(event.message);
      BeginUpdate(window);
      EndUpdate(window);
    }
  record("window event sample reached quiescence", serviced < 32 || !EventAvail(updateMask | activMask, &event));
}
void loka::toolbox::testing::layoutInfo(const char *stage, TXNObject object)
{
  if (!traceLarge)
    return;
  Rect rect;
  ItemCount lines = 0;
  TXNGetViewRect(object, &rect);
  const OSStatus status = TXNGetLineCount(object, &lines);
  viewInfo("32769-unit %s rect=(%d,%d,%d,%d) lineCountStatus=%ld lines=%lu elapsedTicks=%lu",
           stage,
           rect.left,
           rect.top,
           rect.right,
           rect.bottom,
           (long)status,
           (unsigned long)lines,
           (unsigned long)TickCount() - layoutStart);
}
void loka::toolbox::testing::trace(const char *step)
{
  if (traceLarge)
  {
    std::fprintf(transcript, "TRACE %s ticks=%lu\r", step, static_cast<unsigned long>(TickCount()));
    std::fflush(transcript);
  }
}
void loka::toolbox::testing::viewInfo(const char *format, ...)
{
  std::va_list args;
  va_start(args, format);
  std::fputs("INFO ", transcript);
  std::vfprintf(transcript, format, args);
  std::fputs("\r", transcript);
  va_end(args);
}
void loka::toolbox::testing::record(const char *label, bool pass)
{
  if (pass)
    ++passes;
  else
    ++failures;
  if (samplingBirth && pass)
    return; // Count successful hook checks. Only TRACE and failures write during a timed birth.
  std::fprintf(transcript, "%s %s\r", pass ? "PASS" : "FAIL", label);
}
namespace
{
  TextReplacement replacement(const char *bytes, unsigned count, TextPlacement placement = TextPlacement::End())
  {
    loka::core::resource::Blob blob = loka::core::resource::Blob::Create();
    LOKA_VERIFY(blob.tryAssign(reinterpret_cast<const unsigned char *>(bytes), count));
    blob.sealBytes();
    TextReplacement value;
    LOKA_VERIFY(TextReplacement::FromUtf8(blob, placement, value) == TEXT_DOCUMENT_OK);
    return value;
  }
  void printRect(const char *name, const Rect &r)
  {
    std::fprintf(transcript, " %s=(%d,%d,%d,%d)", name, r.left, r.top, r.right, r.bottom);
  }

  class BirthPaintWitness;
  BirthPaintWitness *activeWitness;

  /** Observes the caller's pixels at native return and again at operation completion. */
  class BirthPaintWitness
  {
  public:
    BirthPaintWitness(WindowPtr window, const char *label)
        : window_(window),
          label_(label),
          nativeInk_(-1)
    {
      ShowWindow(window);
      SelectWindow(window);
      SetPort(window);
      GetGWorld(&this->port_, &this->device_);
      Point topLeft = {window->portRect.top, window->portRect.left};
      Point bottomRight = {window->portRect.bottom, window->portRect.right};
      LocalToGlobal(&topLeft);
      LocalToGlobal(&bottomRight);
      Rect globalBounds = {topLeft.v, topLeft.h, bottomRight.v, bottomRight.h};
      this->screen_ = GetMaxDevice(&globalBounds);
      this->state("entry");
      SetRect(&this->strip_, 0, 0, 380, 61);
      SectRect(&this->strip_, &window->portRect, &this->strip_);
      ClipRect(&window->portRect);
      BackColor(whiteColor);
      ForeColor(blackColor);
      EraseRect(&window->portRect);
      ValidRect(&window->portRect);
      MoveTo(2, 20);
      DrawText("WWWW", 0, 4);
      const unsigned long glyph = this->ink();
      EraseRect(&this->strip_);
      const unsigned long cleared = this->ink();
      std::fprintf(transcript, "INFO birth control %s glyph=%lu cleared=%lu\r", label, glyph, cleared);
      record("birth control sees glyphs", glyph > 0);
      record("birth control sees white after erase", cleared == 0);
      this->calibrated_ = glyph > 0 && cleared == 0;
      this->state("caller");
      activeWitness = this;
    }

    void state(const char *stage) const
    {
      CGrafPtr port;
      GDHandle device;
      GetGWorld(&port, &device);
      Point origin = {0, 0};
      LocalToGlobal(&origin);
      RGBColor fg, bg;
      GetForeColor(&fg);
      GetBackColor(&bg);
      WindowPeek w = reinterpret_cast<WindowPeek>(this->window_);
      std::fprintf(transcript,
                   "INFO birth state %s %s port=%p device=%p window=%p callerDevice=%p windowDevice=%p"
                   " visible=%d front=%d kind=%d colorPort=%d originGlobal=(%d,%d)",
                   this->label_,
                   stage,
                   (void *)port,
                   (void *)device,
                   (void *)this->window_,
                   (void *)this->device_,
                   (void *)this->screen_,
                   w->visible,
                   FrontWindow() == this->window_,
                   w->windowKind,
                   (port->portVersion & 0xc000) == 0xc000,
                   origin.h,
                   origin.v);
      printRect("portRect", port->portRect);
      printRect("visRgn", (*port->visRgn)->rgnBBox);
      printRect("clipRgn", (*port->clipRgn)->rgnBBox);
      printRect("windowUpdateRgn", (*w->updateRgn)->rgnBBox);
      std::fprintf(transcript,
                   " font=%d size=%d face=%u mode=%d fg=%04x/%04x/%04x bg=%04x/%04x/%04x\r",
                   port->txFont,
                   port->txSize,
                   static_cast<unsigned>(port->txFace),
                   port->txMode,
                   fg.red,
                   fg.green,
                   fg.blue,
                   bg.red,
                   bg.green,
                   bg.blue);
    }

    void nativeEntry() const
    {
      this->state("TXNNewObject");
      GrafPtr port;
      GetPort(&port);
      if (port == this->window_)
      {
        const unsigned long before = this->ink();
        std::fprintf(transcript, "INFO birth caller ink before import %s=%lu\r", this->label_, before);
        record("caller still white at native entry", before == 0);
      }
    }

    void nativeReturn()
    {
      CGrafPtr port;
      GDHandle device;
      GetGWorld(&port, &device);
      SetGWorld(this->port_, this->device_);
      this->nativeInk_ = this->ink();
      SetGWorld(port, device);
      std::fprintf(transcript, "INFO birth native ink %s=%ld\r", this->label_, this->nativeInk_);
    }

    unsigned long check(const char *restoreLabel, const char *paintLabel)
    {
      activeWitness = 0;
      CGrafPtr port;
      GDHandle device;
      GetGWorld(&port, &device);
      record(restoreLabel, port == this->port_ && device == this->device_);
      SetGWorld(this->port_, this->device_);
      const unsigned long painted = this->ink();
      std::fprintf(transcript, "INFO birth completion ink %s=%lu\r", this->label_, painted);
      record(paintLabel, this->calibrated_ && this->nativeInk_ == 0 && painted == 0);
      return painted;
    }

  private:
    unsigned long ink() const
    {
      unsigned long painted = 0;
      for (short y = this->strip_.top; y < this->strip_.bottom; ++y)
        for (short x = this->strip_.left; x < this->strip_.right; ++x)
        {
          RGBColor pixel;
          GetCPixel(x, y, &pixel);
          if (pixel.red != 0xffff || pixel.green != 0xffff || pixel.blue != 0xffff)
            ++painted;
        }
      return painted;
    }

    WindowPtr window_;
    const char *label_;
    CGrafPtr port_;
    GDHandle device_;
    GDHandle screen_;
    Rect strip_;
    bool calibrated_;
    long nativeInk_;
  };

  bool nativeBody(TXNObject, const UInt16 *, unsigned long);
  /** Report each component independently while retaining one verdict per acceptance row. */
  class ViewCheck
  {
  public:
    explicit ViewCheck(const char *label)
        : label_(label),
          ok_(true)
    {
    }
    ViewCheck &positive(const char *field, long observed)
    {
      if (observed <= 0)
      {
        viewInfo("%s %s observed=%ld expected=>0", this->label_, field, observed);
        this->ok_ = false;
      }
      return *this;
    }
    ViewCheck &value(const char *field, long observed, long expected)
    {
      if (observed != expected)
      {
        viewInfo("%s %s observed=%ld expected=%ld", this->label_, field, observed, expected);
        this->ok_ = false;
      }
      return *this;
    }
    bool finish() const
    {
      record(this->label_, this->ok_);
      return this->ok_;
    }

  private:
    const char *label_;
    bool ok_;
  };
  bool viewFlag(const char *label, bool observed, bool expected = true)
  {
    return ViewCheck(label).value("result", observed, expected).finish();
  }
  bool viewValue(const char *label, const char *field, long observed, long expected)
  {
    return ViewCheck(label).value(field, observed, expected).finish();
  }
  bool freshRow(const char *label, TextStoreRow *observed, TextStoreRow *previous)
  {
    const bool changed = observed && observed != previous;
    if (!changed)
      viewInfo("%s row=%p expected=non-null and different from %p", label, (void *)observed, (void *)previous);
    record(label, changed);
    return changed;
  }
  void checkSelection(const char *label, TXNObject object, TXNOffset expected)
  {
    TXNOffset start, end;
    TXNGetSelection(object, &start, &end);
    ViewCheck(label).value("start", start, expected).value("end", end, expected).finish();
  }
  EventRecord keyEvent(char ch, unsigned code, unsigned short modifiers = 0)
  {
    EventRecord event = EventRecord();
    event.what = keyDown;
    event.message = (code << 8) | static_cast<unsigned char>(ch);
    event.when = TickCount();
    event.modifiers = modifiers;
    GetMouse(&event.where);
    LocalToGlobal(&event.where);
    return event;
  }
  bool offer(ToolboxScenePlatformController &controller, char ch, unsigned code, unsigned short modifiers = 0)
  {
    return ToolboxInputDoor::offerKeyEvent(controller, keyEvent(ch, code, modifiers));
  }
  class BodySnapshot
  {
  public:
    BodySnapshot()
        : data_(0),
          size_(0),
          changeCount_(0)
    {
    }
    ~BodySnapshot()
    {
      if (this->data_)
        DisposeHandle(this->data_);
    }
    void read(TXNObject object)
    {
      this->changeCount_ = TXNGetChangeCount(object);
      this->size_ = TXNDataSize(object);
      ViewCheck result("outgoing snapshot before transfer");
      result.value("fetch", TXNGetData(object, 0, kTXNEndOffset, &this->data_), noErr);
      result.value("bytes", this->data_ ? GetHandleSize(this->data_) : -1, this->size_).finish();
    }
    void compare(TXNObject object) const
    {
      ViewCheck result("outgoing body and count unchanged after key");
      result.value("change count", TXNGetChangeCount(object), this->changeCount_);
      if (this->data_ && GetHandleSize(this->data_) == static_cast<long>(this->size_) && this->size_ % 2 == 0)
      {
        HLock(this->data_);
        result.value(
            "bytes match", nativeBody(object, reinterpret_cast<const UInt16 *>(*this->data_), this->size_ / 2), true);
        HUnlock(this->data_);
      }
      else
        result.value("valid snapshot", false, true);
      result.finish();
    }

  private:
    BodySnapshot(const BodySnapshot &);
    BodySnapshot &operator=(const BodySnapshot &);
    Handle data_;
    ByteCount size_;
    ItemCount changeCount_;
  };
  bool checkOldMark;
  class Controller : public ToolboxScenePlatformController
  {
  public:
    TextStoreReading birthReading;
    TextStoreRow *fresh;
    unsigned readingNumber;
    explicit Controller(ToolboxWindow *window)
        : ToolboxScenePlatformController(window),
          fresh(0),
          readingNumber(0)
    {
    }
    virtual void detachTextView(TextStoreRow &row)
    {
      view_probe::forbid();
      ToolboxScenePlatformController::detachTextView(row);
      view_probe::allow();
    }
    virtual bool attachTextView(TextStoreRow &row, NodeContext &context, const TextViewPresentation &presentation)
    {
      return TextStoreAccess::attach(*this, row, context, presentation);
    }
    virtual TextStoreBirth
    createTextStore(TextStoreSource &source, TextStoreRow *old, TextStoreRow *&out, TextStoreReading &reading)
    {
      beginBirth();
      if (checkOldMark && old)
      {
        // The kernel has read the old row before entering create. Exercise its
        // change latch at the rail door, then consume it before the kernel reread.
        ItemCount n = 0;
        LOKA_VERIFY(TextStoreAccess::witnessCount(*old, n));
        TextStoreAccess::entry(*old, n + 1);
        TextStoreAccess::entry(*old, n);
      }
      const unsigned failuresBefore = failures;
      samplingBirth = traceLarge;
      trace("before createTextStore");
      const unsigned long start = TickCount();
      if (traceLarge)
        layoutStart = start;
      BodySnapshot outgoing;
      if (view_probe::measuring == view_probe::COMMIT && old)
        outgoing.read(TextStoreAccess::object(*old));
      const TextStoreBirth result = ToolboxScenePlatformController::createTextStore(source, old, out, reading);
      if (view_probe::measuring == view_probe::COMMIT && result == TEXT_STORE_BORN && old)
      {
        // The kernel still owns both rows until this birth door returns.
        TXNOffset start, end;
        TXNGetSelection(TextStoreAccess::object(*out), &start, &end);
        ViewCheck("fresh requested end caret before key").value("start", start, 10).value("end", end, 10).finish();
        viewFlag("post-transfer key handled", offer(*this, 'q', 12));
        outgoing.compare(TextStoreAccess::object(*old));
      }
      const unsigned long ticks = static_cast<unsigned long>(TickCount()) - start;
      trace("after createTextStore");
      samplingBirth = false;
      if (traceLarge && failuresBefore == failures)
        std::fprintf(transcript,
                     "INFO 32769-unit whole birth %s ticks=%lu (includes trace I/O)\r",
                     result == TEXT_STORE_BORN ? "success" : "refused",
                     ticks);
      STORE_VOID(checkBirthFiles, checkBirthFiles(result));
      if (checkOldMark && old)
      {
        TextStoreReading preserved;
        record("old change mark survives refused birth",
               this->peekTextStore(*old) && this->readTextStore(*old, preserved) && preserved.changed());
      }
      if (result == TEXT_STORE_BORN)
      {
        this->birthReading = reading;
        this->fresh = out;
      }
      return result;
    }
    virtual void retireTextStore(TextStoreRow &row)
    {
      STORE_VOID(retireTextStore, ToolboxScenePlatformController::retireTextStore(row));
    }
    virtual bool peekTextStore(TextStoreRow &row)
    {
      return STORE_RESULT(peekTextStore, ToolboxScenePlatformController::peekTextStore(row));
    }
    virtual TextChunkResult readTextChunk(TextStoreRow &row,
                                          unsigned long &offset,
                                          unsigned long end,
                                          char *out,
                                          unsigned long capacity,
                                          unsigned long &written)
    {
      char step[96];
      if (traceLarge)
      {
        std::sprintf(step, "before readTextChunk offset=%lu", offset);
        trace(step);
      }
      const TextChunkResult result =
          ToolboxScenePlatformController::readTextChunk(row, offset, end, out, capacity, written);
      if (traceLarge)
      {
        std::sprintf(step, "after readTextChunk offset=%lu written=%lu result=%d", offset, written, int(result));
        trace(step);
      }
      return result;
    }
    virtual bool readTextStore(TextStoreRow &row, TextStoreReading &out)
    {
      const bool ok = STORE_RESULT(readTextStore, ToolboxScenePlatformController::readTextStore(row, out));
      if (this->readingNumber)
      {
        const bool first = this->readingNumber == 1;
        record(first ? "publisher first read changed" : "publisher second read unchanged",
               ok && out.changed() == first);
        this->readingNumber = first ? 2 : 0;
      }
      return ok;
    }
  };
  class Root : public BoundaryNodeFor<Root>
  {
  public:
    static TextDocument *documentUnderTest;
    TextDocument text;
    explicit Root(const BoundaryPropsFor<Root> &p)
        : BoundaryNodeFor<Root>(p)
    {
      this->document(this->text);
      documentUnderTest = &this->text;
    }
    virtual ~Root()
    {
      documentUnderTest = 0;
    }
    virtual void composeNode(NodeComposition &) {}
  };
  TextDocument *Root::documentUnderTest = 0;

  class ViewRoot : public BoundaryNodeFor<ViewRoot>
  {
  public:
    static ViewRoot *mounted;
    TextDocument text;
    NodeState<bool> shown;
    NodeState<TextViewAttachment> attachment;
    explicit ViewRoot(const BoundaryPropsFor<ViewRoot> &p)
        : BoundaryNodeFor<ViewRoot>(p)
    {
      mounted = this;
      this->document(this->text);
      this->state(this->shown, false);
      this->state(this->attachment, TextViewAttachment());
    }
    virtual ~ViewRoot()
    {
      mounted = 0;
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Show(*this->shown.state()) << (Box().width(240).height(72) << TextDocumentEditor(this->text)));
    }
  };
  ViewRoot *ViewRoot::mounted = 0;
  TextDocumentEditorNode *editorIn(Node &node)
  {
    if (node.nodeTypeKey() == NodeTypeToken<TextDocumentEditorNode>())
      return static_cast<TextDocumentEditorNode *>(&node);
    INestable *parent = node.asNestable();
    for (Node *child = parent ? parent->childrenHead() : 0; child; child = child->nextInComposition)
      if (TextDocumentEditorNode *editor = editorIn(*child))
        return editor;
    return 0;
  }

  class MountedWindow : public Window
  {
  public:
    MountedWindow(PlatformContext &context, const WindowProps &props, Controller &controller)
        : Window(&context, props),
          controller_(controller)
    {
      LOKA_VERIFY(this->scene()->mount(&controller));
    }
    virtual ~MountedWindow()
    {
      this->unmountSceneForTeardown(*this->scene());
    }
    virtual void drainNativeRetirements()
    {
      this->controller_.drainNativeRetirements();
    }

  protected:
    virtual bool hasLiveScenePlatform() const
    {
      return true;
    }

  private:
    Controller &controller_;
  };

  void chunk(Controller &controller,
             TextStoreRow &row,
             unsigned long start,
             unsigned long end,
             unsigned capacity,
             TextChunkResult expected,
             unsigned long next,
             const char *bytes)
  {
    char out[16];
    unsigned long written = 99, cursor = start;
    const TextChunkResult result = controller.readTextChunk(row, cursor, end, out, capacity, written);
    char label[128];
    std::sprintf(
        label, "chunk start=%lu end=%lu capacity=%u result=%d next=%lu", start, end, capacity, int(expected), next);
    record(label,
           result == expected && cursor == next && written == std::strlen(bytes) && !std::memcmp(out, bytes, written));
  }
  bool nativeBody(TXNObject object, const UInt16 *units, unsigned long count)
  {
    Handle data = 0;
    const OSStatus status = STORE_RESULT(TXNGetData, TXNGetData(object, 0, kTXNEndOffset, &data));
    const bool ok =
        status == noErr && STORE_RESULT(TXNDataSize, TXNDataSize(object)) == 2 * count
        && (data ? STORE_RESULT(GetHandleSize, GetHandleSize(data)) == static_cast<long>(2 * count) : count == 0)
        && (!count || (data && *data && !std::memcmp(*data, units, 2 * count)));
    if (!ok)
    {
      const long size = data ? GetHandleSize(data) : 0;
      viewInfo("native body status=%ld expected=0 data=%p observed bytes=%ld reported=%lu expected=%lu",
               (long)status,
               (void *)data,
               size,
               (unsigned long)TXNDataSize(object),
               2 * count);
      for (unsigned long i = 0; i < count && i < 32; ++i)
      {
        const long observed =
            data && *data && size >= (long)(2 * i + 2) ? reinterpret_cast<const UInt16 *>(*data)[i] : -1;
        viewInfo("unit[%lu] observed=%ld expected=%u", i, observed, (unsigned)units[i]);
      }
      if (data && *data && size >= (long)(2 * count + 2))
        viewInfo("first extra unit observed=%u expected=end", (unsigned)reinterpret_cast<const UInt16 *>(*data)[count]);
    }
    if (data)
      STORE_VOID(DisposeHandle, DisposeHandle(data));
    return ok;
  }

  bool atWindow(TXNObject object, WindowPtr window, bool expected)
  {
    Boolean attached = !expected;
    const OSStatus status = TXNIsObjectAttachedToSpecificWindow(object, window, &attached);
    if (status || !!attached != expected)
      viewInfo("attached status=%ld expected=0 observed=%d expected=%d", (long)status, int(attached), int(expected));
    return status == noErr && !!attached == expected;
  }
  ToolboxDocumentViewContext *attachView(Controller &controller, Scene &scene, TextDocumentEditorNode &node)
  {
    LayoutState state;
    state.x = 8;
    state.y = 8;
    state.width = 240;
    state.height = 72;
    ToolboxDocumentViewContext *view = new ToolboxDocumentViewContext(controller, scene.textDocuments(), node, state);
    if (!node.adoptContext(view))
      return 0;
    view->readLifecycleFactOnAttach();
    return view;
  }
  ToolboxDocumentViewContext *installView(Controller &controller, Scene &scene, TextDocumentEditorNode &node)
  {
    ToolboxDocumentViewContext *view = attachView(controller, scene, node);
    if (!view || !view->hasNativeHandle())
      return 0;
    TextStoreAccess::render(controller, *view);
    return view;
  }
  void reportPrompt(const char *text)
  {
    std::fprintf(transcript, "PROMPT %s\r", text);
    std::fflush(transcript);
  }

  bool hasKotoeriFile()
  {
    using loka::file::File;
    loka::platform::file::FileHandle marker;
    if (!loka::platform::file::ResolveApplicationItem(File::Application() << File("KOTOERI"), marker))
      return false;
    CInfoPBRec entry = {};
    entry.hFileInfo.ioVRefNum = marker.spec.vRefNum;
    entry.hFileInfo.ioDirID = marker.spec.parID;
    entry.hFileInfo.ioNamePtr = marker.spec.name;
    const unsigned directoryMask = 0x10; // File Manager ioDirMask, absent from Multiversal.
    return PBGetCatInfoSync(&entry) == noErr && !(entry.hFileInfo.ioFlAttrib & directoryMask);
  }

  bool selectKotoeriLeg()
  {
    const bool enabled = hasKotoeriFile();
    viewInfo(enabled ? "kotoeri leg enabled by file" : "kotoeri leg disabled");
    return enabled;
  }

  /** Stop on a vehicle click or the two committed Shift-JIS characters. */
  bool compositionPhase(Controller &controller, WindowPtr window, bool parked)
  {
    const char *prompt =
        parked ? "Confirm Nihon with Space, Return. Click to end."
               : "Type nihon in Kotoeri kana (pencil menu or palette selects it), leave it marked, then click here.";
    {
      ToolboxPortScope port(window);
      Rect status = {122, 0, 149, 400};
      EraseRect(&status);
      const char *line = prompt;
      if (!parked && TextWidth(prompt, 0, static_cast<short>(std::strlen(prompt))) > status.right - 6)
      {
        const char kana[] = "Select kana in the pencil menu or the palette.";
        MoveTo(6, 133);
        DrawText(kana, 0, sizeof kana - 1);
        line = "Type nihon, leave it marked, then click here.";
        MoveTo(6, 146);
      }
      else
        MoveTo(6, 141);
      DrawText(line, 0, static_cast<short>(std::strlen(line)));
    }
    reportPrompt(prompt);
    const unsigned char nihon[] = {0x93, 0xfa, 0x96, 0x7b};
    unsigned received = 0;
    for (;;)
    {
      EventRecord event = EventRecord();
      const bool got = nextVehicleEvent(everyEvent, &event, 1, 0);
      if (got && event.what == mouseDown)
      {
        WindowPtr hit = 0;
        const short part = FindWindow(event.where, &hit);
        if (hit == window)
        {
          if (parked)
            viewInfo("Kotoeri click after %u matching bytes expected=4 (93 fa 96 7b)", received);
          return !parked;
        }
        viewInfo("kotoeri outside click part=%d", int(part));
        if (part == inMenuBar)
        {
          MenuSelect(event.where);
          HiliteMenu(0);
        }
        else
          loka::toolbox::UnicodeText::serviceEvent(event);
        continue;
      }
      const EventRecord original = event;
      const bool active = ToolboxInputDoor::syncNativeFocus(controller, NATIVE_FOCUS_NORMAL);
      const bool serviced = (!got || !active) && loka::toolbox::UnicodeText::serviceEvent(event);
      if (original.what == nullEvent && original.message)
        ToolboxInputDoor::offerKeyEvent(controller, original);
      if (!serviced && (event.what == keyDown || event.what == autoKey))
      {
        const bool handled = ToolboxInputDoor::offerKeyEvent(controller, event);
        if (parked && !handled)
        {
          const unsigned char byte = static_cast<unsigned char>(event.message);
          received = byte == nihon[received] ? received + 1 : byte == nihon[0] ? 1 : 0;
          if (received == sizeof nihon)
            return true;
        }
      }
    }
  }
  class PixelSample
  {
  public:
    void capture(WindowPtr window, short left = 8, short top = 8)
    {
      ToolboxPortScope port(window);
      for (short y = 0; y < 24; ++y)
        for (short x = 0; x < 96; ++x)
          GetCPixel(left + x, top + y, &this->pixels_[y][x]);
    }
    unsigned difference(const PixelSample &other) const
    {
      unsigned n = 0;
      for (short y = 0; y < 24; ++y)
        for (short x = 0; x < 96; ++x)
          if (std::memcmp(&this->pixels_[y][x], &other.pixels_[y][x], sizeof(RGBColor)))
            ++n;
      return n;
    }
    unsigned highlighted(const PixelSample &blank, const PixelSample &plain, const PixelSample &selected) const
    {
      unsigned n = 0;
      for (short y = 0; y < 24; ++y)
        for (short x = 0; x < 96; ++x)
          if (std::memcmp(&blank.pixels_[y][x], &selected.pixels_[y][x], sizeof(RGBColor))
              && std::memcmp(&plain.pixels_[y][x], &selected.pixels_[y][x], sizeof(RGBColor))
              && !std::memcmp(&this->pixels_[y][x], &selected.pixels_[y][x], sizeof(RGBColor)))
            ++n;
      return n;
    }

  private:
    RGBColor pixels_[24][96];
  };
  void
  checkMarkCompletion(const char *label, WindowAdmissionTestApp &app, TextDocument &document, unsigned long advance)
  {
    const unsigned long before = document.fact()->get().textRevision();
    app.reconcileAtCompletion();
    viewValue(label, "revision advance", document.fact()->get().textRevision() - before, advance);
  }
#include "PrivilegeRows.inc"

  void documentView(ToolboxPlatformContext &platform, WindowPtr sentinel, bool interactiveIME)
  {
    if (!view_probe::controls())
    {
      viewFlag("trap positive controls", false);
      return;
    }

    WindowProps props;
    props.title("Document view").frame(60, 60, 410, 160).scene(new Scene(Boundary<ViewRoot>()));
    ToolboxWindow native(&platform, props);
    native.open();
    if (!viewFlag("view window open", native.window() != 0))
      return;
    ToolboxPortScope port(native.window());
    Controller *owned = new (std::nothrow) Controller(&native);
    if (!viewFlag("view controller allocated", owned != 0))
      return;
    TextStoreAccess::mount(native, owned);
    Controller &controller = *owned;
    if (!viewFlag("view scene mounted", native.scene()->mount(&controller)))
      return;
    WindowAdmissionTestApp app(native);
    app.flush();
    app.reconcileAtCompletion();
    if (!viewFlag("view root mounted", ViewRoot::mounted != 0))
      return;
    privilegeRows(native, controller, app, *ViewRoot::mounted);
    TextDocument &document = ViewRoot::mounted->text;
    const TextReplacement seed = replacement("0123456789", 10);
    // The privilege rows leave a live store in this document, so this seed is a replacement.
    TextStoreRow *const outgoing = controller.fresh;
    viewValue("file-born document", "post result", document.replace(seed), POST_ACCEPTED);
    app.reconcileAtCompletion();
    TextStoreRow *row = controller.fresh;
    if (!row || row == outgoing || document.replaceReply()->get().kind() != Reply<TextReplacement>::GRANTED)
    {
      viewFlag("ready store", false);
      return;
    }
    TextDocumentEditorNode node((TextDocumentEditorProps(document)));
    static PixelSample blank, plain, selected, sampled, second;
    native.requestInvalidate();
    native.flushInvalidate();
    blank.capture(native.window());
    viewFlag("edit witness resolved from Textension",
             TextStoreAccess::parking(controller).editWitness().countsEveryEdit());
    app.reconcileAtCompletion();
    ToolboxDocumentViewContext *view = installView(controller, *native.scene(), node);
    viewFlag("private production attach", view != 0);
    if (!view)
      return;
    checkMarkCompletion("clean attach preserves revision", app, document, 0);
    TXNObject object = TextStoreAccess::object(*row);
    Point hit = {18, 18};
    viewFlag("attached to the named window", atWindow(object, native.window(), true));
    viewFlag("document receives hits", controller.isPointInEdit(hit));
    viewFlag("document omitted from field traversal", !ToolboxInputDoor::tabKey(controller, TAB_FORWARD));
    {
      loka::core::MutableState<loka::core::String> value(loka::core::String::Literal("Field"));
      EditTextNode field((EditTextProps()));
      ToolboxEditTextContext *context = new ToolboxEditTextContext(&field, &controller);
      field.setContext(context);
      Rect frame = {90, 8, 115, 100};
      viewFlag("neighboring TE installed", controller.ensureEditTextControl(context, frame, &value).te != 0);
      viewFlag("field focus", controller.applyNativeFocus(*context));
      NodeContext *landing = 0;
      for (unsigned direction = 0; direction < 2; ++direction)
      {
        ViewCheck trial(direction ? "field Shift-Tab skips document" : "field Tab skips document");
        trial.value("handled", ToolboxInputDoor::tabKey(controller, direction ? TAB_BACKWARD : TAB_FORWARD), true);
        trial.value("focus readable", controller.readNativeFocus(landing), true);
        trial.value("landed context", (long)landing, (long)context).finish();
      }
      controller.retireTextEditorControl(context, NATIVE_HINT_EAGER_RELEASE);
      field.setContext(0);
    }
    checkSelection("file-born caret after attachment", object, 10);
    viewFlag("document accepted focus", controller.applyNativeFocus(*view));
    checkSelection("file-born caret after focus", object, 10);
    app.reconcileAtCompletion();
    const char *const labels[] = {"typing run first key", "typing run second key", "typing run third key"};
    const ItemCount beforeTyping = TXNGetChangeCount(object);
    for (unsigned i = 0; i < 3; ++i)
    {
      viewFlag("typing run key handled", offer(controller, 'a', 0));
      if (i == 1)
        viewFlag("typing run peek preserves second key", controller.peekTextStore(*row));
      controller.readingNumber = 1;
      checkMarkCompletion(labels[i], app, document, 1);
    }
    viewValue("typing run forms one undo action", "change count", TXNGetChangeCount(object), beforeTyping + 1);
    checkSelection("typing run inserted three characters", object, 13);
    viewFlag("mark trial left arrow handled", offer(controller, 0x1c, 0x7b));
    checkSelection("left arrow moved caret", object, 12);
    checkMarkCompletion("arrow preserves revision", app, document, 0);
    viewValue("mark trial select character", "status", TXNSetSelection(object, 0, 1), noErr);
    checkMarkCompletion("selection preserves revision", app, document, 0);
    viewFlag("mark trial Cut handled", ToolboxInputDoor::editCommand(controller, EDIT_CUT));
    checkMarkCompletion("Cut advances revision", app, document, 1);
    viewFlag("mark trial Paste handled", ToolboxInputDoor::editCommand(controller, EDIT_PASTE));
    checkMarkCompletion("Paste advances revision", app, document, 1);
    viewFlag("mark trial Undo handled", ToolboxInputDoor::editCommand(controller, EDIT_UNDO));
    checkMarkCompletion("Undo advances revision", app, document, 1);
    const UInt16 typed[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'x'};
    const UInt16 tabbed[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 9};
    for (int reverse = 0; reverse <= 1; ++reverse)
    {
      // Give each direction the same body and insertion point.
      if (!viewValue("Tab trial seed",
                     "status",
                     TXNSetData(object, kTXNUnicodeTextData, const_cast<UInt16 *>(typed), 20, 0, kTXNEndOffset),
                     noErr)
          || !viewValue("Tab trial caret", "status", TXNSetSelection(object, 10, 10), noErr))
        return;
      viewFlag("Tab trial starts with seed", nativeBody(object, typed, 10));
      const EventRecord event = keyEvent(9, 0x30, reverse ? shiftKey : 0);
      const bool handled = ToolboxInputDoor::offerKeyEvent(controller, event);
      const bool routed = ViewCheck(reverse ? "Shift-Tab goes to body once" : "Tab goes to body once")
                              .value("unhandled deliveries", !handled, 0)
                              .value("bytes match", nativeBody(object, tabbed, 11), true)
                              .finish();
      if (!routed)
      {
        // Compare the same native input directly after the routed verdict is recorded.
        const OSStatus reset =
            TXNSetData(object, kTXNUnicodeTextData, const_cast<UInt16 *>(typed), 20, 0, kTXNEndOffset);
        const OSStatus caret = TXNSetSelection(object, 10, 10);
        if (reset == noErr && caret == noErr)
        {
          TXNKeyDown(object, &event);
          viewInfo("direct MLTE Tab message=%08lx modifiers=%04x body match=%d expected=1",
                   (unsigned long)event.message,
                   (unsigned)event.modifiers,
                   int(nativeBody(object, tabbed, 11)));
        }
        else
          viewInfo("direct MLTE Tab reset=%ld caret=%ld expected=0,0", (long)reset, (long)caret);
      }
    }
    // Start the history trial with a new file-born store. No Tab contributes to its undo stack.
    app.reconcileAtCompletion();
    node.setContext(0);
    viewFlag("clean row returned to parking window",
             atWindow(object, TextStoreAccess::parking(controller).window(), true));
    checkMarkCompletion("clean park preserves revision", app, document, 0);
    if (!viewValue("history trial seed posted", "post result", document.replace(seed), POST_ACCEPTED))
      return;
    app.reconcileAtCompletion();
    if (!freshRow("history trial fresh store", controller.fresh, row))
      return;
    row = controller.fresh;
    object = TextStoreAccess::object(*row);
    native.flushInvalidate();
    view = installView(controller, *native.scene(), node);
    if (!viewFlag("history trial view", view != 0)
        || !viewFlag("history trial focus", controller.applyNativeFocus(*view)))
      return;
    ViewCheck("history trial entry")
        .value("bytes match", nativeBody(object, typed, 10), true)
        .value("set end caret", TXNSetSelection(object, 10, 10), noErr)
        .finish();
    viewFlag("history trial x handled", offer(controller, 'x', 7));
    viewFlag("history trial x appended", nativeBody(object, typed, 11));
    ViewCheck entryUndo("entry undo witness");
    entryUndo.value("handled", ToolboxInputDoor::editCommand(controller, EDIT_UNDO), true);
    entryUndo.value("bytes match", nativeBody(object, typed, 10), true).finish();

    ViewCheck entryRedo("entry redo witness");
    entryRedo.value("handled", view->editNative(TOOLBOX_DOCUMENT_REDO), true);
    entryRedo.value("bytes match", nativeBody(object, typed, 11), true).finish();

    {
      ToolboxPortScope port(sentinel);
      Rect pattern = {9, 9, 19, 19};
      PaintRect(&pattern);
    }
    second.capture(sentinel);
    view->repaintNative();
    plain.capture(native.window());
    ViewCheck("select visible range").value("status", TXNSetSelection(object, 2, 8), noErr).finish();
    view->repaintNative();
    selected.capture(native.window());
    ViewCheck("visible range positive control")
        .positive("highlight pixels", selected.highlighted(blank, plain, selected))
        .finish();
    const ItemCount count = TXNGetChangeCount(object);
    TXNActionKey action;
    ViewCheck("entry has history and unpublished edit")
        .value("can undo", TXNCanUndo(object, &action), true)
        .value("pending", controller.peekTextStore(*row), true)
        .finish();
    view_probe::oldObject = object;
    if (interactiveIME)
      compositionPhase(controller, native.window(), false);
    viewFlag("no pending full damage before detach", native.hasPendingFullInvalidate(), false);
    view_probe::begin(view_probe::DETACH);
    node.setContext(0);
    view_probe::finish();
    if (interactiveIME)
      viewFlag("parked Kotoeri confirm came back as unhandled Shift-JIS bytes",
               compositionPhase(controller, native.window(), true));
    else
      std::fputs("SKIP real Kotoeri confirm (place KOTOERI beside the application)\r", transcript);
    TXNOffset start, end;
    TXNGetSelection(object, &start, &end);
    viewFlag("detached from the same live window", atWindow(object, native.window(), false));
    ViewCheck("parked store preserves bytes endpoints count and mark")
        .value("bytes match", nativeBody(object, typed, 11), true)
        .value("start", start, 2)
        .value("end", end, 8)
        .value("change count", TXNGetChangeCount(object), count)
        .value("pending", controller.peekTextStore(*row), true)
        .finish();
    EventRecord consumed = EventRecord();
    consumed.what = nullEvent;
    consumed.message = 'p';
    ViewCheck parked("parked receives no hit or consumed TSM event");
    parked.value("hit", controller.isPointInEdit(hit), false);
    parked.value("TSM handled", ToolboxInputDoor::offerKeyEvent(controller, consumed), false);
    parked.value("bytes match", nativeBody(object, typed, 11), true).finish();
    sampled.capture(native.window());
    ViewCheck("without paint selected ink survives")
        .positive("highlight pixels", sampled.highlighted(blank, plain, selected))
        .finish();
    sampled.capture(sentinel);
    ViewCheck("second window before paint").value("pixels", sampled.difference(second), 0).finish();
    viewFlag("full damage posted", native.hasPendingFullInvalidate());
    native.flushInvalidate();
    sampled.capture(native.window());
    ViewCheck("full paint erased old ink").value("pixels", sampled.highlighted(blank, plain, selected), 0).finish();
    sampled.capture(sentinel);
    ViewCheck("second window after paint").value("pixels", sampled.difference(second), 0).finish();
    {
      loka::core::StateTrackerGuard guard(ViewRoot::mounted->tracker());
      ViewRoot::mounted->shown.set(true);
    }
    app.flush();
    app.reconcileAtCompletion();
    native.requestInvalidate();
    native.flushInvalidate();
    TextDocumentEditorNode *placed = editorIn(*ViewRoot::mounted);
    view = placed ? static_cast<ToolboxDocumentViewContext *>(placed->getContext()) : 0;
    ViewCheck reattach("same-controller reattach");
    reattach.value("editor exists", placed != 0, true);
    reattach.value("context exists", view != 0, true);
    reattach.value("claimed", view && view->hasNativeHandle(), true);
    if (view && !view->hasNativeHandle())
    {
      const Rect frame = view->chromeRect();
      viewInfo("reattach frame=(%d,%d,%d,%d) expected inside window=(%d,%d,%d,%d)",
               frame.left,
               frame.top,
               frame.right,
               frame.bottom,
               native.window()->portRect.left,
               native.window()->portRect.top,
               native.window()->portRect.right,
               native.window()->portRect.bottom);
    }
    if (!reattach.finish())
      return;
    const Rect placedRect = view->chromeRect();
    hit.h = placedRect.left + 4;
    hit.v = placedRect.top + 4;
    viewFlag("reattached focus", controller.applyNativeFocus(*view));
    viewFlag("reattached Undo handled", ToolboxInputDoor::editCommand(controller, EDIT_UNDO));
    ViewCheck("Undo changed body")
        .value("bytes match", nativeBody(object, typed, 10), true)
        .value("can redo", TXNCanRedo(object, &action), true)
        .finish();
    ViewCheck redo("Redo restores all bytes");
    redo.value("handled", view->editNative(TOOLBOX_DOCUMENT_REDO), true);
    redo.value("bytes match", nativeBody(object, typed, 11), true).finish();
    viewFlag("privilege trial begins with a hit", controller.isPointInEdit(hit));
    view_probe::injections = 0;
    view_probe::refusal = view_probe::PRIVILEGES;
    placed->props.presentation(TextViewPresentation(loka::app::TextStyle(), 0, true, true));
    view->onPropsApplied();
    ViewCheck revoked("failed RO privilege update removes native hit, key and confirm routes");
    revoked.value("injected refusals", view_probe::injections, 1);
    revoked.value("hit", controller.isPointInEdit(hit), false);
    revoked.value("key handled", offer(controller, 'w', 13), false);
    revoked.value("TSM handled", ToolboxInputDoor::offerKeyEvent(controller, consumed), false);
    revoked.value("undo handled", ToolboxInputDoor::editCommand(controller, EDIT_UNDO), false);
    revoked.value("bytes match", nativeBody(object, typed, 11), true).finish();
    view_probe::refusal = view_probe::ACCEPT;
    native.requestInvalidate();
    native.flushInvalidate();
    viewFlag("RO route readmitted after privileges succeed", controller.applyNativeFocus(*view));
    view->onPropsApplied();
    ViewCheck roUndo("RO consumes Undo");
    roUndo.value("handled", ToolboxInputDoor::editCommand(controller, EDIT_UNDO), true);
    roUndo.value("bytes match", nativeBody(object, typed, 11), true).finish();
    viewFlag("RO Select All", ToolboxInputDoor::editCommand(controller, EDIT_SELECT_ALL));
    TXNGetSelection(object, &start, &end);
    ViewCheck("selected range and bytes")
        .value("start", start, 0)
        .value("end", end, 11)
        .value("bytes match", nativeBody(object, typed, 11), true)
        .finish();
    app.reconcileAtCompletion();
    viewFlag("read-only key handled", offer(controller, 'a', 0));
    viewFlag("read-only key preserves bytes", nativeBody(object, typed, 11));
    checkMarkCompletion("read-only key preserves revision", app, document, 0);
    viewValue("read-only Cut selects body", "status", TXNSetSelection(object, 0, 11), noErr);
    viewFlag("read-only Cut handled", ToolboxInputDoor::editCommand(controller, EDIT_CUT));
    viewFlag("read-only Cut preserves bytes", nativeBody(object, typed, 11));
    checkMarkCompletion("read-only Cut preserves revision", app, document, 0);
    viewFlag("RO Copy", ToolboxInputDoor::editCommand(controller, EDIT_COPY) && scrapEquals("0123456789x", 11));
    placed->props.presentation(TextViewPresentation());
    view->onPropsApplied();
    ToolboxInputDoor::editCommand(controller, EDIT_UNDO);
    placed->props.presentation(TextViewPresentation(loka::app::TextStyle(), 0, true, true));
    view->onPropsApplied();
    ViewCheck roRedo("RO consumes available Redo");
    roRedo.value("can redo", TXNCanRedo(object, &action), true);
    roRedo.value("handled", view->editNative(TOOLBOX_DOCUMENT_REDO), true);
    roRedo.value("bytes match", nativeBody(object, typed, 10), true).finish();
    placed->props.presentation(TextViewPresentation());
    view->onPropsApplied();
    // A separate file-born baseline keeps RO and Tab results out of rollback/transfer.
    if (!viewValue("rollback seed posted", "post result", document.replace(seed), POST_ACCEPTED))
      return;
    app.reconcileAtCompletion();
    if (!viewValue(
            "rollback seed granted", "reply", document.replaceReply()->get().kind(), Reply<TextReplacement>::GRANTED))
      return;
    row = controller.fresh;
    object = TextStoreAccess::object(*row);
    view_probe::oldObject = object;
    viewFlag("rollback setup focus", controller.applyNativeFocus(*view));
    viewValue("rollback setup end", "status", TXNSetSelection(object, 10, 10), noErr);
    viewFlag("rollback setup typing", offer(controller, 'x', 7));
    for (int stage = view_probe::ATTACH_WINDOW; stage <= view_probe::SELECTION; ++stage)
    {
      static const char *const stages[] = {"attach", "wrap", "privileges", "frame", "selection"};
      viewInfo("rollback stage=%s", stages[stage - view_probe::ATTACH_WINDOW]);
      ViewCheck pre("rollback baseline");
      pre.value("bytes match", nativeBody(object, typed, 11), true);
      pre.value("can undo", TXNCanUndo(object, &action), true);
      pre.value("set caret", TXNSetSelection(object, 11, 11), noErr);
      native.requestInvalidate();
      native.flushInvalidate();
      plain.capture(native.window(), placedRect.left, placedRect.top);
      pre.value("select range", TXNSetSelection(object, 2, 8), noErr);
      native.requestInvalidate();
      native.flushInvalidate();
      selected.capture(native.window(), placedRect.left, placedRect.top);
      pre.positive("selected pixels", selected.highlighted(blank, plain, selected)).finish();
      const ItemCount rollbackCount = TXNGetChangeCount(object);
      view_probe::refusal = static_cast<view_probe::Preparation>(stage);
      view_probe::visibleDestination = native.window();
      view_probe::measuredReturns = view_probe::injections = 0;
      viewValue("rollback replacement posted", "post result", document.replace(seed), POST_ACCEPTED);
      app.reconcileAtCompletion();
      view_probe::refusal = view_probe::ACCEPT;
      record("rollback measured one return to parking", view_probe::measuredReturns == 1);
      ViewCheck refused("rollback kept original store");
      refused.value("injected refusals", view_probe::injections, 1);
      refused.value("reply", document.replaceReply()->get().kind(), Reply<TextReplacement>::REFUSED);
      refused.value("row", (long)controller.fresh, (long)row);
      if (!refused.finish())
        return;
      sampled.capture(native.window(), placedRect.left, placedRect.top);
      ViewCheck("rollback before paint preserves pixels")
          .value("changed pixels", sampled.difference(selected), 0)
          .finish();
      native.requestInvalidate();
      native.flushInvalidate();
      sampled.capture(native.window(), placedRect.left, placedRect.top);
      TXNGetSelection(object, &start, &end);
      ViewCheck("rollback preserves old range, pixels, count and undo")
          .value("changed pixels", sampled.difference(selected), 0)
          .value("start", start, 2)
          .value("end", end, 8)
          .value("change count", TXNGetChangeCount(object), rollbackCount)
          .value("can undo", TXNCanUndo(object, &action), true)
          .value("bytes match", nativeBody(object, typed, 11), true)
          .finish();
    }
    ViewCheck oldFocus("rollback preserves focused old");
    oldFocus.value("attached", atWindow(object, native.window(), true), true);
    oldFocus.value("handled", offer(controller, 'z', 6), true);
    const UInt16 afterZ[] = {'0', '1', 'z', '8', '9', 'x'};
    oldFocus.value("bytes match", nativeBody(object, afterZ, 6), true).finish();
    view_probe::begin(view_probe::COMMIT);
    viewValue("replacement posted", "post result", document.replace(seed), POST_ACCEPTED);
    app.reconcileAtCompletion();
    view_probe::finish();
    TextStoreRow *fresh = controller.fresh;
    if (freshRow("committed claim and routed key", fresh, row))
    {
      const UInt16 changed[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'q'};
      viewFlag("fresh alone owns input", nativeBody(TextStoreAccess::object(*fresh), changed, 11));
      fresh->retire();
      ViewCheck("store-first retirement revokes seat")
          .value("handle", view->hasNativeHandle(), false)
          .value("hit", controller.isPointInEdit(hit), false)
          .finish();
    }
  }
  void checkOpening(Controller &controller,
                    ToolboxWindow &window,
                    const UInt16 *units,
                    unsigned long count,
                    const char *utf8,
                    unsigned long caret)
  {
    TextStoreRow &row = *controller.fresh;
    TXNObject object = TextStoreAccess::object(row);
    TXNActionKey action;
    record("opening object is on the named parking window", parkingWindow && atWindow(object, parkingWindow, true));
    record("opening undo and redo empty",
           !STORE_RESULT(TXNCanUndo, TXNCanUndo(object, &action))
               && !STORE_RESULT(TXNCanRedo, TXNCanRedo(object, &action)));
    TextChangedRange range;
    TextStoreReading reading;
    record("opening full range", controller.birthReading.queryRange(range) && range == TextChangedRange(0, 0, count));
    record("opening caret and mark",
           controller.readTextStore(row, reading) && !reading.changed() && !reading.marked() && reading.caret() == caret
               && reading.anchor() == caret);
    record("opening native units", nativeBody(object, units, count));
    unsigned long cursor = 0, compared = 0, written = 0;
    const unsigned long length = std::strlen(utf8);
    char bytes[512];
    TextChunkResult result;
    unsigned long previous = 0;
    while ((result = controller.readTextChunk(row, cursor, kTextNativeEnd, bytes, sizeof bytes, written))
           == TEXT_CHUNK_PROGRESS)
    {
      if (cursor <= previous || !written || written > length - compared || std::memcmp(bytes, utf8 + compared, written))
        break;
      previous = cursor;
      compared += written;
    }
    record("opening normalized UTF-8", result == TEXT_CHUNK_END && compared == length && cursor == count);
    if (count == 32769)
    {
      ToolboxTextParking &parking = TextStoreAccess::parking(controller);
      if (TextStoreAccess::prepare(row, window.window(), parking))
      {
        layoutInfo("after visible attach", object);
        TextStoreAccess::park(row, window.window(), parking.window());
        layoutInfo("after visible attach and repark", object);
        TXNOffset start, end;
        TXNGetSelection(object, &start, &end);
        record("large body and caret survive visible attach and repark",
               start == caret && end == caret && nativeBody(object, units, count));
      }
      else
        record("large body and caret survive visible attach and repark", false);
    }
    // P43J used a focused visible window for real key delivery after checking the parked object.
    LOKA_VERIFY(STORE_RESULT(TXNAttachObjectToWindow,
                             TXNAttachObjectToWindow(object, reinterpret_cast<GWorldPtr>(window.window()), true))
                == noErr);
    STORE_VOID(SetPort, SetPort(window.window()));
    STORE_VOID(TXNFocus, TXNFocus(object, true));
    EventRecord key = {};
    key.what = keyDown;
    key.message = (7 << 8) | 'x';
    key.when = TickCount();
    STORE_VOID(GetMouse, GetMouse(&key.where));
    STORE_VOID(LocalToGlobal, LocalToGlobal(&key.where));
    STORE_VOID(TXNKeyDown, TXNKeyDown(object, &key));
    Handle typed = 0;
    bool landed = STORE_RESULT(TXNDataSize, TXNDataSize(object)) == 2 * (count + 1)
                  && STORE_RESULT(TXNCanUndo, TXNCanUndo(object, &action))
                  && STORE_RESULT(TXNGetData, TXNGetData(object, caret, caret + 1, &typed)) == noErr && typed
                  && STORE_RESULT(GetHandleSize, GetHandleSize(typed)) == 2;
    if (landed)
    {
      UInt16 unit = *reinterpret_cast<const UInt16 *>(*typed);
      landed = unit == 'x' || unit == 0xff58; // The probe's Japanese input produced full-width x.
    }
    record("typed key landed at opening caret", landed);
    if (typed)
      STORE_VOID(DisposeHandle, DisposeHandle(typed));
    STORE_VOID(TXNUndo, TXNUndo(object));
    STORE_VOID(TXNUndo, TXNUndo(object));
    record("two undos preserve opening units", nativeBody(object, units, count));
    STORE_VOID(TXNFocus, TXNFocus(object, false));
  }

  void countFact(void *count)
  {
    ++*static_cast<unsigned *>(count);
  }

  void traceFact(void *)
  {
    trace("document fact observed");
  }
  void traceReply(void *)
  {
    trace("replacement reply observed");
  }
  void reconcileReplacement(WindowAdmissionTestApp &app, TextDocument &document)
  {
    if (traceLarge)
    {
      document.fact()->bind(&traceFact, 0, false);
      document.replaceReply()->bind(&traceReply, 0, false);
    }
    STORE_VOID(reconcileAtCompletion, app.reconcileAtCompletion());
    if (traceLarge)
    {
      document.replaceReply()->unbind(&traceReply, 0);
      document.fact()->unbind(&traceFact, 0);
    }
  }
  void failureMatrix(Controller &controller,
                     WindowAdmissionTestApp &app,
                     TextDocument &document,
                     const TextReplacement &large)
  {
    const TextReplacement original = replacement("old", 3);
    LOKA_VERIFY(document.replace(original) == POST_ACCEPTED);
    app.reconcileAtCompletion();
    app.admitAndApplyWindows();
    TextStoreRow *old = controller.fresh;
    TXNObject object = TextStoreAccess::object(*old);
    UInt16 opening[] = {'o', 'l', 'd'}, edited[] = {'o', 'l', 'd', '!'};
    const TextReplacement small = replacement("new", 3);
    struct Case
    {
      Failure failure;
      TextReplaceResult reason;
    };
    const TextReplacement nul = replacement("a\0b", 3);
    const Case cases[] = {{NONE, TEXT_REPLACE_NOT_REPRESENTABLE},  {OBJECT, TEXT_REPLACE_ALLOCATION},
                          {FOLDER, TEXT_REPLACE_UNAVAILABLE},      {SPEC, TEXT_REPLACE_UNAVAILABLE},
                          {LOCKED, TEXT_REPLACE_UNAVAILABLE},      {OCCUPIED, TEXT_REPLACE_UNAVAILABLE},
                          {OPEN_FORK, TEXT_REPLACE_UNAVAILABLE},   {WRITE_FULL, TEXT_REPLACE_ALLOCATION},
                          {SHORT_ODD, TEXT_REPLACE_ALLOCATION},    {SHORT_EVEN, TEXT_REPLACE_ALLOCATION},
                          {CLOSE_FORK, TEXT_REPLACE_UNAVAILABLE},  {CLOSE_FULL, TEXT_REPLACE_ALLOCATION},
                          {FILE_OBJECT, TEXT_REPLACE_ALLOCATION},  {SIZE_ODD, TEXT_REPLACE_UNAVAILABLE},
                          {SIZE_EVEN, TEXT_REPLACE_UNAVAILABLE},   {CONTENT, TEXT_REPLACE_UNAVAILABLE},
                          {READ_BACK, TEXT_REPLACE_ALLOCATION},    {BUSY_ONCE, TEXT_REPLACE_UNAVAILABLE},
                          {BUSY_ALWAYS, TEXT_REPLACE_UNAVAILABLE}, {ATTACH, TEXT_REPLACE_UNAVAILABLE},
                          {CAPACITY, TEXT_REPLACE_CAPACITY}};
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i)
    {
      LOKA_VERIFY(TXNSetData(object, kTXNUnicodeTextData, edited + 3, 2, 3, 3) == noErr);
      LOKA_VERIFY(TXNSetSelection(object, 1, 3) == noErr);
      app.reconcileAtCompletion();
      app.reconcileAtCompletion();
      unsigned writes = 0;
      document.fact()->bind(&countFact, &writes, false);
      failure = cases[i].failure;
      std::fprintf(transcript, "INFO refusal case=%d\r", int(failure));
      const unsigned created = createdObjects, disposed = deletedObjects;
      traceLarge = failure == CONTENT;
      trace("before replace (refusal)");
      LOKA_VERIFY(document.replace(failure == NONE ? nul : traceLarge ? large : small) == POST_ACCEPTED);
      trace("after replace (refusal)");
      checkOldMark = true;
      reconcileReplacement(app, document);
      checkOldMark = traceLarge = false;
      document.fact()->unbind(&countFact, &writes);
      const Reply<TextReplacement> &reply = document.replaceReply()->get();
      record("refused replacement reason",
             reply.kind() == Reply<TextReplacement>::REFUSED && reply.reason() == cases[i].reason);
      record("no publication or candidate leak",
             !writes && controller.fresh == old && createdObjects - created == deletedObjects - disposed
                 && !controller.hasRetiredTextStores());
      failure = NONE;
      TXNOffset start, end;
      TXNGetSelection(object, &start, &end);
      TXNActionKey action;
      record("old selection body and undo retained",
             start == 1 && end == 3 && nativeBody(object, edited, 4) && TXNCanUndo(object, &action));
      TXNUndo(object);
      record("old undo removes seeded edit", nativeBody(object, opening, 3));
      if (controller.fresh != old)
        return;
    }
  }
  void exercise(ToolboxWindow &native, ToolboxPlatformContext &platform, WindowPtr caller, unsigned long initialInk)
  {
    Controller controller(&native);
    WindowProps props;
    props.scene(new Scene(Boundary<Root>()));
    MountedWindow window(platform, props, controller);
    WindowAdmissionTestApp app(window);
    app.flush();
    app.reconcileAtCompletion();
    TextDocument *document = Root::documentUnderTest;
    TextStoreRow *old = controller.fresh;
    record("kernel initial empty birth", old && document && document->fact()->get().state() == TEXT_DOCUMENT_READY);
    if (!old || !document)
      return;
    checkOpening(controller, native, 0, 0, "", 0);
    const char body[] = "W\r\n\xe6\x97\xa5\xf0\x9f\x98\x80";
    const TextReplacement value = replacement(body, sizeof(body) - 1);
    loka::app::testing::checkTextStoreConformance(controller, app, *document, *old, value, 5, 5);
    const UInt16 expected[] = {'W', 13, 0x65e5, 0xd83d, 0xde00};
    checkOpening(controller, native, expected, 5, "W\n\xe6\x97\xa5\xf0\x9f\x98\x80", 5);
    TextStoreRow &row = *controller.fresh;
    record("one retired row awaits admission", controller.hasRetiredTextStores() && app.hasPendingWindowAdmission());
    unsigned deleted = deletedObjects;
    app.admitAndApplyWindows();
    record("admission drains one object", deletedObjects == deleted + 1 && !controller.hasRetiredTextStores());
    TXNObject object = TextStoreAccess::object(row);
    app.reconcileAtCompletion(); // Publish the typing/undo observation before issuing a versioned caret request.
    TextPosition position;
    LOKA_VERIFY(document->queryPositionAtUtf8(1, position));
    document->post(position);
    app.reconcileAtCompletion();
    record("kernel caret request",
           document->fact()->get().caret() == position && document->fact()->get().selectionAnchor() == position);
    ItemCount n = 0;
    LOKA_VERIFY(TextStoreAccess::witnessCount(row, n));
    TextStoreAccess::entry(row, n + 1);
    TextStoreAccess::entry(row, n);
    record("first peek pending", controller.peekTextStore(row));
    record("second peek pending", controller.peekTextStore(row));
    controller.readingNumber = 1;
    const unsigned long revision = document->fact()->get().textRevision();
    app.reconcileAtCompletion();
    record("two reads advance one revision",
           !controller.readingNumber && document->fact()->get().textRevision() == revision + 1);
    UInt16 units[] = {0x65e5, '\r', '\n', 0xd83d, 0xde00, 'z'};
    LOKA_VERIFY(TXNSetData(object, kTXNUnicodeTextData, units, sizeof units, 0, kTXNEndOffset) == noErr);
    record("native edit pending", controller.peekTextStore(row));
    TextStoreReading reading;
    record("native edit consumed", controller.readTextStore(row, reading) && reading.changed());
    const unsigned long end = kTextNativeEnd;
    chunk(controller, row, 0, end, 4, TEXT_CHUNK_PROGRESS, 3, "\xe6\x97\xa5\n");
    chunk(controller, row, 3, end, 3, TEXT_CHUNK_NO_ROOM, 3, "");
    chunk(controller, row, 3, end, 4, TEXT_CHUNK_PROGRESS, 5, "\xf0\x9f\x98\x80");
    chunk(controller, row, 5, end, 4, TEXT_CHUNK_PROGRESS, 6, "z");
    chunk(controller, row, 6, end, 4, TEXT_CHUNK_END, 6, "");
    chunk(controller, row, 2, 2, 4, TEXT_CHUNK_REFUSED_RANGE, 2, "");
    chunk(controller, row, 4, 4, 4, TEXT_CHUNK_REFUSED_RANGE, 4, "");
    chunk(controller, row, 0, 4, 4, TEXT_CHUNK_REFUSED_RANGE, 0, "");
    failure = TWO_UNIT_WINDOW;
    chunk(controller, row, 1, end, 1, TEXT_CHUNK_PROGRESS, 3, "\n");
    failure = CHUNK;
    chunk(controller, row, 1, 1, 4, TEXT_CHUNK_REFUSED_RESOURCE, 1, "");
    chunk(controller, row, 6, 6, 4, TEXT_CHUNK_END, 6, "");
    chunk(controller, row, 0, end, 4, TEXT_CHUNK_REFUSED_RESOURCE, 0, "");
    failure = NONE;
    record("caret bounded at end",
           controller.applyTextRequest(row, 100) && controller.readTextStore(row, reading) && reading.caret() == 6
               && reading.anchor() == 6 && !reading.changed());
    const TextReplacement placed = replacement(body, sizeof(body) - 1, TextPlacement::AtUtf8Offset(3));
    const bool posted = document->replace(placed) == POST_ACCEPTED;
    BirthPaintWitness witness(caller, "replacement");
    app.reconcileAtCompletion();
    const unsigned long replacementInk =
        witness.check("replacement birth restores port and device", "replacement birth leaves caller pixels white");
    std::fprintf(transcript, "INFO birth ink initial=%lu replacement=%lu\r", initialInk, replacementInk);
    HideWindow(caller);
    SetPort(native.window());
    const bool replaced = posted && document->replaceReply()->get().kind() == Reply<TextReplacement>::CLAMPED
                          && controller.fresh && controller.fresh != &row;
    record("replacement landed with clamped placement on independent row", replaced);
    if (!replaced)
      return;
    record("placement offset 3 yields caret and anchor 2",
           controller.birthReading.caret() == 2 && controller.birthReading.anchor() == 2);
    object = TextStoreAccess::object(*controller.fresh);
    checkOpening(controller, native, expected, 5, "W\n\xe6\x97\xa5\xf0\x9f\x98\x80", 2);
    UInt16 malformed = 0xd800;
    LOKA_VERIFY(TXNSetData(object, kTXNUnicodeTextData, &malformed, sizeof malformed, 0, kTXNEndOffset) == noErr);
    chunk(controller, *controller.fresh, 0, end, 4, TEXT_CHUNK_REFUSED_MALFORMED, 0, "");
    LOKA_VERIFY(document->replace(TextReplacement::Empty()) == POST_ACCEPTED);
    app.reconcileAtCompletion();
    checkOpening(controller, native, 0, 0, "", 0);
    for (unsigned i = 0; i < 2; ++i)
    {
      char raw[] = "\xef\xbb\xbf\rA\n\r\n\n\xe2\x80\xa8\xf0\x9f\x98\x80\r";
      char normalized[] = "\xef\xbb\xbf\nA\n\n\n\xe2\x80\xa8\xf0\x9f\x98\x80\n";
      UInt16 exact[] = {0xfeff, 13, 'A', 13, 13, 13, 0x2028, 0xd83d, 0xde00, 13};
      if (i)
      {
        raw[2] = normalized[2] = static_cast<char>(0xbe);
        exact[0] = 0xfffe;
        raw[1] = normalized[1] = static_cast<char>(0xbf);
      }
      failure = i ? NONE : SENTINEL;
      LOKA_VERIFY(document->replace(replacement(raw, sizeof(raw) - 1, TextPlacement::AtUtf8Offset(11)))
                  == POST_ACCEPTED);
      app.reconcileAtCompletion();
      failure = NONE;
      checkOpening(controller, native, exact, 10, normalized, 7);
      app.admitAndApplyWindows();
    }
    // Unique BMP units make truncation, swaps and repeated windows detectable.
    static UInt16 unique[32769];
    static char encoded[3 * 32769 + 1];
    for (unsigned i = 0; i < 32769; ++i)
    {
      const UInt16 u = unique[i] = static_cast<UInt16>(0x1000 + i);
      encoded[3 * i] = static_cast<char>(0xe0 | (u >> 12));
      encoded[3 * i + 1] = static_cast<char>(0x80 | ((u >> 6) & 63));
      encoded[3 * i + 2] = static_cast<char>(0x80 | (u & 63));
    }
    const TextReplacement large = replacement(encoded, sizeof(encoded) - 1);
    traceLarge = true;
    trace("before replace (success)");
    TextStoreRow *previous = controller.fresh;
    LOKA_VERIFY(document->replace(large) == POST_ACCEPTED);
    trace("after replace (success)");
    reconcileReplacement(app, *document);
    const bool born = controller.fresh && controller.fresh != previous;
    record("large replacement published",
           born && document->replaceReply()->get().kind() == Reply<TextReplacement>::GRANTED);
    if (born)
      STORE_VOID(checkOpening, checkOpening(controller, native, unique, 32769, encoded, 32769));
    traceLarge = false;
    failureMatrix(controller, app, *document, large);
  }
  void observeMlteNul()
  {
    Rect rect = {0, 0, 32, 32};
    TXNObject object = 0;
    TXNFrameID frame;
    Handle body = 0;
    UInt16 input[] = {'a', 0, 'b'};
    long size = -1;
    bool roundtrip = false;
    if (TXNNewObject(0,
                     0,
                     &rect,
                     kTXNDoNotInstallDragProcsMask,
                     kTXNTextEditStyleFrameType,
                     kTXNTextFile,
                     kTXNUnicodeEncoding,
                     &object,
                     &frame,
                     0)
        == noErr)
    {
      const OSStatus write = TXNSetData(object, kTXNUnicodeTextData, input, sizeof input, 0, kTXNEndOffset);
      if (TXNGetData(object, 0, kTXNEndOffset, &body) == noErr)
      {
        size = body ? GetHandleSize(body) : 0;
        roundtrip =
            write == noErr && size == static_cast<long>(sizeof input) && !std::memcmp(*body, input, sizeof input);
      }
    }
    std::fprintf(transcript, "INFO mlte nul roundtrip=%s size=%ld units=[", roundtrip ? "yes" : "no", size);
    if (body && size > 0)
    {
      HLock(body);
      const UInt16 *units = reinterpret_cast<const UInt16 *>(*body);
      for (long i = 0; i < size / static_cast<long>(sizeof(UInt16)); ++i)
        std::fprintf(transcript, "%s%04x", i ? "," : "", static_cast<unsigned>(units[i]));
      HUnlock(body);
    }
    std::fputs("]\r", transcript);
    if (body)
      DisposeHandle(body);
    if (object)
      TXNDeleteObject(object);
  }
  unsigned long initialBirthPaint(ToolboxWindow &window, WindowPtr caller, const char *label)
  {
    Controller controller(&window);
    const char body[] = "gamma";
    const TextReplacement value = replacement(body, sizeof body - 1);
    TextStoreSource source(value);
    TextStoreReading reading;
    TextStoreRow *row = 0;
    BirthPaintWitness witness(caller, label);
    const TextStoreBirth result = controller.createTextStore(source, 0, row, reading);
    const unsigned long painted =
        witness.check("initial birth restores port and device", "initial birth leaves caller pixels white");
    record("nonempty initial birth succeeded", result == TEXT_STORE_BORN && row);
    return painted;
  }

  void checkCaller(const char *label, CGrafPtr expected, GDHandle device)
  {
    CGrafPtr actual;
    GDHandle actualDevice;
    GetGWorld(&actual, &actualDevice);
    record(label, actual == expected && actualDevice == device);
    SetGWorld(expected, device);
  }
  void checkHidden()
  {
    WindowPeek window = reinterpret_cast<WindowPeek>(parkingWindow);
    record("parking window stays hidden with empty update region and no controls",
           !window->visible && EmptyRgn(window->updateRgn) && !window->controlList);
    record("parking window stays behind the front window", FrontWindow() != parkingWindow);
  }
  void unreadableWitness(ToolboxWindow &window)
  {
    failure = WITNESS_ERROR;
    Controller controller(&window);
    failure = NONE;
    const TextReplacement empty = TextReplacement::Empty();
    TextStoreSource source(empty);
    TextStoreReading reading;
    TextStoreRow *row = 0;
    const bool born = controller.createTextStore(source, 0, row, reading) == TEXT_STORE_BORN;
    record("unreadable witness advances revision mark",
           born && row && controller.readTextStore(*row, reading) && reading.changed());
  }
  void refusals(ToolboxWindow &window)
  {
    Controller controller(&window);
    const TextReplacement value = replacement("abc", 3);
    TextStoreSource source(value);
    TextStoreRow *row = 0;
    TextStoreReading reading;
    CGrafPtr original;
    GDHandle originalDevice;
    GetGWorld(&original, &originalDevice);
    Rect bounds = {0, 0, 16, 16};
    GWorldPtr caller = 0;
    const bool created = NewGWorld(&caller, 32, &bounds, 0, 0, 0) == noErr && caller;
    record("offscreen caller allocated", created);
    if (!created)
      return;
    SetGWorld(caller, 0);
    CGrafPtr expected;
    GDHandle device;
    GetGWorld(&expected, &device);
    ToolboxTextParking &parking = TextStoreAccess::parking(controller);
    const unsigned before = disposedWindows, allocations = allocatedWindows;
    failure = PARKING;
    record("null parking window refuses allocation without a row or disposal",
           controller.createTextStore(source, 0, row, reading) == TEXT_STORE_REFUSED_ALLOCATION && !row
               && !parking.window() && disposedWindows == before);
    checkCaller("creation refusal restores offscreen port and device", expected, device);
    failure = NONE;
    record("parking retry creates one hidden window",
           parking.ensure() == TEXT_STORE_BORN && parkingWindow && allocatedWindows == allocations + 1
               && parking.window() == parkingWindow);
    checkCaller("first ensure restores offscreen port and device", expected, device);
    record("repeated ensure reuses parking window",
           parking.ensure() == TEXT_STORE_BORN && allocatedWindows == allocations + 1);
    checkCaller("reuse restores offscreen port and device", expected, device);
    failure = OBJECT;
    TextStoreSource refused(value);
    record("native birth refused under offscreen caller",
           controller.createTextStore(refused, 0, row, reading) == TEXT_STORE_REFUSED_ALLOCATION && !row);
    checkCaller("refused birth restores offscreen port and device", expected, device);
    failure = NONE;
    TextStoreSource firstSource(value), secondSource(value);
    TextStoreRow *second = 0;
    const bool firstBorn = controller.createTextStore(firstSource, 0, row, reading) == TEXT_STORE_BORN;
    checkCaller("successful birth restores offscreen port and device", expected, device);
    const bool secondBorn = controller.createTextStore(secondSource, 0, second, reading) == TEXT_STORE_BORN;
    if (firstBorn && secondBorn && parkingWindow)
    {
      TXNObject first = TextStoreAccess::object(*row), survivor = TextStoreAccess::object(*second);
      record("two independent objects share the parking window",
             first != survivor && atWindow(first, parkingWindow, true) && atWindow(survivor, parkingWindow, true));
      checkHidden();
      EventRecord control = {};
      control.what = updateEvt;
      control.message = reinterpret_cast<unsigned long>(parkingWindow);
      const unsigned counted = parkingEvents;
      countParkingEvent(control);
      record("parking event counter counts its target", parkingEvents == counted + 1);
      parkingEvents = counted;
      view_probe::visibleDestination = window.window();
      view_probe::refusal = view_probe::ATTACH_WINDOW;
      record("visible prepare refusal rolls back", !TextStoreAccess::prepare(*row, window.window(), parking));
      view_probe::refusal = view_probe::ACCEPT;
      checkCaller("rollback restores offscreen port and device", expected, device);
      record("first shared object prepares", TextStoreAccess::prepare(*row, window.window(), parking));
      checkCaller("prepare restores offscreen port and device", expected, device);
      TextStoreAccess::park(*row, window.window(), parkingWindow);
      checkHidden();
      row->retire();
      const unsigned deleted = deletedObjects;
      controller.drainNativeRetirements();
      record("ordinary drain deletes one object and retains parking",
             deletedObjects == deleted + 1 && disposedWindows == before);
      checkCaller("drain restores offscreen port and device", expected, device);
      const UInt16 abc[] = {'a', 'b', 'c'};
      record("survivor retains its body and attaches to the view",
             nativeBody(survivor, abc, 3) && TextStoreAccess::prepare(*second, window.window(), parking)
                 && atWindow(survivor, window.window(), true));
      TextStoreAccess::park(*second, window.window(), parkingWindow);
      checkHidden();
    }
    else
      record("two independent objects share the parking window", false);
    controller.destroy();
    SetGWorld(original, originalDevice);
    DisposeGWorld(caller);
  }
  void exitOrder(ToolboxWindow &window, bool explicitDestroy)
  {
    Controller controller(&window);
    TextStoreSource source(TextReplacement::Empty());
    TextStoreReading reading;
    TextStoreRow *row = 0;
    record(explicitDestroy ? "destroy exit birth" : "destructor exit birth",
           controller.createTextStore(source, 0, row, reading) == TEXT_STORE_BORN);
    if (row)
      row->retire();
    TextStoreSource liveSource(TextReplacement::Empty());
    record("exit has a live and a retired store",
           controller.createTextStore(liveSource, 0, row, reading) == TEXT_STORE_BORN
               && controller.hasRetiredTextStores());
    deletedObjects = disposedWindows = 0;
    NativeNodeContext editorContext;
    ToolboxUnicodeEditorLedger::Prepared prepared(&editorContext);
    if (prepared.resource()
        && controller.unicodeEditors_.install(
            prepared.resource(), &window, loka::core::Frame(0, 0, 32, 32), ToolboxUnicodeEditorOptions()))
    {
      controller.unicodeEditors_.link(prepared.release());
      controller.unicodeEditors_.retire(controller.unicodeEditors_.take(&editorContext));
    }
    record("legacy retirement queued before exit", controller.unicodeEditors_.hasPending());
    exitEditors = &controller.unicodeEditors_;
    if (explicitDestroy)
    {
      controller.destroy();
      controller.destroy();
      record("repeated destroy disposes parking exactly once", disposedWindows == 1);
    }
  }
} // namespace
void loka::toolbox::testing::beforeBirthImport(const FSSpec *spec,
                                               WindowRef window,
                                               const Rect &rect,
                                               TXNFrameOptions options,
                                               TXNFrameType type,
                                               TXNFileType fileType,
                                               TXNPermanentTextEncodingType encoding,
                                               TXNObjectRefcon ref)
{
  if (!activeWitness)
    return;
  std::fprintf(transcript,
               "INFO birth import spec=%p window=%p flags=%lx type=%lu file=%08lx encoding=%lu ref=%p failure=%d",
               (const void *)spec,
               (void *)window,
               (unsigned long)options,
               (unsigned long)type,
               (unsigned long)fileType,
               (unsigned long)encoding,
               ref,
               int(failure));
  printRect("frame", rect);
  std::fputs("\r", transcript);
  activeWitness->nativeEntry();
}

void loka::toolbox::testing::afterBirthImport(OSStatus status)
{
  if (activeWitness)
  {
    viewInfo("birth TXNNewObject returned status=%ld", static_cast<long>(status));
    activeWitness->nativeReturn();
  }
}

void loka::toolbox::testing::observeBirthWrite(const void *bytes, long count)
{
  if (!activeWitness)
    return;
  std::fprintf(transcript, "INFO birth FSWrite bytes=%ld hex=", count);
  const unsigned char *p = static_cast<const unsigned char *>(bytes);
  for (long i = 0; i < count && i < 32; ++i)
    std::fprintf(transcript, "%02x", p[i]);
  std::fputs("\r", transcript);
}

int main()
{
  InitGraf(&qd.thePort);
  InitFonts();
  InitWindows();
  InitMenus();
  TEInit();
  InitDialogs(0);
  loka::toolbox::RequireUnicodeSystem();
  transcript = std::fopen("STORE.TXT", "wb");
  if (!transcript)
    return 1;
  std::setvbuf(transcript, 0, _IONBF, 0);
  const bool interactiveIME = selectKotoeriLeg();
  if (interactiveIME)
  {
    // The system adds its input menus only to a menu bar that has a menu; the operator selects kana there.
    const unsigned char appleTitle[] = {1, 0x14};
    MenuHandle apple = NewMenu(1, appleTitle);
    if (apple)
      InsertMenu(apple, 0);
    DrawMenuBar();
  }
  loka::toolbox::UnicodeText::Session session;
  loka::toolbox::ArmOutOfMemoryReserve();
  InitCursor();
  ToolboxPlatformContext platform;
  ToolboxWindow window(&platform, WindowProps().title("MLTE text store").frame(60, 60, 410, 160));
  window.open();
  record("window opened", window.window() != 0);
  TXNFeatureBits flags = 0;
  const unsigned long version = TXNVersionInformation(&flags);
  char label[80];
  std::sprintf(label, "Textension version 0x%08lx", version);
  record(label, TextensionAdmitsTextStore(version, true));
  // The three facts the document view door compares; a hardware run reads its own row from this line.
  long system = 0;
  const OSErr gestalt = Gestalt(gestaltSystemVersion, &system);
  std::fprintf(transcript,
               "INFO view qualification system=0x%04lx gestalt=%d textension=0x%08lx features=0x%08lx\r",
               static_cast<unsigned long>(system),
               static_cast<int>(gestalt),
               version,
               static_cast<unsigned long>(flags));
  if (window.window())
  {
    SetPort(window.window());
    initialBirthPaint(window, window.window(), "rail-initial");
    Rect bounds = {60, 60, 240, 440};
    const unsigned char title[] = "\011Birth ink";
    WindowPtr caller = NewCWindow(0, &bounds, title, true, documentProc, (WindowPtr)-1L, false, 0);
    record("color caller opened", caller != 0);
    if (caller)
    {
      const unsigned long initialInk = initialBirthPaint(window, caller, "initial");
      HideWindow(caller);
      SetPort(window.window());
      exercise(window, platform, caller, initialInk);
      SetPort(window.window());
      MoveWindow(caller, 490, 60, false);
      ShowWindow(caller);
      SelectWindow(window.window());
      documentView(platform, caller, interactiveIME);
      SetPort(window.window());
      DisposeWindow(caller);
    }
    observeMlteNul();
    unreadableWitness(window);
    refusals(window);
    exitOrder(window, true);
    record("destroy reached bucket witness", exitEditors == 0);
    exitOrder(window, false);
    record("destructor reached bucket witness", exitEditors == 0);
  }
  record("zero update or activate events targeted parking", parkingEvents == 0);
  std::sprintf(label, "TEXT-STORE DONE pass=%u fail=%u", passes, failures);
  std::fprintf(transcript, "%s\r", label);
  std::fclose(transcript);
  if (window.window())
  {
    EventRecord event;
    do
    {
      nextVehicleEvent(everyEvent, &event, 1, 0);
      if (TXNTSMCheck(0, &event))
        continue;
      if (event.what == updateEvt)
      {
        BeginUpdate(window.window());
        SetPort(window.window());
        MoveTo(12, 30);
        DrawText(label, 0, static_cast<short>(std::strlen(label)));
        EndUpdate(window.window());
      }
      if (event.what == mouseDown)
        break;
    } while (true);
  }
  return failures ? 1 : 0;
}
