# Starts the window manager of a window test, and waits until it answers: before that,
# windows cannot be activated. Leaves its process in $wm.
# On a busy computer it sometimes ends as soon as it starts, so it gets more than one try.

wm_said=$(mktemp)
openbox >"$wm_said" 2>&1 &
wm=$!
waited=0
until xprop -root _NET_SUPPORTED 2>/dev/null | grep -q _NET_ACTIVE_WINDOW; do
  waited=$((waited + 1))
  if [ "$waited" -ge 200 ]; then
    echo "the window manager did not start:" >&2
    cat "$wm_said" >&2
    exit 1
  fi
  if ! kill -0 "$wm" 2>/dev/null; then
    echo "the window manager ended, and is started again" >>"$wm_said"
    openbox >>"$wm_said" 2>&1 &
    wm=$!
  fi
  sleep 0.1
done
