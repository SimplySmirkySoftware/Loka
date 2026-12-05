#include "app/doc/Image.hpp"

#include "app/FileImageSource.hpp"
#include "app/ImageProjection.hpp"

namespace loka
{
  namespace app
  {
    namespace doc
    {
      ImageViewDefinitionWithAttr ImageNode::leaf() const
      {
        ImageViewDefinitionWithAttr image =
            ImageView().image(this->image_.state()).attr(ImageViewAttr().sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC));
        const ImageSize *size = this->props.size.get();
        if (size && size->width() > 0 && size->width() <= 32767 && size->height() > 0 && size->height() <= 32767)
          image.size(static_cast<int>(size->width()), static_cast<int>(size->height()));
        return image;
      }

      bool ImageNode::readImage(PlatformContext *context, Window &window, core::resource::Image &out) const
      {
        const PictureSource &source = window.pictureSource();
        if (source.pack())
          return source.load(this->props.source, context, out);
        return LoadFileImage(context, app::detail::PortableImageFile(this->props.source), out);
      }

      void ImageNode::composeChildren(scene::NodeComposition &composition)
      {
        if (this->image_.isValid())
          composition.declare(this->leaf());
      }

      bool ImageNode::apply(const ImageProps &incoming)
      {
        const bool changed = this->props.compareSource(incoming) != 0;
        this->props = incoming;
        Projection::apply(*this, changed);
        return true;
      }

      void ImageNode::attachNode(scene::NodeComposition &)
      {
        Projection::attach(*this);
      }

      void ImageNode::detachNode(scene::NodeComposition &composition)
      {
        Projection::drop(*this);
        scene::ComponentNode::detachNode(composition);
      }

      void ImageNode::onLifecycleFactChanged(scene::NodeLifecycleFact, scene::NodeLifecycleFact next)
      {
        Projection::lifecycleChanged(*this, next);
      }
    } // namespace doc
  } // namespace app
} // namespace loka
