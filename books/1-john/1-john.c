// 1 John, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[5087] = {
75,74,86,66,2,1,5,0,4,0,0,16,223,50,0,0,223,19,0,0,105,0,0,0,49,32,74,79,72,78,0,0,0,0,0,0,0,0,0,0,0,0,5,0,0,0,0,0,0,0,218,4,0,0,10,0,219,19,0,0,39,0,24,31,
0,0,63,0,147,40,0,0,84,0,223,50,0,0,105,0,0,0,168,0,76,1,251,1,60,2,190,2,32,3,188,3,15,4,133,4,0,0,155,0,7,1,78,1,181,1,34,2,118,2,39,3,185,3,20,4,120,4,18,5,112,5,79,6,
46,7,176,7,68,8,173,8,86,9,35,10,104,10,223,10,85,11,197,11,139,12,211,12,28,13,17,14,157,14,0,0,167,0,88,1,170,1,10,2,92,2,188,2,42,3,220,3,89,4,254,4,92,5,247,5,42,6,174,6,28,7,158,7,
60,8,153,8,241,8,72,9,149,9,24,10,165,10,0,0,139,0,254,0,214,1,84,2,172,2,64,3,179,3,234,3,122,4,240,4,51,5,165,5,3,6,99,6,192,6,75,7,204,7,84,8,127,8,35,9,0,0,145,0,242,0,87,1,
208,1,43,2,220,2,81,3,203,3,81,4,3,5,99,5,185,5,112,6,227,6,84,7,35,8,101,8,241,8,61,9,22,10,54,1,0,0,209,6,0,0,215,12,0,0,127,18,0,0,223,19,0,0,173,87,219,142,219,56,12,125,207,87,
232,109,119,1,35,104,166,237,180,205,60,44,20,155,142,213,145,165,192,146,39,240,255,255,200,30,82,146,47,137,7,139,5,22,24,100,108,93,14,201,67,242,72,62,169,216,233,168,238,157,169,59,117,215,65,181,131,239,49,70,234,66,87,227,
156,113,215,170,204,146,234,244,7,126,72,15,205,227,96,32,114,234,110,98,167,252,56,40,154,40,60,174,176,222,191,83,163,198,155,119,149,210,174,145,133,29,30,66,134,197,163,37,0,251,86,236,223,253,208,240,179,53,45,189,29,94,212,159,
173,31,100,130,7,196,213,94,59,60,134,200,155,24,112,227,139,137,105,240,2,111,217,49,71,33,164,145,208,209,93,141,46,122,53,249,49,133,79,145,6,167,173,64,87,43,50,36,32,182,217,106,252,14,217,204,198,116,66,26,195,219,95,135,
175,27,46,215,206,240,54,161,77,53,84,91,61,16,79,23,23,170,180,109,34,165,109,240,128,158,210,206,150,172,245,247,208,153,91,242,99,12,103,1,138,195,104,39,97,111,181,194,124,230,44,15,118,152,13,222,169,223,20,198,160,234,110,48,
33,30,15,223,18,90,71,129,240,139,68,3,98,48,113,215,55,182,246,219,79,226,220,5,22,70,107,143,135,239,188,45,48,130,83,233,191,234,193,178,190,210,94,197,112,46,59,211,39,183,10,13,15,118,174,190,97,36,107,174,93,78,159,113,
188,137,7,157,87,141,30,222,57,143,10,75,53,123,240,170,76,203,86,2,220,74,220,211,62,119,179,225,187,182,239,12,90,160,42,222,98,13,101,183,60,204,68,137,4,44,199,238,124,248,161,46,99,204,86,202,222,84,132,201,69,20,47,177,
119,219,225,29,55,188,163,228,138,134,133,57,61,210,104,232,12,97,103,157,158,57,103,181,37,237,2,73,254,83,115,34,114,21,140,59,30,126,126,22,61,168,194,2,113,3,68,147,193,16,18,24,200,126,80,88,236,74,132,137,217,200,254,143,
225,120,248,149,33,107,239,90,38,154,243,14,40,236,74,97,182,26,33,32,251,2,242,123,132,159,200,31,26,243,202,54,198,245,122,177,226,139,251,27,231,71,55,48,77,228,199,192,41,56,30,78,95,62,143,36,50,158,227,22,199,88,175,223,
73,234,65,131,105,157,57,100,166,68,44,182,161,156,84,63,97,85,140,22,225,116,198,54,3,185,106,175,220,205,78,39,194,38,99,29,83,13,182,248,199,181,239,102,90,197,57,188,235,230,195,215,58,210,115,243,109,146,201,19,115,204,103,136,
89,18,132,210,53,183,193,223,76,52,58,26,36,156,101,174,208,152,26,158,131,202,163,96,216,217,169,146,162,20,181,40,162,200,171,103,229,236,188,21,253,180,205,17,162,148,108,13,116,153,164,32,188,122,119,254,62,211,44,47,210,30,41,5,
239,68,55,161,180,246,61,34,110,122,114,49,176,88,112,197,240,158,192,37,128,213,171,157,108,129,247,113,149,178,179,143,219,43,14,116,157,178,189,242,3,18,75,10,71,134,0,16,90,65,44,249,173,138,24,124,208,96,160,128,153,60,235,185,
188,91,209,142,27,13,45,213,80,229,115,137,88,156,188,211,28,46,139,78,49,246,186,141,137,223,244,197,52,108,51,91,242,35,114,198,79,232,157,54,17,142,63,20,11,75,65,165,232,131,181,93,36,128,7,8,116,67,47,6,0,72,173,153,
92,96,104,71,135,35,103,197,200,170,226,36,147,78,121,219,108,22,36,1,157,184,210,154,157,51,249,40,175,143,155,50,35,210,12,43,128,89,129,119,112,32,34,250,170,185,170,245,147,147,197,255,197,217,4,42,221,35,198,134,177,176,89,196,
26,203,206,128,175,245,40,109,70,139,102,99,253,77,135,184,41,128,44,152,138,147,4,149,116,96,142,53,232,41,45,79,2,43,53,141,190,203,229,113,25,178,166,166,133,179,77,73,16,220,55,150,77,136,208,20,108,46,155,237,238,117,242,31,
76,241,52,165,90,133,140,251,186,214,129,91,21,85,23,226,216,95,172,240,145,171,234,116,146,156,22,59,207,94,62,56,185,156,75,217,246,118,130,11,184,244,21,232,23,0,96,95,61,113,23,46,76,195,212,28,54,94,58,197,94,53,148,228,
145,239,99,240,236,101,39,165,79,10,89,32,167,34,66,210,51,89,227,37,193,34,58,12,235,116,79,127,224,152,130,42,3,253,235,14,122,82,195,176,66,205,5,201,97,165,194,17,215,77,216,45,242,103,64,252,128,235,126,227,104,134,68,66,
7,148,111,42,187,187,169,249,182,137,116,29,255,83,208,27,247,22,61,71,120,223,128,35,115,12,22,83,93,253,95,81,126,130,187,31,44,167,35,196,193,243,205,188,244,82,185,44,179,8,174,202,88,80,120,205,191,113,116,56,125,79,66,90,
174,63,114,122,84,144,132,84,113,210,175,233,208,148,72,178,140,206,43,143,235,67,82,128,86,32,107,149,94,40,125,148,254,211,171,212,21,95,16,10,89,107,11,25,134,175,28,5,198,82,232,22,10,214,83,233,251,163,204,220,6,16,82,62,
37,170,98,119,227,76,210,97,19,86,31,31,124,120,158,126,172,25,134,218,66,193,228,46,166,239,122,122,48,45,26,225,219,243,166,251,27,110,211,76,54,2,123,200,16,199,11,137,226,234,250,249,92,147,102,22,116,171,25,223,244,148,238,3,
56,113,182,186,158,82,2,153,203,215,141,208,49,139,156,231,124,70,177,190,114,202,146,142,245,156,168,101,121,120,131,176,204,247,131,229,114,176,99,31,142,254,226,17,94,137,3,194,35,82,41,232,49,36,2,243,212,64,133,97,124,23,73,148,
166,77,115,124,154,93,248,139,72,230,170,188,193,143,182,145,251,189,31,47,49,5,134,11,104,52,110,164,102,249,246,89,25,72,182,243,117,77,198,122,57,71,46,28,92,67,243,231,217,106,193,236,149,78,121,224,43,226,203,23,1,157,150,251,
220,232,234,116,9,43,109,138,171,212,196,29,50,183,145,240,147,138,148,219,1,32,167,210,192,34,209,15,77,188,110,92,217,186,249,190,72,172,61,46,49,243,169,163,249,104,228,207,147,85,105,202,70,152,125,225,107,210,114,177,218,150,29,57,
147,10,15,47,233,38,154,83,153,82,254,119,62,84,181,251,7,141,87,219,142,219,56,12,125,207,87,232,109,95,130,160,153,206,244,146,62,20,74,204,216,218,216,146,33,217,99,228,255,127,164,135,164,100,43,153,182,187,192,96,16,91,20,69,
30,30,30,209,147,187,116,209,165,105,111,166,206,78,166,33,239,104,234,240,64,230,106,241,63,26,235,27,121,76,193,31,118,47,159,205,210,133,20,232,29,43,181,49,86,247,250,195,14,100,224,170,51,62,76,149,159,147,193,79,57,195,94,110,
62,44,61,53,109,181,89,183,212,199,246,41,224,188,87,211,211,164,251,248,53,93,67,36,99,207,174,33,227,188,185,135,121,143,128,144,131,185,243,169,239,248,71,54,54,230,26,195,32,222,206,212,58,239,157,111,15,198,93,213,207,255,179,55,
169,179,125,111,34,13,22,7,149,179,176,139,3,203,139,151,224,39,231,103,9,101,5,129,241,202,207,154,10,178,120,203,40,186,100,240,199,75,35,14,116,41,35,210,101,196,242,203,198,204,105,111,0,177,55,52,81,244,182,55,189,187,18,252,
124,225,189,178,11,17,38,77,192,153,37,186,105,130,241,236,167,192,97,114,92,23,236,227,44,96,63,232,33,240,59,95,136,215,225,232,171,57,207,90,29,235,131,227,44,218,39,92,34,93,200,189,35,150,112,53,157,27,20,115,196,88,144,224,
132,96,235,9,38,90,105,46,173,191,155,193,34,121,178,236,42,204,39,57,199,166,141,26,219,121,98,196,46,57,100,156,194,136,106,98,25,68,236,138,243,212,173,79,62,0,7,210,71,65,7,126,221,148,153,99,231,182,155,214,34,105,125,86,
158,32,1,36,253,77,118,130,123,123,248,153,166,158,204,165,115,125,19,137,171,86,153,254,144,100,152,88,56,163,91,157,141,35,168,130,183,132,20,239,10,18,128,190,98,31,208,222,103,223,19,24,132,184,58,164,218,224,167,208,85,224,67,156,
72,225,130,2,131,139,187,151,239,76,71,4,202,173,176,146,0,6,209,33,13,10,76,128,135,85,110,184,187,9,62,51,166,9,12,220,106,236,41,9,179,206,33,250,92,176,195,238,136,243,187,208,55,156,8,182,160,46,30,125,133,213,62,188,
83,221,106,2,224,153,210,20,22,230,222,136,110,228,243,181,89,56,253,48,247,156,140,185,0,7,90,213,32,177,175,54,52,167,170,51,121,105,9,17,230,28,58,199,56,115,221,0,230,153,46,118,6,117,81,176,155,167,69,64,193,2,160,192,
18,71,132,56,57,91,11,47,11,61,159,145,57,192,137,103,101,185,67,22,180,36,154,222,82,234,116,38,37,221,82,193,247,151,90,150,77,160,196,141,180,250,200,100,91,73,148,11,152,180,66,135,221,231,66,192,152,201,46,213,83,249,66,13,
186,48,22,34,153,113,142,238,42,26,137,167,68,253,117,191,18,87,203,13,3,244,245,107,37,170,96,200,192,237,140,61,137,101,36,90,159,218,136,250,242,27,209,30,134,166,183,203,73,226,100,155,44,41,155,169,11,194,130,108,120,216,189,149,
110,125,96,219,130,40,16,63,148,37,77,92,85,120,182,128,192,46,96,119,152,197,117,250,81,228,140,179,209,22,196,235,195,238,75,21,113,165,12,108,133,117,79,90,164,83,101,85,94,175,87,3,128,149,13,40,59,57,225,33,71,151,123,245,
235,199,14,229,123,0,199,51,226,141,106,147,10,76,247,247,150,168,26,234,17,250,117,225,176,251,182,58,121,66,223,165,130,99,67,239,174,87,106,172,143,107,78,191,187,109,212,82,75,60,134,180,50,58,19,250,9,253,253,90,149,129,195,130,
255,52,197,112,47,253,116,123,140,227,176,251,94,33,91,245,61,59,94,59,68,115,225,32,53,110,14,38,177,92,235,157,182,149,236,36,69,238,184,191,189,84,198,249,173,95,21,172,234,0,8,203,39,189,224,50,239,74,137,74,0,220,193,37,
179,253,58,62,212,86,107,34,53,65,180,126,124,254,135,26,242,203,162,3,133,44,165,98,44,29,121,31,7,116,142,65,239,220,227,113,43,65,14,116,128,59,219,230,125,247,63,95,253,31,164,79,4,147,181,23,151,87,246,254,34,39,162,134,
23,203,104,33,13,169,104,40,51,134,187,220,248,238,244,249,98,72,189,72,222,22,159,188,93,86,221,212,117,81,154,159,27,244,76,63,116,132,18,96,129,173,97,208,212,99,229,236,159,7,50,31,63,3,253,248,78,189,234,238,112,135,25,16,
146,30,114,215,74,161,17,103,30,7,142,175,15,106,201,15,114,189,141,54,241,52,34,8,53,196,141,43,35,6,15,35,27,65,96,188,94,40,229,164,195,127,148,167,214,12,113,140,24,222,42,46,112,104,34,154,219,14,252,180,102,152,99,3,
24,226,233,163,160,177,52,228,85,213,152,122,116,146,243,120,230,40,179,192,241,139,97,236,207,119,51,82,84,49,201,151,142,214,58,147,173,106,130,222,58,238,45,17,168,164,78,153,95,115,210,88,176,59,200,4,194,248,64,64,197,146,85,180,
135,239,180,234,198,10,208,238,168,35,152,228,92,221,30,82,26,20,180,13,229,210,67,203,62,65,33,181,225,193,43,27,116,179,42,214,60,170,25,46,222,94,168,8,5,224,18,242,117,32,53,20,181,237,128,88,3,139,190,76,223,85,198,25,
159,159,187,227,55,38,206,111,53,88,47,116,221,229,132,156,85,87,178,46,4,223,206,244,67,178,147,242,130,65,101,38,230,113,14,169,127,207,130,35,5,120,102,30,203,71,214,136,106,252,203,247,118,74,51,47,207,81,154,119,74,213,136,133,
73,226,147,224,12,146,175,6,60,161,53,52,232,64,35,9,2,218,8,198,17,215,195,250,205,82,143,41,83,203,54,139,194,237,113,155,80,254,224,91,91,109,146,25,195,42,151,182,209,16,136,44,44,52,162,157,47,47,185,243,237,148,185,206,
41,167,155,204,34,121,230,206,19,220,67,139,221,136,198,50,65,66,92,155,129,252,148,231,228,134,71,130,176,125,21,232,36,14,80,198,158,108,90,89,15,241,103,145,144,111,184,250,107,228,201,233,111,230,62,12,221,162,127,82,19,207,67,188,
4,152,228,58,251,151,18,242,47,31,145,236,248,89,45,247,249,206,109,25,153,249,225,48,249,192,203,151,143,28,203,105,22,186,215,153,110,140,117,121,104,200,187,114,67,255,145,80,29,213,90,195,44,56,235,173,154,70,135,207,166,252,209,83,
62,192,90,199,35,130,168,232,86,243,2,0,179,94,167,62,221,187,215,111,168,88,251,75,172,233,210,9,248,119,47,92,150,33,185,20,115,224,143,164,43,38,57,249,8,28,97,158,196,174,101,200,130,52,205,20,54,153,230,1,57,39,38,89,
221,169,14,191,56,175,227,42,147,140,191,230,169,81,158,235,58,25,69,151,209,251,5,141,87,91,142,219,58,12,253,207,42,180,0,35,232,76,223,201,71,161,196,116,172,214,145,6,146,60,70,246,191,145,30,82,207,100,114,139,11,12,6,177,
44,146,135,135,79,171,56,147,154,22,10,179,50,65,185,73,93,220,120,216,125,86,218,142,138,222,201,223,84,120,51,222,68,21,103,29,213,217,217,137,66,160,56,43,235,242,217,111,10,107,80,231,217,155,16,89,199,217,93,73,25,171,238,20,
243,237,172,92,84,199,25,135,248,19,13,217,2,222,107,27,77,210,52,168,109,38,79,56,187,145,154,245,59,254,145,246,99,18,192,229,48,187,117,25,197,216,177,128,181,48,179,41,189,120,210,227,141,181,227,94,6,178,57,191,140,251,221,23,
214,166,61,101,44,131,90,76,140,11,1,189,89,70,79,118,16,85,98,206,193,121,113,5,226,215,131,58,209,89,175,129,212,5,202,35,121,214,62,83,70,19,216,202,205,173,3,63,219,135,243,206,250,87,126,184,21,251,245,197,129,127,122,154,
28,206,195,27,233,63,233,90,127,101,200,164,229,71,225,130,131,192,216,246,187,111,106,235,189,58,84,4,127,192,7,95,195,97,21,89,195,177,71,216,2,83,111,240,209,26,246,138,65,157,110,162,132,13,176,245,22,169,232,215,56,55,88,237,
5,121,239,252,126,247,29,140,45,224,144,57,38,214,167,248,73,57,11,164,48,0,221,7,5,143,211,105,205,188,99,151,119,124,85,80,242,149,40,89,116,114,222,214,208,241,205,206,193,253,238,71,245,43,75,176,35,229,6,255,22,3,108,148,
189,53,9,209,126,247,51,69,9,207,155,14,234,170,173,65,138,71,74,126,37,208,137,159,232,54,206,192,53,12,53,27,196,26,191,11,100,163,98,29,206,46,55,188,190,184,24,145,143,193,89,104,143,174,143,164,200,128,207,171,185,204,128,106,
222,89,141,119,235,101,134,2,68,243,229,147,48,15,80,25,226,208,106,109,75,136,198,196,192,105,205,199,115,57,102,108,204,75,133,195,0,96,254,148,194,247,230,221,155,137,70,71,131,99,38,194,173,94,5,99,3,172,190,180,128,153,228,111,
112,157,86,88,102,136,17,229,133,243,232,62,132,19,42,94,1,148,9,68,1,129,241,64,32,128,245,0,160,182,55,21,205,149,246,172,123,163,15,194,131,92,28,55,90,22,9,181,173,158,204,153,4,38,227,141,252,68,103,14,141,92,128,197,
207,31,147,52,177,36,170,248,26,40,205,138,168,168,45,193,155,41,1,189,24,110,29,171,228,160,112,38,185,12,237,95,68,112,203,253,71,252,225,131,17,254,35,67,204,116,75,230,164,209,105,118,35,241,46,245,112,199,123,208,239,134,169,238,
75,26,250,191,162,199,185,224,56,221,209,207,52,0,231,254,218,55,86,105,146,73,97,201,252,71,174,30,124,148,98,120,249,118,7,158,249,73,232,17,101,67,239,125,122,215,36,22,54,128,154,139,191,43,145,99,209,45,23,123,195,34,222,31,
212,194,20,113,155,19,250,123,151,208,76,131,136,93,245,72,37,162,93,81,232,91,2,124,114,203,104,153,138,220,66,71,45,29,241,247,58,94,174,32,185,53,100,45,141,216,32,174,200,75,110,130,27,181,130,206,68,255,72,29,54,245,59,53,
161,207,21,244,71,41,162,12,35,1,59,107,84,63,220,113,120,193,87,155,41,17,204,36,121,70,177,175,172,76,185,119,230,142,218,59,87,76,1,199,207,154,251,18,178,46,17,39,227,67,172,229,182,223,189,126,226,74,209,82,77,65,223,80,
147,73,174,18,12,163,108,143,189,60,249,92,67,194,3,132,22,163,115,119,125,210,16,59,9,78,191,107,45,3,206,111,232,64,29,157,211,16,43,6,239,175,177,14,190,250,107,247,250,210,70,57,38,37,160,142,87,233,59,28,63,56,58,121,
22,99,71,75,147,130,162,2,133,245,102,38,26,30,238,45,160,169,43,139,156,173,50,234,30,75,162,173,28,221,92,56,252,99,130,0,75,122,70,127,190,63,77,77,45,143,196,218,189,165,31,32,129,95,213,233,150,19,42,85,210,93,51,206,
88,210,2,81,107,20,219,139,173,55,218,188,34,122,83,15,124,33,218,159,37,88,109,39,186,155,59,173,56,158,74,31,106,155,236,79,165,18,100,230,121,240,231,56,165,190,136,145,13,186,50,183,247,196,213,133,39,173,21,101,53,185,95,214,
72,189,155,51,146,63,119,190,103,34,67,218,196,184,206,39,109,226,204,107,15,199,189,91,152,158,139,113,33,150,27,255,10,123,235,132,191,176,249,20,108,69,242,172,177,178,33,92,155,108,105,210,240,22,231,10,170,126,87,61,10,63,245,42,
15,238,4,226,163,244,94,126,154,88,33,116,43,241,41,87,254,102,34,247,171,126,55,168,23,89,140,247,37,94,139,82,164,185,27,113,136,48,249,137,154,34,229,233,236,124,106,157,132,50,178,67,55,93,134,194,86,183,14,206,14,235,198,5,
229,18,75,168,40,20,173,178,17,90,226,197,40,191,250,15,163,25,58,91,197,35,175,117,13,123,183,121,50,39,237,81,136,121,98,244,194,255,161,73,44,255,204,243,30,110,145,201,165,82,172,33,134,215,226,96,119,150,7,79,222,179,15,31,
42,227,225,234,54,227,131,161,54,167,52,151,13,154,104,153,229,206,230,141,234,49,177,156,125,200,166,172,161,51,145,6,88,160,101,58,60,81,144,55,202,36,38,13,95,58,137,116,223,99,223,219,239,69,216,64,142,114,29,188,23,157,170,189,
33,126,249,80,120,73,102,120,152,214,105,119,145,153,173,8,124,89,189,0,192,68,67,147,231,199,252,45,210,244,191,86,135,170,215,204,132,60,176,192,253,204,175,141,255,25,99,124,206,34,178,142,149,84,48,246,18,210,32,48,106,67,26,113,
59,93,121,17,198,103,210,29,145,37,14,150,235,54,239,71,205,194,49,221,189,165,197,160,181,222,242,77,248,204,229,118,255,127,153,168,123,94,79,54,239,97,102,36,123,110,27,101,114,198,182,129,54,228,220,214,225,79,218,111,217,105,165,207,
28,38,254,5,103,101,100,152,101,145,209,220,62,192,14,188,250,73,71,153,238,39,74,190,149,22,238,214,168,147,145,225,195,244,17,72,178,215,83,52,188,211,135,182,255,82,48,190,148,193,85,214,65,222,39,0,83,54,10,170,115,247,47,101,
146,65,114,195,48,8,69,247,62,5,7,240,120,154,110,218,166,43,197,194,150,106,89,100,4,142,39,247,191,72,65,118,146,73,178,209,104,4,60,62,31,73,192,2,28,51,184,122,174,33,246,1,34,67,38,129,37,11,129,71,39,161,133,128,
192,193,165,4,142,167,22,92,246,143,151,49,94,16,66,156,33,197,1,97,160,2,18,112,214,195,73,101,62,163,58,139,22,180,30,91,203,71,232,8,17,60,213,124,118,215,13,112,239,114,46,250,100,240,40,93,115,248,2,123,91,114,137,99,
16,164,133,51,50,27,83,137,199,42,239,165,203,139,136,230,240,13,43,194,148,105,221,250,172,129,152,240,162,102,104,201,137,74,6,26,96,36,111,197,25,37,24,224,23,78,75,85,84,43,44,15,71,18,193,123,238,132,120,182,92,53,131,49,
13,237,46,196,240,177,159,208,3,101,45,166,165,15,123,150,81,85,203,79,77,124,214,131,224,84,255,6,190,129,208,100,38,61,169,36,175,118,27,197,150,86,225,230,64,215,124,126,188,179,172,144,233,174,82,133,247,52,227,190,69,117,163,110,
80,23,161,94,217,58,60,22,22,141,197,60,182,119,49,179,186,95,137,166,250,54,191,148,101,199,236,114,85,204,123,28,13,94,35,92,101,252,33,107,171,62,148,200,98,191,33,214,197,153,72,203,127,204,139,130,37,187,84,191,149,14,118,208,
139,136,78,223,135,152,124,193,220,86,191,225,74,75,81,183,47,200,48,20,154,33,122,74,220,129,155,49,119,205,63
};
const unsigned kTextLen = 5087;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV 1 JOHN becomes the app's name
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

USER_APP("KJV 1 JOHN", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
