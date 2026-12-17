# Loka Tutorial

This example is meant to be explained step by step on video or followed in the
editor.

## Flow

Start with `DoItYourselfNode` in `src/MyAppConfig.hpp`.

When you want to check an answer, switch the active typedef to one of:

- `Step1Node`: a minimal `Hello, Loka`
- `Step2Node`: increment button and counter state
- `Step3Node`: conditional content with `Show(condition) << ...`
- `Step4Node`: a growing list built with `Keyed` + `For`, with a declared capacity of 100
- `Step5Node`: the same list inside a `ScrollView`, so you can reach all 100 rows
- `Step6Node`: the buttons and count in a `Toolbar` band above the list

## Suggested walkthrough

1. Build and run `LokaTutorial`.
2. Edit `src/DoItYourselfNode.hpp` to recreate the steps yourself.
3. Uncomment a `StepNNode` typedef in `src/MyAppConfig.hpp` when you want to compare.

## Web preview

Install the [Web preview extension](https://github.com/SimplySmirkySoftware/loka-vscode#install-into-a-workspace) and run **Loka: Configure**. Choose **Tutorial** with
**Loka: Select Example**, then run **Loka: Build** and **Loka: Open Preview**.
Edit `src/DoItYourselfNode.hpp`, save, and run **Loka: Build** again; the preview
reloads after a successful build. Switching the `TutorialNode` typedef in
`src/MyAppConfig.hpp` to a step works the same way.

Each of the six steps also has its own preview. Open a step header such as
`src/Step2Node.hpp` and run **Loka: Preview This File** to see that step
without changing the active typedef.

`EditText` and other refused nodes do not appear on Web; see the
[Web rail design](../../docs/WebRailDesign.md) for the supported projection.

## Step 4: a list with a capacity

Each Add changes the count. `Keyed` retires the old generation first, then
`For(...).window(0, count)` builds the numbered rows for the new generation.
The reservation and Add guard share one capacity constant: 100. At capacity,
Add is disabled and the summary reads `Items: 100 (full)`. Both the summary
and enabled state derive from one immediate `BindingToken` watch declared in
`declareBindings`.
Show/Hide hides and restores the summary and list together.

This builds every row; it is not a lazy list. Rows eventually extend below the
window. Scrolling is a later step. The `increment-summary-toggle` scenario still
adds twice, hides and restores the content, and ends at `Items: 2`.

## Step 5: reach every row with ScrollView

Wrap Step 4's list in `ScrollView`. The outer `VStack` gives it the remaining
height, so the list scrolls inside the window while the buttons stay in place.
Add still stops at 100, and Show/Hide hides and restores the summary and the
scrollable list together. Each step repeats the list code so you can follow
it on its own.

The Boundary owns a viewport fact and passes it to `ScrollView`; the platform
writes the visible area and scroll position into it. No extra watch is needed.

## Step 6: a toolbar band

Move Add, the count and Show/Hide into a `Toolbar` band above Step 5's list.
The label takes the remaining width and centres its text. The count stays
visible when the map is hidden: `Show` now wraps only the `ScrollView`.
The list still stops at 100 and scrolls to every row. See
[Programming Guide §14: Toolbar](../../docs/ProgrammingGuide.en.md#toolbar).

## Targets

- Web: `LokaTutorialWeb`
- macOS: `LokaTutorialMacOS`
- Win32: `LokaTutorialWin32`
- Retro68 68K: `LokaTutorial68K`
- Retro68 PPC: `LokaTutorialPPC`
