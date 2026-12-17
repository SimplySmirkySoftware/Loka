// Provisional partition for both CPUs, pending measurement on Classic.
// 480 x 320 x 1 byte = 150 KiB decoded. Allow 64 KiB for the pack read.
// Budget 900 KiB for code (PPC PEF is 899197 bytes). The 1536 KiB minimum
// leaves 422 KiB for document layout, stack and heap; preferred adds 512 KiB.
#include "Processes.r"

resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	doesActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
#if TARGET_API_MAC_CARBON
	isHighLevelEventAware,
#else
	notHighLevelEventAware,
#endif
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	2048 * 1024,	/* preferred */
	1536 * 1024	/* minimum */
};
