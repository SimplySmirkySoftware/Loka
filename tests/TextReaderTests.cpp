#include "TextReaderTests.hpp"
#include "support/TextDocumentAccess.hpp"
#include "testing/app/TextPositionTestAccess.hpp"
#include "support/WindowAdmissionTestApp.hpp"
#include "support/TestVerify.hpp"
#include "platform/null/NullWindow.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "testing/scene/SceneTestFlow.hpp"
#include "app/nodes/boundary/StdComposition.hpp"
#include "app/text/TextDocumentPublisher.hpp"
#include <cstring>
#include <vector>
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define LOKA_TEXT_CHUNK_PIN_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__)
#define LOKA_TEXT_CHUNK_PIN_ASAN 1
#endif
#if defined(__linux__) && !defined(NDEBUG) && !defined(LOKA_TEXT_CHUNK_PIN_ASAN)
#define LOKA_TEXT_CHUNK_FORK_PIN 1
#endif
#ifdef LOKA_TEXT_CHUNK_FORK_PIN
#include <cerrno>
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#endif
namespace
{
  using namespace loka::app;
  using namespace loka::app::scene;
  using namespace loka::app::testing;
  class ReaderRoot : public BoundaryNodeFor<ReaderRoot>
  {
  public:
    TextDocument *text;
    explicit ReaderRoot(const BoundaryPropsFor<ReaderRoot> &p)
        : BoundaryNodeFor<ReaderRoot>(p),
          text(new TextDocument)
    {
      this->document(*this->text);
    }
    ~ReaderRoot()
    {
      delete this->text;
    }
    virtual void composeNode(NodeComposition &) {}
    void destroyDocument()
    {
      delete this->text;
      this->text = 0;
    }
    void reclaimRegistration()
    {
      TextDocumentRegistration *row = TextDocumentAccess::registration(*this->text);
      this->unlinkParticipant(*row);
      row->reclaim();
    }
  };
  WindowProps readerProps()
  {
    WindowProps p;
    p.scene(new Scene(Boundary<ReaderRoot>()));
    return p;
  }
  class ReaderController : public NullScenePlatformController
  {
  public:
    struct ChunkCall
    {
      unsigned long end, bytes;
      TextChunkResult result;
    };
    std::vector<ChunkCall> traffic;
    unsigned reads, commits;
    bool unsupported;
    ReaderController()
        : reads(0),
          commits(0),
          unsupported(false)
    {
    }
    virtual bool readTextStore(TextStoreRow &row, TextStoreReading &out)
    {
      ++this->reads;
      return NullScenePlatformController::readTextStore(row, out);
    }
    virtual void commitMarkedText(TextStoreRow &row)
    {
      ++this->commits;
      NullScenePlatformController::commitMarkedText(row);
    }
    virtual TextChunkResult readTextChunk(TextStoreRow &row,
                                          unsigned long &offset,
                                          unsigned long end,
                                          char *out,
                                          unsigned long capacity,
                                          unsigned long &n)
    {
      LOKA_VERIFY(capacity > 0);
      const TextChunkResult result =
          this->unsupported ? IPlatformController::readTextChunk(row, offset, end, out, capacity, n)
                            : NullScenePlatformController::readTextChunk(row, offset, end, out, capacity, n);
      const ChunkCall call = {end, n, result};
      this->traffic.push_back(call);
      return result;
    }
  };
  struct ReaderFixture
  {
    ReaderController controller;
    NullPlatformContext context;
    NullWindow window;
    WindowAdmissionTestApp app;
    ReaderFixture()
        : window(&this->context, readerProps(), &this->controller),
          app(this->window)
    {
      this->app.flush();
      this->app.reconcileAtCompletion();
    }
    ReaderRoot &root()
    {
      return *static_cast<ReaderRoot *>(loka::dsl::testing::SceneTestAccess::rootBoundary(*this->window.scene()));
    }
    TextDocument &text()
    {
      return *this->root().text;
    }
    void body(const std::string &body)
    {
      TextDocumentAccess::body(this->text(), body);
      this->app.reconcileAtCompletion();
    }
  };
  std::string readAll(TextReader &reader, unsigned long capacity)
  {
    char out[512];
    unsigned long n = 99;
    std::string result;
    TextReadResult r;
    while ((r = reader.read(out, capacity, n)) == TEXT_READ_MORE)
    {
      LOKA_VERIFY(n > 0 && n <= capacity);
      std::size_t scalarOffset = 0;
      unsigned int scalar;
      while (scalarOffset < n)
        LOKA_VERIFY(loka::core::detail::DecodeUtf8Codepoint(out, n, scalarOffset, scalar));
      result.append(out, n);
    }
    LOKA_VERIFY(r == TEXT_READ_END && n == 0);
    LOKA_VERIFY(reader.read(out, capacity, n) == TEXT_READ_END && n == 0);
    return result;
  }
  void refused(TextReader &reader, TextReadRefusal reason)
  {
    char out[8];
    unsigned long n = 99;
    LOKA_VERIFY(reader.read(out, sizeof out, n) == TEXT_READ_REFUSED && n == 0);
    LOKA_VERIFY(reader.refusal() == reason);
    LOKA_VERIFY(reader.read(out, 0, n) == TEXT_READ_REFUSED && n == 0);
    LOKA_VERIFY(reader.refusal() == reason);
  }
  TextPosition native(TextDocument &doc, unsigned long offset)
  {
    return TextPositionTestAccess::make(doc.fact()->get().textRevision(), offset);
  }
  void replaceBody(ReaderFixture &f, const char *body)
  {
    loka::core::resource::Blob bytes = loka::core::resource::Blob::Create();
    LOKA_VERIFY(bytes.tryAssign(reinterpret_cast<const unsigned char *>(body), std::strlen(body)));
    bytes.sealBytes();
    TextReplacement replacement;
    LOKA_VERIFY(TextReplacement::FromUtf8(bytes, TextPlacement::End(), replacement) == TEXT_DOCUMENT_OK);
    const unsigned long before = f.text().fact()->get().textRevision();
    LOKA_VERIFY(f.text().replace(replacement) == POST_ACCEPTED);
    f.app.reconcileAtCompletion();
    LOKA_VERIFY(f.text().replaceReply()->get().kind() == Reply<TextReplacement>::GRANTED);
    const TextDocumentFact &fact = f.text().fact()->get();
    LOKA_VERIFY(fact.state() == TEXT_DOCUMENT_READY && fact.textRevision() == before + 1);
    LOKA_VERIFY(fact.origin().revision() == fact.textRevision());
  }
} // namespace
void testTextReaderChunks()
{
  ReaderFixture f;
  const std::string body = "a\r\r\nb\nc\r\xf0\x9f\x98\x80\xc3\xa9";
  const std::string logical = "a\n\nb\nc\n\xf0\x9f\x98\x80\xc3\xa9";
  f.body(body);
  const unsigned long capacities[] = {4, 5, 7, 512, 13};
  for (unsigned i = 0; i < 5; ++i)
  {
    TextReader reader(f.text());
    LOKA_VERIFY(readAll(reader, capacities[i]) == logical);
  }
  unsigned long length = 99;
  LOKA_VERIFY(f.text().queryLength(length) && length == logical.size());
}
void testTextReaderCapacity()
{
  ReaderFixture f;
  f.body("abcd");
  for (unsigned long capacity = 0; capacity < 4; ++capacity)
  {
    TextReader reader(f.text());
    char out[4];
    unsigned long n = 99;
    LOKA_VERIFY(reader.read(out, capacity, n) == TEXT_READ_REFUSED && n == 0);
    refused(reader, TEXT_READ_RANGE);
  }
}
void testTextReaderRanges()
{
  ReaderFixture f;
  f.body("a\r\nb\xc3\xa9");
  TextReader empty(f.text(), native(f.text(), 3), native(f.text(), 3));
  LOKA_VERIFY(readAll(empty, 4).empty());
  TextReader backward(f.text(), native(f.text(), 3), native(f.text(), 0));
  refused(backward, TEXT_READ_RANGE);
  TextReader splitStart(f.text(), native(f.text(), 2), native(f.text(), 3));
  refused(splitStart, TEXT_READ_RANGE);
  TextReader splitEnd(f.text(), native(f.text(), 0), native(f.text(), 5));
  refused(splitEnd, TEXT_READ_RANGE);
  TextReader past(f.text(), native(f.text(), 0), native(f.text(), 99));
  refused(past, TEXT_READ_RANGE);
  TextReader stale(f.text(), TextPositionTestAccess::make(0, 0), native(f.text(), 3));
  refused(stale, TEXT_READ_NOT_READY);
}
void testTextReaderNotReady()
{
  TextDocument doc;
  TextReader reader(doc);
  refused(reader, TEXT_READ_NOT_READY);
  ReaderFixture f;
  f.controller.unsupported = true;
  TextReader unsupported(f.text());
  refused(unsupported, TEXT_READ_NOT_READY);
}
void testTextReaderPending()
{
  ReaderFixture f;
  TextReader reader(f.text());
  TextDocumentAccess::body(f.text(), "pending");
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderMarked()
{
  ReaderFixture f;
  TextDocumentAccess::uncommitted(f.text(), "marked");
  f.app.reconcileAtCompletion();
  TextReader reader(f.text());
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderRevision()
{
  ReaderFixture f;
  f.body("abcdefgh");
  TextReader reader(f.text());
  char out[4];
  unsigned long n;
  LOKA_VERIFY(reader.read(out, 4, n) == TEXT_READ_MORE && n == 4);
  f.body("new body");
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderWithdraw()
{
  ReaderFixture f;
  TextReader reader(f.text());
  TextDocumentAccess::withdraw(f.text());
  LOKA_VERIFY(!TextDocumentAccess::connected(reader));
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderDirectReclaim()
{
  ReaderFixture f;
  TextReader reader(f.text());
  f.root().reclaimRegistration();
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderSceneReplacement()
{
  ReaderFixture f;
  TextReader reader(f.text());
  Scene *candidate = new Scene(Boundary<ReaderRoot>());
  LOKA_VERIFY(f.window.sceneManager()->requestReplacement(candidate));
  f.app.flush();
  f.app.reconcileAtCompletion();
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderDocumentFirst()
{
  ReaderFixture f;
  TextReader reader(f.text());
  f.root().destroyDocument();
  refused(reader, TEXT_READ_NOT_READY);
  const unsigned reads = f.controller.reads, commits = f.controller.commits;
  f.app.reconcileAtCompletion();
  f.app.commitTextInput();
  LOKA_VERIFY(f.controller.reads == reads && f.controller.commits == commits);
}
void testTextReaderRegistrationFirst()
{
  ReaderFixture f;
  TextReader reader(f.text());
  f.root().reclaimRegistration();
  unsigned long n = 99;
  LOKA_VERIFY(!f.text().queryLength(n) && n == 99);
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderDestroyAfterCut()
{
  ReaderFixture f;
  TextReader *reader = new TextReader(f.text());
  f.root().reclaimRegistration();
  delete reader;
}
void testTextReaderStoreRetired()
{
  ReaderFixture f;
  TextReader reader(f.text());
  f.controller.destroy();
  f.controller.drainNativeRetirements();
  refused(reader, TEXT_READ_NOT_READY);
}
void testTextReaderRefusalReasons()
{
  ReaderFixture f;
  const char *invalid[] = {"\x80", "\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82"};
  for (unsigned i = 0; i < 5; ++i)
  {
    f.body(invalid[i]);
    TextReader reader(f.text());
    refused(reader, TEXT_READ_MALFORMED);
  }
  f.body("abc");
  TextReader resource(f.text());
  failTextChunkReads(1);
  refused(resource, TEXT_READ_RESOURCE);
  TextReader valid(f.text());
  LOKA_VERIFY(readAll(valid, 4) == "abc");
}
void testTextReaderLineQueries()
{
  ReaderFixture f;
  const std::string bodies[] = {"", "\n", "\n\r\n\r", "a\r\r\nb", std::string(256, 'a') + "\n\nend\n"};
  for (unsigned b = 0; b < 5; ++b)
  {
    f.body(bodies[b]);
    TextReader all(f.text());
    const std::string logical = readAll(all, 7);
    unsigned long count = 0, expected = 1;
    for (std::size_t i = 0; i < logical.size(); ++i)
      if (logical[i] == '\n')
        ++expected;
    LOKA_VERIFY(f.text().queryLineCount(count) && count == expected);
    std::size_t begin = 0;
    for (unsigned long line = 0; line < count; ++line)
    {
      TextPosition start, end;
      LOKA_VERIFY(f.text().queryLineRange(line, start, end));
      std::size_t stop = logical.find('\n', begin);
      if (stop == std::string::npos)
        stop = logical.size();
      TextReader part(f.text(), start, end);
      LOKA_VERIFY(readAll(part, 5) == logical.substr(begin, stop - begin));
      begin = stop + 1;
    }
    TextPosition start, end;
    LOKA_VERIFY(!f.text().queryLineRange(count, start, end));
  }
}
void testTextReaderBridges()
{
  ReaderFixture f;
  f.body("a\r\r\nb\xf0\x9f\x98\x80\xc3\xa9");
  const unsigned long logical[] = {0, 1, 2, 3, 4, 8, 10};
  const unsigned long nativeOffsets[] = {0, 1, 2, 4, 5, 9, 11};
  const unsigned long utf16[] = {0, 1, 2, 3, 4, 6, 7};
  for (unsigned i = 0; i < 7; ++i)
  {
    TextPosition pos;
    unsigned long result = 99;
    LOKA_VERIFY(f.text().queryPositionAtUtf8(logical[i], pos));
    LOKA_VERIFY(pos == native(f.text(), nativeOffsets[i]));
    LOKA_VERIFY(f.text().queryUtf8Offset(pos, result) && result == logical[i]);
    LOKA_VERIFY(f.text().queryUtf16Offset(pos, result) && result == utf16[i]);
  }
  const unsigned long invalidNative[] = {3, 6, 7, 8, 10, 12, kTextNativeEnd};
  for (unsigned i = 0; i < 7; ++i)
  {
    unsigned long result = 99;
    LOKA_VERIFY(!f.text().queryUtf8Offset(native(f.text(), invalidNative[i]), result) && result == 99);
    LOKA_VERIFY(!f.text().queryUtf16Offset(native(f.text(), invalidNative[i]), result) && result == 99);
  }
  const unsigned long invalidLogical[] = {5, 6, 7, 9, 11};
  for (unsigned i = 0; i < 5; ++i)
  {
    TextPosition pos;
    LOKA_VERIFY(!f.text().queryPositionAtUtf8(invalidLogical[i], pos) && pos.isNone());
  }
  unsigned long result = 99;
  LOKA_VERIFY(!f.text().queryUtf8Offset(TextPositionTestAccess::make(0, 0), result));
  LOKA_VERIFY(!f.text().queryUtf16Offset(TextPositionTestAccess::make(0, 0), result));
  const std::size_t calls = f.controller.traffic.size();
  TextPosition zero;
  LOKA_VERIFY(f.text().queryPositionAtUtf8(0, zero) && f.controller.traffic.size() == calls);
}
void testTextChunkReplay()
{
  ReaderFixture f;
  const std::string scalar = "\xf0\x9f\x98\x80";
  for (unsigned mixed = 0; mixed < 2; ++mixed)
  {
    std::string body(1100, 'a');
    if (mixed)
      body.replace(255, 4, scalar);
    f.body(body);
    TextReader reader(f.text());
    TextChunk chunk;
    char out[1024];
    unsigned long n;
    LOKA_VERIFY(reader.read(out, sizeof out, n, chunk) == TEXT_READ_MORE && n == sizeof out);
    const std::size_t calls = f.controller.traffic.size();
    const unsigned long offset = mixed ? 512 : 700;
    TextPosition pos;
    LOKA_VERIFY(f.text().queryPosition(chunk, 0, pos) && pos == native(f.text(), 0));
    LOKA_VERIFY(f.controller.traffic.size() == calls);
    LOKA_VERIFY(f.text().queryPosition(chunk, n, pos) && pos == native(f.text(), n));
    LOKA_VERIFY(f.controller.traffic.size() == calls);
    LOKA_VERIFY(f.text().queryPosition(chunk, offset, pos) && pos == native(f.text(), offset));
    LOKA_VERIFY(f.controller.traffic.size() == calls + 3);
    const unsigned long sizes[] = {mixed ? 255UL : 256UL, 256, mixed ? 1UL : 188UL};
    for (unsigned i = 0; i < 3; ++i)
    {
      LOKA_VERIFY(f.controller.traffic[calls + i].end == n);
      LOKA_VERIFY(f.controller.traffic[calls + i].bytes == sizes[i]);
    }
    failTextChunkReadsAfter(1, 1);
    const TextPosition saved = pos;
    LOKA_VERIFY(!f.text().queryPosition(chunk, 600, pos) && pos == saved);
    LOKA_VERIFY(readAll(reader, 128) == body.substr(n));
  }
}

void testTextChunkRangeAndLifetime()
{
  ReaderFixture f;
  f.body("omitABC\r\n\xf0\x9f\x98\x80"
         "DEF\rTAIL");
  TextChunk first, last;
  TextPosition start, end;
  char out[4];
  unsigned long n;
  {
    TextReader range(f.text(), native(f.text(), 4), native(f.text(), 17));
    LOKA_VERIFY(range.read(out, 4, n, first) == TEXT_READ_MORE && std::string(out, n) == "ABC\n");
    LOKA_VERIFY(range.read(out, 4, n, last) == TEXT_READ_MORE && std::string(out, n) == "\xf0\x9f\x98\x80");
    const std::size_t calls = f.controller.traffic.size();
    LOKA_VERIFY(f.text().queryPosition(first, 0, start) && start == native(f.text(), 4));
    LOKA_VERIFY(f.controller.traffic.size() == calls);
    LOKA_VERIFY(f.text().queryPosition(first, 3, start) && start == native(f.text(), 7));
    LOKA_VERIFY(f.text().queryPosition(first, 4, start) && start == native(f.text(), 9));
    start = native(f.text(), 4);
    LOKA_VERIFY(!f.text().queryPosition(last, 1, start) && start == native(f.text(), 4));
    LOKA_VERIFY(range.read(out, 4, n, last) == TEXT_READ_MORE && std::string(out, n) == "DEF\n");
    LOKA_VERIFY(range.read(out, 4, n, last) == TEXT_READ_END && n == 0);
    LOKA_VERIFY(f.text().queryPosition(last, 4, end) && end == native(f.text(), 17));
  }
  LOKA_VERIFY(f.text().queryPosition(first, 2, start) && start == native(f.text(), 6));
  LOKA_VERIFY(f.text().queryPosition(last, 4, end));
  int order = 0;
  LOKA_VERIFY(f.text().queryOrder(start, end, order) && order == -1);
  TextReader part(f.text(), start, end);
  LOKA_VERIFY(readAll(part, 4)
              == "C\n\xf0\x9f\x98\x80"
                 "DEF\n");
  TextReader empty(f.text(), end, end);
  TextChunk none;
  LOKA_VERIFY(empty.read(out, 4, n, none) == TEXT_READ_END && n == 0);
  LOKA_VERIFY(!f.text().queryPosition(none, 0, start) && start == native(f.text(), 6));
}

void testTextChunkRefusals()
{
  ReaderFixture f;
  TextReader empty(f.text());
  char out[4];
  unsigned long n;
  TextChunk chunk;
  TextPosition pos;
  LOKA_VERIFY(f.text().queryPositionAtUtf8(0, pos) && pos == native(f.text(), 0));
  LOKA_VERIFY(empty.read(out, 4, n, chunk) == TEXT_READ_END && n == 0);
  LOKA_VERIFY(!f.text().queryPosition(chunk, 0, pos) && pos == native(f.text(), 0));

  f.body("abcdmore");
  TextReader reader(f.text());
  LOKA_VERIFY(reader.read(out, 4, n, chunk) == TEXT_READ_MORE && n == 4);
  pos = native(f.text(), 2);
  const std::size_t calls = f.controller.traffic.size();
  LOKA_VERIFY(!f.text().queryPosition(chunk, n + 1, pos) && pos == native(f.text(), 2));
  LOKA_VERIFY(f.controller.traffic.size() == calls);
  failTextChunkReads(1);
  LOKA_VERIFY(reader.read(out, 4, n, chunk) == TEXT_READ_REFUSED && n == 0);
  LOKA_VERIFY(f.text().queryPosition(chunk, 2, pos) && pos == native(f.text(), 2));
  const TextPosition expectedCaret = native(f.text(), 3);
  LOKA_VERIFY(f.text().fact()->get().caret() != expectedCaret);
  TextDocumentAccess::selection(f.text(), 3, 3);
  f.app.reconcileAtCompletion();
  LOKA_VERIFY(f.text().fact()->get().caret() == expectedCaret);
  LOKA_VERIFY(f.text().queryPosition(chunk, 2, pos) && pos == native(f.text(), 2));
  TextDocumentAccess::uncommitted(f.text(), "marked");
  f.app.reconcileAtCompletion();
  LOKA_VERIFY(f.text().fact()->get().state() == TEXT_DOCUMENT_MARKED);
  LOKA_VERIFY(!f.text().queryPosition(chunk, 0, pos) && pos == native(f.text(), 2));
}

void testTextChunkPendingAndStale()
{
  ReaderFixture f;
  f.body("same");
  TextReader reader(f.text());
  char out[4];
  unsigned long n;
  TextChunk chunk;
  LOKA_VERIFY(reader.read(out, 4, n, chunk) == TEXT_READ_MORE);
  const TextPosition before = native(f.text(), 3);
  TextPosition pos = before;
  const TextChunk saved = chunk;
  TextDocumentAccess::body(f.text(), "same");
  LOKA_VERIFY(!f.text().queryPosition(chunk, n, pos) && pos == before);
  LOKA_VERIFY(!f.text().queryPosition(chunk, 2, pos) && pos == before);
  f.app.reconcileAtCompletion();
  LOKA_VERIFY(!f.text().queryPosition(saved, 0, pos) && pos == before);
  LOKA_VERIFY(reader.read(out, 4, n, chunk) == TEXT_READ_REFUSED);

  TextReader fresh(f.text());
  LOKA_VERIFY(fresh.read(out, 4, n, chunk) == TEXT_READ_MORE);
  LOKA_VERIFY(std::string(out, n) == "same");
  replaceBody(f, "same");
  LOKA_VERIFY(!f.text().queryPosition(chunk, 2, pos) && pos == before);
}

namespace
{
  const char kExtentDiagnostic[] = "chunk exceeds this document's replacement extent";
  const char kReplayDiagnostic[] = "interior replay contradicts the issued chunk";

#ifdef LOKA_TEXT_CHUNK_FORK_PIN
  struct ChunkChildResult
  {
    int status;
    std::string message;

    bool matchesAssertion(const char *expected) const
    {
      return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT && message.find(expected) != std::string::npos;
    }
  };

  struct ChunkQueryProbe
  {
    TextDocument &document;
    const TextChunk &chunk;
    unsigned long offset;

    void operator()() const
    {
      TextPosition pos;
      if (!document.queryPosition(chunk, offset, pos))
        _exit(1);
    }
  };

  template <class Probe> ChunkChildResult runChunkChild(Probe probe)
  {
    int output[2];
    LOKA_VERIFY(pipe(output) == 0);
    const pid_t pid = fork();
    LOKA_VERIFY(pid >= 0);
    if (pid == 0)
    {
      close(output[0]);
      if (dup2(output[1], STDERR_FILENO) < 0)
        _exit(2);
      if (output[1] != STDERR_FILENO)
        close(output[1]);
      // A stalled child dies by SIGALRM, which closes the pipe and fails the parent's SIGABRT check.
      alarm(30);
      probe();
      _exit(0);
    }
    close(output[1]);
    ChunkChildResult result;
    char buffer[512];
    ssize_t count;
    do
    {
      count = read(output[0], buffer, sizeof buffer);
      if (count > 0)
        result.message.append(buffer, static_cast<std::size_t>(count));
    } while (count > 0 || (count < 0 && errno == EINTR));
    close(output[0]);
    LOKA_VERIFY(count == 0);
    pid_t waited;
    do
    {
      waited = waitpid(pid, &result.status, 0);
    } while (waited < 0 && errno == EINTR);
    LOKA_VERIFY(waited == pid);
    return result;
  }
#endif

  void
  checkChunkContradiction(TextDocument &document, const TextChunk &chunk, unsigned long offset, const char *expected)
  {
#ifdef LOKA_TEXT_CHUNK_FORK_PIN
    const ChunkQueryProbe probe = {document, chunk, offset};
    const ChunkChildResult result = runChunkChild(probe);
    LOKA_VERIFY(result.matchesAssertion(expected));
#elif defined(NDEBUG)
    (void)expected;
    std::puts("[skip] chunk assertion child requires debug assertions; checking release refusal instead.");
    const TextPosition sentinel = document.fact()->get().caret();
    LOKA_VERIFY(!sentinel.isNone());
    TextPosition pos = sentinel;
    LOKA_VERIFY(!document.queryPosition(chunk, offset, pos) && pos == sentinel);
#else
    (void)document;
    (void)chunk;
    (void)offset;
    (void)expected;
    std::puts("[skip] chunk assertion checks require a Linux debug build without AddressSanitizer.");
#endif
  }

  void checkForeignReplay(const char *targetBody, unsigned long offset, TextChunkResult expected)
  {
    ReaderFixture a;
    a.body("abcdef");
    TextReader reader(a.text());
    char out[6];
    unsigned long n;
    TextChunk chunk;
    LOKA_VERIFY(reader.read(out, sizeof out, n, chunk) == TEXT_READ_MORE && n == 6);
    ReaderFixture b;
    b.body(targetBody);
    LOKA_VERIFY(b.text().fact()->get().textRevision() == a.text().fact()->get().textRevision());
    b.controller.unsupported = expected == TEXT_CHUNK_REFUSED_UNSUPPORTED;
    checkChunkContradiction(b.text(), chunk, offset, kReplayDiagnostic);
#ifdef NDEBUG
    const std::vector<ReaderController::ChunkCall> &calls = b.controller.traffic;
    if (expected == TEXT_CHUNK_END)
    {
      LOKA_VERIFY(calls.size() == 2 && calls[0].result == TEXT_CHUNK_PROGRESS && calls[0].bytes == 3);
    }
    else
      LOKA_VERIFY(calls.size() == 1);
    LOKA_VERIFY(calls.back().result == expected && calls.back().bytes == (expected == TEXT_CHUNK_PROGRESS ? 3UL : 0UL));
#else
    std::puts("[skip] foreign replay traffic checks run where assertions are compiled out.");
#endif
  }
} // namespace

void testTextChunkInteriorReplay()
{
  ReaderFixture a;
  a.body("abcdef");
  TextReader reader(a.text());
  char out[6];
  unsigned long n;
  TextChunk chunk;
  LOKA_VERIFY(reader.read(out, sizeof out, n, chunk) == TEXT_READ_MORE && n == 6);
  TextPosition pos;
  LOKA_VERIFY(a.text().queryPosition(chunk, n - 1, pos) && pos == native(a.text(), 5));

#ifdef LOKA_TEXT_CHUNK_FORK_PIN
  const ChunkQueryProbe probe = {a.text(), chunk, n - 1};
  const int status = runChunkChild(probe).status;
  LOKA_VERIFY(WIFEXITED(status) && WEXITSTATUS(status) == 0);
#else
  std::puts("[skip] chunk assertion child control requires a Linux debug build without AddressSanitizer.");
#endif
}

void testTextChunkUnrelatedAbort()
{
#ifdef LOKA_TEXT_CHUNK_FORK_PIN
  const ChunkChildResult result = runChunkChild(&std::abort);
  LOKA_VERIFY(WIFSIGNALED(result.status) && WTERMSIG(result.status) == SIGABRT);
  LOKA_VERIFY(!result.matchesAssertion(kExtentDiagnostic) && !result.matchesAssertion(kReplayDiagnostic));
#else
  std::puts("[skip] unrelated abort control requires a Linux debug build without AddressSanitizer.");
#endif
}

void testTextChunkReplayAtEnd()
{
  checkForeignReplay("\r\n\r\n\r\n", 3, TEXT_CHUNK_PROGRESS);
}

void testTextChunkReplayPrematureEnd()
{
  checkForeignReplay("\r\n\r\n\r\n", 4, TEXT_CHUNK_END);
}

void testTextChunkReplayInvalidRange()
{
  checkForeignReplay("x", 2, TEXT_CHUNK_REFUSED_RANGE);
}

void testTextChunkReplayMalformed()
{
  checkForeignReplay("x\xffxxxx", 2, TEXT_CHUNK_REFUSED_MALFORMED);
}

void testTextChunkReplayUnsupported()
{
  checkForeignReplay("abcdef", 2, TEXT_CHUNK_REFUSED_UNSUPPORTED);
}

void testTextChunkReplacementExtent()
{
  ReaderFixture a;
  replaceBody(a, "abcd");
  TextReader reader(a.text());
  char out[4];
  unsigned long n;
  TextChunk whole;
  LOKA_VERIFY(reader.read(out, sizeof out, n, whole) == TEXT_READ_MORE && n == 4);
  TextPosition start, end;
  LOKA_VERIFY(a.text().fact()->get().queryChangedRange(start, end) && end == native(a.text(), 4));
  LOKA_VERIFY(a.text().queryPosition(whole, 4, end) && end == native(a.text(), 4));

  ReaderFixture b;
  replaceBody(b, "x");
  LOKA_VERIFY(b.text().fact()->get().textRevision() == a.text().fact()->get().textRevision());
  LOKA_VERIFY(b.text().fact()->get().queryChangedRange(start, end) && end == native(b.text(), 1));
  checkChunkContradiction(b.text(), whole, 0, kExtentDiagnostic);
#ifdef NDEBUG
  LOKA_VERIFY(b.controller.traffic.empty());
  TextReader range(a.text(), native(a.text(), 2), native(a.text(), 4));
  TextChunk suffix;
  LOKA_VERIFY(range.read(out, sizeof out, n, suffix) == TEXT_READ_MORE && n == 2);
  const TextPosition sentinel = end;
  const std::size_t calls = b.controller.traffic.size();
  LOKA_VERIFY(!b.text().queryPosition(whole, 4, end) && end == sentinel);
  LOKA_VERIFY(!b.text().queryPosition(suffix, 0, end) && end == sentinel);
  LOKA_VERIFY(b.controller.traffic.size() == calls);
  TextDocumentAccess::selection(b.text(), 0, 0);
  b.app.reconcileAtCompletion();
  LOKA_VERIFY(!b.text().fact()->get().queryChangedRange(start, end));
  LOKA_VERIFY(!b.text().queryPosition(whole, 2, end) && end == sentinel);
  LOKA_VERIFY(b.controller.traffic.size() == calls + 1);
#else
  std::puts("[skip] additional foreign-span refusal and traffic checks run in testing-release");
#endif

  TextDocumentAccess::selection(a.text(), 0, 0);
  a.app.reconcileAtCompletion();
  LOKA_VERIFY(!a.text().fact()->get().queryChangedRange(start, end));
  LOKA_VERIFY(a.text().queryPosition(whole, 4, end) && end == native(a.text(), 4));

  // This edit covers only the first byte. The chunk still spans the whole body.
  TextDocumentAccess::edit(a.text(), TextChangedRange(0, 1, 1));
  a.app.reconcileAtCompletion();
  TextReader edited(a.text());
  LOKA_VERIFY(edited.read(out, sizeof out, n, whole) == TEXT_READ_MORE && n == 4);
  LOKA_VERIFY(a.text().fact()->get().queryChangedRange(start, end) && end == native(a.text(), 1));
  LOKA_VERIFY(a.text().queryPosition(whole, 4, end) && end == native(a.text(), 4));
}

void testTextChunkHeadingStarts()
{
  ReaderFixture f;
  f.body("#one\r\n  #two");
  TextReader reader(f.text());
  TextChunk first, second;
  char out[7];
  unsigned long n;
  LOKA_VERIFY(reader.read(out, 7, n, first) == TEXT_READ_MORE && std::string(out, n) == "#one\n  ");
  TextPosition heading, indented;
  LOKA_VERIFY(f.text().queryPosition(first, 0, heading));
  LOKA_VERIFY(reader.read(out, 7, n, second) == TEXT_READ_MORE && std::string(out, n) == "#two");
  LOKA_VERIFY(f.text().queryPosition(first, 5, indented));
  TextReader firstLine(f.text(), heading, indented);
  LOKA_VERIFY(readAll(firstLine, 4) == "#one\n");
  TextPosition end;
  LOKA_VERIFY(f.text().queryPosition(second, n, end));
  TextReader lastLine(f.text(), indented, end);
  LOKA_VERIFY(readAll(lastLine, 4) == "  #two");
}

void testTextChunkDoor()
{
  ReaderFixture f;
  f.body("\xf0\x9f\x98\x80\r\na");
  TextStoreRow &row = *TextDocumentAccess::store(f.text());
  char out[8];
  unsigned long offset = 0, n = 99;
  for (unsigned long capacity = 1; capacity < 4; ++capacity)
    LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, capacity, n) == TEXT_CHUNK_NO_ROOM
                && n == 0 && offset == 0);
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 5, n) == TEXT_CHUNK_PROGRESS && n == 5
              && offset == 6);
  LOKA_VERIFY(std::string(out, n) == "\xf0\x9f\x98\x80\n");
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 1, n) == TEXT_CHUNK_PROGRESS && n == 1
              && offset == 7);
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 1, n) == TEXT_CHUNK_END && n == 0
              && offset == 7);
  offset = 8;
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 4, n) == TEXT_CHUNK_REFUSED_RANGE && n == 0
              && offset == 8);
  offset = 0;
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, 5, out, 8, n) == TEXT_CHUNK_REFUSED_RANGE && n == 0
              && offset == 0);
  offset = 1;
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, 4, out, 8, n) == TEXT_CHUNK_REFUSED_RANGE && n == 0
              && offset == 1);
  f.body("\xc3\xa9x");
  offset = 0;
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 2, n) == TEXT_CHUNK_PROGRESS && n == 2
              && offset == 2);
  offset = 0;
  LOKA_VERIFY(f.controller.readTextChunk(row, offset, kTextNativeEnd, out, 3, n) == TEXT_CHUNK_PROGRESS && n == 3
              && offset == 3);
}
namespace
{
  void destroyDuringCommit(void *data)
  {
    static_cast<ReaderRoot *>(data)->destroyDocument();
  }
  struct MembershipValue
  {
    MemberHook<MembershipValue> hook;
    MembershipValue()
        : hook(*this)
    {
    }
  };
  struct LeavingVisitor
  {
    unsigned visited;
    LeavingVisitor()
        : visited(0)
    {
    }
    void visit(MembershipValue &value)
    {
      ++this->visited;
      value.hook.leave();
    }
  };
} // namespace
void testTextPublisherDocumentDestroyedDuringCommit()
{
  ReaderFixture f;
  TextDocumentAccess::onCommit(f.text(), &destroyDuringCommit, &f.root());
  const unsigned reads = f.controller.reads;
  f.app.commitTextInput();
  LOKA_VERIFY(f.root().text == 0 && f.controller.reads == reads);
}
void testTextMembershipPrimitives()
{
  MembershipValue a, b;
  {
    MemberList<MembershipValue> list;
    list.join(a.hook);
    list.join(a.hook);
    list.join(b.hook);
    LeavingVisitor visitor;
    list.visit(visitor);
    LOKA_VERIFY(visitor.visited == 2 && !a.hook.owner() && !b.hook.owner());
    list.join(a.hook);
    list.join(b.hook);
    list.cutAll();
    list.cutAll();
    LOKA_VERIFY(!a.hook.owner() && !b.hook.owner());
    list.join(a.hook);
  }
  LOKA_VERIFY(!a.hook.owner());
  int left = 0;
  long right = 0;
  TwinLink<int, long> link(&left);
  {
    TwinLink<long, int> other(&right);
    link.connect(other);
    LOKA_VERIFY(link.remote() == &right && other.remote() == &left);
    link.cut();
    link.cut();
    LOKA_VERIFY(!link.remote() && !other.remote());
    link.connect(other);
  }
  LOKA_VERIFY(!link.remote());
}
void testTextReaderEndedRechecks()
{
  ReaderFixture f;
  TextReader reader(f.text());
  LOKA_VERIFY(readAll(reader, 4).empty());
  f.body("changed");
  refused(reader, TEXT_READ_NOT_READY);
}

#include "app/TextDocumentFile.hpp"
#include "testing/app/TextDocumentFileTestHooks.hpp"
#include "support/TextBufferFixture.hpp"
#include "support/TextEditorStateOwner.hpp"
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(LOKA_RETRO68)
#include <unistd.h>
namespace
{
  struct SaveFile
  {
    std::string directory, path;
    NullPlatformContext context;
    loka::file::File file;
    SaveFile()
    {
      char pattern[] = "/tmp/loka-reader-save-XXXXXX";
      const char *created = mkdtemp(pattern);
      LOKA_VERIFY(created);
      this->directory = created;
      this->path = this->directory + "/text";
      this->context.setApplicationDirectory(loka::core::String(this->directory));
      this->file = loka::file::File::Application() << loka::file::File("text");
    }
    ~SaveFile()
    {
      std::remove(this->path.c_str());
      LOKA_VERIFY(rmdir(this->directory.c_str()) == 0);
    }
    void put(const std::string &body)
    {
      std::FILE *f = std::fopen(this->path.c_str(), "wb");
      LOKA_VERIFY(f);
      LOKA_VERIFY(std::fwrite(body.data(), 1, body.size(), f) == body.size());
      LOKA_VERIFY(std::fclose(f) == 0);
    }
    std::string bytes()
    {
      std::FILE *f = std::fopen(this->path.c_str(), "rb");
      LOKA_VERIFY(f);
      std::string result;
      char chunk[512];
      std::size_t n;
      while ((n = std::fread(chunk, 1, sizeof chunk, f)) != 0)
        result.append(chunk, n);
      LOKA_VERIFY(!std::ferror(f));
      LOKA_VERIFY(std::fclose(f) == 0);
      return result;
    }
  };
  void changeSaveRevision(void *data)
  {
    static_cast<ReaderFixture *>(data)->body("changed");
  }
} // namespace
void testTextDocumentSaveRefusals()
{
  // Repeat every pre-open refusal against both destination states.
  for (unsigned existing = 0; existing != 2; ++existing)
  {
    for (unsigned reason = 0; reason != 6; ++reason)
    {
      ReaderFixture f;
      SaveFile target;
      f.body(reason == 0 ? std::string(1100, 'x') + "\xff" : "valid");
      if (existing)
        target.put("sentinel");
      TextDocumentResult expected = TEXT_DOCUMENT_UNATTACHED;
      TextDocument absent;
      const TextDocument *document = &f.text();
      switch (reason)
      {
      case 0:
        expected = TEXT_DOCUMENT_NOT_TEXT;
        break;
      case 1:
        failTextChunkReads(1);
        expected = TEXT_DOCUMENT_ALLOCATION;
        break;
      case 2:
        TextDocumentAccess::uncommitted(f.text(), "marked");
        f.app.reconcileAtCompletion();
        break;
      case 3:
        observeTextDocumentSavePasses(&changeSaveRevision, &f);
        break;
      case 4:
        TextDocumentAccess::withdraw(f.text());
        break;
      case 5:
        document = &absent;
        break;
      }
      LOKA_VERIFY(WriteTextDocument(&target.context, target.file, *document) == expected);
      failTextChunkReads(0);
      observeTextDocumentSavePasses(0, 0);
      if (existing)
        LOKA_VERIFY(target.bytes() == "sentinel");
      else
        LOKA_VERIFY(access(target.path.c_str(), F_OK) != 0);
    }
    // A declared document whose store creation failed also cannot save.
    failTextStoreCreations(1);
    ReaderFixture noStore;
    SaveFile target;
    if (existing)
      target.put("sentinel");
    LOKA_VERIFY(!TextDocumentAccess::store(noStore.text()));
    LOKA_VERIFY(WriteTextDocument(&target.context, target.file, noStore.text()) == TEXT_DOCUMENT_UNATTACHED);
    if (existing)
      LOKA_VERIFY(target.bytes() == "sentinel");
    else
      LOKA_VERIFY(access(target.path.c_str(), F_OK) != 0);
  }
}
void testTextDocumentSaveSecondPass()
{
  ReaderFixture f;
  SaveFile target;
  f.body("valid");
  target.put("sentinel");
  // Pass 1 makes one progress call and one END call; pass 2 then refuses.
  failTextChunkReadsAfter(2, 1);
  LOKA_VERIFY(WriteTextDocument(&target.context, target.file, f.text()) == TEXT_DOCUMENT_WRITE_FAILED);
  LOKA_VERIFY(target.bytes().empty());
  failTextChunkReads(0);
  // Earlier read failure wins even when flushing buffered output also fails.
  if (access("/dev/full", F_OK) == 0)
  {
    NullPlatformContext deviceContext;
    deviceContext.setApplicationDirectory(loka::core::String("/dev"));
    f.body(std::string(600, 'x'));
    failTextChunkReadsAfter(4, 1); // three validation calls, one written chunk
    LOKA_VERIFY(WriteTextDocument(&deviceContext, loka::file::File::Application() << loka::file::File("full"), f.text())
                == TEXT_DOCUMENT_WRITE_FAILED);
    failTextChunkReads(0);
  }
  else
    std::puts("[skip] /dev/full absent: save first-failure retention");
}
void testTextDocumentSaveNewlines()
{
  const std::string bodies[] = {"",
                                "single line",
                                "trailing\n",
                                std::string(511, 'a') + "\nb",
                                std::string(512, 'a') + "\nb",
                                std::string(1550, 'a') + "\nend\n"};
  for (unsigned i = 0; i < sizeof bodies / sizeof bodies[0]; ++i)
  {
    ReaderFixture f;
    f.body(bodies[i]);
    TextEditorStateOwner owner;
    loka::testing::TextBufferFixture buffer;
    LOKA_VERIFY(buffer.attach(&owner.tracker, 16) == loka::core::ATTACH_OK);
    std::size_t start = 0;
    for (std::size_t j = 0; j <= bodies[i].size(); ++j)
    {
      if (j != bodies[i].size() && bodies[i][j] != '\n')
        continue;
      LOKA_VERIFY(buffer.insert(buffer.size(), loka::core::String::Utf8(bodies[i].data() + start, j - start))
                  == loka::core::EDIT_OK);
      start = j + 1;
    }
    SaveFile oldFile, newFile;
    LOKA_VERIFY(WriteTextDocument(&oldFile.context, oldFile.file, buffer) == TEXT_DOCUMENT_OK);
    LOKA_VERIFY(WriteTextDocument(&newFile.context, newFile.file, f.text()) == TEXT_DOCUMENT_OK);
    LOKA_VERIFY(newFile.bytes() == oldFile.bytes());
  }
}
#else
void testTextDocumentSaveRefusals()
{
  std::puts("[skip] generic Linux save pins");
}
void testTextDocumentSaveSecondPass()
{
  std::puts("[skip] generic Linux save pins");
}
void testTextDocumentSaveNewlines()
{
  std::puts("[skip] generic Linux save pins");
}
#endif
