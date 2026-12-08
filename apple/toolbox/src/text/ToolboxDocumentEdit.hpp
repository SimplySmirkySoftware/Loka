#ifndef LOKA_TOOLBOX_DOCUMENT_EDIT_HPP
#define LOKA_TOOLBOX_DOCUMENT_EDIT_HPP
#include "app/EditVerb.hpp"
#include "unicode/MacTextEditorSubset.h"
#include "ToolboxUnicodeStartup.hpp"
/** Commands exposed only by MLTE. Neither calls the app's Edit binding. */
enum ToolboxDocumentNativeEdit
{
  TOOLBOX_DOCUMENT_CLEAR,
  TOOLBOX_DOCUMENT_REDO
};
/** Each offered command consumes one operation on the claimed object in the caller's port. */
inline void ToolboxDocumentEdit(TXNObject object, bool readOnly, loka::app::EditVerb verb)
{
  using namespace loka::app;
  if (readOnly && verb != EDIT_COPY && verb != EDIT_SELECT_ALL)
    return;
  switch (verb)
  {
  case EDIT_UNDO:
    TXNUndo(object);
    break;
  case EDIT_SELECT_ALL:
    TXNSelectAll(object);
    break;
  case EDIT_COPY:
    loka::toolbox::UnicodeText::noteNativeScrap(TXNCopy(object));
    break;
  case EDIT_CUT:
    loka::toolbox::UnicodeText::noteNativeScrap(TXNCut(object));
    break;
  case EDIT_PASTE:
    if (loka::toolbox::UnicodeText::scrapReady() && TXNIsScrapPastable())
      TXNPaste(object);
    break;
  }
}
inline void ToolboxDocumentEdit(TXNObject object, bool readOnly, ToolboxDocumentNativeEdit verb)
{
  if (readOnly)
    return;
  switch (verb)
  {
  case TOOLBOX_DOCUMENT_CLEAR:
    TXNClear(object);
    break;
  case TOOLBOX_DOCUMENT_REDO:
    TXNRedo(object);
    break;
  }
}
#endif
