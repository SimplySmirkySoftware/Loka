#ifndef LOKA_APP_DOC_TABLE_HPP
#define LOKA_APP_DOC_TABLE_HPP
#include "app/doc/Container.hpp"
#include "app/doc/Lowering.hpp"
#include "core/Managed.hpp"
#include "core/util/OwnedDef.hpp"
#include <new>

namespace loka
{
  namespace app
  {
    namespace doc
    {

      enum RowMark
      {
        Row = 1
      };
      struct Table;
      namespace table_detail
      {
        class WorkingRow;
        static const unsigned MaximumColumns = 8;
      } // namespace table_detail
      class RowNode;
      struct TableProps;
      typedef ContainerNode<TableProps> TableNode;

      /** A document table lays out its completed rows at their natural heights. */
      struct TableProps : scene::NodePropsBase<TableProps>
      {
        struct TypeTag
        {
        };
        typedef TableNode NodeType;
        static StackProps layout()
        {
          StackProps p(STACK_AXIS_COLUMN);
          p.columnUndeclaredHeight_ = COLUMN_UNDECLARED_HEIGHT_NATURAL;
          return p.gap(0);
        }
        bool operator<(const scene::PropsBase &) const
        {
          return false;
        }
      };

      /** Authored inline values in declaration order, including empty seats. */
      struct RowProps : public scene::NodePropsBase<RowProps>
      {
      private:
        friend class table_detail::WorkingRow;
        unsigned width_;
        bool header_;
        AttributedString cells_[table_detail::MaximumColumns];
        RowProps(const AttributedString *cells, unsigned width, bool header)
            : width_(width),
              header_(header)
        {
          assert(width && width <= table_detail::MaximumColumns);
          for (unsigned i = 0; i < width; ++i)
            this->cells_[i] = cells[i];
        }

      public:
        struct TypeTag
        {
        };
        typedef RowNode NodeType;
        unsigned width() const
        {
          return this->width_;
        }
        bool header() const
        {
          return this->header_;
        }
        const AttributedString &cell(unsigned i) const
        {
          assert(i < this->width_);
          return this->cells_[i];
        }
        bool operator<(const scene::PropsBase &rhs) const
        {
          if (rhs.propsTypeId() != this->propsTypeId())
            return false;
          const RowProps &other = static_cast<const RowProps &>(rhs);
          if (this->header_ != other.header_)
            return this->header_ < other.header_;
          if (this->width_ != other.width_)
            return this->width_ < other.width_;
          for (unsigned i = 0; i < this->width_; ++i)
          {
            int c = this->cells_[i].compareSegmentValues(other.cells_[i]);
            if (c)
              return c < 0;
          }
          return false;
        }
      };

      namespace table_detail
      {
        /** Project a single seat. Header defaults are composed before the authored style. */
        inline AttributedTextDefinitionWithAttr LowerCell(const RowProps &row, unsigned index)
        {
          const AttributedString &cell = row.cell(index);
          return AttributedText(row.header() ? TextStyle().weight(TEXT_WEIGHT_BOLD) + cell : cell)
                 + BlockStyle().wrap(TEXT_WRAP_WORD);
        }
      } // namespace table_detail

      class RowNode : public BlockNode<RowProps>
      {
      public:
        explicit RowNode(const RowProps &props)
            : BlockNode<RowProps>(props)
        {
        }

      protected:
        virtual void composeChildren(scene::NodeComposition &composition)
        {
          ::loka::app::Row row;
          row.gap(0);
          for (unsigned i = 0; i < this->props.width(); ++i)
            row << table_detail::LowerCell(this->props, i);
          if (row.childrenCount() == this->props.width())
            composition.declare(row);
        }
      };
    } // namespace doc
    namespace scene
    {
      template <> struct NodePropsCompatibility<doc::RowNode, doc::RowProps>
      {
        static bool accepts(const doc::RowNode *node, const doc::RowProps &p)
        {
          return p.width() == node->props.width() && p.header() == node->props.header();
        }
      };
      template <> struct NodePropsApplier<doc::RowNode, doc::RowProps>
      {
        static bool apply(doc::RowNode *node, const doc::RowProps &p)
        {
          Node *root = node->childrenHead();
          StackNode *row = root ? root->asStackNode() : 0;
          if (row && row->childrenCount() == p.width())
          {
            unsigned i = 0;
            for (Node *seat = row->childrenHead(); seat; seat = seat->nextInComposition)
              doc::table_detail::LowerCell(p, i++).applyPropsToNode(seat);
          }
          node->props = p;
          return true;
        }
      };
    } // namespace scene
    namespace doc
    {
      namespace table_detail
      {
        template <class T> struct CharOnly
        {
        };
        template <> struct CharOnly<char>
        {
          typedef int Type;
        };
        template <> struct CharOnly<const char>
        {
          typedef int Type;
        };
        struct Cell
        {
          AttributedString value;
          template <class T>
          Cell(T *text, typename CharOnly<T>::Type * = 0)
              : value(Styled(text, TextStyle()))
          {
          }
          Cell(const core::String &text)
              : value(Styled(text, TextStyle()))
          {
          }
          Cell(const AttributedString &text)
              : value(text)
          {
          }
        };

#ifdef TEST_BUILD
        namespace testing
        {
          void observeClones(unsigned refuseRow);
          unsigned rowClones();
          unsigned storeClones();
          bool refuseRowClone();
          void noteStoreClone();
          void failDraftAllocation();
          bool refuseDraftAllocation();
        } // namespace testing
#endif
        /** A complete authored row. Only its fixed-width cells are copied at hand-over. */
        class RowDefinition : public scene::NodeDefinition<RowProps, RowNode>
        {
        public:
          explicit RowDefinition(const RowProps &props)
              : scene::NodeDefinition<RowProps, RowNode>(props)
          {
          }
          virtual scene::NodeDefinitionBase *clone() const
          {
#ifdef TEST_BUILD
            if (testing::refuseRowClone())
              return 0;
#endif
            return new (std::nothrow) RowDefinition(*this);
          }
        };
        /** Owns the completed row chain and its table tag. The parent clones it at placement. */
        class Store : public scene::NestableNodeDefinition<TableProps, TableNode, Store>
        {
          typedef scene::NestableNodeDefinition<TableProps, TableNode, Store> Base;
          Store(const Store &);
          Store &operator=(const Store &);
          struct Unavailable
          {
          };
          explicit Store(Unavailable)
          {
#ifdef LOKA_LIFECYCLE_AUDIT
            this->reclassifyLifecycleAudit("UnavailableDocumentTable", core::LIFECYCLE_AUDIT_PROCESS_GLOBAL);
#endif
          }

        public:
          /** All empty stage handles borrow this single childless definition on placement. */
          static const Store &unavailable()
          {
            static const Store empty((Unavailable()));
            return empty;
          }
          Store() {}
          explicit Store(const scene::CloneShell<Store> &shell)
              : Base(shell)
          {
          }
          virtual scene::NodeDefinitionBase *clone() const
          {
#ifdef TEST_BUILD
            testing::noteStoreClone();
#endif
            return this->childrenCount() ? Base::clone() : 0;
          }
          unsigned width() const
          {
            return this->childrenCount() ? static_cast<const RowProps *>(this->childrenHead()->propsBase())->width()
                                         : 0;
          }
          void discard()
          {
            this->clearChildren();
          }
        };

        /** Owns the working cells and all transitions, including irreversible refusal. */
        class WorkingRow
        {
          enum Position
          {
            Open0,
            Open1,
            Open2,
            Open3,
            Open4,
            Open5,
            Open6,
            Open7,
            Open8,
            Committed,
            Refused
          };
          Position position_;
          AttributedString cells_[table_detail::MaximumColumns];

          bool matches(const Store &store, unsigned width, unsigned count) const
          {
            if (this->position_ == Refused)
              return false;
            const unsigned committedWidth = store.width();
            if (this->position_ == Committed)
              return count == committedWidth
                     && (width == 0 ? store.childrenCount() == 1
                                    : width == committedWidth && store.childrenCount() > 1);
            return count == static_cast<unsigned>(this->position_) && width == committedWidth;
          }
          void releaseOpenCells()
          {
            if (this->position_ <= Open8)
              for (unsigned i = 0; i < static_cast<unsigned>(this->position_); ++i)
                this->cells_[i] = AttributedString();
          }
          void refuse(Store &store)
          {
            this->releaseOpenCells();
            this->position_ = Refused;
            store.discard();
          }

        public:
          WorkingRow()
              : position_(Open0)
          {
          }
          void add(Store &store, unsigned width, unsigned count, const Cell &cell)
          {
            if (!this->matches(store, width, count) || this->position_ == Committed || !cell.value.valid())
            {
              this->refuse(store);
              return;
            }
            this->cells_[count] = cell.value;
            this->position_ = static_cast<Position>(count + 1);
          }
          void commit(Store &store, unsigned width, unsigned count)
          {
            if (!this->matches(store, width, count))
            {
              this->refuse(store);
              return;
            }
            if (this->position_ == Committed)
              return;
            RowDefinition row(RowProps(this->cells_, count, store.childrenCount() == 0));
            core::OwnedDef<scene::NodeDefinitionBase> child(row.clone());
            if (!child.isSet())
            {
              this->refuse(store);
              return;
            }
            store.addOwnedChild(child.take());
            this->releaseOpenCells();
            this->position_ = Committed;
          }
          void next(Store &store, unsigned width, unsigned count)
          {
            this->commit(store, width, count);
            if (this->position_ == Committed)
              this->position_ = Open0;
          }
          void tag(Store &store, unsigned width, unsigned count, scene::NodeTag t)
          {
            if (this->matches(store, width, count))
              store.setNodeTag(t);
            else
              this->refuse(store);
          }
        };
        /** One authoring expression and its aliases share these two owners. */
        class Draft
        {
          Store store_;
          WorkingRow row_;

        public:
          void add(unsigned width, unsigned count, const Cell &cell)
          {
            this->row_.add(this->store_, width, count, cell);
          }
          void next(unsigned width, unsigned count)
          {
            this->row_.next(this->store_, width, count);
          }
          void tag(unsigned width, unsigned count, scene::NodeTag value)
          {
            this->row_.tag(this->store_, width, count, value);
          }
          const scene::NodeDefinitionBase &place(unsigned width, unsigned count)
          {
            this->row_.commit(this->store_, width, count);
            return this->store_;
          }
        };
        typedef core::Managed<Draft> Handle;
        inline Draft *allocateDraft()
        {
#ifdef TEST_BUILD
          if (testing::refuseDraftAllocation())
            return 0;
#endif
          return new (std::nothrow) Draft;
        }
        inline void releaseDraft(Draft *draft, void *)
        {
          delete draft;
        }
        template <bool, class T> struct When
        {
        };
        template <class T> struct When<true, T>
        {
          typedef T Type;
        };
        template <unsigned W, unsigned C> class Stage;
        template <unsigned W, unsigned C, bool Full> class FullRow
        {
        };
        template <unsigned W, unsigned C> class FullRow<W, C, true>
        {
          friend class Stage<W, C>;
          FullRow() {}
          FullRow(const FullRow &) {}
          FullRow &operator=(const FullRow &)
          {
            return *this;
          }
          const Stage<W, C> &stage() const
          {
            return static_cast<const Stage<W, C> &>(*this);
          }

        public:
          operator const scene::NodeDefinitionBase &() const
          {
            Draft *draft = this->stage().draft_.get();
            if (!draft)
              return Store::unavailable();
            return draft->place(W, C);
          }
          Stage<W, C> tag(scene::NodeTag t) const
          {
            Draft *draft = this->stage().draft_.get();
            if (draft)
              draft->tag(W, C, t);
            return this->stage();
          }
        };
        /** One handle at a statically known position in the shared working row. */
        template <unsigned W, unsigned C> class Stage : public FullRow<W, C, (W ? W == C : C > 0)>
        {
          Handle draft_;
          explicit Stage(const Handle &draft)
              : draft_(draft)
          {
          }
          friend struct ::loka::app::doc::Table;
          template <unsigned, unsigned, bool> friend class FullRow;
          template <unsigned A, unsigned B>
          friend typename When<(B < (A ? A : MaximumColumns)), Stage<A, B + 1> >::Type operator|(const Stage<A, B> &,
                                                                                                 const Cell &);
          template <unsigned A, unsigned B>
          friend typename When<(A ? A == B : B > 0), Stage<(A ? A : B), 0> >::Type operator|(const Stage<A, B> &,
                                                                                             RowMark);
        };
        template <unsigned W, unsigned C>
        typename When<(C < (W ? W : MaximumColumns)), Stage<W, C + 1> >::Type operator|(const Stage<W, C> &stage,
                                                                                        const Cell &cell)
        {
          Draft *draft = stage.draft_.get();
          if (draft)
            draft->add(W, C, cell);
          return Stage<W, C + 1>(stage.draft_);
        }
        template <unsigned W, unsigned C>
        typename When<(W ? W == C : C > 0), Stage<(W ? W : C), 0> >::Type operator|(const Stage<W, C> &stage, RowMark)
        {
          Draft *draft = stage.draft_.get();
          if (draft)
            draft->next(W, C);
          return Stage<(W ? W : C), 0>(stage.draft_);
        }
      } // namespace table_detail
      /** Begin a table with a row mark. Its first complete row establishes the width. */
      struct Table
      {
        table_detail::Stage<0, 0> operator|(RowMark) const
        {
          core::OwnedDef<table_detail::Draft> draft(table_detail::allocateDraft());
          table_detail::Handle handle = table_detail::Handle::TryWrap(draft.get(), table_detail::releaseDraft, 0);
          if (handle.isValid())
            draft.take();
          return table_detail::Stage<0, 0>(handle);
        }
      };
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
