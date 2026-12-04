#ifndef LOKA_WEB_IMAGE_FIXTURE_HPP
#define LOKA_WEB_IMAGE_FIXTURE_HPP
#include "WebFixture.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/core/Window.hpp"
#include "core/resource/Blob.hpp"
namespace webtest
{
  class PictureFixture;
  inline PictureFixture *&pictureFixture()
  {
    static PictureFixture *fixture = 0;
    return fixture;
  }
  /** Browser fixture with two independent states sharing their initial 3 x 2 red PNG. */
  class PictureFixture : public loka::app::scene::BoundaryNodeFor<PictureFixture>
  {
    typedef loka::core::resource::Image Image;
    loka::app::scene::NodeState<Image> first_, second_;
    loka::app::scene::NodeState<bool> mounted_, shown_;

  public:
    explicit PictureFixture(const loka::app::scene::BoundaryPropsFor<PictureFixture> &props)
        : loka::app::scene::BoundaryNodeFor<PictureFixture>(props)
    {
      pictureFixture() = this;
      this->state(this->first_, Image());
      this->state(this->second_, Image());
      this->state(this->shown_, true);
      this->state(this->mounted_, true);
    }
    ~PictureFixture()
    {
      pictureFixture() = 0;
    }
    virtual void composeNode(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      const ImageViewAttr intrinsic = ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC);
      c.declare(
          VStack().gap(0) << ImageView().image(this->first_.state()).attr(intrinsic)
                          << (Show(*this->mounted_.state()).destroyOnDetach()
                              << (Show(*this->shown_.state()) << ImageView().image(this->second_.state()).size(30, 20)))
                          << Text("after"));
    }
    /** Cost: each driver action changes only fixture-owned states, decoding at most once. */
    bool command(int action)
    {
      if (action == 2)
        this->first_.set(Image());
      else if (action == 3 || action == 4)
        this->shown_.set(action == 4);
      else if (action == 5)
      {
        this->second_.set(Image());
        this->mounted_.set(false);
      }
      else
      {
        static const unsigned char red[] = {137, 80,  78, 71, 13, 10,  26, 10, 0,  0,   0,  13,  73,  72,  68,
                                            82,  0,   0,  0,  3,  0,   0,  0,  2,  8,   2,  0,   0,   0,   18,
                                            22,  241, 77, 0,  0,  0,   16, 73, 68, 65,  84, 120, 156, 99,  248,
                                            207, 192, 0,  65, 12, 112, 22, 0,  65, 210, 5,  251, 135, 240, 185,
                                            72,  0,   0,  0,  0,  73,  69, 78, 68, 174, 66, 96,  130};
        // 16 x 8 grayscale JPEG, black left half, white right half. EXIF orientation 6
        // would put the white half below the black half if the decoder rotated it.
        static const unsigned char rotated[] = {
            255, 216, 255, 224, 0,   16,  74,  70,  73, 70, 0,  1,  1,   0,   0,  1,   0,   1,   0,   0,   255, 225,
            0,   34,  69,  120, 105, 102, 0,   0,   77, 77, 0,  42, 0,   0,   0,  8,   0,   1,   1,   18,  0,   3,
            0,   0,   0,   1,   0,   6,   0,   0,   0,  0,  0,  0,  255, 219, 0,  67,  0,   2,   1,   1,   1,   1,
            1,   2,   1,   1,   1,   2,   2,   2,   2,  2,  4,  3,  2,   2,   2,  2,   5,   4,   4,   3,   4,   6,
            5,   6,   6,   6,   5,   6,   6,   6,   7,  9,  8,  6,  7,   9,   7,  6,   6,   8,   11,  8,   9,   10,
            10,  10,  10,  10,  6,   8,   11,  12,  11, 10, 12, 9,  10,  10,  10, 255, 192, 0,   11,  8,   0,   8,
            0,   16,  1,   1,   17,  0,   255, 196, 0,  20, 0,  1,  0,   0,   0,  0,   0,   0,   0,   0,   0,   0,
            0,   0,   0,   0,   0,   10,  255, 196, 0,  20, 16, 1,  0,   0,   0,  0,   0,   0,   0,   0,   0,   0,
            0,   0,   0,   0,   0,   0,   255, 218, 0,  8,  1,  1,  0,   0,   63, 0,   63,  231, 248, 255, 217};
        const unsigned char *source = action == 7 ? rotated : red;
        const size_t length = action == 7 ? sizeof(rotated) : sizeof(red);
        loka::core::resource::Blob bytes = loka::core::resource::Blob::Create();
        if (!bytes.tryAssign(source, length))
          return false;
        bytes.sealBytes();
        Image next;
        if (!this->attachedContext()->window()->context()->createImageFromBlob(
                bytes, 0, action == 1 ? 33 : length, next))
          return false;
        this->first_.set(next);
        if (action == 0)
          this->second_.set(next);
      }
      return true;
    }
  };
  class PictureConfig : public AppConfigurable
  {
  public:
    explicit PictureConfig(PlatformContext *platform)
        : AppConfigurable(platform)
    {
    }
    virtual void compose(AppComposition &c)
    {
      c << WindowDef(WindowProps().contentMargin(0).size(100, 80).scene(loka::app::scene::Boundary<PictureFixture>()));
    }
  };
} // namespace webtest
#endif
