/* Tests of the csa65 initsp routine (arch/csa65/kernel/initsp.a65): the stack page of a task is split among its threads. */
#include "../../sim6502.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	DATA = 0x300, BASE = 0x2000, STOP = 0xffef,
	INITSP = BASE, THREADTAB = BASE + 3,
	TH_ST = 0, TH_TASK = 1, TH_SP = 2, TH_SLEN = 8, MAXNTHREADS = 16,
	TS_FREE = 0, TS_RDY = 4, TS_WFRX = 6
};

static Sim6502 c;
static unsigned char image[0x4000], data[0x1d00];
static size_t image_len, data_len;
static unsigned thread_tab;

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "  %s:%d: %s (A=%02x X=%02x Y=%02x P=%02x)\n", \
		__func__, __LINE__, #expr, c.a, c.x, c.y, c.p); return 0; \
} } while (0)

static int setup(void)
{
	memset(&c, 0, sizeof c);
	memcpy(c.mem + BASE, image, image_len);
	memcpy(c.mem + DATA, data, data_len);
	thread_tab = c.mem[THREADTAB] | c.mem[THREADTAB + 1] << 8;
	return thread_tab >= DATA;
}

static unsigned char *th(int n, int field) { return &c.mem[thread_tab + n * TH_SLEN + field]; }

/* thread n of a task is alive (state, task, stack pointer) */
static void live(int n, int task, int sp)
{
	*th(n, TH_ST) = TS_WFRX;
	*th(n, TH_TASK) = task;
	*th(n, TH_SP) = sp;
}

/* what initsp does for the new thread n of a task: returns 1 if it succeeded; the thread is then alive with its stack pointer */
static int create(int n, int task, int state)
{
	unsigned long start = c.steps;
	*th(n, TH_TASK) = task;
	*th(n, TH_ST) = state;
	c.a = 0x55; c.x = n * TH_SLEN; c.y = 0x77; c.p = C6502_U;
	c.sp = 0xfd;
	c.mem[0x1ff] = (STOP - 1) >> 8;
	c.mem[0x1fe] = (STOP - 1) & 255;
	c.pc = INITSP;
	while (c.pc != STOP && c.steps - start < 10000) {
		unsigned pc = c.pc;
		int error = sim6502_step(&c);
		if (error) {
			fprintf(stderr, "  unsupported opcode $%02x at $%04x\n", error - 1, pc);
			return -1;
		}
	}
	if (c.pc != STOP || c.sp != 0xff || c.x != n * TH_SLEN) {
		fprintf(stderr, "  did not return cleanly: pc=$%04x sp=$%02x x=$%02x\n", c.pc, c.sp, c.x);
		return -1;
	}
	return !(c.p & C6502_C);
}

#define ROOM(n, task, sp) do { int r_ = create((n) * TH_SLEN / TH_SLEN, task, TS_RDY); CHECK(r_ == 1); CHECK(*th(n, TH_SP) == (sp)); live(n, task, sp); } while (0)

static int first_threads_get_the_three_slices(void)
{
	CHECK(setup());
	ROOM(0, 1, 0xff);
	ROOM(1, 1, 0x9f);
	ROOM(2, 1, 0x3f);
	return 1;
}

static int a_fourth_thread_is_refused(void)
{
	CHECK(setup());
	live(0, 1, 0xff); live(1, 1, 0x9f); live(2, 1, 0x3f);
	*th(3, TH_SP) = 0x12;
	CHECK(create(3, 1, TS_RDY) == 0);
	CHECK(*th(3, TH_SP) == 0x12);					/* not touched */
	return 1;
}

static int a_freed_slice_is_reused_whatever_the_order(void)
{
	CHECK(setup());
	live(0, 1, 0xff); live(1, 1, 0x9f); live(2, 1, 0x3f);
	*th(1, TH_ST) = TS_FREE;					/* the second thread ends: its slice, not the last one's, is the free one */
	ROOM(3, 1, 0x9f);
	*th(0, TH_ST) = TS_FREE;
	ROOM(4, 1, 0xff);
	*th(2, TH_ST) = TS_FREE;
	ROOM(5, 1, 0x3f);
	CHECK(create(6, 1, TS_RDY) == 0);
	return 1;
}

static int a_thread_keeps_its_slice_while_its_stack_grows(void)
{
	CHECK(setup());
	live(0, 1, 0xa0); live(1, 1, 0x40); live(2, 1, 0x00);	/* the ends of the three slices */
	CHECK(create(3, 1, TS_RDY) == 0);
	live(0, 1, 0xfe); live(1, 1, 0x7a); live(2, 1, 0x21);
	CHECK(create(3, 1, TS_RDY) == 0);
	live(0, 1, 0xfe); live(1, 1, 0x9f); *th(2, TH_ST) = TS_FREE;
	ROOM(3, 1, 0x3f);
	return 1;
}

static int other_tasks_and_free_threads_do_not_count(void)
{
	CHECK(setup());
	live(0, 2, 0xff); live(1, 2, 0x9f); live(2, 3, 0x3f);		/* threads of other tasks */
	*th(3, TH_ST) = TS_FREE; *th(3, TH_TASK) = 1; *th(3, TH_SP) = 0xff;	/* a free thread that still says task 1 */
	ROOM(4, 1, 0xff);
	live(5, 1, 0x3f);
	ROOM(6, 1, 0x9f);
	return 1;
}

static int the_new_thread_itself_does_not_count(void)
{
	CHECK(setup());
	*th(0, TH_SP) = 0xff;						/* the entry's old stack pointer (and state TS_RDY, as FORK sets it) */
	CHECK(create(0, 1, TS_RDY) == 1 && *th(0, TH_SP) == 0xff);
	*th(0, TH_SP) = 0x9f;
	CHECK(create(0, 1, TS_RDY) == 1 && *th(0, TH_SP) == 0xff);
	return 1;
}

static int every_thread_table_entry_is_looked_at(void)
{
	int i;
	CHECK(setup());
	live(MAXNTHREADS - 1, 1, 0xff);					/* the last entry holds the first slice */
	live(MAXNTHREADS - 2, 1, 0x9f);
	ROOM(0, 1, 0x3f);
	CHECK(create(1, 1, TS_RDY) == 0);
	for (i = 0; i < MAXNTHREADS; i++)
		*th(i, TH_ST) = TS_FREE;
	ROOM(MAXNTHREADS - 1, 1, 0xff);
	return 1;
}

static int load(const char *path, unsigned char *buf, size_t cap, size_t *len)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); return 0; }
	*len = fread(buf, 1, cap, f);
	fclose(f);
	return *len > 0;
}

int main(int argc, char **argv)
{
	static const struct { const char *name; int (*run)(void); } tests[] = {
		{"the first threads get the three slices", first_threads_get_the_three_slices},
		{"a fourth thread is refused", a_fourth_thread_is_refused},
		{"a freed slice is reused, whatever the order", a_freed_slice_is_reused_whatever_the_order},
		{"a thread keeps its slice while its stack grows", a_thread_keeps_its_slice_while_its_stack_grows},
		{"other tasks and free threads do not count", other_tasks_and_free_threads_do_not_count},
		{"the new thread itself does not count", the_new_thread_itself_does_not_count},
		{"every thread table entry is looked at", every_thread_table_entry_is_looked_at},
	};
	unsigned i;
	int failures = 0;
	if (argc != 3 || !load(argv[1], image, sizeof image, &image_len) || !load(argv[2], data, sizeof data, &data_len)) {
		fprintf(stderr, "usage: %s initsp.bin initsp.data\n", argv[0]);
		return 2;
	}
	for (i = 0; i < sizeof tests / sizeof tests[0]; i++) {
		int ok = tests[i].run();
		printf("%s %s\n", ok ? "PASS" : "FAIL", tests[i].name);
		failures += !ok;
	}
	printf("%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
