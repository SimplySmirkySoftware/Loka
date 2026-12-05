#include <cmath>
#include "MacApp.hpp"
#include "MacPlatformContext.hpp"
#include "MacScenePlatformController.hpp"
#include "testing/MacWindowTestAccess.hpp"
#include "app/doc/Image.hpp"
#include "app/doc/Pictures.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "core/io/File.hpp"
#include "testing/app/NativeResourceRetirementTestAccess.hpp"
#include "../picture-pack/modern/Pictures.hpp"
#include "../support/MacDrawnImage.hpp"
#include "../support/MacWindowSession.hpp"

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;

  class Page : public BoundaryNodeFor<Page>
  {
  public:
    explicit Page(const PropsType &props)
        : BoundaryNodeFor<Page>(props)
    {
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(Column().gap(0) << doc::Image("Pictures/probe-a.png", "First")
                                          << doc::Image("probe-b.png", "Second", doc::ImageSize(32, 16))
                                          << doc::Image("Pictures/absent.png", "Absent"));
    }
  };

  struct Config : AppConfigurable
  {
    doc::PicturePack pictures;
    explicit Config(PlatformContext *context)
        : AppConfigurable(context),
          pictures(Pictures::Catalog, "PROBE.LRP")
    {
    }
    virtual void compose(AppComposition &composition)
    {
      composition << doc::Pictures(this->pictures);
      composition << WindowDefinition<WindowProps>(
          WindowProps().size(160, 100).contentMargin(0).visible(true).scene(new Scene(Boundary<Page>())));
    }
  };

  class PictureApp : public MacApp
  {
  public:
    explicit PictureApp(Config &config)
        : MacApp(&config)
    {
    }
    MacWindow *onlyWindow() const
    {
      LOKA_VERIFY(this->group_ && this->group_->getComponents().size() == 1);
      return this->group_->getComponents()[0]->asWindow()->asMacWindow();
    }
  };

  class PackContext : public MacPlatformContext
  {
  public:
    virtual bool openFile(const loka::file::File &item, loka::platform::file::FileHandle &out) const
    {
      // Catch even a loose-file read whose result the caller discards.
      LOKA_VERIFY(item.base() == loka::file::File::BASE_APPLICATION
                  && item.relativePath().equals(loka::core::String("PROBE.LRP")));
      return MacPlatformContext::openFile(item, out);
    }
  };

  void verifyPixels(NSImage *image, const char *samples)
  {
    LOKA_VERIFY(image && NSEqualSizes([image size], NSMakeSize(16, 8)));
    NSBitmapImageRep *rep = [NSBitmapImageRep imageRepWithData:[image TIFFRepresentation]];
    LOKA_VERIFY(rep && [rep pixelsWide] == 16 && [rep pixelsHigh] == 8);
    for (int i = 0; i < 4; ++i)
    {
      NSColor *color = [[rep colorAtX:(i % 2 ? 12 : 2)
                                    y:(i / 2 ? 6 : 2)] colorUsingColorSpace:[NSColorSpace deviceRGBColorSpace]];
      LOKA_VERIFY(color && [color alphaComponent] > 0.99);
      const CGFloat expected = samples[i] == 'B' ? 0 : 1;
      LOKA_VERIFY(std::fabs([color redComponent] - expected) < 0.01
                  && std::fabs([color greenComponent] - expected) < 0.01
                  && std::fabs([color blueComponent] - expected) < 0.01);
    }
  }

  void verifyMountedPack()
  {
    PackContext platform;
    Config config(&platform);
    PictureApp app(config);
    app.App::run();
    app.flushInvalidationsTick();
    MacWindow *window = app.onlyWindow();
    LOKA_VERIFY(config.pictures.isOpen() && window && window->pictureSource().pack() == &config.pictures);
    NSView *root = (NSView *)loka::dsl::testing::MacWindowTestAccess::contentView(*window);
    LOKA_VERIFY([root window] != nil);
    NSArray *views = [root subviews];
    LOKA_VERIFY([views count] == 3);
    for (unsigned i = 0; i < 3; ++i)
      LOKA_VERIFY([[views objectAtIndex:i] isKindOfClass:NSClassFromString(@"LokaImageView")]);
    NSView *first = [views objectAtIndex:0];
    NSView *second = [views objectAtIndex:1];
    NSView *missing = [views objectAtIndex:2];
    verifyPixels(loka::testing::drawnImage(first), "BWWW");
    verifyPixels(loka::testing::drawnImage(second), "WBBW");
    LOKA_VERIFY(loka::testing::drawnImage(missing) == nil);
    const loka::macos::MacProjection projection(root, loka::macos::DefaultRailMetrics());
    const int intrinsicHeight = projection.intrinsicPixelsToLu(8);
    LOKA_VERIFY(NSEqualRects(
        [first frame],
        projection.projectFrame(loka::core::Frame(0, 0, projection.intrinsicPixelsToLu(16), intrinsicHeight)).r));
    LOKA_VERIFY(NSEqualRects([second frame], projection.projectFrame(loka::core::Frame(0, intrinsicHeight, 32, 16)).r));
    LOKA_VERIFY(NSEqualSizes([missing frame].size, NSZeroSize));
    typedef loka::app::testing::NativeResourceRetirementTestAccess Tickets;
    LOKA_VERIFY(Tickets::held(platform) == 2);
    window->sceneManager()->requestDetach();
    app.flushInvalidationsTick();
    LOKA_VERIFY(!window->scene()->getAttachedState()->get() && window->scene()->liveNodeCount() == 0);
    LOKA_VERIFY([[root subviews] count] == 0);
    LOKA_VERIFY(Tickets::held(platform) == 0 && Tickets::queued(platform) == 0 && Tickets::inFlight(platform) == 0);
  }
} // namespace

int main()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  NSString *resources = [[NSBundle mainBundle] resourcePath];
  NSFileManager *files = [NSFileManager defaultManager];
  LOKA_VERIFY([[resources lastPathComponent] isEqualToString:@"Resources"]);
  LOKA_VERIFY([files fileExistsAtPath:[resources stringByAppendingPathComponent:@"PROBE.LRP"]]);
  LOKA_VERIFY([files fileExistsAtPath:[resources stringByAppendingPathComponent:@"probe-b.png"]]);
  LOKA_VERIFY(![files fileExistsAtPath:[resources stringByAppendingPathComponent:@"Pictures/probe-a.png"]]);
  [NSApplication sharedApplication];
  // The pin reads the views' installed images, frames and the retirement
  // ledger; none of that needs an unlocked console, only a screen to mount on.
  if (![NSScreen mainScreen])
  {
    std::puts("[skip] picture-pack: no WindowServer screen");
    [pool drain];
    return 77;
  }
  verifyMountedPack();
  [pool drain];
  std::puts("picture-pack PASS");
  return 0;
}
