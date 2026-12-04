#include "MacImageViewTests.hpp"
#include "MacObjCCompat.hpp"
#include "MacScenePlatformController.hpp"
#include "MacSceneLayout.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/Text.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "support/TestVerify.hpp"
#include <cstring>
#include <objc/runtime.h>
#include <cstdlib>

@interface NSObject (LokaImageViewTestMessages)
- (void)setImage:(NSImage *)image;
@end

@interface LokaImageViewCustomRepDelegate : NSObject
- (BOOL)drawImage:(NSCustomImageRep *)rep;
@end
@implementation LokaImageViewCustomRepDelegate
- (BOOL)drawImage:(NSCustomImageRep *)rep
{
  (void)rep;
  return YES;
}
@end

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using loka::core::MutableState;
  using loka::core::resource::Image;

  NSView *installImageView(MacScenePlatformController &controller, ImageViewNode &node, NSView *parent)
  {
    node.setPropsTypeId(ImageViewProps::staticTypeId());
    controller.onChange(&node, NODE_DIRTY_NONE, false);
    controller.relayout(16, 16);
    LOKA_VERIFY([[parent subviews] count] == 1);
    NSView *view = [[parent subviews] objectAtIndex:0];
    LOKA_VERIFY([view isKindOfClass:NSClassFromString(@"LokaImageView")]);
    return view;
  }

  enum
  {
    kOfferedWidth = 93,
    kOfferedHeight = 51
  };

  void verifyImageColumn(const ImageViewProps &image, ColumnUndeclaredHeight heightPolicy, int width, int height)
  {
    const int inset = MacSceneLayout::kRootInset;
    const int clientWidth = kOfferedWidth + 2 * inset;
    const int clientHeight = kOfferedHeight + 2 * inset;
    NSView *parent = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, clientWidth, clientHeight)] autorelease];
    MacScenePlatformController controller(parent, RailMetrics());
    StackProps props(STACK_AXIS_COLUMN);
    props.columnUndeclaredHeight_ = heightPolicy;
    StackNode column(props.gap(0));
    column.addChild(new ImageViewNode(image));
    column.addChild(new TextNode(TextProps("Following")));
    controller.onChange(&column, NODE_DIRTY_NONE, false);
    controller.relayout(clientWidth, clientHeight);

    NSArray *children = [parent subviews];
    LOKA_VERIFY([children count] == 2);
    NSView *view = [children objectAtIndex:0];
    NSView *following = [children objectAtIndex:1];
    LOKA_VERIFY([view isKindOfClass:NSClassFromString(@"LokaImageView")]);
    const NSRect frame = [view frame];
    LOKA_VERIFY(frame.size.width == width && frame.size.height == height);
    LOKA_VERIFY(NSMinY(frame) == inset);
    LOKA_VERIFY(NSMinY([following frame]) == inset + height);
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }

  NSBitmapImageRep *bitmap(NSString *space)
  {
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                     pixelsWide:4
                                                                     pixelsHigh:4
                                                                  bitsPerSample:8
                                                                samplesPerPixel:4
                                                                       hasAlpha:YES
                                                                       isPlanar:NO
                                                                 colorSpaceName:space
                                                                    bytesPerRow:16
                                                                   bitsPerPixel:32] autorelease];
    LOKA_VERIFY(rep != nil && [rep bitmapData] != NULL);
    std::memset([rep bitmapData], 0, 64);
    return rep;
  }

  NSView *imageView()
  {
    Class cls = NSClassFromString(@"LokaImageView");
    LOKA_VERIFY(cls != Nil);
    NSView *view = [[[cls alloc] initWithFrame:NSMakeRect(0, 0, 4, 4)] autorelease];
    LOKA_VERIFY(view != nil);
    return view;
  }

  NSImage *drawnImage(NSView *view)
  {
    // Read the view's private slot through the runtime (KVC does not map
    // "image" to the trailing-underscore ivar) instead of adding a getter.
    Ivar ivar = class_getInstanceVariable([view class], "image_");
    LOKA_VERIFY(ivar != 0);
    return (NSImage *)object_getIvar(view, ivar);
  }
} // namespace

void testMacImageViewConvertsBitmapToDeviceRGB()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSBitmapImageRep *source = bitmap(NSCalibratedRGBColorSpace);
  // Black/white endpoints avoid device-dependent midtone conversion; the
  // asymmetric pattern also detects orientation and source-size mistakes.
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
    {
      unsigned char *pixel = [source bitmapData] + y * 16 + x * 4;
      pixel[0] = pixel[1] = pixel[2] = (x == 0 || y == 3) ? 255 : 0;
      pixel[3] = 255;
    }
  [source bitmapData][(1 * 4 + 2) * 4 + 3] = 0;
  NSImage *input = [[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease];
  [source setSize:NSMakeSize(2, 2)];
  [input addRepresentation:source];
  NSView *view = imageView();
  NSGraphicsContext *previous = [NSGraphicsContext currentContext];
  [view setImage:input];
  LOKA_VERIFY([NSGraphicsContext currentContext] == previous);
  NSImage *drawn = drawnImage(view);
  LOKA_VERIFY(drawn != nil && drawn != input);
  LOKA_VERIFY(NSEqualSizes([drawn size], [input size]));
  LOKA_VERIFY([[drawn representations] count] == 1);
  NSBitmapImageRep *converted = (NSBitmapImageRep *)[[drawn representations] objectAtIndex:0];
  LOKA_VERIFY([converted isKindOfClass:[NSBitmapImageRep class]]);
  LOKA_VERIFY([[converted colorSpaceName] isEqualToString:NSDeviceRGBColorSpace]);
  LOKA_VERIFY([converted pixelsWide] == 4 && [converted pixelsHigh] == 4);
  LOKA_VERIFY([converted bitsPerSample] == 8 && [converted samplesPerPixel] == 4);
  LOKA_VERIFY([converted hasAlpha] && ![converted isPlanar]);
  LOKA_VERIFY([[source colorSpaceName] isEqualToString:NSCalibratedRGBColorSpace]);

  NSBitmapImageRep *output = bitmap(NSDeviceRGBColorSpace);
  NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:output];
  LOKA_VERIFY(context != nil);
  [NSGraphicsContext saveGraphicsState];
  [NSGraphicsContext setCurrentContext:context];
  [view drawRect:[view bounds]];
  [NSGraphicsContext restoreGraphicsState];
  LOKA_VERIFY([NSGraphicsContext currentContext] == previous);
  for (int i = 0; i < 64; ++i)
    LOKA_VERIFY(std::abs(static_cast<int>([output bitmapData][i]) - static_cast<int>([source bitmapData][i])) <= 2);
  [pool drain];
}

void testMacImageViewPreservesNonBitmapImage()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  LokaImageViewCustomRepDelegate *delegate = [[[LokaImageViewCustomRepDelegate alloc] init] autorelease];
  NSCustomImageRep *custom = [[[NSCustomImageRep alloc] initWithDrawSelector:@selector(drawImage:)
                                                                    delegate:delegate] autorelease];
  LOKA_VERIFY(custom != nil);
  [custom setSize:NSMakeSize(2, 2)];
  NSImage *input = [[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease];
  [input addRepresentation:custom];
  NSView *view = imageView();
  [view setImage:input];
  LOKA_VERIFY(drawnImage(view) == input);

  // A bitmap first must not hide a later vector/custom representation.
  NSImage *mixed = [[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease];
  [mixed addRepresentation:bitmap(NSCalibratedRGBColorSpace)];
  [mixed addRepresentation:custom];
  [view setImage:mixed];
  LOKA_VERIFY(drawnImage(view) == mixed);
  [pool drain];
}

void testMacImageViewRetainedApplyRefreshesFit()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *parent = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)] autorelease];
  {
    MacScenePlatformController controller(parent, RailMetrics());
    MutableState<Image> source;
    ImageViewNode node(ImageView().image(&source).attr(ImageViewAttr().fit(IMAGE_FIT_CONTAIN)).props);
    NSView *view = installImageView(controller, node, parent);
    // A stale fitMode_ leaves drawRect using CONTAIN. KVC reads the private slot by its exact name.
    LOKA_VERIFY([[view valueForKey:@"fitMode_"] intValue] == IMAGE_FIT_CONTAIN);
    LOKA_VERIFY(ImageView().image(&source).attr(ImageViewAttr().fit(IMAGE_FIT_COVER)).applyPropsToNode(&node));
    LOKA_VERIFY([[view valueForKey:@"fitMode_"] intValue] == IMAGE_FIT_COVER);
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  [pool drain];
}

void testMacImageViewRetainedApplyFollowsNewImageState()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  NSView *parent = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)] autorelease];
  {
    MacScenePlatformController controller(parent, RailMetrics());
    NSImage *first = [[[NSImage alloc] initWithSize:NSMakeSize(2, 2)] autorelease];
    NSImage *second = [[[NSImage alloc] initWithSize:NSMakeSize(4, 4)] autorelease];
    [second addRepresentation:bitmap(NSCalibratedRGBColorSpace)];
    const Image firstImage = Image::FromNative(first, 2, 2, 0, 0);
    MutableState<Image> a(firstImage);
    MutableState<Image> b(Image::FromNative(second, 4, 4, 0, 0));
    ImageViewNode node(ImageView().image(&a).props);
    NSView *view = installImageView(controller, node, parent);
    LOKA_VERIFY(drawnImage(view) == first);
    LOKA_VERIFY(ImageView().image(&b).applyPropsToNode(&node));
    NSImage *converted = [[drawnImage(view) retain] autorelease];
    LOKA_VERIFY(converted != nil && converted != second && NSEqualSizes([converted size], [second size]));

    // A stale deferBind on A would reapply B and replace its converted bitmap.
    // These untracked states deliver deferred observers before set returns.
    a.set(Image::Empty());
    LOKA_VERIFY(drawnImage(view) == converted);
    b.set(firstImage);
    LOKA_VERIFY(drawnImage(view) == first);

    // Dropping B's subscription must also clear the image it last installed.
    LOKA_VERIFY(ImageView().applyPropsToNode(&node));
    LOKA_VERIFY(drawnImage(view) == nil);
    controller.onChange(0, NODE_DIRTY_NONE, false);
  }
  [pool drain];
}

void testMacImageViewUnsizedIntrinsicEmptyKeepsFollowingY()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  MutableState<Image> empty(Image::Empty());
  ImageViewProps props;
  props.attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
  verifyImageColumn(props, COLUMN_UNDECLARED_HEIGHT_REMAINING, 0, 0);
  verifyImageColumn(props.image(&empty), COLUMN_UNDECLARED_HEIGHT_REMAINING, 0, 0);
  verifyImageColumn(props, COLUMN_UNDECLARED_HEIGHT_NATURAL, 0, 0);
  [pool drain];
}

void testMacImageViewDeclaredAutoAndValidLayout()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  [NSApplication sharedApplication];
  MutableState<Image> empty(Image::Empty());
  ImageViewProps automatic;
  automatic.image(&empty).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_AUTO));
  verifyImageColumn(automatic, COLUMN_UNDECLARED_HEIGHT_REMAINING, kOfferedWidth, kOfferedHeight);
  verifyImageColumn(automatic, COLUMN_UNDECLARED_HEIGHT_NATURAL, kOfferedWidth, 160);

  ImageViewProps props;
  props.image(&empty).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
  verifyImageColumn(props.size(13, 17), COLUMN_UNDECLARED_HEIGHT_REMAINING, 13, 17);
  verifyImageColumn(props.size(13, 0), COLUMN_UNDECLARED_HEIGHT_REMAINING, 13, kOfferedHeight);
  verifyImageColumn(props.size(0, 17), COLUMN_UNDECLARED_HEIGHT_REMAINING, kOfferedWidth, 17);

  NSImage *native = [[[NSImage alloc] initWithSize:NSMakeSize(37, 19)] autorelease];
  MutableState<Image> picture(Image::FromNative(native, 37, 19, 0, 0));
  verifyImageColumn(props.size(0, 0).image(&picture), COLUMN_UNDECLARED_HEIGHT_REMAINING, 37, 19);
  [pool drain];
}
