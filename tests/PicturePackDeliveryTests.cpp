#include "PicturePackTests.hpp"
#include "app/core/AppComposition.hpp"
#include "app/doc/Pictures.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "platform/null/NullApp.hpp"
#include "support/PicturePackFixture.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define LOKA_PICTURE_PACK_PIN_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__)
#define LOKA_PICTURE_PACK_PIN_ASAN 1
#endif
#if defined(__linux__) && !defined(NDEBUG) && !defined(LOKA_PICTURE_PACK_PIN_ASAN)
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
  using namespace loka::app;
  using namespace loka::app::doc;
  using namespace loka::app::scene;
  using namespace loka::core;
  using picture_pack_fixture::Decoder;
  using picture_pack_fixture::Fixture;

  struct Observation
  {
    unsigned attaches, detaches;
    PicturePack *pack;
    bool open;
    Observation()
        : attaches(0),
          detaches(0),
          pack(0),
          open(false)
    {
    }
  };

  class Probe;
  struct ProbeProps : NodePropsBase<ProbeProps>
  {
    typedef Probe NodeType;
    struct TypeTag
    {
    };
    Observation *observation;
    explicit ProbeProps(Observation &value)
        : observation(&value)
    {
    }
    bool operator<(const PropsBase &other) const
    {
      if (this->propsTypeId() != other.propsTypeId())
        return this->propsTypeId() < other.propsTypeId();
      return std::less<Observation *>()(this->observation, static_cast<const ProbeProps &>(other).observation);
    }
  };

  class Probe : public StdCompositionBoundaryNodeBase<ProbeProps>
  {
  public:
    explicit Probe(const ProbeProps &props)
        : StdCompositionBoundaryNodeBase<ProbeProps>(props)
    {
    }
    virtual void attachNode(NodeComposition &)
    {
      Observation &seen = *this->props.observation;
      ++seen.attaches;
      seen.pack = this->attachedContext()->window()->pictureSource().pack();
      seen.open = seen.pack && seen.pack->isOpen();
    }
    virtual void composeNode(NodeComposition &) {}
    virtual void detachNode(NodeComposition &)
    {
      Observation &seen = *this->props.observation;
      ++seen.detaches;
      LOKA_VERIFY(!seen.pack || seen.pack->isOpen() == seen.open);
    }
  };

  struct Document : DocumentFacts
  {
    Observation *observation;
    explicit Document(Observation *value = 0)
        : observation(value)
    {
    }
  };

  WindowProps observedWindow(Observation &seen)
  {
    return WindowProps().scene(Boundary<Probe>(ProbeProps(seen)));
  }

  WindowProps documentWindow(ItemId, const Document &document, void *)
  {
    return observedWindow(*document.observation);
  }

  struct Config : AppConfigurable
  {
    PicturePack pack;
    DocumentRoster<Document, 2> roster;
    Observation fixed, seeded, later;
    const bool registered;
    Config(Decoder &context, const Fixture &f, bool registerPack)
        : AppConfigurable(&context),
          pack(f.catalog, "pictures.lrp"),
          registered(registerPack)
    {
      LOKA_VERIFY(!this->roster.open(Document(&this->seeded)).isNone());
    }
    virtual void compose(AppComposition &c)
    {
      c << WindowDef(observedWindow(this->fixed)) << DocumentWindows(this->roster, &documentWindow, 0);
      if (this->registered)
        c << Pictures(this->pack);
    }
  };

  class DeliveryApp : public NullApp
  {
  public:
    explicit DeliveryApp(Config &config)
        : NullApp(&config)
    {
    }
    using App::admitAndApplyWindows;
    using App::reclaimWindows;
  };

  void verifyAttach(const Observation &seen, PicturePack *expected, bool open)
  {
    LOKA_VERIFY(seen.attaches == 1 && seen.pack == expected && seen.open == open);
  }

  void addLater(DeliveryApp &app, Config &config)
  {
    LOKA_VERIFY(config.later.attaches == 0);
    LOKA_VERIFY(!config.roster.open(Document(&config.later)).isNone());
    RunWindowAdmissionOperation(app);
  }
} // namespace

void testPicturePackDirectBuild()
{
  Fixture file("picture-pack-direct-build.lrp");
  Decoder context(file.path);
  PicturePack pack(file.catalog, "pictures.lrp");
  Observation seen;
  AppComposition composition(&context);
  composition << Pictures(pack) << WindowDef(observedWindow(seen));
  AppComponentGroup windows(composition.build());
  LOKA_VERIFY(windows.getComponents().size() == 1);
  LOKA_VERIFY(seen.attaches == 1);
  LOKA_VERIFY(seen.pack == &pack);
  LOKA_VERIFY(seen.open);
  LOKA_VERIFY(context.opens == 1);
}

void testPicturePackWindowDelivery()
{
  Fixture file("picture-pack-delivery.lrp");
  Decoder firstContext(file.path), secondContext(file.path);
  Config first(firstContext, file, true), second(secondContext, file, true);
  {
    DeliveryApp a(first), b(second);
    a.run();
    b.run();
    verifyAttach(first.fixed, &first.pack, true);
    verifyAttach(first.seeded, &first.pack, true);
    verifyAttach(second.fixed, &second.pack, true);
    verifyAttach(second.seeded, &second.pack, true);
    addLater(a, first);
    addLater(b, second);
    verifyAttach(first.later, &first.pack, true);
    verifyAttach(second.later, &second.pack, true);
    LOKA_VERIFY(firstContext.opens == 1 && secondContext.opens == 1);
  }
  LOKA_VERIFY(first.fixed.detaches == 1 && first.seeded.detaches == 1 && first.later.detaches == 1);
  LOKA_VERIFY(second.fixed.detaches == 1 && second.seeded.detaches == 1 && second.later.detaches == 1);
  LOKA_VERIFY(first.pack.isOpen() && second.pack.isOpen());
}

void testPicturePackWindowRefusal()
{
  Fixture file("picture-pack-delivery-refusal.lrp");
  for (unsigned registered = 0; registered <= 1; ++registered)
  {
    Decoder context(file.path);
    context.resolve = false;
    Config config(context, file, registered != 0);
    DeliveryApp app(config);
    app.run();
    addLater(app, config);
    PicturePack *expected = registered ? &config.pack : 0;
    verifyAttach(config.fixed, expected, false);
    verifyAttach(config.seeded, expected, false);
    verifyAttach(config.later, expected, false);
    LOKA_VERIFY(context.opens == registered);
  }
}

void testPicturePackWindowRegistration()
{
  const PictureCatalog catalog = {0, 0, 0};
  PicturePack first(catalog, "first"), second(catalog, "second");
  NullPlatformContext context;
  AppComposition composition(&context);
  composition << Pictures(first);
#ifdef NDEBUG
  composition << Pictures(second);
#elif defined(__linux__) && !defined(LOKA_PICTURE_PACK_PIN_ASAN)
  const pid_t child = fork();
  LOKA_VERIFY(child >= 0);
  if (child == 0)
  {
    composition << Pictures(second);
    _exit(0);
  }
  int status = 0;
  LOKA_VERIFY(waitpid(child, &status, 0) == child);
  LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
#else
  std::puts("[skip] duplicate registration death pin requires Linux debug without ASan");
#endif
  LOKA_VERIFY(composition.pictureSource().pack() == &first);
}
