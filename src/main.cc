// xenia-pogue: xenia-edge with no interface of its own, for Pogue to run Xbox 360 games with.

#include <signal.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "content.h"
#include "crash.h"
#include "finder.h"
#include "games.h"
#include "menu.h"
#include "names.h"
#include "pogue_update.h"
#include "processor.h"
#include "third_party/fmt/include/fmt/format.h"
#include "third_party/rapidjson/include/rapidjson/prettywriter.h"
#include "third_party/rapidjson/include/rapidjson/stringbuffer.h"
#include "third_party/utfcpp/source/utf8.h"
#include "version.h"
#include "watch.h"
#include "window.h"
#include "words.h"
#include "xenia/apu/sdl/sdl_audio_system.h"
#include "xenia/apu/apu_flags.h"
#include "xenia/base/clock.h"
#include "xenia/base/cvar.h"
#include "xenia/base/logging.h"
#include "xenia/base/profiling.h"
#include "xenia/base/threading.h"
#include "xenia/emulator.h"
#include "xenia/gpu/command_processor.h"
#include "xenia/gpu/graphics_system.h"
#include "xenia/gpu/vulkan/vulkan_graphics_system.h"
#include "xenia/hid/input_system.h"
#include "xenia/hid/keyboard/keyboard_hid.h"
#include "xenia/hid/sdl/sdl_hid.h"
#include "xenia/kernel/kernel_state.h"
#include "xenia/kernel/xconfig.h"
#include "xenia/kernel/xam/content_manager.h"
#include "xenia/kernel/xam/profile_manager.h"
#include "xenia/kernel/xam/xam_module.h"
#include "xenia/kernel/xam/xam_state.h"
#include "xenia/net/packet_transport.h"
#include "xenia/ui/graphics_provider.h"
#include "xenia/ui/imgui_drawer.h"
#include "xenia/ui/immediate_drawer.h"
#include "xenia/ui/presenter.h"
#include "xenia/vfs/devices/host_path_file.h"

DECLARE_int32(draw_resolution_scale_x);
DECLARE_int32(network_tunnel_port);
DECLARE_bool(log_append);
DECLARE_path(log_file);
DECLARE_string(network_transport);
DECLARE_string(network_tunnel_address);

namespace fs = std::filesystem;

namespace pogue {

namespace {

// How long linked consoles may say nothing in the middle of a match, in milliseconds
constexpr uint64_t kLongestQuiet = 30000;
// How long others are looked for before the game uses the network, in milliseconds
constexpr uint64_t kGreetsAhead = 30000;

constexpr char kUsage[] =
    "xenia-pogue runs Xbox 360 games for Pogue.\n"
    "\n"
    "  xenia-pogue info PATH [--icons FOLDER]   the games at PATH, as JSON\n"
    "  xenia-pogue patches TITLE_ID HASH        the patches for that build of a game, as JSON\n"
    "  xenia-pogue content list PATH            the downloadable content and updates at PATH, as JSON\n"
    "  xenia-pogue content installed [TITLE_ID] those that are installed\n"
    "  xenia-pogue content install PATH         installs those at PATH: the files stay as they are\n"
    "  xenia-pogue content remove TITLE_ID FILE removes an installed one\n"
    "      --discs          with list: also those on the discs at PATH, which can be images\n"
    "      --game GAME      with list and install: whether they fit the game there\n"
    "      --progress       with install: how far it is\n"
    "  xenia-pogue controllers                  the controllers plugged in, as JSON\n"
    "  xenia-pogue launch PATH [OPTION...]      runs a game until it is closed\n"
    "      --title NAME         the window's title\n"
    "      --disc PATH          a disc of the game's set, in order; once for each\n"
    "      --content PATH       downloadable content, an update or a disc with some, used from where it is; once for each\n"
    "      --patch NAME         turns a patch on\n"
    "      --no-patch NAME      turns off one that is on by itself\n"
    "      --player DEVICE=N    gives a controller's id, or keyboard, to player N; the rest are player 1's\n"
    "      --only-players       leaves every device that no --player names alone, and hears the others with another\n"
    "                           window in front\n"
    "      --windowed           starts in a window rather than fullscreen\n"
    "      --set NAME=VALUE     system_link=off, internet=on, lan_peers=ADDRESS,ADDRESS, player_name=NAME or one of xenia's\n"
    "                           own settings\n"
    "  xenia-pogue settings                     what --set takes besides xenia's own settings, as JSON\n"
    "  xenia-pogue version\n"
    "  xenia-pogue update                       gets the newest release and puts it in this one's place\n";

struct Launch {
  fs::path path;
  std::string title;
  std::vector<fs::path> discs;
  std::vector<fs::path> content;
  std::string patches;
  std::string no_patches;
  std::string players;
  std::string lan_peers;
  std::string player_name;
  std::vector<std::string> settings;
  bool windowed = false;
  bool only_players = false;
};

// xenia's settings start from the values Pogue wants, with no settings file; later ones win. Says which ones, for the log
std::vector<std::string> ApplySettings(const std::vector<std::string>& more) {
  const fs::path data = DataFolder();
  std::error_code error;
  fs::create_directories(data, error);
  std::vector<std::string> settings = {
      "xenia-pogue",
      "--log_file=" + (data / "log.txt").string(),
      "--log_to_stdout=false",
      // System Link, straight to the others
      "--network_transport=tunnel",
      "--network_live_local_only=true",
      // No word of shaders being made
      "--shader_status_overlay=false",
      // Twice the console's resolution where the graphics card is up to it
      "--draw_resolution_scale_x=0",
      "--user_language=" + std::to_string(int(SystemLanguage())),
      // Keys near the left hand, the right stick on the arrows
      "--keybind_a=0x20",
      "--keybind_b=C",
      "--keybind_x=R",
      "--keybind_y=F",
      "--keybind_left_shoulder=Q",
      "--keybind_right_shoulder=E",
      "--keybind_left_trigger=Z",
      "--keybind_right_trigger=X",
      "--keybind_left_thumb_up=W",
      "--keybind_left_thumb_left=A",
      "--keybind_left_thumb_down=S",
      "--keybind_left_thumb_right=D",
      "--keybind_left_thumb=0x10",
      "--keybind_right_thumb=V",
      "--keybind_dpad_up=I",
      "--keybind_dpad_left=J",
      "--keybind_dpad_down=K",
      "--keybind_dpad_right=L",
      "--keybind_start=0x0D 0x1B",
      "--keybind_back=0x09",
  };
  std::map<std::string, std::string> last;
  for (size_t i = 1; i < settings.size(); ++i) {
    last[settings[i].substr(0, settings[i].find('='))] = settings[i];
  }
  for (const std::string& setting : more) {
    last["--" + setting.substr(0, setting.find('='))] = "--" + setting;
  }
  settings.resize(1);
  for (auto& [name, setting] : last) {
    settings.push_back(setting);
  }
  std::vector<char*> args;
  for (std::string& setting : settings) {
    args.push_back(setting.data());
  }
  args.push_back(nullptr);
  int count = int(settings.size());
  char** values = args.data();
  cvar::ParseLaunchArguments(count, values, "", {});
  return {settings.begin() + 1, settings.end()};
}

// What made this log and how it was set, on one line. A file is named without its folders
std::string RunLine(const Launch& launch, const std::vector<std::string>& settings) {
  std::string line = fmt::format("xenia-pogue {} (xenia-edge {}){}", XENIA_POGUE_VERSION, XE_BUILD_COMMIT_SHORT,
                                 launch.windowed ? ", windowed" : "");
  if (!launch.lan_peers.empty()) {
    line += ", lan_peers given";
  }
  for (const std::string& setting : settings) {
    const size_t value = setting.find('=') + 1;
    line += " ";
    if (value && value < setting.size() && setting[value] == '/') {
      line += setting.substr(0, value) + fs::path(setting.substr(value)).filename().string();
    } else {
      line += setting;
    }
  }
  for (char& c : line) {
    // (the names of patches are kept apart by one)
    if (c == '\x1F') {
      c = ';';
    } else if (uint8_t(c) < ' ') {
      c = ' ';
    }
  }
  return line;
}

// The run before this one is kept beside it
void KeepLastLog() {
  if (!cvars::log_append) {
    std::error_code error;
    fs::rename(cvars::log_file, cvars::log_file.parent_path() / "log.old.txt", error);
  }
}

// When a game that was paused went on, to finish what it was saving
std::atomic<uint64_t> saving_since{0};

class Game {
 public:
  explicit Game(Launch launch) : launch_(std::move(launch)) {}

  int Run() {
    const char* given = std::getenv("POGUE_OVERLAY_TITLE");
    name_ = !launch_.title.empty() ? launch_.title : given && *given ? given : launch_.path.stem().string();
    const std::string& name = name_;
    menu_ = std::make_unique<Menu>(launch_.title);
    if (!menu_->titled()) {
      menu_->SetTitle(name);
    }
    menu_->on_action = [this](const PogueOverlayAction& action) { DoAction(action); };
    menu_->on_update = [this] { Pause(); };
    const bool keyboard = xe::hid::DeviceWanted("keyboard");
    GameWindow::SetApp(name.c_str(), GameWindow::AppId(), launch_.windowed, menu_.get(), launch_.only_players, keyboard);
    watch::Start({[] { return xe::vfs::HostPathFile::IsSaving(saving_since); }, GameWindow::WantsOut});
    if (!SDL_Init(SDL_INIT_VIDEO)) {
      PrintError(fmt::format("no window could be opened: {}", SDL_GetError()));
      return 1;
    }
    LoadVolume();
    xe::Profiler::Initialize();
    xe::Profiler::ThreadEnter("Main");
    host::InitFeatureFlags();
    context_ = std::make_unique<AppContext>();
    const fs::path data = DataFolder();
    emulator_ = std::make_unique<xe::Emulator>("", data, data / "content", data / "cache_host");
    window_ = xe::ui::Window::Create(*context_, name, 1280, 720);
    TranslateWindows();
    drawer_ = std::make_unique<xe::ui::ImGuiDrawer>(window_.get(), 1);
    window_->AddListener(&listener_);
    if (!window_->Open()) {
      PrintError(fmt::format("no window could be opened: {}", SDL_GetError()));
      return 1;
    }
    // The graphics card alone doesn't say it: in a part of the screen the console's own resolution has as many pixels as are seen
    if (cvars::draw_resolution_scale_x == 0 && InAnotherWindow() &&
        std::min(window_->GetActualPhysicalWidth() * 9, window_->GetActualPhysicalHeight() * 16) <= 1280 * 9) {
      cvars::draw_resolution_scale_x = 1;
    }
    std::thread(&Game::Emulate, this).detach();
    context_->Run();
    watch::Ending();
    FinishSaves();
    // (with a window to draw in, the graphics are there until this thread lets go of them)
    if (presenter_) {
      emulator_->graphics_system()->command_processor()->SaveDriverCache();
    }
    watch::Ending();
    // As xenia does: its threads can't all be stopped
    xe::FlushLog();
    std::quick_exit(0);
  }

 private:
  struct Listener final : xe::ui::WindowListener {
    explicit Listener(Game& game) : game(game) {}
    void OnClosing(xe::ui::UIEvent& e) override { game.context_->QuitFromUIThread(); }
    Game& game;
  };

  void Emulate() {
    xe::threading::set_name("Emulator");
    xe::Profiler::ThreadEnter("Emulator");
    if (XFAILED(emulator_->Setup(
            window_.get(), drawer_.get(), true, xe::apu::sdl::SDLAudioSystem::Create,
            [] { return std::make_unique<xe::gpu::vulkan::VulkanGraphicsSystem>(); }, CreateInput))) {
      xe::FatalError("the game's memory could not be set up");
    }
    emulator_->MountStandardDrives();
    SignIn();
    StartNames();

    emulator_->on_launch.AddListener([this](uint32_t, std::string_view title) {
      context_->CallInUIThread([this, title = std::string(title)] {
        ConnectWindow();
        if (!menu_->titled() && !title.empty()) {
          name_ = title;
          window_->SetTitle(title);
          menu_->SetTitle(title);
        }
      });
    });
    // A game that starts another part of itself has everything set up again
    emulator_->on_title_closing.AddListener(
        [this] { InWindowThread([this] { drawer_->ClearDialogs(); }); });
    emulator_->on_before_shutdown.AddListener([this] {
      InWindowThread([this] {
        drawer_->ClearNotifications();
        DisconnectWindow();
      });
    });
    const auto quit = [this] {
      context_->RequestDeferredQuit();
      return true;
    };
    emulator_->set_on_exit_to_dashboard(quit);
    emulator_->set_on_power_off(quit);
    emulator_->set_disc_provider([this](uint32_t) {
      std::vector<xe::Emulator::TitleDisc> discs;
      for (const fs::path& disc : launch_.discs) {
        discs.push_back({fmt::format("Disc {}", discs.size() + 1), disc});
      }
      return discs;
    });

    if (auto xam = emulator_->kernel_state()->GetKernelModule<xe::kernel::xam::XamModule>("xam.xex")) {
      xam->loader_data().host_path = launch_.path.string();
    }
    std::vector<xe::kernel::xam::ContentManager::LoosePackage> packages;
    for (Package& package : Packages(launch_.content)) {
      packages.push_back({std::move(package.path), std::move(package.file), package.title_id, xe::XContentType(package.type), std::move(package.disc),
                          package.entry});
    }
    emulator_->kernel_state()->content_manager()->SetLoosePackages(std::move(packages));
    if (XFAILED(emulator_->SetupSubsystems())) {
      xe::FatalError("the graphics card or the sound could not be used");
    }
    context_->CallInUIThreadSynchronous([this] { ConnectWindow(); });
    if (XFAILED(emulator_->LaunchPath(launch_.path))) {
      xe::FatalError("the game could not be started");
    }
    emulator_->WaitUntilExit();
    context_->RequestDeferredQuit();
  }

  // Before something is taken apart. Once the program is ending it stays, as that still uses it
  void InWindowThread(std::function<void()> function) {
    if (!context_->CallInUIThreadSynchronous(std::move(function))) {
      for (;;) {
        pause();
      }
    }
  }

  void DoAction(const PogueOverlayAction& action) {
    xe::hid::InputSystem* input = emulator_->input_system();
    switch (action.type) {
      case POGUE_OVERLAY_MENU_OPENED:
        // The game sees nothing held, then nothing of what closed the menu
        if (input) {
          input->AddUIInputBlocker();
          blocked_ = true;
        }
        break;
      case POGUE_OVERLAY_MENU_CLOSED:
        if (blocked_) {
          input->RemoveUIInputBlocker();
          blocked_ = false;
        }
        break;
      case POGUE_OVERLAY_SET_PAUSED:
        menu_pauses_ = action.a;
        Pause();
        break;
      case POGUE_OVERLAY_SET_VOLUME:
        xe::apu::SetVolume(uint32_t(action.a));
        if (volume_kept_) {
          std::ofstream(DataFolder() / "volume") << action.a;
        }
        break;
      case POGUE_OVERLAY_SCREENSHOT:
        menu_->ScreenshotTaken(TakeScreenshot());
        break;
      case POGUE_OVERLAY_QUIT:
        window_->RequestClose();
        break;
      default:
        break;
    }
  }

  // The menu pauses the game, but not one played with other consoles, which don't wait. A match may be quiet for a while, as
  // between two maps, and it may start or end while the menu is open
  void Pause() {
    const bool linked = xe::net::secure::TalkingToOthers(kLongestQuiet);
    if (linked != linked_) {
      linked_ = linked;
      names_playing(linked);
      XELOGI("System Link: {} other consoles", linked ? "playing with" : "no longer playing with");
    }
    const bool pause = menu_pauses_ && !linked;
    if (pause == paused_) {
      return;
    }
    paused_ = pause;
    // Threads of the game may hold what this waits for
    const watch::Away away;
    xe::Clock::SetGuestPaused(pause);
    xe::hid::InputSystem* input = emulator_->input_system();
    if (pause && input) {
      const auto lock = input->lock();
      for (uint32_t player = 0; player < xe::XUserMaxUserCount; ++player) {
        xe::hid::X_INPUT_VIBRATION still = {};
        input->SetState(player, &still);
      }
    }
  }

  // A game in the middle of saving gets to the end of it, unless it is one that always writes. In a pause it hasn't gone on
  void FinishSaves() {
    constexpr uint64_t kLongest = 3000;
    const uint64_t start = xe::vfs::HostPathFile::SavingClock();
    if (paused_ && xe::vfs::HostPathFile::HasUnfinished()) {
      saving_since = start;
      xe::Clock::SetGuestPaused(false);
    }
    while (xe::vfs::HostPathFile::IsSaving(saving_since) && xe::vfs::HostPathFile::SavingClock() - start < kLongest) {
      SDL_Delay(5);
    }
  }

  // As it was left in the menu, unless the launcher has set one
  void LoadVolume() {
    int volume = 100;
    for (const std::string& setting : launch_.settings) {
      if (setting.starts_with("volume=")) {
        volume_kept_ = false;
        volume = std::atoi(setting.c_str() + 7);
      }
    }
    if (volume_kept_) {
      std::ifstream file(DataFolder() / "volume");
      if (!(file >> volume)) {
        volume = 100;
      }
      volume = std::clamp(volume, 0, 100);
      xe::apu::SetVolume(uint32_t(volume));
    }
    menu_->SetVolume(std::clamp(volume, 0, 100));
  }

  // The game's picture alone, where the desktop keeps screenshots
  bool TakeScreenshot() {
    xe::ui::RawImage image;
    {
      const watch::Away away;
      if (!presenter_ || !presenter_->CaptureGuestOutput(image) || !image.width || !image.height) {
        return false;
      }
    }
    const char* folder = SDL_GetUserFolder(SDL_FOLDER_SCREENSHOTS);
    if (!folder) {
      folder = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
    }
    const fs::path in = folder ? fs::path(folder) : DataFolder() / "screenshots";
    std::error_code error;
    fs::create_directories(in, error);
    std::string name = utf8::replace_invalid(name_).substr(0, 200);
    name.resize(size_t(utf8::find_invalid(name.begin(), name.end()) - name.begin()));
    for (char& c : name) {
      if (c == '/' || uint8_t(c) < ' ') {
        c = '_';
      }
    }
    if (name.empty() || name[0] == '.') {
      name = "Game" + name;
    }
    char time[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(time, sizeof time, " %Y-%m-%d %H-%M-%S", std::localtime(&now));
    fs::path path = in / (name + time + ".png");
    for (int i = 2; fs::exists(path, error); ++i) {
      path = in / fmt::format("{}{} {}.png", name, time, i);
    }
    SDL_Surface* picture = SDL_CreateSurfaceFrom(int(image.width), int(image.height), SDL_PIXELFORMAT_RGBX32,
                                                 image.data.data(), int(image.stride));
    SDL_Surface* plain = picture ? SDL_ConvertSurface(picture, SDL_PIXELFORMAT_RGB24) : nullptr;
    const bool worked = plain && SDL_SavePNG(plain, path.c_str());
    SDL_DestroySurface(plain);
    SDL_DestroySurface(picture);
    if (!worked) {
      XELOGE("No screenshot written to {}: {}", path.string(), SDL_GetError());
    }
    return worked;
  }

  static std::vector<std::unique_ptr<xe::hid::InputDriver>> CreateInput(xe::ui::Window* window) {
    std::vector<std::unique_ptr<xe::hid::InputDriver>> drivers;
    for (auto create : {xe::hid::sdl::Create, xe::hid::keyboard::Create}) {
      if (create == xe::hid::keyboard::Create && !xe::hid::DeviceWanted("keyboard")) {
        continue;
      }
      auto driver = create(window, 0);
      if (driver && XSUCCEEDED(driver->Setup())) {
        drivers.push_back(std::move(driver));
      }
    }
    return drivers;
  }

  bool Plays(int slot) const {
    return !slot || launch_.players.find(fmt::format("={}", slot + 1)) != std::string::npos;
  }

  // Others on the network are told the players' names and tell theirs from now on, so that they are settled by the time the game
  // asks for them. That takes nothing from its start. Not before the players are signed in: the console's address is made from
  // the first one's profile when it is first asked for, and stays. Games may lock their saves with it
  void StartNames() {
    const auto mac = emulator_->kernel_state()->xconfig()->mac_address();
    const std::string folder = DataFolder().string();
    NamesSetup setup = {};
    setup.given = launch_.player_name.c_str();
    setup.folder = folder.c_str();
    setup.id = ConsoleNumber(mac);
    for (int slot = 0; slot < NAMES_PLAYERS; ++slot) {
      setup.players |= unsigned(Plays(slot)) << slot;
    }
    setup.log = [](const char* line) { XELOGI("Names: {}", line); };
    names_start(&setup);
    if (cvars::network_transport == "tunnel" && cvars::network_tunnel_address == "255.255.255.255" &&
        cvars::network_tunnel_port > 0 && cvars::network_tunnel_port <= 0xFFFF) {
      const auto port = uint16_t(cvars::network_tunnel_port);
      xe::net::secure::StartUdpTunnel(mac, port, {{0xFFFFFFFF, port}}, kGreetsAhead);
    }
  }

  static std::string NameOf(int slot) {
    char name[NAMES_LONGEST + 1];
    names_player(slot + 1, name);
    return name;
  }

  // Games keep saves by profile, so everyone given a controller has one, made the first time they play
  void SignIn() {
    auto* profiles = emulator_->kernel_state()->xam_state()->profile_manager();
    for (uint8_t slot = 0; slot < 4; ++slot) {
      if (!Plays(slot)) {
        continue;
      }
      const std::string name = fmt::format("Player {}", slot + 1);
      const auto find = [&]() -> uint64_t {
        for (const auto& [xuid, account] : *profiles->GetAccounts()) {
          if (account.GetGamertagString() == name) {
            return xuid;
          }
        }
        return 0;
      };
      uint64_t xuid = find();
      if (!xuid && profiles->CreateProfile(name, false)) {
        xuid = find();
      }
      if (xuid) {
        profiles->Login(xuid, slot, false);
        // The account keeps its own name, by which it is found the next time
        if (auto* profile = profiles->GetProfile(slot)) {
          profile->set_shown_name([slot, told = std::make_shared<std::string>()] {
            static std::mutex mutex;
            std::lock_guard lock(mutex);
            names_told();
            const std::string now = NameOf(slot);
            if (*told != now) {
              XELOGI("Names: the game is told that player {} is {}", slot + 1, now);
              *told = now;
            }
            return now;
          });
        }
      }
    }
  }

  void ConnectWindow() {
    auto* graphics = emulator_->graphics_system();
    xe::ui::Presenter* presenter = graphics ? graphics->presenter() : nullptr;
    if (!presenter || presenter == presenter_) {
      return;
    }
    DisconnectWindow();
    xe::ui::Presenter::GuestOutputPaintConfig paint;
    paint.SetAllowOverscanCutoff(true);
    paint.SetEffect(xe::ui::Presenter::GuestOutputPaintConfig::Effect::kFsr);
    presenter->SetGuestOutputPaintConfigFromUIThread(paint);
    window_->SetPresenter(presenter);
    presenter_ = presenter;
    immediate_ = graphics->provider()->CreateImmediateDrawer();
    if (immediate_) {
      immediate_->SetPresenter(presenter);
      drawer_->SetPresenterAndImmediateDrawer(presenter, immediate_.get());
      menu_->SetPresenter(presenter, immediate_.get());
    }
  }

  void DisconnectWindow() {
    menu_->SetPresenter(nullptr, nullptr);
    drawer_->SetPresenterAndImmediateDrawer(nullptr, nullptr);
    immediate_.reset();
    window_->SetPresenter(nullptr);
    presenter_ = nullptr;
  }

  Launch launch_;
  Listener listener_{*this};
  std::string name_;
  bool volume_kept_ = true;
  bool blocked_ = false;
  bool menu_pauses_ = false;
  bool paused_ = false;
  bool linked_ = false;
  std::unique_ptr<Menu> menu_;
  std::unique_ptr<AppContext> context_;
  std::unique_ptr<xe::Emulator> emulator_;
  std::unique_ptr<xe::ui::Window> window_;
  std::unique_ptr<xe::ui::ImGuiDrawer> drawer_;
  std::unique_ptr<xe::ui::ImmediateDrawer> immediate_;
  xe::ui::Presenter* presenter_ = nullptr;
};

int PrintControllers() {
  auto driver = xe::hid::sdl::Create(nullptr, 0);
  if (!driver || XFAILED(driver->Setup())) {
    PrintError("the controllers could not be read");
    return 1;
  }
  // The driver finds them on a thread of its own
  SDL_Delay(300);
  rapidjson::StringBuffer out;
  rapidjson::PrettyWriter<rapidjson::StringBuffer> json(out);
  json.StartArray();
  for (const auto& device : driver->EnumerateDevices()) {
    json.StartObject();
    json.Key("id");
    json.String(device.stable_id.c_str());
    json.Key("name");
    json.String(utf8::replace_invalid(device.display_name).c_str());
    json.EndObject();
  }
  json.EndArray();
  std::cout << out.GetString() << std::endl;
  std::quick_exit(0);
}

int PrintSettings() {
  struct Setting {
    const char* name;
    const char* standard;
    const char* list;  // what it takes, unless it is on or off
    const char* about;
  };
  constexpr Setting kSettings[] = {
      {"system_link", "on", nullptr,
       "Games with System Link find others on the networks this computer is on, VPNs too"},
      {"internet", "off", nullptr, "Games can use the internet: their own servers, where there are still some"},
      {"lan_peers", "", "HOST[:PORT],...",
       "Where else to look for them: addresses or names, separated by commas, each with :PORT if it isn't 36020"},
      {"only_players", "off", nullptr,
       "As --only-players: devices that no --player names are left alone, and the others are heard with another window in front"},
      {"player_name", "", "NAME",
       "What player 1 is called in games: up to 15 letters without accents, digits and single spaces, a letter first. Players 2 to 4 "
       "have their number after it, as in Ann 2. Without it a word is drawn from a list and kept"},
  };
  rapidjson::StringBuffer out;
  rapidjson::PrettyWriter<rapidjson::StringBuffer> json(out);
  json.SetIndent(' ', 2);
  json.StartArray();
  for (const Setting& setting : kSettings) {
    json.StartObject();
    json.Key("name");
    json.String(setting.name);
    json.Key("default");
    json.String(setting.standard);
    if (setting.list) {
      json.Key("list");
      json.String(setting.list);
    } else {
      json.Key("values");
      json.StartArray();
      json.String("on");
      json.String("off");
      json.EndArray();
    }
    json.Key("about");
    json.String(setting.about);
    json.EndObject();
  }
  json.EndArray();
  std::puts(out.GetString());
  return 0;
}

int Main(std::vector<std::string> args) {
  const auto usage = [] {
    std::fputs(kUsage, stderr);
    return 2;
  };
  if (args.empty()) {
    return usage();
  }
  const std::string command = args[0];
  if (command == "version") {
    std::puts(XENIA_POGUE_VERSION);
    return 0;
  }
  if (command == "update" && args.size() == 1) {
    PogueUpdate update{};
    update.name = "xenia-pogue";
    update.version = XENIA_POGUE_VERSION;
    return pogue_update(&update);
  }
  if (command == "settings" && args.size() == 1) {
    return PrintSettings();
  }
  if (command == "content") {
    const int status = Content({args.begin() + 1, args.end()});
    return status < 0 ? usage() : status;
  }
  Launch launch;
  fs::path icons;
  std::vector<std::string> rest;
  for (size_t i = 1; i < args.size(); ++i) {
    const std::string& arg = args[i];
    if (arg == "--windowed") {
      launch.windowed = true;
      continue;
    }
    if (arg == "--only-players") {
      launch.only_players = true;
      continue;
    }
    if (!arg.starts_with("--")) {
      rest.push_back(arg);
      continue;
    }
    if (++i == args.size()) {
      return usage();
    }
    const std::string& value = args[i];
    if (arg == "--title") {
      launch.title = value;
    } else if (arg == "--disc") {
      launch.discs.push_back(value);
    } else if (arg == "--content") {
      launch.content.push_back(value);
    } else if (arg == "--patch") {
      launch.patches += value + "\x1F";
    } else if (arg == "--no-patch") {
      launch.no_patches += value + "\x1F";
    } else if (arg == "--player") {
      launch.players += value + ";";
    } else if (arg == "--set" && value.starts_with("system_link=")) {
      if (value != "system_link=on" && value != "system_link=off") {
        return usage();
      }
      launch.settings.push_back(value.ends_with("on") ? "network_transport=tunnel" : "network_transport=off");
    } else if (arg == "--set" && value.starts_with("internet=")) {
      if (value != "internet=on" && value != "internet=off") {
        return usage();
      }
      launch.settings.push_back(value.ends_with("on") ? "internet=true" : "internet=false");
    } else if (arg == "--set" && value.starts_with("only_players=")) {
      if (value != "only_players=on" && value != "only_players=off") {
        return usage();
      }
      launch.only_players = value.ends_with("on");
    } else if (arg == "--set" && value.starts_with("lan_peers=")) {
      launch.lan_peers = value.substr(value.find('=') + 1);
    } else if (arg == "--set" && value.starts_with("player_name=")) {
      launch.player_name = value.substr(value.find('=') + 1);
      if (!launch.player_name.empty() && !xe::kernel::xam::ProfileManager::IsGamertagValid(launch.player_name)) {
        return usage();
      }
    } else if (arg == "--set") {
      launch.settings.push_back(value);
    } else if (arg == "--icons") {
      icons = value;
    } else {
      return usage();
    }
  }
  if (!launch.players.empty()) {
    launch.settings.push_back("device_players=" + launch.players);
  }
  if (launch.only_players) {
    launch.settings.push_back("only_players=true");
  }
  if (!launch.patches.empty()) {
    launch.settings.push_back("enabled_patches=" + launch.patches);
  }
  if (!launch.no_patches.empty()) {
    launch.settings.push_back("disabled_patches=" + launch.no_patches);
  }
  const std::vector<std::string> settings = ApplySettings(launch.settings);
  xe::net::secure::SetPeerFinder(MakeFinder(launch.lan_peers));

  if (command == "info" && rest.size() == 1) {
    return PrintGames(rest[0], icons);
  }
  if (command == "patches" && rest.size() == 2) {
    return PrintPatches(uint32_t(std::strtoul(rest[0].c_str(), nullptr, 16)), std::strtoull(rest[1].c_str(), nullptr, 16));
  }
  if (command == "controllers" && rest.empty()) {
    return PrintControllers();
  }
  if (command == "launch" && rest.size() == 1) {
    std::error_code error;
    launch.path = fs::absolute(rest[0], error);
    if (fs::exists(launch.path / "default.xex", error)) {
      launch.path /= "default.xex";
    }
    if (!fs::exists(launch.path, error)) {
      PrintError("the game's files are missing");
      return 1;
    }
    KeepLastLog();
    xe::InitializeLogging("xenia-pogue");
    XELOGI("{}", RunLine(launch, settings));
    crash::Install(cvars::log_file);
    return Game(std::move(launch)).Run();
  }
  return usage();
}

}  // namespace

}  // namespace pogue

int main(int argc, char** argv) {
  signal(SIGPIPE, SIG_IGN);
  const int result = pogue::Main({argv + 1, argv + argc});
  std::fflush(stdout);
  std::quick_exit(result);
}
