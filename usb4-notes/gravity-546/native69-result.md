# Native69: initial AV loss remains; withdrawal rejection observed

Restoring the earlier notification predicate did not remove startup AV loss.
The first external72Hz RGB10 SDR frame was accepted and completed. Journal
SOURCE mode95901033, normal-mode success96227031 and AV termination97239110
place termination1.338077s after mode or1.012079s after normal-mode success.
Boot/rollback, original Linux bundles, seven Apple guards and observers passed.

A fresh same-kernel warm reconnect then captured a concrete teardown issue.
In its function-trace clock, withdrawal entered454.622736 and HPD-low began.
At454.623385 firmware issued command21, set_tiled_display_hints, length160.
The callback's captured claim was0 and the dispatcher returned-ESTALE. The
withdrawal later returned-ETIMEDOUT after5.120s. AFK sends that negative status
in a compact reply; this was an explicit rejection, not a dropped reply.

After the new USB4 attachment, the pending worker ran but no source prepare,
physical clock or new claim appeared. No accepted external frame followed.
This confirms the failed withdrawal and missing admission; current retained
ownership cannot simply be cleared or treated as released. The fresh OFF/ON
scope closed with zero trace loss, and its camera settings were restored.

The next targeted fix acknowledges the existing stateless hint only for the
same retained withdrawing service/watch/cookie. It does not replay HPD-low,
clear a failed owner or relax rate/clock/PHY admission. Whether it removes the
withdrawal timeout and restores reattachment remains a hardware question.
Initial AV termination is a separate unresolved issue.
