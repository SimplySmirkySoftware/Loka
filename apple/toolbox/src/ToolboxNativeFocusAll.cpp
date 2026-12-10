/** App-owned component walk: once before service and once before each modal. */
bool ToolboxApp::syncNativeFocusAll(NativeFocusMode mode)
{
  Window *front = 0;
  if (!this->group_)
    return false;
  const AppComponentGroup::Components components = this->group_->getComponents();
  for (std::size_t i = 0; i < components.size(); ++i)
  {
    Window *window = components[i]->asWindow();
    ToolboxWindow *toolbox = window ? window->asToolboxWindow() : 0;
    ToolboxScenePlatformController *controller = toolbox ? toolbox->scenePlatformController() : 0;
    if (controller
        && ToolboxInputDoor::syncNativeFocus(*controller,
                                             mode == NATIVE_FOCUS_NORMAL ? NATIVE_FOCUS_RELEASE_OUTGOING : mode))
      front = window;
  }
  if (front)
  {
    const AppComponentGroup::Components current = this->group_->getComponents();
    for (std::size_t i = 0; i < current.size(); ++i)
    {
      Window *window = current[i]->asWindow();
      if (window != front)
        continue;
      ToolboxWindow *toolbox = window->asToolboxWindow();
      ToolboxScenePlatformController *controller = toolbox ? toolbox->scenePlatformController() : 0;
      return controller && ToolboxInputDoor::syncNativeFocus(*controller, NATIVE_FOCUS_NORMAL);
    }
  }
  return false;
}
