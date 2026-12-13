// Included inside the vehicle namespace to exercise the same attachment and input doors.
const UInt16 privilegeBody[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'x'};

bool scrapEquals(const char *bytes, long size)
{
  Handle data = NewHandle(0);
  SInt32 offset = 0;
  const bool matches = data && TXNConvertToPublicScrap() == noErr && GetScrap(data, 'TEXT', &offset) == size
                       && GetHandleSize(data) == size && *data && !std::memcmp(*data, bytes, size);
  if (data)
    DisposeHandle(data);
  return matches;
}

void copyRange(ViewCheck &check, Controller &controller, TXNObject object)
{
  // Prime both MLTE's private scrap and the exported TEXT flavor with different bytes.
  check.value("prime selection", TXNSetSelection(object, 0, 1), noErr);
  check.value("prime Copy", ToolboxInputDoor::editCommand(controller, EDIT_COPY), true);
  check.value("prime TEXT is 0", scrapEquals("0", 1), true);
  check.value("select 345", TXNSetSelection(object, 3, 6), noErr);
  check.value("Copy handled", ToolboxInputDoor::editCommand(controller, EDIT_COPY), true);
  check.value("TEXT is 345", scrapEquals("345", 3), true);
}

void privilegeValue(ViewCheck &check, TXNObject object, bool ro)
{
  TXNControlTag tag = kTXNIOPrivilegesTag;
  TXNControlData data;
  data.uValue = ~0UL;
  check.value("read privileges", TXNGetTXNObjectControls(object, 1, &tag, &data), noErr);
  check.value("effective privilege", data.uValue, ro ? kTXNReadOnly : kTXNReadWrite);
}

void protectedInput(ViewCheck &check,
                    Controller &controller,
                    ToolboxDocumentViewContext &view,
                    TXNObject object,
                    bool routed,
                    bool nativeCommands)
{
  unsigned unhandled = 0;
  for (unsigned i = 0; i < (nativeCommands ? 6u : 4u); ++i)
  {
    static const char *const names[] = {"key", "Cut", "Paste", "Undo", "Clear", "Redo"};
    bool handled;
    switch (i)
    {
    case 0:
      handled = offer(controller, 'z', 6);
      break;
    case 1:
      handled = ToolboxInputDoor::editCommand(controller, EDIT_CUT);
      break;
    case 2:
      handled = ToolboxInputDoor::editCommand(controller, EDIT_PASTE);
      break;
    case 3:
      handled = ToolboxInputDoor::editCommand(controller, EDIT_UNDO);
      break;
    case 4:
      handled = view.editNative(TOOLBOX_DOCUMENT_CLEAR);
      break;
    default:
      handled = view.editNative(TOOLBOX_DOCUMENT_REDO);
      break;
    }
    if (!handled)
      ++unhandled;
    check.value(names[i], handled, routed || i >= 4);
    check.value(names[i], nativeBody(object, privilegeBody, 11), true);
  }
  check.value("vehicle unhandled deliveries", unhandled, routed ? 0 : 4);
}

void replaceRange(ViewCheck &check, Controller &controller, TXNObject object)
{
  const UInt16 changed[] = {'0', '1', 'z', '5', '6', '7', '8', '9', 'x'};
  check.value("key handled", offer(controller, 'z', 6), true);
  check.value("exact body 01z56789x", nativeBody(object, changed, 9), true);
}

enum PrivilegeCase
{
  RECOVER_RO,
  RECOVER_RW,
  PERSIST_RO,
  PERSIST_RW,
  RW_CLEAR,
  RW_REDO,
  REFUSE_SWITCH,
  ROUND_TRIP,
  REFUSE_REPLACEMENT
};

void privilegeTrial(
    PrivilegeCase trial, ToolboxWindow &native, Controller &controller, WindowAdmissionTestApp &app, ViewRoot &root)
{
  const TextReplacement seed = replacement("0123456789", 10);
  TextStoreRow *previous = controller.fresh;
  ViewCheck setup("privilege fixture has a fresh digit store, range and redo");
  setup.value("post", root.text.replace(seed), POST_ACCEPTED);
  app.reconcileAtCompletion();
  app.admitAndApplyWindows();
  TextStoreRow *row = controller.fresh;
  if (!row || row == previous || root.text.replaceReply()->get().kind() != Reply<TextReplacement>::GRANTED)
  {
    setup.value("fresh store granted", false, true).finish();
    return;
  }
  TextDocumentEditorNode editor((TextDocumentEditorProps(root.text)));
  ToolboxDocumentViewContext *view = installView(controller, *native.scene(), editor);
  if (!view || !controller.applyNativeFocus(*view))
  {
    setup.value("RW focus", false, true).finish();
    return;
  }
  TXNObject object = TextStoreAccess::object(*row);
  setup.value("prime range", TXNSetSelection(object, 0, 1), noErr);
  setup.value("prime Copy", ToolboxInputDoor::editCommand(controller, EDIT_COPY), true);
  setup.value("prime TEXT is 0", scrapEquals("0", 1), true);
  setup.value("end", TXNSetSelection(object, 10, 10), noErr);
  setup.value("x", offer(controller, 'x', 7), true);
  setup.value("start", TXNSetSelection(object, 0, 0), noErr);
  setup.value("y", offer(controller, 'y', 16), true);
  setup.value("undo y", ToolboxInputDoor::editCommand(controller, EDIT_UNDO), true);
  setup.value("range", TXNSetSelection(object, 2, 5), noErr);
  TXNActionKey action;
  setup.value("redo available", TXNCanRedo(object, &action), true);
  setup.value("undo available", TXNCanUndo(object, &action), true);
  setup.value("seed plus x", nativeBody(object, privilegeBody, 11), true);
  if (!setup.finish())
    return;

  if (trial == REFUSE_REPLACEMENT)
  {
    ViewCheck rollback("refused fresh preparation retires fresh and preserves usable RW old");
    rollback.value("retired before", controller.hasRetiredTextStores(), false);
    view_probe::refusal = view_probe::PRIVILEGES;
    view_probe::injections = 0;
    rollback.value("post", root.text.replace(seed), POST_ACCEPTED);
    app.reconcileAtCompletion();
    view_probe::refusal = view_probe::ACCEPT;
    rollback.value("injections", view_probe::injections, 1);
    rollback.value("reply", root.text.replaceReply()->get().kind(), Reply<TextReplacement>::REFUSED);
    rollback.value("retired after", controller.hasRetiredTextStores(), true);
    rollback.value("old claim", view->hasNativeHandle() && controller.fresh == row, true);
    rollback.value("old in window", atWindow(object, native.window(), true), true);
    copyRange(rollback, controller, object);
    rollback.value("range", TXNSetSelection(object, 2, 5), noErr);
    replaceRange(rollback, controller, object);
    rollback.finish();
    return;
  }
  const TextViewPresentation readOnly(loka::app::TextStyle(), 0, true, true);
  if (trial == REFUSE_SWITCH || trial == ROUND_TRIP)
  {
    editor.props.presentation(readOnly);
    view_probe::injections = 0;
    view_probe::refusal = trial == REFUSE_SWITCH ? view_probe::PRIVILEGES : view_probe::ACCEPT;
    view->onPropsApplied();
    view_probe::refusal = view_probe::ACCEPT;
    if (trial == REFUSE_SWITCH)
    {
      ViewCheck refused("refused RW to RO keeps effective RW, retires focused row and protects body");
      refused.value("injections", view_probe::injections, 1);
      privilegeValue(refused, object, false);
      refused.value("edit row", TextStoreAccess::editRow(controller, *view), false);
      protectedInput(refused, controller, *view, object, false, true);
      refused.finish();
      ViewCheck recover("placement changes effective RW to requested RO after refusal");
      TextStoreAccess::render(controller, *view);
      recover.value("edit row", TextStoreAccess::editRow(controller, *view), true);
      privilegeValue(recover, object, true);
      recover.value("focus", controller.applyNativeFocus(*view), true);
      protectedInput(recover, controller, *view, object, true, true);
      recover.finish();
    }
    else
    {
      ViewCheck round("RO then RW round trip retains row and changes effective key privilege");
      privilegeValue(round, object, true);
      round.value("RO row", TextStoreAccess::editRow(controller, *view), true);
      round.value("RO key handled", offer(controller, 'z', 6), true);
      round.value("RO body", nativeBody(object, privilegeBody, 11), true);
      editor.props.presentation(TextViewPresentation());
      view->onPropsApplied();
      privilegeValue(round, object, false);
      round.value("RW row", TextStoreAccess::editRow(controller, *view), true);
      replaceRange(round, controller, object);
      round.finish();
    }
    return;
  }

  // The setup editor is gone. The measured editor has never had a presentation.
  editor.setContext(0);
  native.flushInvalidate();
  const bool ro = trial == RECOVER_RO || trial == PERSIST_RO;
  TextDocumentEditorNode target(TextDocumentEditorProps(root.text)
                                    .attachment(root.attachment)
                                    .presentation(ro ? readOnly : TextViewPresentation()));
  {
    loka::core::StateTrackerGuard guard(root.tracker());
    root.attachment.set(TextViewAttachment());
  }
  const ItemCount count = TXNGetChangeCount(object);
  const bool mark = controller.peekTextStore(*row);
  ViewCheck first(ro ? "first RO presentation refused before paint" : "first RW presentation refused before paint");
  first.value("pending damage before", native.hasPendingFullInvalidate(), false);
  view_probe::refusal = view_probe::ALLOW_FIRST_PRIVILEGE;
  view_probe::injections = 0;
  view = attachView(controller, *native.scene(), target);
  view_probe::refusal = view_probe::ACCEPT;
  first.value("injections", view_probe::injections, 1);
  if (!view || !view->hasNativeHandle())
  {
    first.value("linked view", false, true).finish();
    return;
  }
  first.value("edit row", TextStoreAccess::editRow(controller, *view), false);
  const bool pending = native.hasPendingFullInvalidate();
  privilegeValue(first, object, ro);
  protectedInput(first, controller, *view, object, false, ro);
  TXNOffset start, end;
  TXNGetSelection(object, &start, &end);
  first.value("start", start, 2).value("end", end, 5);
  first.value("change count", TXNGetChangeCount(object), count);
  first.value("mark", controller.peekTextStore(*row), mark);
  first.value("undo", TXNCanUndo(object, &action), true).value("redo", TXNCanRedo(object, &action), true);
  app.reconcileAtCompletion();
  first.value("published attachment", root.attachment.get().value(), TextViewAttachment::VIEW_ATTACHED).finish();

  // Known behavior, measured on Mac OS 9.2.1 J: the direct Clear/Redo door checks the store link and the
  // requested privilege, never the edit row, so it still edits a read-write body whose row was retired.
  // No product path reaches that door today (the routed commands above need the row). Whoever gives Clear
  // or Redo a public route must gate it on the row and add a row that drives that route with a retired row;
  // these two rows call the door directly and would stay green.
  if (trial == RW_CLEAR || trial == RW_REDO)
  {
    ViewCheck direct(trial == RW_CLEAR ? "direct native Clear is not gated by the retired RW row"
                                       : "direct native Redo is not gated by the retired RW row");
    direct.value("handled", view->editNative(trial == RW_CLEAR ? TOOLBOX_DOCUMENT_CLEAR : TOOLBOX_DOCUMENT_REDO), true);
    static const UInt16 cleared[] = {'0', '1', '5', '6', '7', '8', '9', 'x'};
    static const UInt16 redone[] = {'y', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'x'};
    direct
        .value("body after the command",
               trial == RW_CLEAR ? nativeBody(object, cleared, 8) : nativeBody(object, redone, 12),
               true)
        .finish();
    return;
  }

  const bool persists = trial == PERSIST_RO || trial == PERSIST_RW;
  ViewCheck damage(ro ? "failed RO presentation schedules placement" : "failed RW presentation schedules placement");
  damage.value("full damage requested", pending, true).finish();
  // The fixture owns a manually installed view outside the Scene tree. Give it the
  // placement for the pending full draw, without manufacturing initial damage.
  if (pending)
    native.flushInvalidate();
  if (persists && pending)
  {
    ViewCheck failed(ro ? "persistent RO refusal protects on placement"
                        : "persistent RW refusal protects on placement");
    view_probe::refusal = view_probe::PRIVILEGES;
    TextStoreAccess::render(controller, *view);
    view_probe::refusal = view_probe::ACCEPT;
    failed.value("injections", view_probe::injections, 2);
    failed.value("edit row", TextStoreAccess::editRow(controller, *view), false);
    protectedInput(failed, controller, *view, object, false, ro);
    failed.finish();
    // A refused placement consumes that paint. Model the next external repaint.
  }
  ViewCheck paint(ro ? "invalidation recovers RO selection and command handling"
                     : "invalidation recovers RW range replacement");
  if (pending)
    TextStoreAccess::render(controller, *view);
  paint.value("edit row", TextStoreAccess::editRow(controller, *view), true);
  privilegeValue(paint, object, ro);
  paint.value("focus", controller.applyNativeFocus(*view), true);
  if (ro)
  {
    copyRange(paint, controller, object);
    paint.value("Select All handled", ToolboxInputDoor::editCommand(controller, EDIT_SELECT_ALL), true);
    TXNGetSelection(object, &start, &end);
    paint.value("start", start, 0).value("end", end, 11);
    protectedInput(paint, controller, *view, object, true, true);
  }
  else
    replaceRange(paint, controller, object);
  paint.finish();
}

void privilegeRows(ToolboxWindow &native, Controller &controller, WindowAdmissionTestApp &app, ViewRoot &root)
{
  for (int trial = RECOVER_RO; trial <= REFUSE_REPLACEMENT; ++trial)
    privilegeTrial(static_cast<PrivilegeCase>(trial), native, controller, app, root);
}
