#include "Hooks.hpp"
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
#include <MacMemory.h>
#include <Fonts.h>
#include <Menus.h>
#include <Dialogs.h>
#include <cstring>
#include <cstdio>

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
} // namespace
void loka::toolbox::testing::trace(const char *step)
{
  if (traceLarge)
  {
    std::fprintf(transcript, "TRACE %s ticks=%lu\r", step, static_cast<unsigned long>(TickCount()));
    std::fflush(transcript);
  }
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
  /** Samples only the cleared window strip, before the vehicle draws its status. */
  class BirthPaintWitness
  {
  public:
    explicit BirthPaintWitness(WindowPtr window)
    {
      SetPort(window);
      GetGWorld(&this->port_, &this->device_);
      SetRect(&this->strip_, 0, 0, window->portRect.right, 32);
      BackColor(whiteColor);
      EraseRect(&this->strip_);
    }
    void check(const char *restoreLabel, const char *paintLabel) const
    {
      CGrafPtr port;
      GDHandle device;
      GetGWorld(&port, &device);
      record(restoreLabel, port == this->port_ && device == this->device_);
      SetGWorld(this->port_, this->device_);
      unsigned long painted = 0;
      for (short y = 0; y < this->strip_.bottom; ++y)
        for (short x = 0; x < this->strip_.right; ++x)
        {
          RGBColor pixel;
          GetCPixel(x, y, &pixel);
          if (pixel.red != 0xffff || pixel.green != 0xffff || pixel.blue != 0xffff)
            ++painted;
        }
      record(paintLabel, painted == 0);
    }

  private:
    CGrafPtr port_;
    GDHandle device_;
    Rect strip_;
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
    virtual TextStoreBirth
    createTextStore(TextStoreSource &source, TextStoreRow *old, TextStoreRow *&out, TextStoreReading &reading)
    {
      beginBirth();
      if (checkOldMark && old)
      {
        // The kernel has read the old row before entering create. Exercise its
        // change latch at the rail door, then consume it before the kernel reread.
        unsigned long n = STORE_RESULT(TXNGetChangeCount, TXNGetChangeCount(TextStoreAccess::object(*old)));
        TextStoreAccess::entry(*old, n + 1);
        TextStoreAccess::entry(*old, n);
      }
      const unsigned failuresBefore = failures;
      samplingBirth = traceLarge;
      trace("before createTextStore");
      const unsigned long start = TickCount();
      const TextStoreBirth result = ToolboxScenePlatformController::createTextStore(source, old, out, reading);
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
    const bool ok =
        STORE_RESULT(TXNGetData, TXNGetData(object, 0, kTXNEndOffset, &data)) == noErr
        && STORE_RESULT(TXNDataSize, TXNDataSize(object)) == 2 * count
        && (data ? STORE_RESULT(GetHandleSize, GetHandleSize(data)) == static_cast<long>(2 * count) : count == 0)
        && (!count || !std::memcmp(*data, units, 2 * count));
    if (data)
      STORE_VOID(DisposeHandle, DisposeHandle(data));
    return ok;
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
    record("MLTE attached to offscreen port",
           STORE_RESULT(TXNIsObjectAttachedToWindow, TXNIsObjectAttachedToWindow(object)));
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
  void exercise(ToolboxWindow &native, ToolboxPlatformContext &platform)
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
    const unsigned long n = TXNGetChangeCount(object);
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
    BirthPaintWitness witness(native.window());
    app.reconcileAtCompletion();
    witness.check("replacement birth restores port and device", "replacement birth leaves caller pixels white");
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
  void initialBirthPaint(ToolboxWindow &window)
  {
    Controller controller(&window);
    const char body[] = "WWWW gamma";
    const TextReplacement value = replacement(body, sizeof body - 1);
    TextStoreSource source(value);
    TextStoreReading reading;
    TextStoreRow *row = 0;
    BirthPaintWitness witness(window.window());
    const TextStoreBirth result = controller.createTextStore(source, 0, row, reading);
    witness.check("initial birth restores port and device", "initial birth leaves caller pixels white");
    record("nonempty initial birth succeeded", result == TEXT_STORE_BORN && row);
  }

  void refusals(ToolboxWindow &window)
  {
    Controller controller(&window);
    const TextReplacement value = replacement("abc", 3);
    TextStoreSource source(value);
    TextStoreRow *row = 0;
    TextStoreReading reading;
    failure = PARKING;
    record("parking refusal",
           controller.createTextStore(source, 0, row, reading) == TEXT_STORE_REFUSED_UNSUPPORTED && !row);
    failure = NONE;
  }
  void exitOrder(ToolboxWindow &window, bool explicitDestroy)
  {
    Controller controller(&window);
    TextStoreSource source(TextReplacement::Empty());
    TextStoreReading reading;
    TextStoreRow *row = 0;
    record(explicitDestroy ? "destroy exit birth" : "destructor exit birth",
           controller.createTextStore(source, 0, row, reading) == TEXT_STORE_BORN);
    deletedObjects = disposedWorlds = 0;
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
      controller.destroy();
  }
} // namespace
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
  if (window.window())
  {
    SetPort(window.window());
    initialBirthPaint(window);
    exercise(window, platform);
    observeMlteNul();
    refusals(window);
    exitOrder(window, true);
    record("destroy reached bucket witness", exitEditors == 0);
    exitOrder(window, false);
    record("destructor reached bucket witness", exitEditors == 0);
  }
  std::sprintf(label, "TEXT-STORE DONE pass=%u fail=%u", passes, failures);
  std::fprintf(transcript, "%s\r", label);
  std::fclose(transcript);
  if (window.window())
  {
    EventRecord event;
    do
    {
      WaitNextEvent(everyEvent, &event, 1, 0);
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
