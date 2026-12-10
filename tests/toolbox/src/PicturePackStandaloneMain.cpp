#include <cstring>
#include "StandaloneFlowRunner.hpp"
#include "ToolboxPortScope.hpp"
#include "ToolboxWindow.hpp"
#include "../picture-pack/Pictures.hpp"
#include "app/RectSurface.hpp"
#include "app/core/AppConfigurable.hpp"
#include "app/doc/Image.hpp"
#include "app/doc/Pictures.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "context/ToolboxImageViewContext.hpp"
#include "core/io/File.hpp"
#include "platform/file/AppLocation.hpp"
#include "platform/file/FileIO.hpp"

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
      RectSurfaceModel ground;
      ground.rectCount = 1;
      ground.rects[0] = RectSprite(0, 0, 100, 64);
      this->state(this->ground_, ground);
    }

    virtual void composeNode(NodeComposition &composition)
    {
      // A fixed-height Box advances the column by one row. Its default unclipped
      // child paints the next 63 rows black before the document paints over them.
      composition.declare(Column().gap(0)
                          << (Box().height(1) << RectSurface(this->ground_.state()).size(100, 64))
                          << (Column().gap(4) << doc::Image("Pictures/probe-a.png", "First")
                                              << doc::Image("probe-b.png", "Second", doc::ImageSize(32, 16))
                                              << doc::Image("Pictures/absent.png", "Absent")));
    }

  private:
    NodeState<RectSurfaceModel> ground_;
  };

  Node *FirstChild(Node *node)
  {
    INestable *parent = node ? node->asNestable() : 0;
    return parent ? parent->childrenHead() : 0;
  }

  class PictureScene : public Scene
  {
  public:
    PictureScene()
        : Scene(Boundary<Page>())
    {
    }
    Node *firstBlock() const
    {
      Node *ground = FirstChild(FirstChild(this->rootNode_));
      return FirstChild(ground ? ground->nextInComposition : 0);
    }
  };

  char Pixel(const Rect &rect, short x, short y)
  {
    return GetPixel(rect.left + x, rect.top + y) ? 'B' : 'W';
  }

  bool CheckBlock(std::FILE *log, Node *block, unsigned index)
  {
    Node *leaf = FirstChild(block);
    if (!block || block->propsTypeId() != doc::ImageProps::staticTypeId() || !leaf || !leaf->asImageViewNode()
        || !leaf->getContext())
    {
      std::fprintf(log, "block=%u missing-projection\r", index);
      return false;
    }
    const Rect rect = static_cast<ToolboxImageViewContext *>(leaf->getContext())->rect();
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    std::fprintf(log, "block=%u extent=%dx%d\r", index, width, height);
    if (index == 2)
      return width == 0 && height == 0;
    const short scale = index == 0 ? 1 : 2;
    if (width != 16 * scale || height != 8 * scale)
      return false;
    const char samples[] = {Pixel(rect, 2 * scale, 2 * scale),
                            Pixel(rect, 12 * scale, 2 * scale),
                            Pixel(rect, 2 * scale, 6 * scale),
                            Pixel(rect, 12 * scale, 6 * scale),
                            0};
    std::fprintf(log, "block=%u pixels=%s\r", index, samples);
    if (index == 0)
      return std::strcmp(samples, "BWWW") == 0;
    const char outside = Pixel(rect, width + 2, 2);
    std::fprintf(log, "outside=%c\r", outside);
    return std::strcmp(samples, "WBBW") == 0 && outside == 'B';
  }

  class ProbeConfig : public AppConfigurable
  {
  public:
    explicit ProbeConfig(PlatformContext *context)
        : AppConfigurable(context),
          pictures_(Pictures::Catalog, "PROBE.LRP"),
          log_(0),
          app_(0),
          phase_(FIRST_IDLE)
    {
      if (loka::platform::file::ResolveApplicationSidecar(
              loka::file::File::Application() << loka::file::File("LOG.TXT"), this->file_))
        this->log_ = loka::platform::file::OpenWriteTruncate(this->file_);
    }
    ~ProbeConfig()
    {
      if (this->log_)
        std::fclose(this->log_);
    }
    int exitCode() const
    {
      return this->log_ && (this->phase_ == PASSED || (this->phase_ == FIRST_IDLE && !this->app_)) ? 0 : 1;
    }
    void setApp(App *app)
    {
      this->app_ = app;
    }

    virtual void compose(AppComposition &composition)
    {
      composition << doc::Pictures(this->pictures_);
      composition << WindowDefinition<WindowProps>(WindowProps()
                                                       .title("Picture pack")
                                                       .size(160, 100)
                                                       .visible(true)
                                                       .scene(new PictureScene())
                                                       .idlePolicy(IdlePolicy::everyTick())
                                                       .onIdle(&ProbeConfig::OnIdle, this));
    }

  private:
    enum Phase
    {
      FIRST_IDLE,
      READ_FRAME,
      DETACH_AFTER_PASS,
      DETACH_AFTER_FAILURE,
      PASSED,
      FAILED
    };
    doc::PicturePack pictures_;
    loka::platform::file::FileHandle file_;
    std::FILE *log_;
    App *app_;
    Phase phase_;

    static void OnIdle(Window *window, double, void *data)
    {
      static_cast<ProbeConfig *>(data)->observe(*window);
    }
    void observe(Window &window)
    {
      PictureScene *scene = static_cast<PictureScene *>(window.scene());
      switch (this->phase_)
      {
      case FIRST_IDLE:
        // Foreground idle precedes presentation. Cross its normal flush before sampling.
        this->phase_ = READ_FRAME;
        return;
      case READ_FRAME:
      {
        ToolboxWindow *native = window.asToolboxWindow();
        const bool open = this->pictures_.isOpen();
        bool passed = open && window.pictureSource().pack() == &this->pictures_;
        std::fprintf(this->log_, "pack_open=%d\r", open ? 1 : 0);
        if (scene && native && native->window())
        {
          ToolboxPortScope port(native->window());
          Node *block = scene->firstBlock();
          for (unsigned i = 0; i < 3; ++i)
          {
            passed = CheckBlock(this->log_, block, i) && passed;
            block = block ? block->nextInComposition : 0;
          }
          passed = passed && !block;
        }
        else
          passed = false;
        passed = loka::platform::file::FlushWrite(this->log_, this->file_) && passed;
        this->phase_ = passed ? DETACH_AFTER_PASS : DETACH_AFTER_FAILURE;
        window.sceneManager()->requestDetach();
        return;
      }
      case DETACH_AFTER_PASS:
      case DETACH_AFTER_FAILURE:
      {
        const bool detached = scene && !scene->getAttachedState()->get() && scene->liveNodeCount() == 0;
        const bool passed = this->phase_ == DETACH_AFTER_PASS && detached;
        std::fprintf(this->log_, "detached=%d\rpicture-pack %s\r", detached ? 1 : 0, passed ? "PASS" : "FAIL");
        this->phase_ = loka::platform::file::FlushWrite(this->log_, this->file_) && !std::ferror(this->log_) && passed
                           ? PASSED
                           : FAILED;
        this->app_->quit();
        return;
      }
      case PASSED:
      case FAILED:
        return;
      }
    }
  };
} // namespace

int main(int, char **)
{
  return loka::standalone_tests::RunStandaloneFlowWithConfig<ProbeConfig>(0, 0);
}
