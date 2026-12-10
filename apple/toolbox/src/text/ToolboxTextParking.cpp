#include "ToolboxTextParking.hpp"
using namespace loka::app::scene;

TextStoreBirth ToolboxTextParking::ensure()
{
  if (this->world_)
    return TEXT_STORE_BORN;
  Rect bounds = {0, 0, 32, 32};
  GWorldPtr world = 0;
  const OSErr status = NewGWorld(&world, 32, &bounds, 0, 0, 0);
  if (status != noErr || !world)
    return status == memFullErr ? TEXT_STORE_REFUSED_ALLOCATION : TEXT_STORE_REFUSED_UNSUPPORTED;
  // MLTE can draw during file import and while its objects are parked here.
  PixMapHandle pixels = GetGWorldPixMap(world);
  if (!pixels || !LockPixels(pixels))
  {
    DisposeGWorld(world);
    return TEXT_STORE_REFUSED_ALLOCATION;
  }
  this->world_ = world;
  return TEXT_STORE_BORN;
}

void ToolboxTextParking::destroy()
{
  this->ledger_.retireAll();
  this->drain();
  if (this->world_)
  {
    UnlockPixels(GetGWorldPixMap(this->world_));
    DisposeGWorld(this->world_);
    this->world_ = 0;
  }
}
