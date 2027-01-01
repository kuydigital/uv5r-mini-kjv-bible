/* PC test of src/bible.c and src/inflate.c against a real data file.
 * Usage: test_pc DATAFILE REFTEXT   (both from tools/pack.py; see tests/run.sh) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/bible.h"

static FILE    *s_file;
static uint32_t s_reads, s_bytes;

static int rd(void *ctx, uint32_t off, void *buf, uint32_t len)
{
	(void)ctx;
	s_reads++;
	s_bytes += len;
	return fseek(s_file, (long)off, SEEK_SET) || fread(buf, 1, len, s_file) != len;
}

static int junk_byte(void *ctx) { (void)ctx; return rand() & 255; }

static int s_fails;
#define CHECK(c, ...) do { if (!(c)) { if (s_fails++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main(int argc, char **argv)
{
	static uint16_t work[(BIBLE_WORK + 1) / 2];
	static uint8_t  junk[BIBLE_BLOCK];
	Bible    b;
	FILE    *rf;
	uint8_t *ref, buf[300];
	long     reflen;
	char     first[16];
	unsigned total_chapters = 0, total_verses = 0, lines = 0, longest = 0;

	if (argc != 3)
		return printf("usage: test_pc DATAFILE REFTEXT\n"), 2;
	s_file = fopen(argv[1], "rb");
	rf = fopen(argv[2], "rb");
	if (!s_file || !rf)
		return printf("can't open the files\n"), 2;
	fseek(rf, 0, SEEK_END);
	reflen = ftell(rf);
	rewind(rf);
	ref = calloc(1, (size_t)reflen + 1);
	if (fread(ref, 1, (size_t)reflen, rf) != (size_t)reflen)
		return printf("can't read the reference\n"), 2;

	CHECK(sizeof(InfWork) == 1536, "InfWork is %u bytes", (unsigned)sizeof(InfWork));
	CHECK(BIBLE_Open(&b, rd, 0, work) == 0, "open");
	CHECK(b.text_len == (uint32_t)reflen, "text length %u, reference %ld", b.text_len, reflen);
	CHECK(b.books >= 1, "books %u", b.books);

	/* 1. the whole text, in pieces of an odd size, is the reference byte for byte */
	for (uint32_t pos = 0; pos < b.text_len;) {
		int32_t n = BIBLE_Text(&b, pos, buf, 277);

		CHECK(n > 0, "text at %u gave %d", pos, n);
		if (n <= 0)
			break;
		CHECK(!memcmp(buf, ref + pos, (size_t)n), "text differs near %u", pos);
		pos += (uint32_t)n;
	}

	/* 2. jumping about (every read loads another block) */
	srand(1);
	for (int i = 0; i < 3000; i++) {
		uint32_t pos = (uint32_t)rand() % b.text_len;
		int32_t  n = BIBLE_Text(&b, pos, buf, 40);
		uint32_t want = b.text_len - pos < 40 ? b.text_len - pos : 40;

		CHECK(n == (int32_t)want && !memcmp(buf, ref + pos, want), "jump to %u", pos);
	}

	/* 3. every chapter starts at verse 1, right after the verse before; its lines fit and lose nothing */
	for (unsigned book = 0; book < b.books; book++) {
		char     name[16];
		unsigned nch;

		CHECK(BIBLE_Book(&b, book, name, &nch) == 0 && name[0] && nch, "book %u", book);
		for (unsigned ch = 1; ch <= nch; ch++, total_chapters++) {
			BibleChapter c = { 0, 0, 0, 0 };
			uint32_t pos, start, end;

			CHECK(BIBLE_Chapter(&b, book, ch, &c) == 0, "%s %u", name, ch);
			start = c.start;
			end = c.end;
			CHECK(start < end && end <= b.text_len, "%s %u: %u..%u", name, ch, start, end);
			CHECK(ref[start] == '1' && ref[start + 1] == ' ', "%s %u does not start at verse 1", name, ch);
			CHECK(start == 0 || ref[start - 1] == '\n', "%s %u starts inside a verse", name, ch);
			CHECK(c.verses >= 1 && BIBLE_Verse(&b, &c, 1) == start && BIBLE_Verse(&b, &c, c.verses + 1u) == end, "%s %u: verse table", name, ch);
			for (unsigned v = 1; v <= c.verses; v++, total_verses++) {     /* each verse starts with its own number */
				uint32_t at = BIBLE_Verse(&b, &c, v), next = BIBLE_Verse(&b, &c, v + 1u);

				CHECK(at < next && (unsigned)atoi((char *)ref + at) == v && ref[next - 1] == '\n', "%s %u:%u at %u", name, ch, v, at);
				CHECK(BIBLE_VerseAt(&b, &c, at) == v && BIBLE_VerseAt(&b, &c, next - 1) == v, "%s %u:%u is not found by its place", name, ch, v);
			}
			for (pos = start; pos < end;) {
				char     line[BIBLE_COLS + 1];
				uint32_t next = BIBLE_Line(&b, pos, end, line), n = (uint32_t)strlen(line);

				CHECK(next > pos, "%s %u: line stuck at %u", name, ch, pos);
				if (next <= pos)
					break;
				CHECK(n <= BIBLE_COLS, "line of %u", n);
				CHECK(!memcmp(line, ref + pos, n), "%s %u: line differs at %u", name, ch, pos);
				CHECK(next - pos - n <= 1, "%s %u: %u bytes skipped at %u", name, ch, next - pos - n, pos);
				if (next - pos - n == 1)
					CHECK(ref[pos + n] == ' ' || ref[pos + n] == '\n', "a letter was dropped at %u", pos + n);
				if (n > longest)
					longest = n;
				lines++;
				pos = next;
			}
			CHECK(pos == end, "%s %u: lines ended at %u, not %u", name, ch, pos, end);
		}
		CHECK(BIBLE_Chapter(&b, book, nch + 1, &(BibleChapter){ 0, 0, 0, 0 }) == -1, "%s has a chapter too many", name);
	}
	CHECK(total_chapters == b.chapters, "chapters %u", total_chapters);
	CHECK(BIBLE_Book(&b, b.books, (char[16]){ 0 }, &(unsigned){ 0 }) == -1, "a book too many");

	/* 4. known verses (of Proverbs) */
	BIBLE_Book(&b, 0, first, &(unsigned){ 0 });
	if (!strcmp(first, "PROVERBS")) {
		BibleChapter c;
		char         line[BIBLE_COLS + 1];

		CHECK(total_chapters == 31 && total_verses == 915, "chapters %u, verses %u", total_chapters, total_verses);
		CHECK(BIBLE_Chapter(&b, 0, 3, &c) == 0 && c.verses == 35, "Proverbs 3 has %u verses", c.verses);
		BIBLE_Line(&b, BIBLE_Verse(&b, &c, 5), c.end, line);
		CHECK(!strcmp(line, "5 TRUST IN THE LORD"), "Proverbs 3:5 line is '%s'", line);
		CHECK(BIBLE_Chapter(&b, 0, 31, &c) == 0 && c.verses == 31 && c.end == b.text_len, "Proverbs 31 is not the end");
	}

	/* 5. damaged data is refused, not followed */
	for (int i = 0; i < 2000; i++)
		CHECK(INF_Unpack(junk_byte, 0, junk, sizeof junk, (InfWork *)work) <= (int32_t)sizeof junk, "junk overran");

	printf("%u chapters, %u verses, %u screen lines (longest %u), %u reads of %u bytes\n", total_chapters, total_verses, lines, longest, s_reads, s_bytes);
	free(ref);
	fclose(rf);
	fclose(s_file);
	printf(s_fails ? "FAILED: %d checks\n" : "all checks passed\n", s_fails);
	return s_fails != 0;
}
