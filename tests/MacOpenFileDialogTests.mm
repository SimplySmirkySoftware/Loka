#include "MacOpenFileDialogTests.hpp"
#include "support/TestVerify.hpp"
#include "support/DialogResultTestAccess.hpp"
#include <AppKit/AppKit.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <cstring>
#include <new>
#include "core/LokaAlloc.hpp"
#include "MacWindow.hpp"
#include "MacApp.hpp"
#include "context/MacOpenFileDialogContext.hpp"
#include "context/MacSaveFileDialogSetup.hpp"
#include "app/core/App.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "testing/app/AppTestAccess.hpp"
#include "testing/scene/SceneTestFlow.hpp"

/** Pause the actual scheduled operation at its native-equivalent return port. */
class MacDialogResultTestAccess
{
public:
  static loka::app::DialogResultTransport::Registration *capture(MacOpenFileDialogContext &context)
  {
    LOKA_VERIFY(context.registration_ != 0);
    [(id)context.deferredPresenter_ performSelector:@selector(cancelPresent)];
    context.presentation_.markPresented();
    return context.registration_;
  }
  static NSTimer *scheduledTimer(MacOpenFileDialogContext &context)
  {
    return (NSTimer *)context.scheduledTimerForTesting();
  }
};

namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  typedef loka::app::testing::AppTestAccess AppAccess;
  typedef loka::app::testing::DialogResultTestAccess TransportAccess;

  int g_dialogEntries = 0;
  void *countedAllocate(size_t size, const loka::core::LokaAllocationSite &site)
  {
    void *storage = new (std::nothrow) unsigned char[size];
    if (storage && std::strcmp(site.ownerTag, "DialogResultTransport") == 0)
      ++g_dialogEntries;
    return storage;
  }
  void countedFree(void *storage, const loka::core::LokaAllocationSite &site)
  {
    if (std::strcmp(site.ownerTag, "DialogResultTransport") == 0)
      --g_dialogEntries;
    delete[] static_cast<unsigned char *>(storage);
  }

  class DialogApp : public MacApp
  {
  public:
    DialogApp() : MacApp(0), closes(0) {}
    virtual void quit() {}
    void install(MacWindow *window)
    {
      this->group_ = new AppComponentGroup(std::vector<AppComponent *>(1, window));
      window->setApp(this);
    }
    int closes;
  protected:
    virtual void windowClosed(Window *window)
    {
      ++this->closes;
      App::windowClosed(window);
    }
  };

  class DialogRoot;
  /** Stack observations survive root/Window reclamation; no callback owns them. */
  struct Probe
  {
    Probe() : root(0), app(0), duringApply(0), writes(0), emits(0), unmounts(0), destroy(false) {}
    DialogRoot *root;
    DialogApp *app;
    DialogResultTransport::ReturnPort *duringApply;
    int writes;
    int emits;
    int unmounts;
    bool destroy;
    FileDialogOptions options;
    static void count(void *data) { ++*static_cast<int *>(data); }
  };
  Probe *g_probe = 0;
  typedef BoundaryPropsFor<DialogRoot> DialogProps;
  class DialogRoot : public StdCompositionBoundaryNodeBase<DialogProps>
  {
    typedef StdCompositionBoundaryNodeBase<DialogProps> Base;
  public:
    explicit DialogRoot(const DialogProps &props) : Base(props), probe_(*g_probe)
    {
      this->probe_.root = this;
      this->state(this->shown, true);
      this->state(this->result, FileChooserResult());
    }
    virtual ~DialogRoot()
    {
      this->result.unbind(&Probe::count, &this->probe_.writes);
      this->emitter.unbind(&Probe::count, &this->probe_.emits);
      this->probe_.root = 0;
    }
    virtual void composeNode(NodeComposition &composition)
    {
      ShowDefinition seat = Show(*this->shown.state());
      if (this->probe_.destroy)
        seat.destroyOnDetach();
      OpenFileDialogProps props;
      props.options_ = this->probe_.options;
      composition.declare(seat << OpenFileDialog(props).result(this->result).onResult(&this->emitter));
    }
    virtual void detachNode(NodeComposition &) { ++this->probe_.unmounts; }
    virtual void applyPendingUpdate(const PlatformApplyPlan &plan)
    {
      Base::applyPendingUpdate(plan);
      DialogResultTransport::ReturnPort *port = this->probe_.duringApply;
      if (!port)
        return;
      this->probe_.duringApply = 0;
      LOKA_VERIFY(this->scene()->isRunInProgress());
      LOKA_VERIFY(port->seal(FileChooserResult::Error(33)) == this->scene()->getWindow());
      // Nested admission cannot deliver into or reclaim the current Scene run.
      AppAccess::flushWindowInvalidations(*this->probe_.app);
      LOKA_VERIFY(this->probe_.writes == 0 && this->probe_.emits == 0);
    }
    NodeState<bool> shown;
    NodeState<FileChooserResult> result;
    loka::core::EmitterState emitter;
  private:
    Probe &probe_;
  };

  OpenFileDialogNode *findDialog(Node *node)
  {
    if (!node)
      return 0;
    if (node->asOpenFileDialogNode())
      return node->asOpenFileDialogNode();
    INestable *nestable = node->asNestable();
    for (Node *child = nestable ? nestable->childrenHead() : 0; child; child = child->nextInComposition)
    {
      OpenFileDialogNode *dialog = findDialog(child);
      if (dialog)
        return dialog;
    }
    return 0;
  }

  struct Fixture
  {
    explicit Fixture(bool destroy = false, const FileDialogOptions &options = FileDialogOptions()) : window(0)
    {
      [NSApplication sharedApplication];
      this->probe.destroy = destroy;
      this->probe.options = options;
      this->probe.app = &this->app;
      g_probe = &this->probe;
      WindowProps props;
      props.scene(new Scene(BoundaryDefinition<DialogProps, DialogRoot>(DialogProps())));
      this->window = new MacWindow(&this->platform, props);
      this->app.install(this->window);
      LOKA_VERIFY(this->probe.root != 0);
      LOKA_VERIFY(loka::dsl::testing::SceneTestAccess::rootNode(*this->window->scene()) == this->probe.root);
      // Observe after mount: constructor declarations have no State yet.
      LOKA_VERIFY(this->probe.root->result.isValid());
      this->probe.root->result.bind(&Probe::count, &this->probe.writes, false);
      this->probe.root->emitter.bind(&Probe::count, &this->probe.emits, false);
      LOKA_VERIFY(this->dialog() != 0 && this->dialog()->getContext() != 0);
      LOKA_VERIFY(TransportAccess::census(this->window->dialogResults()) == 1);
    }
    ~Fixture() { g_probe = 0; }
    OpenFileDialogNode *dialog() { return findDialog(this->probe.root); }
    MacOpenFileDialogContext &context()
    {
      return *static_cast<MacOpenFileDialogContext *>(this->dialog()->getContext());
    }
    void flush() { AppAccess::flushWindowInvalidations(this->app); }
    void hideDialog()
    {
      this->probe.root->shown.set(false);
      // Retire before admission can consume the pending result.
      this->window->flushSceneInvalidation();
    }
    void silent() const { LOKA_VERIFY(this->probe.writes == 0 && this->probe.emits == 0); }
    NullPlatformContext platform;
    Probe probe;
    DialogApp app;
    MacWindow *window; // Borrowed from app; invalid after terminal close drain.
  };
}

void testMacOpenFileDialogRetiredBeforeCompletion()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  {
    Fixture fixture(true);
    // Existing cancel-before-timer coverage: no defect/red claim on the base.
    NSTimer *timer = [MacDialogResultTestAccess::scheduledTimer(fixture.context()) retain];
    LOKA_VERIFY(timer != nil && [timer isValid]);
    fixture.hideDialog();
    LOKA_VERIFY(fixture.dialog() == 0);
    LOKA_VERIFY(![timer isValid]);
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.001]];
    fixture.flush();
    fixture.silent();
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
    [timer release];

    fixture.probe.root->shown.set(true);
    fixture.flush();
    DialogResultTransport::ReturnPort port(MacDialogResultTestAccess::capture(fixture.context()));
    fixture.hideDialog();
    fixture.flush(); // Reclaim the reservation before simulated native return.
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
    LOKA_VERIFY(port.seal(FileChooserResult::Error(33)) == 0);
    fixture.flush();
    fixture.silent();
  }
  [pool drain];
}

void testMacOpenFileDialogRetainedDetachDropsResult()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  {
    Fixture fixture;
    OpenFileDialogNode *dialog = fixture.dialog();
    MacOpenFileDialogContext *context = &fixture.context();
    DialogResultTransport::ReturnPort port(MacDialogResultTestAccess::capture(*context));
    LOKA_VERIFY(port.seal(FileChooserResult::Error(33)) == fixture.window);
    fixture.hideDialog();
    LOKA_VERIFY(dialog->getContext() == context);
    const NodeLifecycleFact fact = dialog->lifecycleFact();
    LOKA_VERIFY(fact == NODE_FACT_DETACHED_RETAINED);
    fixture.flush();
    fixture.silent();
    LOKA_VERIFY(fixture.probe.root->result.get().kind == FileChooserResult::RESULT_NONE);
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
    fixture.probe.root->shown.set(true);
    fixture.flush();
    DialogResultTransport::ReturnPort fresh(MacDialogResultTestAccess::capture(fixture.context()));
    fresh.seal(FileChooserResult::Canceled());
    fixture.silent();
    fixture.flush();
    LOKA_VERIFY(fixture.probe.writes == 1 && fixture.probe.emits == 1);
    fixture.flush();
    LOKA_VERIFY(fixture.probe.writes == 1 && fixture.probe.emits == 1);
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
  }
  [pool drain];
}

void testMacOpenFileDialogCompletionDuringSceneWaitsForAdmission()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  {
    Fixture fixture;
    DialogResultTransport::ReturnPort port(MacDialogResultTestAccess::capture(fixture.context()));
    fixture.probe.duringApply = &port;
    fixture.window->scene()->requestInvalidate(NODE_DIRTY_LAYOUT);
    fixture.flush();
    LOKA_VERIFY(fixture.probe.duringApply == 0);
    fixture.silent();
    fixture.flush();
    LOKA_VERIFY(fixture.probe.writes == 1 && fixture.probe.emits == 1);
    LOKA_VERIFY(fixture.probe.root->result.get().kind == FileChooserResult::RESULT_ERROR);
    fixture.flush();
    LOKA_VERIFY(fixture.probe.writes == 1 && fixture.probe.emits == 1);
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
  }
  [pool drain];
}

void testMacOpenFileDialogCloseDropsPendingAtDrain()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  // Keep the injected backend installed through each entire owner lifetime.
  loka::core::LokaAllocSetBackend(&countedAllocate, &countedFree);
  for (int pending = 0; pending != 2; ++pending)
  {
    Fixture fixture;
    if (pending)
    {
      DialogResultTransport::ReturnPort port(MacDialogResultTestAccess::capture(fixture.context()));
      port.seal(FileChooserResult::Canceled());
    }
    LOKA_VERIFY(g_dialogEntries == 1);
    fixture.window->handleWindowWillClose();
    // A scheduled presenter may run before the close drain retires its context.
    fixture.context().presentDeferred();
    fixture.silent();
    LOKA_VERIFY(fixture.app.closes == 0 && fixture.probe.unmounts == 0);
    LOKA_VERIFY(AppAccess::pendingWindowCloseCount(fixture.app) == 1);
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 1);
    fixture.flush();
    fixture.silent();
    LOKA_VERIFY(fixture.app.closes == 1 && fixture.probe.unmounts == 1);
    LOKA_VERIFY(fixture.probe.root == 0);
    LOKA_VERIFY(g_dialogEntries == 0);
    LOKA_VERIFY(AppAccess::pendingWindowCloseCount(fixture.app) == 0);
    fixture.flush();
    fixture.silent();
    LOKA_VERIFY(fixture.app.closes == 1);
  }
  LOKA_VERIFY(g_dialogEntries == 0);
  loka::core::LokaAllocSetBackend(0, 0);
  [pool drain];
}

void testMacOpenFileDialogRetargetDropsResult()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  {
    int replacementEmits = 0;
    loka::core::EmitterState replacement;
    replacement.bind(&Probe::count, &replacementEmits, false);
    Fixture fixture;
    DialogResultTransport::ReturnPort port(MacDialogResultTestAccess::capture(fixture.context()));
    port.seal(FileChooserResult::Canceled());
    fixture.context().onPropsApplied(); // Equal identities preserve the registration.
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 1);
    fixture.dialog()->props = OpenFileDialogProps().onResult(&replacement);
    fixture.context().onPropsApplied();
    fixture.flush();
    fixture.silent();
    LOKA_VERIFY(replacementEmits == 0);
    replacement.unbind(&Probe::count, &replacementEmits);
    LOKA_VERIFY(TransportAccess::census(fixture.window->dialogResults()) == 0);
  }
  [pool drain];
}

void testMacSaveFileDialogSetup()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  {
    const FileDialogOptions defaults(FILE_DIALOG_SAVE, loka::core::String::Literal("Untitled"));
    LOKA_VERIFY([loka::macos::MacSaveFileDialogDefaultName(defaults) isEqualToString:@"Untitled"]);
    NSArray *types = [NSArray array];
    LOKA_VERIFY(loka::macos::MacSaveFileDialogAllowedTypes(defaults, types));
    LOKA_VERIFY(types == nil);
    const FileDialogOptions empty(FILE_DIALOG_SAVE);
    LOKA_VERIFY([loka::macos::MacSaveFileDialogDefaultName(empty) isEqualToString:@""]);
    const char utf8[] = "notes-\xe6\x97\xa5\xe6\x9c\xac.txt";
    const FileDialogOptions text(FILE_DIALOG_SAVE, loka::core::String::Utf8(utf8, sizeof(utf8) - 1),
                                 FILE_DIALOG_FILTER_ALL_FILES_TEXT);
    LOKA_VERIFY([loka::macos::MacSaveFileDialogDefaultName(text)
        isEqualToString:[NSString stringWithUTF8String:utf8]]);
    LOKA_VERIFY(loka::macos::MacSaveFileDialogAllowedTypes(text, types));
    LOKA_VERIFY([types count] == 1);
    LOKA_VERIFY([[types objectAtIndex:0] isEqualToString:@"txt"]);
  }
  [pool drain];
}

void testMacSaveFileDialogRetargetBeforePresentation()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  for (int change = 0; change != 5; ++change)
  {
    OpenFileDialogDefinition initial = SaveFileDialog(loka::core::String::Literal("Untitled"));
    if (change >= 3)
      initial.documentType("Markdown", "md");
    Fixture f(false, initial.props.options_);
    NSTimer *timer = [MacDialogResultTestAccess::scheduledTimer(f.context()) retain];
    LOKA_VERIFY(timer != nil && [timer isValid]);
    f.dialog()->props.options_ = change == 0 ? FileDialogOptions()
        : FileDialogOptions(FILE_DIALOG_SAVE,
                            loka::core::String::Literal(change == 1 ? "Changed" : "Untitled"),
                            change == 2 ? FILE_DIALOG_FILTER_ALL_FILES_TEXT : FILE_DIALOG_FILTER_DEFAULT);
    if (change == 3)
      f.dialog()->props.options_ = initial.documentType("Other", "md").props.options_;
    if (change == 4)
      f.dialog()->props.options_ = initial.documentType("Markdown", "mk").props.options_;
    // matches() must refuse even before props notification cancels the timer.
    f.context().presentDeferred();
    f.silent();
    f.context().onPropsApplied();
    LOKA_VERIFY(![timer isValid]);
    f.context().presentIfNeeded(); // Retarget stays abandoned until reattach.
    f.flush();
    f.silent();
    LOKA_VERIFY(TransportAccess::census(f.window->dialogResults()) == 0);
    [timer release];
  }
  [pool drain];
}

namespace
{
  unsigned panelAcquisitions;
  unsigned modalCalls;
  SEL acquiredFactory;
  id panelStandIn;
  NSArray *allowedTypes;
  BOOL allowsOtherTypes;
  IMP originalStringConstructor;
  IMP originalArrayConstructor;

  id AcquirePanel(id, SEL selector)
  {
    ++panelAcquisitions;
    acquiredFactory = selector;
    return panelStandIn;
  }

  // Only the named extension fails. Forward setup of the default name and
  // any unrelated Foundation work to the original implementation.
  id FailExtensionString(id receiver, SEL selector, const char *bytes)
  {
    if (bytes && std::strcmp(bytes, "Md") == 0 && pthread_main_np())
      return nil;
    typedef id (*Constructor)(id, SEL, const char *);
    return reinterpret_cast<Constructor>(originalStringConstructor)(receiver, selector, bytes);
  }

  id FailExtensionArray(id receiver, SEL selector, id object)
  {
    if (pthread_main_np() && [@"Md" isEqual:object])
      return nil;
    typedef id (*Constructor)(id, SEL, id);
    return reinterpret_cast<Constructor>(originalArrayConstructor)(receiver, selector, object);
  }
}

@interface LokaTestFilePanel : NSObject
@end

@implementation LokaTestFilePanel
- (void)setAllowedFileTypes:(NSArray *)types { allowedTypes = types; }
- (void)setAllowsOtherFileTypes:(BOOL)value { allowsOtherTypes = value; }
- (void)setCanCreateDirectories:(BOOL)value { LOKA_VERIFY(value); }
- (void)setNameFieldStringValue:(NSString *)value { LOKA_VERIFY([value isEqualToString:@"draft"]); }
- (void)setAllowsMultipleSelection:(BOOL)value { LOKA_VERIFY(!value); }
- (void)setCanChooseDirectories:(BOOL)value { LOKA_VERIFY(!value); }
- (void)setCanChooseFiles:(BOOL)value { LOKA_VERIFY(value); }
- (NSInteger)runModal
{
  ++modalCalls;
  if (acquiredFactory == @selector(savePanel))
  {
    LOKA_VERIFY([allowedTypes count] == 1);
    LOKA_VERIFY([[allowedTypes objectAtIndex:0] isEqualToString:@"Md"]);
    LOKA_VERIFY(allowsOtherTypes);
  }
  else
  {
    LOKA_VERIFY(allowedTypes == nil);
  }
  return 0; // Cancel without entering an AppKit modal loop.
}
@end

namespace
{
  enum PanelCase { NamedType, MalformedType, MissingPanel, MissingExtension, MissingArray };

  void checkPanel(FileDialogPurpose purpose, PanelCase testCase)
  {
    FileDialogFilter filter;
    if (testCase != MissingPanel)
      filter = FileDialogFilter::DocumentType("Markdown", 8, testCase == MalformedType ? ".m" : "Md", 2);
    panelStandIn = testCase == MissingPanel ? nil : [[[LokaTestFilePanel alloc] init] autorelease];
    acquiredFactory = 0;
    panelAcquisitions = 0;
    modalCalls = 0;
    allowedTypes = nil;
    allowsOtherTypes = NO;

    Method open = class_getClassMethod([NSOpenPanel class], @selector(openPanel));
    Method save = class_getClassMethod([NSSavePanel class], @selector(savePanel));
    LOKA_VERIFY(open && save);
    IMP oldOpen = method_setImplementation(open, reinterpret_cast<IMP>(&AcquirePanel));
    IMP oldSave = method_setImplementation(save, reinterpret_cast<IMP>(&AcquirePanel));
    Fixture f(false, FileDialogOptions(purpose, loka::core::String::Literal("draft"), filter));
    Method constructor = 0;
    IMP previousConstructor = 0;
    if (testCase == MissingExtension)
    {
      constructor = class_getClassMethod([NSString class], @selector(stringWithUTF8String:));
      LOKA_VERIFY(constructor);
      originalStringConstructor = method_getImplementation(constructor);
      previousConstructor = method_setImplementation(constructor, reinterpret_cast<IMP>(&FailExtensionString));
    }
    else if (testCase == MissingArray)
    {
      constructor = class_getClassMethod([NSArray class], @selector(arrayWithObject:));
      LOKA_VERIFY(constructor);
      originalArrayConstructor = method_getImplementation(constructor);
      previousConstructor = method_setImplementation(constructor, reinterpret_cast<IMP>(&FailExtensionArray));
    }
    f.context().presentDeferred();
    if (constructor)
      method_setImplementation(constructor, previousConstructor);
    f.silent();
    f.flush();
    f.context().presentDeferred();
    f.flush();
    method_setImplementation(open, oldOpen);
    method_setImplementation(save, oldSave);

    LOKA_VERIFY(f.probe.writes == 1 && f.probe.emits == 1);
    if (testCase == MalformedType)
      LOKA_VERIFY(panelAcquisitions == 0);
    if (testCase == NamedType || testCase == MissingPanel)
    {
      LOKA_VERIFY(panelAcquisitions == 1);
      LOKA_VERIFY(acquiredFactory == (purpose == FILE_DIALOG_SAVE ? @selector(savePanel) : @selector(openPanel)));
    }
    LOKA_VERIFY(modalCalls == (testCase == NamedType ? 1u : 0u));
    const FileChooserResult &result = f.probe.root->result.get();
    if (testCase == NamedType)
      LOKA_VERIFY(result.kind == FileChooserResult::RESULT_CANCELED);
    else
    {
      LOKA_VERIFY(result.kind == FileChooserResult::RESULT_ERROR);
      LOKA_VERIFY(result.errorCode == (testCase == MalformedType ? FILE_DIALOG_ERROR_MALFORMED_DOCUMENT_TYPE : 1));
    }
    panelStandIn = nil;
    allowedTypes = nil;
  }
}

void testMacDocumentTypePresentation()
{
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  checkPanel(FILE_DIALOG_OPEN, NamedType);
  checkPanel(FILE_DIALOG_SAVE, NamedType);
  checkPanel(FILE_DIALOG_SAVE, MissingExtension);
  checkPanel(FILE_DIALOG_SAVE, MissingArray);
  checkPanel(FILE_DIALOG_OPEN, MalformedType);
  checkPanel(FILE_DIALOG_SAVE, MalformedType);
  checkPanel(FILE_DIALOG_OPEN, MissingPanel);
  checkPanel(FILE_DIALOG_SAVE, MissingPanel);
  [pool drain];
}
