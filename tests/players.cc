// A copy of the program with a window, the menu and the controllers but no game, for tests/players.py and tests/part.py: says what it hears.
// usage: xenia-pogue-players-test [--only-players] [--stuck] [--frozen] [--player DEVICE=N]... [--log FILE]    SDL_VIDEO_DRIVER=dummy needs no display
#include <signal.h>
#include <sys/prctl.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "../src/menu.h"
#include "../src/watch.h"
#include "../src/window.h"
#include "xenia/base/cvar.h"
#include "xenia/base/logging.h"
#include "xenia/hid/input_system.h"
#include "xenia/hid/keyboard/keyboard_hid.h"
#include "xenia/hid/sdl/sdl_hid.h"

namespace {
volatile sig_atomic_t type_keys = 0, type_window_keys = 0;

struct Closing final : xe::ui::WindowListener {
  explicit Closing(pogue::AppContext& context) : context(context) {}
  void OnClosing(xe::ui::UIEvent&) override {
    std::puts("closed");
    context.QuitFromUIThread();
  }
  pogue::AppContext& context;
};

void Key(SDL_Window* window, SDL_Scancode code, SDL_Keymod mod, bool down) {
  SDL_Event event = {};
  event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  event.key.windowID = SDL_GetWindowID(window);
  event.key.scancode = code;
  event.key.mod = mod;
  event.key.down = down;
  SDL_PushEvent(&event);
}
}  // namespace

int main(int argc, char** argv) {
  prctl(PR_SET_PDEATHSIG, SIGKILL);
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  signal(SIGUSR1, [](int) { type_keys = 1; });
  signal(SIGUSR2, [](int) { type_window_keys = 1; });
  std::string players, log;
  bool only = false, stuck = false, frozen = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--only-players") {
      only = true;
    } else if (std::string(argv[i]) == "--stuck") {
      stuck = true;
    } else if (std::string(argv[i]) == "--frozen") {
      frozen = true;
    } else if (std::string(argv[i]) == "--player" && i + 1 < argc) {
      players += std::string(argv[++i]) + ";";
    } else if (std::string(argv[i]) == "--log" && i + 1 < argc) {
      log = argv[++i];
    }
  }
  std::string settings[] = {"test", "--device_players=" + players, only ? "--only_players=true" : "--only_players=false",
                            "--keybind_a=0x20", "--log_file=" + log};
  std::vector<char*> args;
  for (std::string& setting : settings) {
    args.push_back(setting.data());
  }
  args.push_back(nullptr);
  int count = int(std::size(settings));
  char** values = args.data();
  cvar::ParseLaunchArguments(count, values, "", {});
  if (!log.empty()) {
    // Several threads at once, with lines short and long
    xe::InitializeLogging("test");
    std::vector<std::thread> threads;
    for (int thread = 0; thread < 4; ++thread) {
      threads.emplace_back([thread] {
        for (int line = 0; line < 5000; ++line) {
          XELOGI("said {} {} {}", thread, line, std::string(line % 700, 'x'));
        }
      });
    }
    for (std::thread& thread : threads) {
      thread.join();
    }
    xe::FlushLog();
  }

  pogue::Menu menu("test");
  menu.on_action = [](const PogueOverlayAction& action) {
    if (action.type == POGUE_OVERLAY_MENU_OPENED) {
      std::puts("menu opened");
    } else if (action.type == POGUE_OVERLAY_MENU_CLOSED) {
      std::puts("menu closed");
    }
  };
  const bool keyboard = xe::hid::DeviceWanted("keyboard");
  pogue::GameWindow::SetApp("test", pogue::GameWindow::AppId(), true, &menu, only, keyboard);
  pogue::watch::Start({nullptr, pogue::GameWindow::WantsOut});
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return 1;
  }
  pogue::AppContext context;
  auto window = xe::ui::Window::Create(context, "test", 640, 480);
  Closing closing(context);
  window->AddListener(&closing);
  if (!window->Open()) {
    std::printf("no window: %s\n", SDL_GetError());
    return 1;
  }
  int windows_count = 0;
  SDL_Window** windows = SDL_GetWindows(&windows_count);
  SDL_Window* const mine = windows[0];
  SDL_free(windows);
  // Not in front of anything
  if (!pogue::InAnotherWindow()) {
    SDL_HideWindow(mine);
  }
  xe::hid::InputSystem input(window.get());
  for (auto create : {xe::hid::sdl::Create, xe::hid::keyboard::Create}) {
    if (create == xe::hid::keyboard::Create && !keyboard) {
      continue;
    }
    auto driver = create(window.get(), 0);
    if (!driver || XFAILED(driver->Setup())) {
      return 1;
    }
    input.AddDriver(std::move(driver));
  }
  input.Setup();

  uint32_t before[4] = {}, buttons[4] = {};
  int connected[4] = {-1, -1, -1, -1};
  uint32_t width = 0, height = 0;
  menu.on_update = [&] {
    if (width != window->GetActualPhysicalWidth() || height != window->GetActualPhysicalHeight()) {
      width = window->GetActualPhysicalWidth();
      height = window->GetActualPhysicalHeight();
      std::printf("size %ux%u\n", width, height);
    }
    if (type_window_keys) {
      type_window_keys = 0;
      Key(mine, SDL_SCANCODE_F11, SDL_KMOD_NONE, true);
      Key(mine, SDL_SCANCODE_F11, SDL_KMOD_NONE, false);
      Key(mine, SDL_SCANCODE_RETURN, SDL_KMOD_LALT, true);
      Key(mine, SDL_SCANCODE_RETURN, SDL_KMOD_LALT, false);
      std::puts("typed");
    }
    if (type_keys) {
      type_keys = 0;
      Key(mine, SDL_SCANCODE_LSHIFT, SDL_KMOD_LSHIFT, true);
      Key(mine, SDL_SCANCODE_ESCAPE, SDL_KMOD_LSHIFT, true);
      Key(mine, SDL_SCANCODE_ESCAPE, SDL_KMOD_LSHIFT, false);
      Key(mine, SDL_SCANCODE_LSHIFT, SDL_KMOD_NONE, false);
    }
    const auto lock = input.lock();
    for (uint32_t player = 0; player < 4; ++player) {
      xe::hid::X_INPUT_STATE state = {};
      const bool there = input.GetState(player, xe::hid::InputType::Controller | xe::hid::InputType::Keyboard, &state) == 0;
      if (int(there) != connected[player]) {
        connected[player] = there;
        std::printf("player %u %s\n", player + 1, there ? "has a device" : "has none");
      }
      buttons[player] = there ? uint32_t(uint16_t(state.gamepad.buttons)) : 0;
      if (buttons[player] != before[player]) {
        std::printf("player %u buttons %04x\n", player + 1, buttons[player]);
        // X rumbles
        if ((buttons[player] ^ before[player]) & 0x4000) {
          xe::hid::X_INPUT_VIBRATION rumble = {};
          rumble.left_motor_speed = buttons[player] & 0x4000 ? 0x8000 : 0;
          input.SetState(player, &rumble);
        }
        before[player] = buttons[player];
      }
    }
  };
  std::printf("ready, %s\n", SDL_GetKeyboardFocus() ? "in front" : "not in front");
  if (frozen) {
    // As when a picture doesn't get done: whether the window is closed is seen by another thread
    const pogue::watch::Away away;
    for (;;) {
      pause();
    }
  }
  if (stuck) {
    // As when the graphics card doesn't give the next picture
    for (;;) {
      pause();
    }
  }
  context.Run();
  pogue::watch::Ending();
  std::quick_exit(0);
}
