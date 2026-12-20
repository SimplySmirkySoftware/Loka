#ifndef DOCUMENTPAGE_FIELDGUIDEWINDOW_HPP
#define DOCUMENTPAGE_FIELDGUIDEWINDOW_HPP

#include "FieldGuide.hpp"
#include "app/nodes/nestable/ScrollView.hpp"

namespace fieldguide
{
  /** Owns the viewport reported by the guide's scroll view. */
  class FieldGuideWindow : public StdCompositionBoundaryNodeBase<GuideProps<FieldGuideWindow> >
  {
    NodeState<loka::core::Frame> viewport_;

  public:
    /** The scene creates one viewport state per mounted window boundary. */
    explicit FieldGuideWindow(const GuideProps<FieldGuideWindow> &props)
        : StdCompositionBoundaryNodeBase<GuideProps<FieldGuideWindow> >(props)
    {
      this->state(this->viewport_, loka::core::Frame(0, 0, 0, 0));
    }

    /** Each mount declares one scroll view around the shared guide. */
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(ScrollView(this->viewport_)
                          << scene::Boundary<FieldGuide>(GuideProps<FieldGuide>(this->props.opener)));
    }
  };
} // namespace fieldguide

#endif
