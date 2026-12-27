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

# A suite summary can survive even if individual case lines were lost.
awk '
BEGIN {
	expected["apple-dcp-aux"] = 3
	expected["apple-dcp-scanout"] = 9
	expected["apple-dcp-vblank"] = 14
	expected["apple-dcp-typec"] = 2
	expected["apple-dcp-color"] = 6
	expected["apple-dcp-resume"] = 55
	expected["thunderbolt"] = 58
	expected["apple-display-crossbar"] = 4
}
{ sub(/\r$/, "") }
/^1\.\./ { if ($0 != "1..8" || plan++) exit 1 }
/^    # Subtest: / {
	if (!plan || suite || !($3 in expected) || seen[$3]++)
		exit 1
	suite = $3
	count = planned = summaries = 0
}
/^    1\.\./ {
	if (!suite || $1 != "1.." expected[suite] || planned++)
		exit 1
}
/^    ok / {
	if (!planned || summaries || $2 != ++count || NF != 3 || cases[suite, $3]++)
		exit 1
}
/^# .*: pass:/ {
	name = summaries++ ? "Totals" : suite
	if (!suite || count != expected[suite] ||
	    $0 != "# " name ": pass:" count " fail:0 skip:0 total:" count)
		exit 1
}
/^ok / {
	if (summaries != 2 || $3 != suite || $2 != ++done || NF != 3)
		exit 1
	print suite, "passed", count, "tests"
	suite = ""
}
END { if (suite || done != 8) exit 1 }
' "$log" || {
	echo "Incomplete or inconsistent KUnit results. Inspect the local log." >&2
	exit 1
}
