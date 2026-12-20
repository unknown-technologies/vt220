#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <GLFW/glfw3.h>

#include <math.h>

#include <signal.h>
#include <unistd.h>
#include <errno.h>
#ifndef _WIN32
#include <pwd.h>
#endif
#include <sys/types.h>
#include <sys/time.h>
#include <time.h>

#include "types.h"
#include "error.h"
#include "vt.h"
#include "config.h"
#include "renderer.h"
#include "telnet.h"
#ifndef _WIN32
#include "pty.h"
#include "tty.h"
#endif

#ifdef USE_SSH
#include "ssh.h"
#endif

#define	FPS			60

#define	SCREEN_WIDTH		800
#define	SCREEN_HEIGHT		480

#define	MODE_LOCAL		0
#define	MODE_TELNET		1
#define	MODE_PTY		2
#define	MODE_TTY		3
#ifdef USE_SSH
#define	MODE_SSH		4
#endif

static bool enable_glow = true;
static int mode = MODE_LOCAL;
static bool is_fullscreen = false;

static int screen_width;
static int screen_height;

static int window_width = SCREEN_WIDTH;

static int window_pos_x;
static int window_pos_y;

static GLFWwindow* window;

static VT220 vt;
static VTRenderer renderer;
static TELNET telnet;
#ifndef _WIN32
static PTY pty;
static TTY tty;
#endif
#ifdef USE_SSH
static SSH ssh;
#endif

static unsigned long current_time = 0;

#ifdef _WIN32
PFNGLGENFRAMEBUFFERSPROC	glGenFramebuffers;
PFNGLBINDFRAMEBUFFERPROC	glBindFramebuffer;
PFNGLFRAMEBUFFERTEXTURE2DPROC	glFramebufferTexture2D;
PFNGLCHECKFRAMEBUFFERSTATUSPROC	glCheckFramebufferStatus;
PFNGLGETSTRINGIPROC		glGetStringi;
PFNGLGETUNIFORMLOCATIONPROC	glGetUniformLocation;
PFNGLUSEPROGRAMPROC		glUseProgram;
PFNGLACTIVETEXTUREPROC		glActiveTexture;
PFNGLUNIFORM1IPROC		glUniform1i;
PFNGLUNIFORM1UIPROC		glUniform1ui;
PFNGLUNIFORM2UIPROC		glUniform2ui;
PFNGLUNIFORM1FPROC		glUniform1f;
PFNGLUNIFORM2FPROC		glUniform2f;
PFNGLUNIFORM3FVPROC		glUniform3fv;
PFNGLGENBUFFERSPROC		glGenBuffers;
PFNGLBINDBUFFERPROC		glBindBuffer;
PFNGLBUFFERDATAPROC		glBufferData;
PFNGLGENVERTEXARRAYSPROC	glGenVertexArrays;
PFNGLBINDVERTEXARRAYPROC	glBindVertexArray;
PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
PFNGLVERTEXATTRIBPOINTERPROC	glVertexAttribPointer;
PFNGLCREATESHADERPROC		glCreateShader;
PFNGLSHADERSOURCEPROC		glShaderSource;
PFNGLCOMPILESHADERPROC		glCompileShader;
PFNGLGETSHADERIVPROC		glGetShaderiv;
PFNGLGETSHADERINFOLOGPROC	glGetShaderInfoLog;
PFNGLDELETESHADERPROC		glDeleteShaderProc;
PFNGLCREATEPROGRAMPROC		glCreateProgram;
PFNGLATTACHSHADERPROC		glAttachShader;
PFNGLLINKPROGRAMPROC		glLinkProgram;
PFNGLGETPROGRAMIVPROC		glGetProgramiv;
PFNGLGETPROGRAMINFOLOGPROC	glGetProgramInfoLog;
PFNGLDETACHSHADERPROC		glDetachShader;
PFNGLDELETESHADERPROC		glDeleteShader;
PFNGLDELETEPROGRAMPROC		glDeleteProgram;

static void load_gl_extensions(void)
{
	glGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)wglGetProcAddress("glGenFramebuffers");
	glBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)wglGetProcAddress("glBindFramebuffer");
	glFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)wglGetProcAddress("glFramebufferTexture2D");
	glCheckFramebufferStatus = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)wglGetProcAddress("glCheckFramebufferStatus");
	glGetStringi = (PFNGLGETSTRINGIPROC)wglGetProcAddress("glGetStringi");
	glGetUniformLocation = (PFNGLGETUNIFORMLOCATIONPROC)wglGetProcAddress("glGetUniformLocation");
	glUseProgram = (PFNGLUSEPROGRAMPROC)wglGetProcAddress("glUseProgram");
	glActiveTexture = (PFNGLACTIVETEXTUREPROC)wglGetProcAddress("glActiveTexture");
	glUniform1i = (PFNGLUNIFORM1IPROC)wglGetProcAddress("glUniform1i");
	glUniform1ui = (PFNGLUNIFORM1UIPROC)wglGetProcAddress("glUniform1ui");
	glUniform2ui = (PFNGLUNIFORM2UIPROC)wglGetProcAddress("glUniform2ui");
	glUniform1f = (PFNGLUNIFORM1FPROC)wglGetProcAddress("glUniform1f");
	glUniform2f = (PFNGLUNIFORM2FPROC)wglGetProcAddress("glUniform2f");
	glUniform3fv = (PFNGLUNIFORM3FVPROC)wglGetProcAddress("glUniform3fv");
	glGenBuffers = (PFNGLGENBUFFERSPROC)wglGetProcAddress("glGenBuffers");
	glBindBuffer = (PFNGLBINDBUFFERPROC)wglGetProcAddress("glBindBuffer");
	glBufferData = (PFNGLBUFFERDATAPROC)wglGetProcAddress("glBufferData");
	glGenVertexArrays = (PFNGLGENVERTEXARRAYSPROC)wglGetProcAddress("glGenVertexArrays");
	glBindVertexArray = (PFNGLBINDVERTEXARRAYPROC)wglGetProcAddress("glBindVertexArray");
	glEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)wglGetProcAddress("glEnableVertexAttribArray");
	glVertexAttribPointer = (PFNGLVERTEXATTRIBPOINTERPROC)wglGetProcAddress("glVertexAttribPointer");
	glCreateShader = (PFNGLCREATESHADERPROC)wglGetProcAddress("glCreateShader");
	glShaderSource = (PFNGLSHADERSOURCEPROC)wglGetProcAddress("glShaderSource");
	glCompileShader = (PFNGLCOMPILESHADERPROC)wglGetProcAddress("glCompileShader");
	glGetShaderiv = (PFNGLGETSHADERIVPROC)wglGetProcAddress("glGetShaderiv");
	glGetShaderInfoLog = (PFNGLGETSHADERINFOLOGPROC)wglGetProcAddress("glGetShaderInfoLog");
	glDeleteShaderProc = (PFNGLDELETESHADERPROC)wglGetProcAddress("glDeleteShader");
	glCreateProgram = (PFNGLCREATEPROGRAMPROC)wglGetProcAddress("glCreateProgram");
	glAttachShader = (PFNGLATTACHSHADERPROC)wglGetProcAddress("glAttachShader");
	glLinkProgram = (PFNGLLINKPROGRAMPROC)wglGetProcAddress("glLinkProgram");
	glGetProgramiv = (PFNGLGETPROGRAMIVPROC)wglGetProcAddress("glGetProgramiv");
	glGetProgramInfoLog = (PFNGLGETPROGRAMINFOLOGPROC)wglGetProcAddress("glGetProgramInfoLog");
	glDetachShader = (PFNGLDETACHSHADERPROC)wglGetProcAddress("glDetachShader");
	glDeleteShader = (PFNGLDELETESHADERPROC)wglGetProcAddress("glDeleteShader");
	glDeleteProgram = (PFNGLDELETEPROGRAMPROC)wglGetProcAddress("glDeleteProgram");
}
#endif

static unsigned long long get_time(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long) t.tv_sec * 1000uLL + t.tv_nsec / 1000000uLL;
}

void process(void)
{
	unsigned long long now = get_time();

	unsigned long dt = (unsigned long) (now - current_time);
	if(dt > 1000) {
		/* more than one second? Act as if it was only one second */
		dt = 1000;
	}

	switch(mode) {
		case MODE_TELNET:
			TELNETPoll(&telnet);
			break;
#ifndef _WIN32
		case MODE_PTY:
			PTYPoll(&pty);
			break;
		case MODE_TTY:
			TTYPoll(&tty);
			break;
#endif
#ifdef USE_SSH
		case MODE_SSH:
			SSHPoll(&ssh);
			break;
#endif
	}

	VT220Process(&vt, dt);
	VTProcess(&renderer, dt);

	current_time = now;
}

static int get_monitor(GLFWmonitor** monitor, GLFWwindow* window)
{
	int window_x;
	int window_y;

	glfwGetWindowPos(window, &window_x, &window_y);

	int window_w;
	int window_h;

	glfwGetWindowSize(window, &window_w, &window_h);

	int monitor_count;
	GLFWmonitor** monitors = glfwGetMonitors(&monitor_count);

	int window_x1 = window_x + window_w;
	int window_y1 = window_y + window_h;

	int max_overlap = 0;
	GLFWmonitor* closest = NULL;

	for(int i = 0; i < monitor_count; i++) {
		GLFWmonitor* mon = monitors[i];

		int pos_x;
		int pos_y;

		glfwGetMonitorPos(mon, &pos_x, &pos_y);

		const GLFWvidmode* mode = glfwGetVideoMode(mon);

		int pos_x1 = pos_x + mode->width;
		int pos_y1 = pos_y + mode->height;

		/* overlap? */
		if(!(
			(window_x1 < pos_x) ||
			(window_x > pos_x1) ||
			(window_y < pos_y) ||
			(window_y > pos_y1)
		)) {
			int overlap_w = 0;
			int overlap_h = 0;

			/* x, width */
			if(window_x < pos_x) {
				if(window_x1 < pos_x1) {
					overlap_w = window_x1 - pos_x;
				} else {
					overlap_w = mode->width;
				}
			} else {
				if(pos_x1 < window_x1) {
					overlap_w = pos_x1 - window_x;
				} else {
					overlap_w = window_w;
				}
			}

			/* y, height */
			if(window_y < pos_y) {
				if(window_y1 < pos_y1) {
					overlap_h = window_y1 - pos_y;
				} else {
					overlap_h = mode->height;
				}
			} else {
				if(pos_y1 < window_y1) {
					overlap_h = pos_y1 - window_y;
				} else {
					overlap_h = window_h;
				}
			}

			int overlap = overlap_w * overlap_h;
			if (overlap > max_overlap) {
				closest = monitors[i];
				max_overlap = overlap;
			}
		}
	}

	if(closest) {
		*monitor = closest;
		return 1;
	} else {
		return 0;
	}
}

static void enter_fullscreen(GLFWwindow* window)
{
	glfwGetWindowPos(window, &window_pos_x, &window_pos_y);

	GLFWmonitor* mon;
	if(get_monitor(&mon, window)) {
		int pos_x;
		int pos_y;

		glfwGetMonitorPos(mon, &pos_x, &pos_y);
		const GLFWvidmode* mode = glfwGetVideoMode(mon);

		glfwSetWindowAttrib(window, GLFW_RESIZABLE, GLFW_FALSE);
		glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
		glfwSetWindowAttrib(window, GLFW_FLOATING, GLFW_TRUE);

		glfwSetWindowPos(window, pos_x, pos_y);
		glfwSetWindowSize(window, mode->width, mode->height);

		glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);

		is_fullscreen = true;
	}
}

static void exit_fullscreen(GLFWwindow* window)
{
	glfwSetWindowAttrib(window, GLFW_RESIZABLE, GLFW_TRUE);
	glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_TRUE);
	glfwSetWindowAttrib(window, GLFW_FLOATING, GLFW_FALSE);

	glfwSetWindowSize(window, window_width, SCREEN_HEIGHT);
	glfwSetWindowPos(window, window_pos_x, window_pos_y);

	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

	is_fullscreen = false;
}

static void toggle_fullscreen(GLFWwindow* window)
{
	if(is_fullscreen) {
		exit_fullscreen(window);
	} else {
		enter_fullscreen(window);
	}

	glfwSwapInterval(1);
}

void key_handler(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	(void) scancode; /* no need for the scancode here */

	if(action == GLFW_PRESS) {
		switch(key) {
			case GLFW_KEY_F4:
				if(mods & (GLFW_MOD_CONTROL | GLFW_MOD_ALT)) {
					VT220KeyboardKeyDown(&vt, key);
				} else {
					toggle_fullscreen(window);
				}
				break;
			default:
				VT220KeyboardKeyDown(&vt, key);
				break;
		}
	} else if(action == GLFW_RELEASE) {
		/* One might wonder why F4 has no special handling here: since
		 * only F4 without modifiers is intercepted, this could result
		 * in a situation where the modifier is released before F4 is
		 * released. This would casue a stuck F4 key. Therefore, all
		 * keys are always released here. */
		VT220KeyboardKeyUp(&vt, key);
	}
}

void char_handler(GLFWwindow* window, unsigned int code)
{
	(void) window; /* no need for the window here */
	VT220KeyboardChar(&vt, code);
}

static void error_handler(int error, const char* description)
{
	printf("Error 0x%X: %s\n", error, description);
}

void loopback_ch(unsigned char c)
{
	/* ignore XON/XOFF */
	if(c == DC1 || c == DC3) {
		return;
	}

	putc(c, stdout);
	fflush(stdout);

	VT220Receive(&vt, c);
}

#ifdef HAS_PRINTER
void printer_ch(unsigned char c)
{
	fputc(c, stdout);
}
#endif

void display_func(void)
{
	GL_ERROR();
	process();

	VTRender(&renderer, screen_width, screen_height);
	GL_ERROR();
}

static void vt_rx(void* ptr, unsigned char c)
{
	(void) ptr;
	VT220Receive(&vt, c);
}

static bool vt_rxe(void* ptr)
{
	(void) ptr;
	return VT220CanReceive(&vt);
}

#ifndef _WIN32
static void vt_rx_pty(void* ptr, unsigned char c)
{
	(void) ptr;
	VT220Receive(&vt, c);
}

static bool vt_rxe_pty(void* ptr)
{
	(void) ptr;
	return VT220CanReceive(&vt);
}
#endif

static void vt_flowcontrol_nop(bool start)
{
	(void) start;
}

static void telnet_tx(unsigned char c)
{
	TELNETSend(&telnet, c);
}

static void telnet_brk(void)
{
	TELNETBreak(&telnet);
}

static void resize(unsigned int width, unsigned int height)
{
	(void) height; /* height is not necessary here */

	window_width = width == 132 ? (9 * 132) : (10 * 80);
	if(!is_fullscreen) {
		glfwSetWindowSize(window, window_width, SCREEN_HEIGHT);
	}
}

static void telnet_resize(unsigned int width, unsigned int height)
{
	resize(width, height);
	TELNETResize(&telnet, width, height);
}

#ifndef _WIN32
static void pty_tx(unsigned char c)
{
	PTYSend(&pty, c);
}

static void pty_brk(void)
{
	PTYBreak(&pty);
}

static void pty_resize(unsigned int width, unsigned int height)
{
	resize(width, height);
	PTYResize(&pty, width, height);
}

static void tty_tx(unsigned char c)
{
	TTYSend(&tty, c);
}

static void tty_brk(void)
{
	TTYBreak(&tty);
}

static void tty_resize(unsigned int width, unsigned int height)
{
	resize(width, height);
	TTYResize(&tty, width, height);
}

static void tty_update_baudrate(unsigned int rx, unsigned int tx)
{
	TTYSetBaudRate(&tty, rx, tx);
}

static void tty_update_flowcontrol(bool enable)
{
	TTYSetFlowControl(&tty, enable);
}

static void tty_update_format(unsigned int format, unsigned int stopbits)
{
	unsigned int data;
	unsigned int stop = stopbits == VT220_COMM_2_STOP_BITS ? 2 : 1;
	unsigned int parity;

	switch(format) {
		default:
		case VT220_COMM_8BIT_NO_PARITY:
			data = 8;
			parity = TTY_PARITY_NONE;
			break;
		case VT220_COMM_8BIT_EVEN_PARITY:
			data = 8;
			parity = TTY_PARITY_EVEN;
			break;
		case VT220_COMM_8BIT_ODD_PARITY:
			data = 8;
			parity = TTY_PARITY_ODD;
			break;
		case VT220_COMM_7BIT_NO_PARITY:
			data = 7;
			parity = TTY_PARITY_NONE;
			break;
		case VT220_COMM_7BIT_EVEN_PARITY:
			data = 7;
			parity = TTY_PARITY_EVEN;
			break;
		case VT220_COMM_7BIT_ODD_PARITY:
			data = 7;
			parity = TTY_PARITY_ODD;
			break;
		case VT220_COMM_7BIT_MARK_PARITY:
			data = 7;
			parity = TTY_PARITY_MARK;
			break;
		case VT220_COMM_7BIT_SPACE_PARITY:
			data = 7;
			parity = TTY_PARITY_SPACE;
			break;
		case VT220_COMM_7BIT_EVEN_PARITY_NO_CHECK:
			data = 7;
			parity = TTY_PARITY_EVEN_NOCHK;
			break;
		case VT220_COMM_7BIT_ODD_PARITY_NO_CHECK:
			data = 7;
			parity = TTY_PARITY_ODD_NOCHK;
			break;
		case VT220_COMM_8BIT_EVEN_PARITY_NO_CHECK:
			data = 8;
			parity = TTY_PARITY_EVEN_NOCHK;
			break;
		case VT220_COMM_8BIT_ODD_PARITY_NO_CHECK:
			data = 8;
			parity = TTY_PARITY_ODD_NOCHK;
			break;
	}

	TTYSetFormat(&tty, data, stop, parity);
}
#endif

#ifdef USE_SSH
static void ssh_tx(unsigned char c)
{
	SSHSend(&ssh, c);
}

static void ssh_brk(void)
{
	SSHBreak(&ssh);
}

static void ssh_resize(unsigned int width, unsigned int height)
{
	resize(width, height);
	SSHResize(&ssh, width, height);
}
#endif

static void print_usage(const char* self)
{
#ifdef _WIN32
	printf("Usage: %s [OPTIONS] [-l | -t hostname port]\n"
#else
	printf("Usage: %s [OPTIONS] [-l | -s command | -t hostname port]\n"
#endif
		"\n"
		"OPTIONS\n"
		"  -h            Show this help message\n"
		"  -v            Show version and exit\n"
		"  -g            Disable glow effect\n"
		"  -cg           Screen color: green\n"
		"  -cw           Screen color: white\n"
		"  -ca           Screen color: amber\n"
		"  -f 0.75       Electron beam focus\n"
		"  -i 1.0        Electron beam intensity (brightness)\n"
		"  -p            Use simple linear phosphor emulation model\n"
		"  -r            Raw mode, deactivates all post processing; implies -g\n"
		"  -l            Loopback / local mode\n"
#ifndef _WIN32
		"  -s /bin/sh    Execute /bin/sh in the terminal\n"
		"  -y /dev/ttyS0 Connect the terminal to the serial line /dev/ttyS0\n"
		"  -yr 9600      Set baud rate to 9600\n"
#endif
		"  -t host port  Establish TELNET connection to host:port\n"
		"  -u            Unlimited FPS\n"
		"  -b            Enable buffering (slow processing)\n"
		"\n"
#ifdef _WIN32
		"If no option is provided, -l is assumed.\n", self);
#else
		"If no option is provided, -s $(getent passwd $UID | cut -d: -f7) is assumed.\n", self);
#endif
}

void print_version(void)
{
	printf("DEC VT220 emulator r" REVISION " (" BUILDDATE ", " BUILDTIME " (UTC))\n"
			"License GPLv3+: GNU GPL version 3 or later <https://gnu.org/licenses/gpl.html>.\n"
			"This is free software: you are free to change and redistribute it.\n"
			"There is NO WARRANTY, to the extent permitted by law.\n");
}

#ifndef _WIN32
char** get_default_argv(void)
{
	struct passwd* pwd;
	errno = 0;
	char* shell = NULL;
	uid_t uid = getuid();
	while((pwd = getpwent())) {
		if(pwd->pw_uid == uid) {
			shell = strdup(pwd->pw_shell);
			break;
		} else {
			errno = 0;
		}
	}
	if(errno) {
		perror("getpwent");
		exit(1);
	}
	endpwent();

	if(!shell) {
		printf("Failed to get default shell\n");
		exit(1);
	}

	char** argv = (char**) malloc(2 * sizeof(char*));
	argv[0] = shell;
	argv[1] = NULL;
	return argv;
}
#endif

#ifdef _WIN32
int main(int argc, char** argv)
#else
int main(int argc, char** argv, char** envp)
#endif
{
	const char* self = *argv;
	char** shell = NULL;
	const char* hostname = NULL;
	const char* serial = NULL;
	int port;
	bool loopback = false;
	float focus = 0.75f;
	float intensity = 1.0f;
	bool rawmode = false;
	bool simple_phosphor = false;
	bool unlimited_fps = false;
	bool buffering = false;
#ifndef _WIN32
	int baud = -1;
#endif

	unsigned int color = VT220_SCREEN_COLOR_GREEN;

#ifndef _WIN32
	/* ignore SIGPIPE which can happen if stdout/stderr are redirected */
	signal(SIGPIPE, SIG_IGN);
#endif

	argc--;
	argv++;
	for(int i = 0; i < argc; i++) {
		char* arg = argv[i];
		if(!strcmp(arg, "-g")) {
			enable_glow = false;
		} else if(!strcmp(arg, "-s")) {
#ifdef _WIN32
			printf("Shell not supported on Windows\n");
			return 1;
#else
			if(i + 1 >= argc) {
				/* use default shell */
				shell = get_default_argv();
			} else {
				shell = &argv[i + 1];
				i = argc;
			}
			break;
#endif
		} else if(!strcmp(arg, "-t")) {
			if(i + 2 >= argc) {
				print_usage(self);
				return 1;
			} else {
				hostname = argv[i + 1];
				port = atoi(argv[i + 2]);
				i += 2;
			}
			break;
		} else if(!strcmp(arg, "-l")) {
			loopback = true;
		} else if(!strcmp(arg, "-cw")) {
			color = VT220_SCREEN_COLOR_WHITE;
		} else if(!strcmp(arg, "-cg")) {
			color = VT220_SCREEN_COLOR_GREEN;
		} else if(!strcmp(arg, "-ca")) {
			color = VT220_SCREEN_COLOR_AMBER;
		} else if(!strcmp(arg, "-u")) {
			unlimited_fps = true;
		} else if(!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
			print_usage(self);
			return 0;
		} else if(!strcmp(arg, "-v") || !strcmp(arg, "--version")) {
			print_version();
			return 0;
		} else if(!strcmp(arg, "-f")) {
			if(i + 1 >= argc) {
				print_usage(self);
				return 1;
			} else {
				focus = atof(argv[i + 1]);
				i += 1;
			}
		} else if(!strcmp(arg, "-i")) {
			if(i + 1 >= argc) {
				print_usage(self);
				return 1;
			} else {
				intensity = atof(argv[i + 1]);
				i += 1;
			}
		} else if(!strcmp(arg, "-r")) {
			rawmode = true;
		} else if(!strcmp(arg, "-p")) {
			simple_phosphor = true;
		} else if(!strcmp(arg, "-b")) {
			buffering = true;
#ifndef _WIN32
		} else if(!strcmp(arg, "-y")) {
			if(i + 1 >= argc) {
				print_usage(self);
				return 1;
			}
			serial = argv[i + 1];
			i++;
		} else if(!strcmp(arg, "-yr")) {
			if(i + 1 >= argc) {
				print_usage(self);
				return 1;
			} else {
				baud = atoi(argv[i + 1]);
				i += 1;
			}
#endif
		} else {
			if(i + 1 == argc) {
				serial = argv[i];
				break;
			} else if(i + 2 > argc) {
				print_usage(self);
				return 1;
			} else {
				hostname = argv[i];
				port = atoi(argv[i + 1]);

#ifndef _WIN32
				/* is this a TTY? */
				if(access(hostname, R_OK | W_OK) == 0) {
					/* yes, treat it as TTY */
					serial = hostname;
					baud = port;
					hostname = NULL;
				}
#endif

				break;
			}
		}
	}

	if(!loopback && !hostname && !shell && !serial) {
#ifdef _WIN32
		/* no args => loopback */
		loopback = true;
#else
		/* no args => default shell */
		shell = get_default_argv();
#endif
	}

	glfwSetErrorCallback(error_handler);
	if(!glfwInit()) {
		printf("Failed to initialize GLFW\n");
		return 1;
	}

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

	glfwWindowHint(GLFW_AUTO_ICONIFY, 0);

	window = glfwCreateWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "VT220", NULL, NULL);
	if(!window) {
		printf("Failed to create GLFW window\n");
		glfwTerminate();
		return 1;
	}

	glfwSetKeyCallback(window, key_handler);
	glfwSetCharCallback(window, char_handler);

	glfwMakeContextCurrent(window);
	glfwSwapInterval(1);

#ifndef NDEBUG
	const unsigned char* gl_vendor = glGetString(GL_VENDOR);
	const unsigned char* gl_renderer = glGetString(GL_RENDERER);
	const unsigned char* gl_version = glGetString(GL_VERSION);
	const unsigned char* gl_glsl_version = glGetString(GL_SHADING_LANGUAGE_VERSION);

	printf("GL Vendor:    %s\n", gl_vendor);
	printf("GL Renderer:  %s\n", gl_renderer);
	printf("GL Version:   %s\n", gl_version);
	printf("GLSL Version: %s\n", gl_glsl_version);
#endif

#ifdef _WIN32
	load_gl_extensions();
#endif

#ifndef NDEBUG
	int num_ext = 0;
	glGetIntegerv(GL_NUM_EXTENSIONS, &num_ext);
	for(int i = 0; i < num_ext; i++) {
		if(!strcmp((const char*) glGetStringi(GL_EXTENSIONS, i), "GL_ARB_compatibility")) {
			printf("GL Compatiblity Profile\n");
			break;
		}
	}
#endif

	GL_ERROR();

	VT220Init(&vt);
	VT220SetScreenColor(&vt, color);
	VT220SetBuffering(&vt, buffering);
	vt.rx = loopback_ch;
	vt.resize = resize;
	vt.save_config = CFGSaveState;
#ifdef HAS_PRINTER
	vt.print_rx = printer_ch;
#endif

	VTInitRenderer(&renderer, &vt);

	CFGLoadState(&vt);

	VT220ShowInitScreen(&vt);

	VTEnableGlow(&renderer, enable_glow);
	VTSetRaw(&renderer, rawmode);
	VTSetSimplePhosphor(&renderer, simple_phosphor);
	VTSetFocus(&renderer, focus);
	VTSetIntensity(&renderer, intensity);

	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	glDepthFunc(GL_LEQUAL);

	glClearColor(0.0, 0.0, 0.0, 0.0);

	GL_ERROR();

#ifdef USE_SSH
	if(hostname && strchr(hostname, '@')) {
		mode = MODE_SSH;

		SSHInit(&ssh);
		ssh.rx = vt_rx;
		ssh.rxe = vt_rxe;
		vt.rx = ssh_tx;
		vt.brk = ssh_brk;
		vt.resize = ssh_resize;
		vt.flowcontrol = vt_flowcontrol_nop;

		char* str = strdup(hostname);
		char* at = strchr(str, '@');
		*at = 0;
		const char* host = at + 1;
		const char* user = str;

		SSHConnect(&ssh, host, port, user);
		free(str);
	} else if(hostname) {
#else
	if(hostname) {
#endif
		char buf[256];

		mode = MODE_TELNET;

		snprintf(buf, 256, "Connecting to %s on port %d\r\n", hostname, port);
		buf[255] = 0;
		VT220ReceiveText(&vt, buf);

		TELNETInit(&telnet);
		telnet.rx = vt_rx;
		telnet.rxe = vt_rxe;
		vt.rx = telnet_tx;
		vt.brk = telnet_brk;
		vt.resize = telnet_resize;
		vt.flowcontrol = vt_flowcontrol_nop;

		TELNETConnect(&telnet, hostname, port);
#ifndef _WIN32
	} else if(shell) {
		mode = MODE_PTY;

		PTYInit(&pty);
		PTYOpen(&pty, shell, envp);

		pty.rx = vt_rx_pty;
		pty.rxe = vt_rxe_pty;
		vt.rx = pty_tx;
		vt.brk = pty_brk;
		vt.resize = pty_resize;
		vt.flowcontrol = vt_flowcontrol_nop;
	} else if(serial) {
		mode = MODE_TTY;

		TTYInit(&tty);
		TTYOpen(&tty, serial);

		if(baud != -1) {
			VT220SetBaudRate(&vt, baud, baud);
		}

		tty.rx = vt_rx;
		tty.rxe = vt_rxe;
		vt.rx = tty_tx;
		vt.brk = tty_brk;
		vt.resize = tty_resize;
		vt.flowcontrol = vt_flowcontrol_nop;
		vt.update_baudrate = tty_update_baudrate;
		vt.update_flowcontrol = tty_update_flowcontrol;
		vt.update_format = tty_update_format;
#endif
	}

	VT220InitComm(&vt);

	/* set window size of connected device */
	if(vt.resize) {
		vt.resize(vt.columns, vt.lines);
	}

	current_time = get_time();

#define	FRAME_TIME	((unsigned int) (1000.0 / FPS))
	unsigned long long last_time = get_time();
	unsigned long long last_frame = get_time();
	unsigned long long next = last_frame + FRAME_TIME;
	unsigned long frames = 0;
	unsigned long fps = 0;
	bool fps_limit = false;
	while(!glfwWindowShouldClose(window)) {
		/* compute current FPS */
		unsigned long long now = get_time();
		unsigned long long dt = now - last_time;
		if(dt >= 1000) {
			last_time = now;
			fps = frames;
			frames = 0;

#ifdef SHOW_FPS
			printf("\r\x1b[2KFPS: %lu", fps);
			fflush(stdout);
#endif

			if(!unlimited_fps && fps > FPS * 4) {
				printf("\r\x1b[2KLimiting FPS to %u\n", FPS);
				fps_limit = true;
			}
		} else {
			frames++;
		}

		if(fps_limit && !unlimited_fps) {
			/* sleep between frames to roughly get the target FPS,
			 * this is relevant on GPUs which ignore vsync like
			 * NVIDIA T4 cards */
			unsigned long long unow = get_time();
			if(next < unow) {
				next = last_frame + FRAME_TIME;
				if(next < unow) {
					next = unow + FRAME_TIME;
				}
			}
			unsigned long udelay = next - unow;
			if(udelay > FRAME_TIME) {
				/* limit to a single frame time */
				udelay = FRAME_TIME;
			}
			struct timespec dly = {
				.tv_sec = udelay / 1000,
				.tv_nsec = (udelay % 1000) * 1000000
			};
			nanosleep(&dly, NULL);

			last_frame = unow;
		}

		glfwGetFramebufferSize(window, &screen_width, &screen_height);

		glViewport(0, 0, screen_width, screen_height);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		display_func();

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	/* VERY IMPORTANT!
	 * If this extra handling is missing, KDE5 / Plasma will shit itself on
	 * certain NVIDIA cards when using real fullscreen mode! */
	if(is_fullscreen) {
		exit_fullscreen(window);
	}

	glfwDestroyWindow(window);
	glfwTerminate();

	switch(mode) {
		case MODE_TELNET:
			TELNETDisconnect(&telnet);
			break;
#ifndef _WIN32
		case MODE_TTY:
			TTYClose(&tty);
			break;
		case MODE_PTY:
			PTYClose(&pty);
			break;
#endif
#ifdef USE_SSH
		case MODE_SSH:
			SSHDestroy(&ssh);
			break;
#endif
	}

	return 0;
}
