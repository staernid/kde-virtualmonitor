# Development Guidelines for kde-virtualmonitor

When working on or extending this KDE virtual monitor C++ utility, keep the following design constraints, system behaviors, and compilation rules in mind.

## Technical Caveats

*   **Compositor Lock-in:** The utility relies on `zkde_screencast_unstable_v1`. This is a KDE-specific Wayland protocol extension implemented by KWin. It will not work on GNOME (Mutter), wlroots-based compositors (Sway, Hyprland), or X11 sessions.
*   **Lifecycle Coupling:** The virtual output created by `stream_virtual_output` exists **only** as long as the Wayland display connection and the stream object are kept alive by the client process. If the process is terminated, killed, or crashes, KWin immediately removes the virtual display.
*   **C++ Symbol Mangling vs. C Protocol Code:**
    *   `wayland-scanner` produces standard C files.
    *   Do **not** compile the generated `zkde-screencast-unstable-v1-protocol.c` with a C++ compiler (`g++`), as this causes C++ name mangling, leading to "undefined reference" linking errors in `main.cpp`.
    *   **Always** build using the provided `Makefile` which handles the separate C compiler (`gcc`) and C++ compiler (`g++`) compilation and linking steps.
*   **Scanner Symbol Visibility:** Use `wayland-scanner public-code` (or `wayland-scanner code` depending on your wayland-scanner version) rather than `private-code` to ensure that interface symbols are visible and exportable for linking.

## Developer Time-Savers

*   **Build the monitor utility:** Run `make` to compile the binary and `make clean` to delete compile artifacts.
*   **Start the monitor:** `./kde-virtualmonitor -w 1920 -h 1080 -n MyVirtual -r 90` (creates a 1920x1080 virtual display running at 90Hz).
*   **Verify registered displays:** Use `kscreen-doctor -o` to view status, geometry, and coordinates of the virtual monitor.
    *   **Force layout placement:** Use `kscreen-doctor output.Virtual-MyVirtual.position.2992,0` to dynamically change positions of the screen after spawning.
*   **Fixed-point Conversions:** The Wayland protocol uses `wl_fixed_t` (24.8 signed fixed-point format) for scaling. Use `wl_fixed_from_double(scale_factor)` (from `<wayland-util.h>`) to convert double/float values for the scaling argument.
*   **Cursor Modes:**
    *   `1`: Hidden (no cursor rendered).
    *   `2`: Embedded (cursor hard-baked into screen pixels).
    *   `4`: Metadata (cursor coordinates sent separately over PipeWire; recommended for low-latency streaming tools).

## System Integration & Next Steps

*   **PipeWire Consumption:** The console logs output a `PipeWire Node ID` (e.g. `94`). This node ID can be directly fed into PipeWire consumers (such as Sunshine, GStreamer pipelines, or WebRTC portals) to stream or record the virtual monitor.
