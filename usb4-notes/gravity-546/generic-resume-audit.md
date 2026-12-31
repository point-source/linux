# Generic DP restoration audit

Audience: For LLMs. Source-only audit of [bc72e494](https://github.com/point-source/linux/commit/bc72e494096b36d395d90db150063c12efaa5954), generic Thunderbolt/PM/TMU code and supplied official USB4 references. No hardware wake, implementation change or conformance result.

Ordinary system and runtime suspend call `tb_disconnect_and_release_dp()`, removing tracked DP entries. Later DP reconstruction reaches first-admission preparation. The existing-DP guard therefore does not by itself explain a skipped preparation on ordinary wake. Active DP endpoints also retain runtime references; domain autosuspend while active DP is not the normal path.

Freeze/thaw retains streams and only gates hotplug/control traffic. Hibernation is different: the saved image can contain retained DP objects even though final poweroff subsequently tears them down. On image restoration, valid saved objects can be activated directly by the resume restart loop, bypassing first-admission preparation. Foreign/firmware DP discovery and additional concurrent streams are also outside this simple case.

Physical quiescence cannot be inferred from an empty software list. Current generic teardown ignores some adapter/path deactivation errors, and root resume ignores some router-resume errors. Firmware DP may already be live before discovery. Adding a global timing write or per-tunnel wait here would not establish safe ownership of the whole affected domain.

Low-power cases must be separated. Retained CL2 timing and DP ALPM clock restart have hardware protocol requirements distinct from system/domain Sleep reconstruction. A new Enhanced enable has its own convergence and CLx/path ordering guidance. Existing scan/restore enables CLx before TMU; newly enabled versus retained Enhanced timing deserves a focused check. An unchanged cache and absence of an explicit wait do not prove a hardware fault. No blanket 50 ms wake delay was added.

Next observations should witness actual DP teardown/reconstruction, router initialization/restore results, retained HiFi versus newly promoted LowRes versus newly enabled Enhanced, and enable/TD/CLx/full-path ordering. A restoration fix needs checked physical teardown, retired negotiation work and one union-of-paths preparation before restarting saved DP streams. These requirements remain open; this audit alone does not diagnose the reported black wake.
