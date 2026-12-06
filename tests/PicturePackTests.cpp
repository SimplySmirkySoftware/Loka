#include "PicturePackTests.hpp"
#include "app/doc/PicturePack.hpp"
#include "core/resource/Image.hpp"
#include "lrpc/LrpkStager.hpp"
#include "lrpc/LrpkWriter.hpp"
#include "lrpc/PackManifest.hpp"
#include "platform/String.hpp"
#include "platform/file/FileByteSource.hpp"
#include "platform/null/NullPlatformContext.hpp"
#include "support/LokaAllocFailure.hpp"
#include "support/TestVerify.hpp"
#include <cstdio>
#include <cstring>

namespace
{
  using namespace loka;
  using namespace app::doc;
  using namespace core::resource;
  using namespace core::resource::lrpk;

#ifdef LOKA_BAG_READ_FAULT_PINS
  enum ReaderFault
  {
    SOUND,
    REFUSED_ASSET,
    WRONG_BAG,
    BAD_OFFSET,
    BAD_LENGTH
  };
  ReaderFault readerFault = SOUND;
  bool checkClosedBag = false;
#endif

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

  void refuses(PicturePack &pack, const core::String &name, PlatformContext *context)
  {
    int token;
    const Image sentinel = Image::FromNative(&token, 123, 1, 0, 0);
    LOKA_VERIFY(sentinel.isValid());
    Image out = sentinel;
    LOKA_VERIFY(!pack.load(name, context, out) && out == sentinel);
  }

  void loads(PicturePack &pack, const core::String &name, Decoder &context, int pixel)
  {
    Image out;
    LOKA_VERIFY(pack.load(name, &context, out) && out.width() == pixel);
  }

  void refusedOpen(const PictureCatalog &catalog, PlatformContext *context, Decoder &decoder)
  {
    PicturePack pack(catalog, "pictures.lrp");
    LOKA_VERIFY(!pack.open(context) && !pack.isOpen());
    const unsigned attempts = decoder.opens;
    LOKA_VERIFY(!pack.open(&decoder) && decoder.opens == attempts);
    refuses(pack, core::String("map"), &decoder);
  }
} // namespace

#ifdef LOKA_BAG_READ_FAULT_PINS
// The real parser rejects invalid ranges and get() selects only open bags.
// Exercise the consumer's independent walls at the link seam.
extern "C" Reader::GetResult
__real__ZNK4loka4core8resource4lrpk6Reader3getEmRKNS2_5FactsERNS2_5AssetE(const Reader *, U32, const Facts &, Asset &);
extern "C" Reader::GetResult __wrap__ZNK4loka4core8resource4lrpk6Reader3getEmRKNS2_5FactsERNS2_5AssetE(
    const Reader *reader, U32 id, const Facts &facts, Asset &asset)
{
  const Reader::GetResult result =
      __real__ZNK4loka4core8resource4lrpk6Reader3getEmRKNS2_5FactsERNS2_5AssetE(reader, id, facts, asset);
  if (result == Reader::GET_OK)
  {
    switch (readerFault)
    {
    case SOUND:
      break;
    case REFUSED_ASSET:
      return Reader::GET_NO_MATCHING_REP;
    case WRONG_BAG:
      ++asset.bag;
      break;
    case BAD_OFFSET:
      asset.offsetInBag = static_cast<std::size_t>(-1);
      break;
    case BAD_LENGTH:
      asset.length = static_cast<std::size_t>(-1);
      break;
    }
  }
  return result;
}

extern "C" void __real__ZN4loka4core8resource4lrpk6Reader8closeBagEm(Reader *, std::size_t);
extern "C" void __wrap__ZN4loka4core8resource4lrpk6Reader8closeBagEm(Reader *reader, std::size_t bag)
{
  if (checkClosedBag)
    LOKA_VERIFY(reader->isBagOpen(bag));
  __real__ZN4loka4core8resource4lrpk6Reader8closeBagEm(reader, bag);
}
#endif

void testPicturePackLoads()
{
  Fixture f("picture-pack-load.lrp");
  Decoder decoder(f.path);
  Image survivor;
  {
    char file[] = "pictures.lrp";
    PicturePack pack(f.catalog, file);
    file[0] = 'X';
    refuses(pack, core::String("map"), &decoder);
    LOKA_VERIFY(pack.open(&decoder) && pack.isOpen());
    LOKA_VERIFY(!pack.open(&decoder) && pack.isOpen() && decoder.opens == 1);
    loads(pack, core::String::FromPlatform(core::Managed<platform::String>::Wrap(new BorrowedName)), decoder, 41);
    loads(pack, core::String("ma") + core::String("p"), decoder, 41);
    loads(pack, core::String("maps"), decoder, 17);
    loads(pack, core::String("z"), decoder, 29);
    refuses(pack, core::String::FromPlatform(core::Managed<platform::String>::Wrap(new UnreadableName)), &decoder);
    refuses(pack, core::String("ma"), &decoder);
    refuses(pack, core::String::Utf8("map\0s", 5), &decoder);
    refuses(pack, core::String("map"), 0);
    LOKA_VERIFY(decoder.decodes == 4);
    decoder.decode = false;
    refuses(pack, core::String("map"), &decoder);
    LOKA_VERIFY(decoder.decodes == 5);
    decoder.decode = true;
    LOKA_VERIFY(pack.load(core::String("map"), &decoder, survivor));
  }
  const Blob &retained = *static_cast<Blob *>(survivor.nativeHandle());
  LOKA_VERIFY(survivor.width() == 41 && retained.data()[0] == 41);
}

void testPicturePackOpenRefusals()
{
  Fixture f("picture-pack-open.lrp");
  Decoder decoder(f.path);
  refusedOpen(f.catalog, 0, decoder);
  decoder.resolve = false;
  refusedOpen(f.catalog, &decoder, decoder);
  decoder.resolve = true;
  decoder.path = "picture-pack-absent.lrp";
  platform::file::FileHandle absent;
  absent.displayPath = core::String(decoder.path);
  core::ScopedPtr<ByteSource> missing(platform::file::OpenByteSource(absent));
  LOKA_VERIFY(!missing.get());
  refusedOpen(f.catalog, &decoder, decoder);
  decoder.path = f.path;
  PictureCatalog stale = f.catalog;
  ++stale.stamp;
  refusedOpen(stale, &decoder, decoder);
  std::vector<unsigned char> broken = f.bytes;
  broken[0] ^= 1;
  f.write(broken);
  refusedOpen(f.catalog, &decoder, decoder);
  broken = f.bytes;
  broken[kFixedHeadBytes + kChunkHeaderBytes] ^= 1;
  f.write(broken);
  refusedOpen(f.catalog, &decoder, decoder);
}

void testPicturePackBagRefusals()
{
  Fixture f("picture-pack-bag.lrp", true);
  Decoder decoder(f.path);
  std::vector<unsigned char> corrupt;
  lrpc::CorruptionSite site;
  const std::size_t bag = 2;
  LOKA_VERIFY(lrpc::StagePackageBytes(f.bytes, &bag, corrupt, site) == lrpc::STAGE_PACKAGE_OK);
  f.write(corrupt);
  const PictureRow rows[] = {
      {"absent", 6, 41, 15}, {"bag", 3, 17, 0}, {"kind", 4, 99, 0}, {"map", 3, 41, 0}, {"z", 1, 29, 2}};
  const PictureCatalog catalog = {f.catalog.stamp, rows, 5};
  PicturePack pack(catalog, "pictures.lrp");
  LOKA_VERIFY(pack.open(&decoder));
#ifdef LOKA_BAG_READ_FAULT_PINS
  checkClosedBag = true;
  const ReaderFault faults[] = {REFUSED_ASSET, WRONG_BAG, BAD_OFFSET, BAD_LENGTH};
  for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i)
  {
    readerFault = faults[i];
    refuses(pack, core::String("map"), &decoder);
  }
  readerFault = SOUND;
#else
  std::puts("[skip] PicturePack reader-fault cases require the GNU LP64 linker-wrap fixture.");
#endif
  refuses(pack, core::String("z"), &decoder);
  refuses(pack, core::String("absent"), &decoder);
  refuses(pack, core::String("kind"), &decoder);
  loads(pack, core::String("map"), decoder, 41);
  refuses(pack, core::String("bag"), &decoder);
  loads(pack, core::String("map"), decoder, 41);
  LOKA_VERIFY(decoder.decodes == 2);
#ifdef LOKA_BAG_READ_FAULT_PINS
  checkClosedBag = false;
#endif
}

void testPicturePackAllocationRefusals()
{
  Fixture f("picture-pack-alloc.lrp");
  Decoder decoder(f.path);
  const char *sites[] = {"Record", "Bytes"};
  for (unsigned i = 0; i < 2; ++i)
  {
    core::testing::failLokaAllocRaw("Blob", sites[i], 1);
    refusedOpen(f.catalog, &decoder, decoder);
    LOKA_VERIFY(core::testing::lokaAllocMatchingAttempts() == 1);
    core::testing::allowLokaAllocRaw();
  }

  PicturePack pack(f.catalog, "pictures.lrp");
  LOKA_VERIFY(pack.open(&decoder));
  for (unsigned i = 0; i < 2; ++i)
  {
    core::testing::failLokaAllocRaw("Blob", sites[i], 1);
    refuses(pack, core::String("map"), &decoder);
    LOKA_VERIFY(core::testing::lokaAllocMatchingAttempts() == 1);
    core::testing::allowLokaAllocRaw();
  }
  LOKA_VERIFY(decoder.decodes == 0);
  loads(pack, core::String("map"), decoder, 41);
}
