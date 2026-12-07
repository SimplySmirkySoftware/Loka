#ifndef LOKA_TOOLBOX_TEXT_PARKING_HPP
#define LOKA_TOOLBOX_TEXT_PARKING_HPP
#include <QDOffscreen.h>
#include "app/text/TextStore.hpp"
/** Controller clock for parked text stores. Rows die before their native parent. */
class ToolboxTextParking
{
public:
  /** Selects the live parking world for a birth and restores the caller's drawing environment. */
  class PortScope
  {
  public:
    explicit PortScope(const ToolboxTextParking &parking, WindowPtr window = 0)
    {
      GetGWorld(&this->port_, &this->device_);
      if (window)
        SetPort(window);
      else
        SetGWorld(parking.world(), 0);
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
      : world_(0)
  {
  }
  ~ToolboxTextParking()
  {
    this->destroy();
  }
  loka::app::scene::TextStoreBirth ensure();
  GWorldPtr world() const
  {
    return this->world_;
  }
  loka::app::scene::TextStoreLedger &ledger()
  {
    return this->ledger_;
  }
  /** Ordinary controller safe point; visits only this controller's retired rows. */
  void drain()
  {
    this->ledger_.drain();
  }
  /** Idempotent shutdown while the derived controller still answers retire doors. */
  void destroy();

private:
  ToolboxTextParking(const ToolboxTextParking &);
  ToolboxTextParking &operator=(const ToolboxTextParking &);
  // Twin of Win32TextParking. MLTE parks its objects on an offscreen port.
  GWorldPtr world_;
  loka::app::scene::TextStoreLedger ledger_;
};
#endif
