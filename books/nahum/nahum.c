// Nahum, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[3304] = {
75,74,86,66,2,1,3,0,2,0,0,16,114,27,0,0,232,12,0,0,47,0,0,0,78,65,72,85,77,0,0,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,75,8,0,0,15,0,46,16,0,0,28,0,114,27,
0,0,47,0,0,0,72,0,239,0,169,1,56,2,191,2,97,3,193,3,56,4,168,4,46,5,139,5,68,6,152,6,113,7,0,0,141,0,43,1,237,1,146,2,35,3,113,3,8,4,136,4,15,5,181,5,97,6,241,6,0,0,86,0,
211,0,169,1,96,2,11,3,113,3,36,4,201,4,38,5,0,6,102,6,244,6,139,7,7,8,187,8,38,9,245,9,141,10,174,0,0,0,160,7,0,0,232,12,0,0,117,87,203,182,219,54,12,220,223,175,96,87,221,248,248,52,77,159,
190,139,28,74,130,44,198,20,169,146,148,93,229,255,63,164,3,128,148,116,211,118,147,92,147,32,8,14,6,3,232,147,41,19,153,110,77,3,5,19,71,19,92,160,39,77,87,93,142,241,193,139,252,247,211,101,23,213,196,78,235,44,107,228,
31,49,79,174,208,245,237,103,115,143,131,113,217,124,37,235,227,154,47,198,134,65,140,124,76,131,73,112,26,238,84,166,247,255,88,83,91,156,29,215,228,112,246,100,243,114,222,155,98,31,184,159,109,109,232,201,32,138,9,198,118,120,82,202,
54,57,170,151,225,76,162,76,233,9,151,230,149,44,254,29,99,18,91,10,52,195,238,250,246,249,112,141,229,236,227,203,148,136,211,119,74,234,228,158,200,22,227,130,89,226,171,173,73,16,33,22,131,29,139,63,109,255,215,234,138,120,122,185,
254,65,195,237,240,58,241,181,124,229,203,110,236,70,140,38,151,252,203,193,147,188,83,23,115,137,105,62,80,234,1,218,128,71,37,146,159,195,154,11,99,205,158,70,162,114,125,251,69,223,215,173,15,126,158,120,32,171,231,103,43,107,8,105,
72,155,46,13,128,5,75,235,34,1,179,117,114,12,215,205,116,54,79,54,24,143,55,175,46,79,59,252,189,77,51,249,35,160,209,51,0,28,131,167,206,134,248,225,200,245,237,87,49,154,227,26,138,117,33,155,191,86,78,18,0,154,220,233,
85,19,144,203,6,126,203,177,70,54,113,176,153,73,23,104,208,51,217,44,156,59,164,247,98,54,126,151,224,22,147,31,244,160,190,2,166,195,139,244,65,137,92,184,190,253,6,112,35,98,15,192,147,237,58,66,202,73,28,2,111,119,15,182,
128,181,95,52,141,213,210,118,110,160,150,134,209,81,234,65,143,156,27,220,66,134,47,138,252,154,54,142,116,137,107,66,164,113,45,198,187,7,31,74,116,60,40,197,254,209,50,151,226,43,152,129,255,233,54,134,226,250,246,251,7,198,221,99,
228,23,33,218,20,195,221,76,209,239,132,24,64,24,174,181,20,215,206,211,123,163,244,35,32,15,154,241,89,33,40,137,201,225,130,250,255,3,56,22,240,16,38,120,91,68,146,211,26,80,197,119,206,96,20,23,194,223,89,242,19,204,90,10,
210,74,112,94,11,123,241,182,39,69,52,142,149,61,54,61,4,18,80,5,71,151,53,229,149,62,22,210,159,128,147,211,17,145,46,227,102,123,135,110,24,123,103,46,148,253,197,95,254,255,246,155,177,227,232,93,207,233,169,215,112,133,37,151,
137,89,171,252,238,35,67,236,102,232,203,167,159,164,152,81,74,94,130,221,144,106,172,120,150,173,18,89,69,224,215,102,108,197,20,170,32,156,140,57,59,3,128,121,192,28,86,242,167,77,67,190,232,182,6,0,143,3,61,53,215,48,202,101,
237,144,9,176,192,251,141,75,11,81,124,82,160,56,149,17,15,238,227,76,66,11,197,146,46,154,161,138,7,82,66,79,231,255,5,11,19,64,133,3,14,214,144,193,232,152,224,252,103,88,172,184,215,186,90,225,108,204,98,24,215,251,180,63,
26,218,67,181,156,152,140,47,70,108,182,97,227,194,41,213,195,84,171,94,14,244,107,17,74,94,0,8,158,207,200,106,90,109,206,66,89,120,191,182,91,28,20,236,73,45,57,52,212,103,57,77,99,93,150,69,228,11,245,159,56,55,159,37,
55,32,170,90,57,211,65,69,31,66,152,45,114,189,164,56,3,162,134,209,174,169,80,0,129,5,97,34,211,92,178,38,175,97,32,6,227,151,143,13,68,116,245,14,13,67,254,24,118,188,120,152,41,20,252,13,209,72,66,248,83,6,106,108,
154,151,13,45,11,121,2,20,25,48,220,78,9,67,1,174,121,183,66,7,203,237,5,189,216,168,209,61,89,190,151,179,74,123,84,115,244,165,45,222,26,62,66,115,113,197,71,222,5,22,6,22,252,43,232,160,158,193,250,21,129,72,221,175,
75,12,223,169,168,40,18,228,94,181,168,214,123,151,156,180,73,17,15,148,195,128,159,185,190,115,129,86,168,36,155,133,80,199,63,152,104,190,174,131,133,168,63,136,22,137,37,71,79,115,128,95,155,11,206,45,148,16,214,44,91,207,248,66,
75,208,40,91,51,219,171,81,17,60,179,68,16,126,103,6,33,179,82,202,40,140,138,20,94,198,27,42,210,86,67,226,54,234,168,167,204,246,82,43,40,237,42,209,124,253,136,136,111,45,80,224,176,6,199,122,0,162,218,210,107,9,160,141,
94,14,88,125,100,148,84,60,47,28,119,113,227,38,59,210,174,205,236,238,83,113,126,227,121,164,189,234,160,79,169,13,135,91,179,116,162,191,123,148,30,154,142,8,239,87,219,199,238,162,26,242,253,158,203,201,146,63,144,162,121,41,104,28,
89,139,69,127,13,42,209,32,87,235,202,41,233,162,75,200,61,212,162,75,152,95,166,99,12,193,232,68,126,104,125,71,98,223,208,44,3,163,53,219,129,219,253,160,157,240,105,189,179,32,59,111,178,148,113,161,160,97,123,42,58,122,244,19,
230,160,88,242,33,100,210,16,70,111,103,41,140,152,248,222,239,58,77,237,186,139,77,86,81,223,91,63,2,46,137,232,228,14,169,78,174,243,162,148,208,80,30,71,254,227,222,196,5,178,207,55,240,80,62,10,236,87,52,46,79,162,156,77,
19,49,89,136,116,215,83,93,138,118,224,164,231,219,249,96,38,32,43,173,183,62,229,131,91,136,121,221,228,116,51,140,44,7,153,135,148,93,236,18,177,212,234,168,129,185,162,0,250,239,174,40,235,204,106,175,129,0,129,151,245,143,247,179,
133,176,112,66,17,113,20,149,156,109,22,105,157,83,224,165,145,7,153,3,60,5,153,6,30,87,68,79,108,161,220,20,72,231,178,195,56,46,232,177,195,225,109,177,210,159,143,14,229,50,10,250,201,222,126,215,25,97,253,246,205,118,135,129,
111,20,239,45,104,249,132,34,230,233,116,190,147,74,46,168,196,54,53,163,108,172,27,90,8,158,172,46,218,172,36,18,254,69,215,139,76,14,24,48,24,124,219,17,171,210,174,97,192,139,53,31,2,211,38,146,250,33,33,157,114,52,172,119,
146,34,139,74,141,158,151,80,227,148,110,181,105,237,32,143,30,157,133,195,191,234,68,119,217,255,59,122,90,159,182,119,189,131,153,84,195,230,79,149,206,246,15,30,77,228,131,97,83,62,228,37,58,185,47,59,160,150,46,186,249,97,231,142,
232,246,218,214,230,46,158,79,67,18,79,235,170,253,119,232,201,214,90,72,27,174,23,160,150,185,64,49,49,66,195,214,164,19,75,86,165,100,125,168,115,57,128,172,185,125,49,145,110,199,164,204,99,177,76,202,251,68,94,100,250,147,50,156,
157,144,78,199,156,42,47,43,20,114,65,17,25,153,117,141,130,224,194,233,203,139,229,181,241,108,22,3,48,143,83,219,129,82,50,224,201,68,243,106,143,22,242,242,124,205,153,173,15,247,80,134,179,75,34,110,63,58,51,86,147,13,133,117,
111,134,234,172,157,188,24,254,198,147,159,202,0,21,119,255,56,51,156,87,127,204,124,210,87,78,10,250,162,128,26,249,152,64,208,47,58,32,169,61,202,0,135,129,217,169,199,80,144,30,213,190,249,196,95,13,29,98,132,177,158,43,163,237,
178,19,0,208,190,29,71,116,111,236,242,14,122,51,85,234,163,112,107,222,120,3,163,102,93,71,115,231,143,15,204,61,218,202,121,62,178,243,121,206,227,170,251,48,198,137,224,70,105,192,242,17,184,15,64,65,138,109,23,210,166,158,51,230,
166,3,162,252,98,23,202,116,29,81,165,233,157,144,191,157,221,30,195,203,38,111,208,1,108,255,248,58,252,62,227,63,117,86,203,114,227,56,12,188,251,43,184,119,87,106,231,61,227,28,82,180,4,137,88,83,36,139,164,172,210,254,255,135,
108,3,164,236,100,166,246,146,88,124,0,13,160,27,32,15,100,226,100,170,219,205,66,165,80,152,41,23,83,156,245,222,132,104,150,152,201,92,201,56,178,121,124,57,125,50,91,36,83,35,206,99,217,199,56,238,102,224,186,255,101,184,26,46,
70,110,77,43,254,192,164,103,194,66,24,77,142,215,43,229,253,85,47,165,76,187,25,41,217,92,169,58,184,168,175,167,207,186,19,34,23,197,98,205,230,56,157,245,238,135,13,249,200,182,86,207,97,62,190,55,71,228,75,59,220,151,82,182,
161,200,17,23,115,161,143,123,255,172,75,146,173,193,217,204,177,150,151,211,23,93,215,163,139,13,64,61,41,176,53,153,107,196,127,13,52,243,236,170,41,91,204,227,3,213,236,185,86,202,98,172,36,100,231,114,236,32,97,146,9,179,172,190,
114,93,71,133,94,188,229,208,144,88,51,103,178,213,132,117,65,90,100,115,176,121,176,64,250,250,209,68,136,129,12,61,176,115,54,67,204,73,207,225,115,55,165,194,130,39,64,141,225,227,129,203,233,43,138,54,216,245,153,183,15,104,90,226,
80,218,49,46,229,177,64,222,79,246,30,87,44,27,164,199,199,122,110,87,185,212,12,110,200,193,141,235,224,134,108,167,90,100,19,97,20,92,211,74,218,202,49,20,44,230,184,206,14,140,201,79,31,45,242,201,46,172,172,248,112,230,105,241,
229,244,13,176,93,244,227,217,176,177,139,177,51,178,86,170,160,160,179,41,150,123,65,188,20,2,104,92,44,181,103,141,97,8,188,27,185,12,241,14,179,66,232,114,227,92,203,145,159,29,254,7,58,191,63,93,28,109,141,98,15,240,59,126,
223,104,12,136,247,201,192,27,170,172,169,82,171,206,46,244,114,250,254,222,16,202,87,141,189,198,133,131,149,146,76,236,149,67,173,48,221,233,2,195,250,105,238,236,251,90,131,65,45,68,99,133,55,179,253,23,238,74,141,195,237,229,244,163,
121,169,93,145,67,92,84,126,201,150,35,255,178,172,116,208,47,72,242,246,244,219,111,77,30,63,167,28,151,119,96,138,221,207,38,112,160,59,57,33,27,248,9,52,8,131,46,82,182,6,236,74,75,132,38,80,166,55,17,90,24,14,139,12,
204,116,19,56,83,132,144,209,49,240,95,173,191,157,126,26,104,27,191,227,138,251,34,17,65,22,76,138,105,245,113,21,90,119,228,240,102,10,56,105,43,34,95,34,132,164,2,103,148,239,8,206,217,86,128,205,170,19,176,70,4,116,141,43,
186,13,216,9,160,69,90,194,34,237,68,237,201,225,66,182,197,168,244,18,184,178,115,196,47,219,111,167,95,6,156,229,152,216,234,73,154,247,4,3,34,60,185,36,124,15,115,117,231,35,251,98,128,195,196,129,43,189,154,4,247,178,225,215,
43,47,237,150,16,195,145,79,64,137,46,249,183,217,169,199,7,135,144,119,102,104,202,110,146,243,162,82,11,8,32,160,144,131,77,149,239,232,160,23,117,188,35,64,105,78,236,71,32,64,109,75,108,246,71,139,123,128,130,60,50,13,210,88,
149,50,224,66,210,150,217,72,160,192,169,150,71,47,218,27,51,33,229,86,33,241,225,98,128,198,149,166,11,29,61,9,247,101,175,117,38,44,55,175,87,205,55,156,162,93,66,136,136,236,83,43,172,2,19,42,84,25,14,99,94,195,141,194,
165,237,61,150,29,143,231,63,142,43,111,142,252,254,222,164,40,208,178,195,203,231,30,144,244,184,28,181,147,251,241,152,74,176,236,249,38,26,3,97,16,110,145,22,210,250,194,196,25,23,56,233,38,178,192,83,75,194,85,121,123,147,104,91,
231,84,67,160,126,64,79,16,58,135,62,210,22,48,203,61,208,8,233,128,230,203,163,41,9,162,68,49,33,117,28,122,111,28,145,223,118,1,44,70,206,54,72,84,83,129,17,1,3,229,152,174,94,85,119,68,32,146,223,88,186,113,2,136,
181,249,231,208,82,128,22,121,57,226,57,20,55,146,116,102,181,116,181,74,178,175,200,187,221,154,227,174,143,46,66,168,138,102,232,92,180,201,211,254,71,34,47,102,142,157,126,94,40,169,100,65,229,199,158,3,81,244,185,181,171,126,173,79,
193,225,118,99,31,224,251,91,159,82,13,219,3,234,3,36,81,155,246,109,100,246,222,181,246,46,23,167,233,252,108,105,100,251,50,38,174,214,181,170,100,64,168,140,203,203,229,104,155,59,6,205,132,143,176,155,174,243,231,161,243,255,31,242,
113,88,139,140,150,79,223,27,23,157,8,66,167,97,242,162,202,246,242,201,96,120,128,72,208,91,238,212,165,132,52,235,144,33,123,63,42,250,116,137,161,31,89,6,95,31,109,104,177,96,142,72,28,174,126,168,213,33,199,45,136,238,51,253,
134,230,152,44,187,234,95,164,117,28,104,2,156,51,250,187,139,41,105,39,196,107,104,112,56,185,164,131,117,104,5,51,149,227,107,64,77,209,32,80,200,43,82,44,125,186,5,176,162,129,100,60,157,154,56,246,54,6,90,19,234,237,1,47,
134,228,49,20,219,107,163,154,91,0,98,177,160,29,13,87,0,29,225,252,236,115,143,18,118,68,135,94,159,46,103,19,117,50,106,3,42,101,207,108,47,109,130,70,52,151,67,174,163,188,43,14,168,35,162,191,124,144,17,142,13,86,166,4,
18,117,204,45,145,97,208,180,52,164,242,14,197,4,129,156,4,89,11,103,1,174,95,239,223,74,82,167,231,195,16,42,201,43,98,127,213,223,91,235,99,5,137,101,161,168,52,72,229,173,140,24,188,221,58,191,87,126,74,185,115,214,219,212,
50,14,28,96,67,123,89,16,102,164,72,77,241,98,6,45,216,110,111,217,230,13,58,105,47,8,157,211,8,108,136,161,114,88,97,113,127,59,253,7
};
const unsigned kTextLen = 3304;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV NAHUM becomes the app's name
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

USER_APP("KJV NAHUM", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
