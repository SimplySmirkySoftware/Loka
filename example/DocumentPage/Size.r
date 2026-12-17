// SIZE partition for the Classic build of the field guide example.
// Measured need (MAME maciix, 2026-12-17, document page 28): 623.4K = peak live
// heap 575068 B + stack/A5/zone 63280 B. The peak is at launch (the document's
// nodes and the 480 x 320 picture from PICTURES.LRP); scrolling to the end and
// back does not raise it.
// Rerun tests/toolbox/measure-example-heaps.sh fieldguide after a size-relevant change.
// 68K: minimum = need x 1.1 rounded up to 32K, preferred = need x 1.5 rounded up to 64K.
#include "Processes.r"
#include "LokaClassicTarget.r"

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
	notHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
#if TARGET_API_MAC_CARBON
	/* The example has no Carbon target; the branch keeps the shape the
	   measurement rail reads. */
	1024 * 1024,
	1024 * 1024
#elif LOKA_CLASSIC_68K
	960 * 1024,	/* preferred */
	704 * 1024	/* minimum */
#else
	/* PPC is build-verified only and unmeasured. With virtual memory off the
	   Process Manager adds the code fragment to this partition; the values
	   are the 68K need plus the whole PEF file (899197 B, an upper bound of
	   the fragment), rounded up. */
	2048 * 1024,	/* preferred */
	1536 * 1024	/* minimum */
#endif
};
