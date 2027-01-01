// Habakkuk, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[3728] = {
75,74,86,66,2,1,3,0,2,0,0,16,128,31,0,0,144,14,0,0,56,0,0,0,72,65,66,65,75,75,85,75,0,0,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,99,9,0,0,17,0,252,20,0,0,37,0,128,31,
0,0,56,0,0,0,49,0,165,0,69,1,221,1,120,2,33,3,129,3,102,4,230,4,132,5,237,5,171,6,141,7,239,7,125,8,11,9,0,0,149,0,13,1,182,1,25,2,4,3,210,3,82,4,18,5,163,5,11,6,103,6,186,6,
74,7,181,7,77,8,18,9,218,9,142,10,71,11,0,0,52,0,217,0,95,1,210,1,30,2,209,2,48,3,231,3,108,4,255,4,136,5,229,5,176,6,87,7,175,7,159,8,140,9,214,9,192,0,0,0,198,7,0,0,144,14,0,0,
117,87,203,146,219,54,16,188,235,43,176,167,92,84,91,89,191,146,104,15,46,136,28,145,176,64,128,1,64,49,252,255,31,73,55,30,20,215,78,170,236,90,145,152,23,102,122,122,134,111,42,141,162,174,75,232,197,169,117,52,221,168,70,125,
213,247,251,114,207,39,115,240,243,40,73,245,166,87,81,228,245,244,73,121,101,125,232,207,106,244,43,126,185,65,197,81,91,171,140,234,194,118,86,218,245,80,244,139,90,141,77,202,249,164,70,209,225,69,201,3,14,32,161,252,146,212,226,146,
167,121,81,254,166,30,198,91,113,157,252,151,110,212,15,121,57,125,70,100,155,234,125,76,229,56,142,178,170,73,148,113,230,239,197,164,234,181,211,75,20,190,134,237,171,140,222,246,106,8,70,30,26,182,191,171,155,15,42,206,222,88,131,136,
41,222,220,42,29,144,0,193,57,149,47,53,8,9,229,32,141,58,169,160,13,44,47,179,138,41,152,155,20,111,222,37,113,201,120,247,122,250,82,20,178,9,38,205,234,85,153,168,162,213,221,93,250,18,221,143,165,31,38,40,224,26,105,84,
14,233,8,106,240,12,43,141,151,28,29,53,87,67,141,34,211,249,105,214,49,42,125,101,202,120,26,204,48,38,241,75,124,63,56,92,3,107,176,155,71,193,58,145,94,210,248,122,250,218,242,176,33,230,137,98,180,130,122,224,143,43,97,5,
25,116,168,33,174,222,245,136,106,210,225,33,214,194,141,221,74,100,134,5,177,56,15,119,165,203,31,227,212,230,151,160,122,189,197,115,5,206,38,69,142,133,187,138,69,234,81,83,22,108,24,149,225,43,84,134,193,248,229,245,244,141,134,207,
192,207,25,214,247,252,50,188,14,104,234,69,187,120,46,201,191,154,148,16,21,3,28,117,76,155,114,154,89,111,78,11,248,16,51,126,167,49,100,103,25,210,65,116,143,44,2,96,165,36,14,183,4,50,102,31,163,32,171,124,217,175,184,39,
240,48,163,80,18,139,59,22,157,23,192,185,9,241,245,244,7,127,109,5,11,18,130,185,218,82,255,158,246,111,139,189,20,201,103,1,42,126,240,170,55,131,3,58,107,136,181,48,53,160,41,138,125,8,236,255,89,133,71,31,16,151,210,54,
250,236,44,174,230,198,123,35,40,87,110,32,126,70,169,98,169,21,69,38,150,255,102,36,116,242,20,99,159,17,226,171,167,253,203,33,156,236,1,33,214,120,226,204,27,28,98,57,255,191,44,160,8,79,193,79,234,166,195,123,201,72,57,185,
89,228,166,100,83,244,96,107,195,176,80,64,32,243,13,176,189,158,254,58,170,100,99,89,23,208,106,93,216,210,120,203,149,168,17,2,17,248,183,155,71,251,175,198,245,123,156,205,224,64,60,151,254,233,244,156,204,131,73,175,90,17,178,175,
167,183,223,127,214,137,157,191,221,148,46,125,117,71,194,158,215,71,165,140,123,70,1,216,106,138,7,183,211,214,116,57,154,66,207,152,62,39,30,236,6,134,96,159,177,235,222,91,87,55,65,52,222,172,250,37,166,234,74,223,65,97,200,206,
219,27,165,90,174,71,48,199,100,200,48,40,233,80,89,145,55,41,40,34,35,120,184,42,239,113,9,97,70,204,52,47,201,228,6,135,58,255,207,126,69,78,114,196,124,28,60,211,240,9,184,169,28,74,140,231,138,50,110,139,220,66,251,92,
185,93,77,27,21,206,140,67,120,23,176,182,3,135,174,45,10,42,247,70,94,247,89,144,77,178,234,10,143,26,90,5,88,57,3,173,51,222,85,238,65,15,171,160,177,234,225,169,40,49,233,171,53,224,246,131,46,210,30,164,43,44,251,246,
185,72,243,10,104,162,121,9,184,160,108,165,113,221,129,245,229,97,108,27,9,46,150,65,98,189,191,227,18,251,200,184,128,62,26,131,242,76,218,108,89,102,239,138,255,140,100,48,145,85,9,157,210,65,60,83,98,45,8,28,21,157,13,158,
221,176,8,13,186,15,36,46,15,48,100,110,3,188,156,114,127,194,34,203,75,175,59,153,151,240,71,249,126,122,251,146,109,79,58,135,195,246,171,40,190,49,45,177,113,89,20,125,110,39,93,16,153,107,225,51,136,107,255,61,200,98,42,44,
22,57,34,92,242,149,224,225,107,1,100,198,30,123,11,197,172,132,132,176,107,168,128,157,205,204,13,193,78,167,76,172,56,55,174,246,168,147,138,224,103,227,29,78,251,160,135,203,199,129,184,97,204,252,240,166,147,157,186,6,171,137,199,111,
63,203,69,221,97,194,82,178,245,218,209,31,214,20,86,176,19,23,63,8,208,229,59,170,95,54,128,235,214,234,199,179,25,3,214,176,240,17,220,146,142,28,55,129,154,212,12,246,201,85,64,52,127,84,116,151,12,237,129,201,52,167,237,231,
80,242,114,50,243,42,92,4,140,91,160,72,36,112,232,103,225,58,166,34,114,222,230,39,0,14,205,12,48,52,216,202,204,22,99,81,88,237,29,122,48,179,182,6,47,131,183,20,193,115,3,3,204,88,224,58,106,35,156,229,68,76,149,40,
242,169,169,23,1,250,73,2,25,152,6,27,0,202,128,41,244,144,158,107,92,99,187,220,240,69,18,160,109,118,162,54,232,206,53,152,84,86,154,135,137,121,232,54,124,114,160,99,108,162,234,37,106,180,174,236,232,35,218,81,243,165,34,158,
115,134,109,64,174,251,188,175,58,197,34,235,178,225,250,124,139,46,208,51,86,52,20,4,161,25,134,114,197,230,83,73,26,60,71,167,109,120,137,190,63,43,129,93,227,114,216,52,146,14,92,69,87,109,138,97,147,158,232,48,169,102,14,173,
137,138,113,24,157,247,151,121,240,83,153,59,93,97,147,115,166,207,232,23,91,23,14,60,89,142,102,86,146,15,212,89,230,220,205,108,130,209,96,58,92,235,194,246,3,100,95,35,182,230,145,161,57,102,32,154,178,158,109,162,243,196,63,239,
225,177,250,1,213,24,2,150,20,38,13,42,24,122,136,17,39,80,213,220,35,22,214,0,197,112,98,114,3,222,193,1,148,101,238,243,125,214,17,131,215,89,29,6,190,166,75,144,149,225,74,139,225,128,157,167,100,142,230,120,130,46,222,233,
178,236,110,40,127,50,17,171,69,95,74,80,26,157,182,234,64,153,50,115,84,136,183,17,165,231,95,36,102,44,45,86,46,88,247,158,131,163,182,24,46,187,179,16,198,90,208,121,179,26,0,41,228,12,250,117,207,129,208,226,242,104,203,208,
13,215,95,101,208,4,184,178,207,139,63,29,23,154,117,160,70,29,11,253,226,121,47,94,254,36,49,241,101,255,126,249,94,90,225,160,107,11,94,241,140,205,232,214,136,17,172,174,58,116,247,203,233,3,81,208,94,104,223,7,75,143,239,40,
18,1,205,212,253,161,182,80,109,44,189,242,210,135,243,135,252,115,56,174,223,55,218,230,50,16,188,87,239,147,1,249,239,203,199,119,236,140,13,46,207,241,153,191,109,36,3,99,59,20,166,68,137,22,156,156,118,169,77,144,82,150,189,151,
160,153,67,120,118,9,228,48,126,126,139,234,138,225,88,55,174,103,227,214,15,167,15,171,117,125,232,246,207,49,188,40,222,57,69,185,104,23,74,53,142,235,224,207,213,234,80,218,188,49,130,3,56,190,203,11,208,178,203,187,122,217,97,112,
215,40,31,57,134,204,201,35,199,129,233,217,125,195,248,81,2,89,236,133,205,71,118,203,11,79,78,64,222,142,16,34,157,189,112,63,124,102,18,132,30,23,203,6,71,126,202,231,36,167,124,246,206,118,236,150,148,241,200,5,50,103,187,100,
243,188,127,162,168,104,28,55,160,6,84,106,147,64,242,166,215,178,24,177,53,180,10,116,88,28,249,141,87,115,184,234,214,161,249,67,70,64,220,135,83,16,227,21,177,127,96,248,188,69,126,250,37,171,215,197,216,140,100,205,145,226,10,144,
15,21,141,73,255,11,117,87,203,182,219,42,12,157,231,43,184,163,78,178,178,122,250,110,50,232,194,182,18,211,96,240,5,28,47,255,255,143,220,45,9,156,180,183,29,157,19,16,32,109,109,109,201,157,119,121,164,50,26,107,122,87,54,211,
109,198,5,247,239,130,255,255,57,188,125,52,29,141,209,15,71,227,178,113,197,132,88,76,188,154,50,146,241,49,13,252,255,24,115,201,88,177,69,150,103,138,179,39,147,71,235,189,241,182,139,75,194,133,178,245,160,180,153,171,75,116,52,54,
12,255,183,94,201,194,0,203,83,38,255,160,108,174,49,233,161,135,13,240,231,199,225,237,147,172,241,73,216,194,105,61,216,17,174,245,158,6,179,58,44,242,246,61,196,21,11,55,106,238,222,224,239,246,234,59,156,200,242,99,181,133,82,54,
125,196,83,178,144,201,158,14,111,159,205,26,201,44,161,68,51,186,73,3,188,185,7,67,53,2,140,64,238,54,74,116,67,114,225,126,84,131,121,41,133,50,35,1,36,99,41,136,77,207,107,200,147,189,243,46,223,55,164,37,220,41,24,235,
115,60,54,248,226,2,147,141,77,124,140,119,19,5,55,151,76,192,185,33,80,206,72,201,23,181,67,248,191,4,13,36,38,18,116,36,210,179,186,85,109,229,13,118,192,147,250,6,59,202,119,228,165,227,16,37,116,26,206,18,125,191,204,175,
48,189,203,38,33,82,56,205,231,119,188,203,146,2,158,22,120,96,90,83,42,78,92,23,111,242,76,171,11,183,167,189,132,178,169,111,0,247,235,158,199,135,139,158,66,47,121,242,212,217,0,75,61,181,39,228,133,47,121,142,206,179,105,71,
22,180,59,154,117,116,253,8,208,6,18,226,24,123,77,214,33,183,29,245,118,201,114,235,68,1,65,116,64,116,208,139,254,244,180,132,139,205,99,251,193,197,160,230,88,96,119,36,69,195,74,242,47,224,114,1,113,124,131,3,156,246,20,175,
174,80,229,222,45,217,7,50,235,38,123,163,103,97,112,238,147,30,229,170,177,48,110,134,229,162,22,209,151,118,78,159,182,166,144,237,113,68,208,113,148,143,191,223,199,87,129,141,107,76,200,117,90,114,115,130,253,59,50,247,216,204,12,203,
212,25,55,68,159,81,67,223,255,64,236,108,165,112,162,22,132,34,181,226,228,165,173,201,13,185,196,192,158,37,151,241,7,114,160,137,18,31,255,121,42,69,97,177,240,72,131,145,12,10,61,111,216,82,138,56,148,118,218,51,154,136,141,67,
52,93,34,134,4,190,240,149,85,49,38,55,100,17,28,87,78,135,15,239,77,183,148,167,246,176,34,5,137,30,239,66,55,104,130,148,156,133,226,154,175,38,18,119,162,153,223,149,92,119,196,220,231,200,145,62,0,60,39,20,156,226,104,59,
123,191,47,119,21,166,20,103,200,162,89,102,225,163,187,185,8,237,27,225,133,137,85,62,28,78,60,112,19,30,25,132,220,32,61,245,163,134,182,66,92,148,139,231,253,64,162,7,244,67,76,37,95,191,7,201,63,54,220,134,44,255,117,75,
243,201,234,22,46,108,181,38,70,45,209,68,83,135,48,38,74,61,234,235,35,240,30,76,47,138,144,226,196,216,216,240,172,34,193,11,169,212,205,41,130,11,102,182,201,134,19,180,207,219,241,36,168,170,98,86,109,208,115,196,124,205,207,139,
20,95,142,21,69,239,27,25,1,41,8,114,58,124,18,59,94,233,68,66,88,192,20,24,21,94,207,139,23,195,23,91,216,197,20,88,133,39,214,141,184,148,118,27,235,206,249,133,46,107,61,61,186,65,44,235,155,113,165,116,58,124,126,201,
47,250,73,104,61,41,23,77,191,186,222,65,188,248,108,31,161,140,106,134,67,202,62,190,236,74,4,190,125,97,207,64,249,38,27,19,36,103,105,80,72,228,103,182,0,237,201,87,147,33,1,45,132,183,132,161,246,146,96,11,152,147,47,79,
200,0,167,135,118,241,251,130,188,117,129,125,128,207,185,183,232,30,120,225,88,189,78,51,149,197,122,248,228,225,231,128,130,234,226,122,214,130,183,27,112,76,191,220,119,58,124,5,41,179,93,229,56,164,4,125,25,240,244,11,202,52,48,89,
236,245,234,93,207,14,237,128,98,55,169,11,47,34,40,170,9,120,113,138,31,45,160,87,231,145,208,111,59,248,82,128,131,203,168,56,155,1,137,189,241,29,138,118,2,201,83,254,81,109,29,104,102,195,13,112,252,221,102,171,52,126,181,64,
19,126,109,139,131,84,66,114,208,121,41,73,189,24,156,201,152,19,52,22,112,117,132,52,69,141,58,91,255,16,236,127,28,190,215,118,188,202,115,210,43,120,190,33,109,171,200,92,223,35,28,78,72,21,187,8,103,118,64,74,114,29,11,47,
177,84,215,218,29,246,66,121,113,174,247,92,30,175,117,193,194,167,145,66,107,222,87,141,111,41,175,121,122,54,183,173,1,93,27,49,23,222,213,199,181,178,124,31,85,80,170,153,49,239,54,181,27,88,222,22,101,142,112,227,17,93,99,186,
119,215,194,109,122,222,75,41,115,43,134,158,65,202,222,222,20,233,37,40,191,35,75,29,243,221,112,185,52,17,198,248,1,101,116,197,86,222,148,103,237,170,91,146,225,148,226,154,53,10,174,167,218,190,106,42,97,178,7,193,51,128,99,103,
101,60,152,129,20,28,249,240,138,227,100,83,207,61,44,197,229,54,62,57,233,152,194,131,187,105,69,29,95,79,192,150,242,216,36,10,127,148,237,204,186,19,207,176,98,202,110,241,100,165,149,222,102,128,157,38,205,59,157,72,107,186,217,234,
105,81,135,75,101,116,116,184,110,184,212,187,35,87,252,80,169,11,31,134,166,96,42,183,117,18,145,20,186,94,72,135,57,27,245,35,234,42,204,27,121,120,195,45,250,84,155,171,48,102,246,247,70,54,30,127,95,162,206,96,230,157,118,160,
196,59,206,114,46,150,135,231,167,39,170,144,15,164,20,131,69,62,107,150,164,57,176,147,172,199,60,70,37,15,166,13,92,2,85,135,32,120,231,74,128,68,63,193,41,246,179,201,119,4,237,30,60,253,138,82,69,198,137,250,68,197,111,50,
58,191,184,185,90,127,255,37,155,168,236,87,40,181,134,143,191,152,192,111,25,66,111,60,20,212,1,253,196,163,239,42,185,213,158,123,52,19,170,26,243,216,179,112,46,188,228,221,156,185,192,181,111,85,14,74,77,156,77,194,76,78,65,26,
17,211,129,13,28,67,205,55,161,33,214,214,230,246,11,153,71,211,6,248,175,85,140,28,132,145,153,159,152,74,181,75,15,86,63,44,224,127,199,19,136,56,201,210,26,39,158,198,80,124,123,58,27,187,132,8,82,98,143,125,116,221,19,136,
139,226,156,101,74,182,158,145,172,168,92,221,141,29,107,159,75,252,45,134,169,54,231,136,175,11,124,142,112,123,172,91,215,4,125,227,177,187,125,121,1,232,124,169,181,36,31,45,149,141,209,243,68,82,15,89,231,159,173,253,234,208,213,114,
221,218,248,7,79,105,232,129,117,88,133,50,245,247,231,124,223,11,221,175,117,220,16,50,183,166,168,109,123,183,196,45,88,24,154,107,96,43,154,219,153,71,233,141,24,95,193,69,9,183,251,223,6,46,217,251,25,183,182,206,83,14,247,170,
237,89,165,39,30,112,247,22,197,6,64,148,13,128,92,184,149,58,158,53,252,101,154,194,46,119,124,16,231,206,131,3,52,242,157,44,252,201,84,190,231,132,210,210,134,38,97,48,24,97,102,111,123,202,167,214,66,250,209,17,154,144,147,206,
199,134,226,1,255,228,200,241,239,50,113,127,62,29,254,3
};
const unsigned kTextLen = 3728;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV HABAKKUK becomes the app's name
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

USER_APP("KJV HABAKKUK", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
