const char *colorname[] = {

  /* 8 normal colors */
  [0] = "#2b4455", /* black   */
  [1] = "#76E2FC", /* red     */
  [2] = "#95A5BC", /* green   */
  [3] = "#99B3D0", /* yellow  */
  [4] = "#98D8F8", /* blue    */
  [5] = "#B3E7FC", /* magenta */
  [6] = "#E5D9EE", /* cyan    */
  [7] = "#cad0d4", /* white   */

  /* 8 bright colors */
  [8]  = "#76848e",  /* black   */
  [9]  = "#76E2FC",  /* red     */
  [10] = "#95A5BC", /* green   */
  [11] = "#99B3D0", /* yellow  */
  [12] = "#98D8F8", /* blue    */
  [13] = "#B3E7FC", /* magenta */
  [14] = "#E5D9EE", /* cyan    */
  [15] = "#cad0d4", /* white   */

  /* special colors */
  [256] = "#2b4455", /* background */
  [257] = "#cad0d4", /* foreground */
  [258] = "#cad0d4",     /* cursor */
};

/* Default colors (colorname index)
 * foreground, background, cursor */
 unsigned int defaultbg = 0;
 unsigned int defaultfg = 257;
 unsigned int defaultcs = 258;
 unsigned int defaultrcs= 258;
