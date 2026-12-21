#ifndef LOKA_SMIRKDOWN_EDIT_APP_CONFIG_HPP
#define LOKA_SMIRKDOWN_EDIT_APP_CONFIG_HPP

#include "app/core/AppComposition.hpp"
#include "app/core/AppConfigurable.hpp"
#include "app/core/WindowSeat.hpp"
#include "MainNode.hpp"

class SmirkdownEditAppConfig : public AppConfigurable
{
public:
  explicit SmirkdownEditAppConfig(PlatformContext *context)
      : AppConfigurable(context)
  {
    // A refused seed is reported by App::bootstrapWindowless after launch admission.
    this->documents_.open(smirkdown::untitled());
  }
  virtual void compose(AppComposition &c)
  {
    c << loka::app::DocumentWindows(this->documents_, &SmirkdownEditAppConfig::documentWindow, this);
  }

private:
  loka::app::DocumentRoster<smirkdown::Document, smirkdown::kMaxDocuments> documents_;

  static WindowProps documentWindow(loka::core::ItemId id, const smirkdown::Document &, void *userData)
  {
    using namespace smirkdown;
    SmirkdownEditAppConfig *config = static_cast<SmirkdownEditAppConfig *>(userData);
    const int offset = 24 * ((id.seq - 1) % kMaxDocuments);
    return WindowProps()
        .frame(16 + offset, 16 + offset, 480, 320)
        .contentMargin(0)
        .visible(true)
        .scene(loka::app::scene::Boundary<MainNode>( //
            MainProps().platformContext(config->getPlatformContext()).documents(&config->documents_).document(id)));
  }
};
#endif
