static const char norm_fg[] = "#c9c8cc";
static const char norm_bg[] = "#292633";
static const char norm_border[] = "#6e6981";

static const char sel_fg[] = "#c9c8cc";
static const char sel_bg[] = "#D2719F";
static const char sel_border[] = "#c9c8cc";

static const char *colors[][3]      = {
    /*               fg           bg         border                         */
    [SchemeNorm] = { norm_fg,     norm_bg,   norm_border }, // unfocused wins
    [SchemeSel]  = { sel_fg,      sel_bg,    sel_border },  // the focused win
};
