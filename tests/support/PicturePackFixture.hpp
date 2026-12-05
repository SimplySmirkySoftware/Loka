#ifndef LOKA_TESTS_SUPPORT_PICTUREPACKFIXTURE_HPP
#define LOKA_TESTS_SUPPORT_PICTUREPACKFIXTURE_HPP

#include "app/doc/PicturePack.hpp"
#include "core/resource/Image.hpp"
#include "core/io/File.hpp"
#include "platform/file/FileHandle.hpp"
#include "platform/String.hpp"
#include "lrpc/LrpkWriter.hpp"
#include "lrpc/PackManifest.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/TestVerify.hpp"
#include <cstdio>

namespace picture_pack_fixture
{
  using namespace loka;
  using app::doc::PictureCatalog;
  using app::doc::PictureRow;
  using namespace core::resource;
  using namespace core::resource::lrpk;

  struct UnreadableName : platform::String
  {
    virtual bool appendUtf8(std::string &out) const
    {
      out.append("map");
      return false;
    }
  };

  struct BorrowedName : UnreadableName
  {
    virtual bool queryUtf8(platform::Utf8View &out) const
    {
      out.bytes = "map";
      out.length = 3;
      return true;
    }
  };

  inline core::String borrowedName()
  {
    return core::String::FromPlatform(core::Managed<platform::String>::Wrap(new BorrowedName));
  }

  // Names are in catalog order, while ids deliberately are not.
  struct Fixture
  {
    lrpc::PackManifest manifest;
    PictureRow rows[3];
    PictureCatalog catalog;
    std::vector<unsigned char> bytes;
    const char *path;
    explicit Fixture(const char *file, bool mixed = false)
        : path(file)
    {
      const char text[] = "bag first\nasset 41 image map m\n"
                          "bag second\nasset 17 image maps s\n"
                          "bag last\nasset 29 image z z\n";
      std::size_t line = 0;
      LOKA_VERIFY(lrpc::ParseManifest(text, sizeof(text) - 1, manifest, line) == lrpc::MANIFEST_OK);
      catalog.stamp = lrpc::DeriveIdSpaceStamp(manifest);
      catalog.rows = rows;
      catalog.count = 3;
      lrpc::Writer writer;
      for (std::size_t i = 0; i < catalog.count; ++i)
      {
        const lrpc::ManifestAsset &a = manifest.assets[i];
        rows[i].name = a.name.c_str();
        rows[i].nameLength = a.name.size();
        rows[i].id = a.id;
        rows[i].bag = static_cast<unsigned char>(a.bag);
        LOKA_VERIFY(writer.addBag() == a.bag);
        const unsigned char pixel = static_cast<unsigned char>(a.id);
        writer.addAsset(lrpc::AssetLayoutKey(a.source), a.id, a.bag, a.kind, 0, &pixel, 1);
      }
      if (mixed)
      {
        // Deliberately outside the generator contract. The string sorts before
        // the real image, so the latter also exercises a nonzero decode offset.
        const unsigned char other = 73;
        writer.addAsset(lrpc::AssetLayoutKey("a"), 99, 0, ASSET_KIND_STRING, 0, &other, 1);
      }
      LOKA_VERIFY(writer.build(catalog.stamp, bytes) == lrpc::Writer::BUILD_OK);
      write(bytes);
    }
    void write(const std::vector<unsigned char> &data)
    {
      std::FILE *f = std::fopen(path, "wb");
      LOKA_VERIFY(f && std::fwrite(&data[0], 1, data.size(), f) == data.size());
      LOKA_VERIFY(std::fclose(f) == 0);
    }
    ~Fixture()
    {
      LOKA_VERIFY(std::remove(path) == 0);
    }
  };

  struct Decoder : NullPlatformContext
  {
    const char *path;
    mutable unsigned opens;
    unsigned decodes;
    bool resolve, decode;
    explicit Decoder(const char *file)
        : path(file),
          opens(0),
          decodes(0),
          resolve(true),
          decode(true)
    {
    }
    virtual bool openFile(const file::File &file, platform::file::FileHandle &out) const
    {
      ++opens;
      LOKA_VERIFY(file.base() == file::File::BASE_APPLICATION
                  && file.relativePath().equals(core::String("pictures.lrp")));
      out.displayPath = core::String(path);
      return resolve;
    }
    static void release(void *handle, void *)
    {
      delete static_cast<Blob *>(handle);
    }
    virtual bool createImageFromBlob(const Blob &blob, std::size_t offset, std::size_t length, Image &out)
    {
      ++decodes;
      out = Image::Empty();
      if (!decode)
        return false;
      LOKA_VERIFY(blob.isCompleted() && length == 1 && offset < blob.size());
      out = Image::FromNative(new Blob(blob), blob.data()[offset], 1, release, 0);
      return out.isValid();
    }
  };
} // namespace picture_pack_fixture
#endif
