#include "Win32OpenFileDialogContext.hpp"
#include "../Win32ScenePlatformController.hpp"
#include "../Win32Window.hpp"
#include "app/scene/projection/RetainedNodeHandler.hpp"
#include <commdlg.h>
#include <cstring>
#include <cwchar>
#include <string>
#include "Win32ThreadModalDialogScope.hpp"
#include "Win32DialogResultWake.hpp"
#include "platform/Win32PathBridge.hpp"

namespace
{
  class Win32OpenFileDialogNodeHandler
      : public loka::app::scene::RetainedNodeHandler<Win32OpenFileDialogNodeHandler,
                                                     loka::app::OpenFileDialogNode,
                                                     Win32OpenFileDialogContext>
  {
  public:
    static loka::app::OpenFileDialogNode *cast(loka::app::scene::Node *node)
    {
      return node ? node->asOpenFileDialogNode() : 0;
    }

    static Win32OpenFileDialogContext *create(loka::app::OpenFileDialogNode *dialog,
                                              loka::app::scene::IPlatformController *controller,
                                              const loka::app::scene::LayoutState &state)
    {
      (void)state;
      Win32ScenePlatformController *win32 = static_cast<Win32ScenePlatformController *>(controller);
      Win32Window *window = win32->rootHwnd()
                           ? reinterpret_cast<Win32Window *>(GetWindowLongPtr(win32->rootHwnd(), GWLP_USERDATA))
                           : 0;
      return new Win32OpenFileDialogContext(win32->rootHwnd(), dialog, window);
    }

    static void refresh(Win32OpenFileDialogContext *ctx, const loka::app::scene::LayoutState &)
    {
      ctx->presentIfNeeded();
    }

    static void afterAttach(Win32OpenFileDialogContext *ctx)
    {
      // Keep presentation in the shared after-attach slot; see RetainedNodeHandler.
      ctx->presentIfNeeded();
    }
  };

  Win32OpenFileDialogNodeHandler gWin32OpenFileDialogNodeHandler;
} // namespace

UINT Win32OpenFileDialogContext::deferredResultMessage()
{
  return loka::win32::DialogResultWakeMessage();
}

bool Win32OpenFileDialogContext::handlePostedResultMessage(UINT message, WPARAM, LPARAM)
{
  if (message != loka::win32::DialogResultWakeMessage())
  {
    return false;
  }
  // A wake carries no entry identity and never invokes application code.
  return true;
}

Win32OpenFileDialogContext::Win32OpenFileDialogContext(HWND parent, loka::app::OpenFileDialogNode *node,
                                                     Win32Window *window)
    : parent_(parent), node_(node), transport_(window ? &window->dialogResults() : 0),
      presentation_(), registration_(0)
{
}

// Lifecycle/props sequencing deliberately mirrors Win32ConfirmDialogContext.
void Win32OpenFileDialogContext::onPropsApplied()
{
  if (this->registration_ && this->node_ && !this->registration_->matches(this->node_->props))
    this->detachOwnedDialog();
}

Win32OpenFileDialogContext::~Win32OpenFileDialogContext()
{
  this->detachOwnedDialog();
}

void Win32OpenFileDialogContext::readLifecycleFactOnAttach()
{
  if (this->node_ && this->node_->lifecycleFact() == loka::app::scene::NODE_FACT_ATTACHED)
  {
    this->applyAttachedPresentation();
  }
}

void Win32OpenFileDialogContext::onFactChanged(loka::app::scene::NodeLifecycleFact previous,
                                               loka::app::scene::NodeLifecycleFact next)
{
  (void)previous;
  if (next == loka::app::scene::NODE_FACT_ATTACHED)
  {
    this->applyAttachedPresentation();
  }
  else
  {
    // Retained detach abandons the old operation just like terminal retirement.
    this->applyDetachedPresentation();
  }
}

void Win32OpenFileDialogContext::applyAttachedPresentation()
{
  // Record intent here; afterAttach/refresh owns the presentation attempt.
  this->presentation_.markDetached();
}

void Win32OpenFileDialogContext::applyDetachedPresentation()
{
  this->presentation_.markDetached();
  this->detachOwnedDialog();
}

void Win32OpenFileDialogContext::presentIfNeeded()
{
  if (this->registration_ || !this->transport_ || !this->node_
      || this->node_->lifecycleFact() != loka::app::scene::NODE_FACT_ATTACHED)
    return;
  if (!this->presentation_.beginPresent())
    return;
  this->registration_ = this->transport_->reserve(this->node_->props);
  if (!this->registration_)
  {
    this->presentation_.markDetached();
    return;
  }
  this->presentDialog();
}

bool Win32OpenFileDialogContext::FilterBuffers::configure(const loka::app::FileDialogOptions &options,
                                                          OPENFILENAMEW &dialog)
{
  using namespace loka::app;
  const FileDialogFilter &filter = options.filter();
  static const wchar_t allFiles[] = L"All Files\0*.*\0";
  const bool saving = options.purpose() == FILE_DIALOG_SAVE;
  dialog.nFilterIndex = 1;
  dialog.lpstrDefExt = 0;
  switch (filter.kind())
  {
  case FILE_DIALOG_FILTER_KIND_MALFORMED_DOCUMENT_TYPE:
    return false;
  case FILE_DIALOG_FILTER_KIND_RAIL_DEFAULT:
    dialog.lpstrFilter = saving ? allFiles
        : L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0All Files\0*.*\0";
    return true;
  case FILE_DIALOG_FILTER_KIND_TEXT:
    dialog.lpstrFilter = saving ? L"Text\0*.txt\0All Files\0*.*\0" : L"All Files\0*.*\0Text\0*.txt\0";
    dialog.lpstrDefExt = saving ? L"txt" : 0;
    return true;
  case FILE_DIALOG_FILTER_KIND_DOCUMENT_TYPE:
    break;
  }

  const char *label = filter.documentLabel();
  const char *ext = filter.documentExtension();
  const std::size_t extLength = std::strlen(ext);
  if (extLength > FileDialogFilter::MAX_EXTENSION_BYTES)
    return false;
  const int labelUnits = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, label,
      static_cast<int>(std::strlen(label)), this->pairs, FileDialogFilter::MAX_LABEL_BYTES);
  const std::size_t allFilesUnits = sizeof(allFiles) / sizeof(allFiles[0]);
  // Three units separate label and extension (NUL, '*', '.'). The pattern ends in NUL.
  const std::size_t pairUnits = static_cast<std::size_t>(labelUnits) + 3 + extLength + 1 + allFilesUnits;
  if (labelUnits == 0 || pairUnits > sizeof(this->pairs) / sizeof(this->pairs[0]))
    return false;

  wchar_t *next = this->pairs + labelUnits;
  *next++ = L'\0';
  *next++ = L'*';
  *next++ = L'.';
  for (std::size_t i = 0; i < extLength; ++i)
    this->extension[i] = static_cast<wchar_t>(ext[i]);
  this->extension[extLength] = L'\0';
  std::wmemcpy(next, this->extension, extLength + 1);
  std::wmemcpy(next + extLength + 1, allFiles, allFilesUnits);

  dialog.lpstrFilter = this->pairs;
  dialog.lpstrDefExt = saving ? this->extension : 0;
  return true;
}

int Win32OpenFileDialogContext::configureOpenDialog(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                                                    wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog)
{
  buffer[0] = L'\0';
  dialog.lpstrFile = buffer;
  dialog.nMaxFile = MAX_PATH;
  dialog.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
  return filters.configure(options, dialog) ? 0 : loka::app::FILE_DIALOG_ERROR_MALFORMED_DOCUMENT_TYPE;
}

int Win32OpenFileDialogContext::configureSaveDialog(const loka::app::FileDialogOptions &options, FilterBuffers &filters,
                                                    wchar_t (&buffer)[MAX_PATH], OPENFILENAMEW &dialog)
{
  ZeroMemory(buffer, sizeof(buffer));
  if (!filters.configure(options, dialog))
    return loka::app::FILE_DIALOG_ERROR_MALFORMED_DOCUMENT_TYPE;
  std::wstring defaultName;
  if (!loka::win32::MaterializeWideString(options.defaultName(), defaultName)
      || defaultName.size() >= MAX_PATH)
    return FNERR_INVALIDFILENAME;

  // A default is a basename, never a path. Empty lets the user supply a name.
  // Native validation still owns reserved device names and destination validity.
  for (std::size_t i = 0; i < defaultName.size(); ++i)
  {
    const wchar_t unit = defaultName[i];
    if (unit < L' ' || unit == L'<' || unit == L'>' || unit == L':' || unit == L'"'
        || unit == L'/' || unit == L'\\' || unit == L'|' || unit == L'?' || unit == L'*')
      return FNERR_INVALIDFILENAME;
  }
  if (!defaultName.empty()
      && (defaultName[defaultName.size() - 1] == L'.' || defaultName[defaultName.size() - 1] == L' '))
    return FNERR_INVALIDFILENAME;

  defaultName.copy(buffer, defaultName.size());
  dialog.lpstrFile = buffer;
  dialog.nMaxFile = MAX_PATH;
  dialog.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
  return 0;
}

void Win32OpenFileDialogContext::presentDialog()
{
  loka::app::DialogResultTransport::ReturnPort port(this->registration_);
  const HWND parent = this->parent_;
  const loka::app::FileDialogOptions options = this->node_->props.options_;
  this->presentation_.markPresented();

  // The W dialog, not the A one: GetOpenFileNameA returns the path in the
  // process ANSI code page, and handing those bytes to loka::core::String --
  // which reads them as UTF-8 -- destroys a full-width path before anything
  // tries to open it (#15). Same failure family as the ANSI EDIT control in
  // #160: the logical String must be built from UTF-16, never from ANSI bytes.
  wchar_t buffer[MAX_PATH];
  FilterBuffers filters;

  OPENFILENAMEW ofn;
  ZeroMemory(&ofn, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = parent;
  const int setupError = options.purpose() == loka::app::FILE_DIALOG_SAVE
      ? configureSaveDialog(options, filters, buffer, ofn) : configureOpenDialog(options, filters, buffer, ofn);
  if (setupError)
  {
    queueDeferredResult(port, loka::app::FileChooserResult::Error(setupError));
    return;
  }

  BOOL accepted;
  {
    loka::win32::ThreadModalDialogScope threadModal(parent);
    accepted = options.purpose() == loka::app::FILE_DIALOG_SAVE
        ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
  }

  loka::app::FileChooserResult result;
  if (accepted)
  {
    const std::wstring selected(buffer);
    loka::file::File file = loka::win32::FileFromWidePath(selected.c_str(), selected.size());
    result = loka::app::FileChooserResult::File(file);
  }
  else
  {
    DWORD error = CommDlgExtendedError();
    if (error != 0)
    {
      result = loka::app::FileChooserResult::Error(static_cast<int>(error));
    }
    else
    {
      result = loka::app::FileChooserResult::Canceled();
    }
  }

  // Native return has only the revocable stack port; the context may be gone.
  queueDeferredResult(port, result);
}

void Win32OpenFileDialogContext::queueDeferredResult(loka::app::DialogResultTransport::ReturnPort &port,
                                                     const loka::app::FileChooserResult &result)
{
  loka::win32::QueueDeferredDialogResult(port, result);
}

void Win32OpenFileDialogContext::detachOwnedDialog()
{
  loka::app::DialogResultTransport::Registration *registration = this->registration_;
  this->registration_ = 0;
  delete registration;
}

void RegisterWin32OpenFileDialogNodeHandler(loka::app::scene::PlatformNodeHandlerRegistry &registry)
{
  registry.registerHandler(&gWin32OpenFileDialogNodeHandler);
}
