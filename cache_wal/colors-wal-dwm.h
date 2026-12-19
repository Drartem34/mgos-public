static const char norm_fg[] = "#cad0d4";
static const char norm_bg[] = "#2b4455";
static const char norm_border[] = "#76848e";

static const char sel_fg[] = "#cad0d4";
static const char sel_bg[] = "#76E2FC";
static const char sel_border[] = "#cad0d4";

static const char *colors[][3]      = {
    /*               fg           bg         border                         */
    [SchemeNorm] = { norm_fg,     norm_bg,   norm_border }, // unfocused wins
    [SchemeSel]  = { sel_fg,      sel_bg,    sel_border },  // the focused win
};
