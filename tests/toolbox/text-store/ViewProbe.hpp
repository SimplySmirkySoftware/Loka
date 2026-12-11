#ifndef LOKA_TOOLBOX_TEST_VIEW_PROBE_HPP
#define LOKA_TOOLBOX_TEST_VIEW_PROBE_HPP
#include "unicode/MacTextEditorSubset.h"
namespace view_probe
{
  enum Interval
  {
    DISARMED,
    DETACH,
    COMMIT
  };
  extern Interval measuring;
  extern TXNObject oldObject;
  enum Preparation
  {
    ACCEPT,
    ATTACH_WINDOW,
    WRAP,
    PRIVILEGES,
    FRAME,
    SELECTION
  };
  extern Preparation refusal;
  extern unsigned injections, measuredReturns;
  extern WindowPtr visibleDestination;
  bool controls();
  void begin(Interval);
  bool finish();
  void forbid();
  void allow();
  bool forbidden();
} // namespace view_probe
extern "C" OSStatus TXNIsObjectAttachedToSpecificWindow(TXNObject, WindowRef, Boolean *);
#endif
