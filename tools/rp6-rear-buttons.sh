#!/bin/sh
# Opt-in persistence for the RP6 rear buttons.
# Armada's controller-type service replaces InputPlumber targets after boot.
# This unit runs after that service and sets xbox-elite again.
# It writes only under /etc (or $RP6_REAR_SYSROOT) and never touches /usr.
set -eu

UNIT_NAME=openspades-rp6-rear-buttons.service
SYSROOT=${RP6_REAR_SYSROOT:-}

unit_path() {
	printf '%s/etc/systemd/system/%s\n' "$SYSROOT" "$UNIT_NAME"
}

on_device() {
	[ -z "$SYSROOT" ]
}

need_root() {
	if on_device && [ "$(id -u)" -ne 0 ]; then
		echo "This command writes /etc. Run: sudo $0 $1" >&2
		exit 1
	fi
}

write_unit() {
	dest=$(unit_path)
	mkdir -p "$(dirname "$dest")"
	cat >"$dest" <<'EOF'
[Unit]
Description=Restore the RP6 rear buttons on the InputPlumber xbox-elite target
After=inputplumber.service armada-controller-type.service
Wants=inputplumber.service

[Service]
Type=oneshot
RemainAfterExit=yes
# armada-controller-type.service has already called SetTargetDevices.
# Retry until composite device 0 exists, then leave xbox-elite in place.
ExecStart=/bin/sh -c 'i=0; while [ "$i" -lt 30 ]; do if /usr/bin/inputplumber device 0 targets set xbox-elite mouse touchpad keyboard; then exit 0; fi; i=$((i+1)); sleep 0.5; done; exit 1'

[Install]
WantedBy=multi-user.target
EOF
}

cmd_install() {
	need_root install
	write_unit
	if on_device; then
		systemctl daemon-reload
		systemctl enable --now "$UNIT_NAME"
	fi
	echo "Installed $(unit_path)"
}

cmd_uninstall() {
	need_root uninstall
	if on_device; then
		systemctl disable --now "$UNIT_NAME" >/dev/null 2>&1 || true
	fi
	rm -f "$(unit_path)"
	if on_device; then
		systemctl daemon-reload
	fi
	echo "Removed $UNIT_NAME"
}

cmd_status() {
	dest=$(unit_path)
	if [ -f "$dest" ]; then
		echo "unit: installed $dest"
	else
		echo "unit: not installed"
	fi
	if on_device && command -v systemctl >/dev/null 2>&1; then
		systemctl is-enabled "$UNIT_NAME" 2>/dev/null || true
	fi
	if command -v inputplumber >/dev/null 2>&1; then
		inputplumber device 0 targets list || true
	fi
}

cmd_check() {
	command -v inputplumber >/dev/null 2>&1 || exit 0
	targets=$(inputplumber device 0 targets list 2>/dev/null) || exit 0
	case "$targets" in
	*xbox-elite*) exit 0 ;;
	esac
	echo "Rear buttons: InputPlumber target is not xbox-elite. Run: sudo $0 install"
}

usage() {
	echo "usage: $0 install|uninstall|status" >&2
	exit 2
}

case ${1:-} in
install) cmd_install ;;
uninstall) cmd_uninstall ;;
status) cmd_status ;;
check) cmd_check ;;
*) usage ;;
esac
