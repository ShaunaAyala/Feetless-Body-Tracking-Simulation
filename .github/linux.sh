#!/bin/bash
set -Eeuo pipefail
trap 'echo "::error title=linux.sh::line $LINENO: $BASH_COMMAND"' ERR
version=$(sed -n 's/^	VERSION \([0-9.]*\)$/\1/p' CMakeLists.txt)
file=shauna_fbt_simulation-linux.zip

assets=$(gh release view "v$version" --repo "$GITHUB_REPOSITORY" --json assets --jq '.assets[].name') || exit 0
if grep -qx "$file" <<< "$assets"; then
	exit 0
fi
chmod +x shauna_fbt_simulation/bin/linux64/shauna_fbt_simulation_*
zip -qr "$file" shauna_fbt_simulation
if ! answer=$(gh release upload "v$version" "$file" --repo "$GITHUB_REPOSITORY" 2>&1); then
	echo "::error title=gh::$answer"
	exit 1
fi
