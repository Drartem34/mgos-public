static const char norm_fg[] = "#c1c1c5";
static const char norm_bg[] = "#0a0a19";
static const char norm_border[] = "#59596e";

static const char sel_fg[] = "#c1c1c5";
static const char sel_bg[] = "#847C90";
static const char sel_border[] = "#c1c1c5";

static const char *colors[][3]      = {
    /*               fg           bg         border                         */
    [SchemeNorm] = { norm_fg,     norm_bg,   norm_border }, // unfocused wins
    [SchemeSel]  = { sel_fg,      sel_bg,    sel_border },  // the focused win
};
