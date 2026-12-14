#ifndef LOKA_TOOLBOX_EDIT_WITNESS_HPP
#define LOKA_TOOLBOX_EDIT_WITNESS_HPP
#include "unicode/MacTextEditorSubset.h"

/** The edit counter available from the already-loaded Textension fragment. */
class ToolboxEditWitness
{
public:
  ToolboxEditWitness();
  bool countsEveryEdit() const
  {
    return this->actionCount_ != 0;
  }
  bool count(TXNObject object, ItemCount &out) const
  {
    if (this->actionCount_)
      return this->actionCount_(object, kTXNTextInputCountMask, &out) == noErr;
    // The fallback serves parked stores. Replacement installs a fresh row.
    out = TXNGetChangeCount(object);
    return true;
  }

private:
  typedef OSStatus (*ActionCount)(TXNObject, UInt32, ItemCount *);
  enum
  {
    kTXNTextInputCountMask = 1
  };
  static ActionCount resolve();
  const ActionCount actionCount_;
};

/** Textension qualification for prepareDocumentView on the supported system. */
inline bool TextensionAdmitsDocumentView(const ToolboxEditWitness &witness)
{
  TXNFeatureBits features;
  return TXNVersionInformation(&features) == 0x01308000UL && features == 1 && witness.countsEveryEdit();
}
#endif
