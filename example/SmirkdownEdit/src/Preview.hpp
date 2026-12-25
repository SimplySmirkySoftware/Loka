#pragma once
#include "Capture.hpp"
#include <deque>
#include <algorithm>
#include "Projection.hpp"
#include "app/scene/boundary/LazyScopeDefinition.hpp"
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

  /** Scalar-aligned source position and byte offset within the section traversal. */
  struct SourceEdge
  {
    loka::app::TextPosition position;
    size_t offset;
    SourceEdge(const loka::app::TextPosition &p = loka::app::TextPosition(), size_t n = 0)
        : position(p),
          offset(n)
    {
    }
  };
  /** Streaming byte window. All saved offsets are relative to the section start. */
  class SectionWindow
  {
    typedef loka::app::TextPosition Position;
    typedef std::deque<SourceEdge> Edges;
    std::string bytes_;
    Edges starts_;
    LineReader context_;
    SourceEdge end_, scalarStart_, scalarEnd_;
    static bool lead(char c)
    {
      return (static_cast<unsigned char>(c) & 0xc0) != 0x80;
    }
    void discardLeft(const SourceEdge &next)
    {
      size_t n = next.offset - this->starts_.front().offset;
      for (size_t i = 0; i < n; ++i)
        this->context_.consume(this->bytes_[i]);
      this->bytes_.erase(0, n);
      this->starts_.pop_front();
    }
    void discardRight()
    {
      this->end_ = this->starts_.back();
      this->starts_.pop_back();
      this->bytes_.resize(this->end_.offset - this->starts_.front().offset);
    }
    // Only a large ordinary interval can exceed the structural budgets by itself.
    // Below 64 bytes even two forest nodes per byte plus four notices fit.
    bool rememberScalar(const loka::app::TextDocument &doc,
                        const loka::app::TextChunk &chunk,
                        const char *buf,
                        unsigned long n,
                        unsigned long first,
                        const SourceEdge &edge,
                        const Position &caret,
                        const Position &sectionEnd)
    {
      if (!this->scalarStart_.position.isNone() && this->scalarEnd_.position.isNone())
        this->scalarEnd_ = edge;
      if (n < 64 || first == n)
        return true;
      int order;
      if (!caret.isNone())
      {
        if (!doc.queryOrder(caret, edge.position, order))
          return false;
        if (order < 0)
          return true;
      }
      if (caret.isNone() && edge.offset)
        return true;
      if (!caret.isNone())
      {
        if (!doc.queryOrder(caret, this->end_.position, order))
          return false;
        if (order >= 0 && caret != sectionEnd)
          return true;
        if (order > 0)
        {
          // At EOF the preceding scalar can begin in this chunk and finish in a continuation-only chunk.
          size_t last = n - 1;
          while (last > first && !lead(buf[last]))
            --last;
          unsigned char c = static_cast<unsigned char>(buf[last]);
          size_t width = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
          if (n - last >= width)
            return true;
        }
      }
      unsigned long offsets[chunkSize];
      unsigned count = 0;
      for (unsigned long k = first; k < n; ++k)
        if (lead(buf[k]))
          offsets[count++] = k;
      unsigned lo = 0, hi = count;
      if (!caret.isNone())
        while (lo + 1 < hi)
        {
          unsigned mid = lo + (hi - lo) / 2;
          Position pos;
          if (!doc.queryPosition(chunk, offsets[mid], pos) || !doc.queryOrder(caret, pos, order))
            return false;
          if (order < 0)
            hi = mid;
          else
            lo = mid;
        }
      unsigned long byte = offsets[lo];
      Position p = edge.position;
      if (lo && !doc.queryPosition(chunk, byte, p))
        return false;
      this->scalarStart_ = SourceEdge(p, edge.offset + byte - first);
      this->scalarEnd_ = SourceEdge();
      if (lo + 1 < count)
      {
        if (!doc.queryPosition(chunk, offsets[lo + 1], p))
          return false;
        this->scalarEnd_ = SourceEdge(p, edge.offset + offsets[lo + 1] - first);
      }
      return true;
    }
    static bool before(const loka::app::TextDocument &doc, const Position &caret, const Position &edge, bool &result)
    {
      if (caret.isNone())
      {
        result = true;
        return true;
      }
      int order;
      if (!doc.queryOrder(caret, edge, order))
        return false;
      result = order < 0;
      return true;
    }

  public:
    enum
    {
      sourceLimit = 8192,
      blockLimit = 256,
      cellLimit = 256,
      lineLimit = 1024,
      chunkSize = 256
    };
    bool read(const loka::app::TextDocument &doc, const Position &start, const Position &end, const Position &caret)
    {
      using namespace loka::app;
      TextReader reader(doc, start, end);
      this->end_ = SourceEdge(start, 0);
      size_t total = 0;
      bool draining = false;
      for (;;)
      {
        char buf[chunkSize];
        TextChunk chunk;
        unsigned long n;
        TextReadResult result = reader.read(buf, sizeof buf, n, chunk);
        if (result == TEXT_READ_REFUSED)
          return false;
        if (result == TEXT_READ_END)
        {
          if (!this->scalarStart_.position.isNone() && this->scalarEnd_.position.isNone())
            this->scalarEnd_ = this->end_;
          return true;
        }
        if (draining)
          continue;
        Position p;
        if (!doc.queryPosition(chunk, n, p))
          return false;
        this->end_ = SourceEdge(p, total + n);
        unsigned long first = 0;
        while (first < n && !lead(buf[first]))
          ++first;
        if (first < n)
        {
          if (!doc.queryPosition(chunk, first, p))
            return false;
          SourceEdge edge(p, total + first);
          this->starts_.push_back(edge);
          if (!this->rememberScalar(doc, chunk, buf, n, first, edge, caret, end))
            return false;
        }
        total += n;
        this->bytes_.append(buf, n);
        while (this->bytes_.size() > sourceLimit)
        {
          // Any future ordinary edge is already beyond the current left edge's budget.
          size_t split = this->starts_.size() - 1;
          while (this->starts_[split].offset - this->starts_.front().offset > sourceLimit)
            --split;
          bool left;
          if (!before(doc, caret, this->starts_[split].position, left))
            return false;
          if (left)
          {
            while (this->starts_.size() > split)
              this->discardRight();
            draining = true;
            break;
          }
          this->discardLeft(this->starts_[1]);
        }
      }
    }
    PageHandle build(const loka::app::TextDocument &doc,
                     const SectionIndex &index,
                     const Target &target,
                     const Position &sectionEnd,
                     const Position &caret)
    {
      for (;;)
      {
        const Position first = this->starts_.empty() ? sectionEnd : this->starts_.front().position;
        bool above = first != index.start(0), below = this->end_.position != index.end();
        bool cut = first != index.start(target.ordinal) || this->end_.position != sectionEnd;
        bool overflow = target.ordinal == index.count() && index.overflow();
        loka::core::ScopedPtr<SectionPage> page(new (std::nothrow) SectionPage(target));
        if (!page.get())
          return PageHandle();
        page->interval.first = first;
        page->interval.end = this->end_.position;
        page->interval.includesEOF = !below;
        page->cut = cut;
        if (above)
          page->notice("more above");
        size_t length = this->bytes_.size();
        size_t lines =
            std::count(this->bytes_.begin(), this->bytes_.end(), '\n') + (length && this->bytes_[length - 1] != '\n');
        if (lines <= lineLimit
            && page->parse(this->bytes_,
                           blockLimit - below - cut - overflow,
                           cellLimit,
                           this->context_,
                           this->end_.position == sectionEnd))
        {
          if (overflow)
            page->notice("Heading index full. Remaining headings share the last section.");
          if (below)
            page->notice("more below");
          if (cut)
            page->notice("preview cut here");
          if (!page->complete())
            return PageHandle();
          PageHandle handle = PageHandle::TryWrap(page.get(), &release, 0);
          if (handle.isValid())
            page.release();
          return handle;
        }
        if (!page->complete())
          return PageHandle();
        if (this->starts_.size() == 1)
        {
          if (this->scalarStart_.position.isNone() || this->scalarEnd_.position.isNone())
            return PageHandle();
          this->discardLeft(this->scalarStart_);
          this->starts_.push_back(this->scalarStart_);
          this->end_ = this->scalarEnd_;
          this->bytes_.resize(this->end_.offset - this->scalarStart_.offset);
        }
        else
        {
          bool left;
          if (!before(doc, caret, this->starts_.back().position, left))
            return PageHandle();
          if (left)
            this->discardRight();
          else
            this->discardLeft(this->starts_[1]);
        }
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
    explicit PageProps(const loka::core::State<PageHandle> &source)
        : source_(&source)
    {
    }
    PageHandle sample() const
    {
      return this->source_->get();
    }
    bool operator<(const PropsBase &other) const
    {
      return other.propsTypeId() == this->propsTypeId()
             && std::less<const loka::core::State<PageHandle> *>()(this->source_,
                                                                   static_cast<const PageProps &>(other).source_);
    }

  private:
    const loka::core::State<PageHandle> *source_;
  };

  /** Each generation projects the capture sampled synchronously with its seat key. */
  class PreviewPage : public loka::app::scene::LazyScopeNode
  {
  public:
    typedef PageProps Props;
    typedef PageProps TypeTag;
    Props props;
    const PageHandle capture;
    explicit PreviewPage(const Props &p)
        : props(p),
          capture(this->props.sample())
    {
    }
    virtual void declareScope(loka::app::scene::NodeComposition &c)
    {
      if (this->capture.isValid())
        markup::project(c, *this->capture);
      else
        c.declare(loka::app::Fragment());
    }
  };
} // namespace smirkdown
