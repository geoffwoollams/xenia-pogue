// The game's window, drawn in by xenia's Vulkan presenter: SDL3, with no menus or any other interface.
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include <SDL3/SDL_events.h>

#include "xenia/ui/window.h"
#include "xenia/ui/windowed_app_context.h"

namespace pogue {

class Menu;

// Whether the window is to be part of another program's, POGUE_WINDOW_PARENT (an X11 window's number). That program then decides
// where it is, how large, and when it has the keyboard
bool InAnotherWindow();

// Runs what xenia asks to have done on the UI thread, and the window's events.
class AppContext final : public xe::ui::WindowedAppContext {
 public:
  void Run();

 protected:
  void NotifyUILoopOfPendingFunctions() override;
  void PlatformQuitFromUIThread() override {}
};

class GameWindow final : public xe::ui::Window {
 public:
  GameWindow(xe::ui::WindowedAppContext& context, std::string_view title, uint32_t width, uint32_t height)
      : Window(context, title, width, height) {}
  ~GameWindow() override;

  // What the desktop knows the window by: POGUE_OVERLAY_APP_ID, the name of the game's own desktop entry, else "pogue-game".
  // Not Pogue's own, as its entry's picture would then stand for every game
  static const char* AppId();

  // Called before the window opens
  // only_players: controllers are the menu's once they are opened as a player's, and are heard with another window in front.
  // Without keyboard the keyboard, the mouse and touch do nothing
  static void SetApp(const char* name, const char* id, bool windowed, Menu* menu, bool only_players, bool keyboard);

  void HandleEvent(const SDL_Event& event);
  // How many milliseconds may pass before Update
  int NextUpdate() const;
  // For another thread, while this one is stuck in a picture (watch.h): whether the player wants out, by events that wait
  static bool WantsOut(uint64_t stuck);
  // Between events: paints if asked to, and hides an idle mouse pointer
  void Update();
  bool GetMousePosition(int32_t& x, int32_t& y) const override;

 protected:
  bool OpenImpl() override;
  void RequestCloseImpl() override;
  uint32_t GetLatestDpiImpl() const override;
  void ApplyNewFullscreen() override;
  void ApplyNewTitle() override;
  void LoadAndApplyIcon(const void* buffer, size_t size, bool can_apply) override;
  std::unique_ptr<xe::ui::Surface> CreateSurfaceImpl(
      xe::ui::Surface::TypeFlags allowed_types) override;
  void RequestPaintImpl() override;
  void RequestPaintAfterImpl(uint32_t milliseconds) override;

 private:
  bool EnterParent();
  void UpdateSize();
  void HandleKey(const SDL_Event& event);
  void UpdateFocus();

  SDL_Window* window_ = nullptr;
  std::atomic<bool> paint_requested_{false};
  std::atomic<uint64_t> paint_at_{0};
  bool focused_ = false;
  std::vector<SDL_JoystickID> new_pads_;
  uint64_t mouse_moved_at_ = 0;
  bool mouse_hidden_ = false;
};

}  // namespace pogue
