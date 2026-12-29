# Starts the window manager of a window test, and waits until it answers: before that,
# windows cannot be activated. Leaves its process in $wm.

openbox >/dev/null 2>&1 &
wm=$!
waited=0
until xprop -root _NET_SUPPORTED 2>/dev/null | grep -q _NET_ACTIVE_WINDOW; do
  waited=$((waited + 1))
  [ "$waited" -lt 200 ] || { echo "the window manager did not start" >&2; exit 1; }
  sleep 0.1
done
