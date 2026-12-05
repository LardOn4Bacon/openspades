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
grep -q '# RP6_TARGET=xbox-elite' "$unit"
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
RP6_REAR_SYSROOT=$sys "$script" install xbox-elite
again=$(cksum "$unit")
test "$before" = "$again"

RP6_REAR_SYSROOT=$sys "$script" install ds5-edge
grep -q 'ds5-edge keyboard mouse' "$unit"
grep -q '# RP6_TARGET=ds5-edge' "$unit"
if grep -q 'xbox-elite' "$unit"; then
	echo "ds5-edge unit still names xbox-elite" >&2
	exit 1
fi
edge=$(cksum "$unit")
RP6_REAR_SYSROOT=$sys "$script" install ds5-edge
test "$edge" = "$(cksum "$unit")"
# Switching back is a deliberate rewrite, then stable.
RP6_REAR_SYSROOT=$sys "$script" install
grep -q '# RP6_TARGET=xbox-elite' "$unit"

RP6_REAR_SYSROOT=$sys "$script" status >/dev/null
RP6_REAR_SYSROOT=$sys "$script" uninstall
test ! -f "$unit"
# A second uninstall is still clean.
RP6_REAR_SYSROOT=$sys "$script" uninstall
test ! -f "$unit"

if RP6_REAR_SYSROOT=$sys "$script" install no-such-target >/dev/null 2>&1; then
	echo "invalid target was accepted" >&2
	exit 1
fi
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

# An installed ds5-edge choice is what check looks for, not elite.
RP6_REAR_SYSROOT=$sys "$script" install ds5-edge
edge_miss=$(RP6_REAR_SYSROOT=$sys PATH="$bindir:$PATH" "$script" check)
printf '%s\n' "$edge_miss" | grep -q 'not ds5-edge'
printf '%s\n' "$edge_miss" | grep -q 'install ds5-edge'

cat >"$bindir/inputplumber" <<'EOF'
#!/bin/sh
printf '%s\n' ds5-edge keyboard mouse
EOF
edge_hit=$(RP6_REAR_SYSROOT=$sys PATH="$bindir:$PATH" "$script" check || true)
test -z "$edge_hit"

cat >"$bindir/inputplumber" <<'EOF'
#!/bin/sh
exit 1
EOF
down=$(PATH="$bindir:$PATH" "$script" check || true)
test -z "$down"

RP6_REAR_SYSROOT=$sys "$script" uninstall
test ! -f "$unit"

echo "rear button helper checks passed"
