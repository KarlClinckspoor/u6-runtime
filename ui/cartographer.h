/* Ultima Cartographer, opened from the settings screen (cartographer.c). */
#ifndef PORT_CARTOGRAPHER_H
#define PORT_CARTOGRAPHER_H

/* Opens the browser on GAME's map (the site's id: "md", "u6", "se") with the Hero's journey log LOG
 * (0: none), by way of PAGE, an .html file this writes, by its full path. 0, or -1: it could not */
int cartographer_open(const char *game, const char *log, const char *page);

#endif
