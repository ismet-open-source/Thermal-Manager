#!/usr/bin/env bash
set -euo pipefail
BIN="${1:-thermal-manager-linux}"
sha256sum "$BIN" > "${BIN}.sha256"
gpg --detach-sign --armor "$BIN"
echo "[OK] Created ${BIN}.sha256 and ${BIN}.asc"
