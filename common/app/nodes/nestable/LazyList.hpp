#ifndef LOKA_APP_NODES_NESTABLE_LAZY_LIST_HPP
#define LOKA_APP_NODES_NESTABLE_LAZY_LIST_HPP

#include "app/nodes/nestable/LazyView.hpp"
#include "app/layout/LazySpans.hpp"

namespace loka
{
  namespace app
  {
    /** Width available to one vertical list item, in layout coordinates. */
    struct LazyItemOffer
    {
      int width;
    };
    template <class T> class LazyListNode;
    namespace lazy_view_detail
    {
      template <class T> class ListFamily;
      /** Height is a synchronous, pure function of the compared Props and offer. */
      template <class T> struct ItemHeight
      {
        static void require()
        {
          int (T::*member)(const LazyItemOffer &) const = &T::lazyHeight;
          (void)member;
        }
        static int read(const T &value, int width)
        {
          const LazyItemOffer offer = {width};
          return value.lazyHeight(offer);
        }
      };
    } // namespace lazy_view_detail

    /** Borrows the ancestor's list attachment and optional viewport. */
    template <class T> struct LazyListProps : scene::NodePropsBase<LazyListProps<T> >
    {
      typedef LazyListProps TypeTag;
      typedef LazyListNode<T> NodeType;
      template <class List>
      LazyListProps(const core::ObservableList<T> &source, reservation::SeatNodes<List> nodes, unsigned maximum)
          : recipe(nodes, maximum),
            list(&source),
            viewport(0),
            margin(1)
      {
        lazy_view_detail::ItemHeight<T>::require();
      }
      bool operator<(const scene::PropsBase &rhs) const
      {
        if (rhs.propsTypeId() != this->propsTypeId())
          return false;
        const LazyListProps &p = static_cast<const LazyListProps &>(rhs);
        if (!(this->recipe == p.recipe))
          return this->recipe < p.recipe;
        if (this->list != p.list)
          return std::less<const core::ObservableList<T> *>()(this->list, p.list);
        if (this->viewport != p.viewport)
          return std::less<core::State<core::Frame> *>()(this->viewport, p.viewport);
        return this->margin < p.margin;
      }
      lazy_view_detail::WindowRecipe<T, lazy_view_detail::ListFamily<T> > recipe;
      const core::ObservableList<T> *list;
      core::State<core::Frame> *viewport;
      unsigned short margin;
    };

    namespace lazy_view_detail
    {
      /** Edges belong to one owner entry, including successful applies before a redirect. */
      class EntryChanges
      {
      public:
        EntryChanges()
            : layout_(false),
              delivery_(DELIVER_NONE)
        {
        }
        void applied(bool edge)
        {
          this->layout_ |= edge;
        }
        void setDelivery(PropsDelivery delivery)
        {
          this->delivery_ = delivery;
        }
        PropsDelivery delivery(bool, core::ListChangeKind) const
        {
          return this->delivery_;
        }
        void finish(scene::BoundaryNode &owner) const
        {
          if (this->layout_)
            owner.markViewDirty(scene::NODE_DIRTY_LAYOUT);
        }

      private:
        bool layout_;
        PropsDelivery delivery_;
      };

      template <class T> struct ListRows : HomogeneousRows<T>
      {
        typedef LazyViewKey Key;
        static int sourceHeight(const LazyListProps<T> &, const T &row, int width)
        {
          return ItemHeight<T>::read(row, width);
        }
        static int residentHeight(const scene::Node *node, const Key &, unsigned, int width)
        {
          const scene::ComponentNodeWithProps<T> *row = static_cast<const typename T::NodeType *>(node);
          return ItemHeight<T>::read(row->props, width);
        }
        static Key selection(const LazyListProps<T> &, const LazyViewKey &prefix, bool, const core::State<Key> &)
        {
          return prefix;
        }
      };

      /** One prefix allocation and external admission sequence per mounted owner. */
      template <class T, class Props = LazyListProps<T>, class Rows = ListRows<T> > class ListGeometry
      {
        typedef layout::LazySpans Spans;
        typedef Spans::Stamp Stamp;
        static Stamp stamp(const Props &p, int width)
        {
          const core::ListRevision &r = p.list->revision().get();
          Stamp s = {p.list, r.structure, r.content, width, p.list->size()};
          return s;
        }
        struct Input
        {
          Stamp measurement;
          unsigned capacity;
          const core::State<core::Frame> *binding;
          core::Frame viewport;
          unsigned short margin;
          bool operator==(const Input &other) const
          {
            return measurement == other.measurement && capacity == other.capacity && binding == other.binding
                   && viewport == other.viewport && margin == other.margin;
          }
        };

      public:
        explicit ListGeometry(const Props &p)
            : props_(p),
              last_(),
              serial_(0)
        {
        }
        const Props &liveProps() const
        {
          return this->props_;
        }
        layout::LazyExtent extent() const
        {
          return this->spans_.extent();
        }
        bool seed(const LazyViewKey &key, unsigned long content, int &base) const
        {
          const Props &p = this->props_;
          if (p.list->revision().get().content != content)
            return false;
          if (!key.window.count)
            return true;
          return this->spans_.base(stamp(p, p.viewport ? p.viewport->get().width : 0), key.window.first, base);
        }
        bool currentBase(const LazyViewKey &key, int &base) const
        {
          const Stamp *s = this->spans_.completedStamp();
          return s && s->list == this->props_.list && s->structure == key.structure && key.window.first <= s->length
                 && key.window.count <= s->length - key.window.first
                 && (!key.window.count || this->spans_.base(*s, key.window.first, base));
        }
        typename Rows::Key
        select(const core::Frame &view, EntryChanges &changes, const core::State<typename Rows::Key> &prior)
        {
          const Props &p = this->props_;
          const Input sample = {stamp(p, view.width), p.list->capacity(), p.viewport, view, p.margin};
          const Stamp *completed = this->spans_.completedStamp();
          const bool unchanged = completed && *completed == sample.measurement;
          if (!(sample == this->last_))
          {
            changes.setDelivery(
                publicationDelivery(this->last_.measurement, sample.measurement, p.list->revision().get().change.kind));
            changes.applied(this->last_.measurement.width != view.width);
            this->last_ = sample;
            ++this->serial_;
            this->syncSpans(sample, changes);
          }
          const LazyViewKey prefix(this->spans_.indicesIn(view, p.margin), sample.measurement.structure);
          return Rows::selection(p, prefix, unchanged, prior);
        }

      private:
        // Either watch can be first to sample a publication.
        static PropsDelivery publicationDelivery(const Stamp &previous, const Stamp &next, core::ListChangeKind kind)
        {
          if (previous.list != next.list)
            return DELIVER_WINDOW;
          if (previous.structure == next.structure && previous.content == next.content)
            return DELIVER_NONE;
          if (kind == core::LIST_BATCH)
            return DELIVER_WINDOW;
          const bool update = kind == core::LIST_UPDATE;
          if (next.structure == previous.structure + !update && next.content == previous.content + update)
            return DELIVER_CHANGE;
          return DELIVER_WINDOW;
        }

        int height(unsigned index, int width) const
        {
          return Rows::sourceHeight(
              this->props_, this->props_.list->at(static_cast<unsigned short>(index)).value, width);
        }

        void syncSpans(const Input &input, EntryChanges &changes)
        {
          Stamp next = input.measurement;
          if (input.capacity > LOKA_LAZYFLEX_MAX_ITEMS)
            next.list = 0;
          const Stamp previous = this->spans_.completedStamp() ? *this->spans_.completedStamp() : Stamp();
          if (previous.list && previous == next)
            return;
          const core::ListChange change = this->props_.list->revision().get().change;
          Spans::Result result = Spans::REBUILD;
          // Spans checks the exact predecessor. If it asks for a rebuild, reuse
          // the sampled row there so a missed publication still costs at most N.
          unsigned sampled = next.length;
          int height = 0;
          if (previous.list && previous.list == next.list && previous.width == next.width && change.count == 1)
          {
            if ((change.kind == core::LIST_INSERT || change.kind == core::LIST_UPDATE) && change.first < next.length)
            {
              sampled = change.first;
              height = this->height(sampled, next.width);
              if (change.kind == core::LIST_INSERT)
                result = this->spans_.insert(previous, next, sampled, height);
              else
                result = this->spans_.update(previous, next, sampled, height);
            }
            else if (change.kind == core::LIST_REMOVE)
              result = this->spans_.remove(previous, next, change.first);
          }
          if (result.action == Spans::REBUILD)
          {
            result = this->spans_.begin(next, input.capacity, this->serial_);
            if (result.action == Spans::BUILDING)
            {
              for (unsigned i = 0; i < next.length; ++i)
                if (!this->spans_.append(i == sampled ? height : this->height(i, next.width)))
                  break;
              result = this->spans_.finish();
            }
          }
          changes.applied(result.extentChanged);
        }
        const Props &props_;
        Spans spans_;
        Input last_;
        unsigned long serial_;
      };

      template <class T, class P, class Rows, class Family>
      class VariableFamily : public ListGeometry<T, P, Rows>, public Rows
      {
      public:
        typedef P Props;
        typedef ListGeometry<T, P, Rows> Inputs;
        typedef typename Rows::Key Key;
        typedef lazy_view_detail::EntryChanges EntryChanges;
        /** The index owns the backing block until after the local slice dies. */
        class ResidentGeometry : public ItemIndex
        {
        protected:
          ResidentGeometry()
              : adopted_(0),
                replaying_(false),
                base_(0),
                preparedWidth_(0),
                active_(0)
          {
          }
          void reserve(unsigned count)
          {
            this->allocate(count, &this->slice_);
          }
          bool seed(const Inputs &inputs, const LazyViewKey &key, unsigned long content)
          {
            if (!inputs.seed(key, content, this->base_))
              return false;
            this->adopted_ = inputs.liveProps().list;
            return true;
          }
          void binding(const core::ObservableList<T> *source)
          {
            if (source != this->adopted_)
              this->replaying_ = true;
          }
          bool reconcile(const Inputs &inputs, const LazyViewKey &key, bool settled)
          {
            const core::ObservableList<T> *source = inputs.liveProps().list;
            if (!settled && (this->replaying_ || this->adopted_ != source))
              return false;
            int base = this->base_;
            if (!inputs.currentBase(key, base))
              return false;
            const bool moved = base != this->base_;
            this->base_ = base;
            this->adopted_ = source;
            this->replaying_ = false;
            return moved;
          }
          void invalidate()
          {
            this->preparedWidth_ = 0;
          }
          const ResidentPass &prepare(
              const CanvasPlacement &placement, ResidentPass &pass, const Key &key, scene::Scene *scene, bool reusable)
          {
            const unsigned count = key.window.count;
            if (this->active_)
              return this->active_->borrow();
            const int width = placement.viewport.width;
            if (!layout::span_detail::dimension(width))
              return pass;
            if (this->preparedWidth_ != width)
            {
              this->slice_.begin(count);
              for (unsigned i = 0; i < count; ++i)
              {
                if (!this->slice_.append(Rows::residentHeight(this->at(i), key, i, width)))
                  break;
              }
              this->slice_.finish();
              this->preparedWidth_ = reusable ? width : 0;
            }
            pass.open(this->active_, scene, this->slice_, this->base_, placement, count);
            return pass;
          }

        private:
          const core::ObservableList<T> *adopted_;
          bool replaying_;
          int base_;
          layout::LazySlice slice_;
          int preparedWidth_;
          ResidentPass *active_;
        };
        struct CanvasResidents
        {
          typedef LazyGenerationNode<T, Family> Generation;
          explicit CanvasResidents(Generation *root = 0)
              : root_(root)
          {
          }
          const ResidentPass &prepare(const CanvasPlacement &placement, ResidentPass &pass) const
          {
            return this->root_ ? this->root_->prepare(placement,
                                                      pass,
                                                      this->root_->key_,
                                                      this->root_->stateOwner_.scene(),
                                                      this->root_->delivery_ != Generation::WALKING)
                               : pass;
          }

        private:
          Generation *root_;
        };
        explicit VariableFamily(const Props &p)
            : Inputs(p)
        {
        }
        const Inputs &inputs(const Props &) const
        {
          return *this;
        }
        Key select(const Props &p, const core::Frame &view, EntryChanges &changes, const core::State<Key> &prior)
        {
          return p.recipe.admitted() ? Inputs::select(view, changes, prior) : Key();
        }
        static const Props &live(const Inputs &inputs)
        {
          return inputs.liveProps();
        }
        static CanvasPlacement placement(const Inputs &inputs, unsigned first, const core::Frame &viewport)
        {
          CanvasPlacement result = {layout::FixedGrid(1, 1),
                                    core::Frame(0, 0, viewport.width, viewport.height),
                                    inputs.extent(),
                                    first,
                                    CanvasPlacement::PLACE_VARIABLE_RESIDENTS};
          return result;
        }
      };
      template <class Props> bool acceptsVariableRecipe(const Props &current, const Props &p, bool declared)
      {
        return current.recipe == p.recipe
               && (current.list->capacity() <= LOKA_LAZYFLEX_MAX_ITEMS || declared
                   || p.list->capacity() > LOKA_LAZYFLEX_MAX_ITEMS);
      }
      template <class T> class ListFamily : public VariableFamily<T, LazyListProps<T>, ListRows<T>, ListFamily<T> >
      {
      public:
        explicit ListFamily(const LazyListProps<T> &p)
            : VariableFamily<T, LazyListProps<T>, ListRows<T>, ListFamily<T> >(p)
        {
        }
      };
    } // namespace lazy_view_detail

    template <class T> class LazyListNode : public lazy_view_detail::WindowOwner<T, lazy_view_detail::ListFamily<T> >
    {
    public:
      explicit LazyListNode(const LazyListProps<T> &p)
          : lazy_view_detail::WindowOwner<T, lazy_view_detail::ListFamily<T> >(p)
      {
      }
      bool accepts(const LazyListProps<T> &p) const
      {
        return lazy_view_detail::acceptsVariableRecipe(this->props, p, this->composition().root() != 0);
      }
    };
    namespace scene
    {
      template <class NodeT, class T> struct NodePropsCompatibility<NodeT, LazyListProps<T> >
      {
        static bool accepts(const NodeT *node, const LazyListProps<T> &p)
        {
          return node->accepts(p);
        }
      };
    } // namespace scene

    template <class T> struct LazyListDefinition : scene::BoundaryDefinition<LazyListProps<T>, LazyListNode<T> >
    {
      typedef scene::BoundaryDefinition<LazyListProps<T>, LazyListNode<T> > Base;
      explicit LazyListDefinition(const LazyListProps<T> &p)
          : Base(p)
      {
      }
      LazyListDefinition &margin(unsigned short value)
      {
        this->props.margin = value;
        return *this;
      }
      LazyListDefinition &viewport(core::State<core::Frame> &value)
      {
        this->props.viewport = &value;
        return *this;
      }
    };
    /** Vertical window of components measured from their Props at the offered width. */
    template <class T, class List>
    LazyListDefinition<T>
    LazyList(const core::ObservableList<T> &source, reservation::SeatNodes<List> nodes, unsigned maximum)
    {
      return LazyListDefinition<T>(LazyListProps<T>(source, nodes, maximum));
    }
  } // namespace app
} // namespace loka
#endif
