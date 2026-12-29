# Native72: restore the earlier first-link timing policy

The working56 integration skipped CLx on the validated first Apple USB4
link and stopped the host LowRes packet source before the peer initiated
HiFi bidirectional synchronization. Failed57 removed both policy points;
current71 still lacks them. Its saved logs confirm CL0s/CL1 enabled and
LowRes followed by HiFi unidirectional timing.

Earlier successful HDR bring-up records independently describe this timing
failure: unidirectional timing failed, and bidirectional timing with the
root packet source still running also failed. The complete earlier policy
recovered actual72Hz HDR. This is a stronger source-and-runtime regression
lead than comparing only the physical DP-clock function body.

Private72 restores that complete policy through an optional NHI operation.
The Apple callback requires the current mapped DP-host capability and the
original validated controller scope; generic CM applies it only to the
first-depth USB4 peer. Other hosts and deeper links keep their existing
behavior. No monitor identity, new register operation, live timing pulse or
unknown wire command is introduced. Configuration changes only the release.

The71 DCP ownership, clock and withdrawal changes stay unchanged. A separate
AP22 hot-unplug proposal remains unapplied. The kernel is being prepared
while the owner is away; no reboot is permitted until their return.
Hardware validation must establish the expected timing state and real
video before attributing the regression or claiming compatibility.
