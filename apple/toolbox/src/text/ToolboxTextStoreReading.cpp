#include "ToolboxTextStore.hpp"
using namespace loka::app::scene;

ToolboxTextStore::ToolboxTextStore(TextStoreLedger &ledger,
                                   IPlatformController &controller,
                                   TXNObject object,
                                   TXNFrameID frame,
                                   const ToolboxEditWitness &witness)
    : TextStoreRow(ledger, controller),
      object_(object),
      frame_(frame),
      witness_(witness),
      mark_(0)
{
  this->observe(true);
}
void ToolboxTextStore::observe(bool establishBaseline)
{
  ItemCount count = 0;
  if (!this->witness_.count(this->object_, count))
  {
    // Persistent errors advance the revision once per completion and make body queries decline while pending.
    // Keep the last good count so recovery still observes an edit made during the error.
    this->mark_.unreadable();
    return;
  }
  if (establishBaseline)
    this->mark_ = ToolboxChangeMark(count);
  else
    this->mark_.observe(count);
}
ToolboxTextStore::~ToolboxTextStore()
{
  TXNDeleteObject(this->object_);
}
bool ToolboxTextStore::read(TextStoreReading &out)
{
  this->observe();
  TXNOffset start, end;
  TXNGetSelection(this->object_, &start, &end);
  out = TextStoreReading(this->mark_.take(), 0, end, start, false);
  return true;
}
bool ToolboxTextStore::pending()
{
  this->observe();
  return this->mark_.pending();
}
