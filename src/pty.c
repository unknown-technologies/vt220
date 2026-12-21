#ifndef _WIN32
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <stdlib.h>
#include <fcntl.h>
#include <termios.h>
#include <poll.h>
#include <sys/wait.h>

#include "pty.h"

#define	USE_FORK

#ifdef USE_FORK
#include <sys/ioctl.h>
#include <sys/uio.h>
#else
#include <spawn.h>
#endif

/* GENERAL TODO: Should a child be reparented when this PTY class exits? Or
 * should it kill the child instead? */

void PTYInit(PTY* pty)
{
	memset(pty, 0, sizeof(PTY));
	pty->master = -1;
	pty->pid = -1;
}

#ifdef USE_FORK
static inline void PTYiChildError(const char* msg)
{
	const char* error = strerrordesc_np(errno);

	/* this casts away the const modifier of the strings but writev treats it as const anyway */
	const struct iovec vec[] = {
		{ .iov_base = (void*) msg,   .iov_len = strlen(msg) },
		{ .iov_base = (void*) ": ",  .iov_len = 2 },
		{ .iov_base = (void*) error, .iov_len = strlen(error) },
		{ .iov_base = (void*) "\n",  .iov_len = 1 }
	};

	/* writev is not required to be async-signal-safe but it is a syscall
	 * on Linux and implemented in exactly the same way as write in glibc
	 * so in practice it is async-signal-safe on Linux/glibc. */
	if(writev(STDERR_FILENO, vec, 4) == -1) {
		/* Error, but what could we do here anyway? */
	}
}
#endif

bool PTYOpen(PTY* pty, char* const* argv, char* const* envp)
{
	/* reset buffers */
	pty->bufsz = 0;
	pty->bufrd = 0;
	pty->read_ptr = 0;
	pty->write_ptr = 0;
	pty->count = 0;

	pty->master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
	if(pty->master == -1) {
		PTYError(pty, "posix_openpt");
		return false;
	}

	/* make master pty nonblocking */
	int fl = fcntl(pty->master, F_GETFL);
	if(fl == -1) {
		PTYError(pty, "fcntl");
		close(pty->master);
		pty->master = -1;
		return false;
	}
	if(fcntl(pty->master, F_SETFL, fl | O_NONBLOCK)) {
		PTYError(pty, "fcntl");
		close(pty->master);
		pty->master = -1;
		return false;
	}

	if(grantpt(pty->master) == -1) {
		PTYError(pty, "grantpt");
		close(pty->master);
		pty->master = -1;
		return false;
	}

	if(unlockpt(pty->master) == -1) {
		PTYError(pty, "unlockpt");
		close(pty->master);
		pty->master = -1;
		return false;
	}

#ifndef USE_FORK
	char* slave_filename = ptsname(pty->master);
	if(!slave_filename) {
		PTYError(pty, "ptsname");
		close(pty->master);
		pty->master = -1;
		return false;
	}

	int slave = open(slave_filename, O_RDWR);
	if(slave == -1) {
		PTYError(pty, "open");
		close(pty->master);
		pty->master = -1;
		return false;
	}

	struct termios ttyattrs;
	if(tcgetattr(slave, &ttyattrs)) {
		PTYError(pty, "tcgetattr");
		close(slave);
		close(pty->master);
		pty->master = -1;
		return false;
	}

	ttyattrs.c_lflag |= ECHO;

	if(tcsetattr(slave, TCSANOW, &ttyattrs)) {
		PTYError(pty, "tcsetattr");
		close(slave);
		close(pty->master);
		pty->master = -1;
		return false;
	}

	posix_spawn_file_actions_t fd_actions;
	posix_spawn_file_actions_init(&fd_actions);
	posix_spawn_file_actions_adddup2(&fd_actions, slave, STDIN_FILENO);
	posix_spawn_file_actions_adddup2(&fd_actions, slave, STDOUT_FILENO);
	posix_spawn_file_actions_adddup2(&fd_actions, slave, STDERR_FILENO);

	/* close master and original slave fd in child */
	posix_spawn_file_actions_addclose(&fd_actions, pty->master);
	posix_spawn_file_actions_addclose(&fd_actions, slave);

	posix_spawnattr_t attrs;
	posix_spawnattr_init(&attrs);
	posix_spawnattr_setflags(&attrs, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&attrs, 0);
#endif

	size_t envcnt = 0;
	for(char* const* env = envp; *env; env++) {
		envcnt++;
	}
	envcnt += 2;

	char** env = (char**) malloc(envcnt * sizeof(char*));
	if(!env) {
		PTYError(pty, "malloc");
#ifndef USE_FORK
		close(slave);
#endif
		close(pty->master);
		pty->master = -1;
		return false;
	}

	memset(env, 0, envcnt * sizeof(char*));
	char** d = env;
	for(char* const* p = envp; *p; p++) {
		if(!strncmp(*p, "LANG=", 5)) {
			/* special handling: avoid UTF-8 languages */
			if(strstr(*p, "UTF-8")) {
				*(d++) = "LANG=C";
			} else {
				*(d++) = *p;
			}
		} else if(strncmp(*p, "TERM=", 5)) {
			*(d++) = *p;
		}
	}
	*(d++) = "TERM=vt220";
	*(d++) = NULL;

#ifndef USE_FORK
	if(posix_spawnp(&pty->pid, *argv, &fd_actions, &attrs, argv, env)) {
		PTYError(pty, "posix_spawnp");
		free(env);
		close(slave);
		close(pty->master);
		pty->master = -1;
		return false;
	}
#else
	/* this must happen before fork since it is not async-signals-safe */
	char* slave_filename = ptsname(pty->master);
	if(!slave_filename) {
		PTYError(pty, "ptsname");
		free(env);
		close(pty->master);
		pty->master = -1;
		return false;
	}

	pid_t pid = fork();
	if(pid == -1) {
		PTYError(pty, "fork");
		free(env);
		close(pty->master);
		pty->master = -1;
		return false;
	} else if(pid) {
		/* parent */
		pty->pid = pid;
#ifdef DEBUG
		printf("[PTY] child process PID is %d\n", pty->pid);
#endif
	} else {
		/* child */
		if(setsid() == (pid_t) -1) {
			PTYiChildError("setsid");
			_Exit(1);
		}

		int slave = open(slave_filename, O_RDWR | O_CLOEXEC);
		if(slave == -1) {
			PTYiChildError("open");
			_Exit(1);
		}

		struct termios ttyattrs;
		if(tcgetattr(slave, &ttyattrs)) {
			PTYiChildError("tcgetattr");
			_Exit(1);
		}

		/* make sure echo is enabled */
		ttyattrs.c_lflag |= ECHO;

		if(tcsetattr(slave, TCSANOW, &ttyattrs)) {
			PTYiChildError("tcsetattr");
			_Exit(1);
		}

		if(dup2(slave, STDIN_FILENO) == -1) {
			PTYiChildError("dup2");
			_Exit(1);
		}
		if(dup2(slave, STDOUT_FILENO) == -1) {
			PTYiChildError("dup2");
			_Exit(1);
		}
		if(dup2(slave, STDERR_FILENO) == -1) {
			PTYiChildError("dup2");
			_Exit(1);
		}

		/* make stderr the controlling terminal */
		if(ioctl(2, TIOCSCTTY, 0) == -1) {
			PTYiChildError("ioctl");
			_Exit(1);
		}

		/* close all other FDs */
		closefrom(3);

		/* now run the final program */
		if(execve(*argv, argv, env) == -1) {
			PTYiChildError("execve");
			_Exit(1);
		}
	}
#endif

	free(env);

#ifndef USE_FORK
	close(slave);
#endif

	return true;
}

void PTYRxString(PTY* pty, const char* s)
{
	if(pty->rx) {
		for(; *s; s++) {
			pty->rx(pty->userdata, *s);
		}
	}
}

void PTYRxError(PTY* pty, const char* what, const char* msg)
{
	PTYRxString(pty, what);
	PTYRxString(pty, " failed: ");
	PTYRxString(pty, msg);
	PTYRxString(pty, "\r\n");

	printf("[PTY] %s failed: %s\n", what, msg);
}

void PTYError(PTY* pty, const char* what)
{
	char* msg = strerror(errno);
	PTYRxError(pty, what, msg);
}

void PTYEnqueueTX(PTY* pty, unsigned char c)
{
	if(pty->count >= PTY_TX_BUFFER_SIZE) {
		/* the TX buffer is full; drop this byte */
#ifdef DEBUG
		printf("[PTY] TX buffer full, dropping c=0x%02X\n", c);
#endif
		return;
	}

	pty->count++;
	pty->txbuf[pty->write_ptr++] = c;
	pty->write_ptr %= PTY_TX_BUFFER_SIZE;
}

int PTYDrainTX(PTY* pty)
{
	if(pty->master == -1) {
		return 0;
	}

	while(pty->count > 0) {
		unsigned char ch = pty->txbuf[pty->read_ptr];

		if(write(pty->master, &ch, 1) == -1) {
			if(errno == EWOULDBLOCK || errno == EINTR) {
				/* buffer full or we got interrupted by a signal, try again in the next tick */
				return 0;
			}

			PTYError(pty, "write");
			PTYClose(pty);

			return 0;
		} else {
			pty->read_ptr = (pty->read_ptr + 1) % PTY_TX_BUFFER_SIZE;
			pty->count--;
		}
	}

	return 1;
}

void PTYSend(PTY* pty, unsigned char c)
{
	if(pty->master == -1) {
		return;
	}

	if(pty->count > 0) {
		if(!PTYDrainTX(pty)) {
			PTYEnqueueTX(pty, c);
			return;
		}
	}

	if(write(pty->master, &c, 1) == -1) {
		if(errno == EWOULDBLOCK) {
			/* the PTY's TX queue is full, put this byte into our own queue */
			PTYEnqueueTX(pty, c);
			return;
		} else if(errno == EINTR) {
			/* write got interrupted by a signal, put this byte into the queue */
			PTYEnqueueTX(pty, c);
			return;
		}

		PTYError(pty, "write");
		PTYClose(pty);
	}
}

/* This is a poor man's emulation of a BREAK: just send SIGINT to the
 * current foreground process, since there is no real tcsendbreak on a
 * PTY on Linux. A real BREAK would most likely be interpreted via
 * BRKINT as a SIGINT for the foreground process. */
void PTYBreak(PTY* pty)
{
	if(pty->master == -1) {
		return;
	}

	pid_t pid = tcgetpgrp(pty->master);
	if(pid > 1) {
		killpg(pid, SIGINT);
	}
}

void PTYCheckExit(PTY* pty)
{
	int status;
	int result = waitpid(pty->pid, &status, WNOHANG);
	if(result == -1) {
		PTYError(pty, "waitpid");
		PTYClose(pty);
	} else if(result == 0) {
		/* process didn't exit so far */
		return;
	} else if(WIFEXITED(status)) {
		char* p = (char*) pty->buf;
		sprintf(p, "process exited with status %d\r\n", WEXITSTATUS(status));
		PTYRxString(pty, p);
		close(pty->master);
		pty->master = -1;
		pty->pid = -1;
	} else if(WIFSIGNALED(status)) {
		char* p = (char*) pty->buf;
		char* signame = strsignal(WTERMSIG(status));
		if(WCOREDUMP(status)) {
			sprintf(p, "process terminated by signal: %s (core dumped)\r\n", signame);
		} else {
			sprintf(p, "process terminated by signal: %s\r\n", signame);
		}
		PTYRxString(pty, p);
		close(pty->master);
		pty->master = -1;
		pty->pid = -1;
	}
}

void PTYReapAll(PTY* pty)
{
	int status;
	pid_t result = waitpid(-1, &status, WNOHANG);
	if(result == -1) {
		if(errno != ECHILD) {
			PTYError(pty, "waitpid");
		}
	} else if(result == 0) {
		/* process didn't exit so far */
		return;
	} else if(result == pty->pid) {
		if(WIFEXITED(status)) {
			char* p = (char*) pty->buf;
			sprintf(p, "process exited with status %d\r\n", WEXITSTATUS(status));
			PTYRxString(pty, p);
			close(pty->master);
			pty->master = -1;
			pty->pid = -1;
		} else if(WIFSIGNALED(status)) {
			char* p = (char*) pty->buf;
			char* signame = strsignal(WTERMSIG(status));
			if(WCOREDUMP(status)) {
				sprintf(p, "process terminated by signal: %s (core dumped)\r\n", signame);
			} else {
				sprintf(p, "process terminated by signal: %s\r\n", signame);
			}
			PTYRxString(pty, p);
			close(pty->master);
			pty->master = -1;
			pty->pid = -1;
		}
	}
}

void PTYPoll(PTY* pty)
{
	PTYDrainTX(pty);

	if(pty->rxe && pty->rx) {
		while(pty->bufrd < pty->bufsz) {
			if(pty->rxe(pty->userdata)) {
				pty->rx(pty->userdata, pty->buf[pty->bufrd++]);
			} else {
				break;
			}
		}
		if(pty->bufrd >= pty->bufsz) {
			pty->bufrd = 0;
			pty->bufsz = 0;
		} else {
			return;
		}
	}

	struct pollfd fds = {
		.fd = pty->master,
		.events = POLLIN | POLLHUP
	};

	if(pty->master == -1 || pty->pid == -1) {
		return;
	}

	/* input has priority, only when all input was processed, we care about HUP */
	int result = poll(&fds, 1, 0);
	if(result == -1) {
		if(errno == EINTR) {
			return;
		}
		PTYError(pty, "poll");
		close(pty->master);
		pty->master = -1;
	} else if(fds.revents & POLLIN) {
		ssize_t n = read(pty->master, pty->buf, PTY_BUFFER_SIZE);
		if(n == -1) {
			if(errno == EWOULDBLOCK) {
				/* this should never happen, but it did happen. Ignore it */
				return;
			} else if(errno == EINTR) {
				/* our read got interrupted by a signal, ignore this too */
				return;
			} else if(errno == EIO) {
				/* did the child die? */
				PTYCheckExit(pty);
				return;
			}
			PTYError(pty, "read");
			close(pty->master);
			pty->master = -1;
		} else if(n > 0 && pty->rx) {
			if(pty->rxe) {
				pty->bufsz = n;
				pty->bufrd = 0;
				while(pty->bufrd < pty->bufsz) {
					if(pty->rxe(pty->userdata)) {
						pty->rx(pty->userdata, pty->buf[pty->bufrd++]);
					} else {
						break;
					}
				}
			} else {
				for(ssize_t i = 0; i < n; i++) {
					pty->rx(pty->userdata, pty->buf[i]);
				}
			}
		}
	} else if(fds.revents & POLLHUP) {
		/* NOTE: PTYCheckExit does NOT clear the HUP bit, so we will
		 * check this forever until the child exited */
		PTYCheckExit(pty);
	}
}

void PTYResize(PTY* pty, unsigned int width, unsigned int height)
{
	struct winsize ws = {
		.ws_col = width,
		.ws_row = height
	};

	if(pty->master == -1 || pty->pid == -1) {
		return;
	}

	if(ioctl(pty->master, TIOCSWINSZ, &ws) == -1) {
		printf("[PTY] failed to set console window size: %s\n", strerror(errno));
		return;
	}

	if(kill(pty->pid, SIGWINCH) == -1) {
		/* If our child process is running as a different user (for
		 * example if it is a SETUID program), we cannot send the
		 * SIGWINCH signal. Just ignore this error, since the ioctl
		 * might be enough already. */
		if(errno != EPERM) {
			printf("[PTY] failed to send SIGWINCH: %s\n", strerror(errno));
		}
	}
}

/* The waidpid(..., WNOHANG) means it will most likely not get the child at
 * this point because kill takes some time. As a result, it is absolutely
 * essential to regularly keep calling PTYReapAll afterwards. This also means
 * there will be NO proper "process exited" message on the VT! */
void PTYClose(PTY* pty)
{
	if(pty->pid != -1) {
		if(kill(pty->pid, SIGKILL) == -1) {
			int err = errno;
			printf("[PTY] failed to send SIGKILL: %s\n", strerror(err));
			PTYRxString(pty, "\r\nFailed to kill process: ");
			PTYRxString(pty, strerror(err));
		} else {
			int status;
			int result = waitpid(pty->pid, &status, WNOHANG);
			if(result == -1) {
				printf("[PTY] waitpid failed: %s\n", strerror(errno));
			} else if(result == 0) {
				printf("[PTY] waitpid failed because child did not exit yet\n");
			}

			PTYRxString(pty, "\r\nProcess killed");
		}

		pty->pid = -1;
	}

	if(pty->master != -1) {
		close(pty->master);
		pty->master = -1;
	}
}

bool PTYIsAlive(PTY* pty)
{
	return pty->master != -1 && pty->pid != -1;
}

void PTYSetUserData(PTY* pty, void* userdata)
{
	pty->userdata = userdata;
}
#endif
