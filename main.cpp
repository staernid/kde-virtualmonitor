#include <iostream>
#include <string>
#include <cstring>
#include <csignal>
#include <algorithm>
#include <unistd.h>
#include <cstdlib>
#include <cerrno>
#include "wayland-client.h"
#include "zkde-screencast-unstable-v1-client-protocol.h"

// Global flag to handle signal-based termination
static volatile std::sig_atomic_t g_running = 1;

static void signal_handler(int signum) {
    (void)signum;
    g_running = 0;
}

struct AppContext {
    struct wl_display *display = nullptr;
    struct wl_registry *registry = nullptr;
    struct zkde_screencast_unstable_v1 *screencast_mgr = nullptr;
    struct zkde_screencast_stream_unstable_v1 *stream = nullptr;
    bool stream_created = false;
    bool stream_failed = false;
    bool stream_closed = false;
    uint32_t pw_node_id = 0;
    std::string error_message;
};

// Registry Listener Callbacks
static void registry_handle_global(void *data, struct wl_registry *registry, uint32_t id, const char *interface, uint32_t version) {
    auto ctx = static_cast<AppContext*>(data);
    if (std::strcmp(interface, "zkde_screencast_unstable_v1") == 0) {
        // Bind to the interface. Version 6 is the latest defined in the XML.
        uint32_t bind_version = std::min(version, (uint32_t)6);
        ctx->screencast_mgr = static_cast<struct zkde_screencast_unstable_v1*>(
            wl_registry_bind(registry, id, &zkde_screencast_unstable_v1_interface, bind_version)
        );
        std::cout << "[Wayland] Bound to zkde_screencast_unstable_v1 (version " << bind_version << ")" << std::endl;
    }
}

static void registry_handle_global_remove(void *data, struct wl_registry *registry, uint32_t id) {
    (void)data;
    (void)registry;
    (void)id;
}

static const struct wl_registry_listener registry_listener = {
    registry_handle_global,
    registry_handle_global_remove
};

// Screencast Stream Listener Callbacks
static void stream_handle_closed(void *data, struct zkde_screencast_stream_unstable_v1 *stream) {
    (void)stream;
    auto ctx = static_cast<AppContext*>(data);
    std::cout << "[Wayland] Virtual monitor stream closed by compositor." << std::endl;
    ctx->stream_closed = true;
}

static void stream_handle_created(void *data, struct zkde_screencast_stream_unstable_v1 *stream, uint32_t node) {
    (void)stream;
    auto ctx = static_cast<AppContext*>(data);
    std::cout << "[Wayland] Virtual monitor stream created! PipeWire Node ID: " << node << std::endl;
    ctx->pw_node_id = node;
    ctx->stream_created = true;
}

static void stream_handle_failed(void *data, struct zkde_screencast_stream_unstable_v1 *stream, const char *error) {
    (void)stream;
    auto ctx = static_cast<AppContext*>(data);
    std::cerr << "[Wayland] Virtual monitor stream failed: " << (error ? error : "unknown error") << std::endl;
    ctx->error_message = error ? error : "unknown error";
    ctx->stream_failed = true;
}

static void stream_handle_serial(void *data, struct zkde_screencast_stream_unstable_v1 *stream, uint32_t object_serial_hi, uint32_t object_serial_low) {
    (void)stream;
    (void)data;
    uint64_t serial = ((uint64_t)object_serial_hi << 32) | object_serial_low;
    std::cout << "[Wayland] PipeWire Stream Object Serial: " << serial << std::endl;
}

static const struct zkde_screencast_stream_unstable_v1_listener stream_listener = {
    stream_handle_closed,
    stream_handle_created,
    stream_handle_failed,
    stream_handle_serial
};

void print_usage(const char *prog_name) {
    std::cout << "Usage: " << prog_name << " [options]\n"
              << "Options:\n"
              << "  -n, --name <name>       Name of the virtual monitor (default: VirtualMonitor)\n"
              << "  -w, --width <pixels>    Logical width resolution (default: 1920)\n"
              << "  -h, --height <pixels>   Logical height resolution (default: 1080)\n"
              << "  -s, --scale <factor>    Scaling factor (default: 1.0)\n"
              << "  -r, --refresh <Hz>      Refresh rate in Hz (default: compositor default)\n"
              << "  -p, --pointer <mode>    Cursor mode (1: hidden, 2: embedded, 4: metadata; default: 4)\n"
              << "  --help                  Show this help message\n"
              << std::endl;
}

void set_refresh_rate(const std::string &name, int32_t width, int32_t height, int32_t refresh_rate) {
    std::string output_name = "Virtual-" + name;
    std::cout << "[Utility] Configuring refresh rate to " << refresh_rate << "Hz via kscreen-doctor..." << std::endl;

    // Command 1: Add custom mode
    std::string add_cmd = "kscreen-doctor output." + output_name + ".addCustomMode." 
                        + std::to_string(width) + "." 
                        + std::to_string(height) + "." 
                        + std::to_string(refresh_rate * 1000) + ".full >/dev/null 2>&1";
    
    std::cout << "[Utility] Adding custom mode..." << std::endl;
    int ret1 = std::system(add_cmd.c_str());
    if (ret1 != 0) {
        std::cerr << "[Utility] Warning: kscreen-doctor addCustomMode exited with code " << ret1 << std::endl;
    }

    // Command 2: Apply the mode
    std::string apply_cmd = "kscreen-doctor output." + output_name + ".mode." 
                          + std::to_string(width) + "x" 
                          + std::to_string(height) + "@" 
                          + std::to_string(refresh_rate) + " >/dev/null 2>&1";

    std::cout << "[Utility] Applying mode: " << width << "x" << height << "@" << refresh_rate << "Hz" << std::endl;
    int ret2 = std::system(apply_cmd.c_str());
    if (ret2 != 0) {
        std::cerr << "[Utility] Warning: kscreen-doctor apply mode exited with code " << ret2 << std::endl;
    } else {
        std::cout << "[Utility] Refresh rate configured successfully." << std::endl;
    }
}

int main(int argc, char *argv[]) {
    std::string monitor_name = "VirtualMonitor";
    int32_t width = 1920;
    int32_t height = 1080;
    double scale_factor = 1.0;
    int32_t refresh_rate = 0; // 0 means default
    uint32_t pointer_mode = ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_METADATA; // default to metadata (4)

    try {
        for (int i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--help") == 0) {
                print_usage(argv[0]);
                return 0;
            } else if ((std::strcmp(argv[i], "-n") == 0 || std::strcmp(argv[i], "--name") == 0) && i + 1 < argc) {
                monitor_name = argv[++i];
            } else if ((std::strcmp(argv[i], "-w") == 0 || std::strcmp(argv[i], "--width") == 0) && i + 1 < argc) {
                width = std::stoi(argv[++i]);
            } else if ((std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--height") == 0) && i + 1 < argc) {
                height = std::stoi(argv[++i]);
            } else if ((std::strcmp(argv[i], "-s") == 0 || std::strcmp(argv[i], "--scale") == 0) && i + 1 < argc) {
                scale_factor = std::stod(argv[++i]);
            } else if ((std::strcmp(argv[i], "-r") == 0 || std::strcmp(argv[i], "--refresh") == 0) && i + 1 < argc) {
                refresh_rate = std::stoi(argv[++i]);
            } else if ((std::strcmp(argv[i], "-p") == 0 || std::strcmp(argv[i], "--pointer") == 0) && i + 1 < argc) {
                pointer_mode = std::stoul(argv[++i]);
            } else {
                std::cerr << "Unknown or invalid option: " << argv[i] << std::endl;
                print_usage(argv[0]);
                return 1;
            }
        }
    } catch (const std::exception &e) {
        std::cerr << "Error parsing arguments: " << e.what() << std::endl;
        print_usage(argv[0]);
        return 1;
    }

    // Argument validation
    if (width <= 0 || height <= 0) {
        std::cerr << "Error: Width and height must be positive integers." << std::endl;
        return 1;
    }
    if (scale_factor <= 0.0) {
        std::cerr << "Error: Scale factor must be positive." << std::endl;
        return 1;
    }
    if (refresh_rate < 0) {
        std::cerr << "Error: Refresh rate cannot be negative." << std::endl;
        return 1;
    }
    if (pointer_mode != 1 && pointer_mode != 2 && pointer_mode != 4) {
        std::cerr << "Error: Pointer mode must be 1 (hidden), 2 (embedded), or 4 (metadata)." << std::endl;
        return 1;
    }

    std::cout << "[Settings] Creating virtual monitor: \"" << monitor_name << "\" "
              << width << "x" << height << " @ " << scale_factor << "x scale";
    if (refresh_rate > 0) {
        std::cout << " (Requested Refresh: " << refresh_rate << "Hz)";
    } else {
        std::cout << " (Compositor Default Refresh)";
    }
    std::cout << " [Cursor mode: " << pointer_mode << "]" << std::endl;

    AppContext ctx;

    // Connect to the Wayland display
    ctx.display = wl_display_connect(nullptr);
    if (!ctx.display) {
        std::cerr << "Failed to connect to Wayland display. Is WAYLAND_DISPLAY set?" << std::endl;
        return 1;
    }
    std::cout << "[Wayland] Connected to display." << std::endl;

    // Get Wayland registry
    ctx.registry = wl_display_get_registry(ctx.display);
    wl_registry_add_listener(ctx.registry, &registry_listener, &ctx);

    // Roundtrip to bind the zkde_screencast_unstable_v1 interface
    wl_display_roundtrip(ctx.display);

    if (!ctx.screencast_mgr) {
        std::cerr << "Error: The compositor does not support 'zkde_screencast_unstable_v1'. "
                  << "This utility requires KDE Plasma running on Wayland." << std::endl;
        wl_registry_destroy(ctx.registry);
        wl_display_disconnect(ctx.display);
        return 1;
    }

    // Register signals for clean exit (which automatically cleans up the virtual monitor)
    // We use sigaction with sa_flags = 0 to ensure that blocking Wayland calls (poll/recvmsg)
    // are immediately interrupted by signals rather than automatically restarted (SA_RESTART).
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    // Request the virtual output
    std::cout << "[Wayland] Requesting stream_virtual_output..." << std::endl;
    ctx.stream = zkde_screencast_unstable_v1_stream_virtual_output(
        ctx.screencast_mgr,
        monitor_name.c_str(),
        width,
        height,
        wl_fixed_from_double(scale_factor),
        pointer_mode
    );

    if (!ctx.stream) {
        std::cerr << "Failed to invoke stream_virtual_output request." << std::endl;
        zkde_screencast_unstable_v1_destroy(ctx.screencast_mgr);
        wl_registry_destroy(ctx.registry);
        wl_display_disconnect(ctx.display);
        return 1;
    }

    // Set listener for the stream events
    zkde_screencast_stream_unstable_v1_add_listener(ctx.stream, &stream_listener, &ctx);

    // Event loop
    std::cout << "[Wayland] Entering event loop. Press Ctrl+C to terminate and remove the virtual display." << std::endl;
    
    bool refresh_applied = false;
    while (g_running && !ctx.stream_closed && !ctx.stream_failed) {
        if (wl_display_dispatch(ctx.display) < 0) {
            if (errno == EINTR) {
                // Interrupted by signal, exit cleanly
                break;
            }
            std::cerr << "[Wayland] Error dispatching events: " << std::strerror(errno) << std::endl;
            break;
        }
        
        // Apply custom refresh rate dynamically once the stream has been created in KWin
        if (ctx.stream_created && !refresh_applied && refresh_rate > 0) {
            set_refresh_rate(monitor_name, width, height, refresh_rate);
            refresh_applied = true;
        }
    }

    std::cout << "[Wayland] Exiting. Cleaning up..." << std::endl;

    // Destroy stream and cleanup
    zkde_screencast_stream_unstable_v1_close(ctx.stream);
    zkde_screencast_unstable_v1_destroy(ctx.screencast_mgr);
    wl_registry_destroy(ctx.registry);
    wl_display_flush(ctx.display);
    wl_display_disconnect(ctx.display);

    std::cout << "[Wayland] Disconnected. Virtual display has been removed." << std::endl;
    return 0;
}
