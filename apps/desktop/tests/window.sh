# Shared by the window tests, which define `eventually` and `fail`.

sized() {
  xdotool windowsize "$window" "$1" "$2"
  sleep 0.5
  xdotool getwindowgeometry "$window" | grep -q "Geometry: $1x"
}

# Gives $window a size. The app may still be giving it its own just after it
# starts, so this makes sure that it stays.
resize() {
  sleep 0.5
  eventually sized "$1" "$2"
  sleep 0.5
  sized "$1" "$2" || fail "the window does not keep its size"
}
