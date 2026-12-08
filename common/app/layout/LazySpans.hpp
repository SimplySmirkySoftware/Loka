#ifndef LOKA_APP_LAYOUT_LAZY_SPANS_HPP
#define LOKA_APP_LAYOUT_LAZY_SPANS_HPP

#include "app/layout/LazyGeometry.hpp"
#include "core/LokaAlloc.hpp"
#include <climits>
#include <cstring>

namespace loka
{
  namespace app
  {
    namespace layout
    {

      namespace span_detail
      {
        inline bool dimension(int value)
        {
          return value > 0 && value <= SHRT_MAX;
        }
        inline bool fits(unsigned capacity)
        {
          return capacity < UINT_MAX && static_cast<size_t>(capacity) < static_cast<size_t>(-1) / sizeof(int);
        }
      } // namespace span_detail

      /** Owned global prefix table. Only finish or a successful delta publishes a baseline. */
      class LazySpans
      {
      public:
        /** Measurement inputs. List identity is borrowed and compared only. */
        struct Stamp
        {
          const void *list;
          unsigned long structure, content;
          int width;
          unsigned length;
          unsigned long environment;
          bool sameConstraints(const Stamp &s) const
          {
            return this->width == s.width && this->environment == s.environment;
          }
          bool operator==(const Stamp &s) const
          {
            return list == s.list && structure == s.structure && content == s.content && sameConstraints(s)
                   && length == s.length;
          }
        };
        enum Status
        {
          READY,
          INVALID,
          INT_RANGE,
          ALLOC
        };
        /** BUILDING admits append/finish. REBUILD leaves the baseline available
            for a full begin. REPEATED reuses completed prefixes and reports their availability on recovery. */
        enum Action
        {
          BUILDING,
          APPLIED,
          REPEATED,
          REBUILD,
          REFUSED
        };
        struct Result
        {
          Action action;
          bool extentChanged, prefixChanged;
          Result(Action a, bool extent = false, bool prefix = false)
              : action(a),
                extentChanged(extent),
                prefixChanged(prefix)
          {
          }
        };

        LazySpans()
            : ends_(0),
              capacity_(0),
              completed_(),
              attempt_(),
              admission_(0),
              published_(INVALID),
              phase_(IDLE),
              written_(0),
              changed_(false),
              oldTotal_(0)
        {
        }
        ~LazySpans()
        {
          core::LokaFreeRaw(this->ends_, site());
        }

        /** Grow the reservation before a build. Existing completed prefixes survive growth.
            Use begin to associate a reservation refusal with an admission. */
        bool reserve(unsigned capacity)
        {
          if (!span_detail::fits(capacity))
            return false;
          if (this->ends_ && capacity <= this->capacity_)
            return true;
          int *replacement =
              static_cast<int *>(core::LokaAllocRaw((static_cast<size_t>(capacity) + 1) * sizeof(int), site()));
          if (!replacement)
            return false;
          // During a same-length rebuild, unvisited ends still supply the comparison.
          unsigned live = this->published_ == READY || this->completed_.list ? this->completed_.length : 0;
          if (building() && this->written_ > live)
            live = this->written_;
          if (live)
            std::memcpy(replacement, this->ends_, (static_cast<size_t>(live) + 1) * sizeof(int));
          replacement[0] = 0;
          core::LokaFreeRaw(this->ends_, site());
          this->ends_ = replacement;
          this->capacity_ = capacity;
          return true;
        }

        Status status() const
        {
          return building() ? INVALID : this->published_;
        }
        LazyExtent extent() const
        {
          LazyExtent e = {LAZY_EXTENT_INVALID_INPUT, core::Frame()};
          if (status() == INT_RANGE)
            e.status = LAZY_EXTENT_INT_RANGE_REFUSED;
          if (status() == READY)
          {
            e.status = LAZY_EXTENT_READY;
            e.frame = core::Frame(
                0, 0, this->completed_.length ? this->completed_.width : 0, this->ends_[this->completed_.length]);
          }
          return e;
        }
        /** Returned stamp pointers are borrowed until the next mutating operation. */
        const Stamp *completedStamp() const
        {
          return status() == READY && this->completed_.list ? &this->completed_ : 0;
        }
        /** The ready table still positions this pass when its measurements cannot seed another admission. */
        const Stamp *publishedStamp() const
        {
          return status() == READY ? &this->attempt_ : 0;
        }
        /** Keep published ends and dimensions, dropping only the identity used for reuse and deltas. O(1). */
        void discardBaseline()
        {
          this->completed_.list = 0;
        }
        const Stamp *failedStamp() const
        {
          return this->phase_ == FAILED || this->phase_ == TRANSIENT_FAILURE ? &this->attempt_ : 0;
        }

        /** admission identifies a distinct external change, including a position-only scroll.
            A reservation refusal can retry at the next admission with the same measurement stamp. */
        Result begin(const Stamp &s, unsigned capacity, unsigned long admission)
        {
          if (building())
            return REFUSED;
          if (this->attempt_ == s
              && (this->phase_ == FAILED || (this->phase_ == TRANSIENT_FAILURE && this->admission_ == admission)))
            return REFUSED;
          start(s, admission);
          if (!s.list || !span_detail::dimension(s.width))
            return publish(INVALID);
          if (!span_detail::fits(capacity))
            return publish(INT_RANGE, TRANSIENT_FAILURE);
          if (s.length > capacity || !reserve(capacity))
            return publish(ALLOC, TRANSIENT_FAILURE);
          if (this->completed_ == s)
          {
            bool recovered = this->published_ != READY;
            this->published_ = READY;
            this->phase_ = IDLE;
            return Result(REPEATED, recovered, recovered);
          }
          this->phase_ = FILLING;
          return BUILDING;
        }
        /** Abort one refused source read (delta or full fill). O(1), no row walk. */
        Result measurementRefused(const Stamp &s, unsigned long admission)
        {
          this->attempt_ = s;
          this->admission_ = admission;
          this->completed_ = Stamp();
          return this->publishFailure(INVALID, TRANSIENT_FAILURE);
        }
        /** After BUILDING, finish once, including after an append refusal. */
        bool append(int height)
        {
          if (this->phase_ != FILLING)
            return false;
          if (this->written_ >= this->attempt_.length || !span_detail::dimension(height))
          {
            this->phase_ = BAD_INPUT;
            return false;
          }
          if (this->ends_[this->written_] > INT_MAX - height)
          {
            this->phase_ = BAD_SUM;
            return false;
          }
          int next = this->ends_[this->written_] + height;
          ++this->written_;
          if (!this->changed_ && this->ends_[this->written_] != next)
            this->changed_ = true;
          this->ends_[this->written_] = next;
          return true;
        }
        Result finish()
        {
          if (!building())
            return REFUSED;
          if (this->phase_ == BAD_SUM)
            return publish(INT_RANGE);
          if (this->phase_ != FILLING || this->written_ != this->attempt_.length)
            return publish(INVALID);
          return publish(READY);
        }
        Result update(const Stamp &previous, const Stamp &next, unsigned i, int height, unsigned long admission = 0)
        {
          return edit(UPDATE, previous, next, i, height, admission);
        }
        Result insert(const Stamp &previous, const Stamp &next, unsigned i, int height, unsigned long admission = 0)
        {
          return edit(INSERT, previous, next, i, height, admission);
        }
        Result remove(const Stamp &previous, const Stamp &next, unsigned i, unsigned long admission = 0)
        {
          return edit(REMOVE, previous, next, i, 0, admission);
        }

        /** Includes the terminal prefix at first == length. */
        bool base(const Stamp &s, unsigned first, int &out) const
        {
          if (status() != READY || !(s == this->attempt_) || first > this->completed_.length)
            return false;
          out = this->ends_[first];
          return true;
        }
        /** Horizontal selection uses the completed measurement width for every row. */
        LazyWindow indicesIn(const core::Frame &v, unsigned short margin) const
        {
          LazyWindow empty = {0, 0};
          if (status() != READY || !v.hasSize() || v.x >= this->completed_.width || v.x <= -v.width
              || v.y > INT_MAX - v.height)
            return empty;
          unsigned first = bound(v.y, true), last = bound(v.y + v.height, false);
          if (first == last)
            return empty;
          first = first > margin ? first - margin : 0;
          last += margin < this->completed_.length - last ? margin : this->completed_.length - last;
          LazyWindow window = {first, last - first};
          return window;
        }

      private:
        enum Phase
        {
          IDLE,
          FILLING,
          BAD_INPUT,
          BAD_SUM,
          FAILED,
          TRANSIENT_FAILURE
        };
        enum Edit
        {
          UPDATE,
          INSERT,
          REMOVE
        };
        bool building() const
        {
          return this->phase_ == FILLING || this->phase_ == BAD_INPUT || this->phase_ == BAD_SUM;
        }
        static core::LokaAllocationSite site()
        {
          return core::LokaAllocationSite("LazySpans", "Prefix");
        }
        unsigned bound(int edge, bool nearEdge) const
        {
          unsigned lo = 0, hi = this->completed_.length;
          while (lo < hi)
          {
            unsigned mid = lo + (hi - lo) / 2;
            if (nearEdge ? this->ends_[mid + 1] <= edge : this->ends_[mid] < edge)
              lo = mid + 1;
            else
              hi = mid;
          }
          return lo;
        }
        void start(const Stamp &s, unsigned long admission)
        {
          this->oldTotal_ = this->published_ == READY ? this->ends_[this->completed_.length] : 0;
          this->changed_ = this->published_ != READY || this->completed_.length != s.length;
          this->written_ = 0;
          this->attempt_ = s;
          this->admission_ = admission;
        }
        Result publish(Status status, Phase failure = FAILED)
        {
          if (status != READY)
          {
            if (failure == FAILED || !(this->completed_ == this->attempt_))
              this->completed_ = Stamp();
            return this->publishFailure(status, failure);
          }
          bool extentChanged = this->published_ != status;
          if (this->published_ == READY)
          {
            extentChanged = this->oldTotal_ != this->ends_[this->attempt_.length]
                            || (this->completed_.length ? this->completed_.width : 0)
                                   != (this->attempt_.length ? this->attempt_.width : 0);
          }
          this->published_ = READY;
          this->phase_ = IDLE;
          this->completed_ = this->attempt_;
          return Result(APPLIED, extentChanged, this->changed_);
        }
        Result publishFailure(Status status, Phase failure)
        {
          const Result result(REFUSED, this->published_ != status, this->published_ == READY);
          this->published_ = status;
          this->phase_ = failure;
          return result;
        }
        Result
        edit(Edit kind, const Stamp &previous, const Stamp &next, unsigned i, int height, unsigned long admission)
        {
          if (status() == READY && this->completed_ == next)
            return REPEATED;
          if (!completedStamp() || !(previous == this->completed_))
            return REBUILD;
          Stamp expected = previous;
          if (kind == UPDATE)
            ++expected.content;
          else
          {
            ++expected.structure;
            if (kind == INSERT)
              ++expected.length;
            else if (expected.length)
              --expected.length;
            else
              return REBUILD;
          }
          if (!(expected == next) || i > previous.length || (kind != INSERT && i == previous.length)
              || next.length > this->capacity_)
            return REBUILD;
          this->start(next, admission);
          if (kind != REMOVE && !span_detail::dimension(height))
            return publish(INVALID);
          int oldHeight = kind == INSERT ? 0 : this->ends_[i + 1] - this->ends_[i];
          int delta = height - oldHeight;
          if (delta > 0 && this->oldTotal_ > INT_MAX - delta)
            return publish(INT_RANGE);
          if (kind == INSERT)
          {
            for (unsigned j = next.length; j > i; --j)
              this->ends_[j] = this->ends_[j - 1] + delta;
          }
          else if (delta)
          {
            for (unsigned j = i + 1; j <= next.length; ++j)
              this->ends_[j] = this->ends_[j + (kind == REMOVE)] + delta;
          }
          this->changed_ = delta != 0;
          return publish(READY);
        }
        LazySpans(const LazySpans &);
        LazySpans &operator=(const LazySpans &);
        int *ends_;
        unsigned capacity_;
        Stamp completed_, attempt_;
        unsigned long admission_;
        Status published_;
        Phase phase_;
        unsigned written_;
        bool changed_;
        int oldTotal_;
      };

    } // namespace layout
  } // namespace app
} // namespace loka
#endif
