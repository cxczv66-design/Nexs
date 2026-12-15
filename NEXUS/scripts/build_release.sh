#!/usr/bin/env bash
set -euo pipefail

# NEXUS Native PlayStation 3 Release Pipeline (CFW + PS3HEN Universal NPDRM-FREE PKG)
# Must be executed in an environment where PS3DEV and PSL1GHT are installed.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

echo "=== NEXUS Automated PS3 Release Build ==="

# Probe standard PS3DEV / PSL1GHT installation layouts
if [[ -z "${PS3DEV:-}" && -d "/usr/local/ps3dev" ]]; then
  export PS3DEV="/usr/local/ps3dev"
fi

if [[ -z "${PSL1GHT:-}" ]]; then
  if [[ -n "${PS3DEV:-}" && -f "${PS3DEV}/psl1ght/ppu_rules" ]]; then
    export PSL1GHT="${PS3DEV}/psl1ght"
  elif [[ -n "${PS3DEV:-}" && -f "${PS3DEV}/ppu_rules" ]]; then
    export PSL1GHT="${PS3DEV}"
  elif [[ -d "/usr/local/ps3dev/psl1ght" && -f "/usr/local/ps3dev/psl1ght/ppu_rules" ]]; then
    export PS3DEV="/usr/local/ps3dev"
    export PSL1GHT="${PS3DEV}/psl1ght"
  elif [[ -d "/usr/local/ps3dev" && -f "/usr/local/ps3dev/ppu_rules" ]]; then
    export PS3DEV="/usr/local/ps3dev"
    export PSL1GHT="${PS3DEV}"
  else
    echo "ERROR: PSL1GHT is not set and ppu_rules was not found under /usr/local/ps3dev." >&2
    echo "Install ps3toolchain + PSL1GHT and export PS3DEV/PSL1GHT before running this script." >&2
    exit 1
  fi
fi

if [[ -z "${PS3DEV:-}" ]]; then
  export PS3DEV="${PSL1GHT}"
fi

# Prepend standard toolchain bin directories without duplicating missing folders
for bindir in "${PS3DEV}/bin" "${PS3DEV}/ppu/bin" "${PS3DEV}/spu/bin" "${PSL1GHT}/bin"; do
  if [[ -d "${bindir}" && ":${PATH}:" != *":${bindir}:"* ]]; then
    export PATH="${bindir}:${PATH}"
  fi
done

if [[ -z "${PORTLIBS_PPU:-}" ]]; then
  for pdir in "${PORTLIBS:-}" "${PS3DEV}/portlibs/ppu" "${PSL1GHT}/portlibs/ppu"; do
    if [[ -n "${pdir}" && -d "${pdir}" ]]; then
      export PORTLIBS_PPU="${pdir}"
      break
    fi
  done
fi

if ! command -v ppu-g++ >/dev/null 2>&1; then
  echo "ERROR: ppu-g++ cross-compiler not found on PATH (${PATH}). Cannot build native PS3 ELF/SELF/PKG." >&2
  exit 1
fi

if ! command -v make_self_npdrm >/dev/null 2>&1; then
  echo "ERROR: make_self_npdrm not found on PATH (${PATH}). Cannot sign NPDRM-free EBOOT.BIN." >&2
  exit 1
fi

export NEXUS_PPU_VERSION="$(ppu-g++ --version | head -n1)"
export NEXUS_PORTLIBS="${PORTLIBS_PPU:-none}"

echo "[ENV] PS3DEV=${PS3DEV}"
echo "[ENV] PSL1GHT=${PSL1GHT}"
echo "[ENV] PORTLIBS_PPU=${NEXUS_PORTLIBS}"
echo "[ENV] PPU=${NEXUS_PPU_VERSION}"

cd "${REPO_DIR}"
mkdir -p "${REPO_DIR}/release"

echo "[1/5] Running host C++17 verification suite..."
make clean-host && make test-host

echo "[2/5] Cleaning previous PS3 build..."
make clean

echo "[3/5] Compiling NEXUS.elf, NEXUS.self, EBOOT.BIN, PARAM.SFO, and NEXUS.pkg..."
set -o pipefail
make release 2>&1 | tee "${REPO_DIR}/release/ps3_build.log"

echo "[4/5] Validating generated PS3 release artifacts..."
PYTHON_BIN="$(command -v python3 || command -v python)"
"${PYTHON_BIN}" "${REPO_DIR}/scripts/validate_pkg.py" --dir "${REPO_DIR}/release" --strict --write-report

echo "[5/5] Release artifacts verified in ${REPO_DIR}/release/:"
ls -lh "${REPO_DIR}/release/"
cat "${REPO_DIR}/release/SHA256SUMS.txt"
