#include "menu.h"

#include <algorithm>
#include <array>

#include "watch.h"
#include "window.h"
#include "xenia/base/logging.h"
#include "xenia/hid/input_system.h"

namespace pogue {

using xe::ui::ImmediateTextureFilter;
using xe::ui::ImmediateVertex;

namespace {

// Above xenia's own messages
constexpr size_t kZOrder = 2;

// 255 / alpha in 16.16, as xenia draws colours that aren't multiplied by their alpha
constexpr auto kByAlpha = [] {
  std::array<uint32_t, 256> table{};
  for (uint32_t alpha = 1; alpha < 256; ++alpha) {
    table[alpha] = (255u * 65536u + alpha / 2) / alpha;
  }
  return table;
}();

}  // namespace

Menu::Menu(const std::string& title) {
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  if (!title.empty()) {
    settings.title = title.c_str();
  }
  titled_ = settings.title && *settings.title;
  has_icon_ = settings.icon && *settings.icon;
  if (InAnotherWindow()) {
    settings.bar = false;
  }
  settings.log = [](void*, const char* line) { XELOGW("Menu: {}", line); };
  overlay_ = pogue_overlay_new(&settings);
  pogue_overlay_set_screenshot(overlay_, true);
}

void Menu::ShareControllers(bool only_players) {
  xe::hid::device_heard = [helper = helper_](uint32_t joystick) { return pogue_overlay_sdl3_hears(helper, joystick); };
  if (!only_players) {
    return;
  }
  // (an empty list isn't none)
  const std::vector<std::string> controllers = xe::hid::NamedDevices();
  std::vector<const char*> ids;
  for (const std::string& id : controllers) {
    ids.push_back(id.c_str());
  }
  ids.push_back(nullptr);
  pogue_overlay_sdl3_give(helper_, ids.data(), int(controllers.size()));
}

void Menu::SetIcon(SDL_Surface* icon) {
  if (has_icon_) {
    return;
  }
  // In rows with nothing between them
  std::vector<uint8_t> pixels(size_t(icon->w) * icon->h * 4);
  if (SDL_ConvertPixels(icon->w, icon->h, icon->format, icon->pixels, icon->pitch, SDL_PIXELFORMAT_RGBA32,
                        pixels.data(), icon->w * 4)) {
    pogue_overlay_set_icon(overlay_, icon->w, icon->h, pixels.data());
  }
}

float Menu::CloseButton(int width, float& left) const {
  constexpr float kBar = 32, kButton = 46;  // before the bar's scale
  const float bar = float(pogue_overlay_bar_height(overlay_));
  left = float(width) - bar * kButton / kBar;
  return bar > 0 && pogue_overlay_spot(overlay_, float(width) - 2, bar / 2) == POGUE_OVERLAY_SPOT_BUTTON ? bar : 0;
}

bool Menu::Upload(Layer& layer, const PogueOverlayLayer& from) {
  const bool anew = !layer.texture || layer.generation != from.generation;
  const int x = anew ? 0 : from.changed_x, y = anew ? 0 : from.changed_y;
  const int width = anew ? from.pixel_width : from.changed_width;
  const int height = anew ? from.pixel_height : from.changed_height;
  if (width <= 0 || height <= 0) {
    return false;
  }
  const auto convert = [&](int x, int y, int width, int height) {
    pixels_.resize(size_t(width) * height * 4);
    uint8_t* to = pixels_.data();
    for (int row = 0; row < height; ++row) {
      const uint32_t* line = from.pixels + size_t(y + row) * from.pixel_width + x;
      for (int i = 0; i < width; ++i, to += 4) {
        const uint32_t pixel = line[i], by = kByAlpha[pixel >> 24];
        const auto part = [&](int shift) {
          return uint8_t(std::min<uint32_t>(((pixel >> shift & 0xFF) * by + 0x8000) >> 16, 255));
        };
        to[0] = part(16);
        to[1] = part(8);
        to[2] = part(0);
        to[3] = uint8_t(pixel >> 24);
      }
    }
  };
  convert(x, y, width, height);
  if (!anew && drawer_->UpdateTexture(layer.texture.get(), x, y, width, height, pixels_.data(),
                                      size_t(width) * 4)) {
    return true;
  }
  if (!anew) {
    convert(0, 0, from.pixel_width, from.pixel_height);
  }
  layer.texture = drawer_->CreateTexture(from.pixel_width, from.pixel_height,
                                         ImmediateTextureFilter::kLinear, false, pixels_.data());
  layer.generation = from.generation;
  return true;
}

void Menu::Update() {
  pogue_overlay_sdl3_update(helper_);
  PogueOverlayAction action;
  while (pogue_overlay_sdl3_next_action(helper_, &action)) {
    if (on_action) {
      on_action(action);
    }
  }
  if (on_update) {
    on_update();
  }
  if (!presenter_ || !drawer_) {
    return;
  }
  // What is drawn with may have to wait for the graphics card
  const watch::Away away;
  int x, y, width, height;
  pogue_overlay_picture_rect(overlay_, &x, &y, &width, &height);
  auto paint = presenter_->GetGuestOutputPaintConfigFromUIThread();
  paint.SetTopInset(uint32_t(std::max(y, 0)));
  presenter_->SetGuestOutputPaintConfigFromUIThread(paint);

  PogueOverlayLayer now[POGUE_OVERLAY_LAYER_COUNT];
  const int count = pogue_overlay_layers(overlay_, now);
  bool changed = false;
  for (int id = 0; id < POGUE_OVERLAY_LAYER_COUNT; ++id) {
    Layer& layer = layers_[id];
    const auto* from = std::find_if(now, now + count, [id](const auto& l) { return l.id == id; });
    const bool shown = from != now + count;
    if (layer.shown != shown) {
      layer.shown = shown;
      changed = true;
    }
    if (!shown) {
      // Its memory is only needed while it is seen
      layer.texture.reset();
      continue;
    }
    changed |= Upload(layer, *from);
    if (layer.x != from->x || layer.y != from->y || layer.width != from->width ||
        layer.height != from->height || layer.opacity != from->opacity) {
      layer.x = from->x;
      layer.y = from->y;
      layer.width = from->width;
      layer.height = from->height;
      layer.opacity = from->opacity;
      changed = true;
    }
  }
  if (!changed) {
    return;
  }
  // With nothing to draw, the game's pictures go to the screen without waiting for this thread
  if (drawing_ != (count > 0)) {
    drawing_ = count > 0;
    if (drawing_) {
      presenter_->AddUIDrawerFromUIThread(this, kZOrder);
    } else {
      presenter_->RemoveUIDrawerFromUIThread(this);
    }
  }
  presenter_->RequestUIPaintFromUIThread();
}

int Menu::NextUpdate() {
  const int change = pogue_overlay_next_change(overlay_);
  return change < 0 ? 100 : std::clamp(change, 1, 100);
}

void Menu::SetPresenter(xe::ui::Presenter* presenter, xe::ui::ImmediateDrawer* drawer) {
  if (presenter_ && drawing_) {
    presenter_->RemoveUIDrawerFromUIThread(this);
  }
  drawing_ = false;
  for (Layer& layer : layers_) {
    layer = {};
  }
  presenter_ = presenter;
  drawer_ = drawer;
}

void Menu::Draw(xe::ui::UIDrawContext& context) {
  if (!drawer_) {
    return;
  }
  drawer_->Begin(context, float(context.render_target_width()), float(context.render_target_height()));
  for (const Layer& layer : layers_) {
    if (!layer.shown || !layer.texture) {
      continue;
    }
    const float left = float(layer.x), top = float(layer.y);
    const float right = left + float(layer.width), bottom = top + float(layer.height);
    const uint32_t color =
        uint32_t(std::clamp(layer.opacity, 0.0f, 1.0f) * 255 + 0.5f) << 24 | 0xFFFFFF;
    const ImmediateVertex vertices[] = {
        {left, top, 0, 0, color},    {right, top, 1, 0, color},   {right, bottom, 1, 1, color},
        {left, top, 0, 0, color},    {right, bottom, 1, 1, color}, {left, bottom, 0, 1, color},
    };
    xe::ui::ImmediateDrawBatch batch;
    batch.vertices = vertices;
    batch.vertex_count = int(std::size(vertices));
    drawer_->BeginDrawBatch(batch);
    xe::ui::ImmediateDraw draw;
    draw.count = batch.vertex_count;
    draw.texture = layer.texture.get();
    drawer_->Draw(draw);
    drawer_->EndDrawBatch();
  }
  drawer_->End();
}

}  // namespace pogue
