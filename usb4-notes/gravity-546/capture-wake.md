# For Humans — retained DisplayPort wake comparison

Use a known-working source with the same direct display and cable.
Record the actual pixel clock, timing, RGB depth, transfer function,
colorimetry and compression. A refresh-rate label cannot establish
the same transport. The Linux control used 5120x2160 at 849.25 MHz,
71.998 Hz, RGB10 PQ without DSC. Mark unmatched settings explicitly.

Capture initial connection, a short display-only blank and a long
display-only blank while the host remains awake. For the long case,
measure at least 150 seconds after completed zero rate and lanes.
If that event is unobservable, record the actual measurement origin.
Introduce system suspend or a dock only after this control.

Use continuous timestamped capture through first frame and any
subsequent loss. Account for dropped events and align clocks with
shared markers. Occasional samples cannot date a brief dropout.

Use existing supported tracing facilities to observe these events.

* Sink power requests and replies.
* First AUX transaction after inactivity, reply type or timeout,
  retries and elapsed time.
* Rate, lanes, training patterns, clock recovery, equalization
  and alignment.
* Adapter protocol version, capabilities-read completion and
  changed common rate or lane limits.
* Source clock preparation, HPD, preparation result, selected
  timing, controller completion and first completed frame.
* Source and claim changes, with matched optical evidence if
  the capture can provide it.

A missing event is evidence only with complete coverage of that
interface. Keep missing fields explicit. The observer must not
change event state or inject requests. Keep raw data private and
return sanitized timelines with provenance.

| Observation | Question to resolve |
| --- | --- |
| No AUX request on a fully covered interface | Was retained activation restored? |
| Requests get no initial response | Was sink power restored with the supported wake sequence? |
| AUX responds but training fails | Do rate, lane mapping and drive settings agree? |
| Training works but the mode fails | Does the timing and color fit the confirmed link? |
| Pixels return while BAD remains | Does recovery complete the atomic client contract? |

Separate the first failure from the later recovery. Do not infer
a delay or product quirk from the gap between existing short and
long blank samples.
