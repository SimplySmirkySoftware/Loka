#ifndef LOKA_APP_NODES_NESTABLE_CANVAS_HPP
#define LOKA_APP_NODES_NESTABLE_CANVAS_HPP

#include "app/nodes/nestable/RowColumn.hpp"
#include "core/Frame.hpp"
#include "app/layout/LazySlice.hpp"
#include "app/scene/Scene.hpp"
#include "app/layout/LazyLayout.hpp"

namespace loka
{
  namespace app
  {

    struct CanvasTypeTag
    {
    };
    class CanvasNode;
    namespace layout
    {
      class CanvasPlatformLayoutHandler;
    }

    /** Fixed cells in declaration order. Only viewport is live and borrowed;
        its owner must outlive this node. COLUMN wraps columns, ROW wraps rows. */
    struct CanvasProps : public scene::NodePropsBase<CanvasProps>
    {
      typedef CanvasTypeTag TypeTag;
      typedef CanvasNode NodeType;
      StackAxis axis;
      short cellWidth;
      short cellHeight;
      unsigned short wrap;
      loka::core::State<loka::core::Frame> *viewport;

      CanvasProps(short width = 1, short height = 1, loka::core::State<loka::core::Frame> *view = 0)
          : axis(STACK_AXIS_COLUMN),
            cellWidth(width),
            cellHeight(height),
            wrap(1),
            viewport(view)
      {
      }

      /** Geometry is a completed value; viewport remains a separate live borrow. */
      layout::LazyLayout layout(unsigned itemCount = 0) const
      {
        return layout::FixedGrid(this->cellWidth, this->cellHeight, this->wrap, itemCount, this->axis, 0);
      }

      bool operator<(const scene::PropsBase &rhs) const
      {
        if (rhs.propsTypeId() != this->propsTypeId())
          return false;
        const CanvasProps &other = static_cast<const CanvasProps &>(rhs);
        if (this->axis != other.axis)
          return this->axis < other.axis;
        if (this->cellWidth != other.cellWidth)
          return this->cellWidth < other.cellWidth;
        if (this->cellHeight != other.cellHeight)
          return this->cellHeight < other.cellHeight;
        if (this->wrap != other.wrap)
          return this->wrap < other.wrap;
        return this->viewport < other.viewport;
      }
    };

    /** Outcome of the latest layout attempt; refusals apply in every build. */
    enum CanvasLayoutStatus
    {
      CANVAS_LAYOUT_READY,
      CANVAS_LAYOUT_INVALID_INPUT,
      CANVAS_LAYOUT_INT_RANGE_REFUSED,
      CANVAS_LAYOUT_SHORT_RANGE_REFUSED
    };

    /** Completed projection input. A resident window places every admitted child;
        an ordinary Canvas clips candidates using its conservative far edge. */
    struct CanvasPlacement
    {
      enum Traversal
      {
        CLIP_CELLS,
        PLACE_RESIDENTS,
        PLACE_VARIABLE_RESIDENTS
      };
      layout::LazyLayout policy;
      loka::core::Frame viewport;
      layout::LazyExtent extent;
      unsigned firstIndex;
      Traversal traversal;
    };

    /** Synchronous loan of one generation's completed ends and placement scalars.
        Only the outer guard closes the slot and discharges nested layout work. */
    class ResidentPass
    {
      friend class layout::CanvasPlatformLayoutHandler;
      ResidentPass()
          : slice_(0),
            base_(0),
            width_(0),
            height_(0),
            status_(CANVAS_LAYOUT_INVALID_INPUT),
            slot_(0),
            scene_(0),
            owed_(false)
      {
      }
      ~ResidentPass()
      {
        if (this->slot_)
        {
          *this->slot_ = 0;
          if (this->owed_ && this->scene_)
            this->scene_->requestLayoutAfterRun();
        }
      }
      CanvasLayoutStatus status() const
      {
        return this->status_;
      }
      int extentWidth() const
      {
        return this->width_;
      }
      int extentHeight() const
      {
        return this->height_;
      }
      bool frame(unsigned local, core::Frame &out) const
      {
        return this->slice_ && this->slice_->frame(local, this->base_, this->width_, out);
      }

    public:
      const ResidentPass &borrow()
      {
        this->owed_ = true;
        return *this;
      }
      void open(ResidentPass *&slot,
                scene::Scene *scene,
                const layout::LazySlice &slice,
                int base,
                const CanvasPlacement &placement,
                unsigned count)
      {
        this->slice_ = &slice;
        this->base_ = base;
        this->width_ = placement.viewport.width;
        this->height_ = placement.extent.frame.height;
        int terminal = 0;
        if (slice.offset(count, terminal))
          this->status_ = base > INT_MAX - terminal ? CANVAS_LAYOUT_INT_RANGE_REFUSED : CANVAS_LAYOUT_READY;
        this->scene_ = scene;
        this->slot_ = &slot;
        slot = this;
      }

    private:
      ResidentPass(const ResidentPass &);
      ResidentPass &operator=(const ResidentPass &);
      static void *operator new(size_t);
      static void *operator new[](size_t);
      const layout::LazySlice *slice_;
      int base_, width_, height_;
      CanvasLayoutStatus status_;
      ResidentPass **slot_;
      scene::Scene *scene_;
      bool owed_;
    };

    class CanvasNode : public scene::NestableNode
    {
    public:
      typedef CanvasTypeTag TypeTag;
      CanvasProps props;
      explicit CanvasNode(const CanvasProps &p)
          : props(p),
            layoutStatus_(CANVAS_LAYOUT_READY)
      {
      }
      virtual scene::NodeKind kind() const
      {
        return scene::NODE_KIND_CANVAS;
      }
      virtual const void *nodeTypeKey() const
      {
        return scene::NodeTypeToken<CanvasNode>();
      }
      virtual CanvasNode *asCanvasNode()
      {
        return this;
      }
      virtual void declareDirtySources(scene::DirtySourceRegistrar &registrar)
      {
        registrar.markDirtyOnChange(this->props.viewport, scene::NODE_DIRTY_LAYOUT);
      }
      /** Full content and child coordinates are independent of resident count. */
      virtual CanvasPlacement placement() const
      {
        const layout::LazyLayout policy = this->props.layout();
        CanvasPlacement result = {policy,
                                  this->props.viewport ? this->props.viewport->get() : loka::core::Frame(),
                                  policy.extent(this->childrenCount()),
                                  0,
                                  CanvasPlacement::CLIP_CELLS};
        if (!this->props.viewport)
          result.extent.status = layout::LAZY_EXTENT_INVALID_INPUT;
        return result;
      }

    private:
      friend class layout::CanvasPlatformLayoutHandler;
      virtual const ResidentPass &prepareResidents(const CanvasPlacement &, ResidentPass &pass)
      {
        return pass;
      }

    public:
      CanvasLayoutStatus layoutStatus() const
      {
        return this->layoutStatus_;
      }
      /** Fixed layout publishes admission before traversal. Variable layout publishes its final outcome. */
      void recordLayoutStatus(CanvasLayoutStatus status)
      {
        this->layoutStatus_ = status;
      }

    private:
      CanvasLayoutStatus layoutStatus_;
    };

    struct CanvasDefinition : public scene::NestableNodeDefinition<CanvasProps, CanvasNode, CanvasDefinition>,
                              public scene::TestIdDslMixin<CanvasDefinition>
    {
      typedef scene::NestableNodeDefinition<CanvasProps, CanvasNode, CanvasDefinition> BaseType;
      explicit CanvasDefinition(const scene::CloneShell<CanvasDefinition> &shell)
          : BaseType(shell)
      {
      }
      using BaseType::operator<<;
      CanvasDefinition()
          : BaseType()
      {
      }
      explicit CanvasDefinition(const CanvasProps &p)
          : BaseType(p)
      {
      }
      CanvasDefinition(short width, short height, loka::core::State<loka::core::Frame> *viewport)
          : BaseType(CanvasProps(width, height, viewport))
      {
      }
      CanvasDefinition &axis(StackAxis value)
      {
        this->props.axis = value;
        return *this;
      }
      CanvasDefinition &wrap(unsigned short value)
      {
        this->props.wrap = value;
        return *this;
      }
    };
    typedef CanvasDefinition Canvas;

  } // namespace app
} // namespace loka
#endif
