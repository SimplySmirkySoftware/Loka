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
} // namespace
void loka::toolbox::testing::record(const char *label, bool pass)
{
  if (pass)
    ++passes;
  else
    ++failures;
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
      const TextStoreBirth result = ToolboxScenePlatformController::createTextStore(source, old, out, reading);
      if (result == TEXT_STORE_BORN)
      {
        this->birthReading = reading;
        this->fresh = out;
      }
      return result;
    }
    virtual bool readTextStore(TextStoreRow &row, TextStoreReading &out)
    {
      const bool ok = ToolboxScenePlatformController::readTextStore(row, out);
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
    const char body[] = "a\r\n\xe6\x97\xa5\xf0\x9f\x98\x80";
    const TextReplacement value = replacement(body, sizeof(body) - 1);
    loka::app::testing::checkTextStoreConformance(controller, app, *document, *old, value, 5, 5);
    TextStoreRow &row = *controller.fresh;
    record("one retired row awaits admission", controller.hasRetiredTextStores() && app.hasPendingWindowAdmission());
    unsigned deleted = deletedObjects;
    app.admitAndApplyWindows();
    record("admission drains one object", deletedObjects == deleted + 1 && !controller.hasRetiredTextStores());
    TXNObject object = TextStoreAccess::object(row);
    record("MLTE attached to offscreen port", TXNIsObjectAttachedToWindow(object));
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
    app.reconcileAtCompletion();
    const bool replaced = posted && document->replaceReply()->get().kind() == Reply<TextReplacement>::CLAMPED
                          && controller.fresh && controller.fresh != &row;
    record("replacement landed with clamped placement on independent row", replaced);
    if (!replaced)
      return;
    record("placement offset 3 yields caret and anchor 2",
           controller.birthReading.caret() == 2 && controller.birthReading.anchor() == 2);
    object = TextStoreAccess::object(*controller.fresh);
    const bool hadBody = TXNDataSize(object) == 5 * sizeof(UInt16);
    TXNUndo(object);
    Handle afterUndo = 0;
    const OSStatus status = TXNGetData(object, 0, kTXNEndOffset, &afterUndo);
    record("first undo after replacement empties body",
           hadBody && status == noErr && (!afterUndo || GetHandleSize(afterUndo) == 0));
    if (afterUndo)
      DisposeHandle(afterUndo);
    UInt16 malformed = 0xd800;
    LOKA_VERIFY(TXNSetData(object, kTXNUnicodeTextData, &malformed, sizeof malformed, 0, kTXNEndOffset) == noErr);
    chunk(controller, *controller.fresh, 0, end, 4, TEXT_CHUNK_REFUSED_MALFORMED, 0, "");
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
  void refusals(ToolboxWindow &window)
  {
    Controller controller(&window);
    const TextReplacement value = replacement("abc", 3);
    const Failure failuresToInject[] = {PARKING, OBJECT, DATA, ATTACH, CAPACITY, NONE};
    const TextStoreBirth expected[] = {TEXT_STORE_REFUSED_UNSUPPORTED,
                                       TEXT_STORE_REFUSED_ALLOCATION,
                                       TEXT_STORE_REFUSED_ALLOCATION,
                                       TEXT_STORE_REFUSED_UNSUPPORTED,
                                       TEXT_STORE_REFUSED_CAPACITY,
                                       TEXT_STORE_REFUSED_NOT_REPRESENTABLE};
    const char *names[] = {
        "parking refusal", "object refusal", "data refusal", "attach refusal", "capacity refusal", "NUL refusal"};
    TextStoreRow *old = 0;
    TextStoreReading oldReading;
    for (unsigned i = 0; i < sizeof expected / sizeof *expected; ++i)
    {
      if (i == 1)
      {
        failure = NONE;
        TextStoreSource seed(value);
        record("birth before refused replacements",
               controller.createTextStore(seed, 0, old, oldReading) == TEXT_STORE_BORN);
        if (!old)
          return;
        const unsigned long n = TXNGetChangeCount(TextStoreAccess::object(*old));
        TextStoreAccess::entry(*old, n + 1);
        TextStoreAccess::entry(*old, n);
      }
      failure = failuresToInject[i];
      TextStoreSource source(failure == NONE ? replacement("a\0b", 3) : value);
      TextStoreRow *fresh = old;
      TextStoreReading reading;
      unsigned before = deletedObjects;
      record(names[i],
             controller.createTextStore(source, old, fresh, reading) == expected[i] && !fresh
                 && !controller.hasRetiredTextStores()
                 && deletedObjects == before + (failure == DATA || failure == ATTACH ? 1 : 0));
    }
    failure = NONE;
    TXNActionKey action;
    record("refused replacements preserve old selection, undo and mark",
           old && TXNCanUndo(TextStoreAccess::object(*old), &action) && controller.peekTextStore(*old)
               && controller.readTextStore(*old, oldReading) && oldReading.changed() && oldReading.caret() == 3
               && oldReading.anchor() == 3);
    if (old)
      chunk(controller, *old, 0, kTextNativeEnd, 4, TEXT_CHUNK_PROGRESS, 3, "abc");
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
  record(label, TextensionAdmitsTextStore(version));
  if (window.window())
  {
    SetPort(window.window());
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
