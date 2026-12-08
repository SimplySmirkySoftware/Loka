#include "ToolboxEditDoor.hpp"
#include "context/ToolboxAttributedTextContext.hpp"
#include <Events.h>
#include "ToolboxNativeDoorScope.hpp"

/** Event-local completed selection. Nothing here survives the input operation. */
struct ResolvedPress
{
  PressRow row;
  loka::app::scene::NodeContext *context;
  loka::app::ScrollViewNode *viewport;
  std::size_t viewportIndex;
  loka::app::ScrollBarOrientation axis;
  ControlRef control;
  ControlPartCode part;
  ToolboxEditorScrollBarAssociation editor;
  bool enabled;
  ResolvedPress()
      : row(),
        context(0),
        viewport(0),
        viewportIndex(0),
        axis(loka::app::SCROLL_BAR_VERTICAL),
        control(0),
        part(0),
        editor(),
        enabled(true)
  {
  }
};

/** One backward walk per press or hover sample over this controller's render order. */
bool ToolboxPressLedger::topmostAt(const Point &point,
                                   const ToolboxScenePlatformController &controller,
                                   ResolvedPress &out) const
{
  for (std::size_t i = this->live_.size(); i; --i)
    if (controller.resolvePress(this->live_[i - 1], point, out))
      return true;
  return false;
}

/** Resolve only rect-matching candidates; viewport identity is looked up once.
    No attachment test or allocation occurs while selecting the row. */
bool ToolboxScenePlatformController::resolvePress(const PressRow &row, const Point &point, ResolvedPress &out) const
{
  ResolvedPress value;
  value.row = row;
  switch (row.kind)
  {
  case PressRow::NATIVE_BUTTON:
  {
    const ButtonControlBinding &binding = this->buttonControls_[row.index];
    Rect visible;
    if (!binding.control || !(**binding.control).contrlVis || !binding.placement.queryVisible(visible)
        || !PtInRect(point, &visible))
      return false;
    value.context = binding.context;
    value.control = binding.control;
    value.enabled = !binding.enabled || binding.enabled->get();
    break;
  }
  case PressRow::NATIVE_BAR:
  {
    const ScrollBarControlBinding &binding = this->scrollBarLedger_.scrollBarControls_[row.index];
    Rect visible;
    if (!binding.control || !(**binding.control).contrlVis || !binding.placement.queryVisible(visible)
        || !PtInRect(point, &visible))
      return false;
    value.control = binding.control;
    value.editor = binding.editor;
    value.context = binding.editor.editor() ? binding.editor.editor() : binding.ownerContext;
    value.enabled = binding.active && (!binding.enabled || binding.enabled->get());
    if (!value.context)
    {
      for (std::size_t i = 0; i < this->scrollBarLedger_.viewportScrollBars_.size(); ++i)
      {
        const ViewportScrollBarBinding &viewport = this->scrollBarLedger_.viewportScrollBars_[i];
        if (viewport.barId[loka::app::SCROLL_BAR_VERTICAL] == binding.resourceId
            || viewport.barId[loka::app::SCROLL_BAR_HORIZONTAL] == binding.resourceId)
        {
          value.viewport = viewport.scrollView;
          value.viewportIndex = i;
          value.axis = viewport.barId[loka::app::SCROLL_BAR_VERTICAL] == binding.resourceId
                           ? loka::app::SCROLL_BAR_VERTICAL
                           : loka::app::SCROLL_BAR_HORIZONTAL;
          break;
        }
      }
    }
    break;
  }
  case PressRow::EDIT_CONTROL:
  {
    const EditTextControlBinding &binding = this->editControls_[row.index];
    if (!binding.hasInputTarget() || !PtInRect(point, &binding.placement.visible()))
      return false;
    value.context = binding.ownerContext;
    break;
  }
  case PressRow::EDIT_HIT:
  {
    const EditHit &hit = this->hitLedger_.editHits_[row.index];
    if (!hit.context || !hit.text || !PtInRect(point, &hit.rect) || !PtInRect(point, &hit.context->chromeRect()))
      return false;
    value.context = hit.context;
    if (!value.context->owner() || !value.context->owner()->asFocusParticipant())
      return false;
    break;
  }
  case PressRow::POPUP_HIT:
  {
    const PopupHit &hit = this->hitLedger_.popupHits_[row.index];
    if (!hit.context || !PtInRect(point, &hit.rect) || !PtInRect(point, &hit.context->rect_) || !hit.context->items_
        || !hit.context->items_->size() || !hit.context->selectedIndex_)
      return false;
    value.context = hit.context;
    value.enabled = !hit.context->enabled_ || hit.context->enabled_->get();
    break;
  }
  case PressRow::CELL_HIT:
  {
    const CellHit &hit = this->hitLedger_.cellHits_[row.index];
    if (!hit.context || !PtInRect(point, &hit.rect) || !PtInRect(point, &hit.context->rect_) || !hit.context->node_
        || !hit.context->node_->props.onClick_)
      return false;
    value.context = hit.context;
    break;
  }
  case PressRow::BUTTON_HIT:
  {
    const ButtonHit &hit = this->hitLedger_.buttonHits_[row.index];
    if (!hit.context || !PtInRect(point, &hit.rect) || !PtInRect(point, &hit.context->rect_))
      return false;
    value.context = hit.context;
    value.enabled = !hit.context->enabled_ || hit.context->enabled_->get();
    break;
  }
  case PressRow::LINK_HIT:
  {
    const LinkHit &hit = this->hitLedger_.linkHits_[row.index];
    if (!hit.context || !PtInRect(point, &hit.rect) || !hit.context->containsPoint(point))
      return false;
    value.context = hit.context;
    break;
  }
  case PressRow::UNIT:
    if (!PtInRect(point, &this->unitLedger_.at(row.index).rect))
      return false;
    out = value;
    return true;
  case PressRow::PRESS_ROW_KIND_COUNT:
    return false;
  }
  if (!value.viewport && (!value.context || !value.context->owner()))
    return false;
  if (value.control)
    value.part = TestControl(value.control, point);
  out = value;
  return true;
}

/** One owner question for the selected row, with no repeated association search. */
PressOwnerFact ToolboxScenePlatformController::pressOwnerFact(const ResolvedPress &press) const
{
  if (press.row.kind == PressRow::UNIT)
    return PRESS_OWNER_SHIELD;
  if (press.viewport ? press.viewport->lifecycleFact() != loka::app::scene::NODE_FACT_ATTACHED
                     : !loka::app::scene::IsAttachedCurrentContext(press.context))
    return PRESS_OWNER_PARKED;
  if (!press.enabled || (press.control && !press.part))
    return PRESS_OWNER_SHIELD;
  return PRESS_OWNER_ATTACHED;
}

bool ToolboxScenePlatformController::isPointInEdit(const Point &point) const
{
  ResolvedPress press;
  if (!this->pressLedger_.topmostAt(point, *this, press))
    return false;
  const PressOwnerFact owner = this->pressOwnerFact(press);
  return owner == PRESS_OWNER_ATTACHED
         && (press.row.kind == PressRow::EDIT_CONTROL || press.row.kind == PressRow::EDIT_HIT);
}

bool ToolboxScenePlatformController::pressOnEmptySpace()
{
  this->activateEditControl(this->editControls_.size());
  this->fallbackFocus_.cut();
  return false;
}

bool ToolboxScenePlatformController::handleMouseDown(const Point &point, const EventRecord &event)
{
  ResolvedPress press;
  if (!this->pressLedger_.topmostAt(point, *this, press))
    return this->pressOnEmptySpace();
  switch (this->pressOwnerFact(press))
  {
  case PRESS_OWNER_PARKED:
    return false;
  case PRESS_OWNER_SHIELD:
    return false;
  case PRESS_OWNER_ATTACHED:
    break;
  }
  return this->dispatchPress(press, point, event);
}

/** One dispatch per accepted press. Copy all borrowed row inputs before callbacks. */
bool ToolboxScenePlatformController::dispatchPress(const ResolvedPress &press,
                                                   const Point &point,
                                                   const EventRecord &event)
{
  const std::size_t index = press.row.index;
  switch (press.row.kind)
  {
  case PressRow::NATIVE_BUTTON:
  {
    Rect rect;
    const bool visible = this->buttonControls_[index].placement.queryVisible(rect);
    loka::core::EmitterState *emitter = this->buttonControls_[index].emitter;
    const ControlRef control = press.control;
    this->beginBatchUpdate();
    ControlPartCode tracked = 0;
    if (visible && this->window_ && this->window_->window())
    {
      ToolboxNativeDoorScope door(this->window_->window(), rect);
      if (!door.clipAllocated())
        LOKA_PAINT_REFUSE(this->observation_, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
      tracked = TrackControl(control, point, 0);
    }
    if (visible)
      this->invalidateUnitOverlap(rect);
    // A Button without onClick tracks like any button and emits nothing.
    if (tracked && emitter)
      emitter->emit();
    this->endBatchUpdate();
    return false;
  }
  case PressRow::NATIVE_BAR:
  {
    const ScrollBarControlBinding source = this->scrollBarLedger_.scrollBarControls_[index];
    const ToolboxEditorScrollBarAssociation editor = press.editor;
    const std::size_t viewportIndex = press.viewportIndex;
    loka::app::ScrollViewNode *viewport = press.viewport;
    if (viewport && !viewport->props.viewport_.isValid())
      return false;
    const loka::app::ScrollBarOrientation axis = press.axis;
    const ControlRef control = press.control;
    gActiveScrollBarLineStep = source.lineStep;
    gActiveScrollBarPageStep = source.pageStep;
    Rect visible;
    if (source.placement.queryVisible(visible) && this->window_ && this->window_->window())
    {
      ToolboxNativeDoorScope door(this->window_->window(), visible);
      if (!door.clipAllocated())
        LOKA_PAINT_REFUSE(this->observation_, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
      TrackControl(control, point, press.part == kControlIndicatorPart ? 0 : ScrollBarActionUPP());
    }
    if (source.placement.queryVisible(visible))
      this->invalidateUnitOverlap(visible);
    if (editor.editor())
    {
      const int settled = GetControlValue(control);
      if (settled != source.appliedValue)
        editor.editor()->scrollInput(settled);
    }
    else if (viewport)
      this->commitViewportScrollBarValue(this->scrollBarLedger_.viewportScrollBars_[viewportIndex],
                                         this->scrollBarLedger_.scrollBarControls_[index],
                                         axis);
    else
      this->commitScrollBarValueAt(index);
    return false;
  }
  case PressRow::EDIT_CONTROL:
  {
    const TEHandle te = this->editControls_[index].te;
    const Rect rect = this->editControls_[index].placement.visible();
    const bool isEditor = this->editControls_[index].editor != 0;
    this->activateEditControl(index);
    if (isEditor)
    {
      if (te || this->syncNativeFocus(NATIVE_FOCUS_NORMAL))
      {
        EditTextControlBinding *target = this->editControls_.focused();
        if (target && target->ownerContext == press.context && target->editor && target->hasInputTarget())
          target->editor->click(point, event);
      }
    }
    else
    {
      {
        ToolboxEditDoor door(this->window_->window(), this->editControls_[index].placement);
        if (door.clipAllocationRefused(this->editControls_[index].placement))
          LOKA_PAINT_REFUSE(this->observation_, TOOLBOX_PAINT_REFUSAL_CLIP_ALLOCATION);
        TEClick(point, false, te);
      }
      this->invalidateUnitOverlap(rect);
    }
    return true;
  }
  case PressRow::EDIT_HIT:
  {
    loka::app::FocusParticipant *participant =
        loka::app::FocusParticipant::from(press.context->owner()->asFocusParticipant());
    this->activateEditControl(this->editControls_.size());
    participant->connectSource(this->fallbackFocus_);
    return true;
  }
  case PressRow::POPUP_HIT:
  {
    ToolboxPopupMenuContext *context = static_cast<ToolboxPopupMenuContext *>(press.context);
    this->pressOnEmptySpace();
    return context->handleMouseDown(point, this);
  }
  case PressRow::CELL_HIT:
  {
    ToolboxCellContext *context = static_cast<ToolboxCellContext *>(press.context);
    this->pressOnEmptySpace();
    return context->handleMouseDown(point, this);
  }
  case PressRow::BUTTON_HIT:
  {
    ToolboxButtonContext *context = static_cast<ToolboxButtonContext *>(press.context);
    this->pressOnEmptySpace();
    return context->handleMouseDown(point, this);
  }
  case PressRow::LINK_HIT:
  {
    ToolboxAttributedTextContext *context = static_cast<ToolboxAttributedTextContext *>(press.context);
    this->pressOnEmptySpace();
    ToolboxLinkHit down;
    loka::app::AttributedString::LinkRun run;
    if (context->prepareLinkHit(point, down) != TOOLBOX_HIT_LINK || !context->queryEligibleRun(down, run))
      return false;
    while (WaitMouseUp())
    {
    }
    Point up;
    GetMouse(&up);
    ResolvedPress again;
    if (!this->pressLedger_.topmostAt(up, *this, again) || again.row.kind != PressRow::LINK_HIT
        || again.context != context || this->pressOwnerFact(again) != PRESS_OWNER_ATTACHED)
      return false;
    ToolboxLinkHit hit;
    if (context->prepareLinkHit(up, hit) != TOOLBOX_HIT_LINK)
      return false;
    loka::app::AttributedString::LinkRun now;
    if (!context->queryEligibleRun(hit, now) || now.first != run.first || now.last != run.last)
      return false;
    return context->writeActivatedLink(run);
  }
  case PressRow::UNIT:
  case PressRow::PRESS_ROW_KIND_COUNT:
    return false;
  }
  return false;
}

/** Render callers append at reach; each lookup walks only this controller's rows. */
void ToolboxScenePlatformController::reachNativeButton(short id)
{
  for (std::size_t i = 0; i < this->buttonControls_.size(); ++i)
    if (this->buttonControls_[i].resourceId == id)
    {
      this->pressLedger_.append(PressRow::NATIVE_BUTTON, i);
      return;
    }
}
void ToolboxScenePlatformController::reachNativeBar(short id)
{
  for (std::size_t i = 0; i < this->scrollBarLedger_.scrollBarControls_.size(); ++i)
    if (this->scrollBarLedger_.scrollBarControls_[i].resourceId == id)
    {
      const ScrollBarControlBinding &row = this->scrollBarLedger_.scrollBarControls_[i];
      if (row.control && (**row.control).contrlVis)
        this->pressLedger_.append(PressRow::NATIVE_BAR, i);
      return;
    }
}
void ToolboxScenePlatformController::reachEditControl(loka::app::scene::NodeContext *context)
{
  std::size_t index = 0;
  if (this->editControls_.find(context, index))
    this->pressLedger_.append(PressRow::EDIT_CONTROL, index);
}
void ToolboxScenePlatformController::reachPopupHit(ToolboxPopupMenuContext *context)
{
  for (std::size_t i = 0; i < this->hitLedger_.popupHits_.size(); ++i)
    if (this->hitLedger_.popupHits_[i].context == context)
    {
      this->hitLedger_.popupHits_.reach(i, this->pressLedger_);
      return;
    }
}
