#ifndef LOKA_APP_DOC_IMAGE_HPP
#define LOKA_APP_DOC_IMAGE_HPP

#include "app/doc/BlockReader.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/style/AttributedTextRead.hpp"

namespace loka
{
  namespace app
  {
    namespace doc
    {
      class ImageNode;

      /** A pair of authored dimensions in CSS pixels. */
      class ImageSize
      {
        unsigned width_;
        unsigned height_;

      public:
        ImageSize(unsigned width, unsigned height)
            : width_(width),
              height_(height)
        {
        }
        unsigned width() const
        {
          return this->width_;
        }
        unsigned height() const
        {
          return this->height_;
        }
        bool operator<(const ImageSize &other) const
        {
          return this->width_ == other.width_ ? this->height_ < other.height_ : this->width_ < other.width_;
        }
      };

      namespace detail
      {
        /** Owns the optional pair, including authored dimensions an export may refuse. */
        class AuthoredImageSize
        {
          ImageSize size_;
          bool present_;

        public:
          AuthoredImageSize()
              : size_(0, 0),
                present_(false)
          {
          }
          explicit AuthoredImageSize(const ImageSize &size)
              : size_(size),
                present_(true)
          {
          }
          const ImageSize *get() const
          {
            return this->present_ ? &this->size_ : 0;
          }
          bool operator<(const AuthoredImageSize &other) const
          {
            if (this->present_ != other.present_)
              return !this->present_;
            return this->present_ && this->size_ < other.size_;
          }
        };
      } // namespace detail

      /** An authored image source and its alternative text. */
      struct ImageProps : scene::NodePropsBase<ImageProps>
      {
        typedef ImageNode NodeType;
        struct TypeTag
        {
        };
        core::String source;
        core::String alt;
        detail::AuthoredImageSize size;

        ImageProps() {}
        ImageProps(const core::String &source, const core::String &alt)
            : source(source),
              alt(alt)
        {
        }
        ImageProps(const core::String &source, const core::String &alt, const ImageSize &size)
            : source(source),
              alt(alt),
              size(size)
        {
        }
        int compareSource(const ImageProps &other) const
        {
          return style_internal::CompareLinkTargets(LinkTarget(this->source), LinkTarget(other.source));
        }
        /** Cost: retained reconciliation compares source, label and dimensions until a difference. */
        bool operator<(const scene::PropsBase &rhs) const
        {
          if (rhs.propsTypeId() != this->propsTypeId())
            return false;
          const ImageProps &other = static_cast<const ImageProps &>(rhs);
          const int order = this->compareSource(other);
          if (order)
            return order < 0;
          const int label = style_internal::CompareLinkTargets(LinkTarget(this->alt), LinkTarget(other.alt));
          return label ? label < 0 : this->size < other.size;
        }
      };

      /** A document image owns its screen state and exposes its authored props to exporters. */
      class ImageNode : public BlockNode<ImageProps>
      {
      public:
        explicit ImageNode(const ImageProps &props)
            : BlockNode<ImageProps>(props)
        {
          this->state(this->image_, core::resource::Image::Empty());
        }
        bool apply(const ImageProps &incoming);

      private:
        typedef app::detail::ImageProjection<ImageNode> Projection;
        friend struct app::detail::ImageProjection<ImageNode>;
        scene::NodeState<core::resource::Image> image_;
        ImageViewDefinitionWithAttr leaf() const;
        bool readImage(PlatformContext *context, Window &window, core::resource::Image &out) const;

      protected:
        virtual void composeChildren(scene::NodeComposition &composition);
        virtual void attachNode(scene::NodeComposition &composition);
        virtual void detachNode(scene::NodeComposition &composition);
        virtual void onLifecycleFactChanged(scene::NodeLifecycleFact previous, scene::NodeLifecycleFact next);
      };
    } // namespace doc
    namespace scene
    {
      /** Cost: each retained apply projects one image view and stores the authored props. */
      template <> struct NodePropsApplier<doc::ImageNode, doc::ImageProps>
      {
        static bool apply(doc::ImageNode *node, const doc::ImageProps &props)
        {
          return node->apply(props);
        }
      };
    } // namespace scene
    namespace doc
    {
      typedef scene::NodeDefinition<ImageProps, ImageNode> ImageDefinition;

      /** Authors a block image. Pass empty alternative text for a decorative image. */
      inline ImageDefinition Image(const core::String &source, const core::String &alt)
      {
        return scene::Component(ImageProps(source, alt));
      }

      /** Cost: constructs two strings per literal declaration. */
      inline ImageDefinition Image(const char *source, const char *alt)
      {
        return Image(core::String(source), core::String(alt));
      }
      /** Authors a block image with both export dimensions. */
      inline ImageDefinition Image(const core::String &source, const core::String &alt, const ImageSize &size)
      {
        return scene::Component(ImageProps(source, alt, size));
      }
      inline ImageDefinition Image(const char *source, const char *alt, const ImageSize &size)
      {
        return Image(core::String(source), core::String(alt), size);
      }
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
