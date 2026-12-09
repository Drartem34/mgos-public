/* Taken from https://github.com/djpohly/dwl/issues/466 */
#define COLOR(hex)    { ((hex >> 24) & 0xFF) / 255.0f, \
                        ((hex >> 16) & 0xFF) / 255.0f, \
                        ((hex >> 8) & 0xFF) / 255.0f, \
                        (hex & 0xFF) / 255.0f }

static const float rootcolor[]             = COLOR(0x292633ff);
static const float bordercolor[]           = COLOR(0x3C8ED3ff);
static const float focuscolor[]            = COLOR(0xD2719Fff);
static const float urgentcolor[]           = COLOR(0xA98DA4ff);
