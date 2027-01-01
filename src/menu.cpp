// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu.hpp"
#include "pool.h"
#include <algorithm>
#include <cstdio>

bool address_fine(int page, const char * text) {
    uint8_t script[40];
    if (page == PAGE_RELAY) return connection_fine(text);
    return page == PAGE_MONERO ? monero_address_ok(text) : address_script(text, script) > 0;
}

void Menu::typing(Repeat & b) {
    const Keyboard k = keyboard(page);
    const size_t len = std::strlen(text), least = page == PAGE_BITCOIN ? 3 : 0;       // "bc1" stays
    const int rows = (k.many + k.wide - 1) / k.wide, row_now = key / k.wide, column = key % k.wide;
    if (const int by = b.pressed(kPadUp, kPadDown)) key = std::min((row_now + by + rows) % rows * k.wide + column, k.many - 1);
    else if (const int side = b.pressed(kPadLeft, kPadRight)) { const int wide = std::min(k.wide, k.many - row_now * k.wide); key = row_now * k.wide + (column + side + wide) % wide; }
    else if (b.pressed(kSquare, 0) && len > least) { text[len - 1] = 0; failed = false; }
    if ((b.fresh & kCross) && len < k.most) { text[len] = k.keys[key]; text[len + 1] = 0; failed = false; }
    if ((b.fresh & kOptions) && address_fine(page, text)) {
        struct connection c = connection;
        std::snprintf(c.address, sizeof c.address, "%.23s", text);
        failed = !(page == PAGE_RELAY ? connection_set(&c) : page == PAGE_MONERO ? monero_set_address(text) : pool_set_address(text));
        if (!failed) { connection_get(&connection); page = page == PAGE_RELAY ? PAGE_CONNECTION : PAGE_MAIN; }
    } else if (b.fresh & kCircle) page = page == PAGE_RELAY ? PAGE_CONNECTION : PAGE_MAIN;
}

void Menu::pricing(Repeat & b) {
    if (b.fresh & (kPadUp | kPadDown)) line = std::clamp(line + (b.fresh & kPadUp ? -1 : 1), 0, lines() - 1);
    else if (const int by = b.pressed(kPadLeft, kPadRight)) {
        if (line == 0) { if (b.fresh) prices.plan = std::clamp(prices.plan + by, (int) PRICE_NONE, (int) PRICE_HOURS); }
        else if (line < 4) { int & p = prices.tenths[line - 1]; p = std::clamp(p + by * (b.many >= 10 ? 10 : 1), 0, PRICE_MOST); }      // held for long it goes faster
        else hour = (hour + by + 24) % 24;
        prices_set(&prices, false);
    }
    if ((b.fresh & kCross) && line >= 4) {
        char & h = prices.week[line - 4][hour];
        h = h == '3' ? '1' : (char) (h + 1);
        prices_set(&prices, false);
    }
    if (b.fresh & (kCircle | kOptions)) { prices_set(&prices, true); page = PAGE_MAIN; }
}

void Menu::connecting(Repeat & b) {
    if (b.fresh & (kPadUp | kPadDown)) line = b.fresh & kPadUp ? 0 : 1;
    if (line == 0 && (b.fresh & (kPadLeft | kPadRight | kCross))) {
        struct connection c = connection;
        c.relay = b.fresh & kCross ? !c.relay : (b.fresh & kPadRight) != 0;
        if (c.relay != connection.relay) { failed = !connection_set(&c); connection_get(&connection); }
    } else if (line == 1 && (b.fresh & kCross)) {
        std::snprintf(text, sizeof text, "%s", connection.address);
        key = 0;
        failed = false;
        page = PAGE_RELAY;
        return;
    }
    if (b.fresh & (kCircle | kOptions)) page = PAGE_MAIN;
}

bool Menu::press(Repeat & b) {
    failed = failed && page != PAGE_MAIN;
    if (page == PAGE_BITCOIN || page == PAGE_MONERO || page == PAGE_RELAY) { typing(b); return false; }
    if (page == PAGE_CONNECTION) { connecting(b); return false; }
    if (page == PAGE_WELCOME) {         // X goes on to the settings
        if (b.fresh & (kCross | kOptions)) { page = PAGE_MAIN; row = ROW_BITCOIN; }
        else if (b.fresh & kCircle) { page = PAGE_MAIN; open = false; }
        return false;
    }
    if (page == PAGE_PRICE) { pricing(b); return false; }
    if (page == PAGE_CREDITS) { if (b.fresh & (kCircle | kCross | kOptions | kPadLeft)) page = PAGE_MAIN; return false; }
    if (b.fresh & (kPadUp | kPadDown)) row = std::clamp(row + (b.fresh & kPadUp ? -1 : 1), 0, ROWS - 1);
    if (b.fresh & kCross) {
        if (row == ROW_BITCOIN) {
            char used[100];
            pool_address(used);
            std::snprintf(text, sizeof text, "%.62s", std::strncmp(used, "bc1", 3) ? "bc1" : used);
        }
        if (row == ROW_MONERO_ADDRESS) { monero_address(text); if (std::strspn(text, MONERO_KEYS) != std::strlen(text)) text[0] = 0; }
        if (row == ROW_PRICE) { prices_get(&prices); line = 0; }
        if (row == ROW_CONNECTION) { connection_get(&connection); line = 0; }
        const int to = row == ROW_CONNECTION ? PAGE_CONNECTION : row == ROW_BITCOIN ? PAGE_BITCOIN : row == ROW_MONERO_ADDRESS ? PAGE_MONERO : row == ROW_PRICE ? PAGE_PRICE : row == ROW_CREDITS ? PAGE_CREDITS : PAGE_MAIN;
        if (to != PAGE_MAIN) { page = to; key = 0; return false; }
    }
    bool changed = false;
    settings_get(&set);
    if (row == ROW_HEAT || row == ROW_FAN) {
        if (const int by = b.pressed(kPadLeft, kPadRight)) { (row == ROW_HEAT ? set.watts : set.fan) += by * (row == ROW_HEAT ? WATTS_STEP : 1); changed = true; }
    } else if ((row == ROW_MONERO || row == ROW_NEWS) && (b.fresh & (kPadLeft | kPadRight | kCross))) {
        int & on = row == ROW_MONERO ? set.monero : set.news;
        on = b.fresh & kCross ? !on : (b.fresh & kPadRight) != 0;
        changed = true;
    }
    if (changed) { settings_set(set, false); settings_get(&set); }      // counts at once; written down a moment later
    if (b.fresh & (kCircle | kOptions)) open = false;
    return changed;
}
