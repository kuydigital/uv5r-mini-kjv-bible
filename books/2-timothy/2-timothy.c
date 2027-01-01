// 2 Timothy, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[4562] = {
75,74,86,66,2,1,4,0,3,0,0,16,186,36,0,0,210,17,0,0,83,0,0,0,50,32,84,73,77,79,84,72,89,0,0,0,0,0,0,0,0,0,4,0,0,0,0,0,0,0,34,9,0,0,18,0,68,20,0,0,44,0,113,27,
0,0,61,0,186,36,0,0,83,0,0,0,114,0,223,0,114,1,205,1,119,2,240,2,80,3,251,3,183,4,94,5,181,5,136,6,247,6,85,7,201,7,57,8,134,8,0,0,74,0,218,0,31,1,163,1,255,1,69,2,144,2,243,2,
83,3,224,3,53,4,138,4,209,4,112,5,234,5,64,6,144,6,7,7,186,7,78,8,238,8,113,9,196,9,39,10,177,10,0,0,67,0,198,0,57,1,133,1,215,1,86,2,157,2,35,3,140,3,248,3,148,4,227,4,58,5,183,5,
77,6,221,6,0,0,138,0,255,0,153,1,240,1,99,2,176,2,0,3,195,3,239,3,124,4,230,4,14,5,142,5,233,5,48,6,168,6,111,7,0,8,63,8,135,8,3,9,0,1,0,0,14,8,0,0,95,15,0,0,210,17,0,0,
117,87,203,114,227,54,16,188,235,43,112,203,69,229,138,119,147,221,68,62,129,228,80,68,76,2,44,0,180,194,255,255,145,116,207,128,146,236,36,23,239,10,143,193,60,122,186,135,175,110,245,219,124,118,62,58,191,166,82,103,113,105,116,127,
73,217,138,235,167,28,74,117,221,238,234,36,238,22,230,153,123,215,52,224,120,223,167,60,132,120,117,53,233,238,154,211,18,138,94,158,195,136,211,83,232,39,23,138,11,241,176,163,70,207,167,111,122,37,44,169,78,251,217,45,187,27,196,231,
121,119,157,204,233,67,6,87,82,188,184,107,246,189,96,87,114,191,211,185,193,173,162,43,35,222,161,11,250,232,232,241,55,235,246,243,27,46,109,217,205,240,239,229,244,221,5,156,244,241,221,220,190,77,184,29,92,145,252,33,102,10,239,143,
41,139,89,42,8,178,78,110,221,178,184,62,197,210,7,137,124,20,22,170,110,165,173,186,94,124,97,224,193,77,30,86,178,44,178,116,217,227,32,131,135,25,97,204,176,187,102,191,211,102,12,215,169,170,147,131,223,223,78,191,33,56,241,117,
102,224,37,228,150,195,130,107,188,123,70,30,184,180,132,56,140,219,108,38,81,0,228,168,52,71,130,91,60,211,229,70,84,4,9,83,159,255,74,48,253,59,2,148,136,3,189,71,173,96,245,217,57,38,108,139,163,132,107,196,165,209,243,150,
217,211,34,217,227,86,182,225,38,115,133,249,140,140,234,214,206,130,196,129,53,19,166,54,20,43,10,119,218,162,108,49,244,242,166,203,193,249,5,5,203,101,243,131,12,237,21,123,194,249,185,164,151,211,15,122,138,180,35,245,56,189,34,173,
71,226,62,187,236,185,145,54,87,106,200,110,91,53,136,107,24,235,29,136,207,56,83,19,13,173,48,89,153,199,20,121,20,213,0,8,134,242,114,250,201,114,43,128,96,123,114,49,85,216,251,64,210,0,27,222,43,43,74,162,230,71,164,252,
205,117,155,254,88,211,77,178,197,76,132,3,168,247,31,30,136,221,240,95,86,236,229,244,7,11,67,171,234,118,189,7,233,203,228,23,25,26,68,80,207,194,22,136,59,23,14,184,158,113,49,171,187,226,38,132,180,2,210,41,74,190,168,23,
157,152,205,213,231,234,223,37,31,166,252,56,206,161,175,1,120,61,150,174,169,172,50,255,71,147,50,138,150,186,183,211,159,108,7,75,67,241,236,188,173,85,149,232,209,159,6,45,80,195,148,0,87,46,195,216,89,195,251,100,155,1,220,82,
126,199,125,122,250,105,143,129,164,91,100,83,129,95,68,31,104,221,109,181,187,249,242,40,193,23,182,64,208,154,61,229,159,148,231,1,11,87,31,207,167,215,95,245,37,216,142,233,134,126,24,4,127,34,136,231,193,87,126,5,101,104,123,181,
20,35,200,192,127,159,201,237,252,200,129,239,210,28,202,132,192,65,72,117,178,84,232,78,151,211,198,22,86,98,83,124,47,75,66,17,230,80,119,134,56,107,131,215,73,143,61,21,224,114,122,125,53,156,111,17,199,180,43,224,85,10,177,226,
21,143,250,130,211,166,3,87,15,6,110,191,217,244,220,190,87,85,98,13,179,0,196,175,223,20,197,154,21,205,97,239,183,194,70,98,115,185,178,141,163,232,110,97,230,144,129,114,113,81,62,36,99,9,247,139,121,162,85,52,84,94,212,92,
112,239,76,102,227,72,37,55,112,114,192,197,161,121,244,175,166,134,3,40,129,239,160,26,8,240,93,100,109,92,105,93,105,70,250,180,44,161,50,100,77,195,20,144,133,171,15,177,84,59,12,86,68,72,223,9,50,242,146,46,11,61,90,24,
185,53,23,138,63,148,3,49,218,6,19,15,78,168,240,96,29,115,38,118,140,213,232,43,91,244,127,69,8,207,253,102,111,95,147,74,9,81,242,64,227,23,135,149,86,52,182,134,44,237,134,235,132,90,61,241,229,44,120,57,16,196,176,254,
59,109,22,115,148,73,21,34,77,31,84,98,158,100,111,55,125,86,210,131,162,120,109,240,45,147,156,253,13,4,111,242,4,70,69,120,90,19,158,93,167,253,138,183,128,95,69,167,228,37,1,22,138,137,31,234,27,121,68,219,201,180,243,30,
1,156,222,76,158,193,40,37,172,83,202,91,121,211,186,79,92,174,32,222,49,139,226,127,105,8,100,46,158,80,210,136,180,159,80,59,64,251,39,59,240,108,138,67,32,122,77,51,156,198,109,18,169,245,12,168,140,162,9,240,65,239,2,58,
5,32,158,155,164,143,198,155,2,231,255,120,114,30,220,95,31,80,57,112,70,205,27,131,158,103,92,173,39,244,134,82,191,1,233,98,253,73,198,34,45,196,189,53,128,90,8,17,8,64,55,182,186,194,53,92,146,117,210,185,228,83,177,204,
95,86,21,190,125,161,114,157,89,192,203,84,106,232,82,78,156,5,162,117,40,121,237,89,84,63,131,238,91,211,204,163,43,159,244,237,43,154,209,107,180,171,17,128,132,81,178,34,234,35,158,68,45,26,68,155,103,201,112,207,113,97,145,104,
148,134,146,1,105,240,240,104,78,37,19,151,108,204,49,17,254,254,85,164,36,14,28,125,38,184,193,23,81,37,28,181,30,41,104,206,96,92,244,204,159,47,24,103,98,162,159,173,241,125,206,108,4,84,217,199,171,246,4,138,88,100,30,77,
75,154,96,121,140,22,86,66,228,137,180,250,246,169,206,235,140,25,75,180,252,119,122,238,209,111,68,26,33,145,52,176,195,167,23,204,61,90,117,106,49,61,49,22,172,153,93,64,128,47,158,101,15,76,224,46,90,154,201,52,186,207,80,38,
178,155,252,221,203,170,207,183,107,179,191,33,157,243,206,73,69,187,103,43,29,7,160,35,206,25,106,177,105,164,203,86,170,13,99,156,150,190,138,243,152,183,80,117,236,224,60,25,6,236,220,108,134,43,152,5,239,120,120,116,173,146,13,218,
2,85,66,6,85,68,201,15,202,26,196,12,39,12,27,145,148,226,125,253,60,171,183,103,49,77,42,144,6,72,158,245,113,246,152,206,7,35,21,158,128,198,13,159,133,26,168,62,100,235,79,83,173,192,81,242,80,19,136,91,167,210,68,234,
113,242,17,102,55,36,106,151,168,116,179,161,186,132,17,203,70,166,38,216,67,27,54,76,168,145,39,118,252,11,213,187,62,141,127,13,118,143,32,239,234,6,185,234,235,47,5,201,122,151,99,252,85,246,36,74,180,204,169,171,190,117,95,241,
243,135,231,28,244,191,188,111,24,20,128,33,250,217,93,145,117,42,207,171,11,10,10,255,104,35,20,7,126,52,89,4,116,169,132,150,50,181,0,16,158,185,104,77,166,126,204,44,222,177,121,161,66,219,61,75,223,215,211,153,83,248,227,120,
59,59,8,186,93,109,79,54,39,219,55,151,46,111,229,66,141,60,156,81,89,102,74,13,210,60,223,1,93,176,119,196,112,225,98,239,35,211,126,24,102,31,170,246,25,76,238,227,193,49,128,47,95,6,240,51,201,62,95,21,32,220,125,154,
198,20,177,143,122,180,182,81,181,232,72,248,42,216,132,21,216,1,223,134,99,168,54,27,54,53,42,91,199,121,164,77,103,218,97,32,63,128,94,197,179,212,109,208,201,10,114,116,227,71,134,18,8,70,167,172,95,136,10,54,251,12,213,177,
243,222,149,17,176,151,54,213,55,146,48,233,58,187,204,25,141,223,92,1,29,209,2,186,35,180,230,173,78,42,161,116,177,76,91,84,159,125,180,113,239,131,8,235,124,215,205,54,75,53,116,238,86,158,16,251,172,116,101,162,194,4,109,17,
222,225,48,56,244,133,66,217,218,60,100,123,81,175,9,135,129,130,30,226,192,194,66,189,115,208,63,180,158,28,181,131,204,189,52,169,95,39,140,126,21,146,77,173,36,41,130,79,122,224,248,8,69,67,176,121,75,64,193,136,216,48,124,175,
17,234,90,54,236,232,151,2,237,175,148,28,255,15,93,87,205,122,219,56,12,188,251,41,120,219,139,190,124,77,218,180,187,241,137,150,40,139,49,69,170,36,101,215,239,255,34,59,3,80,178,211,75,98,73,20,126,6,131,1,20,178,179,195,
253,104,108,28,76,186,186,92,167,156,110,166,78,206,140,214,215,201,164,209,148,52,187,151,195,235,127,38,58,57,224,130,43,69,143,164,53,14,182,250,20,121,238,156,6,83,42,12,57,188,87,214,236,58,51,217,171,143,103,156,245,197,20,103,
67,39,175,133,148,7,115,137,233,198,131,184,49,227,143,173,198,102,103,112,240,133,177,116,38,184,106,232,239,110,82,116,122,32,218,185,189,33,63,233,179,159,178,47,213,12,110,177,185,154,49,167,217,248,232,127,175,190,222,95,14,111,223,204,
105,173,184,97,172,57,35,207,106,166,180,22,26,115,112,69,119,49,85,152,15,119,115,69,74,46,20,77,35,12,10,7,82,247,1,33,116,98,198,134,146,120,239,150,210,254,220,193,235,164,224,17,37,83,19,92,196,180,226,149,231,123,131,47,
122,27,49,189,26,63,34,158,217,70,141,99,76,136,99,89,243,153,201,207,8,98,212,52,240,176,16,65,103,202,100,67,48,39,68,220,194,52,107,124,114,84,108,236,171,31,189,27,212,233,236,128,28,172,10,78,179,45,213,229,127,138,89,105,
140,143,151,76,172,220,160,70,20,225,51,83,186,165,124,65,124,111,102,12,206,105,182,247,180,214,105,92,131,9,107,169,229,67,96,24,83,8,96,72,246,231,169,58,192,25,17,82,167,100,233,80,14,155,1,125,103,22,103,123,56,188,249,47,
21,238,153,72,138,15,18,192,62,97,180,4,0,249,19,78,132,240,189,57,74,1,184,73,208,107,12,120,22,17,245,239,213,21,18,174,24,123,77,30,41,147,71,202,49,56,128,225,187,25,146,57,59,176,48,131,141,217,143,174,192,228,15,49,
67,191,197,229,171,141,226,118,15,99,70,122,194,5,190,112,117,71,241,15,192,97,166,6,167,72,49,244,217,69,128,184,84,214,180,34,67,100,188,128,254,56,213,29,222,222,73,52,128,127,33,34,248,13,91,43,10,35,161,165,210,40,156,150,
69,127,59,150,26,229,60,146,14,236,156,197,101,59,92,97,138,72,220,60,188,157,17,138,130,135,146,225,1,234,44,108,98,216,182,103,222,193,13,103,58,104,185,192,33,216,120,120,251,217,146,221,0,153,237,29,38,122,182,247,147,231,13,124,
1,37,178,27,218,197,224,174,30,157,122,155,146,244,72,181,23,23,81,186,165,50,158,211,157,52,53,236,37,244,52,227,132,52,104,131,51,34,225,77,167,190,125,43,180,101,131,218,123,97,138,62,128,50,166,250,25,254,149,215,189,168,203,155,
48,22,248,62,216,30,24,111,105,65,249,108,210,13,15,37,114,240,12,207,42,44,161,51,147,48,28,191,150,156,86,240,225,4,127,11,146,148,123,104,188,116,114,3,43,68,228,72,252,88,113,31,21,157,108,188,128,218,252,61,165,112,239,14,
223,133,173,4,37,90,20,193,6,99,199,209,245,36,91,71,104,123,119,130,134,92,196,238,136,52,89,132,30,109,197,107,31,251,20,81,107,50,193,160,21,51,201,63,184,178,248,178,231,176,115,128,160,178,227,186,195,15,216,69,227,36,154,152,
168,195,248,135,190,154,61,216,75,9,220,17,88,64,127,42,106,49,51,229,130,193,63,61,5,125,142,135,247,77,108,45,161,156,219,253,224,181,63,73,232,193,197,187,210,17,130,3,241,205,42,64,105,252,80,197,41,107,143,102,93,51,228,242,
102,33,159,63,165,38,18,59,229,59,101,13,93,40,117,155,60,14,247,217,185,5,201,139,26,1,138,162,18,131,96,135,157,48,144,80,232,235,45,177,182,193,34,6,21,133,130,6,161,200,15,226,76,239,13,94,50,18,177,233,14,191,68,156,
140,52,62,194,86,211,50,130,140,61,5,233,132,190,233,43,51,218,250,193,125,233,134,151,195,191,70,104,89,204,167,141,192,66,172,124,218,249,68,48,233,181,84,138,223,156,36,122,104,222,144,84,122,85,1,113,138,243,101,183,247,33,28,229,
224,73,57,175,80,2,214,10,47,162,67,115,58,217,234,240,0,109,42,17,63,166,232,203,225,63,169,128,64,167,4,199,241,222,33,251,152,204,184,114,168,230,143,77,180,193,117,138,236,253,209,10,24,22,212,177,250,183,18,21,61,94,52,214,
155,133,210,189,126,107,158,210,10,66,224,21,112,28,166,136,14,212,137,226,216,67,227,34,232,57,19,15,169,111,128,241,142,18,76,109,218,181,60,164,120,46,43,90,32,11,250,15,105,23,197,3,193,15,175,175,108,233,226,250,85,20,185,99,
195,4,223,183,139,70,17,14,106,9,27,255,73,126,180,73,162,112,82,32,128,149,95,103,249,29,238,208,75,123,196,91,184,120,182,106,188,129,152,131,251,131,206,159,135,106,205,130,196,46,226,131,11,228,143,227,4,4,14,111,230,238,172,146,
70,143,193,174,200,42,79,73,107,220,169,80,109,129,248,116,101,221,20,73,147,126,14,2,230,116,38,81,25,133,1,50,221,221,0,81,200,219,107,55,251,135,51,148,204,137,131,254,162,6,244,206,95,119,250,158,28,121,161,55,221,0,179,63,
196,172,138,199,234,180,108,77,55,209,117,40,64,131,241,81,207,109,16,210,156,220,56,57,198,83,40,15,220,73,30,19,145,187,202,36,155,196,223,239,18,188,227,225,245,253,49,39,68,0,44,208,240,97,120,122,65,105,195,104,168,145,166,244,
217,47,28,80,123,121,41,8,91,55,206,16,71,158,229,248,42,173,232,197,134,171,46,136,92,44,215,243,212,214,74,125,219,151,191,75,0,72,126,74,189,118,87,60,196,73,24,57,122,32,26,139,207,207,27,167,226,138,51,104,168,209,87,137,
133,125,244,224,57,175,164,61,137,13,47,216,186,155,174,243,122,31,213,48,138,112,190,108,54,31,135,215,95,251,36,149,165,173,45,186,156,169,232,76,144,132,51,162,219,210,3,72,104,231,136,189,101,219,176,152,204,190,95,49,63,16,154,189,
116,110,88,61,150,192,147,254,219,147,218,153,173,228,84,152,116,46,43,227,62,215,65,173,96,43,242,253,101,127,105,160,254,182,9,109,23,172,98,89,230,2,9,195,49,141,139,33,161,254,111,220,5,109,175,11,53,162,27,142,204,136,104,112,
63,242,156,182,182,16,164,214,114,122,121,84,48,175,142,162,119,90,47,248,239,254,76,28,14,162,225,140,235,139,114,136,223,173,26,47,152,178,219,106,202,37,64,59,82,100,252,54,185,216,102,11,239,113,27,211,190,135,40,175,79,38,116,57,
179,99,117,249,105,49,144,153,209,96,17,35,24,167,75,27,13,219,190,35,27,155,140,235,54,41,125,237,217,99,220,226,203,241,176,175,136,155,240,238,163,176,249,225,177,125,55,215,113,208,214,252,77,167,249,198,86,247,145,84,68,189,223,37,
222,155,173,91,23,243,115,68,162,100,123,119,91,146,95,164,83,103,144,48,70,214,227,8,225,177,241,12,129,35,1,164,207,40,235,70,72,173,106,120,231,36,194,227,188,15,110,111,236,44,179,79,190,240,136,197,137,179,113,164,68,62,8,38,
85,128,5,142,6,249,136,106,45,71,250,224,204,11,198,176,39,94,242,177,135,198,224,167,20,217,60,178,75,186,253,153,111,148,135,153,30,95,37,148,190,246,232,226,150,250,152,132,31,152,199,19,167,7,34,212,79,3,117,23,172,7,110,75,
219,2,169,68,153,101,69,96,127,125,104,108,114,168,173,161,223,147,251,17,237,136,174,21,68,246,103,157,58,210,193,216,65,63,116,137,72,178,13,50,113,124,251,233,114,180,247,106,27,44,37,233,75,220,178,190,54,18,135,185,20,8,136,249,
224,207,174,173,229,194,226,194,78,128,8,180,137,247,193,121,44,114,228,240,37,6,64,144,51,46,139,172,212,179,219,153,72,47,131,238,89,232,201,194,117,21,197,15,15,117,211,218,108,220,226,130,2,101,197,244,236,49,50,177,133,149,222,97,
82,226,201,217,6,168,35,230,94,245,21,120,200,233,193,134,153,55,95,56,176,229,107,55,160,109,141,172,239,245,127,93,84,73,118,219,48,12,221,231,20,56,64,158,95,227,206,202,10,162,96,145,53,7,149,131,85,221,255,34,253,160,36,231,
181,171,64,33,134,63,0,182,20,228,66,149,239,66,129,243,253,149,56,78,52,102,23,103,178,46,208,234,170,165,106,69,6,186,165,76,86,200,21,90,114,186,185,202,163,23,170,9,245,253,9,73,20,92,116,165,230,237,242,242,118,237,141,234,
102,172,51,173,144,229,7,74,169,72,172,90,35,139,149,210,10,242,62,247,66,227,19,0,84,203,21,73,94,110,149,16,213,156,184,236,8,12,231,165,149,87,90,173,68,164,165,70,38,5,41,245,245,128,250,132,185,227,215,150,99,74,119,84,
140,173,146,148,69,140,99,239,183,254,178,112,54,54,0,137,206,255,66,236,229,15,138,100,167,96,210,178,72,46,65,27,78,110,82,118,161,25,75,242,112,126,232,25,62,229,137,178,172,140,63,42,17,27,131,255,40,10,16,179,144,103,77,249,
94,134,151,183,175,148,110,64,156,2,141,178,131,70,141,96,94,73,239,167,154,96,108,105,206,194,21,224,148,69,169,41,77,148,90,214,54,147,34,252,166,90,132,141,110,46,23,232,18,203,10,168,17,186,115,164,61,187,179,15,178,147,5,77,
196,81,7,20,72,128,120,128,166,75,230,141,230,52,29,26,163,33,190,99,170,10,205,51,120,2,59,200,185,76,198,114,158,5,115,191,235,251,14,9,242,116,126,39,251,255,198,170,228,176,93,226,140,140,40,42,218,251,62,104,220,84,192,46,
58,56,98,23,208,37,184,217,246,185,183,166,142,220,99,90,227,105,27,239,248,181,96,134,65,206,75,57,242,173,112,30,122,150,131,140,133,38,241,238,33,89,84,171,170,66,247,253,67,108,207,15,239,82,4,141,31,207,141,216,161,91,29,112,
84,247,221,205,48,72,240,177,117,143,187,123,59,156,213,33,19,184,139,100,44,47,82,91,60,28,6,152,135,68,5,15,66,83,10,131,202,119,58,61,99,206,214,253,213,174,189,147,6,23,98,216,2,64,63,169,176,111,85,37,113,197,112,79,
224,223,205,121,254,88,94,44,75,17,155,252,164,100,82,148,226,22,155,178,30,204,245,19,73,230,82,113,83,60,166,73,116,57,176,127,46,86,59,116,255,113,53,11,214,242,227,230,206,115,10,80,179,182,64,197,153,59,250,188,209,164,150,111,
216,114,239,32,182,233,199,172,103,5,18,64,47,224,31,171,226,150,54,54,143,126,88,83,169,242,207,161,45,109,146,88,246,216,187,216,142,208,120,110,147,59,248,156,134,142,25,181,89,37,184,94,63,252,248,165,191,3,88,58,104,209,151,226,
184,228,141,202,226,178,171,23,76,101,35,207,151,45,181,83,200,191
};
const unsigned kTextLen = 4562;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV 2 TIM becomes the app's name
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

USER_APP("KJV 2 TIM", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
