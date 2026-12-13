#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
DIST_DIR="$ROOT/dist"
README_COPY="$DIST_DIR/readme.md"

cd "$DIST_DIR"
sha256sum -c ITDesktopToolbox.exe.sha256

cp "$ROOT/readme.md" "$README_COPY"
# Inside the deployment ZIP, EXE/INI/README are side by side, not under dist/.
sed -i 's#](dist/#](#g' "$README_COPY"

rm -f ITDesktopToolbox-deploy.zip
zip -q -j ITDesktopToolbox-deploy.zip \
    ITDesktopToolbox.exe network-targets.ini projector-targets.ini readme.md
rm -f "$README_COPY"

unzip -l ITDesktopToolbox-deploy.zip
sha256sum ITDesktopToolbox.exe ITDesktopToolbox-deploy.zip
