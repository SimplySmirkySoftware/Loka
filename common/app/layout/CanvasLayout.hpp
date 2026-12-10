#ifndef LOKA_APP_LAYOUT_CANVAS_LAYOUT_HPP
#define LOKA_APP_LAYOUT_CANVAS_LAYOUT_HPP

#include <climits>
#include "app/nodes/nestable/Canvas.hpp"
#include "app/scene/projection/PlatformLayoutHandler.hpp"
#include "dsl/composition/CompositionList.hpp"

namespace loka
{
  namespace app
  {
    namespace layout
    {

      /** One geometry implementation for all rails. Return value is the content
          bottom (parent Y + full content height), never the visible subset's height.
          Variable windows borrow completed frames only after admission. For standalone Canvas
          the far-edge row is included, including when it just touches the viewport.
          No translation scope is needed: child coordinates already include the
          viewport subtraction and the parent's placement origin. */
      class CanvasPlatformLayoutHandler : public scene::IPlatformLayoutHandler
      {
      public:
        virtual const void *nodeTypeKey() const
        {
          return scene::NodeTypeToken<CanvasNode>();
        }

        /** Full content extents, checked before multiplication. Empty content is 0x0. */
        static CanvasLayoutStatus contentExtent(const CanvasNode &node, loka::core::Frame &out)
        {
          return contentExtent(node.placement().extent, out);
        }

        /** Short-coordinate rails consume only extents admitted by this traversal. */
        static short
        layoutShort(CanvasNode &canvas, scene::LayoutState &state, scene::IPlatformLayoutTraversal &traversal)
        {
          int width = 0;
          state.y = static_cast<short>(place(&canvas, state, &traversal, SHRT_MAX, width));
          return static_cast<short>(width);
        }

        virtual int
        layoutNode(scene::Node *node, const scene::LayoutState &state, scene::IPlatformLayoutTraversal *traversal,
                               const loka::app::layout::LazyWindow * = 0,
                               loka::app::layout::StackSpans * = 0)
        {
          int width = 0;
          return place(node ? node->asCanvasNode() : 0, state, traversal, INT_MAX, width);
        }

      private:
        static int place(CanvasNode *canvas,
                         const scene::LayoutState &state,
                         scene::IPlatformLayoutTraversal *traversal,
                         int maximum,
                         int &width)
        {
          if (!canvas || !traversal)
            return state.y;
          loka::core::Frame extent;
          const CanvasPlacement placement = canvas->placement();
          CanvasLayoutStatus status = contentExtent(placement.extent, extent);
          int resultY = state.y;
          if (status == CANVAS_LAYOUT_READY)
            status = extent.width > maximum ? CANVAS_LAYOUT_SHORT_RANGE_REFUSED
                                            : admitBottom(state.y, extent.height, maximum, resultY);
          if (status != CANVAS_LAYOUT_READY)
            return finish(*canvas, status, state.y);
          width = extent.width;
          const LazyLayout &p = placement.policy;
          const loka::core::Frame viewport = placement.viewport;
          if (viewport.width < 0 || viewport.height < 0)
            return finish(*canvas, CANVAS_LAYOUT_INVALID_INPUT, state.y);
          const bool variable = placement.traversal == CanvasPlacement::PLACE_VARIABLE_RESIDENTS;
          if (!variable)
            canvas->recordLayoutStatus(CANVAS_LAYOUT_READY);
          if (!viewport.width || !viewport.height || !canvas->childrenCount())
            return finish(*canvas, CANVAS_LAYOUT_READY, resultY);

          size_t first = 0;
          size_t last = canvas->childrenCount();
          if (placement.traversal == CanvasPlacement::CLIP_CELLS)
          {
            const bool vertical = p.axis == STACK_AXIS_COLUMN;
            const int cellMain = vertical ? p.cellHeight : p.cellWidth;
            const int origin = vertical ? viewport.y : viewport.x;
            const int size = vertical ? viewport.height : viewport.width;
            int end = 0;
            if (!add(origin, size, end))
              return finish(*canvas, CANVAS_LAYOUT_INT_RANGE_REFUSED, state.y);
            if (end < 0)
              return finish(*canvas, CANVAS_LAYOUT_READY, resultY);
            const size_t rows = rowCount(canvas->childrenCount(), p.wrap);
            const size_t firstRow = origin > 0 ? static_cast<size_t>(origin / cellMain) : 0;
            if (firstRow >= rows)
              return finish(*canvas, CANVAS_LAYOUT_READY, resultY);
            size_t lastRow = static_cast<size_t>(end / cellMain);
            if (lastRow >= rows)
              lastRow = rows - 1;
            first = firstRow * p.wrap;
            last = lastRow == rows - 1 ? canvas->childrenCount() : (lastRow + 1) * p.wrap;
          }
          ResidentPass scope;
          const ResidentPass &pass = variable ? canvas->prepareResidents(placement, scope) : scope;
          if (variable)
          {
            if (pass.status() != CANVAS_LAYOUT_READY)
              return finish(*canvas, pass.status(), pass.status() == CANVAS_LAYOUT_INVALID_INPUT ? resultY : state.y);
            status = admitBottom(state.y, pass.extentHeight(), maximum, resultY);
            if (status != CANVAS_LAYOUT_READY)
            {
              width = 0;
              return finish(*canvas, status, state.y);
            }
          }
          // Composition is linked: O(first) to seek once, then O(candidate children).
          loka::dsl::CompositionCursor<scene::Node> cursor(canvas->childrenHead(), canvas->childrenCount());
          for (size_t i = 0; i < first; ++i)
            cursor.next();
          for (size_t i = first; i < last; ++i)
          {
            scene::Node *child = cursor.next();
            if (!child)
              break;
            loka::core::Frame cell;
            if (variable)
            {
              if (!pass.frame(static_cast<unsigned>(i), cell))
                return finish(*canvas, CANVAS_LAYOUT_INT_RANGE_REFUSED, state.y);
            }
            else
              cell = p.place(placement.firstIndex + i);
            int x = 0;
            int y = 0;
            if (!subtract(cell.x, viewport.x, x) || !subtract(cell.y, viewport.y, y))
              return finish(*canvas, CANVAS_LAYOUT_INT_RANGE_REFUSED, state.y);
            // Cross-axis rejection uses differences, avoiding overflowing far edges.
            if (placement.traversal == CanvasPlacement::CLIP_CELLS
                && (x <= -p.cellWidth || x > viewport.width || y <= -p.cellHeight || y > viewport.height))
              continue;
            if (!add(x, state.x, x) || !add(y, state.y, y))
              return finish(*canvas, CANVAS_LAYOUT_INT_RANGE_REFUSED, state.y);
            if (x < SHRT_MIN || x > SHRT_MAX || y < SHRT_MIN || y > SHRT_MAX)
              return finish(*canvas, CANVAS_LAYOUT_SHORT_RANGE_REFUSED, state.y);
            scene::LayoutState childState = state;
            childState.x = static_cast<short>(x);
            childState.y = static_cast<short>(y);
            childState.width = variable ? static_cast<short>(cell.width) : p.cellWidth;
            childState.height = variable ? static_cast<short>(cell.height) : p.cellHeight;
            traversal->layoutChild(child, childState);
          }
          if (variable)
          {
            width = pass.extentWidth();
            return finish(*canvas, CANVAS_LAYOUT_READY, resultY);
          }
          return resultY;
        }

      private:
        static CanvasLayoutStatus contentExtent(const LazyExtent &extent, loka::core::Frame &out)
        {
          switch (extent.status)
          {
          case LAZY_EXTENT_INVALID_INPUT:
            return CANVAS_LAYOUT_INVALID_INPUT;
          case LAZY_EXTENT_INT_RANGE_REFUSED:
            return CANVAS_LAYOUT_INT_RANGE_REFUSED;
          case LAZY_EXTENT_READY:
            out = extent.frame;
            return CANVAS_LAYOUT_READY;
          }
          return CANVAS_LAYOUT_INVALID_INPUT;
        }

        static CanvasLayoutStatus admitBottom(short y, int height, int maximum, int &bottom)
        {
          if (add(y, height, bottom) && bottom <= maximum)
            return CANVAS_LAYOUT_READY;
          return maximum == SHRT_MAX ? CANVAS_LAYOUT_SHORT_RANGE_REFUSED : CANVAS_LAYOUT_INT_RANGE_REFUSED;
        }
        static size_t rowCount(size_t count, unsigned short wrap)
        {
          return count / wrap + (count % wrap != 0);
        }
        static int finish(CanvasNode &node, CanvasLayoutStatus status, int result)
        {
          node.recordLayoutStatus(status);
          return result;
        }
        static bool add(int a, int b, int &out)
        {
          if ((b > 0 && a > INT_MAX - b) || (b < 0 && a < INT_MIN - b))
            return false;
          out = a + b;
          return true;
        }
        static bool subtract(int a, int b, int &out)
        {
          if ((b > 0 && a < INT_MIN + b) || (b < 0 && a > INT_MAX + b))
            return false;
          out = a - b;
          return true;
        }
      };

    } // namespace layout
  } // namespace app
} // namespace loka
#endif
