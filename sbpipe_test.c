/*
 * "Hành vi bắt buộc" / "Tính đúng đắn" / "Cấu trúc" trong đề bài.
 *
 *   T01, T02       read() - có dữ liệu
 *   T03            read() - buffer rỗng, vẫn còn tiến trình ghi
 *   T04, T05       read() - buffer rỗng, không còn tiến trình ghi
 *   T06            write() - còn chỗ trống
 *   T07            write() - buffer đầy
 *   T17            write() tối đa 64 byte + mỗi byte đọc đúng một lần
 *   T09, T10       O_NONBLOCK -> -EAGAIN (read, write)
 *   T11            nhận tín hiệu khi đang ngủ -> -ERESTARTSYS
 *   T12            con trỏ user không hợp lệ -> -EFAULT
 *   T13            poll()
 *   T14, T16       Cấu trúc: stream (ESPIPE), hai thiết bị độc lập
 *   T15, T18       nằm trong run_tests.sh: rmmod còn file mở; dmesg không
 *                  có oops/BUG/WARNING
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int *fails;
#define FAIL(...) do { printf(__VA_ARGS__); (*fails)++; } while (0)

/* Runs one test and prints a PASS/FAIL line with what was verified. */
#define RUN(id, call, what) do {                                        \
	int before = *fails;                                            \
	call;                                                           \
	printf("%s  %s  %s\n\n", id, *fails == before ? "PASS" : "FAIL", what); \
} while (0)

#define DEV0 "/dev/sbpipe0"
#define DEV1 "/dev/sbpipe1"

/* only needed so a signal can interrupt a sleeping read/write (T11) */
static void on_usr1(int sig)
{
	(void)sig;
}

/* T01: read() - có dữ liệu: byte cũ nhất trước, và xóa chúng khỏi buffer */
static void test_t01(void)
{
	int wr = open(DEV0, O_WRONLY);
	int rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[128];
	int n;

	printf("T01  read() - có dữ liệu: byte cũ nhất trước, và xóa chúng khỏi buffer\n");
	n = write(wr, "0123456789", 10);
	if (n != 10)
		FAIL("T01 FAIL: write 10 returned %d\n", n);
	n = read(rd, b, 4);
	if (n != 4 || memcmp(b, "0123", 4))
		FAIL("T01 FAIL: read 4 returned %d, expected \"0123\"\n", n);
	n = read(rd, b, 100);
	if (n != 6 || memcmp(b, "456789", 6))
		FAIL("T01 FAIL: read 100 returned %d, expected \"456789\"\n", n);
	n = read(rd, b, 10);
	if (!(n == -1 && errno == EAGAIN))
		FAIL("T01 FAIL: buffer should be empty, read returned %d\n", n);
	close(rd);
	close(wr);
}

/* T02: read() - có dữ liệu: trả về tối đa số byte yêu cầu */
static void test_t02(void)
{
	int wr = open(DEV0, O_WRONLY);
	int rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[1000];
	int n;

	printf("T02  read() - có dữ liệu: trả về tối đa số byte yêu cầu\n");
	memset(b, 'a', 60);
	n = write(wr, b, 60);               /* one write is at most 64 bytes */
	if (n != 60)
		FAIL("T02 FAIL: write 60 returned %d\n", n);
	n = read(rd, b, 30);
	if (n != 30)
		FAIL("T02 FAIL: read 30 returned %d\n", n);
	n = read(rd, b, 1000);
	if (n != 30)
		FAIL("T02 FAIL: read 1000 returned %d, expected the remaining 30\n", n);
	close(rd);
	close(wr);
}

/* T03: read() - buffer rỗng, vẫn còn tiến trình ghi đang mở thiết bị: ngủ cho đến khi có dữ liệu */
static void test_t03(void)
{
	int wr = open(DEV0, O_WRONLY);      /* a writer is open, so read must wait */
	int rd, n;
	char b[16];
	pid_t pid;

	printf("T03  read() - buffer rỗng, vẫn còn tiến trình ghi đang mở thiết bị: ngủ cho đến khi có dữ liệu\n");
	pid = fork();
	if (pid == 0) {
		rd = open(DEV0, O_RDONLY);  /* blocking */
		n = read(rd, b, 16);
		if (n != 5 || memcmp(b, "hello", 5))
			FAIL("T03 FAIL: child read returned %d, expected \"hello\"\n", n);
		_exit(0);
	}
	sleep(1);
	if (waitpid(pid, NULL, WNOHANG) != 0)
		FAIL("T03 FAIL: read returned although the buffer was empty\n");
	write(wr, "hello", 5);
	waitpid(pid, NULL, 0);              /* hangs here if it never wakes up */
	close(wr);
}

/* T04: read() - buffer rỗng, không còn tiến trình ghi nào mở: trả về 0 (hết file) */
static void test_t04(void)
{
	int rd = open(DEV0, O_RDONLY);
	char b[8];
	int n;

	printf("T04  read() - buffer rỗng, không còn tiến trình ghi nào mở: trả về 0 (hết file)\n");
	n = read(rd, b, 8);
	if (n != 0)
		FAIL("T04 FAIL: read returned %d, expected 0\n", n);
	close(rd);
}

/* T05: read() - buffer rỗng, không còn tiến trình ghi nào mở: đọc hết dữ liệu còn lại rồi trả về 0 */
static void test_t05(void)
{
	int wr = open(DEV0, O_WRONLY);
	int rd = open(DEV0, O_RDONLY);
	char b[16];
	int n;

	printf("T05  read() - buffer rỗng, không còn tiến trình ghi nào mở: đọc hết dữ liệu còn lại rồi trả về 0\n");
	write(wr, "abc", 3);
	close(wr);
	n = read(rd, b, 16);
	if (n != 3)
		FAIL("T05 FAIL: first read returned %d, expected 3\n", n);
	n = read(rd, b, 16);
	if (n != 0)
		FAIL("T05 FAIL: second read returned %d, expected 0\n", n);
	close(rd);
}

/* T06: write() - còn chỗ trống: lưu nhiều byte nhất có thể và trả về số byte đã lưu (tối đa 64) */
static void test_t06(void)
{
	int wr = open(DEV0, O_WRONLY | O_NONBLOCK);
	int rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[256];
	int n;

	printf("T06  write() - còn chỗ trống: lưu nhiều byte nhất có thể và trả về số byte đã lưu (tối đa 64)\n");
	memset(b, 'b', 200);
	n = write(wr, b, 10);
	if (n != 10)
		FAIL("T06 FAIL: write 10 returned %d\n", n);
	n = write(wr, b, 200);
	if (n != 64)
		FAIL("T06 FAIL: write 200 returned %d, expected 64\n", n);
	while (read(rd, b, sizeof b) > 0)   /* empty the buffer */
		;
	close(rd);
	close(wr);
}

/* T07: write() - buffer đầy: ngủ cho đến khi tiến trình đọc giải phóng chỗ */
static void test_t07(void)
{
	int nb = open(DEV0, O_WRONLY | O_NONBLOCK);
	int rd, fd, n;
	char b[4096];
	pid_t pid;

	printf("T07  write() - buffer đầy: ngủ cho đến khi tiến trình đọc giải phóng chỗ\n");
	while (write(nb, "x", 1) == 1)      /* fill until full */
		;
	close(nb);
	rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	pid = fork();
	if (pid == 0) {
		fd = open(DEV0, O_WRONLY);  /* blocking */
		memset(b, 'q', 64);
		n = write(fd, b, 64);
		if (n != 64)
			FAIL("T07 FAIL: child write returned %d, expected 64\n", n);
		_exit(0);
	}
	sleep(1);
	if (waitpid(pid, NULL, WNOHANG) != 0)
		FAIL("T07 FAIL: write returned although the buffer was full\n");
	n = read(rd, b, 64);                /* make room */
	if (n != 64)
		FAIL("T07 FAIL: read 64 returned %d\n", n);
	waitpid(pid, NULL, 0);              /* hangs here if it never wakes up */
	while (read(rd, b, sizeof b) > 0)
		;
	close(rd);
}

/* T09: read() mở với O_NONBLOCK và lẽ ra phải ngủ: trả về -EAGAIN */
static void test_t09(void)
{
	int wr = open(DEV0, O_WRONLY);
	int rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[8];
	int n;

	printf("T09  read() mở với O_NONBLOCK và lẽ ra phải ngủ: trả về -EAGAIN\n");
	n = read(rd, b, 8);
	if (!(n == -1 && errno == EAGAIN))
		FAIL("T09 FAIL: read returned %d, expected -1 EAGAIN\n", n);
	close(rd);
	close(wr);
}

/* T10: write() mở với O_NONBLOCK và lẽ ra phải ngủ: trả về -EAGAIN */
static void test_t10(void)
{
	int nb = open(DEV0, O_WRONLY | O_NONBLOCK);
	int rd;
	char b[4096] = { 0 };
	int n;

	printf("T10  write() mở với O_NONBLOCK và lẽ ra phải ngủ: trả về -EAGAIN\n");
	while (write(nb, "x", 1) == 1)      /* fill until full */
		;
	n = write(nb, b, 64);               /* hangs here if it sleeps */
	if (!(n == -1 && errno == EAGAIN))
		FAIL("T10 FAIL: write returned %d, expected -1 EAGAIN\n", n);
	close(nb);
	rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	while (read(rd, b, sizeof b) > 0)
		;
	close(rd);
}

/* T11: read() / write() đang ngủ thì nhận tín hiệu (signal): trả về -ERESTARTSYS (user thấy EINTR) */
static void test_t11(void)
{
	struct sigaction sa;
	int wr = open(DEV0, O_WRONLY);      /* keeps a writer open */
	int rd, nb, fd, n;
	char b[4096] = { 0 };
	pid_t pid;

	printf("T11  read() / write() đang ngủ thì nhận tín hiệu (signal): trả về -ERESTARTSYS (user thấy EINTR)\n");
	memset(&sa, 0, sizeof sa);          /* no SA_RESTART on purpose */
	sa.sa_handler = on_usr1;
	sigaction(SIGUSR1, &sa, NULL);

	pid = fork();                       /* sleeping read */
	if (pid == 0) {
		rd = open(DEV0, O_RDONLY);
		n = read(rd, b, 16);
		if (!(n == -1 && errno == EINTR))
			FAIL("T11 FAIL: read returned %d, expected -1 EINTR\n", n);
		_exit(0);
	}
	sleep(1);
	kill(pid, SIGUSR1);
	waitpid(pid, NULL, 0);

	nb = open(DEV0, O_WRONLY | O_NONBLOCK);   /* fill the buffer */
	while (write(nb, "x", 1) == 1)
		;
	close(nb);
	pid = fork();                       /* sleeping write */
	if (pid == 0) {
		fd = open(DEV0, O_WRONLY);
		n = write(fd, b, 64);
		if (!(n == -1 && errno == EINTR))
			FAIL("T11 FAIL: write returned %d, expected -1 EINTR\n", n);
		_exit(0);
	}
	sleep(1);
	kill(pid, SIGUSR1);
	waitpid(pid, NULL, 0);

	rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	while (read(rd, b, sizeof b) > 0)
		;
	close(rd);
	close(wr);
}

/* T12: read() / write() con trỏ user không hợp lệ: trả về -EFAULT; buffer không thay đổi */
static void test_t12(void)
{
	char *bad = mmap(NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	int wr = open(DEV0, O_WRONLY);
	int rd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[16];
	int n;

	printf("T12  read() / write() con trỏ user không hợp lệ: trả về -EFAULT; buffer không thay đổi\n");
	write(wr, "ABCDEFGHIJ", 10);
	n = read(rd, bad, 10);
	if (!(n == -1 && errno == EFAULT))
		FAIL("T12 FAIL: read(bad pointer) returned %d, expected -1 EFAULT\n", n);
	n = read(rd, b, 10);
	if (n != 10 || memcmp(b, "ABCDEFGHIJ", 10))
		FAIL("T12 FAIL: data changed after the failed read (returned %d)\n", n);
	n = write(wr, bad, 10);
	if (!(n == -1 && errno == EFAULT))
		FAIL("T12 FAIL: write(bad pointer) returned %d, expected -1 EFAULT\n", n);
	n = read(rd, b, 16);
	if (!(n == -1 && errno == EAGAIN))
		FAIL("T12 FAIL: the failed write stored %d bytes\n", n);
	close(rd);
	close(wr);
}

/* T13: poll() - mọi trường hợp: báo đọc được khi có dữ liệu, ghi được khi còn chỗ trống */
static void test_t13(void)
{
	int fd = open(DEV0, O_RDWR | O_NONBLOCK);
	int w, n;
	char b[4096];
	struct pollfd p;
	pid_t pid;

	printf("T13  poll() - mọi trường hợp: báo đọc được khi có dữ liệu, ghi được khi còn chỗ trống\n");
	p.fd = fd;
	p.events = POLLIN | POLLOUT;
	poll(&p, 1, 0);
	if (p.revents & POLLIN)
		FAIL("T13 FAIL: empty buffer reported readable\n");
	if (!(p.revents & POLLOUT))
		FAIL("T13 FAIL: empty buffer not reported writable\n");

	write(fd, "x", 1);
	poll(&p, 1, 0);
	if (!(p.revents & POLLIN))
		FAIL("T13 FAIL: buffer with data not reported readable\n");
	if (!(p.revents & POLLOUT))
		FAIL("T13 FAIL: buffer with room not reported writable\n");

	while (write(fd, "x", 1) == 1)      /* fill until full */
		;
	poll(&p, 1, 0);
	if (!(p.revents & POLLIN))
		FAIL("T13 FAIL: full buffer not reported readable\n");
	if (p.revents & POLLOUT)
		FAIL("T13 FAIL: full buffer reported writable\n");

	while (read(fd, b, sizeof b) > 0)   /* empty it again */
		;
	pid = fork();                       /* poll must sleep, then wake up */
	if (pid == 0) {
		w = open(DEV0, O_WRONLY);
		sleep(1);
		write(w, "z", 1);
		_exit(0);
	}
	p.events = POLLIN;
	n = poll(&p, 1, 10000);
	if (n != 1 || !(p.revents & POLLIN))
		FAIL("T13 FAIL: poll did not wake up when data arrived (returned %d)\n", n);
	waitpid(pid, NULL, 0);
	while (read(fd, b, sizeof b) > 0)
		;
	close(fd);
}

/* T14: Cấu trúc: thiết bị là luồng tuần tự (stream), lseek() trả về lỗi ESPIPE */
static void test_t14(void)
{
	int fd = open(DEV0, O_RDWR);

	printf("T14  Cấu trúc: thiết bị là luồng tuần tự (stream), lseek() trả về lỗi ESPIPE\n");
	if (lseek(fd, 0, SEEK_SET) != -1 || errno != ESPIPE)
		FAIL("T14 FAIL: lseek did not return -1 ESPIPE\n");
	close(fd);
}

/* T16: Cấu trúc: các thiết bị không dùng chung trạng thái */
static void test_t16(void)
{
	int w0 = open(DEV0, O_WRONLY | O_NONBLOCK);
	int w1 = open(DEV1, O_WRONLY | O_NONBLOCK);
	int r0 = open(DEV0, O_RDONLY | O_NONBLOCK);
	int r1 = open(DEV1, O_RDONLY | O_NONBLOCK);
	char b[4096];
	int n;

	printf("T16  Cấu trúc: các thiết bị không dùng chung trạng thái\n");
	write(w0, "xyz", 3);
	n = read(r1, b, 8);
	if (!(n == -1 && errno == EAGAIN))
		FAIL("T16 FAIL: device 1 saw device 0's data (read returned %d)\n", n);

	while (write(w0, "x", 1) == 1)    /* make device 0 full */
		;
	n = write(w1, "k", 1);
	if (n != 1)
		FAIL("T16 FAIL: device 1 refused data while device 0 is full (%d)\n", n);
	n = read(r0, b, 3);
	if (n != 3 || memcmp(b, "xyz", 3))
		FAIL("T16 FAIL: device 0 data damaged (read returned %d)\n", n);

	while (read(r0, b, sizeof b) > 0)
		;
	while (read(r1, b, sizeof b) > 0)
		;
	close(w0);
	close(w1);
	close(r0);
	close(r1);
}

/*
 * T17: write() tối đa 64 byte mọi trường hợp: lưu toàn bộ một lần, không bao
 *      giờ xen kẽ với byte của tiến trình ghi khác
 *      + Tính đúng đắn: khi nhiều tiến trình đọc và ghi chạy đồng thời, mỗi
 *        byte được ghi phải được đọc đúng một lần
 *      (stress test: 4 tiến trình ghi + 4 tiến trình đọc)
 *
 * Writer i ghi các bản ghi 64 byte chứa toàn một chữ cái (A..D).
 * Reader đọc 64 byte mỗi lần và đếm số bản ghi theo từng chữ cái.
 * Phải đúng: mỗi lần đọc đủ 64 byte, 64 byte cùng một chữ cái,
 * và với mỗi chữ cái: số bản ghi đã ghi == số bản ghi đã đọc.
 */
struct shared {
	int done;           /* set to 1 when all writers have finished */
	long written[4];    /* records written per letter */
	long got[4][4];     /* records read: [reader][letter] */
	long bad[4];        /* torn or mixed records seen by each reader */
};

static void test_t17(int seconds)
{
	struct shared *sh = mmap(NULL, sizeof *sh, PROT_READ | PROT_WRITE,
				 MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	pid_t pids[8];
	char b[64];
	int i, j, fd, n, same;
	long got, badtotal;
	time_t end;

	printf("T17  write() tối đa 64 byte không xen kẽ; mỗi byte được đọc đúng một lần (chạy %d giây)\n", seconds);
	memset(sh, 0, sizeof *sh);

	for (i = 0; i < 4; i++) {           /* readers */
		pids[4 + i] = fork();
		if (pids[4 + i] == 0) {
			fd = open(DEV0, O_RDONLY | O_NONBLOCK);
			for (;;) {
				n = read(fd, b, 64);
				if (n == 64) {
					same = 1;
					for (j = 1; j < 64; j++)
						if (b[j] != b[0])
							same = 0;
					if (same && b[0] >= 'A' && b[0] <= 'D')
						sh->got[i][b[0] - 'A']++;
					else
						sh->bad[i]++;
				} else if (n > 0) {
					sh->bad[i]++;       /* short read */
				} else if (sh->done) {
					break;              /* empty and writers finished */
				} else {
					usleep(1000);       /* empty: try again soon */
				}
			}
			_exit(0);
		}
	}
	for (i = 0; i < 4; i++) {           /* writers */
		pids[i] = fork();
		if (pids[i] == 0) {
			fd = open(DEV0, O_WRONLY);
			memset(b, 'A' + i, 64);
			end = time(NULL) + seconds;
			while (time(NULL) < end)
				if (write(fd, b, 64) == 64)
					sh->written[i]++;
			_exit(0);
		}
	}
	for (i = 0; i < 4; i++)
		waitpid(pids[i], NULL, 0);          /* wait for the writers */
	sh->done = 1;
	for (i = 0; i < 4; i++)
		waitpid(pids[4 + i], NULL, 0);      /* then the readers */

	badtotal = 0;
	for (i = 0; i < 4; i++) {
		got = 0;
		for (j = 0; j < 4; j++)
			got += sh->got[j][i];
		printf("  letter %c: written %ld, read %ld\n", 'A' + i, sh->written[i], got);
		if (sh->written[i] != got)
			FAIL("T17 FAIL: letter %c lost or duplicated records\n", 'A' + i);
		badtotal += sh->bad[i];
	}
	if (badtotal)
		FAIL("T17 FAIL: %ld torn or mixed records\n", badtotal);
}

int main(int argc, char **argv)
{
	int seconds = argc > 1 ? atoi(argv[1]) : 60;
	int fd = open(DEV0, O_RDONLY | O_NONBLOCK);
	char b[4096];

	setvbuf(stdout, NULL, _IONBF, 0);
	fails = mmap(NULL, sizeof *fails, PROT_READ | PROT_WRITE,
		     MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	*fails = 0;
	if (fd < 0) {
		printf("cannot open %s - is the module loaded?\n", DEV0);
		return 1;
	}
	while (read(fd, b, sizeof b) > 0)   /* start with an empty buffer */
		;
	close(fd);

	RUN("T01", test_t01(), "đọc 4 byte được \"0123\", rồi 6 byte \"456789\", rồi -1 EAGAIN (byte đã bị xóa)");
	RUN("T02", test_t02(), "ghi 60 byte; đọc 30 được 30; đọc 1000 được 30 còn lại");
	RUN("T03", test_t03(), "read ngủ khi buffer rỗng (sau 1 s vẫn chưa xong), được đánh thức và nhận \"hello\"");
	RUN("T04", test_t04(), "buffer rỗng, không có writer: read trả về 0");
	RUN("T05", test_t05(), "đọc được 3 byte \"abc\" trước, rồi read trả về 0");
	RUN("T06", test_t06(), "write 10 byte trả về 10; write 200 byte trả về 64");
	RUN("T07", test_t07(), "write ngủ khi buffer đầy (sau 1 s vẫn chưa xong), tiếp tục sau khi đọc 64 byte, trả về 64");
	RUN("T09", test_t09(), "read O_NONBLOCK trên buffer rỗng trả về -1 EAGAIN");
	RUN("T10", test_t10(), "write O_NONBLOCK trên buffer đầy trả về -1 EAGAIN, không treo");
	RUN("T11", test_t11(), "read ngủ và write ngủ đều trả về -1 EINTR khi nhận SIGUSR1");
	RUN("T12", test_t12(), "read/write với con trỏ sai trả về -1 EFAULT; dữ liệu giữ nguyên, không lưu thêm byte nào");
	RUN("T13", test_t13(), "rỗng: ghi được; có dữ liệu: đọc và ghi được; đầy: chỉ đọc được; poll ngủ rồi thức khi có dữ liệu");
	RUN("T14", test_t14(), "lseek trả về -1 ESPIPE");
	RUN("T16", test_t16(), "sbpipe1 không thấy dữ liệu của sbpipe0, vẫn nhận dữ liệu khi sbpipe0 đầy");
	RUN("T17", test_t17(seconds), "4 writer + 4 reader: số bản ghi ghi = số bản ghi đọc theo từng chữ cái, không có bản ghi bị tách hoặc trộn");

	printf("SUMMARY: %d FAIL line(s) in total\n", *fails);
	printf("Now check dmesg for BUG / WARNING / Oops.\n");
	return 0;
}
