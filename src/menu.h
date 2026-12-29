// The title bar and the menu over the game: pogue-overlay, drawn by xenia's presenter.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <pogue_overlay_sdl3.h>

#include "xenia/ui/immediate_drawer.h"
#include "xenia/ui/presenter.h"
#include "xenia/ui/ui_drawer.h"

namespace pogue {

// All of it is for the UI thread
class Menu final : public xe::ui::UIDrawer {
 public:
  // Title may be empty: the launcher's, or the game's once it is known
  explicit Menu(const std::string& title);

  bool titled() const { return titled_; }
  void SetTitle(const std::string& title) { pogue_overlay_set_title(overlay_, title.c_str()); }
  // The game's own, unless the launcher gave one
  void SetIcon(SDL_Surface* icon);
  void SetVolume(int percent) { pogue_overlay_set_volume(overlay_, percent); }
  void ScreenshotTaken(bool worked) { pogue_overlay_screenshot_result(overlay_, worked); }

  SDL_WindowFlags window_flags() { return pogue_overlay_sdl3_window_flags(overlay_); }
  void Attach(SDL_Window* window) { helper_ = pogue_overlay_sdl3_attach(overlay_, window); }
  // After that, and before SDL looks for controllers. The helper has SDL keep to those that are this copy's now, which with
  // only_players are those it was given
  void ShareControllers(bool only_players);
  // Whether the game must not see it
  bool HandleEvent(const SDL_Event& event) { return pogue_overlay_sdl3_event(helper_, &event); }
  bool HasInput() const { return pogue_overlay_has_input(overlay_); }
  // Where the title bar's button to close is, from that far to the right end and up to that height. Nothing without one
  float CloseButton(int width, float& left) const;

  // Between events: makes the pictures, and has them painted if they changed
  void Update();
  // In how many milliseconds Update has something to do
  int NextUpdate();
  // What there is to do besides the window's own
  std::function<void(const PogueOverlayAction&)> on_action;
  // Every Update, a tenth of a second apart at most
  std::function<void()> on_update;

  // Null before either goes
  void SetPresenter(xe::ui::Presenter* presenter, xe::ui::ImmediateDrawer* drawer);
  void Draw(xe::ui::UIDrawContext& context) override;

 private:
  struct Layer {
    std::unique_ptr<xe::ui::ImmediateTexture> texture;
    uint32_t generation = 0;
    int x = 0, y = 0, width = 0, height = 0;
    float opacity = 0;
    bool shown = false;
  };
  bool Upload(Layer& layer, const PogueOverlayLayer& from);

  PogueOverlay* overlay_;
  PogueOverlaySDL3* helper_ = nullptr;
  bool titled_;
  bool has_icon_;
  xe::ui::Presenter* presenter_ = nullptr;
  xe::ui::ImmediateDrawer* drawer_ = nullptr;
  bool drawing_ = false;  // the presenter has this to draw
  Layer layers_[POGUE_OVERLAY_LAYER_COUNT];
  std::vector<uint8_t> pixels_;
};

}  // namespace pogue
