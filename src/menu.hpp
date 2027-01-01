// The settings: what the buttons do there. screen.cpp draws them. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "view.h"
#include "monero_pool.h"
#include "price.h"
#include "connection.h"
#include <cstdint>
#include <cstring>

#define BITCOIN_KEYS "023456789acdefghjklmnpqrstuvwxyz"     // all that a bc1 address uses
enum Row { ROW_HEAT, ROW_FAN, ROW_BITCOIN, ROW_MONERO_ADDRESS, ROW_MONERO, ROW_CONNECTION, ROW_PRICE, ROW_NEWS, ROW_CREDITS, ROWS };
enum Page { PAGE_MAIN, PAGE_BITCOIN, PAGE_MONERO, PAGE_PRICE, PAGE_CREDITS, PAGE_CONNECTION, PAGE_RELAY, PAGE_WELCOME };
struct Keyboard { const char * keys; int many, wide; size_t most; };       // how many keys, how many in a row, the longest address
inline Keyboard keyboard(int page) { return page == PAGE_RELAY ? Keyboard{ "1234567890.:", 12, 6, 21 } : page == PAGE_MONERO ? Keyboard{ MONERO_KEYS, 58, 12, 106 } : Keyboard{ BITCOIN_KEYS, 32, 8, 62 }; }
bool address_fine(int page, const char * text);

enum Button : uint32_t { kOptions = 0x8, kPadUp = 0x10, kPadRight = 0x20, kPadDown = 0x40, kPadLeft = 0x80, kCircle = 0x2000, kCross = 0x4000, kSquare = 0x8000 };
// Turns what is held into steps: a new press counts once, holding it repeats.
struct Repeat {
    uint32_t down = 0, fresh = 0;
    double t = 0, next = 0;
    int many = 0;           // repeats since the press
    int pressed(uint32_t less, uint32_t more) {
        if (fresh & (less | more)) { next = t + 0.45; many = 0; return fresh & more ? 1 : -1; }
        if (!(down & (less | more)) || t < next) return 0;
        next = t + 0.15;
        ++many;
        return down & more ? 1 : -1;
    }
};

struct Menu {
    bool open; int row; struct settings set;
    int page, key;                          // key: the place on the typing grid
    char text[128];                         // the address being typed
    bool failed;                            // it could not be saved
    struct prices prices; int line, hour;   // the price page: which line, and which hour in the two lines with hours
    struct connection connection;           // its page; line too
    // What the buttons do while the menu is open. True when a setting changed.
    bool press(Repeat & b);
    int lines() const { return prices.plan == PRICE_NONE ? 1 : prices.plan == PRICE_ONE ? 2 : 6; }     // on the price page
  private:
    void typing(Repeat & b);
    void pricing(Repeat & b);
    void connecting(Repeat & b);
};
