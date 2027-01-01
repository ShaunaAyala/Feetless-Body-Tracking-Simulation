#!/bin/bash
set -euo pipefail
version=$1
grep -qx "	VERSION $version" CMakeLists.txt

mkdir files
cp packages/FBT-Simulation-Setup/FBT-Simulation-Setup.exe files/
for name in linux windows; do
	bash .github/folder.sh "packages/shauna_fbt_simulation-$name" "ready/$name"
	(cd "ready/$name" && zip -qr "../../files/shauna_fbt_simulation-$name.zip" shauna_fbt_simulation)
done
(cd files && sha256sum -- * > ../SHA256SUMS.txt)
mv SHA256SUMS.txt files/

{
	cat .github/release.md
	printf '\n## SHA-256\n\n| File | SHA-256 |\n|---|---|\n'
	while read -r sum file; do
		printf '| `%s` | `%s` |\n' "$file" "$sum"
	done < files/SHA256SUMS.txt
	setup=$(cut -d ' ' -f 1 <(grep 'FBT-Simulation-Setup\.exe$' files/SHA256SUMS.txt))
	printf '\n[VirusTotal: FBT-Simulation-Setup.exe](https://www.virustotal.com/gui/file/%s)\n' "$setup"
} > notes.md
