# Qt 5.15 Windows plugin changes for a faster Krita start

This is an unofficial fork of qtbase. The branch `fast-start` changes Qt's Windows platform plugin
(`qwindows.dll`) so that Krita 5.3 starts faster on slow PCs. It is not made or supported by the Qt
Project or the Krita team, so please do not report problems with it to them.

The changes to Krita itself are in <https://github.com/takamorita/krita>.

## Base

The branch starts at commit `80ee53e8d957bfbc5f8bb5a9a5f5054fa232f2f3` of the branch `krita/5.15` in
<https://invent.kde.org/szaman/qtbase>. That is the Qt 5.15 that Krita uses, with changes by KDE and
the Krita developers. It is not the same as Qt 5.15 from the Qt Project.

[See the changes](https://github.com/takamorita/qtbase/compare/80ee53e8d957bfbc5f8bb5a9a5f5054fa232f2f3...fast-start).

## Changes

| Commit | Problem | Change |
|---|---|---|
| Cache untransformed glyph metrics | Text layout asked Windows for the size of the same glyphs again and again | Remember the size of each glyph |
| Do not load all fonts for a known family | Every installed font was loaded when a font was found but, for example, its weight did not match | Load them only when the font family is unknown |
| Skip events from hidden windows | Accessibility events were sent while the main window was still being built | Do not send events for windows that are not shown yet |
| Compile the font database into the plugin | The font code comes from a separate static library | Build it into the plugin, so that only `qwindows.dll` has to be replaced |

## Result

Together, these changes saved about 1.25 s of Krita's start-up time on an HP Elite x2 1012 G1 tablet
(Core m7-6Y75, SATA SSD, Windows 10, Krita 5.3.5). Only this one PC was measured. Other Qt programs
were not tested.

Touch and keyboard input work. Pen input was not tested, because no pen was available. For
accessibility, a UI Automation test client received the focus events of buttons, fields and list items,
but no real screen reader was used.

## Build

Run the workflow **Build qwindows.dll** from the Actions tab, or use the same script on a Windows PC
with Git, Python 3.13 and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) 20251118
(`ucrt-x86_64`):

```powershell
.github\build-qwindows.ps1 -Step deps  -WorkDir ..\qwindows-build -LlvmMingw ..\llvm-mingw
.github\build-qwindows.ps1 -Step build -WorkDir ..\qwindows-build -LlvmMingw ..\llvm-mingw
```

The result is `..\qwindows-build\dist\qwindows.dll`. The script downloads the prebuilt Qt that the Krita developers
publish. KDE only serves the latest one, so the build may stop working when they update it.

To use the file, close Krita, keep a copy of `bin\platforms\qwindows.dll` in Krita's folder, and
replace it. It only fits Krita 5.3.5 for 64-bit Windows.

## License

The license is that of Qt. See the `LICENSE` files in the root folder.
