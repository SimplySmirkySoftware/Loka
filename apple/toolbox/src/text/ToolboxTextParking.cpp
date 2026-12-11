#include "ToolboxTextParking.hpp"
using namespace loka::app::scene;

TextStoreBirth ToolboxTextParking::ensure()
{
  if (this->window_)
    return TEXT_STORE_BORN;
  Rect bounds = {0, 0, 32, 32};
  const unsigned char emptyTitle[] = {0};
  CGrafPtr caller;
  GDHandle device;
  GetGWorld(&caller, &device);
  this->window_ = NewCWindow(0, &bounds, emptyTitle, false, plainDBox, (WindowPtr)0 /* rear */, false, 0);
  SetGWorld(caller, device);
  return this->window_ ? TEXT_STORE_BORN : TEXT_STORE_REFUSED_ALLOCATION;
}

void ToolboxTextParking::destroy()
{
  this->ledger_.retireAll();
  this->drain();
  if (this->window_)
  {
    DisposeWindow(this->window_);
    this->window_ = 0;
  }
}
