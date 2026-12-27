# Architecture and pointer motion

WinPointer4Linux changes the accelerated displacement that Mutter reads for selected mice. The [pinned windows-pointer-linux engine](https://github.com/junaga/windows-pointer-linux/blob/0bdd644d420737a7aea506e252fc5e12db34c599/src/engine.cpp) supplies the Windows-style motion algorithm. Tests use this implementation as their reference. The project has not independently verified Windows system binaries.

## Why the adapter runs inside GNOME Shell

Mutter already has the mouse event, pointer position and display layout. Intercepting its accelerated reads lets the adapter use all three without grabbing the device, running a daemon or shipping a patched Mutter. The trade-off is that the adapter depends on private GNOME interfaces and shares the desktop process. A crash can end the session.

The [login wrapper](../src/cli.cpp) preloads the library for the user's Ubuntu Shell only after preflight succeeds. The [adapter](../src/adapter.cpp) clears the preload variables, resolves the GNOME 51 interfaces and checks the signatures of `monitors-changing` and `monitors-changed`. Its [export list](../src/exports.map) limits interception to three symbols.

| Mutter reads or calls | Expected implementation |
| --- | --- |
| `libinput_event_pointer_get_dx`, `libinput_event_pointer_get_dy` | Adapter, with native fallback |
| `libinput_event_destroy` | Adapter cleanup followed by libinput |
| `libinput_event_pointer_get_dx_unaccelerated`, `libinput_event_pointer_get_dy_unaccelerated` | System libinput |

## One report through the adapter

The main thread initializes the seat's pointer state and publishes an immutable snapshot of the seat and display rectangles. A layout change invalidates the snapshot until the new geometry is ready. While the snapshot is missing, both axes use native motion.

1. **Identify the source.** On the first accelerated axis read, the input thread checks the device and its seat. The [device filter](../src/config.cpp) reads udev metadata. Exclusions take precedence over inclusions. Removing a device clears its cached classification so a reused address gets classified again.
2. **Compute both axes once.** With multiple displays, the input thread queries the starting position. It reads both unaccelerated counts. The [motion processor](../src/motion.cpp) checks the starting display and rejects fractional or out-of-range counts before calling the engine. Falling back to libinput leaves the engine's state intact.
3. **Return logical displacement.** The processor converts output pixels into GNOME logical coordinates. Both axis reads and repeated reads of the event reuse that result. The destruction wrapper clears the event cache. This relies on Mutter consuming and destroying each event before moving on to the next one.

## Why two identical reports can produce different results

Mice on the same input thread share one engine. It stores a signed fractional remainder for each axis and uses Q16 fixed-point arithmetic with 16 fractional bits.

With Enhance Pointer Precision (EPP) disabled, the speed setting selects one of 20 fixed gains. Speed 10 gives a gain of 1. At speed 6 the gain is 0.5. Starting with zero remainder on a 100% display, two identical reports at speed 6 produce different desktop movements.

| Report | Raw horizontal count | Desktop displacement | Remainder |
| --- | --- | --- | --- |
| First | +1 | 0 | +0.5 |
| Second | +1 | +1 | 0 |

Both unaccelerated reads still return +1. Applying the engine once for each axis read would consume the remainder twice.

With EPP enabled, the engine estimates report distance as `max(abs(x), abs(y)) + min(abs(x), abs(y)) / 2`. Five control points define four linear segments. On the first report that moves into a higher segment, the engine averages the previous and current segments' gains at that distance. A zero report preserves state.

## Crossing displays

The starting display sets the effective DPI via `round(96 × scale)`. At 125% that gives 120 DPI. At approximately 166.67% it gives 160 DPI.

Suppose the engine produces 20 physical pixels to the right. The pointer starts 8 logical units from the right edge of a 125% display, next to a 166.67% display.

| Part of the movement | Physical pixels | Logical units |
| --- | --- | --- |
| To the first display's edge | 10 | 8 |
| Remaining movement on the second display | 10 | About 6 |
| Total | 20 | About 14 |

Only the output is split. Mutter still applies its own barriers and constraints. See the [motion tests](../tests/motion_test.cpp) for seams, negative origins, gaps and vertical layouts.

## Compatibility limits

An upgrade can leave old libraries on disk. The [compatibility checks](../src/compatibility.cpp) require fully installed amd64 packages, Shell and Mutter 51.x, and the expected service command. The [isolated probe](../scripts/check-gnome.sh) verifies that Shell starts and that Mutter resolves all five symbols in the table to the expected providers. The runtime must match before and after the probe.

Symbol resolution alone cannot establish that function signatures, call order or event lifetimes stayed compatible. The [replay tests](verification.md#replay-input-without-physical-hardware) exercise those assumptions. The [login guard](system-changes.md#how-the-login-service-changes) handles changes since the last successful check and activation.
