/* What tools/argorder.py must report (each line with a BAD) and must not (the others). */
int draw(void);
int nested(int);
int look(void);
void put(int x, int y);
void fill(int *p);
int count;
static int table[8];
static int twice(void) { return count * 2; }	/* b.c's changes something, this one does not */

int tried(int (*any)(void), int *p)
{
	int i = 0, a = 1, b;
	put(draw(), draw());	/* BAD: two draws */
	put(nested(1),	/* BAD: over two lines, through a function */
		nested(2));
	put(i++, i);	/* BAD */
	put(count = 1, look());	/* BAD: one changes what the other reads */
	put(draw(), any());	/* BAD: a call through a pointer, to draw or look */
	a = draw() - draw();	/* BAD */
	table[draw() & 7] = draw();	/* BAD */
	count += draw();	/* BAD: draw changes count */
	fill(&b);
	put(*p, (fill(&b), 1));	/* BAD: p may be b's address */
	put(draw(), 3);
	put(look(), look());
	put(twice(), look());
	a += draw() + draw();	/* the same sum */
	b = (i++, i) + (a && draw());
	put(i++, a++);
	p[0] = a = 2;
	put(sizeof draw() + 1, draw());
	any = draw;
	return any() ? draw() : draw() + b;
}
