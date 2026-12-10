#include "core/resource/Blob.hpp"
#include "core/resource/Image.hpp"
#include "WebPlatformContext.hpp"
#include "WebSession.hpp"
#include "WebScenePlatformController.hpp"
#include "ImageFixture.hpp"
#include "WebTestAccess.hpp"
#include "app/RectSurface.hpp"
#include "FakeBoundary.hpp"
#include "app/nodes/ImageView.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"
#include "testing/app/NativeResourceRetirementTestAccess.hpp"
#include "platform/file/AppLocation.hpp"
#include "platform/file/FileLocatorAccess.hpp"
#include <cstring>
#include <vector>

namespace
{
  using namespace loka::core::resource;
  typedef loka::app::testing::NativeResourceRetirementTestAccess Ledger;
  std::vector<unsigned char> encoded;
  unsigned creates, releases;
  int mime;
  void ApplicationFiles()
  {
    using loka::file::File;
    using namespace loka::platform::file;
    WebSession session;
    WebPlatformContext platform(session);
    FileHandle out;
    File root = File::Application() << File("pixel.png");
    root.setKind(File::KIND_FILE);
#ifdef __EMSCRIPTEN__
    LOKA_VERIFY(platform.openFile(root, out));
    LOKA_VERIFY(out.kind == File::KIND_FILE
                && out.displayPath.compare(loka::core::String::Literal("/app/pixel.png")) == 0);
    LOKA_VERIFY(ResolveApplicationItem(File::Application() << File("Dir") << File("absent.png"), out));
    LOKA_VERIFY(out.displayPath.compare(loka::core::String::Literal("/app/Dir/absent.png")) == 0);
    LOKA_VERIFY(!ResolveApplicationSidecar(root, out));
    LOKA_VERIFY(out.displayPath.empty() && out.kind == File::KIND_UNKNOWN);
#else
    LOKA_VERIFY(!platform.openFile(root, out));
#endif
    File located;
    LOKA_VERIFY(
        FileLocatorAccess::capture(loka::core::String::Literal("/app/pixel.png"), File::KIND_FILE, "a", 1, located));
    const File refused[] = {File::FromPath("/app/pixel.png"),
                            located,
                            File::Application(),
                            File::Application() << File("../pixel.png"),
                            File::Application() << File("a/b/c")};
    for (size_t i = 0; i < sizeof(refused) / sizeof(*refused); ++i)
    {
      out.displayPath = loka::core::String::Literal("old");
      out.kind = File::KIND_FILE;
      LOKA_VERIFY(!platform.openFile(refused[i], out));
#ifdef __EMSCRIPTEN__
      LOKA_VERIFY(out.displayPath.empty() && out.kind == File::KIND_UNKNOWN);
#endif
    }
  }

  /** Cost: test case once per admission, seal one test-owned byte range. */
  Blob Source(const unsigned char *p, size_t n)
  {
    Blob blob = Blob::Create();
    LOKA_VERIFY(blob.tryAssign(p, n));
    blob.sealBytes();
    return blob;
  }

  /** Cost: runner once, one decode per format-table entry or prefix. */
  void Headers()
  {
    WebSession session;
    WebPlatformContext platform(session);
    Image out;
    unsigned char png[35] = {42,  137, 80,  78,  71, 13, 10, 26, 10, 0, 0, 0, 13,
                             'I', 'H', 'D', 'R', 0,  0,  0,  3,  0,  0, 0, 2};
    Blob blob = Source(png, sizeof(png));
    LOKA_VERIFY(platform.createImageFromBlob(blob, 1, 33, out));
    LOKA_VERIFY(out.width() == 3 && out.height() == 2 && mime == 1 && encoded.size() == 33
                && !std::memcmp(&encoded[0], png + 1, 33));
    LOKA_VERIFY(!platform.createImageFromBlob(blob, 1, 32, out) && !out.isValid()); // TruncatedIHDR
    LOKA_VERIFY(!platform.createImageFromBlob(blob, 1, size_t(-1), out));
    png[12] = 12;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(png, 35), 1, 33, out));
    png[12] = 13;
    png[13] = 'X';
    LOKA_VERIFY(!platform.createImageFromBlob(Source(png, 35), 1, 33, out));

    unsigned char gif[13] = {'G', 'I', 'F', '8', '7', 'a', 0, 16, 0, 16};
    LOKA_VERIFY(platform.createImageFromBlob(Source(gif, 13), 0, 13, out) && out.width() == 4096 && out.height() == 4096
                && mime == 2);
    gif[4] = '9';
    LOKA_VERIFY(platform.createImageFromBlob(Source(gif, 13), 0, 13, out));
    LOKA_VERIFY(!platform.createImageFromBlob(Source(gif, 13), 0, 12, out));
    gif[6] = 1;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(gif, 13), 0, 13, out));
    gif[8] = 1;
    gif[9] = 0;
    gif[6] = 255;
    gif[7] = 127;
    LOKA_VERIFY(platform.createImageFromBlob(Source(gif, 13), 0, 13, out) && out.width() == 32767);
    gif[6] = 0;
    gif[7] = 128;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(gif, 13), 0, 13, out));
    gif[6] = gif[7] = 0;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(gif, 13), 0, 13, out));

    unsigned char jpg[] = {255, 216, 255, 255, 224, 0, 4, 11, 22, 255, 1, 255, 208, 255, 192, 0,
                           17,  8,   0,   2,   0,   3, 3, 1,  17, 0,   2, 17,  0,   3,   17,  0};
    for (unsigned marker = 0xc0; marker <= 0xcf; ++marker)
    {
      jpg[14] = marker;
      bool admitted = platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg), out);
      LOKA_VERIFY(admitted == (marker == 0xc0 || marker == 0xc2));
      if (admitted)
        LOKA_VERIFY(out.width() == 3 && out.height() == 2 && mime == 3);
    }
    jpg[14] = 0xc2;
    for (unsigned cut = 0; cut < sizeof(jpg); ++cut)
      LOKA_VERIFY(!platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, cut, out));
    jpg[6] = 1;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg), out));
    jpg[6] = 4;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg) - 1, out));
    jpg[16] = 11;
    jpg[22] = 1;
    LOKA_VERIFY(platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, 26, out));
    jpg[17] = 12;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg), out));
    jpg[17] = 8;
    jpg[19] = 0;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg), out));
    jpg[19] = 2;
    unsigned char four[sizeof(jpg) + 3];
    std::memcpy(four, jpg, sizeof(jpg));
    four[16] = 20;
    four[22] = 4;
    four[32] = 4;
    four[33] = 17;
    four[34] = 0;
    LOKA_VERIFY(!platform.createImageFromBlob(Source(four, sizeof(four)), 0, sizeof(four), out));
    jpg[22] = 1;
    unsigned char prefixes[] = {0xc4, 0xc8, 0xcc, 0xda, 0xd9};
    for (unsigned i = 0; i < sizeof(prefixes); ++i)
    {
      jpg[4] = prefixes[i];
      LOKA_VERIFY(platform.createImageFromBlob(Source(jpg, sizeof(jpg)), 0, sizeof(jpg), out) == (i < 3));
    }
  }

  /** Cost: runner once, inspect one context ledger around the two allocation refusals. */
  void Retirement()
  {
    namespace alloc = loka::core::testing;
    alloc::failLokaAllocRaw("unused", "unused", 0);
    {
      WebSession session;
      WebPlatformContext platform(session);
      unsigned char gif[13] = {'G', 'I', 'F', '8', '9', 'a', 3, 0, 2};
      Blob blob = Source(gif, 13);
      Image out;
      creates = releases = 0;
      alloc::failLokaAllocRaw("NativeResourceRetirement", "Ticket", 1);
      LOKA_VERIFY(!platform.createImageFromBlob(blob, 0, 13, out) && creates == 0);
      alloc::failLokaAllocRaw("Image", "Record", 1);
      LOKA_VERIFY(!platform.createImageFromBlob(blob, 0, 13, out) && creates == 1);
      LOKA_VERIFY(releases == 0 && Ledger::queued(platform) == 1); // DeferredPictureDisposal
      Ledger::drain(platform);
      LOKA_VERIFY(releases == 1 && Ledger::queued(platform) == 0);
    }
    alloc::allowLokaAllocRaw();
  }
  uint32_t installed;
  int installedFit;
  unsigned finalDrops;

  /** Cost: last test Image copy once, read the fake element's installed source. */
  void SourceRemovedBeforeDrop(void *handle, void *)
  {
    LOKA_VERIFY(installed != reinterpret_cast<uintptr_t>(handle)); // AppliedSourceOrdering
    ++finalDrops;
  }

  /** Cost: runner once, visit one retained node per layout or lifecycle transition. */
  void Placement()
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    webtest::reset();
    WebSession session;
    WebScenePlatformController controller(session, 0, 100, 80, 0);
    loka::core::MutableState<Image> state;
    ImageViewProps props;
    props.image(&state);
    ImageViewNode node(props);
    node.setPropsTypeId(ImageViewProps::staticTypeId());
    LayoutState seat;
    LOKA_VERIFY(controller.prepareProjectedLayout(&node, seat));
    LOKA_VERIFY(loka::web::IMAGE == 9);
    const uint32_t token = webtest::token(loka::web::IMAGE);
    LOKA_VERIFY(token && controller.prepareProjectedLayout(&node, seat));
    webtest::Resource &row = webtest::resources[token];
    struct Case
    {
      int w, h, offerW, offerH;
      ImageViewSizePolicy policy;
      int width, height;
    };
    const Case cases[] = {{0, 0, 100, 0, IMAGE_VIEW_SIZE_AUTO, 100, 160},
                          {0, 0, 100, 20, IMAGE_VIEW_SIZE_INTRINSIC, 0, 0},
                          {13, 0, 100, 20, IMAGE_VIEW_SIZE_INTRINSIC, 13, 20},
                          {0, 12, 100, 20, IMAGE_VIEW_SIZE_INTRINSIC, 100, 12},
                          {0, 0, 100, 0, IMAGE_VIEW_SIZE_AUTO, 100, 66},
                          {0, 0, 100, 80, IMAGE_VIEW_SIZE_FILL_PARENT, 100, 80},
                          {0, 0, 100, 0, IMAGE_VIEW_SIZE_FILL_PARENT, 100, 66},
                          {0, 0, 100, 80, IMAGE_VIEW_SIZE_INTRINSIC, 3, 2},
                          {30, 0, 100, 80, IMAGE_VIEW_SIZE_AUTO, 30, 20},
                          {0, 30, 100, 80, IMAGE_VIEW_SIZE_AUTO, 100, 30},
                          {0, 0, 0, 0, IMAGE_VIEW_SIZE_AUTO, 0, 2}};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
      if (i == 4)
        state.set(Image::FromNative(reinterpret_cast<void *>(1), 3, 2, &SourceRemovedBeforeDrop, 0));
      const Case &c = cases[i];
      props.size(c.w, c.h);
      props.hasAttr_ = false;
      props.attr(ImageViewAttr().sizePolicy(c.policy));
      node.props = props;
      seat.width = c.offerW;
      seat.height = c.offerH;
      LOKA_VERIFY(node.layoutProjected(&controller, seat) == c.height);
      LOKA_VERIFY(row.width == c.width && row.height == c.height);
      node.render(&controller);
      LOKA_VERIFY(installedFit == IMAGE_FIT_STRETCH);
      short natural = -1;
      LOKA_VERIFY(controller.queryNaturalWidth(&node, natural) == (i == 7));
      LOKA_VERIFY(natural == (i == 7 ? 3 : -1));
    }
    for (int fit = IMAGE_FIT_NONE; fit <= IMAGE_FIT_STRETCH; ++fit)
    {
      node.props.attr_.fit(static_cast<ImageFit>(fit));
      node.render(&controller);
      LOKA_VERIFY(installedFit == fit);
    }
    // A retained props rebind keeps the context and reads the new State.
    loka::core::MutableState<Image> other(state.get());
    LOKA_VERIFY(ImageView().image(&other).applyPropsToNode(&node));
    other.set(Image::Empty());
    node.render(&controller);
    LOKA_VERIFY(!installed && webtest::token(loka::web::IMAGE) == token);
    LOKA_VERIFY(ImageView().image(&state).applyPropsToNode(&node));
    node.render(&controller);
    LOKA_VERIFY(installed == 1);
    node.props.size(30, 12);
    for (int translated = 0; translated <= 1; ++translated)
    {
      seat.x = 4;
      seat.y = 6;
      LOKA_VERIFY(node.layoutProjected(&controller, seat) == 18);
      LOKA_VERIFY(row.projected && row.x == 4 && row.y == 6 && row.width == 30 && row.height == 12);
      if (translated)
      {
        // Content fits, but the viewport translation pushes its bottom past SHRT_MAX.
        WebResourceContext &context = *static_cast<WebResourceContext *>(node.getContext());
        LOKA_VERIFY(loka::web::testing::Access::viewportVisit(context, seat, -32750));
      }
      else
      {
        seat.y = 32760;
        LOKA_VERIFY(node.layoutProjected(&controller, seat) == seat.y);
      }
      LOKA_VERIFY(!row.projected && row.x == 0 && row.y == 0 && row.width == 0 && row.height == 0);
    }
    seat.y = 0;
    node.props.size(32767, 12);
    seat.x = 1;
    LOKA_VERIFY(node.layoutProjected(&controller, seat) == seat.y && !row.projected);
    node.render(&controller);
    LOKA_VERIFY(!row.projected);
    seat.x = 0;
    seat.y = 32760;
    LOKA_VERIFY(node.layoutProjected(&controller, seat) == seat.y && !row.projected);
    seat.y = 0;
    node.props.size(0, 0);
    state.set(Image::FromNative(reinterpret_cast<void *>(2), 1, 32767, &SourceRemovedBeforeDrop, 0));
    LOKA_VERIFY(installed == 1 && finalDrops == 0);
    seat.width = 32767;
    LOKA_VERIFY(node.layoutProjected(&controller, seat) == seat.y && !row.projected);
    node.render(&controller);
    LOKA_VERIFY(installed == 2 && finalDrops == 1);
    state.set(Image::Empty());
    node.render(&controller);
    LOKA_VERIFY(!installed && finalDrops == 2);
    state.set(Image::FromNative(reinterpret_cast<void *>(3), 3, 2, &SourceRemovedBeforeDrop, 0));
    node.render(&controller);
    NotifySubtreeNodeDetached(&node);
    LifecycleFactTestAccess::DeliverFacts(&node);
    state.set(Image::Empty());
    LOKA_VERIFY(row.hidden && installed == 3 && finalDrops == 2);
    LifecycleFactTestAccess::MarkSubtreeRetired(&node);
    LifecycleFactTestAccess::DeliverFacts(&node);
    LOKA_VERIFY(!installed && finalDrops == 3 && row.revoked);
    controller.drainNativeRetirements();
  }
  void BottomAlignedRow()
  {
    using namespace loka::app;
    using namespace loka::app::scene;
    webtest::reset();
    WebSession session;
    loka::core::MutableState<Image> picture(Image::FromNative(reinterpret_cast<void *>(1), 3, 2, 0, 0));
    StackNode row(HStack().alignVertical(VERTICAL_ALIGNMENT_BOTTOM).props);
    row.addChild(ImageView().image(&picture).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC)).create());
    row.addChild(RectSurface().size(20, 40).create());
    row.addChild(Text("bottom").create());
    WebScenePlatformController controller(session, 0, 100, 80, 0);
    controller.onChange(&row, NODE_DIRTY_LAYOUT, false);
    const webtest::Resource &image = webtest::resources[webtest::token(loka::web::IMAGE)];
    const webtest::Resource &label = webtest::resources[webtest::token(loka::web::TEXT)];
    LOKA_VERIFY(label.y > 0 && label.y + label.height == 40);
    // Common RowLayout uses preferredChildHeightForRow's row-height fallback before the rail sizes the image.
    LOKA_VERIFY(image.projected && image.y == 0 && image.width == 3 && image.height == 2);
    LifecycleFactTestAccess::MarkSubtreeRetired(&row);
    LifecycleFactTestAccess::DeliverFacts(&row);
  }

  /** Cost: test session bootstrap once, one config. */
  AppConfigurable *PictureApp(PlatformContext *platform)
  {
    return new webtest::PictureConfig(platform);
  }

  /** Cost: runner once, drive the browser fixture and inspect its following sibling per command. */
  void SharedPictures()
  {
    using namespace loka::web;
    webtest::reset();
    WebSession session;
    creates = releases = 0;
    LOKA_VERIFY(session.start(&PictureApp, 0) == WebSession::STARTED);
    const int actions[] = {0, 3, 1, 6, 2, 4, 5, 6};
    const unsigned disposed[] = {0, 0, 0, 1, 2, 2, 3, 3};
    for (unsigned i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i)
    {
      {
        loka::core::Operation turn;
        LOKA_VERIFY(webtest::pictureFixture()->command(actions[i]));
      }
      LOKA_VERIFY(releases == (i ? disposed[i - 1] : 0));
      session.wake(IMMEDIATE, i + 1);
      LOKA_VERIFY(releases == disposed[i]);
      const int afterY[] = {22, 2, 2, 2, 0, 20, 0, 2};
      LOKA_VERIFY(webtest::resources[webtest::token(TEXT)].y == afterY[i]);
    }
    session.dispose();
    webtest::fire(webtest::task(SHUTDOWN), 100);
    LOKA_VERIFY(creates == 4 && releases == 4 && webtest::resources.empty());
  }

} // namespace
/** Cost: fake admission once per reserved decode, capture exactly its borrowed subrange. */
extern "C" uint32_t web_image_create(const unsigned char *p, size_t n, int kind)
{
  encoded.assign(p, p + n);
  mime = kind;
  return ++creates;
}
/** Cost: fake ticket drain once per picture, record one disposal. */
extern "C" void web_image_dispose(uint32_t)
{
  ++releases;
}
/** Cost: fake render or retire once per element, record the installed source and fit. */
extern "C" void web_set_image(uint32_t, uint32_t picture, int fit)
{
  installed = picture;
  installedFit = fit;
}
void WebImageTests()
{
  ApplicationFiles();
  Headers();
  Retirement();
  BottomAlignedRow();
  Placement();
  SharedPictures();
}
