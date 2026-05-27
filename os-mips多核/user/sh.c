#include <lib.h>

#define LINE_MAX 128

static int cons_fd;

static int readline(char *buf, int max)
{
	int n = 0;
	char ch;

	while (n + 1 < max) {
		int r = read(cons_fd, &ch, 1);
		if (r <= 0) {
			return r;
		}
		if (ch == '\r' || ch == '\n') {
			break;
		}
		if ((ch == '\b' || ch == 0x7f) && n > 0) {
			n--;
			continue;
		}
		buf[n++] = ch;
	}
	buf[n] = 0;
	return n;
}

static char *skip_spaces(char *s)
{
	while (*s == ' ' || *s == '\t') {
		s++;
	}
	return s;
}

static int starts_with(const char *s, const char *prefix)
{
	while (*prefix) {
		if (*s++ != *prefix++) {
			return 0;
		}
	}
	return 1;
}

static void cat_file(const char *path)
{
	char buf[256];
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		printf("cat: cannot open %s: %d\n", path, fd);
		return;
	}
	while (1) {
		int n = read(fd, buf, sizeof(buf));
		if (n < 0) {
			printf("cat: read %s: %d\n", path, n);
			break;
		}
		if (n == 0) {
			break;
		}
		write(cons_fd, buf, n);
	}
	close(fd);
}

static void builtin_ls(void)
{
	printf("/motd\n/newmotd\n");
}

static void run_command(char *line)
{
	char *cmd = skip_spaces(line);
	if (*cmd == 0) {
		return;
	}
	if (strcmp(cmd, "help") == 0) {
		printf("help ls cat echo halt\n");
	} else if (strcmp(cmd, "ls") == 0) {
		builtin_ls();
	} else if (starts_with(cmd, "cat ")) {
		cat_file(skip_spaces(cmd + 4));
	} else if (starts_with(cmd, "echo")) {
		printf("%s\n", skip_spaces(cmd + 4));
	} else if (strcmp(cmd, "halt") == 0) {
		printf("shell halt\n");
		syscall_env_destroy(0);
		while (1) {
			syscall_yield();
		}
	} else {
		printf("unknown command: %s\n", cmd);
	}
}

int main(void)
{
	char line[LINE_MAX];

	cons_fd = opencons();
	if (cons_fd < 0) {
		user_panic("opencons: %d", cons_fd);
	}
	if (cons_fd != 0) {
		dup(cons_fd, 0);
	}
	dup(cons_fd, 1);
	printf("MOS shell ready. Type 'help'.\n");
	while (1) {
		printf("MOS> ");
		int r = readline(line, sizeof(line));
		if (r < 0) {
			printf("readline: %d\n", r);
			continue;
		}
		if (r == 0) {
			continue;
		}
		run_command(line);
	}
}
