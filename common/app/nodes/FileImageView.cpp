#include "app/nodes/ImageView.hpp"

#include "app/FileImageSource.hpp"
#include "app/core/Window.hpp"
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

    void FileImageViewNode::projectLeaf()
    {
      if (scene::Node *child = this->childrenHead())
        this->leaf().applyPropsToNode(child);
    }

    void FileImageViewNode::load()
    {
      if (!this->image_.isValid() || this->lifecycleFact() != scene::NODE_FACT_ATTACHED || !this->attachedContext())
        return;
      PlatformContext *context = this->attachedContext()->window()->context();
      if (!context)
        return;
      core::resource::Blob bytes;
      core::resource::Image next;
      if (ReadFileImageBlob(context, this->props.file, bytes) == platform::file::READ_OK
          && DecodeFileImageBlob(context, bytes, next))
        this->image_.set(next);
    }

    void FileImageViewNode::attachNode(scene::NodeComposition &)
    {
      if (this->image_.isValid() && !this->image_.get().isValid())
        this->load();
      this->projectLeaf();
    }

    bool FileImageViewNode::apply(const FileImageViewProps &incoming)
    {
      const bool changed = this->props.file != incoming.file;
      this->props = incoming;
      if (changed)
        this->load();
      if (this->lifecycleFact() == scene::NODE_FACT_ATTACHED)
        this->projectLeaf();
      return true;
    }

    void FileImageViewNode::drop()
    {
      if (this->image_.isValid() && this->image_.get().isValid())
        this->image_.set(core::resource::Image::Empty());
    }

    void FileImageViewNode::detachNode(scene::NodeComposition &composition)
    {
      this->drop();
      scene::ComponentNode::detachNode(composition);
    }

    void FileImageViewNode::onLifecycleFactChanged(scene::NodeLifecycleFact, scene::NodeLifecycleFact next)
    {
      if (next != scene::NODE_FACT_ATTACHED)
        this->drop();
    }
  } // namespace app
} // namespace loka
