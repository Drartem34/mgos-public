const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#191315", /* black   */
  [1] = "#BB68B5", /* red     */
  [2] = "#A49699", /* green   */
  [3] = "#979AA6", /* yellow  */
  [4] = "#ADACB0", /* blue    */
  [5] = "#CDA5AD", /* magenta */
  [6] = "#C6BBBE", /* cyan    */
  [7] = "#c5c4c4", /* white   */

  /* 8 bright colors */
  [8]  = "#715c61",  /* black   */
  [9]  = "#BB68B5",  /* red     */
  [10] = "#A49699", /* green   */
  [11] = "#979AA6", /* yellow  */
  [12] = "#ADACB0", /* blue    */
  [13] = "#CDA5AD", /* magenta */
  [14] = "#C6BBBE", /* cyan    */
  [15] = "#c5c4c4", /* white   */

  /* special colors */
  [256] = "#191315", /* background */
  [257] = "#c5c4c4", /* foreground */
  [258] = "#c5c4c4",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
