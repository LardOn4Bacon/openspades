#!/bin/sh
# Host-side checks for the RP6 rear-button helper. No device and no root.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
script=$root/tools/rp6-rear-buttons.sh

if ! command -v shellcheck >/dev/null 2>&1; then
	echo "shellcheck is not installed" >&2
	exit 1
fi
shellcheck "$script"

sys=$(mktemp -d)
trap 'rm -rf "$sys"' EXIT

RP6_REAR_SYSROOT=$sys "$script" install
unit=$sys/etc/systemd/system/openspades-rp6-rear-buttons.service
test -f "$unit"
grep -q 'After=inputplumber.service armada-controller-type.service' "$unit"
grep -q 'xbox-elite mouse touchpad keyboard' "$unit"
grep -q '/usr/bin/inputplumber' "$unit"
# The unit must not write a path under /usr except the existing inputplumber binary.
if grep -E '^ExecStart=.*(>|>>|cp |install |tee )' "$unit" | grep -q /usr; then
	echo "unit looks like it writes under /usr" >&2
	exit 1
fi
before=$(cksum "$unit")
RP6_REAR_SYSROOT=$sys "$script" install
after=$(cksum "$unit")
test "$before" = "$after"
RP6_REAR_SYSROOT=$sys "$script" status >/dev/null
RP6_REAR_SYSROOT=$sys "$script" uninstall
test ! -f "$unit"

bindir=$(mktemp -d)
cat >"$bindir/inputplumber" <<'EOF'
#!/bin/sh
printf '%s\n' xbox-series keyboard mouse touchpad
EOF
chmod +x "$bindir/inputplumber"
series=$(PATH="$bindir:$PATH" "$script" check)
printf '%s\n' "$series" | grep -q 'not xbox-elite'

cat >"$bindir/inputplumber" <<'EOF'
#!/bin/sh
printf '%s\n' xbox-elite mouse touchpad keyboard
EOF
elite=$(PATH="$bindir:$PATH" "$script" check || true)
test -z "$elite"

cat >"$bindir/inputplumber" <<'EOF'
#!/bin/sh
exit 1
EOF
down=$(PATH="$bindir:$PATH" "$script" check || true)
test -z "$down"

echo "rear button helper checks passed"
