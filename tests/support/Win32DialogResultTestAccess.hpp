#ifndef LOKA_TEST_WIN32_DIALOG_RESULT_ACCESS_HPP
#define LOKA_TEST_WIN32_DIALOG_RESULT_ACCESS_HPP
#include "app/OpenFileDialog.hpp"
#include "context/Win32OpenFileDialogContext.hpp"
#include <windows.h>
#include <commdlg.h>
class Win32Window;
/** Bounded pause seam after native-equivalent capture, before wake dispatch. */
class Win32DialogResultTestAccess
{
public:
  static Win32OpenFileDialogContext *create(Win32Window &window, loka::app::OpenFileDialogNode *node);
#ifndef LOKA_A3_BASELINE
  typedef Win32OpenFileDialogContext::FilterBuffers FilterBuffers;
  static bool configureOpen(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                            wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog);
  static bool configureSave(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                            wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog);
#endif
  static void present(Win32OpenFileDialogContext &context);
  static void queue(Win32OpenFileDialogContext &context, const loka::app::FileChooserResult &result);
};
#endif
