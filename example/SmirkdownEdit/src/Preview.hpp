#pragma once
#include "Capture.hpp"
#include "Projection.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/nodes/nestable/Keyed.hpp"
#include "app/nodes/nestable/ScrollView.hpp"

namespace smirkdown
{
  /** A selectable section of one document revision. */
  struct Target
  {
    unsigned long revision;
    unsigned ordinal;
    Target(unsigned long r = 0, unsigned k = 0)
        : revision(r),
          ordinal(k)
    {
    }
    bool operator==(const Target &other) const
    {
      return this->revision == other.revision && this->ordinal == other.ordinal;
    }
  };

  struct Interval
  {
    loka::app::TextPosition first, end;
    bool includesEOF;
    Interval()
        : includesEOF(false)
    {
    }
    bool queryOutside(const loka::app::TextDocument &doc, const loka::app::TextPosition &caret, bool &outside) const
    {
      int firstOrder, endOrder;
      if (!doc.queryOrder(caret, this->first, firstOrder) || !doc.queryOrder(caret, this->end, endOrder))
        return false;
      outside = firstOrder < 0 || endOrder > 0 || (endOrder == 0 && !this->includesEOF);
      return true;
    }
  };

  /** Only a completed page escapes its builder, through a const handle. */
  struct SectionPage : markup::Markdown
  {
    Target target;
    Interval interval;
    bool cut;
    explicit SectionPage(const Target &id)
        : target(id),
          cut(false)
    {
    }
  };
  typedef loka::core::Managed<const SectionPage> PageHandle;

  /** Prefix context at the left edge of a run of whole chunks. */
  struct FenceContext
  {
    LinePrefix prefix;
    bool inside, lineStart;
    FenceContext()
        : inside(false),
          lineStart(true)
    {
    }
    void consume(char c)
    {
      this->lineStart = c == '\n';
      if (this->lineStart)
        this->prefix = LinePrefix();
      else if (this->prefix.consume(c) == LinePrefix::FenceDelimiter)
        this->inside = !this->inside;
    }
  };

  /** The reader drains to END. Only the candidate byte window owns source text. */
  class SectionWindow
  {
    typedef loka::app::TextPosition Position;
    struct Edge
    {
      Position first, end;
      size_t offset;
      Edge(const Position &p, const Position &last, size_t n)
          : first(p),
            end(last),
            offset(n)
      {
      }
    };
    std::string bytes_;
    std::vector<Edge> starts_;
    FenceContext context_;

    /** Keep one side of a chunk boundary and carry the discarded fence prefix forward. */
    void trim(size_t edge, bool keepSuffix)
    {
      size_t n = edge == this->starts_.size() ? this->bytes_.size() : this->starts_[edge].offset;
      if (!keepSuffix)
      {
        this->bytes_.resize(n);
        this->starts_.erase(this->starts_.begin() + edge, this->starts_.end());
        return;
      }
      for (size_t i = 0; i < n; ++i)
        this->context_.consume(this->bytes_[i]);
      this->bytes_.erase(0, n);
      this->starts_.erase(this->starts_.begin(), this->starts_.begin() + edge);
      for (size_t i = 0; i < this->starts_.size(); ++i)
        this->starts_[i].offset -= n;
    }
    size_t parse(SectionPage &page, size_t length) const
    {
      FenceContext context = this->context_;
      size_t i = 0;
      if (!context.lineStart)
      {
        while (i < length && this->bytes_[i] != '\n')
          context.consume(this->bytes_[i++]);
        if (i)
          page.notice(this->bytes_.substr(0, i));
        if (i < length)
          ++i;
      }
      // Reserve slots for the overflow, below and cut notices. The above
      // notice and any literal clipped line already occupy their slots.
      return i + page.parse(this->bytes_.substr(i, length - i), blockLimit - 3, cellLimit, context.inside);
    }

  public:
    enum
    {
      sourceLimit = 8192,
      blockLimit = 256,
      cellLimit = 256,
      chunkSize = 256
    };
    bool read(const loka::app::TextDocument &doc, const Position &start, const Position &end, const Position &caret)
    {
      using namespace loka::app;
      TextReader reader(doc, start, end);
      bool draining = false;
      for (;;)
      {
        char buf[chunkSize];
        TextChunk chunk;
        unsigned long n;
        TextReadResult result = reader.read(buf, sizeof buf, n, chunk);
        if (result == TEXT_READ_END)
          return true;
        if (result == TEXT_READ_REFUSED)
          return false;
        if (draining)
          continue;
        Position first;
        if (!doc.queryPosition(chunk, 0, first))
          return false;
        if (this->bytes_.size() + n > sourceLimit)
        {
          // Split only at a scalar boundary. A byte-oriented store can split
          // a scalar across two successful payload reads.
          size_t edge = this->starts_.size();
          const bool continued = (static_cast<unsigned char>(buf[0]) & 0xc0) == 0x80;
          if (continued)
          {
            do
            {
              --edge;
            } while (edge && (static_cast<unsigned char>(this->bytes_[this->starts_[edge].offset]) & 0xc0) == 0x80);
            if (!edge)
              return false;
          }
          Position boundary = continued ? this->starts_[edge].first : first;
          int order = -1;
          if (!caret.isNone() && !doc.queryOrder(caret, boundary, order))
            return false;
          this->trim(edge, order >= 0);
          if (order < 0)
          {
            draining = true;
            continue;
          }
          if (this->bytes_.size() + n > sourceLimit)
            return false;
        }
        Position last;
        if (!doc.queryPosition(chunk, n, last))
          return false;
        this->starts_.push_back(Edge(first, last, this->bytes_.size()));
        this->bytes_.append(buf, n);
      }
    }

    PageHandle build(const loka::app::TextDocument &doc,
                     const SectionIndex &index,
                     const Target &target,
                     const Position &sectionEnd,
                     const Position &caret)
    {
      // The byte window can still contain too many paragraphs or table cells.
      // Reduce it at a chunk edge and keep the side containing the entry caret.

      for (;;)
      {
        loka::core::ScopedPtr<SectionPage> page(new (std::nothrow) SectionPage(target));
        if (!page.get())
          return PageHandle();
        const size_t last = this->starts_.size();
        const Position first = last ? this->starts_.front().first : index.start(target.ordinal);
        const Position end = last ? this->starts_.back().end : first;
        bool before = first != index.start(target.ordinal), after = end != sectionEnd;
        page->interval.first = first;
        page->interval.end = end;
        page->interval.includesEOF = end == index.end();
        page->cut = before || after;
        if (first != index.start(0))
          page->notice("more above");
        size_t length = this->bytes_.size();
        size_t accepted = this->parse(*page, length);
        if (!page->complete())
          return PageHandle();
        if (accepted == length)
        {
          if (target.ordinal == index.count() && index.overflow())
            page->notice("Heading index full. Remaining headings share the last section.");
          if (end != index.end())
            page->notice("more below");
          if (page->cut)
            page->notice("preview cut here");
          if (!page->complete())
            return PageHandle();
          PageHandle handle = PageHandle::TryWrap(page.get(), &release, 0);
          if (handle.isValid())
            page.release();
          return handle;
        }
        size_t split = last;
        while (split
               && (split == last || this->starts_[split].offset > accepted
                   || (static_cast<unsigned char>(this->bytes_[this->starts_[split].offset]) & 0xc0) == 0x80))
          --split;
        if (!split)
          return PageHandle();
        int order = -1;
        if (!caret.isNone() && !doc.queryOrder(caret, this->starts_[split].first, order))
          return PageHandle();
        this->trim(split, order >= 0);
      }
    }

  private:
    static void release(const SectionPage *page, void *)
    {
      delete page;
    }
  };

  inline PageHandle captureSection(const loka::app::TextDocument &doc,
                                   const SectionIndex &index,
                                   const Target &target,
                                   const loka::app::TextPosition &caret)
  {
    SectionWindow window;
    const SectionIndex::Position &end = index.extentEnd(target.ordinal);
    if (!window.read(doc, index.start(target.ordinal), end, caret))
      return PageHandle();
    return window.build(doc, index, target, end, caret);
  }

  /** The outcome of entering a target survives an unsuccessful re-entry. */
  struct EntryAttempt
  {
    enum Outcome
    {
      None,
      Captured,
      Refused
    };
    Outcome outcome;
    Target target;
    PageHandle captured;
    EntryAttempt()
        : outcome(None)
    {
    }
    EntryAttempt(const Target &id, const PageHandle &handle)
        : outcome(handle.isValid() ? Captured : Refused),
          target(id),
          captured(handle)
    {
    }
  };
  class PreviewPage;
  struct PageProps : loka::app::scene::NodePropsBase<PageProps>
  {
    typedef PageProps TypeTag;
    typedef PreviewPage NodeType;
    PageHandle blocks;
    explicit PageProps(const PageHandle &b)
        : blocks(b)
    {
    }
    bool operator<(const PropsBase &other) const
    {
      return other.propsTypeId() == this->propsTypeId()
             && this->blocks.identityBefore(static_cast<const PageProps &>(other).blocks);
    }
  };
  class PreviewPage : public loka::app::scene::StdCompositionBoundaryNodeBase<PageProps>
  {
  public:
    explicit PreviewPage(const PageProps &p)
        : StdCompositionBoundaryNodeBase<PageProps>(p)
    {
    }
    void composeNode(loka::app::scene::NodeComposition &c)
    {
      if (this->props.blocks.isValid())
        markup::project(c, *this->props.blocks);
    }
  };
  typedef loka::app::reservation::SeatNodes<loka::app::reservation::Nodes<PreviewPage, 1> > PageSeats;
} // namespace smirkdown
