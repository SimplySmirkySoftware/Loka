#ifndef LOKA_TOOLBOX_TEXT_STORE_HPP
#define LOKA_TOOLBOX_TEXT_STORE_HPP
#include "ToolboxChangeMark.hpp"
#include "app/scene/projection/PlatformController.hpp"
#include "ToolboxEditWitness.hpp"
class ToolboxTextParking;

namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      struct TextStoreAccess;
    }
  } // namespace toolbox
} // namespace loka

/** Owns the parked MLTE body until the controller drains its retired rows. */
class ToolboxTextStore : public loka::app::scene::TextStoreRow
{
public:
  static loka::app::scene::TextStoreBirth create(ToolboxTextParking &,
                                                 loka::app::scene::IPlatformController &,
                                                 loka::app::TextStoreSource &,
                                                 loka::app::scene::TextStoreRow *&,
                                                 loka::app::scene::TextStoreReading &);
  virtual ~ToolboxTextStore();

private:
  friend class ToolboxScenePlatformController;
  friend class ToolboxDocumentViewContext;
  /** Attach or inherit once per view. The native engine lays out this row's body. */
  bool prepare(WindowPtr, ToolboxTextParking &, const Rect &, const loka::app::TextViewPresentation &);
  void focus(bool focused);
  void draw();
  bool place(const Rect &);
  bool privileges(bool readOnly);
  static OSStatus attachToWindow(TXNObject, WindowPtr);
  void park(WindowPtr, WindowPtr parkingWindow);
  void transferFrom(ToolboxTextStore &old)
  {
    transferView(old, *this);
  }
  /** One borrowed native target for the current input operation. */
  TXNObject object() const
  {
    return this->object_;
  }

public:
  bool read(loka::app::scene::TextStoreReading &);
  bool pending();
  bool apply(unsigned long);
  loka::app::scene::TextChunkResult chunk(unsigned long &, unsigned long, char *, unsigned long, unsigned long &);

private:
  ToolboxTextStore(loka::app::scene::TextStoreLedger &ledger,
                   loka::app::scene::IPlatformController &controller,
                   TXNObject object,
                   TXNFrameID frame,
                   const ToolboxEditWitness &witness);
  void observe(bool establishBaseline = false);
  TXNObject object_;
  const TXNFrameID frame_;
  const ToolboxEditWitness witness_;
  ToolboxChangeMark mark_;
  friend struct loka::toolbox::testing::TextStoreAccess;
};
#endif
