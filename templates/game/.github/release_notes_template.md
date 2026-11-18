<!--
The body of every GitHub release, with {{TAG}} substituted by .github/workflows/release.yml.
-->
## @@TITLE@@ Remastered {{TAG}}

A Windows port of the J2ME game *@@TITLE@@* (@@BUILD@@), the original game's own code translated
to native C++, with widescreen, smooth frame rates, keyboard and gamepad.

### Getting it running

1. Download `@@SHORT@@Remastered-{{TAG}}-win64.zip` below and unzip it anywhere.
2. Run **@@SHORT@@.exe**.
3. Point it at your own copy of `@@JAR@@`, or put the `.jar` next to `@@SHORT@@.exe` before
   starting it.
4. Press **Play**.

Installed copies update themselves: the launcher offers each new release.

### This download does not include the game

It cannot: the game belongs to its rights holders. You supply your own copy.

### Notes

- Windows 64-bit. No installer and no Visual C++ redistributable: unzip and run.
- Your JAR is copied into `game\` beside the launcher. Settings and saves live in
  `%LOCALAPPDATA%\@@SHORT@@`.
- No complete playthrough has been recorded yet; please report anything that goes wrong.

*@@TITLE@@* belongs to its rights holders. This project is not affiliated with or endorsed by them.
