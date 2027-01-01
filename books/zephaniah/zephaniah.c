// Zephaniah, King James Version, for Open UV-5R Mini. Made by tools/mkbooks.py from src/ and the packed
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

const unsigned char kText[3839] = {
75,74,86,66,2,1,3,0,3,0,0,16,185,33,0,0,255,14,0,0,53,0,0,0,90,69,80,72,65,78,73,65,72,0,0,0,0,0,0,0,0,0,3,0,0,0,0,0,0,0,92,11,0,0,18,0,87,21,0,0,33,0,185,33,
0,0,53,0,0,0,182,0,253,0,196,1,135,2,19,3,129,3,23,4,194,4,72,5,2,6,119,6,77,7,15,8,166,8,77,9,167,9,104,10,0,0,74,0,242,0,158,1,34,2,247,2,80,3,49,4,217,4,6,6,142,6,60,7,
114,7,253,7,12,9,0,0,66,0,182,0,42,1,169,1,79,2,14,3,202,3,242,4,121,5,236,5,230,6,92,7,25,8,136,8,47,9,151,9,59,10,183,10,141,11,190,0,0,0,39,7,0,0,10,14,0,0,255,14,0,0,141,87,
201,146,227,54,12,189,251,43,152,211,92,92,93,233,89,147,246,9,150,96,147,49,69,42,36,101,149,230,255,63,36,15,92,36,217,211,157,228,210,213,38,65,172,15,15,208,171,74,154,213,236,67,175,252,37,255,111,229,255,89,155,78,171,142,
6,86,147,75,94,253,228,81,147,51,164,179,72,244,78,164,187,41,106,115,220,159,92,185,39,11,169,135,67,26,40,60,159,105,243,243,150,207,140,203,199,61,45,81,206,255,242,241,201,8,13,222,29,213,205,184,107,190,159,122,210,47,135,207,
202,168,217,88,171,166,148,56,216,69,117,222,197,9,206,18,206,146,134,112,84,151,224,7,60,169,65,145,235,143,42,146,73,122,13,242,229,240,165,169,105,207,7,114,10,146,234,204,20,211,233,249,86,30,94,252,108,99,75,149,102,186,51,188,
147,39,249,210,68,205,235,109,100,218,174,98,154,134,179,149,40,206,214,119,183,8,205,213,149,217,116,55,238,223,178,100,51,56,165,236,185,184,243,63,194,248,218,222,145,141,30,150,2,39,20,207,67,201,96,28,188,20,205,211,136,116,230,236,
21,159,242,239,146,45,70,17,52,157,77,34,151,74,17,56,76,145,44,15,167,247,156,146,7,129,7,7,105,17,62,19,217,226,36,242,30,213,104,169,227,45,108,39,8,170,249,232,52,11,18,134,93,236,99,48,28,83,60,29,190,181,23,162,
134,146,0,18,216,26,75,150,125,204,150,74,182,139,231,229,124,138,156,252,24,79,31,60,46,167,56,136,51,83,80,231,101,205,217,241,157,187,129,108,167,105,56,29,190,63,169,163,128,210,79,193,49,112,65,221,173,5,91,52,53,219,62,114,
145,214,112,82,57,15,197,126,186,234,180,51,233,124,80,236,254,158,76,128,166,11,126,104,51,188,28,126,32,14,43,26,22,53,50,114,167,40,213,212,112,100,215,241,67,91,94,61,128,34,79,107,207,60,92,34,251,217,190,219,201,228,11,184,
165,69,223,72,98,153,128,159,46,152,139,145,58,73,26,229,246,108,32,6,5,215,73,234,241,114,248,163,84,30,81,104,202,29,32,240,247,106,164,24,119,45,187,55,255,41,238,245,230,84,84,224,140,147,67,95,180,122,35,164,184,225,67,250,
26,47,59,109,108,31,90,43,137,197,56,1,194,20,115,242,59,235,33,219,23,216,0,222,228,174,72,211,40,225,216,151,195,159,205,161,40,88,19,175,114,27,100,211,166,25,47,72,95,139,100,153,70,85,97,148,52,50,45,53,56,86,214,187,
152,210,22,38,0,19,17,252,18,63,21,172,85,224,222,141,183,185,50,226,107,207,29,155,244,114,120,253,253,191,50,6,179,112,238,185,123,107,170,240,19,129,150,167,231,194,52,206,155,152,171,79,170,11,203,134,58,33,25,117,165,84,187,12,
20,161,193,73,194,44,171,72,100,80,86,5,57,169,107,96,88,232,2,69,253,32,133,156,91,148,250,245,53,43,56,170,229,23,34,24,232,150,144,155,99,134,83,35,139,129,3,250,4,205,63,178,31,45,151,10,129,27,122,63,187,83,147,90,
74,88,103,233,173,104,236,157,195,42,7,14,129,209,207,255,146,174,156,15,249,99,134,39,40,129,82,97,124,35,168,82,144,14,170,108,67,213,14,109,3,187,173,131,65,21,201,2,68,165,234,168,173,101,142,111,149,3,0,26,211,206,65,51,
33,29,119,163,80,12,75,67,247,30,253,231,165,145,81,113,212,171,220,72,39,120,197,119,3,40,190,126,41,133,68,186,184,106,147,23,113,45,108,14,147,212,217,251,180,172,77,32,54,11,188,8,112,138,222,82,50,222,189,149,52,150,151,25,
209,231,9,77,82,69,143,248,149,178,87,181,100,153,175,86,34,108,239,192,198,40,212,29,83,96,161,208,239,94,245,104,196,91,29,63,142,139,215,94,234,242,53,31,22,200,188,67,48,14,201,57,74,217,214,255,197,162,150,54,65,33,242,51,
139,200,248,206,165,185,238,222,108,20,246,164,239,173,20,201,128,37,151,60,234,42,20,194,82,219,1,97,229,233,14,183,190,173,13,148,105,174,169,154,3,200,235,184,253,78,193,79,103,91,59,211,200,36,140,113,119,61,139,159,142,5,98,185,
117,91,174,119,34,61,133,219,42,113,181,222,203,8,125,80,2,54,154,250,88,51,141,217,189,62,57,30,94,191,239,92,17,106,9,211,48,114,170,164,70,97,80,116,37,227,98,97,248,139,144,72,175,58,147,76,3,239,254,90,35,49,104,137,
25,252,131,4,252,216,143,226,115,144,70,110,1,150,137,56,8,123,54,46,105,245,159,201,222,148,53,55,228,18,12,209,23,33,192,144,166,204,132,144,203,227,42,26,39,211,109,111,189,20,104,67,40,182,22,223,111,4,53,250,73,102,137,236,
24,32,233,126,138,105,15,231,11,186,49,179,119,174,250,228,174,8,224,143,181,109,138,76,101,5,231,195,218,41,118,103,128,164,140,32,132,158,173,185,151,71,195,199,147,39,227,224,148,209,157,49,13,58,47,203,210,166,176,231,123,241,185,174,
1,23,140,225,178,137,70,240,9,161,168,113,41,115,83,55,34,6,253,113,129,50,102,230,200,220,47,42,152,190,167,58,149,43,213,213,45,161,159,89,6,142,91,247,52,196,44,52,45,17,47,176,28,25,241,34,35,254,202,114,38,116,139,245,
176,10,108,167,30,43,147,64,178,116,41,71,89,22,78,216,119,207,43,169,200,200,9,204,21,4,56,149,14,216,95,35,59,133,70,99,93,187,232,114,121,144,184,24,80,184,52,201,21,166,247,13,158,233,41,163,9,30,255,162,244,49,229,229,
245,195,11,89,168,35,243,77,38,201,110,211,66,90,22,33,99,92,84,21,194,176,186,141,219,140,192,57,148,109,41,87,99,234,175,0,42,246,239,172,44,8,65,48,202,83,250,48,159,137,50,249,249,38,84,52,192,55,20,120,217,205,79,141,
117,230,67,176,100,207,101,107,150,98,95,233,39,109,239,112,18,81,244,182,135,68,125,99,43,123,242,71,188,12,26,133,243,165,11,116,143,6,169,203,155,243,120,149,167,189,232,225,91,240,110,51,18,192,254,44,27,248,11,214,222,217,215,47,
172,119,246,240,250,17,129,36,83,172,19,169,130,99,219,168,177,235,107,131,33,253,219,251,223,113,66,150,181,171,81,160,19,224,133,97,73,228,142,43,76,155,248,136,117,0,132,34,108,119,108,60,147,177,143,208,65,171,185,105,248,253,109,197,
249,157,231,47,219,254,188,57,191,107,67,105,147,252,125,38,66,157,79,137,174,104,11,41,5,190,157,70,40,238,43,23,94,192,7,229,226,146,191,152,100,85,110,138,159,148,182,109,119,247,89,178,126,32,172,95,141,167,125,225,46,232,230,18,
134,128,247,173,129,165,206,97,105,238,86,251,34,159,159,90,195,121,203,105,210,146,30,132,242,180,109,55,54,107,220,115,55,177,142,231,74,145,248,148,80,52,211,82,37,59,26,147,185,155,180,200,214,109,74,59,200,14,210,215,144,198,224,73,
62,231,176,142,121,58,111,171,115,144,157,35,103,114,69,67,89,162,179,251,195,32,99,109,150,8,11,225,85,170,111,250,16,254,32,95,28,255,0,141,87,203,118,228,40,12,221,231,43,232,189,79,206,244,35,221,61,85,43,202,150,203,36,24,
121,0,151,143,231,255,63,100,174,4,184,42,73,47,102,149,20,8,144,174,174,174,100,94,60,117,198,134,193,204,246,26,220,232,104,48,121,162,57,145,191,81,50,246,106,93,72,89,150,92,52,23,142,3,197,231,167,191,229,119,164,145,35,25,
155,140,51,222,221,112,75,178,46,79,178,101,60,12,13,143,102,226,148,83,167,75,87,214,21,151,162,37,15,219,53,146,223,205,204,246,98,210,100,189,55,23,189,43,241,192,115,113,72,78,245,147,243,67,164,32,71,237,60,115,16,155,43,207,
28,163,157,58,67,55,108,137,221,37,18,13,46,92,197,46,80,206,158,82,185,36,89,159,23,151,235,47,107,22,138,11,229,213,122,51,80,98,111,179,227,112,210,43,34,37,55,172,36,55,204,59,236,24,200,84,215,210,194,206,43,44,119,207,
34,205,193,134,252,39,243,133,83,162,148,244,192,243,211,215,191,240,143,75,117,15,107,187,153,236,141,12,208,171,176,46,209,13,128,239,66,189,93,19,61,152,68,90,34,219,126,66,78,254,79,134,154,23,112,233,83,18,224,199,215,251,234,230,
10,224,153,98,116,23,28,89,67,102,189,245,164,126,193,78,77,70,59,187,52,153,234,184,228,48,181,219,201,198,60,157,139,95,72,66,137,110,227,152,38,183,152,201,205,154,156,184,27,14,8,53,242,108,4,131,197,219,158,106,218,218,165,46,
33,89,237,214,137,44,254,4,120,251,205,236,120,4,200,241,226,108,64,156,62,113,39,107,7,91,146,71,228,230,178,11,254,9,47,15,56,245,93,29,106,238,167,28,41,247,147,225,53,235,243,147,114,224,1,176,192,8,162,228,20,116,200,145,
119,240,43,237,209,217,18,153,222,50,219,55,88,186,0,175,1,197,3,111,234,65,4,233,29,76,172,152,163,62,2,114,15,87,126,232,238,232,185,127,107,201,247,142,204,192,91,48,174,176,118,118,67,82,6,161,154,186,3,144,11,89,36,172,
33,18,244,169,116,66,241,213,226,234,57,130,255,194,189,198,197,139,203,200,100,75,130,231,225,74,237,137,117,1,227,241,112,200,228,245,78,151,207,149,118,55,118,253,193,112,169,157,122,100,115,1,78,166,243,67,164,119,208,171,77,158,80,46,
19,251,33,29,132,41,38,107,232,25,121,47,142,210,96,163,112,226,13,112,188,148,42,112,169,86,207,43,94,151,71,123,151,119,44,217,108,134,141,124,54,189,133,48,0,65,191,119,101,25,170,50,200,179,192,72,232,17,115,7,193,177,247,74,
140,66,33,100,50,8,114,40,97,192,74,39,144,126,51,90,116,178,218,243,76,31,51,87,184,168,206,87,192,81,1,15,9,250,242,192,95,245,99,1,51,192,71,33,156,184,82,194,69,72,85,90,54,123,61,56,134,112,17,54,201,141,147,98,
129,227,216,26,157,207,211,174,214,11,123,191,102,26,58,83,234,206,240,178,0,209,212,16,249,242,244,77,125,231,11,237,168,247,192,133,175,154,178,179,238,68,234,9,170,91,246,64,9,252,150,200,202,102,142,107,202,117,175,102,76,234,190,108,
66,79,55,221,9,64,179,249,136,210,126,126,250,174,255,66,142,66,143,146,220,160,230,21,119,228,196,64,137,162,184,231,133,142,103,93,126,93,193,180,164,187,82,210,178,187,177,168,210,185,136,216,53,216,237,240,253,2,36,1,178,171,44,23,
9,231,237,249,233,71,125,147,151,137,114,185,203,187,235,84,201,29,73,228,47,242,154,68,185,147,22,66,245,145,36,103,42,147,13,76,189,55,217,208,67,223,163,210,167,9,233,32,89,188,57,246,132,200,26,228,222,226,249,23,253,247,21,112,
21,101,20,138,62,22,167,18,140,199,243,161,41,18,206,192,48,114,255,172,72,212,169,210,4,225,104,252,131,84,169,54,36,249,37,132,16,144,160,144,185,240,11,145,117,178,63,90,231,133,77,184,238,108,46,107,129,104,13,234,200,91,224,173,
236,9,203,102,122,126,250,9,202,107,32,253,42,122,241,65,25,74,57,103,28,138,5,192,74,116,48,197,65,189,6,170,22,34,135,130,241,6,186,83,173,46,173,155,59,181,219,101,224,160,163,227,50,17,70,225,106,226,114,232,161,234,112,127,
232,62,173,6,17,138,201,66,151,32,83,207,79,191,224,135,148,241,209,246,243,196,171,192,153,205,40,28,156,213,155,182,84,153,109,68,165,227,218,88,205,213,51,81,9,47,216,66,126,86,95,40,126,57,128,233,164,240,19,75,78,240,230,178,
6,180,175,218,47,79,13,230,29,84,78,218,192,68,99,132,102,82,62,235,34,12,170,26,44,239,48,30,129,142,255,126,152,117,54,12,56,210,130,214,5,146,56,127,154,120,58,105,163,101,80,48,131,173,170,230,76,116,73,142,52,218,161,206,
247,34,154,232,91,3,65,184,103,87,82,169,226,200,230,42,45,48,62,166,184,107,87,205,86,27,20,205,210,179,197,224,13,78,98,96,74,170,35,11,175,177,248,38,241,130,192,154,134,193,93,67,21,189,163,239,226,101,204,17,17,181,96,195,
149,98,113,167,245,31,237,236,119,197,31,232,134,123,105,80,61,80,131,209,197,54,38,189,146,245,40,206,93,102,194,58,208,132,82,39,206,228,21,45,169,5,93,38,19,168,238,42,5,142,87,87,123,165,59,113,246,18,26,206,245,218,69,106,
16,0,96,126,55,207,104,156,137,34,232,129,25,163,184,36,108,235,129,18,9,213,48,109,233,180,1,221,228,54,169,129,76,81,123,95,27,39,116,98,64,103,244,152,44,100,52,60,198,200,193,174,40,80,128,95,162,27,92,18,213,81,234,23,
56,180,170,21,88,144,141,228,151,14,86,42,25,210,194,16,132,88,230,66,231,202,77,171,85,60,60,128,188,87,122,117,102,19,114,233,113,216,79,86,20,7,173,61,93,165,25,208,125,88,145,150,118,224,235,10,194,89,230,18,187,225,73,86,
242,191,31,41,240,131,10,15,212,179,210,112,107,255,222,219,200,89,90,40,94,46,78,75,57,11,207,225,243,164,72,236,199,80,90,0,65,199,23,169,3,205,225,150,14,105,213,23,153,206,140,39,123,163,79,179,141,58,98,193,187,113,244,174,
207,117,150,93,24,209,20,86,28,157,124,111,51,178,116,175,118,207,71,6,232,144,247,97,0,47,31,21,245,244,7,129,238,100,200,195,4,79,246,77,218,59,90,83,32,151,239,29,92,198,2,232,77,30,87,60,204,224,165,134,63,34,198,161,
186,0,49,64,200,121,58,50,208,252,28,169,6,211,198,134,18,137,202,95,177,208,209,81,147,96,199,8,1,212,177,80,154,124,103,248,29,217,254,173,173,27,239,200,86,9,232,44,158,92,189,45,143,180,12,42,231,91,173,214,129,232,253,101,
175,4,0,173,215,143,143,151,251,208,15,26,76,74,154,80,88,35,60,104,205,41,105,83,82,139,94,72,200,42,149,194,115,10,52,151,182,160,98,243,248,13,119,148,77,169,204,143,173,179,230,254,244,158,97,24,232,72,198,5,232,164,13,218,
55,209,223,190,254,124,87,66,80,217,251,148,47,227,31,138,254,8,170,43,61,163,21,216,169,176,135,21,194,14,28,204,117,226,16,231,101,24,75,245,91,161,151,41,244,215,29,14,9,95,62,74,255,200,87,196,50,75,175,222,239,141,63,89,
249,198,109,191,90,54,218,176,91,243,242,202,15,39,80,195,74,99,153,2,60,63,158,134,217,199,147,194,138,34,39,191,91,81,221,27,65,45,98,105,199,73,231,38,97,107,101,35,86,128,74,104,125,97,23,77,97,53,173,193,168,102,98,109,
174,101,83,190,41,203,183,128,249,15,85,144,65,110,132,48,12,69,247,115,138,127,0,132,218,238,58,93,25,98,136,53,33,65,33,1,113,255,139,212,14,98,212,110,162,200,254,126,255,219,7,109,32,12,53,59,142,253,227,243,27,3,251,20,
92,7,42,40,222,30,89,24,130,67,66,64,141,46,129,244,211,58,52,77,65,70,147,49,63,65,209,221,178,141,118,134,231,124,201,60,133,194,197,119,77,49,83,177,198,187,121,168,189,203,178,115,68,170,229,231,47,101,230,134,94,176,102,146,
141,91,107,34,11,19,193,59,231,19,193,74,135,178,216,132,167,58,169,239,192,202,90,171,206,38,108,94,245,253,227,235,227,255,54,13,47,24,178,196,25,103,170,160,153,36,118,70,141,70,87,216,37,108,35,114,135,86,229,19,83,202,119,192,
133,94,124,141,35,90,46,75,67,239,180,75,82,184,221,106,229,180,6,70,154,26,151,41,219,45,52,181,90,161,212,28,49,208,248,50,78,198,72,107,145,93,202,169,91,168,17,95,85,62,121,235,244,168,82,124,67,132,148,93,255,248,5
};
const unsigned kTextLen = 3839;

// The reader: the tree of chapters and verses, and the reading view. tools/mkbooks.py joins it with inflate.c,
// bible.c and one book's packed text into one file per book (books/<book>/<book>.c); KJV ZEPHAN becomes the app's name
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

USER_APP("KJV ZEPHAN", enter, key, tick, leave,
         "IN THE LIST\nUP/DN  MOVE\nMENU   OPEN, CLOSE\n0-9    JUMP TO NO.\nEXIT   UP A LEVEL\nREADING\nUP/DN  PAGE\n2 8    VERSE\n4 6    CHAPTER\nEXIT   THE LIST");
