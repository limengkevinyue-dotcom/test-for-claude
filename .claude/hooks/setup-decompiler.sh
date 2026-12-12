#!/usr/bin/env bash
set -euo pipefail

if [ "${CLAUDE_CODE_REMOTE:-}" != "true" ]; then
  exit 0
fi

apt-get update -qq
apt-get install -y -qq msitools cabextract radare2

echo "MSI extraction and binary decompilation tools installed."
