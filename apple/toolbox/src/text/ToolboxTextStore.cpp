#include "ToolboxTextStore.hpp"
#include "ToolboxTextParking.hpp"
#include "app/text/TextStoreSource.hpp"
#include <MacMemory.h>
#include <climits>
#include <cstdlib>
#include <new>

using namespace loka::app;
using namespace loka::app::scene;

namespace
{
  /** A single pass builds native-endian UTF-16 on big-endian Classic PPC. */
  class BirthBuffer
  {
  public:
    BirthBuffer()
        : units_(0),
          size_(0),
          capacity_(0)
    {
    }
    ~BirthBuffer()
    {
      std::free(this->units_);
    }
    TextStoreBirth append(unsigned int scalar)
    {
      if (!scalar)
        return TEXT_STORE_REFUSED_NOT_REPRESENTABLE;
      const unsigned long width = scalar > 0xffff ? 2 : 1;
      const unsigned long limit = LONG_MAX / sizeof(UInt16);
      if (this->size_ > limit - width)
        return TEXT_STORE_REFUSED_CAPACITY;
      const unsigned long needed = this->size_ + width;
      if (needed > this->capacity_)
      {
        const unsigned long capacity = needed < 256 ? 256 : needed <= limit / 2 ? needed * 2 : needed;
        void *buffer = std::realloc(this->units_, capacity * sizeof(UInt16));
        if (!buffer)
          return TEXT_STORE_REFUSED_ALLOCATION;
        this->units_ = static_cast<UInt16 *>(buffer);
        this->capacity_ = capacity;
      }
      if (width == 2)
      {
        scalar -= 0x10000;
        this->units_[this->size_++] = static_cast<UInt16>(0xd800 + (scalar >> 10));
        scalar = 0xdc00 + (scalar & 0x3ff);
      }
      this->units_[this->size_++] = static_cast<UInt16>(scalar);
      return TEXT_STORE_BORN;
    }
    unsigned long size() const
    {
      return this->size_;
    }
    OSStatus install(TXNObject object) const
    {
      UInt16 empty = 0;
      return TXNSetData(object,
                        kTXNUnicodeTextData,
                        this->size_ ? this->units_ : &empty,
                        this->size_ * sizeof(UInt16),
                        0,
                        kTXNEndOffset);
    }

  private:
    BirthBuffer(const BirthBuffer &);
    BirthBuffer &operator=(const BirthBuffer &);
    UInt16 *units_;
    unsigned long size_, capacity_;
  };

  /** Owns the result of one bounded MLTE read. No Toolbox call borrows its data pointer. */
  class NativeSlice
  {
  public:
    NativeSlice()
        : handle_(0)
    {
    }
    ~NativeSlice()
    {
      if (this->handle_)
        DisposeHandle(this->handle_);
    }
    bool fetch(TXNObject object, unsigned long begin, unsigned long end)
    {
      return TXNGetData(object, begin, end, &this->handle_) == noErr && this->handle_
             && static_cast<unsigned long>(GetHandleSize(this->handle_)) == (end - begin) * sizeof(UInt16);
    }
    const UInt16 *units() const
    {
      return reinterpret_cast<const UInt16 *>(*this->handle_);
    }

  private:
    NativeSlice(const NativeSlice &);
    NativeSlice &operator=(const NativeSlice &);
    Handle handle_;
  };
  bool high(UInt16 c)
  {
    return c >= 0xd800 && c <= 0xdbff;
  }
  bool low(UInt16 c)
  {
    return c >= 0xdc00 && c <= 0xdfff;
  }
  TextChunkResult boundary(TXNObject object, unsigned long index, unsigned long length)
  {
    if (index && index < length)
    {
      NativeSlice pair;
      if (!pair.fetch(object, index - 1, index + 1))
        return TEXT_CHUNK_REFUSED_RESOURCE;
      const UInt16 *units = pair.units();
      if ((high(units[0]) && low(units[1])) || (units[0] == '\r' && units[1] == '\n'))
        return TEXT_CHUNK_REFUSED_RANGE;
    }
    return TEXT_CHUNK_PROGRESS;
  }
} // namespace

TextStoreBirth ToolboxTextStore::create(ToolboxTextParking &parking,
                                        IPlatformController &controller,
                                        TextStoreSource &source,
                                        TextStoreRow *&fresh,
                                        TextStoreReading &reading)
{
  fresh = 0;
  TXNFeatureBits features = 0;
  if (!TextensionAdmitsTextStore(TXNVersionInformation(&features)))
    return TEXT_STORE_REFUSED_UNSUPPORTED;
  TextStoreBirth result = parking.ensure();
  if (result != TEXT_STORE_BORN)
    return result;
  BirthBuffer buffer;
  const TextPlacement placement = source.requestedPlacement();
  unsigned long caret = 0;
  unsigned int scalar;
  bool separator;
  while (source.next(scalar, separator))
  {
    result = buffer.append(separator ? '\r' : scalar);
    if (result != TEXT_STORE_BORN)
      return result;
    if (placement.kind() == TextPlacement::END
        || (placement.kind() == TextPlacement::AT_UTF8_OFFSET && source.logicalOffset() <= placement.utf8Offset()))
      caret = buffer.size();
  }
  TXNObject object = 0;
  TXNFrameID frameID;
  Rect rect = {0, 0, 32, 32};
  OSStatus status = TXNNewObject(0,
                                 0,
                                 &rect,
                                 kTXNDoNotInstallDragProcsMask,
                                 kTXNTextEditStyleFrameType,
                                 kTXNTextFile,
                                 kTXNUnicodeEncoding,
                                 &object,
                                 &frameID,
                                 0);
  TXNControlTag tag = kTXNInlineStateTag;
  TXNControlData data;
  data.uValue = kTXNUseBottomline;
  if (status == noErr)
    status = TXNSetTXNObjectControls(object, false, 1, &tag, &data);
  if (status == noErr)
    status = buffer.install(object);
  if (status == noErr)
    status = TXNAttachObjectToWindow(object, parking.world(), false);
  if (status == noErr)
    status = TXNSetSelection(object, caret, caret);
  if (status == noErr)
    fresh = new (std::nothrow) ToolboxTextStore(parking.ledger(), controller, object);
  if (!fresh)
  {
    if (object)
      TXNDeleteObject(object);
    return status == noErr || status == memFullErr ? TEXT_STORE_REFUSED_ALLOCATION : TEXT_STORE_REFUSED_UNSUPPORTED;
  }
  const TextChangedRange range(0, 0, buffer.size());
  reading = TextStoreReading(false, &range, caret, caret, false);
  return TEXT_STORE_BORN;
}
ToolboxTextStore::~ToolboxTextStore()
{
  TXNDeleteObject(this->object_);
}
bool ToolboxTextStore::read(TextStoreReading &out)
{
  this->observe();
  TXNOffset start, end;
  TXNGetSelection(this->object_, &start, &end);
  out = TextStoreReading(this->mark_.take(), 0, end, start, false);
  return true;
}
bool ToolboxTextStore::pending()
{
  this->observe();
  return this->mark_.pending();
}
bool ToolboxTextStore::apply(unsigned long target)
{
  const unsigned long length = TXNDataSize(this->object_) / sizeof(UInt16);
  if (target > length)
    target = length;
  return TXNSetSelection(this->object_, target, target) == noErr;
}

TextChunkResult ToolboxTextStore::chunk(
    unsigned long &offset, unsigned long end, char *out, unsigned long capacity, unsigned long &written)
{
  written = 0;
  if (!capacity || !out)
    return TEXT_CHUNK_REFUSED_RANGE;
  const unsigned long bytes = TXNDataSize(this->object_);
  if (bytes & 1)
    return TEXT_CHUNK_REFUSED_MALFORMED;
  const unsigned long length = bytes / sizeof(UInt16);
  if (end == kTextNativeEnd)
    end = length;
  if (offset > end || end > length)
    return TEXT_CHUNK_REFUSED_RANGE;
  TextChunkResult valid = boundary(this->object_, offset, length);
  if (valid == TEXT_CHUNK_PROGRESS && end != offset)
    valid = boundary(this->object_, end, length);
  if (valid != TEXT_CHUNK_PROGRESS)
    return valid;
  if (offset == end)
    return TEXT_CHUNK_END;
  // A CRLF consumes two units per output byte. This also covers surrogate lookahead.
  const unsigned long remaining = end - offset;
  const unsigned long span = capacity >= (remaining + 1) / 2 ? remaining : capacity * 2;
  NativeSlice slice;
  if (!slice.fetch(this->object_, offset, offset + span))
    return TEXT_CHUNK_REFUSED_RESOURCE;
  // Encoding and refusal rules parallel Win32TextStore::chunk over its locked EDIT buffer.
  const UInt16 *text = slice.units();
  unsigned long cursor = 0, count = 0;
  while (cursor < span)
  {
    unsigned int scalar = text[cursor];
    unsigned long units = 1;
    if (high(text[cursor]))
    {
      if (cursor + 1 >= span || !low(text[cursor + 1]))
        return TEXT_CHUNK_REFUSED_MALFORMED;
      scalar = 0x10000 + ((scalar - 0xd800) << 10) + (text[cursor + 1] - 0xdc00);
      units = 2;
    }
    else if (low(text[cursor]))
      return TEXT_CHUNK_REFUSED_MALFORMED;
    else if (scalar == '\r')
    {
      scalar = '\n';
      if (cursor + 1 < span && text[cursor + 1] == '\n')
        units = 2;
    }
    const unsigned long bytes = scalar < 0x80 ? 1 : scalar < 0x800 ? 2 : scalar < 0x10000 ? 3 : 4;
    if (bytes > capacity - count)
      break;
    if (bytes == 1)
      out[count] = static_cast<char>(scalar);
    else
    {
      const unsigned int prefix = bytes == 2 ? 0xc0 : bytes == 3 ? 0xe0 : 0xf0;
      out[count] = static_cast<char>(prefix | (scalar >> (6 * (bytes - 1))));
      for (unsigned long i = 1; i < bytes; ++i)
        out[count + i] = static_cast<char>(0x80 | ((scalar >> (6 * (bytes - i - 1))) & 0x3f));
    }
    count += bytes;
    cursor += units;
    if (count == capacity)
      break;
  }
  if (!count)
    return TEXT_CHUNK_NO_ROOM;
  offset += cursor;
  written = count;
  return TEXT_CHUNK_PROGRESS;
}
