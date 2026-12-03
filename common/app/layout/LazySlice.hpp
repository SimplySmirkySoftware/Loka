#ifndef LOKA_APP_LAYOUT_LAZY_SLICE_HPP
#define LOKA_APP_LAYOUT_LAZY_SLICE_HPP

#include "app/layout/LazySpans.hpp"

namespace loka
{
  namespace app
  {
    namespace layout
    {

      /** Generation-local geometry. Bind exclusive int-aligned backing of capacity+1 ints
          (none for zero capacity). End all read borrows before begin or bind. Only a
          completed build has readable geometry. Frame queries return copies. */
      class LazySlice
      {
      public:
        enum Result
        {
          UNCHANGED,
          CHANGED,
          REFUSED
        };
        LazySlice()
            : storage_(0),
              capacity_(0),
              count_(0),
              written_(0),
              changed_(false),
              phase_(COMPLETE)
        {
        }
        bool bind(int *storage, unsigned capacity)
        {
          if (!span_detail::fits(capacity) || (capacity && !storage))
            return false;
          this->storage_ = storage;
          if (capacity)
            storage[0] = 0;
          this->capacity_ = capacity;
          this->count_ = 0;
          this->phase_ = COMPLETE;
          return true;
        }
        bool begin(unsigned count)
        {
          if (count > this->capacity_)
          {
            this->phase_ = BUILD_REFUSED;
            return false;
          }
          this->changed_ = this->phase_ != COMPLETE || count != this->count_;
          this->count_ = count;
          this->written_ = 0;
          this->phase_ = FILLING;
          return true;
        }
        bool append(int height)
        {
          if (this->phase_ != FILLING || this->written_ == this->count_ || !span_detail::dimension(height)
              || this->storage_[this->written_] > INT_MAX - height)
          {
            this->phase_ = BUILD_REFUSED;
            return false;
          }
          int next = this->storage_[this->written_] + height;
          ++this->written_;
          this->changed_ = this->changed_ || this->storage_[this->written_] != next;
          this->storage_[this->written_] = next;
          return true;
        }
        Result finish()
        {
          if (this->phase_ != FILLING || this->written_ != this->count_)
          {
            this->phase_ = BUILD_REFUSED;
            return REFUSED;
          }
          this->phase_ = COMPLETE;
          return this->changed_ ? CHANGED : UNCHANGED;
        }
        bool offset(unsigned j, int &out) const
        {
          if (this->phase_ != COMPLETE || j > this->count_)
            return false;
          out = this->count_ ? this->storage_[j] : 0;
          return true;
        }
        bool height(unsigned j, int &out) const
        {
          if (this->phase_ != COMPLETE || j >= this->count_)
            return false;
          out = this->storage_[j + 1] - this->storage_[j];
          return true;
        }
        bool frame(unsigned j, int base, int width, core::Frame &out) const
        {
          if (this->phase_ != COMPLETE || j >= this->count_ || base < 0 || !span_detail::dimension(width)
              || base > INT_MAX - this->storage_[j + 1])
            return false;
          out = core::Frame(0, base + this->storage_[j], width, this->storage_[j + 1] - this->storage_[j]);
          return true;
        }

      private:
        enum Phase
        {
          COMPLETE,
          FILLING,
          BUILD_REFUSED
        };
        LazySlice(const LazySlice &);
        LazySlice &operator=(const LazySlice &);
        int *storage_;
        unsigned capacity_, count_, written_;
        bool changed_;
        Phase phase_;
      };
    } // namespace layout
  } // namespace app
} // namespace loka
#endif
