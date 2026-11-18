@@TITLE@@ - desktop port (unofficial)
================================================================

This package contains no game data. You need your own copy of the J2ME game
"@@TITLE@@" (a .jar file).

Which JAR
---------
This port plays @@BUILD@@ (@@JAR@@).
    SHA-256 @@SHA256@@

Other builds with the same resource layout are offered with a warning and are
untested.

Starting
--------
1. Run @@SHORT@@.exe (the launcher).
2. Choose your .jar when it asks -- or put the .jar next to @@SHORT@@.exe before
   starting it. The launcher checks it and keeps a copy in game\, so the
   original can be moved or deleted.
3. Pick a window size or fullscreen, and press Play.

The launcher also updates this folder when a new release is published: an
Update button appears beside the version number. Your JAR (game\), the
launcher's choices (launcher.cfg), settings and saves are never touched.

bin\@@EXE@@.exe is the game itself and can be started directly too (--jar FILE,
or a .jar next to it). Press F1 in the game for the controls.

Files
-----
Settings and saves live in %LOCALAPPDATA%\@@SHORT@@. A settings.ini placed next to
bin\@@EXE@@.exe takes precedence. Run the game with --help for command line options.

bin\@@EXE@@_check.exe is the project's verification tool; it is not needed to
play.
