#!/bin/bash
set -euo pipefail
version=$(sed -n 's/^	VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt)
file=shauna_fbt_simulation-linux.zip

assets=$(gh release view "v$version" --repo "$GITHUB_REPOSITORY" --json assets --jq '.assets[].name') || exit 0
if grep -qx "$file" <<< "$assets"; then
	exit 0
fi
chmod +x shauna_fbt_simulation/bin/linux64/shauna_fbt_simulation_*
zip -qr "$file" shauna_fbt_simulation
gh release upload "v$version" "$file" --repo "$GITHUB_REPOSITORY"
