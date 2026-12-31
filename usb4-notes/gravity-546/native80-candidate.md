# Native80 other-port candidate

The local DT described the DP input only on front-left, preventing the existing
clock provider from being enabled on the other physical Thunderbolt ports.
Native80 adds their named16-byte input0 resource and level-high interrupt
based on explicit [published Linux descriptions](https://github.com/aurora-silicon/linux/blob/36a7ff0eaa63d008ac1fbc4219ad7d928545ae84/arch/arm64/boot/dts/apple/t6041.dtsi#L445-L492).

This is a direct child of native79. The front-left description, drivers, graph
and TMU predicate stay unchanged. Other ports retain ordinary TMU policy; their
activation and timing behavior still need physical qualification.

The actual full build,4,938 signed modules, native EFI image, all16 observer
ABI checks and full source comparison passed. The compiled-tree comparison
allows exactly the two reviewed input descriptions; every other property,
front-left, reservation and header semantic remains equal. The separate native
initramfs also passed its driver and three unchanged protection-rule checks.
It is installed and selected for one new boot with native79 retained as immediate rollback. Native80 hardware qualification is still pending.

The next test is the new boot baseline, then each other port with an observer
ready before its physical cable move. No extra generic stability soak is queued.
Current native79 functional results are [here](native79-result.md); the
[compatibility roadmap](compatibility-roadmap.md) records remaining production
work. No PR or broader compatibility claim is being made.

The [review patch](patches/native80-three-port-inputs.patch) is a zero-context diff against native79. The main source checkout and index were preserved.
