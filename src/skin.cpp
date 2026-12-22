// SPDX-License-Identifier: Apache-2.0
#include "skin.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace {
constexpr int VISIBLE = 40;                     // alpha from which a pixel takes the mouse
constexpr int MAX_STEPS = 64;
}

Image::~Image()
{
    SDL_DestroyTexture(texture);
    SDL_DestroySurface(surface);
}

std::shared_ptr<Image> Skin::Load(const std::string &file)
{
    SDL_Surface *png = SDL_LoadPNG((directory_ + "/" + file).c_str());
    if (png == nullptr) {
        return nullptr;
    }
    auto image = std::make_shared<Image>();
    image->surface = SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(png);
    image->texture = SDL_CreateTextureFromSurface(renderer_, image->surface);
    if (image->texture == nullptr) {
        return nullptr;
    }
    return image;
}

Skin::Skin(const std::string &directory, SDL_Renderer *renderer) : directory_(directory), renderer_(renderer)
{
    size_t size = 0;
    void *data = SDL_LoadFile((directory + "/layout.txt").c_str(), &size);
    if (data == nullptr) {
        throw std::runtime_error("no skin in " + directory);
    }
    std::istringstream text(std::string(static_cast<char *>(data), size));
    SDL_free(data);
    auto load = [this](const std::string &file) {
        auto image = Load(file);
        if (image == nullptr) {
            throw std::runtime_error("cannot read " + directory_ + "/" + file + ": " + SDL_GetError());
        }
        return image;
    };
    bool toolbar = false;
    for (std::string line; std::getline(text, line);) {
        std::istringstream in(line);
        std::string word;
        if (!(in >> word) || word[0] == '#') {
            continue;
        }
        if (word == "toolbar") {
            toolbar = true;
        } else if (word == "size") {
            in >> width >> height;
        } else if (word == "scale") {
            in >> scale;
        } else {
            Item item;
            item.fixed = toolbar;
            std::string file;
            int steps = 1;
            if (word == "button" || word == "icon") {
                item.kind = Item::Kind::BUTTON;
                item.icon = word == "icon";
                in >> item.action;
            } else if (word == "crown") {
                item.kind = Item::Kind::CROWN;
                item.action = word;
            } else if (word == "screen") {
                item.kind = Item::Kind::SCREEN;
            } else if (word != "image" && word != "frame") {
                throw std::runtime_error("layout.txt: unknown word " + word);
            }
            in >> file >> item.box.x >> item.box.y >> item.box.w >> item.box.h;
            if (word == "frame") {
                in >> item.corner;
            } else if (item.kind == Item::Kind::BUTTON) {
                in >> item.pressed.x >> item.pressed.y;
            } else if (item.kind == Item::Kind::CROWN) {
                in >> steps;
                item.pressed.x = -6;
            }
            if (in.fail() || item.box.w <= 0 || item.box.h <= 0 || steps < 1 || steps > MAX_STEPS) {
                throw std::runtime_error("layout.txt: cannot read: " + line);
            }
            if (item.kind == Item::Kind::SCREEN) {
                item.circle = file == "circle";
            } else if (item.kind == Item::Kind::CROWN) {
                size_t at = file.find("%d");
                for (int i = 0; i < steps; i++) {
                    item.images.push_back(load(at == std::string::npos ? file :
                        file.substr(0, at) + std::to_string(i) + file.substr(at + 2)));
                }
            } else {
                item.images.push_back(load(file));
            }
            items.push_back(std::move(item));
        }
    }
    FindScreen();
    if (screen == nullptr || !(width > 0) || !(height > 0) || !(scale > 0)) {
        throw std::runtime_error("layout.txt: no size, scale or screen");
    }
}

void Skin::FindScreen()
{
    screen = nullptr;
    for (const auto &item : items) {
        if (item.kind == Item::Kind::SCREEN) {
            screen = &item;
        }
    }
}

void Skin::SetRotation(int turns)
{
    if (upright_.empty()) {
        upright_ = items;
        uprightWidth_ = width;
        uprightHeight_ = height;
    }
    items = upright_;
    width = uprightWidth_;
    height = uprightHeight_;
    for (int i = 0; i < turns; i++) {
        Turn();
    }
    FindScreen();
}

void Skin::Turn()
{
    SDL_FRect body {};
    for (const auto &item : items) {
        if (!item.fixed) {
            SDL_GetRectUnionFloat(&body, &item.box, &body);
        }
    }
    float bottom = 0;
    for (auto &item : items) {
        SDL_FRect &b = item.box;
        if (item.fixed) {
            b.x += body.h - body.w;
        } else {
            b = { body.x + b.y - body.y, body.y + body.w - (b.x - body.x) - b.w, b.h, b.w };
            item.pressed = { item.pressed.y, -item.pressed.x };
            item.turns++;
        }
        bottom = std::max(bottom, b.y + b.h);
    }
    width += body.h - body.w;
    height = bottom + body.y;
}

bool Skin::Has(Item::Kind kind) const
{
    return std::any_of(items.begin(), items.end(), [kind](const Item &item) { return item.kind == kind; });
}

void Skin::SetScreen(int pixelsWide, int pixelsHigh)
{
    if (pixelsWide <= 0 || pixelsHigh <= 0 ||
        std::none_of(items.begin(), items.end(), [](const Item &item) { return item.corner > 0; })) {
        return;
    }
    // The longer side keeps its length.
    const SDL_FRect old = screen->box;
    float unit = std::max(old.w, old.h) / static_cast<float>(std::max(pixelsWide, pixelsHigh));
    float dw = static_cast<float>(pixelsWide) * unit - old.w;
    float dh = static_cast<float>(pixelsHigh) * unit - old.h;
    float bottom = 0;
    for (auto &item : items) {
        if (item.corner > 0 || item.kind == Item::Kind::SCREEN) {
            item.box.w += dw;
            item.box.h += dh;
        } else if (item.box.x > old.x + old.w / 2) {
            item.box.x += dw;                   // what is on the right side stays there
        }
        bottom = std::max(bottom, item.box.y + item.box.h);
    }
    width += dw;
    height = bottom + 4;
}

const Image *Skin::Find(const std::string &name)
{
    auto it = extra_.find(name);
    if (it == extra_.end()) {
        it = extra_.emplace(name, Load(name + ".png")).first;
    }
    return it->second.get();
}

const Item *Skin::At(float x, float y) const
{
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        float u = (x - it->box.x) / it->box.w;
        float v = (y - it->box.y) / it->box.h;
        if (u < 0 || v < 0 || u >= 1 || v >= 1) {
            continue;
        }
        if (it->kind == Item::Kind::SCREEN) {
            if (!it->circle || std::hypot(u - 0.5F, v - 0.5F) <= 0.5F) {
                return &*it;
            }
            continue;
        }
        if (it->icon || (it->turns != 0 && it->corner <= 0)) {
            return &*it;
        }
        const SDL_Surface *s = it->images[0]->surface;
        const auto *pixels = static_cast<const Uint8 *>(s->pixels);
        auto pixel = [&](float part, float length, int pixels) {
            float at = part * length;           // units from the start
            if (it->corner > 0) {
                // The corners keep their size, everything between them looks the same.
                at = at < it->corner ? at : (length - at < it->corner ? static_cast<float>(pixels) / scale -
                    (length - at) : it->corner);
                return std::clamp(static_cast<int>(at * scale), 0, pixels - 1);
            }
            return static_cast<int>(part * static_cast<float>(pixels));
        };
        int px = pixel(u, it->box.w, s->w);
        int py = pixel(v, it->box.h, s->h);
        if (pixels[py * s->pitch + px * 4 + 3] >= VISIBLE) {
            return &*it;
        }
    }
    return nullptr;
}

SDL_Surface *Skin::Outline(int w, int h, const SDL_FRect &extra) const
{
    SDL_Surface *outline = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (outline == nullptr) {
        return nullptr;
    }
    float sx = static_cast<float>(w) / width;
    float sy = static_cast<float>(h) / height;
    for (const auto &item : items) {
        SDL_Rect to { static_cast<int>(std::lround(item.box.x * sx)), static_cast<int>(std::lround(item.box.y * sy)),
            static_cast<int>(std::lround(item.box.w * sx)), static_cast<int>(std::lround(item.box.h * sy)) };
        if (item.corner > 0) {
            int c = static_cast<int>(item.corner * scale);
            SDL_BlitSurface9Grid(item.images[0]->surface, nullptr, c, c, c, c, sx / scale, SDL_SCALEMODE_LINEAR,
                outline, &to);
            continue;
        }
        if (item.kind != Item::Kind::SCREEN && item.turns != 0) {
            SDL_FillSurfaceRect(outline, &to, 0xffffffff);
            continue;
        }
        if (item.kind != Item::Kind::SCREEN) {
            SDL_BlitSurfaceScaled(item.images[0]->surface, nullptr, outline, &to, SDL_SCALEMODE_LINEAR);
            continue;
        }
        for (int y = 0; y < to.h; y++) {        // the screen is solid
            float v = (static_cast<float>(y) + 0.5F) / static_cast<float>(to.h) * 2 - 1;
            float half = item.circle ? std::sqrt(std::max(0.0F, 1 - v * v)) : 1;
            int inset = static_cast<int>((1 - half) * static_cast<float>(to.w) / 2);
            SDL_Rect row { to.x + inset, to.y + y, to.w - 2 * inset, 1 };
            SDL_FillSurfaceRect(outline, &row, 0xffffffff);
        }
    }
    SDL_Rect box { static_cast<int>(extra.x * sx), static_cast<int>(extra.y * sy),
        static_cast<int>(std::ceil(extra.w * sx)), static_cast<int>(std::ceil(extra.h * sy)) };
    SDL_FillSurfaceRect(outline, &box, 0xffffffff);
    return outline;
}
