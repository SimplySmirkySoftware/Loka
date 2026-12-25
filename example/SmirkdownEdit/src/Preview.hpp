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

  /** An issued scalar boundary and its byte and newline offsets in this section. */
  struct SourceEdge
  {
    loka::app::TextPosition position;
    size_t offset;
    SourceEdge(const loka::app::TextPosition &p = loka::app::TextPosition(), size_t n = 0, size_t newlines = 0)
        : position(p),
          offset(n),
          newlines_(newlines)
    {
    }
    SourceEdge advanced(const loka::app::TextPosition &p, const char *bytes, size_t n) const
    {
      return SourceEdge(p, this->offset + n, this->newlines_ + std::count(bytes, bytes + n, '\n'));
    }
    size_t linesTo(const SourceEdge &end, bool fragment) const
    {
      return end.newlines_ - this->newlines_ + fragment;
    }

  private:
    size_t newlines_;
  };

  /** Streaming byte window. All saved offsets are relative to the section traversal. */
  class SectionWindow
  {
  public:
    enum
    {
      sourceLimit = 8192,
      blockLimit = 256,
      cellLimit = 256,
      lineLimit = 1024,
      chunkSize = 256
    };

  private:
    typedef loka::app::TextPosition Position;
    typedef std::deque<SourceEdge> Edges;
    std::string bytes_;
    Edges starts_;
    LineReader context_;
    SourceEdge end_, scalarStart_, scalarEnd_;

    /** Defer one possible caret lookup until the next scalar edge or confirmed section end.
        A shorter interval cannot exhaust the structural budgets even at two blocks per byte plus notices. */
    class CaretProbe
    {
      SourceEdge first_;
      loka::app::TextChunk chunk_;
      unsigned long size_, lead_;
      char bytes_[chunkSize];
      bool at(const loka::app::TextDocument &doc, unsigned long byte, SourceEdge &out) const
      {
        if (byte == this->lead_)
        {
          out = this->first_;
          return true;
        }
        Position p;
        if (!ChunkLocation::start(this->chunk_, this->bytes_, this->size_, byte).resolve(doc, p))
          return false;
        out = this->first_.advanced(p, this->bytes_ + this->lead_, byte - this->lead_);
        return true;
      }

    public:
      CaretProbe()
          : size_(0),
            lead_(0)
      {
      }
      void keep(const loka::app::TextChunk &chunk,
                const char *bytes,
                unsigned long n,
                unsigned long lead,
                const SourceEdge &first)
      {
        this->size_ = n >= 64 ? n : 0;
        if (!this->size_)
          return;
        this->chunk_ = chunk;
        this->lead_ = lead;
        this->first_ = first;
        std::memcpy(this->bytes_, bytes, n);
      }
      bool locate(const loka::app::TextDocument &doc,
                  const Position &caret,
                  const SourceEdge &end,
                  bool final,
                  SourceEdge &first,
                  SourceEdge &next) const
      {
        if (!this->size_)
          return true;
        if (caret.isNone())
        {
          if (this->first_.offset)
            return true;
        }
        else
        {
          int order;
          if (!doc.queryOrder(caret, this->first_.position, order))
            return false;
          if (order < 0)
            return true;
          if (!doc.queryOrder(caret, end.position, order))
            return false;
          if (order > 0 || (order == 0 && !final))
            return true;
        }
        unsigned offsets[chunkSize];
        offsets[0] = static_cast<unsigned>(this->lead_);
        unsigned count = 1;
        for (unsigned long i = this->lead_ + 1; i < this->size_; ++i)
          if (ChunkLocation::scalarStart(this->bytes_, this->size_, i))
            offsets[count++] = static_cast<unsigned>(i);
        unsigned lo = 0, hi = count;
        if (!caret.isNone())
          while (lo + 1 < hi)
          {
            unsigned mid = lo + (hi - lo) / 2;
            Position p;
            int order;
            if (!ChunkLocation::start(this->chunk_, this->bytes_, this->size_, offsets[mid]).resolve(doc, p)
                || !doc.queryOrder(caret, p, order))
              return false;
            if (order < 0)
              hi = mid;
            else
              lo = mid;
          }
        next = end;
        return this->at(doc, offsets[lo], first) && (lo + 1 == count || this->at(doc, offsets[lo + 1], next));
      }
    };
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
    const SourceEdge &edge(size_t i) const
    {
      return i == this->starts_.size() ? this->end_ : this->starts_[i];
    }
    /** A rank in the removal chain: drop right intervals first, then left intervals. */
    struct Range
    {
      size_t left, right;
      Range(size_t count, size_t caret, size_t rank)
      {
        size_t fromRight = (std::min)(rank, count - 1 - caret);
        this->left = rank - fromRight;
        this->right = count - fromRight;
      }
    };
    size_t lengthInLines(const Range &range) const
    {
      const SourceEdge &a = this->edge(range.left), &b = this->edge(range.right);
      return a.linesTo(b, a.offset != b.offset && this->bytes_[b.offset - this->starts_.front().offset - 1] != '\n');
    }
    enum Fit
    {
      Fits,
      TooLarge,
      Refused
    };
    typedef loka::core::ScopedPtr<SectionPage> Draft;
    static bool needsOverflowNotice(const SectionIndex &index, const Target &target)
    {
      return target.ordinal == index.count() && index.overflow();
    }
    Fit render(const SectionIndex &index,
               const Target &target,
               const Position &sectionEnd,
               const SourceEdge &a,
               const SourceEdge &b,
               Draft &out) const
    {
      const bool above = a.position != index.start(0), below = b.position != index.end();
      const bool cut = a.position != index.start(target.ordinal) || b.position != sectionEnd;
      const bool overflow = needsOverflowNotice(index, target);
      Draft page(new (std::nothrow) SectionPage(target));
      if (!page.get())
        return Refused;
      page->interval.first = a.position;
      page->interval.end = b.position;
      page->interval.includesEOF = !below;
      page->cut = cut;
      if (above)
        page->notice("more above");
      size_t skip = this->starts_.empty() ? 0 : a.offset - this->starts_.front().offset;
      LineReader context = this->context_;
      for (size_t i = 0; i < skip; ++i)
        context.consume(this->bytes_[i]);
      if (!page->parse(this->bytes_.substr(skip, b.offset - a.offset),
                       blockLimit - below - cut - overflow,
                       cellLimit,
                       context,
                       b.position == sectionEnd))
        return page->complete() ? TooLarge : Refused;
      if (!page->complete())
        return Refused;
      out.reset(page.release());
      return Fits;
    }
    static PageHandle finish(Draft &page, const SectionIndex &index)
    {
      if (!page.get())
        return PageHandle();
      if (needsOverflowNotice(index, page->target))
        page->notice("Heading index full. Remaining headings share the last section.");
      if (!page->interval.includesEOF)
        page->notice("more below");
      if (page->cut)
        page->notice("preview cut here");
      if (!page->complete())
        return PageHandle();
      PageHandle result = PageHandle::TryWrap(page.get(), &release, 0);
      if (result.isValid())
        page.release();
      return result;
    }

  public:
    bool read(const loka::app::TextDocument &doc, const Position &start, const Position &end, const Position &caret)
    {
      using namespace loka::app;
      TextReader reader(doc, start, end);
      CaretProbe probe;
      size_t total = 0, newlines = 0;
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
          if (draining)
            return true;
          this->end_ = SourceEdge(end, total, newlines);
          return probe.locate(doc, caret, this->end_, true, this->scalarStart_, this->scalarEnd_);
        }
        if (draining)
          continue;
        unsigned long first = 0;
        while (first < n && !ChunkLocation::scalarStart(buf, n, first))
          ++first;
        if (first < n)
        {
          Position p;
          if (!ChunkLocation::start(chunk, buf, n, first).resolve(doc, p))
            return false;
          SourceEdge edge(p, total + first, newlines);
          if (!probe.locate(doc, caret, edge, false, this->scalarStart_, this->scalarEnd_))
            return false;
          probe.keep(chunk, buf, n, first, edge);
          this->starts_.push_back(edge);
        }
        total += n;
        newlines += std::count(buf, buf + n, '\n');
        this->bytes_.append(buf, n);
        while (this->bytes_.size() > sourceLimit)
        {
          size_t split = this->starts_.size() - 1;
          while (this->starts_[split].offset - this->starts_.front().offset > sourceLimit)
            --split;
          bool left;
          if (!before(doc, caret, this->starts_[split].position, left))
            return false;
          if (left)
          {
            this->end_ = this->starts_[split];
            this->bytes_.resize(this->end_.offset - this->starts_.front().offset);
            this->starts_.erase(this->starts_.begin() + split, this->starts_.end());
            draining = true;
            break;
          }
          size_t skip = this->starts_[1].offset - this->starts_.front().offset;
          for (size_t i = 0; i < skip; ++i)
            this->context_.consume(this->bytes_[i]);
          this->bytes_.erase(0, skip);
          this->starts_.pop_front();
        }
      }
    }
    PageHandle build(const loka::app::TextDocument &doc,
                     const SectionIndex &index,
                     const Target &target,
                     const Position &sectionEnd,
                     const Position &caret) const
    {
      Draft best;
      const size_t count = this->starts_.size();
      if (!count)
      {
        this->render(index, target, sectionEnd, this->end_, this->end_, best);
        return finish(best, index);
      }
      size_t owner = 0, upper = count;
      while (owner + 1 < upper)
      {
        size_t mid = owner + (upper - owner) / 2;
        bool left;
        if (!before(doc, caret, this->edge(mid).position, left))
          return PageHandle();
        if (left)
          upper = mid;
        else
          owner = mid;
      }
      // Physical line count is monotone under either removal. Find its first fit without parsing.
      size_t low = 0, high = count - 1;
      while (low < high)
      {
        size_t mid = low + (high - low) / 2;
        if (this->lengthInLines(Range(count, owner, mid)) <= lineLimit)
          high = mid;
        else
          low = mid + 1;
      }
      high = count - 1;
      Range first(count, owner, low);
      Fit fit = this->render(index, target, sectionEnd, this->edge(first.left), this->edge(first.right), best);
      if (fit != TooLarge)
        return finish(best, index);
      if (low != high)
        fit = this->render(index, target, sectionEnd, this->edge(owner), this->edge(owner + 1), best);
      if (fit == Refused)
        return PageHandle();
      if (fit == TooLarge)
      {
        if (!this->scalarStart_.position.isNone())
          this->render(index, target, sectionEnd, this->scalarStart_, this->scalarEnd_, best);
        return finish(best, index);
      }
      // Low failed, high fit. Keep the completed high page so publication never reparses it.
      while (high - low > 1)
      {
        size_t mid = low + (high - low) / 2;
        Range range(count, owner, mid);
        fit = this->render(index, target, sectionEnd, this->edge(range.left), this->edge(range.right), best);
        if (fit == Refused)
          return PageHandle();
        if (fit == Fits)
          high = mid;
        else
          low = mid;
      }
      return finish(best, index);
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
