// 1 Thessalonians, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[4613] = {
75,74,86,66,2,1,5,0,3,0,0,16,157,38,0,0,5,18,0,0,89,0,0,0,49,32,84,72,69,83,83,65,76,79,78,73,65,78,83,0,0,0,5,0,0,0,0,0,0,0,47,5,0,0,10,0,63,15,0,0,30,0,124,21,
0,0,43,0,187,29,0,0,61,0,157,38,0,0,89,0,0,0,209,0,35,1,188,1,239,1,160,2,27,3,100,3,31,4,178,4,0,0,84,0,12,1,87,1,228,1,81,2,209,2,26,3,194,3,112,4,230,4,79,5,164,5,156,6,
91,7,228,7,119,8,17,9,111,9,239,9,0,0,92,0,0,1,105,1,234,1,131,2,77,3,177,3,226,3,88,4,209,4,40,5,162,5,0,0,184,0,247,0,89,1,181,1,2,2,161,2,227,2,75,3,200,3,81,4,198,4,39,5,
182,5,43,6,200,6,109,7,12,8,0,0,85,0,177,0,71,1,158,1,9,2,84,2,177,2,53,3,145,3,231,3,60,4,178,4,21,5,151,5,22,6,43,6,68,6,159,6,185,6,214,6,9,7,49,7,215,7,16,8,42,8,87,8,
169,8,18,1,0,0,249,7,0,0,206,14,0,0,5,18,0,0,125,87,219,150,163,54,16,124,247,87,232,3,156,57,241,222,146,216,15,57,50,52,70,99,33,113,36,48,225,255,127,36,85,45,129,61,179,155,60,236,172,1,209,151,234,234,
234,230,100,70,59,251,163,177,161,53,217,249,135,13,115,46,87,147,27,226,212,11,47,231,48,69,131,223,166,233,231,212,244,38,118,122,133,127,57,91,31,131,179,33,155,165,119,120,228,178,113,193,220,98,171,39,58,139,191,73,205,225,46,239,
248,152,90,243,46,121,206,48,150,92,158,206,230,150,108,35,230,42,197,205,26,231,226,127,20,220,62,154,46,197,65,237,197,57,85,123,53,190,95,89,123,59,124,49,139,152,155,123,48,60,27,238,217,192,38,95,183,126,177,107,54,93,76,116,
129,75,36,61,216,187,11,55,51,72,152,92,12,76,139,143,16,41,125,141,201,174,146,242,229,240,213,36,25,100,184,74,226,225,197,77,125,156,39,211,136,205,188,94,121,118,137,233,206,215,59,139,167,37,60,111,175,124,130,155,62,62,164,166,
100,39,39,1,201,226,110,31,71,217,92,253,148,198,113,131,43,187,91,63,241,184,166,16,94,81,184,28,190,153,123,136,11,130,56,154,107,146,169,79,18,0,35,221,181,199,18,151,120,105,182,212,96,225,237,240,93,1,224,163,91,204,163,120,
211,216,65,76,136,211,14,62,61,47,140,39,6,191,194,48,82,181,62,71,222,30,227,178,129,95,195,235,163,95,205,173,143,140,184,222,30,102,176,192,230,60,39,139,76,47,248,105,86,209,64,193,16,59,1,243,16,68,113,1,236,172,21,108,
138,177,67,44,88,110,5,74,38,219,187,188,29,126,168,221,149,252,208,80,187,232,61,195,200,180,176,81,181,242,145,48,30,77,111,31,172,75,146,70,192,130,194,19,77,104,15,174,235,188,83,88,142,90,77,243,30,215,205,196,51,161,243,225,
15,147,201,122,196,188,214,40,37,100,59,140,94,148,84,96,80,121,10,200,157,60,180,152,3,40,219,178,31,52,44,219,244,214,217,183,195,159,154,148,18,153,25,230,56,135,86,88,202,233,25,220,75,10,90,14,162,255,95,22,63,86,5,174,
211,106,70,207,38,90,11,61,152,84,161,253,111,139,101,230,217,228,49,137,133,129,107,138,182,189,236,153,1,255,32,82,92,226,13,80,194,222,225,105,197,83,128,248,118,248,75,67,71,100,188,35,67,22,255,64,246,185,151,165,224,255,185,166,
232,164,210,38,78,107,219,195,229,199,174,238,193,3,192,57,205,41,176,54,165,55,21,26,215,70,175,192,102,73,218,189,64,195,105,41,181,219,211,44,60,123,57,156,126,47,55,162,89,144,168,198,215,51,65,176,92,237,244,98,31,194,210,246,
122,97,146,117,89,170,15,26,109,129,195,145,168,133,210,114,199,170,92,45,202,8,40,113,20,105,237,167,151,100,11,152,77,28,64,199,211,206,207,2,197,179,243,142,133,227,218,117,97,82,242,19,132,103,246,138,55,2,94,208,17,132,27,15,
31,214,133,51,20,139,229,212,128,108,7,248,246,202,16,189,60,119,157,6,117,21,120,174,58,162,100,204,61,250,161,155,61,120,66,135,98,39,182,253,179,221,240,123,50,99,239,188,27,71,119,220,59,237,26,125,187,233,142,202,244,86,245,93,
0,152,118,85,135,42,60,218,37,218,59,77,68,129,85,45,223,160,139,155,150,200,63,125,76,147,85,165,217,210,195,171,45,91,16,202,16,162,114,99,14,141,23,50,37,231,114,143,131,98,118,94,206,80,50,101,116,126,234,129,118,121,187,5,
128,200,48,31,198,89,81,3,21,242,84,98,122,134,90,43,10,94,195,132,38,116,209,48,96,19,13,91,164,122,96,149,232,8,38,183,170,79,201,161,126,154,5,136,147,166,188,105,100,64,232,58,187,166,210,15,14,226,51,147,72,176,223,121,
59,85,158,179,121,243,71,216,153,154,53,141,143,119,21,250,6,122,60,197,57,51,239,139,102,3,182,34,122,94,159,161,111,21,157,65,163,159,41,247,28,96,16,2,168,239,22,68,153,76,197,244,42,10,46,103,115,82,242,22,25,29,116,82,
64,252,40,149,28,4,115,106,161,87,96,173,70,71,164,236,8,93,163,122,49,170,58,46,255,80,64,54,216,111,168,173,127,81,227,138,42,222,183,38,144,243,120,15,121,163,255,129,25,3,107,192,175,22,236,63,67,228,50,139,164,253,10,202,
170,190,130,146,96,103,43,217,37,0,176,103,177,121,91,156,247,60,143,234,106,220,110,24,81,1,121,149,12,213,165,159,248,248,105,52,233,156,93,20,62,207,142,196,164,64,165,118,213,70,195,167,98,114,206,155,162,225,217,54,212,95,91,88,
135,113,25,220,69,116,44,90,212,159,245,149,114,159,241,6,133,154,7,90,187,62,253,49,45,68,80,196,244,74,168,108,186,137,189,250,186,217,144,70,47,16,80,144,129,102,251,63,141,247,70,177,67,168,86,193,82,198,72,29,121,101,165,201,
241,168,138,138,177,229,128,52,31,188,163,57,234,207,57,92,61,52,2,17,172,116,120,21,162,172,43,68,213,241,231,212,125,29,100,231,195,233,244,58,182,233,0,175,151,38,151,178,134,64,13,187,151,43,205,180,173,163,40,6,217,243,84,230,
212,45,176,141,36,141,203,59,105,142,135,211,151,231,128,85,232,22,235,239,236,169,169,95,43,6,42,228,224,7,222,109,160,10,240,194,120,21,51,218,226,2,215,66,171,21,19,54,13,48,251,90,135,22,93,105,101,148,37,186,14,106,111,85,
69,123,217,226,246,34,214,126,82,122,124,222,31,54,49,84,221,192,9,234,69,187,173,33,175,111,64,228,171,244,188,190,187,171,15,238,227,68,89,148,161,101,92,24,63,249,216,196,73,180,145,102,75,141,231,138,201,174,219,198,254,231,170,33,
239,111,149,218,175,140,254,213,218,244,220,228,139,22,60,179,130,221,247,185,181,98,149,114,184,42,50,81,6,229,121,235,28,13,65,59,118,159,78,222,221,165,236,12,91,155,151,150,108,176,235,76,105,213,220,55,41,209,109,66,95,175,177,188,
203,2,37,60,125,215,74,95,201,146,187,211,74,127,92,241,247,181,223,21,219,99,138,35,132,168,222,87,131,35,50,148,102,86,13,129,216,214,243,107,25,1,101,207,85,120,117,151,66,134,28,103,201,130,179,117,159,27,168,100,167,31,76,244,
234,218,150,205,62,231,231,136,172,95,65,84,73,167,91,32,241,87,7,69,125,209,244,217,234,246,141,147,29,114,48,243,88,3,6,203,114,249,6,57,111,43,85,221,45,200,210,200,225,50,70,93,170,135,205,205,204,25,51,68,170,244,105,147,
233,143,165,85,241,196,154,28,158,203,101,167,195,39,179,85,203,204,226,222,158,36,243,179,227,184,237,29,58,233,80,16,172,161,246,129,82,85,168,135,200,201,123,197,118,106,3,53,68,119,177,125,169,108,164,204,220,27,87,141,34,234,36,221,
159,236,152,164,203,201,83,1,181,24,37,171,93,202,181,252,174,126,110,70,174,71,90,133,27,118,160,139,102,151,237,100,17,155,67,84,101,11,131,245,162,214,186,100,2,39,157,210,248,110,194,251,137,91,187,254,223,36,146,1,84,74,242,30,
93,3,76,254,214,218,50,87,245,185,202,246,185,178,1,161,243,243,87,223,93,156,246,125,41,8,237,28,190,252,190,115,30,22,117,101,162,198,20,161,141,212,154,215,236,235,36,110,234,16,128,249,112,131,238,145,76,0,92,69,159,170,67,166,
56,18,113,95,108,188,116,234,154,58,169,52,129,132,94,176,23,210,13,2,214,74,114,222,179,7,24,4,150,120,42,106,225,49,34,69,228,101,73,216,201,173,37,19,246,124,25,91,146,54,12,158,3,70,83,254,23,125,87,81,114,235,54,12,
252,247,41,120,0,143,167,233,123,237,107,157,143,14,45,81,22,27,137,116,73,202,170,238,127,145,238,2,164,172,116,210,126,100,34,75,36,8,44,22,11,176,156,77,137,198,229,98,111,147,207,163,217,226,114,54,54,244,124,219,197,121,136,169,
240,29,158,67,231,82,240,225,206,159,201,12,214,151,241,122,250,102,202,104,139,9,209,204,54,152,60,198,101,234,205,205,153,57,62,29,30,54,124,118,217,25,59,12,147,239,138,143,33,95,13,108,138,141,236,166,167,203,230,35,196,85,173,172,
88,152,240,247,120,68,31,10,246,99,115,114,75,40,241,114,250,46,219,158,46,249,105,59,155,117,116,129,203,87,124,55,43,60,81,191,241,166,68,56,64,135,111,14,27,220,110,184,186,150,151,97,112,201,148,228,111,203,100,233,208,187,113,79,
24,179,217,248,98,58,59,211,132,121,216,156,21,134,205,137,131,151,211,47,226,64,25,125,198,170,37,187,234,132,7,50,52,12,4,166,24,238,176,141,101,55,103,211,25,159,178,11,133,230,36,196,23,108,103,51,1,112,162,147,35,206,155,157,
13,153,177,154,226,230,71,129,137,209,62,219,143,254,149,17,238,159,236,141,255,128,176,15,230,105,125,184,156,126,53,183,133,25,88,213,161,226,231,8,91,75,214,96,134,20,103,193,131,48,154,165,70,117,75,113,185,143,5,191,205,61,70,0,
237,123,100,54,155,56,28,220,148,149,221,104,147,47,91,229,4,193,4,34,226,159,108,76,110,118,243,45,89,144,131,155,97,207,78,171,221,112,76,239,178,79,164,203,61,57,91,166,141,56,100,231,212,133,44,185,158,114,108,111,113,234,245,244,
67,19,206,188,157,225,162,43,99,114,225,188,231,185,210,17,144,128,92,66,33,130,96,167,73,144,121,81,76,92,237,125,46,201,229,76,148,143,132,253,77,210,40,104,57,51,249,39,78,242,3,99,66,5,96,219,96,145,24,88,101,54,166,152,
250,203,233,119,217,176,50,114,132,31,62,136,171,112,15,190,245,164,82,4,18,189,177,119,36,163,81,251,44,15,244,140,118,254,140,27,83,147,156,16,117,213,23,173,8,76,182,31,40,130,202,86,190,128,181,247,211,219,79,38,120,102,72,98,
177,155,121,36,187,17,77,247,119,231,28,147,69,68,43,183,103,89,89,97,100,164,157,211,124,233,135,135,75,131,235,74,93,62,250,110,52,32,241,100,187,15,26,132,215,47,124,254,56,189,189,9,56,12,105,244,51,74,116,216,185,55,88,166,
231,192,69,224,99,254,116,153,84,27,19,240,70,210,125,226,73,252,10,22,40,231,96,253,114,122,251,185,18,72,97,133,90,124,136,183,132,207,135,14,20,161,74,96,5,249,141,127,240,106,66,150,77,12,172,199,213,98,139,13,241,117,126,123,
7,136,103,114,164,213,48,208,232,99,251,42,164,122,251,198,51,120,48,242,101,240,111,134,99,71,185,67,185,161,92,75,134,183,183,9,37,131,47,82,93,99,156,124,16,6,105,110,0,73,61,231,19,24,69,108,131,155,4,19,37,240,37,50,
170,81,244,150,250,145,65,149,146,1,138,25,150,68,51,179,42,149,106,218,13,130,233,186,170,104,175,42,96,212,238,239,177,233,177,74,235,225,164,179,230,23,24,180,2,69,42,156,167,12,107,97,142,212,32,82,140,156,0,36,171,157,62,154,
210,63,38,73,128,132,136,162,196,178,85,84,173,102,67,252,179,245,225,114,250,89,217,171,202,168,165,129,248,209,0,122,228,162,72,18,238,116,224,75,63,47,232,25,187,146,122,213,189,213,179,136,135,3,196,181,52,2,10,122,240,157,8,245,
121,151,159,170,229,246,134,52,178,232,40,113,48,25,234,194,43,154,133,44,133,165,180,9,133,84,215,218,70,113,155,112,48,242,152,51,147,76,111,208,141,64,120,230,254,243,201,18,250,24,3,124,122,71,31,0,15,119,137,88,144,91,24,103,
119,92,30,62,119,46,176,246,26,27,185,228,14,72,60,244,190,86,158,156,77,11,136,245,10,237,62,182,207,123,68,242,183,200,42,96,213,187,33,217,165,23,207,160,215,228,137,232,93,216,176,184,160,77,92,177,90,90,145,26,217,97,174,160,
34,3,210,143,224,30,137,151,151,110,252,164,188,194,17,50,27,181,18,180,207,40,29,208,155,16,186,131,246,253,144,76,137,22,128,238,226,118,7,91,88,188,228,218,80,66,7,234,4,214,201,89,250,144,188,109,165,115,129,220,142,238,165,234,
234,40,58,3,160,114,236,131,251,163,216,6,6,106,68,120,176,142,81,143,21,111,239,158,152,214,38,38,152,224,16,20,242,3,77,166,80,165,185,143,144,71,196,201,82,172,144,97,141,8,9,104,19,32,156,114,142,120,225,205,138,157,110,215,
168,107,35,245,97,52,225,52,82,172,20,140,178,147,140,217,117,169,10,210,133,98,109,69,179,122,158,176,137,4,249,114,212,40,230,163,149,114,37,2,109,215,246,53,67,176,251,24,188,189,74,20,255,173,1,173,0,118,197,252,84,152,239,20,
239,99,155,206,101,233,165,239,98,92,248,107,241,174,236,147,93,31,181,194,226,26,112,100,246,154,191,250,113,141,233,99,31,170,116,13,26,95,191,247,237,90,235,74,153,119,74,123,59,144,210,42,178,130,98,1,139,164,233,11,6,136,127,174,
250,84,7,182,184,148,207,51,5,247,10,37,217,152,8,55,209,69,34,47,84,112,194,226,171,38,49,131,99,147,23,13,206,223,67,196,12,82,142,88,29,6,86,57,253,133,186,205,147,115,143,131,156,196,148,180,40,95,149,43,153,109,53,43,
167,5,210,250,1,245,123,211,81,20,83,131,36,106,242,238,89,137,173,138,223,163,116,36,178,20,217,211,56,23,84,187,57,170,43,66,104,53,45,174,144,7,186,87,132,144,60,187,201,232,36,73,64,27,198,161,135,241,147,211,236,161,185,54,
137,93,89,251,192,173,233,192,121,159,15,14,161,115,226,81,231,220,76,237,20,35,159,27,216,174,35,121,36,57,9,247,35,209,255,242,53,144,112,238,215,234,92,221,216,6,7,53,128,26,239,216,122,69,166,209,106,137,132,182,67,209,99,128,
46,191,184,251,25,189,206,145,162,95,9,179,39,20,108,82,158,236,139,74,90,230,71,173,199,235,62,85,244,206,202,212,80,251,173,30,141,71,72,156,79,185,96,14,248,177,119,216,255,193,67,247,129,82,157,150,253,242,0,197,238,78,196,183,
121,48,55,245,239,166,184,176,44,0,225,236,220,81,129,245,187,245,73,29,68,186,213,48,14,103,83,226,1,123,60,58,102,190,253,166,51,162,200,100,187,120,29,84,102,95,159,53,211,50,62,176,44,42,90,24,251,41,88,21,141,12,117,192,
93,235,88,15,109,42,0,143,69,8,191,20,193,189,183,255,235,122,86,71,200,54,115,10,224,160,224,39,182,200,125,145,82,142,242,177,100,170,27,26,16,50,202,182,198,175,183,148,209,109,21,19,112,249,140,3,160,129,138,149,29,92,217,222,
53,89,121,233,123,252,3,133,144,117,29,238,235,33,203,35,138,149,89,84,169,36,139,203,208,164,111,45,0,98,59,21,196,208,12,166,254,189,1,179,29,72,13,90,90,214,243,119,129,113,251,116,229,32,55,106,155,239,109,250,80,121,172,161,
179,131,113,132,212,89,130,87,145,210,134,217,87,228,188,47,110,245,58,91,245,95,60,161,254,3,181,137,128,156,247,116,29,63,85,108,175,210,167,171,27,245,117,208,93,208,58,190,105,142,93,100,138,104,212,153,156,220,234,184,171,202,28,156,
130,220,171,160,189,75,172,117,205,106,75,55,254,3,109,84,203,114,227,56,12,188,251,43,112,219,139,202,53,206,60,146,217,156,40,9,18,57,166,8,45,73,217,171,255,255,145,109,128,178,147,218,74,85,202,177,73,0,236,110,52,64,46,141,
212,51,21,233,57,159,79,175,52,73,166,234,121,199,135,171,84,34,243,122,124,134,164,23,148,194,236,235,59,105,222,71,28,42,140,121,75,87,78,228,242,199,247,207,41,231,211,27,245,91,165,200,149,182,210,209,221,139,197,202,100,49,163,219,
187,39,144,142,214,173,214,144,102,146,86,161,207,236,74,93,163,171,150,48,185,80,189,65,136,114,227,6,70,129,187,68,158,227,194,181,179,44,47,171,133,23,23,111,174,6,73,231,211,111,139,155,101,36,192,246,148,164,146,91,87,9,169,242,
8,88,84,133,238,25,55,157,97,197,47,233,171,3,141,103,9,234,119,146,45,227,225,60,210,31,46,200,25,124,14,165,118,167,203,55,35,53,6,110,104,148,165,170,163,92,25,120,50,221,153,238,238,10,76,185,105,218,233,73,241,178,69,48,
9,55,198,131,243,17,169,4,125,88,206,167,203,69,211,51,163,34,211,32,11,254,87,218,1,161,112,188,113,121,166,116,166,2,143,97,2,192,196,248,37,237,152,111,218,149,66,46,22,161,29,74,11,138,190,88,52,94,239,185,48,15,94,43,
118,42,115,245,153,83,167,204,175,73,238,42,227,130,247,3,34,162,235,149,184,91,4,125,177,112,45,97,45,188,1,49,78,30,253,86,109,142,219,17,209,161,88,249,247,211,229,123,179,141,16,151,202,40,108,213,145,188,131,234,236,227,174,5,
180,163,15,23,6,8,33,249,250,87,129,254,87,62,211,97,86,24,110,101,55,240,7,150,67,12,16,251,65,10,27,196,248,95,127,40,245,153,215,221,229,212,158,53,223,42,250,45,229,45,194,124,15,109,149,193,196,220,71,94,66,26,25,76,
202,6,139,28,55,119,118,87,51,234,10,59,112,82,143,160,38,152,198,72,11,195,97,151,159,4,69,91,249,164,141,192,187,35,244,225,91,136,198,203,190,108,9,42,184,180,211,226,210,187,121,141,85,196,73,98,52,213,145,220,84,15,5,110,
21,128,232,69,45,255,63,194,221,67,208,143,231,127,225,193,63,18,160,142,86,92,224,26,28,190,210,154,221,110,174,18,188,53,96,154,48,93,184,120,83,201,217,90,80,189,14,220,108,54,244,46,93,203,223,71,27,0,1,127,70,62,224,25,
12,148,206,15,242,154,241,31,83,32,105,224,156,66,195,135,210,191,233,159,141,211,208,134,76,179,203,26,114,192,30,120,249,70,35,227,71,97,187,90,179,172,158,203,142,76,52,240,229,162,7,192,160,140,12,82,121,199,32,99,64,38,108,128,
47,148,65,10,204,220,23,27,211,41,203,98,153,24,106,118,217,1,146,226,85,201,17,247,253,177,181,154,231,148,5,46,155,149,10,98,171,206,142,250,24,99,28,227,222,246,74,104,210,105,176,234,110,119,15,46,22,80,48,190,205,153,50,238,
230,140,140,153,202,55,108,129,62,186,133,35,151,210,250,173,47,195,101,182,215,166,175,183,8,80,254,104,235,109,66,85,80,244,135,149,6,176,130,137,155,159,109,119,234,56,91,67,70,33,147,245,231,39,159,27,230,182,132,112,243,139,230,204,
216,187,77,83,126,198,181,53,163,91,83,48,124,215,80,52,248,21,148,7,239,242,204,166,69,191,63,103,186,33,49,67,48,218,87,163,174,15,216,205,141,135,159,143,242,86,237,241,6,42,190,217,233,156,93,235,198,151,196,181,146,161,81,243,
192,231,154,248,31
};
const unsigned kTextLen = 4613;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV 1 THESS becomes the app's name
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

USER_APP("KJV 1 THESS", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
