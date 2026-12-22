// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <SDL3/SDL.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct Image {
    SDL_Surface *surface = nullptr;
    SDL_Texture *texture = nullptr;
    ~Image();
};

struct Item {
    enum class Kind { IMAGE, SCREEN, CROWN, BUTTON };
    Kind kind = Kind::IMAGE;
    std::string action;                         // of a button; "crown" for the crown
    SDL_FRect box {};                           // in units
    SDL_FPoint pressed {};                      // how far the button moves when pressed
    bool circle = false;                        // shape of the screen
    float corner = 0;                           // of a frame: the size of its corners; the rest stretches
    bool fixed = false;                         // part of the toolbar, which stays upright
    int turns = 0;                              // how it is drawn: quarter turns to the left
    bool icon = false;                          // a button of the toolbar: takes the mouse in its whole box
    std::vector<std::shared_ptr<Image>> images; // several for the crown: the steps of its turn
};

// A device body: images, buttons and the place of the screen, read from <directory>/layout.txt.
class Skin {
public:
    // Throws std::runtime_error.
    Skin(const std::string &directory, SDL_Renderer *renderer);
    // Fits a frame to a screen of this many pixels. Bodies without a frame have one size and stay as they are.
    void SetScreen(int pixelsWide, int pixelsHigh);
    // Turns the body, not the toolbar, by quarter turns to the left. Pointers to items become invalid.
    void SetRotation(int turns);
    bool Has(Item::Kind kind) const;
    // An image that the layout does not place, such as a label. nullptr when there is none.
    const Image *Find(const std::string &name);
    // The topmost item with something visible at this place, or nullptr.
    const Item *At(float x, float y) const;
    // The outline of the body, and of a box beside it, for a window of this size. The caller frees it.
    SDL_Surface *Outline(int width, int height, const SDL_FRect &extra) const;

    float width = 0;
    float height = 0;
    float scale = 1;                            // image pixels per unit
    std::vector<Item> items;
    const Item *screen = nullptr;

private:
    void FindScreen();
    void Turn();
    std::shared_ptr<Image> Load(const std::string &file);
    std::string directory_;
    std::vector<Item> upright_;                 // the items, width and height without a rotation
    float uprightWidth_ = 0;
    float uprightHeight_ = 0;
    SDL_Renderer *renderer_;
    std::map<std::string, std::shared_ptr<Image>> extra_;
};
