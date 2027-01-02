# Bound Linux build storage

Audience: For LLMs. Assisted-By: LLM.

Per-revision full compiler caches had accumulated without an enforced retention
limit. Nine superseded archives were removed after their whole-file hashes
matched the original producer receipts, reclaiming about47.98 GiB. Five obsolete
lab kernel/initramfs pairs were also removed from the Linux boot partition,
freeing about300 MiB. Source, test records and provenance-held evidence remain.
The stock, running, candidate and controller-required rollback payloads remain.
No macOS partition, boot selection or monitor profile was changed.

A small user-owned retention service is now enabled hourly. It targets only the
exact completed compiler-archive basename in direct numbered build directories.
It requires matching counter, source, release, size and whole-archive hash;
regular private single-link files on the Linux home filesystem; and unchanged
file identity before unlink. It never unpacks a cache or examines signing-key
payloads. Symlinks, incomplete metadata and mismatches are preserved and reported.
The running kernel, explicitly pinned candidate/seed cases and provenance-held
cases are excluded. At most two additional eligible completed generations remain.
Generation counters determine recency; marker timestamps are audit data only.

Future archive producers and consumers must hold the installed shared activity
lease for the lifetime of their actual work, then invoke cleanup after closing
the lease. The timer obtains an exclusive nonblocking lease and skips an active
consumer. Wrapping a dispatch-only command is insufficient: a detached actor
must hold the lease itself. The wrapper preserves the command's exit status.
Fourteen focused fixture/hash/scope/lease checks passed. A production dry run
and the enabled service completed successfully without further deletion.

For87 onward, use one stable canonical source/output workspace with a measured
size cap and unique immutable attempt receipts, rather than saving a full cache
for each revision. Ordinary Kbuild dependency checks and actual counters remain;
no command-file rewriting, timestamp backdating or version override. Serialize
workspace writers separately from the retention lease. This persistent lane is
planned, not created or benchmarked by this checkpoint. If a recovery checkpoint
is required, rotate one closed checkpoint after its consumers finish.

The current boot controllers recursively verify several historical installed
payloads. Removing those before migrating their callers would break restoration
and verification. A future flat baseline must retain stock, actual current,
one known working rollback and one candidate, often only three distinct kernels.
After86 validation, migrate the controller/restorer/verifier and then delete the
exact obsolete payload inventory. Keep historical source and small audit records;
do not let every experiment become another permanent installed-kernel dependency.

No PR, DCO or human-review/provenance certification is implied.
