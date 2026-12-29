# Sonic Ecco Release Notes

Sonic Ecco is SonicDE's file manager, letting you browse, organize and manage files on your drives, USB sticks and more.

## 26.12.0 (2026-12-29)

- The file manager is called Ecco everywhere you see its name: in the application launcher, menus, settings, messages and handbook, in every language it is translated into. You still start it from a terminal with `dolphin`, and your settings stay as they are.
- Links in the help texts, the handbook and the About window lead to SonicDE's documentation and Ecco's own page, and Report Bug takes you to Ecco's issue tracker.
- Searching no longer needs file indexing: it looks through file names, or contents, directly, so it finds files anywhere you search without a background indexer.
- The information panel and the details shown when hovering over items read each file's details directly, without file indexing. Ratings, tags and comments are still edited in the panel.
- Columns such as image size, duration, artist or rating fill in for every folder, without file indexing.
- Pressing Tab in the terminal panel completes commands and file names again, instead of jumping to another part of the window.
- The terminal panel is see-through and blurred again when your terminal colour scheme uses transparency and blur.
- The handbook describes searching without file indexing, in English and in all 15 languages it is translated into.
- The file manager keeps its messages in SonicDE's usual log files, like the rest of the desktop, so problems are easier to look into.
- Behind the scenes: the automated builds and the Flatpak no longer pull in the file indexer, the search bar's leftover file-indexer filters are gone, and the build no longer warns when the software installer integration is missing or about outdated remote-storage checks.

## 26.08.3 (2026-11-10)

- The terminal panel now uses Sonic Terminal's QML module; it looks and works as before.
- Behind the scenes: the Trash settings page follows the Trash module to its new location.

## 26.08.2 (2026-10-20)

No SonicDE-specific changes in this release; it brings the package up to date with upstream.

## 26.08.0 (2026-09-12)

No SonicDE-specific changes in this release; it brings the package up to date with upstream.

## 26.04.3.2 (2026-08-04)

- The file manager now uses Silver, SonicDE's own style, by default.

## 26.04.3.1 (2026-08-02)

- The Applications entry in the Go menu now shows the SonicDE logo.
- Behind the scenes: restored the code formatting settings and added support for developers' code-navigation tools.
