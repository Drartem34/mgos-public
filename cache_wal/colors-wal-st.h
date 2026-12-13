const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#0f0f22", /* black   */
  [1] = "#90A064", /* red     */
  [2] = "#2D53A1", /* green   */
  [3] = "#2953BE", /* yellow  */
  [4] = "#576C96", /* blue    */
  [5] = "#6491BE", /* magenta */
  [6] = "#5F9BE6", /* cyan    */
  [7] = "#c3c3c7", /* white   */

  /* 8 bright colors */
  [8]  = "#5e5e73",  /* black   */
  [9]  = "#90A064",  /* red     */
  [10] = "#2D53A1", /* green   */
  [11] = "#2953BE", /* yellow  */
  [12] = "#576C96", /* blue    */
  [13] = "#6491BE", /* magenta */
  [14] = "#5F9BE6", /* cyan    */
  [15] = "#c3c3c7", /* white   */

  /* special colors */
  [256] = "#0f0f22", /* background */
  [257] = "#c3c3c7", /* foreground */
  [258] = "#c3c3c7",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
