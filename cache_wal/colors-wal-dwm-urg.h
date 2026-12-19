static const char norm_fg[] = "#c3c1c1";
static const char norm_bg[] = "#100709";
static const char norm_border[] = "#69565c";

static const char sel_fg[] = "#c3c1c1";
static const char sel_bg[] = "#AD0327";
static const char sel_border[] = "#c3c1c1";

static const char urg_fg[] = "#c3c1c1";
static const char urg_bg[] = "#910926";
static const char urg_border[] = "#910926";

static const char *colors[][3]      = {
    /*               fg           bg         border                         */
    [SchemeNorm] = { norm_fg,     norm_bg,   norm_border }, // unfocused wins
    [SchemeSel]  = { sel_fg,      sel_bg,    sel_border },  // the focused win
    [SchemeUrg] =  { urg_fg,      urg_bg,    urg_border },
};
