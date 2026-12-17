// Implementations of TEST_BUILD-only failure-injection hooks declared in
// library and scenario-test headers. They live in a test translation unit
// on purpose: platform core libraries (LokaWin32Core etc.) are built without
// TEST_BUILD and must stay hook-free, while every test executable compiles
// this file via LOKA_SHARED_TEST_SOURCES.
#include "app/Menu.hpp"
#include "app/nodes/nestable/ScrollViewRequests.hpp"
#include "testing/app/URLReceiveTestHooks.hpp"
#include "testing/app/TextInputCommitTestHooks.hpp"
#include "testing/app/TextDocumentFileTestHooks.hpp"
#include "core/LokaAlloc.hpp"
#include "support/LokaAllocFailure.hpp"
#include <cstring>
#include <cassert>
#include "scenarios/ObservedMainDefinition.hpp"
#include "scenarios/ScenarioReel.hpp"

#ifdef TEST_BUILD

namespace loka
{
  namespace app
  {
    namespace testing
    {
      ScrollTarget scrollEnd()
      {
        return ScrollTarget(ScrollTarget::END, 0, 0);
      }
    } // namespace testing
  } // namespace app
  namespace testing
  {
    namespace
    {
      struct TextInputCommitObservation
      {
        TextInputCommitObservation()
            : count(0),
              probe(0),
              data(0)
        {
        }
        unsigned count;
        void (*probe)(void *);
        void *data;
      } textInputCommitObservation;
      unsigned receivePendingTolerances = 0;
      unsigned buttonDrawConversionRefusals = 0;
    } // namespace
    static int lazyItemCloneCountdown;
    void failLazyItemValueClone(int ordinal)
    {
      lazyItemCloneCountdown = ordinal;
    }
    bool refuseLazyItemValueClone()
    {
      return lazyItemCloneCountdown > 0 && --lazyItemCloneCountdown == 0;
    }
    void observeTextInputCommits(void (*probe)(void *), void *data)
    {
      textInputCommitObservation.count = 0;
      textInputCommitObservation.probe = probe;
      textInputCommitObservation.data = data;
    }
    unsigned textInputCommitCount()
    {
      return textInputCommitObservation.count;
    }
    void noteTextInputCommit()
    {
      ++textInputCommitObservation.count;
      if (textInputCommitObservation.probe)
        textInputCommitObservation.probe(textInputCommitObservation.data);
    }
    void tolerateReceivePending(unsigned count)
    {
      receivePendingTolerances = count;
    }
    bool consumeReceivePendingTolerance()
    {
      if (!receivePendingTolerances)
        return false;
      --receivePendingTolerances;
      return true;
    }
    void failToolboxButtonDrawConversions(unsigned count)
    {
      buttonDrawConversionRefusals = count;
    }
    bool consumeToolboxButtonDrawConversionRefusal()
    {
      if (!buttonDrawConversionRefusals)
        return false;
      --buttonDrawConversionRefusals;
      return true;
    }
  } // namespace testing
} // namespace loka

namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned macStackUnitViewFailures = 0;
      unsigned macPhotoCaptureFailures = 0;
      unsigned macCardBitmapFailures = 0;
      unsigned macCardPathFailures = 0;
      unsigned macClipBoxContextFailures = 0;
      unsigned win32ClipBoxContextFailures = 0;
      unsigned macClipHostViewFailures = 0;
    } // namespace
    void failWin32ClipBoxContexts(unsigned count)
    {
      win32ClipBoxContextFailures = count;
    }
    bool declineWin32ClipBoxContext()
    {
      if (!win32ClipBoxContextFailures)
        return false;
      --win32ClipBoxContextFailures;
      return true;
    }
    void failMacClipBoxContexts(unsigned count)
    {
      macClipBoxContextFailures = count;
    }
    bool declineMacClipBoxContext()
    {
      if (!macClipBoxContextFailures)
        return false;
      --macClipBoxContextFailures;
      return true;
    }
    void failMacClipHostViews(unsigned count)
    {
      macClipHostViewFailures = count;
    }
    bool declineMacClipHostView()
    {
      if (!macClipHostViewFailures)
        return false;
      --macClipHostViewFailures;
      return true;
    }
    void failMacStackUnitViews(unsigned count)
    {
      macStackUnitViewFailures = count;
    }
    bool declineMacStackUnitView()
    {
      if (!macStackUnitViewFailures)
        return false;
      --macStackUnitViewFailures;
      return true;
    }
    void failMacPhotoCaptures(unsigned count)
    {
      macPhotoCaptureFailures = count;
    }
    bool declineMacPhotoCapture()
    {
      if (!macPhotoCaptureFailures)
        return false;
      --macPhotoCaptureFailures;
      return true;
    }
    void failMacCardBitmaps(unsigned count)
    {
      macCardBitmapFailures = count;
    }
    bool declineMacCardBitmap()
    {
      if (!macCardBitmapFailures)
        return false;
      --macCardBitmapFailures;
      return true;
    }
    void failMacCardPaths(unsigned count)
    {
      macCardPathFailures = count;
    }
    bool declineMacCardPath()
    {
      if (!macCardPathFailures)
        return false;
      --macCardPathFailures;
      return true;
    }
  } // namespace testing
} // namespace loka

#ifdef LOKA_HOST_MENU_ATTACHMENT
#include "toolbox/host/Menus.h"
#include "support/TestVerify.hpp"
namespace toolbox_host
{
  unsigned menuInitializations = 0;
  std::vector<MenuAllocation> menuAllocations;
  std::vector<MenuInsertion> menuInsertions;
  std::vector<ItemCmdCall> itemMarkCalls;
  namespace
  {
    unsigned creationFailures = 0, creationCall = 0;
    unsigned separatorFailures = 0, placeholderFailures = 0, insertFailures = 0;
    bool consume(unsigned &count)
    {
      if (!count)
        return false;
      --count;
      return true;
    }
  } // namespace
  namespace testing
  {
    void failMenuCreations(unsigned count)
    {
      creationFailures = count;
    }
    void failMenuCreationCall(unsigned call)
    {
      creationCall = call;
    }
    void failSeparatorAppends(unsigned count)
    {
      separatorFailures = count;
    }
    void failPlaceholderAppends(unsigned count)
    {
      placeholderFailures = count;
    }
    void failItemInserts(unsigned count)
    {
      insertFailures = count;
    }
  } // namespace testing
  bool refuseMenuCreation()
  {
    const bool nth = creationCall && --creationCall == 0;
    return consume(creationFailures) || nth;
  }
  bool refuseMenuAppend(const unsigned char *text)
  {
    return consume(text[0] == 1 && text[1] == '-' ? separatorFailures : placeholderFailures);
  }
  bool refuseMenuInsert()
  {
    return consume(insertFailures);
  }
  void allocatedMenu(MenuHandle menu)
  {
    const MenuAllocation entry = {menu, 0};
    menuAllocations.push_back(entry);
  }
  void disposedMenu(MenuHandle menu)
  {
    for (size_t i = 0; i < installedMenus.size(); ++i)
      LOKA_VERIFY(installedMenus[i] != menu);
    // Search newest first: allocator addresses may be reused after disposal.
    for (size_t i = menuAllocations.size(); i > 0; --i)
      if (menuAllocations[i - 1].handle == menu)
      {
        LOKA_VERIFY(menuAllocations[i - 1].disposals == 0);
        ++menuAllocations[i - 1].disposals;
        ++menuDisposes;
        return;
      }
    LOKA_VERIFY(false);
  }
  void insertedMenu(MenuHandle menu, short mode)
  {
    const MenuInsertion entry = {menu, mode};
    menuInsertions.push_back(entry);
    installedMenus.push_back(menu);
  }
} // namespace toolbox_host
void InitMenus()
{
  ++toolbox_host::menuInitializations;
}
#endif

#ifdef _WIN32
#include "../win32/src/context/Win32EditTextBridge.hpp"
#include "../win32/src/Win32ScenePlatformController.hpp"
#include "../win32/src/platform/Win32String.hpp"
namespace loka
{
  namespace win32
  {
    namespace detail
    {
      namespace testing
      {
        namespace
        {
          unsigned g_conversionWriteFailures = 0;
        } // namespace

        void failConversionWrites(unsigned count)
        {
          g_conversionWriteFailures = count;
        }

        bool refuseConversionWrite()
        {
          if (!g_conversionWriteFailures)
            return false;
          --g_conversionWriteFailures;
          return true;
        }
      } // namespace testing
    } // namespace detail
    namespace testing
    {
      namespace
      {
        TextEditorSetFailure g_textEditorSetFailure = TEXT_EDITOR_SET_REFUSED;
        unsigned g_textEditorSetFailures = 0;
        unsigned g_nativeChildWindowFailures = 0;
        unsigned g_nativeChildWindowSkips = 0;
        int g_lastScrollPositionArgument = -1;
        unsigned g_scrollInfoReadFailures = 0;
        unsigned g_scrollInfoReadSkips = 0;
      } // namespace

      void failNativeChildWindowCreations(unsigned count, unsigned skip)
      {
        g_nativeChildWindowFailures = count;
        g_nativeChildWindowSkips = skip;
      }

      bool refuseNativeChildWindowCreation()
      {
        if (g_nativeChildWindowSkips)
        {
          --g_nativeChildWindowSkips;
          return false;
        }
        if (!g_nativeChildWindowFailures)
          return false;
        --g_nativeChildWindowFailures;
        return true;
      }

      void recordScrollPositionArgument(int position)
      {
        g_lastScrollPositionArgument = position;
      }

      int lastScrollPositionArgument()
      {
        return g_lastScrollPositionArgument;
      }

      void failScrollInfoReads(unsigned count, unsigned skip)
      {
        g_scrollInfoReadFailures = count;
        g_scrollInfoReadSkips = skip;
      }

      bool refuseScrollInfoRead()
      {
        if (g_scrollInfoReadSkips)
        {
          --g_scrollInfoReadSkips;
          return false;
        }
        if (!g_scrollInfoReadFailures)
          return false;
        --g_scrollInfoReadFailures;
        return true;
      }

      void failTextEditorSets(TextEditorSetFailure failure, unsigned count)
      {
        g_textEditorSetFailure = failure;
        g_textEditorSetFailures = count;
      }

      bool setTextEditorWide(HWND hwnd, const wchar_t *text)
      {
        if (g_textEditorSetFailures)
        {
          --g_textEditorSetFailures;
          switch (g_textEditorSetFailure)
          {
          case TEXT_EDITOR_SET_REFUSED:
            return false;
          case TEXT_EDITOR_SET_TRUNCATED:
            return SetWindowTextW(hwnd, L"") != FALSE;
          case TEXT_EDITOR_SET_FALSE_AFTER_DELIVERY:
            SetWindowTextW(hwnd, text);
            return false;
          }
        }
        return SetWindowTextW(hwnd, text) != FALSE;
      }
    } // namespace testing
  } // namespace win32
} // namespace loka
#endif

namespace loka
{
  namespace core
  {
    namespace testing
    {
      namespace
      {
        const char *g_failureOwner = 0;
        const char *g_failureType = 0;
        int g_allocationsUntilFailure = 0;
        int g_allocationLive = 0;
        int g_allocationAttempts = 0;
        int g_matchingAttempts = 0;
        std::size_t g_matchingBytes = 0;

        void *allocateWithFailures(std::size_t size, const LokaAllocationSite &site)
        {
          ++g_allocationAttempts;
          if (site.ownerTag && site.typeTag && std::strcmp(site.ownerTag, g_failureOwner) == 0
              && std::strcmp(site.typeTag, g_failureType) == 0)
          {
            ++g_matchingAttempts;
            g_matchingBytes = size;
            if (g_allocationsUntilFailure > 0 && --g_allocationsUntilFailure == 0)
              return 0;
          }
          void *memory = new (std::nothrow) char[size];
          if (memory)
          {
            // Deterministic fresh storage lets host pins distinguish a missing
            // MeasureText sentinel fill from accidental allocator contents.
            if (site.ownerTag && site.typeTag && std::strcmp(site.ownerTag, "ToolboxCharWidthCache") == 0
                && std::strcmp(site.typeTag, "Entry") == 0)
              std::memset(memory, 0, size);
            ++g_allocationLive;
          }
          return memory;
        }

        void freeWithFailures(void *memory, const LokaAllocationSite &)
        {
          --g_allocationLive;
          delete[] static_cast<char *>(memory);
        }
      } // namespace

      void failLokaAllocRaw(const char *owner, const char *type, int count)
      {
        g_failureOwner = owner;
        g_failureType = type;
        g_allocationsUntilFailure = count;
        g_allocationAttempts = 0;
        g_matchingAttempts = 0;
        g_matchingBytes = 0;
        LokaAllocSetBackend(&allocateWithFailures, &freeWithFailures);
      }

      void allowLokaAllocRaw()
      {
        assert(g_allocationLive == 0);
        LokaAllocSetBackend(0, 0);
        g_allocationsUntilFailure = 0;
      }

      std::size_t lastMatchingAllocationBytes()
      {
        return g_matchingBytes;
      }
      int lokaAllocMatchingAttempts()
      {
        return g_matchingAttempts;
      }
      int lokaAllocRawLive()
      {
        return g_allocationLive;
      }
      int lokaAllocRawAttempts()
      {
        return g_allocationAttempts;
      }
    } // namespace testing
  } // namespace core

  namespace app
  {
    namespace testing
    {
      namespace
      {
        int g_menuBarDefinitionCloneFailures = 0;
        int g_menuItemDefinitionCloneFailures = 0;
        int g_menuItemDefinitionCloneSkips = 0;
        int g_menuDefinitionCloneFailures = 0;
      } // namespace

      void failMenuItemDefinitionClones(int count, int successfulClonesBeforeFailure)
      {
        g_menuItemDefinitionCloneFailures = count;
        g_menuItemDefinitionCloneSkips = successfulClonesBeforeFailure;
      }

      bool shouldCloneMenuItemDefinition()
      {
        if (g_menuItemDefinitionCloneSkips > 0)
        {
          --g_menuItemDefinitionCloneSkips;
          return true;
        }
        if (g_menuItemDefinitionCloneFailures > 0)
        {
          --g_menuItemDefinitionCloneFailures;
          return false;
        }
        return true;
      }

      void failMenuDefinitionClones(int count)
      {
        g_menuDefinitionCloneFailures = count;
      }

      bool shouldCloneMenuDefinition()
      {
        if (g_menuDefinitionCloneFailures > 0)
        {
          --g_menuDefinitionCloneFailures;
          return false;
        }
        return true;
      }

      void failNextMenuBarDefinitionClone()
      {
        g_menuBarDefinitionCloneFailures = 1;
      }

      void failMenuBarDefinitionClones(int count)
      {
        g_menuBarDefinitionCloneFailures = count;
      }

      void allowMenuBarDefinitionClones()
      {
        g_menuBarDefinitionCloneFailures = 0;
      }

      bool shouldCloneMenuBarDefinition()
      {
        if (g_menuBarDefinitionCloneFailures > 0)
        {
          --g_menuBarDefinitionCloneFailures;
          return false;
        }
        return true;
      }
    } // namespace testing
  } // namespace app

  namespace scenario_tests
  {
    namespace testing
    {
      namespace
      {
        int g_observedMainDefinitionCloneFailures = 0;
        bool g_refuseObservedMainCreation = false;
        int g_scenarioReelDriverAllocationFailures = 0;
      } // namespace

      void failScenarioReelDriverAllocations(int count)
      {
        g_scenarioReelDriverAllocationFailures = count;
      }

      void allowScenarioReelDriverAllocations()
      {
        g_scenarioReelDriverAllocationFailures = 0;
      }

      bool shouldAllocateScenarioReelDriver()
      {
        if (g_scenarioReelDriverAllocationFailures > 0)
        {
          --g_scenarioReelDriverAllocationFailures;
          return false;
        }
        return true;
      }

      void refuseObservedMainCreation(bool refuse)
      {
        g_refuseObservedMainCreation = refuse;
      }

      bool observedMainCreationRefused()
      {
        return g_refuseObservedMainCreation;
      }

      void failObservedMainDefinitionClones(int count)
      {
        g_observedMainDefinitionCloneFailures = count;
      }

      void allowObservedMainDefinitionClones()
      {
        g_observedMainDefinitionCloneFailures = 0;
      }

      bool shouldCloneObservedMainDefinition()
      {
        if (g_observedMainDefinitionCloneFailures > 0)
        {
          --g_observedMainDefinitionCloneFailures;
          return false;
        }
        return true;
      }
    } // namespace testing
  } // namespace scenario_tests
} // namespace loka

#endif // TEST_BUILD

#ifdef TEST_BUILD
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned g_nullVisibleLineFailures = 0;
    }
    void failNullTextEditorVisibleLines(unsigned count)
    {
      g_nullVisibleLineFailures = count;
    }
    bool declineNullTextEditorVisibleLines()
    {
      if (!g_nullVisibleLineFailures)
        return false;
      --g_nullVisibleLineFailures;
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

// Declared in tests/support/LocalRebuildRefusal.hpp.
#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned localRebuildProbePropsFailures = 0;
      }
      void failLocalRebuildProbeProps(unsigned count)
      {
        localRebuildProbePropsFailures = count;
      }
      bool consumeLocalRebuildProbePropsFailure()
      {
        if (!localRebuildProbePropsFailures)
          return false;
        --localRebuildProbePropsFailures;
        return true;
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

// Declared in tests/support/NullLayoutRefusal.hpp.
#ifdef TEST_BUILD
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned nullProjectedLayoutRestoreFailures = 0;
    }
    void failNullProjectedLayoutRestores(unsigned count)
    {
      nullProjectedLayoutRestoreFailures = count;
    }
    bool declineNullProjectedLayoutRestore()
    {
      if (!nullProjectedLayoutRestoreFailures)
        return false;
      --nullProjectedLayoutRestoreFailures;
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
#include "app/scene/Node.hpp"
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned nullTextMeasurementFailures = 0;
      app::scene::Node *nullTextMarkDuringRefusal = 0;
    } // namespace
    void failNullTextMeasurements(unsigned count, app::scene::Node *markDuringRefusal)
    {
      nullTextMeasurementFailures = count;
      nullTextMarkDuringRefusal = markDuringRefusal;
    }
    bool declineNullTextMeasurement()
    {
      if (!nullTextMeasurementFailures)
        return false;
      --nullTextMeasurementFailures;
      if (nullTextMarkDuringRefusal)
        nullTextMarkDuringRefusal->requeueLayoutInputs(app::scene::NODE_DIRTY_INITIAL);
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned win32CardStencilFailures = 0;
    }
    void failWin32CardStencils(unsigned count)
    {
      win32CardStencilFailures = count;
    }
    bool declineWin32CardStencil()
    {
      if (!win32CardStencilFailures)
        return false;
      --win32CardStencilFailures;
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned win32CardPaintOrder = 0;
    }
    void resetWin32CardPaintOrder()
    {
      win32CardPaintOrder = 0;
    }
    void noteWin32CardPaintStage(unsigned stage)
    {
      win32CardPaintOrder = win32CardPaintOrder * 10 + stage;
    }
    unsigned readWin32CardPaintOrder()
    {
      return win32CardPaintOrder;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned textPayloadsUntilRefusal = 0;
      }
      void failTextPayloadAllocation(unsigned count)
      {
        textPayloadsUntilRefusal = count;
      }
      bool refuseTextPayloadAllocation()
      {
        return textPayloadsUntilRefusal && --textPayloadsUntilRefusal == 0;
      }
      namespace
      {
        std::size_t lastProjectionRequestBytes = 0;
        std::size_t lastProjectionReservationBytes = 0;
      } // namespace
      void observeProjectionReservation(std::size_t requested, std::size_t capacity)
      {
        lastProjectionRequestBytes = requested;
        lastProjectionReservationBytes = capacity;
      }
      std::size_t lastProjectionRequest()
      {
        return lastProjectionRequestBytes;
      }
      std::size_t lastProjectionReservation()
      {
        return lastProjectionReservationBytes;
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#if defined(TEST_BUILD) && defined(LOKA_HOST_CLIP_ALLOCATIONS)
#include <cstdlib>
#include <new>
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned clipAllocationFailures = 0;
      unsigned clipAllocationAttempts = 0;
      void *watchedClipContext = 0;
      unsigned clipContextDeletes = 0;
    } // namespace
    void failToolboxClipBoxAllocations(unsigned count)
    {
      clipAllocationFailures = count;
      clipAllocationAttempts = 0;
    }
    unsigned toolboxClipBoxAllocationAttempts()
    {
      return clipAllocationAttempts;
    }
    void watchToolboxClipBoxDeletion(void *context)
    {
      watchedClipContext = context;
      clipContextDeletes = 0;
    }
    unsigned toolboxClipBoxDeletes()
    {
      return clipContextDeletes;
    }
  } // namespace testing
} // namespace loka
// This host executable replaces the allocation family as a pair so ASan sees
// matching malloc/free operations. Only nothrow allocation consumes the fail
// count: replacing production nothrow new with plain new must fail the pin.
void *operator new(std::size_t size) throw(std::bad_alloc)
{
  void *memory = std::malloc(size ? size : 1);
  if (!memory)
    std::abort();
  return memory;
}
void *operator new[](std::size_t size) throw(std::bad_alloc)
{
  return ::operator new(size);
}
void *operator new(std::size_t size, const std::nothrow_t &) throw()
{
  ++loka::testing::clipAllocationAttempts;
  if (loka::testing::clipAllocationFailures)
  {
    --loka::testing::clipAllocationFailures;
    return 0;
  }
  return std::malloc(size ? size : 1);
}
void *operator new[](std::size_t size, const std::nothrow_t &tag) throw()
{
  return ::operator new(size, tag);
}
void operator delete(void *memory) throw()
{
  if (memory && memory == loka::testing::watchedClipContext)
  {
    ++loka::testing::clipContextDeletes;
    loka::testing::watchedClipContext = 0;
  }
  std::free(memory);
}
void operator delete[](void *memory) throw()
{
  ::operator delete(memory);
}
void operator delete(void *memory, const std::nothrow_t &) throw()
{
  ::operator delete(memory);
}
void operator delete[](void *memory, const std::nothrow_t &) throw()
{
  ::operator delete(memory);
}
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace win32
  {
    namespace testing
    {
      namespace
      {
        const wchar_t *const *nextMonospaceCandidates = 0;
        unsigned displayFontCreationsUntilFailure = 0;
      } // namespace
      void useMonospaceCandidatesForNextBuild(const wchar_t *const *faces)
      {
        nextMonospaceCandidates = faces;
      }
      const wchar_t *const *takeMonospaceCandidates()
      {
        const wchar_t *const *faces = nextMonospaceCandidates;
        nextMonospaceCandidates = 0;
        return faces;
      }
      void failDisplayFontCreation(unsigned successfulFontsBeforeFailure)
      {
        displayFontCreationsUntilFailure = successfulFontsBeforeFailure + 1;
      }
      bool refuseDisplayFontCreation()
      {
        return displayFontCreationsUntilFailure && --displayFontCreationsUntilFailure == 0;
      }
    } // namespace testing
  } // namespace win32
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace
{
  unsigned repaintEntries, repaintDepth;
  char *imageOperationTrace;
} // namespace
/** One serial read per ordered receiver observation. */
unsigned MacTestRepaintEntries()
{
  return repaintEntries;
}
/** One depth read per forwarded receiver send. */
bool MacTestInsideRepaint()
{
  return repaintDepth != 0;
}
namespace loka
{
  namespace testing
  {
    namespace
    {
      unsigned refusedAttributedDraws = 0;
    }
    /** Each placement door records one entry and opens one receiver interval. */
    void enterMacPlacementRepaint()
    {
      ++repaintEntries;
      ++repaintDepth;
    }
    /** Close one interval per placement door, including early returns. */
    void leaveMacPlacementRepaint()
    {
      --repaintDepth;
    }
    /** Borrow or return the fixture's buffer once on either side of a same-image replacement. */
    void traceMacPresentedImage(char *buffer)
    {
      imageOperationTrace = buffer;
    }
    /** Record at most two ordered events and an overflow indication in the active fixture buffer. */
    void noteMacPresentedImage(char event)
    {
      if (!imageOperationTrace)
        return;
      if (!imageOperationTrace[0])
        imageOperationTrace[0] = event;
      else
        imageOperationTrace[1] = imageOperationTrace[1] ? '!' : event;
    }
    static unsigned macTextKitAllocationCountdown = 0;
    static unsigned macTextPresentationCountdown = 0;
    void failMacTextPresentationStep(unsigned ordinal)
    {
      macTextPresentationCountdown = ordinal;
    }
    bool refuseMacTextPresentationStep()
    {
      return macTextPresentationCountdown && --macTextPresentationCountdown == 0;
    }
    void failMacTextKitAllocation(unsigned ordinal)
    {
      macTextKitAllocationCountdown = ordinal;
    }
    bool refuseMacTextKitAllocation()
    {
      return macTextKitAllocationCountdown && --macTextKitAllocationCountdown == 0;
    }
    void failToolboxAttributedDraws(unsigned count)
    {
      refusedAttributedDraws = count;
    }
    bool refuseToolboxAttributedDraw()
    {
      if (!refusedAttributedDraws)
        return false;
      --refusedAttributedDraws;
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned textStoreCreationFailures = 0;
      }
      void failTextStoreCreations(unsigned count)
      {
        textStoreCreationFailures = count;
      }
      bool consumeTextStoreCreationFailure()
      {
        if (!textStoreCreationFailures)
          return false;
        --textStoreCreationFailures;
        return true;
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned textChunkReadFailures = 0;
        unsigned textChunkReadsBeforeFailure = 0;
      }
      void failTextChunkReadsAfter(unsigned successes, unsigned failures)
      {
        textChunkReadsBeforeFailure = successes;
        textChunkReadFailures = failures;
      }
      void failTextChunkReads(unsigned count)
      {
        failTextChunkReadsAfter(0, count);
      }
      bool consumeTextChunkReadFailure()
      {
        if (textChunkReadsBeforeFailure)
        {
          --textChunkReadsBeforeFailure;
          return false;
        }
        if (!textChunkReadFailures)
          return false;
        --textChunkReadFailures;
        return true;
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#ifdef TEST_BUILD
#include "app/text/TextStore.hpp"
#include "app/text/TextDocument.hpp"
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned textSpliceFailures = 0;
        TextSpliceResult textSpliceFailure = TEXT_SPLICE_OK;
        unsigned textSpliceAfterChangeFailures = 0;
        unsigned textStoreReadFailures = 0;
        unsigned textStoreBirthFailures = 0;
        scene::TextStoreBirth textStoreBirthFailure = scene::TEXT_STORE_BORN;

      } // namespace
      void failTextSplices(TextSpliceResult reason, unsigned count)
      {
        textSpliceFailure = reason;
        textSpliceFailures = count;
      }
      TextSpliceResult consumeTextSpliceFailure()
      {
        if (!textSpliceFailures)
          return TEXT_SPLICE_OK;
        --textSpliceFailures;
        return textSpliceFailure;
      }
      void failTextSpliceAfterChange(unsigned count)
      {
        textSpliceAfterChangeFailures = count;
      }
      bool consumeTextSpliceAfterChangeFailure()
      {
        if (!textSpliceAfterChangeFailures)
          return false;
        --textSpliceAfterChangeFailures;
        return true;
      }
      void failTextStoreReads(unsigned count)
      {
        textStoreReadFailures = count;
      }
      bool consumeTextStoreReadFailure()
      {
        if (!textStoreReadFailures)
          return false;
        --textStoreReadFailures;
        return true;
      }
      void failTextStoreBirths(scene::TextStoreBirth reason, unsigned count)
      {
        textStoreBirthFailure = reason;
        textStoreBirthFailures = count;
      }
      scene::TextStoreBirth consumeTextStoreBirthFailure()
      {
        if (!textStoreBirthFailures)
          return scene::TEXT_STORE_BORN;
        --textStoreBirthFailures;
        return textStoreBirthFailure;
      }
      void startTextDocumentRevision(TextDocument &document, unsigned long revision)
      {
        TextDocumentFact fact = document.fact_.get();
        fact.textRevision_ = revision;
        document.fact_.set(fact);
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        void (*savePassProbe)(void *) = 0;
        void *savePassData = 0;
      } // namespace
      void observeTextDocumentSavePasses(void (*probe)(void *), void *data)
      {
        savePassProbe = probe;
        savePassData = data;
      }
      void betweenTextDocumentSavePasses()
      {
        void (*probe)(void *) = savePassProbe;
        void *data = savePassData;
        observeTextDocumentSavePasses(0, 0);
        if (probe)
          probe(data);
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace testing
    {
      namespace
      {
        unsigned textViewAttachFailures = 0, textViewPreparationFailures = 0;
        unsigned textViewCallbackCount = 0;
        void (*textViewCallback)(void *) = 0;
        void *textViewCallbackData = 0;
      } // namespace
      void failTextViewAttaches(unsigned count)
      {
        textViewAttachFailures = count;
      }
      bool consumeTextViewAttachFailure()
      {
        if (!textViewAttachFailures)
          return false;
        --textViewAttachFailures;
        return true;
      }
      void failTextViewPreparations(unsigned count)
      {
        textViewPreparationFailures = count;
      }
      bool consumeTextViewPreparationFailure()
      {
        if (!textViewPreparationFailures)
          return false;
        --textViewPreparationFailures;
        return true;
      }
      void onTextViewCall(void (*callback)(void *), void *data, unsigned count)
      {
        textViewCallback = callback;
        textViewCallbackData = data;
        textViewCallbackCount = count;
      }
      void invokeTextViewCall()
      {
        if (!textViewCallbackCount)
          return;
        --textViewCallbackCount;
        if (textViewCallback)
          textViewCallback(textViewCallbackData);
      }
    } // namespace testing
  } // namespace app
} // namespace loka
#endif

#if defined(TEST_BUILD) && defined(_WIN32)
#include "text/Win32TextStore.hpp"
namespace loka
{
  namespace win32
  {
    namespace testing
    {
      namespace
      {
        unsigned viewPreparationFailures[TEXT_VIEW_PREPARATION_COUNT] = {};
        unsigned parkingFailures = 0, localFailures = 0, editFailures = 0, dpiFailures = 0;
        bool consume(unsigned &count)
        {
          if (!count)
            return false;
          --count;
          return true;
        }
      } // namespace
      void failTextViewPreparations(TextViewPreparation stage, unsigned count)
      {
        viewPreparationFailures[stage] = count;
      }
      bool refuseTextViewPreparation(TextViewPreparation stage)
      {
        return consume(viewPreparationFailures[stage]);
      }
      void failTextParkingCreations(unsigned count)
      {
        parkingFailures = count;
      }
      void failTextLocalAllocations(unsigned count)
      {
        localFailures = count;
      }
      void failTextEditCreations(unsigned count)
      {
        editFailures = count;
      }
      void failTextDpiQualifications(unsigned count)
      {
        dpiFailures = count;
      }
      bool refuseTextParkingCreation()
      {
        return consume(parkingFailures);
      }
      bool refuseTextLocalAllocation()
      {
        return consume(localFailures);
      }
      bool refuseTextEditCreation()
      {
        return consume(editFailures);
      }
      bool refuseTextDpiQualification()
      {
        return consume(dpiFailures);
      }
    } // namespace testing
  } // namespace win32
} // namespace loka
#endif

#if defined(TEST_BUILD) && defined(__APPLE__)
#include "../apple/macos/src/text/MacTextStore.hpp"
#include "support/MacCompositionProbe.hpp"
namespace loka
{
  namespace macos
  {
    namespace testing
    {
      namespace
      {
        unsigned viewPreparationFailures = 0;
        unsigned storeAllocationFailures[STORE_ALLOCATION_COUNT] = {};
        const MacTextStore *observedRow = 0;
        StoreCallObserver storeCallObserver = 0;
        unsigned deliveredCalls = 0;
      } // namespace
      void failStoreAllocation(StoreAllocation stage, unsigned count)
      {
        storeAllocationFailures[stage] = count;
      }
      bool refuseStoreAllocation(StoreAllocation stage)
      {
        if (!storeAllocationFailures[stage])
          return false;
        --storeAllocationFailures[stage];
        return true;
      }
      void failTextViewPreparation(unsigned count)
      {
        viewPreparationFailures = count;
      }
      bool refuseTextViewPreparation()
      {
        if (!viewPreparationFailures)
          return false;
        --viewPreparationFailures;
        return true;
      }
      namespace
      {
        struct CharacterObserver
        {
          const MacTextStore *row;
          void (*callback)(void *);
          void *context;
        } nextEdit = {};
      } // namespace
      void onNextCharacterEdit(const MacTextStore *row, void (*callback)(void *), void *context)
      {
        CharacterObserver observer = {row, callback, context};
        nextEdit = observer;
      }
      void observeStoreCalls(const MacTextStore *row, StoreCallObserver observer)
      {
        storeCallObserver = observer;
        observedRow = row;
        deliveredCalls = 0;
      }
      unsigned observedStoreCalls()
      {
        return deliveredCalls;
      }
      void recordStoreCall(const MacTextStore *row, StoreCall call)
      {
        if (call == NOTE_EDIT && row == nextEdit.row && nextEdit.callback)
        {
          CharacterObserver observer = nextEdit;
          nextEdit = CharacterObserver();
          observer.callback(observer.context);
        }
        if (storeCallObserver)
          storeCallObserver(row, call);
        if (row == observedRow)
          ++deliveredCalls;
      }
    } // namespace testing
  } // namespace macos
} // namespace loka
#endif

#if defined(TEST_BUILD) && defined(__APPLE__)
#include "../apple/macos/src/testing/MacLinkPressHooks.hpp"
namespace loka
{
  namespace testing
  {
    namespace
    {
      MacLinkPressHook linkPressHook = 0;
      void *linkPressData = 0;
      const MacLinkPressEntry *linkPressEntry = 0;

      void dispatchLinkPress(MacLinkPressVisit visit, const MacLinkPressEntry *entry)
      {
        if (!linkPressHook)
          return;
        const MacLinkPressEntry *previous = linkPressEntry;
        linkPressEntry = entry;
        linkPressHook(visit, linkPressData);
        linkPressEntry = previous;
      }
    } // namespace
    void observeMacLinkPress(MacLinkPressHook hook, void *data)
    {
      linkPressHook = hook;
      linkPressData = data;
    }
    void visitMacLinkPress(MacLinkPressVisit visit)
    {
      dispatchLinkPress(visit, 0);
    }
    void visitMacLinkPressEntry(MacLinkPressVisit visit, long eventNumber, long clickCount)
    {
      const MacLinkPressEntry entry = {eventNumber, clickCount};
      dispatchLinkPress(visit, &entry);
    }
    bool queryMacLinkPressEntry(MacLinkPressEntry &out)
    {
      if (!linkPressEntry)
        return false;
      out = *linkPressEntry;
      return true;
    }
  } // namespace testing
} // namespace loka
#endif

#ifdef TEST_BUILD
namespace loka
{
  namespace app
  {
    namespace doc
    {
      namespace table_detail
      {
        namespace testing
        {
          namespace
          {
            unsigned rows, stores, refuseAt;
            bool refuseAllocation;
          } // namespace
          void observeClones(unsigned refuseRow)
          {
            rows = stores = 0;
            refuseAt = refuseRow;
          }
          unsigned rowClones()
          {
            return rows;
          }
          unsigned storeClones()
          {
            return stores;
          }
          bool refuseRowClone()
          {
            return ++rows == refuseAt;
          }
          void noteStoreClone()
          {
            ++stores;
          }
          void failDraftAllocation()
          {
            refuseAllocation = true;
          }
          bool refuseDraftAllocation()
          {
            bool refused = refuseAllocation;
            refuseAllocation = false;
            return refused;
          }
        } // namespace testing
      } // namespace table_detail
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
