const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#0a0a19", /* black   */
  [1] = "#847C90", /* red     */
  [2] = "#7C8293", /* green   */
  [3] = "#9894A6", /* yellow  */
  [4] = "#B4B4CF", /* blue    */
  [5] = "#BEC3DC", /* magenta */
  [6] = "#CBD3EB", /* cyan    */
  [7] = "#c1c1c5", /* white   */

  /* 8 bright colors */
  [8]  = "#59596e",  /* black   */
  [9]  = "#847C90",  /* red     */
  [10] = "#7C8293", /* green   */
  [11] = "#9894A6", /* yellow  */
  [12] = "#B4B4CF", /* blue    */
  [13] = "#BEC3DC", /* magenta */
  [14] = "#CBD3EB", /* cyan    */
  [15] = "#c1c1c5", /* white   */

  /* special colors */
  [256] = "#0a0a19", /* background */
  [257] = "#c1c1c5", /* foreground */
  [258] = "#c1c1c5",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
