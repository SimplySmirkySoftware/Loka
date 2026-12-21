#ifndef LOKA_TESTS_DOCAPP_CHECKLIST_HPP
#define LOKA_TESTS_DOCAPP_CHECKLIST_HPP

namespace docapp
{
  enum Check
  {
    PARKED_TYPING,
    PLACEHOLDER,
    HIGHLIGHT,
    RESUME,
    RO_PASTE,
    WRITABLE_CUT,
    WRITABLE_PASTE,
    REPLACED,
    FIELD_TAB,
    FIELD_Q,
    Y_FOCUS,
    CLOSED_COPY,
    DOCUMENT_FOCUS,
    READ_ONLY,
    COPY_CONTROL,
    COPY_SELECTION,
    DIALOG_CANCEL,
    JAPANESE,
    RO_JAPANESE,
    SURVIVOR,
    FINISH
  };

  struct Step
  {
    const char *label;
    const char *input;
    const char *x;
    const char *y;
    Check check;
    const char *field;
  };

  // Toolbox traverses back to the sole EditText and selects its contents.
  // Replacement typing witnesses that selection. Focus alone cannot distinguish
  // wraparound from a dropped Tab, or identify the native traversal path.
  const Step closed[] = {{"parked-replace", "In X press Cmd-R", "NEW", "Y", REPLACED, ""},
                         {"parked-typing", "Click X placeholder and type abc", "NEW", "Y", PARKED_TYPING, ""},
                         {"field-tab", "Click X field, type p, press Tab, type s", "NEW", "Y", FIELD_TAB, "s"},
                         {"field-q", "Press Tab then type q without clicking", "NEW", "Y", FIELD_Q, "q"},
                         {"parked-copy", "Press Cmd-C", "NEW", "Y", CLOSED_COPY, "q"},
                         {"placeholder", "Capture the Editor unavailable placeholder", "NEW", "Y", PLACEHOLDER, "q"},
                         {"quit", "Quit with Cmd-Q", "NEW", "Y", FINISH, "q"}};

  const Step open[] = {
      {"x-a", "Click after X in the X document and type a", "Xa", "Y", DOCUMENT_FOCUS, ""},
      {"y-b", "Activate Y, click after Y and type b", "Xa", "Yb", Y_FOCUS, ""},
      {"x-c", "Activate X, click after Xa and type c", "Xac", "Yb", DOCUMENT_FOCUS, ""},
      {"field-q", "Click X's one-line field above the document, type q", "Xac", "Yb", FIELD_Q, "q"},
      {"x-d", "Click after Xac in the document and type d", "Xacd", "Yb", DOCUMENT_FOCUS, "q"},
      {"doc-tab", "Press Tab", "Xacd\t", "Yb", DOCUMENT_FOCUS, "q"},
      {"doc-shift-tab", "Press Shift-Tab", "Xacd\t\t", "Yb", DOCUMENT_FOCUS, "q"},
      {"field-tab", "Click after q in the field, press Tab, type t", "Xacd\t\t", "Yb", FIELD_TAB, "t"},
      {"read-only", "Click X document, press Cmd-L, type r", "Xacd\t\t", "Yb", READ_ONLY, "t"},
      {"copy-control", "Cmd-A, Left, Shift-Right, Cmd-C; Finder and back", "Xacd\t\t", "Yb", COPY_CONTROL, "t"},
      {"ro-copy", "Press Cmd-A, Cmd-C; visit Finder and return", "Xacd\t\t", "Yb", COPY_SELECTION, "t"},
      {"ro-cut", "Press Cmd-X", "Xacd\t\t", "Yb", READ_ONLY, "t"},
      {"ro-paste", "Press Right to collapse selection, then Cmd-V", "Xacd\t\t", "Yb", RO_PASTE, "t"},
      // Textension folds typing that continues at the same place into one undo action, even across clicks and
      // privilege switches (measured: e typed at the end undid back to X). Typing at the start begins a new action.
      {"write-e", "Press Cmd-L, click before X and type e", "eXacd\t\t", "Yb", DOCUMENT_FOCUS, "t"},
      {"undo", "Press Cmd-Z", "Xacd\t\t", "Yb", DOCUMENT_FOCUS, "t"},
      {"writable-cut", "Press Cmd-A, Cmd-X; visit Finder and return", "", "Yb", WRITABLE_CUT, "t"},
      {"writable-paste", "Press Cmd-V", "Xacd\t\t", "Yb", WRITABLE_PASTE, "t"},
      {"attached-replace", "Press Cmd-A then Cmd-R", "NEW", "Yb", REPLACED, "t"},
      {"highlight", "Capture X and inspect the highlight", "NEW", "Yb", HIGHLIGHT, "t"},
      {"fresh-typing", "Type k without clicking", "NEWk", "Yb", DOCUMENT_FOCUS, "t"},
      {"typing-after-finder", "Switch to Finder, return to X, type f", "NEWkf", "Yb", RESUME, "t"},
      {"modal", "Cmd-M, type z in dialog, click Cancel, type g", "NEWkfg", "Yb", DIALOG_CANCEL, "t"},
      {"ime-rw",
       "Select Kotoeri kana: nihon, Space, choose 日本, Return",
       "NEWkfg\xe6\x97\xa5\xe6\x9c\xac",
       "Yb",
       JAPANESE,
       "t"},
      {"ime-ro",
       "Stay in kana, Cmd-L, nihon, Space, choose 日本, Return",
       "NEWkfg\xe6\x97\xa5\xe6\x9c\xac",
       "Yb",
       RO_JAPANESE,
       "t"},
      {"ime-unlock",
       "Return to Roman input and press Cmd-L",
       "NEWkfg\xe6\x97\xa5\xe6\x9c\xac",
       "Yb",
       DOCUMENT_FOCUS,
       "t"},
      {"survivor", "Close Y, click after the last character of X, type h", 0, 0, SURVIVOR, "t"},
      {"quit", "Quit with Cmd-Q", 0, 0, FINISH, "t"}};
} // namespace docapp
#endif
