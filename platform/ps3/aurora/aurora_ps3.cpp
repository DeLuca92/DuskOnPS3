// Aurora's application glue (lib/aurora.cpp, pinned 3227d76c) for the PS3.
// Structure after DuskOnVita's platform/vita/aurora/aurora_vita.cpp (MIT).
//
// Upstream's file is the WebGPU/Dawn device, surface and present path wrapped around the
// platform-neutral pieces. This keeps its order and its C API and replaces the GPU part:
//   initialize: config defaults with the PS3's paths and memory budget, the display
//               (runtime/screen.cpp through window_ps3.cpp), the GX FIFO; no WebGPU device and no
//               ImGui/RmlUi renderer (those draw through WebGPU upstream);
//   update:     input on the first frame, GX viewport policy, events (PS button quit);
//   begin/end:  the GX FIFO frame bracket and drain, then the null renderer's frame end and a
//               flip of the display (milestone 1: a plain colour; the RSX renderer is milestone 2).
// Aurora's backend enum has no RSX entry, so the PS3 reports BACKEND_NULL + 1: BACKEND_NULL would
// send Dusklight to its no-GPU ImGui loop instead of the game.
#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/time.hpp>

#include "gx/command_processor.hpp"
#include "gx/fifo.hpp"
#include "gx/gx.hpp"
#include "input.hpp"
#include "internal.hpp"
#include "system_info.hpp"
#include "thread.hpp"
#include "window.hpp"
#include "gfx_null/gfx_null.hpp"

#include "runtime/log.hpp"
#include "runtime/screen.hpp"
#include "runtime/watchdog.hpp"

#include <array>
#include <cstring>

namespace aurora {
AuroraConfig g_config;
uint32_t g_sdlCustomEventsStart;
char g_gameName[4];

namespace {
constexpr Module Log{"aurora"};
constexpr AuroraBackend kBackendRsx = static_cast<AuroraBackend>(BACKEND_NULL + 1);
constexpr std::array PreferredBackendOrder{kBackendRsx};
constexpr const char* AppDir = "/dev_hdd0/game/DUSK00001/USRDIR";

bool g_initialFrame = false;
unsigned g_frames = 0;

AuroraInfo initialize(int argc, char* argv[], const AuroraConfig& config) noexcept {
  (void)argc;
  (void)argv;
  g_config = config;
  // Desktop defaults (256 MiB MEM1 + 24 MiB ARAM) do not fit the PS3's 256 MiB of main memory
  // next to the program itself. Same budget as the Vita port (patches/dusklight/0009 sizes the
  // game heaps inside it). This changes allocation capacity, not game state.
  g_config.mem1Size = 64 * 1024 * 1024;
  g_config.mem2Size = 16 * 1024 * 1024;
  Log.info("Aurora initializing (PS3, null graphics: milestone 1, no game pixels yet)");
  log_system_information();
  g_config.appName = strdup(g_config.appName ? g_config.appName : "DuskOnPS3");
  g_config.userPath = strdup(g_config.userPath ? g_config.userPath : AppDir);
  g_config.cachePath = strdup(g_config.cachePath ? g_config.cachePath : AppDir);
  g_config.resourcesPath = strdup(g_config.resourcesPath ? g_config.resourcesPath : AppDir);
  if (g_config.msaa == 0) {
    g_config.msaa = 1;
  }
  if (g_config.maxTextureAnisotropy == 0) {
    g_config.maxTextureAnisotropy = 16;
  }
  AURORA_ASSERT(window::initialize(), "Error initializing the PS3 display");
  g_sdlCustomEventsStart = 0x8000; // no SDL event queue; custom events are never pushed
  AURORA_ASSERT(window::initialize_event_watch(), "Error initializing event watch");
  AURORA_ASSERT(window::create_window(kBackendRsx), "Error creating the PS3 display");
  window::show_window();
  thread::set_current({
      .name = "Main thread",
      .affinity = thread::Affinity::SharedCache,
  });
  gx::fifo::init();
  const auto size = window::get_window_size();
  Log.info("Using framebuffer size {}x{} (display {}x{})", size.fb_width, size.fb_height, size.native_fb_width,
           size.native_fb_height);
  tp3::log_line("aurora initialized: display %ux%u", size.native_fb_width, size.native_fb_height);

  g_initialFrame = true;
  g_config.desiredBackend = kBackendRsx;
  return {
      .backend = kBackendRsx,
      .userPath = g_config.userPath,
      .cachePath = g_config.cachePath,
      .window = nullptr,
      .windowSize = size,
  };
}

void shutdown() noexcept {
  gx::fifo::shutdown();
  input::shutdown();
  window::shutdown();
}

const AuroraEvent* update() noexcept {
  if (g_initialFrame) {
    g_initialFrame = false;
    input::initialize();
  }
  gx::update();
  return window::poll_events();
}

bool begin_frame() noexcept {
  if (!window::is_presentable() || window::is_paused()) {
    return false;
  }
  gx::fifo::begin_frame();
  tp3::set_phase("game frame (logic and GX)");
  return true;
}

void end_frame() noexcept {
  tp3::set_phase("aurora end_frame: FIFO drain");
  gx::fifo::drain();
  tp3::set_phase("aurora end_frame: present");
  gx::fifo::end_frame();
  twv::gfx_null::end_frame();
  ++g_frames;
  tp3::frame_done();
  if (g_frames <= 3) tp3::log_line("frame %u done", g_frames);
#if TP3_GX_RSX
  // Milestone 2: the game's EFB, through melee-ps3's RSX backend.
  tp3::screen::present_game_frame();
#else
  // Milestone 1 heartbeat: the screen fades between two dusk colours while the game loop runs.
  const unsigned phase = g_frames % 120;
  const unsigned t = phase < 60 ? phase : 120 - phase;
  const uint32_t r = 0x30 + t, g = 0x18 + t / 3, b = 0x40 + t / 2;
  tp3::screen::clear_and_flip((r << 16) | (g << 8) | b);
#endif
  if (g_frames % 300 == 0) {
    const AuroraStats* stats = aurora_get_stats();
    tp3::log_line("frame %u: %u draws, %u texture uploads", g_frames, stats->drawCallCount,
                  stats->lastTextureUploadSize);
  }
  tp3::set_phase("between frames");
  if (g_frames % 300 == 0) {
    const AuroraStats* stats = aurora_get_stats();
    tp3::log_line("frame %u: %u draws, %u texture uploads", g_frames, stats->drawCallCount,
                  stats->lastTextureUploadSize);
  }
}
} // namespace
} // namespace aurora

// Pieces of lib/gfx/frame.cpp and lib/webgpu/gpu.cpp the game side asks about.
namespace aurora::gfx {
bool uses_reversed_z() noexcept { return false; } // the null renderer draws nothing; GX depth as is
} // namespace aurora::gfx
float aurora_get_fps() { return 30.f; } // settings overlay only
void aurora_enable_vsync(bool) {}        // the display always flips at vsync (runtime/screen.cpp)

#if TP3_GX_RSX
// Aurora's FIFO processor (lib/gx/command_processor.cpp) is replaced on the PS3: the bytes go as they
// are to melee-ps3's GP decoder and RSX backend (gx_rsx/gx_glue.c, docs/M2_PLAN.md).
extern "C" int tp3_gx_submit(const uint8_t* data, uint32_t size);
namespace aurora::gx::fifo {
ProcessResult process(const uint8_t* data, uint32_t size) noexcept {
  const bool drawDone = tp3_gx_submit(data, size) != 0;
  return {size, drawDone};
}
void clear_draw_cache() noexcept {}
} // namespace aurora::gx::fifo
#endif

// C API bindings (same set as lib/aurora.cpp)
AuroraInfo aurora_initialize(int argc, char* argv[], const AuroraConfig* config) {
  return aurora::initialize(argc, argv, *config);
}
void aurora_shutdown() { aurora::shutdown(); }
const AuroraEvent* aurora_update() { return aurora::update(); }
bool aurora_begin_frame() { return aurora::begin_frame(); }
void aurora_end_frame() { aurora::end_frame(); }
AuroraBackend aurora_get_backend() { return aurora::g_config.desiredBackend; }
const AuroraBackend* aurora_get_available_backends(size_t* count) {
  if (count != nullptr) {
    *count = aurora::PreferredBackendOrder.size();
  }
  return aurora::PreferredBackendOrder.data();
}
void aurora_set_log_level(AuroraLogLevel level) { aurora::g_config.logLevel = level; }
void aurora_set_pause_on_focus_lost(bool value) { aurora::g_config.pauseOnFocusLost = value; }
void aurora_set_background_input(bool value) {
  aurora::g_config.allowJoystickBackgroundEvents = value;
  aurora::window::set_background_input(value);
}
void aurora_set_resampler(AuroraSampler) {}
void aurora_set_timescale(float scale) { aurora::time::set_scale(scale); }
float aurora_get_timescale() { return aurora::time::scale(); }
