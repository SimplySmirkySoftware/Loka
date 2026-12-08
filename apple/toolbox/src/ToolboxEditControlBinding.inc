/** One construction door shared with the host controller fixture. */
struct EditTextControlBinding
{
  EditTextControlBinding(loka::app::scene::NodeContext *owner,
                         ToolboxEditorSeat *seat,
                         loka::core::State<loka::core::String> *state)
      : ownerContext(owner),
        editor(seat),
        unicode(0),
        text(state),
        te(0),
        placement(),
        usedThisFrame(false),
        lifetimeHint(loka::app::scene::NATIVE_HINT_DEFAULT)
  {
  }
  /** Resolve resource kind from the installed binding. A missing legacy handle declines input. */
  bool isDocument() const
  {
    return this->editor && this->ownerContext && this->ownerContext->owner()
           && this->ownerContext->owner()->nodeTypeKey()
                  == loka::app::scene::NodeTypeToken<loka::app::TextDocumentEditorNode>();
  }
  bool isMlte() const
  {
    return this->unicode || this->isDocument();
  }
  bool hasInputTarget() const
  {
    return this->te || (this->isMlte() && this->editor && this->editor->hasNativeHandle());
  }
  loka::app::scene::NodeContext *ownerContext;
  ToolboxEditorSeat *editor;
  ToolboxUnicodeEditorResource *unicode;
  loka::core::State<loka::core::String> *text;
  loka::app::scene::WriteSeat<loka::core::String> textSeat;
  TEHandle te;
  ToolboxNativePlacement placement;
  bool usedThisFrame;
  ToolboxEditInstalled installed;
  loka::app::scene::NativeLifetimeHint lifetimeHint;
};
