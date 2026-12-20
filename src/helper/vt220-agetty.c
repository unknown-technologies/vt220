#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <grp.h>

int main(void)
{
	/* close all file descriptors except stdin/stdout/stderr */
	closefrom(3);

	/* check if we are attached to a TTY on stdin/stdout/stderr */
	if(!isatty(0) || !isatty(1) || !isatty(2)) {
		printf("Not a TTY!\n");
		fflush(stdout);
		exit(1);
	}

	/* drop set all supplementary groups */
	if(setgroups(0, NULL) == -1) {
		/* this is not fatal but notify the user anyway */
		printf("setgroups failed: %s\n", strerror(errno));
		fflush(stdout);
	}

	if(setreuid(0, 0) == -1) {
		/* this is not fatal but agetty will probably not work correctly either */
		printf("setreuid failed: %s\n", strerror(errno));
		fflush(stdout);
	}

	char* argv[] = { "/bin/agetty", "-8", "-s", "--local-line", "--noreset", "--noclear", "-", "vt220", NULL };
	char* envp[] = { NULL };

	if(execve(*argv, argv, envp) == -1) {
		printf("execve failed: %s\n", strerror(errno));
		return 1;
	}

	return 0;
}
