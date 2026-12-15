#include "WebPreviewEntry.hpp"
#include "WebPlatformContext.hpp"
#include "WebSession.hpp"
#include "app/TextDocumentFile.hpp"
#include "app/doc/Image.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/controls/Button.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "platform/file/FileIO.hpp"
#include "platform/file/FileLocatorAccess.hpp"
#include <emscripten.h>
#include <unistd.h>
#include <cstring>

namespace
{
  using namespace loka::app;
  const ImageViewAttr intrinsic = ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC);

  class Pictures : public scene::BoundaryNodeFor<Pictures>
  {
  public:
    explicit Pictures(const scene::BoundaryPropsFor<Pictures> &props)
        : scene::BoundaryNodeFor<Pictures>(props)
    {
    }
    virtual void declareBindings(scene::BindingToken &token)
    {
      token.action(this->load_, this, &Pictures::load);
      token.action(this->miss_, this, &Pictures::miss);
    }
    virtual void composeNode(scene::NodeComposition &composition)
    {
      composition.declare(
          VStack() << ImageView().attr(intrinsic).file("pixel.png") << ImageView().attr(intrinsic).file("Dir/pixel.png")
                   << ImageView().attr(intrinsic).file("missing.png") << ImageView().attr(intrinsic).file("preview.png")
                   << Button("Load nested picture", &this->load_)
                   << Button("Load missing picture", &this->miss_)
                   // No pack is registered here, so a document image reads the embedded files.
                   << doc::Image("pixel.png", "natural") << doc::Image("Dir/pixel.png", "sized", doc::ImageSize(10, 8))
                   << doc::Image("missing.png", "missing"));
    }

  private:
    void replace(const char *path)
    {
      scene::Node *first = this->childrenHead()->asNestable()->childrenHead();
      ImageView().attr(intrinsic).file(path).applyPropsToNode(first);
    }
    void load()
    {
      this->replace("Dir/pixel.png");
    }
    void miss()
    {
      this->replace("missing.png");
    }
    loka::core::EmitterState load_, miss_;
  };
} // namespace

WindowProps loka::web::PreviewWindow(PlatformContext *)
{
  return WindowProps().scene(loka::app::scene::Boundary<Pictures>());
}

// Runs against each shipping module's MEMFS, independently of browser layout.
extern "C" EMSCRIPTEN_KEEPALIVE int fixture_packaged_text()
{
  using namespace loka::app;
  using loka::file::File;
  WebSession session;
  WebPlatformContext platform(session);
  const File original = File::Application() << File("sample.txt");
  const File missing = File::Application() << File("new.txt");
  TextReplacement text;
  const char expected[] = "original bytes\n";
  for (int pass = 0; pass < 2; ++pass)
  {
    if (ReadTextReplacement(platform, original, TextPlacement::Start(), text) != TEXT_DOCUMENT_OK
        || text.bytes().size() != sizeof(expected) - 1
        || std::memcmp(text.bytes().data(), expected, sizeof(expected) - 1))
      return 1;
    if (ReadTextReplacement(platform, missing, TextPlacement::Start(), text) != TEXT_DOCUMENT_READ_FAILED)
      return 2;
    if (pass == 0)
    {
      TextBuffer empty;
      if (WriteTextDocument(&platform, original, empty) != TEXT_DOCUMENT_OPEN_FAILED)
        return 3;
      if (WriteTextDocument(&platform, missing, empty) != TEXT_DOCUMENT_OPEN_FAILED)
        return 4;
    }
  }
  using namespace loka::platform::file;
  FileHandle handle;
  // The displayed path exists in this module, but a captured identity cannot reopen it.
  File located;
  if (!FileLocatorAccess::capture(loka::core::String::Literal("/app/sample.txt"), File::KIND_FILE, "x", 1, located)
      || platform.openFile(located, handle)
      || ReadTextReplacement(platform, located, TextPlacement::Start(), text) != TEXT_DOCUMENT_READ_FAILED)
    return 8;
  // Guard the destination, including a new sibling through a directory alias.
  handle.displayPath = loka::core::String::Literal("/application-scratch");
  std::FILE *outside = OpenWriteTruncate(handle);
  if (!outside || std::fclose(outside) != 0 || std::remove("/application-scratch") != 0)
    return 5;
  if (symlink("/app", "/tmp/package-alias") != 0)
    return 6;
  handle.displayPath = loka::core::String::Literal("/tmp/package-alias/new.txt");
  std::FILE *alias = OpenWriteTruncate(handle);
  if (alias)
    std::fclose(alias);
  if (unlink("/tmp/package-alias") != 0 || alias)
    return 7;

  return 0;
}
