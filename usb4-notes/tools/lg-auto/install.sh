#!/bin/bash
# Install reviewed files as root, and enable the session unit for this user.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
test "$(id -u)" != 0
export PATH=/usr/bin:/usr/sbin
dest=/usr/local/libexec/lg-tunnel
sudo -n install -d -m755 -o root -g root "$dest"
sudo -n install -m644 -o root -g root lg-{link,caps,session}.py "$dest/"
sudo -n install -m644 -o root -g root lg-{link,wake}.service /etc/systemd/system/
sudo -n install -m644 -o root -g root 99-lg-tunnel.rules /etc/udev/rules.d/
sudo -n restorecon -RF "$dest" /etc/systemd/system/lg-{wake,link}.service /etc/udev/rules.d/99-lg-tunnel.rules
mkdir -p "$HOME/.config/systemd/user"
install -m644 lg-session.service "$HOME/.config/systemd/user/"
sudo -n udevadm control --reload
sudo -n systemctl daemon-reload
systemctl --user daemon-reload
sudo -n systemctl enable lg-link.service lg-wake.service
systemctl --user enable lg-session.service
systemctl is-enabled lg-link.service lg-wake.service
systemctl --user is-enabled lg-session.service
