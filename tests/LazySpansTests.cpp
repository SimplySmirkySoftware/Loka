#include "LazySpansTests.hpp"
#include "app/layout/LazySlice.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"
#include <algorithm>
#include <vector>

namespace
{
  using namespace loka::app::layout;
  using loka::core::Frame;
  typedef LazySpans::Stamp Stamp;
  const int threes[] = {3, 3, 3, 3, 3, 3, 3};
  const char source = 0, otherSource = 0;

  Stamp stamp(unsigned n)
  {
    Stamp s = {&source, 0, 0, 10, n, 0};
    return s;
  }
  void build(LazySpans &table, const Stamp &s, const int *rows, unsigned capacity)
  {
    LOKA_VERIFY(table.begin(s, capacity, 0).action == LazySpans::BUILDING);
    for (unsigned j = 0; j < s.length; ++j)
      LOKA_VERIFY(table.append(rows[j]));
    LOKA_VERIFY(table.finish().action == LazySpans::APPLIED);
  }
  void check(const LazySpans &table, const Stamp &s, const int *rows)
  {
    int total = 0, out = -1;
    for (unsigned j = 0; j <= s.length; ++j)
    {
      LOKA_VERIFY(table.base(s, j, out) && out == total);
      if (j < s.length)
        total += rows[j];
    }
    LOKA_VERIFY(table.extent().status == LAZY_EXTENT_READY);
    LOKA_VERIFY(table.extent().frame == Frame(0, 0, s.length ? s.width : 0, total));
    const unsigned short margins[] = {0, 1, 9};
    for (int y = -2; y <= total + 1; ++y)
      for (int h = 1; h <= 5; ++h)
      {
        unsigned first = s.length, last = 0;
        int top = 0;
        for (unsigned j = 0; j < s.length; ++j)
        {
          if (top < y + h && top + rows[j] > y)
          {
            first = std::min(first, j);
            last = j + 1;
          }
          top += rows[j];
        }
        for (unsigned m = 0; m < 3; ++m)
        {
          unsigned start = 0, end = 0;
          if (last)
          {
            start = first > margins[m] ? first - margins[m] : 0;
            end = std::min(s.length, last + margins[m]);
          }
          LazyWindow w = table.indicesIn(Frame(0, y, 1, h), margins[m]);
          LOKA_VERIFY(w.first == start && w.count == end - start);
          if (last)
          {
            int minHeight = *std::min_element(rows, rows + s.length);
            unsigned bound =
                static_cast<unsigned>(1 + (h - 1) / minHeight + ((h - 1) % minHeight != 0) + 2 * margins[m]);
            LOKA_VERIFY(w.count <= std::min(s.length, bound));
          }
        }
      }
  }
  enum Op
  {
    UPDATE,
    INSERT,
    REMOVE
  };
  void apply(LazySpans &table, Stamp &s, int *rows, Op op, unsigned i, int h)
  {
    Stamp next = s;
    bool changed = true;
    LazySpans::Result result = LazySpans::REFUSED;
    switch (op)
    {
    case UPDATE:
      ++next.content;
      changed = rows[i] != h;
      rows[i] = h;
      result = table.update(s, next, i, h);
      break;
    case INSERT:
      ++next.structure;
      ++next.length;
      std::copy_backward(rows + i, rows + s.length, rows + next.length);
      rows[i] = h;
      result = table.insert(s, next, i, h);
      break;
    case REMOVE:
      ++next.structure;
      --next.length;
      std::copy(rows + i + 1, rows + s.length, rows + i);
      result = table.remove(s, next, i);
      break;
    }
    s = next;
    check(table, s, rows);
    LOKA_VERIFY(result.action == LazySpans::APPLIED && result.extentChanged == changed
                && result.prefixChanged == changed);
  }
  unsigned randomValue(unsigned &state)
  {
    state = 1664525u * state + 1013904223u;
    return state >> 8;
  }
  void window(const LazySpans &t, Frame v, unsigned short margin, unsigned first, unsigned count)
  {
    LazyWindow w = t.indicesIn(v, margin);
    LOKA_VERIFY(w.first == first && w.count == count);
  }
} // namespace

void testLazySpansOracle()
{
  // Every outgoing one-edit transition from every length <= 3 over {1,2,3}.
  for (unsigned n = 0, patterns = 1; n <= 3; ++n, patterns *= 3)
    for (unsigned code = 0; code < patterns; ++code)
    {
      int initial[3];
      unsigned digits = code;
      for (unsigned j = 0; j < n; ++j, digits /= 3)
        initial[j] = 1 + static_cast<int>(digits % 3);
      for (unsigned i = 0; i <= n; ++i)
        for (int h = 1; h <= 3; ++h)
          for (int kind = UPDATE; kind <= REMOVE; ++kind)
          {
            Op op = static_cast<Op>(kind);
            if ((op != INSERT && i == n) || (op == REMOVE && h != 1))
              continue;
            LazySpans table;
            Stamp s = stamp(n);
            int rows[4];
            std::copy(initial, initial + n, rows);
            build(table, s, rows, 4);
            check(table, s, rows);
            apply(table, s, rows, op, i, h);
          }
    }
  // Exhaust all legal three-edit histories from empty at capacity two.
  // The ten digits encode insert/update at either index and height, or removal.
  for (unsigned history = 0; history < 1000; ++history)
  {
    LazySpans small;
    int heights[2] = {0, 0};
    Stamp state = stamp(0);
    build(small, state, heights, 2);
    unsigned digits = history;
    for (unsigned step = 0; step < 3; ++step, digits /= 10)
    {
      unsigned digit = digits % 10;
      Op op = digit < 4 ? INSERT : digit < 8 ? UPDATE : REMOVE;
      unsigned i = op == REMOVE ? digit - 8 : (digit % 4) / 2;
      if (op == INSERT ? state.length == 2 || i > state.length : i >= state.length)
        break;
      apply(small, state, heights, op, i, 1 + static_cast<int>(digit % 2));
    }
  }
  LazySpans table;
  int rows[12] = {0};
  Stamp s = stamp(0);
  build(table, s, rows, 12);
  unsigned seed = 9091;
  for (unsigned step = 0; step < 500; ++step)
  {
    Op op = static_cast<Op>(randomValue(seed) % 3);
    if (!s.length)
      op = INSERT;
    if (s.length == 12 && op == INSERT)
      op = REMOVE;
    unsigned i = randomValue(seed) % (s.length + (op == INSERT));
    int h = 1 + static_cast<int>(randomValue(seed) % 11);
    apply(table, s, rows, op, i, h);
  }
}

void testLazySpansSelection()
{
  LazySpans table;
  build(table, stamp(7), threes, 7);
  window(table, Frame(0, 3, 1, 3), 0, 1, 1);
  window(table, Frame(0, 2, 1, 5), 0, 0, 3);
  window(table, Frame(0, 8, 1, 5), 2, 0, 7);
  window(table, Frame(0, 3, 1, 1), USHRT_MAX, 0, 7);
  window(table, Frame(0, 21, 1, 5), 9, 0, 0);
  window(table, Frame(0, -5, 1, 5), 9, 0, 0);
  window(table, Frame(10, 0, 1, 3), 9, 0, 0);
  window(table, Frame(-2, 0, 2, 3), 9, 0, 0);
  window(table, Frame(-2, 0, 3, 3), 0, 0, 1);
  window(table, Frame(INT_MIN, 0, INT_MAX, 3), 9, 0, 0);
  window(table, Frame(0, INT_MIN, 1, INT_MAX), 9, 0, 0);
  window(table, Frame(0, 1, 1, INT_MAX), 0, 0, 0);
  window(table, Frame(0, 0, 1, 0), 9, 0, 0);
  window(table, Frame(0, 0, 1, -1), 9, 0, 0);
  window(table, Frame(0, 0, 0, 1), 9, 0, 0);
  Stamp wider = stamp(7);
  wider.width = 12;
  build(table, wider, threes, 7);
  window(table, Frame(11, 0, 1, 1), 0, 0, 1);
  window(table, Frame(12, 0, 1, 1), 9, 0, 0);
}

void testLazySpansRefusals()
{
  LazySpans t;
  Stamp a = stamp(2), b = a;
  ++b.content;
  build(t, a, threes, 3);
  int out = -77;
  LOKA_VERIFY(!t.base(b, 0, out) && out == -77);
  LOKA_VERIFY(!t.base(a, 3, out));
  Stamp wrong = a;
  ++wrong.structure;
  Stamp wrongNext = wrong;
  ++wrongNext.content;
  LOKA_VERIFY(t.update(wrong, wrongNext, 0, 2).action == LazySpans::REBUILD);
  LOKA_VERIFY(t.update(a, b, 2, 1).action == LazySpans::REBUILD);
  wrong = b;
  ++wrong.content;
  LOKA_VERIFY(t.update(a, wrong, 0, 2).action == LazySpans::REBUILD);
  wrong = b;
  wrong.list = &otherSource;
  LOKA_VERIFY(t.update(a, wrong, 0, 2).action == LazySpans::REBUILD);
  wrong = b;
  ++wrong.environment;
  LOKA_VERIFY(t.update(a, wrong, 0, 2).action == LazySpans::REBUILD);
  wrong = a;
  ++wrong.environment;
  ++wrong.structure;
  --wrong.length;
  LOKA_VERIFY(t.remove(a, wrong, 0).action == LazySpans::REBUILD);
  wrong = b;
  ++wrong.width;
  LOKA_VERIFY(t.update(a, wrong, 0, 2).action == LazySpans::REBUILD);
  LOKA_VERIFY(t.update(a, b, 0, 3).action == LazySpans::APPLIED);
  LOKA_VERIFY(t.update(a, b, 0, 3).action == LazySpans::REPEATED);
  LOKA_VERIFY(t.begin(b, 3, 0).action == LazySpans::REPEATED);
  ++b.content;
  LOKA_VERIFY(t.begin(b, 3, 0).action == LazySpans::BUILDING);
  LOKA_VERIFY(t.append(2) && !t.base(b, 1, out) && !t.completedStamp());
  window(t, Frame(0, 0, 1, 10), 9, 0, 0);
  LOKA_VERIFY(t.append(4));
  LazySpans::Result r = t.finish();
  LOKA_VERIFY(r.prefixChanged && !r.extentChanged);
  ++b.width;
  LOKA_VERIFY(t.begin(b, 3, 0).action == LazySpans::BUILDING && t.append(2) && t.append(4));
  r = t.finish();
  LOKA_VERIFY(!r.prefixChanged && r.extentChanged);
  ++b.content;
  LOKA_VERIFY(t.begin(b, 3, 0).action == LazySpans::BUILDING && t.append(3));
  LOKA_VERIFY(t.finish().action == LazySpans::REFUSED && t.status() == LazySpans::INVALID);
  LOKA_VERIFY(!t.base(b, 0, out) && t.failedStamp() && *t.failedStamp() == b);
  LOKA_VERIFY(t.begin(b, 3, 1).action == LazySpans::REFUSED);
  int bad[] = {0, -1, SHRT_MAX + 1};
  for (unsigned i = 0; i < 3; ++i)
  {
    ++b.content;
    LOKA_VERIFY(t.begin(b, 3, 0).action == LazySpans::BUILDING && !t.append(bad[i]));
    LOKA_VERIFY(t.finish().action == LazySpans::REFUSED);
    Stamp badWidth = b;
    badWidth.width = bad[i];
    LOKA_VERIFY(t.begin(badWidth, 3, 0).action == LazySpans::REFUSED);
  }
  LOKA_VERIFY(!t.reserve(UINT_MAX));
  ++b.content;
  LOKA_VERIFY(t.begin(b, UINT_MAX, 2).action == LazySpans::REFUSED && t.status() == LazySpans::INT_RANGE);
  unsigned n = static_cast<unsigned>(INT_MAX / SHRT_MAX) + 1;
  a = stamp(n);
  LOKA_VERIFY(t.begin(a, n, 2).action == LazySpans::BUILDING);
  for (unsigned i = 1; i < n; ++i)
    LOKA_VERIFY(t.append(SHRT_MAX));
  LOKA_VERIFY(!t.append(SHRT_MAX));
  LOKA_VERIFY(t.finish().action == LazySpans::REFUSED && t.extent().status == LAZY_EXTENT_INT_RANGE_REFUSED);
  ++a.content;
  LOKA_VERIFY(t.begin(a, n, 3).action == LazySpans::BUILDING);
  for (unsigned i = 1; i < n; ++i)
    LOKA_VERIFY(t.append(SHRT_MAX));
  LOKA_VERIFY(t.append(INT_MAX % SHRT_MAX) && t.finish().action == LazySpans::APPLIED);
  b = a;
  ++b.content;
  LOKA_VERIFY(t.update(a, b, n - 1, SHRT_MAX).action == LazySpans::REFUSED && t.status() == LazySpans::INT_RANGE);
}

void testLazySpansAllocation()
{
  using namespace loka::core::testing;
  failLokaAllocRaw("LazySpans", "Prefix", 1);
  {
    LazySpans table;
    Stamp s = stamp(1);
    LOKA_VERIFY(table.begin(s, 8, 17).action == LazySpans::REFUSED && table.status() == LazySpans::ALLOC);
    LOKA_VERIFY(lokaAllocRawAttempts() == 1);
    LOKA_VERIFY(table.begin(s, 8, 17).action == LazySpans::REFUSED);
    LOKA_VERIFY(table.status() == LazySpans::ALLOC && lokaAllocRawAttempts() == 1);
    LOKA_VERIFY(table.begin(s, 8, 18).action == LazySpans::BUILDING);
    LOKA_VERIFY(lokaAllocRawAttempts() == 2 && table.append(3));
    LOKA_VERIFY(table.finish().action == LazySpans::APPLIED && table.status() == LazySpans::READY);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();

  for (int failGrowth = 0; failGrowth <= 1; ++failGrowth)
  {
    failLokaAllocRaw("LazySpans", "Prefix", failGrowth ? 2 : 0);
    {
      LazySpans table;
      Stamp empty = stamp(0), first = stamp(1);
      ++first.structure;
      build(table, empty, threes, 0);
      if (failGrowth)
      {
        LOKA_VERIFY(table.begin(empty, 8, 17).action == LazySpans::REFUSED && table.status() == LazySpans::ALLOC);
        LOKA_VERIFY(table.begin(empty, 8, 17).action == LazySpans::REFUSED && lokaAllocRawAttempts() == 2);
      }
      LazySpans::Result growth = table.begin(empty, 8, 18);
      LOKA_VERIFY(growth.action == LazySpans::REPEATED && table.status() == LazySpans::READY);
      LOKA_VERIFY(growth.extentChanged == (failGrowth != 0) && growth.prefixChanged == growth.extentChanged);
      LOKA_VERIFY(table.insert(empty, first, 0, 3).action == LazySpans::APPLIED);
      check(table, first, threes);
      LOKA_VERIFY(lokaAllocRawAttempts() == 2 + failGrowth);
    }
    LOKA_VERIFY(lokaAllocRawLive() == 0);
    allowLokaAllocRaw();
  }

  failLokaAllocRaw("LazySpans", "Prefix", 2);
  {
    LazySpans table;
    Stamp rows = stamp(3);
    build(table, rows, threes, 3);
    LOKA_VERIFY(table.begin(rows, 8, 17).action == LazySpans::REFUSED);
    LOKA_VERIFY(!table.completedStamp() && table.failedStamp() && *table.failedStamp() == rows);
    LOKA_VERIFY(table.begin(rows, 8, 18).action == LazySpans::REPEATED);
    check(table, rows, threes);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();

  {
    LazySpans shortReservation;
    Stamp one = stamp(1);
    LOKA_VERIFY(shortReservation.begin(one, 0, 17).action == LazySpans::REFUSED);
    LOKA_VERIFY(shortReservation.status() == LazySpans::ALLOC);
    LOKA_VERIFY(shortReservation.begin(one, 8, 18).action == LazySpans::BUILDING);
    LOKA_VERIFY(shortReservation.append(3) && shortReservation.finish().action == LazySpans::APPLIED);
  }
  failLokaAllocRaw("LazySpans", "Prefix", 2);
  {
    LazySpans table;
    Stamp a = stamp(1), b = stamp(0);
    b.list = &otherSource;
    build(table, a, threes, 2);
    LOKA_VERIFY(table.begin(b, 4, 10).extentChanged && table.status() == LazySpans::ALLOC);
    LOKA_VERIFY(!table.completedStamp() && table.failedStamp() && *table.failedStamp() == b);
    for (unsigned i = 0; i < 5; ++i)
    {
      LOKA_VERIFY(table.begin(b, 4, 10).action == LazySpans::REFUSED);
      LOKA_VERIFY(table.extent().status == LAZY_EXTENT_INVALID_INPUT);
      window(table, Frame(0, 0, 1, 1), 9, 0, 0);
    }
    LOKA_VERIFY(lokaAllocRawAttempts() == 2 && lokaAllocRawLive() == 1);
    LOKA_VERIFY(table.begin(b, 4, 11).action == LazySpans::BUILDING);
    LOKA_VERIFY(table.finish().extentChanged && table.status() == LazySpans::READY);
    LOKA_VERIFY(table.extent().frame == Frame(0, 0, 0, 0) && !table.failedStamp());
    LOKA_VERIFY(lokaAllocRawAttempts() == 3 && lokaAllocRawLive() == 1);
  }
  LOKA_VERIFY(lokaAllocRawLive() == 0);
  allowLokaAllocRaw();
}

void testLazySliceFrames()
{
  LazySlice slice;
  int storage[5], out = -1;
  Frame frame;
  LOKA_VERIFY(slice.bind(0, 0) && slice.begin(0) && slice.finish() == LazySlice::UNCHANGED);
  LOKA_VERIFY(slice.offset(0, out) && out == 0 && !slice.frame(0, 0, 5, frame));
  LOKA_VERIFY(!slice.bind(0, 3) && !slice.bind(storage, UINT_MAX));
  LOKA_VERIFY(slice.bind(storage, 4));
  int accepted[] = {4, 7, 3};
  LazySpans table;
  Stamp s = stamp(3);
  build(table, s, accepted, 3);
  for (unsigned pass = 0; pass < 3; ++pass)
  {
    LOKA_VERIFY(slice.begin(3));
    for (unsigned j = 0; j < 3; ++j)
      LOKA_VERIFY(slice.append(accepted[j]));
    LOKA_VERIFY(slice.finish() == (pass == 1 ? LazySlice::UNCHANGED : LazySlice::CHANGED));
    int y = 5;
    for (unsigned j = 0; j < 3; ++j)
    {
      Frame first, second;
      LOKA_VERIFY(slice.frame(j, 5, 10, first) && first == Frame(0, y, 10, accepted[j]));
      LOKA_VERIFY(slice.frame(j, 5, 20, second) && second == Frame(0, y, 20, accepted[j]));
      LOKA_VERIFY(slice.frame(j, 6, 10, second) && second == Frame(0, y + 1, 10, accepted[j]));
      LOKA_VERIFY(slice.offset(j, out) && out == y - 5 && slice.height(j, out) && out == accepted[j]);
      y += accepted[j];
    }
    if (pass == 1)
    {
      ++accepted[1];
      --accepted[2];
    }
  }
  LOKA_VERIFY(!slice.frame(2, INT_MAX - 13, 10, frame));
  LOKA_VERIFY(slice.frame(2, INT_MAX - 14, 10, frame));
  LOKA_VERIFY(!slice.frame(3, 0, 10, frame) && !slice.frame(1, 0, SHRT_MAX + 1, frame));
  // Edits can coalesce while a pass reads this completed geometry. The next
  // preparation sees the installed values; a previously returned frame is a copy.
  Frame lent;
  LOKA_VERIFY(slice.frame(1, 5, 20, lent));
  ++accepted[0];
  ++accepted[1];
  LOKA_VERIFY(slice.frame(1, 5, 20, frame) && frame == lent);
  LOKA_VERIFY(slice.begin(3));
  for (unsigned j = 0; j < 3; ++j)
    LOKA_VERIFY(slice.append(accepted[j]));
  LOKA_VERIFY(slice.finish() == LazySlice::CHANGED);
  LOKA_VERIFY(slice.frame(1, 5, 20, frame) && frame == Frame(0, 5 + accepted[0], 20, accepted[1]));
  LOKA_VERIFY(frame != lent);
  LOKA_VERIFY(!slice.frame(1, INT_MAX, 10, frame));
  LOKA_VERIFY(slice.begin(4) && slice.append(9) && slice.append(2));
  LOKA_VERIFY(!slice.offset(0, out) && !slice.height(0, out) && !slice.frame(0, 0, 10, frame));
  LOKA_VERIFY(!slice.append(-1));
  LOKA_VERIFY(!slice.offset(0, out));
  LOKA_VERIFY(!slice.height(0, out) && !slice.frame(0, 0, 10, frame));
  LOKA_VERIFY(slice.finish() == LazySlice::REFUSED && table.status() == LazySpans::READY);
  LOKA_VERIFY(!slice.offset(0, out));
  LOKA_VERIFY(slice.begin(2) && slice.append(9) && slice.append(2) && slice.finish() == LazySlice::CHANGED);
  LOKA_VERIFY(slice.begin(2) && slice.append(9) && slice.finish() == LazySlice::REFUSED);
  LOKA_VERIFY(!slice.offset(0, out));
  LOKA_VERIFY(slice.begin(2) && slice.append(9) && slice.append(2) && slice.finish() == LazySlice::CHANGED);
  LOKA_VERIFY(!slice.begin(5) && !slice.offset(0, out) && slice.finish() == LazySlice::REFUSED);
  LOKA_VERIFY(slice.begin(1) && slice.append(SHRT_MAX) && !slice.append(1));
  LOKA_VERIFY(!slice.offset(0, out) && slice.finish() == LazySlice::REFUSED);
  LOKA_VERIFY(slice.begin(1) && !slice.append(SHRT_MAX + 1));
  LOKA_VERIFY(slice.begin(1) && !slice.append(0));
  LOKA_VERIFY(slice.begin(1) && slice.append(SHRT_MAX) && slice.finish() == LazySlice::CHANGED);
  LOKA_VERIFY(slice.height(0, out) && out == SHRT_MAX);
  LOKA_VERIFY(slice.begin(0) && slice.finish() == LazySlice::CHANGED);

  const unsigned fullRows = static_cast<unsigned>(INT_MAX / SHRT_MAX);
  std::vector<int> ends(fullRows + 3);
  LazySlice tall;
  LOKA_VERIFY(tall.bind(&ends[0], fullRows + 2) && tall.begin(fullRows + 2));
  for (unsigned j = 0; j < fullRows; ++j)
    LOKA_VERIFY(tall.append(SHRT_MAX));
  LOKA_VERIFY(tall.append(INT_MAX % SHRT_MAX));
  LOKA_VERIFY(!tall.append(1) && tall.finish() == LazySlice::REFUSED && !tall.offset(0, out));
}

void testLazyTextDamagedBaseline()
{
  LazySpans table;
  Stamp before = stamp(3), next = before;
  ++next.width;
  build(table, before, threes, 3);
  LOKA_VERIFY(table.begin(next, 3, 8).action == LazySpans::BUILDING);
  LOKA_VERIFY(table.append(9) && table.append(7));
  const LazySpans::Result failed = table.measurementRefused(next, 8);
  LOKA_VERIFY(failed.extentChanged && failed.prefixChanged && table.status() == LazySpans::INVALID);
  LOKA_VERIFY(table.begin(next, 3, 8).action == LazySpans::REFUSED);
  LOKA_VERIFY(table.begin(before, 3, 9).action == LazySpans::BUILDING);
  for (unsigned i = 0; i < before.length; ++i)
    LOKA_VERIFY(table.append(threes[i]));
  LOKA_VERIFY(table.finish().action == LazySpans::APPLIED);
  check(table, before, threes);
}
