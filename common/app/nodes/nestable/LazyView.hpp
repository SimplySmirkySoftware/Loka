#ifndef LOKA_APP_NODES_NESTABLE_LAZY_VIEW_HPP
#define LOKA_APP_NODES_NESTABLE_LAZY_VIEW_HPP

#include <climits>
#include <new>
#include <functional>
#include "app/reservation/SeatNodes.hpp"
#include "app/nodes/nestable/Canvas.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/scene/boundary/LazyScopeDefinition.hpp"
#include "app/scene/node/ComponentNode.hpp"
#include "app/scene/Scene.hpp"
#include "core/ObservableList.hpp"
#include "core/util/StateTrackerGuard.hpp"

#ifndef LOKA_LAZYFLEX_MAX_ITEMS
#define LOKA_LAZYFLEX_MAX_ITEMS 256
#endif

namespace loka
{
  namespace testing
  {
    class LazyViewAccess;
    class LazyViewComposeAccess;
#ifdef TEST_BUILD
    bool refuseLazyItemValueClone();
#endif
  }
  namespace app
  {
    /** Value-less arm: the list and its attachment outlive the enclosing
        generation. The index must be valid at every read of the live list. */
    template <class T> class LazyItem : public scene::NodeDefinitionBase
    {
      typedef scene::NodeDefinition<T, typename T::NodeType> Factory;

    public:
      LazyItem(const loka::core::ObservableList<T> &list, unsigned short index)
          : list_(&list),
            index_(index)
      {
        scene::ComponentNodeWithProps<T> *required = static_cast<typename T::NodeType *>(0);
        (void)required;
      }
      loka::core::ItemId itemId() const
      {
        return this->list_->at(this->index_).id;
      }
      virtual scene::Node *create() const
      {
        return this->factory().create();
      }
      virtual scene::Node *createInPlace(void *mem) const
      {
        return this->factory().createInPlace(mem);
      }
      virtual size_t nodeSize() const
      {
        return this->factory().nodeSize();
      }
      virtual size_t nodeAlign() const
      {
        return this->factory().nodeAlign();
      }
      virtual scene::NodeKind nodeKind() const
      {
        return this->factory().nodeKind();
      }
      typedef LazyItem CloneType;
      virtual scene::NodeDefinitionBase *clone() const
      {
        return new (std::nothrow) LazyItem(*this);
      }
      virtual const scene::PropsBase *propsBase() const
      {
        // A temporary factory's props pointer would dangle on return.
        return &this->list_->at(this->index_).value;
      }
      virtual bool applyPropsToNode(scene::Node *node) const
      {
        return this->factory().applyPropsToNode(node);
      }
      virtual bool isCompatibleWithNode(const scene::Node *node) const
      {
        return this->factory().isCompatibleWithNode(node);
      }

    private:
      Factory factory() const
      {
        Factory value(this->list_->at(this->index_).value);
        value.copyTestIdPolicyFrom(*this);
        return value;
      }
      const loka::core::ObservableList<T> *const list_;
      const unsigned short index_;
    };

    /** The complete identity of a window declaration, published by one owner. */
    struct LazyViewKey
    {
      layout::LazyWindow window;
      unsigned long structure;
      LazyViewKey()
          : window(),
            structure(0)
      {
      }
      LazyViewKey(const layout::LazyWindow &value, unsigned long revision)
          : window(value),
            structure(revision)
      {
      }
      bool operator==(const LazyViewKey &other) const
      {
        return this->window.first == other.window.first && this->window.count == other.window.count
               && this->structure == other.structure;
      }
      bool operator!=(const LazyViewKey &other) const
      {
        return !(*this == other);
      }
    };

    template <class T> struct LazyViewProps;
    namespace lazy_view_detail
    {
      template <class T> struct FixedFamily;
      template <class T, class Family = FixedFamily<T> > class WindowOwner;
    } // namespace lazy_view_detail
    template <class T, class Family = lazy_view_detail::FixedFamily<T> > class LazyGenerationNode;
    namespace lazy_view_detail
    {
      template <class T, class Family = FixedFamily<T> > class WindowCanvasNode;
      /** Immutable recipe value: library-static emitter, no captured application context. */
      template <class T, class Family = FixedFamily<T> > class WindowRecipe
      {
      public:
        template <class List> WindowRecipe(reservation::SeatNodes<List>, unsigned maximum)
            : emit_(&WindowRecipe::template emitList<List>), maximum_(maximum)
        {
          typedef reservation::Nodes<
              LazyGenerationNode<T, Family>,
              1,
              reservation::Nodes<FragmentNode, 1, reservation::Nodes<WindowCanvasNode<T, Family>, 1, List> > >
              Full;
          reservation::detail::validate<Full>();
          assert(this->admitted() && "LazyView needs a positive maximum window within its family limit");
        }
        unsigned maximum() const
        {
          return this->maximum_;
        }
        bool admitted() const
        {
          return Family::validMaximum(this->maximum_);
        }
        bool accepts(unsigned count) const
        {
          const bool accepted = this->admitted() && count <= this->maximum_;
          assert(accepted && "LazyView window exceeds its declared maximum");
          return accepted;
        }
        bool emit(scene::detail::SeatLayoutTable &table) const
        {
          return this->admitted() && this->emit_(table, this->maximum_);
        }
        bool operator==(const WindowRecipe &other) const
        { return this->emit_ == other.emit_ && this->maximum_ == other.maximum_; }
        bool operator<(const WindowRecipe &other) const
        { return this->emit_ != other.emit_ ? std::less<Emitter>()(this->emit_, other.emit_) : this->maximum_ < other.maximum_; }
      private:
        typedef bool (*Emitter)(scene::detail::SeatLayoutTable &, unsigned);
        template <class List> static bool emitList(scene::detail::SeatLayoutTable &table, unsigned maximum)
        {
          // createRoot, completeWindow and declareScope insert these scaffolds.
          return reservation::detail::Emitter<List>::emit(table) && table.scale(maximum)
                 && table.append(scene::detail::NodeSlotLayout::of<LazyGenerationNode<T, Family> >(1))
                 && table.append(scene::detail::NodeSlotLayout::of<FragmentNode>(1))
                 && table.append(scene::detail::NodeSlotLayout::of<WindowCanvasNode<T, Family> >(1));
        }
        Emitter emit_;
        unsigned maximum_;
      };
      /** Definition-side installation borrow, like Keyed's MemberDeclarer.
          An uncommitted clone never inherits another instruction's installation. */
      template <class T, class Family = FixedFamily<T> > class WindowReservation
      {
      public:
        WindowReservation(scene::BoundaryNode &owner, const WindowRecipe<T, Family> &recipe)
            : owner_(owner),
              recipe_(recipe),
              reservation_(0)
        {
        }
        WindowReservation(const WindowReservation &other)
            : owner_(other.owner_), recipe_(other.recipe_), reservation_(0) {}
        bool prepare()
        {
          if (this->reservation_) return true;
          scene::detail::SeatLayoutTable table;
          if (!this->recipe_.emit(table)) return false;
          this->reservation_ = this->owner_.installSeatReservation(table, scene::detail::PRESERVE_INSTALLED);
          return this->reservation_ != 0;
        }
        const scene::detail::SeatReservation *reservation() const { return this->reservation_; }
        bool accepts(const LazyViewKey &key) const { return this->recipe_.accepts(key.window.count); }
      private:
        WindowReservation &operator=(const WindowReservation &);
        scene::BoundaryNode &owner_;
        const WindowRecipe<T, Family> recipe_;
        const scene::detail::SeatReservation *reservation_;
      };
    } // namespace lazy_view_detail
    template <class T> class LazyViewNode;
    /** Props own policy; list and viewport are read-only borrows from an ancestor. */
    template <class T> struct LazyViewProps : scene::NodePropsBase<LazyViewProps<T> >
    {
      typedef LazyViewProps<T> TypeTag;
      typedef LazyViewNode<T> NodeType;
      template <class List>
      LazyViewProps(const loka::core::ObservableList<T> &source,
                    reservation::SeatNodes<List> nodes, unsigned maximum,
                    const layout::LazyLayout &policy = layout::FixedGrid(1, 1))
          : recipe(nodes, maximum), list(&source),
            layout(policy),
            viewport(0)
      {
      }
      bool operator<(const scene::PropsBase &rhs) const
      {
        if (rhs.propsTypeId() != this->propsTypeId())
          return false;
        const LazyViewProps &other = static_cast<const LazyViewProps &>(rhs);
        if (!(this->recipe == other.recipe)) return this->recipe < other.recipe;
        if (this->list != other.list)
          return this->list < other.list;
        if (this->viewport != other.viewport)
          return this->viewport < other.viewport;
        if (this->layout.kind != other.layout.kind)
          return this->layout.kind < other.layout.kind;
        if (this->layout.axis != other.layout.axis)
          return this->layout.axis < other.layout.axis;
        if (this->layout.cellWidth != other.layout.cellWidth)
          return this->layout.cellWidth < other.layout.cellWidth;
        if (this->layout.cellHeight != other.layout.cellHeight)
          return this->layout.cellHeight < other.layout.cellHeight;
        if (this->layout.wrap != other.layout.wrap)
          return this->layout.wrap < other.layout.wrap;
        return this->layout.margin < other.layout.margin;
      }
      lazy_view_detail::WindowRecipe<T> recipe;
      const loka::core::ObservableList<T> *list;
      layout::LazyLayout layout;
      loka::core::State<loka::core::Frame> *viewport;
    };

    namespace lazy_view_detail
    {
      /** Non-owning index into this generation's fixed child chain. Storage is
          owned here and reclaimed silently with the generation, never shared. */
      class ItemIndex
      {
      public:
        ItemIndex()
            : rows_(0),
              lastOwed_(NONE)
        {
        }
        void allocate(unsigned count, layout::LazySlice *slice)
        {
          const size_t limit = static_cast<size_t>(-1);
          if (static_cast<size_t>(count) > limit / sizeof(Row))
            return;
          size_t bytes = count * sizeof(Row);
          size_t offset = bytes;
          if (slice && count)
          {
            const size_t alignment = scene::detail::AlignOf<int>::value;
            const size_t pad = (alignment - bytes % alignment) % alignment;
            if (pad > limit - bytes)
              return;
            offset += pad;
            if (count >= (limit - offset) / sizeof(int))
              return;
            bytes = offset + (static_cast<size_t>(count) + 1) * sizeof(int);
          }
          this->rows_ = bytes ? static_cast<Row *>(core::LokaAllocRaw(bytes, site())) : 0;
          if (slice
              && !slice->bind(this->rows_ ? reinterpret_cast<int *>(reinterpret_cast<char *>(this->rows_) + offset) : 0,
                              count))
          {
            core::LokaFreeRaw(this->rows_, site());
            this->rows_ = 0;
          }
        }
        ~ItemIndex()
        {
          loka::core::LokaFreeRaw(this->rows_, site());
        }
        bool allocated() const
        {
          return this->rows_ != 0;
        }
        void capture(scene::Node *first)
        {
          this->lastOwed_ = NONE;
          for (unsigned i = 0; first; ++i, first = first->nextInComposition)
          {
            this->rows_[i].node = first;
            this->rows_[i].nextOwed = NONE;
          }
        }
        scene::Node *at(unsigned local) const
        {
          return this->rows_[local].node;
        }

        // A circular queue needs only its tail. NONE marks an unqueued row.
        void owe(unsigned first, unsigned end)
        {
          for (unsigned i = first; i < end; ++i)
          {
            if (this->rows_[i].nextOwed != NONE)
              continue;
            // Every local index is below NONE (ObservableList sizes are unsigned short).
            const unsigned short row = static_cast<unsigned short>(i);
            if (this->hasDebt())
            {
              this->rows_[i].nextOwed = this->rows_[this->lastOwed_].nextOwed;
              this->rows_[this->lastOwed_].nextOwed = row;
            }
            else
              this->rows_[i].nextOwed = row;
            this->lastOwed_ = row;
          }
        }
        bool hasDebt() const
        {
          return this->lastOwed_ != NONE;
        }
        unsigned lastOwed() const
        {
          return this->lastOwed_;
        }
        unsigned takeOwed()
        {
          const unsigned local = this->rows_[this->lastOwed_].nextOwed;
          if (local == this->lastOwed_)
            this->lastOwed_ = NONE;
          else
            this->rows_[this->lastOwed_].nextOwed = this->rows_[local].nextOwed;
          this->rows_[local].nextOwed = NONE;
          return local;
        }

      private:
        // ObservableList::size() is unsigned short, so every index is below NONE.
        enum
        {
          NONE = USHRT_MAX
        };
        struct Row
        {
          scene::Node *node;
          unsigned short nextOwed;
        };
        static loka::core::LokaAllocationSite site()
        {
          return loka::core::LokaAllocationSite("LazyView", "ItemIndex");
        }
        Row *rows_;
        unsigned short lastOwed_;
        ItemIndex(const ItemIndex &);
        ItemIndex &operator=(const ItemIndex &);
      };

      enum PropsDelivery
      {
        DELIVER_NONE,
        DELIVER_CHANGE,
        DELIVER_WINDOW
      };

      template <class T> struct ItemValue;
      template <class T> struct HomogeneousRows
      {
        typedef LazyViewKey Key;
        static bool validMaximum(unsigned maximum)
        {
          return maximum > 0;
        }
        template <class Canvas, class Props>
        static void append(Canvas &canvas, const Props &, const Key &, unsigned, const T &value)
        {
          canvas << ItemValue<T>(value);
        }
        template <class Props>
        static bool apply(scene::Node *node, const Props &, const Key &, unsigned, const T &value)
        {
          return ItemValue<T>(value).applyPropsToNode(node);
        }
      };

      /** Fixed windows borrow Props directly and carry no measurement or wake ledger. */
      template <class T> struct FixedFamily : HomogeneousRows<T>
      {
        typedef LazyViewProps<T> Props;
        typedef Props Inputs;
        struct EntryChanges
        {
          void applied(bool) {}
          PropsDelivery delivery(bool revisionNotification, core::ListChangeKind kind) const
          {
            if (!revisionNotification)
              return DELIVER_NONE;
            return kind == core::LIST_BATCH ? DELIVER_WINDOW : DELIVER_CHANGE;
          }
          void finish(scene::BoundaryNode &) const {}
        };
        struct ResidentGeometry : ItemIndex
        {
          void reserve(unsigned count)
          {
            this->allocate(count, 0);
          }
          void invalidate() {}
          void binding(const core::ObservableList<T> *) {}
          bool reconcile(const Inputs &, const LazyViewKey &, bool)
          {
            return false;
          }
          bool seed(const Inputs &, const LazyViewKey &, unsigned long, const scene::Scene *)
          {
            return true;
          }
        };
        struct CanvasResidents
        {
          explicit CanvasResidents(LazyGenerationNode<T, FixedFamily> * = 0) {}
          const ResidentPass &prepare(const CanvasPlacement &, ResidentPass &pass) const
          {
            return pass;
          }
        };
        static core::State<unsigned long> *measurementRevision(const scene::Scene *)
        {
          return 0;
        }
        explicit FixedFamily(const Props &) {}
        const Inputs &inputs(const Props &p) const
        {
          return p;
        }
        static const Props &live(const Inputs &p)
        {
          return p;
        }
        static LazyViewKey select(const Props &p,
                                  const core::Frame &viewport,
                                  EntryChanges &,
                                  const core::State<LazyViewKey> &,
                                  const scene::Scene * = 0)
        {
          layout::LazyLayout policy = p.layout;
          policy.itemCount = p.list->size();
          const layout::LazyWindow empty = {0, 0};
          return LazyViewKey(p.list->capacity() > LOKA_LAZYFLEX_MAX_ITEMS ? empty : policy.indicesIn(viewport),
                             p.list->revision().get().structure);
        }
        static CanvasPlacement placement(const Inputs &inputs, unsigned first, const core::Frame &viewport)
        {
          layout::LazyLayout policy = inputs.layout;
          policy.itemCount = inputs.list->size();
          CanvasPlacement result = {policy,
                                    loka::core::Frame(0, 0, viewport.width, viewport.height),
                                    policy.extent(policy.itemCount),
                                    first,
                                    CanvasPlacement::PLACE_RESIDENTS};
          return result;
        }
      };

      template <class T, class Family = FixedFamily<T> >
      struct WindowCanvasProps : scene::NodePropsBase<WindowCanvasProps<T, Family> >, Family::CanvasResidents
      {
        typedef WindowCanvasProps<T, Family> TypeTag;
        typedef WindowCanvasNode<T, Family> NodeType;
        WindowCanvasProps()
            : inputs(0),
              window(),
              viewport(0)
        {
        }
        WindowCanvasProps(const typename Family::Inputs *source,
                          const layout::LazyWindow &range,
                          loka::core::State<loka::core::Frame> *view,
                          LazyGenerationNode<T, Family> *generation)
            : Family::CanvasResidents(generation),
              inputs(source),
              window(range),
              viewport(view)
        {
        }
        bool operator<(const scene::PropsBase &) const
        {
          return false;
        }
        const typename Family::Inputs *inputs;
        layout::LazyWindow window;
        loka::core::State<loka::core::Frame> *viewport;
      };
      /** The Canvas projects absolute content coordinates. ScrollView alone
          translates them; viewport origin is used only by window selection. */
      template <class T, class Family> class WindowCanvasNode : public CanvasNode
      {
      public:
        typedef WindowCanvasProps<T, Family> Props;
        typedef typename Props::TypeTag TypeTag;
        Props props;
        explicit WindowCanvasNode(const Props &p)
            : CanvasNode(CanvasProps()),
              props(p)
        {
        }
        virtual void declareDirtySources(scene::DirtySourceRegistrar &registrar)
        {
          registrar.markDirtyOnChange(this->props.viewport, scene::NODE_DIRTY_LAYOUT);
        }
        virtual const ResidentPass &prepareResidents(const CanvasPlacement &placement, ResidentPass &pass)
        {
          return this->props.prepare(placement, pass);
        }
        virtual CanvasPlacement placement() const
        {
          return Family::placement(*this->props.inputs, this->props.window.first, this->props.viewport->get());
        }
      };
      template <class T, class Family = FixedFamily<T> >
      struct WindowCanvas : scene::NestableNodeDefinition<WindowCanvasProps<T, Family>,
                                                          WindowCanvasNode<T, Family>,
                                                          WindowCanvas<T, Family> >
      {
        typedef scene::
            NestableNodeDefinition<WindowCanvasProps<T, Family>, WindowCanvasNode<T, Family>, WindowCanvas<T, Family> >
                Base;
        explicit WindowCanvas(const scene::CloneShell<WindowCanvas> &shell)
            : Base(shell)
        {
        }
        WindowCanvas()
            : Base(WindowCanvasProps<T, Family>())
        {
        }
        explicit WindowCanvas(const WindowCanvasProps<T, Family> &p)
            : Base(p)
        {
        }
      };
    } // namespace lazy_view_detail

    /** Copied declaration instruction borrowing only the enclosing view owner. */
    template <class T, class Family = lazy_view_detail::FixedFamily<T> >
    struct LazyGenerationProps : scene::NodePropsBase<LazyGenerationProps<T, Family> >
    {
      typedef LazyGenerationProps<T, Family> TypeTag;
      typedef LazyGenerationNode<T, Family> NodeType;
      LazyGenerationProps(const typename Family::Inputs *source,
                          loka::core::State<typename Family::Key> *selection,
                          loka::core::State<loka::core::Frame> *view)
          : inputs(source),
            key(selection),
            viewport(view)
      {
      }
      bool operator<(const scene::PropsBase &) const
      {
        return false;
      }
      const typename Family::Inputs *inputs;
      loka::core::State<typename Family::Key> *key;
      loka::core::State<loka::core::Frame> *viewport;
    };

    namespace lazy_view_detail
    {
      template <class T> struct ItemValue : scene::NodeDefinition<T, typename T::NodeType>
      {
        explicit ItemValue(const T &value)
            : scene::NodeDefinition<T, typename T::NodeType>(value)
        {
          scene::ComponentNodeWithProps<T> *required = static_cast<typename T::NodeType *>(0);
          (void)required;
        }
        typedef ItemValue CloneType;
        virtual scene::NodeDefinitionBase *clone() const
        {
#ifdef TEST_BUILD
          if (loka::testing::refuseLazyItemValueClone())
            return 0;
#endif
          return new (std::nothrow) ItemValue(*this);
        }
      };
    } // namespace lazy_view_detail
    /** One immutable window and its item-local state; no hidden-item seats. */
    template <class T, class Family>
    class LazyGenerationNode : public scene::LazyScopeNode, private Family::ResidentGeometry
    {
    public:
      typedef LazyGenerationProps<T, Family> Props;
      typedef typename Props::TypeTag TypeTag;
      Props props;
      explicit LazyGenerationNode(const Props &p)
          : props(p),
            key_(p.key->get()),
            source_(Family::live(*p.inputs).list),
            content_(this->source_->revision().get().content),
            delivery_(FRESH)
      {
        this->reserve(this->matches(*this->source_) ? this->key_.window.count : 0);
      }
      virtual void declareScope(scene::NodeComposition &c)
      {
        typedef lazy_view_detail::WindowCanvasProps<T, Family> CanvasPropsType;
        const layout::LazyWindow &window = this->key_.window;
        if (!this->matches(*this->source_)
            || !this->seed(*this->props.inputs, this->key_, this->content_, this->componentContext()->scene()))
        {
          scene::Scene *scene = this->componentContext()->scene();
          if (scene)
            scene->requestLayoutAfterRun();
          return;
        }
        if (window.count && !this->allocated())
        {
          this->asStateOwner()->noteStateAllocationFailure();
          return;
        }
        lazy_view_detail::WindowCanvas<T, Family> canvas(
            CanvasPropsType(this->props.inputs, window, this->props.viewport, this));
        for (unsigned i = 0; i < window.count; ++i)
          Family::append(canvas,
                         Family::live(*this->props.inputs),
                         this->key_,
                         i,
                         this->source_->at(static_cast<unsigned short>(window.first + i)).value);
        if (canvas.childrenCount() != window.count)
          return;
        c.declare(canvas);
      }
      virtual void attachNode(scene::NodeComposition &)
      {
        scene::Node *fragment = this->childrenHead();
        scene::Node *canvas = fragment ? fragment->asNestable()->childrenHead() : 0;
        if (!canvas)
          return;
        this->invalidate();
        this->capture(canvas->asNestable()->childrenHead());
        // A reattached (parked) generation may have missed edits while parked:
        // owe the whole window; the owner's compose tail services it.
        if (this->delivery_ != FRESH)
          this->owe(0, this->key_.window.count);
      }

    private:
      friend struct Family::CanvasResidents;
      friend class lazy_view_detail::WindowOwner<T, Family>;
      typedef loka::core::ObservableList<T> List;
      enum Delivery
      {
        FRESH,
        READY,
        WALKING
      };

      bool matches(const List &list) const
      {
        const layout::LazyWindow &window = this->key_.window;
        return Family::live(*this->props.inputs).list == &list && this->props.key->get() == this->key_
               && list.revision().get().structure == this->key_.structure && window.first <= list.size()
               && window.count <= unsigned(list.size() - window.first);
      }

      /** An empty range services install or carried debt. The saved tail bounds
          this pass. A nested edit of a consumed row appends behind that tail. */
      void serviceDelivery(unsigned first, unsigned end, scene::Scene *scene, typename Family::EntryChanges &changes)
      {
        const List &list = *Family::live(*this->props.inputs).list;
        if (!this->matches(list))
          return;
        const layout::LazyWindow &window = this->key_.window;
        const unsigned limit = window.first + window.count;
        const bool composeTail = first == end;
        const bool carried = this->hasDebt();
        // A rebind during candidate attach can reach the outgoing root alone.
        if (this->delivery_ == FRESH)
          this->binding(&list);
        if (this->delivery_ == FRESH && (this->source_ != &list || this->content_ != list.revision().get().content))
        {
          first = window.first;
          end = limit;
        }
        if (first < window.first)
          first = window.first;
        if (end > limit)
          end = limit;
        if (first < end)
          this->owe(first - window.first, end - window.first);
        if (this->delivery_ == WALKING || (carried && !composeTail))
          return;

        if (!this->hasDebt())
        {
          this->delivery_ = READY;
          changes.applied(this->reconcile(*this->props.inputs, this->key_, true));
          return;
        }
        this->delivery_ = WALKING;
        const unsigned last = this->lastOwed();
        while (this->hasDebt() && this->matches(list))
        {
          const unsigned local = this->takeOwed();
          scene::Node *row = this->at(local);
          this->invalidate();
          const bool applied = Family::apply(row,
                                             Family::live(*this->props.inputs),
                                             this->key_,
                                             local,
                                             list.at(static_cast<unsigned short>(window.first + local)).value);
          assert(applied && "LazyView rows must accept their declared component Props");
          changes.applied(applied);
          if (local == last)
            break;
        }
        if (!this->matches(list))
          this->owe(0, window.count);
        this->delivery_ = READY;
        if (!this->hasDebt() && this->matches(list))
          changes.applied(this->reconcile(*this->props.inputs, this->key_, true));
        if (this->hasDebt() && scene)
          scene->requestLayoutAfterRun();
      }

      const typename Family::Key key_;
      const List *const source_;
      const unsigned long content_;
      Delivery delivery_;
    };

    namespace lazy_view_detail
    {
      /** The boundary selects from the source and combines the layout edges of each entry.
          LazyScope owns replacement and retry. Each generation prepares only its own residents. */
      template <class T, class Family>
      class WindowOwner : public scene::StdCompositionBoundaryNodeBase<typename Family::Props>, private Family
      {
        typedef scene::StdCompositionBoundaryNodeBase<typename Family::Props> Base;
        typedef typename Family::EntryChanges EntryChanges;
        friend class loka::testing::LazyViewAccess;
        friend class loka::testing::LazyViewComposeAccess;

      public:
        explicit WindowOwner(const typename Family::Props &p)
            : Base(p),
              Family(this->props),
              viewport_(),
              selection_()
        {
          this->declareWindowStates(this->selection_);
        }
        virtual bool flushViewDirtyImmediately(scene::NodeDirtyFlags) const
        {
          return false;
        }
        virtual void composeWithContext(scene::ComponentContext &context, scene::ComposeEvent event)
        {
          Base::composeWithContext(context, event);
          if (event == scene::COMPOSE_EVENT_DETACH)
            return;
          this->serviceDelivery(0, 0);

          scene::IBranchSeatDefinition *seat = this->generationSeat();
          if (seat && seat->seatReservation() && seat->seatReservation()->request().waiting() && this->getScene())
            this->getScene()->requestLayoutAfterRun();
        }

        virtual void declareBindings(scene::BindingToken &token)
        {
          if (!this->hasWindowStates())
            return;
          if (this->props.viewport)
            token.watch(*this->props.viewport, this, &WindowOwner::viewportChanged, false);
          core::State<unsigned long> *revision = Family::measurementRevision(this->getScene());
          if (revision)
            token.watch(*revision, this, &WindowOwner::viewportChanged, false);
          // Observation changes registrations, never the borrowed revision fact.
          token.watch(const_cast<loka::core::State<loka::core::ListRevision> &>(this->props.list->revision()),
                      this,
                      &WindowOwner::revisionChanged,
                      false);
          // Props binding windows also cover changed geometry/list with an equal key.
          EntryChanges changes;
          if (this->installed())
            this->installed()->binding(this->props.list);
          this->selectWindow(changes);
          this->serviceDelivery(0, this->props.list->size(), changes);
          changes.finish(*this);
        }
        virtual void composeNode(scene::NodeComposition &c)
        {
          if (!this->hasWindowStates() || !this->props.recipe.admitted()
              || this->props.list->capacity() > LOKA_LAZYFLEX_MAX_ITEMS)
            return;
          c.declare(scene::LazyScope(*this->selection_.state(),
                                     LazyGenerationProps<T, Family>(
                                         &this->inputs(this->props), this->selection_.state(), this->viewport_.state()),
                                     lazy_view_detail::WindowReservation<T, Family>(*this, this->props.recipe)));
        }

      private:
        bool hasWindowStates() const
        {
          return this->viewport_.state() && this->selection_.state();
        }
        void declareWindowStates(scene::NodeState<LazyViewKey> &selection)
        {
          this->declareStates(2).state(this->viewport_, core::Frame()).state(selection, LazyViewKey());
        }
        template <class Key> void declareWindowStates(scene::NodeState<Key> &selection)
        {
          // The packed key exceeds the batch initializer's inline storage.
          this->state(this->viewport_, core::Frame());
          this->state(selection, Key());
        }
        scene::IBranchSeatDefinition *generationSeat()
        {
          scene::NodeDefinitionBase *definition = this->composition().root();
          return definition ? definition->asBranchSeatDefinition() : 0;
        }
        LazyGenerationNode<T, Family> *installed()
        {
          return static_cast<LazyGenerationNode<T, Family> *>(this->childrenHead());
        }
        void reconcileInstalled(EntryChanges &changes)
        {
          LazyGenerationNode<T, Family> *root = this->installed();
          if (root)
            changes.applied(root->reconcile(this->inputs(this->props), root->key_, false));
        }
        bool selectWindow(EntryChanges &changes)
        {
          scene::IBranchSeatDefinition *seat = this->generationSeat();
          const bool wasPending = seat && seat->needsBranchDeclaration();
          const core::Frame viewport = this->props.viewport ? this->props.viewport->get() : core::Frame();
          const typename Family::Key key =
              this->select(this->props, viewport, changes, *this->selection_.state(), this->getScene());
          this->reconcileInstalled(changes);
          loka::core::StateTrackerGuard guard(this->asStateOwner()->tracker());
          this->viewport_.set(viewport);
          this->selection_.set(key);
          return wasPending;
        }
        void viewportChanged()
        {
          this->observedInputChanged(false);
        }
        void revisionChanged()
        {
          this->observedInputChanged(true);
        }
        void observedInputChanged(bool revisionNotification)
        {
          EntryChanges changes;
          const core::ListChange change = this->props.list->revision().get().change;
          const bool wasPending = this->selectWindow(changes);
          const PropsDelivery delivery = changes.delivery(revisionNotification, change.kind);
          if (wasPending || delivery == DELIVER_WINDOW)
            this->serviceDelivery(0, this->props.list->size(), changes);
          else if (delivery == DELIVER_CHANGE)
            this->serviceDelivery(change.first, change.first + change.count, changes);
          changes.finish(*this);
        }
        void serviceDelivery(unsigned first, unsigned end)
        {
          EntryChanges changes;
          this->reconcileInstalled(changes);
          this->serviceDelivery(first, end, changes);
          changes.finish(*this);
        }
        void serviceDelivery(unsigned first, unsigned end, EntryChanges &changes)
        {
          scene::IBranchSeatDefinition *seat = this->generationSeat();
          // Mixed structure/content and refused replacement belong to the next generation.
          if (!seat || seat->needsBranchDeclaration())
            return;
          LazyGenerationNode<T, Family> *generation =
              static_cast<LazyGenerationNode<T, Family> *>(this->childrenHead());
          if (generation)
            generation->serviceDelivery(first, end, this->getScene(), changes);
        }
        scene::NodeState<loka::core::Frame> viewport_;
        scene::NodeState<typename Family::Key> selection_;
      };

    } // namespace lazy_view_detail
    template <class T> class LazyViewNode : public lazy_view_detail::WindowOwner<T, lazy_view_detail::FixedFamily<T> >
    {
    public:
      explicit LazyViewNode(const LazyViewProps<T> &p)
          : lazy_view_detail::WindowOwner<T, lazy_view_detail::FixedFamily<T> >(p)
      {
      }
    };

    namespace scene
    {
      template <class NodeT, class T> struct NodePropsCompatibility<NodeT, LazyViewProps<T> >
      {
        static bool accepts(const NodeT *node, const LazyViewProps<T> &props)
        { return node->props.recipe == props.recipe; }
      };
    }

    template <class T> struct LazyView : scene::BoundaryDefinition<LazyViewProps<T>, LazyViewNode<T> >
    {
      typedef scene::BoundaryDefinition<LazyViewProps<T>, LazyViewNode<T> > Base;
      template <class List>
      LazyView(const loka::core::ObservableList<T> &list, const layout::LazyLayout &policy,
               reservation::SeatNodes<List> nodes, unsigned maximum)
          : Base(LazyViewProps<T>(list, nodes, maximum, policy))
      {
      }
      LazyView &viewport(loka::core::State<loka::core::Frame> &value)
      {
        this->props.viewport = &value;
        return *this;
      }
    };
    /** Axis defaults for the fixed-grid policy, with no extra runtime box. */
    template <class T> struct LazyGrid : LazyView<T>
    {
      template <class List>
      LazyGrid(const loka::core::ObservableList<T> &list, StackAxis axis,
               reservation::SeatNodes<List> nodes, unsigned maximum)
          : LazyView<T>(list, layout::FixedGrid(1, 1, 1, 0, axis), nodes, maximum)
      {
      }
      LazyGrid &cells(short width, short height)
      {
        this->props.layout.cellWidth = width;
        this->props.layout.cellHeight = height;
        return *this;
      }
      LazyGrid &wrap(unsigned short count)
      {
        this->props.layout.wrap = count;
        return *this;
      }
      LazyGrid &margin(unsigned short count)
      {
        this->props.layout.margin = count;
        return *this;
      }
      LazyGrid &viewport(loka::core::State<loka::core::Frame> &value)
      {
        this->props.viewport = &value;
        return *this;
      }
    };
    template <class T, class List> inline LazyGrid<T> LazyColumn(const loka::core::ObservableList<T> &list,
                                                               reservation::SeatNodes<List> nodes, unsigned maximum)
    {
      return LazyGrid<T>(list, STACK_AXIS_COLUMN, nodes, maximum);
    }
    template <class T, class List> inline LazyGrid<T> LazyRow(const loka::core::ObservableList<T> &list,
                                                               reservation::SeatNodes<List> nodes, unsigned maximum)
    {
      return LazyGrid<T>(list, STACK_AXIS_ROW, nodes, maximum);
    }
  } // namespace app
} // namespace loka
#endif
