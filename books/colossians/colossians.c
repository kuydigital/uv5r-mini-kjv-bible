// Colossians, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[5116] = {
75,74,86,66,2,1,4,0,3,0,0,16,217,42,0,0,252,19,0,0,95,0,0,0,67,79,76,79,83,83,73,65,78,83,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,237,13,0,0,29,0,204,24,0,0,52,0,237,34,
0,0,77,0,217,42,0,0,95,0,0,0,82,0,229,0,62,1,159,1,18,2,187,2,34,3,87,3,26,4,161,4,23,5,140,5,250,5,73,6,148,6,111,7,174,7,66,8,133,8,49,9,159,9,14,10,238,10,143,11,14,12,126,12,
13,13,144,13,0,0,144,0,97,1,158,1,229,1,124,2,198,2,62,3,214,3,19,4,99,4,0,5,144,5,35,6,181,6,33,7,162,7,230,7,156,8,60,9,198,9,236,9,69,10,0,0,117,0,183,0,243,0,78,1,242,1,68,2,
132,2,242,2,68,3,171,3,56,4,190,4,70,5,150,5,8,6,194,6,61,7,139,7,201,7,32,8,106,8,253,8,72,9,178,9,0,0,111,0,174,0,59,1,111,1,178,1,32,2,161,2,12,3,143,3,48,4,207,4,128,5,244,5,
42,6,139,6,40,7,150,7,24,1,0,0,220,7,0,0,246,14,0,0,252,19,0,0,109,87,203,114,227,56,12,188,251,43,120,219,139,107,106,226,121,110,124,162,37,72,226,152,34,85,36,21,151,254,255,71,182,1,144,146,157,217,75,82,
150,72,160,1,52,26,208,155,89,236,234,207,198,6,99,151,152,139,39,19,7,243,135,242,154,77,55,37,151,139,185,109,166,76,100,30,206,123,126,55,198,158,143,247,166,184,57,226,5,14,198,53,153,91,226,31,233,124,186,152,18,229,66,182,
46,148,44,71,7,235,202,52,172,30,167,168,76,137,130,113,161,153,127,76,174,155,140,77,100,108,49,93,244,49,103,122,55,99,178,29,153,27,153,53,192,220,22,87,245,185,16,30,159,205,144,226,204,64,196,243,96,217,177,66,130,91,31,83,
255,18,192,151,211,55,243,32,51,186,15,194,1,27,238,153,17,242,237,118,165,90,64,112,108,239,47,3,103,179,36,187,185,48,26,235,31,118,203,102,136,73,32,157,190,155,236,2,112,194,252,68,22,215,96,98,83,76,8,248,41,72,49,167,
33,224,136,194,4,28,141,125,195,109,203,224,34,28,248,167,220,157,79,63,196,23,63,153,226,210,206,187,108,188,117,189,89,151,134,132,61,1,192,7,133,51,206,80,34,198,209,48,221,8,167,136,143,72,25,99,218,49,148,180,2,101,253,49,
198,188,144,191,158,126,30,94,186,56,191,20,32,27,87,248,57,76,53,160,48,231,251,171,4,118,75,72,17,202,203,160,248,111,90,93,105,151,122,144,3,119,114,228,187,98,76,19,199,38,122,187,29,96,1,70,110,193,222,61,208,67,145,9,
23,148,122,18,6,195,126,63,253,98,219,184,40,102,61,110,7,146,251,180,216,101,74,86,105,217,227,185,25,200,251,248,200,148,62,108,40,156,161,200,81,180,220,217,131,158,179,11,168,150,82,65,43,119,61,253,150,243,226,164,167,206,131,168,
189,230,4,252,216,148,47,31,123,118,243,226,146,3,227,254,173,117,227,36,218,53,11,67,216,196,231,184,119,226,112,208,125,52,33,162,7,200,102,33,3,179,110,231,154,146,149,49,100,151,132,200,133,131,159,221,56,21,238,147,1,237,9,100,
15,230,29,91,191,135,248,192,131,81,18,199,56,164,127,107,229,30,46,247,232,32,54,169,136,87,235,17,84,79,41,23,60,68,29,175,167,183,175,159,156,60,172,191,115,189,203,180,29,36,78,53,25,108,117,65,17,16,222,120,6,30,238,22,
97,0,167,21,94,233,131,210,134,2,162,130,48,113,215,112,144,138,164,87,90,254,94,80,163,220,128,241,102,114,129,98,140,120,29,90,128,236,77,64,193,78,215,1,4,155,0,10,142,115,4,40,23,81,156,37,62,160,71,79,240,108,113,196,
201,103,215,62,134,49,175,195,64,76,90,53,250,39,110,0,27,40,103,120,189,176,94,136,85,85,12,177,114,104,197,185,54,9,18,52,153,217,246,196,108,152,137,10,163,64,53,22,155,138,189,35,157,45,83,46,224,150,67,114,149,201,79,250,
136,200,61,135,242,126,122,251,38,84,19,155,61,121,232,149,112,45,171,220,241,21,9,137,239,247,54,221,25,169,230,81,110,148,100,67,246,182,232,21,215,240,222,17,4,215,186,178,64,250,33,199,0,111,223,217,53,28,206,194,66,22,32,184,
163,121,41,46,114,49,82,92,199,73,238,220,124,100,205,71,9,181,72,160,36,139,41,251,103,179,168,95,134,185,31,173,175,36,220,217,142,116,196,254,225,178,187,121,210,217,33,38,28,152,118,139,41,72,195,10,55,152,10,101,77,4,83,63,
133,245,152,59,147,99,112,60,26,68,110,16,74,214,115,36,118,192,78,171,202,214,196,79,21,253,120,142,104,203,116,54,205,191,146,174,254,18,169,20,225,199,159,141,171,198,65,35,170,179,129,119,228,12,98,16,131,254,90,64,147,206,45,214,
59,112,168,62,226,90,228,247,103,104,2,181,226,171,240,21,18,135,131,31,8,237,151,22,140,56,81,85,152,15,3,122,184,198,253,28,50,96,200,32,123,251,253,116,93,166,2,217,93,205,111,177,223,52,187,221,180,166,110,122,127,46,200,141,
70,23,130,52,231,107,254,119,110,129,25,16,114,73,222,174,239,226,125,106,2,160,67,138,105,152,136,144,29,110,38,96,82,173,131,200,75,255,211,203,72,109,230,56,160,60,197,213,247,98,185,246,153,233,31,80,230,235,233,242,149,195,58,179,
3,110,57,233,39,153,244,59,13,37,4,166,97,227,113,151,34,179,191,230,10,92,79,132,44,117,206,191,112,69,186,22,7,50,249,225,186,87,196,161,245,182,255,171,190,220,57,88,163,10,94,159,41,195,190,156,46,111,82,2,145,100,137,78,
138,158,49,41,177,15,177,115,104,140,212,159,79,161,71,102,240,165,14,189,196,243,69,234,251,112,221,157,84,9,17,196,6,217,128,238,105,27,79,116,132,210,159,46,151,166,140,92,221,22,252,224,41,79,123,110,80,56,70,43,3,131,50,133,
34,83,109,138,126,19,12,107,184,121,59,147,109,252,95,67,162,37,97,102,201,19,169,77,70,15,139,2,93,190,25,39,155,3,0,20,23,214,125,174,233,62,51,194,33,134,132,198,150,169,96,91,172,187,32,210,199,163,107,134,89,188,125,240,
220,106,188,146,197,229,101,199,56,127,218,123,100,2,170,29,125,241,192,240,70,44,182,155,72,102,222,171,64,28,251,137,76,172,90,153,235,190,248,56,89,105,141,157,149,72,118,159,234,32,218,119,233,9,78,118,162,63,209,117,18,224,188,153,
125,20,228,215,129,203,83,149,247,44,173,116,243,123,163,201,29,155,156,29,6,239,58,86,205,124,236,13,213,174,86,74,219,63,75,13,255,65,178,49,25,206,135,181,167,142,61,93,126,60,133,241,119,4,159,198,157,180,173,67,74,67,182,162,
218,117,71,218,77,139,76,243,201,153,142,184,240,19,253,135,200,94,246,65,25,182,151,159,135,202,207,27,123,220,158,7,221,141,136,233,210,107,113,161,240,117,187,151,109,28,92,79,130,130,219,114,85,70,3,130,68,48,219,224,6,202,165,205,
104,29,125,8,247,23,63,145,25,36,184,69,32,102,164,71,22,1,158,78,182,180,20,37,192,160,125,158,242,148,175,107,8,59,169,88,237,28,101,100,19,195,41,232,160,124,125,218,102,247,194,212,230,61,184,41,214,0,231,247,62,15,149,126,
168,18,214,74,206,182,82,16,113,212,25,195,111,95,158,191,174,86,215,166,13,120,181,237,125,121,28,94,40,13,212,149,207,95,8,128,240,175,18,64,148,203,213,221,214,222,32,30,103,222,131,116,39,249,107,231,97,33,17,109,175,253,131,159,
164,223,31,115,21,111,231,55,72,181,42,117,205,115,219,238,100,207,150,76,143,220,97,220,251,66,104,28,148,246,124,109,8,253,28,153,249,99,205,219,216,163,133,236,241,198,114,189,195,198,255,229,42,107,66,102,210,112,43,216,238,144,19,110,
139,43,127,42,178,91,60,113,210,198,9,235,208,190,208,226,227,131,63,36,88,97,116,157,188,7,199,4,26,85,181,121,109,130,218,156,171,166,213,29,239,149,36,160,57,116,32,231,53,181,189,235,101,199,61,183,30,178,221,190,119,206,92,167,
122,189,177,234,249,163,183,89,174,91,96,125,212,190,21,190,237,43,21,239,31,220,41,237,59,169,240,162,11,241,18,108,79,235,247,238,248,11,62,38,117,123,225,15,44,157,80,158,91,134,243,201,148,169,227,19,131,124,229,41,199,26,47,107,
43,19,189,147,37,22,156,200,95,246,79,70,153,13,142,51,105,111,194,190,231,220,235,208,177,179,249,15,117,87,203,114,236,42,18,220,247,87,176,155,153,8,133,227,216,231,62,237,197,4,146,144,132,27,129,6,144,59,244,255,63,50,153,5,
168,229,123,103,34,188,104,11,40,234,145,153,85,88,245,176,121,81,71,216,149,245,42,47,70,165,205,70,155,59,245,25,14,235,103,165,253,168,122,179,4,55,242,63,236,139,42,196,209,196,78,86,228,64,54,227,164,83,246,38,37,21,166,178,
103,210,52,11,147,195,18,109,202,47,183,223,148,78,234,48,106,209,95,134,199,162,153,66,52,42,154,193,216,47,51,214,125,234,211,164,61,137,89,135,107,58,149,130,122,104,119,231,73,24,91,236,250,126,251,93,197,16,112,103,113,109,183,46,
171,125,171,171,197,171,148,117,239,108,90,176,167,6,37,238,116,87,23,122,99,176,164,247,121,65,172,186,15,187,151,0,197,51,28,146,172,228,69,251,123,154,237,23,86,94,110,127,224,204,67,195,103,103,224,168,246,135,90,181,71,186,130,117,
146,191,188,196,0,115,106,91,172,11,41,108,203,33,206,124,105,152,27,25,38,47,154,178,137,226,81,142,122,180,217,6,207,148,173,198,95,215,226,62,90,124,202,146,78,126,120,132,232,198,18,155,15,185,238,108,153,253,83,33,147,53,126,53,
62,140,115,6,190,107,231,74,228,187,107,133,225,191,115,24,23,163,145,183,48,90,119,188,220,94,127,136,85,100,133,145,13,97,221,112,218,156,217,124,44,118,64,25,75,69,228,32,236,208,244,22,173,31,236,166,157,205,37,204,45,60,76,124,
191,189,190,242,236,99,9,43,182,161,120,205,176,141,195,190,14,54,161,36,53,181,151,143,204,194,170,71,35,75,97,207,168,144,31,83,71,75,219,158,51,235,18,166,226,63,252,62,90,44,201,250,51,174,9,69,89,84,127,252,221,48,54,148,
76,193,185,55,224,37,218,230,3,243,133,43,122,189,101,155,36,216,82,251,171,227,56,104,252,115,123,171,241,137,169,118,127,216,76,212,173,156,72,50,173,5,196,129,29,81,75,216,60,62,197,176,202,246,17,169,68,242,127,150,228,135,189,3,
182,24,38,191,211,39,225,144,196,215,88,182,251,191,70,85,120,198,184,187,114,17,118,253,103,183,195,221,120,92,151,195,108,8,230,211,119,110,34,144,137,22,64,218,200,37,5,38,209,164,77,167,100,210,199,237,245,23,213,187,80,115,142,74,
72,221,225,195,3,154,80,234,64,250,91,175,253,96,136,10,157,193,79,120,57,3,229,96,197,158,26,102,248,117,8,30,48,143,40,74,144,21,137,37,132,187,178,89,140,55,116,235,163,83,94,91,199,11,176,132,221,11,32,55,196,144,232,209,
175,114,174,58,47,116,67,120,23,252,89,147,158,8,196,45,176,40,96,210,10,10,240,168,151,172,172,144,119,184,40,71,187,175,224,40,131,249,42,132,19,24,88,80,233,245,55,144,59,131,99,66,237,167,74,125,238,227,108,154,72,174,70,131,
201,133,114,35,220,184,183,127,152,70,51,72,88,56,13,201,60,70,70,134,197,26,168,135,59,107,8,254,250,45,233,190,103,241,176,53,1,161,191,215,244,17,123,12,64,143,161,134,0,135,19,83,3,142,154,15,224,56,63,249,96,211,19,229,
8,226,143,107,16,189,153,33,145,197,249,6,154,72,29,19,156,105,245,21,220,238,51,139,180,236,171,61,233,12,197,73,139,221,182,90,115,237,103,227,132,145,153,226,196,58,121,248,2,182,38,211,124,43,142,11,94,16,15,117,42,25,234,26,
5,208,29,96,242,52,161,112,144,106,176,148,245,21,232,98,97,181,126,236,110,175,127,158,242,214,154,77,211,156,174,240,166,38,166,234,154,4,14,75,159,193,82,40,165,23,80,53,26,80,60,2,69,11,160,140,242,6,100,6,197,172,26,122,
247,130,178,66,16,6,53,68,163,19,85,243,212,166,246,173,210,249,229,246,246,163,232,131,224,193,78,212,135,190,240,184,28,170,253,235,100,248,255,211,240,199,114,72,31,162,208,65,72,156,52,151,214,166,154,206,227,10,216,79,123,255,73,60,
33,209,79,206,117,183,183,87,245,207,28,246,65,114,252,129,30,134,208,202,79,18,213,149,223,183,183,183,75,194,104,16,86,160,81,72,201,51,200,29,10,51,127,252,235,210,121,0,46,128,102,44,142,51,85,99,24,64,24,116,144,218,166,254,
125,123,251,89,13,215,178,75,55,69,9,13,59,242,73,185,135,77,99,16,94,61,44,28,168,112,42,233,111,64,171,13,205,204,14,81,86,160,181,210,126,8,18,136,80,244,217,37,176,154,74,0,71,198,64,174,167,227,114,64,144,4,224,215,
186,224,19,113,127,213,238,82,157,142,136,188,255,47,212,10,221,122,232,65,237,2,173,156,201,230,76,92,132,82,159,104,49,46,72,154,159,184,128,205,92,104,165,1,240,161,244,0,223,204,87,163,12,230,249,177,90,51,58,102,184,253,83,250,
119,237,55,163,224,189,118,133,8,120,76,134,244,94,236,119,152,33,49,114,251,47,116,215,159,225,177,231,80,12,234,201,142,2,194,242,111,27,238,234,74,98,202,39,94,199,54,87,150,190,245,195,25,147,23,38,131,95,33,85,49,219,233,184,
232,160,248,180,154,181,135,208,94,50,183,111,215,136,62,24,143,183,131,180,195,142,141,203,25,237,57,132,144,106,5,201,64,236,153,173,78,153,47,140,80,104,22,195,190,217,52,24,192,188,164,96,64,238,128,244,84,206,158,179,136,29,131,211,
57,30,239,24,42,153,186,43,28,255,1,120,220,77,33,83,212,165,63,35,83,162,154,207,58,14,24,209,198,104,164,141,142,54,133,222,140,150,215,114,184,108,84,20,163,45,77,156,65,129,239,4,43,42,131,215,93,201,59,150,157,76,175,229,
208,42,67,226,78,237,125,156,71,55,105,116,83,19,174,4,241,166,154,162,28,226,96,7,149,118,150,17,247,78,167,13,70,192,139,9,67,45,198,71,178,113,111,153,108,29,179,212,0,255,44,28,253,156,53,21,92,194,112,141,223,162,105,0,
122,145,80,52,232,54,242,54,79,100,94,113,163,180,135,90,248,164,200,95,118,219,31,173,219,214,253,254,217,185,180,191,20,1,217,51,143,18,249,29,225,162,39,207,230,34,36,118,213,179,136,103,153,154,224,5,245,52,151,57,72,198,196,194,
51,193,22,237,121,204,199,28,87,230,72,138,2,38,120,10,60,186,239,163,28,191,126,159,131,144,53,29,241,103,233,91,26,14,128,128,191,250,32,173,4,227,17,172,189,75,73,26,113,18,11,81,224,37,163,158,123,225,88,248,12,181,32,189,
74,52,16,237,106,71,151,153,142,61,189,190,136,28,176,57,242,38,12,220,85,28,227,128,81,164,83,119,136,97,65,44,132,174,119,166,141,223,210,231,176,205,220,203,170,11,192,43,155,98,164,10,115,24,196,205,61,40,36,202,134,122,158,197,
228,141,101,106,251,219,146,157,206,151,136,212,76,99,4,212,49,26,119,142,100,88,126,7,195,128,86,78,100,181,75,193,24,119,203,228,73,21,32,80,71,14,189,47,156,0,121,159,8,215,19,180,77,186,106,162,134,5,110,82,193,191,61,16,
36,237,136,20,125,134,220,102,152,47,109,126,227,72,194,61,144,155,161,117,85,52,73,103,206,113,119,161,122,32,47,85,230,91,247,186,60,34,224,77,65,28,83,80,186,68,41,70,81,125,60,214,240,218,57,167,184,218,80,199,231,108,84,94,
71,245,66,136,249,192,241,163,160,160,54,44,180,83,248,183,180,135,175,30,215,128,209,97,249,75,218,229,97,146,180,91,75,143,92,142,181,14,234,105,179,72,203,174,29,146,138,108,117,28,225,103,30,22,154,205,145,161,127,15,183,69,203,215,
238,11,199,63,25,190,192,151,20,12,167,83,4,134,186,176,141,74,36,81,120,218,241,155,46,145,8,59,245,106,90,47,164,33,80,39,113,222,174,128,41,207,88,222,196,156,183,7,197,164,25,202,127,1,109,86,203,146,219,56,12,188,251,43,
120,219,221,42,151,43,227,153,201,99,124,130,36,200,98,76,145,90,146,178,74,249,255,15,73,3,164,100,79,118,15,46,219,20,1,52,26,64,67,166,89,205,96,199,211,225,229,187,89,236,157,211,209,164,185,25,109,54,107,152,99,98,135,35,
51,251,28,244,191,9,139,55,195,156,26,242,29,110,82,50,184,104,147,233,229,203,155,60,176,113,33,118,240,246,227,233,154,11,119,46,230,53,2,142,77,195,198,135,108,26,155,51,71,67,87,178,62,101,241,0,44,231,47,166,29,172,235,34,
251,163,9,13,175,197,122,34,28,228,36,145,200,57,220,181,254,154,62,76,31,162,252,78,2,100,97,60,152,28,83,194,179,130,251,1,234,252,98,122,194,223,8,8,83,12,247,112,43,24,212,249,22,208,192,132,252,149,35,112,115,65,180,10,
216,206,166,22,247,232,202,226,233,108,18,199,59,1,77,5,248,9,83,241,56,82,66,106,201,80,219,34,188,224,169,104,122,56,30,46,26,122,177,121,48,188,178,120,179,45,43,165,35,123,205,0,182,23,211,204,202,172,164,227,216,115,74,38,
244,102,96,138,249,104,122,124,137,219,107,232,62,14,231,87,165,117,25,40,167,192,119,112,186,2,116,56,226,35,69,82,19,235,86,141,240,196,74,41,134,64,81,178,16,251,114,56,191,153,155,15,139,34,134,59,137,184,93,23,167,105,144,76,
35,183,140,106,234,147,200,11,225,89,189,103,61,40,182,153,124,203,165,56,98,131,252,248,225,165,29,162,77,25,60,190,107,130,3,151,64,93,96,208,177,196,128,200,159,163,148,26,115,125,182,12,182,29,196,10,70,3,172,60,2,73,26,82,
91,150,54,240,1,150,105,226,86,193,79,96,50,248,132,174,220,106,114,52,87,241,250,232,235,173,154,5,71,241,15,63,63,103,116,128,120,230,127,103,114,151,207,180,32,45,114,41,0,4,92,81,117,45,197,2,215,119,246,200,206,180,193,103,
235,103,225,4,29,71,171,116,149,86,137,178,4,40,19,147,104,228,210,8,112,235,111,9,208,16,227,114,120,213,67,114,106,41,81,53,154,48,49,35,1,133,128,202,155,37,204,14,220,79,104,93,205,103,70,199,129,19,92,67,234,179,76,151,
84,226,40,69,7,35,116,211,152,227,42,96,87,185,82,106,113,84,199,53,113,67,99,9,6,132,77,192,12,127,28,222,74,64,139,52,87,124,48,57,104,170,145,188,237,89,140,69,9,76,152,175,67,222,227,156,14,239,200,211,221,196,201,98,
83,23,70,60,210,62,145,33,47,238,48,208,154,100,152,225,35,114,199,60,22,122,209,16,118,228,211,225,43,134,176,14,40,156,50,192,53,194,250,2,16,202,216,53,146,228,150,48,46,232,130,174,28,38,114,249,184,215,72,0,75,221,204,128,
15,254,239,40,201,167,5,5,147,89,145,148,80,176,111,58,195,227,106,82,166,188,53,122,94,33,13,45,88,237,184,117,2,120,235,154,35,232,10,210,37,4,80,162,113,16,181,24,164,7,75,145,9,106,3,56,253,12,151,214,91,237,14,57,
239,161,81,97,169,29,247,44,155,31,135,239,226,114,4,149,218,83,9,106,183,71,219,71,64,219,101,154,227,20,18,215,44,165,160,86,178,210,60,149,45,214,20,10,144,54,140,48,174,52,170,16,164,203,225,71,225,10,172,37,59,74,67,61,
193,45,250,252,71,74,53,89,24,72,215,192,215,169,104,99,97,73,91,66,194,251,7,226,39,65,44,141,37,236,201,180,26,153,83,140,227,23,156,128,23,138,45,150,133,240,94,168,153,112,136,91,81,10,57,103,145,4,101,91,80,141,184,43,
96,147,210,249,87,50,184,40,181,108,40,122,106,8,79,254,206,97,110,37,104,161,114,229,77,67,148,7,148,185,27,101,137,124,24,43,58,42,103,207,21,221,244,6,43,241,242,207,225,229,69,131,254,228,36,49,119,85,104,145,24,220,137,56,
148,243,160,153,85,249,107,45,32,142,173,77,54,120,165,40,225,145,119,171,222,217,115,92,66,188,201,114,216,87,212,13,144,101,70,224,5,83,189,69,211,62,104,24,179,77,123,25,171,80,131,191,179,225,137,166,33,82,250,159,242,72,69,183,
38,123,26,243,63,56,149,81,74,198,81,131,222,16,210,122,17,106,159,1,87,149,27,85,220,165,43,125,158,41,212,13,220,64,91,123,145,217,218,103,88,92,153,31,203,80,166,27,63,74,78,0,252,170,94,45,50,162,40,28,11,223,186,132,
182,54,86,65,39,140,53,227,255,47,134,248,85,24,199,77,224,159,148,3,97,28,133,14,123,147,158,30,139,0,91,136,222,20,156,21,205,127,51,110,190,233,164,240,222,212,211,176,38,219,90,242,197,174,227,81,40,68,212,34,54,176,122,175,
68,21,179,8,194,228,221,224,209,198,255,137,237,215,113,26,40,237,64,64,248,140,190,126,116,141,226,74,80,161,57,73,237,190,214,117,45,111,28,114,206,19,202,227,116,123,33,121,168,199,40,155,78,51,111,9,38,85,127,179,8,96,185,80,
5,250,41,214,182,168,43,48,143,247,135,130,166,84,205,217,27,67,137,171,189,220,220,130,246,17,157,183,153,1,220,55,181,75,168,178,232,36,92,219,105,210,165,35,83,62,48,24,172,93,91,132,13,250,89,210,20,37,71,13,177,52,247,161,
123,210,183,90,102,189,4,153,233,173,67,62,250,230,89,116,13,124,83,198,212,24,188,147,102,109,6,175,47,21,162,119,52,187,19,156,142,60,54,16,6,140,145,238,165,83,89,0,194,137,170,153,170,18,244,209,159,14,191,1
};
const unsigned kTextLen = 5116;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV COLOSS becomes the app's name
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

USER_APP("KJV COLOSS", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
