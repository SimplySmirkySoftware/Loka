#ifndef LOKA_SMIRKDOWN_EDIT_CAPTURE_HPP
#define LOKA_SMIRKDOWN_EDIT_CAPTURE_HPP

#include "app/text/TextReader.hpp"
#include "core/resource/Blob.hpp"
#include <algorithm>
#include <limits>

namespace smirkdown
{
  /** Completed LF-normalized UTF-8. Columns and characters count Unicode scalars. */
  class Snapshot
  {
    typedef loka::core::resource::Blob Blob;

  public:
    Snapshot()
        : revision_(0),
          characters_(0),
          words_(0),
          lines_(0)
    {
    }
    static Snapshot read(const loka::app::TextDocument &document)
    {
      using namespace loka::app;
      Blob bytes = Blob::Create();
      if (!bytes.isValid())
        return Snapshot();
      std::size_t used = 0;
      {
        TextReader reader(document);
        char chunk[256];
        unsigned long n;
        for (;;)
        {
          const TextReadResult result = reader.read(chunk, sizeof chunk, n);
          if (result == TEXT_READ_END)
            break;
          if (result == TEXT_READ_REFUSED)
            return Snapshot();
          const std::size_t maximum = (std::numeric_limits<std::size_t>::max)();
          if (n > maximum - used)
            return Snapshot();
          if (used + n > bytes.size())
          {
            const std::size_t doubled = bytes.size() <= maximum / 2 ? bytes.size() * 2 : maximum;
            if (!bytes.tryResize((std::max)(used + n, doubled)))
              return Snapshot();
          }
          std::memcpy(bytes.mutableData() + used, chunk, n);
          used += n;
        }
      }
      if (!bytes.tryResize(used))
        return Snapshot();
      bytes.sealBytes();
      return Snapshot(bytes, document.fact()->get().textRevision());
    }
    bool at(unsigned long revision) const
    {
      return this->body_.isCompleted() && this->revision_ == revision;
    }
    bool operator!=(const Snapshot &other) const
    {
      return this->body_ != other.body_;
    }
    const Blob &body() const
    {
      return this->body_;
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

    bool caret(const loka::app::TextDocument &document, unsigned long &line, unsigned long &column) const
    {
      const loka::app::TextDocumentFact fact = document.fact()->get();
      unsigned long offset;
      if (!this->at(fact.textRevision()) || !document.queryUtf8Offset(fact.caret(), offset)
          || offset > this->body_.size())
        return false;
      line = column = 1;
      const unsigned char *bytes = this->body_.data();
      for (unsigned long i = 0; i < offset; ++i)
      {
        if (bytes[i] == '\n')
        {
          ++line;
          column = 1;
        }
        else if (scalarStart(bytes[i]))
          ++column;
      }
      return true;
    }

  private:
    static bool scalarStart(unsigned char c)
    {
      return (c & 0xc0) != 0x80;
    }
    Snapshot(const Blob &bytes, unsigned long revision)
        : body_(bytes),
          revision_(revision),
          characters_(0),
          words_(0),
          lines_(1)
    {
      bool inWord = false;
      const unsigned char *data = bytes.data();
      for (std::size_t i = 0; i < bytes.size(); ++i)
      {
        const unsigned char c = data[i];
        this->characters_ += scalarStart(c);
        this->lines_ += c == '\n';
        const bool word = !(c == ' ' || (c >= '\t' && c <= '\r'));
        this->words_ += word && !inWord;
        inWord = word;
      }
    }
    Blob body_;
    unsigned long revision_, characters_, words_, lines_;
  };

  /** Selection publications leave capture alone, even after a refused attempt. */
  class Capture
  {
  public:
    void update(const loka::app::TextDocument &document,
                loka::app::scene::NodeState<Snapshot> &snapshot,
                loka::app::scene::NodeState<bool> &stale)
    {
      using namespace loka::app;
      const TextDocumentFact fact = document.fact()->get();
      if (fact.textRevision() == this->previous_.textRevision() && fact.state() == this->previous_.state())
        return;
      this->previous_ = fact;
      if (fact.state() != TEXT_DOCUMENT_READY)
      {
        stale.set(true);
        return;
      }
      if (!snapshot.get().at(fact.textRevision()))
      {
        const Snapshot next = Snapshot::read(document);
        if (!next.body().isCompleted())
        {
          stale.set(true);
          return;
        }
        snapshot.set(next);
      }
      stale.set(false);
    }

  private:
    loka::app::TextDocumentFact previous_;
  };
} // namespace smirkdown
#endif
