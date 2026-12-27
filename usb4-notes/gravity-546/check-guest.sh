#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# For Humans. Validate the complete KUnit result for the pinned tree.
set -euo pipefail
log=$1
grep -q 'Lock dependency validator:' "$log"
grep -q 'Restarting system' "$log"
if grep -Eq 'BUG:|WARNING:|Call trace:|Oops:|Kernel panic|deprecated workqueue|not ok ' "$log"; then
	echo "Guest diagnostics or a failed test. Inspect the local log." >&2
	exit 1
fi

check_suite() {
	local suite=$1 count=$2
	grep -Eq "^# $suite: pass:$count fail:0 skip:0 total:$count[[:space:]]*$" "$log"
	grep -Eq "^ok [0-9]+ $suite[[:space:]]*$" "$log"
	printf '%s passed %d tests\n' "$suite" "$count"
}
test "$(grep -c '^ok [0-9]' "$log")" -eq 8
check_suite apple-dcp-aux 3
check_suite apple-dcp-scanout 9
check_suite apple-dcp-vblank 14
check_suite apple-dcp-typec 2
check_suite apple-dcp-color 5
check_suite apple-dcp-resume 45
check_suite thunderbolt 58
check_suite apple-display-crossbar 4
