#!/bin/bash
set -eu
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
cd "$(dirname "$0")"
echo "Feche os apps de vídeo. O macOS pedirá a senha de administrador."
exec /usr/bin/sudo /usr/bin/python3 -I -B "$PWD/installer.py" restore
