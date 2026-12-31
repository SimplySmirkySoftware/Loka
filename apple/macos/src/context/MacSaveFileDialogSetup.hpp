#ifndef LOKA_MAC_SAVE_FILE_DIALOG_SETUP_HPP
#define LOKA_MAC_SAVE_FILE_DIALOG_SETUP_HPP

#include "app/OpenFileDialog.hpp"
#include "platform/StringUTF8.hpp"
#include "Utf8String.hpp"

namespace loka
{
  namespace macos
  {
    /** Native SAVE name projection; autoreleased/constant, or nil on conversion failure. */
    inline NSString *MacSaveFileDialogDefaultName(const app::FileDialogOptions &options)
    {
      std::string utf8;
      if (!platform::CollectUtf8(options.defaultName(), utf8))
        return nil;
      return CreateNSStringFromUtf8(utf8);
    }

    /** On success, types is autoreleased, or nil for an unrestricted SAVE. */
    inline bool MacSaveFileDialogAllowedTypes(const app::FileDialogOptions &options, NSArray *&types)
    {
      types = nil;
      NSString *extension = nil;
      switch (options.filter().kind())
      {
      case app::FILE_DIALOG_FILTER_KIND_RAIL_DEFAULT:
        return true;
      case app::FILE_DIALOG_FILTER_KIND_MALFORMED_DOCUMENT_TYPE:
        return false;
      case app::FILE_DIALOG_FILTER_KIND_TEXT:
        extension = @"txt";
        break;
      case app::FILE_DIALOG_FILTER_KIND_DOCUMENT_TYPE:
        extension = [NSString stringWithUTF8String:options.filter().documentExtension()];
        break;
      }
      if (!extension)
        return false;
      types = [NSArray arrayWithObject:extension];
      return types != nil;
    }
  }
}

#endif
