// SPDX-License-Identifier: Apache-2.0
// The window of the Oniro emulator: a device body around the guest's screen. The picture and the input go through
// QEMU's VNC server, so any QEMU will do. emulator_touch in the guest takes the left button as the finger, the wheel
// as the crown, the middle button as a crown press and the right button as Back.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <stdexcept>
#include <string>

#include "skin.h"
#include "vnc.h"

namespace {
constexpr int WIDTH_STEP = 16;
constexpr int FINGER = 1;
constexpr int PRESS = 2;
constexpr int BACK = 4;
constexpr int WHEEL_UP = 8;
constexpr int WHEEL_DOWN = 16;
constexpr float DRAG_UNITS = 16;                // travel on the crown for one click of the wheel
constexpr float DRAG_START = 4;                 // less is still a press
constexpr int LIT_PART = 50;                    // more than 1/50 of the pixels: not just QEMU's line of text
constexpr Uint64 CLICK_MS = 60;
constexpr Uint64 NOTE_MS = 1800;
constexpr Uint64 LABEL_MS = 500;
constexpr float ZOOM_STEP = 1.15F;
constexpr float MIN_ZOOM = 0.4F;
constexpr float MAX_ZOOM = 3;
constexpr float SCREEN_PART = 0.92F;            // of the desktop, at most, when the window opens
constexpr int KEY_POWER = 0xde;                 // PC set 1, 0x80 = the 0xe0 prefix
constexpr int KEY_HOME = 0xb2;                  // "WWW home"
constexpr int KEY_VOLUME_UP = 0xb0;
constexpr int KEY_VOLUME_DOWN = 0xae;

// PC set 1 codes for SDL_SCANCODE_A (4) to SDL_SCANCODE_UP (82); 0: not passed on.
constexpr Uint8 PC_CODES[] = {
    0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f,
    0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x1c, 0x01,
    0x0e, 0x0f, 0x39, 0x0c, 0x0d, 0x1a, 0x1b, 0x2b, 0x2b, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3a, 0x3b, 0x3c, 0x3d,
    0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58, 0, 0, 0, 0xd2, 0xc7, 0xc9, 0xd3, 0xcf, 0xd1, 0xcd, 0xcb,
    0xd0, 0xc8
};
constexpr Uint8 PC_MODIFIERS[] = { 0x1d, 0x2a, 0x38, 0xdb, 0x9d, 0x36, 0xb8, 0xdc };    // from SDL_SCANCODE_LCTRL

int PcCode(SDL_Scancode code)
{
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_UP) {
        return PC_CODES[code - SDL_SCANCODE_A];
    }
    if (code >= SDL_SCANCODE_LCTRL && code <= SDL_SCANCODE_RGUI) {
        return PC_MODIFIERS[code - SDL_SCANCODE_LCTRL];
    }
    return 0;
}

struct Options {
    std::string host = "127.0.0.1";
    int port = 0;
    std::string skin = "watch";
    std::string title = "Oniro Emulator";
    int screenWidth = 0;
    int screenHeight = 0;
    float zoom = 1;
    bool stats = false;
};

class App {
public:
    explicit App(const Options &options);
    ~App();
    void Run();

private:
    static SDL_HitTestResult SDLCALL HitTest(SDL_Window *window, const SDL_Point *at, void *self);
    void Handle(const SDL_Event &event);
    void HandleKey(const SDL_KeyboardEvent &key);
    void MouseDown(const SDL_MouseButtonEvent &event);
    void MouseUp(int button);
    void MouseMove(float x, float y);
    void Draw();
    void DrawScreen(const Item &item, float s);
    int Unpadded(int width) const;
    bool DrawTurned(SDL_Texture *texture, SDL_FRect to, int turns);
    void DrawImage(const Image &image, SDL_FRect box, float s, float alpha);
    const Image *Label(SDL_FRect &box);
    void DrawNote(const std::string &name, float s);
    void SetZoom(float zoom);
    void Resize(float zoom);
    float Fit() const;
    void Rotate(int turns);
    void UpdateOutline();
    SDL_FPoint Units(float x, float y) const;
    void Locate(SDL_FPoint at);
    void Hold(int mask);
    void Release(int mask);
    void ReleaseAll();
    void Turn(float clicks);
    void Action(const std::string &action, bool down);
    void Screenshot();
    void Note(const std::string &name);
    int Timeout() const;

    Options options_;
    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    SDL_Texture *picture_ = nullptr;
    std::unique_ptr<Skin> skin_;
    std::unique_ptr<Vnc> vnc_;
    Uint32 changeEvent_ = 0;
    std::atomic<bool> changePending_ { false };
    bool quit_ = false;
    bool dirty_ = true;
    bool lit_ = false;                          // the guest has drawn a picture since it was connected
    int turns_ = 0;                             // of the body, quarter turns to the left
    float zoom_ = 1;
    float shownZoom_ = 1;                       // the size the desktop gave the window
    int x_ = 0;                                 // in guest pixels
    int y_ = 0;
    int buttons_ = 0;
    const Item *held_ = nullptr;                // the button under the pressed mouse
    const Item *hover_ = nullptr;
    Uint64 hoverSince_ = 0;
    SDL_FRect label_ {};                        // the box of the label shown, or empty
    bool overHeld_ = false;
    float grabY_ = 0;
    bool turning_ = false;
    float travel_ = 0;
    float turned_ = 0;
    Uint64 clickEnd_ = 0;                       // when to let go of the crown after a click
    std::string note_;
    Uint64 noteEnd_ = 0;
};

App::App(const Options &options) : options_(options)
{
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(SDL_GetError());
    }
    window_ = SDL_CreateWindow(options_.title.c_str(), 400, 400,
        SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (window_ == nullptr || (renderer_ = SDL_CreateRenderer(window_, nullptr)) == nullptr) {
        throw std::runtime_error(SDL_GetError());
    }
    std::string directory = options_.skin;
    if (directory.find_first_of("/\\") == std::string::npos) {
        const char *base = SDL_GetBasePath();
        directory = std::string(base != nullptr ? base : "") + "skins/" + directory;
    }
    skin_ = std::make_unique<Skin>(directory, renderer_);

    float pixels = 1;                           // guest pixels per unit: the window opens at 1:1 if it fits
    if (options_.screenWidth > 0) {
        skin_->SetScreen(options_.screenWidth, options_.screenHeight);
        pixels = static_cast<float>(options_.screenWidth) / skin_->screen->box.w;
    }
    float unit = pixels * SDL_GetWindowDisplayScale(window_) / SDL_GetWindowPixelDensity(window_);
    SetZoom(std::min(options_.zoom * unit, Fit()));
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SetWindowHitTest(window_, HitTest, this);
    SDL_ShowWindow(window_);

    changeEvent_ = SDL_RegisterEvents(1);
    vnc_ = std::make_unique<Vnc>(options_.host, options_.port, [this] {
        if (!changePending_.exchange(true)) {
            SDL_Event event {};
            event.type = changeEvent_;
            SDL_PushEvent(&event);
        }
    });
}

App::~App()
{
    vnc_.reset();
    skin_.reset();
    SDL_DestroyTexture(picture_);
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

SDL_FPoint App::Units(float x, float y) const { return { x / shownZoom_, y / shownZoom_ }; }

// The body moves the window; the screen and the buttons take the mouse themselves.
SDL_HitTestResult SDLCALL App::HitTest(SDL_Window *, const SDL_Point *at, void *self)
{
    auto *app = static_cast<App *>(self);
    SDL_FPoint p = app->Units(static_cast<float>(at->x), static_cast<float>(at->y));
    const Item *item = app->skin_->At(p.x, p.y);
    return item != nullptr && item->kind == Item::Kind::IMAGE ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

// The zoom at which the window fills the desktop, with a margin.
float App::Fit() const
{
    SDL_Rect desktop;
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_), &desktop)) {
        return MAX_ZOOM;
    }
    return std::min(static_cast<float>(desktop.w) / skin_->width, static_cast<float>(desktop.h) / skin_->height) *
        SCREEN_PART;
}

void App::SetZoom(float zoom)
{
    zoom_ = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
    Resize(zoom_);
}

void App::Resize(float zoom)
{
    SDL_SetWindowSize(window_, static_cast<int>(std::lround(skin_->width * zoom)),
        static_cast<int>(std::lround(skin_->height * zoom)));
    SDL_SyncWindow(window_);
    UpdateOutline();
}

// Turns the body and tells the guest, whose accelerometer follows: emulator_touch counts the wheel clicks made
// while the middle button is down as quarter turns to the left, 4 being upright.
void App::Rotate(int turns)
{
    if (skin_->Has(Item::Kind::CROWN)) {
        return;
    }
    ReleaseAll();
    hover_ = nullptr;
    label_ = {};
    turns_ = (turns_ + turns + 4) % 4;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    SDL_GetWindowPosition(window_, &x, &y);
    SDL_GetWindowSize(window_, &w, &h);
    skin_->SetRotation(turns_);
    Resize(std::min(zoom_, Fit()));             // zoom_ stays, for when it is turned back
    int newW = 0;
    int newH = 0;
    SDL_GetWindowSize(window_, &newW, &newH);
    x += (w - newW) / 2;
    y += (h - newH) / 2;
    SDL_Rect desktop;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_), &desktop)) {
        x = std::max(desktop.x, std::min(x, desktop.x + desktop.w - newW));
        y = std::max(desktop.y, std::min(y, desktop.y + desktop.h - newH));
    }
    SDL_SetWindowPosition(window_, x, y);

    vnc_->Pointer(x_, y_, PRESS);
    for (int i = turns_ == 0 ? 4 : turns_; i > 0; i--) {
        vnc_->Pointer(x_, y_, PRESS | WHEEL_DOWN);
        vnc_->Pointer(x_, y_, PRESS);
    }
    vnc_->Pointer(x_, y_, 0);
}

// Cuts the window to the body: clicks beside it reach what is behind, also on desktops without transparency.
void App::UpdateOutline()
{
    int w = 0;
    int h = 0;
    SDL_GetWindowSize(window_, &w, &h);
    shownZoom_ = std::min(static_cast<float>(w) / skin_->width, static_cast<float>(h) / skin_->height);
    if (SDL_Surface *outline = skin_->Outline(w, h, label_)) {
        SDL_SetWindowShape(window_, outline);
        SDL_DestroySurface(outline);
    }
    dirty_ = true;
}

void App::Locate(SDL_FPoint at)
{
    int w = 0;
    int h = 0;
    vnc_->WithFrame([&](const uint8_t *, int fw, int fh) { w = fw; h = fh; });
    const SDL_FRect &box = skin_->screen->box;
    float u = (at.x - box.x) / box.w;
    float v = (at.y - box.y) / box.h;
    for (int i = 0; i < turns_; i++) {
        float across = u;
        u = 1 - v;
        v = across;
    }
    x_ = std::clamp(static_cast<int>(u * static_cast<float>(w)), 0, std::max(0, w - 1));
    y_ = std::clamp(static_cast<int>(v * static_cast<float>(h)), 0, std::max(0, h - 1));
}

void App::Hold(int mask) { buttons_ |= mask; vnc_->Pointer(x_, y_, buttons_); dirty_ = true; }

void App::Release(int mask)
{
    if ((buttons_ & mask) != 0) {
        buttons_ &= ~mask;
        vnc_->Pointer(x_, y_, buttons_);
        dirty_ = true;
    }
}

void App::ReleaseAll()
{
    Release(FINGER | PRESS | BACK);
    if (held_ != nullptr && held_->kind == Item::Kind::BUTTON) {
        Action(held_->action, false);
    }
    held_ = nullptr;
    clickEnd_ = 0;
    dirty_ = true;
}

// Positive clicks bring later rows into view, like a wheel turned down.
void App::Turn(float clicks)
{
    turned_ += clicks;
    travel_ += clicks;
    while (std::fabs(travel_) >= 1) {
        int mask = travel_ > 0 ? WHEEL_DOWN : WHEEL_UP;
        vnc_->Pointer(x_, y_, buttons_ | mask);
        vnc_->Pointer(x_, y_, buttons_);
        travel_ -= travel_ > 0 ? 1.0F : -1.0F;
    }
    dirty_ = true;
}

void App::Note(const std::string &name)
{
    note_ = name;
    noteEnd_ = SDL_GetTicks() + NOTE_MS;
    dirty_ = true;
}

void App::Screenshot()
{
    const char *folder = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
    if (folder == nullptr) {
        folder = SDL_GetUserFolder(SDL_FOLDER_HOME);
    }
    std::time_t now = std::time(nullptr);
    char name[64];
    std::strftime(name, sizeof(name), "oniro-%Y%m%d-%H%M%S.png", std::localtime(&now));
    std::string file = std::string(folder != nullptr ? folder : "") + name;
    bool saved = false;
    vnc_->WithFrame([&](const uint8_t *pixels, int w, int h) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(Unpadded(w), h, SDL_PIXELFORMAT_RGBX32, const_cast<uint8_t *>(pixels), w * 4);
        SDL_Surface *turned = s != nullptr ? SDL_RotateSurface(s, -90.0F * static_cast<float>(turns_)) : nullptr;
        saved = turned != nullptr && SDL_SavePNG(turned, file.c_str());
        SDL_DestroySurface(turned);
        SDL_DestroySurface(s);
    });
    if (saved) {
        SDL_Log("Screenshot: %s", file.c_str());
    } else {
        SDL_Log("Screenshot not saved: %s", SDL_GetError());
    }
    Note(saved ? "note_saved" : "note_save_failed");
}

// Keys of the device follow the mouse button; the others act when it is let go.
void App::Action(const std::string &action, bool down)
{
    if (action == "back") {
        down ? Hold(BACK) : Release(BACK);
    } else if (action == "power") {
        vnc_->Key(KEY_POWER, down);
    } else if (action == "home") {
        vnc_->Key(KEY_HOME, down);
    } else if (action == "volume_up") {
        vnc_->Key(KEY_VOLUME_UP, down);
    } else if (action == "volume_down") {
        vnc_->Key(KEY_VOLUME_DOWN, down);
    } else if (down || !overHeld_) {
        return;
    } else if (action == "screenshot") {
        Screenshot();
    } else if (action == "zoom_in") {
        SetZoom(zoom_ * ZOOM_STEP);
    } else if (action == "zoom_out") {
        SetZoom(zoom_ / ZOOM_STEP);
    } else if (action == "rotate_left") {
        Rotate(1);
    } else if (action == "rotate_right") {
        Rotate(-1);
    } else if (action == "minimize") {
        SDL_MinimizeWindow(window_);
    } else if (action == "close") {
        quit_ = true;
    }
}

void App::MouseDown(const SDL_MouseButtonEvent &event)
{
    float px = event.x;
    float py = event.y;
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0) {
        // SDL 3.4 drops the first position after a drag that ended outside the window: ask the server.
        int wx = 0;
        int wy = 0;
        SDL_GetWindowPosition(window_, &wx, &wy);
        SDL_GetGlobalMouseState(&px, &py);
        px -= static_cast<float>(wx);
        py -= static_cast<float>(wy);
    }
    SDL_FPoint at = Units(px, py);
    if (event.button == SDL_BUTTON_MIDDLE) {
        Hold(PRESS);
    } else if (event.button == SDL_BUTTON_RIGHT) {
        Hold(BACK);
    } else if (event.button == SDL_BUTTON_LEFT) {
        const Item *item = skin_->At(at.x, at.y);
        if (item == nullptr || item->kind == Item::Kind::IMAGE) {
            return;
        }
        held_ = item;
        overHeld_ = true;
        if (item->kind == Item::Kind::SCREEN) {
            Locate(at);
            Hold(FINGER);
        } else if (item->kind == Item::Kind::CROWN) {
            grabY_ = at.y;
            turning_ = false;
            travel_ = 0;
        } else {
            Action(item->action, true);
        }
        dirty_ = true;
    }
}

void App::MouseUp(int button)
{
    if (button == SDL_BUTTON_MIDDLE) {
        Release(PRESS);
    } else if (button == SDL_BUTTON_RIGHT) {
        Release(BACK);
    } else if (button == SDL_BUTTON_LEFT && held_ != nullptr) {
        const Item *item = held_;
        held_ = nullptr;                        // Action may replace the items
        dirty_ = true;
        if (item->kind == Item::Kind::SCREEN) {
            Release(FINGER);
        } else if (item->kind == Item::Kind::CROWN) {
            if (!turning_) {
                Hold(PRESS);
                clickEnd_ = SDL_GetTicks() + CLICK_MS;
            }
        } else {
            Action(std::string(item->action), false);
        }
    }
}

void App::MouseMove(float x, float y)
{
    SDL_FPoint at = Units(x, y);
    const Item *item = skin_->At(at.x, at.y);
    if (held_ == nullptr) {
        if (item != hover_) {
            hover_ = item;
            hoverSince_ = SDL_GetTicks();
            dirty_ = true;
        }
        return;
    }
    if (overHeld_ != (item == held_)) {
        overHeld_ = item == held_;
        dirty_ = true;
    }
    if (held_->kind == Item::Kind::SCREEN) {
        Locate(at);
        vnc_->Pointer(x_, y_, buttons_);
    } else if (held_->kind == Item::Kind::CROWN) {
        if (!turning_ && std::fabs(at.y - grabY_) < DRAG_START) {
            return;
        }
        turning_ = true;
        Turn((at.y - grabY_) / DRAG_UNITS);
        grabY_ = at.y;
    }
}

void App::HandleKey(const SDL_KeyboardEvent &key)
{
    bool command = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    if (command && key.down && !key.repeat) {
        switch (key.key) {
            case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: SetZoom(zoom_ * ZOOM_STEP); return;
            case SDLK_MINUS: case SDLK_KP_MINUS: SetZoom(zoom_ / ZOOM_STEP); return;
            case SDLK_LEFT: Rotate(1); return;
            case SDLK_RIGHT: Rotate(-1); return;
            case SDLK_S: Screenshot(); return;
            case SDLK_Q: case SDLK_W: quit_ = true; return;
            default: break;
        }
    }
    if (key.scancode == SDL_SCANCODE_ESCAPE) {
        if (!key.repeat) {
            key.down ? Hold(BACK) : Release(BACK);
        }
        return;
    }
    if (key.scancode == SDL_SCANCODE_HOME && !skin_->Has(Item::Kind::CROWN)) {
        vnc_->Key(KEY_HOME, key.down);
        return;
    }
    if (skin_->Has(Item::Kind::CROWN)) {
        switch (key.scancode) {
            case SDL_SCANCODE_DOWN: if (key.down) { Turn(1); } return;
            case SDL_SCANCODE_UP: if (key.down) { Turn(-1); } return;
            case SDL_SCANCODE_HOME: if (!key.repeat) { key.down ? Hold(PRESS) : Release(PRESS); } return;
            default: break;
        }
    }
    if (int code = PcCode(key.scancode)) {
        vnc_->Key(code, key.down);
    }
}

void App::Handle(const SDL_Event &event)
{
    switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quit_ = true; break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: UpdateOutline(); break;
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_RESTORED: dirty_ = true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            // SDL also lets go of the keyboard keys and reports each one.
            ReleaseAll();
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: hover_ = nullptr; dirty_ = true; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: MouseDown(event.button); break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            MouseUp(event.button.button);
            MouseMove(event.button.x, event.button.y);      // what is under the mouse may have changed
            break;
        case SDL_EVENT_MOUSE_MOTION: MouseMove(event.motion.x, event.motion.y); break;
        case SDL_EVENT_MOUSE_WHEEL:
            Turn(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? event.wheel.y : -event.wheel.y);
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: HandleKey(event.key); break;
        default:
            if (event.type == changeEvent_) {
                changePending_ = false;
                if (vnc_->GetState() == Vnc::State::STOPPED) {
                    ReleaseAll();
                    lit_ = false;
                }
                dirty_ = true;
            }
    }
}

// to is the box as it is seen, after the quarter turns to the left.
bool App::DrawTurned(SDL_Texture *texture, SDL_FRect to, int turns)
{
    if (turns % 2 != 0) {
        to = { to.x + (to.w - to.h) / 2, to.y + (to.h - to.w) / 2, to.h, to.w };
    }
    return SDL_RenderTextureRotated(renderer_, texture, nullptr, &to, -90.0 * turns, nullptr, SDL_FLIP_NONE);
}

void App::DrawImage(const Image &image, SDL_FRect box, float s, float alpha)
{
    SDL_FRect to { box.x * s, box.y * s, box.w * s, box.h * s };
    SDL_SetTextureAlphaModFloat(image.texture, alpha);
    SDL_RenderTexture(renderer_, image.texture, nullptr, &to);
}

// Older QEMUs pad the width of the picture to a multiple of 16. Pointer positions stay relative to the padded one.
int App::Unpadded(int width) const
{
    int real = options_.screenWidth;
    return real > 0 && width > real && width - real < WIDTH_STEP ? real : width;
}

void App::DrawScreen(const Item &item, float s)
{
    bool running = vnc_->GetState() == Vnc::State::RUNNING;
    if (running) {
        vnc_->WithFrame([this](const uint8_t *pixels, int w, int h) {
            int shown = Unpadded(w);
            if (picture_ == nullptr || picture_->w != shown || picture_->h != h) {
                SDL_DestroyTexture(picture_);
                picture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBX32, SDL_TEXTUREACCESS_STREAMING, shown, h);
            }
            SDL_UpdateTexture(picture_, nullptr, pixels, w * 4);
            int bright = 0;
            for (int i = 0; !lit_ && i < w * h; i++) {
                bright += (pixels[i * 4] | pixels[i * 4 + 1] | pixels[i * 4 + 2]) != 0 ? 1 : 0;
                lit_ = bright > w * h / LIT_PART;
            }
        });
    }
    SDL_Texture *texture = running ? picture_ : nullptr;
    SDL_FRect to { item.box.x * s, item.box.y * s, item.box.w * s, item.box.h * s };
    SDL_FColor colour = texture != nullptr ? SDL_FColor { 1, 1, 1, 1 } : SDL_FColor { 0, 0, 0, 1 };
    if (!item.circle) {
        SDL_SetRenderDrawColorFloat(renderer_, 0, 0, 0, 1);
        texture != nullptr ? DrawTurned(texture, to, item.turns) : SDL_RenderFillRect(renderer_, &to);
        return;
    }
    // A disc of triangles, a little larger than the hole in the body, which hides its edge.
    constexpr int CORNERS = 180;
    std::vector<SDL_Vertex> points;
    for (int i = 0; i < CORNERS; i++) {
        float angle = static_cast<float>(i) * 2 * SDL_PI_F / CORNERS;
        float u = 0.5F + 0.503F * std::cos(angle);
        float v = 0.5F + 0.503F * std::sin(angle);
        points.push_back({ { to.x + u * to.w, to.y + v * to.h }, colour,
            { std::clamp(u, 0.0F, 1.0F), std::clamp(v, 0.0F, 1.0F) } });
    }
    std::vector<int> corners;
    for (int i = 2; i < CORNERS; i++) {
        corners.insert(corners.end(), { 0, i - 1, i });
    }
    SDL_RenderGeometry(renderer_, texture, points.data(), CORNERS, corners.data(), static_cast<int>(corners.size()));
}

void App::DrawNote(const std::string &name, float s)
{
    if (const Image *image = skin_->Find(name)) {
        const SDL_FRect &box = skin_->screen->box;
        float w = static_cast<float>(image->surface->w) / skin_->scale;
        float h = static_cast<float>(image->surface->h) / skin_->scale;
        DrawImage(*image, { box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h }, s, 1);
    }
}

// The name of the button under the mouse, to its left. box is empty when there is nothing to show.
const Image *App::Label(SDL_FRect &box)
{
    box = {};
    if (hover_ == nullptr || held_ != nullptr || hover_->action.empty() || SDL_GetTicks() - hoverSince_ < LABEL_MS) {
        return nullptr;
    }
    const Image *image = skin_->Find("label_" + hover_->action);
    if (image != nullptr) {
        float w = static_cast<float>(image->surface->w) / skin_->scale;
        float h = static_cast<float>(image->surface->h) / skin_->scale;
        box = { std::max(0.0F, hover_->box.x - w - 10), hover_->box.y + (hover_->box.h - h) / 2, w, h };
    }
    return image;
}

void App::Draw()
{
    SDL_FRect labelBox;
    const Image *label = Label(labelBox);
    if (!SDL_RectsEqualFloat(&labelBox, &label_)) {
        label_ = labelBox;
        UpdateOutline();
        dirty_ = false;
    }
    int w = 0;
    int h = 0;
    SDL_GetRenderOutputSize(renderer_, &w, &h);
    float s = std::min(static_cast<float>(w) / skin_->width, static_cast<float>(h) / skin_->height);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 0);
    SDL_RenderClear(renderer_);
    for (const auto &item : skin_->items) {
        if (item.kind == Item::Kind::SCREEN) {
            DrawScreen(item, s);
            continue;
        }
        SDL_FRect box = item.box;
        bool down = (&item == held_ && overHeld_ && !turning_) || (item.action == "back" && (buttons_ & BACK) != 0) ||
            (item.kind == Item::Kind::BUTTON && held_ != nullptr && overHeld_ && item.action == held_->action) ||
            (item.kind == Item::Kind::CROWN && (buttons_ & PRESS) != 0);
        if (down) {
            box.x += item.pressed.x;
            box.y += item.pressed.y;
        }
        size_t step = 0;
        if (item.images.size() > 1) {
            auto n = static_cast<float>(item.images.size());
            float at = std::fmod(turned_ * DRAG_UNITS, n);
            step = static_cast<size_t>(at < 0 ? at + n : at) % item.images.size();
        }
        if (item.corner > 0) {
            SDL_FRect to { box.x * s, box.y * s, box.w * s, box.h * s };
            float c = item.corner * skin_->scale;
            SDL_RenderTexture9Grid(renderer_, item.images[0]->texture, nullptr, c, c, c, c, s / skin_->scale, &to);
            continue;
        }
        if (item.turns != 0) {
            DrawTurned(item.images[0]->texture, { box.x * s, box.y * s, box.w * s, box.h * s }, item.turns);
            continue;
        }
        // The icons of the toolbar move down when pressed and light up under the mouse.
        DrawImage(*item.images[step], box, s, item.icon && &item != hover_ && !down ? 0.7F : 1);
    }
    Vnc::State state = vnc_->GetState();
    if (state == Vnc::State::STOPPED) {
        DrawNote("note_stopped", s);
    } else if (!lit_) {
        DrawNote("note_starting", s);
    } else if (!note_.empty()) {
        DrawNote(note_, s);
    }
    if (label != nullptr) {
        DrawImage(*label, label_, s, 1);
    }
    SDL_RenderPresent(renderer_);
}

// How long to sleep without an event; -1 for no limit.
int App::Timeout() const
{
    Uint64 now = SDL_GetTicks();
    Uint64 next = UINT64_MAX;
    if (clickEnd_ != 0) {
        next = clickEnd_;
    }
    if (!note_.empty()) {
        next = std::min(next, noteEnd_);
    }
    if (hover_ != nullptr && !hover_->action.empty() && now - hoverSince_ < LABEL_MS) {
        next = std::min(next, hoverSince_ + LABEL_MS);
    }
    if (options_.stats) {
        next = std::min(next, now + 1000);
    }
    return next == UINT64_MAX ? -1 : static_cast<int>(next > now ? next - now : 0);
}

void App::Run()
{
    Uint64 statsAt = SDL_GetTicks();
    uint64_t statsFrames = 0;
    int drawn = 0;
    while (!quit_) {
        if (dirty_) {
            dirty_ = false;
            Draw();
            drawn++;
        }
        int timeout = Timeout();
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, timeout)) {
            do {
                Handle(event);
            } while (!quit_ && SDL_PollEvent(&event));
        }
        Uint64 now = SDL_GetTicks();
        if (clickEnd_ != 0 && now >= clickEnd_) {
            clickEnd_ = 0;
            Release(PRESS);
        }
        if (!note_.empty() && now >= noteEnd_) {
            note_.clear();
            dirty_ = true;
        }
        if (hover_ != nullptr && !hover_->action.empty() && timeout >= 0 && now >= hoverSince_ + LABEL_MS) {
            dirty_ = true;
        }
        if (options_.stats && now - statsAt >= 1000) {
            uint64_t frames = vnc_->Frames();
            std::printf("received %.1f/s, drawn %.1f/s, renderer %s\n", static_cast<double>(frames - statsFrames) *
                1000 / static_cast<double>(now - statsAt), drawn * 1000.0 / static_cast<double>(now - statsAt),
                SDL_GetRendererName(renderer_));
            std::fflush(stdout);
            statsFrames = frames;
            statsAt = now;
            drawn = 0;
        }
    }
}

int Usage(int code)
{
    std::fprintf(code == 0 ? stdout : stderr,
        "Usage: oniro-emulator-ui --port PORT [--host IPv4] [--skin NAME|DIRECTORY] [--screen WxH] [--title TEXT]\n"
        "                         [--zoom N] [--stats]\n"
        "       oniro-emulator-ui --check      exit with 0 if a window can be opened here\n");
    return code;
}
}

int main(int argc, char **argv)
{
    Options options;
    for (int i = 1; i < argc; i++) {
        std::string name = argv[i];
        if (name == "--help") {
            return Usage(0);
        }
        if (name == "--check") {
            bool ok = SDL_Init(SDL_INIT_VIDEO);
            SDL_Quit();
            return ok ? 0 : 1;
        }
        if (name == "--stats") {
            options.stats = true;
            continue;
        }
        if (i + 1 >= argc) {
            return Usage(2);
        }
        std::string value = argv[++i];
        if (name == "--port") {
            options.port = std::atoi(value.c_str());
        } else if (name == "--host") {
            options.host = value;
        } else if (name == "--skin") {
            options.skin = value;
        } else if (name == "--screen") {
            if (std::sscanf(value.c_str(), "%dx%d", &options.screenWidth, &options.screenHeight) != 2 ||
                options.screenWidth <= 0 || options.screenHeight <= 0) {
                return Usage(2);
            }
        } else if (name == "--title") {
            options.title = value;
        } else if (name == "--zoom") {
            options.zoom = static_cast<float>(std::atof(value.c_str()));
        } else {
            return Usage(2);
        }
    }
    if (options.port <= 0 || options.port > 65535 || !(options.zoom > 0)) {
        return Usage(2);
    }
    try {
        App(options).Run();
    } catch (const std::exception &e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, options.title.c_str(), e.what(), nullptr);
        SDL_Log("%s", e.what());
        return 1;
    }
    return 0;
}
