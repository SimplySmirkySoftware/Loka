#include "ToolboxEditDoor.hpp"
#include "context/ToolboxLayoutUtil.hpp"

namespace
{
  bool ParkedContext(const loka::app::scene::NodeContext *context);
}

/** Included by the controller and the host fixture: one native installation path. */
TEHandle ToolboxScenePlatformController::ensureTextEditorControl(ToolboxTextEditorContext *context,
                                                                 const Rect &rect,
                                                                 loka::app::scene::NativeLifetimeHint hint)
{
  // The row's interaction placement uses the hit box; only
  // TextEdit's own rects sit inside the frame.
  Rect port = Rect(), sizeBox = Rect();
  const bool hasPort = this->window_ && this->window_->queryPortRect(port);
  if (this->window_)
    this->window_->querySizeBoxRect(sizeBox);
  const ToolboxTextEditorRects geometry = ToolboxTextEditorGeometry(rect, port, hasPort, sizeBox);
  const Rect textRect = geometry.text;
  Rect visibleBox, clipped;
  if (!this->textEditorInClip(geometry.hit, textRect, visibleBox, clipped))
    return 0;
  std::size_t index = 0;
  if (this->editControls_.find(context, index))
  {
    EditTextControlBinding &binding = this->editControls_[index];
    binding.usedThisFrame = true;
    binding.placement = ToolboxNativePlacement(geometry.hit, visibleBox);
    (**binding.te).viewRect = clipped;
    return binding.te;
  }
  if (!this->editControls_.prepareAppend())
    return 0;
  ToolboxTextMeasureScope fontScope(*this, ToolboxTextFontDescriptor(loka::app::FontSize<9>()));
  // Plain TextEdit captures the port font and its metrics at creation.
  TextFont(4); // Monaco; Universal Interfaces omit the legacy monaco constant.
  TextFace(0);
  TEHandle te = TENew(&textRect, &clipped);
  if (!te)
  {
    this->editControls_.cancel();
    return 0;
  }
  EditTextControlBinding entry(context, context, 0);
  entry.te = te;
  entry.placement = ToolboxNativePlacement(geometry.hit, visibleBox);
  entry.usedThisFrame = true;
  entry.lifetimeHint = hint;
  this->editControls_.commitAppend(entry);
  TEAutoView(true, te);
  return te;
}

namespace
{
  void ApplyTextEditActivation(TEHandle te, bool active)
  {
    if (active)
      TEActivate(te);
    else
      TEDeactivate(te);
  }
} // namespace

void ToolboxScenePlatformController::setTextEditActive(const EditTextControlBinding &row, bool active)
{
  if (row.editor || row.unicode)
  {
    // TextEditor installs its clipped viewRect when placing the native editor.
    ToolboxPortScope port(this->window_->window());
    ApplyTextEditActivation(row.te, active);
    return;
  }
  ToolboxEditDoor door(this->window_->window(), row.placement);
  if (door.clipAllocationRefused(row.placement))
    LOKA_PAINT_REFUSE(this->observation_, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
  ApplyTextEditActivation(row.te, active);
}

/** Activation only. An absent ledger position clears native focus. */
void ToolboxScenePlatformController::activateEditControl(std::size_t index)
{
  const EditTextControlBinding *old = this->editControls_.focused();
  const TEHandle previousTE = old ? old->te : 0;
  const TEHandle nextTE = index < this->editControls_.size() ? this->editControls_[index].te : 0;
  ToolboxUnicodeEditorResource *oldUnicode = old ? old->unicode : 0;
  ToolboxUnicodeEditorResource *nextUnicode =
      index < this->editControls_.size() ? this->editControls_[index].unicode : 0;
  GrafPtr previousPort = 0;
  GetPort(&previousPort);
  SetPort(this->window_->window());
  if (old && (previousTE || old->isMlte()))
  {
    if (previousTE)
      this->setTextEditActive(*old, false);
    else if (oldUnicode)
      this->unicodeEditors_.focus(oldUnicode, false);
    else
      old->editor->documentFocus(false);
    this->invalidateUnitOverlap(old->placement.visible());
  }
  this->editControls_.clearFocus();
  if (nextTE || nextUnicode || (index < this->editControls_.size() && this->editControls_[index].isDocument()))
  {
    this->editControls_.focus(index);
    this->fallbackFocus_.cut();
    if (nextTE)
      this->setTextEditActive(this->editControls_[index], true);
    else
      this->syncNativeFocus(NATIVE_FOCUS_NORMAL);
    this->invalidateUnitOverlap(this->editControls_[index].placement.visible());
  }
  SetPort(previousPort);
}

void ToolboxScenePlatformController::idleTextEdits()
{
  for (size_t i = 0; i < editControls_.size(); ++i)
  {
    if (editControls_[i].editor) editControls_[i].editor->retryProjection();
    if (&editControls_[i] == editControls_.focused() && editControls_[i].hasInputTarget())
    {
      if (editControls_[i].editor)
      {
        const EditTextControlBinding &focused = this->editControls_[i];
        if (focused.te
            || (focused.usedThisFrame && !ParkedContext(focused.ownerContext) && this->window_->isHilited()
                && this->window_->window() == FrontWindow()))
          focused.editor->idleTick();
      }
      else
      {
        const short caretBefore = (**editControls_[i].te).caretState;
        {
          ToolboxEditDoor door(this->window_->window(), editControls_[i].placement);
          if (door.clipAllocationRefused(editControls_[i].placement))
            LOKA_PAINT_REFUSE(this->observation_, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
          TEIdle(editControls_[i].te);
        }
        if (caretBefore != (**editControls_[i].te).caretState)
          this->invalidateUnitOverlap(editControls_[i].placement.visible());
      }
    }
  }
}

/** Empty editor geometry and clip-outside placement are input omissions. */
bool ToolboxScenePlatformController::textEditorInClip(const Rect &hit,
                                                      const Rect &text,
                                                      Rect &visible,
                                                      Rect &clipped) const
{
  return this->intersectWithProjectionClip(hit, visible) && this->intersectWithProjectionClip(text, clipped);
}
