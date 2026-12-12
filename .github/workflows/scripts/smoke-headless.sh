#!/usr/bin/env bash
set -euo pipefail

binary=$(realpath "${1:-build-debug/cressida}")
test -x "$binary"
log_dir=$(realpath -m "${CRESSIDA_CI_LOG_DIR:-ci-logs/smoke}")
mkdir -p "$log_dir"
test_root=$(mktemp -d)
weston_pid=
cleanup() {
    if [[ -n "$weston_pid" ]]; then
        kill "$weston_pid" 2>/dev/null || true
        wait "$weston_pid" 2>/dev/null || true
    fi
    rm -rf -- "$test_root"
}
trap cleanup EXIT

mkdir -p "$test_root"/{runtime,config,state,cache,data}
chmod 700 "$test_root/runtime"
export XDG_RUNTIME_DIR="$test_root/runtime"
export XDG_CONFIG_HOME="$test_root/config"
export XDG_STATE_HOME="$test_root/state"
export XDG_CACHE_HOME="$test_root/cache"
export XDG_DATA_HOME="$test_root/data"
export DBUS_SESSION_BUS_ADDRESS=unix:path=/cressida-ci-no-session-bus
export WAYLAND_DISPLAY=cressida-ci
export LIBGL_ALWAYS_SOFTWARE=1
if [[ -n "${CRESSIDA_CI_EGL_VENDOR:-}" ]]; then
    export __EGL_VENDOR_LIBRARY_FILENAMES="$CRESSIDA_CI_EGL_VENDOR"
    export LIBGL_DRIVERS_PATH="$CRESSIDA_CI_MESA_DRIVERS"
fi
unset LD_PRELOAD CRESSIDA_ASSETS_DIR DISCORD_CPP_ASSETS_DIR

weston --backend=headless --renderer=gl --no-config --width=1600 --height=1000 \
    --idle-time=0 --socket="$WAYLAND_DISPLAY" --log="$log_dir/weston.log" \
    > "$log_dir/weston-output.log" 2>&1 &
weston_pid=$!
for ((attempt = 0; attempt < 100; ++attempt)); do
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
    if ! kill -0 "$weston_pid" 2>/dev/null; then
        cat "$log_dir/weston-output.log" "$log_dir/weston.log" >&2
        exit 1
    fi
    sleep 0.05
done
test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"

# A private two-word fixture exercises real suggestions without host dictionaries.
mkdir -p "$XDG_DATA_HOME/hunspell"
printf 'SET UTF-8\nTRY abcdefghijklmnopqrstuvwxyz\n' > "$XDG_DATA_HOME/hunspell/zz_Cressida.aff"
printf '2\nhello\nworld\n' > "$XDG_DATA_HOME/hunspell/zz_Cressida.dic"

for view in updates-cycle updates-cycle-light updates-cycle-narrow polls-cycle polls-cycle-light polls-cycle-narrow startup-transition startup-transition-light startup-transition-narrow startup-cycle startup-cycle-light startup-cycle-narrow startup-loading startup-loading-light login-cycle login-cycle-light login-cycle-narrow login-qr login-qr-light login-themed login-themed-light login-themed-system-light login-themed-restoring login-themed-connecting login-themed-token ime-cycle ime-cycle-light ime-cycle-narrow voice-cycle voice-cycle-light voice-cycle-narrow inbox-cycle inbox-cycle-light inbox-cycle-narrow search-cycle search-cycle-light search-cycle-narrow outgoing-cycle outgoing-cycle-light chat-preload-cycle connection-cycle history-cycle dm-home-cycle dm-home-cycle-light dm-profile-cycle dm-profile-cycle-light profile-card-cycle cosmetics-cycle cosmetics-cycle-light cosmetics-cycle-hover cosmetics-cycle-hover-light \
    new-member-cycle new-member-cycle-light new-member-cycle-narrow \
    user-preferences-cycle forum-cycle forum-cycle-light sound-cycle sound-cycle-light sound-cycle-narrow video-cycle \
    blocked-cycle blocked-cycle-light blocked-cycle-narrow deleted-cycle message-pin message-pin-light reduced-motion-cycle reduced-motion-cycle-light markdown-cycle markdown-cycle-light syntax-terminal syntax-terminal-light autocomplete-cycle settings-font-cycle themes-cycle sticker-cycle \
    expression-cycle expression-cycle-light expression-cycle-narrow permissions-cycle permissions-cycle-light permissions-cycle-narrow server-access-cycle server-access-cycle-light server-access-cycle-narrow server-menu-cycle folder-menu-cycle folder-animation folder-animation-light rail-drag rail-drag-light typing-cycle typing-cycle-light reply-cycle reply-cycle-light floating-cycle floating-cycle-light decorations-cycle decorations-cycle-light channel-menu-cycle reaction-spacing embed-components chat-links-cycle chat-links-cycle-light \
    chat-links-light chat-links-narrow embed-cycle embed-cycle-light embed-cycle-narrow categories animation-cycle gif-cycle attachment-cycle \
    autocomplete-tokens autocomplete-tokens-light slash-commands-cycle slash-commands-cycle-light slash-commands-cycle-narrow reply-grouping reply-grouping-light reply-grouping-compact \
    bot-messages-cycle bot-messages-cycle-light bot-messages-cycle-narrow \
    sharing-cycle sharing-cycle-light sharing-cycle-narrow rpc-cycle rpc-cycle-light rpc-cycle-narrow unread-badge-cycle unread-badge-cycle-light server-hover-cycle sidebar-activity-cycle sidebar-activity-cycle-light sidebar-activity-cycle-narrow \
    timestamps-cycle timestamps-cycle-light timestamps-cycle-narrow forward-cycle forward-cycle-light forward-cycle-narrow reaction-browser-cycle reaction-browser-cycle-light reaction-browser-cycle-narrow composer-edit-cycle composer-edit-cycle-spelling composer-edit-cycle-light composer-edit-cycle-narrow composer-preview composer-preview-light composer-preview-narrow \
    voice-messages-cycle voice-messages-cycle-light voice-messages-cycle-narrow \
    inline-edit-cycle inline-edit-cycle-light inline-edit-cycle-narrow \
    media-gallery-cycle media-gallery-cycle-light image-menu-cycle image-menu-cycle-light tray-cycle \
    tray-startup-host tray-startup-missing tray-startup-open tray-startup-notification tray-startup-host-loss \
    window-controls-cycle window-controls-cycle-light server-settings-cycle server-settings-narrow server-settings-role-light; do
    echo "Offline UI replay: $view"
    launch_flags=(--smoke-test)
    if [[ "$view" == tray-* ]]; then
        launch_flags+=(--start-minimized)
    fi
    CRESSIDA_DEMO_VIEW="$view" timeout 45 "$binary" "${launch_flags[@]}" > "$log_dir/$view.log" 2>&1 || {
        cat "$log_dir/$view.log" >&2
        exit 1
    }
done
if [[ -n "$(find "$XDG_STATE_HOME" "$XDG_CONFIG_HOME" -type f -print -quit)" ]]; then
    echo 'Offline UI replays unexpectedly wrote account/configuration state.' >&2
    exit 1
fi
