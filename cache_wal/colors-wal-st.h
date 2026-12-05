const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#121016", /* black   */
  [1] = "#A4616E", /* red     */
  [2] = "#D9546E", /* green   */
  [3] = "#B1827D", /* yellow  */
  [4] = "#BE7784", /* blue    */
  [5] = "#AA898A", /* magenta */
  [6] = "#E29B9A", /* cyan    */
  [7] = "#c3c3c4", /* white   */

  /* 8 bright colors */
  [8]  = "#5f5a6f",  /* black   */
  [9]  = "#A4616E",  /* red     */
  [10] = "#D9546E", /* green   */
  [11] = "#B1827D", /* yellow  */
  [12] = "#BE7784", /* blue    */
  [13] = "#AA898A", /* magenta */
  [14] = "#E29B9A", /* cyan    */
  [15] = "#c3c3c4", /* white   */

  /* special colors */
  [256] = "#121016", /* background */
  [257] = "#c3c3c4", /* foreground */
  [258] = "#c3c3c4",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
