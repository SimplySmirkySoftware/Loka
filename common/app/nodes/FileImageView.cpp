#include "app/nodes/ImageView.hpp"

#include "app/FileImageSource.hpp"
#include "app/ImageProjection.hpp"
#include "platform/file/AppLocation.hpp"

namespace loka
{
  namespace app
  {
    file::File detail::PortableImageFile(const core::String &path)
    {
      std::string text;
      std::size_t split;
      if (!platform::CollectUtf8(path, text) || !platform::file::SplitApplicationRelative(text, '/', split))
        return file::File::Refused();
      const file::File base = file::File::Application();
      if (split == std::string::npos)
        return base << file::File(path);
      const core::String folder = core::String::Utf8(text.data(), split);
      const std::size_t start = split + 1;
      const core::String name = core::String::Utf8(text.data() + start, text.size() - start);
      if (folder.empty() || name.empty())
        return file::File::Refused();
      return base << file::File(folder) << file::File(name);
    }

    detail::FileImageDefinition ImageViewDefinition::file(const char *path) const
    {
      return this->file(core::String::Literal(path));
    }

    detail::FileImageDefinition ImageViewDefinition::file(const core::String &path) const
    {
      return this->file(detail::PortableImageFile(path));
    }

    detail::FileImageDefinition ImageViewDefinition::file(const file::File &source) const
    {
      assert(!this->props.image_ && "ImageView.file() requires an unset image State");
      return detail::FileImageDefinition(FileImageViewProps(source, this->props), *this);
    }

    detail::FileImageWithAttr ImageViewDefinitionWithAttr::file(const char *path) const
    {
      return this->file(core::String::Literal(path));
    }

    detail::FileImageWithAttr ImageViewDefinitionWithAttr::file(const core::String &path) const
    {
      return this->file(detail::PortableImageFile(path));
    }

    detail::FileImageWithAttr ImageViewDefinitionWithAttr::file(const file::File &source) const
    {
      assert(!this->props.image_ && "ImageView.file() requires an unset image State");
      return detail::FileImageWithAttr(FileImageViewProps(source, this->props), *this);
    }

    bool FileImageViewProps::operator<(const scene::PropsBase &rhs) const
    {
      if (rhs.propsTypeId() != this->propsTypeId())
        return false;
      const FileImageViewProps &other = static_cast<const FileImageViewProps &>(rhs);
      const int order = this->file.compare(other.file);
      if (order)
        return order < 0;
      if (this->width != other.width)
        return this->width < other.width;
      if (this->height != other.height)
        return this->height < other.height;
      if (this->hasAttr != other.hasAttr)
        return this->hasAttr < other.hasAttr;
      return this->attr < other.attr;
    }

    FileImageViewNode::FileImageViewNode(const FileImageViewProps &p)
        : scene::ComponentNodeWithProps<FileImageViewProps>(p)
    {
      this->state(this->image_, core::resource::Image::Empty());
    }

    ImageViewDefinition FileImageViewNode::leaf() const
    {
      ImageViewProps p;
      p.image(this->image_.state()).size(this->props.width, this->props.height);
      if (this->props.hasAttr)
        p.attr(this->props.attr);
      return ImageViewDefinition(p);
    }

    void FileImageViewNode::composeChildren(scene::NodeComposition &composition)
    {
      if (this->image_.isValid())
        composition.declare(this->leaf());
    }

    bool FileImageViewNode::readImage(PlatformContext *context, Window &, core::resource::Image &out) const
    {
      return LoadFileImage(context, this->props.file, out);
    }

    void FileImageViewNode::attachNode(scene::NodeComposition &)
    {
      Projection::attach(*this);
    }

    bool FileImageViewNode::apply(const FileImageViewProps &incoming)
    {
      const bool changed = this->props.file != incoming.file;
      this->props = incoming;
      Projection::apply(*this, changed);
      return true;
    }

    void FileImageViewNode::detachNode(scene::NodeComposition &composition)
    {
      Projection::drop(*this);
      scene::ComponentNode::detachNode(composition);
    }

    void FileImageViewNode::onLifecycleFactChanged(scene::NodeLifecycleFact, scene::NodeLifecycleFact next)
    {
      Projection::lifecycleChanged(*this, next);
    }
  } // namespace app
} // namespace loka
