#include "window.h"

#include <X11/Xlib-xcb.h>
#include <X11/Xlib.h>
#include <xcb/xcb.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <string>

#include "menu.h"
#include "watch.h"
#include "xenia/base/logging.h"
#include "xenia/ui/menu_item.h"
#include "xenia/ui/surface_gnulinux.h"
#include "xenia/ui/virtual_key.h"

// SDL's own pointer to the function in libdecor, which draws the window's frame where the desktop doesn't. Null without libdecor
extern "C" int (*WAYLAND_libdecor_dispatch)(struct libdecor*, int timeout);

namespace pogue {

using xe::ui::KeyEvent;
using xe::ui::MouseEvent;
using xe::ui::Surface;
using xe::ui::VirtualKey;

namespace {

constexpr uint64_t kMouseIdleMs = 3000;

const char* app_id = nullptr;
bool start_windowed = false;
bool only_players = false;
bool launchers_icon = false;
bool has_keyboard = true;
Menu* menu = nullptr;
GameWindow* game_window = nullptr;

// The title bar's button to close, for WantsOut
std::atomic<float> close_left{0}, close_height{0};

// Our window in another program's, once it is there
::Window inside_as = 0;
std::atomic<bool> window_gone{false};
std::atomic<bool> x11_failed{false};

const char* Parent() {
  const char* parent = std::getenv("POGUE_WINDOW_PARENT");
  return parent && *parent ? parent : nullptr;
}

// By itself Xlib ends the program at the first error, such as when the other program has gone and taken our window with it
int WindowFailed(Display*, XErrorEvent* error) {
  x11_failed = true;
  if (inside_as && error->resourceid == inside_as && (error->error_code == BadWindow || error->error_code == BadDrawable)) {
    window_gone = true;
  }
  return 0;
}

bool SDLCALL SeeX11Event(void*, XEvent* event) {
  if (event->type == DestroyNotify && inside_as && event->xdestroywindow.window == inside_as) {
    window_gone = true;
  }
  return true;
}

int (*libdecor_dispatch)(struct libdecor*, int) = nullptr;

// SDL waits here for a new window's first event, without a time limit. If its thread for the pointer has read that event already,
// libdecor handles it and then waits for another, which doesn't come. SDL looks again each time this returns
int DispatchLibdecor(struct libdecor* context, int timeout) { return libdecor_dispatch(context, timeout < 0 ? 50 : timeout); }

void LimitLibdecor() {
  if (WAYLAND_libdecor_dispatch && WAYLAND_libdecor_dispatch != DispatchLibdecor) {
    libdecor_dispatch = WAYLAND_libdecor_dispatch;
    WAYLAND_libdecor_dispatch = DispatchLibdecor;
  }
}

void Wake() {
  SDL_Event event = {};
  event.type = SDL_EVENT_USER;
  SDL_PushEvent(&event);
}

// By a key's place on the board rather than its letter, so WASD stays together on every layout
VirtualKey KeyFor(SDL_Scancode code) {
  auto at = [](int base, int offset) { return VirtualKey(base + offset); };
  if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) {
    return at('A', code - SDL_SCANCODE_A);
  }
  if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) {
    return at('1', code - SDL_SCANCODE_1);
  }
  if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) {
    return at(0x70, code - SDL_SCANCODE_F1);
  }
  if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9) {
    return at(0x61, code - SDL_SCANCODE_KP_1);
  }
  switch (code) {
    case SDL_SCANCODE_0: return VirtualKey('0');
    case SDL_SCANCODE_KP_0: return VirtualKey(0x60);
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return VirtualKey::kReturn;
    case SDL_SCANCODE_ESCAPE: return VirtualKey::kEscape;
    case SDL_SCANCODE_BACKSPACE: return VirtualKey::kBack;
    case SDL_SCANCODE_TAB: return VirtualKey::kTab;
    case SDL_SCANCODE_SPACE: return VirtualKey::kSpace;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT: return VirtualKey::kShift;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL: return VirtualKey::kControl;
    case SDL_SCANCODE_LALT:
    case SDL_SCANCODE_RALT: return VirtualKey::kMenu;
    case SDL_SCANCODE_CAPSLOCK: return VirtualKey::kCapital;
    case SDL_SCANCODE_LEFT: return VirtualKey::kLeft;
    case SDL_SCANCODE_RIGHT: return VirtualKey::kRight;
    case SDL_SCANCODE_UP: return VirtualKey::kUp;
    case SDL_SCANCODE_DOWN: return VirtualKey::kDown;
    case SDL_SCANCODE_PAGEUP: return VirtualKey::kPrior;
    case SDL_SCANCODE_PAGEDOWN: return VirtualKey::kNext;
    case SDL_SCANCODE_HOME: return VirtualKey::kHome;
    case SDL_SCANCODE_END: return VirtualKey::kEnd;
    case SDL_SCANCODE_INSERT: return VirtualKey::kInsert;
    case SDL_SCANCODE_DELETE: return VirtualKey::kDelete;
    case SDL_SCANCODE_KP_MULTIPLY: return VirtualKey(0x6A);
    case SDL_SCANCODE_KP_PLUS: return VirtualKey(0x6B);
    case SDL_SCANCODE_KP_MINUS: return VirtualKey(0x6D);
    case SDL_SCANCODE_KP_PERIOD: return VirtualKey(0x6E);
    case SDL_SCANCODE_KP_DIVIDE: return VirtualKey(0x6F);
    case SDL_SCANCODE_SEMICOLON: return VirtualKey(0xBA);
    case SDL_SCANCODE_EQUALS: return VirtualKey(0xBB);
    case SDL_SCANCODE_COMMA: return VirtualKey(0xBC);
    case SDL_SCANCODE_MINUS: return VirtualKey(0xBD);
    case SDL_SCANCODE_PERIOD: return VirtualKey(0xBE);
    case SDL_SCANCODE_SLASH: return VirtualKey(0xBF);
    case SDL_SCANCODE_GRAVE: return VirtualKey(0xC0);
    case SDL_SCANCODE_LEFTBRACKET: return VirtualKey(0xDB);
    case SDL_SCANCODE_BACKSLASH: return VirtualKey(0xDC);
    case SDL_SCANCODE_RIGHTBRACKET: return VirtualKey(0xDD);
    case SDL_SCANCODE_APOSTROPHE: return VirtualKey(0xDE);
    default: return VirtualKey::kNone;
  }
}

MouseEvent::Button ButtonFor(uint8_t button) {
  switch (button) {
    case SDL_BUTTON_LEFT: return MouseEvent::Button::kLeft;
    case SDL_BUTTON_RIGHT: return MouseEvent::Button::kRight;
    case SDL_BUTTON_MIDDLE: return MouseEvent::Button::kMiddle;
    default: return MouseEvent::Button::kNone;
  }
}

bool IsKeyboardOrPointer(uint32_t type) {
  return (type >= SDL_EVENT_KEY_DOWN && type < SDL_EVENT_JOYSTICK_AXIS_MOTION) ||
         (type >= SDL_EVENT_FINGER_DOWN && type <= SDL_EVENT_FINGER_CANCELED) ||
         (type >= SDL_EVENT_PEN_PROXIMITY_IN && type <= SDL_EVENT_PEN_AXIS);
}

}  // namespace

bool InAnotherWindow() { return Parent(); }

void AppContext::NotifyUILoopOfPendingFunctions() { Wake(); }

void AppContext::Run() {
  while (!HasQuitFromUIThread()) {
    SDL_Event event;
    bool any = SDL_WaitEventTimeout(&event, game_window ? game_window->NextUpdate() : 100);
    while (any && !HasQuitFromUIThread()) {
      if (game_window) {
        game_window->HandleEvent(event);
      }
      any = SDL_PollEvent(&event);
    }
    ExecutePendingFunctionsFromUIThread();
    if (window_gone.exchange(false) && game_window && !HasQuitFromUIThread()) {
      game_window->RequestClose();
    }
    if (game_window && !HasQuitFromUIThread()) {
      game_window->Update();
    }
  }
}

const char* GameWindow::AppId() {
  static const std::string id = [] {
    const char* given = std::getenv("POGUE_OVERLAY_APP_ID");
    const std::string said = given ? given : "";
    const bool fits = !said.empty() && said.size() <= 200 && std::all_of(said.begin(), said.end(), [](unsigned char c) {
      return std::isalnum(c) || c == '.' || c == '-' || c == '_';
    });
    return fits ? said : std::string("pogue-game");
  }();
  return id.c_str();
}

void GameWindow::SetApp(const char* name, const char* id, bool windowed, Menu* over, bool only, bool keyboard) {
  menu = over;
  app_id = id;
  start_windowed = windowed;
  only_players = only;
  has_keyboard = keyboard;
  if (only) {
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE);
  }
  SDL_SetAppMetadata(name, nullptr, id);
}

GameWindow::~GameWindow() {
  EnterDestructor();
  if (game_window == this) {
    game_window = nullptr;
  }
  if (window_) {
    SDL_DestroyWindow(window_);
  }
}

// Before the window is ever seen
bool GameWindow::EnterParent() {
  char* end = nullptr;
  const ::Window parent = std::strtoul(Parent(), &end, 10);
  if (!parent || *end) {
    return SDL_SetError("POGUE_WINDOW_PARENT isn't a window's number: %s", Parent());
  }
  const SDL_PropertiesID props = SDL_GetWindowProperties(window_);
  auto* display = static_cast<Display*>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
  const auto window = ::Window(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  if (!display || !window) {
    return SDL_SetError("POGUE_WINDOW_PARENT is for X11 only");
  }
  XSync(display, False);
  XSetErrorHandler(WindowFailed);
  x11_failed = false;
  XReparentWindow(display, window, parent, 0, 0);
  XSync(display, False);
  if (x11_failed) {
    return SDL_SetError("there is no window %lu to be in", parent);
  }
  inside_as = window;
  SDL_SetX11EventHook(SeeX11Event, nullptr);
  return true;
}

bool GameWindow::OpenImpl() {
  const bool inside = InAnotherWindow();
  const bool fullscreen = !start_windowed && !inside;
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, GetTitle().c_str());
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, GetDesiredLogicalWidth());
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, GetDesiredLogicalHeight());
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, fullscreen);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN,
                         inside || menu->window_flags() & SDL_WINDOW_BORDERLESS);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, inside);
  // xenia makes the Vulkan surface itself
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
  LimitLibdecor();
  window_ = SDL_CreateWindowWithProperties(props);
  SDL_DestroyProperties(props);
  if (!window_) {
    XELOGE("SDL_CreateWindow: {}", SDL_GetError());
    return false;
  }
  if (inside && !EnterParent()) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    return false;
  }
  menu->Attach(window_);
  menu->ShareControllers(only_players);
  if (inside) {
    // It has its size from then on
    SDL_ShowWindow(window_);
  }
  SDL_SyncWindow(window_);
  game_window = this;
  OnDesiredFullscreenUpdate(fullscreen);
  UpdateSize();
  UpdateFocus();
  // The launcher's picture, and only without one the game's own
  const char* path = std::getenv("POGUE_OVERLAY_ICON");
  if (SDL_Surface* icon = path && *path ? SDL_LoadPNG(path) : nullptr) {
    launchers_icon = SDL_SetWindowIcon(window_, icon);
    SDL_DestroySurface(icon);
  }
  if (inside) {
    XELOGI("Window: in {}, {}x{}", Parent(), GetActualPhysicalWidth(), GetActualPhysicalHeight());
  }
  return true;
}

void GameWindow::RequestCloseImpl() {
  WindowDestructionReceiver receiver(this);
  OnBeforeClose(receiver);
  if (!receiver.IsWindowDestroyed()) {
    OnAfterClose();
  }
}

uint32_t GameWindow::GetLatestDpiImpl() const {
  const float scale = window_ ? SDL_GetWindowDisplayScale(window_) : 1.0f;
  return scale > 0 ? uint32_t(96 * scale) : 96;
}

void GameWindow::ApplyNewFullscreen() {
  if (!InAnotherWindow()) {
    SDL_SetWindowFullscreen(window_, IsFullscreen());
  }
}

void GameWindow::ApplyNewTitle() { SDL_SetWindowTitle(window_, GetTitle().c_str()); }

void GameWindow::LoadAndApplyIcon(const void* buffer, size_t size, bool can_apply) {
  if (!window_ || !buffer) {
    return;
  }
  if (SDL_Surface* icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(buffer, size), true)) {
    menu->SetIcon(icon);
    if (!launchers_icon) {
      SDL_SetWindowIcon(window_, icon);
    }
    SDL_DestroySurface(icon);
  }
}

std::unique_ptr<Surface> GameWindow::CreateSurfaceImpl(Surface::TypeFlags allowed_types) {
  const SDL_PropertiesID props = SDL_GetWindowProperties(window_);
  if (allowed_types & Surface::kTypeFlag_WaylandWindow) {
    auto* display = static_cast<wl_display*>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr));
    auto* surface = static_cast<wl_surface*>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr));
    if (display && surface) {
      int width = 0, height = 0;
      SDL_GetWindowSizeInPixels(window_, &width, &height);
      return std::make_unique<xe::ui::WaylandWindowSurface>(display, surface, width, height);
    }
  }
  if (allowed_types & Surface::kTypeFlag_XcbWindow) {
    auto* display = static_cast<Display*>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
    const auto window = xcb_window_t(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
    if (display && window) {
      // A connection of its own: Vulkan uses it from other threads, which SDL's own can't take
      XSync(display, False);
      xcb_connection_t* connection = xcb_connect(DisplayString(display), nullptr);
      if (xcb_connection_has_error(connection)) {
        xcb_disconnect(connection);
        return nullptr;
      }
      return std::make_unique<xe::ui::XcbWindowSurface>(connection, window);
    }
  }
  return nullptr;
}

void GameWindow::RequestPaintImpl() {
  if (!paint_requested_.exchange(true)) {
    Wake();
  }
}

void GameWindow::RequestPaintAfterImpl(uint32_t milliseconds) {
  paint_at_ = SDL_GetTicks() + milliseconds;
}

int GameWindow::NextUpdate() const {
  // Short for the paints and the pointer that Update times
  return std::min(menu->NextUpdate(), 100);
}

bool GameWindow::WantsOut(uint64_t stuck) {
  constexpr uint64_t kFrozen = 10000;  // no disk or driver takes that long, so the menu won't open any more
  constexpr uint64_t kForMenu = 2500;
  static SDL_Event events[256];
  if (SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED) || window_gone) {
    return true;
  }
  const auto waiting = [](uint32_t type, uint32_t last) {
    return std::max(0, SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, type, last));
  };
  if (!game_window) {
    return false;
  }
  if (has_keyboard) {
    const float density = SDL_GetWindowPixelDensity(game_window->window_);
    for (int i = 0, count = waiting(SDL_EVENT_MOUSE_BUTTON_UP, SDL_EVENT_MOUSE_BUTTON_UP); i < count; ++i) {
      const SDL_MouseButtonEvent& button = events[i].button;
      if (button.button == SDL_BUTTON_LEFT && button.x * density >= close_left && button.y * density < close_height) {
        return true;
      }
    }
  }
  if (stuck < kFrozen) {
    return false;
  }
  // What opens the menu, where quitting is
  const uint64_t now = SDL_GetTicksNS();
  const auto waited = [now](uint64_t at) { return now >= at + kForMenu * 1'000'000; };
  if (has_keyboard) {
    for (int i = 0, count = waiting(SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN); i < count; ++i) {
      const SDL_KeyboardEvent& key = events[i].key;
      if (key.scancode == SDL_SCANCODE_ESCAPE && key.mod & SDL_KMOD_SHIFT && waited(key.timestamp)) {
        return true;
      }
    }
  }
  struct {
    SDL_JoystickID id;
    unsigned buttons;
  } held[16] = {};
  for (int i = 0, count = waiting(SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP); i < count; ++i) {
    const SDL_GamepadButtonEvent& button = events[i].gbutton;
    const unsigned bit = button.button == SDL_GAMEPAD_BUTTON_BACK ? 1 : button.button == SDL_GAMEPAD_BUTTON_EAST ? 2 : 0;
    const auto pad = std::find_if(std::begin(held), std::end(held), [&](const auto& each) { return !each.id || each.id == button.which; });
    if (!bit || pad == std::end(held)) {
      continue;
    }
    pad->id = button.which;
    pad->buttons = button.down ? pad->buttons | bit : pad->buttons & ~bit;
    if (pad->buttons == 3 && waited(button.timestamp)) {
      return true;
    }
  }
  return false;
}

void GameWindow::Update() {
  // Nobody but xenia's input opens them, and only those that are a player's
  std::erase_if(new_pads_, [](SDL_JoystickID id) {
    if (!SDL_GetGamepadFromID(id)) {
      return !SDL_IsGamepad(id);
    }
    SDL_Event added = {};
    added.type = SDL_EVENT_GAMEPAD_ADDED;
    added.gdevice.which = id;
    menu->HandleEvent(added);
    return true;
  });
  menu->Update();
  float left;
  close_height = menu->CloseButton(int(GetActualPhysicalWidth()), left);
  close_left = left;
  UpdateFocus();
  const uint64_t now = SDL_GetTicks();
  if (uint64_t at = paint_at_; at && now >= at) {
    paint_at_ = 0;
    paint_requested_ = true;
  }
  if (paint_requested_.exchange(false) && HasSurface()) {
    const watch::Away away;
    OnPaint(true);
  }
  if (!mouse_hidden_ && focused_ && now - mouse_moved_at_ > kMouseIdleMs) {
    mouse_hidden_ = true;
    SDL_HideCursor();
  }
}

bool GameWindow::GetMousePosition(int32_t& x, int32_t& y) const {
  if (!window_ || SDL_GetMouseFocus() != window_) {
    return false;
  }
  float mouse_x, mouse_y;
  SDL_GetMouseState(&mouse_x, &mouse_y);
  const float density = SDL_GetWindowPixelDensity(window_);
  x = int32_t(mouse_x * density);
  y = int32_t(mouse_y * density);
  return true;
}

void GameWindow::UpdateSize() {
  int width = 0, height = 0;
  SDL_GetWindowSizeInPixels(window_, &width, &height);
  WindowDestructionReceiver receiver(this);
  const watch::Away away;
  OnActualSizeUpdate(width, height, receiver);
}

// While the menu is open the game has no focus: it lets go of the keys it holds
void GameWindow::UpdateFocus() {
  const bool focused = (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) && !menu->HasInput();
  if (focused != focused_) {
    focused_ = focused;
    WindowDestructionReceiver receiver(this);
    OnFocusUpdate(focused, receiver);
  }
}

void GameWindow::HandleKey(const SDL_Event& event) {
  const SDL_KeyboardEvent& key = event.key;
  const bool alt = key.mod & SDL_KMOD_ALT;
  if (key.scancode == SDL_SCANCODE_F11 || (alt && key.scancode == SDL_SCANCODE_RETURN)) {
    if (key.down && !key.repeat && !InAnotherWindow()) {
      SetFullscreen(!IsFullscreen());
    }
    return;
  }
  const VirtualKey virtual_key = KeyFor(key.scancode);
  WindowDestructionReceiver receiver(this);
  auto make = [&](VirtualKey code) {
    return KeyEvent(this, code, 1, key.down ? key.repeat : true, key.mod & SDL_KMOD_SHIFT,
                    key.mod & SDL_KMOD_CTRL, alt, key.mod & SDL_KMOD_GUI);
  };
  if (virtual_key != VirtualKey::kNone) {
    KeyEvent e = make(virtual_key);
    if (key.down) {
      OnKeyDown(e, receiver);
    } else {
      OnKeyUp(e, receiver);
    }
    if (receiver.IsWindowDestroyed()) {
      return;
    }
  }
  // What the key types, for a game's own text boxes
  const SDL_Keycode typed = SDL_GetKeyFromScancode(key.scancode, key.mod, false);
  if (key.down && typed && typed < 0x10000 && !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
    KeyEvent e = make(VirtualKey(typed));
    OnKeyChar(e, receiver);
  }
}

void GameWindow::HandleEvent(const SDL_Event& event) {
  if (event.type == SDL_EVENT_MOUSE_MOTION) {
    mouse_moved_at_ = SDL_GetTicks();
    if (mouse_hidden_) {
      mouse_hidden_ = false;
      SDL_ShowCursor();
    }
  }
  if (!has_keyboard && IsKeyboardOrPointer(event.type)) {
    return;
  }
  if (only_players && event.type == SDL_EVENT_GAMEPAD_ADDED) {
    new_pads_.push_back(event.gdevice.which);
    return;
  }
  if (menu->HandleEvent(event)) {
    return;
  }
  WindowDestructionReceiver receiver(this);
  const float density = SDL_GetWindowPixelDensity(window_);
  switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      RequestClose();
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      UpdateSize();
      break;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      OnDesiredFullscreenUpdate(event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
      break;
    case SDL_EVENT_WINDOW_EXPOSED:
      RequestPaint();
      break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: {
      xe::ui::MonitorUpdateEvent e(this, false);
      OnMonitorUpdate(e);
      break;
    }
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
      xe::ui::UISetupEvent e(this);
      OnDpiChanged(e, receiver);
      break;
    }
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      UpdateFocus();
      break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      HandleKey(event);
      break;
    case SDL_EVENT_MOUSE_MOTION: {
      MouseEvent e(this, MouseEvent::Button::kNone, int32_t(event.motion.x * density),
                   int32_t(event.motion.y * density));
      OnMouseMove(e, receiver);
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      MouseEvent e(this, ButtonFor(event.button.button), int32_t(event.button.x * density),
                   int32_t(event.button.y * density));
      if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        OnMouseDown(e, receiver);
      } else {
        OnMouseUp(e, receiver);
      }
      break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
      MouseEvent e(this, MouseEvent::Button::kNone, int32_t(event.wheel.mouse_x * density),
                   int32_t(event.wheel.mouse_y * density),
                   int32_t(event.wheel.x * MouseEvent::kScrollPerDetent),
                   int32_t(event.wheel.y * MouseEvent::kScrollPerDetent));
      OnMouseWheel(e, receiver);
      break;
    }
    default:
      break;
  }
}

}  // namespace pogue

// What xenia leaves to each platform's own window code

namespace xe::ui {

std::unique_ptr<Window> Window::Create(WindowedAppContext& app_context, const std::string_view title,
                                       uint32_t desired_logical_width,
                                       uint32_t desired_logical_height) {
  return std::make_unique<pogue::GameWindow>(app_context, title, desired_logical_width,
                                             desired_logical_height);
}

std::unique_ptr<MenuItem> MenuItem::Create(Type type, const std::string& text,
                                           const std::string& hotkey,
                                           std::function<void()> callback) {
  return nullptr;
}

XcbWindowSurface::~XcbWindowSurface() { xcb_disconnect(connection_); }

bool XcbWindowSurface::GetSizeImpl(uint32_t& width_out, uint32_t& height_out) const {
  xcb_get_geometry_reply_t* reply =
      xcb_get_geometry_reply(connection_, xcb_get_geometry(connection_, window_), nullptr);
  if (!reply) {
    return false;
  }
  width_out = reply->width;
  height_out = reply->height;
  std::free(reply);
  return true;
}

WaylandWindowSurface::~WaylandWindowSurface() = default;

bool WaylandWindowSurface::GetSizeImpl(uint32_t& width_out, uint32_t& height_out) const {
  width_out = width_;
  height_out = height_;
  return width_ > 0 && height_ > 0;
}

}  // namespace xe::ui
