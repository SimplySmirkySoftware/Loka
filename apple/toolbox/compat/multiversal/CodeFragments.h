#ifndef LOKA_TOOLBOX_MULTIVERSAL_CODE_FRAGMENTS_H
#define LOKA_TOOLBOX_MULTIVERSAL_CODE_FRAGMENTS_H
#include <Multiverse.h>

// Multiversal declares the CFM calls with the original type and option names.
typedef ConnectionID CFragConnectionID;
typedef SymClass CFragSymbolClass;
enum
{
  kPowerPCCFragArch = kPowerPCArch,
  kFindCFrag = kFindLib,
  kTVectorCFragSymbol = kPEFTVectorSymbol
};
#endif
