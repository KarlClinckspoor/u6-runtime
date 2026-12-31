/* a.c's functions, in another file as in the ports */
extern int count;
static int twice(void) { return count *= 2; }
int draw(void) { return ++count; }
int nested(int n) { return n + twice(); }
int look(void) { return count; }
void put(int x, int y) { (void)(x + y); }
void fill(int *p) { *p = 5; }
