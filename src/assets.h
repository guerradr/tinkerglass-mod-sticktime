#ifndef ASSETS_H
#define ASSETS_H

/* Write the embedded game files and fonts under base when missing or from another embed version.
 * 0 when the tree is ready, -1 when a file could not be written. */
int assets_ensure(const char *base);

#endif
