#ifndef LOKA_HOST_CODE_FRAGMENTS_H
#define LOKA_HOST_CODE_FRAGMENTS_H
#include <MacTypes.h>
#include <Quickdraw.h>
typedef struct HostCFragConnection *CFragConnectionID;
typedef UInt8 CFragSymbolClass;
enum
{
  kPowerPCCFragArch = 0x70777063,
  kFindCFrag = 2,
  kTVectorCFragSymbol = 2
};
OSErr GetSharedLibrary(const unsigned char *, OSType, UInt32, CFragConnectionID *, Ptr *, Str255);
OSErr FindSymbol(CFragConnectionID, const unsigned char *, Ptr *, CFragSymbolClass *);
#endif
