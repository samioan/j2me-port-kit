#!/bin/sh
# castctx.sh <orig class> "<orig javap sig>" <new class> "<new javap sig>"
cd /c/Users/Admin/Desktop/Projects/pop-fs-remastered
J="/c/Program Files/Eclipse Adoptium/jdk-21.0.13.9-hotspot/bin"
T=/tmp/fsref_cls; rm -rf $T; mkdir -p $T
"$J/javac.exe" -nowarn -proc:none -encoding UTF-8 --release 8 -cp "tools/midp-stubs/cldcapi11.jar;tools/midp-stubs/midpapi20.jar;tools/midp-stubs/nokiaui.jar" -d $T fs/src/*.java 2>/dev/null
show() { "$J/javap.exe" -c -p -cp "$1" "$2" | awk -v s="$3" 'index($0,s){f=1} f&&/^$/{exit} f' > /tmp/m.txt; for n in $(grep -n 'i2b\|i2s\|i2c' /tmp/m.txt | cut -d: -f1); do sed -n "$((n-5)),$((n+1))p" /tmp/m.txt | sed 's/^ *[0-9]*: //; s/ *\/\/.*//' | tr '\n' ' ' | sed 's/  */ /g'; echo; done; }
echo "== original"; show fs/extracted "$1" "$2"
echo "== rebuilt"; show $T "$3" "$4"
