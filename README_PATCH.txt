All In One Tool by A3V — language patch

Contains only changed source/header files. Extract this ZIP into the existing project root and allow the folder structure to merge/overwrite files.

Language behavior:
- Default language: English (United States), stored as language=en-US in settings.ini.
- Alternative: Bahasa Indonesia, stored as language=id-ID.
- The Settings tab contains the language selector and applies language changes immediately.
- UI labels, combo options, app-authored status/error messages, task names and installer progress messages use the centralized Localization helper.
- The progress tooltip has a minimum width to prevent vertical one-character wrapping.
- Tray icon labels follow the selected language.
- The Windows LoadIconW call uses a wide-character resource identifier to avoid the prior ANSI/Unicode type mismatch.

Validation notes:
- Localization output audit covered 195 UI string literals and representative dynamic task/error messages. No likely Indonesian fragments were detected in English mode, and no untranslated app-owned UI labels were detected in Indonesian mode (brand/technical names and placeholders excluded).
- Syntax-only C++ checks passed for Settings.cpp, TaskManager.cpp, Downloader.cpp, and MediaConverter.cpp.
- Full Windows/MSYS2 build has NOT been run in this environment. PdfConverter.cpp and AppUI.cpp require Windows headers; compile the application on Windows using the project's MSYS2 UCRT64 setup.
