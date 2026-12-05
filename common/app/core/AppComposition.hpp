#ifndef LOKA_APP_COMPOSITION_HPP
#define LOKA_APP_COMPOSITION_HPP

#include <vector>
#include "app/doc/Pictures.hpp"
#include "app/url/OpenURLs.hpp"
#include "app/url/URLReceiveSeat.hpp"
#include <cassert>
#include "app/core/AppComponent.hpp"
#include "app/core/WindowDefinition.hpp"
#include "app/core/WindowSeat.hpp"
#include "dsl/composition/CompositionList.hpp"

class AppComposition
{
public:
  explicit AppComposition(PlatformContext *context);
  ~AppComposition();

  AppComposition &declare(const WindowDefinitionBase &def);
  AppComposition &declare(const WindowDefinitionBase *def);

  AppComposition &operator<<(const WindowDefinitionBase &def);
  AppComposition &operator<<(const WindowDefinitionBase *def);

  AppComposition &operator<<(const loka::app::DocumentWindowSeatDefinitionBase &def);
  /** Transfers the declared seat to App; null means absent or allocation refused. */
  loka::app::WindowSeat *takeWindowSeat();

  /** Borrows once per composition; duplicate registration asserts and refuses. */
  AppComposition &operator<<(const loka::app::OpenURLs &urls);
  /** Hands the borrow to App once; never deletes the config-owned opener. */
  loka::app::URLOpenerBase *takeURLOpener();

  /** Once per composition: creates one receive seat, copying the declared Match.
      Duplicate registration asserts and refuses. */
  AppComposition &operator<<(const loka::app::URLReceiveSeatDefinitionBase &def);
  /** Once per App run, O(1) ownership transfer; null means absent or allocation refused. */
  loka::app::URLReceiveSeatBase *takeURLReceiveSeat();

  AppComposition &operator<<(const loka::app::doc::Pictures &pictures);
  loka::app::doc::PicturePack *takePicturePack();

  std::vector<AppComponent *> build(loka::app::doc::PicturePack *picturePack = 0);

  PlatformContext *context() const
  {
    return context_;
  }
  void setContext(PlatformContext *ctx);

private:
  AppComposition &add(AppComponent *comp);
  std::vector<AppComponent *> components_;
  loka::dsl::CompositionList<WindowDefinitionBase> windowList_;
  PlatformContext *context_;
  loka::app::WindowSeat *windowSeat_;
  loka::app::URLReceiveSeatBase *urlReceiveSeat_;
  loka::app::URLOpenerBase *urlOpener_;
  // operator<< registers the temporary borrow for App::run to take.
  loka::app::doc::PicturePack *picturePack_;
  AppComposition(const AppComposition &);
  AppComposition &operator=(const AppComposition &);
};

typedef AppComposition AppBuilder;

#endif // LOKA_APP_COMPOSITION_HPP
