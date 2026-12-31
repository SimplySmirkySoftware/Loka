#include "Processes.r"
resource 'SIZE' (-1) {
  reserved, acceptSuspendResumeEvents, reserved, canBackground,
  doesActivateOnFGSwitch, backgroundAndForeground, dontGetFrontClicks,
  ignoreChildDiedEvents, is32BitCompatible, notHighLevelEventAware,
  onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
  reserved, reserved, reserved,
  // Preferred and minimum partitions are provisional until measured on the rig.
  8 * 1024 * 1024, 8 * 1024 * 1024
};
