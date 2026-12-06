#ifndef KLC_KEYMAP_H
#define KLC_KEYMAP_H

#include <cstdint>
#include <vector>

namespace KLC {

constexpr uint16_t VENDOR_ID  = 0x1038;
constexpr uint16_t PRODUCT_ID = 0x1122;

constexpr uint8_t REGION_ALPHANUM  = 0x2a;
constexpr uint8_t REGION_ENTER     = 0x0b;
constexpr uint8_t REGION_MODIFIERS = 0x18;
constexpr uint8_t REGION_NUMPAD    = 0x24;

constexpr size_t DIRECT_PACKET_SIZE   = 525; // 1-byte HID Report ID (0x00) + 524-byte feature payload
constexpr size_t FIRMWARE_PACKET_SIZE = 525; // 1-byte HID Report ID (0x00) + 524-byte feature payload
constexpr size_t COMMIT_PACKET_SIZE   = 65;  // 1-byte HID Report ID (0x00) + 64-byte output payload
constexpr size_t SLOTS_PER_FIRMWARE_PACKET = 42;

struct KeyInfo {
    const char *name;
    int msi;
    uint8_t regionId;
    int evdev;
};

// Exact 83-key hardware table matching MSI Stealth-14-AI-Studio-A1VFG (R0-R5)
inline const std::vector<KeyInfo> ALL_KEYS = {
    // Row 0 (16 keys)
    {"esc",        41,  REGION_ALPHANUM,  1},
    {"f1",         58,  REGION_ALPHANUM,  59},
    {"f2",         59,  REGION_ALPHANUM,  60},
    {"f3",         60,  REGION_ALPHANUM,  61},
    {"f4",         61,  REGION_ALPHANUM,  62},
    {"f5",         62,  REGION_ALPHANUM,  63},
    {"f6",         63,  REGION_ALPHANUM,  64},
    {"f7",         64,  REGION_NUMPAD,    65},
    {"f8",         65,  REGION_NUMPAD,    66},
    {"f9",         66,  REGION_NUMPAD,    67},
    {"f10",        67,  REGION_NUMPAD,    68},
    {"f11",        68,  REGION_NUMPAD,    87},
    {"f12",        69,  REGION_NUMPAD,    88},
    {"prtscr",     70,  REGION_NUMPAD,    99},
    {"del",        76,  REGION_NUMPAD,    111},
    {"power",      102, REGION_NUMPAD,    116},

    // Row 1 (14 keys)
    {"backtick",   53,  REGION_MODIFIERS, 41},
    {"1",          30,  REGION_ALPHANUM,  2},
    {"2",          31,  REGION_ALPHANUM,  3},
    {"3",          32,  REGION_ALPHANUM,  4},
    {"4",          33,  REGION_ALPHANUM,  5},
    {"5",          34,  REGION_ALPHANUM,  6},
    {"6",          35,  REGION_ALPHANUM,  7},
    {"7",          36,  REGION_ALPHANUM,  8},
    {"8",          37,  REGION_ALPHANUM,  9},
    {"9",          38,  REGION_ALPHANUM,  10},
    {"0",          39,  REGION_ALPHANUM,  11},
    {"minus",      45,  REGION_ALPHANUM,  12},
    {"equal",      46,  REGION_ALPHANUM,  13},
    {"backspace",  42,  REGION_MODIFIERS, 14},

    // Row 2 (14 keys)
    {"tab",        43,  REGION_MODIFIERS, 15},
    {"q",          20,  REGION_ALPHANUM,  16},
    {"w",          26,  REGION_ALPHANUM,  17},
    {"e",          8,   REGION_ALPHANUM,  18},
    {"r",          21,  REGION_ALPHANUM,  19},
    {"t",          23,  REGION_ALPHANUM,  20},
    {"y",          28,  REGION_ALPHANUM,  21},
    {"u",          24,  REGION_ALPHANUM,  22},
    {"i",          12,  REGION_ALPHANUM,  23},
    {"o",          18,  REGION_ALPHANUM,  24},
    {"p",          19,  REGION_ALPHANUM,  25},
    {"lbracket",   47,  REGION_ENTER,     26},
    {"rbracket",   48,  REGION_ENTER,     27},
    {"backslash",  49,  REGION_ENTER,     43},

    // Row 3 (13 keys)
    {"caps_lock",  57,  REGION_MODIFIERS, 58},
    {"a",          4,   REGION_ALPHANUM,  30},
    {"s",          22,  REGION_ALPHANUM,  31},
    {"d",          7,   REGION_ALPHANUM,  32},
    {"f",          9,   REGION_ALPHANUM,  33},
    {"g",          10,  REGION_ALPHANUM,  34},
    {"h",          11,  REGION_ALPHANUM,  35},
    {"j",          13,  REGION_ALPHANUM,  36},
    {"k",          14,  REGION_ALPHANUM,  37},
    {"l",          15,  REGION_ALPHANUM,  38},
    {"semicolon",  51,  REGION_ENTER,     39},
    {"apostrophe", 52,  REGION_ENTER,     40},
    {"enter",      40,  REGION_ENTER,     28},

    // Row 4 (12 keys)
    {"left_shift",  225, REGION_MODIFIERS, 42},
    {"z",           29,  REGION_ALPHANUM,  44},
    {"x",           27,  REGION_ALPHANUM,  45},
    {"c",           6,   REGION_ALPHANUM,  46},
    {"v",           25,  REGION_ALPHANUM,  47},
    {"b",           5,   REGION_ALPHANUM,  48},
    {"n",           17,  REGION_ALPHANUM,  49},
    {"m",           16,  REGION_ALPHANUM,  50},
    {"comma",       54,  REGION_MODIFIERS, 51},
    {"period",      55,  REGION_MODIFIERS, 52},
    {"slash",       56,  REGION_MODIFIERS, 53},
    {"right_shift", 229, REGION_MODIFIERS, 54},

    // Row 5 (14 keys: bottom modifiers + 2x3 arrow cluster)
    {"ctrl",        224, REGION_MODIFIERS, 29},
    {"fn",          240, REGION_MODIFIERS, 464},
    {"windows",     227, REGION_MODIFIERS, 125},
    {"alt",         226, REGION_MODIFIERS, 56},
    {"spacebar",    44,  REGION_MODIFIERS, 57},
    {"altgr",       230, REGION_MODIFIERS, 100},
    {"backslash_2", 100, REGION_ENTER,     86},
    {"copilot",     228, REGION_MODIFIERS, 193},
    {"pgup",        75,  REGION_NUMPAD,    104},
    {"up_arrow",    82,  REGION_NUMPAD,    103},
    {"pgdn",        78,  REGION_NUMPAD,    109},
    {"left_arrow",  80,  REGION_NUMPAD,    105},
    {"down_arrow",  81,  REGION_NUMPAD,    108},
    {"right_arrow", 79,  REGION_NUMPAD,    106}
};

inline const std::vector<int> REGION_CODES_ALPHANUM = {
    4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
    36, 37, 38, 39, 58, 59, 60, 61, 62, 63
};

inline const std::vector<int> REGION_CODES_ENTER = {
    40, 47, 48, 49, 50, 51, 52, 100, 135, 136, 137, 138, 139, 144, 145
};

inline const std::vector<int> REGION_CODES_MODIFIERS = {
    41, 42, 43, 44, 45, 46, 53, 54, 55, 56, 57, 101, 224, 225, 226, 227, 228, 229, 230, 240
};

inline const std::vector<int> REGION_CODES_NUMPAD = {
    64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
    80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96, 97, 98, 99, 102
};

struct RegionDefinition {
    uint8_t id;
    const std::vector<int> &codes;
};

inline const std::vector<RegionDefinition> ALL_REGIONS = {
    {REGION_ALPHANUM,  REGION_CODES_ALPHANUM},
    {REGION_ENTER,     REGION_CODES_ENTER},
    {REGION_MODIFIERS, REGION_CODES_MODIFIERS},
    {REGION_NUMPAD,    REGION_CODES_NUMPAD}
};

}

#endif
