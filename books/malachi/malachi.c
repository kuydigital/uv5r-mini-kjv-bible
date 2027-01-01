// Malachi, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[4019] = {
75,74,86,66,2,1,4,0,3,0,0,16,109,36,0,0,179,15,0,0,55,0,0,0,77,65,76,65,67,72,73,0,0,0,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,222,9,0,0,14,0,39,21,0,0,31,0,192,32,
0,0,49,0,109,36,0,0,55,0,0,0,59,0,200,0,45,1,70,2,169,2,168,3,53,4,16,5,169,5,134,6,142,7,20,8,9,9,0,0,54,0,46,1,189,1,59,2,196,2,94,3,230,3,120,4,15,5,177,5,129,6,42,7,
251,7,196,8,157,9,109,10,0,0,243,0,126,1,63,2,186,2,6,4,86,4,37,5,148,5,225,5,233,6,173,7,21,8,133,8,35,9,159,9,115,10,19,11,0,0,246,0,146,1,39,2,167,2,17,3,200,0,0,0,49,7,0,0,
166,13,0,0,179,15,0,0,141,87,201,146,227,54,12,189,251,43,152,211,92,84,174,244,44,201,76,247,193,69,75,144,196,177,68,42,36,213,46,253,255,143,228,1,32,101,247,154,28,186,202,45,130,216,222,195,194,7,147,71,50,231,53,118,
228,77,232,229,191,107,136,93,253,61,241,239,28,140,75,209,210,100,206,155,153,237,100,219,209,29,15,95,141,51,163,125,102,153,103,234,204,22,214,198,36,235,242,184,95,60,154,141,50,254,240,121,107,204,117,164,72,206,227,78,202,16,9,107,
185,184,166,147,185,218,100,124,200,134,146,93,205,111,219,134,243,151,100,206,49,64,83,60,189,210,250,40,90,93,185,45,194,205,225,155,177,190,19,135,50,62,178,154,70,190,76,214,117,102,116,201,204,97,245,217,58,159,228,51,127,129,106,151,
237,64,108,60,147,233,67,20,19,93,180,67,128,88,77,134,155,58,138,158,82,58,30,190,107,12,240,149,186,48,171,91,136,139,140,141,100,220,188,192,161,232,210,72,93,131,140,102,62,192,237,201,68,202,107,244,98,247,188,66,157,154,161,20,
38,56,107,22,164,147,210,19,62,174,233,85,164,236,195,24,82,78,13,127,218,76,26,45,212,137,14,181,224,212,64,30,99,184,154,46,92,253,147,88,185,19,110,173,156,211,220,40,208,208,74,145,245,94,93,123,161,142,227,146,68,233,241,66,
97,153,16,206,192,137,66,0,35,162,220,157,65,106,71,227,124,231,6,111,179,11,94,50,70,8,249,120,248,33,102,193,0,124,216,40,21,219,137,72,65,96,6,232,23,230,193,174,80,124,63,19,24,53,120,215,59,224,214,199,98,240,230,167,
18,239,120,248,203,88,147,96,116,12,30,102,8,174,48,134,189,101,134,168,21,156,83,124,182,62,43,222,12,106,124,52,78,96,244,72,21,44,217,253,130,0,105,88,206,121,42,74,79,202,161,190,202,170,138,123,217,205,244,100,223,16,114,135,
201,128,98,65,11,33,152,37,58,42,208,217,204,112,47,46,17,171,240,118,166,227,158,151,151,149,129,106,186,82,21,102,32,85,252,116,248,155,133,67,223,35,41,75,152,166,149,89,126,6,21,81,62,11,178,34,81,216,41,219,248,244,169,230,
253,46,124,167,19,208,84,239,170,56,71,148,237,121,162,23,229,143,200,219,224,51,205,75,118,56,59,30,126,214,68,237,62,9,102,19,200,33,164,72,182,141,0,180,5,252,184,235,178,150,246,179,155,78,239,94,156,16,161,28,36,112,242,237,
21,21,148,79,87,205,48,167,101,224,98,243,1,241,10,141,216,62,215,18,138,147,152,89,10,15,28,128,59,182,109,105,201,114,107,161,8,18,125,8,224,241,240,75,28,129,37,248,1,8,237,166,112,158,9,100,110,71,88,237,52,99,35,237,
244,29,162,109,93,88,11,250,107,122,132,4,183,23,46,151,51,129,122,231,77,75,99,38,235,113,90,253,141,52,216,88,170,70,253,74,159,56,246,240,39,151,35,39,39,11,29,81,120,104,41,115,240,3,107,80,167,174,97,69,119,73,227,154,
181,197,132,16,147,0,2,118,15,99,62,25,79,142,111,227,132,17,184,0,47,64,221,59,168,123,193,161,187,59,199,218,228,125,208,236,174,92,10,254,189,110,127,215,173,170,29,9,213,85,0,172,87,44,29,124,102,210,113,224,35,210,141,224,
30,196,228,94,254,232,162,44,84,72,152,86,175,225,22,240,145,242,192,199,220,240,118,25,230,80,41,174,218,39,25,26,130,33,205,146,220,35,159,221,196,221,86,120,40,106,227,166,45,24,255,182,228,211,221,109,113,150,7,20,155,45,186,107,
171,89,56,15,53,154,71,241,254,63,173,143,196,205,199,55,159,128,252,85,218,58,176,145,156,47,49,244,214,195,3,151,155,255,95,171,181,198,247,89,128,188,174,46,43,111,66,223,104,46,165,71,194,161,230,109,121,63,124,83,35,152,156,118,
74,129,217,63,6,30,57,87,182,111,209,71,44,162,198,228,208,82,253,163,118,28,241,57,249,21,89,233,24,96,246,250,131,80,247,46,133,25,207,52,43,252,29,29,106,140,119,129,28,162,111,118,255,167,61,241,2,53,186,68,25,151,119,10,
238,200,245,8,8,164,18,220,173,244,157,12,244,157,114,175,11,13,65,127,151,212,183,107,228,6,2,244,116,72,183,228,158,117,6,176,107,101,4,234,232,153,66,123,145,41,49,21,231,158,195,149,120,33,144,86,86,91,32,46,236,180,149,20,
88,100,59,198,85,189,170,220,129,167,51,78,148,49,168,203,225,147,226,98,245,149,107,240,163,227,41,208,175,211,91,162,33,168,91,55,147,138,191,155,73,130,250,60,227,124,70,81,176,34,246,3,9,146,197,78,58,180,84,47,247,97,232,43,
51,246,213,193,132,254,200,204,10,34,2,184,241,107,64,194,204,0,159,183,87,133,243,97,64,101,139,17,90,38,146,242,18,24,116,180,73,167,209,229,78,196,244,72,144,4,91,19,55,138,196,43,161,109,106,171,42,24,242,214,3,2,115,122,
54,230,112,107,87,190,200,125,241,61,231,143,216,33,43,209,171,169,2,148,24,195,0,232,10,182,139,12,222,110,69,186,171,139,104,94,188,198,149,226,18,238,172,218,193,244,114,152,104,246,188,61,236,228,15,190,182,138,108,47,18,144,177,87,
184,36,179,203,101,222,54,95,236,78,23,30,127,82,38,37,204,196,184,189,1,242,182,130,136,44,178,223,98,82,122,94,139,102,199,133,114,38,53,49,97,186,126,210,138,126,188,184,202,53,41,183,70,55,179,208,228,122,29,217,11,33,236,210,
78,205,192,110,73,218,57,169,144,172,59,53,111,77,186,139,168,18,253,2,140,106,93,179,126,219,71,110,57,103,194,173,219,162,132,197,79,91,192,85,250,92,92,179,118,136,82,133,88,235,107,201,57,239,254,65,159,219,246,199,68,143,149,191,
171,130,147,91,64,19,30,219,118,186,212,21,97,150,89,38,49,136,10,18,5,170,174,131,47,178,183,35,181,155,66,35,243,169,154,57,98,39,171,241,105,93,125,81,43,181,251,92,136,22,65,109,162,110,184,245,175,173,158,131,80,151,61,54,
155,111,225,104,75,24,169,12,123,120,153,128,245,160,251,240,59,80,253,172,67,131,159,33,29,45,32,51,2,132,166,253,13,99,183,167,189,65,75,25,116,26,21,96,74,121,157,121,136,216,92,125,185,19,85,254,107,45,221,200,192,248,127,78,
158,95,58,108,4,72,209,228,100,146,192,104,167,76,191,31,56,250,48,194,222,86,161,47,79,150,242,26,105,184,137,67,189,108,13,105,247,141,1,190,112,111,159,25,240,45,233,131,72,142,100,233,226,44,56,59,233,216,148,184,100,135,170,139,
48,95,103,59,92,133,250,38,56,105,119,231,3,254,200,155,94,203,237,184,190,80,177,61,162,113,200,118,14,181,25,71,45,110,97,239,155,182,178,70,32,165,251,211,137,193,44,239,215,134,23,64,29,229,174,52,232,251,84,106,239,96,193,116,
226,69,232,247,218,217,50,105,216,82,126,105,170,236,31,48,116,14,88,216,244,33,86,90,128,203,236,172,243,229,205,84,119,156,223,20,215,132,33,53,63,9,175,238,244,47,49,252,11,141,87,203,146,226,56,16,188,243,21,186,237,133,32,118,
30,187,179,219,125,32,132,93,96,53,182,228,144,100,28,254,255,31,217,204,146,12,166,31,19,123,234,6,73,245,204,204,42,206,214,75,107,114,39,166,11,189,243,146,146,9,103,253,220,135,216,154,185,115,77,103,244,211,77,218,189,177,190,53,
157,205,157,25,108,140,174,190,108,237,116,233,178,68,190,180,38,229,104,253,69,204,37,180,135,221,183,239,27,91,174,239,77,51,101,92,43,30,6,235,241,215,102,211,6,129,201,220,185,180,175,7,137,230,232,140,31,83,131,216,108,220,155,160,
143,245,187,108,79,18,189,109,122,209,128,223,108,19,78,53,60,55,20,171,112,35,145,134,225,70,255,119,254,98,38,159,195,35,36,188,236,66,202,9,129,254,168,238,92,66,130,55,49,11,242,10,94,140,189,88,231,247,166,65,254,106,128,111,
109,159,109,124,174,147,99,2,98,35,50,208,255,103,145,17,215,75,72,250,77,19,23,190,71,14,123,227,124,10,195,212,116,37,80,24,137,114,177,177,101,176,62,100,53,123,143,216,250,197,12,33,10,210,143,184,215,136,187,241,158,203,197,236,
37,132,90,90,88,90,194,20,17,190,103,229,127,34,133,204,52,146,93,16,84,135,90,156,97,230,104,78,210,216,41,201,35,120,109,232,73,196,211,162,66,224,36,121,230,103,92,145,123,27,102,119,150,146,244,66,71,185,219,151,226,36,68,210,
5,22,61,76,176,133,143,173,160,66,38,71,177,13,220,134,41,245,203,139,70,131,226,38,54,15,22,154,48,140,214,187,224,247,159,58,96,189,189,245,25,137,252,165,23,90,215,106,109,20,30,87,220,243,72,133,54,59,219,154,174,100,19,37,
185,118,146,181,51,105,116,209,229,67,105,193,154,127,121,184,214,125,112,64,174,73,34,87,32,23,136,237,23,126,104,15,124,95,239,103,122,67,29,16,99,40,5,46,118,75,220,61,34,240,196,9,115,126,78,249,94,157,109,110,196,151,22,15,
137,253,109,224,224,222,134,2,125,196,192,107,46,69,43,253,30,189,83,96,213,104,241,135,173,31,167,156,21,25,179,69,93,105,131,1,40,66,121,124,115,161,23,223,72,193,7,29,2,91,131,248,252,48,247,14,254,47,255,43,93,141,98,169,
153,42,76,183,217,34,159,95,60,85,242,204,96,194,170,14,15,126,168,181,25,31,211,225,35,54,157,95,159,222,95,131,201,71,30,250,251,77,65,138,139,102,187,209,13,185,185,158,200,82,38,56,95,90,175,125,221,48,180,106,3,163,239,121,
166,20,210,187,195,43,136,85,131,160,153,77,23,222,166,246,194,194,29,119,223,64,9,136,16,204,184,66,182,36,48,55,128,153,160,139,64,238,226,221,65,234,44,206,199,40,163,141,5,150,104,19,158,107,117,7,121,185,195,189,132,165,212,97,
126,192,224,190,62,78,83,219,138,239,149,36,194,62,176,137,89,134,177,23,173,65,201,241,238,122,205,115,229,204,195,104,77,22,153,190,220,19,184,135,72,227,95,66,226,176,251,110,78,147,50,27,124,3,150,79,174,149,170,246,203,10,100,88,
0,14,143,149,96,97,141,62,87,194,121,250,178,227,136,118,162,220,71,69,106,167,53,238,29,64,102,193,215,51,70,78,252,35,153,179,163,192,41,161,120,116,158,250,94,98,250,195,164,96,199,151,221,143,231,218,38,104,159,77,143,247,122,58,
78,209,157,93,41,70,114,61,128,242,242,174,35,188,176,20,116,4,175,83,163,7,116,246,235,235,139,166,55,208,242,5,133,210,175,139,161,10,125,156,46,90,11,149,230,119,147,100,59,99,128,171,168,24,3,49,40,167,135,221,79,94,244,53,
144,39,117,47,40,179,157,186,123,147,56,37,219,35,136,147,24,52,219,38,116,243,217,209,158,241,85,144,163,19,154,134,182,149,239,203,17,202,60,32,190,133,211,232,176,43,234,89,81,171,120,242,56,168,228,230,159,21,228,175,219,139,39,182,
39,65,180,242,125,38,108,213,44,133,216,128,46,156,118,234,119,115,100,219,169,207,159,156,157,109,143,153,147,200,237,79,222,133,84,41,29,70,48,39,21,22,118,0,69,95,11,74,184,205,246,34,117,67,152,93,27,230,199,228,56,91,10,24,
118,129,180,126,199,126,77,209,163,36,43,110,235,94,18,205,57,130,28,180,167,77,42,15,206,172,9,53,237,183,148,40,130,237,140,29,54,253,112,166,233,116,225,193,243,215,141,144,46,15,156,233,118,98,40,7,116,209,224,219,105,192,144,217,
253,42,100,214,128,182,13,85,161,44,57,37,218,225,203,139,46,35,148,18,189,14,226,1,69,177,117,32,124,35,105,221,204,110,197,197,85,70,237,198,112,0,71,180,14,10,162,161,114,172,54,121,123,4,151,95,39,174,74,160,26,236,218,135,
92,23,52,207,82,237,28,119,255,212,61,68,23,187,136,140,33,163,199,85,233,53,54,124,121,130,176,15,178,49,249,201,0,168,215,184,125,28,21,236,8,11,123,30,67,95,137,131,110,252,187,150,166,153,98,146,58,99,108,249,84,198,226,7,
183,119,245,36,154,32,135,168,150,205,216,65,48,188,254,52,39,37,36,109,86,146,86,183,110,229,95,202,232,43,150,156,36,15,69,160,166,171,188,195,186,165,208,150,206,212,91,42,45,17,178,108,200,187,48,27,62,96,156,95,214,26,120,58,
175,253,97,39,195,200,241,71,166,42,234,61,96,175,16,233,4,137,213,221,105,36,92,120,135,251,177,53,39,242,64,119,207,77,144,165,89,180,120,98,61,128,32,241,1,107,59,21,160,46,149,88,41,81,135,111,207,8,57,77,215,42,251,114,
131,27,210,39,196,186,23,96,83,72,239,198,30,29,180,2,170,133,162,180,231,56,185,252,192,244,5,187,130,111,95,33,65,44,109,172,143,244,232,198,178,53,220,30,59,229,40,222,173,67,179,244,2,21,172,186,7,153,167,226,125,73,83,252,
232,80,117,97,60,218,222,180,78,188,234,173,148,72,218,59,74,202,177,138,94,29,153,137,74,217,195,204,239,252,252,216,172,52,5,105,186,69,3,39,108,68,21,183,143,138,242,126,251,225,114,87,145,159,198,112,165,5,112,149,63,15,54,194,
42,199,178,210,151,171,133,137,78,55,234,155,101,93,48,125,37,222,116,117,121,169,3,25,118,1,190,115,185,229,114,129,195,92,45,168,68,144,7,119,17,217,72,231,122,105,182,253,149,196,65,150,158,51,121,217,182,228,169,26,199,117,79,39,
202,103,41,165,230,45,68,48,81,153,198,113,121,229,76,218,151,57,90,220,132,120,5,208,26,248,40,35,134,64,69,105,166,241,195,85,110,63,89,247,50,94,82,22,179,83,92,121,91,93,165,117,192,62,238,83,208,183,11,104,26,245,71,195,
57,227,150,238,143,1,209,6,130,240,121,33,35,177,34,90,112,255,177,139,143,160,67,29,19,32,87,8,87,38,29,101,144,225,20,173,238,217,152,187,51,86,100,218,174,245,225,143,208,186,220,15,159,6,180,157,83,29,137,200,172,67,153,115,
222,66,32,185,78,215,192,150,7,62,41,46,191,211,14,95,23,99,72,146,46,96,174,252,88,154,70,238,170,111,50,75,159,158,230,124,250,15,117,83,91,110,227,48,12,252,247,41,120,0,35,64,247,133,162,253,162,45,198,82,87,22,3,137,
138,225,251,95,100,73,201,78,27,20,251,103,147,51,67,114,72,221,48,19,136,167,117,4,44,128,176,98,130,114,211,160,120,240,161,0,111,250,207,73,33,40,80,40,223,123,98,189,12,47,175,198,211,172,199,24,97,39,80,78,205,73,117,146,
3,23,202,76,57,193,68,178,17,25,93,243,97,241,66,92,75,67,88,100,11,243,95,114,227,3,165,186,207,133,22,118,13,252,45,97,129,196,162,93,192,149,179,41,120,142,170,100,170,14,119,152,121,85,216,120,144,90,135,147,54,215,102,76,
192,119,74,239,77,216,18,198,185,101,174,74,223,9,199,47,113,229,58,62,186,140,251,120,10,17,20,169,211,20,233,237,49,137,213,108,248,94,248,107,73,51,23,234,77,217,24,52,99,232,200,217,1,95,193,115,145,114,52,25,206,62,35,225,
189,175,4,18,41,131,50,100,102,209,113,51,76,25,211,236,47,195,15,149,22,168,73,24,118,174,93,224,74,152,97,221,33,225,74,135,148,213,42,53,89,169,135,249,137,138,122,144,67,49,251,205,73,194,24,210,2,33,181,125,111,250,93,186,
55,251,41,179,176,153,108,118,90,120,201,188,233,60,102,229,140,241,78,197,228,91,37,81,240,101,248,249,76,150,76,168,247,96,119,244,185,242,119,19,180,255,253,211,83,44,94,181,106,114,148,187,28,199,174,173,19,102,157,142,196,122,124,50,
59,28,108,93,146,104,243,255,181,248,50,252,210,235,92,105,157,84,123,167,14,192,205,242,43,23,173,162,182,217,101,97,146,17,54,31,102,175,210,186,73,125,12,142,92,247,217,46,206,60,226,76,83,235,222,10,135,146,145,226,216,157,60,60,
144,42,212,79,252,163,186,101,165,100,245,127,63,46,52,40,88,153,133,204,36,221,29,197,240,129,254,60,194,155,215,49,39,82,253,222,165,54,97,203,57,28,94,212,75,233,239,203,92,189,214,216,188,56,178,54,242,219,240,167,63,152,135,253,
199,9,218,158,179,156,208,43,218,93,21,16,238,85,124,136,170,120,188,221,111,232,51,125,192,67,62,249,163,30,107,145,238,21,53,110,89,131,244,206,77,192,119,99,16,230,154,11,93,134,127
};
const unsigned kTextLen = 4019;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV MALACHI becomes the app's name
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

USER_APP("KJV MALACHI", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
