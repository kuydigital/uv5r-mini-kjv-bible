// Joel, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
// text: do not edit.
/* A small inflate (RFC 1951, raw deflate) for one block at a time.
 * No globals, no malloc: the caller gives the working memory. Plain C, so it builds on a PC and for the radio. */
#ifndef KJV_INFLATE_H
#define KJV_INFLATE_H

#include <stdint.h>

typedef struct {
	uint16_t count[16];    /* codes of each length */
	uint16_t sym[288];     /* symbols in code order */
} InfTree;

typedef struct {
	InfTree lt, dt;        /* literal/length and distance trees */
	uint8_t lens[320];     /* code lengths while a dynamic block's trees are read */
} InfWork;                 /* 1,536 bytes */

/* The next input byte, or -1 when there is none. */
typedef int (*InfGet)(void *ctx);

/* Unpacks one raw deflate stream into out. Returns the number of bytes, or -1: bad data, or more than cap. */
int32_t INF_Unpack(InfGet get, void *ctx, uint8_t *out, uint32_t cap, InfWork *w);

#endif

/* Reads the data file that tools/pack.py makes: books, chapters, text, and lines that fit the screen.
 * Plain C with no radio calls, so it builds on a PC too. The caller says how bytes of the file are read. */
#ifndef KJV_BIBLE_H
#define KJV_BIBLE_H

#include <stdint.h>

#define BIBLE_BLOCK 4096u
#define BIBLE_WORK  (BIBLE_BLOCK + sizeof(InfWork))   /* bytes of working memory BIBLE_Open needs */
#define BIBLE_COLS  21u                               /* characters on one line of the screen */

/* Reads len bytes of the data file from off into buf. Returns 0, or something else when it can't. */
typedef int (*BibleRead)(void *ctx, uint32_t off, void *buf, uint32_t len);

typedef struct {
	BibleRead rd;
	void     *ctx;
	uint8_t  *text;        /* the block that is unpacked now */
	InfWork  *w;
	uint32_t  text_len;    /* of the whole text */
	uint32_t  books_off, chapters_off, verses_off, blocks_off;
	uint32_t  in_off, in_end;   /* the packed block being read */
	uint16_t  chapters, blocks;
	uint16_t  cur;         /* which block is in text; 0xFFFF: none */
	uint16_t  cur_len;
	uint8_t   books;
	uint8_t   in_n, in_i;
	uint8_t   in[64];
} Bible;

/* work: BIBLE_WORK bytes, aligned for uint16_t. Returns 0, or -1: not a data file of ours, or it can't be read. */
int      BIBLE_Open(Bible *b, BibleRead rd, void *ctx, void *work);

/* Book i (0 is the first): its name and how many chapters. -1: no such book. */
int      BIBLE_Book(Bible *b, unsigned book, char name[16], unsigned *chapters);

typedef struct {
	uint32_t start, end;   /* in the text */
	uint16_t first;        /* index of its first verse */
	uint16_t verses;       /* how many */
} BibleChapter;

/* Chapter (1 is the first) of a book. -1: no such chapter. */
int      BIBLE_Chapter(Bible *b, unsigned book, unsigned chapter, BibleChapter *c);

/* Where a verse (1 is the first) of the chapter starts in the text; verses + 1 gives the chapter's end. */
uint32_t BIBLE_Verse(Bible *b, const BibleChapter *c, unsigned verse);

/* Which verse of the chapter pos is in (1 is the first). */
unsigned BIBLE_VerseAt(Bible *b, const BibleChapter *c, uint32_t pos);

/* Copies up to n bytes of text from pos. Returns how many (fewer at the end of the text), or -1: bad data. */
int32_t  BIBLE_Text(Bible *b, uint32_t pos, uint8_t *buf, uint32_t n);

/* The next line of the screen from pos, not past end: whole words, at most BIBLE_COLS characters, and a verse always
 * starts a line. Returns where the line after it starts; the same as pos when pos is end or the data is bad. */
uint32_t BIBLE_Line(Bible *b, uint32_t pos, uint32_t end, char line[BIBLE_COLS + 1]);

#endif


typedef struct {
	InfGet   get;
	void    *ctx;
	uint32_t bits;     /* bits not used yet, the next one lowest */
	int      n;        /* how many */
	int      bad;      /* the input ran out, or a code was not in its tree */
} In;

static const uint16_t kLenBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83,
                                       99, 115, 131, 163, 195, 227, 258 };
static const uint8_t  kLenBits[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5,
                                       5, 0 };
static const uint16_t kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t  kDistBits[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11,
                                        11, 12, 12, 13, 13 };
static const uint8_t  kOrder[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

static uint32_t bits(In *in, int n)
{
	uint32_t v;

	while (in->n < n) {
		int c = in->get(in->ctx);

		if (c < 0) {
			in->bad = 1;
			return 0;
		}
		in->bits |= (uint32_t)c << in->n;
		in->n += 8;
	}
	v = in->bits & ((1u << n) - 1u);
	in->bits >>= n;
	in->n -= n;
	return v;
}

static void build(InfTree *t, const uint8_t *lens, unsigned num)
{
	uint16_t offs[16];
	unsigned i, sum = 0;

	for (i = 0; i < 16; i++)
		t->count[i] = 0;
	for (i = 0; i < num; i++)
		t->count[lens[i]]++;
	t->count[0] = 0;
	for (i = 0; i < 16; i++) {
		offs[i] = (uint16_t)sum;
		sum += t->count[i];
	}
	for (i = 0; i < num; i++)
		if (lens[i])
			t->sym[offs[lens[i]]++] = (uint16_t)i;
}

static unsigned symbol(In *in, const InfTree *t)
{
	int sum = 0, cur = 0, len = 0;

	do {
		cur = 2 * cur + (int)bits(in, 1);
		if (++len > 15 || in->bad) {
			in->bad = 1;
			return 0;
		}
		sum += t->count[len];
		cur -= t->count[len];
	} while (cur >= 0);
	return t->sym[sum + cur];
}

static void fixed_trees(InfWork *w)
{
	unsigned i;

	for (i = 0; i < 144; i++) w->lens[i] = 8;
	for (; i < 256; i++) w->lens[i] = 9;
	for (; i < 280; i++) w->lens[i] = 7;
	for (; i < 288; i++) w->lens[i] = 8;
	build(&w->lt, w->lens, 288);
	for (i = 0; i < 30; i++) w->lens[i] = 5;
	build(&w->dt, w->lens, 30);
}

static int dynamic_trees(In *in, InfWork *w)
{
	unsigned hlit = bits(in, 5) + 257, hdist = bits(in, 5) + 1, hclen = bits(in, 4) + 4, i, n;
	uint8_t  cl[19];

	if (in->bad || hlit > 286 || hdist > 30)
		return -1;
	for (i = 0; i < 19; i++)
		cl[i] = 0;
	for (i = 0; i < hclen; i++)
		cl[kOrder[i]] = (uint8_t)bits(in, 3);
	build(&w->lt, cl, 19);                      /* lt holds the code-length tree for a moment */
	for (n = 0; n < hlit + hdist;) {
		unsigned s = symbol(in, &w->lt), rep, v;

		if (in->bad)
			return -1;
		if (s < 16) {
			w->lens[n++] = (uint8_t)s;
			continue;
		}
		if (s == 16) {
			if (!n)
				return -1;
			v = w->lens[n - 1];
			rep = 3 + bits(in, 2);
		} else if (s == 17) {
			v = 0;
			rep = 3 + bits(in, 3);
		} else {
			v = 0;
			rep = 11 + bits(in, 7);
		}
		if (in->bad || n + rep > hlit + hdist)
			return -1;
		while (rep--)
			w->lens[n++] = (uint8_t)v;
	}
	if (!w->lens[256])                          /* no end-of-block code */
		return -1;
	build(&w->lt, w->lens, hlit);
	build(&w->dt, w->lens + hlit, hdist);
	return 0;
}

int32_t INF_Unpack(InfGet get, void *ctx, uint8_t *out, uint32_t cap, InfWork *w)
{
	In       in = { get, ctx, 0, 0, 0 };
	uint32_t o = 0;
	unsigned last;

	do {
		unsigned type;

		last = bits(&in, 1);
		type = bits(&in, 2);
		if (in.bad)
			return -1;
		if (type == 0) {                        /* stored */
			uint32_t len, nlen;

			bits(&in, in.n & 7);
			len = bits(&in, 16);
			nlen = bits(&in, 16);
			if (in.bad || (len ^ 0xFFFFu) != nlen || len > cap - o)
				return -1;
			while (len--)
				out[o++] = (uint8_t)bits(&in, 8);
			if (in.bad)
				return -1;
			continue;
		}
		if (type == 1)
			fixed_trees(w);
		else if (type != 2 || dynamic_trees(&in, w))
			return -1;
		for (;;) {
			unsigned s = symbol(&in, &w->lt), len, dist;

			if (in.bad)
				return -1;
			if (s < 256) {
				if (o >= cap)
					return -1;
				out[o++] = (uint8_t)s;
				continue;
			}
			if (s == 256)
				break;
			s -= 257;
			if (s >= 29)
				return -1;
			len = kLenBase[s] + bits(&in, kLenBits[s]);
			s = symbol(&in, &w->dt);
			if (in.bad || s >= 30)
				return -1;
			dist = kDistBase[s] + bits(&in, kDistBits[s]);
			if (in.bad || dist > o || len > cap - o)
				return -1;
			while (len--) {
				out[o] = out[o - dist];
				o++;
			}
		}
	} while (!last);
	return (int32_t)o;
}


static uint32_t u16at(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32at(const uint8_t *p) { return u16at(p) | u16at(p + 2) << 16; }

static int read32(Bible *b, uint32_t off, uint32_t *v)
{
	uint8_t p[4];

	if (b->rd(b->ctx, off, p, 4))
		return -1;
	*v = u32at(p);
	return 0;
}

int BIBLE_Open(Bible *b, BibleRead rd, void *ctx, void *work)
{
	uint8_t h[24];

	b->rd = rd;
	b->ctx = ctx;
	b->w = (InfWork *)work;
	b->text = (uint8_t *)work + sizeof(InfWork);
	b->cur = 0xFFFFu;
	if (rd(ctx, 0, h, sizeof h))
		return -1;
	if (h[0] != 'K' || h[1] != 'J' || h[2] != 'V' || h[3] != 'B' || h[4] != 2 || u16at(h + 10) != BIBLE_BLOCK)
		return -1;
	b->books = h[5];
	b->chapters = (uint16_t)u16at(h + 6);
	b->blocks = (uint16_t)u16at(h + 8);
	b->text_len = u32at(h + 12);
	b->books_off = 24;
	b->chapters_off = b->books_off + 20u * b->books;
	b->verses_off = b->chapters_off + 6u * (b->chapters + 1u);
	b->blocks_off = b->verses_off + 2u * u16at(h + 20);
	return 0;
}

int BIBLE_Book(Bible *b, unsigned book, char name[16], unsigned *chapters)
{
	uint8_t e[20];

	if (book >= b->books || b->rd(b->ctx, b->books_off + 20u * book, e, sizeof e))
		return -1;
	for (unsigned i = 0; i < 15; i++)
		name[i] = (char)e[i];
	name[15] = 0;
	*chapters = e[18];
	return 0;
}

int BIBLE_Chapter(Bible *b, unsigned book, unsigned chapter, BibleChapter *c)
{
	uint8_t e[20], t[12];

	if (book >= b->books || b->rd(b->ctx, b->books_off + 20u * book, e, sizeof e))
		return -1;
	if (chapter < 1 || chapter > e[18])
		return -1;
	if (b->rd(b->ctx, b->chapters_off + 6u * (u16at(e + 16) + chapter - 1u), t, sizeof t))
		return -1;
	c->start = u32at(t);
	c->first = (uint16_t)u16at(t + 4);
	c->end = u32at(t + 6);
	c->verses = (uint16_t)(u16at(t + 10) - c->first);
	return 0;
}

uint32_t BIBLE_Verse(Bible *b, const BibleChapter *c, unsigned verse)
{
	uint8_t t[2];

	if (verse < 1)
		verse = 1;
	if (verse > c->verses || b->rd(b->ctx, b->verses_off + 2u * (c->first + verse - 1u), t, sizeof t))
		return c->end;
	return c->start + u16at(t);
}

unsigned BIBLE_VerseAt(Bible *b, const BibleChapter *c, uint32_t pos)
{
	unsigned lo = 1, hi = c->verses;         /* the last verse that starts at or before pos */

	while (lo < hi) {
		unsigned mid = (lo + hi + 1u) / 2u;

		if (BIBLE_Verse(b, c, mid) <= pos)
			lo = mid;
		else
			hi = mid - 1u;
	}
	return lo;
}

static int next_byte(void *ctx)
{
	Bible *b = (Bible *)ctx;

	if (b->in_i == b->in_n) {
		uint32_t n = b->in_end - b->in_off;

		if (n > sizeof b->in)
			n = sizeof b->in;
		if (!n || b->rd(b->ctx, b->in_off, b->in, n))
			return -1;
		b->in_off += n;
		b->in_n = (uint8_t)n;
		b->in_i = 0;
	}
	return b->in[b->in_i++];
}

static int load(Bible *b, uint32_t block)
{
	int32_t n;

	if (block == b->cur)
		return 0;
	b->cur = 0xFFFFu;
	if (block >= b->blocks || read32(b, b->blocks_off + 4u * block, &b->in_off) ||
	    read32(b, b->blocks_off + 4u * block + 4u, &b->in_end))
		return -1;
	b->in_n = b->in_i = 0;
	n = INF_Unpack(next_byte, b, b->text, BIBLE_BLOCK, b->w);
	if (n <= 0)
		return -1;
	b->cur = (uint16_t)block;
	b->cur_len = (uint16_t)n;
	return 0;
}

int32_t BIBLE_Text(Bible *b, uint32_t pos, uint8_t *buf, uint32_t n)
{
	uint32_t done = 0;

	while (done < n && pos < b->text_len) {
		uint32_t at = pos % BIBLE_BLOCK, take;

		if (load(b, pos / BIBLE_BLOCK) || at >= b->cur_len)
			return -1;
		take = b->cur_len - at;
		if (take > n - done)
			take = n - done;
		for (uint32_t i = 0; i < take; i++)
			buf[done + i] = b->text[at + i];
		done += take;
		pos += take;
	}
	return (int32_t)done;
}

uint32_t BIBLE_Line(Bible *b, uint32_t pos, uint32_t end, char line[BIBLE_COLS + 1])
{
	uint8_t  t[BIBLE_COLS + 1];
	uint32_t want = end > pos ? end - pos : 0, n, cut;
	int32_t  got;

	line[0] = 0;
	if (want > sizeof t)
		want = sizeof t;
	got = BIBLE_Text(b, pos, t, want);
	if (got <= 0)
		return pos;
	n = (uint32_t)got;
	for (cut = 0; cut < n && cut < BIBLE_COLS && t[cut] != '\n'; cut++)
		;
	if (cut < n && t[cut] == '\n') {             /* the verse ends on this line */
		n = cut;
		pos += cut + 1u;
	} else if (cut < n && t[cut] == ' ') {       /* a word ends exactly at the edge */
		n = cut;
		pos += cut + 1u;
	} else if (cut == n) {                       /* the text ends here */
		pos += n;
	} else {                                     /* in a word: back to the space before it */
		uint32_t sp = cut;

		while (sp && t[sp - 1] != ' ')
			sp--;
		if (sp) {
			n = sp - 1u;
			pos += sp;
		} else {                                 /* one word longer than the line */
			n = cut;
			pos += cut;
		}
	}
	for (uint32_t i = 0; i < n; i++)
		line[i] = (char)t[i];
	line[n] = 0;
	return pos;
}

const unsigned char kText[4758] = {
75,74,86,66,2,1,3,0,3,0,0,16,156,42,0,0,150,18,0,0,73,0,0,0,74,79,69,76,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,164,10,0,0,20,0,146,30,0,0,52,0,156,42,
0,0,73,0,0,0,61,0,198,0,55,1,247,1,119,2,13,3,150,3,225,3,93,4,207,4,91,5,50,6,16,7,177,7,32,8,125,8,250,8,131,9,19,10,0,0,172,0,175,1,106,2,199,2,116,3,203,3,106,4,243,4,144,5,
33,6,232,6,110,7,36,8,180,8,250,8,195,9,213,10,25,11,223,11,252,12,73,13,244,13,216,14,49,15,211,15,121,16,6,17,209,17,47,18,146,18,13,19,0,0,111,0,83,1,209,1,172,2,25,3,165,3,33,4,211,4,83,5,
186,5,76,6,208,6,95,7,207,7,38,8,247,8,161,9,177,10,95,11,175,11,230,0,0,0,80,7,0,0,246,13,0,0,150,18,0,0,149,87,219,142,219,56,12,125,207,87,168,79,251,98,12,118,218,110,47,201,67,33,219,76,172,70,
150,12,73,78,214,251,255,31,178,135,148,100,59,51,233,94,128,2,157,72,36,69,30,30,94,252,170,210,64,234,238,67,175,252,89,254,182,252,119,26,116,82,157,30,73,37,175,126,122,178,114,21,189,99,169,137,210,48,147,125,57,124,84,3,
233,128,43,19,27,181,144,242,182,87,35,185,70,105,215,171,139,185,145,194,53,126,89,203,183,198,13,186,53,73,187,20,215,183,32,248,162,240,214,32,70,84,75,228,32,167,22,63,7,213,235,5,102,125,80,116,203,167,172,193,135,172,45,18,
103,40,82,136,63,14,159,84,162,252,136,156,119,131,177,125,32,113,214,164,236,142,165,244,230,82,84,96,192,108,103,89,244,241,12,71,158,159,81,23,114,20,116,50,222,189,28,62,103,132,238,131,233,6,241,107,210,118,164,0,28,199,28,142,
165,115,170,129,49,166,221,28,19,208,72,228,78,229,141,7,245,34,240,68,181,211,238,90,12,255,90,125,39,244,212,68,162,48,25,107,17,132,216,120,57,252,161,244,93,95,73,178,214,135,217,93,117,232,99,142,254,78,52,229,71,6,127,183,
107,246,250,96,248,13,1,255,110,28,84,91,234,244,28,169,230,210,209,93,46,78,234,140,156,153,164,144,207,110,78,184,62,171,115,240,99,70,127,244,115,26,94,14,95,68,72,43,39,120,138,168,7,217,230,9,255,240,123,92,132,26,141,138,
41,120,119,41,142,153,52,64,91,185,121,108,9,180,186,15,30,175,39,2,27,149,14,36,78,228,95,240,72,43,11,195,89,17,231,27,22,3,209,117,47,118,9,128,68,132,95,14,95,87,81,171,77,207,94,220,16,144,186,235,152,40,155,106,
117,184,146,220,156,205,69,165,64,116,92,117,70,221,19,199,221,89,210,142,37,139,78,7,117,62,7,226,203,73,156,104,131,118,112,36,242,143,64,236,6,220,23,117,164,52,209,203,225,27,28,64,33,177,95,87,130,147,55,19,46,40,128,139,
9,61,101,32,84,212,221,181,179,96,166,32,201,86,135,57,182,252,30,236,49,93,151,140,244,119,185,27,57,72,100,130,144,197,75,37,121,206,233,118,252,54,97,98,212,239,82,204,173,33,71,48,5,67,49,129,49,245,248,183,168,70,227,12,
128,10,56,69,150,3,240,124,253,93,238,207,134,208,24,96,93,128,236,155,181,244,179,28,82,113,90,131,232,124,112,155,232,241,129,89,124,14,151,129,192,60,101,35,222,88,54,116,153,77,28,136,163,125,125,5,45,153,174,58,14,64,16,111,
121,254,85,160,25,185,124,50,171,229,152,179,139,18,143,81,156,174,46,220,7,6,139,221,171,39,200,165,37,228,174,50,94,128,209,225,6,8,42,52,107,140,19,176,132,51,61,124,249,40,55,183,119,158,87,248,43,133,246,33,20,120,81,12,
23,144,4,197,42,18,205,218,99,178,130,182,209,111,118,244,52,217,42,39,189,82,231,198,38,71,241,193,195,70,168,198,4,2,241,0,111,141,232,167,95,4,245,114,33,92,221,72,128,190,47,102,70,110,29,175,159,132,135,82,206,145,44,64,
40,13,86,24,43,29,165,176,227,88,176,198,201,202,141,234,141,182,73,135,163,84,125,3,150,147,248,236,204,101,72,220,233,87,114,191,87,70,233,93,60,60,175,185,249,175,204,230,208,6,12,40,192,243,158,220,210,154,96,22,209,125,198,227,
174,75,230,188,8,141,48,99,34,130,234,216,61,13,32,44,141,192,23,140,25,91,187,52,234,34,19,72,140,1,93,118,145,61,168,248,255,98,226,225,28,83,245,105,117,173,158,148,214,17,22,53,87,97,190,135,131,104,221,86,199,53,126,12,
196,15,251,31,15,214,16,183,230,65,224,138,61,232,105,213,35,55,97,238,164,241,174,80,128,90,12,254,162,80,55,240,158,219,24,82,131,231,190,176,17,76,192,13,236,218,35,90,194,179,240,30,14,211,66,178,1,232,70,152,36,227,223,234,
222,161,180,158,160,93,66,252,113,120,253,154,233,69,36,174,6,159,48,156,16,112,159,33,229,33,108,125,95,186,204,69,163,85,48,192,129,114,123,70,28,222,234,84,138,3,53,234,242,101,27,252,21,102,122,127,119,79,250,74,97,56,34,251,
198,244,132,88,86,39,228,57,98,26,120,237,62,100,119,9,35,145,221,197,248,76,168,47,54,141,226,70,169,253,201,125,101,215,11,22,32,140,93,199,121,84,104,76,115,192,8,20,40,164,234,48,217,175,98,6,229,77,211,214,233,171,247,112,
228,59,186,17,167,171,81,57,211,92,160,156,3,78,255,70,244,179,9,101,208,244,116,3,132,212,151,166,32,79,174,4,131,42,224,99,228,119,141,134,107,51,235,182,220,112,251,127,232,16,216,234,126,223,35,242,208,223,152,143,220,123,86,82,
210,230,95,192,190,87,214,3,157,106,162,158,53,189,255,25,6,0,82,173,69,166,150,50,226,195,60,98,3,229,54,241,215,58,226,163,159,153,222,220,250,52,150,32,35,43,4,202,125,225,17,227,146,54,238,40,27,224,191,85,38,240,64,97,
239,162,122,91,81,92,21,220,150,182,29,135,155,86,173,178,19,86,98,93,117,122,236,10,82,1,101,40,95,172,247,104,101,57,51,85,8,4,159,251,85,4,75,112,119,93,21,27,174,87,41,59,144,151,219,88,156,176,172,244,121,69,202,231,
57,54,116,218,186,200,76,228,121,24,72,177,151,237,233,148,215,140,12,58,87,178,108,217,24,20,57,66,94,49,26,204,88,41,140,82,254,45,91,96,236,160,166,207,200,166,172,209,50,91,74,51,2,193,75,63,102,193,109,53,70,186,62,113,
215,228,44,151,4,51,235,114,171,128,226,152,87,203,150,6,147,9,49,178,180,240,179,205,187,192,113,215,39,99,69,0,197,223,231,125,158,248,255,157,189,230,137,189,90,91,59,22,149,146,100,89,94,231,5,77,9,149,98,167,167,108,42,175,
245,50,79,17,29,166,64,109,205,227,206,147,199,203,193,99,6,198,83,109,174,242,83,190,128,80,35,217,190,244,7,108,216,188,115,203,54,39,27,141,55,185,21,118,88,35,140,103,18,230,140,38,63,101,84,107,102,247,86,176,87,78,205,19,
35,21,64,252,41,184,203,199,193,6,190,180,216,52,183,224,117,147,39,64,230,69,229,74,204,197,212,214,54,23,244,194,11,250,134,177,225,47,173,46,63,90,117,42,77,198,25,159,32,147,230,69,234,40,213,197,146,213,235,50,29,91,139,113,
158,75,249,107,142,36,95,3,149,28,77,25,61,178,158,237,238,59,107,198,54,119,3,254,153,69,51,11,238,58,212,15,161,85,124,212,1,190,48,175,81,89,216,185,0,233,32,155,228,178,181,194,42,43,101,128,130,185,150,248,144,208,107,60,
98,239,126,172,3,54,147,134,192,159,102,229,43,240,193,65,184,117,221,61,104,242,131,147,102,18,203,23,203,64,46,203,159,89,124,173,219,120,207,221,254,141,63,136,147,219,24,15,167,239,111,113,66,217,201,70,26,60,63,35,19,205,164,229,
244,86,108,125,130,17,107,222,131,89,63,176,214,121,252,55,141,87,91,114,228,54,12,252,159,83,240,0,83,91,107,123,95,177,63,82,28,9,146,232,225,67,33,169,153,40,247,63,72,26,32,41,201,19,111,85,126,252,32,65,16,108,52,26,
80,122,83,121,162,85,165,73,91,171,200,103,138,202,120,165,51,47,171,187,241,125,184,39,101,205,149,148,198,146,161,225,203,233,233,171,108,146,142,121,170,7,255,90,52,44,46,52,132,72,188,233,196,173,154,72,223,200,167,106,148,35,185,139,
165,87,217,74,11,110,241,189,252,237,66,240,213,230,66,170,215,241,122,222,246,82,214,177,57,184,155,60,245,81,223,121,195,68,44,26,111,252,248,122,122,122,218,204,109,136,125,181,94,50,63,102,50,73,221,130,233,182,232,120,65,71,183,190,
42,252,43,255,117,218,205,138,205,40,174,106,140,164,115,221,35,94,77,57,6,63,194,57,48,161,191,169,91,50,225,217,124,238,142,187,138,37,223,220,235,85,133,97,15,2,6,226,75,66,19,215,8,39,26,0,240,38,75,247,41,224,102,128,
112,49,61,46,202,127,158,158,158,249,116,44,97,106,155,130,242,225,126,86,73,227,217,155,223,179,202,75,244,106,5,254,128,86,229,160,28,9,48,138,223,188,134,133,227,70,102,10,130,178,49,232,148,129,211,97,229,78,52,127,92,113,56,88,
193,124,145,213,72,248,241,232,206,135,92,214,70,32,8,178,164,154,39,142,104,241,136,101,123,125,177,10,253,17,201,49,234,206,132,37,201,25,71,177,51,195,98,241,62,27,238,252,14,237,71,138,197,33,112,44,216,93,65,64,79,169,222,19,
105,102,134,10,252,174,129,77,55,99,193,201,111,2,232,21,136,241,190,25,148,208,23,144,68,146,240,246,243,197,151,101,106,130,211,200,71,74,120,56,232,1,58,245,236,249,173,64,171,17,35,66,8,195,64,145,13,248,148,86,61,254,190,238,
139,159,191,26,185,252,14,207,65,152,10,222,47,110,166,204,117,245,143,9,158,51,234,187,108,134,21,238,56,55,103,240,0,129,106,149,130,37,135,139,83,226,66,89,145,139,31,64,154,57,33,126,102,10,179,165,195,113,94,236,64,206,72,176,
18,207,245,40,21,100,108,79,17,208,29,92,116,147,177,61,82,219,234,43,36,42,204,78,75,119,21,139,11,112,79,57,189,2,160,92,23,192,207,49,134,224,240,50,206,38,224,5,244,82,56,147,118,151,150,179,205,86,133,37,139,5,238,236,
44,110,200,72,207,207,205,223,28,13,37,102,142,84,62,42,56,161,46,210,177,116,206,194,79,36,36,227,183,47,135,66,236,166,237,26,109,33,10,45,141,226,213,1,148,21,200,204,90,244,103,221,176,10,213,35,219,142,6,25,103,10,67,199,
60,139,83,52,89,143,196,220,3,51,98,208,221,116,46,104,84,237,194,47,214,165,176,88,112,103,1,170,225,86,112,116,175,96,91,171,212,106,80,100,20,34,160,93,209,139,61,97,98,203,21,80,116,171,16,228,151,18,247,194,209,141,64,144,
191,119,210,150,139,164,169,147,69,232,37,254,217,228,85,150,138,95,160,250,7,116,64,159,247,227,226,76,251,116,71,152,124,130,195,17,134,238,167,206,76,244,96,225,210,20,243,84,11,29,76,138,190,41,130,167,90,136,198,150,63,86,218,5,
58,129,108,105,48,212,23,185,98,253,120,21,163,234,209,67,147,24,24,199,61,129,61,235,13,223,3,56,21,223,215,211,243,87,117,1,99,76,43,87,7,148,81,23,145,139,76,13,17,188,99,31,124,196,51,249,136,139,25,250,221,66,197,25,
212,228,141,68,19,12,63,86,11,102,234,162,99,164,82,248,61,161,180,116,230,84,152,42,222,131,238,56,243,119,29,251,218,205,18,170,128,209,212,162,2,73,177,28,0,71,80,42,31,13,151,236,194,163,41,235,235,181,2,212,5,8,242,50,
239,155,2,178,190,177,52,60,88,92,168,211,75,98,40,20,88,55,169,62,128,150,69,248,152,162,99,250,114,122,126,82,3,244,151,105,43,100,134,211,55,206,193,104,117,95,53,237,157,187,219,222,135,118,34,244,225,209,217,51,31,229,10,208,
67,212,6,28,88,185,45,114,189,183,250,67,90,237,161,169,205,216,91,34,109,219,240,11,76,88,145,217,123,154,163,116,145,102,141,6,47,254,162,72,52,176,27,226,98,242,185,58,30,203,126,43,226,27,215,32,156,172,124,99,235,232,176,240,
99,158,16,234,203,246,74,102,137,68,218,196,139,131,41,66,122,0,128,213,245,247,221,71,224,229,250,247,27,153,176,131,30,164,128,131,7,93,241,42,240,195,86,86,181,222,81,210,3,74,73,202,48,10,121,113,216,92,240,217,243,163,179,93,
13,193,184,220,110,168,209,13,38,130,59,168,1,121,227,183,205,116,176,33,108,99,14,30,142,198,104,249,153,119,174,146,221,227,77,231,102,196,82,52,112,135,41,13,157,193,172,5,11,199,223,143,229,136,244,101,25,203,194,22,56,84,35,166,
93,234,108,232,22,132,37,32,225,62,170,143,194,116,114,165,136,41,199,237,17,116,216,142,51,220,30,101,127,214,214,53,67,183,182,177,7,53,138,248,13,138,222,176,200,228,90,251,136,1,17,254,248,168,42,124,0,16,65,159,124,174,57,56,
10,77,213,63,32,153,74,107,243,26,249,56,78,91,45,227,85,192,75,57,65,73,51,166,52,223,71,8,170,93,11,84,176,44,106,229,90,151,168,49,120,98,117,199,181,26,255,59,234,17,229,207,143,81,242,116,81,252,27,60,166,229,212,153,
62,73,195,51,41,106,178,13,150,102,245,73,136,101,148,242,220,161,19,253,239,96,126,149,164,230,163,138,32,167,40,81,76,84,3,210,194,18,117,110,55,75,234,103,190,146,219,49,220,167,217,160,223,65,119,48,107,243,249,1,131,207,84,70,
81,137,44,5,159,246,255,122,189,140,147,52,230,114,27,228,123,158,40,33,55,178,141,6,130,233,168,13,237,40,74,60,84,126,166,106,128,31,200,245,110,146,136,43,62,161,106,19,20,255,143,50,76,241,136,43,241,200,160,79,241,166,49,82,
202,214,182,58,225,63,7,169,74,5,109,158,87,48,104,167,242,60,243,201,3,191,156,94,190,30,217,159,38,186,11,7,248,45,53,99,237,179,68,204,252,254,49,115,230,153,173,37,8,165,74,173,239,90,171,203,136,146,92,184,162,241,190,60,
109,223,48,91,201,242,148,73,125,233,64,252,9,179,143,173,219,39,142,236,213,43,246,111,165,195,103,130,136,104,253,74,248,207,7,5,39,28,87,63,255,158,6,53,249,24,132,83,16,254,84,19,209,11,255,121,225,236,159,93,100,161,143,145,
170,104,138,42,98,118,16,165,109,72,189,83,92,146,182,60,110,61,28,195,72,202,104,165,221,177,148,96,146,46,115,192,25,237,221,35,203,28,163,123,12,130,227,196,80,195,215,31,166,148,99,218,15,174,88,186,140,43,195,149,103,133,41,1,
149,73,125,212,245,186,78,207,217,220,120,110,194,155,223,151,94,151,33,114,123,199,249,244,220,136,34,108,172,163,178,84,160,140,212,233,48,102,20,231,50,109,74,43,48,109,246,191,193,158,202,21,136,26,145,204,147,206,135,131,40,107,93,191,
179,228,180,140,77,130,242,94,246,66,185,178,178,13,166,77,80,26,88,216,226,143,150,212,73,99,1,217,246,105,234,67,180,60,178,144,104,10,207,11,224,76,35,87,117,208,241,172,99,3,106,109,248,23,141,86,91,174,219,56,12,253,207,42,
180,128,32,232,237,244,49,77,62,6,74,196,216,154,200,162,33,201,49,220,253,47,164,135,148,108,231,222,78,129,249,9,34,139,207,195,67,82,156,204,176,152,145,120,12,116,49,54,58,211,219,39,153,206,63,41,26,107,174,188,152,59,39,92,
224,123,10,92,142,42,147,57,56,220,118,62,5,189,158,125,164,163,41,189,45,248,161,197,12,190,235,139,113,201,199,199,233,240,197,44,100,171,222,44,18,234,96,33,83,216,56,134,106,233,205,0,109,54,101,73,84,229,126,122,199,177,254,181,
33,136,77,115,99,155,75,54,124,55,163,13,148,11,60,254,3,101,220,194,84,162,232,8,153,16,130,74,116,227,97,164,120,195,189,24,240,247,42,81,191,102,82,103,121,246,247,18,150,154,204,72,228,60,14,106,205,67,180,76,41,154,133,167,
244,98,204,76,35,183,143,60,3,13,178,238,114,248,106,174,116,179,83,214,124,52,175,98,31,0,14,144,102,31,158,148,212,1,78,29,0,59,238,240,222,108,74,158,16,91,4,8,106,179,208,128,10,228,42,203,14,209,224,104,179,141,130,168,
143,93,62,31,190,85,28,122,31,92,146,226,132,204,2,199,191,147,179,189,154,126,119,45,55,148,166,12,176,134,13,114,173,219,36,78,69,182,67,118,222,198,220,42,135,251,90,183,68,3,75,42,61,52,239,54,153,123,226,65,78,62,129,15,
9,64,159,14,223,145,120,175,57,249,10,91,178,62,55,21,158,138,120,23,15,99,176,64,110,238,81,99,96,177,98,164,81,136,104,35,133,234,255,95,208,207,135,191,107,89,171,94,38,97,128,8,100,142,89,111,244,228,236,132,84,40,229,138,
177,4,211,203,101,11,236,29,76,2,224,113,69,16,149,235,237,106,88,243,105,234,217,94,169,130,197,96,89,237,24,133,135,239,247,179,118,129,72,5,0,4,79,224,116,30,89,168,224,203,233,240,195,140,137,111,193,250,65,121,223,123,4,58,
112,236,106,21,40,22,143,210,95,32,68,163,77,192,203,166,35,126,30,146,190,138,104,89,208,85,132,158,8,84,182,158,24,106,2,144,71,175,217,217,68,178,233,162,18,26,56,80,20,19,231,195,219,39,148,75,42,44,200,140,129,103,164,152,
168,65,147,103,132,156,143,59,116,99,154,34,24,215,51,63,86,145,17,134,243,121,181,108,102,178,15,224,177,72,245,237,96,114,73,72,230,116,120,123,51,54,103,26,174,0,70,44,1,194,39,53,203,18,203,81,3,23,22,32,152,158,90,131,
119,182,146,99,83,0,192,29,233,183,196,147,76,128,43,24,117,22,216,244,99,237,183,210,47,43,44,28,85,167,166,235,192,19,153,37,82,7,68,244,121,139,185,249,4,16,10,109,36,183,7,166,56,215,42,63,17,34,56,160,221,211,51,112,
26,81,204,173,188,82,156,58,36,178,47,162,2,238,116,180,213,99,245,241,18,55,98,248,203,140,147,118,151,143,149,72,254,246,8,0,99,165,12,106,129,172,139,1,43,146,31,233,220,176,2,6,2,138,102,116,217,132,193,145,156,69,244,62,
133,112,212,79,119,43,115,17,195,230,142,202,110,146,94,166,242,237,65,46,54,5,116,187,149,112,190,152,97,10,197,151,201,73,109,246,255,107,120,59,2,14,227,33,123,142,59,187,157,93,214,14,82,162,195,172,112,238,207,170,240,247,181,38,
61,197,109,70,13,140,166,174,93,118,21,155,233,165,28,42,91,192,182,38,32,235,65,185,93,83,202,152,133,94,185,246,109,143,66,39,97,21,79,44,13,89,7,208,79,191,238,144,169,96,18,24,105,187,39,123,76,21,29,104,219,116,188,108,
142,81,63,172,189,188,157,145,154,52,114,157,7,61,88,115,54,215,169,236,142,149,11,87,170,186,60,146,120,21,47,117,56,188,38,132,81,211,193,212,127,76,31,159,147,165,128,132,190,155,45,11,112,229,17,121,174,99,89,91,108,115,169,29,
218,177,51,110,198,128,2,20,130,125,205,20,171,3,35,25,109,1,246,21,235,163,180,12,173,64,239,187,224,74,42,182,69,7,78,87,145,200,18,168,141,157,76,205,17,157,140,91,48,185,235,77,175,139,76,44,39,66,164,109,0,151,166,167,
29,132,94,80,21,101,2,162,118,50,29,214,7,193,22,210,90,85,151,120,84,98,131,62,115,123,61,108,69,0,168,171,156,48,186,189,16,124,120,188,127,16,36,60,81,82,222,55,224,71,141,217,202,248,111,58,96,112,141,224,53,102,176,122,
175,73,207,50,86,94,200,221,94,58,149,133,98,235,3,197,65,197,82,252,0,60,126,24,234,150,177,236,148,182,224,63,150,156,45,27,3,201,129,113,191,223,235,56,193,66,149,30,221,7,194,211,115,208,237,103,59,193,172,252,105,99,173,111,
15,221,90,117,179,246,250,168,136,124,195,82,49,215,128,151,68,235,77,244,78,64,32,167,195,231,79,202,225,87,204,148,74,234,157,0,105,13,120,231,139,54,11,150,20,37,205,71,42,189,159,96,239,77,53,219,58,190,5,217,145,180,190,22,
52,128,198,98,13,48,114,89,101,220,135,165,169,81,96,238,175,132,62,29,126,1
};
const unsigned kTextLen = 4758;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV JOEL becomes the app's name
// and the list's title is filled in too. https://github.com/kuydigital/uv5r-mini-survival has a copy of this
// reader and makes a manual with it: it puts its own lines below, where EXTRA is between two @ signs (MANUAL, the
// words for a chapter and a verse, the titles of the chapters and a cover). Here nothing goes there.
// The branch new-testament has the version that reads a longer text out of data packs in the external flash.
#include "app/userapp.h"
#include "app/scratch.h"

#define APP_VERSION "0.5"   // raise it when you change the app

#define ROWS        10
#define NUM_GAP_MS  1500u           // a typed number starts again after this long
#define SAVE_KEY    0x314A4B4Bu     // "KKJ1": what leave() keeps

enum { LOADING, MISSING, TREE, READING, COVER };   // 0 is LOADING: the variables are zero when the app opens

extern const unsigned char kText[];
extern const unsigned      kTextLen;
enum { BOOK, CHAPTER, VERSE };


#ifndef MANUAL
#define UNIT_CHAPTERS " CH"         // after a number, at the title's right
#define UNIT_VERSES   " V"
#define UNIT_VERSE    "V"           // before the number of the verse being read
#endif

static Bible        s_b;
static BibleChapter s_c;            // the open chapter (tree), the chapter being read (reading)
static uint32_t     s_pos;          // reading: the first character on the screen
static uint32_t     s_num_ms;
static uint16_t     s_cur, s_top;   // tree: the chosen row and the first row shown, counted over all rows
static uint16_t     s_num;          // the number typed so far
static uint8_t      s_mode;
static uint8_t      s_book, s_ch;   // tree: the open book + 1 and open chapter, 0 for none; reading: the same, both set
static uint8_t      s_nch;          // chapters of the open book
static bool         s_redraw, s_title, s_wipe;
static uint8_t      s_last_book, s_last_ch;   // the place last read (book + 1, 0: none), which leave() keeps
static uint32_t     s_last_pos, s_kept_pos;   // and what the radio has kept already, not to write it again

/* ---------------------------------------------------------------------------------------------- the text */

static int rd(void *ctx, uint32_t off, void *buf, uint32_t len)
{
	uint8_t *p = (uint8_t *)buf;

	(void)ctx;
	if (off > kTextLen || len > kTextLen - off)
		return -1;
	while (len--)
		*p++ = kText[off++];
	return 0;
}

/* ---------------------------------------------------------------------------------------------- the tree
 * One list of rows: the books, under the open book its chapters, under the open chapter its verses. */

static unsigned rows(void)
{
	return s_b.books + (s_book ? s_nch : 0u) + (s_book && s_ch ? s_c.verses : 0u);
}

/* What row i is, and its number: a book from 0, a chapter or a verse from 1. */
static int row_at(unsigned i, unsigned *num)
{
	unsigned ob = s_book - 1u;

	if (!s_book || i <= ob)
		return *num = i, BOOK;
	i -= ob + 1u;
	if (s_ch) {
		if (i < s_ch)
			return *num = i + 1u, CHAPTER;
		i -= s_ch;
		if (i < s_c.verses)
			return *num = i + 1u, VERSE;
		i -= s_c.verses;
		if (i < (unsigned)(s_nch - s_ch))
			return *num = s_ch + i + 1u, CHAPTER;
		i -= s_nch - s_ch;
	} else {
		if (i < s_nch)
			return *num = i + 1u, CHAPTER;
		i -= s_nch;
	}
	return *num = ob + 1u + i, BOOK;
}

static unsigned row_of_chapter(unsigned ch) { return s_book + ch - 1u + (s_ch && ch > s_ch ? s_c.verses : 0u); }
static unsigned row_of_verse(unsigned v)   { return s_book + s_ch - 1u + v; }

static void open_book(unsigned book)
{
	char     name[16];
	unsigned n = 0;

	s_ch = 0;
	s_book = 0;
	if (BIBLE_Book(&s_b, book, name, &n) == 0) {
		s_book = (uint8_t)(book + 1u);
		s_nch = (uint8_t)n;
	}
}

static void open_chapter(unsigned ch)
{
	s_ch = BIBLE_Chapter(&s_b, s_book - 1u, ch, &s_c) == 0 ? (uint8_t)ch : 0;
}

/* The open book and chapter stay on the first rows when the list has gone past them. */
static unsigned pinned(void)
{
	unsigned p = 0;

	if (s_book && s_book - 1u < s_top)
		p++;
	if (s_book && s_ch && row_of_chapter(s_ch) < s_top + p)
		p++;
	return p;
}

static void keep_in_view(void)
{
	if (s_cur < s_top)
		s_top = s_cur;
	if (s_cur > s_top + ROWS - 1u)
		s_top = (uint16_t)(s_cur - (ROWS - 1u));
	for (int i = 0; i < 2; i++) {
		unsigned p = pinned();

		if (s_cur < s_top + p)
			s_top = (uint16_t)(s_cur - p);
	}
}

static void draw_row(int r, int kind, unsigned num, bool sel)
{
	char     b[BIBLE_COLS + 1], *o = b;
	uint16_t bg = sel ? COLOR_ACCENT : COLOR_BG;
	uint8_t  y = (uint8_t)(16 + 11 * r);

	if (kind == BOOK) {
		char     name[16];
		unsigned n;

		o = Put(o, s_book == num + 1u ? "- " : "+ ");
		if (BIBLE_Book(&s_b, num, name, &n) == 0)
			Put(o, name);
	} else if (kind == CHAPTER) {
		o = Put(o, s_ch == num ? " - " : " + ");
		o = PutInt(o, (int)num);
#ifdef MANUAL
		*o++ = ' ';
		Put(o, kTitles[kFirst[s_book - 1u] + num - 1u]);
#endif
	} else {
		uint32_t at = BIBLE_Verse(&s_b, &s_c, num);
		int32_t  n = BIBLE_Text(&s_b, at, (uint8_t *)b + 2, BIBLE_COLS - 2u);
		unsigned i = 2, digits = 0;

		b[0] = b[1] = ' ';
		while (n > 0 && i < 2u + (unsigned)n && b[i] != '\n')
			i++;
		b[i] = 0;
		UI_PrintPadded(b, 2, y, COLOR_TEXT, bg, BIBLE_COLS);
		while (b[2 + digits] >= '0' && b[2 + digits] <= '9')
			digits++;
		b[2 + digits] = 0;                                    /* the verse's number again, in its own color */
		if (!sel)
			UI_PrintString(b + 2, 2 + 6 * 2, y, COLOR_INFO, bg, 1);
		return;
	}
	UI_PrintPadded(b, 2, y, COLOR_TEXT, bg, BIBLE_COLS);
	if (!sel) {                                               /* the + or - dimmer than the name */
		b[kind == BOOK ? 1 : 2] = 0;
		UI_PrintString(b, 2, y, COLOR_DIM, bg, 1);
	}
}

static void draw_tree(bool full)
{
	char     right[8];
	unsigned total = rows(), p;

	keep_in_view();
	p = pinned();
	if (full || s_title) {
		right[0] = 0;
		if (s_book && s_ch)
			Put(PutInt(right, s_c.verses), UNIT_VERSES);
		else if (s_book)
			Put(PutInt(right, s_nch), UNIT_CHAPTERS);
		UI_TitleBar("KJV BIBLE", right);
		s_title = false;
	}
	for (int r = 0; r < ROWS; r++) {
		unsigned i = s_top + (unsigned)r, num = 0;
		int      kind;

		if ((unsigned)r < p) {                                /* a pinned row: the open book, then the open chapter */
			if (r == 0 && s_book - 1u < s_top)
				draw_row(r, BOOK, s_book - 1u, false);
			else
				draw_row(r, CHAPTER, s_ch, false);
			continue;
		}
		if (i >= total) {
			Print(r, "", COLOR_TEXT);
			continue;
		}
		kind = row_at(i, &num);
		draw_row(r, kind, num, i == s_cur);
	}
}

/* ---------------------------------------------------------------------------------------------- reading */

static bool read_chapter(unsigned book, unsigned ch)
{
	BibleChapter c;
	char         name[16];
	unsigned     n = 0;

	if (BIBLE_Book(&s_b, book, name, &n) || BIBLE_Chapter(&s_b, book, ch, &c))
		return false;
	s_book = (uint8_t)(book + 1u);
	s_nch = (uint8_t)n;
	s_ch = (uint8_t)ch;
	s_c = c;
	s_pos = c.start;
	return true;
}

static bool next_chapter(void)
{
	if (s_ch < s_nch)
		return read_chapter(s_book - 1u, s_ch + 1u);
	return s_book < s_b.books && read_chapter(s_book, 1);
}

static bool prev_chapter(void)
{
	char     name[16];
	unsigned n = 0;

	if (s_ch > 1)
		return read_chapter(s_book - 1u, s_ch - 1u);
	return s_book > 1 && BIBLE_Book(&s_b, s_book - 2u, name, &n) == 0 && read_chapter(s_book - 2u, n);
}

/* Where the screen starts that ends just before pos: n lines back, lines being cut from each verse's start. */
static uint32_t back(uint32_t pos, unsigned n)
{
	uint32_t ring[ROWS], start;
	unsigned v = BIBLE_VerseAt(&s_b, &s_c, pos > s_c.start ? pos - 1u : pos), cnt;
	char     line[BIBLE_COLS + 1];

	for (;;) {
		start = BIBLE_Verse(&s_b, &s_c, v);
		cnt = 0;
		for (uint32_t p = start; p < pos;) {
			uint32_t q = BIBLE_Line(&s_b, p, s_c.end, line);

			if (q <= p)
				break;
			ring[cnt++ % ROWS] = p;
			p = q;
		}
		if (cnt >= n || v <= 1)
			break;
		v--;
	}
	return cnt <= n ? start : ring[(cnt - n) % ROWS];
}

static uint32_t forward(uint32_t pos, unsigned n)
{
	char line[BIBLE_COLS + 1];

	while (n-- && pos < s_c.end) {
		uint32_t q = BIBLE_Line(&s_b, pos, s_c.end, line);

		if (q <= pos)
			break;
		pos = q;
	}
	return pos;
}

static void draw_reading(bool full)
{
	char     title[BIBLE_COLS + 1], right[12], name[16], line[BIBLE_COLS + 1], *o;
	unsigned n = 0, room;
	uint32_t pos = s_pos;

	if (full || s_title) {
		o = Put(right, UNIT_VERSE);
		PutInt(o, (int)BIBLE_VerseAt(&s_b, &s_c, s_pos));
		name[0] = 0;
		BIBLE_Book(&s_b, s_book - 1u, name, &n);
		for (n = 0; right[n]; n++)
			;
		room = 14u - n - (s_ch > 99 ? 4u : s_ch > 9 ? 3u : 2u);   /* the bar shows 14 characters in all: cut a long name */
		for (n = 0; name[n] && n < room; n++)
			title[n] = name[n];
		o = title + n;
		*o++ = ' ';
		PutInt(o, s_ch);
		UI_TitleBar(title, right);
		s_title = false;
	}
	for (int r = 0; r < ROWS; r++) {
		uint8_t y = (uint8_t)(16 + 11 * r);

		line[0] = 0;
		if (pos < s_c.end) {
			uint32_t q = BIBLE_Line(&s_b, pos, s_c.end, line);

			pos = q > pos ? q : s_c.end;
		}
		Print(r, line, COLOR_TEXT);
		for (n = 0; line[n] >= '0' && line[n] <= '9'; n++)        /* a verse's number in its own color */
			;
		if (n) {
			line[n] = 0;
			UI_PrintString(line, 2, y, COLOR_INFO, COLOR_BG, 1);
		}
	}
}

/* ---------------------------------------------------------------------------------------------- the app */

typedef struct { uint8_t book, ch, zero[2]; uint32_t pos; } Kept;   /* book from 0 */

static const StorageFeature_t *store(void)
{
	return (const StorageFeature_t *)SYS_Feature(SYS_FEATURE_STORE, 1);
}

static void start(void)
{
	const StorageFeature_t *st = store();
	Kept     k;
	uint32_t len = 0;
	uint8_t *work = SCRATCH_Get(&len);

	s_mode = MISSING;
	if (!work || len < BIBLE_WORK || BIBLE_Open(&s_b, rd, 0, work))
		return;
	s_mode = TREE;
	if (s_b.books == 1) {                                     /* one book: it is open from the start */
		open_book(0);
		s_cur = 1;
	}
	if (st && st->load(SAVE_KEY, &k, sizeof k) == sizeof k && read_chapter(k.book, k.ch)) {
		if (k.pos > s_c.start && k.pos < s_c.end)             /* the list opens on the verse last read */
			s_pos = k.pos;
		s_last_book = s_book;
		s_last_ch = s_ch;
		s_last_pos = s_kept_pos = s_pos;
		s_cur = (uint16_t)row_of_verse(BIBLE_VerseAt(&s_b, &s_c, s_pos));
	}
#ifdef MANUAL
	s_mode = COVER;                                           /* until a key */
#endif
}

static void enter(void)
{
	s_mode = LOADING;
	s_redraw = s_title = true;
}

static void leave(void)
{
	const StorageFeature_t *st = store();
	Kept k = { (uint8_t)(s_last_book - 1u), s_last_ch, { 0, 0 }, s_last_pos };

	if (st && s_last_book && s_last_pos != s_kept_pos)
		st->save(SAVE_KEY, &k, sizeof k);
}

static unsigned typed(int d, unsigned max)
{
	unsigned v = gAppsUptimeMs - s_num_ms < NUM_GAP_MS ? s_num * 10u + (unsigned)d : (unsigned)d;

	if (v > max)
		v = (unsigned)d;
	s_num = (uint16_t)v;
	s_num_ms = gAppsUptimeMs;
	return v;
}

static AppsResult_t key_tree(KEY_Code_t k)
{
	unsigned num = 0, total = rows();
	int      kind = row_at(s_cur, &num), d = KEY_Digit(k);

	if (k == KEY_ACT_UP && s_cur)
		s_cur--;
	if (k == KEY_ACT_DOWN && s_cur + 1u < total)
		s_cur++;
	if (k == KEY_ACT_MENU) {
		if (kind == BOOK) {
			if (s_book == num + 1u)
				s_book = s_ch = 0;
			else
				open_book(num);
			s_cur = (uint16_t)num;
		} else if (kind == CHAPTER) {
			if (s_ch == num)
				s_ch = 0;
			else
				open_chapter(num);
			s_cur = (uint16_t)row_of_chapter(num);
		} else {
			s_pos = BIBLE_Verse(&s_b, &s_c, num);
			s_mode = READING;
			s_last_book = s_book;
			s_last_ch = s_ch;
			s_last_pos = s_pos;
		}
		s_title = true;
	}
	if (k == KEY_ACT_EXIT) {
		if (kind == BOOK)
			return APPS_EXIT;
		if (kind == VERSE) {                                  /* up a level: the chapter closes */
			num = s_ch;
			s_ch = 0;
			s_cur = (uint16_t)row_of_chapter(num);
		} else if (s_b.books == 1) {                          /* the only book: there is nothing above it */
			return APPS_EXIT;
		} else {                                              /* the book closes */
			s_cur = (uint16_t)(s_book - 1u);
			s_book = s_ch = 0;
		}
		s_title = true;
	}
	if (d >= 0 && s_book && s_ch) {                           /* a number: a verse of the open chapter, */
		unsigned v = typed(d, s_c.verses);

		if (v)
			s_cur = (uint16_t)row_of_verse(v);
	} else if (d >= 0 && s_book) {                            /* or a chapter of the open book */
		unsigned c = typed(d, s_nch);

		if (c)
			s_cur = (uint16_t)row_of_chapter(c);
	}
	return APPS_STAY;
}

static void key_reading(KEY_Code_t k)
{
	unsigned v = BIBLE_VerseAt(&s_b, &s_c, s_pos);

	if (k == KEY_ACT_DOWN) {
		uint32_t next = forward(s_pos, ROWS);

		if (next < s_c.end)
			s_pos = next;
		else
			next_chapter();
	}
	if (k == KEY_ACT_UP) {
		if (s_pos > s_c.start)
			s_pos = back(s_pos, ROWS);
		else if (prev_chapter())
			s_pos = back(s_c.end, ROWS);
	}
	if (k == KEY_8) {
		if (v < s_c.verses)
			s_pos = BIBLE_Verse(&s_b, &s_c, v + 1u);
		else
			next_chapter();
	}
	if (k == KEY_2) {
		if (s_pos > BIBLE_Verse(&s_b, &s_c, v))
			s_pos = BIBLE_Verse(&s_b, &s_c, v);
		else if (v > 1)
			s_pos = BIBLE_Verse(&s_b, &s_c, v - 1u);
		else if (prev_chapter())
			s_pos = BIBLE_Verse(&s_b, &s_c, s_c.verses);
	}
	if (k == KEY_6)
		next_chapter();
	if (k == KEY_4)
		prev_chapter();
	if (k == KEY_ACT_EXIT || k == KEY_ACT_MENU) {             /* back to the tree, on this verse */
		s_mode = TREE;
		s_cur = (uint16_t)row_of_verse(BIBLE_VerseAt(&s_b, &s_c, s_pos));
		s_top = s_cur;
	}
	s_last_book = s_book;
	s_last_ch = s_ch;
	s_last_pos = s_pos;
	s_title = true;
}

static AppsResult_t key(KEY_Code_t k)
{
	s_redraw = true;
	if (s_mode == TREE)
		return key_tree(k);
	if (s_mode == READING)
		key_reading(k);
	else if (k == KEY_ACT_EXIT)
		return APPS_EXIT;
	else if (s_mode == COVER)
		s_mode = TREE, s_wipe = true;
	return APPS_STAY;
}

static AppsResult_t tick(bool full)
{
	if (full || s_wipe) {
		Clear("KJV BIBLE", "");
		s_title = true;
		s_wipe = false;
	}
	if (s_mode == LOADING) {
		start();
		s_redraw = true;
	}
	if (!full && !s_redraw)
		return APPS_STAY;
	s_redraw = false;
	if (s_mode == MISSING) {
		Print(3, "THE TEXT CAN'T BE", COLOR_WARN);
		Print(4, "READ. INSTALL THE", COLOR_WARN);
		Print(5, "APP AGAIN.", COLOR_WARN);
	} else if (s_mode == TREE) {
		draw_tree(full);
	} else if (s_mode == READING) {
		draw_reading(full);
	}
#ifdef MANUAL
	else if (s_mode == COVER)
		draw_cover();
#endif
	return APPS_STAY;
}

USER_APP("KJV JOEL", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
