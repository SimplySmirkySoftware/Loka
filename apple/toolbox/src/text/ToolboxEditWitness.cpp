#include "ToolboxEditWitness.hpp"
#include <CodeFragments.h>

ToolboxEditWitness::ToolboxEditWitness()
    : actionCount_(resolve())
{
}

ToolboxEditWitness::ActionCount ToolboxEditWitness::resolve()
{
  const unsigned char library[] = "\012Textension";
  const unsigned char symbol[] = "\027TXNGetActionChangeCount";
  CFragConnectionID connection = 0;
  Ptr address = 0;
  Str255 errorName;
  // kFindCFrag borrows the shipping flavor's strong library connection.
  if (GetSharedLibrary(library, kPowerPCCFragArch, kFindCFrag, &connection, &address, errorName) != noErr)
    return 0;
  CFragSymbolClass kind;
  if (FindSymbol(connection, symbol, &address, &kind) != noErr || kind != kTVectorCFragSymbol)
    return 0;
  return reinterpret_cast<ActionCount>(address);
}
