#ifndef LOKA_TOOLBOX_TEXT_PARKING_HPP
#define LOKA_TOOLBOX_TEXT_PARKING_HPP
#include <QDOffscreen.h>
#include <Windows.h>
#include "ToolboxEditWitness.hpp"
#include "app/text/TextStore.hpp"
/** Controller clock for parked text stores. Rows die before their native parent. */
class ToolboxTextParking
{
public:
  /** Selects the native window for MLTE and restores the caller's drawing environment. */
  class PortScope
  {
  public:
    explicit PortScope(const ToolboxTextParking &parking, WindowPtr window = 0)
    {
      GetGWorld(&this->port_, &this->device_);
      if (window)
        SetPort(window);
      else
        SetGWorld(reinterpret_cast<CGrafPtr>(parking.window()), GetMainDevice());
    }
    ~PortScope()
    {
      SetGWorld(this->port_, this->device_);
    }

  private:
    PortScope(const PortScope &);
    PortScope &operator=(const PortScope &);
    CGrafPtr port_;
    GDHandle device_;
  };

  ToolboxTextParking()
      : window_(0)
  {
  }
  ~ToolboxTextParking()
  {
    this->destroy();
  }
  loka::app::scene::TextStoreBirth ensure();
  const ToolboxEditWitness &editWitness() const
  {
    return this->editWitness_;
  }
  WindowPtr window() const
  {
    return this->window_;
  }
  loka::app::scene::TextStoreLedger &ledger()
  {
    return this->ledger_;
  }
  /** Ordinary controller safe point; visits only this controller's retired rows. */
  void drain()
  {
    if (this->ledger_.hasRetired())
    {
      PortScope port(*this);
      this->ledger_.drain();
    }
  }
  /** Idempotent shutdown while the derived controller still answers retire doors. */
  void destroy();

private:
  ToolboxTextParking(const ToolboxTextParking &);
  ToolboxTextParking &operator=(const ToolboxTextParking &);
  // Like Win32TextParking, the controller creates this lazily and drains rows before disposal.
  // The Window Manager lists it, but Loka never registers it with its window group.
  WindowPtr window_;
  const ToolboxEditWitness editWitness_;
  loka::app::scene::TextStoreLedger ledger_;
};
#endif
