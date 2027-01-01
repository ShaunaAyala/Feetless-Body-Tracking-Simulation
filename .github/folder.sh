#!/bin/bash
set -euo pipefail
manifest=$(find "$1" -name driver.vrdrivermanifest -print -quit)
test -n "$manifest"
mkdir -p "$2"
mv "$(dirname "$manifest")" "$2/shauna_fbt_simulation"
if [ -d "$2/shauna_fbt_simulation/bin/linux64" ]; then
	chmod +x "$2"/shauna_fbt_simulation/bin/linux64/shauna_fbt_simulation_*
fi
