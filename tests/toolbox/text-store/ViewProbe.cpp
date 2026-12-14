// Vehicle-only allocation trap probes from the P43R/P43S qualification trials.
#include "ViewProbe.hpp"
#include "Hooks.hpp"
#include <MacMemory.h>
#include <OSUtils.h>
#include <LowMem.h>
#ifndef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
#include <Patches.h>
typedef UniversalProcPtr TrapAddress;
#else
typedef ProcPtr TrapAddress;
#endif
#include <cstring>
#include <cstdio>
using loka::toolbox::testing::record;
namespace
{
  enum
  {
    NH,
    NP,
    SH,
    SP,
    RH,
    EH,
    OSDispatch,
    NewRgnSlot,
    TempSelector,
    nCounters
  };
  static const UInt16 traps[] = {0xa122, 0xa11e, 0xa024, 0xa020, 0xa027, 0xa166, 0xa88f, 0xa8d8};
  static TrapAddress previous[8];
  static UInt16 stub[8][64] __attribute__((aligned(4)));
  static volatile UInt32 hits[nCounters];
  static int firstInstalled, installed;
  static TrapType kind(int i)
  {
    return i < OSDispatch ? kOSTrapType : kToolboxTrapType;
  }
  static void unpatch()
  {
    while (installed)
    {
      --installed;
      int i = firstInstalled + installed;
      NSetTrapAddress(previous[i], traps[i], kind(i));
    }
  }
  // Negative budget counts only. Zero denies every subsequent eligible entry.
  // Nested allocations consume budget in trap-entry order, as in Q's vectors.
  static volatile SInt32 budget = -1;
  static volatile UInt32 denied[nCounters];
  static void absolute(UInt16 *&p, UInt16 opcode, const volatile void *address)
  {
    *p++ = opcode;
    UInt32 operand = (UInt32)address;
    memcpy(p, &operand, 4);
    p += 2;
  }
  static void branchTo(UInt16 *branch, UInt16 *target)
  {
    *branch |= (UInt8)(2 * (target - branch - 1));
  }
  static bool install(int first = 0, int count = 8)
  {
    firstInstalled = first;
    for (int i = first; i < first + count; ++i)
    {
      previous[i] = NGetTrapAddress(traps[i], kind(i));
      if (!previous[i])
        return false;
      UInt16 *p = stub[i], *other = NULL, *armed = NULL;
      *p++ = 0x42e7;                 // save CCR
      absolute(p, 0x52b9, &hits[i]); // addq.l #1
      if (i == OSDispatch)
      {
        *p++ = 0x0c6f;
        *p++ = 0x001d;
        *p++ = 6; // cmpi.w #selector,6(sp)
        other = p;
        *p++ = 0x6600; // bne.s chain
        absolute(p, 0x52b9, &hits[TempSelector]);
      }
      if (i == NH || i == NP || i == SH || i == NewRgnSlot || i == OSDispatch)
      {
        absolute(p, 0x4ab9, &budget); // tst.l
        armed = p;
        *p++ = 0x6a00; // bpl.s armed
      }
      UInt16 *chain = p;
      if (other)
        branchTo(other, chain);
      *p++ = 0x44df; // MOVE (SP)+,CCR
      absolute(p, 0x4ef9, (void *)previous[i]);
      if (armed)
      {
        branchTo(armed, p); // TST flags survive BPL
        *p++ = 0x6708;      // beq.s deny
        absolute(p, 0x53b9, &budget);
        UInt16 *paid = p;
        *p++ = 0x6000;
        branchTo(paid, chain);
        absolute(p, 0x52b9, &denied[i == OSDispatch ? TempSelector : i]);
        *p++ = 0x44df; // restore CCR and original SP
        *p++ = 0x31fc;
        *p++ = (UInt16)memFullErr;
        *p++ = 0x0220; // MemErr.w
        if (i == OSDispatch)
        {
          // Pascal stack: PC, selector.w, resultCode*, logicalSize, result.
          *p++ = 0x2f08; // save A0
          *p++ = 0x206f;
          *p++ = 10; // movea.l 10(sp),a0
          *p++ = 0x30bc;
          *p++ = (UInt16)memFullErr; // *resultCode
          *p++ = 0x205f;             // restore A0
          *p++ = 0x42af;
          *p++ = 14; // clr.l Pascal result
        }
        else if (i == NewRgnSlot)
        {
          *p++ = 0x42af;
          *p++ = 4; // clr.l Pascal result
        }
        else if (i == NH || i == NP)
        {
          *p++ = 0x91c8; // suba.l a0,a0 (nil)
        }
        *p++ = 0x7094; // moveq #-108,d0 (memFullErr)
        if (i == OSDispatch)
        {
          *p++ = 0x4e74;
          *p++ = 10;
        } // rtd #10
        else
          *p++ = 0x4e75; // rts
      }
      MakeDataExecutable(stub[i], 2 * (p - stub[i]));
    }
    for (int i = first; i < first + count; ++i)
    {
      NSetTrapAddress((TrapAddress)stub[i], traps[i], kind(i));
      ++installed;
      if (NGetTrapAddress(traps[i], kind(i)) != (TrapAddress)stub[i])
      {
        unpatch();
        return false;
      }
    }
    return true;
  }

  enum ProbeControl
  {
    H,
    HClear,
    HSys,
    P,
    PClear,
    PSys,
    Resize,
    RegionCall,
    Temp,
    controlCount
  };
  static bool checkControl(ProbeControl op, bool fail)
  {
    static const char *names[] = {"NewHandle",
                                  "NewHandleClear",
                                  "NewHandleSys",
                                  "NewPtr",
                                  "NewPtrClear",
                                  "NewPtrSys",
                                  "SetHandleSize",
                                  "NewRgn",
                                  "TempNewHandle"};
    static const int slots[] = {NH, NH, NH, NP, NP, NP, SH, NewRgnSlot, TempSelector};
    Handle h = op == Resize ? NewHandle(16) : NULL;
    if (op == Resize && !h)
    {
      loka::toolbox::testing::viewInfo(
          "%s deny=%d scratch=nil expected=16 byte handle MemError=%d", names[op], int(fail), int(MemError()));
      record(names[op], false);
      return false;
    }
    Ptr ptr = NULL;
    RgnHandle r = NULL;
    OSErr tempErr = 1;
    int slot = slots[op];
    UInt32 rejected = denied[slot];

    if (!install())
    {
      loka::toolbox::testing::viewInfo("%s deny=%d trap installation observed=0 expected=1", names[op], int(fail));
      record(names[op], false);
      if (h)
        DisposeHandle(h);
      return false;
    }
    LMSetMemErr(noErr);
    UInt32 entries = hits[slot];
    budget = fail ? 0 : -1;
    switch (op)
    {
    case H:
      h = NewHandle(32);
      break;
    case HClear:
      h = NewHandleClear(32);
      break;
    case HSys:
      h = NewHandleSys(32);
      break;
    case P:
      ptr = NewPtr(32);
      break;
    case PClear:
      ptr = NewPtrClear(32);
      break;
    case PSys:
      ptr = NewPtrSys(32);
      break;
    case Resize:
      SetHandleSize(h, 32);
      break;
    case RegionCall:
      r = NewRgn();
      break;
    case Temp:
      h = TempNewHandle(32, &tempErr);
      break;
    default:
      break;
    }
    budget = -1;
    OSErr e = MemError();
    unpatch();
    entries = hits[slot] - entries;
    rejected = denied[slot] - rejected;
    long size = op == Resize ? GetHandleSize(h) : -1;
    bool isNil = !ptr && !h && !r;
    bool good = entries && rejected == (unsigned)fail && e == (fail ? (int)memFullErr : 0)
                && (op == Resize ? size == (fail ? 16 : 32) : isNil == fail)
                && (op != Temp || tempErr == (fail ? (int)memFullErr : 0));
    if (!good)
      loka::toolbox::testing::viewInfo("%s entries=%lu expected=>0 denied=%lu expected=%d MemError=%d expected=%d "
                                       "size=%ld expected=%d nil=%d expected=%d TempErr=%d expected=%d",
                                       names[op],
                                       (unsigned long)entries,
                                       (unsigned long)rejected,
                                       int(fail),
                                       int(e),
                                       fail ? int(memFullErr) : 0,
                                       size,
                                       op == Resize ? (fail ? 16 : 32) : -1,
                                       int(isNil),
                                       int(fail && op != Resize),
                                       int(tempErr),
                                       op == Temp ? (fail ? int(memFullErr) : 0) : 1);
    record(names[op], good);
    if (ptr)
      DisposePtr(ptr);
    if (h)
      DisposeHandle(h);
    if (r)
      DisposeRgn(r);
    return good;
  }

  unsigned long refusals()
  {
    return denied[NH] + denied[NP] + denied[SH] + denied[NewRgnSlot] + denied[TempSelector];
  }
  unsigned measured, rejected, allocations, draws;
  unsigned drawDenials;
  unsigned long beforeDraw;
  bool fencing, ordered;
  void measuredFocus(TXNObject object, Boolean focused)
  {
    using namespace view_probe;
    if (measuring == DISARMED)
    {
      TXNFocus(object, focused);
      return;
    }
    if (measuring == COMMIT && !focused && object == oldObject)
    {
      ordered = measured == 0;
      TXNFocus(object, false);
      return;
    }
    ordered = ordered && (measuring == COMMIT ? focused && object != oldObject : !focused && object == oldObject);
    const unsigned long before = refusals();
    if (!install())
    {
      ordered = false;
      TXNFocus(object, focused);
      return;
    }
    ++measured;
    budget = 0;
    TXNFocus(object, focused);
    if (measuring == COMMIT)
    {
      rejected += refusals() - before;
      beforeDraw = refusals();
      return;
    }
    // Detach keeps the same refusal budget armed through the following attach.
    rejected += refusals() - before;
  }
  void measuredDraw(TXNObject object, GWorldPtr port)
  {
    TXNDraw(object, port);
    if (installed && view_probe::measuring == view_probe::COMMIT)
    {
      budget = -1;
      unpatch();
      ++draws;
      drawDenials += refusals() - beforeDraw;
    }
  }
  OSStatus attachWindow(TXNObject object, GWorldPtr port, Boolean window)
  {
    using namespace view_probe;
    using namespace loka::toolbox::testing;
    const WindowPtr destination = reinterpret_cast<WindowPtr>(port);
    GrafPtr source;
    GetPort(&source);
    if (destination == visibleDestination && refusal == ATTACH_WINDOW)
    {
      ++injections;
      return memFullErr;
    }
    if (destination != parkingWindow)
      return TXNAttachObjectToWindow(object, port, window);
    if (source == parkingWindow)
    {
      record("parking attach identifies an actual window", window);
      return TXNAttachObjectToWindow(object, port, window);
    }
    const bool measure = refusal != ACCEPT || measuring == DETACH || (measuring == COMMIT && object == oldObject);
    if (measure && !installed && install())
      budget = 0;
    const bool armed = installed && budget == 0;
    const OSStatus status = TXNAttachObjectToWindow(object, port, window);
    if (measure)
    {
      budget = -1;
      unpatch();
      ++measuredReturns;
      record("return to parking ran under allocation pressure", armed);
    }
    record("parking attach identifies an actual window", window);
    Boolean parked = false, previous = true;
    const bool atParking = TXNIsObjectAttachedToSpecificWindow(object, parkingWindow, &parked) == noErr && parked;
    const bool leftSource = TXNIsObjectAttachedToSpecificWindow(object, source, &previous) == noErr && !previous;
    viewInfo("return to parking status=%ld destination=%p previous=%p parked=%d excluded=%d pressure=%d",
             (long)status,
             (void *)destination,
             (void *)source,
             int(atParking),
             int(leftSource),
             int(armed));
    record("return to parking succeeds at the named window and excludes the previous window",
           status == noErr && atParking && leftSource);
    return status;
  }
  OSStatus applyControls(TXNObject object, Boolean clear, ItemCount count, TXNControlTag *tags, TXNControlData *data)
  {
    using namespace view_probe;
    if ((refusal == WRAP && tags[0] == kTXNWordWrapStateTag)
        || (refusal == PRIVILEGES && tags[0] == kTXNIOPrivilegesTag))
    {
      ++injections;
      return memFullErr;
    }
    if (refusal == ALLOW_FIRST_PRIVILEGE && tags[0] == kTXNIOPrivilegesTag)
      refusal = PRIVILEGES;
    return TXNSetTXNObjectControls(object, clear, count, tags, data);
  }
  void readFrame(TXNObject object, Rect *rect)
  {
    TXNGetViewRect(object, rect);
    if (view_probe::refusal == view_probe::FRAME)
    {
      ++view_probe::injections;
      ++rect->left;
    }
  }
  OSStatus finalSelection(TXNObject object, TXNOffset a, TXNOffset b)
  {
    if (view_probe::refusal == view_probe::SELECTION)
    {
      ++view_probe::injections;
      return memFullErr;
    }
    return TXNSetSelection(object, a, b);
  }
} // namespace
namespace view_probe
{
  Interval measuring = DISARMED;
  TXNObject oldObject;
  Preparation refusal = ACCEPT;
  unsigned injections = 0, measuredReturns = 0;
  WindowPtr visibleDestination = 0;
  void forbid()
  {
    fencing = true;
  }
  void allow()
  {
    fencing = false;
  }
  bool forbidden()
  {
    if (fencing)
      ++allocations;
    return fencing;
  }
  bool controls()
  {
    const std::size_t before = allocations;
    forbid();
    void *storage = loka::core::LokaAllocRaw(16, loka::core::LokaAllocationSite("TextView", "Probe"));
    allow();
    bool refused = !storage && allocations == before + 1;
    if (storage)
      loka::core::LokaFreeRaw(storage, loka::core::LokaAllocationSite("TextView", "Probe"));
    if (!refused)
      loka::toolbox::testing::viewInfo(
          "Loka probe storage=%p expected=nil attempts=%lu expected=1", storage, (unsigned long)(allocations - before));
    record("Loka allocation refusal positive control", refused);
    if (!refused)
      return false;
    for (unsigned i = 0; i < controlCount; ++i)
      if (!checkControl(static_cast<ProbeControl>(i), false) || !checkControl(static_cast<ProbeControl>(i), true))
        return false;
    return true;
  }
  void begin(Interval interval)
  {
    measuredReturns = 0;
    measured = rejected = allocations = draws = drawDenials = 0;
    ordered = interval == DETACH;
    measuring = interval;
  }
  bool finish()
  {
    record("one measured return to parking", measuredReturns == 1);
    const unsigned expectedDraws = measuring == COMMIT ? 1 : 0;
    const bool drew = measuring != COMMIT || draws == 1;
    budget = -1;
    unpatch();
    measuring = DISARMED;
    char label[96];
    std::sprintf(label,
                 "measured focus calls=%u focus denials=%u draw denials=%u Loka allocation attempts=%u",
                 measured,
                 rejected,
                 drawDenials,
                 allocations);
    const bool ok = drew && ordered && measured == 1 && rejected > 0 && allocations == 0;
    if (!ok)
      loka::toolbox::testing::viewInfo("ordered=%d expected=1 focus calls=%u expected=1 focus denials=%u expected=>0 "
                                       "draws=%u expected=%u Loka attempts=%u expected=0",
                                       int(ordered),
                                       measured,
                                       rejected,
                                       draws,
                                       expectedDraws,
                                       allocations);
    record(label, ok);
    return ok;
  }
} // namespace view_probe
#define TXNFocus measuredFocus
#define TXNDraw measuredDraw
#define TXNAttachObjectToWindow attachWindow
#define TXNSetTXNObjectControls applyControls
#define TXNGetViewRect readFrame
#define TXNSetSelection finalSelection
#include "text/ToolboxTextStoreView.cpp"
