#ifndef LOKA_TESTS_MAC_SCROLL_VIEW_TESTS_HPP
#define LOKA_TESTS_MAC_SCROLL_VIEW_TESTS_HPP

void testMacRootClipAdmitsScrollView();
void testMacRootClipHasNoShortRangeChannel();
void testMacViewportClipShortRangeRefusalSkipsSubtree();
void testMacScrollViewViewportSizeNoOverflow();
void testMacScrollViewViewportSizeVerticalOverflow();
void testMacScrollViewViewportSizeBothOverflows();
void testMacScrollViewParentsChildrenToFlippedDocumentView();
void testMacScrollViewOffsetIsRelayoutInput();
void testMacScrollViewBoundsObservationPublishesOffsetFact();
void testMacScrollViewResizeReclampsOffsetOnce();
void testMacNestedScrollViewRefusesWithoutDisturbingOuterScope();
void testMacScrollViewButtonClickReachesLokaHandler();

void testMacScrollViewContainerGapsAndNoSeats();
void testMacScrollViewGappedOriginRefuses();

void testMacScrollViewHorizontalRangeAndScroller();
void testMacScrollViewMaximumSurvivesFractionalScale();
void testMacScrollViewCongruentWidthsLeaveNoHorizontalRange();
void testMacScrollViewRefusedWidenedLayoutKeepsDocumentWidth();
void testMacScrollViewScrollerStyleChangeRequestsRelayout();
void testMacScrollViewBoundsObservationPublishesBothAxes();
void testMacScrollViewRelayoutKeepsDocumentWidth();
void testMacScrollViewRefusedLayoutKeepsHorizontalMetrics();
void testMacScrollViewHorizontalScrollerShortensChildHeight();

void testMacScrollViewInsetsPlaceContentBelowTheTopInset();
void testMacScrollViewInsetsGrowTheHeightlessExtent();
void testMacScrollViewInsetsRefuseAnExtentAboveShort();

void testMacScrollRefusedViewport();
void testMacScrollRequestEnd();
void testMacScrollRequestEndAfterGrowth();
void testMacScrollRequestEndVerticalOnly();
void testMacScrollRequestEndFractionalReadback();
void testMacScrollRequestEndNarrowReplay();
void testMacScrollNativeDragNarrowReplay();
void testMacScrollRequestEndNarrowResize();
void testMacScrollRequestEndZeroRange();
void testMacScrollRequestBothAxesAndStoppedEcho();
void testMacScrollRequestMissingDocumentAtApply();
void testMacScrollRequestSmallDocument();
void testMacScrollRequestShrunkRowClamps();
void testMacScrollRequestShrunkRowRemovesRange();
void testMacScrollRequestOriginalMuteAndNativeControl();
void testMacScrollRequestAbsentXAndHeightless();
void testMacScrollRequestRefusedNestedVisit();
void testMacScrollRequestFirstVisit();
void testMacScrollRequestSceneBorrow();
void testMacScrollRequestDeferredMount();
void testMacScrollRequestPendingLayoutOuterBorrow();

#endif // LOKA_TESTS_MAC_SCROLL_VIEW_TESTS_HPP
