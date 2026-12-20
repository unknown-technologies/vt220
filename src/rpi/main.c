#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <time.h>

#include "types.h"
#include "kms.h"
#include "vt.h"
#include "config.h"
#include "renderer.h"
#include "kb.h"
#include "cm.h"
#include "ai.h"
#include "bell.h"
#include "error.h"

static EGL egl;
static KB kb;

static VT220 vt;
static VTRenderer renderer;
static CM cm;

static unsigned long current_time = 0;

static volatile sig_atomic_t quit = 0;

static void sigint_handler(int signum)
{
	(void) signum;

	quit = 1;
}

#ifdef DEBUG
void __assert_fail(const char* assertion, const char* file, unsigned int line, const char* function)
{
	printf("%s:%u: %s%sAssertion `%s' failed.\n", file, line, function ? function : "", function ? ": " : "", assertion);

	/* whatever was open stays open here, since releasing complex resources could trigger an assert on its own */

	_Exit(1);
}
#endif

static unsigned long long get_time(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long) t.tv_sec * 1000uLL + t.tv_nsec / 1000000uLL;
}

static void process(void)
{
	unsigned long long now = get_time();

	unsigned long dt = (unsigned long) (now - current_time);
	if(dt > 1000) {
		/* more than one second? Act as if it was only one second */
		dt = 1000;
	}

	CMPoll(&cm);

	KBPoll(&kb);
	CMProcess(&cm);
	VT220Process(&vt, dt);
	VTProcess(&renderer, dt);

	current_time = now;
}

static void vt_rx(unsigned char c)
{
	VT220Receive(&vt, c);
}

static bool vt_rxe(void)
{
	return VT220CanReceive(&vt);
}

static void vt_flowcontrol_nop(bool start)
{
	(void) start;
}

static void cm_tx(unsigned char c)
{
	CMSend(&cm, c);
}

static void cm_brk(void)
{
	CMBreak(&cm);
}

static void cm_resize(unsigned int width, unsigned int height)
{
	CMResize(&cm, width, height);
}

static void cm_clear_comm(void)
{
	CMClearComm(&cm);
}

static void cm_update_baudrate(unsigned int rx, unsigned int tx)
{
	CMSetBaudRate(&cm, rx, tx);
}

static void cm_update_flowcontrol(bool enable)
{
	CMSetFlowControl(&cm, enable);
}

static void cm_update_format(unsigned int format, unsigned int stopbits)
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

	CMSetFormat(&cm, data, stop, parity);
}

static void cm_datatalk(void)
{
	int visible = CMIsVisible(&cm);
	CMSetVisible(&cm, !visible);
}

static void cm_disconnect(void)
{
	CMDisconnect(&cm);
	CMSetVisible(&cm, 1);
}

static void cm_key(u16 key)
{
	CMProcessKey(&cm, key);
}

static void cm_screen_rotation(int rotation)
{
	switch(rotation) {
		default:
		case CM_ROTATION_0:
			VTSetRotation(&renderer, 0);
			break;
		case CM_ROTATION_90:
			VTSetRotation(&renderer, 90);
			break;
		case CM_ROTATION_180:
			VTSetRotation(&renderer, 180);
			break;
		case CM_ROTATION_270:
			VTSetRotation(&renderer, 270);
			break;
	}
}

static void cm_screen_raw(bool raw)
{
	VTSetRaw(&renderer, raw);
}

static void kb_leds(unsigned int leds)
{
	int bits = 0;

	if(leds & VT220_LED_HOLD) {
		bits |= KB_LED_HOLD;
	}
	if(leds & VT220_LED_LOCK) {
		bits |= KB_LED_LOCK;
	}
	if(leds & VT220_LED_WAIT) {
		bits |= KB_LED_WAIT;
	}
	if(leds & VT220_LED_COMPOSE) {
		bits |= KB_LED_COMP;
	}

	KBSetLEDs(&kb, bits);
}

static void kb_down(KB* kb, int code)
{
	(void) kb;

	VT220ClearInit(&vt);
	VT220KeyboardKeyDown(&vt, code);
}

static void kb_up(KB* kb, int code)
{
	(void) kb;

	VT220KeyboardKeyUp(&vt, code);
}

static void print_usage(const char* self)
{
	printf("Usage: %s [OPTIONS] [/dev/tty [baud]]\n"
		"\n"
		"OPTIONS\n"
		"  -h            Show this help message\n"
		"  -v            Show version and exit\n"
		"  -g            Disable glow effect\n"
		"  -f 0.75       Electron beam focus\n"
		"  -i 1.0        Electron beam intensity (brightness)\n"
		"  -p            Use simple linear phosphor emulation model\n"
		"  -z            Rotate screen by 180 degrees\n"
		"  -y /dev/ttyS0 Connect the terminal to the serial line /dev/ttyS0\n"
		"  -yr 9600      Set baud rate to 9600\n"
		"  -b            Enable buffering (slow processing)\n", self);
}

void print_version(void)
{
	printf("DEC VT220 emulator r" REVISION " (" BUILDDATE ", " BUILDTIME " (UTC))\n"
			"License GPLv3+: GNU GPL version 3 or later <https://gnu.org/licenses/gpl.html>.\n"
			"This is free software: you are free to change and redistribute it.\n"
			"There is NO WARRANTY, to the extent permitted by law.\n");
}

int main(int argc, char** argv, char** envp)
{
	const char* self = *argv;
	const char* serial = NULL;
	float focus = 0.75f;
	float intensity = 1.0f;
	bool simple_phosphor = false;
	bool buffering = false;
	bool enable_glow = true;
	int baud = -1;
	int status;

	argc--;
	argv++;
	for(int i = 0; i < argc; i++) {
		char* arg = argv[i];
		if(!strcmp(arg, "-g")) {
			enable_glow = false;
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
		} else if(!strcmp(arg, "-p")) {
			simple_phosphor = true;
		} else if(!strcmp(arg, "-b")) {
			buffering = true;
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
		} else {
			if(i + 1 == argc) {
				serial = argv[i];
				break;
			} else if(i + 2 > argc) {
				print_usage(self);
				return 1;
			} else {
				serial = argv[i];
				baud = atoi(argv[i + 1]);
				break;
			}
		}
	}

	/* ignore SIGPIPE which can happen if stdout/stderr are redirected */
	signal(SIGPIPE, SIG_IGN);

	struct sigaction sa;
	sa.sa_handler = sigint_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	if(sigaction(SIGINT, &sa, NULL) == -1) {
		fprintf(stderr, "WARNING: failed to set SIGINT signal handler\n");
	}
	if(sigaction(SIGTERM, &sa, NULL) == -1) {
		fprintf(stderr, "WARNING: failed to set SIGTERM signal handler\n");
	}

	BELLReset();
	AIInit(BELLRender);

	KBInit(&kb);

	DRM* drm = DRMInit(NULL, NULL, 0);
	if(!drm) {
		fprintf(stderr, "Failed to initialize DRM\n");
		status = 1;
		goto error_drm;
	}

	GBM* gbm = GBMInit(drm->fd, drm->mode->hdisplay,
			drm->mode->vdisplay, DRM_FORMAT_ARGB8888,
			DRM_FORMAT_MOD_LINEAR, false);
	if(!gbm) {
		fprintf(stderr, "Failed to initialize GBM\n");
		status = 1;
		goto error_gbm;
	}

	printf("Screen size: %dx%d\n", drm->mode->hdisplay,
			drm->mode->vdisplay);

	if(EGLInit(&egl, drm, gbm, 0)) {
		fprintf(stderr, "Failed to initialize EGL\n");
		status = 1;
		goto error_egl;
	}

	if(!VT220Init(&vt)) {
		fprintf(stderr, "Failed to initialize VT220\n");
		status = 1;
		goto error_vt;
	}

	VT220SetScreenColor(&vt, VT220_SCREEN_COLOR_AMBER);
	VT220SetBuffering(&vt, buffering);

	/* TODO: add error handling here */
	VTInitRenderer(&renderer, &vt);

	if(!CMInit(&cm, &vt, envp)) {
		printf("Failed to initialize Connection Manager\n");
		status = 1;
		goto error_cm;
	}

	CMSetVisible(&cm, 1);

	cm.rx = vt_rx;
	cm.rxe = vt_rxe;
	cm.screen_rotation = cm_screen_rotation;
	cm.screen_raw = cm_screen_raw;
	vt.rx = cm_tx;
	vt.brk = cm_brk;
	vt.resize = cm_resize;
	vt.clear_comm = cm_clear_comm;
	vt.save_config = CFGSaveState;
	vt.flowcontrol = vt_flowcontrol_nop;
	vt.update_baudrate = cm_update_baudrate;
	vt.update_flowcontrol = cm_update_flowcontrol;
	vt.update_format = cm_update_format;
	vt.key = cm_key;
	vt.datatalk = cm_datatalk;
	vt.disconnect = cm_disconnect;
	vt.leds = kb_leds;
	vt.keyclick = BELLKeyclick;
	vt.bell = BELLWarning;

	CFGLoadState(&vt);

	VT220ShowInitScreen(&vt);

	if(!KBOpen(&kb)) {
		printf("no keyboard found\n");
		VT220SelfTestFail(&vt, "VT220 Keyboard Error - 4");
	}

	VTEnableGlow(&renderer, enable_glow);
	VTSetRaw(&renderer, false);
	VTSetSimplePhosphor(&renderer, simple_phosphor);
	VTSetFocus(&renderer, focus);
	VTSetIntensity(&renderer, intensity);

	CMUpdateScreenRotation(&cm);
	CMUpdatePhosphorColor(&cm);
	CMUpdateRawScreen(&cm);

	KBSetDown(&kb, kb_down);
	KBSetUp(&kb, kb_up);

	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	glDepthFunc(GL_LEQUAL);

	glClearColor(0.0, 0.0, 0.0, 0.0);

	/* self-test finishes with a warning bell */
	BELLWarning();

	if(serial) {
		CMOpenTTY(&cm, serial);

		if(baud != -1) {
			VT220SetBaudRate(&vt, baud, baud);
		}

		CMSetVisible(&cm, 0);
	} else {
		CMAutoConnect(&cm);
	}

	VT220InitComm(&vt);

	/* set window size of connected device */
	if(vt.resize) {
		vt.resize(vt.columns, vt.lines);
	}

	current_time = get_time();

	GL_ERROR();

	while(!quit) {
		process();

		EGLBegin(&egl);

		GL_ERROR();

		glClear(GL_COLOR_BUFFER_BIT);

		if(CMIsVisible(&cm)) {
			VTSetAltScreen(&renderer, CMGetScreen(&cm));
		} else {
			VTSetAltScreen(&renderer, NULL);
		}

		VTRender(&renderer, drm->mode->hdisplay, drm->mode->vdisplay);

		if(!EGLEnd(&egl)) {
			break;
		}
	}

	status = 0;
	KBClose(&kb);
	CMDestroy(&cm);

error_cm:
	VT220Destroy(&vt);
error_vt:
	EGLDestroy(&egl);
error_egl:
	GBMDestroy(gbm);
error_gbm:
	DRMDestroy(drm);
error_drm:

	AIDestroy();

	return status;
}
