#!/bin/bash
# The tools of the engine: ./jo_tools.sh for the menu, ./jo_tools.sh FILE... to convert files.
# The first time, it installs what the tools need in Compiler/.python, nothing outside of the engine.
ROOT="$(cd "$(dirname "$0")" && pwd)"
TOOL="$ROOT/Compiler/COMMON/jo_tools.py"
HOME_PYTHON="$ROOT/Compiler/.python"
NEEDED="import numpy, PIL"
export PYTHONDONTWRITEBYTECODE=1

if "$HOME_PYTHON/bin/python3" -c "$NEEDED" 2>/dev/null; then
    exec "$HOME_PYTHON/bin/python3" "$TOOL" "$@"
fi
if ! command -v python3 >/dev/null; then
    echo "Python 3 is missing."
    if [ "$(uname)" = "Darwin" ]; then
        echo "Type: xcode-select --install"
    else
        echo "Install it with your system, for example: sudo apt install python3 python3-venv"
    fi
    exit 1
fi
if python3 -c "$NEEDED" 2>/dev/null; then
    exec python3 "$TOOL" "$@"
fi
echo "The first time: installing the tools in $HOME_PYTHON..."
if ! python3 -m venv "$HOME_PYTHON"; then
    echo "Type: sudo apt install python3-venv     (or the same package of your system), then try again"
    exit 1
fi
if ! "$HOME_PYTHON/bin/python3" -m pip install --quiet numpy pillow; then
    echo "The installation failed: is this computer connected to the Internet?"
    exit 1
fi
exec "$HOME_PYTHON/bin/python3" "$TOOL" "$@"
