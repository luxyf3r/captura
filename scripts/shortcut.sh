#!/usr/bin/env bash
# Cinnamon keyboard shortcuts for captura.
#   ./scripts/shortcut.sh add Print '<Alt>q'   # assign keys
#   ./scripts/shortcut.sh remove               # remove every captura shortcut
set -euo pipefail

BASE=org.cinnamon.desktop.keybindings
KPATH=/org/cinnamon/desktop/keybindings/custom-keybindings
MEDIA=$BASE.media-keys
BIN="${CAPTURA_BIN:-$HOME/.local/bin/captura}"

command -v gsettings >/dev/null || { echo "gsettings no está: ¿es Cinnamon?"; exit 1; }
gsettings list-keys $BASE >/dev/null 2>&1 || { echo "Esto solo funciona en Cinnamon (Linux Mint)."; exit 1; }

list() { gsettings get $BASE custom-list | tr -d "[]'," ; }
key() { gsettings "$1" $BASE.custom-keybinding:$KPATH/$2/ "${@:3}"; }
to_gvariant() { local out="" k; for k in "$@"; do out+="${out:+, }'$k'"; done; echo "[$out]"; }

case "${1:-}" in
add)
    shift
    [ $# -gt 0 ] || { echo "Uso: $0 add <tecla> [tecla...]   ej: $0 add Print '<Alt>q'"; exit 1; }
    # Free the keys if Cinnamon's own screenshot shortcuts hold them.
    for action in screenshot area-screenshot window-screenshot screenshot-clip area-screenshot-clip window-screenshot-clip; do
        cur=$(gsettings get $MEDIA $action)
        for k in "$@"; do
            if [[ "$cur" == *"'$k'"* ]]; then
                gsettings set $MEDIA $action "$(echo "$cur" | sed "s/'$k'//; s/, ,/,/; s/\[, /[/; s/, \]/]/")"
                echo "Liberé $k de la captura de Cinnamon ($action)."
            fi
        done
    done
    entries=$(list)
    for e in $entries; do
        if [ "$(key get "$e" command)" = "'$BIN'" ]; then
            key set "$e" binding "$(to_gvariant "$@")"
            echo "Atajo actualizado: $*"
            exit 0
        fi
    done
    n=0
    while [[ " $entries " == *" custom$n "* ]]; do n=$((n + 1)); done
    id=custom$n
    key set $id name "'Captura'"
    key set $id command "'$BIN'"
    key set $id binding "$(to_gvariant "$@")"
    gsettings set $BASE custom-list "$(to_gvariant $entries $id)"
    echo "Atajo creado: $*"
    ;;
remove)
    keep=()
    for e in $(list); do
        if [ "$(key get "$e" command)" = "'$BIN'" ]; then
            gsettings reset-recursively $BASE.custom-keybinding:$KPATH/$e/
            echo "Atajo de captura quitado ($e)."
        else
            keep+=("$e")
        fi
    done
    gsettings set $BASE custom-list "$(to_gvariant "${keep[@]}")"
    ;;
*)
    echo "Uso: $0 add <tecla> [tecla...] | remove"
    exit 1
    ;;
esac
