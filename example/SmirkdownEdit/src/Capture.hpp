#ifndef LOKA_SMIRKDOWN_EDIT_CAPTURE_HPP
#define LOKA_SMIRKDOWN_EDIT_CAPTURE_HPP

#include "SectionIndex.hpp"
#include "core/Managed.hpp"
#include "core/util/ScopedPtr.hpp"
#include <new>
#include "core/Utf8Decode.hpp"
#include <cstring>
#include <climits>

namespace smirkdown
{
  /** Counts for one completed read of a document revision. Serial zero denotes no capture. */
  class Snapshot
  {
  public:
    Snapshot()
        : serial_(0),
          revision_(0),
          characters_(0),
          words_(0),
          lines_(0)
    {
    }
    Snapshot readNext(const loka::app::TextDocument &document) const
    {
      using namespace loka::app;
      loka::core::ScopedPtr<SectionIndex> index(new (std::nothrow) SectionIndex);
      if (!index.get())
        return Snapshot();
      Snapshot next;
      IndexPass pass;
      next.lines_ = 1;
      TextReader reader(document);
      enum
      {
        chunkSize = 256,
        maxCarry = 3
      };
      char bytes[chunkSize + maxCarry];
      std::size_t carry = 0;
      bool inWord = false;
      for (;;)
      {
        unsigned long n;
        TextChunk chunk;
        const TextReadResult result = reader.read(bytes + carry, chunkSize, n, chunk);
        if (result == TEXT_READ_REFUSED)
          return Snapshot();
        if (result == TEXT_READ_END)
        {
          if (carry || !index->finish(document, pass))
            return Snapshot();
          next.index_ = Index::TryWrap(index.get(), &releaseIndex, 0);
          if (!next.index_.isValid())
            return Snapshot();
          index.release();
          next.serial_ = this->serial_ == ULONG_MAX ? 1 : this->serial_ + 1;
          next.revision_ = document.fact()->get().textRevision();
          return next;
        }
        if (!index->consume(document, pass, chunk, bytes + carry, n))
          return Snapshot();
        const std::size_t length = carry + n;
        std::size_t offset = 0;
        unsigned int scalar;
        while (loka::core::detail::DecodeUtf8Codepoint(bytes, length, offset, scalar))
        {
          ++next.characters_;
          next.lines_ += scalar == '\n';
          const bool word = !isWhitespace(scalar);
          next.words_ += word && !inWord;
          inWord = word;
        }
        // The decoder leaves offset at the lead byte of an unfinished scalar.
        carry = length - offset;
        if (carry > maxCarry)
          return Snapshot();
        if (carry)
          std::memmove(bytes, bytes + offset, carry);
      }
    }
    const SectionIndex &index() const
    {
      return *this->index_;
    }
    bool at(unsigned long revision) const
    {
      return this->serial_ != 0 && this->revision_ == revision;
    }
    bool operator!=(const Snapshot &other) const
    {
      return this->serial_ != other.serial_;
    }
    unsigned long characters() const
    {
      return this->characters_;
    }
    unsigned long words() const
    {
      return this->words_;
    }
    unsigned long lines() const
    {
      return this->lines_;
    }

  private:
    typedef loka::core::Managed<const SectionIndex> Index;
    Index index_;
    static void releaseIndex(const SectionIndex *index, void *)
    {
      delete index;
    }
    static bool isWhitespace(unsigned int scalar)
    {
      return (scalar >= '\t' && scalar <= '\r') || scalar == ' ' || scalar == 0x85 || scalar == 0xa0 || scalar == 0x1680
             || (scalar >= 0x2000 && scalar <= 0x200a) || scalar == 0x2028 || scalar == 0x2029 || scalar == 0x202f
             || scalar == 0x205f || scalar == 0x3000;
    }
    unsigned long serial_, revision_, characters_, words_, lines_;
  };

  /** Selection publications leave capture alone, even after a refused attempt. */
  class Capture
  {
  public:
    void update(const loka::app::TextDocument &document, loka::app::scene::NodeState<Snapshot> &snapshot)
    {
      using namespace loka::app;
      const TextDocumentFact fact = document.fact()->get();
      if (fact.textRevision() == this->previous_.textRevision() && fact.state() == this->previous_.state())
        return;
      this->previous_ = fact;
      if (fact.state() != TEXT_DOCUMENT_READY)
        return;
      if (!snapshot.get().at(fact.textRevision()))
      {
        const Snapshot next = snapshot.get().readNext(document);
        if (!next.at(fact.textRevision()))
          return;
        snapshot.set(next);
      }
    }

  private:
    loka::app::TextDocumentFact previous_;
  };
} // namespace smirkdown
#endif
