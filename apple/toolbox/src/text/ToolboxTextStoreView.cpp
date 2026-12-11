#include "ToolboxTextStore.hpp"
#include "ToolboxPortScope.hpp"
#include "ToolboxTextParking.hpp"
#include "app/text/TextViewValues.hpp"
using namespace loka::app;

OSStatus ToolboxTextStore::attachToWindow(TXNObject object, WindowPtr window)
{
  return TXNAttachObjectToWindow(object, reinterpret_cast<GWorldPtr>(window), true);
}

void ToolboxTextStore::focus(bool focused)
{
  TXNFocus(this->object_, focused);
}
void ToolboxTextStore::draw()
{
  TXNDraw(this->object_, 0);
}
bool ToolboxTextStore::place(const Rect &rect)
{
  TXNSetFrameBounds(this->object_, rect.top, rect.left, rect.bottom, rect.right, this->frame_);
  Rect actual;
  TXNGetViewRect(this->object_, &actual);
  return EqualRect(&rect, &actual);
}
bool ToolboxTextStore::privileges(bool readOnly)
{
  TXNControlTag tag = kTXNIOPrivilegesTag;
  TXNControlData value;
  value.uValue = readOnly ? kTXNReadOnly : kTXNReadWrite;
  return TXNSetTXNObjectControls(this->object_, false, 1, &tag, &value) == noErr;
}
bool ToolboxTextStore::prepare(WindowPtr window,
                               ToolboxTextParking &parking,
                               const Rect &rect,
                               const TextViewPresentation &presentation)
{
  ToolboxPortScope port(window);
  TXNOffset start, end;
  TXNControlTag tag = kTXNWordWrapStateTag;
  TXNControlData wrap;
  wrap.uValue = presentation.wrap() ? kTXNAutoWrap : kTXNNoAutoWrap;
  {
    ToolboxTextParking::PortScope parkedPort(parking);
    TXNGetSelection(this->object_, &start, &end);
    const SInt32 offscreen = -32000;
    TXNSetFrameBounds(this->object_,
                      offscreen,
                      offscreen,
                      offscreen + static_cast<long>(rect.bottom) - rect.top,
                      offscreen + static_cast<long>(rect.right) - rect.left,
                      this->frame_);
  }
  if (attachToWindow(this->object_, window) == noErr
      && TXNSetTXNObjectControls(this->object_, false, 1, &tag, &wrap) == noErr
      && this->privileges(presentation.readOnly()) && this->place(rect)
      && TXNSetSelection(this->object_, start, end) == noErr)
    return true;
  this->park(window, parking.window());
  return false;
}
void ToolboxTextStore::park(WindowPtr window, WindowPtr parkingWindow)
{
  ToolboxPortScope port(window);
  this->focus(false);
  const OSStatus status = attachToWindow(this->object_, parkingWindow);
  assert(status == noErr);
  (void)status;
}
