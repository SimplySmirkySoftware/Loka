#ifndef LOKA_TOOLS_LRPC_PICTURECATALOGHEADER_HPP
#define LOKA_TOOLS_LRPC_PICTURECATALOGHEADER_HPP

#include "lrpc/PackManifest.hpp"

namespace loka
{
  namespace lrpc
  {
    /** Generates a C++98 picture catalog from a parsed manifest.
        On refusal, preserves out and returns a diagnostic and the index of the refused manifest asset. */
    const char *GeneratePictureCatalogHeader(const PackManifest &manifest, std::string &out, std::size_t &errorAsset);
  } // namespace lrpc
} // namespace loka

#endif // LOKA_TOOLS_LRPC_PICTURECATALOGHEADER_HPP
