const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#292633", /* black   */
  [1] = "#D2719F", /* red     */
  [2] = "#3C8ED3", /* green   */
  [3] = "#A98DA4", /* yellow  */
  [4] = "#E2A4A8", /* blue    */
  [5] = "#F4C9B2", /* magenta */
  [6] = "#B196CD", /* cyan    */
  [7] = "#c9c8cc", /* white   */

  /* 8 bright colors */
  [8]  = "#6e6981",  /* black   */
  [9]  = "#D2719F",  /* red     */
  [10] = "#3C8ED3", /* green   */
  [11] = "#A98DA4", /* yellow  */
  [12] = "#E2A4A8", /* blue    */
  [13] = "#F4C9B2", /* magenta */
  [14] = "#B196CD", /* cyan    */
  [15] = "#c9c8cc", /* white   */

  /* special colors */
  [256] = "#292633", /* background */
  [257] = "#c9c8cc", /* foreground */
  [258] = "#c9c8cc",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
