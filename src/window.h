// The game's window, drawn in by xenia's Vulkan presenter: SDL3, with no menus or any other interface.
#pragma once

#include <atomic>
#include <cstdint>

#include "xenia/ui/window.h"
#include "xenia/ui/windowed_app_context.h"

struct SDL_Window;
union SDL_Event;

namespace pogue {

class Menu;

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

  // Called before the window opens
  static void SetApp(const char* name, const char* id, bool windowed, Menu* menu);

  void HandleEvent(const SDL_Event& event);
  // How many milliseconds may pass before Update
  int NextUpdate() const;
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
  void UpdateSize();
  void HandleKey(const SDL_Event& event);
  void UpdateFocus();

  SDL_Window* window_ = nullptr;
  std::atomic<bool> paint_requested_{false};
  std::atomic<uint64_t> paint_at_{0};
  bool focused_ = false;
  uint64_t mouse_moved_at_ = 0;
  bool mouse_hidden_ = false;
};

}  // namespace pogue
