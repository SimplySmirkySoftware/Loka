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
    SELECTION,
    ALLOW_FIRST_PRIVILEGE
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
// Test-only MLTE import alongside the subset declarations used by this vehicle.
extern "C" OSStatus TXNGetTXNObjectControls(TXNObject, ItemCount, TXNControlTag *, TXNControlData *);
extern "C" OSStatus TXNIsObjectAttachedToSpecificWindow(TXNObject, WindowRef, Boolean *);
#endif
