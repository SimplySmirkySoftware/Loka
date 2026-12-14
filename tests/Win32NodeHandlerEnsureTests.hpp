#ifndef LOKA_TESTS_WIN32_NODE_HANDLER_ENSURE_TESTS_HPP
#define LOKA_TESTS_WIN32_NODE_HANDLER_ENSURE_TESTS_HPP

void testWin32NodeHandlerEnsureContract();
void testWin32TextFontTable();
void testWin32UnderlineFontMetrics();
void testWin32UnderlineTextProjection();
void testWin32UnderlineEmptyFamilyFallback();
void testWin32UnderlineDpiReplacement();
void testWin32UnderlineReplacementFailure();
void testWin32UnderlineInitialFailure();

void testWin32PlainTextWrappedLines();
void testWin32PlainTextWrapWidthAtPlacement();


void testWin32AttributedTextPerRunProjection();
void testWin32AttributedTextAllocationFailure();
void testWin32AttributedTextLiveDpiChange();

void testWin32AttributedTextPaintRouting();

void testWin32NaturalWidthRetry();
void testWin32NaturalQueryTimerOutcomes();
void testWin32ButtonNaturalWidthAnswer();
void testWin32IntrinsicImageNaturalWidthAnswer();
void testWin32RibbonNaturalWidthTraversal();
void testWin32NaturalWidthDirectRow();

void testWin32AttributedTextInksAndAdditivity();

void testWin32TextNaturalWidthAnswer();
void testWin32SmallLabelNaturalWidth();
void testWin32RibbonGroupNaturalWidthTraversal();
void testWin32RibbonGroupEdgesEnsureGeometryAndLifecycle();

void testWin32ButtonNativeHeightColumn();
void testWin32ButtonNativeHeightCenteredRow();
void testWin32ButtonDeclinedHeightKeepsRowAligned();

void testWin32ContainerGapLeafExits();
void testWin32ContainerGapColumnAndPassThrough();
void testWin32ImageViewEmptyIntrinsicColumnGeometry();
void testWin32ImageViewAutoAndValidIntrinsicColumnGeometry();
void testWin32LiveImageColumnAspectRelayout();
void testWin32ContainerGapNoSeats();

void testWin32ContainerGapBox();

void testWin32ContainerGapRow();

void testWin32TextCreationRefusalAndRetry();
void testWin32ButtonCreationRefusalAndRetry();
void testWin32CellCreationRefusalAndRetry();
void testWin32EditTextCreationRefusalAndRetry();
void testWin32ImageViewCreationRefusalAndRetry();
void testWin32PopupMenuCreationRefusalAndRetry();
void testWin32TextEditorCreationRefusalAndRetry();
void testWin32RibbonGroupEdgeCreationRefusalAndRetry();
void testWin32AttributedTextCreationRefusalAndRetry();

void testWin32GapDoorColumnFragment();
void testWin32GapDoorBoxSiblingIsolation();
void testWin32GapDoorZStackReset();
void testWin32GapDoorGridReset();
void testWin32GapDoorScrollViewResetAndSiblingIsolation();
void testWin32GapDoorUnspecifiedColumnReset();
void testWin32GapDoorRegisteredColumnBridge();
void testWin32GapDoorRowFragment();
void testWin32GapDoorRootFragment();

void testWin32GapDoorScrollViewContent();

void testWin32CardBandCreationRefusalAndRetry();
void testWin32CardBandsLifecycleAndRepaint();
void testWin32CardBandPaintOnlyClassification();

void testWin32TextEnvironmentCompletion();
void testWin32TextHeight();
void testWin32TextFamilyDpiReplacement();
void testWin32TextFamilyGeometry();

void testWin32TextNaturalHeightAlignedRow();
void testWin32TextNaturalHeightAnswersAndDeclines();

void testWin32LinkHitGeometry();
void testWin32LinkHitCleanup();

#endif // LOKA_TESTS_WIN32_NODE_HANDLER_ENSURE_TESTS_HPP
