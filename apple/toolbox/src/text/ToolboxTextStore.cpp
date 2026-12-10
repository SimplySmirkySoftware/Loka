#include "ToolboxTextStore.hpp"
#include "ToolboxTextParking.hpp"
#include "app/text/TextStoreSource.hpp"
#include <MacMemory.h>
#include <Files.h>
#include <Script.h>
#ifdef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
// Folder Manager selectors absent from Multiversal's umbrella.
static const short kOnSystemDisk = -32768;
static const Boolean kCreateFolder = true;
#else
#include <Folders.h>
#endif
#include <climits>
#include <cstdio>
#include <cstring>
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
    const UInt16 *units() const
    {
      return this->units_;
    }
    long bytes() const
    {
      return static_cast<long>(this->size_ * sizeof(UInt16));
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
    OSStatus fetch(TXNObject object, unsigned long begin, unsigned long end)
    {
      const OSStatus status = TXNGetData(object, begin, end, &this->handle_);
      if (status != noErr)
        return status;
      if (!this->handle_)
        return memFullErr;
      if (static_cast<unsigned long>(GetHandleSize(this->handle_)) != (end - begin) * sizeof(UInt16))
        return paramErr;
      return noErr;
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
  /** Owns only the candidate it created, for the duration of one synchronous birth. */
  class BirthFile
  {
  public:
    BirthFile()
        : owned_(false),
          fork_(0)
    {
    }
    ~BirthFile()
    {
      this->closeFork();
      if (this->remove() != noErr)
        ::fputs("Loka: unable to remove temporary text store\n", stderr);
    }

    OSStatus stage(const BirthBuffer &buffer)
    {
      short volume;
      SInt32 directory;
      OSErr err = FindFolder(kOnSystemDisk, kTemporaryFolderType, kCreateFolder, &volume, &directory);
      if (err != noErr)
        return err;
      unsigned char name[] = "\017Loka Text.tmp 1";
      for (unsigned i = 0; i < 8; ++i)
      {
        name[name[0]] = static_cast<unsigned char>('1' + i);
        err = FSMakeFSSpec(volume, directory, name, &this->spec_);
        if (err != noErr && err != fnfErr)
          return err;
        err = FSpCreate(&this->spec_, 'ttxt', kTXNUnicodeTextFile, smSystemScript);
        if (err != dupFNErr)
          break;
      }
      if (err != noErr)
        return err;
      this->owned_ = true;
      short fork;
      err = FSpOpenDF(&this->spec_, fsWrPerm, &fork);
      if (err != noErr)
        return err;
      this->fork_ = fork;
      SInt32 count = buffer.bytes();
      err = FSWrite(this->fork_, &count, buffer.units());
      const OSErr closed = this->closeFork();
      if (err != noErr)
        return err;
      if (count != buffer.bytes())
        return dskFulErr;
      return closed;
    }
    const FSSpec *spec() const
    {
      return this->owned_ ? &this->spec_ : 0;
    }
    OSErr remove()
    {
      if (!this->owned_)
        return noErr;
      const OSErr err = FSpDelete(&this->spec_);
      if (err == noErr || err == fnfErr)
        this->owned_ = false;
      return err;
    }

  private:
    OSErr closeFork()
    {
      if (!this->fork_)
        return noErr;
      const OSErr err = FSClose(this->fork_);
      if (err == noErr)
        this->fork_ = 0;
      return err;
    }
    BirthFile(const BirthFile &);
    BirthFile &operator=(const BirthFile &);
    FSSpec spec_;
    bool owned_;
    short fork_;
  };

  OSStatus openObject(const BirthBuffer &buffer, TXNObject &object, TXNFrameID &frame)
  {
    BirthFile file;
    OSStatus status = buffer.size() ? file.stage(buffer) : static_cast<OSStatus>(noErr);
    if (status == noErr)
    {
      // A narrow parked frame makes MLTE 1.3 line layout quadratic in the body: on Mac OS 9.2.2,
      // 8,192 units took 566 ticks at 32 px and 32,769 CJK units never returned. A 4,000 px frame
      // laid out 32,769 units in 42 ticks (probe P43L).
      Rect rect = {0, 0, 32, 4000};
      status = TXNNewObject(file.spec(),
                            0,
                            &rect,
                            kTXNDoNotInstallDragProcsMask,
                            kTXNTextEditStyleFrameType,
                            buffer.size() ? kTXNUnicodeTextFile : kTXNTextFile,
                            kTXNUnicodeEncoding,
                            &object,
                            &frame,
                            0);
    }
    const OSErr removed = file.remove();
    if (removed != noErr)
    {
      if (object)
        TXNDeleteObject(object);
      object = 0;
      // The destructor retries cleanup. Preserve an earlier staging or import refusal.
      return status == noErr ? removed : status;
    }
    if (status != noErr || !buffer.size())
      return status;
    if (TXNDataSize(object) != static_cast<unsigned long>(buffer.bytes()))
      return paramErr;
    NativeSlice imported;
    status = imported.fetch(object, 0, buffer.size());
    if (status == noErr && std::memcmp(imported.units(), buffer.units(), buffer.bytes()) != 0)
      return paramErr;
    return status;
  }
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
      if (pair.fetch(object, index - 1, index + 1) != noErr)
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
  const unsigned long version = TXNVersionInformation(&features);
  const TextPlacement placement = source.requestedPlacement();
  unsigned int scalar;
  bool separator;
  bool more = source.next(scalar, separator);
  if (!TextensionAdmitsTextStore(version, more))
    return TEXT_STORE_REFUSED_UNSUPPORTED;
  TextStoreBirth result = parking.ensure();
  if (result != TEXT_STORE_BORN)
    return result;
  BirthBuffer buffer;
  unsigned long caret = 0;
  while (more)
  {
    result = buffer.append(separator ? '\r' : scalar);
    if (result != TEXT_STORE_BORN)
      return result;
    if (placement.kind() == TextPlacement::END
        || (placement.kind() == TextPlacement::AT_UTF8_OFFSET && source.logicalOffset() <= placement.utf8Offset()))
      caret = buffer.size();
    more = source.next(scalar, separator);
  }
  TXNObject object = 0;
  ToolboxTextParking::PortScope birthPort(parking);
  TXNFrameID frame = 0;
  OSStatus status = openObject(buffer, object, frame);
  TXNControlTag tag = kTXNInlineStateTag;
  TXNControlData data;
  data.uValue = kTXNUseBottomline;
  if (status == noErr)
    status = TXNSetTXNObjectControls(object, false, 1, &tag, &data);
  if (status == noErr)
    status = TXNAttachObjectToWindow(object, parking.world(), false);
  if (status == noErr)
    status = TXNSetSelection(object, caret, caret);
  if (status == noErr)
    fresh = new (std::nothrow) ToolboxTextStore(parking.ledger(), controller, object, frame);
  if (!fresh)
  {
    if (object)
      TXNDeleteObject(object);
    return status == noErr || status == memFullErr || status == dskFulErr || status == dirFulErr || status == tmfoErr
               ? TEXT_STORE_REFUSED_ALLOCATION
               : TEXT_STORE_REFUSED_UNSUPPORTED;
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
  if (slice.fetch(this->object_, offset, offset + span) != noErr)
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
