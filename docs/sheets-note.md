These dialogs that slide out of the window were called **sheets**. They come from macOS (then Mac OS X), not from OS/2. I found no evidence that OS/2 had anything like it. I suspect you mixed up the two systems.

**What a sheet is**

Apple defines a sheet as a dialog that is bound to a specific window. That way you never lose track of which window a dialog belongs to. When opening and closing, it seemed to slide out of the title bar.

A sheet is **document-modal**: while it is open, only this window is blocked. An application-modal dialog, by contrast, locks the whole application. While a sheet was open, you could keep working with other documents or programs.

**Interesting detail for developers**

Because sheets lock only their own window, the Cocoa calls that show them return at once. A callback method reports when the user closes the sheet. So there is no separate event loop as with classic modal dialogs (`WinProcessDlg` in OS/2, `DialogBox` in Windows): the program does not wait but keeps running event-driven. The programming style is different as a result.

**Timeline**

- **2000/2001:** The Aqua interface was presented at Macworld 2000. It first appeared in a product in July 2000 with iMovie 2, and a year later with Mac OS X 10.0. A Chromium developer writes that during the webcast presenting the Public Beta he immediately recognized how brilliant sheets were.
- **2001:** How quickly this became an expectation is shown by a Mozilla bug report from 2001. The reporter complained that he got an application-modal dialog and expected a window-modal sheet from the title bar instead.
- **2009:** Chromium built "tab-modal" sheets on this principle, which lock only a single tab.
- **From Big Sur (2020):** According to Wikipedia, macOS grays out the window and centers the dialog. The slide-out animation was dropped.

**Relation to OS/2**

With parent and owner, OS/2 could technically show a dialog inside a window, as described in the previous answer. But that was a consequence of the window model, not a designed dialog form with its own appearance, animation and programming model. So sheets do not belong on the list of OS/2 ideas.

I have not checked whether NeXTSTEP had a precursor.