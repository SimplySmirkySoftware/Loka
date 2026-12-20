#ifndef DOCUMENTPAGE_FIELDGUIDECONFIG_HPP
#define DOCUMENTPAGE_FIELDGUIDECONFIG_HPP

#include "FieldGuideWindow.hpp"
#include "Pictures.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/AppConfigurable.hpp"
#include "app/core/WindowDefinition.hpp"
#include "app/doc/Pictures.hpp"

namespace fieldguide
{
  /** Supplies the document picture pack and opens the guide in a window. */
  class FieldGuideConfig : public AppConfigurable
  {
    doc::PicturePack pictures_;
    URLOpener<1> opener_;

  public:
    /** Bootstrap constructs one pack from the generated catalog. */
    explicit FieldGuideConfig(PlatformContext *platform)
        : AppConfigurable(platform),
          pictures_(Pictures::Catalog, "PICTURES.LRP")
    {
    }

    /** App bootstrap registers the pack and opener and declares one window. */
    virtual void compose(AppComposition &composition)
    {
      composition << OpenURLs(this->opener_);
      composition << doc::Pictures(this->pictures_);
      composition << WindowDef(
          WindowProps()
              .frame(60, 60, 560, 360)
              .scene(scene::Boundary<FieldGuideWindow>(GuideProps<FieldGuideWindow>(&this->opener_)))
              .title("Field guide")
              .visible(true));
    }
  };
} // namespace fieldguide

#endif
