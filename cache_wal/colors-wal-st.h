const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#19103f", /* black   */
  [1] = "#6B5EDD", /* red     */
  [2] = "#A864AF", /* green   */
  [3] = "#9974EA", /* yellow  */
  [4] = "#EBA4B2", /* blue    */
  [5] = "#A88BF0", /* magenta */
  [6] = "#DA9AF0", /* cyan    */
  [7] = "#c5c3cf", /* white   */

  /* 8 bright colors */
  [8]  = "#6b677d",  /* black   */
  [9]  = "#6B5EDD",  /* red     */
  [10] = "#A864AF", /* green   */
  [11] = "#9974EA", /* yellow  */
  [12] = "#EBA4B2", /* blue    */
  [13] = "#A88BF0", /* magenta */
  [14] = "#DA9AF0", /* cyan    */
  [15] = "#c5c3cf", /* white   */

  /* special colors */
  [256] = "#19103f", /* background */
  [257] = "#c5c3cf", /* foreground */
  [258] = "#c5c3cf",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
