# Sourced by the host scripts: which container runtime to use, and how to run as you.
#
# Podman is preferred; Docker works too. CONTAINER=docker (or podman) picks one explicitly.
# Rootless podman maps the container's root to your own user, so files it writes in the repo
# stay yours and your groups (dialout) carry over with --group-add keep-groups. Docker's root
# is the real root: there we run as your uid/gid and add the serial port's group by number.

if [ -z "$CONTAINER" ]; then
  if command -v podman >/dev/null 2>&1; then CONTAINER=podman
  elif command -v docker >/dev/null 2>&1; then CONTAINER=docker
  else
    echo "Needs podman or docker." >&2
    exit 1
  fi
fi

ct_image_exists() { "$CONTAINER" image inspect "$1" >/dev/null 2>&1; }

# Options so the container runs as you; $1 = a device it must open (optional).
ct_user() {
  if [ "$CONTAINER" = docker ]; then
    printf -- '--user %s:%s' "$(id -u)" "$(id -g)"
    [ -n "$1" ] && printf -- ' --group-add %s' "$(stat -c %g "$1")"
  else
    [ -n "$1" ] && printf -- '--group-add keep-groups'
  fi
  return 0
}
