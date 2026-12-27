# Architecture and pointer motion

The adapter changes the accelerated displacement that Mutter reads for selected mice. It uses the [pinned windows-pointer-linux engine](../third_party/windows-pointer-linux) as the reference for Windows-style motion. The tests compare against that implementation. They do not establish equivalence with every Windows build, device or game.

## One report through the adapter

1. **Start the adapter.** The [login wrapper](../src/cli.cpp) preloads the library only after preflight succeeds. The [adapter](../src/adapter.cpp) clears the preload variables, resolves the GNOME 51 interfaces and checks the signatures of `monitors-changing` and `monitors-changed`.
2. **Publish the layout.** On the main thread, the adapter initializes the seat's pointer state and publishes an immutable snapshot of the seat and display rectangles. A layout change invalidates the snapshot until the new geometry is ready. Motion falls back to libinput while the snapshot is missing.
3. **Identify the source.** The first accelerated axis read for a motion event checks the device and its seat. The [device filter](../src/config.cpp) accepts eligible USB and Bluetooth mice. An explicit exclusion wins over an inclusion. A device removal clears the cached classification, so a reused address gets classified again.
4. **Compute both axes once.** The input thread reads both unaccelerated counts. With multiple displays it queries the starting position. The [motion processor](../src/motion.cpp) checks for an eligible start and representable integer counts before calling the engine. Unsupported reports return native motion without consuming the engine's fractional remainder.
5. **Return logical displacement.** The processor converts physical output pixels into GNOME logical coordinates. Both axis reads and repeated reads of the event reuse that result. The event destruction wrapper clears the cache. This relies on Mutter consuming and destroying each event before moving on to the next one.

The [export list](../src/exports.map) limits the library to three libinput symbols. The [compatibility probe](../scripts/check-gnome.sh) verifies those bindings and the two unaccelerated reads in an isolated Shell.

| Mutter reads or calls | Expected implementation |
| --- | --- |
| `libinput_event_pointer_get_dx`, `libinput_event_pointer_get_dy` | Adapter, with native fallback |
| `libinput_event_destroy` | Adapter cleanup followed by libinput |
| `libinput_event_pointer_get_dx_unaccelerated`, `libinput_event_pointer_get_dy_unaccelerated` | System libinput |

## Why two identical reports can produce different results

The engine keeps independent fractional remainders for X and Y. Mice on the same input thread share an engine. With Enhance Pointer Precision (EPP) disabled, speed 6 of 20 applies a gain of 0.5. Starting from zero remainder on a 100% display gives the following sequence.

| Report | Raw horizontal count | Desktop displacement | Remainder |
| --- | --- | --- | --- |
| First | +1 | 0 | +0.5 |
| Second | +1 | +1 | 0 |

Both unaccelerated reads still return +1. Applying the engine once for each axis read would consume the remainder twice.

With EPP enabled, the engine estimates report distance as `max(abs(x), abs(y)) + min(abs(x), abs(y)) / 2`. It uses a four-segment fixed-point curve. When the report moves into a higher segment, the first gain averages the previous and current segments' gains at that distance. Zero motion preserves state.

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

The private GNOME APIs, the calling order and the event lifetime can change independently of symbol names. The startup probe checks that the Shell initializes and binds the expected symbols. The [replay tests](verification.md) exercise motion and relative input. The [system changes inventory](system-changes.md) explains when an upgrade causes the next launch to fall back to native motion.
