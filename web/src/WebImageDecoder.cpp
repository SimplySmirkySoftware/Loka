#include "core/resource/Blob.hpp"
#include "core/resource/Image.hpp"
#include "WebPlatformContext.hpp"
#include "WebBoundary.hpp"
#include "app/internal/NativeResourceReservation.hpp"
#include "core/resource/BlobRange.hpp"
#include <cstring>

namespace
{
  enum Mime
  {
    UNKNOWN,
    PNG,
    GIF,
    JPEG
  };
  /** Completed header admission. An unknown MIME carries no dimensions. */
  struct Header
  {
    const Mime mime;
    const int width, height;
  };
  const Header Refused = {UNKNOWN, 0, 0};

  /** Cost: one check per candidate header; capped axes keep the product inside uint32_t. */
  Header Dimensions(Mime mime, uint32_t w, uint32_t h)
  {
    if (!w || !h || w > 32767 || h > 32767 || w * h > 16777216)
      return Refused;
    Header result = {mime, static_cast<int>(w), static_cast<int>(h)};
    return result;
  }
  /** Cost: header parser once per PNG axis, four bytes already range checked. */
  uint32_t Big32(const unsigned char *p)
  {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
  }
  /** Cost: parser once per admission, at most one forward walk of its supplied range. */
  Header Parse(const unsigned char *p, std::size_t n)
  {
    static const unsigned char pngIHDR[] = {137, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
    if (n >= 33 && !std::memcmp(p, pngIHDR, sizeof(pngIHDR)))
      return Dimensions(PNG, Big32(p + 16), Big32(p + 20));
    if (n >= 13 && (!std::memcmp(p, "GIF87a", 6) || !std::memcmp(p, "GIF89a", 6)))
      return Dimensions(GIF, p[6] + 256u * p[7], p[8] + 256u * p[9]);
    if (n < 2 || p[0] != 255 || p[1] != 0xd8)
      return Refused;
    std::size_t at = 2;
    while (at < n && p[at] == 255)
    {
      while (at < n && p[at] == 255)
        ++at;
      if (at == n)
        return Refused;
      const unsigned marker = p[at++];
      if (marker == 1 || (marker >= 0xd0 && marker <= 0xd7))
        continue;
      if (n - at < 2)
        return Refused;
      const unsigned length = 256u * p[at] + p[at + 1];
      if (length < 2 || length > n - at)
        return Refused;
      if (marker == 0xc0 || marker == 0xc2)
      {
        if (length < 8 || p[at + 2] != 8)
          return Refused;
        const unsigned components = p[at + 7];
        if ((components != 1 && components != 3) || length != 8 + 3 * components)
          return Refused;
        return Dimensions(JPEG, 256u * p[at + 5] + p[at + 6], 256u * p[at + 3] + p[at + 4]);
      }
      // Tables, arithmetic conditioning, restart interval, extensions, APPn and comment.
      if (!(marker == 0xc4 || marker == 0xc8 || marker == 0xcc || marker == 0xdb || marker == 0xdd
            || (marker >= 0xe0 && marker <= 0xfd) || marker == 0xfe))
        return Refused;
      at += length;
    }
    return Refused;
  }
  /** Cost: retirement service once per consumed picture at the context drain. */
  void DisposePicture(void *handle)
  {
    web_image_dispose(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(handle)));
  }
} // namespace
bool WebPlatformContext::createImageFromBlob(const loka::core::resource::Blob &blob,
                                             std::size_t offset,
                                             std::size_t length,
                                             loka::core::resource::Image &out)
{
  using namespace loka::core::resource;
  const Blob source = blob;
  out = Image::Empty();
  if (!BlobRangeIsUsable(source.size(), offset, length))
    return false;
  const unsigned char *bytes = source.data() + offset;
  const Header header = Parse(bytes, length);
  if (header.mime == UNKNOWN)
    return false;
  loka::app::internal::Reservation reservation(*this, &DisposePicture);
  if (!reservation.isValid())
    return false;
  const uintptr_t picture = web_image_create(bytes, length, header.mime);
  return picture && reservation.publishImage(reinterpret_cast<void *>(picture), header.width, header.height, out);
}
