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

  /** One ordinary interval. Only its opening chunk contains scalar starts.
      Trailing continuation bytes may arrive with later reads. */
  struct OrdinaryInterval
  {
    SourceEdge start;
    loka::app::TextChunk chunk;
    std::string payload;
    size_t firstByte() const
    {
      size_t at = 0;
      while (at < this->payload.size() && !ChunkLocation::scalarStart(this->payload.data(), this->payload.size(), at))
        ++at;
      return at;
    }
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
    std::deque<char> bytes_;
    Edges starts_;
    LineReader context_;
    SourceEdge end_;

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

    void discardFront(size_t count)
    {
      while (count--)
      {
        this->context_.consume(this->bytes_.front());
        this->bytes_.pop_front();
      }
    }

    bool selectScalar(const loka::app::TextDocument &doc,
                      const Position &caret,
                      const OrdinaryInterval &interval,
                      const SourceEdge &end)
    {
      const size_t lead = interval.firstByte();
      size_t selected = lead, next = interval.payload.size();
      Position first = interval.start.position, last = end.position;
      const char *bytes = interval.payload.data();
      while (selected + 1 < next)
      {
        size_t mid = selected + (next - selected) / 2;
        while (mid > selected && !ChunkLocation::scalarStart(bytes, interval.payload.size(), mid))
          --mid;
        if (mid == selected)
        {
          ++mid;
          while (mid < next && !ChunkLocation::scalarStart(bytes, interval.payload.size(), mid))
            ++mid;
          if (mid == next)
            break;
        }
        Position p;
        bool earlier;
        if (!ChunkLocation::start(interval.chunk, bytes, interval.payload.size(), mid).resolve(doc, p)
            || !before(doc, caret, p, earlier))
          return false;
        if (earlier)
        {
          next = mid;
          last = p;
        }
        else
        {
          selected = mid;
          first = p;
        }
      }
      for (size_t i = lead; i < selected; ++i)
        this->context_.consume(bytes[i]);
      const SourceEdge a = interval.start.advanced(first, bytes + lead, selected - lead);
      this->starts_.push_back(a);
      this->end_ = a.advanced(last, bytes + selected, next - selected);
      this->bytes_.insert(this->bytes_.end(), bytes + selected, bytes + next);
      return true;
    }

  public:
    explicit SectionWindow(const Position &start)
        : end_(start)
    {
    }
    enum Selection
    {
      Collect,
      Drain,
      Failed
    };
    Selection append(const loka::app::TextDocument &doc,
                     const Position &caret,
                     const OrdinaryInterval &interval,
                     const SourceEdge &end,
                     bool final)
    {
      const size_t lead = interval.firstByte(), count = end.offset - interval.start.offset;
      if (this->bytes_.size() + count > sourceLimit)
      {
        bool earlier;
        if (!before(doc, caret, interval.start.position, earlier))
          return Failed;
        if (earlier && !this->starts_.empty())
          return Drain;
        while (!this->starts_.empty() && this->bytes_.size() + count > sourceLimit)
        {
          const size_t next = this->starts_.size() == 1 ? interval.start.offset : this->starts_[1].offset;
          this->discardFront(next - this->starts_.front().offset);
          this->starts_.pop_front();
        }
      }
      if (count > sourceLimit
          || interval.start.linesTo(end, interval.payload[interval.payload.size() - 1] != '\n') > lineLimit)
      {
        bool owns;
        if (!before(doc, caret, end.position, owns))
          return Failed;
        if (owns || (final && caret == end.position))
        {
          // A line-heavy interval can fit the byte budget to the right of the caret.
          bool earlier;
          if (!before(doc, caret, interval.start.position, earlier))
            return Failed;
          if (!earlier || (caret.isNone() && interval.start.offset == 0))
          {
            this->discardFront(this->bytes_.size());
            this->starts_.clear();
            return this->selectScalar(doc, caret, interval, end) ? Drain : Failed;
          }
        }
        if (count > sourceLimit)
        {
          for (size_t i = lead; i < interval.payload.size(); ++i)
            this->context_.consume(interval.payload[i]);
          this->end_ = end;
          return Collect;
        }
      }
      this->starts_.push_back(interval.start);
      this->bytes_.insert(this->bytes_.end(), interval.payload.begin() + lead, interval.payload.end());
      this->end_ = end;
      return Collect;
    }

  private:
    typedef loka::core::ScopedPtr<SectionPage> Draft;
    static bool needsOverflowNotice(const SectionIndex &index, const Target &target)
    {
      return target.ordinal == index.count() && index.overflow();
    }

  public:
    PageHandle build(const loka::app::TextDocument &doc,
                     const SectionIndex &index,
                     const Target &target,
                     const Position &sectionEnd,
                     const Position &caret)
    {
      while (this->starts_.size() > 1
             && this->starts_.front().linesTo(this->end_, this->bytes_.back() != '\n') > lineLimit)
      {
        const SourceEdge &last = this->starts_.back();
        bool left;
        if (!before(doc, caret, last.position, left))
          return PageHandle();
        if (left)
        {
          this->bytes_.resize(last.offset - this->starts_.front().offset);
          this->end_ = last;
          this->starts_.pop_back();
        }
        else
        {
          this->discardFront(this->starts_[1].offset - this->starts_.front().offset);
          this->starts_.pop_front();
        }
      }
      const SourceEdge &a = this->starts_.empty() ? this->end_ : this->starts_.front();
      const bool above = a.position != index.start(0), below = this->end_.position != index.end();
      const bool cut = a.position != index.start(target.ordinal) || this->end_.position != sectionEnd;
      const bool overflow = needsOverflowNotice(index, target);
      Draft page(new (std::nothrow) SectionPage(target));
      if (!page.get())
        return PageHandle();
      page->interval.first = a.position;
      page->interval.end = this->end_.position;
      page->interval.includesEOF = !below;
      page->cut = cut;
      if (above)
        page->notice("more above");
      if (!page->parse(std::string(this->bytes_.begin(), this->bytes_.end()),
                       blockLimit - below - cut - overflow,
                       cellLimit,
                       this->context_,
                       this->end_.position == sectionEnd))
        return PageHandle();
      if (overflow)
        page->notice("Heading index full. Remaining headings share the last section.");
      if (below)
        page->notice("more below");
      if (cut)
        page->notice("preview cut here");
      if (!page->complete())
        return PageHandle();
      PageHandle result = PageHandle::TryWrap(page.get(), &release, 0);
      if (result.isValid())
        page.release();
      return result;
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
    const SectionIndex::Position &start = index.start(target.ordinal), &end = index.extentEnd(target.ordinal);
    SectionWindow window(start);
    char buffer[SectionWindow::chunkSize];
    {
      using namespace loka::app;
      TextReader reader(doc, start, end);
      OrdinaryInterval pending;
      SectionWindow::Selection state = SectionWindow::Collect;
      size_t total = 0, newlines = 0;

      for (;;)
      {
        TextChunk chunk;
        unsigned long n;
        TextReadResult result = reader.read(buffer, sizeof buffer, n, chunk);
        if (result == TEXT_READ_REFUSED)
          return PageHandle();
        if (result == TEXT_READ_END)
        {
          if (state != SectionWindow::Drain && !pending.payload.empty()
              && window.append(doc, caret, pending, SourceEdge(end, total, newlines), true) == SectionWindow::Failed)
            return PageHandle();
          break;
        }
        if (state == SectionWindow::Drain)
          continue;
        unsigned long first = 0;
        while (first < n && !ChunkLocation::scalarStart(buffer, n, first))
          ++first;
        pending.payload.append(buffer, first);
        if (first < n)
        {
          TextPosition p;
          if (!ChunkLocation::start(chunk, buffer, n, first).resolve(doc, p))
            return PageHandle();
          SourceEdge edge(p, total + first, newlines);
          if (!pending.payload.empty())
            state = window.append(doc, caret, pending, edge, false);
          if (state == SectionWindow::Failed)
            return PageHandle();
          pending.start = edge;
          pending.chunk = chunk;
          pending.payload.assign(buffer, n);
        }
        total += n;
        newlines += std::count(buffer, buffer + n, '\n');
      }
    }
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
