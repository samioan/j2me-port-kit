# Provenance

The J2ME game *@@TITLE@@* and its original code, data and artwork belong to their respective rights
holders (@@VENDOR@@ and others). This is an independent reverse-engineering and porting project,
not an official release. No rights to the original game or recovered source are granted here.

The player's @@JAR@@ is kept in roms/ for the reference workflow. JARs, extracted assets,
screenshots and analysis output are ignored by git. The decompiled and renamed reference Java and
its translation are tracked; recovered code retains its original ownership.

The extraction and decompilation tools, symbol renamer, Java-to-C++ translator, runtime, Win32 host
and launcher come from j2me-port-kit (the kit/ submodule). Vineflower is Apache-2.0 software;
MIDP/CLDC/Nokia stub binaries retain their respective owners' terms.

The launcher's banner and icon (@@ID@@/port/launcher/assets) contain nothing from the game or its
publishers.

The native package contains the launcher, the game executable, its checker, a readme and this
notice only. Players' game data stays separate: the launcher copies the player's own JAR into the
install at run time, and updates never replace it.
