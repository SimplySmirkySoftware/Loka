#include "support/TextBufferFixture.hpp"
#include "app/nodes/controls/Card.hpp"
#include "support/Win32ImportRefusal.hpp"
#include "app/nodes/controls/EditText.hpp"
#include "context/Win32EditTextContext.hpp"
#include <cstdlib>
#include "support/LifecycleFactTestAccess.hpp"
#include "context/Win32RibbonGroupEdgeContext.hpp"
#include "context/Win32CardBandContext.hpp"
#include "support/TextEditorStateOwner.hpp"
#include "app/nodes/controls/TextEditor.hpp"
#include "Win32NodeHandlerEnsureTests.hpp"
#include "Win32Window.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "app/nodes/controls/Ribbon.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "platform/Win32String.hpp"
#include "platform/String.hpp"
#include <cwchar>

#include "support/ScrollViewSeat.hpp"
#include "support/TestVerify.hpp"
#include "support/RailTextLayoutFixture.hpp"
#include "support/LiveImageColumn.hpp"
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <windows.h>
#include "Win32BuiltInSupport.hpp"
#include "Win32PlatformLayoutTraversal.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/layout/FallbackControlMetrics.hpp"
#include "Win32SceneLayout.hpp"
#include "core/StateTracker.hpp"
#include "core/util/StateTrackerGuard.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/controls/ScrollBar.hpp"
#include "context/Win32ButtonContext.hpp"
#include "context/Win32TextEditorContext.hpp"
#include "context/Win32TextContext.hpp"
#include "app/nodes/nestable/Fragment.hpp"
#include "app/nodes/controls/Cell.hpp"
#include "app/nodes/controls/PopupMenu.hpp"
#include "app/RectSurface.hpp"
#include "context/Win32RetirableContext.hpp"
#include "app/ConfirmDialog.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/Grid.hpp"
#include "app/nodes/nestable/ZStack.hpp"
#include "app/nodes/nestable/ScrollView.hpp"
// After Win32TextEditorContext.hpp: MSVC reads RequestSettlement's 1u << FollowUp as
// ambiguous with Show's operator<<(const State<bool> &, ...) when Show.hpp comes first.
#include "app/nodes/nestable/Show.hpp"

namespace
{
  BOOL CALLBACK CountChildThunk(HWND, LPARAM lParam)
  {
    ++*reinterpret_cast<int *>(lParam);
    return TRUE;
  }

  int countChildWindows(HWND root)
  {
    int count = 0;
    EnumChildWindows(root, CountChildThunk, reinterpret_cast<LPARAM>(&count));
    return count;
  }

  HWND nthChildWindow(HWND parent, int index)
  {
    HWND child = GetWindow(parent, GW_CHILD);
    for (int i = 0; child && i < index; ++i)
      child = GetWindow(child, GW_HWNDNEXT);
    return child;
  }

  RECT childRectInParent(HWND child, HWND parent)
  {
    RECT r;
    GetWindowRect(child, &r);
    POINT tl = {r.left, r.top};
    POINT br = {r.right, r.bottom};
    ScreenToClient(parent, &tl);
    ScreenToClient(parent, &br);
    RECT out = {tl.x, tl.y, br.x, br.y};
    return out;
  }
  void verifyFixedColumnFitsAtBothScales()
  {
    using namespace loka::app;
    const int count = 3;
    const RailMetrics metrics[] = {RailMetrics(), loka::win32::DefaultRailMetrics()};
    for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
    {
      const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
      HWND root = CreateWindowExW(0, L"STATIC", L"column-fit", WS_POPUP, 0, 0,
                                  scale.clientLengthToNative(257).px,
                                  scale.clientLengthToNative(200).px,
                                  NULL, NULL, GetModuleHandle(NULL), NULL);
      LOKA_VERIFY(root != NULL);
      {
        Win32ScenePlatformController controller(root, scale);
        const int height = 2 * Win32SceneLayout::kRootInset + count * controller.rowLayoutMetrics().buttonHeight
                           + (count - 1) * Win32SceneLayout::kGap;
        LOKA_VERIFY(SetWindowPos(root, NULL, 0, 0, scale.clientLengthToNative(257).px,
                                scale.clientLengthToNative(height).px, SWP_NOMOVE | SWP_NOZORDER));
        RECT client;
        LOKA_VERIFY(GetClientRect(root, &client));
        LOKA_VERIFY(scale.clientCapacityToLu(client.right) == 257);
        LOKA_VERIFY(scale.clientCapacityToLu(client.bottom) == height);
        StackNode column((StackProps(STACK_AXIS_COLUMN)));
        ButtonNode *last = 0;
        for (int i = 0; i < count; ++i)
        {
          last = new ButtonNode(ButtonProps());
          column.addChild(last);
        }
        controller.onChange(&column, loka::app::scene::NODE_DIRTY_NONE, false);
        controller.relayoutNativeClientPixels(client.right, client.bottom);
        LOKA_VERIFY(countChildWindows(root) == count);
        Win32ButtonContext *context = static_cast<Win32ButtonContext *>(last->getContext());
        LOKA_VERIFY(context != 0);
        const RECT frame = childRectInParent(context->hwnd(), root);
        LOKA_VERIFY(frame.bottom == scale.projectEdge(height - Win32SceneLayout::kRootInset));
        LOKA_VERIFY(frame.bottom <= client.bottom);
        controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
  }
  // Native-measurement twin of the Mac pin: the shared fixture owns the
  // composition; this rail independently checks GDI measurements and HWNDs.
  void verifyTextColumnExtents()
  {
    using namespace loka::app;
    const RailMetrics defaults = loka::win32::DefaultRailMetrics();
    const RailMetrics metrics[] = {RailMetrics(), defaults};
    const char *strings[] = {"First", "First\nSecond"};
    const wchar_t *wideStrings[] = {L"First", L"First\nSecond"};
    for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
      for (int boxed = 0; boxed < 2; ++boxed)
        for (int sample = 0; sample < 2; ++sample)
        {
          const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
          HWND root = CreateWindowExW(0, L"STATIC", L"text-column", WS_POPUP, 0, 0,
                                      scale.clientLengthToNative(340).px,
                                      scale.clientLengthToNative(250).px,
                                      NULL, NULL, GetModuleHandleW(NULL), NULL);
          LOKA_VERIFY(root != NULL);
          {
            Win32ScenePlatformController controller(root, scale);
            RailTextLayoutFixture fixture(boxed != 0, strings[sample]);
            controller.onChange(&fixture.column, loka::app::scene::NODE_DIRTY_NONE, false);
            controller.relayout(0, 0);
            RECT client;
            LOKA_VERIFY(GetClientRect(root, &client));
            LOKA_VERIFY(scale.clientCapacityToLu(client.bottom) == 250);
            LOKA_VERIFY(countChildWindows(root) == (boxed ? 5 : 3));
            // Walk the root's children in creation order like the Mac twin
            // walks subviews: page, caption, [badge], button. The Button's
            // HWND anchors that order.
            // GetWindow(GW_CHILD) may list either creation order or z-order
            // (newest first); the Button's published HWND anchors which one.
            const int count = boxed ? 5 : 3;
            const int buttonIndex = boxed ? 3 : 2;
            Win32ButtonContext *buttonContext = static_cast<Win32ButtonContext *>(fixture.button->getContext());
            LOKA_VERIFY(buttonContext && buttonContext->hwnd());
            HWND button = buttonContext->hwnd();
            HWND page = 0;
            HWND caption = 0;
            if (nthChildWindow(root, buttonIndex) == button)
            {
              page = nthChildWindow(root, 0);
              caption = nthChildWindow(root, 1);
            }
            else if (nthChildWindow(root, count - 1 - buttonIndex) == button)
            {
              page = nthChildWindow(root, count - 1);
              caption = nthChildWindow(root, count - 2);
            }
            LOKA_VERIFY(page && caption && page != caption && caption != button);
            HDC dc = GetDC(page);
            LOKA_VERIFY(dc != NULL);
            HGDIOBJ previous = SelectObject(dc, controller.textFont(FontSize<18>()).font());
            TEXTMETRICW font;
            LOKA_VERIFY(GetTextMetricsW(dc, &font));
            const UINT flags = DT_LEFT | DT_NOPREFIX | DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL;
            // The fixed Box seats the page at 300 lu; otherwise it spans the client inside the root inset.
            const int pageWidth = boxed ? 300 : 340 - 2 * Win32SceneLayout::kRootInset;
            RECT oneLine = {0, 0, scale.nativeLength(0, pageWidth).px, 0};
            LOKA_VERIFY(DrawTextW(dc, L"First", -1, &oneLine, flags) > 0);
            RECT measured = {0, 0, scale.nativeLength(0, pageWidth).px, 0};
            LOKA_VERIFY(DrawTextW(dc, wideStrings[sample], -1, &measured, flags) > 0);
            SelectObject(dc, previous);
            ReleaseDC(page, dc);
            const int nativeHeight = measured.bottom - measured.top;
            const int singleHeight = oneLine.bottom - oneLine.top;
            LOKA_VERIFY(nativeHeight == (sample + 1) * singleHeight);
            const int fontHeight = scale.measurementToLu(font.tmHeight + font.tmExternalLeading);
            const int minimum = fontHeight > 20 ? fontHeight : 20;
            const int padded = scale.measurementToLu(nativeHeight) + 8;
            const int textHeight = padded > minimum ? padded : minimum;
            const int captionY = Win32SceneLayout::kRootInset + (boxed ? 170 : textHeight) + Win32SceneLayout::kGap;
            int captionHeight = 20;
            if (boxed)
            {
              TextNode *badge = fixture.caption->nextInComposition->asTextNode();
              Win32TextContext *badgeContext = static_cast<Win32TextContext *>(badge->getContext());
              LOKA_VERIFY(badgeContext && badgeContext->hwnd());
              const RECT badgeFrame = childRectInParent(badgeContext->hwnd(), root);
              captionHeight = scale.unprojectEdge(badgeFrame.bottom) - scale.unprojectEdge(badgeFrame.top);
            }
            const int buttonY = captionY + captionHeight + Win32SceneLayout::kGap;
            const RECT pageFrame = childRectInParent(page, root);
            const RECT expectedPage =
                scale
                    .projectFrame(
                        loka::core::Frame(Win32SceneLayout::kRootInset, Win32SceneLayout::kRootInset, pageWidth, textHeight))
                    .r;
            LOKA_VERIFY(EqualRect(&pageFrame, &expectedPage));
            LOKA_VERIFY(childRectInParent(caption, root).top == scale.projectEdge(captionY + (captionHeight - 20) / 2));
            const RECT buttonFrame = childRectInParent(button, root);
            LOKA_VERIFY(buttonFrame.top == scale.projectEdge(buttonY));
            const int buttonHeight = controller.rowLayoutMetrics().buttonHeight;
            LOKA_VERIFY(buttonFrame.bottom == scale.projectEdge(buttonY + buttonHeight));
            if (boxed)
              LOKA_VERIFY(buttonY == Win32SceneLayout::kRootInset + 170 + captionHeight + 2 * Win32SceneLayout::kGap);
            std::printf("  Win32 text extent: space=%d/%d boxed=%d lines=%d nativeText=%d "
                        "textLu=%d buttonLu=%d..%d framePx=%ld..%ld clientPx=%ld\n",
                        metrics[scaleIndex].spaceScale.num, metrics[scaleIndex].spaceScale.den,
                        boxed, sample + 1, nativeHeight, textHeight, buttonY, buttonY + buttonHeight,
                        buttonFrame.top, buttonFrame.bottom, client.bottom);
            controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
          }
          LOKA_VERIFY(DestroyWindow(root));
        }
  }
} // namespace

// Characterization for the per-cell ensure contract (#7 R1, moved out of
// Win32NodeContextMapper): a registered handler must (a) publish the created
// context through setContext, (b) reuse an existing context instead of
// materializing a second native window, and (c) route repeat ensures through
// the relayout path so the window follows the requested geometry. The
// attach-time lifecycle read is not discriminable headless (every Win32
// context creates its window WS_VISIBLE, and the read's distinct consumer is
// OpenFileDialog's presentIfNeeded, which cannot run in a test); that leg is
// covered by review plus the rig's Tutorial capture comparison.
void testWin32NodeHandlerEnsureContract()
{
  printf("\n==== [testWin32NodeHandlerEnsureContract] start ====\n");
  verifyFixedColumnFitsAtBothScales();
  verifyTextColumnExtents();
  HWND root = CreateWindowExW(
      0, L"STATIC", L"ensure-host", WS_OVERLAPPED, 0, 0, 320, 240, NULL, NULL, GetModuleHandle(NULL), NULL);
  assert(root);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    RegisterWin32BuiltInSupport(controller);

    // -- Button: full contract via the hwnd accessor --
    loka::app::ButtonProps buttonProps;
    loka::app::ButtonNode button(buttonProps);

    loka::app::scene::LayoutState state;
    state.x = 10;
    state.y = 20;
    state.width = 100;
    state.height = 30;
    LOKA_VERIFY(controller.prepareProjectedLayout(&button, state));

    Win32ButtonContext *ctx = static_cast<Win32ButtonContext *>(button.getContext());
    assert(ctx && "ensure must publish the created context through setContext");
    LOKA_VERIFY(ctx->hwnd() && IsWindow(ctx->hwnd()));
    RECT r = childRectInParent(ctx->hwnd(), root);
    assert(r.left == 10 && r.top == 20 && r.right - r.left == 100 && r.bottom - r.top == 30);
    const int childrenAfterFirstEnsure = countChildWindows(root);
    assert(childrenAfterFirstEnsure >= 1);

    // Second ensure with new geometry: same context, same window population,
    // window moved by the relayout path -- not recreated.
    state.x = 40;
    state.y = 50;
    state.width = 120;
    state.height = 40;
    LOKA_VERIFY(controller.prepareProjectedLayout(&button, state));
    LOKA_VERIFY(button.getContext() == ctx && "re-ensure must reuse the existing context, not recreate it");
    LOKA_VERIFY(countChildWindows(root) == childrenAfterFirstEnsure &&
           "re-ensure must not materialize another native window");
    r = childRectInParent(ctx->hwnd(), root);
    assert(r.left == 40 && r.top == 50 && r.right - r.left == 120 && r.bottom - r.top == 40 &&
           "re-ensure must route through relayout so the window follows the requested geometry");

    const HFONT font96 = reinterpret_cast<HFONT>(
        SendMessageW(ctx->hwnd(), WM_GETFONT, 0, 0));
    LOKA_VERIFY(font96);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(192));
    LOKA_VERIFY(controller.prepareProjectedLayout(&button, state));
    const HFONT font192 = reinterpret_cast<HFONT>(
        SendMessageW(ctx->hwnd(), WM_GETFONT, 0, 0));
    LOKA_VERIFY(font192 && font192 != font96
                && "a DPI change must replace each native control's message font");
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(192));
    LOKA_VERIFY(reinterpret_cast<HFONT>(
                    SendMessageW(ctx->hwnd(), WM_GETFONT, 0, 0)) == font192
                && "a matching DPI must retain the already-applied font");
    LOGFONTW releasedFont;
    ZeroMemory(&releasedFont, sizeof(releasedFont));
    LOKA_VERIFY(GetObjectW(font96, sizeof(releasedFont), &releasedFont) == 0
                && "the replaced controller-owned font must be released");
    r = childRectInParent(ctx->hwnd(), root);
    assert(r.left == 80 && r.top == 100
           && r.right - r.left == 240 && r.bottom - r.top == 80
           && "a DPI change must reproject the same logical child frame");
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(96));
    LOKA_VERIFY(controller.prepareProjectedLayout(&button, state));
    LOKA_VERIFY(GetObjectW(font192, sizeof(releasedFont), &releasedFont) == 0
                && "each later scale replacement must release its prior font");

    // -- Text: same contract on a second node kind (no hwnd accessor; the
    // child-window census carries the not-recreated leg) --
    loka::app::TextProps textProps;
    loka::app::TextNode text(textProps);
    state.x = 5;
    state.y = 100;
    state.width = 200;
    state.height = 16;
    LOKA_VERIFY(controller.prepareProjectedLayout(&text, state));
    loka::app::scene::NodeContext *textCtx = text.getContext();
    assert(textCtx && "ensure must publish the created context through setContext");
    const int childrenWithText = countChildWindows(root);
    assert(childrenWithText == childrenAfterFirstEnsure + 1);
    LOKA_VERIFY(controller.prepareProjectedLayout(&text, state));
    LOKA_VERIFY(text.getContext() == textCtx);
    LOKA_VERIFY(countChildWindows(root) == childrenWithText);

    // -- TextEditor: a retained Unicode multiline native control --
    loka::app::testing::TextEditorStateOwner editorState;
    loka::testing::TextBufferFixture editorLines;
    LOKA_VERIFY(editorLines.attach(&editorState.tracker, 256) == loka::core::ATTACH_OK);
    LOKA_VERIFY(editorLines.insert(0, loka::core::String("line")) == loka::core::EDIT_OK);
    loka::app::TextEditorNode editor((loka::app::TextEditorProps(editorLines, editorState.cursor)));
    LOKA_VERIFY(controller.prepareProjectedLayout(&editor, state));
    Win32TextEditorContext *editorContext = static_cast<Win32TextEditorContext *>(editor.getContext());
    LOKA_VERIFY(editorContext && IsWindowUnicode(editorContext->hwnd()));
    LOKA_VERIFY(controller.prepareProjectedLayout(&editor, state));
    LOKA_VERIFY(editor.getContext() == editorContext);
    // Card bands now install real retained painters in debug and release builds.
    const int beforeBands = countChildWindows(root);
    for (int role = 0; role < loka::app::CARD_BAND_COUNT; ++role)
    {
      loka::app::CardBandNode band(loka::app::CardBandProps(static_cast<loka::app::CardBandRole>(role)));
      LOKA_VERIFY(controller.prepareProjectedLayout(&band, state));
      loka::app::scene::NodeContext *acceptedBand = band.getContext();
      LOKA_VERIFY(controller.prepareProjectedLayout(&band, state));
      LOKA_VERIFY(band.getContext() == acceptedBand && acceptedBand != 0);
      LOKA_VERIFY(IsWindowUnicode(static_cast<Win32CardBandContext *>(acceptedBand)->hwnd()));
    }
    controller.drainNativeRetirements();
    LOKA_VERIFY(countChildWindows(root) == beforeBands);
    // -- ScrollBar: Win32 has no native context for it; the registered
    // refusal stub must answer (false, no context) without tripping the
    // registry-miss education assert -- a known unsupported kind is a typed
    // refusal, not an accident. Reaching this line in a Debug build IS the
    // no-abort discrimination.
    loka::app::ScrollBarProps scrollProps;
    loka::app::ScrollBarNode scrollBar(scrollProps);
    state.x = 5;
    state.y = 130;
    state.width = 120;
    state.height = 16;
    LOKA_VERIFY(!controller.prepareProjectedLayout(&scrollBar, state) &&
           "an unsupported kind must refuse, not project");
    LOKA_VERIFY(!scrollBar.getContext());
    LOKA_VERIFY(countChildWindows(root) == childrenWithText + 1 &&
           "a refusal must not materialize a native window");

    printf("  button ctx=%p reused, children stable at %d; text ctx reused; scrollbar refused\n",
           static_cast<void *>(ctx), childrenWithText);
    // Nodes leave scope before the controller: ~Node retires and releases the
    // contexts, which destroys their child windows while root is still alive.
  }
  DestroyWindow(root);
  printf("==== [testWin32NodeHandlerEnsureContract] PASSED ====\n");
}

namespace
{
  HWND projectFontText(Win32ScenePlatformController &controller, HWND root,
                       loka::app::TextNode &text, int width = 160)
  {
    loka::app::scene::LayoutState state;
    state.x = 0;
    state.y = 0;
    state.width = static_cast<short>(width);
    state.height = 20;
    LOKA_VERIFY(controller.prepareProjectedLayout(&text, state));
    HWND first = GetWindow(root, GW_CHILD);
    // CreateWindowExW places a new child at the bottom of the sibling Z-order.
    HWND child = first ? GetWindow(first, GW_HWNDLAST) : NULL;
    LOKA_VERIFY(child);
    return child;
  }

  HFONT readFont(HWND child, LOGFONTW &descriptor)
  {
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0, 0));
    LOKA_VERIFY(font);
    LOKA_VERIFY(GetObjectW(font, static_cast<int>(sizeof(descriptor)), &descriptor) != 0);
    return font;
  }

  int layoutFontText(Win32ScenePlatformController &controller, loka::app::TextNode &text)
  {
    loka::app::scene::LayoutState state;
    state.x = 0;
    state.y = 0;
    state.width = 160;
    state.height = 20;
    text.getContext()->layout(&controller, state);
    return state.height;
  }
}

void testWin32TextFontTable()
{
  using namespace loka::app;
  HWND root = CreateWindowExW(0, L"STATIC", L"font-host", WS_OVERLAPPED,
                              0, 0, 320, 240, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps plainProps("Font table sample text with enough words to wrap over several lines.");
    TextNode plain(plainProps);
    HWND plainWindow = projectFontText(controller, root, plain);
    LOGFONTW defaultDescriptor;
    LOKA_VERIFY(readFont(plainWindow, defaultDescriptor) == controller.displayFont());
    LOKA_VERIFY(layoutFontText(controller, plain) == loka::app::layout::FallbackControlMetrics::kTextHeight);

    // Undeclared Text keeps the native default; declared alignment selects a
    // STATIC type without combining it with SS_LEFTNOWORDWRAP's type bits.
    LOKA_VERIFY((GetWindowLongPtrW(plainWindow, GWL_STYLE) & SS_TYPEMASK) == SS_LEFT);
    const TextAlign alignments[] = {TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER, TEXT_ALIGN_RIGHT};
    for (int wraps = 0; wraps < 2; ++wraps)
      for (int ellipsis = 0; ellipsis < 2; ++ellipsis)
        for (int a = 0; a < 3; ++a)
        {
          TextProps alignedProps(plainProps);
          alignedProps.blockStyle_ = BlockStyle().wrap(wraps ? TEXT_WRAP_WORD : TEXT_WRAP_NONE)
              .truncation(ellipsis ? TEXT_TRUNCATION_ELLIPSIS : TEXT_TRUNCATION_CLIP).align(alignments[a]);
          TextNode aligned(alignedProps);
          HWND child = projectFontText(controller, root, aligned);
          const LONG_PTR style = GetWindowLongPtrW(child, GWL_STYLE);
          const LONG_PTR expected = a == 0 ? (wraps && ellipsis ? SS_LEFT : SS_LEFTNOWORDWRAP)
                                          : a == 1 ? SS_CENTER : SS_RIGHT;
          LOKA_VERIFY((style & SS_TYPEMASK) == expected);
          LOKA_VERIFY((style & SS_EDITCONTROL) == 0);
          LOKA_VERIFY((style & SS_NOPREFIX) != 0);
          LOKA_VERIFY((style & SS_ENDELLIPSIS) == (ellipsis ? SS_ENDELLIPSIS : 0));
          if (a == 0)
          {
            // Retained LEFT -> CENTER keeps the context, HWND and other flags.
            SetWindowLongPtrW(child, GWL_STYLE, style | SS_NOPREFIX);
            loka::app::scene::NodeContext *context = aligned.getContext();
            const int children = countChildWindows(root);
            aligned.props.blockStyle_.align(TEXT_ALIGN_CENTER);
            context->onPropsApplied();
            LOKA_VERIFY(projectFontText(controller, root, aligned) == child);
            LOKA_VERIFY(aligned.getContext() == context);
            LOKA_VERIFY(countChildWindows(root) == children);
            const LONG_PTR retained = GetWindowLongPtrW(child, GWL_STYLE);
            LOKA_VERIFY((retained & SS_TYPEMASK) == SS_CENTER);
            LOKA_VERIFY((retained & ~static_cast<LONG_PTR>(SS_TYPEMASK))
                        == ((style | SS_NOPREFIX) & ~static_cast<LONG_PTR>(SS_TYPEMASK)));
            // Retained CENTER -> undeclared restores the creation default type.
            aligned.props.blockStyle_ = BlockStyle();
            context->onPropsApplied();
            LOKA_VERIFY(projectFontText(controller, root, aligned) == child);
            LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_TYPEMASK) == SS_LEFT);
          }
        }

    TextProps largeProps(plainProps);
    largeProps.textStyle_ = FontSize<24>();
    TextNode largeMetrics(largeProps);
    HWND largeWindow = projectFontText(controller, root, largeMetrics);
    LOGFONTW descriptor;
    HFONT font96 = readFont(largeWindow, descriptor);
    LOKA_VERIFY(font96 != controller.displayFont());
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(24, 96, 96));
    LOKA_VERIFY(layoutFontText(controller, largeMetrics) > layoutFontText(controller, plain));

    TextProps boldProps(plainProps);
    boldProps.textStyle_ = Bold;
    TextNode bold(boldProps);
    HWND boldWindow = projectFontText(controller, root, bold);
    readFont(boldWindow, descriptor);
    LOKA_VERIFY(descriptor.lfWeight == FW_BOLD);
    LOKA_VERIFY(descriptor.lfHeight == defaultDescriptor.lfHeight);

    // A declared normal weight is a declaration, not bold.
    TextProps normalProps(plainProps);
    normalProps.textStyle_ = TextStyle().weight(TEXT_WEIGHT_NORMAL);
    TextNode normal(normalProps);
    readFont(projectFontText(controller, root, normal), descriptor);
    LOKA_VERIFY(descriptor.lfWeight != FW_BOLD);

    TextProps italicProps(plainProps);
    italicProps.textStyle_ = Italic;
    TextNode italic(italicProps);
    HWND italicWindow = projectFontText(controller, root, italic);
    readFont(italicWindow, descriptor);
    LOKA_VERIFY(descriptor.lfItalic != 0);

    // Same descriptor shares an admission-time handle, without lazy creation.
    TextNode same(largeProps);
    HWND sameWindow = projectFontText(controller, root, same);
    LOKA_VERIFY(readFont(sameWindow, descriptor) == font96);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(144));
    HFONT font144 = readFont(largeWindow, descriptor);
    LOKA_VERIFY(font144 != font96);
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(24, 144, 96));
    LOKA_VERIFY(GetObjectW(font96, static_cast<int>(sizeof(descriptor)), &descriptor) == 0);
    LOKA_VERIFY(readFont(plainWindow, descriptor) == controller.displayFont());
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(144));
    LOKA_VERIFY(readFont(largeWindow, descriptor) == font144);

    // Retained apply changes the existing STATIC. An unmounted fixture has
    // no Scene retry owner and must not synthesize a WM_SIZE message.
    MSG message;
    while (PeekMessageW(&message, root, WM_SIZE, WM_SIZE, PM_REMOVE)) {}
    largeMetrics.props.textStyle_ = FontSize<12>() + Bold + Italic;
    largeMetrics.getContext()->onPropsApplied();
    LOKA_VERIFY(readFont(largeWindow, descriptor) != font144);
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(12, 144, 96));
    LOKA_VERIFY(descriptor.lfWeight == FW_BOLD && descriptor.lfItalic != 0);
    LOKA_VERIFY(!PeekMessageW(&message, root, WM_SIZE, WM_SIZE, PM_REMOVE));
    largeMetrics.props.textStyle_ = TextStyle();
    largeMetrics.getContext()->onPropsApplied();
    LOKA_VERIFY(readFont(largeWindow, descriptor) == controller.displayFont());

    // Layout is also the live-style projection path; it must not need props apply.
    largeMetrics.props.textStyle_ = FontSize<24>();
    layoutFontText(controller, largeMetrics);
    LOKA_VERIFY(readFont(largeWindow, descriptor) == font144);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(96));
    TextProps wrappedProps(plainProps);
    wrappedProps.blockStyle_.wrap(TEXT_WRAP_WORD);
    TextNode wrapped(wrappedProps);
    projectFontText(controller, root, wrapped);
    wrappedProps.textStyle_ = FontSize<24>();
    TextNode wrappedLarge(wrappedProps);
    HWND wrappedLargeWindow = projectFontText(controller, root, wrappedLarge);
    LOKA_VERIFY(layoutFontText(controller, wrappedLarge) > layoutFontText(controller, wrapped));
    loka::app::scene::LayoutState repeated;
    repeated.width = 160;
    wrappedLarge.layout(&controller, repeated);
    const short measuredHeight = repeated.height;
    repeated.x = 9;
    repeated.y = 27;
    LOKA_VERIFY(controller.prepareProjectedLayout(&wrappedLarge, repeated));
    wrappedLarge.layout(&controller, repeated);
    LOKA_VERIFY(repeated.height == measuredHeight);
    RECT repeatedFrame;
    LOKA_VERIFY(GetWindowRect(wrappedLargeWindow, &repeatedFrame));
    MapWindowPoints(NULL, root, reinterpret_cast<POINT *>(&repeatedFrame), 2);
    LOKA_VERIFY(repeatedFrame.left == controller.displayScale().nativeEdge(repeated.x).px);
    LOKA_VERIFY(repeatedFrame.top == controller.displayScale().nativeEdge(repeated.y).px);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(144));
    LOKA_VERIFY(GetClientRect(wrappedLargeWindow, &repeatedFrame) && IsRectEmpty(&repeatedFrame));
    wrappedLarge.layout(&controller, repeated);
    LOKA_VERIFY(repeated.height > 0);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(96));

    loka::core::PushStateTracker tracker;
    loka::core::MutableState<TextStyle> liveStyle((FontSize<12>()));
    TextProps liveProps(plainProps);
    liveProps.textStyleState_ = &liveStyle;
    TextNode liveText(liveProps);
    HWND liveWindow = projectFontText(controller, root, liveText);
    readFont(liveWindow, descriptor);
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(12, 96, 96));
    {
      loka::core::StateTrackerGuard guard(&tracker);
      liveStyle.set(FontSize<24>() + Italic);
    }
    layoutFontText(controller, liveText);
    readFont(liveWindow, descriptor);
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(24, 96, 96));
    LOKA_VERIFY(descriptor.lfItalic != 0);
  }
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(144, loka::app::RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps props("Admission at 150 percent");
    props.textStyle_ = FontSize<24>();
    TextNode text(props);
    HWND child = projectFontText(controller, root, text);
    LOGFONTW descriptor;
    readFont(child, descriptor);
    LOKA_VERIFY(descriptor.lfHeight == -MulDiv(24, 144, 96));
  }
  DestroyWindow(root);
}


#include "context/Win32AttributedTextContext.hpp"
#include "support/LokaAllocFailure.hpp"
#include <climits>

namespace loka
{
  namespace testing
  {
    class Win32AttributedTextAccess
    {
    public:
      static HitAnswer prepare(Win32AttributedTextContext &context, POINT point, LinkHit &hit)
      {
        return context.prepareLinkHit(point, hit);
      }

      static const Win32AttributedTextTable &table(const Win32AttributedTextContext &context)
      {
        return context.links_.table();
      }
      static bool hasNode(const Win32AttributedTextContext &context)
      {
        return context.node_ != 0;
      }
      static bool known(const Win32AttributedTextContext &context)
      {
        return context.presented_.isKnown();
      }
      static void draw(Win32AttributedTextContext &context, HDC dc, const RECT &rect)
      {
        context.draw(dc, rect);
      }
      static bool constraint(const Win32AttributedTextTable &table, int &out)
      {
        return table.measurement_.queryConstraint(out);
      }
      static std::size_t fontCount(const Win32AttributedTextTable &table)
      {
        return table.fonts_.size();
      }
      static HFONT font(const Win32AttributedTextTable &table, std::size_t i)
      {
        return table.fonts_[i];
      }
      static WCHAR unit(const Win32AttributedTextTable &table, std::size_t i)
      {
        return table.units_[i];
      }
      static std::size_t unitCount(const Win32AttributedTextTable &table)
      {
        return table.units_.size();
      }
      static const loka::app::TextLineMetrics &metrics(const Win32AttributedTextTable &table, std::size_t i)
      {
        return table.metrics_[i];
      }
      static Win32AttributedTextContext *fromWindow(HWND hwnd)
      {
        return reinterpret_cast<Win32AttributedTextContext *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
      }
    };
  } // namespace testing
} // namespace loka
namespace
{
  typedef loka::testing::Win32AttributedTextAccess AttributedAccess;
  loka::app::scene::LayoutState attributedSeat(short width)
  {
    loka::app::scene::LayoutState state;
    state.x = 1;
    state.y = 3;
    state.width = width;
    state.height = 80;
    return state;
  }
  int measureSpan(HWND hwnd, HFONT font, const wchar_t *text, int count)
  {
    HDC dc = GetDC(hwnd);
    LOKA_VERIFY(dc);
    HGDIOBJ previous = SelectObject(dc, font);
    SIZE size;
    LOKA_VERIFY(GetTextExtentExPointW(dc, text, count, INT_MAX, NULL, NULL, &size));
    SelectObject(dc, previous);
    ReleaseDC(hwnd, dc);
    return size.cx;
  }
  HWND attributedHost()
  {
    HWND root = CreateWindowExW(
        0, L"STATIC", L"attributed-host", WS_POPUP, 0, 0, 600, 400, NULL, NULL, GetModuleHandleW(NULL), NULL);
    LOKA_VERIFY(root);
    return root;
  }
} // namespace
void testWin32AttributedTextPerRunProjection()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = attributedHost();
  {
    const loka::win32::Win32DisplayScale scale(144, RailMetrics());
    Win32ScenePlatformController controller(root, scale);
    LOKA_VERIFY(controller.textShaping() == PER_RUN);
    RefusedNodeHandler replacement(NodeTypeToken<AttributedTextNode>());
    LOKA_VERIFY(!controller.registerNodeHandler(&replacement));
    const AttributedString value = Styled("a ab", FontSize<12>() + Bold) + Styled("cd", FontSize<24>() + Italic);
    AttributedTextNode node((AttributedText(value) + BlockStyle().wrap(TEXT_WRAP_WORD)).props);
    const int wordWidth = measureSpan(root, controller.textFont(FontSize<12>() + Bold).font(), L"ab", 2)
                          + measureSpan(root, controller.textFont(FontSize<24>() + Italic).font(), L"cd", 2);
    // Choose odd logical width at odd origin: origin-free rounding differs.
    short width = static_cast<short>(scale.measurementToLu(wordWidth) + 2);
    if (!(width & 1))
      ++width;
    LayoutState state = attributedSeat(width);
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    Win32AttributedTextContext *context = static_cast<Win32AttributedTextContext *>(node.getContext());
    LOKA_VERIFY(context && context->paintHwnd());
    context->layout(&controller, state);
    const Win32AttributedTextTable &table = AttributedAccess::table(*context);
    LOKA_VERIFY(table.valid() && table.lines().lineCount() == 2);
    LOKA_VERIFY(table.lines().line(1).fragmentCount == 2);
    const TextLineRecord &mixed = table.lines().line(1);
    const TextLineMetrics &smallMetrics = AttributedAccess::metrics(table, 0);
    const TextLineMetrics &largeMetrics = AttributedAccess::metrics(table, 1);
    LOKA_VERIFY(mixed.metrics.ascent == (smallMetrics.ascent > largeMetrics.ascent ? smallMetrics.ascent : largeMetrics.ascent));
    LOKA_VERIFY(mixed.metrics.descent == (smallMetrics.descent > largeMetrics.descent ? smallMetrics.descent : largeMetrics.descent));
    LOKA_VERIFY(mixed.width == wordWidth);
    RECT native = childRectInParent(context->paintHwnd(), root);
    LOKA_VERIFY(native.left == scale.projectEdge(1));
    LOKA_VERIFY(native.right - native.left == scale.nativeLength(1, 1 + width).px);
    LOKA_VERIFY(scale.nativeLength(1, 1 + width).px != scale.projectLength(width));
    const int expectedHeight =
        scale.measurementToLu(smallMetrics.ascent + smallMetrics.descent + smallMetrics.leading)
        + scale.measurementToLu(mixed.metrics.ascent + mixed.metrics.descent + mixed.metrics.leading);
    LOKA_VERIFY(state.height == expectedHeight);
    HWND child = context->paintHwnd();
    state = attributedSeat(width * 3);
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    LOKA_VERIFY(node.getContext() == context && context->paintHwnd() == child);
    context->layout(&controller, state);
    LOKA_VERIFY(table.lines().lineCount() == 1);

    // Supply the ground that a parent paint provides on a real window, then
    // discriminate partial history and saved GDI attributes offscreen.
    HDC windowDC = GetDC(root);
    HDC dc = CreateCompatibleDC(windowDC);
    HBITMAP bitmap = CreateCompatibleBitmap(windowDC, 400, 200);
    LOKA_VERIFY(dc && bitmap);
    HGDIOBJ previous = SelectObject(dc, bitmap);
    RECT rect = {0, 0, 400, 200};
    IntersectClipRect(dc, 0, 0, 400, 200);
    SetTextAlign(dc, TA_RIGHT | TA_TOP);
    SetBkMode(dc, OPAQUE);
    LOKA_VERIFY(FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))));
    AttributedAccess::draw(*context, dc, rect);
    LOKA_VERIFY(GetTextAlign(dc) == (TA_RIGHT | TA_TOP) && GetBkMode(dc) == OPAQUE);
    LOKA_VERIFY(AttributedAccess::known(*context));
    bool ink = false;
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < 200; ++x)
        if (GetPixel(dc, x, y) != RGB(255, 255, 255))
          ink = true;
    LOKA_VERIFY(ink);
    // Compare actual ink translations on the same GDI surface. Bearings stay
    // constant; the line offset must use this rail's measured painted width.
    int leftInk = 400;
    const TextAlign alignments[] = {TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER, TEXT_ALIGN_RIGHT};
    for (int a = 0; a < 3; ++a)
    {
      node.props.blockStyle_.align(alignments[a]);
      context->onPropsApplied();
      state = attributedSeat(width * 3);
      context->layout(&controller, state);
      LOKA_VERIFY(table.lines().lineCount() == 1 && table.lines().line(0).width < 400);
      LOKA_VERIFY(FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))));
      AttributedAccess::draw(*context, dc, rect);
      int firstInk = 400;
      for (int y = 0; y < 80; ++y)
        for (int x = 0; x < firstInk; ++x)
          if (GetPixel(dc, x, y) != RGB(255, 255, 255))
            firstInk = x;
      LOKA_VERIFY(firstInk < 400);
      if (a == 0)
        leftInk = firstInk;
      const int slack = 400 - table.lines().line(0).width;
      LOKA_VERIFY(firstInk == leftInk + (a == 0 ? 0 : a == 1 ? slack / 2 : slack));
    }
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    LOKA_VERIFY(context->queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);
    // A successful partial repaint of the same value at the same seat keeps the
    // known presentation; a partial paint never establishes it (host pins).
    IntersectClipRect(dc, 0, 0, 10, 10);
    AttributedAccess::draw(*context, dc, rect);
    LOKA_VERIFY(AttributedAccess::known(*context));
    SelectClipRgn(dc, NULL);
    IntersectClipRect(dc, 0, 0, 400, 200);
    node.props = AttributedTextProps(AttributedString());
    context->onPropsApplied();
    state = attributedSeat(width);
    context->layout(&controller, state);
    // Empty text preserves supplied ground, including nonwhite ground.
    LOKA_VERIFY(FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))));
    AttributedAccess::draw(*context, dc, rect);
    LOKA_VERIFY(AttributedAccess::known(*context));
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < 200; ++x)
        LOKA_VERIFY(GetPixel(dc, x, y) == RGB(0, 0, 0));
    SelectObject(dc, previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(root, windowDC);

    node.props = AttributedTextProps(Styled("\xef\xbc\xa1\xf0\x9f\x98\x80", FontSize<12>()));
    context->onPropsApplied();
    state = attributedSeat(width);
    context->layout(&controller, state);
    LOKA_VERIFY(AttributedAccess::unitCount(table) == 3);
    LOKA_VERIFY(AttributedAccess::unit(table, 0) == 0xff21);
    LOKA_VERIFY(AttributedAccess::unit(table, 1) == 0xd83d && AttributedAccess::unit(table, 2) == 0xde00);
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    state = attributedSeat(1);
    context->layout(&controller, state);
    LOKA_VERIFY(table.lines().lineCount() == 2);
    const TextFragment &pair = table.lines().fragment(table.lines().line(1).firstFragment);
    LOKA_VERIFY(pair.end - pair.start == 2);
    context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
    LOKA_VERIFY(table.valid() && IsWindow(child));
    LOKA_VERIFY(!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE));
    // A hidden update is rebuilt from current props and survives reveal.
    node.props = AttributedTextProps(value);
    context->onPropsApplied();
    state = attributedSeat(width);
    context->layout(&controller, state);
    context->onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
    LOKA_VERIFY(table.valid() && table.value() == value);
    LOKA_VERIFY(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE);
    context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    LOKA_VERIFY(!table.valid() && !context->paintHwnd());
    LOKA_VERIFY(!AttributedAccess::hasNode(*context));
    LOKA_VERIFY(!static_cast<Win32RetirableContext *>(context)->hwnd());
    LOKA_VERIFY(GetWindowLongPtrW(child, GWLP_USERDATA) == 0);
    LOKA_VERIFY(IsWindow(child));
    controller.drainNativeRetirements();
    LOKA_VERIFY(!IsWindow(child));
  }
  LOKA_VERIFY(DestroyWindow(root));
}

namespace
{
  LRESULT CALLBACK ReenterPlainTextWrite(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
  {
    WNDPROC original = *static_cast<WNDPROC *>(GetPropW(hwnd, L"loka.test.original"));
    if (message == WM_SETTEXT)
    {
      // Restore first: one bounded native reentry, not recursive interception.
      SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
      Win32TextContext *context = static_cast<Win32TextContext *>(GetPropW(hwnd, L"loka.test.context"));
      loka::app::scene::LayoutState *state =
          static_cast<loka::app::scene::LayoutState *>(GetPropW(hwnd, L"loka.test.layout"));
      context->layout(0, *state);
      wchar_t native[256];
      LOKA_VERIFY(GetWindowTextW(hwnd, native, 256) == 8);
      // An early measurement commit would reuse the old WORD native string.
      LOKA_VERIFY(std::wstring(native) == L"ab c\ndef");
    }
    return CallWindowProcW(original, hwnd, message, wParam, lParam);
  }

  LRESULT CALLBACK RefusePlainTextWrite(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
  {
    if (message == WM_SETTEXT)
      return FALSE;
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
}

void testWin32PlainTextWrapWidthAtPlacement()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core::testing;
  // #1008: at 120 dpi and x=2 the origin-zero width is one pixel wider than
  // the STATIC's client, so lines broken for it re-wrapped (CENTER/RIGHT) or
  // clipped (LEFT) inside the control. Lines must be broken for the client.
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(120, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    const TextAlign aligns[3] = {TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER, TEXT_ALIGN_RIGHT};
    for (int a = 0; a < 3; ++a)
    {
      TextProps props("The quick brown fox jumps over the lazy dog");
      props.blockStyle_.wrap(TEXT_WRAP_CHAR).align(aligns[a]);
      TextNode node(props);
      HWND child = projectFontText(controller, root, node);
      Win32TextContext *context = static_cast<Win32TextContext *>(node.getContext());
      LayoutState state;
      state.x = 2;
      state.y = 3;
      state.width = 43;
      state.height = 80;
      context->layout(&controller, state);
      RECT client;
      LOKA_VERIFY(GetClientRect(child, &client));
      const int clientWidth = client.right - client.left;
      // The break width must be the client width, not the origin-zero width.
      LOKA_VERIFY(clientWidth == controller.displayScale().nativeLength(2, 45).px);
      wchar_t native[256];
      const int length = GetWindowTextW(child, native, 256);
      LOKA_VERIFY(length > 0);
      HDC dc = GetDC(child);
      LOKA_VERIFY(dc);
      HFONT font = reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0, 0));
      HGDIOBJ previous = SelectObject(dc, font);
      LOKA_VERIFY(previous && previous != HGDI_ERROR);
      RECT one = {0, 0, clientWidth, 0};
      LOKA_VERIFY(DrawTextW(dc, L"X", 1, &one, DT_CALCRECT | DT_NOPREFIX));
      int lines = 0;
      int start = 0;
      for (int i = 0; i <= length; ++i)
      {
        if (i < length && native[i] != L'\n')
          continue;
        ++lines;
        // Every generated line fits the client width (no clip) and stays one
        // row under the STATIC's own word-breaking (no re-wrap).
        SIZE extent;
        LOKA_VERIFY(GetTextExtentPoint32W(dc, native + start, i - start, &extent));
        LOKA_VERIFY(extent.cx <= clientWidth);
        RECT rc = {0, 0, clientWidth, 0};
        LOKA_VERIFY(DrawTextW(dc, native + start, i - start, &rc, DT_CALCRECT | DT_NOPREFIX | DT_WORDBREAK));
        LOKA_VERIFY(rc.bottom == one.bottom);
        start = i + 1;
      }
      SelectObject(dc, previous);
      ReleaseDC(child, dc);
      LOKA_VERIFY(lines >= 2);
      context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
      controller.drainNativeRetirements();
    }
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32PlainTextWrappedLines()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core;
  using namespace loka::core::testing;
  HWND root = attributedHost();
  failLokaAllocRaw("Win32AttributedText", "Break", 0);
  for (int dpi = 96; dpi <= 144; dpi += 48)
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(dpi, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps props("ab cdef");
    props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    TextNode node(props);
    HWND child = projectFontText(controller, root, node);
    Win32TextContext *context = static_cast<Win32TextContext *>(node.getContext());
    HDC dc = GetDC(child);
    LOKA_VERIFY(dc);
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0, 0));
    LOKA_VERIFY(font == controller.textFont(props.resolvedTextStyle()).font());
    HGDIOBJ previous = SelectObject(dc, font);
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    SIZE glyphs = {0, 0};
    LOKA_VERIFY(GetTextExtentPoint32W(dc, L"abcd", 4, &glyphs));
    SelectObject(dc, previous);
    ReleaseDC(child, dc);
    LayoutState state = attributedSeat(static_cast<short>(controller.displayScale().measurementToLu(glyphs.cx)));
    context->layout(&controller, state);
    wchar_t native[256];
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab c\ndef");
    LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_TYPEMASK) == SS_LEFTNOWORDWRAP);
    LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_EDITCONTROL) == 0);
    LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_NOPREFIX) != 0);
    const short twoLines = state.height;
    dc = GetDC(child);
    LOKA_VERIFY(dc);
    previous = SelectObject(dc, font);
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    RECT measured = {0, 0, glyphs.cx, 0};
    LOKA_VERIFY(DrawTextW(dc, native, -1, &measured, DT_CALCRECT | DT_NOPREFIX) != 0);
    SelectObject(dc, previous);
    ReleaseDC(child, dc);
    const int padded = controller.displayScale().measurementToLu(measured.bottom - measured.top) + 8;
    const int minimum = layout::FallbackControlMetrics::kTextHeight;
    LOKA_VERIFY(state.height == (padded > minimum ? padded : minimum));

    node.props.blockStyle_.wrap(TEXT_WRAP_WORD);
    context->onPropsApplied();
    state.inputs = NODE_DIRTY_NONE;
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab \ncdef");
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    context->onPropsApplied();
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab c\ndef");
    LOKA_VERIFY(node.getContext() == context && IsWindow(child));

    PushStateTracker tracker;
    MutableState<String> live(String("ab cdef"));
    tracker.addState(&live);
    node.props = TextProps(&live);
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    context->onPropsApplied();
    context->layout(&controller, state);
    {
      StateTrackerGuard guard(&tracker);
      live.set(String("xy zwvu"));
    }
    // No node dirty input: this discriminates the subscribed applyText invalidation.
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"xy z\nwvu");
    {
      StateTrackerGuard guard(&tracker);
      live.set(String("xy zwvu"), true);
    }
    context->layout(&controller, state);
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    LOKA_VERIFY(context->queryPaintDamage(query).kind == PAINT_ANSWER_EXACT);

    node.props.blockStyle_.wrap(TEXT_WRAP_NONE);
    context->onPropsApplied();
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 7);
    LOKA_VERIFY(std::wstring(native) == L"xy zwvu");
    LOKA_VERIFY(twoLines > state.height);
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR).truncation(TEXT_TRUNCATION_ELLIPSIS);
    context->onPropsApplied();
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 7);
    LOKA_VERIFY(std::wstring(native) == L"xy zwvu");
    LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_ENDELLIPSIS) == SS_ENDELLIPSIS);
    node.props = TextProps("ab cdef\n");
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    context->onPropsApplied(); // Also releases the borrowed live State before it dies.
    context->layout(&controller, state);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 9);
    LOKA_VERIFY(std::wstring(native) == L"ab c\ndef\n");
    LOKA_VERIFY((GetWindowLongPtrW(child, GWL_STYLE) & SS_ENDELLIPSIS) == 0);

    node.props = TextProps("ab cdef");
    node.props.blockStyle_.wrap(TEXT_WRAP_WORD);
    context->onPropsApplied();
    failLokaAllocRaw("Win32AttributedText", "Break", 1);
    context->layout(&controller, state);
    LOKA_VERIFY(state.height == 0);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 9);
    LOKA_VERIFY(std::wstring(native) == L"ab c\ndef\n");
    LOKA_VERIFY(context->queryPaintDamage(query).kind == PAINT_ANSWER_REFUSED);
    context->layout(&controller, state);
    LOKA_VERIFY(state.height > 0);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab \ncdef");

    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    context->onPropsApplied();
    WNDPROC original = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&RefusePlainTextWrite)));
    LOKA_VERIFY(original);
    context->layout(&controller, state);
    LOKA_VERIFY(state.height == 0);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab \ncdef");
    SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
    context->layout(&controller, state);
    LOKA_VERIFY(state.height > 0);
    LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
    LOKA_VERIFY(std::wstring(native) == L"ab c\ndef");

    // A refused write of a long string with the same length as the current
    // text is still detected: verification compares content at every length.
    {
      // Digits are tabular in the UI font, so both texts break into the same
      // lines and the generated strings have the same length; the pin checks
      // that precondition after the successful write below.
      const loka::core::String longA(std::string(300, '0').c_str());
      const loka::core::String longB(std::string(300, '1').c_str());
      node.props = TextProps(longA);
      node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
      context->onPropsApplied();
      context->layout(&controller, state);
      LOKA_VERIFY(state.height > 0);
      const int longLength = GetWindowTextLengthW(child);
      LOKA_VERIFY(longLength > 300);
      node.props = TextProps(longB);
      node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
      context->onPropsApplied();
      SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&RefusePlainTextWrite));
      context->layout(&controller, state);
      LOKA_VERIFY(state.height == 0);
      LOKA_VERIFY(GetWindowTextLengthW(child) == longLength);
      wchar_t first[2] = {0, 0};
      LOKA_VERIFY(GetWindowTextW(child, first, 2) == 1 && first[0] == L'0');
      SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original));
      context->layout(&controller, state);
      LOKA_VERIFY(state.height > 0);
      LOKA_VERIFY(GetWindowTextW(child, first, 2) == 1 && first[0] == L'1');
      LOKA_VERIFY(GetWindowTextLengthW(child) == longLength);
      node.props = TextProps("ab cdef");
      node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
      context->onPropsApplied();
      context->layout(&controller, state);
      LOKA_VERIFY(GetWindowTextW(child, native, 256) == 8);
      LOKA_VERIFY(std::wstring(native) == L"ab c\ndef");
    }

    node.props.blockStyle_.wrap(TEXT_WRAP_WORD);
    context->onPropsApplied();
    context->layout(&controller, state);
    node.props.blockStyle_.wrap(TEXT_WRAP_CHAR);
    context->onPropsApplied();
    LOKA_VERIFY(SetPropW(child, L"loka.test.original", &original));
    LOKA_VERIFY(SetPropW(child, L"loka.test.context", context));
    LOKA_VERIFY(SetPropW(child, L"loka.test.layout", &state));
    SetWindowLongPtrW(child, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&ReenterPlainTextWrite));
    context->layout(&controller, state);
    RemovePropW(child, L"loka.test.original");
    RemovePropW(child, L"loka.test.context");
    RemovePropW(child, L"loka.test.layout");
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32AttributedTextAllocationFailure()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::core::testing;
  HWND root = attributedHost();
  // The backend is installed across the entire allocation-balanced region.
  failLokaAllocRaw("Win32AttributedText", "Context", 1);
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    AttributedTextNode node((AttributedTextProps(Styled("sample", Bold))));
    LayoutState state = attributedSeat(100);
    LOKA_VERIFY(!controller.prepareProjectedLayout(&node, state));
    LOKA_VERIFY(!node.getContext());
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    Win32AttributedTextContext *context = static_cast<Win32AttributedTextContext *>(node.getContext());
    context->layout(&controller, state);
    LOKA_VERIFY(AttributedAccess::table(*context).valid());
    failLokaAllocRaw("Win32AttributedText", "Break", 1);
    // A same-width ensure/layout must reuse the completed table: the armed
    // allocator refusal is not consumed, while placement still moves.
    state.y += 11;
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    context->layout(&controller, state);
    LOKA_VERIFY(AttributedAccess::table(*context).valid());
    RECT placed;
    LOKA_VERIFY(GetWindowRect(context->paintHwnd(), &placed));
    MapWindowPoints(NULL, root, reinterpret_cast<POINT *>(&placed), 2);
    LOKA_VERIFY(placed.top == controller.displayScale().nativeEdge(state.y).px);
    ++state.width; // A real miss consumes the still-armed refusal.
    context->layout(&controller, state);
    LOKA_VERIFY(!AttributedAccess::table(*context).valid() && !AttributedAccess::known(*context));
    const PaintQuery query = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
    LOKA_VERIFY(context->queryPaintDamage(query).kind == PAINT_ANSWER_REFUSED);
    context->layout(&controller, state);
    LOKA_VERIFY(AttributedAccess::table(*context).valid());
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32AttributedTextLiveDpiChange()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  // Same shape as the Text DPI pin above: the controller owns the display
  // scale, updateDisplayScale is the door WM_DPICHANGED reaches (pinned in
  // Win32WindowClientSizeTests), and the broadcast must revoke every borrowed
  // HFONT before the old generation is deleted.
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()));
    AttributedTextNode node((AttributedTextProps(Styled("var x = ", FontSize<12>() + Bold) + Styled("1;", FontSize<24>() + Italic))));
    LayoutState state = attributedSeat(200);
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, state));
    HWND child = FindWindowExW(root, NULL, L"LOKA_ATTRIBUTED_TEXT", NULL);
    LOKA_VERIFY(child);
    Win32AttributedTextContext *context = AttributedAccess::fromWindow(child);
    LOKA_VERIFY(context && node.getContext() == context);
    context->layout(&controller, state);
    const Win32AttributedTextTable &table = AttributedAccess::table(*context);
    LOKA_VERIFY(table.valid());
    const HFONT oldFont = AttributedAccess::font(table, 0);
    LOGFONTW descriptor;
    LOKA_VERIFY(GetObjectW(oldFont, sizeof(descriptor), &descriptor));
    // Generation change: the table is revoked before the old handles die.
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics()));
    LOKA_VERIFY(!table.valid() && !AttributedAccess::known(*context));
    RECT revoked;
    LOKA_VERIFY(GetClientRect(child, &revoked) && IsRectEmpty(&revoked));
    LOKA_VERIFY(GetObjectW(oldFont, sizeof(descriptor), &descriptor) == 0);
    // The next layout rebuilds against the new generation, never the dead handle.
    context->layout(&controller, state);
    LOKA_VERIFY(table.valid());
    LOKA_VERIFY(AttributedAccess::font(table, 0) != oldFont);
    LOKA_VERIFY(GetObjectW(AttributedAccess::font(table, 0), sizeof(descriptor), &descriptor));
    const loka::win32::Win32DisplayScale scale144(144, loka::win32::DefaultRailMetrics());
    LOKA_VERIFY(descriptor.lfHeight == -scale144.fontHeightToNative(12));
    LOKA_VERIFY(AttributedAccess::fromWindow(child) == context);
  }
}

#include "support/PropsReconciliation.hpp"
#include "testing/Win32ScenePlatformTestAccess.hpp"

namespace
{
  struct MeasurementTimerCalls
  {
    HWND root;
    UINT_PTR id;
    unsigned sets, kills;
    bool refuse;
  };

  MeasurementTimerCalls *measurementTimerCalls = 0;

  UINT_PTR WINAPI recordMeasurementTimer(HWND hwnd, UINT_PTR id, UINT interval, TIMERPROC callback)
  {
    MeasurementTimerCalls &calls = *measurementTimerCalls;
    LOKA_VERIFY(hwnd == calls.root && id == 854 && interval == 500 && !callback);
    if (calls.sets)
      LOKA_VERIFY(id == calls.id);
    calls.id = id;
    ++calls.sets;
    return calls.refuse ? 0 : id;
  }

  BOOL WINAPI recordMeasurementCancellation(HWND hwnd, UINT_PTR id)
  {
    MeasurementTimerCalls &calls = *measurementTimerCalls;
    LOKA_VERIFY(hwnd == calls.root && id == calls.id);
    ++calls.kills;
    return TRUE;
  }

  bool takeMeasurementWake(HWND root)
  {
    // A (0, 0) filter selects every message. WM_CREATE is the adjacent upper bound.
    MSG message;
    if (!PeekMessageW(&message, root, WM_NULL, WM_CREATE, PM_REMOVE))
      return false;
    LOKA_VERIFY(message.message == WM_NULL);
    return true;
  }
} // namespace

void testWin32AttributedTextPaintRouting()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  HWND rootWindow = attributedHost();
  loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 0);
  {
    Win32ScenePlatformController controller(rootWindow, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
    const LinkTarget targetX(loka::core::String("x")), targetY(loka::core::String("y"));
    const LinkTarget targetZ(loka::core::String("z"));
    const AttributedString joined = Linked("ab", Bold, targetX) + Linked("cd", Bold, targetX);
    const AttributedString settled = Linked("ab", Bold, targetZ) + Linked("cd", Bold, targetZ);
    const AttributedString split = Linked("ab", Bold, targetX) + Linked("cd", Bold, targetY);
    loka::core::MutableState<AttributedString> live(joined);
    loka::core::PushStateTracker tracker;
    tracker.addState(&live);
    AttributedText declaration(&live);
    Scene scene((Boundary<Tree<AttributedText> >(Props<AttributedText>(&declaration))));
    scene.mount(&controller);
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    settle(scene);
    BoundaryNode *boundary = root(scene);
    LOKA_VERIFY(boundary);
    controller.onChange(boundary, NODE_DIRTY_NONE, false);
    controller.relayout(320, 240);
    AttributedTextNode *node = boundary->childrenHead()->asAttributedTextNode();
    LOKA_VERIFY(node && node->getContext());
    Win32AttributedTextContext *context = static_cast<Win32AttributedTextContext *>(node->getContext());
    ShowWindow(rootWindow, SW_SHOWNOACTIVATE);
    Access::flushPendingInvalidations(controller);
    RedrawWindow(context->paintHwnd(), NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    LOKA_VERIFY(AttributedAccess::known(*context));
    BoundaryLocalApplyInfo info;
    info.paintKind = LOCAL_APPLY_PAINT_GENERIC;
    PlatformApplyPlan plan;
    plan.paintKind = PlatformApplyPlan::PAINT_LOCAL;
    plan.setPrimaryRoot(boundary);
    Access::resetRedrawStats(controller);
    controller.onBoundaryApply(boundary, boundary, info, plan);
    LOKA_VERIFY(Access::onBoundaryApplyCalls(controller) == 1);
    LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 0);
    // Positive control: unknown presentation must take the broad fallback.
    SendMessageW(context->paintHwnd(), WM_SIZE, 0, 0);
    controller.onBoundaryApply(boundary, boundary, info, plan);
    LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 1);
    // Target-only live input reaches normal Scene invalidation at the same seat.
    // The Scene's own layout seat differs from the explicit relayout above, so a
    // first joined-to-joined target change settles the table at that seat; the
    // second change must then rebuild through the dirty input alone.
    const Win32AttributedTextTable &liveTable = AttributedAccess::table(*context);
    LOKA_VERIFY(node->props.text_ == &live);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      live.set(settled);
    }
    LOKA_VERIFY(scene.hasPendingInvalidation());
    scene.flushInvalidation();
    int liveWidth = -1;
    LOKA_VERIFY(AttributedAccess::constraint(liveTable, liveWidth) && liveTable.reusable(liveWidth));
    LOKA_VERIFY(liveTable.lines().line(0).fragmentCount == 1 && AttributedAccess::fontCount(liveTable) == 1);
    {
      loka::core::StateTrackerGuard guard(&tracker);
      live.set(split);
    }
    LOKA_VERIFY(live.get() == split && live.get() != joined);
    LOKA_VERIFY(scene.hasPendingInvalidation());
    scene.flushInvalidation();
    LOKA_VERIFY(liveTable.reusable(liveWidth) && liveTable.lines().line(0).fragmentCount == 2);
    LOKA_VERIFY(AttributedAccess::fontCount(liveTable) == 2 && liveTable.value().segment(1).link == targetY);
    LOKA_VERIFY(liveTable.value() == split);
    LOKA_VERIFY(!scene.hasPendingInvalidation());
    // A props-only update schedules layout; it must not remain an empty cache.
    MSG message;
    while (PeekMessageW(&message, rootWindow, WM_SIZE, WM_SIZE, PM_REMOVE))
    {
    }
    while (takeMeasurementWake(rootWindow))
    {
    }
    node->props = AttributedTextProps(Styled("changed", FontSize<24>()));
    context->onPropsApplied();
    LOKA_VERIFY(!PeekMessageW(&message, rootWindow, WM_SIZE, WM_SIZE, PM_REMOVE));
    LOKA_VERIFY(scene.hasPendingInvalidation());
    scene.flushInvalidation();
    LOKA_VERIFY(AttributedAccess::table(*context).valid());
    LOKA_VERIFY(AttributedAccess::table(*context).value() == node->props.text_->get());
    // The props wake is a positive control for the refusal checks below.
    LOKA_VERIFY(takeMeasurementWake(rootWindow));
    MeasurementTimerCalls calls = {rootWindow, 0, 0, 0, true};
    measurementTimerCalls = &calls;
    Win32ImportRefusal armHook("user32.dll", "SetTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementTimer));
    Win32ImportRefusal cancelHook(
        "user32.dll", "KillTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementCancellation));
    {
      // Without a root HWND, SetTimer(NULL, ...) would create a thread timer nobody cancels.
      Win32ScenePlatformController rootless(NULL, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
      node->takeLayoutInputs();
      LayoutState refused = attributedSeat(320);
      refused.inputs = NODE_DIRTY_PROPS;
      rootless.refuseMeasurement(node, refused);
      // The inputs survive even though no timer can be armed.
      LOKA_VERIFY((Node::LayoutInputsCheckpoint(*node).inputs() & NODE_DIRTY_PROPS) != 0);
      LOKA_VERIFY(calls.sets == 0 && calls.kills == 0);
    }
    node->requeueLayoutInputs(NODE_DIRTY_PROPS);
    for (int attempt = 0; attempt != 3; ++attempt)
    {
      loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 1);
      controller.relayout(320, 240);
      LOKA_VERIFY((Node::LayoutInputsCheckpoint(*node).inputs() & NODE_DIRTY_PROPS) != 0);
      LOKA_VERIFY(!liveTable.valid() && !scene.hasPendingInvalidation());
      LOKA_VERIFY(!takeMeasurementWake(rootWindow));
      LOKA_VERIFY(!PeekMessageW(&message, rootWindow, WM_SIZE, WM_SIZE, PM_REMOVE));
      if (attempt == 0)
      {
        LOKA_VERIFY(calls.sets == 1 && !controller.consumeMeasurementRetry(rootWindow, calls.id));
        // With the timer unavailable, a later independent resize can recover.
        controller.relayout(321, 240);
        LOKA_VERIFY(liveTable.valid() && !scene.hasPendingInvalidation() && calls.sets == 1);
        node->requeueLayoutInputs(NODE_DIRTY_PROPS);
        calls.refuse = false;
      }
    }
    // Two refusals after the failed SetTimer share the first successful deadline.
    LOKA_VERIFY(calls.sets == 2 && calls.kills == 0);
    LOKA_VERIFY(!controller.consumeMeasurementRetry(context->paintHwnd(), calls.id));
    LOKA_VERIFY(!controller.consumeMeasurementRetry(rootWindow, calls.id + 1));
    LOKA_VERIFY(controller.consumeMeasurementRetry(rootWindow, calls.id));
    LOKA_VERIFY(!controller.consumeMeasurementRetry(rootWindow, calls.id) && calls.kills == 1);
    controller.requestRelayout();
    LOKA_VERIFY(scene.hasPendingInvalidation() && takeMeasurementWake(rootWindow));
    loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 0);
    scene.flushInvalidation();
    LOKA_VERIFY(liveTable.valid() && !scene.hasPendingInvalidation());

    controller.refuseMeasurement(node, attributedSeat(320));
    LOKA_VERIFY(calls.sets == 3);
    const UINT_PTR oldTimer = calls.id;
    loka::dsl::testing::SceneTestAccess::unmount(scene);
    LOKA_VERIFY(calls.kills == 2 && !controller.consumeMeasurementRetry(rootWindow, oldTimer));

    Scene replacement((Boundary<Tree<AttributedText> >(Props<AttributedText>(&declaration))));
    replacement.mount(&controller);
    loka::dsl::testing::SceneTestAccess::updateAttached(replacement, true);
    settle(replacement);
    BoundaryNode *replacementRoot = root(replacement);
    LOKA_VERIFY(replacementRoot && replacementRoot->childrenHead());
    controller.onChange(replacementRoot, NODE_DIRTY_NONE, false);
    controller.relayout(320, 240);
    while (takeMeasurementWake(rootWindow))
    {
    }
    LOKA_VERIFY(!controller.consumeMeasurementRetry(rootWindow, oldTimer));
    LOKA_VERIFY(!replacement.hasPendingInvalidation() && !takeMeasurementWake(rootWindow));

    AttributedTextNode *replacementLeaf = replacementRoot->childrenHead()->asAttributedTextNode();
    LOKA_VERIFY(replacementLeaf);
    replacementLeaf->requeueLayoutInputs(NODE_DIRTY_PROPS);
    loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 1);
    controller.relayout(321, 240);
    LOKA_VERIFY(calls.sets == 4 && calls.kills == 2);

    HWND otherRoot = attributedHost();
    MeasurementTimerCalls otherCalls = {otherRoot, 0, 0, 0, false};
    {
      Win32ScenePlatformController other(otherRoot, controller.displayScale());
      AttributedTextNode otherLeaf(declaration.props);
      measurementTimerCalls = &otherCalls;
      other.refuseMeasurement(&otherLeaf, attributedSeat(320));
      LOKA_VERIFY(otherCalls.sets == 1);

      // A stale message on a rearmed HWND may consume that root's new timer once.
      measurementTimerCalls = &calls;
      LOKA_VERIFY(controller.consumeMeasurementRetry(rootWindow, oldTimer));
      LOKA_VERIFY(!controller.consumeMeasurementRetry(rootWindow, oldTimer) && calls.kills == 3);
      controller.requestRelayout();
      LOKA_VERIFY(replacement.hasPendingInvalidation() && takeMeasurementWake(rootWindow));
      loka::core::testing::failLokaAllocRaw("Win32AttributedText", "Break", 1);
      replacement.flushInvalidation();
      LOKA_VERIFY(calls.sets == 5 && !replacement.hasPendingInvalidation());
      loka::dsl::testing::SceneTestAccess::unmount(replacement);
      LOKA_VERIFY(calls.kills == 4);

      measurementTimerCalls = &otherCalls;
      LOKA_VERIFY(otherCalls.kills == 0 && other.consumeMeasurementRetry(otherRoot, otherCalls.id));
      other.refuseMeasurement(&otherLeaf, attributedSeat(320));
      LOKA_VERIFY(otherCalls.sets == 2 && otherCalls.kills == 1);
    }
    // The second controller releases its armed timer without a Scene unmount.
    LOKA_VERIFY(IsWindow(otherRoot) && otherCalls.kills == 2);
    LOKA_VERIFY(DestroyWindow(otherRoot));
    measurementTimerCalls = 0;
  }
  LOKA_VERIFY(loka::core::testing::lokaAllocRawLive() == 0);
  loka::core::testing::allowLokaAllocRaw();
  LOKA_VERIFY(DestroyWindow(rootWindow));
}

namespace
{
  class RefusingNaturalWidthString : public loka::platform::String
  {
  public:
    virtual bool appendUtf8(std::string &) const
    {
      return false;
    }
  };

  int expectedPushButtonWidth(Win32ScenePlatformController &controller, const wchar_t *label)
  {
    HDC dc = GetDC(controller.rootHwnd());
    LOKA_VERIFY(dc != NULL);
    HGDIOBJ previous = SelectObject(dc, controller.displayFont());
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    SIZE extent = {0, 0};
    const BOOL measured = GetTextExtentPoint32W(dc, label, static_cast<int>(std::wcslen(label)), &extent);
    LOKA_VERIFY(SelectObject(dc, previous) != NULL);
    LOKA_VERIFY(ReleaseDC(controller.rootHwnd(), dc));
    LOKA_VERIFY(measured);
    // Independent contract oracle: eight DIPs per side, including rail space scale.
    const int inset = controller.displayScale().nativeLength(0, 8).px;
    return controller.displayScale().measurementToLu(static_cast<int>(extent.cx) + 2 * inset);
  }

  void verifyButtonSeat(loka::app::ButtonNode *button, HWND root,
                        const loka::win32::Win32DisplayScale &scale, int x, int width)
  {
    Win32ButtonContext *context = static_cast<Win32ButtonContext *>(button->getContext());
    LOKA_VERIFY(context && context->hwnd());
    wchar_t className[32];
    LOKA_VERIFY(GetClassNameW(context->hwnd(), className, 32));
    LOKA_VERIFY(std::wcscmp(className, L"Button") == 0 || std::wcscmp(className, L"BUTTON") == 0);
    const RECT frame = childRectInParent(context->hwnd(), root);
    LOKA_VERIFY(frame.left == scale.projectEdge(x));
    LOKA_VERIFY(frame.right == scale.projectEdge(x + width));
    LOKA_VERIFY(frame.right - frame.left == scale.nativeLength(x, x + width).px);
  }

  // An unregistered Stack type takes the controller's existing direct Row path.
  class DirectNaturalWidthRow : public loka::app::StackNode
  {
  public:
    explicit DirectNaturalWidthRow(const loka::app::StackProps &props) : StackNode(props) {}
    virtual const void *nodeTypeKey() const
    {
      return loka::app::scene::NodeTypeToken<DirectNaturalWidthRow>();
    }
  };
}

namespace
{
  unsigned refusedButtonExtents = 0;
  BOOL WINAPI refuseButtonExtent(HDC, LPCWSTR, int, LPSIZE)
  {
    ++refusedButtonExtents;
    return FALSE;
  }

  // Only the first query refuses. A later Row probe cannot arm for a missed
  // ScrollView overflow query in this pass.
  BOOL WINAPI refuseFirstButtonExtent(HDC, LPCWSTR, int, LPSIZE extent)
  {
    if (++refusedButtonExtents == 1)
      return FALSE;
    extent->cx = 400;
    return TRUE;
  }

  LONG reportedButtonExtent = 0;
  BOOL WINAPI reportButtonExtent(HDC, LPCWSTR, int, LPSIZE extent)
  {
    extent->cx = reportedButtonExtent;
    return TRUE;
  }

  int WINAPI reportWideTextRect(HDC, LPCWSTR, int, LPRECT rect, UINT)
  {
    rect->right = SHRT_MAX + 1;
    return 20;
  }

  BOOL WINAPI reportTallFont(HDC, LPTEXTMETRICW metrics)
  {
    ZeroMemory(metrics, sizeof(*metrics));
    metrics->tmHeight = SHRT_MAX + 1;
    return TRUE;
  }

  int buttonFrameWidth(loka::app::ButtonNode &button)
  {
    Win32ButtonContext *context = static_cast<Win32ButtonContext *>(button.getContext());
    RECT frame;
    LOKA_VERIFY(context && GetWindowRect(context->hwnd(), &frame));
    return frame.right - frame.left;
  }
} // namespace

void testWin32NaturalWidthRetry()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  HWND hwnd = attributedHost();
  {
    Win32ScenePlatformController controller(hwnd, loka::win32::Win32DisplayScale(96, RailMetrics()));
    Row row;
    row.naturalWidth() << Button("New") << Button("Save");
    Scene scene((Boundary<Tree<Row> >(Props<Row>(&row))));
    LOKA_VERIFY(scene.mount(&controller));
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    settle(scene);
    BoundaryNode *boundary = root(scene);
    LOKA_VERIFY(boundary && boundary->childrenHead());
    StackNode *mountedRow = boundary->childrenHead()->asStackNode();
    LOKA_VERIFY(mountedRow && mountedRow->childrenHead());
    ButtonNode *button = mountedRow->childrenHead()->asButtonNode();
    LOKA_VERIFY(button);
    controller.onChange(boundary, NODE_DIRTY_NONE, false);
    controller.relayout(600, 400);
    const int expected = expectedPushButtonWidth(controller, L"New");
    LOKA_VERIFY(buttonFrameWidth(*button) == expected);
    MeasurementTimerCalls calls = {hwnd, 0, 0, 0, false};
    measurementTimerCalls = &calls;
    Win32ImportRefusal arm("user32.dll", "SetTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementTimer));
    Win32ImportRefusal cancel("user32.dll", "KillTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementCancellation));
    for (int pass = 0; pass < 2; ++pass)
    {
      calls.refuse = pass == 1;
      const unsigned before = calls.sets;
      {
        Win32ImportRefusal extent(
            "gdi32.dll", "GetTextExtentPoint32W", reinterpret_cast<ULONG_PTR>(&refuseButtonExtent));
        refusedButtonExtents = 0;
        controller.relayout(600, 400);
        LOKA_VERIFY(refusedButtonExtents >= 2);
        LOKA_VERIFY(buttonFrameWidth(*button) != expected);
      }
      LOKA_VERIFY(!scene.hasPendingInvalidation());
      if (!calls.refuse)
      {
        LOKA_VERIFY(calls.sets == before + 1 && calls.kills == 0);
        LOKA_VERIFY(controller.consumeMeasurementRetry(hwnd, calls.id) && calls.kills == 1);
      }
      else
      {
        LOKA_VERIFY(calls.sets > before && !controller.consumeMeasurementRetry(hwnd, calls.id));
        scene.flushInvalidation();
        LOKA_VERIFY(buttonFrameWidth(*button) != expected);
      }
      // WM_TIMER requests the first pass. The second is an independent root layout.
      controller.requestRelayout();
      LOKA_VERIFY(scene.hasPendingInvalidation());
      scene.flushInvalidation();
      LOKA_VERIFY(buttonFrameWidth(*button) == expected && !scene.hasPendingInvalidation());
    }
    loka::dsl::testing::SceneTestAccess::unmount(scene);
    calls.refuse = false;
    for (int inScroll = 0; inScroll <= 1; ++inScroll)
    {
      loka::testing::ScrollViewSeat viewport;
      ScrollViewNode scroll(ScrollViewProps(viewport.state()));
      StackProps props(STACK_AXIS_ROW);
      props.rowUndeclaredWidth_ = ROW_UNDECLARED_WIDTH_NATURAL;
      DirectNaturalWidthRow *direct = new DirectNaturalWidthRow(props);
      direct->addChild(new ButtonNode(ButtonProps().text("Wide")));
      scroll.addChild(direct);
      Node *layoutRoot = inScroll ? static_cast<Node *>(&scroll) : static_cast<Node *>(direct);
      controller.onChange(layoutRoot, NODE_DIRTY_NONE, false);
      const unsigned before = calls.sets;
      refusedButtonExtents = 0;
      Win32ImportRefusal extent(
          "gdi32.dll", "GetTextExtentPoint32W", reinterpret_cast<ULONG_PTR>(&refuseFirstButtonExtent));
      controller.relayout(300, 160);
      LOKA_VERIFY(refusedButtonExtents > 0 && calls.sets == before + 1);
      LOKA_VERIFY(controller.consumeMeasurementRetry(hwnd, calls.id));
      controller.onChange(0, NODE_DIRTY_NONE, false);
    }
    measurementTimerCalls = 0;
  }
  LOKA_VERIFY(DestroyWindow(hwnd));
}

void testWin32ButtonNaturalWidthAnswer()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int i = 0; i < 2; ++i)
  {
    Win32ScenePlatformController controller(NULL, scales[i]);
    ButtonNode newButton(ButtonProps().text("New"));
    ButtonNode saveButton(ButtonProps().text("Save As..."));
    short newWidth = 0, saveWidth = 0, repeatedWidth = 0;
    LOKA_VERIFY(controller.queryNaturalWidth(&newButton, newWidth));
    LOKA_VERIFY(controller.queryNaturalWidth(&saveButton, saveWidth));
    LOKA_VERIFY(controller.queryNaturalWidth(&newButton, repeatedWidth));
    LOKA_VERIFY(newWidth == repeatedWidth);
    LOKA_VERIFY(newWidth == expectedPushButtonWidth(controller, L"New"));
    LOKA_VERIFY(saveWidth == expectedPushButtonWidth(controller, L"Save As..."));
    LOKA_VERIFY(newWidth < saveWidth);
    const wchar_t wideLabel[] = {0x65e5, 0x672c, 0x8a9e, 0};
    ButtonNode wideButton(ButtonProps().text(loka::core::String(
        loka::win32::CreateWin32StringFromUtf16(wideLabel, 3))));
    short wideWidth = 0;
    LOKA_VERIFY(controller.queryNaturalWidth(&wideButton, wideWidth));
    LOKA_VERIFY(wideWidth == expectedPushButtonWidth(controller, wideLabel));
    ButtonNode missing((ButtonProps()));
    StackNode other((StackProps()));
    short refused = 13;
    LOKA_VERIFY(!controller.queryNaturalWidth(&missing, refused));
    LOKA_VERIFY(!controller.queryNaturalWidth(&other, refused));
    LOKA_VERIFY(!controller.queryNaturalWidth(0, refused));
    LOKA_VERIFY(refused == 13);
    ButtonNode huge(ButtonProps().text(loka::core::String(std::string(32768, 'W'))));
    LOKA_VERIFY(!controller.queryNaturalWidth(&huge, refused));
    LOKA_VERIFY(refused == 13);
  }
}

void testWin32IntrinsicImageNaturalWidthAnswer()
{
  using namespace loka::app;
  using namespace loka::core;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96), loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int i = 0; i < 2; ++i)
  {
    Win32ScenePlatformController controller(NULL, scales[i]);
    int native = 0;
    MutableState<resource::Image> imageState(resource::Image::FromNative(&native, 640, 10, 0, 0));
    ImageViewProps props;
    props.image(&imageState).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
    ImageViewNode image(props);
    short width = 123;
    LOKA_VERIFY(controller.queryNaturalWidth(&image, width));
    // Natural width uses the same intrinsic pixel conversion as ImageView layout.
    LOKA_VERIFY(width == scales[i].intrinsicPixelsToLu(640));
    const int overflowPixels = static_cast<int>(SHRT_MAX) * 4;
    LOKA_VERIFY(scales[i].intrinsicPixelsToLu(overflowPixels) > SHRT_MAX);
    for (unsigned refusal = 0; refusal < 7; ++refusal)
    {
      image.props = props;
      imageState.set(resource::Image::FromNative(&native, 640, 10, 0, 0));
      switch (refusal)
      {
      case 0:
        image.props.width_ = 100;
        break;
      case 1:
        image.props.attr_.sizePolicyValue_ = IMAGE_VIEW_SIZE_AUTO;
        break;
      case 2:
        image.props.attr_.sizePolicyValue_ = IMAGE_VIEW_SIZE_FILL_PARENT;
        break;
      case 3:
        imageState.set(resource::Image::Empty());
        break;
      case 4:
        imageState.set(resource::Image::FromNative(&native, 0, 10, 0, 0));
        break;
      case 5:
        imageState.set(resource::Image::FromNative(&native, overflowPixels, 10, 0, 0));
        break;
      case 6:
        image.props.image_ = 0;
        break;
      }
      width = 123;
      LOKA_VERIFY(!controller.queryNaturalWidth(&image, width));
      LOKA_VERIFY(width == 123);
    }
  }
}

void testWin32TextNaturalWidthAnswer()
{
  using namespace loka::app;
  using namespace loka::core;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96), loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
  {
    HWND root = CreateWindowExW(
        0, L"STATIC", L"natural-text", WS_POPUP, 0, 0, 640, 160, NULL, NULL, GetModuleHandleW(NULL), NULL);
    LOKA_VERIFY(root != NULL);
    {
      Win32ScenePlatformController controller(root, scales[scaleIndex]);
      RegisterWin32BuiltInSupport(controller);
      const TextStyle styles[] = {TextStyle(), SmallLabel, SmallLabel + Bold, FontSize<24>() + Italic};
      for (int i = 0; i < 4; ++i)
      {
        TextProps props("Width & italic Wj");
        props.textStyle_ = styles[i];
        TextNode text(props);
        HWND child = projectFontText(controller, root, text);
        LOGFONTW descriptor;
        const HFONT nativeFont = readFont(child, descriptor);
        RECT measured = {0, 0, 0, 0};
        // Invoke the context's own CALCRECT path with the font installed on its STATIC.
        LOKA_VERIFY(Win32TextContext::measureTextRect(child, nativeFont, L"Width & italic Wj", measured));
        short width = 0;
        LOKA_VERIFY(controller.queryNaturalWidth(&text, width));
        LOKA_VERIFY(width == scales[scaleIndex].measurementToLu(measured.right - measured.left));
        // Independent GDI oracle keeps a shared-helper mutation discriminating.
        HDC dc = GetDC(child);
        LOKA_VERIFY(dc != NULL);
        HGDIOBJ previous = SelectObject(dc, nativeFont);
        LOKA_VERIFY(previous && previous != HGDI_ERROR);
        RECT expected = {0, 0, 0, 0};
        LOKA_VERIFY(DrawTextW(dc, L"Width & italic Wj", -1, &expected, DT_LEFT | DT_NOPREFIX | DT_CALCRECT));
        LOKA_VERIFY(SelectObject(dc, previous) != NULL);
        LOKA_VERIFY(ReleaseDC(child, dc));
        LOKA_VERIFY(measured.right == expected.right && measured.bottom == expected.bottom);
      }
      PushStateTracker tracker;
      MutableState<String> label(String::Literal("i"));
      MutableState<TextStyle> style((FontSize<12>()));
      tracker.addState(&label);
      tracker.addState(&style);
      TextProps liveProps;
      liveProps.text(&label);
      liveProps.textStyleState_ = &style;
      TextNode live(liveProps);
      short before = 0, after = 0;
      LOKA_VERIFY(controller.queryNaturalWidth(&live, before));
      {
        StateTrackerGuard guard(&tracker);
        label.set(String::Literal("A much longer current label"));
        style.set(FontSize<24>() + Bold);
      }
      LOKA_VERIFY(controller.queryNaturalWidth(&live, after));
      LOKA_VERIFY(after > before);
      TextProps snapshotProps("A much longer current label");
      snapshotProps.textStyle_ = FontSize<24>() + Bold;
      TextNode snapshot(snapshotProps);
      short snapshotWidth = 0;
      LOKA_VERIFY(controller.queryNaturalWidth(&snapshot, snapshotWidth));
      LOKA_VERIFY(after == snapshotWidth);
      const wchar_t wideLabel[] = {0x65e5, 0x672c, 0x8a9e, 0};
      TextNode unicode(TextProps(String(loka::win32::CreateWin32StringFromUtf16(wideLabel, 3))));
      RECT unicodeRect = {0, 0, 0, 0};
      LOKA_VERIFY(Win32TextContext::measureTextRect(root, controller.displayFont(), wideLabel, unicodeRect));
      LOKA_VERIFY(controller.queryNaturalWidth(&unicode, after));
      LOKA_VERIFY(after == scales[scaleIndex].measurementToLu(unicodeRect.right));
      TextNode missing((TextProps()));
      const String refusedString(Managed<loka::platform::String>::Wrap(new RefusingNaturalWidthString()));
      TextNode conversionFailure((TextProps(refusedString)));
      short refused = 13;
      LOKA_VERIFY(!controller.queryNaturalWidth(&conversionFailure, refused));
      LOKA_VERIFY(refused == 13);
      LOKA_VERIFY(!controller.queryNaturalWidth(&missing, refused));
      const char *declines[] = {"", "one\ntwo", "one\rtwo", "\n", "\r"};
      for (int i = 0; i < 5; ++i)
      {
        TextNode text((TextProps(declines[i])));
        LOKA_VERIFY(!controller.queryNaturalWidth(&text, refused));
        LOKA_VERIFY(refused == 13);
      }
      TextNode huge(TextProps(String(std::string(32768, 'W'))));
      LOKA_VERIFY(!controller.queryNaturalWidth(&huge, refused));
      LOKA_VERIFY(refused == 13);
      // A null font keeps the height path's historical meaning: the DC's own font.
      RECT noFont = {0, 0, 0, 0};
      LOKA_VERIFY(Win32TextContext::measureTextRect(root, NULL, L"text", noFont));
      LOKA_VERIFY(noFont.right > 0);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
  HWND refusedRoot = CreateWindowExW(
      0, L"STATIC", L"refused-text", WS_POPUP, 0, 0, 100, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(refusedRoot != NULL);
  Win32ScenePlatformController refusedController(refusedRoot,
                                                 loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  LOKA_VERIFY(DestroyWindow(refusedRoot));
  LOKA_VERIFY(GetDC(refusedRoot) == NULL);
  TextNode text(TextProps("No DC"));
  short refused = 13;
  LOKA_VERIFY(!refusedController.queryNaturalWidth(&text, refused));
  LOKA_VERIFY(refused == 13);
}

void testWin32SmallLabelNaturalWidth()
{
  using namespace loka::app;
  Win32ScenePlatformController controller(NULL, loka::win32::Win32DisplayScale(96, loka::app::RailMetrics()));
  TextNode body(TextProps("Alignment sample WWW"));
  TextProps captionProps("Alignment sample WWW");
  captionProps.textStyle_ = SmallLabel;
  TextNode caption(captionProps);
  short bodyWidth = 0, captionWidth = 0;
  LOKA_VERIFY(controller.queryNaturalWidth(&body, bodyWidth));
  LOKA_VERIFY(controller.queryNaturalWidth(&caption, captionWidth));
  // Acceptance pin requires the SmallLabel font-role row from #1285.
  LOKA_VERIFY(captionWidth < bodyWidth);
}

void testWin32RibbonGroupNaturalWidthTraversal()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::dsl;
  using namespace loka::dsl::testing;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96), loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  const char *captions[] = {"Alignment", "Alignment and paragraph positioning controls"};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
    for (int captionIndex = 0; captionIndex < 2; ++captionIndex)
    {
      const loka::win32::Win32DisplayScale &scale = scales[scaleIndex];
      HWND root = CreateWindowExW(0,
                                  L"STATIC",
                                  L"natural-group",
                                  WS_POPUP,
                                  0,
                                  0,
                                  scale.clientLengthToNative(960).px,
                                  scale.clientLengthToNative(160).px,
                                  NULL,
                                  NULL,
                                  GetModuleHandleW(NULL),
                                  NULL);
      LOKA_VERIFY(root != NULL);
      {
        Win32ScenePlatformController controller(root, scale);
        NodeDefinitionBase *definition =
            (RibbonControl().testId("groupRibbon")
             << RibbonItem("Open")
             << (RibbonGroup(captions[captionIndex]) << RibbonItem("L") << RibbonItem("C") << RibbonItem("R"))
             << RibbonItem("Close"))
                .clone();
        LOKA_VERIFY(definition != 0);
        Scene scene(definition);
        LOKA_VERIFY(scene.mount(&controller));
        SceneTestAccess::updateAttached(scene, true);
        controller.relayout(960, 160);
        ButtonNode *buttons[5] = {0, 0, 0, 0, 0};
        short widths[5] = {0, 0, 0, 0, 0};
        FlowError error;
        for (int i = 0; i < 5; ++i)
        {
          LOKA_VERIFY(
              ResolveSelector(&scene, WithinAnchor("groupRibbon").descendant<ButtonNode>(i + 1), buttons[i], error)
              == FLOW_STEP_SUCCEEDED);
          LOKA_VERIFY(controller.queryNaturalWidth(buttons[i], widths[i]));
        }
        TextNode *caption = 0;
        LOKA_VERIFY(ResolveSelector(&scene, WithinAnchor("groupRibbon").descendant<TextNode>(1), caption, error)
                    == FLOW_STEP_SUCCEEDED);
        short captionWidth = 0;
        LOKA_VERIFY(controller.queryNaturalWidth(caption, captionWidth));
        const int gap = Win32SceneLayout::kGap;
        const int itemsWidth = widths[1] + gap + widths[2] + gap + widths[3];
        const int groupWidth = itemsWidth > captionWidth ? itemsWidth : captionWidth;
        if (captionIndex == 1)
          LOKA_VERIFY(captionWidth > itemsWidth);
        const int groupX = Win32SceneLayout::kRootInset + widths[0] + gap;
        verifyButtonSeat(buttons[0], root, scale, Win32SceneLayout::kRootInset, widths[0]);
        int x = groupX + RibbonGroupNode::kFrameInset;
        for (int i = 1; i < 4; ++i)
        {
          verifyButtonSeat(buttons[i], root, scale, x, widths[i]);
          x += widths[i] + gap;
        }
        verifyButtonSeat(
            buttons[4], root, scale, groupX + groupWidth + 2 * RibbonGroupNode::kFrameInset + gap, widths[4]);
        // STATIC spans the inset content seat; inspect the real context's native projection.
        HWND captionWindow = NULL;
        for (HWND child = GetWindow(root, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
          wchar_t className[32];
          LOKA_VERIFY(GetClassNameW(child, className, 32));
          if (std::wcscmp(className, L"Static") == 0 || std::wcscmp(className, L"STATIC") == 0)
            captionWindow = child;
        }
        LOKA_VERIFY(captionWindow != NULL);
        const RECT seat = childRectInParent(captionWindow, root);
        LOKA_VERIFY(seat.left == scale.projectEdge(groupX + RibbonGroupNode::kFrameInset));
        LOKA_VERIFY(seat.right == scale.projectEdge(groupX + RibbonGroupNode::kFrameInset + groupWidth));
        SceneTestAccess::unmount(scene);
        controller.drainNativeRetirements();
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
}

void testWin32RibbonNaturalWidthTraversal()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::dsl;
  using namespace loka::dsl::testing;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
  {
    const loka::win32::Win32DisplayScale &scale = scales[scaleIndex];
    HWND root = CreateWindowExW(0, L"STATIC", L"natural-ribbon", WS_POPUP, 0, 0,
                                scale.clientLengthToNative(640).px, scale.clientLengthToNative(160).px,
                                NULL, NULL, GetModuleHandleW(NULL), NULL);
    LOKA_VERIFY(root != NULL);
    {
      Win32ScenePlatformController controller(root, scale);
      NodeDefinitionBase *definition =
          (Column() << (RibbonControl().testId("naturalRibbon")
                        << RibbonItem("New") << RibbonItem("Save As...") << RibbonItem("Fixed").width(120))
                    << (Row().testId("sharedRow") << Button("New") << Button("Save As..."))).clone();
      LOKA_VERIFY(definition != 0);
      Scene scene(definition);
      LOKA_VERIFY(scene.mount(&controller));
      SceneTestAccess::updateAttached(scene, true);
      controller.relayout(640, 160);
      LOKA_VERIFY(countChildWindows(root) == 5);
      const int widths[] = {expectedPushButtonWidth(controller, L"New"),
                            expectedPushButtonWidth(controller, L"Save As..."), 120};
      const int gap = Win32SceneLayout::kGap;
      int x = Win32SceneLayout::kRootInset;
      for (int i = 0; i < 3; ++i)
      {
        ButtonNode *button = 0;
        FlowError error;
        LOKA_VERIFY(ResolveSelector(&scene, WithinAnchor("naturalRibbon").descendant<ButtonNode>(i + 1),
                                    button, error) == FLOW_STEP_SUCCEEDED);
        LOKA_VERIFY(button != 0);
        Win32ButtonContext *context = static_cast<Win32ButtonContext *>(button->getContext());
        LOKA_VERIFY(context != 0);
        LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(context->hwnd(), WM_GETFONT, 0, 0))
                    == controller.displayFont());
        verifyButtonSeat(button, root, scale, x, widths[i]);
        x += widths[i] + gap;
      }
      // Different titles remain equal seats in an ordinary Row.
      const int sharedWidth = (640 - 2 * Win32SceneLayout::kRootInset - gap) / 2;
      LOKA_VERIFY(2 * sharedWidth + gap == 640 - 2 * Win32SceneLayout::kRootInset);
      for (int i = 0; i < 2; ++i)
      {
        ButtonNode *button = 0;
        FlowError error;
        LOKA_VERIFY(ResolveSelector(&scene, WithinAnchor("sharedRow").descendant<ButtonNode>(i + 1),
                                    button, error) == FLOW_STEP_SUCCEEDED);
        LOKA_VERIFY(button != 0);
        verifyButtonSeat(button, root, scale, Win32SceneLayout::kRootInset + i * (sharedWidth + gap), sharedWidth);
      }
      SceneTestAccess::unmount(scene);
      controller.drainNativeRetirements();
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

void testWin32NaturalWidthDirectRow()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scale(144, loka::win32::DefaultRailMetrics());
  HWND root = CreateWindowExW(0, L"STATIC", L"natural-direct", WS_POPUP, 0, 0,
                              scale.clientLengthToNative(640).px, scale.clientLengthToNative(160).px,
                              NULL, NULL, GetModuleHandleW(NULL), NULL);
  LOKA_VERIFY(root != NULL);
  {
    Win32ScenePlatformController controller(root, scale);
    StackProps props;
    props.rowUndeclaredWidth_ = ROW_UNDECLARED_WIDTH_NATURAL;
    DirectNaturalWidthRow row(props);
    ButtonNode *first = new ButtonNode(ButtonProps().text("New"));
    ButtonNode *second = new ButtonNode(ButtonProps().text("Save As..."));
    row.addChild(first);
    row.addChild(second);
    controller.onChange(&row, scene::NODE_DIRTY_NONE, false);
    controller.relayout(640, 160);
    const int firstWidth = expectedPushButtonWidth(controller, L"New");
    const int secondWidth = expectedPushButtonWidth(controller, L"Save As...");
    verifyButtonSeat(first, root, scale, Win32SceneLayout::kRootInset, firstWidth);
    verifyButtonSeat(
        second, root, scale, Win32SceneLayout::kRootInset + firstWidth + Win32SceneLayout::kGap, secondWidth);
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
  }
  {
    Win32ScenePlatformController controller(root, scale);
    StackProps props;
    props.rowUndeclaredWidth_ = ROW_UNDECLARED_WIDTH_NATURAL;
    DirectNaturalWidthRow row(props);
    ButtonNode *first = new ButtonNode(ButtonProps().text("< Back"));
    TextProps titleProps("A deliberately long toolbar title that must shrink before the last button");
    titleProps.blockStyle_ = BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS);
    TextNode *title = new TextNode(titleProps);
    ButtonNode *last = new ButtonNode(ButtonProps().text("Main"));
    row.addChild(first);
    row.addChild(title);
    row.addChild(last);
    controller.onChange(&row, scene::NODE_DIRTY_NONE, false);
    short firstWidth = 0, titleWidth = 0, lastWidth = 0;
    LOKA_VERIFY(controller.queryNaturalWidth(first, firstWidth));
    LOKA_VERIFY(controller.queryNaturalWidth(title, titleWidth));
    LOKA_VERIFY(controller.queryNaturalWidth(last, lastWidth));
    const int titleSeat = titleWidth / 2;
    const int offer = firstWidth + lastWidth + 2 * Win32SceneLayout::kGap + titleSeat;
    controller.relayout(offer + 2 * Win32SceneLayout::kRootInset, 160);
    verifyButtonSeat(first, root, scale, Win32SceneLayout::kRootInset, firstWidth);
    const int lastX = Win32SceneLayout::kRootInset + firstWidth + titleSeat + 2 * Win32SceneLayout::kGap;
    verifyButtonSeat(last, root, scale, lastX, lastWidth);
    Win32TextContext *context = static_cast<Win32TextContext *>(title->getContext());
    LOKA_VERIFY(context && context->hwnd());
    const RECT frame = childRectInParent(context->hwnd(), root);
    const int titleX = Win32SceneLayout::kRootInset + firstWidth + Win32SceneLayout::kGap;
    LOKA_VERIFY(frame.right - frame.left == scale.nativeLength(titleX, titleX + titleSeat).px);
    LOKA_VERIFY(titleSeat > 0 && titleSeat < titleWidth);
    LOKA_VERIFY(scale.projectEdge(lastX + lastWidth) <= scale.projectEdge(Win32SceneLayout::kRootInset + offer));
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32AttributedTextInksAndAdditivity()
{
  using namespace loka::app;
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    HDC source = GetDC(root);
    LOKA_VERIFY(source != NULL);
    HDC dc = CreateCompatibleDC(source);
    HBITMAP bitmap = CreateCompatibleBitmap(source, 400, 60);
    LOKA_VERIFY(dc && bitmap);
    HGDIOBJ previous = SelectObject(dc, bitmap);
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    const RECT rect = {0, 0, 400, 60};
    LOKA_VERIFY(FillRect(dc, &rect, GetSysColorBrush(COLOR_BTNFACE)));
    const COLORREF sentinel = RGB(1, 2, 3);
    SetTextColor(dc, sentinel);
    Win32AttributedTextTable table;
    const TextStyle font = FontSize<24>();
    const AttributedString runs = Styled("MMMM", font + Red) + Styled("MMMM", font) + Styled("MMMM", font + Blue);
    LOKA_VERIFY(table.build(runs, BlockStyle(), 400, dc, controller));
    LOKA_VERIFY(table.draw(dc, rect, BlockStyle()));
    LOKA_VERIFY(GetTextColor(dc) == sentinel);
    const int runWidth = measureSpan(root, controller.textFont(font).font(), L"MMMM", 4);
    const COLORREF inks[] = {RGB(0xC4, 0x2B, 0x1C), GetSysColor(COLOR_BTNTEXT), RGB(0x0F, 0x6C, 0xBD)};
    for (int run = 0; run < 3; ++run)
    {
      int count = 0;
      for (int y = 0; y < table.height(); ++y)
        for (int x = run * runWidth; x < (run + 1) * runWidth; ++x)
          if (GetPixel(dc, x, y) == inks[run])
            ++count;
      std::printf("AttributedText run %d ink pixels=%d\n", run, count);
      LOKA_VERIFY(count > 0);
    }
    Win32AttributedTextTable split, uniform;
    const AttributedString splitValue = Styled("AV", Red) + Styled("AWAY", TextStyle());
    const AttributedString uniformValue = Styled("AVAWAY", TextStyle());
    LOKA_VERIFY(split.build(splitValue, BlockStyle(), 400, dc, controller));
    LOKA_VERIFY(uniform.build(uniformValue, BlockStyle(), 400, dc, controller));
    std::printf("GDI color-only additivity: split=%d uniform=%d\n", split.width(), uniform.width());
    LOKA_VERIFY(split.width() == uniform.width());
    const int narrow = measureSpan(root, controller.displayFont(), L"AVA", 3);
    const BlockStyle wrap = BlockStyle().wrap(TEXT_WRAP_CHAR);
    LOKA_VERIFY(split.build(splitValue, wrap, narrow, dc, controller));
    LOKA_VERIFY(uniform.build(uniformValue, wrap, narrow, dc, controller));
    std::wstring splitLines, uniformLines;
    LOKA_VERIFY(split.joinLines(splitLines));
    LOKA_VERIFY(uniform.joinLines(uniformLines));
    LOKA_VERIFY(splitLines.find(L'\n') != std::wstring::npos);
    LOKA_VERIFY(splitLines == uniformLines);
    SelectObject(dc, previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(root, source);
  }
  DestroyWindow(root);
}

void testWin32RibbonGroupEdgesEnsureGeometryAndLifecycle()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  const int dpis[] = {96, 144};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
  {
    const loka::win32::Win32DisplayScale scale(dpis[scaleIndex], RailMetrics());
    HWND root = CreateWindowExW(
        0, L"STATIC", L"ribbon-edge-host", WS_POPUP, 0, 0, 600, 300, NULL, NULL, GetModuleHandleW(NULL), NULL);
    LOKA_VERIFY(root != NULL);
    {
      Win32ScenePlatformController controller(root, scale);
      RibbonGroupNode group((RibbonGroupProps()));
      StackNode *content = new StackNode(StackProps(STACK_AXIS_COLUMN));
      ButtonNode *button = new ButtonNode(ButtonProps().text("New"));
      content->addChild(button);
      content->addChild(new TextNode(TextProps("File")));
      group.addChild(content);
      const RibbonGroupEdge roles[] = {RIBBON_GROUP_EDGE_LEFT, RIBBON_GROUP_EDGE_RIGHT, RIBBON_GROUP_EDGE_BOTTOM};
      RibbonGroupEdgeNode *edges[3];
      Win32RibbonGroupEdgeContext *contexts[3] = {0, 0, 0};
      HWND windows[3] = {0, 0, 0};
      for (int i = 0; i < 3; ++i)
      {
        edges[i] = new RibbonGroupEdgeNode(RibbonGroupEdgeProps(roles[i]));
        group.addChild(edges[i]);
      }
      NotifySubtreeNodeAttached(&group);
      controller.onChange(&group, NODE_DIRTY_NONE, false);
      RefusedNodeHandler foreign(NodeTypeToken<RibbonGroupEdgeNode>());
      LOKA_VERIFY(!controller.registerNodeHandler(&foreign));
      for (int pass = 0; pass < 2; ++pass)
      {
        const int width = 320 + pass * 40;
        controller.relayout(width, 160);
        int edgeCount = 0;
        for (HWND child = GetWindow(root, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
          wchar_t name[64];
          LOKA_VERIFY(GetClassNameW(child, name, 64));
          if (std::wcscmp(name, L"LOKA_RIBBON_GROUP_EDGE") != 0)
            continue;
          ++edgeCount;
          for (int i = 0; i < 3; ++i)
            if (reinterpret_cast<void *>(GetWindowLongPtr(child, GWLP_USERDATA)) == edges[i]->getContext())
            {
              if (pass == 0)
                windows[i] = child;
              else
                LOKA_VERIFY(windows[i] == child);
            }
        }
        LOKA_VERIFY(edgeCount == 3);
        RECT frames[3];
        for (int i = 0; i < 3; ++i)
        {
          LOKA_VERIFY(windows[i] && IsWindow(windows[i]));
          LOKA_VERIFY((GetWindowLongPtr(windows[i], GWL_STYLE) & WS_VISIBLE) != 0);
          if (pass == 0)
            contexts[i] = static_cast<Win32RibbonGroupEdgeContext *>(edges[i]->getContext());
          LOKA_VERIFY(contexts[i] && edges[i]->getContext() == contexts[i]);
          frames[i] = childRectInParent(windows[i], root);
          RECT client;
          LOKA_VERIFY(GetClientRect(windows[i], &client));
          LOKA_VERIFY(client.right == frames[i].right - frames[i].left);
          LOKA_VERIFY(client.bottom == frames[i].bottom - frames[i].top);
          const PaintQuery eligible = {Win32RetirableContext::paintScope(), PLACEMENT_ELIGIBLE};
          const PaintQuery pending = {eligible.scope, PLACEMENT_PENDING};
          LOKA_VERIFY(contexts[i]->queryPaintDamage(eligible).kind == PAINT_ANSWER_NATIVE_SCHEDULED);
          LOKA_VERIFY(contexts[i]->queryPaintDamage(pending).reason == PAINT_REFUSED_PLACEMENT_UNSETTLED);
        }
        const int inset = Win32SceneLayout::kRootInset;
        LOKA_VERIFY(frames[0].left == scale.projectEdge(inset));
        LOKA_VERIFY(frames[0].top == scale.projectEdge(inset));
        LOKA_VERIFY(frames[0].right == scale.projectEdge(inset + 1));
        LOKA_VERIFY(frames[1].right == scale.projectEdge(width - inset));
        LOKA_VERIFY(frames[1].left == scale.projectEdge(width - inset - 1));
        LOKA_VERIFY(frames[1].top == frames[0].top);
        LOKA_VERIFY(frames[0].bottom == frames[2].top && frames[1].bottom == frames[2].top);
        LOKA_VERIFY(frames[2].left == frames[0].left && frames[2].right == frames[1].right);
        LOKA_VERIFY(frames[2].bottom > frames[2].top);
        if (scaleIndex == 0)
          LOKA_VERIFY(frames[2].bottom - frames[2].top == 1);
      }
      NotifySubtreeNodeDetached(&group);
      LifecycleFactTestAccess::DeliverFacts(&group);
      for (int i = 0; i < 3; ++i)
      {
        LOKA_VERIFY(edges[i]->getContext() == contexts[i] && IsWindow(windows[i]));
        LOKA_VERIFY((GetWindowLongPtr(windows[i], GWL_STYLE) & WS_VISIBLE) == 0);
      }
      NotifySubtreeNodeAttached(&group);
      LifecycleFactTestAccess::DeliverFacts(&group);
      for (int i = 0; i < 3; ++i)
        LOKA_VERIFY((GetWindowLongPtr(windows[i], GWL_STYLE) & WS_VISIBLE) != 0);
      LifecycleFactTestAccess::MarkSubtreeRetired(&group);
      controller.releaseNodeContexts(&group);
      for (int i = 0; i < 3; ++i)
      {
        LOKA_VERIFY(edges[i]->getContext() == 0 && IsWindow(windows[i]));
        LOKA_VERIFY((GetWindowLongPtr(windows[i], GWL_STYLE) & WS_VISIBLE) == 0);
        LOKA_VERIFY(GetWindowLongPtr(windows[i], GWLP_USERDATA) == 0);
      }
      controller.drainNativeRetirements();
      for (int i = 0; i < 3; ++i)
        LOKA_VERIFY(!IsWindow(windows[i]));
      controller.onChange(0, NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

namespace
{
  int expectedPushButtonHeightPixels(const Win32ScenePlatformController &controller)
  {
    HDC dc = GetDC(NULL);
    LOKA_VERIFY(dc != NULL);
    LOKA_VERIFY(controller.displayFont() != NULL);
    HGDIOBJ previous = SelectObject(dc, controller.displayFont());
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    TEXTMETRICW text;
    LOKA_VERIFY(GetTextMetricsW(dc, &text));
    LOKA_VERIFY(SelectObject(dc, previous) != NULL);
    LOKA_VERIFY(ReleaseDC(NULL, dc));
    // 4 DIPs per side at dpi only, written out independently of the rail's projection.
    return static_cast<int>(text.tmHeight) + 2 * MulDiv(4, static_cast<int>(controller.displayScale().dpi()), 96);
  }

  BOOL WINAPI declineButtonTextMetrics(HDC, LPTEXTMETRICW)
  {
    return FALSE;
  }

  HWND buttonHeightHost(const loka::win32::Win32DisplayScale &scale)
  {
    HWND root = CreateWindowExW(0, L"STATIC", L"button-height", WS_POPUP, 0, 0,
                               scale.clientLengthToNative(640).px, scale.clientLengthToNative(160).px,
                               NULL, NULL, GetModuleHandleW(NULL), NULL);
    LOKA_VERIFY(root != NULL);
    return root;
  }

  void verifyButtonCenteredRow(Win32ScenePlatformController &controller, HWND root, bool direct, bool declined)
  {
    using namespace loka::app;
    StackProps props(STACK_AXIS_ROW);
    props.alignVertical(VERTICAL_ALIGNMENT_CENTER);
    StackNode *row = direct ? new DirectNaturalWidthRow(props) : new StackNode(props);
    ButtonNode *button = new ButtonNode(ButtonProps().text("Button"));
    EditTextNode *field = new EditTextNode((EditTextProps()));
    row->addChild(button);
    row->addChild(field);
    controller.onChange(row, scene::NODE_DIRTY_NONE, false);
    controller.relayout(640, 160);
    Win32ButtonContext *buttonContext = static_cast<Win32ButtonContext *>(button->getContext());
    Win32EditTextContext *fieldContext = static_cast<Win32EditTextContext *>(field->getContext());
    LOKA_VERIFY(buttonContext && fieldContext);
    const RECT buttonFrame = childRectInParent(buttonContext->hwnd(), root);
    const RECT fieldFrame = childRectInParent(fieldContext->hwnd(), root);
    const loka::win32::Win32DisplayScale &scale = controller.displayScale();
    LOKA_VERIFY(std::abs((buttonFrame.top + buttonFrame.bottom) - (fieldFrame.top + fieldFrame.bottom))
                <= 2 * scale.nativeLength(0, 1).px);
    if (declined)
    {
      const int top = Win32SceneLayout::kRootInset;
      LOKA_VERIFY(buttonFrame.top == scale.projectEdge(top));
      LOKA_VERIFY(buttonFrame.bottom == scale.projectEdge(top + layout::FallbackControlMetrics::kButtonHeight));
    }
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    delete row;
  }
}

void testWin32ButtonNativeHeightColumn()
{
  using namespace loka::app;
  // 96 dpi with the default rail metrics is the production configuration; there
  // spaceScale 5/4 would widen a 4-DIP inset to 5 px if it leaked into the margin.
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96), loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int i = 0; i < 3; ++i)
  {
    const loka::win32::Win32DisplayScale &scale = scales[i];
    HWND root = buttonHeightHost(scale);
    {
      Win32ScenePlatformController controller(root, scale);
      StackNode column((StackProps(STACK_AXIS_COLUMN)));
      ButtonNode *first = new ButtonNode(ButtonProps().text("First"));
      ButtonNode *second = new ButtonNode(ButtonProps().text("Second"));
      column.addChild(first);
      column.addChild(second);
      controller.onChange(&column, scene::NODE_DIRTY_NONE, false);
      controller.relayout(640, 160);
      const int nativeHeight = expectedPushButtonHeightPixels(controller);
      const int height = scale.measurementToLu(nativeHeight);
      LOKA_VERIFY(controller.rowLayoutMetrics().buttonHeight == height);
      const RECT frame = childRectInParent(static_cast<Win32ButtonContext *>(first->getContext())->hwnd(), root);
      const RECT next = childRectInParent(static_cast<Win32ButtonContext *>(second->getContext())->hwnd(), root);
      const int top = Win32SceneLayout::kRootInset;
      LOKA_VERIFY(frame.top == scale.projectEdge(top));
      LOKA_VERIFY(frame.bottom == scale.projectEdge(top + height));
      LOKA_VERIFY(std::abs(frame.bottom - frame.top - nativeHeight) <= scale.nativeLength(0, 1).px);
      LOKA_VERIFY(next.top == scale.projectEdge(top + height + Win32SceneLayout::kGap));
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

void testWin32ButtonNativeHeightCenteredRow()
{
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96), loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int i = 0; i < 3; ++i)
    for (int direct = 0; direct < 2; ++direct)
    {
      HWND root = buttonHeightHost(scales[i]);
      {
        Win32ScenePlatformController controller(root, scales[i]);
        verifyButtonCenteredRow(controller, root, direct != 0, false);
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
}

void testWin32ButtonDeclinedHeightKeepsRowAligned()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scale(96);
  for (int direct = 0; direct < 2; ++direct)
  {
    HWND root = buttonHeightHost(scale);
    Win32ScenePlatformController *controller = NULL;
    HDC probe = GetDC(root);
    LOKA_VERIFY(probe != NULL);
    TEXTMETRICW text;
    LOKA_VERIFY(GetTextMetricsW(probe, &text));
    {
      // Refuse only construction: subsequent GDI queries must answer natively.
      Win32ImportRefusal refusal("gdi32.dll", "GetTextMetricsW",
                                 reinterpret_cast<ULONG_PTR>(&declineButtonTextMetrics));
      LOKA_VERIFY(!GetTextMetricsW(probe, &text));
      controller = new Win32ScenePlatformController(root, scale);
    }
    LOKA_VERIFY(GetTextMetricsW(probe, &text));
    LOKA_VERIFY(ReleaseDC(root, probe));
    const int nativeHeight = expectedPushButtonHeightPixels(*controller);
    LOKA_VERIFY(scale.measurementToLu(nativeHeight) != layout::FallbackControlMetrics::kButtonHeight);
    LOKA_VERIFY(controller->rowLayoutMetrics().buttonHeight == layout::FallbackControlMetrics::kButtonHeight);
    LOKA_VERIFY(Win32SceneLayout::spacing().horizontalGap() == Win32SceneLayout::kGap);
    verifyButtonCenteredRow(*controller, root, direct != 0, true);
    // A DPI change must not split the cached Stack copy from the Button reader.
    controller->updateDisplayScale(loka::win32::Win32DisplayScale(144));
    LOKA_VERIFY(controller->rowLayoutMetrics().buttonHeight == layout::FallbackControlMetrics::kButtonHeight);
    LOKA_VERIFY(Win32SceneLayout::spacing().horizontalGap() == Win32SceneLayout::kGap);
    verifyButtonCenteredRow(*controller, root, direct != 0, true);
    delete controller;
    LOKA_VERIFY(DestroyWindow(root));
  }
}

namespace
{
  // Observe the offered seat at the existing projection door, then use the
  // production Text node, handler, context and native layout unchanged.
  class NaturalHeightController : public Win32ScenePlatformController
  {
  public:
    NaturalHeightController(HWND root, const loka::win32::Win32DisplayScale &scale)
        : Win32ScenePlatformController(root, scale)
    {
    }
    virtual bool prepareProjectedLayout(loka::app::scene::Node *node, loka::app::scene::LayoutState &state)
    {
      if (node && node->asTextNode())
      {
        short answer = 0;
        LOKA_VERIFY(this->queryNaturalHeight(node, answer));
        LOKA_VERIFY(state.height == answer);
      }
      return Win32ScenePlatformController::prepareProjectedLayout(node, state);
    }
  };

  void verifyTextHeightFrame(
      Win32ScenePlatformController &controller, loka::app::TextNode &text, HWND root, int top, short answer)
  {
    Win32TextContext *context = static_cast<Win32TextContext *>(text.getContext());
    LOKA_VERIFY(context && context->hwnd());
    const RECT frame = childRectInParent(context->hwnd(), root);
    LOKA_VERIFY(frame.top == controller.displayScale().projectEdge(top));
    LOKA_VERIFY(frame.bottom == controller.displayScale().projectEdge(top + answer));
    // The query calls MinimumTextHeight on root; layout calls the same function
    // on the Text HWND. Also compare the two DC metrics independently below.
    const loka::app::TextStyle style = text.props.resolvedTextStyle();
    if (style.declaresFont())
    {
      const HWND windows[] = {root, context->hwnd()};
      int heights[2] = {0, 0};
      for (int i = 0; i < 2; ++i)
      {
        HDC dc = GetDC(windows[i]);
        LOKA_VERIFY(dc != NULL);
        HGDIOBJ previous = SelectObject(dc, controller.fallbackFont(style));
        LOKA_VERIFY(previous && previous != HGDI_ERROR);
        TEXTMETRICW metrics;
        LOKA_VERIFY(GetTextMetricsW(dc, &metrics));
        heights[i] = controller.displayScale().measurementToLu(metrics.tmHeight + metrics.tmExternalLeading);
        LOKA_VERIFY(SelectObject(dc, previous) != NULL);
        LOKA_VERIFY(ReleaseDC(windows[i], dc));
      }
      LOKA_VERIFY(heights[0] == heights[1]);
      LOKA_VERIFY(answer == (heights[0] > 20 ? heights[0] : 20));
    }
  }
} // namespace

void testWin32TextNaturalHeightAlignedRow()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96),
      loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  const VerticalAlignment alignments[] = {VERTICAL_ALIGNMENT_TOP, VERTICAL_ALIGNMENT_CENTER, VERTICAL_ALIGNMENT_BOTTOM};
  const TextStyle styles[] = {FontSize<24>(), Title};
  for (int i = 0; i < 3; ++i)
    for (int direct = 0; direct < 2; ++direct)
      for (int alignment = 0; alignment < 3; ++alignment)
        for (int style = 0; style < 2; ++style)
        {
          HWND root = buttonHeightHost(scales[i]);
          {
            NaturalHeightController controller(root, scales[i]);
            StackProps props(STACK_AXIS_ROW);
            props.alignVertical(alignments[alignment]);
            StackNode *row = direct ? new DirectNaturalWidthRow(props) : new StackNode(props);
            TextProps label("Title");
            label.textStyle_ = styles[style];
            TextNode *text = new TextNode(label);
            ButtonNode *button = new ButtonNode(ButtonProps().text("Button"));
            row->addChild(text);
            row->addChild(button);
            short answer = 0;
            LOKA_VERIFY(controller.queryNaturalHeight(text, answer));
            if (style == 0)
              LOKA_VERIFY(answer > 20);
            controller.onChange(row, scene::NODE_DIRTY_NONE, false);
            controller.relayout(640, 160);
            const int buttonHeight = controller.rowLayoutMetrics().buttonHeight;
            const int rowHeight = answer > buttonHeight ? answer : buttonHeight;
            const int offset = alignment == 0 ? 0 : alignment == 1 ? (rowHeight - answer) / 2 : rowHeight - answer;
            verifyTextHeightFrame(controller, *text, root, Win32SceneLayout::kRootInset + offset, answer);
            if (alignment == 1)
            {
              const RECT textFrame =
                  childRectInParent(static_cast<Win32TextContext *>(text->getContext())->hwnd(), root);
              const RECT buttonFrame =
                  childRectInParent(static_cast<Win32ButtonContext *>(button->getContext())->hwnd(), root);
              LOKA_VERIFY(std::abs((textFrame.top + textFrame.bottom) - (buttonFrame.top + buttonFrame.bottom))
                          <= 2 * scales[i].nativeLength(0, 1).px);
            }
            controller.onChange(0, scene::NODE_DIRTY_NONE, false);
            delete row;
          }
          LOKA_VERIFY(DestroyWindow(root));
        }
}

void testWin32NaturalQueryTimerOutcomes()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND hwnd = attributedHost();
  {
    Win32ScenePlatformController controller(hwnd, loka::win32::Win32DisplayScale(96, RailMetrics()));
    Win32PlatformLayoutTraversal layout(&controller);
    MeasurementTimerCalls calls = {hwnd, 0, 0, 0, false};
    measurementTimerCalls = &calls;
    Win32ImportRefusal arm("user32.dll", "SetTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementTimer));
    Win32ImportRefusal cancel("user32.dll", "KillTimer", reinterpret_cast<ULONG_PTR>(&recordMeasurementCancellation));
    TextNode empty(TextProps(""));
    short size = 123;
    LOKA_VERIFY(layout.queryNaturalHeight(&empty, size) && size == 20 && calls.sets == 0);
    ButtonNode emptyButton(ButtonProps().text(""));
    LOKA_VERIFY(layout.queryNaturalWidth(&emptyButton, size) && size == expectedPushButtonWidth(controller, L""));
    TextNode missing((TextProps()));
    ButtonNode missingButton((ButtonProps()));
    StackNode other((StackProps()));
    ImageViewNode image((ImageViewProps()));
    TextNode cr(TextProps("a\rb")), lf(TextProps("a\nb"));
    TextProps wrappedProps("wrapped");
    wrappedProps.blockStyle_ = BlockStyle().wrap(TEXT_WRAP_WORD);
    TextNode wrapped(wrappedProps);
    size = 123;
    Node *widthDeclines[] = {0, &missing, &missingButton, &empty, &cr, &lf, &image, &other};
    for (size_t i = 0; i < sizeof(widthDeclines) / sizeof(widthDeclines[0]); ++i)
      LOKA_VERIFY(!layout.queryNaturalWidth(widthDeclines[i], size) && size == 123 && calls.sets == 0);
    Node *heightDeclines[] = {0, &missing, &wrapped, &cr, &lf, &emptyButton, &image, &other};
    for (size_t i = 0; i < sizeof(heightDeclines) / sizeof(heightDeclines[0]); ++i)
      LOKA_VERIFY(!layout.queryNaturalHeight(heightDeclines[i], size) && size == 123 && calls.sets == 0);
    int native = 0;
    loka::core::MutableState<loka::core::resource::Image> pixels(
        loka::core::resource::Image::FromNative(&native, 32, 10, 0, 0));
    ImageViewNode intrinsic(
        ImageViewProps().image(&pixels).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC)));
    LOKA_VERIFY(layout.queryNaturalWidth(&intrinsic, size) && size == 32 && calls.sets == 0);
    size = 123;
    {
      Win32ImportRefusal draw("user32.dll", "DrawTextW", reinterpret_cast<ULONG_PTR>(&reportWideTextRect));
      LOKA_VERIFY(!layout.queryNaturalWidth(&wrapped, size) && size == 123 && calls.sets == 0);
    }
    TextProps styledProps("styled");
    styledProps.textStyle_ = FontSize<24>();
    TextNode styled(styledProps);
    {
      Win32ImportRefusal extent("gdi32.dll", "GetTextExtentPoint32W", reinterpret_cast<ULONG_PTR>(&reportButtonExtent));
      const LONG extents[] = {-1, INT_MAX, SHRT_MAX};
      for (size_t i = 0; i < sizeof(extents) / sizeof(extents[0]); ++i)
      {
        reportedButtonExtent = extents[i];
        LOKA_VERIFY(!layout.queryNaturalWidth(&emptyButton, size) && size == 123 && calls.sets == 0);
      }
    }
    {
      Win32ImportRefusal metrics("gdi32.dll", "GetTextMetricsW", reinterpret_cast<ULONG_PTR>(&reportTallFont));
      LOKA_VERIFY(!layout.queryNaturalHeight(&styled, size) && size == 123 && calls.sets == 0);
    }
    Win32ImportRefusal metrics("gdi32.dll", "GetTextMetricsW", reinterpret_cast<ULONG_PTR>(&declineButtonTextMetrics));
    LOKA_VERIFY(!controller.queryNaturalHeight(&styled, size) && calls.sets == 0 && size == 123);
    LOKA_VERIFY(!layout.queryNaturalHeight(&styled, size) && calls.sets == 1 && size == 123);
    LOKA_VERIFY(controller.consumeMeasurementRetry(hwnd, calls.id));
    {
      // The width twin: a refused Button extent arms only through the layout door.
      Win32ImportRefusal extent("gdi32.dll", "GetTextExtentPoint32W", reinterpret_cast<ULONG_PTR>(&refuseButtonExtent));
      ButtonNode labelled(ButtonProps().text("Save"));
      LOKA_VERIFY(!controller.queryNaturalWidth(&labelled, size) && calls.sets == 1 && size == 123);
      LOKA_VERIFY(!layout.queryNaturalWidth(&labelled, size) && calls.sets == 2 && size == 123);
      LOKA_VERIFY(controller.consumeMeasurementRetry(hwnd, calls.id));
    }
    measurementTimerCalls = 0;
  }
  LOKA_VERIFY(DestroyWindow(hwnd));
}

void testWin32TextNaturalHeightAnswersAndDeclines()
{
  using namespace loka::app;
  using namespace loka::core;
  const loka::win32::Win32DisplayScale scales[] = {
      loka::win32::Win32DisplayScale(96),
      loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()),
      loka::win32::Win32DisplayScale(144, loka::win32::DefaultRailMetrics())};
  for (int i = 0; i < 3; ++i)
  {
    HWND root = buttonHeightHost(scales[i]);
    {
      Win32ScenePlatformController controller(root, scales[i]);
      const TextStyle styles[] = {TextStyle(), SmallLabel, Heading, Title, FontSize<24>()};
      for (int style = 0; style < 5; ++style)
        for (int empty = 0; empty < 2; ++empty)
        {
          TextProps props(empty ? "" : "Label");
          props.textStyle_ = styles[style];
          TextNode text(props);
          short answer = 0;
          LOKA_VERIFY(controller.queryNaturalHeight(&text, answer));
          if (style == 0)
            LOKA_VERIFY(answer == 20);
          controller.onChange(&text, loka::app::scene::NODE_DIRTY_NONE, false);
          controller.relayout(640, 160);
          verifyTextHeightFrame(controller, text, root, Win32SceneLayout::kRootInset, answer);
          controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
        }
      TextProps wrappedProps("wrapped");
      wrappedProps.blockStyle_ = BlockStyle().wrap(TEXT_WRAP_WORD);
      TextNode wrapped(wrappedProps);
      TextNode newline(TextProps("one\ntwo"));
      TextNode carriageReturn(TextProps("one\rtwo"));
      short sentinel = 123;
      LOKA_VERIFY(!controller.queryNaturalHeight(&wrapped, sentinel));
      LOKA_VERIFY(sentinel == 123);
      LOKA_VERIFY(!controller.queryNaturalHeight(&newline, sentinel));
      LOKA_VERIFY(sentinel == 123);
      LOKA_VERIFY(!controller.queryNaturalHeight(&carriageReturn, sentinel));
      LOKA_VERIFY(sentinel == 123);
      TextProps declaredProps("declared");
      declaredProps.textStyle_ = FontSize<24>();
      TextNode declared(declaredProps);
      {
        Win32ImportRefusal refusal(
            "gdi32.dll", "GetTextMetricsW", reinterpret_cast<ULONG_PTR>(&declineButtonTextMetrics));
        LOKA_VERIFY(!controller.queryNaturalHeight(&declared, sentinel));
        LOKA_VERIFY(sentinel == 123);
      }
      PushStateTracker tracker;
      MutableState<TextStyle> style((FontSize<12>()));
      tracker.addState(&style);
      TextProps liveProps("Live");
      liveProps.textStyleState_ = &style;
      TextNode live(liveProps);
      short before = 0, after = 0;
      LOKA_VERIFY(controller.queryNaturalHeight(&live, before));
      controller.onChange(&live, loka::app::scene::NODE_DIRTY_NONE, false);
      controller.relayout(640, 160);
      verifyTextHeightFrame(controller, live, root, Win32SceneLayout::kRootInset, before);
      {
        StateTrackerGuard guard(&tracker);
        style.set(FontSize<24>());
      }
      LOKA_VERIFY(controller.queryNaturalHeight(&live, after));
      LOKA_VERIFY(after > before);
      controller.relayout(640, 160);
      verifyTextHeightFrame(controller, live, root, Win32SceneLayout::kRootInset, after);
      controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

void testWin32ContainerGapLeafExits()
{
  using namespace loka::app;
  const RailMetrics metrics[] = {RailMetrics(), loka::win32::DefaultRailMetrics()};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
    for (int leaf = 0; leaf < 8; ++leaf)
    {
      const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
      HWND root = buttonHeightHost(scale);
      {
        Win32ScenePlatformController controller(root, scale);
        // Fragment gives Cell an unspecified height, exercising its natural exit.
        FragmentNode content((FragmentProps()));
        scene::Node *first = 0;
        switch (leaf)
        {
        case 0:
          first = new TextNode(TextProps("Text"));
          break;
        case 1:
          first = new ButtonNode(ButtonProps().text("Button"));
          break;
        case 2:
          first = new EditTextNode((EditTextProps()));
          break;
        case 3:
          first = new PopupMenuNode((PopupMenuProps()));
          break;
        case 4:
          first = new ImageViewNode((ImageViewProps()));
          break;
        case 5:
          first = new CellNode(CellProps().text("Cell"));
          break;
        case 6:
          first = new AttributedTextNode(AttributedTextProps(Styled("Styled", Bold)));
          break;
        case 7:
          first = new RectSurfaceNode(RectSurfaceProps().size(80, 30));
          break;
        }
        LOKA_VERIFY(first != 0);
        TextNode *next = new TextNode(TextProps("Following"));
        content.addChild(first);
        content.addChild(next);
        controller.onChange(&content, scene::NODE_DIRTY_NONE, false);
        // Root padding consumes the height, leaving an unspecified seat.
        controller.relayout(640, 2 * Win32SceneLayout::kRootInset);
        LOKA_VERIFY(first->getContext() && next->getContext());
        const RECT frame = childRectInParent(static_cast<Win32RetirableContext *>(first->getContext())->hwnd(), root);
        const RECT following = childRectInParent(static_cast<Win32TextContext *>(next->getContext())->hwnd(), root);
        LOKA_VERIFY(frame.left == scale.projectEdge(Win32SceneLayout::kRootInset));
        LOKA_VERIFY(frame.top == scale.projectEdge(Win32SceneLayout::kRootInset));
        // At these scales projection is injective; recover the actual painted
        // bottom independently of the leaf's returned layout advance.
        int bottom = Win32SceneLayout::kRootInset;
        if (leaf == 3)
        {
          // Combo-box native sizing includes the drop list; its logical seat
          // is the closed control height, as in the existing popup layout.
          bottom += layout::FallbackControlMetrics::kPopupMenuHeight;
        }
        else
        {
          while (scale.projectEdge(bottom) < frame.bottom)
            ++bottom;
          LOKA_VERIFY(frame.bottom == scale.projectEdge(bottom));
        }
        LOKA_VERIFY(following.top == scale.projectEdge(bottom + Win32SceneLayout::kGap));
        controller.onChange(0, scene::NODE_DIRTY_NONE, false);
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
}

void testWin32ContainerGapColumnAndPassThrough()
{
  using namespace loka::app;
  const RailMetrics metrics[] = {RailMetrics(), loka::win32::DefaultRailMetrics()};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
    for (int direct = 0; direct < 2; ++direct)
    {
      const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
      HWND root = buttonHeightHost(scale);
      {
        Win32ScenePlatformController controller(root, scale);
        const StackProps props(STACK_AXIS_COLUMN);
        StackNode *column = direct ? new DirectNaturalWidthRow(props) : new StackNode(props);
        TextNode *text = new TextNode(TextProps("First"));
        ButtonNode *button = new ButtonNode(ButtonProps().text("Second"));
        EditTextNode *edit = new EditTextNode((EditTextProps()));
        FragmentNode *fragment = new FragmentNode((FragmentProps()));
        TextNode *last = new TextNode(TextProps("Last"));
        TextNode *tail = new TextNode(TextProps("Tail"));
        column->addChild(text);
        column->addChild(button);
        column->addChild(edit);
        fragment->addChild(last);
        fragment->addChild(tail);
        column->addChild(fragment);
        controller.onChange(column, scene::NODE_DIRTY_NONE, false);
        controller.relayout(640, 400);
        scene::Node *nodes[] = {text, button, edit, last, tail};
        int top = Win32SceneLayout::kRootInset;
        for (int i = 0; i < 5; ++i)
        {
          LOKA_VERIFY(nodes[i]->getContext() != 0);
          const RECT frame =
              childRectInParent(static_cast<Win32RetirableContext *>(nodes[i]->getContext())->hwnd(), root);
          LOKA_VERIFY(frame.left == scale.projectEdge(Win32SceneLayout::kRootInset));
          LOKA_VERIFY(frame.top == scale.projectEdge(top));
          while (scale.projectEdge(top) < frame.bottom)
            ++top;
          LOKA_VERIFY(frame.bottom == scale.projectEdge(top));
          top += Win32SceneLayout::kGap;
        }
        controller.onChange(0, scene::NODE_DIRTY_NONE, false);
        delete column;
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
}

namespace
{
  void checkWin32ImageColumnFrames(Win32ScenePlatformController &controller, int height)
  {
    HWND root = controller.rootHwnd();
    HWND image = FindWindowExW(root, NULL, L"LOKA_IMAGE_VIEW", NULL);
    HWND following = FindWindowExW(root, NULL, L"STATIC", NULL);
    LOKA_VERIFY(image && following);
    const int inset = Win32SceneLayout::kRootInset;
    const loka::win32::Win32DisplayScale &scale = controller.displayScale();
    const RECT expected = scale.projectFrame(loka::core::Frame(inset, inset, 80, height)).r;
    const RECT actual = childRectInParent(image, root);
    LOKA_VERIFY(EqualRect(&actual, &expected));
    LOKA_VERIFY(childRectInParent(following, root).top == scale.projectEdge(inset + height + 4));
  }
} // namespace

namespace
{
  void verifyImageColumnGeometry(const loka::app::ImageViewProps &props, int offeredHeight, int width, int height)
  {
    using namespace loka::app;
    const loka::win32::Win32DisplayScale scale(96, RailMetrics());
    HWND root = attributedHost();
    {
      Win32ScenePlatformController controller(root, scale);
      StackNode column(StackProps(STACK_AXIS_COLUMN).gap(0));
      ImageViewNode *image = new ImageViewNode(props);
      TextNode *following = new TextNode(TextProps("Following"));
      column.addChild(image);
      column.addChild(following);
      controller.onChange(&column, scene::NODE_DIRTY_NONE, false);
      const int inset = Win32SceneLayout::kRootInset;
      controller.relayout(200 + 2 * inset, offeredHeight + 2 * inset);
      LOKA_VERIFY(image->getContext() && following->getContext());
      const RECT actual = childRectInParent(static_cast<Win32RetirableContext *>(image->getContext())->hwnd(), root);
      const RECT expected = scale.projectFrame(loka::core::Frame(inset, inset, width, height)).r;
      LOKA_VERIFY(EqualRect(&actual, &expected));
      const RECT sibling = childRectInParent(static_cast<Win32TextContext *>(following->getContext())->hwnd(), root);
      LOKA_VERIFY(sibling.top == scale.projectEdge(inset + height));
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
} // namespace

void testWin32ImageViewEmptyIntrinsicColumnGeometry()
{
  using namespace loka::app;
  typedef loka::core::resource::Image Image;
  loka::core::MutableState<Image> empty(Image::Empty());
  ImageViewProps props;
  props.attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
  verifyImageColumnGeometry(props, 90, 0, 0);
  props.image(&empty);
  verifyImageColumnGeometry(props, 90, 0, 0);
  verifyImageColumnGeometry(props, 0, 0, 0);
  verifyImageColumnGeometry(props.size(72, 31), 90, 72, 31);
  verifyImageColumnGeometry(props.size(72, 0), 90, 72, 90);
  verifyImageColumnGeometry(props.size(0, 31), 90, 200, 31);
}

void testWin32ImageViewAutoAndValidIntrinsicColumnGeometry()
{
  using namespace loka::app;
  typedef loka::core::resource::Image Image;
  loka::core::MutableState<Image> image(Image::Empty());
  ImageViewProps props;
  props.image(&image);
  verifyImageColumnGeometry(props, 90, 200, 90);
  verifyImageColumnGeometry(props, 0, 200, 160);
  HBITMAP bitmap = CreateBitmap(40, 20, 1, 1, NULL);
  LOKA_VERIFY(bitmap);
  image.set(Image::FromNative(bitmap, 40, 20, 0, 0));
  props.attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
  verifyImageColumnGeometry(props, 90, 40, 20);
  LOKA_VERIFY(DeleteObject(bitmap));
}

void testWin32LiveImageColumnAspectRelayout()
{
  HWND root = attributedHost();
  HBITMAP wide = CreateBitmap(40, 20, 1, 1, NULL);
  HBITMAP square = CreateBitmap(40, 40, 1, 1, NULL);
  {
    Win32ScenePlatformController controller(root,
                                            loka::win32::Win32DisplayScale(96, loka::win32::DefaultRailMetrics()));
    typedef loka::core::resource::Image Image;
    loka::testing::verifyLiveImageColumn(controller,
                                         Image::FromNative(wide, 40, 20, 0, 0),
                                         Image::FromNative(square, 40, 40, 0, 0),
                                         checkWin32ImageColumnFrames);
  }
  LOKA_VERIFY(DeleteObject(square));
  LOKA_VERIFY(DeleteObject(wide));
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32ContainerGapNoSeats()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::dsl;
  using namespace loka::dsl::testing;
  const RailMetrics metrics[] = {RailMetrics(), loka::win32::DefaultRailMetrics()};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
  {
    const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
    HWND root = buttonHeightHost(scale);
    {
      Win32ScenePlatformController controller(root, scale);
      loka::core::MutableState<bool> hidden(false);
      // A ConfirmDialog needs a result channel; the STATIC host gives it no transport, so nothing opens.
      loka::core::MutableState<ConfirmResult> resultStorage;
      NodeState<ConfirmResult> result(&resultStorage, 0);
      NodeDefinitionBase *definition =
          (Fragment().testId("gapRoot") << Text("First") << Fragment() << (Show(hidden) << Text("Hidden"))
                                        << ConfirmDialog().result(result) << Text("Second"))
              .clone();
      LOKA_VERIFY(definition != 0);
      Scene scene(definition);
      LOKA_VERIFY(scene.mount(&controller));
      SceneTestAccess::updateAttached(scene, true);
      controller.relayout(640, 160);
      TextNode *first = 0;
      TextNode *second = 0;
      loka::dsl::FlowError error;
      LOKA_VERIFY(ResolveSelector(&scene, WithinAnchor("gapRoot").descendant<TextNode>(1), first, error)
                  == loka::dsl::FLOW_STEP_SUCCEEDED);
      LOKA_VERIFY(ResolveSelector(&scene, WithinAnchor("gapRoot").descendant<TextNode>(2), second, error)
                  == loka::dsl::FLOW_STEP_SUCCEEDED);
      LOKA_VERIFY(first && second);
      const RECT a = childRectInParent(static_cast<Win32TextContext *>(first->getContext())->hwnd(), root);
      const RECT b = childRectInParent(static_cast<Win32TextContext *>(second->getContext())->hwnd(), root);
      int bottom = Win32SceneLayout::kRootInset;
      while (scale.projectEdge(bottom) < a.bottom)
        ++bottom;
      LOKA_VERIFY(b.top == scale.projectEdge(bottom + Win32SceneLayout::kGap));
      LOKA_VERIFY(countChildWindows(root) == 2);
      SceneTestAccess::unmount(scene);
      controller.drainNativeRetirements();
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

namespace
{
  class DirectGapBox : public loka::app::BoxNode
  {
  public:
    explicit DirectGapBox(const loka::app::BoxProps &props)
        : BoxNode(props)
    {
    }
    virtual const void *nodeTypeKey() const
    {
      return loka::app::scene::NodeTypeToken<DirectGapBox>();
    }
  };
} // namespace

void testWin32ContainerGapBox()
{
  using namespace loka::app;
  for (int direct = 0; direct < 2; ++direct)
  {
    const loka::win32::Win32DisplayScale scale(96);
    HWND root = buttonHeightHost(scale);
    {
      Win32ScenePlatformController controller(root, scale);
      FragmentNode content((FragmentProps()));
      BoxNode *box =
          direct ? new DirectGapBox(BoxProps().setSize(200, 100)) : new BoxNode(BoxProps().setSize(200, 100));
      TextNode *first = new TextNode(TextProps("First"));
      TextNode *second = new TextNode(TextProps("Second"));
      TextNode *following = new TextNode(TextProps("Following"));
      box->addChild(first);
      box->addChild(second);
      content.addChild(box);
      content.addChild(following);
      controller.onChange(&content, loka::app::scene::NODE_DIRTY_NONE, false);
      controller.relayout(640, 160);
      LOKA_VERIFY(first->getContext() && second->getContext() && following->getContext());
      const RECT a = childRectInParent(static_cast<Win32TextContext *>(first->getContext())->hwnd(), root);
      const RECT b = childRectInParent(static_cast<Win32TextContext *>(second->getContext())->hwnd(), root);
      const RECT c = childRectInParent(static_cast<Win32TextContext *>(following->getContext())->hwnd(), root);
      LOKA_VERIFY(a.top == scale.projectEdge(Win32SceneLayout::kRootInset));
      LOKA_VERIFY(b.top == a.bottom + Win32SceneLayout::kGap);
      LOKA_VERIFY(c.top == scale.projectEdge(Win32SceneLayout::kRootInset + 100 + Win32SceneLayout::kGap));
      controller.onChange(0, loka::app::scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

void testWin32ContainerGapRow()
{
  using namespace loka::app;
  const RailMetrics metrics[] = {RailMetrics(), loka::win32::DefaultRailMetrics()};
  for (int scaleIndex = 0; scaleIndex < 2; ++scaleIndex)
    for (int aligned = 0; aligned < 2; ++aligned)
    {
      const loka::win32::Win32DisplayScale scale(96, metrics[scaleIndex]);
      HWND root = buttonHeightHost(scale);
      {
        Win32ScenePlatformController controller(root, scale);
        StackNode column((StackProps(STACK_AXIS_COLUMN)));
        StackProps rowProps(STACK_AXIS_ROW);
        if (aligned)
          rowProps.alignVertical(VERTICAL_ALIGNMENT_CENTER);
        StackNode *row = new StackNode(rowProps);
        ButtonNode *first = new ButtonNode(ButtonProps().text("First"));
        ButtonNode *second = new ButtonNode(ButtonProps().text("Second"));
        TextNode *following = new TextNode(TextProps("Following"));
        row->addChild(first);
        row->addChild(second);
        column.addChild(row);
        column.addChild(following);
        controller.onChange(&column, scene::NODE_DIRTY_NONE, false);
        controller.relayout(640, 160);
        const RECT a = childRectInParent(static_cast<Win32ButtonContext *>(first->getContext())->hwnd(), root);
        const RECT b = childRectInParent(static_cast<Win32ButtonContext *>(second->getContext())->hwnd(), root);
        const RECT c = childRectInParent(static_cast<Win32TextContext *>(following->getContext())->hwnd(), root);
        const int width = (640 - 2 * Win32SceneLayout::kRootInset - Win32SceneLayout::kGap) / 2;
        LOKA_VERIFY(a.right == scale.projectEdge(Win32SceneLayout::kRootInset + width));
        LOKA_VERIFY(b.left == scale.projectEdge(Win32SceneLayout::kRootInset + width + Win32SceneLayout::kGap));
        LOKA_VERIFY(c.top
                    == scale.projectEdge(Win32SceneLayout::kRootInset + controller.rowLayoutMetrics().buttonHeight
                                         + Win32SceneLayout::kGap));
        controller.onChange(0, scene::NODE_DIRTY_NONE, false);
      }
      LOKA_VERIFY(DestroyWindow(root));
    }
}

namespace
{
  // Same protected-list inspection as MenuTitleTests; no production getter.
  template <typename T> class AdmissionState : public loka::core::MutableState<T>
  {
  public:
    explicit AdmissionState(const T &value)
        : loka::core::MutableState<T>(value)
    {
    }
    size_t subscriptions() const
    {
      return this->handlers.size() + this->deferredHandlers.size();
    }
  };
} // namespace

namespace
{
  void verifyResidentCreationRefusalAndRetry(int leaf)
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    using namespace loka::core;
    HWND root = CreateWindowExW(
        0, L"STATIC", L"refusal-host", WS_OVERLAPPED, 0, 0, 320, 240, NULL, NULL, GetModuleHandle(NULL), NULL);
    LOKA_VERIFY(root != NULL);
    {
      Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96));
      RegisterWin32BuiltInSupport(controller);
      AdmissionState<String> text(String::Literal("Before"));
      AdmissionState<bool> enabled(true);
      AdmissionState<int> selection(0);
      AdmissionState<resource::Image> image((resource::Image()));
      loka::app::testing::TextEditorStateOwner editorState;
      loka::testing::TextBufferFixture lines;
      LOKA_VERIFY(lines.attach(&editorState.tracker, 256) == ATTACH_OK);
      LOKA_VERIFY(lines.insert(0, String::Literal("line")) == EDIT_OK);
      Node *node = 0;
      switch (leaf)
      {
      case 0:
        node = new TextNode(TextProps(&text));
        break;
      case 1:
        node = new ButtonNode(ButtonProps().text(&text).enabled(&enabled));
        break;
      case 2:
        node = new CellNode(CellProps().text(&text));
        break;
      case 3:
        node = new EditTextNode(EditTextProps(WriteSeat<String>(&text)));
        break;
      case 4:
        node = new ImageViewNode(ImageViewProps().image(&image));
        break;
      case 5:
        node = new PopupMenuNode(PopupMenuProps().selectedIndex(WriteSeat<int>(&selection)).enabled(&enabled));
        break;
      case 6:
        node = new TextEditorNode(TextEditorProps(lines, editorState.cursor));
        break;
      case 7:
        node = new RibbonGroupEdgeNode(RibbonGroupEdgeProps(RIBBON_GROUP_EDGE_LEFT));
        break;
      case 9:
        node = new CardBandNode(CardBandProps(CARD_BAND_LEFT));
        break;
      case 8:
        node = new AttributedTextNode(AttributedTextProps(Styled("Styled", Bold)));
        break;
      }
      LOKA_VERIFY(node != 0);
      const size_t textBefore = text.subscriptions();
      const size_t enabledBefore = enabled.subscriptions();
      const size_t selectionBefore = selection.subscriptions();
      const size_t imageBefore = image.subscriptions();
      LayoutState state;
      state.x = 10;
      state.y = 10;
      state.width = 200;
      state.height = 40;
      loka::win32::testing::failNativeChildWindowCreations(2);
      for (int attempt = 0; attempt < 2; ++attempt)
      {
        LOKA_VERIFY(!controller.prepareProjectedLayout(node, state));
        LOKA_VERIFY(node->getContext() == 0);
        LOKA_VERIFY(node->lifecycleFact() == NODE_FACT_ATTACHED);
        LOKA_VERIFY(countChildWindows(root) == 0);
        LOKA_VERIFY(text.subscriptions() == textBefore);
        LOKA_VERIFY(enabled.subscriptions() == enabledBefore);
        LOKA_VERIFY(selection.subscriptions() == selectionBefore);
        LOKA_VERIFY(image.subscriptions() == imageBefore);
        // Force notifications, including ImageView's deferred subscription.
        text.set(String::Literal("After"), true);
        enabled.set(false, true);
        selection.set(1, true);
        image.set(resource::Image(), true);
      }
      LOKA_VERIFY(controller.prepareProjectedLayout(node, state));
      NodeContext *accepted = node->getContext();
      LOKA_VERIFY(accepted != 0);
      const HWND child = static_cast<Win32RetirableContext *>(accepted)->hwnd();
      LOKA_VERIFY(child != NULL && IsWindow(child));
      LOKA_VERIFY(countChildWindows(root) == 1);
      // Positive controls: prove the six fixtures really exercised bindings.
      if (leaf == 0 || leaf == 1 || leaf == 2 || leaf == 3)
        LOKA_VERIFY(text.subscriptions() > textBefore);
      if (leaf == 1 || leaf == 5)
        LOKA_VERIFY(enabled.subscriptions() > enabledBefore);
      if (leaf == 4)
        LOKA_VERIFY(image.subscriptions() > imageBefore);
      if (leaf == 5)
        LOKA_VERIFY(selection.subscriptions() > selectionBefore);
      LOKA_VERIFY(controller.prepareProjectedLayout(node, state));
      LOKA_VERIFY(node->getContext() == accepted && countChildWindows(root) == 1);
      LifecycleFactTestAccess::MarkSubtreeRetired(node);
      node->setContext(0);
      delete node;
      controller.drainNativeRetirements();
      LOKA_VERIFY(countChildWindows(root) == 0);
      LOKA_VERIFY(text.subscriptions() == textBefore && enabled.subscriptions() == enabledBefore);
      LOKA_VERIFY(selection.subscriptions() == selectionBefore && image.subscriptions() == imageBefore);
      loka::win32::testing::failNativeChildWindowCreations(0);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
} // namespace

void testWin32TextCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(0);
}

void testWin32ButtonCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(1);
}

void testWin32CellCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(2);
}

void testWin32EditTextCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(3);
}

void testWin32ImageViewCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(4);
}

void testWin32PopupMenuCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(5);
}

void testWin32TextEditorCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(6);
}

void testWin32RibbonGroupEdgeCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(7);
}

void testWin32AttributedTextCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(8);
}

void testWin32CardBandCreationRefusalAndRetry()
{
  verifyResidentCreationRefusalAndRetry(9);
}

void testWin32CardBandsLifecycleAndRepaint()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  HWND rootWindow = attributedHost();
  {
    Win32ScenePlatformController controller(rootWindow, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    CardNode card((CardProps()));
    card.addChild(new StackNode(StackProps(STACK_AXIS_COLUMN)));
    CardBandNode *bands[CARD_BAND_COUNT];
    HWND windows[CARD_BAND_COUNT];
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
    {
      bands[role] = new CardBandNode(CardBandProps(static_cast<CardBandRole>(role)));
      card.addChild(bands[role]);
    }
    NotifySubtreeNodeAttached(&card);
    controller.onChange(&card, NODE_DIRTY_NONE, false);
    controller.relayout(200, 100);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
    {
      Win32CardBandContext *context = static_cast<Win32CardBandContext *>(bands[role]->getContext());
      LOKA_VERIFY(context != 0);
      windows[role] = context->hwnd();
      LOKA_VERIFY(IsWindowUnicode(windows[role]));
      Access::flushPendingInvalidations(controller);
      context->onPropsApplied();
      Access::PendingInvalidationSnapshot pending;
      LOKA_VERIFY(Access::queryPendingInvalidation(controller, 0, pending));
      LOKA_VERIFY(pending.hwnd == rootWindow && pending.includeChildren && !pending.eraseBackground);
      Access::flushPendingInvalidations(controller);
      context->relayout(11, 17, 40, 3);
      LOKA_VERIFY(Access::queryPendingInvalidation(controller, 0, pending));
      LOKA_VERIFY(pending.hwnd == rootWindow && pending.includeChildren);
    }
    // Ribbon parity: empty bands keep their existing zero-sized HWNDs.
    controller.relayout(1, 100);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
    {
      RECT client;
      LOKA_VERIFY(GetClientRect(windows[role], &client) && IsRectEmpty(&client));
      LOKA_VERIFY(static_cast<Win32CardBandContext *>(bands[role]->getContext())->hwnd() == windows[role]);
    }
    controller.relayout(200, 100);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
    {
      RECT client;
      LOKA_VERIFY(GetClientRect(windows[role], &client) && !IsRectEmpty(&client));
    }
    NotifySubtreeNodeDetached(&card);
    LifecycleFactTestAccess::DeliverFacts(&card);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
      LOKA_VERIFY((GetWindowLongPtrW(windows[role], GWL_STYLE) & WS_VISIBLE) == 0);
    NotifySubtreeNodeAttached(&card);
    LifecycleFactTestAccess::DeliverFacts(&card);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
      LOKA_VERIFY((GetWindowLongPtrW(windows[role], GWL_STYLE) & WS_VISIBLE) != 0);
    LifecycleFactTestAccess::MarkSubtreeRetired(&card);
    controller.releaseNodeContexts(&card);
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
    {
      LOKA_VERIFY(bands[role]->getContext() == 0 && IsWindow(windows[role]));
      LOKA_VERIFY(GetWindowLongPtrW(windows[role], GWLP_USERDATA) == 0);
    }
    controller.drainNativeRetirements();
    for (int role = 0; role < CARD_BAND_COUNT; ++role)
      LOKA_VERIFY(!IsWindow(windows[role]));
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY(DestroyWindow(rootWindow));
}

void testWin32CardBandPaintOnlyClassification()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace PropsReconciliationSupport;
  typedef loka::dsl::testing::Win32ScenePlatformTestAccess Access;
  HWND rootWindow = attributedHost();
  {
    Win32ScenePlatformController controller(rootWindow, loka::win32::Win32DisplayScale(96, RailMetrics()));
    Card declaration;
    Scene scene((Boundary<Tree<Card> >(Props<Card>(&declaration))));
    scene.mount(&controller);
    loka::dsl::testing::SceneTestAccess::updateAttached(scene, true);
    settle(scene);
    BoundaryNode *boundary = root(scene);
    controller.onChange(boundary, NODE_DIRTY_NONE, false);
    controller.relayout(200, 100);
    Node *card = boundary->childrenHead();
    Node *band = card->asNestable()->childrenHead()->nextInComposition;
    LOKA_VERIFY(band && band->kind() == NODE_KIND_CARD_BAND && band->getContext());
    BoundaryLocalApplyInfo info;
    info.paintKind = LOCAL_APPLY_PAINT_GENERIC;
    PlatformApplyPlan plan;
    plan.paintKind = PlatformApplyPlan::PAINT_LOCAL;
    plan.setPrimaryRoot(boundary);
    Access::resetRedrawStats(controller);
    controller.onBoundaryApply(boundary, boundary, info, plan);
    LOKA_VERIFY(Access::onBoundaryApplyCalls(controller) == 1);
    LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 0);
    // A missing native resident MUST refuse, not disappear as a container.
    // This second apply discriminates the #1360 skipped-container survivor.
    band->getContext()->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    controller.onBoundaryApply(boundary, boundary, info, plan);
    LOKA_VERIFY(Access::queuedPaintInvalidates(controller) == 1);
  }
  LOKA_VERIFY(DestroyWindow(rootWindow));
}

namespace
{
  // Invert only exact projected edges, as in the existing container-gap pins.
  int gapDoorEdgeLu(const loka::win32::Win32DisplayScale &scale, LONG edge)
  {
    int lu = 0;
    while (lu < SHRT_MAX && scale.projectEdge(lu) < edge)
      ++lu;
    LOKA_VERIFY(scale.projectEdge(lu) == edge);
    return lu;
  }

  RECT gapDoorFrame(loka::app::scene::Node *node, HWND parent)
  {
    LOKA_VERIFY(node->getContext() != 0);
    return childRectInParent(static_cast<Win32RetirableContext *>(node->getContext())->hwnd(), parent);
  }

  void verifyGapDoorInterval(Win32ScenePlatformController &controller, HWND parent,
                             loka::app::scene::Node *first, loka::app::scene::Node *second, int gap)
  {
    const RECT before = gapDoorFrame(first, parent);
    const RECT after = gapDoorFrame(second, parent);
    const loka::win32::Win32DisplayScale &scale = controller.displayScale();
    const int bottom = gapDoorEdgeLu(scale, before.bottom);
    LOKA_VERIFY(after.top == scale.projectEdge(bottom + gap));
  }

  void verifyGapDoorColumn(bool registered, bool fullSequence)
  {
    using namespace loka::app;
    const loka::win32::Win32DisplayScale scale(96, loka::win32::DefaultRailMetrics());
    HWND root = buttonHeightHost(scale);
    {
      Win32ScenePlatformController controller(root, scale);
      StackProps props(STACK_AXIS_COLUMN);
      props.gap(fullSequence ? 16 : 20);
      StackNode *column = registered ? new StackNode(props) : new DirectNaturalWidthRow(props);
      TextNode *head = fullSequence ? new TextNode(TextProps("Head")) : 0;
      FragmentNode *fragment = new FragmentNode((FragmentProps()));
      TextNode *first = new TextNode(TextProps("First"));
      TextNode *second = new TextNode(TextProps("Second"));
      ButtonNode *tail = fullSequence ? new ButtonNode(ButtonProps().text("Tail")) : 0;
      if (fullSequence)
        column->addChild(head);

      fragment->addChild(first);
      fragment->addChild(second);
      column->addChild(fragment);
      if (fullSequence)
        column->addChild(tail);

      controller.onChange(column, scene::NODE_DIRTY_NONE, false);
      controller.relayout(640, 400);
      verifyGapDoorInterval(controller, root, first, second, fullSequence ? 16 : 20);
      if (fullSequence)
      {
        LOKA_VERIFY(gapDoorFrame(head, root).top == scale.projectEdge(Win32SceneLayout::kRootInset));
        verifyGapDoorInterval(controller, root, head, first, 16);
        verifyGapDoorInterval(controller, root, second, tail, 16);
      }
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
      delete column;
    }
    LOKA_VERIFY(DestroyWindow(root));
  }

  enum GapDoorReset { GAP_DOOR_BOX, GAP_DOOR_ZSTACK, GAP_DOOR_GRID, GAP_DOOR_SCROLL, GAP_DOOR_COLUMN };

  void verifyGapDoorReset(GapDoorReset reset)
  {
    using namespace loka::app;
    const loka::win32::Win32DisplayScale scale(96, loka::win32::DefaultRailMetrics());
    HWND root = buttonHeightHost(scale);
    {
      Win32ScenePlatformController controller(root, scale);
      StackProps props(STACK_AXIS_COLUMN);
      props.gap(20);
      loka::testing::ScrollViewSeat viewportSeat;
      DirectNaturalWidthRow column(props);
      scene::NestableNode *container = 0;
      switch (reset)
      {
      case GAP_DOOR_BOX: container = new BoxNode((BoxProps())); break;
      case GAP_DOOR_ZSTACK: container = new ZStackNode((ZStackProps())); break;
      case GAP_DOOR_GRID: container = new GridNode(GridProps(1, 1)); break;
      case GAP_DOOR_SCROLL:
        container = new ScrollViewNode(ScrollViewProps(viewportSeat.state()));
        break;
      case GAP_DOOR_COLUMN: container = new StackNode(StackProps(STACK_AXIS_COLUMN)); break;
      }
      LOKA_VERIFY(container != 0);
      FragmentNode *inside = new FragmentNode((FragmentProps()));
      TextNode *first = new TextNode(TextProps("Inside first"));
      TextNode *second = new TextNode(TextProps("Inside second"));
      inside->addChild(first);
      inside->addChild(second);
      container->addChild(inside);
      column.addChild(container);
      FragmentNode *sibling = new FragmentNode((FragmentProps()));
      TextNode *third = new TextNode(TextProps("Sibling first"));
      TextNode *fourth = new TextNode(TextProps("Sibling second"));
      sibling->addChild(third);
      sibling->addChild(fourth);
      column.addChild(sibling);
      controller.onChange(&column, scene::NODE_DIRTY_NONE, false);
      controller.relayout(640, 400);
      // Scroll children use viewport-local coordinates; all other children use root coordinates.
      if (reset == GAP_DOOR_SCROLL)
        LOKA_VERIFY(container->getContext() != 0);
      HWND parent = reset == GAP_DOOR_SCROLL
          ? static_cast<Win32RetirableContext *>(container->getContext())->hwnd() : root;
      verifyGapDoorInterval(controller, parent, first, second, 6);
      verifyGapDoorInterval(controller, root, third, fourth, 20);
      controller.onChange(0, scene::NODE_DIRTY_NONE, false);
    }
    LOKA_VERIFY(DestroyWindow(root));
  }
}

void testWin32GapDoorColumnFragment()
{
  verifyGapDoorColumn(false, true);
}

void testWin32GapDoorBoxSiblingIsolation()
{
  verifyGapDoorReset(GAP_DOOR_BOX);
}

void testWin32GapDoorZStackReset()
{
  verifyGapDoorReset(GAP_DOOR_ZSTACK);
}

void testWin32GapDoorGridReset()
{
  verifyGapDoorReset(GAP_DOOR_GRID);
}

void testWin32GapDoorScrollViewResetAndSiblingIsolation()
{
  verifyGapDoorReset(GAP_DOOR_SCROLL);
}

void testWin32GapDoorUnspecifiedColumnReset()
{
  verifyGapDoorReset(GAP_DOOR_COLUMN);
}

void testWin32GapDoorRegisteredColumnBridge()
{
  verifyGapDoorColumn(true, false);
}

void testWin32GapDoorRowFragment()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scale(96, loka::win32::DefaultRailMetrics());
  HWND root = buttonHeightHost(scale);
  {
    Win32ScenePlatformController controller(root, scale);
    StackProps props(STACK_AXIS_ROW);
    props.gap(20);
    DirectNaturalWidthRow row(props);
    FragmentNode *fragment = new FragmentNode((FragmentProps()));
    TextNode *first = new TextNode(TextProps("First"));
    TextNode *second = new TextNode(TextProps("Second"));
    fragment->addChild(first);
    fragment->addChild(second);
    row.addChild(fragment);
    controller.onChange(&row, scene::NODE_DIRTY_NONE, false);
    controller.relayout(640, 400);
    verifyGapDoorInterval(controller, root, first, second, 20);
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32GapDoorRootFragment()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scale(96, loka::win32::DefaultRailMetrics());
  HWND root = buttonHeightHost(scale);
  {
    Win32ScenePlatformController controller(root, scale);
    FragmentNode fragment((FragmentProps()));
    TextNode *first = new TextNode(TextProps("First"));
    TextNode *second = new TextNode(TextProps("Second"));
    fragment.addChild(first);
    fragment.addChild(second);
    controller.onChange(&fragment, scene::NODE_DIRTY_NONE, false);
    controller.relayout(640, 400);
    LOKA_VERIFY(gapDoorFrame(first, root).top == scale.projectEdge(Win32SceneLayout::kRootInset));
    verifyGapDoorInterval(controller, root, first, second, 6);
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32GapDoorScrollViewContent()
{
  using namespace loka::app;
  const loka::win32::Win32DisplayScale scale(96, loka::win32::DefaultRailMetrics());
  HWND root = buttonHeightHost(scale);
  {
    Win32ScenePlatformController controller(root, scale);
    StackProps props(STACK_AXIS_COLUMN);
    props.gap(20);
    loka::testing::ScrollViewSeat viewportSeat;
    DirectNaturalWidthRow column(props);
    ScrollViewNode *scroll = new ScrollViewNode(ScrollViewProps(viewportSeat.state()));
    BoxNode *box = new BoxNode((BoxProps()));
    FragmentNode *fragment = new FragmentNode((FragmentProps()));
    TextNode *first = new TextNode(TextProps("Box first"));
    TextNode *second = new TextNode(TextProps("Box second"));
    TextNode *third = new TextNode(TextProps("Fragment first"));
    TextNode *fourth = new TextNode(TextProps("Fragment second"));
    box->addChild(first);
    box->addChild(second);
    fragment->addChild(third);
    fragment->addChild(fourth);
    scroll->addChild(box);
    scroll->addChild(fragment);
    column.addChild(scroll);
    controller.onChange(&column, scene::NODE_DIRTY_NONE, false);
    controller.relayout(640, 400);
    LOKA_VERIFY(scroll->getContext() != 0);
    HWND frame = static_cast<Win32RetirableContext *>(scroll->getContext())->hwnd();
    HWND parent = FindWindowExW(frame, NULL, L"LOKA_SCROLL_VIEW", NULL);
    LOKA_VERIFY(parent);
    verifyGapDoorInterval(controller, parent, first, second, 6);
    verifyGapDoorInterval(controller, parent, second, third, 6);
    verifyGapDoorInterval(controller, parent, third, fourth, 6);
    controller.onChange(0, scene::NODE_DIRTY_NONE, false);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

namespace loka
{
  namespace testing
  {
    class Win32TextFamilyAccess
    {
    public:
      static bool hasMeasurement(const Win32TextContext &context)
      {
        Win32TextContext::Constraint constraint;
        return context.measurement_.queryConstraint(constraint);
      }
    };
  } // namespace testing
} // namespace loka

namespace
{
  std::vector<HFONT> captureFontTable(const Win32ScenePlatformController &controller)
  {
    using namespace loka::app;
    std::vector<HFONT> handles;
    // Enumerate the entire owner's vocabulary, including native and role rows.
    for (int row = 0; row < detail::kStyleVocabularySizeCount + TEXT_SIZE_ROLE_COUNT + 1; ++row)
      for (int bold = 0; bold < 2; ++bold)
        for (int italic = 0; italic < 2; ++italic)
          for (int family = 0; family < 2; ++family)
          {
            TextStyle style;
            if (row < detail::kStyleVocabularySizeCount)
              style = SizeOf(detail::StyleVocabularySizes[row]);
            else if (row < detail::kStyleVocabularySizeCount + TEXT_SIZE_ROLE_COUNT)
              style = SmallLabel;
            if (bold)
              style = style + Bold;
            if (italic)
              style = style + Italic;
            if (family)
              style = style + Monospace;
            HFONT font = controller.textFont(style).font();
            if (font)
              handles.push_back(font);
            font = controller.textFont(style + Underline).font();
            if (font)
              handles.push_back(font);
          }
    return handles;
  }

  BOOL CALLBACK VerifyNoOldFont(HWND window, LPARAM data)
  {
    const std::vector<HFONT> &old = *reinterpret_cast<const std::vector<HFONT> *>(data);
    HFONT current = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
    for (std::size_t i = 0; i < old.size(); ++i)
      LOKA_VERIFY(current != old[i]);
    return TRUE;
  }

  struct WindowFont
  {
    HWND window;
    HFONT font;
  };
  BOOL CALLBACK CaptureWindowFonts(HWND window, LPARAM data)
  {
    std::vector<WindowFont> &fonts = *reinterpret_cast<std::vector<WindowFont> *>(data);
    const WindowFont entry = {window, reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0))};
    fonts.push_back(entry);
    return TRUE;
  }
} // namespace

void testWin32TextEnvironmentCompletion()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  NullPlatformContext context;
  WindowProps props;
  props.frame(40, 40, 320, 240).visible(true).scene(new Scene(Text("environment").clone()));
  Win32Window window(&context, props);
  WindowAdmissionTestApp app(window);
  app.flush();
  LOKA_VERIFY(window.hwnd() && window.scene());
  Win32ScenePlatformController *rail = static_cast<Win32ScenePlatformController *>(
      loka::dsl::testing::SceneTestAccess::platformController(*window.scene()));
  LOKA_VERIFY(rail && rail->displayFont());
  app.reconcileAtCompletion();
  const unsigned long initial = window.textEnvironmentRevision().get();
  const UINT dpi = rail->displayScale().dpi() == 144 ? 96 : 144;
  const HFONT first = rail->displayFont();
  RECT suggestedFrame = {120, 140, 720, 640};
  SendMessageW(window.hwnd(), WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&suggestedFrame));
  RECT appliedFrame;
  LOKA_VERIFY(GetWindowRect(window.hwnd(), &appliedFrame) && EqualRect(&appliedFrame, &suggestedFrame));
  const HFONT installed = rail->displayFont();
  LOKA_VERIFY(installed && installed != first && window.textEnvironmentRevision().get() == initial);
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 1);
  loka::win32::testing::failDisplayFontCreation(1);
  rail->updateDisplayScale(loka::win32::Win32DisplayScale(192));
  LOKA_VERIFY(rail->displayScale().dpi() == 192 && rail->displayFont() == installed);
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 1);
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 2);
  loka::dsl::testing::Win32ScenePlatformTestAccess::performLayout(*rail, 320, 240);
  LOKA_VERIFY(rail->displayFont() && rail->displayFont() != installed);
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 2);
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 3);
  app.reconcileAtCompletion();
  LOKA_VERIFY(window.textEnvironmentRevision().get() == initial + 3);
}

void testWin32TextHeight()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = attributedHost();
  {
    const RailMetrics metrics = loka::win32::DefaultRailMetrics();
    const UINT initialDpi = loka::win32::Win32DisplayScale::forWindow(root).dpi();
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(initialDpi, metrics));
    RegisterWin32BuiltInSupport(controller);
    const char *samples[] = {"abc", "aa bb cc", "a\nb"};
    const short widths[] = {0, 7, 16, 28};
    const TextWrap modes[] = {TEXT_WRAP_NONE, TEXT_WRAP_CHAR, TEXT_WRAP_WORD};
    const TextTruncation truncations[] = {TEXT_TRUNCATION_NONE, TEXT_TRUNCATION_CLIP, TEXT_TRUNCATION_ELLIPSIS};
    const UINT resolutions[] = {initialDpi, 96, 120};
    for (unsigned d = 0; d < 3; ++d)
    {
      if (d > 0 && resolutions[d] == initialDpi)
        continue;
      controller.updateDisplayScale(loka::win32::Win32DisplayScale(resolutions[d], metrics));
      const UINT observedDpi = controller.displayScale().dpi();
      LOKA_VERIFY(observedDpi == resolutions[d]);
      for (unsigned l = 0; l < 3; ++l)
        for (unsigned m = 0; m < 3; ++m)
          for (unsigned t = 0; t <= sizeof(truncations) / sizeof(truncations[0]); ++t)
          {
            TextProps props(samples[l]);
            props.blockStyle_.wrap(modes[m]);
            if (t)
              props.blockStyle_.truncation(truncations[t - 1]);
            TextNode text(props);
            projectFontText(controller, root, text);
            Win32TextContext *leaf = static_cast<Win32TextContext *>(text.getContext());
            for (unsigned w = 0; w < 4; ++w)
            {
              int answer = -1;
              LOKA_VERIFY(controller.queryTextHeight(
                  props.text_->get(), props.resolvedTextStyle(), props.blockStyle_, widths[w], answer));
              for (short x = 0; x <= 4; ++x)
              {
                LayoutState seat = attributedSeat(widths[w]);
                seat.x = x;
                const int height = leaf->layout(&controller, seat) - seat.y;
                LOKA_VERIFY(height > 0 && height == seat.height);
                if (x == 0)
                  LOKA_VERIFY(height == answer);
                else
                  std::printf("[estimate] dpi=%u sample=%u wrap=%u truncationCase=%u width=%d x=%d leaf-query=%d lu\n",
                              observedDpi,
                              l,
                              m,
                              t,
                              widths[w],
                              x,
                              height - answer);
              }
            }
          }
    }
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32TextFamilyDpiReplacement()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps props("iiii WWWW");
    props.textStyle_ = Monospace;
    TextNode mono(props);
    TextNode plain(TextProps("plain"));
    HWND monoWindow = projectFontText(controller, root, mono);
    HWND plainWindow = projectFontText(controller, root, plain);
    Win32TextContext *monoContext = static_cast<Win32TextContext *>(mono.getContext());
    LOKA_VERIFY(Win32TextContext::fromWindow(monoWindow) == monoContext);

    loka::app::testing::TextEditorStateOwner editorState;
    loka::testing::TextBufferFixture lines;
    LOKA_VERIFY(lines.attach(&editorState.tracker, 8, 1024) == loka::app::TextBuffer::ATTACH_OK);
    LOKA_VERIFY(lines.insert(0, loka::core::String("editor")) == loka::core::EDIT_OK);
    TextEditorNode editor(TextEditorProps(lines, editorState.cursor));
    LayoutState editorSeat = attributedSeat(160);
    LOKA_VERIFY(controller.prepareProjectedLayout(&editor, editorSeat));
    HWND editorWindow = static_cast<Win32TextEditorContext *>(editor.getContext())->hwnd();

    AttributedTextNode attributed(AttributedTextProps(Styled("iiii WWWW", Monospace + Bold)));
    LayoutState seat = attributedSeat(160);
    LOKA_VERIFY(controller.prepareProjectedLayout(&attributed, seat));
    Win32AttributedTextContext *attributedContext = static_cast<Win32AttributedTextContext *>(attributed.getContext());
    const Win32AttributedTextTable &cache = AttributedAccess::table(*attributedContext);
    static const wchar_t *const absent[] = {L"Loka missing replacement face", 0};
    const int dpi[] = {144, 192, 120};
    const bool initiallyAvailable = controller.textFont(Monospace).font() != 0;
    if (!initiallyAvailable)
      std::printf("[skip] available -> absent: no monospace candidate installed\n");
    for (int step = 0; step < 3; ++step)
    {
      layoutFontText(controller, mono);
      seat = attributedSeat(160);
      attributedContext->layout(&controller, seat);
      LOKA_VERIFY(cache.valid());
      LOKA_VERIFY(loka::testing::Win32TextFamilyAccess::hasMeasurement(*monoContext));
      // Both contexts remain subscribed while hidden/parked.
      monoContext->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
      attributedContext->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
      const std::vector<HFONT> old = captureFontTable(controller);
      if (step == 0)
        loka::win32::testing::useMonospaceCandidatesForNextBuild(absent);
      controller.updateDisplayScale(loka::win32::Win32DisplayScale(dpi[step]));
      LOKA_VERIFY(!cache.valid() && AttributedAccess::fontCount(cache) == 0);
      LOKA_VERIFY(!loka::testing::Win32TextFamilyAccess::hasMeasurement(*monoContext));
      EnumChildWindows(root, VerifyNoOldFont, reinterpret_cast<LPARAM>(&old));
      const HFONT applied = controller.fallbackFont(Monospace);
      LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(monoWindow, WM_GETFONT, 0, 0)) == applied);
      LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(editorWindow, WM_GETFONT, 0, 0)) == applied);
      LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(plainWindow, WM_GETFONT, 0, 0)) == controller.displayFont());
      if (step == 0)
      {
        LOKA_VERIFY(!controller.textFont(Monospace).font());
        LOKA_VERIFY(controller.textFont(Monospace).family() == TEXT_FAMILY_MONOSPACE);
        LOKA_VERIFY(applied == controller.displayFont());
      }
      else if (!controller.textFont(Monospace).font())
        std::printf("[skip] %s: no monospace candidate installed\n",
                    step == 1 ? "absent -> available" : "available -> available");
      else
        LOKA_VERIFY(applied == controller.textFont(Monospace).font());
      monoContext->onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
      attributedContext->onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
      seat = attributedSeat(160);
      attributedContext->layout(&controller, seat);
      LOKA_VERIFY(cache.valid());
      LOKA_VERIFY(AttributedAccess::font(cache, 0) == controller.fallbackFont(Monospace + Bold));
    }
    std::vector<WindowFont> before;
    EnumChildWindows(root, CaptureWindowFonts, reinterpret_cast<LPARAM>(&before));
    const std::vector<HFONT> installed = captureFontTable(controller);
    // Same-scale update must not create another table.
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(120));
    LOKA_VERIFY(captureFontTable(controller) == installed);
    // Refuse after partial construction so destruction of the temporary is exercised.
    loka::win32::testing::failDisplayFontCreation(3);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(168));
    LOKA_VERIFY(captureFontTable(controller) == installed);
    for (std::size_t i = 0; i < before.size(); ++i)
      LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(before[i].window, WM_GETFONT, 0, 0)) == before[i].font);
    loka::dsl::testing::Win32ScenePlatformTestAccess::performLayout(controller, 320, 240);
    EnumChildWindows(root, VerifyNoOldFont, reinterpret_cast<LPARAM>(&installed));
    LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(monoWindow, WM_GETFONT, 0, 0))
                == controller.fallbackFont(Monospace));
    LOKA_VERIFY(reinterpret_cast<HFONT>(SendMessageW(editorWindow, WM_GETFONT, 0, 0))
                == controller.fallbackFont(Monospace));
    // Terminal detach strips the borrowed property before the native window retires.
    monoContext->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_RETIRED);
    LOKA_VERIFY(!Win32TextContext::fromWindow(monoWindow));
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32TextFamilyGeometry()
{
  using namespace loka::app;
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    if (!controller.textFont(Monospace).font())
      std::printf("[skip] monospace geometry: no candidate installed\n");
    else
    {
      const char *samples[] = {"iiii", "WWWW"};
      const wchar_t *wide[] = {L"iiii", L"WWWW"};
      for (int i = 0; i < 2; ++i)
      {
        TextProps props(samples[i]);
        props.textStyle_ = Monospace;
        TextNode text(props);
        HWND child = projectFontText(controller, root, text);
        short width = 0;
        LOKA_VERIFY(Win32TextContext::measureNaturalWidth(&text, &controller, width) == WIN32_NATURAL_ANSWERED);
        RECT expected = {0, 0, 0, 0};
        LOKA_VERIFY(Win32TextContext::measureTextRect(child, controller.textFont(Monospace).font(), wide[i], expected));
        LOKA_VERIFY(width == controller.displayScale().measurementToLu(expected.right - expected.left));
        LOGFONTW descriptor;
        LOKA_VERIFY(readFont(child, descriptor) == controller.textFont(Monospace).font());
        HDC dc = GetDC(child);
        LOKA_VERIFY(dc);
        HGDIOBJ previous = SelectObject(dc, controller.textFont(Monospace).font());
        TEXTMETRICW metrics;
        LOKA_VERIFY(GetTextMetricsW(dc, &metrics));
        SelectObject(dc, previous);
        ReleaseDC(child, dc);
        int height = controller.displayScale().measurementToLu(metrics.tmHeight + metrics.tmExternalLeading);
        if (height < loka::app::layout::FallbackControlMetrics::kTextHeight)
          height = loka::app::layout::FallbackControlMetrics::kTextHeight;
        LOKA_VERIFY(layoutFontText(controller, text) == height);
      }
    }
  }
  LOKA_VERIFY(DestroyWindow(root));
}

namespace
{
  TEXTMETRICW underlineMetrics(HDC dc, HFONT font, bool underline)
  {
    LOGFONTW descriptor;
    LOKA_VERIFY(font && GetObjectW(font, static_cast<int>(sizeof(descriptor)), &descriptor));
    LOKA_VERIFY((descriptor.lfUnderline != 0) == underline);
    HGDIOBJ previous = SelectObject(dc, font);
    LOKA_VERIFY(previous && previous != HGDI_ERROR);
    TEXTMETRICW metrics;
    LOKA_VERIFY(GetTextMetricsW(dc, &metrics));
    SelectObject(dc, previous);
    return metrics;
  }

  void compareUnderlineTables(const Win32AttributedTextTable &plain, const Win32AttributedTextTable &underlined)
  {
    LOKA_VERIFY(plain.valid() && underlined.valid());
    LOKA_VERIFY(plain.width() == underlined.width() && plain.height() == underlined.height());
    LOKA_VERIFY(plain.lines().lineCount() == underlined.lines().lineCount());
    std::wstring plainLines, underlineLines;
    LOKA_VERIFY(plain.joinLines(plainLines) && underlined.joinLines(underlineLines));
    // This also compares the actual wrap and ellipsis decisions, not just size.
    LOKA_VERIFY(plainLines == underlineLines);
    for (std::size_t i = 0; i < plain.lines().lineCount(); ++i)
    {
      const loka::app::TextLineRecord &a = plain.lines().line(i);
      const loka::app::TextLineRecord &b = underlined.lines().line(i);
      LOKA_VERIFY(a.width == b.width && a.fragmentCount == b.fragmentCount);
      LOKA_VERIFY(a.metrics.ascent == b.metrics.ascent);
      LOKA_VERIFY(a.metrics.descent == b.metrics.descent && a.metrics.leading == b.metrics.leading);
    }
  }
} // namespace

void testWin32UnderlineFontMetrics()
{
  using namespace loka::app;
  HWND root = attributedHost();
  const int dpis[] = {96, 120, 144, 192};
  for (int d = 0; d < 4; ++d)
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(dpis[d], RailMetrics()));
    HDC dc = GetDC(root);
    LOKA_VERIFY(dc);
    for (int row = 0; row < detail::kStyleVocabularySizeCount + TEXT_SIZE_ROLE_COUNT + 1; ++row)
      for (int bold = 0; bold < 2; ++bold)
        for (int italic = 0; italic < 2; ++italic)
          for (int family = 0; family < 2; ++family)
          {
            TextStyle style;
            if (row < detail::kStyleVocabularySizeCount)
              style = SizeOf(detail::StyleVocabularySizes[row]);
            else if (row < detail::kStyleVocabularySizeCount + TEXT_SIZE_ROLE_COUNT)
              style = SmallLabel;
            if (bold)
              style = style + Bold;
            if (italic)
              style = style + Italic;
            if (family)
              style = style + Monospace;
            const HFONT plain = controller.textFont(style).font();
            const HFONT twin = controller.textFont(style + Underline).font();
            if (!plain)
            {
              LOKA_VERIFY(family && !twin);
              std::printf("[skip] underline metrics: monospace row %d at %d dpi unavailable\n", row, dpis[d]);
              continue;
            }
            LOKA_VERIFY(twin && twin != plain);
            LOKA_VERIFY(controller.textFont(style + TextStyle().underline(false)).font() == plain);
            const TEXTMETRICW a = underlineMetrics(dc, plain, false);
            const TEXTMETRICW b = underlineMetrics(dc, twin, true);
            LOKA_VERIFY(a.tmHeight == b.tmHeight && a.tmAscent == b.tmAscent);
            LOKA_VERIFY(a.tmDescent == b.tmDescent && a.tmExternalLeading == b.tmExternalLeading);
            LOGFONTW plainDescriptor, twinDescriptor;
            ZeroMemory(&plainDescriptor, sizeof(plainDescriptor));
            ZeroMemory(&twinDescriptor, sizeof(twinDescriptor));
            LOKA_VERIFY(GetObjectW(plain, static_cast<int>(sizeof(plainDescriptor)), &plainDescriptor));
            LOKA_VERIFY(GetObjectW(twin, static_cast<int>(sizeof(twinDescriptor)), &twinDescriptor));
            twinDescriptor.lfUnderline = FALSE;
            LOKA_VERIFY(std::memcmp(&plainDescriptor, &twinDescriptor, sizeof(plainDescriptor)) == 0);
            LOKA_VERIFY(measureSpan(root, plain, L"iiii WWWW sample", 16)
                        == measureSpan(root, twin, L"iiii WWWW sample", 16));
            const int threshold = measureSpan(root, plain, L"iiii WWWW", 9);
            for (int delta = -1; delta <= 1; ++delta)
              for (int mode = 0; mode < 3; ++mode)
              {
                const BlockStyle block = BlockStyle()
                                             .wrap(mode == 0 ? TEXT_WRAP_WORD : TEXT_WRAP_NONE)
                                             .truncation(mode == 2 ? TEXT_TRUNCATION_ELLIPSIS : TEXT_TRUNCATION_CLIP);
                Win32AttributedTextTable p, u;
                // Fixed two-segment partition: opposite italic values keep
                // the boundary present on both sides of the comparison.
                const TextStyle other = style + TextStyle().italic(!italic);
                LOKA_VERIFY(p.build(
                    Styled("iiii ", style) + Styled("WWWW sample", other), block, threshold + delta, dc, controller));
                LOKA_VERIFY(u.build(Styled("iiii ", style + Underline) + Styled("WWWW sample", other + Underline),
                                    block,
                                    threshold + delta,
                                    dc,
                                    controller));
                LOKA_VERIFY(AttributedAccess::fontCount(u) == 2);
                underlineMetrics(dc, AttributedAccess::font(u, 0), true);
                underlineMetrics(dc, AttributedAccess::font(u, 1), true);
                compareUnderlineTables(p, u);
              }
          }
    ReleaseDC(root, dc);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32UnderlineTextProjection()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = attributedHost();
  const int dpis[] = {96, 120, 144, 192};
  for (int d = 0; d < 4; ++d)
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(dpis[d], RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    const TextStyle styles[] = {TextStyle(), FontSize<24>() + Bold + Italic, SmallLabel, Monospace};
    for (int i = 0; i < 4; ++i)
      for (int mode = 0; mode < 4; ++mode)
      {
        TextProps props("iiii WWWW sample words for wrapping");
        props.textStyle_ = styles[i];
        if (mode)
          props.blockStyle_ = BlockStyle()
                                  .wrap(mode == 1 ? TEXT_WRAP_WORD : TEXT_WRAP_NONE)
                                  .truncation(mode == 3 ? TEXT_TRUNCATION_ELLIPSIS : TEXT_TRUNCATION_CLIP);
        TextNode plain(props);
        props.textStyle_ = styles[i] + Underline;
        TextNode underlined(props);
        HWND p = projectFontText(controller, root, plain);
        HWND u = projectFontText(controller, root, underlined);
        const int height = layoutFontText(controller, underlined);
        LOKA_VERIFY(height == layoutFontText(controller, plain));
        LOGFONTW descriptor;
        const HFONT drawn = readFont(u, descriptor);
        LOKA_VERIFY(descriptor.lfUnderline != 0);
        LOKA_VERIFY(drawn == controller.fallbackFont(styles[i] + Underline));
        const HFONT plainFont = readFont(p, descriptor);
        LOKA_VERIFY(descriptor.lfUnderline == 0);
        LOKA_VERIFY(plainFont == controller.fallbackFont(styles[i]));
        if (i == 0)
        {
          LOKA_VERIFY(plainFont == controller.displayFont());
          if (mode == 0)
            LOKA_VERIFY(height == 20);
        }
        short plainWidth = 0, underlineWidth = 0;
        LOKA_VERIFY(Win32TextContext::measureNaturalWidth(&plain, &controller, plainWidth) == WIN32_NATURAL_ANSWERED);
        LOKA_VERIFY(Win32TextContext::measureNaturalWidth(&underlined, &controller, underlineWidth)
                    == WIN32_NATURAL_ANSWERED);
        LOKA_VERIFY(plainWidth == underlineWidth);
        RECT natural = {0, 0, 0, 0};
        LOKA_VERIFY(Win32TextContext::measureTextRect(u, drawn, L"iiii WWWW sample words for wrapping", natural));
        LOKA_VERIFY(underlineWidth == controller.displayScale().measurementToLu(natural.right - natural.left));
        wchar_t plainText[256], underlineText[256];
        LOKA_VERIFY(GetWindowTextW(p, plainText, 256) > 0);
        LOKA_VERIFY(GetWindowTextW(u, underlineText, 256) > 0);
        LOKA_VERIFY(lstrcmpW(plainText, underlineText) == 0);
        // Measure the actual displayed twin, including the line-building path's
        // final-height exception, padding and the undeclared minimum.
        HDC dc = GetDC(u);
        LOKA_VERIFY(dc);
        const TEXTMETRICW metrics = underlineMetrics(dc, drawn, true);
        ReleaseDC(u, dc);
        int expected = styles[i].declaresFont()
                           ? controller.displayScale().measurementToLu(metrics.tmHeight + metrics.tmExternalLeading)
                           : 20;
        if (expected < 20)
          expected = 20;
        if (mode == 1)
        {
          RECT drawnRect = {0, 0, 160, 0};
          LOKA_VERIFY(Win32TextContext::measureTextRect(u, drawn, underlineText, drawnRect));
          const int padded = controller.displayScale().measurementToLu(drawnRect.bottom - drawnRect.top) + 8;
          if (padded > expected)
            expected = padded;
        }
        LOKA_VERIFY(height == expected);
      }
    loka::core::MutableState<TextStyle> live((TextStyle()));
    TextProps props("unchanged");
    props.textStyleState_ = &live;
    TextNode node(props);
    HWND child = projectFontText(controller, root, node);
    const TextStyle changes[] = {Underline, TextStyle().underline(false), TextStyle()};
    for (int i = 0; i < 3; ++i)
    {
      live.set(changes[i]);
      layoutFontText(controller, node);
      LOGFONTW descriptor;
      readFont(child, descriptor);
      LOKA_VERIFY((descriptor.lfUnderline != 0) == (i == 0));
    }
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32UnderlineEmptyFamilyFallback()
{
  using namespace loka::app;
  HWND root = attributedHost();
  {
    static const wchar_t *const absent[] = {L"Loka missing underline face", 0};
    loka::win32::testing::useMonospaceCandidatesForNextBuild(absent);
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    LOKA_VERIFY(!controller.textFont(Monospace).font());
    LOKA_VERIFY(!controller.textFont(Monospace + Underline).font());
    LOKA_VERIFY(controller.textFont(Monospace + Underline).family() == TEXT_FAMILY_MONOSPACE);
    TextProps props("fallback");
    props.textStyle_ = Monospace + Underline;
    TextNode node(props);
    HWND child = projectFontText(controller, root, node);
    LOGFONTW descriptor;
    LOKA_VERIFY(readFont(child, descriptor) == controller.textFont(Underline).font());
    LOKA_VERIFY(descriptor.lfUnderline != 0);
    LOKA_VERIFY(controller.fallbackFont(Monospace) == controller.displayFont());
    HDC dc = GetDC(root);
    LOKA_VERIFY(dc);
    Win32AttributedTextTable table;
    LOKA_VERIFY(table.build(Styled("fallback", Monospace + Underline), BlockStyle(), 160, dc, controller));
    underlineMetrics(dc, AttributedAccess::font(table, 0), true);
    ReleaseDC(root, dc);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32UnderlineDpiReplacement()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps props("declared font");
    props.textStyle_ = FontSize<24>() + Underline;
    TextNode declared(props);
    props.textStyle_ = Underline;
    TextNode only(props);
    HWND declaredWindow = projectFontText(controller, root, declared);
    HWND onlyWindow = projectFontText(controller, root, only);
    Win32TextContext *onlyContext = static_cast<Win32TextContext *>(only.getContext());
    AttributedTextNode attributed(AttributedTextProps(Styled("parked", Underline + Bold)));
    LayoutState seat = attributedSeat(160);
    LOKA_VERIFY(controller.prepareProjectedLayout(&attributed, seat));
    Win32AttributedTextContext *context = static_cast<Win32AttributedTextContext *>(attributed.getContext());
    const Win32AttributedTextTable &cache = AttributedAccess::table(*context);
    loka::app::testing::TextEditorStateOwner editorState;
    loka::testing::TextBufferFixture lines;
    LOKA_VERIFY(lines.attach(&editorState.tracker, 8, 1024) == TextBuffer::ATTACH_OK);
    TextEditorNode editor(TextEditorProps(lines, editorState.cursor));
    seat = attributedSeat(160);
    LOKA_VERIFY(controller.prepareProjectedLayout(&editor, seat));
    HWND edit = static_cast<Win32TextEditorContext *>(editor.getContext())->hwnd();
    const int dpis[] = {144, 192, 96};
    for (int step = 0; step < 3; ++step)
    {
      layoutFontText(controller, only);
      seat = attributedSeat(160);
      context->layout(&controller, seat);
      LOKA_VERIFY(cache.valid());
      onlyContext->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
      context->onFactChanged(NODE_FACT_ATTACHED, NODE_FACT_DETACHED_RETAINED);
      const std::vector<HFONT> old = captureFontTable(controller);
      controller.updateDisplayScale(loka::win32::Win32DisplayScale(dpis[step]));
      LOKA_VERIFY(!cache.valid() && AttributedAccess::fontCount(cache) == 0);
      LOKA_VERIFY(!loka::testing::Win32TextFamilyAccess::hasMeasurement(*onlyContext));
      EnumChildWindows(root, VerifyNoOldFont, reinterpret_cast<LPARAM>(&old));
      LOGFONTW descriptor;
      LOKA_VERIFY(readFont(declaredWindow, descriptor) == controller.fallbackFont(FontSize<24>() + Underline));
      LOKA_VERIFY(descriptor.lfUnderline != 0);
      LOKA_VERIFY(readFont(onlyWindow, descriptor) == controller.fallbackFont(Underline));
      LOKA_VERIFY(descriptor.lfUnderline != 0);
      LOKA_VERIFY(readFont(edit, descriptor) == controller.fallbackFont(Monospace));
      LOKA_VERIFY(descriptor.lfUnderline == 0);
      onlyContext->onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
      context->onFactChanged(NODE_FACT_DETACHED_RETAINED, NODE_FACT_ATTACHED);
      seat = attributedSeat(160);
      context->layout(&controller, seat);
      LOKA_VERIFY(cache.valid());
      LOKA_VERIFY(AttributedAccess::font(cache, 0) == controller.fallbackFont(Underline + Bold));
    }
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32UnderlineReplacementFailure()
{
  using namespace loka::app;
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    RegisterWin32BuiltInSupport(controller);
    TextProps props("keep installed twin");
    props.textStyle_ = Underline;
    TextNode node(props);
    HWND child = projectFontText(controller, root, node);
    const std::vector<HFONT> old = captureFontTable(controller);
    LOGFONTW descriptor;
    const HFONT installed = readFont(child, descriptor);
    LOKA_VERIFY(descriptor.lfUnderline != 0);
    // One successful system plain creation, then refuse its underline twin.
    loka::win32::testing::failDisplayFontCreation(1);
    controller.updateDisplayScale(loka::win32::Win32DisplayScale(144));
    LOKA_VERIFY(captureFontTable(controller) == old);
    LOKA_VERIFY(readFont(child, descriptor) == installed && descriptor.lfUnderline != 0);
    loka::dsl::testing::Win32ScenePlatformTestAccess::performLayout(controller, 320, 240);
    EnumChildWindows(root, VerifyNoOldFont, reinterpret_cast<LPARAM>(&old));
    LOKA_VERIFY(readFont(child, descriptor) == controller.fallbackFont(Underline));
    LOKA_VERIFY(descriptor.lfUnderline != 0);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32UnderlineInitialFailure()
{
  using namespace loka::app;
  HWND root = attributedHost();
  {
    loka::win32::testing::failDisplayFontCreation(1);
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    LOKA_VERIFY(!controller.displayFont());
    LOKA_VERIFY(!controller.textFont(Underline).font());
    // No eager retry: only the next layout's ensureDisplayFont builds again.
    loka::dsl::testing::Win32ScenePlatformTestAccess::performLayout(controller, 320, 240);
    LOKA_VERIFY(controller.displayFont());
    HDC dc = GetDC(root);
    LOKA_VERIFY(dc);
    underlineMetrics(dc, controller.fallbackFont(Underline), true);
    ReleaseDC(root, dc);
  }
  LOKA_VERIFY(DestroyWindow(root));
}

namespace
{
  typedef BOOL(WINAPI *HitRectFn)(HWND, LPRECT);
  typedef HDC(WINAPI *HitGetDCFn)(HWND);
  typedef int(WINAPI *HitReleaseFn)(HWND, HDC);
  typedef HGDIOBJ(WINAPI *HitObjectFn)(HDC, UINT);
  typedef HGDIOBJ(WINAPI *HitSelectFn)(HDC, HGDIOBJ);
  typedef BOOL(WINAPI *HitExtentFn)(HDC, LPCWSTR, int, int, LPINT, LPINT, LPSIZE);
  typedef HWND(WINAPI *HitCoverFn)(POINT);
  HitRectFn hitRectNative;
  HitGetDCFn hitDCNative;
  HitReleaseFn hitReleaseNative;
  HitObjectFn hitObjectNative;
  HitSelectFn hitSelectNative;
  HitExtentFn hitExtentNative;
  HitCoverFn hitCoverNative;
  HWND hitWindow;
  HDC hitDC;
  HGDIOBJ hitOriginal, hitSelected, hitBeforeRelease;
  int hitInjection, hitAcquires, hitReleaseAttempts, hitReleases, hitRestores, hitSelections, hitCovers;

  BOOL WINAPI hitRect(HWND window, LPRECT rect)
  {
    if (window == hitWindow && hitInjection == 1)
      return FALSE;
    return hitRectNative(window, rect);
  }
  HDC WINAPI hitAcquire(HWND window)
  {
    if (window != hitWindow)
      return hitDCNative(window);
    if (hitInjection == 2)
      return NULL;
    hitDC = hitDCNative(window);
    LOKA_VERIFY(hitDC);
    ++hitAcquires;
    hitOriginal = hitObjectNative(hitDC, OBJ_FONT);
    LOKA_VERIFY(hitOriginal);
    return hitDC;
  }
  int WINAPI hitRelease(HWND window, HDC dc)
  {
    if (window != hitWindow || dc != hitDC)
      return hitReleaseNative(window, dc);
    ++hitReleaseAttempts;
    hitBeforeRelease = hitObjectNative(dc, OBJ_FONT);
    if (hitInjection == 7 || hitInjection == 9 || hitInjection == 10)
      return 0;
    const int result = hitReleaseNative(window, dc);
    LOKA_VERIFY(result != 0); // Natural OS failure is not an injected refusal.
    ++hitReleases;
    return result;
  }
  HGDIOBJ WINAPI hitObject(HDC dc, UINT kind)
  {
    if (dc == hitDC && kind == OBJ_FONT && hitInjection == 8)
      return NULL;
    return hitObjectNative(dc, kind);
  }
  HGDIOBJ WINAPI hitSelect(HDC dc, HGDIOBJ object)
  {
    if (dc != hitDC)
      return hitSelectNative(dc, object);
    if (object == hitOriginal)
    {
      ++hitRestores;
      if (hitInjection == 6 || hitInjection == 10 || ((hitInjection == 5 || hitInjection == 9) && hitRestores == 1))
        return HGDI_ERROR;
    }
    else
    {
      ++hitSelections;
      hitSelected = object;
      if (hitInjection == 3)
        return HGDI_ERROR;
    }
    const HGDIOBJ result = hitSelectNative(dc, object);
    LOKA_VERIFY(result && result != HGDI_ERROR);
    return result;
  }
  BOOL WINAPI hitExtent(HDC dc, LPCWSTR text, int count, int limit, LPINT fit, LPINT advances, LPSIZE size)
  {
    if (dc == hitDC && hitInjection == 4)
      return FALSE;
    return hitExtentNative(dc, text, count, limit, fit, advances, size);
  }
  HWND WINAPI hitCover(POINT point)
  {
    ++hitCovers;
    return hitCoverNative(point);
  }
  typedef HFONT(WINAPI *HitCreateFontFn)(const LOGFONTW *);
  HitCreateFontFn hitCreateFontNative;
  HFONT WINAPI hitArialFont(const LOGFONTW *requested)
  {
    LOGFONTW descriptor = *requested;
    lstrcpynW(descriptor.lfFaceName, L"Arial", LF_FACESIZE);
    return hitCreateFontNative(&descriptor);
  }
  void paintHitContext(Win32AttributedTextContext &context)
  {
    RECT rect;
    LOKA_VERIFY(GetClientRect(context.paintHwnd(), &rect));
    HDC window = GetDC(context.paintHwnd());
    LOKA_VERIFY(window);
    HDC memory = CreateCompatibleDC(window);
    HBITMAP bitmap = CreateCompatibleBitmap(window, rect.right, rect.bottom);
    LOKA_VERIFY(memory && bitmap);
    HGDIOBJ old = SelectObject(memory, bitmap);
    LOKA_VERIFY(old && old != HGDI_ERROR);
    LOKA_VERIFY(IntersectClipRect(memory, 0, 0, rect.right, rect.bottom) != ERROR);
    AttributedAccess::draw(context, memory, rect);
    LOKA_VERIFY(AttributedAccess::known(context));
    LOKA_VERIFY(SelectObject(memory, old));
    LOKA_VERIFY(DeleteObject(bitmap) && DeleteDC(memory));
    LOKA_VERIFY(ReleaseDC(context.paintHwnd(), window));
  }
} // namespace

void testWin32LinkHitCleanup()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  HMODULE user = GetModuleHandleW(L"user32.dll"), gdi = GetModuleHandleW(L"gdi32.dll");
  hitRectNative = reinterpret_cast<HitRectFn>(GetProcAddress(user, "GetClientRect"));
  hitDCNative = reinterpret_cast<HitGetDCFn>(GetProcAddress(user, "GetDC"));
  hitReleaseNative = reinterpret_cast<HitReleaseFn>(GetProcAddress(user, "ReleaseDC"));
  hitObjectNative = reinterpret_cast<HitObjectFn>(GetProcAddress(gdi, "GetCurrentObject"));
  hitSelectNative = reinterpret_cast<HitSelectFn>(GetProcAddress(gdi, "SelectObject"));
  hitExtentNative = reinterpret_cast<HitExtentFn>(GetProcAddress(gdi, "GetTextExtentExPointW"));
  hitCoverNative = reinterpret_cast<HitCoverFn>(GetProcAddress(user, "WindowFromPoint"));
  LOKA_VERIFY(hitRectNative && hitDCNative && hitReleaseNative && hitObjectNative && hitSelectNative && hitExtentNative
              && hitCoverNative);
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    const LinkTarget target(loka::core::String("target"));
    AttributedTextNode node((AttributedText(Linked(loka::core::String(std::string(80, 'M')), Bold, target))
                             + BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS))
                                .props);
    LayoutState seat = attributedSeat(100);
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, seat));
    Win32AttributedTextContext &context = *static_cast<Win32AttributedTextContext *>(node.getContext());
    context.layout(&controller, seat);
    paintHitContext(context);
    hitWindow = context.paintHwnd();
    for (int injection = 0; injection < 13; ++injection)
    {
      std::printf("Win32 hit cleanup injection %d\n", injection);
      hitInjection = injection;
      hitDC = NULL;
      hitOriginal = hitSelected = hitBeforeRelease = NULL;
      hitAcquires = hitReleaseAttempts = hitReleases = hitRestores = hitSelections = hitCovers = 0;
      LinkHit result = {91, 92, 93, 94};
      const POINT point = {injection == 11 ? -1 : 0, 0};
      if (injection == 12)
        node.props.blockStyle_ = BlockStyle();
      {
        // All injections refuse before effect. Saved imports observe the exact
        // acquired DC without being counted as production snapshot/cleanup.
        Win32ImportRefusal rectHook("user32.dll", "GetClientRect", reinterpret_cast<ULONG_PTR>(&hitRect));
        Win32ImportRefusal acquireHook("user32.dll", "GetDC", reinterpret_cast<ULONG_PTR>(&hitAcquire));
        Win32ImportRefusal releaseHook("user32.dll", "ReleaseDC", reinterpret_cast<ULONG_PTR>(&hitRelease));
        Win32ImportRefusal objectHook("gdi32.dll", "GetCurrentObject", reinterpret_cast<ULONG_PTR>(&hitObject));
        Win32ImportRefusal selectHook("gdi32.dll", "SelectObject", reinterpret_cast<ULONG_PTR>(&hitSelect));
        Win32ImportRefusal extentHook("gdi32.dll", "GetTextExtentExPointW", reinterpret_cast<ULONG_PTR>(&hitExtent));
        Win32ImportRefusal coverHook("user32.dll", "WindowFromPoint", reinterpret_cast<ULONG_PTR>(&hitCover));
        LOKA_VERIFY(AttributedAccess::prepare(context, point, result)
                    == (injection > 0 && injection < 11 ? HIT_REFUSED
                        : injection == 11               ? HIT_NONE
                                                        : HIT_LINK));
      }
      const int acquired = injection == 1 || injection == 2 ? 0 : 1;
      const bool withheld = injection == 7 || injection == 9 || injection == 10;
      LOKA_VERIFY(hitAcquires == acquired && hitReleaseAttempts == acquired);
      LOKA_VERIFY(hitReleases == (withheld ? 0 : acquired) && hitCovers == 0);
      LOKA_VERIFY(hitRestores
                  == (!acquired || injection == 8 || injection >= 11                            ? 0
                      : injection == 5 || injection == 6 || (injection == 9 || injection == 10) ? 2
                                                                                                : 1));
      LOKA_VERIFY(hitSelections == (!acquired || injection == 8 || injection >= 11 ? 0 : 1));
      if (acquired)
        LOKA_VERIFY(hitBeforeRelease == (injection == 6 || injection == 10 ? hitSelected : hitOriginal));
      if (injection > 0 && injection < 12)
        LOKA_VERIFY(result.firstSegment == 91 && result.lastSegment == 92 && result.seatWidth == 93
                    && result.seatHeight == 94);
      if (withheld)
      {
        LOKA_VERIFY(hitSelectNative(hitDC, hitOriginal));
        LOKA_VERIFY(hitReleaseNative(hitWindow, hitDC));
      }
    }
    hitWindow = NULL;
    hitDC = NULL;
  }
  LOKA_VERIFY(DestroyWindow(root));
}

void testWin32LinkHitGeometry()
{
  using namespace loka::app;
  using namespace loka::app::scene;
  hitCreateFontNative =
      reinterpret_cast<HitCreateFontFn>(GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "CreateFontIndirectW"));
  LOKA_VERIFY(hitCreateFontNative);
  // Choose a real GDI face with external leading; do not inject fake metrics.
  Win32ImportRefusal fontHook("gdi32.dll", "CreateFontIndirectW", reinterpret_cast<ULONG_PTR>(&hitArialFont));
  HWND root = attributedHost();
  {
    Win32ScenePlatformController controller(root, loka::win32::Win32DisplayScale(96, RailMetrics()));
    const LinkTarget target(loka::core::String("target"));
    const TextAlign modes[] = {TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER, TEXT_ALIGN_RIGHT};
    for (int mode = 0; mode < 3; ++mode)
    {
      AttributedTextNode node(
          (AttributedText(Linked("MMMM\n\nMMMM", FontSize<24>() + Bold, target)) + BlockStyle().align(modes[mode]))
              .props);
      LayoutState seat = attributedSeat(200);
      LOKA_VERIFY(controller.prepareProjectedLayout(&node, seat));
      Win32AttributedTextContext &context = *static_cast<Win32AttributedTextContext *>(node.getContext());
      context.layout(&controller, seat);
      paintHitContext(context);
      RECT rect;
      LOKA_VERIFY(GetClientRect(context.paintHwnd(), &rect));
      const TextLineRecord &line = AttributedAccess::table(context).lines().line(0);
      const int offset = mode == 0 ? 0 : mode == 1 ? (rect.right - line.width) / 2 : rect.right - line.width;
      POINT point = {offset, 0};
      LinkHit hit = LinkHit();
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_LINK);
      point.x = offset - 1;
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE);
      point.x = offset + line.width;
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE);
      point.x = offset;
      LOKA_VERIFY(line.metrics.leading > 0);
      point.y = line.metrics.ascent + line.metrics.descent;
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE); // Inside native leading.
      point.y += line.metrics.leading;
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE); // Empty row.
      point.x = rect.right;
      point.y = 0;
      LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE); // Client clipping.
    }
    AttributedTextNode node((AttributedText(Linked(loka::core::String(std::string(80, 'M')), Bold, target))
                             + BlockStyle().truncation(TEXT_TRUNCATION_ELLIPSIS))
                                .props);
    LayoutState seat = attributedSeat(100);
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, seat));
    Win32AttributedTextContext &context = *static_cast<Win32AttributedTextContext *>(node.getContext());
    context.layout(&controller, seat);
    paintHitContext(context);
    POINT point = {0, 0};
    LinkHit hit = LinkHit();
    LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_LINK);
    RECT rect;
    LOKA_VERIFY(GetClientRect(context.paintHwnd(), &rect));
    HDC dc = GetDC(context.paintHwnd());
    LOKA_VERIFY(dc);
    HGDIOBJ original = SelectObject(dc, AttributedAccess::font(AttributedAccess::table(context), 0));
    LOKA_VERIFY(original && original != HGDI_ERROR);
    SIZE dots, full;
    int advances[80];
    const std::wstring body(80, L'M');
    LOKA_VERIFY(GetTextExtentExPointW(dc, L"...", 3, INT_MAX, NULL, NULL, &dots));
    LOKA_VERIFY(GetTextExtentExPointW(dc, body.c_str(), 80, INT_MAX, NULL, advances, &full));
    LOKA_VERIFY(dots.cx > 0 && dots.cx < rect.right && full.cx > rect.right);
    int prefix = 0;
    for (int unit = 0; unit < 80 && advances[unit] <= rect.right - dots.cx; ++unit)
      prefix = advances[unit];
    point.x = prefix + dots.cx / 2;
    LOKA_VERIFY(point.x >= prefix && point.x < prefix + dots.cx && point.x < rect.right);
    LOKA_VERIFY(SelectObject(dc, original));
    LOKA_VERIFY(ReleaseDC(context.paintHwnd(), dc));
    LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE); // Strictly inside measured dots.
    point.x = rect.right;
    LOKA_VERIFY(AttributedAccess::prepare(context, point, hit) == HIT_NONE);
  }
  LOKA_VERIFY(DestroyWindow(root));
}
