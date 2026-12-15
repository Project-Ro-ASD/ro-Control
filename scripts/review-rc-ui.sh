#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
binary="$root/build/ro-control"
runtime=/tmp/ro-control-runtime
platform=wayland
display_args=()

case "${1:-}" in
    '')
        display=${WAYLAND_DISPLAY:-wayland-0}
        if [[ "$display" != /* ]]; then
            display="${XDG_RUNTIME_DIR:?A Wayland desktop session is required}/$display"
        fi
        if [[ ! -S "$display" ]]; then
            echo "Wayland socket unavailable: $display" >&2
            exit 1
        fi
        display_args=(--ro-bind "$display" "$runtime/wayland-0"
                      --setenv WAYLAND_DISPLAY wayland-0)
        ;;
    --offscreen)
        platform=offscreen
        ;;
    *)
        echo "Usage: $0 [--offscreen]" >&2
        exit 2
        ;;
esac

exec bwrap --unshare-all --unshare-user --disable-userns --die-with-parent --new-session \
    --clearenv --ro-bind /usr /usr --ro-bind /etc /etc --ro-bind /sys /sys \
    --symlink usr/bin /bin --symlink usr/sbin /sbin \
    --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
    --proc /proc --dev /dev --tmpfs /tmp \
    --perms 0700 --dir "$runtime" --dir /tmp/review-home \
    --ro-bind "$binary" /tmp/ro-control "${display_args[@]}" \
    --chdir /tmp/review-home --setenv HOME /tmp/review-home \
    --setenv XDG_RUNTIME_DIR "$runtime" --setenv PATH /usr/bin:/usr/sbin \
    --setenv LANG "${LANG:-C.UTF-8}" \
    --setenv DBUS_SYSTEM_BUS_ADDRESS "unix:path=$runtime/no-system" \
    --setenv DBUS_SESSION_BUS_ADDRESS "unix:path=$runtime/no-session" \
    --setenv RO_CONTROL_DISABLE_SYSTEM_FWUPD 1 \
    --setenv QT_QPA_PLATFORM "$platform" --setenv QT_QUICK_BACKEND software \
    --setenv QT_QUICK_CONTROLS_STYLE Basic /tmp/ro-control
