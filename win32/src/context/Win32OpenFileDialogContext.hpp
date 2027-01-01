#ifndef LOKA_WIN32_OPEN_FILE_DIALOG_CONTEXT_HPP
#define LOKA_WIN32_OPEN_FILE_DIALOG_CONTEXT_HPP

#include <windows.h>
#include <commdlg.h>
#include "app/scene/projection/NativeNodeContext.hpp"
#include "app/core/DialogResultTransport.hpp"

class Win32DialogResultTestAccess;
class Win32Window;

namespace loka
{
  namespace win32
  {
    static const wchar_t allFilesFilterPair[] = L"All Files\0*.*\0";
  }

  namespace app
  {
    namespace scene
    {
      class PlatformNodeHandlerRegistry;
    }
  } // namespace app
} // namespace loka

class Win32OpenFileDialogContext : public loka::app::scene::NativeNodeContext
{
public:
  Win32OpenFileDialogContext(HWND parent, loka::app::OpenFileDialogNode *node,
                             Win32Window *window = 0);
  virtual ~Win32OpenFileDialogContext();
  /** Attach-time read (late-subscriber rule): presentation from the current
      fact, called by the installing handler right after setContext. */
  void readLifecycleFactOnAttach();
  virtual void onFactChanged(loka::app::scene::NodeLifecycleFact previous,
                             loka::app::scene::NodeLifecycleFact next);
  void presentIfNeeded();
  virtual void onPropsApplied();
  static UINT deferredResultMessage();
  static bool handlePostedResultMessage(UINT message, WPARAM wParam, LPARAM lParam);

private:
  void applyAttachedPresentation();
  void applyDetachedPresentation();
  void presentDialog();
  /** Caller-owned storage borrowed by OPENFILENAMEW through the modal return. */
  struct FilterBuffers
  {
    enum { ALL_FILES_UNITS = sizeof(loka::win32::allFilesFilterPair) / sizeof(wchar_t) };
    // The named pair also needs two terminators and the "*." prefix.
    wchar_t pairs[loka::app::FileDialogFilter::MAX_LABEL_BYTES + loka::app::FileDialogFilter::MAX_EXTENSION_BYTES
                  + 4 + ALL_FILES_UNITS];
    wchar_t extension[loka::app::FileDialogFilter::MAX_EXTENSION_BYTES + 1];
    bool configure(const loka::app::FileDialogOptions &options, OPENFILENAMEW &dialog);
  };
  /** Return zero on success or the error to queue before entering a modal loop. */
  static int configureOpenDialog(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                                 wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog);
  static int configureSaveDialog(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                                 wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog);
  static void queueDeferredResult(loka::app::DialogResultTransport::ReturnPort &port,
                                  const loka::app::FileChooserResult &result);
  void detachOwnedDialog();
  friend class Win32DialogResultTestAccess;
  Win32OpenFileDialogContext(const Win32OpenFileDialogContext &);
  Win32OpenFileDialogContext &operator=(const Win32OpenFileDialogContext &);

  HWND parent_;
  loka::app::OpenFileDialogNode *node_;
  loka::app::DialogResultTransport *transport_;
  loka::app::OpenFileDialogPresentationPhase presentation_;
  loka::app::DialogResultTransport::Registration *registration_;
};

void RegisterWin32OpenFileDialogNodeHandler(loka::app::scene::PlatformNodeHandlerRegistry &registry);

#endif // LOKA_WIN32_OPEN_FILE_DIALOG_CONTEXT_HPP
