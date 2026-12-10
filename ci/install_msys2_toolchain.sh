#!/usr/bin/env bash
set -euo pipefail

readonly LOCK_FILE="$(pwd)/ci/msys2-toolchain.lock"
readonly PACKAGE_REPOSITORY="https://repo.msys2.org/mingw/ucrt64"
readonly PACKAGE_FILE_PATTERN='^[A-Za-z0-9._+-]+\.pkg\.tar\.zst$'
readonly SHA256_PATTERN='^[0-9a-f]{64}$'
readonly TOOLCHAIN_PACKAGE_PREFIX="mingw-w64-ucrt-x86_64-"

downloadDir="$(mktemp -d)"
trap 'rm -rf "$downloadDir"' EXIT

packageFiles=()
while read -r checksum fileName extra; do
  [[ -z "$checksum" || "$checksum" == \#* ]] && continue
  if [[ ! "$checksum" =~ $SHA256_PATTERN || ! "$fileName" =~ $PACKAGE_FILE_PATTERN || -n "${extra:-}" ]]; then
    echo "::error::Malformed line in ci/msys2-toolchain.lock: $checksum $fileName"
    exit 1
  fi
  curl --fail --silent --show-error --location --proto '=https' --tlsv1.2 \
       --retry 3 --output "$downloadDir/$fileName" "$PACKAGE_REPOSITORY/$fileName"
  packageFiles+=("$fileName")
done < "$LOCK_FILE"

if [[ ${#packageFiles[@]} -eq 0 ]]; then
  echo "::error::ci/msys2-toolchain.lock lists no packages"
  exit 1
fi

cd "$downloadDir"
grep -v '^#' "$LOCK_FILE" | grep -v '^[[:space:]]*$' | sha256sum --check --strict

pacman -U --noconfirm "${packageFiles[@]}"

expectedPackages="$(for fileName in "${packageFiles[@]}"; do pacman -Qp "$fileName"; done | sort)"
installedPackages="$(pacman -Q | grep "^$TOOLCHAIN_PACKAGE_PREFIX" | sort)"
if [[ "$expectedPackages" != "$installedPackages" ]]; then
  echo "::error::Installed toolchain packages differ from ci/msys2-toolchain.lock"
  diff <(echo "$expectedPackages") <(echo "$installedPackages") || true
  exit 1
fi

echo "Installed ${#packageFiles[@]} pinned toolchain packages."
