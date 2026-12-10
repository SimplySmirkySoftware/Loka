#include <algorithm>
#include <cstdio>
#include <string>
#ifdef _MSC_VER
#include <stdlib.h>
#endif

#include "Win32PlatformContext.hpp"
#include "Win32ScenePlatformController.hpp"
#include "Win32Window.hpp"
#include "context/Win32ImageViewContext.hpp"
#include "platform/Win32String.hpp"
#include "app/core/AppComposition.hpp"
#include "app/doc/Image.hpp"
#include "app/doc/Pictures.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "platform/file/FileHandle.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/app/NativeResourceRetirementTestAccess.hpp"
#include "../picture-pack/modern/Pictures.hpp"
#include "../support/TestVerify.hpp"

namespace loka
{
  namespace dsl
  {
    namespace testing
    {
      class Win32ImageViewTestAccess
      {
      public:
        static HBITMAP drawnBitmap(HWND view)
        {
          const Win32ImageViewContext *context =
              reinterpret_cast<const Win32ImageViewContext *>(GetWindowLongPtrW(view, GWLP_USERDATA));
          LOKA_VERIFY(context && context->hwnd() == view);
          return static_cast<HBITMAP>(context->image_.nativeHandle());
        }
      };
    } // namespace testing
  } // namespace dsl
} // namespace loka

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

  class PackContext : public Win32PlatformContext
  {
  public:
    virtual bool openFile(const loka::file::File &item, loka::platform::file::FileHandle &out) const
    {
      LOKA_VERIFY(item.base() == loka::file::File::BASE_APPLICATION
                  && item.relativePath().equals(loka::core::String("PROBE.LRP")));
      LOKA_VERIFY(Win32PlatformContext::openFile(item, out));
      std::wstring path;
      LOKA_VERIFY(loka::win32::MaterializeWideString(out.displayPath, path));
      const std::wstring suffix = L"\\picture-pack-テスト\\PROBE.LRP";
      LOKA_VERIFY(path.size() >= suffix.size()
                  && path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0);
      const std::wstring dir = path.substr(0, path.find_last_of(L'\\') + 1);
      const DWORD decoy = GetFileAttributesW((dir + L"probe-b.png").c_str());
      LOKA_VERIFY(decoy != INVALID_FILE_ATTRIBUTES && !(decoy & FILE_ATTRIBUTE_DIRECTORY));
      LOKA_VERIFY(GetFileAttributesW((dir + L"Pictures\\probe-a.png").c_str()) == INVALID_FILE_ATTRIBUTES);
      return true;
    }
  };

  class PictureApp : public Win32App
  {
  public:
    explicit PictureApp(Config &config)
        : Win32App(&config, GetModuleHandleW(0), SW_SHOW)
    {
    }
    Win32Window *onlyWindow() const
    {
      LOKA_VERIFY(this->group_ && this->group_->getComponents().size() == 1);
      return this->group_->getComponents()[0]->asWindow()->asWin32Window();
    }
  };

  HBITMAP verifyPixels(HWND view, const char *samples)
  {
    HBITMAP bitmap = loka::dsl::testing::Win32ImageViewTestAccess::drawnBitmap(view);
    BITMAP dimensions = {};
    const int size = static_cast<int>(sizeof(dimensions));
    LOKA_VERIFY(bitmap && GetObjectW(bitmap, size, &dimensions) == size);
    LOKA_VERIFY(dimensions.bmWidth == 16 && dimensions.bmHeight == 8);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 16;
    info.bmiHeader.biHeight = -8; // Read rows from the top, as authored.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    RGBQUAD pixels[8][16];
    HDC dc = GetDC(view);
    LOKA_VERIFY(dc);
    const int rows = GetDIBits(dc, bitmap, 0, 8, pixels, &info, DIB_RGB_COLORS);
    ReleaseDC(view, dc);
    LOKA_VERIFY(rows == 8);
    for (int i = 0; i < 4; ++i)
    {
      const RGBQUAD &pixel = pixels[i / 2 ? 6 : 2][i % 2 ? 12 : 2];
      const int expected = samples[i] == 'B' ? 0 : 255;
      LOKA_VERIFY(pixel.rgbRed == expected && pixel.rgbGreen == expected && pixel.rgbBlue == expected);
    }
    return bitmap;
  }

  struct MountedView
  {
    HWND hwnd;
    RECT frame;
    bool operator<(const MountedView &other) const
    {
      return this->frame.top < other.frame.top;
    }
  };

  void verifyViews(HWND root, HBITMAP (&bitmaps)[2])
  {
    MountedView views[3];
    HWND child = 0;
    for (int i = 0; i < 3; ++i)
    {
      child = FindWindowExW(root, child, L"LOKA_IMAGE_VIEW", 0);
      views[i].hwnd = child;
      LOKA_VERIFY(child && GetWindowRect(child, &views[i].frame));
      MapWindowPoints(0, root, reinterpret_cast<POINT *>(&views[i].frame), 2);
    }
    LOKA_VERIFY(!FindWindowExW(root, child, L"LOKA_IMAGE_VIEW", 0));
    // The column defines document order; HWND enumeration follows Z order.
    std::sort(views, views + 3);
    bitmaps[0] = verifyPixels(views[0].hwnd, "BWWW");
    bitmaps[1] = verifyPixels(views[1].hwnd, "WBBW");
    LOKA_VERIFY(!loka::dsl::testing::Win32ImageViewTestAccess::drawnBitmap(views[2].hwnd));
    const loka::win32::Win32DisplayScale scale(loka::win32::Win32DisplayScale::forWindow(root).dpi(),
                                               loka::win32::DefaultRailMetrics());
    const int width = scale.intrinsicPixelsToLu(16);
    const int height = width * 8 / 16;
    const RECT first = scale.projectFrame(loka::core::Frame(0, 0, width, height)).r;
    const RECT second = scale.projectFrame(loka::core::Frame(0, height, 32, 16)).r;
    LOKA_VERIFY(EqualRect(&views[0].frame, &first) && EqualRect(&views[1].frame, &second));
    LOKA_VERIFY(views[2].frame.left == views[2].frame.right && views[2].frame.top == views[2].frame.bottom);
  }

  void verifyMountedPack()
  {
    PackContext platform;
    Config config(&platform);
    PictureApp app(config);
    app.App::run();
    loka::app::testing::AppTestAccess::completeTurn(app);
    Win32Window *window = app.onlyWindow();
    LOKA_VERIFY(config.pictures.isOpen() && window && window->pictureSource().pack() == &config.pictures);
    HWND root = window->hwnd();
    LOKA_VERIFY(root && IsWindow(root));
    HBITMAP bitmaps[2];
    verifyViews(root, bitmaps);
    typedef loka::app::testing::NativeResourceRetirementTestAccess Tickets;
    LOKA_VERIFY(Tickets::held(platform) == 2);
    window->sceneManager()->requestDetach();
    loka::app::testing::AppTestAccess::completeTurn(app);
    LOKA_VERIFY(!window->scene()->getAttachedState()->get() && window->scene()->liveNodeCount() == 0);
    LOKA_VERIFY(IsWindow(root) && !FindWindowExW(root, 0, L"LOKA_IMAGE_VIEW", 0));
    BITMAP dimensions;
    for (int i = 0; i < 2; ++i)
      LOKA_VERIFY(GetObjectW(bitmaps[i], static_cast<int>(sizeof(dimensions)), &dimensions) == 0);
    LOKA_VERIFY(Tickets::held(platform) == 0 && Tickets::queued(platform) == 0 && Tickets::inFlight(platform) == 0);
  }
} // namespace

int main()
{
#ifdef _MSC_VER
  // Same noninteractive failure behavior as the Win32 console test runner.
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
  verifyMountedPack();
  std::puts("picture-pack PASS");
  return 0;
}
