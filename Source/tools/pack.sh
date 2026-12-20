#!/bin/bash
set -eu
export NSISDIR="$B/makensis/3.13/share/nsis"
cp "$B/flutter/bin/cache/pkg/sky_engine/LICENSE" build/app/LICENSE.flutter.txt
"$B/makensis/3.13/bin/makensis" -V2 -INPUTCHARSET UTF8 tools/setup.nsi
ls -lh dist/
