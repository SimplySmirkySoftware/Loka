#include "app/doc/Render.hpp"
#include "app/doc/Pictures.hpp"
#include "app/layout/LayoutHeuristics.hpp"
#include "lrpc/LrpkStager.hpp"
#include "platform/null/NullApp.hpp"
#include "support/PicturePackFixture.hpp"
#include "support/PropsReconciliation.hpp"
#include "app/nodes/ImageView.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/Show.hpp"
#include "app/scene/detail/OneShotComposition.hpp"
#include "platform/file/FileLocatorAccess.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "platform/null/NullWindow.hpp"
#include "support/TestVerify.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "app/nodes/nestable/RowColumn.hpp"
#include "support/LifecycleFactTestAccess.hpp"
#include "support/LokaAllocFailure.hpp"
#include <cstdlib>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
  using namespace loka;
  using namespace loka::app;
  using namespace loka::app::scene;
  using core::resource::Image;
  using file::File;
  typedef NodeDefinition<FileImageViewProps, FileImageViewNode> Definition;

  // Scoped observation of real byte-stream opens, including attempts without a PlatformContext.
  struct Reads
  {
    unsigned opens;
    bool refuse;
    Reads()
        : opens(0),
          refuse(false)
    {
      current = this;
    }
    ~Reads()
    {
      current = 0;
    }
    static Reads *current;
  };
  Reads *Reads::current = 0;
} // namespace

extern "C" FILE *__real_fopen(const char *, const char *);
extern "C" FILE *__wrap_fopen(const char *path, const char *mode)
{
  if (Reads::current && std::strcmp(mode, "rb") == 0)
  {
    ++Reads::current->opens;
    if (Reads::current->refuse)
      return 0;
  }
  return __real_fopen(path, mode);
}

namespace
{
  struct Decoder : NullPlatformContext
  {
    unsigned decodes, releases;
    bool refuse, refuseLocator;
    Decoder()
        : decodes(0),
          releases(0),
          refuse(false),
          refuseLocator(false)
    {
      this->setApplicationDirectory(core::String("bundle"));
    }
    virtual bool openFile(const File &file, platform::file::FileHandle &out) const
    {
      if (!file.locator().empty())
      {
        out.displayPath = core::String("bundle/Pictures/A");
        return !this->refuseLocator;
      }
      return NullPlatformContext::openFile(file, out);
    }
    static void release(void *, void *data)
    {
      ++static_cast<Decoder *>(data)->releases;
    }
    virtual bool
    createImageFromBlob(const core::resource::Blob &bytes, std::size_t offset, std::size_t length, Image &out)
    {
      ++this->decodes;
      out = Image::Empty();
      if (this->refuse)
        return false;
      LOKA_VERIFY(offset == 0 && length == 1 && bytes.size() == 1);
      out = Image::FromNative(this, bytes.data()[0], 1, release, this);
      return out.isValid();
    }
  };

  void writeByte(const char *path, char value)
  {
    FILE *stream = std::fopen(path, "wb");
    LOKA_VERIFY(stream && std::fputc(value, stream) == value);
    LOKA_VERIFY(std::fclose(stream) == 0);
  }

  struct Files
  {
    int previousDirectory;
    char directory[32];
    Files()
        : previousDirectory(open(".", O_RDONLY))
    {
      std::strcpy(this->directory, "image-view-XXXXXX");
      LOKA_VERIFY(this->previousDirectory >= 0 && mkdtemp(this->directory) && chdir(this->directory) == 0);
      LOKA_VERIFY(mkdir("bundle", 0700) == 0);
      LOKA_VERIFY(mkdir("bundle/Pictures", 0700) == 0);
      LOKA_VERIFY(mkdir("Pictures", 0700) == 0);
      writeByte("Pictures/A", 'X');
      writeByte("bundle/single", 'S');
      writeByte("bundle/Pictures/A", 'A');
      writeByte("bundle/Pictures/B", 'B');
      writeByte("bundle/Pictures/C", 'C');
    }
    ~Files()
    {
      LOKA_VERIFY(std::remove("bundle/single") == 0);
      LOKA_VERIFY(std::remove("Pictures/A") == 0 && rmdir("Pictures") == 0);
      LOKA_VERIFY(std::remove("bundle/Pictures/A") == 0 && std::remove("bundle/Pictures/B") == 0);
      LOKA_VERIFY(std::remove("bundle/Pictures/C") == 0 && rmdir("bundle/Pictures") == 0 && rmdir("bundle") == 0);
      LOKA_VERIFY(fchdir(this->previousDirectory) == 0 && close(this->previousDirectory) == 0
                  && rmdir(this->directory) == 0);
    }
  };

  const NodeDefinitionBase *initialImage;
  class Root : public BoundaryNodeFor<Root>
  {
  public:
    core::MutableState<bool> shown;
    Definition *stored;
    explicit Root(const PropsType &p)
        : BoundaryNodeFor<Root>(p),
          shown(true),
          stored(0)
    {
    }
    virtual bool flushViewDirtyImmediately(NodeDirtyFlags) const
    {
      return false;
    }
    virtual void composeNode(NodeComposition &c)
    {
      c.declare(Show(this->shown) << *initialImage);
      NodeDefinitionBase *arm = c.root()->asBranchSeatDefinition()->armDefinition(1);
      this->stored = static_cast<Definition *>(arm->asNestableDefinition()->childrenHead());
    }
    FileImageViewNode *resident()
    {
      Node *branch = this->childrenHead();
      return static_cast<FileImageViewNode *>(branch->asNestable()->childrenHead());
    }
  };

  WindowProps host(const NodeDefinitionBase &d)
  {
    initialImage = &d;
    WindowProps props;
    props.scene(new Scene(Boundary<Root>()));
    return props;
  }

  struct Mount
  {
    NullWindow window;
    WindowAdmissionTestApp app;
    Mount(Decoder &decoder, const NodeDefinitionBase &d)
        : window(&decoder, host(d)),
          app(this->window)
    {
      this->app.flush();
    }
    Root &root()
    {
      return *static_cast<Root *>(dsl::testing::SceneTestAccess::rootBoundary(*this->window.scene()));
    }
  };

  Definition clonedImage()
  {
    char path[] = "Pictures/A";
    Definition original = ImageView()
                              .size(40, 20)
                              .testId("photo")
                              .attr(ImageViewAttr().fit(IMAGE_FIT_COVER).sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC))
                              .file(path);
    core::OwnedDef<NodeDefinitionBase> copy(original.clone());
    LOKA_VERIFY(copy.get());
    path[0] = 'x';
    return *static_cast<Definition *>(copy.get());
  }

  ImageView &setImage(ImageView &v, core::State<Image> *s)
  {
    return v.image(s);
  }

#if defined(NDEBUG) || !defined(__SANITIZE_ADDRESS__)
  Definition fileAfterImage(core::State<Image> &state, bool styled)
  {
    ImageView v;
    v.image(&state);
    const File file("bundle/Pictures/A");
    if (styled)
      return v.attr(ImageViewAttr()).file(file);
    return v.file(file);
  }
#endif

  struct SeeHeadless
  {
    bool operator()(Node *node) const
    {
      FileImageViewNode *resident = static_cast<Root *>(node)->resident();
      return resident && resident->childrenCount() == 1
             && !resident->childrenHead()->asImageViewNode()->props.image_->get().isValid();
    }
  };
} // namespace

void testImageViewDefinitionChains()
{
  core::MutableState<Image> state;
  ImageView v;
  ImageView &result = setImage(v, &state);
  LOKA_VERIFY(&result == &v && result.props.image_ == &state);

  const ImageViewAttr attr = ImageViewAttr().fit(IMAGE_FIT_COVER).sizePolicy(IMAGE_VIEW_SIZE_INTRINSIC);
  const Definition def = ImageView().size(12, 34).attr(attr).testId("cover").file("map.png");
  LOKA_VERIFY(def.props.width == 12 && def.props.height == 34);
  LOKA_VERIFY(def.props.hasAttr && def.props.attr == attr);
  LOKA_VERIFY(def.hasTestId() && def.testIdValue() == "cover");
}

void testImageViewFileAfterImage()
{
#if !defined(NDEBUG) && defined(__SANITIZE_ADDRESS__)
  std::puts("[skip] Image source assertion requires a debug build without AddressSanitizer.");
#else
  core::MutableState<Image> state;
  for (int styled = 0; styled < 2; ++styled)
  {
#ifdef NDEBUG
    Files files;
    Decoder decoder;
    Reads reads;
    Definition def = fileAfterImage(state, styled != 0);
    Mount mount(decoder, def);
    ImageViewNode *leaf = mount.root().resident()->childrenHead()->asImageViewNode();
    LOKA_VERIFY(leaf->props.image_ != &state && leaf->props.image_->get().width() == 'A');
    LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
#else
    const pid_t child = fork();
    LOKA_VERIFY(child >= 0);
    if (child == 0)
    {
      fileAfterImage(state, styled != 0);
      _exit(0);
    }
    int status = 0;
    LOKA_VERIFY(waitpid(child, &status, 0) == child);
    LOKA_VERIFY(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
#endif
  }
#endif
}

void testFileImageViewHeadless()
{
  Files files;
  Decoder decoder;
  Reads reads;
  Definition def = ImageView().file(File("bundle/Pictures/A"));
  initialImage = &def;
  LOKA_VERIFY(def.nodeKind() == NODE_KIND_UNKNOWN);
  SeeHeadless check;
  LOKA_VERIFY(scene::detail::OneShotComposition::lend(Boundary<Root>(), check));
  LOKA_VERIFY(reads.opens == 0 && decoder.decodes == 0);
  {
    // A window without a platform context cannot decode, so nothing is read for it.
    NullWindow window(0, host(def));
    WindowAdmissionTestApp app(window);
    app.flush();
    LOKA_VERIFY(reads.opens == 0 && decoder.decodes == 0);
  }
  Mount mount(decoder, def);
  LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
}

void testFileImageViewPark()
{
  Files files;
  Reads reads;
  Decoder decoder;
  Definition d = clonedImage();
  Mount mount(decoder, d);
  Root &root = mount.root();
  FileImageViewNode *resident = root.resident();
  ImageViewNode *leaf = resident->childrenHead()->asImageViewNode();
  core::State<Image> *state = leaf->props.image_;
  LOKA_VERIFY(resident->testId() == "photo" && leaf->testId().empty());
  LOKA_VERIFY(leaf->props.width_ == 40 && leaf->props.height_ == 20 && leaf->props.hasAttr_);
  LOKA_VERIFY(leaf->props.attr_.fitValue_ == IMAGE_FIT_COVER
              && leaf->props.attr_.sizePolicyValue_ == IMAGE_VIEW_SIZE_INTRINSIC);
  LOKA_VERIFY(state->get().width() == 'A' && reads.opens == 1 && decoder.decodes == 1);
  LOKA_VERIFY(
      ImageView().file(File::Application() << File("Pictures") << File("A")).size(40, 20).applyPropsToNode(resident));
  LOKA_VERIFY(!leaf->props.hasAttr_ && reads.opens == 1);
  Image held = state->get();
  root.shown.set(false);
  mount.app.flush();
  LOKA_VERIFY(resident->lifecycleFact() == NODE_FACT_DETACHED_RETAINED && !state->get().isValid());
  LOKA_VERIFY(decoder.releases == 0);
  held = Image::Empty();
  LOKA_VERIFY(decoder.releases == 1);
  LOKA_VERIFY(ImageView().file("Pictures/B").attr(ImageViewAttr().fit(IMAGE_FIT_NONE)).applyPropsToNode(resident));
  LOKA_VERIFY(ImageView().file("Pictures/C").size(70, 24).applyPropsToNode(resident));
  LOKA_VERIFY(!(resident->props.file != ImageView().file("Pictures/C").props.file));
  // The retained arm reconciles its latest definition before attach.
  root.stored->props = ImageView().file("Pictures/C").size(80, 30).attr(ImageViewAttr().fit(IMAGE_FIT_STRETCH)).props;
  LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
  root.shown.set(true);
  mount.app.flush();
  LOKA_VERIFY(root.resident() == resident && resident->childrenCount() == 1 && resident->childrenHead() == leaf);
  LOKA_VERIFY(reads.opens == 2 && decoder.decodes == 2 && leaf->props.image_ == state && state->get().width() == 'C');
  LOKA_VERIFY(leaf->props.width_ == 80 && leaf->props.height_ == 30 && leaf->props.hasAttr_
              && leaf->props.attr_.fitValue_ == IMAGE_FIT_STRETCH);
  // A file changed only by the pre-attach reconciliation is still read exactly once.
  root.shown.set(false);
  mount.app.flush();
  root.stored->props = ImageView().file("Pictures/B").size(40, 10).props;
  root.shown.set(true);
  mount.app.flush();
  LOKA_VERIFY(reads.opens == 3 && decoder.decodes == 3 && state->get().width() == 'B' && !leaf->props.hasAttr_);
}

void testFileImageViewRefusals()
{
  Files files;
  Reads reads;
  Decoder decoder;
  Definition d = clonedImage();
  decoder.refuse = true;
  Mount mount(decoder, d);
  FileImageViewNode *resident = mount.root().resident();
  ImageViewNode *leaf = resident->childrenHead()->asImageViewNode();
  LOKA_VERIFY(leaf->props.image_ && !leaf->props.image_->get().isValid() && decoder.decodes == 1);
  decoder.refuse = false;
  for (int failure = 0; failure < 2; ++failure)
  {
    LOKA_VERIFY(ImageView().file("Pictures/C").applyPropsToNode(resident));
    LOKA_VERIFY(ImageView().file("Pictures/A").applyPropsToNode(resident));
    reads.refuse = failure == 0;
    decoder.refuse = failure == 1;
    const unsigned decodes = decoder.decodes;
    Definition next = ImageView().file("Pictures/B").size(55, 18).attr(ImageViewAttr().fit(IMAGE_FIT_COVER));
    LOKA_VERIFY(next.applyPropsToNode(resident));
    LOKA_VERIFY(leaf->props.image_->get().width() == 'A' && leaf->props.width_ == 55 && leaf->props.height_ == 18);
    LOKA_VERIFY(leaf->props.hasAttr_ && leaf->props.attr_.fitValue_ == IMAGE_FIT_COVER);
    const unsigned opens = reads.opens;
    LOKA_VERIFY(next.applyPropsToNode(resident));
    LOKA_VERIFY(reads.opens == opens && decoder.decodes == decodes + failure);
    reads.refuse = decoder.refuse = false;
    LOKA_VERIFY(ImageView().file("Pictures/C").applyPropsToNode(resident));
    LOKA_VERIFY(leaf->props.image_->get().width() == 'C');
  }
}

void testFileImageViewLocatorAndPaths()
{
  Files files;
  Reads reads;
  Decoder decoder;
  Definition d = ImageView().testId().file(core::String("single"));
  Mount mount(decoder, d);
  FileImageViewNode *resident = mount.root().resident();
  ImageViewNode *leaf = resident->childrenHead()->asImageViewNode();
  LOKA_VERIFY(resident->testId().find("auto-") == 0 && leaf->testId().empty());
  LOKA_VERIFY(leaf->props.image_->get().width() == 'S');
  LOKA_VERIFY(ImageView().file(File::Application() << File("single")).applyPropsToNode(resident));
  LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
  const core::String display("Pictures/A");
  File file;
  for (int i = 0; i < 4; ++i)
  {
    const char identity = i == 0 ? 1 : static_cast<char>(i);
    LOKA_VERIFY(platform::file::FileLocatorAccess::capture(display, File::KIND_FILE, &identity, 1, file));
    const FileImageViewProps incoming = ImageView().file(file).props;
    const bool forward = resident->props < incoming;
    const bool reverse = incoming < resident->props;
    LOKA_VERIFY(i == 1 ? !forward && !reverse : forward != reverse);
    decoder.refuseLocator = i == 3;
    LOKA_VERIFY(ImageView().file(file).applyPropsToNode(resident));
    LOKA_VERIFY(reads.opens == (i < 2 ? 2u : 3u) && decoder.decodes == reads.opens);
  }
  const char *bad[] = {0, "", "/", "/A", ".", "..", "A/", "A//B", "A/./B", "../A", "A/..", "A/B/C", "A\\B", "A:B"};
  for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i)
  {
    Definition refused = ImageView().file(bad[i]);
    LOKA_VERIFY(refused.props.file.base() == File::BASE_REFUSED && refused.applyPropsToNode(resident));
  }
  LOKA_VERIFY(ImageView().file(core::String::Utf8("A\0B", 3)).props.file.base() == File::BASE_REFUSED);
  LOKA_VERIFY(reads.opens == 3 && decoder.decodes == 3);
}

void testFileImageViewDetachAndRetire()
{
  Files files;
  Reads reads;
  Decoder decoder;
  Definition d = clonedImage();
  Mount mount(decoder, d);
  Scene &scene = *mount.window.scene();
  LOKA_VERIFY(reads.opens == 1 && decoder.releases == 0);
  dsl::testing::SceneTestAccess::updateAttached(scene, false);
  LOKA_VERIFY(reads.opens == 1 && decoder.releases == 1);
  dsl::testing::SceneTestAccess::updateAttached(scene, true);
  FileImageViewNode *resident = mount.root().resident();
  core::State<Image> *state = resident->childrenHead()->asImageViewNode()->props.image_;
  LOKA_VERIFY(reads.opens == 2 && decoder.decodes == 2 && state->get().width() == 'A');
  LifecycleFactTestAccess::MarkSubtreeRetired(resident);
  LOKA_VERIFY(!state->get().isValid() && decoder.releases == 2);
}

namespace
{
  // Exercise the same refusals through the outer Window mount as well as
  // directly at the Component door, where a refused child is observable.
  struct RefusingMountRoot : BoundaryNodeFor<RefusingMountRoot>
  {
    enum Refusal
    {
      NONE,
      STATE,
      CHILD
    };
    static Refusal refusal;
    explicit RefusingMountRoot(const PropsType &p)
        : BoundaryNodeFor<RefusingMountRoot>(p)
    {
    }
    virtual IStateOwner *stateStorageOwner()
    {
      return refusal == STATE ? 0 : this;
    }
    virtual void composeNode(NodeComposition &composition)
    {
      composition.declare(ImageView().file("Pictures/A"));
      if (refusal == CHILD)
        core::testing::failLokaAllocRaw("NodeDefinition", "Node", 1);
    }
  };
  RefusingMountRoot::Refusal RefusingMountRoot::refusal = RefusingMountRoot::NONE;

  void checkRefusedMount(RefusingMountRoot::Refusal refusal)
  {
    core::testing::failLokaAllocRaw("NodeDefinition", "Node", 0);
    {
      Reads reads;
      Decoder decoder;
      WindowProps p;
      p.scene(new Scene(Boundary<RefusingMountRoot>()));
      RefusingMountRoot::refusal = refusal;
      NullWindow window(&decoder, p);
      Scene &scene = *window.scene();
      LOKA_VERIFY(scene.composeRefusedForMemory());
      BoundaryNode *root = dsl::testing::SceneTestAccess::rootBoundary(scene);
      Node *resident = root->childrenHead();
      LOKA_VERIFY(!resident || resident->asNestable()->childrenCount() == 0);
      LOKA_VERIFY(reads.opens == (refusal == RefusingMountRoot::STATE ? 0u : 1u) && decoder.decodes == reads.opens);
      dsl::testing::SceneTestAccess::updateAttached(scene, false);
      RefusingMountRoot::refusal = RefusingMountRoot::NONE;
      dsl::testing::SceneTestAccess::updateAttached(scene, true);
      root = dsl::testing::SceneTestAccess::rootBoundary(scene);
      LOKA_VERIFY(!scene.composeRefusedForMemory() && root->childrenHead()->asNestable()->childrenCount() == 1);
    }
    core::testing::allowLokaAllocRaw();
  }

  struct RefusingOwner : BoundaryNode
  {
    bool refuse;
    unsigned stateRefusals;
    RefusingOwner()
        : refuse(true),
          stateRefusals(0)
    {
    }
    virtual IStateOwner *stateStorageOwner()
    {
      return this->refuse ? 0 : this;
    }
    virtual void noteStateAllocationFailure()
    {
      ++this->stateRefusals;
    }
    virtual void composeWithContext(ComponentContext &, ComposeEvent) {}
  };
} // namespace

void testFileImageViewAllocationRefusals()
{
  Files files;
  Reads reads;
  core::testing::failLokaAllocRaw("NodeDefinition", "Node", 1);
  {
    Decoder decoder;
    RefusingOwner owner;
    NullWindow window(&decoder, WindowProps());
    Scene scene((Boundary<Root>()));
    ComponentContext context;
    context.setBoundary(&owner);
    context.setWindow(&window);
    context.setScene(&scene);
    context.setStateOwner(&owner);
    Definition def = clonedImage();
    FileImageViewNode resident(def.props);
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    LOKA_VERIFY(owner.stateRefusals == 1 && resident.childrenCount() == 0 && reads.opens == 0 && decoder.decodes == 0);
    owner.refuse = false;
    // A live but undersized node arena makes the ImageView leaf use the refusing heap door.
    owner.nodeArena()->reserve(1);
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    LOKA_VERIFY(owner.composeResult().allocationFailed && resident.childrenCount() == 0);
    LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    Node *leaf = resident.childrenHead();
    LOKA_VERIFY(resident.childrenCount() == 1 && leaf && leaf->asImageViewNode());
    LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    LOKA_VERIFY(resident.childrenCount() == 1 && resident.childrenHead() == leaf);
    LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
    resident.compose(context, COMPOSE_EVENT_DETACH);
    LOKA_VERIFY(!leaf->asImageViewNode()->props.image_->get().isValid());
    decoder.refuse = true;
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    LOKA_VERIFY(reads.opens == 2 && decoder.decodes == 2 && !leaf->asImageViewNode()->props.image_->get().isValid());
    decoder.refuse = false;
    resident.compose(context, COMPOSE_EVENT_ATTACH);
    LOKA_VERIFY(reads.opens == 3 && decoder.decodes == 3 && leaf->asImageViewNode()->props.image_->get().isValid());
    resident.compose(context, COMPOSE_EVENT_DETACH);
  }
  core::testing::allowLokaAllocRaw();
  checkRefusedMount(RefusingMountRoot::STATE);
  checkRefusedMount(RefusingMountRoot::CHILD);
}

namespace
{
  struct Offers : NullScenePlatformController
  {
    int x[2];
    unsigned count;
    Offers()
        : count(0)
    {
    }
    virtual bool prepareProjectedLayout(Node *node, LayoutState &state)
    {
      LOKA_VERIFY(node->asImageViewNode() && this->count < 2);
      this->x[this->count++] = state.x;
      return false;
    }
  };

  class LayoutRoot : public BoundaryNodeFor<LayoutRoot>
  {
  public:
    static bool column;
    explicit LayoutRoot(const PropsType &p)
        : BoundaryNodeFor<LayoutRoot>(p)
    {
    }
    virtual void composeNode(NodeComposition &c)
    {
      StackDefinition stack(column ? STACK_AXIS_COLUMN : STACK_AXIS_ROW);
      if (column)
        stack.alignHorizontal(HORIZONTAL_ALIGNMENT_CENTER);
      c.declare(stack.gap(4) << *initialImage << ImageView());
    }
  };
  bool LayoutRoot::column = false;

  void layoutPair(bool column)
  {
    Files files;
    Decoder decoder;
    Definition d = clonedImage();
    initialImage = &d;
    LayoutRoot::column = column;
    WindowProps p;
    p.scene(new Scene(Boundary<LayoutRoot>()));
    NullWindow window(&decoder, p);
    WindowAdmissionTestApp app(window);
    app.flush();
    Node *fileStack = dsl::testing::SceneTestAccess::rootBoundary(*window.scene())->childrenHead();
    FileImageViewNode *resident = static_cast<FileImageViewNode *>(fileStack->asNestable()->childrenHead());
    ImageViewNode *leaf = resident->childrenHead()->asImageViewNode();
    StackNode stateStack(column ? Column().alignHorizontal(HORIZONTAL_ALIGNMENT_CENTER).gap(4).props
                                : Row().gap(4).props);
    Node *control = ImageView().image(leaf->props.image_).size(40, 20).create();
    stateStack.addChild(control);
    stateStack.addChild(ImageView().create());
    LayoutState bounds;
    bounds.width = 200;
    bounds.height = bounds.lineHeight = 40;
    for (int width = 40; width <= 80; width += 40)
    {
      LOKA_VERIFY(ImageView().file(d.props.file).size(width, 20).applyPropsToNode(resident));
      LOKA_VERIFY(ImageView().image(leaf->props.image_).size(width, 20).applyPropsToNode(control));
      Offers a, b;
      a.projectLayoutForTesting(fileStack, bounds);
      b.projectLayoutForTesting(&stateStack, bounds);
      LOKA_VERIFY(a.count == 2 && b.count == 2 && a.x[0] == b.x[0] && a.x[1] == b.x[1]);
      LOKA_VERIFY(column ? a.x[0] == (200 - width) / 2 : a.x[1] == width + 4);
    }
  }
} // namespace

void testFileImageViewLayout()
{
  layoutPair(true);
  layoutPair(false);
}

namespace
{
  typedef PropsReconciliationSupport::Props<ColumnDefinition> PageProps;

  ImageViewNode *projectedImage(Node *block)
  {
    Node *terminal = layout::singleLiveLeaf(block).leaf();
    LOKA_VERIFY(terminal && terminal->asImageViewNode());
    return terminal->asImageViewNode();
  }

  void checkImageSize(ImageViewNode *leaf, int width, int height)
  {
    LOKA_VERIFY(leaf->props.width_ == width && leaf->props.height_ == height);
    LOKA_VERIFY(leaf->props.hasAttr_ && leaf->props.attr_.hasSizePolicyValue_
                && leaf->props.attr_.sizePolicyValue_ == IMAGE_VIEW_SIZE_INTRINSIC && !leaf->props.attr_.hasFitValue_);
  }
} // namespace

void testDocumentImageFileProjection()
{
  Files files;
  Decoder decoder;
  Reads reads;
  ColumnDefinition page;
  page << doc::Image("Pictures/A", "Map", doc::ImageSize(20, 15));
  WindowProps props;
  props.scene(new Scene(Boundary<PageProps::NodeType>(PageProps(&page))));
  NullWindow window(&decoder, props);
  WindowAdmissionTestApp app(window);
  app.flush();
  Node *column = PropsReconciliationSupport::root(*window.scene())->childrenHead();
  Node *block = column->asNestable()->childrenHead();
  ImageViewNode *leaf = projectedImage(block);
  LOKA_VERIFY(leaf && leaf->props.image_->get().width() == 'A');
  checkImageSize(leaf, 20, 15);
  LOKA_VERIFY(doc::Image("Pictures/A", "Map").applyPropsToNode(block));
  LOKA_VERIFY(projectedImage(block) == leaf);
  checkImageSize(leaf, 0, 0);

  // Authored width and height, followed by the projected pair.
  const unsigned sizes[][4] = {
      {1, 32767, 1, 32767}, {32767, 1, 32767, 1}, {0, 10, 0, 0}, {10, 0, 0, 0}, {32768, 10, 0, 0}, {10, 32768, 0, 0}};
  for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); ++i)
  {
    LOKA_VERIFY(doc::Image("Pictures/A", "Map", doc::ImageSize(sizes[i][0], sizes[i][1])).applyPropsToNode(block));
    LOKA_VERIFY(projectedImage(block) == leaf);
    checkImageSize(leaf, sizes[i][2], sizes[i][3]);
  }
  LOKA_VERIFY(reads.opens == 1 && decoder.decodes == 1);
  reads.refuse = true;
  LOKA_VERIFY(doc::Image("Pictures/B", "Detour").applyPropsToNode(block));
  LOKA_VERIFY(reads.opens > 1 && decoder.decodes == 1 && leaf->props.image_->get().width() == 'A');
  std::string html;
  LOKA_VERIFY(doc::WriteHtml(column, html) && html == "<p><img src=\"Pictures/B\" alt=\"Detour\"></p>\n");
}

void testDocumentImageMissingFile()
{
  Files files;
  Decoder decoder;
  Reads reads;
  ColumnDefinition page;
  page.gap(4) << doc::Image("Pictures/missing", "Map") << doc::Paragraph("After");
  WindowProps props;
  props.scene(new Scene(Boundary<PageProps::NodeType>(PageProps(&page))));
  NullScenePlatformController controller;
  NullWindow window(&decoder, props, &controller);
  WindowAdmissionTestApp app(window);
  app.flush();
  Node *column = PropsReconciliationSupport::root(*window.scene())->childrenHead();
  Node *block = column->asNestable()->childrenHead();
  ImageViewNode *leaf = projectedImage(block);
  LOKA_VERIFY(leaf && !leaf->props.image_->get().isValid() && reads.opens > 0 && decoder.decodes == 0);
  LayoutState offer;
  offer.y = 10;
  offer.width = 200;
  offer.height = 100;
  offer.lineHeight = 14;
  const int bottom = controller.projectLayoutForTesting(column, offer);
  // Null refuses the empty image. The paragraph starts one gap below the original offer.
  offer.y += 4;
  LOKA_VERIFY(bottom > offer.y && bottom == controller.projectLayoutForTesting(block->nextInComposition, offer));
}

void testDocumentImageHeadless()
{
  Reads reads;
  ColumnDefinition page;
  page << doc::Image("Pictures/A", "Map");
  std::string markdown, html;
  LOKA_VERIFY(doc::RenderMarkdown(Boundary<PageProps::NodeType>(PageProps(&page)), markdown));
  LOKA_VERIFY(markdown == "![Map](<Pictures/A>)\n" && reads.opens == 0);
  LOKA_VERIFY(doc::RenderHtml(Boundary<PageProps::NodeType>(PageProps(&page)), html));
  LOKA_VERIFY(html == "<p><img src=\"Pictures/A\" alt=\"Map\"></p>\n" && reads.opens == 0);
}

namespace
{
  struct ProjectionDecoder : picture_pack_fixture::Decoder
  {
    mutable unsigned looseResolutions;
    explicit ProjectionDecoder(const char *packPath)
        : picture_pack_fixture::Decoder(packPath),
          looseResolutions(0)
    {
      this->setApplicationDirectory(core::String("bundle"));
    }
    virtual bool openFile(const File &file, platform::file::FileHandle &out) const
    {
      if (file.relativePath().equals(core::String("pictures.lrp")))
        return picture_pack_fixture::Decoder::openFile(file, out);
      ++this->looseResolutions;
      return NullPlatformContext::openFile(file, out);
    }
  };

  struct PictureConfig : AppConfigurable
  {
    doc::PicturePack pack;
    doc::ImageDefinition block;
    bool registered;
    unsigned windows;
    PictureConfig(ProjectionDecoder &decoder,
                  const doc::PictureCatalog &catalog,
                  const char *name,
                  bool registered = true,
                  unsigned windows = 1)
        : AppConfigurable(&decoder),
          pack(catalog, "pictures.lrp"),
          block(doc::Image(name, "Route")),
          registered(registered),
          windows(windows)
    {
    }
    virtual void compose(AppComposition &c)
    {
      typedef PropsReconciliationSupport::Props<doc::ImageDefinition> Props;
      if (this->registered)
        c << doc::Pictures(this->pack);
      for (unsigned i = 0; i < this->windows; ++i)
        c << WindowDef(WindowProps().scene(Boundary<Props::NodeType>(Props(&this->block))));
    }
  };

  Node *documentImage(Window &window)
  {
    Node *block = PropsReconciliationSupport::root(*window.scene())->childrenHead();
    LOKA_VERIFY(block && block->propsTypeId() == doc::ImageProps::staticTypeId());
    return block;
  }

  struct LooseMap
  {
    LooseMap()
    {
      writeByte("bundle/map", 'L');
    }
    ~LooseMap()
    {
      LOKA_VERIFY(std::remove("bundle/map") == 0);
    }
  };
} // namespace

void testDocumentImagePackSelection()
{
  Files files;
  LooseMap loose;
  picture_pack_fixture::Fixture pack("pictures.lrp");
  for (unsigned registered = 0; registered <= 1; ++registered)
  {
    Reads reads;
    ProjectionDecoder decoder(pack.path);
    PictureConfig config(decoder, pack.catalog, "map", registered != 0, 2);
    NullApp app(&config);
    app.run();
    LOKA_VERIFY(app.adoptedWindows().size() == 2);
    for (unsigned i = 0; i < 2; ++i)
    {
      Window &window = *app.adoptedWindows()[i];
      LOKA_VERIFY(window.pictureSource().pack() == (registered ? &config.pack : 0));
      Node *node = documentImage(window);
      LOKA_VERIFY(projectedImage(node)->props.image_->get().width() == (registered ? 41 : 'L'));
      std::string html, markdown;
      LOKA_VERIFY(doc::WriteHtml(node, html) && html == "<p><img src=\"map\" alt=\"Route\"></p>\n");
      LOKA_VERIFY(doc::WriteMarkdown(node, markdown) && markdown == "![Route](<map>)\n");
    }
    LOKA_VERIFY(decoder.opens == registered && decoder.decodes == 2);
    // The registered app opens the pack once. The other app opens the loose map once per window.
    LOKA_VERIFY(reads.opens == (registered ? 1u : 2u));
    LOKA_VERIFY(decoder.looseResolutions == (registered ? 0u : 2u));
  }
}

void testDocumentImagePackRefusals()
{
  Files files;
  LooseMap loose;
  enum Refusal
  {
    MISSING_PACK,
    STAMP,
    CRC,
    MISSING_NAME,
    DECODE
  };
  for (int refusal = MISSING_PACK; refusal <= DECODE; ++refusal)
  {
    picture_pack_fixture::Fixture pack("pictures.lrp");
    ProjectionDecoder decoder(refusal == MISSING_PACK ? "missing.lrp" : pack.path);
    doc::PictureCatalog catalog = pack.catalog;
    if (refusal == STAMP)
      ++catalog.stamp;
    if (refusal == CRC)
    {
      std::vector<unsigned char> corrupt;
      lrpc::CorruptionSite site;
      const std::size_t bag = 0;
      LOKA_VERIFY(lrpc::StagePackageBytes(pack.bytes, &bag, corrupt, site) == lrpc::STAGE_PACKAGE_OK);
      pack.write(corrupt);
    }
    decoder.decode = refusal != DECODE;
    Reads reads;
    PictureConfig config(decoder, catalog, refusal == MISSING_NAME ? "single" : "map");
    NullApp app(&config);
    app.run();
    LOKA_VERIFY(app.adoptedWindows().size() == 1 && config.pack.isOpen() == (refusal >= CRC));
    Node *block = documentImage(*app.adoptedWindows()[0]);
    LOKA_VERIFY(!projectedImage(block)->props.image_->get().isValid());
    LOKA_VERIFY(
        doc::Image(config.block.props.source, config.block.props.alt, doc::ImageSize(31, 17)).applyPropsToNode(block));
    checkImageSize(projectedImage(block), 31, 17);
    LOKA_VERIFY(decoder.opens == 1 && reads.opens == 1 && decoder.looseResolutions == 0);
    LOKA_VERIFY(decoder.decodes == (refusal == DECODE ? 1u : 0u));
  }
}

void testDocumentImagePackLifecycle()
{
  Files files;
  LooseMap loose;
  picture_pack_fixture::Fixture pack("pictures.lrp");
  ProjectionDecoder decoder(pack.path);
  PictureConfig config(decoder, pack.catalog, "map");
  NullApp app(&config);
  app.run();
  Window &window = *app.adoptedWindows()[0];
  Node *block = documentImage(window);
  core::State<Image> *state = projectedImage(block)->props.image_;
  LOKA_VERIFY(state->get().width() == 41 && decoder.decodes == 1);
  LOKA_VERIFY(doc::Image(picture_pack_fixture::borrowedName(), core::String("New label")).applyPropsToNode(block));
  LOKA_VERIFY(decoder.decodes == 1);
  LOKA_VERIFY(doc::Image(picture_pack_fixture::borrowedName(), core::String("New label"), doc::ImageSize(7, 8))
                  .applyPropsToNode(block));
  checkImageSize(projectedImage(block), 7, 8);
  LOKA_VERIFY(decoder.decodes == 1);
  LOKA_VERIFY(doc::Image("single", "Missing").applyPropsToNode(block));
  LOKA_VERIFY(state->get().width() == 41 && decoder.decodes == 1);
  LOKA_VERIFY(doc::Image("maps", "Second").applyPropsToNode(block));
  LOKA_VERIFY(state->get().width() == 17 && decoder.decodes == 2);
  // The direct component detach reaches the hook without first changing its lifecycle fact.
  ComponentContext context;
  BoundaryNode *owner = PropsReconciliationSupport::root(*window.scene());
  context.setBoundary(owner);
  context.setStateOwner(owner);
  context.setScene(window.scene());
  context.setWindow(&window);
  block->asComposable()->compose(context, COMPOSE_EVENT_DETACH);
  LOKA_VERIFY(!state->get().isValid());
  block->asComposable()->compose(context, COMPOSE_EVENT_ATTACH);
  LOKA_VERIFY(state->get().width() == 17 && decoder.decodes == 3);
  LifecycleFactTestAccess::MarkSubtreeRetired(block);
  LOKA_VERIFY(!state->get().isValid() && decoder.looseResolutions == 0);
}
