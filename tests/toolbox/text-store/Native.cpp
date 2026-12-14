// Compile the production row and parking with vehicle-local native call interception.
// The shipping Unicode core calls the native routines without these hooks.
#include "Hooks.hpp"
#include "ViewProbe.hpp"
#include "text/ToolboxTextParking.hpp"
#include "ToolboxUnicodeEditorLedger.hpp"
#include "app/text/TextStoreSource.hpp"
#include <MacMemory.h>
#include <Script.h>
#include <CodeFragments.h>
#include <climits>
#include <cstring>
#ifndef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
#include <Folders.h>
#endif
#include <cstdio>
using namespace loka::toolbox::testing;
namespace
{
  OSStatus unreadableCount(TXNObject, UInt32, ItemCount *)
  {
    return paramErr;
  }
  OSErr observeWitnessLookup(OSErr status, Ptr *address)
  {
    if (status == noErr && failure == WITNESS_ERROR)
      *address = reinterpret_cast<Ptr>(&unreadableCount);
    return status;
  }
} // namespace
#define FindSymbol(connection, symbol, address, kind)                                                                  \
  observeWitnessLookup(FindSymbol(connection, symbol, address, kind), address)
#include "text/ToolboxEditWitness.cpp"
#undef FindSymbol
namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      Failure failure = NONE;
      unsigned createdObjects = 0;
      unsigned deletedObjects = 0, disposedWindows = 0, allocatedWindows = 0;
      WindowPtr parkingWindow = 0;
      ToolboxUnicodeEditorLedger *exitEditors = 0;
      void bucketDrain()
      {
        if (exitEditors)
        {
          record("first handle bucket follows store deletion and parking window disposal",
                 deletedObjects == 2 && disposedWindows == 1);
          exitEditors = 0;
        }
      }
    } // namespace testing
  } // namespace toolbox
} // namespace loka
namespace
{
  void deleteObject(TXNObject object)
  {
    GrafPtr current;
    GetPort(&current);
    record("store deletion runs with the parking window current", parkingWindow && current == parkingWindow);
    if (exitEditors)
      record("legacy MLTE retirement drained before store deletion", !exitEditors->hasPending());
    STORE_VOID(TXNDeleteObject, TXNDeleteObject(object));
    ++deletedObjects;
  }
  inline WindowPtr refusedParking()
  {
    // Leave another port current so a restore that only runs after a successful creation is visible.
    CGrafPtr desktop;
    GetCWMgrPort(&desktop);
    SetGWorld(desktop, GetMainDevice());
    return 0;
  }
  inline WindowPtr allocated(Boolean visible, WindowPtr behind, WindowPtr window)
  {
    record("parking window is created hidden at the rear", !visible && !behind);
    if (window)
    {
      ++allocatedWindows;
      parkingWindow = window;
    }
    return window;
  }
  inline void disposeParking(WindowPtr window)
  {
    if (!parkingWindow || window != parkingWindow)
    {
      record("dispose targets the live parking window", false);
      return;
    }
    if (exitEditors)
      record("all store objects deleted before parking window disposal", deletedObjects == 2 && !disposedWindows);
    sampleParkingEvents();
    ++disposedWindows;
    parkingWindow = 0;
    DisposeWindow(window);
  }
  // Supply a small signed allocation limit only for the capacity refusal pin.
  const unsigned long nativeByteLimit = LONG_MAX;
} // namespace
#define NewCWindow(a, b, c, d, e, f, g, h)                                                                             \
  (failure == PARKING ? refusedParking() : allocated(d, f, NewCWindow(a, b, c, d, e, f, g, h)))
#define DisposeWindow disposeParking
#include "text/ToolboxTextParking.cpp"
#undef NewCWindow
#undef DisposeWindow
namespace
{
  enum Phase
  {
    START,
    CLOSED,
    IMPORTED,
    REMOVED,
    CONTROLLED
  };
  Phase phase;
  unsigned candidates, deletes, diagnostics;
  bool closeFailed;
  unsigned disposedAtImport;
  int noteDiagnostic(const char *message, std::FILE *stream)
  {
    ++diagnostics;
    return std::fputs(message, stream);
  }
  short realVolume;
  SInt32 realDirectory;
  FSSpec owned, sentinel, sentinelDirectory;
  bool created, hasSentinel, ownsDirectory;
  const short volumeToken = 12345;
  // A previous crash may legitimately occupy any production candidate. Give the
  // sentinel its own real directory below Temporary Items and remove it after the check.
  OSErr isolateSentinel()
  {
    for (unsigned attempt = 0; attempt < 8; ++attempt)
    {
      unsigned char name[32];
      name[0] = static_cast<unsigned char>(std::sprintf(
          reinterpret_cast<char *>(name + 1), "Loka Test %08lx %u", static_cast<unsigned long>(TickCount()), attempt));
      OSErr err = STORE_RESULT(FSMakeFSSpec, FSMakeFSSpec(realVolume, realDirectory, name, &sentinelDirectory));
      if (err != noErr && err != fnfErr)
        return err;
      SInt32 child;
      err = STORE_RESULT(FSpDirCreate, FSpDirCreate(&sentinelDirectory, smSystemScript, &child));
      if (err == dupFNErr)
        continue;
      if (err == noErr)
      {
        ownsDirectory = true;
        realDirectory = child;
      }
      return err;
    }
    return dupFNErr;
  }
  OSErr folder(short volume, OSType kind, Boolean create, short *out, SInt32 *dir)
  {
    record("system Temporary Items requested", volume == -32768 && kind == kTemporaryFolderType && create);
    if (failure == FOLDER)
      return paramErr;
    OSErr err = STORE_RESULT(FindFolder, FindFolder(volume, kind, create, &realVolume, &realDirectory));
    if (err == noErr && failure == SENTINEL)
      err = isolateSentinel();
    *out = volumeToken;
    *dir = realDirectory;
    return err;
  }
  OSErr makeSpec(short volume, SInt32 dir, ConstStringPtr name, FSSpec *spec)
  {
    record("uses located volume and directory", volume == volumeToken && dir == realDirectory);
    if (volume != volumeToken || dir != realDirectory || failure == SPEC)
      return paramErr;
    return STORE_RESULT(FSMakeFSSpec, FSMakeFSSpec(realVolume, dir, name, spec));
  }
  OSErr createFile(FSSpec *spec, OSType creator, OSType type, ScriptCode script)
  {
    ++candidates;
    record("candidates tried in order", spec->name[0] == 15 && spec->name[15] == '0' + candidates);
    if (failure == OCCUPIED)
      return dupFNErr;
    if (failure == LOCKED)
      return vLckdErr;
    if (failure == SENTINEL && candidates == 1)
    {
      // Seed only a free name. An unrelated file is never a test fixture.
      if (STORE_RESULT(FSpCreate, FSpCreate(spec, creator, type, script)) == noErr)
      {
        sentinel = *spec;
        hasSentinel = true;
        short fork;
        SInt32 count = 4;
        bool opened = STORE_RESULT(FSpOpenDF, FSpOpenDF(spec, fsWrPerm, &fork)) == noErr;
        record("sentinel written",
               opened && STORE_RESULT(FSWrite, FSWrite(fork, &count, "keep")) == noErr && count == 4);
        if (opened)
          record("sentinel closed", STORE_RESULT(FSClose, FSClose(fork)) == noErr);
      }
    }
    OSErr err = STORE_RESULT(FSpCreate, FSpCreate(spec, creator, type, script));
    if (err == noErr)
    {
      owned = *spec;
      created = true;
    }
    return err;
  }
  OSErr writeFork(short fork, SInt32 *count, const void *bytes)
  {
    if (failure == WRITE_FULL)
      return dskFulErr;
    if (failure == SHORT_ODD || failure == SHORT_EVEN)
    {
      // Report a short transfer after a full physical write, so import cannot mask the count check.
      OSErr err = STORE_RESULT(FSWrite, FSWrite(fork, count, bytes));
      *count -= failure == SHORT_ODD ? 1 : 2;
      return err;
    }
    OSErr err = STORE_RESULT(FSWrite, FSWrite(fork, count, bytes));
    if (err == noErr)
      observeBirthWrite(bytes, *count);
    return err;
  }
  OSErr closeFork(short fork)
  {
    if ((failure == CLOSE_FORK || failure == CLOSE_FULL) && !closeFailed)
    {
      closeFailed = true;
      return failure == CLOSE_FULL ? static_cast<OSErr>(dskFulErr) : static_cast<OSErr>(paramErr);
    }
    phase = CLOSED;
    return STORE_RESULT(FSClose, FSClose(fork));
  }
  OSStatus newObject(const FSSpec *spec,
                     WindowRef window,
                     Rect *rect,
                     TXNFrameOptions options,
                     TXNFrameType type,
                     TXNFileType fileType,
                     TXNPermanentTextEncodingType encoding,
                     TXNObject *object,
                     TXNFrameID *frame,
                     TXNObjectRefcon ref)
  {
    if (spec)
    {
      CGrafPtr current;
      GDHandle device;
      GetGWorld(&current, &device);
      record("file birth runs with the parking WINDOW as current port",
             parkingWindow && current == reinterpret_cast<CGrafPtr>(parkingWindow) && device == GetMainDevice()
                 && !window && rect && !EmptyRect(rect));
      if (!parkingWindow || !rect)
        return paramErr; // Report the old allocation shape before MLTE can dereference a non-window.
    }
    if (spec)
      record("failed close prevents import", failure != CLOSE_FORK && failure != CLOSE_FULL);
    disposedAtImport = deletedObjects;
    if (spec)
      record("fork closed before Unicode import", phase == CLOSED && fileType == kTXNUnicodeTextFile);
    if (failure == OBJECT || (failure == FILE_OBJECT && spec))
      return memFullErr;
    beforeBirthImport(spec, window, *rect, options, type, fileType, encoding, ref);
    OSStatus err = STORE_RESULT(
        TXNNewObject, TXNNewObject(spec, window, rect, options, type, fileType, encoding, object, frame, ref));
    afterBirthImport(err);
    if (err == noErr)
      layoutInfo("after import", *object);
    if (*object)
      ++createdObjects;
    if (spec)
      phase = IMPORTED;
    return err;
  }
  OSErr removeFile(FSSpec *spec)
  {
    ++deletes;
    if ((failure == BUSY_ONCE || failure == BUSY_ALWAYS) && deletes == 2)
      record("candidate disposed before retry", deletedObjects == disposedAtImport + 1);
    if (hasSentinel && spec->vRefNum == sentinel.vRefNum && spec->parID == sentinel.parID
        && spec->name[0] == sentinel.name[0] && !std::memcmp(spec->name, sentinel.name, sentinel.name[0] + 1))
      return STORE_RESULT(FSpDelete,
                          FSpDelete(spec)); // Only the fixture-owned sentinel may be harmed by the collision mutant.
    // Guard real foreign files even in a deliberately destructive mutant.
    if (!created || spec->vRefNum != owned.vRefNum || spec->parID != owned.parID || spec->name[0] != owned.name[0]
        || std::memcmp(spec->name, owned.name, owned.name[0] + 1))
    {
      record("never deletes occupied candidate", false);
      return permErr;
    }
    if (failure == BUSY_ALWAYS || (failure == BUSY_ONCE && deletes == 1))
      return fBsyErr;
    OSErr err = STORE_RESULT(FSpDelete, FSpDelete(spec));
    phase = REMOVED;
    return err;
  }
  OSStatus controls(TXNObject object, Boolean clear, ItemCount count, TXNControlTag *tag, TXNControlData *data)
  {
    record("delete before bottom-line controls", phase == START || phase == REMOVED);
    phase = CONTROLLED;
    return STORE_RESULT(TXNSetTXNObjectControls, TXNSetTXNObjectControls(object, clear, count, tag, data));
  }
  OSStatus getData(TXNObject object, TXNOffset begin, TXNOffset end, Handle *out)
  {
    if (failure == CHUNK || (failure == READ_BACK && phase == REMOVED)
        || (failure == TWO_UNIT_WINDOW && end - begin > 2))
      return memFullErr;
    OSStatus err = STORE_RESULT(TXNGetData, TXNGetData(object, begin, end, out));
    if (failure == CONTENT && phase == REMOVED && !err && *out && STORE_RESULT(GetHandleSize, GetHandleSize(*out)))
      (**out)[0] ^= 1;
    return err;
  }
  inline OSStatus observedBirthAttach(TXNObject object, OSStatus status)
  {
    if (status == noErr)
    {
      Boolean attached = false;
      record("birth attached to the named parking window",
             parkingWindow && TXNIsObjectAttachedToSpecificWindow(object, parkingWindow, &attached) == noErr
                 && attached);
      layoutInfo("after parking attach", object);
    }
    return status;
  }
  ByteCount dataSize(TXNObject object)
  {
    ByteCount bytes = STORE_RESULT(TXNDataSize, TXNDataSize(object));
    return bytes + (phase == REMOVED ? (failure == SIZE_ODD ? 1 : failure == SIZE_EVEN ? 2 : 0) : 0);
  }
} // namespace

void loka::toolbox::testing::beginBirth()
{
  candidates = deletes = diagnostics = 0;
  closeFailed = false;
  created = hasSentinel = ownsDirectory = false;
  phase = START;
}
void loka::toolbox::testing::checkBirthFiles(loka::app::scene::TextStoreBirth result)
{
  record("one anonymous diagnostic for persistent residue", diagnostics == (failure == BUSY_ALWAYS ? 1u : 0u));
  if (result == loka::app::scene::TEXT_STORE_REFUSED_NOT_REPRESENTABLE
      || result == loka::app::scene::TEXT_STORE_REFUSED_CAPACITY)
    record("input refused before disk staging", !candidates);
  if (failure == OCCUPIED)
    record("eight occupied candidates", candidates == 8 && !deletes);
  if (failure == BUSY_ONCE || failure == BUSY_ALWAYS)
    record("busy delete attempted twice", deletes == 2);
  if (created)
  {
    FSSpec check;
    OSErr err = STORE_RESULT(FSMakeFSSpec, FSMakeFSSpec(owned.vRefNum, owned.parID, owned.name, &check));
    record("owned candidate residue matches diagnosed failure",
           (failure == BUSY_ALWAYS ? err == noErr : err == fnfErr));
    if (err == noErr)
      record("remove test residue", STORE_RESULT(FSpDelete, FSpDelete(&owned)) == noErr);
  }
  if (failure == SENTINEL)
  {
    short fork;
    const bool opened = hasSentinel && STORE_RESULT(FSpOpenDF, FSpOpenDF(&sentinel, fsRdPerm, &fork)) == noErr;
    char contents[4];
    SInt32 count = sizeof contents, size = 0;
    record("occupied first candidate survives with original bytes",
           opened && STORE_RESULT(GetEOF, GetEOF(fork, &size)) == noErr && size == count
               && STORE_RESULT(FSRead, FSRead(fork, &count, contents)) == noErr && count == 4
               && !std::memcmp(contents, "keep", 4));
    if (opened)
      STORE_RESULT(FSClose, FSClose(fork));
    if (hasSentinel)
      STORE_RESULT(FSpDelete, FSpDelete(&sentinel));
    if (ownsDirectory)
      record("sentinel directory removed", STORE_RESULT(FSpDelete, FSpDelete(&sentinelDirectory)) == noErr);
  }
}

#define fputs noteDiagnostic
#define FindFolder folder
#define FSMakeFSSpec makeSpec
#define FSpCreate createFile
#define FSpOpenDF(a, b, c)                                                                                             \
  (failure == OPEN_FORK ? static_cast<OSErr>(paramErr) : STORE_RESULT(FSpOpenDF, FSpOpenDF(a, b, c)))
#define FSWrite writeFork
#define FSClose(f) ::closeFork(f)
#define FSpDelete removeFile
#define TXNNewObject newObject
#define TXNSetData(a, b, c, d, e, f)                                                                                   \
  (record("zero birth data installs", false), STORE_RESULT(TXNSetData, TXNSetData(a, b, c, d, e, f)))
#define TXNSetTXNObjectControls controls
#define attachToWindow(object, destination)                                                                            \
  (record("bottom-line before attach", phase == CONTROLLED),                                                           \
   failure == ATTACH ? static_cast<OSStatus>(paramErr)                                                                 \
                     : observedBirthAttach(object, attachToWindow(object, destination)))
#define TXNDataSize dataSize
#define TXNGetData getData
#define TXNDeleteObject deleteObject
#define TXNVersionInformation(flags) STORE_RESULT(TXNVersionInformation, TXNVersionInformation(flags))
#define TXNSetSelection(obj, start, end) STORE_RESULT(TXNSetSelection, TXNSetSelection(obj, start, end))
#define TXNGetSelection(obj, start, end) STORE_VOID(TXNGetSelection, TXNGetSelection(obj, start, end))
#define GetHandleSize(h) STORE_RESULT(GetHandleSize, GetHandleSize(h))
#define DisposeHandle(h) STORE_VOID(DisposeHandle, DisposeHandle(h))
#undef LONG_MAX
#define LONG_MAX (failure == CAPACITY ? 4UL : nativeByteLimit)
#include "text/ToolboxTextStore.cpp"
#include "text/ToolboxTextStoreReading.cpp"
