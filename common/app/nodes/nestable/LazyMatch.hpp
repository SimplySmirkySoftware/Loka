#ifndef LOKA_APP_NODES_NESTABLE_LAZY_MATCH_HPP
#define LOKA_APP_NODES_NESTABLE_LAZY_MATCH_HPP

#include "app/nodes/nestable/LazyList.hpp"
#include <cstring>

namespace loka
{
  namespace testing
  {
    class LazyMatchKeyAccess;
  }
  namespace app
  {
    namespace lazy_view_detail
    {
      template <class Row, class Arms> struct MatchRows;
      template <class Row, class Arms> class MatchFamily;

      template <class K> const K &kindOperand(); // Only used in unevaluated expressions.
      template <class K> void assignKind(K &to, const K &from)
      {
        to = from;
      }
      template <class K> K copyKind(const K &from)
      {
        return from;
      }

      template <class Row, class K> void requireKind(K (Row::*)() const)
      {
        // A kind is a copyable, assignable value whose less-than result works as
        // a condition; form the expressions without requiring a default constructor.
        (void)sizeof(const K *);
        (void)sizeof(kindOperand<K>() < kindOperand<K>() ? true : false);
        void (*assign)(K &, const K &) = &assignKind<K>; // instantiates the assignment
        (void)assign;
        K (*copy)(const K &) = &copyKind<K>; // and the copy from a const value
        (void)copy;
      }

      template <class Row, class U> void requireProjection()
      {
        scene::ComponentNodeWithProps<U> *component = static_cast<typename U::NodeType *>(0);
        scene::NodePropsBase<U> *identity = static_cast<U *>(0);
        (void)identity;
        (void)component;
        (void)sizeof(U(*static_cast<const Row *>(0)));
        ItemHeight<U>::require();
      }

      struct NoArms
      {
        enum
        {
          count = 0,
          terminal = false
        };
        template <class Row> static void require()
        {
          requireKind(&Row::lazyKind);
        }
        template <class K> bool classify(const K &, unsigned &) const
        {
          return false;
        }
        static int compare(const NoArms &)
        {
          return 0;
        }
        template <class Op> static int dispatch(unsigned, const Op &)
        {
          return 0;
        }
      };

      template <class Previous, class U> struct ArmLink
      {
        typedef char extendible_prefix[(Previous::count < 8 && !Previous::terminal) ? 1 : -1];
        enum
        {
          count = Previous::count + 1
        };
        explicit ArmLink(const Previous &p)
            : previous(p)
        {
        }
        template <class Row> static void require()
        {
          Previous::template require<Row>();
          requireProjection<Row, U>();
        }
        template <class Op> static int dispatch(unsigned ordinal, const Op &operation)
        {
          return ordinal == Previous::count ? operation.template run<U>() : Previous::dispatch(ordinal, operation);
        }
        Previous previous;
      };

      template <class Previous, class K, class U> struct Case : ArmLink<Previous, U>
      {
        enum
        {
          terminal = false
        };
        Case(const Previous &p, const K &value)
            : ArmLink<Previous, U>(p),
              kind(value)
        {
        }
        template <class Row> static void require()
        {
          K (Row::*member)() const = &Row::lazyKind;
          requireKind(member);
          ArmLink<Previous, U>::template require<Row>();
        }
        bool classify(const K &value, unsigned &ordinal) const
        {
          if (this->previous.classify(value, ordinal))
            return true;
          if (value < this->kind)
            return false;
          if (this->kind < value)
            return false;
          ordinal = Previous::count;
          return true;
        }
        int compare(const Case &other) const
        {
          const int prefix = this->previous.compare(other.previous);
          if (prefix)
            return prefix;
          if (this->kind < other.kind)
            return -1;
          return other.kind < this->kind ? 1 : 0;
        }
        K kind;
      };

      template <class Previous, class U> struct Otherwise : ArmLink<Previous, U>
      {
        enum
        {
          terminal = true
        };
        explicit Otherwise(const Previous &p)
            : ArmLink<Previous, U>(p)
        {
        }
        template <class K> bool classify(const K &value, unsigned &ordinal) const
        {
          if (!this->previous.classify(value, ordinal))
            ordinal = Previous::count;
          return true;
        }
        int compare(const Otherwise &other) const
        {
          return this->previous.compare(other.previous);
        }
      };
    } // namespace lazy_view_detail

    /** Immutable range, structure revision and selected arm of each resident. */
    class LazyMatchKey : public LazyViewKey
    {
    public:
      LazyMatchKey()
          : ordinals_()
      {
      }
      bool operator==(const LazyMatchKey &other) const
      {
        return LazyViewKey::operator==(other)
               && std::memcmp(this->ordinals_, other.ordinals_, sizeof(this->ordinals_)) == 0;
      }
      bool operator!=(const LazyMatchKey &other) const
      {
        return !(*this == other);
      }
      unsigned ordinal(unsigned local) const
      {
        assert(local < this->window.count && local < 64);
        return (this->ordinals_[local / 2] >> (4 * (local % 2))) & 15U;
      }

    private:
      friend class loka::testing::LazyMatchKeyAccess;
      template <class Row, class Arms> friend struct lazy_view_detail::MatchRows;
      explicit LazyMatchKey(const LazyViewKey &prefix)
          : LazyViewKey(prefix),
            ordinals_()
      {
      }
      void pack(unsigned local, unsigned ordinal)
      {
        this->ordinals_[local / 2] |= static_cast<unsigned char>(ordinal << (4 * (local % 2)));
      }
      unsigned char ordinals_[32];
    };

    template <class Row, class Arms> class LazyMatchNode;
    /** The list and viewport are borrowed; mapping and reservation recipe are values. */
    template <class Row, class Arms> struct LazyMatchProps : scene::NodePropsBase<LazyMatchProps<Row, Arms> >
    {
      typedef LazyMatchProps TypeTag;
      typedef LazyMatchNode<Row, Arms> NodeType;
      template <class Seats>
      LazyMatchProps(const core::ObservableList<Row> &rows,
                     reservation::SeatNodes<Seats> seats,
                     unsigned maximum,
                     const Arms &mapping)
          : recipe(seats, maximum),
            arms(mapping),
            list(&rows),
            viewport(0),
            margin(1)
      {
        typedef char nonempty_mapping[Arms::count > 0 && Arms::count <= 8 ? 1 : -1];
        (void)sizeof(nonempty_mapping);
        Arms::template require<Row>();
      }
      bool operator<(const scene::PropsBase &rhs) const
      {
        if (rhs.propsTypeId() != this->propsTypeId())
          return false;
        const LazyMatchProps &p = static_cast<const LazyMatchProps &>(rhs);
        if (!(this->recipe == p.recipe))
          return this->recipe < p.recipe;
        const int mapping = this->arms.compare(p.arms);
        if (mapping)
          return mapping < 0;
        if (this->list != p.list)
          return std::less<const core::ObservableList<Row> *>()(this->list, p.list);
        if (this->viewport != p.viewport)
          return std::less<core::State<core::Frame> *>()(this->viewport, p.viewport);
        return this->margin < p.margin;
      }
      lazy_view_detail::WindowRecipe<Row, lazy_view_detail::MatchFamily<Row, Arms> > recipe;
      Arms arms;
      const core::ObservableList<Row> *list;
      core::State<core::Frame> *viewport;
      unsigned short margin;
    };

    namespace lazy_view_detail
    {
      template <class Row, class Arms> struct MatchRows
      {
        typedef LazyMatchProps<Row, Arms> Props;
        typedef LazyMatchKey Key;
        static bool validMaximum(unsigned maximum)
        {
          return maximum >= 1 && maximum <= 64;
        }
        static bool classify(const Arms &arms, const Row &row, unsigned &ordinal)
        {
          return arms.classify(row.lazyKind(), ordinal);
        }
        static Key selection(const Props &p, const LazyViewKey &prefix, bool unchanged, const core::State<Key> &prior)
        {
          if (!p.recipe.admitted() || prefix.window.count > p.recipe.maximum())
            return Key(prefix);
          if (unchanged && prefix == prior.getRef())
            return prior.getRef();
          Key key(prefix);
          for (unsigned j = 0; j < key.window.count; ++j)
          {
            unsigned ordinal;
            if (!classify(p.arms, p.list->at(static_cast<unsigned short>(key.window.first + j)).value, ordinal))
            {
              assert(false && "A measured row must select an arm");
              return Key();
            }
            key.pack(j, ordinal);
          }
          return key;
        }
        /** One arm dispatch per evaluated row, using the classified source or installed ordinal. */
        template <class Reader> struct ArmMeasurement
        {
          Reader reader;
          unsigned ordinal;
          struct Dispatch
          {
            const Reader &reader;
            const LazyItemOffer &offer;
            template <class U> int run() const
            {
              return this->reader.template height<U>(this->offer);
            }
          };
          int lazyHeight(const LazyItemOffer &offer) const
          {
            const Dispatch call = {this->reader, offer};
            return Arms::dispatch(this->ordinal, call);
          }
        };
        struct SourceHeight
        {
          const Row &row;
          template <class U> int height(const LazyItemOffer &offer) const
          {
            const U projected(this->row);
            return projected.lazyHeight(offer);
          }
        };
        static bool
        sourceHeight(const Props &p, const Row &row, int width, const scene::Scene *scene, int &height, bool &reusable)
        {
          unsigned ordinal;
          if (!classify(p.arms, row, ordinal))
          {
            height = 0;
            return true;
          }
          const ArmMeasurement<SourceHeight> measure = {{row}, ordinal};
          return ItemHeight<ArmMeasurement<SourceHeight> >::read(measure, width, scene, height, reusable);
        }
        template <class Canvas> struct Append
        {
          Canvas &canvas;
          const Row &row;
          template <class U> int run() const
          {
            this->canvas << ItemValue<U>(U(this->row));
            return 1;
          }
        };
        template <class Canvas>
        static void append(Canvas &canvas, const Props &, const Key &key, unsigned local, const Row &row)
        {
          const Append<Canvas> operation = {canvas, row};
          Arms::dispatch(key.ordinal(local), operation);
        }
        template <class U> static bool acceptsType(const scene::Node *node)
        {
          const bool valid = node && node->propsTypeId() == U::staticTypeId();
          assert(valid && "LazyMatch resident must have its captured arm type");
          return valid;
        }
        struct Apply
        {
          scene::Node *node;
          const Row &row;
          template <class U> int run() const
          {
            return acceptsType<U>(this->node) && ItemValue<U>(U(this->row)).applyPropsToNode(this->node);
          }
        };
        static bool apply(scene::Node *node, const Props &, const Key &key, unsigned local, const Row &row)
        {
          const Apply operation = {node, row};
          return Arms::dispatch(key.ordinal(local), operation) != 0;
        }
        struct ResidentHeight
        {
          const scene::Node *node;
          template <class U> int height(const LazyItemOffer &offer) const
          {
            if (!acceptsType<U>(this->node))
              return 0;
            const scene::ComponentNodeWithProps<U> *resident = static_cast<const typename U::NodeType *>(this->node);
            return resident->props.lazyHeight(offer);
          }
        };
        static bool residentHeight(const scene::Node *node,
                                   const Key &key,
                                   unsigned local,
                                   int width,
                                   const scene::Scene *scene,
                                   int &height,
                                   bool &reusable)
        {
          const ArmMeasurement<ResidentHeight> measure = {{node}, key.ordinal(local)};
          return ItemHeight<ArmMeasurement<ResidentHeight> >::read(measure, width, scene, height, reusable);
        }
      };
      template <class Row, class Arms>
      class MatchFamily
          : public VariableFamily<Row, LazyMatchProps<Row, Arms>, MatchRows<Row, Arms>, MatchFamily<Row, Arms> >
      {
        typedef VariableFamily<Row, LazyMatchProps<Row, Arms>, MatchRows<Row, Arms>, MatchFamily<Row, Arms> > Base;

      public:
        explicit MatchFamily(const LazyMatchProps<Row, Arms> &p)
            : Base(p)
        {
        }
      };
    } // namespace lazy_view_detail
    template <class T, class Arms>
    class LazyMatchNode : public lazy_view_detail::WindowOwner<T, lazy_view_detail::MatchFamily<T, Arms> >
    {
    public:
      explicit LazyMatchNode(const LazyMatchProps<T, Arms> &p)
          : lazy_view_detail::WindowOwner<T, lazy_view_detail::MatchFamily<T, Arms> >(p)
      {
      }
      bool accepts(const LazyMatchProps<T, Arms> &p) const
      {
        return this->props.arms.compare(p.arms) == 0
               && lazy_view_detail::acceptsVariableRecipe(this->props, p, this->composition().root() != 0);
      }
    };
    namespace scene
    {
      template <class NodeT, class T, class Arms> struct NodePropsCompatibility<NodeT, LazyMatchProps<T, Arms> >
      {
        static bool accepts(const NodeT *node, const LazyMatchProps<T, Arms> &p)
        {
          return node->accepts(p);
        }
      };
    } // namespace scene

    template <class T, class Arms>
    struct LazyMatchDefinition : scene::BoundaryDefinition<LazyMatchProps<T, Arms>, LazyMatchNode<T, Arms> >
    {
      typedef scene::BoundaryDefinition<LazyMatchProps<T, Arms>, LazyMatchNode<T, Arms> > Base;
      explicit LazyMatchDefinition(const LazyMatchProps<T, Arms> &p)
          : Base(p)
      {
      }
      LazyMatchDefinition &margin(unsigned short value)
      {
        this->props.margin = value;
        return *this;
      }
      LazyMatchDefinition &viewport(core::State<core::Frame> &value)
      {
        this->props.viewport = &value;
        return *this;
      }
    };
    template <class Row, class Seats, class Arms, bool CanAppend> class LazyMatchBuilder;
    template <class Row, class Seats> class LazyMatchStart;

    template <class Row, class Seats, class Arms>
    class LazyMatchBuilder<Row, Seats, Arms, false> : public LazyMatchDefinition<Row, Arms>
    {
      template <class R, class S, class A, bool Open> friend class LazyMatchBuilder;
      template <class R, class S> friend class LazyMatchStart;
      explicit LazyMatchBuilder(const LazyMatchProps<Row, Arms> &p)
          : LazyMatchDefinition<Row, Arms>(p)
      {
      }
    };

    template <class Row, class Seats, class Arms>
    class LazyMatchBuilder<Row, Seats, Arms, true> : public LazyMatchDefinition<Row, Arms>
    {
      template <class R, class S, class A, bool Open> friend class LazyMatchBuilder;
      template <class R, class S> friend class LazyMatchStart;
      explicit LazyMatchBuilder(const LazyMatchProps<Row, Arms> &p)
          : LazyMatchDefinition<Row, Arms>(p)
      {
      }
      template <class Next> LazyMatchProps<Row, Next> extend(const Next &mapping) const
      {
        LazyMatchProps<Row, Next> p(
            *this->props.list, reservation::SeatNodes<Seats>(), this->props.recipe.maximum(), mapping);
        p.viewport = this->props.viewport;
        p.margin = this->props.margin;
        return p;
      }

    public:
      template <class U, class K>
      LazyMatchBuilder<Row, Seats, lazy_view_detail::Case<Arms, K, U>, (Arms::count + 1 < 8)> arm(const K &k) const
      {
        typedef lazy_view_detail::Case<Arms, K, U> Next;
        return LazyMatchBuilder<Row, Seats, Next, (Next::count < 8)>(this->extend(Next(this->props.arms, k)));
      }
      template <class U> LazyMatchBuilder<Row, Seats, lazy_view_detail::Otherwise<Arms, U>, false> otherwise() const
      {
        typedef lazy_view_detail::Otherwise<Arms, U> Next;
        return LazyMatchBuilder<Row, Seats, Next, false>(this->extend(Next(this->props.arms)));
      }
    };

    template <class Row, class Seats> class LazyMatchStart
    {
      typedef lazy_view_detail::NoArms Empty;

    public:
      LazyMatchStart(const core::ObservableList<Row> &rows, unsigned maximum)
          : rows_(rows),
            maximum_(maximum)
      {
        Empty::template require<Row>();
      }
      template <class U, class K>
      LazyMatchBuilder<Row, Seats, lazy_view_detail::Case<Empty, K, U>, true> arm(const K &k) const
      {
        typedef lazy_view_detail::Case<Empty, K, U> Next;
        return LazyMatchBuilder<Row, Seats, Next, true>(
            LazyMatchProps<Row, Next>(this->rows_, reservation::SeatNodes<Seats>(), this->maximum_, Next(Empty(), k)));
      }
      template <class U> LazyMatchBuilder<Row, Seats, lazy_view_detail::Otherwise<Empty, U>, false> otherwise() const
      {
        typedef lazy_view_detail::Otherwise<Empty, U> Next;
        return LazyMatchBuilder<Row, Seats, Next, false>(
            LazyMatchProps<Row, Next>(this->rows_, reservation::SeatNodes<Seats>(), this->maximum_, Next(Empty())));
      }

    private:
      const core::ObservableList<Row> &rows_;
      unsigned maximum_;
    };

    /** A variable-height window whose rows select their component by value. */
    template <class Row, class Seats>
    LazyMatchStart<Row, Seats>
    LazyMatch(const core::ObservableList<Row> &rows, reservation::SeatNodes<Seats>, unsigned maximum)
    {
      return LazyMatchStart<Row, Seats>(rows, maximum);
    }
  } // namespace app
} // namespace loka
#endif
