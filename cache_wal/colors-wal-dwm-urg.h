static const char norm_fg[] = "#c5c3cf";
static const char norm_bg[] = "#19103f";
static const char norm_border[] = "#6b677d";

static const char sel_fg[] = "#c5c3cf";
static const char sel_bg[] = "#A864AF";
static const char sel_border[] = "#c5c3cf";

static const char urg_fg[] = "#c5c3cf";
static const char urg_bg[] = "#6B5EDD";
static const char urg_border[] = "#6B5EDD";

static const char *colors[][3]      = {
    /*               fg           bg         border                         */
    [SchemeNorm] = { norm_fg,     norm_bg,   norm_border }, // unfocused wins
    [SchemeSel]  = { sel_fg,      sel_bg,    sel_border },  // the focused win
    [SchemeUrg] =  { urg_fg,      urg_bg,    urg_border },
};
