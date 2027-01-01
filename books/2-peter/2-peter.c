// 2 Peter, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[4211] = {
75,74,86,66,2,1,3,0,3,0,0,16,152,34,0,0,115,16,0,0,61,0,0,0,50,32,80,69,84,69,82,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,171,10,0,0,21,0,11,24,0,0,43,0,152,34,
0,0,61,0,0,0,175,0,13,1,183,1,117,2,209,2,39,3,113,3,6,4,133,4,15,5,144,5,37,6,144,6,249,6,103,7,14,8,184,8,20,9,211,9,46,10,0,0,235,0,86,1,253,1,147,2,39,3,198,3,18,4,157,4,
32,5,213,5,73,6,245,6,200,7,106,8,251,8,106,9,231,9,158,10,55,11,23,12,189,12,0,0,117,0,13,1,115,1,13,2,163,2,237,2,142,3,21,4,207,4,187,5,66,6,229,6,89,7,228,7,136,8,110,9,15,10,206,0,
0,0,244,7,0,0,7,15,0,0,115,16,0,0,117,87,203,146,219,54,16,188,235,43,112,76,170,84,91,89,231,225,88,123,130,200,145,8,11,4,88,0,40,69,255,255,35,233,158,1,181,146,227,28,188,150,72,96,30,61,61,61,163,119,
87,195,156,147,91,164,73,217,59,239,170,148,171,79,205,249,52,226,159,243,75,174,45,138,203,39,247,93,234,90,221,48,149,80,219,222,181,236,218,36,51,254,248,230,38,127,197,145,99,243,33,201,232,98,184,136,91,138,12,33,227,194,201,135,
54,185,27,255,224,91,155,74,94,207,19,239,186,18,206,83,19,156,73,82,43,61,156,243,168,126,243,90,92,245,215,192,255,159,189,30,118,95,220,185,248,65,244,212,34,252,116,20,55,175,177,133,37,6,184,94,19,226,186,231,245,197,207,37,
229,91,148,241,44,221,199,222,156,108,25,209,75,204,101,220,239,126,119,126,24,240,41,164,179,243,213,77,161,186,49,92,145,147,91,242,77,10,210,68,18,231,112,149,100,142,112,217,199,8,31,184,80,13,137,69,10,81,176,247,49,156,44,84,
56,141,129,89,238,255,63,176,41,60,192,132,151,1,134,153,79,37,208,103,132,119,87,67,215,80,218,42,135,221,31,238,54,73,145,35,158,22,249,33,36,249,103,16,209,28,206,69,188,85,242,81,141,165,228,57,84,169,7,243,5,3,8,164,
138,187,3,70,150,131,120,46,30,57,92,164,104,77,24,103,7,33,249,182,22,217,179,218,180,46,117,240,11,98,228,9,160,86,214,165,5,48,73,237,2,185,144,244,205,45,151,56,62,178,142,107,109,111,187,63,53,166,163,212,48,10,209,3,
44,231,160,54,9,231,24,98,56,75,26,224,201,143,163,179,130,150,206,35,3,224,67,13,224,141,125,253,4,242,99,247,215,246,234,19,220,38,51,202,226,97,241,113,239,243,17,178,109,65,158,223,109,15,62,171,246,177,251,186,189,124,60,115,
199,146,145,95,137,119,119,9,105,212,99,219,161,255,190,2,129,125,9,237,254,182,251,219,157,114,113,225,212,113,239,220,1,234,192,11,121,26,55,253,49,175,105,36,89,228,238,102,212,162,115,26,200,162,80,117,34,76,73,2,157,240,234,209,
151,2,2,36,24,94,211,169,172,161,157,214,184,21,224,133,100,27,215,95,218,234,109,247,205,29,87,16,79,204,69,244,195,69,218,244,26,33,42,122,68,230,189,121,6,159,82,110,16,11,240,251,228,11,76,159,236,133,146,23,25,158,115,107,
210,201,64,22,160,157,150,181,156,65,151,19,24,168,173,149,193,139,26,82,125,219,189,255,102,116,198,61,49,101,240,76,109,15,32,17,7,82,83,126,200,39,51,8,242,6,75,209,94,81,242,192,191,68,25,148,134,21,84,61,108,88,3,180,
49,191,228,179,127,6,242,42,164,87,140,135,221,251,187,94,169,153,218,39,169,25,69,236,28,149,38,36,224,133,72,159,148,198,31,81,42,40,38,170,29,146,169,162,163,197,232,107,99,84,160,192,121,68,202,207,232,51,210,159,9,28,160,248,
242,4,69,128,108,50,192,172,109,153,228,172,233,55,37,41,234,165,222,227,205,223,181,217,138,204,50,31,45,224,124,250,33,217,54,105,251,221,141,14,170,220,251,222,132,232,227,230,81,218,58,33,171,206,25,200,69,85,71,101,109,19,130,250,
29,55,253,30,241,208,222,197,133,230,102,17,12,1,84,53,102,19,203,224,252,108,215,81,90,24,148,146,252,16,69,7,5,128,40,26,237,186,80,113,16,187,34,195,39,175,129,127,236,222,255,208,8,249,90,185,83,167,92,20,90,168,124,109,
154,54,184,102,94,230,251,139,35,161,8,250,250,115,142,27,49,145,227,13,89,206,130,156,254,116,51,48,206,172,125,199,89,210,40,254,202,235,91,167,205,254,78,132,0,15,121,142,194,211,231,40,131,248,170,28,212,185,247,210,38,63,173,7,
188,253,165,188,186,137,93,97,69,79,57,198,204,104,134,53,37,220,141,180,124,133,54,163,69,232,16,85,3,19,18,239,204,126,180,194,165,231,1,183,77,37,237,71,168,58,32,251,191,14,223,107,127,227,48,170,125,23,204,98,106,146,84,27,
59,0,210,227,48,197,233,253,171,134,201,14,68,146,104,185,222,174,28,204,116,120,210,190,116,83,78,116,163,147,141,163,169,71,202,119,24,5,126,70,199,172,195,132,101,226,154,131,53,43,135,155,90,210,238,192,128,194,116,3,191,250,109,173,
166,21,244,40,49,211,109,205,104,122,160,120,155,112,73,185,117,195,29,183,68,66,63,34,210,191,77,108,121,211,188,220,166,48,76,230,221,36,6,181,52,248,240,9,211,253,129,166,194,160,251,8,163,234,140,159,50,240,159,161,186,236,193,111,
143,66,249,72,41,80,166,168,162,112,156,233,234,128,57,186,76,50,220,63,172,93,173,44,170,50,26,231,70,32,206,81,248,151,81,123,69,79,121,172,5,28,180,157,222,24,38,136,4,81,120,55,250,114,65,134,158,147,15,71,67,180,225,11,
14,142,254,150,246,61,97,123,130,158,69,1,80,219,109,112,20,77,179,85,236,72,191,61,181,16,224,57,133,162,11,27,253,165,252,136,124,27,238,117,40,97,225,96,103,5,240,204,39,116,104,9,87,223,104,26,156,135,24,52,79,77,125,219,
125,49,121,52,137,232,102,20,113,18,26,113,80,210,91,192,119,219,43,172,173,96,115,246,233,96,35,70,97,70,29,250,182,87,23,2,228,171,77,58,173,204,172,245,239,6,244,252,121,202,42,141,106,193,72,166,39,33,217,117,11,164,213,94,
171,57,107,222,120,46,121,121,150,5,187,248,144,114,187,220,176,67,78,220,116,236,158,14,96,80,78,1,8,112,221,143,23,130,137,252,70,63,39,21,3,218,170,129,61,170,230,71,73,247,208,253,106,243,217,114,69,205,109,207,98,171,118,214,
69,183,36,153,171,196,43,154,176,222,194,169,193,68,133,218,14,29,103,61,62,179,20,22,129,137,5,111,65,73,177,185,164,96,235,28,197,230,131,96,97,211,67,203,16,86,237,24,5,223,91,141,169,225,159,121,67,98,34,96,207,23,45,194,
27,119,222,244,185,159,13,0,191,109,27,185,221,177,202,176,93,78,18,206,220,239,217,3,213,230,239,44,5,155,77,26,201,67,248,2,126,7,6,128,111,223,215,241,60,179,199,57,111,72,43,155,20,202,14,78,107,225,104,39,111,30,188,70,
102,138,175,141,239,184,206,199,199,153,55,44,188,125,148,119,214,112,4,147,116,76,212,195,90,236,251,55,22,138,196,110,35,85,6,76,96,251,145,50,82,58,41,67,232,77,243,55,74,132,188,21,91,95,103,155,220,200,4,235,8,131,101,39,
246,117,61,19,52,142,195,114,221,166,254,150,218,71,95,100,127,8,135,77,160,91,175,69,129,57,175,47,189,237,252,194,230,159,88,67,149,56,207,89,171,28,164,223,151,95,68,123,227,75,167,158,202,111,204,200,126,227,79,95,173,123,27,175,
137,171,233,253,177,0,175,37,109,140,28,2,22,90,205,171,102,110,34,246,139,4,154,86,38,111,153,123,12,70,204,138,140,1,56,167,13,19,173,57,214,32,142,72,242,227,182,103,205,187,209,217,22,164,234,103,52,153,193,210,180,238,90,5,
155,149,152,221,107,228,207,193,235,83,120,95,127,128,255,59,199,122,36,13,174,242,15,201,21,108,243,132,108,197,54,221,25,20,14,86,99,69,207,245,22,176,160,142,7,236,210,191,152,28,193,229,3,58,182,141,27,169,194,186,19,110,122,48,
235,56,193,194,186,109,138,148,75,124,222,252,82,41,63,109,84,68,110,99,132,98,139,228,248,223,22,90,224,154,29,253,141,75,246,8,109,175,31,191,98,131,126,244,62,197,151,188,157,216,176,121,75,85,223,43,6,24,209,77,51,193,111,16,
19,214,186,223,126,57,116,162,245,138,42,54,235,182,84,142,214,207,143,198,50,106,46,107,210,213,237,192,45,90,89,63,5,57,197,187,21,73,161,185,249,120,233,37,49,22,73,157,54,74,253,11,149,87,203,118,220,54,12,221,207,87,112,215,
141,234,19,167,77,147,218,139,30,74,130,70,204,80,164,202,199,168,243,255,63,210,11,128,210,200,105,187,232,34,142,45,145,120,92,92,92,64,190,230,98,226,100,106,24,60,217,16,40,231,206,216,48,154,145,242,234,50,153,107,188,83,10,11,
133,242,98,214,68,185,46,107,169,177,102,99,19,153,50,211,163,51,153,252,180,57,239,105,236,228,137,188,10,177,24,59,37,235,70,83,162,201,43,217,155,161,187,243,236,108,116,215,224,138,163,252,114,121,125,53,219,76,137,44,12,134,43,121,
120,223,102,55,204,98,227,138,231,133,146,113,193,172,113,195,47,28,216,226,174,115,233,76,159,92,184,138,23,248,240,252,187,29,134,154,109,113,49,24,123,181,46,32,49,68,179,152,158,166,168,177,26,31,211,8,159,159,77,95,229,101,38,36,
155,77,176,165,38,235,97,179,22,194,121,155,11,226,88,236,72,28,123,143,159,246,70,97,135,165,164,248,224,84,63,230,196,230,203,140,56,50,254,179,69,129,168,97,164,148,11,95,68,164,239,98,33,207,214,123,83,11,18,243,15,179,82,114,
121,230,12,113,193,37,19,183,96,134,152,82,93,57,145,247,203,235,47,167,75,137,6,114,119,77,37,209,102,211,168,165,75,12,9,161,40,173,124,89,189,75,28,67,172,161,24,87,204,138,250,230,154,36,165,228,128,155,250,52,163,197,73,183,
208,11,18,138,37,63,43,200,126,123,79,11,226,163,204,233,198,84,24,103,6,21,37,191,83,54,155,43,243,41,240,81,226,19,12,80,68,175,252,48,19,227,169,71,31,177,34,165,95,205,108,249,148,161,7,108,76,213,11,128,118,172,30,152,
60,148,126,26,59,8,137,64,7,24,32,51,165,184,152,236,194,59,10,114,173,90,242,138,34,91,196,104,114,172,62,191,225,166,153,201,166,134,62,188,144,161,191,40,13,32,242,168,17,12,160,115,97,250,174,201,14,197,13,148,223,205,80,19,
191,31,16,242,152,40,188,93,94,191,52,18,138,5,176,39,75,253,5,118,134,218,108,182,133,41,44,141,1,96,129,22,252,112,138,222,199,173,193,196,231,56,181,222,122,107,23,121,146,193,78,126,18,115,76,76,245,8,78,222,105,108,167,175,
192,227,159,21,5,100,191,9,99,55,84,54,81,95,111,184,128,168,204,236,50,170,232,254,172,174,60,222,180,152,117,233,17,75,86,114,114,24,146,245,98,195,79,217,220,35,242,229,139,189,85,135,96,56,219,223,233,187,166,184,206,84,208,32,
95,181,57,36,189,141,188,215,74,71,9,1,53,234,204,224,99,29,27,211,249,208,96,83,114,59,198,214,20,90,86,52,202,59,115,13,57,106,234,32,146,72,205,104,211,77,220,58,206,38,83,186,183,116,8,74,3,231,223,228,15,168,66,208,
50,106,159,137,22,152,204,209,72,90,232,100,9,252,110,33,37,143,93,120,188,23,134,207,41,214,235,172,45,15,129,59,50,156,60,229,185,59,222,47,21,53,222,108,40,177,9,31,114,204,164,89,65,110,144,22,107,162,161,60,216,149,99,76,
154,201,162,117,227,78,68,15,81,74,145,195,254,253,204,121,64,185,56,49,133,211,222,245,148,142,24,79,237,211,36,212,48,6,136,66,194,124,54,255,155,224,128,71,130,160,229,34,50,100,172,199,67,92,160,92,45,169,108,23,226,23,248,181,
151,188,164,181,251,24,70,240,233,229,242,249,147,216,113,232,176,137,197,244,212,26,45,47,169,61,120,91,217,235,129,21,16,246,227,7,40,111,33,110,16,249,43,237,71,88,78,85,158,208,207,177,38,243,29,243,33,163,145,160,105,229,52,11,
68,142,13,70,8,36,222,171,195,68,46,104,11,61,243,17,147,150,133,17,103,71,78,9,49,0,196,93,101,24,124,171,109,8,9,112,33,128,8,200,239,85,243,43,72,10,130,69,160,77,79,98,132,31,203,53,22,17,48,81,146,230,36,194,
185,57,127,16,79,118,209,253,3,42,189,229,56,169,104,48,44,194,65,6,51,71,200,56,18,64,121,70,30,147,80,65,166,70,66,158,80,222,40,17,32,74,157,57,136,146,43,101,215,149,194,249,0,15,47,128,41,186,17,117,150,164,42,29,
9,75,189,66,51,198,43,95,102,239,36,67,149,219,159,195,186,131,107,69,65,126,111,226,201,66,179,53,34,67,52,240,111,110,119,144,214,102,119,141,106,35,96,113,9,68,121,229,249,5,229,160,1,212,49,132,233,95,60,170,210,147,40,84,
103,28,112,220,204,150,28,102,164,4,206,106,174,84,67,125,84,48,157,201,5,195,160,174,252,50,153,149,187,113,113,1,173,218,63,14,192,105,161,165,79,54,12,244,118,249,172,65,62,88,140,30,60,106,249,52,70,194,137,133,99,110,198,165,
37,49,134,110,82,98,25,234,253,227,89,131,38,95,109,127,105,247,207,133,97,101,149,249,102,236,26,57,185,252,95,68,126,187,252,34,37,87,29,7,40,147,75,202,104,157,236,28,135,76,100,38,238,142,162,231,49,135,105,10,8,135,56,77,
24,252,29,67,45,42,124,240,169,77,74,81,165,238,242,107,115,250,192,153,78,23,33,41,177,138,177,40,8,34,228,0,224,8,103,254,16,78,99,8,14,42,28,147,229,96,16,30,84,17,178,239,137,214,142,69,112,223,68,80,73,140,236,74,
199,74,32,16,30,212,61,186,232,64,139,69,22,34,240,114,249,210,186,199,237,23,157,232,174,215,134,198,254,22,81,64,134,180,129,210,10,193,229,98,99,215,168,44,196,52,190,19,52,69,252,226,121,244,99,119,80,148,39,245,108,100,61,146,
24,106,57,170,46,107,31,159,115,225,249,224,237,242,155,98,244,116,230,199,163,38,129,89,206,116,21,91,104,155,9,36,223,71,82,27,91,186,109,209,248,118,249,186,175,128,71,136,31,162,58,111,161,224,65,183,231,39,90,43,73,242,155,27,
173,162,181,185,128,139,221,115,152,73,119,128,50,116,94,68,101,209,66,126,223,235,120,21,58,178,67,4,52,58,89,89,101,236,3,54,32,140,183,47,151,111,28,224,169,251,122,93,169,79,200,107,117,120,249,144,106,183,66,240,223,236,201,61,
183,179,70,239,204,131,25,67,60,179,227,7,210,108,157,242,227,83,62,217,172,188,92,126,127,26,128,69,142,32,123,59,220,152,89,3,190,11,24,107,142,162,177,85,118,207,204,61,129,28,218,234,41,231,101,141,81,5,204,176,6,110,86,238,
144,166,119,53,255,204,203,108,39,246,27,211,218,110,17,48,255,17,157,31,91,237,186,86,55,126,7,158,183,119,210,134,188,215,210,42,83,102,96,57,251,116,148,184,33,127,100,194,46,244,78,3,197,209,180,51,45,240,56,120,63,120,39,44,
56,211,68,251,126,229,29,203,178,160,181,141,71,215,147,16,21,132,157,74,216,158,137,231,186,94,90,200,183,61,120,98,158,0,27,24,213,57,217,122,193,250,28,143,219,160,217,237,180,98,181,161,217,108,129,14,189,14,130,186,202,87,84,38,
106,91,103,120,194,163,91,92,19,131,227,226,232,114,142,94,88,181,241,201,133,191,251,100,211,0,198,89,86,0,217,34,30,251,231,15,188,242,213,54,233,2,122,107,255,206,66,168,204,89,39,179,147,63,172,124,140,34,120,172,30,252,118,134,
40,234,166,222,230,154,10,217,94,142,86,25,216,104,242,215,112,223,209,110,221,28,180,155,254,45,131,255,133,245,31,252,61,21,120,207,196,21,207,59,232,198,229,58,207,222,15,108,230,108,36,149,64,219,7,161,176,242,228,144,10,13,124,228,
229,148,224,242,195,74,241,194,31,60,114,100,18,149,56,58,250,168,152,206,191,195,87,174,66,57,174,89,167,201,122,119,229,12,126,152,148,19,218,107,212,249,176,112,137,176,38,15,176,191,111,234,252,53,215,181,143,56,168,150,215,80,190,104,
248,131,246,102,153,255,6,85,82,73,110,195,48,12,188,231,21,124,64,16,160,151,182,64,78,180,69,219,106,100,41,32,169,24,254,255,71,58,116,146,67,46,50,60,92,102,145,216,201,23,161,210,234,108,125,154,68,115,157,169,77,212,186,2,
212,68,217,200,184,60,216,115,171,87,146,135,84,98,59,202,131,148,246,144,68,131,54,172,80,186,115,47,196,197,26,241,56,98,52,54,121,59,214,111,217,82,91,105,206,49,222,43,208,37,175,180,176,47,180,105,118,127,163,123,235,215,211,215,
119,48,28,139,50,200,74,65,179,145,220,179,121,17,59,147,221,133,111,177,28,85,44,95,67,46,190,38,56,1,219,53,10,219,146,199,133,88,133,172,173,239,10,24,225,8,60,131,128,47,137,154,183,150,206,175,102,236,216,113,176,31,99,189,
22,97,173,240,199,53,225,207,156,135,2,39,42,230,231,16,120,180,167,246,20,26,38,159,41,216,168,249,238,93,67,233,225,9,104,86,106,91,165,132,81,237,99,36,121,57,125,253,208,30,186,68,101,106,42,231,119,156,240,39,18,238,80,189,
213,182,125,88,67,211,187,121,11,145,200,195,163,49,52,4,24,115,37,36,111,188,35,116,63,76,145,168,54,125,165,4,116,188,5,203,20,193,78,138,91,217,227,50,67,159,185,164,137,205,171,152,65,224,47,13,221,105,86,104,64,160,179,242,
8,226,8,227,153,251,161,14,100,179,124,188,151,104,48,126,228,0,254,196,186,209,184,40,174,238,66,175,91,71,246,51,58,119,26,16,24,133,195,24,129,173,120,92,122,33,94,165,94,78,255
};
const unsigned kTextLen = 4211;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV 2 PETER becomes the app's name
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

USER_APP("KJV 2 PETER", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
