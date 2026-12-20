#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <linux/input.h>

#include "types.h"
#include "kb.h"

static void KBiProcess(KB* kb, struct input_event* event);

void KBInit(KB* kb)
{
	memset(kb, 0, sizeof(KB));
	kb->fd = -1;
}

bool KBOpen(KB* kb)
{
	kb->fd = -1;

	char buf[256];
	FILE* f = fopen("/proc/bus/input/devices", "rt");
	if(!f) {
		printf("[KB] Failed to open device list: %s\n", strerror(errno));
		return false;
	}

	char name[256] = { 0 };
	char handler[256] = { 0 };
	char dev[256] = { 0 };

	while(fgets(buf, sizeof(buf), f)) {
		buf[255] = 0;
		switch(*buf) {
			case 'I':
				/* new descriptor, ignore */
				memset(name, 0, sizeof(name));
				memset(handler, 0, sizeof(handler));
				break;
			case 'N':
				/* name */
				memset(name, 0, sizeof(name));
				char* start = strstr(buf, "Name=");
				if(start) {
					memcpy(name, start + 6,
					strlen(start + 6));
					char* c = strchr(name, '"');
					if(c) {
						*c = 0;
					}
				}
				break;
			case 'H':
				/* handler */
				char* event = strstr(buf, "event");
				if(strstr(buf, "kbd") && strstr(buf, "leds") && event) {
					char* c = strchr(event, ' ');
					if(c) {
						*c = 0;
					} else {
						c = strchr(event, '\n');
						if(c) {
							*c = 0;
						}
					}
					snprintf(dev, sizeof(dev), "/dev/input/%s", event);
					goto found;
				}
				break;
		}
	}

	fclose(f);
	return false;

found:
	fclose(f);

#ifdef DEBUG
	printf("[KB] name: \"%s\", device=%s\n", name, dev);
#endif
	return KBiOpen(kb, dev);
}

bool KBiOpen(KB* kb, const char* filename)
{
	kb->fd = open(filename, O_RDWR | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
	if(kb->fd < 0) {
		printf("[KB] Failed to open input device: %s\n", strerror(errno));
		return false;
	}

	if(ioctl(kb->fd, EVIOCGRAB, 1) == -1) {
		printf("[KB] Failed to grab keyboard: %s\n", strerror(errno));
		close(kb->fd);
		kb->fd = -1;
		return false;
	}

	KBUpdateLEDs(kb);

	return true;
}

void KBClose(KB* kb)
{
	if(kb->fd >= 0) {
		/* reset LEDs on exit but keep old state for reconnect */
		unsigned int old_leds = kb->leds;
		kb->leds = 0;
		KBUpdateLEDs(kb);
		kb->leds = old_leds;

		ioctl(kb->fd, EVIOCGRAB, 0);

		close(kb->fd);
		kb->fd = -1;
	}
}

#define	BUFSZ	256
void KBPoll(KB* kb)
{
	if(kb->fd < 0) {
		/* try to re-initialize the keyboard */
		if(!KBOpen(kb)) {
			return;
#ifdef DEBUG
		} else {
			printf("[KB] keyboard attached\n");
#endif
		}
	}

	struct input_event events[BUFSZ];

	errno = 0;
	ssize_t sz = read(kb->fd, events, sizeof(events));
	if(sz == 0) {
		return;
	} else if(sz == -1) {
		switch(errno) {
			case EAGAIN:
				/* TODO: ideally we would read until we get
				 * EAGAIN, but practically this has to be done
				 * carefully to avoid potentially long delays
				 * here */
				return;
			case ENODEV:
				printf("[KB] keyboard disconnected\n");
				KBClose(kb);
				return;
			default:
				printf("[KB] read failed: %s\n", strerror(errno));
				return;
		}
	}

	size_t eventcnt = sz / sizeof(struct input_event);
	for(size_t i = 0; i < eventcnt; i++) {
		KBiProcess(kb, &events[i]);
	}
}

static void KBiProcess(KB* kb, struct input_event* event)
{
	if(event->type != EV_KEY) {
		return;
	}

	/* ignore key repeat */
	switch(event->value) {
		case 0:
			if(kb->up) {
				kb->up(kb, event->code);
			}
			break;
		case 1:
			if(kb->down) {
				kb->down(kb, event->code);
			}
			break;
		case 2:
			/* key repeat */
			break;
	}
}

/* LEDs are mapped as follows:
 * - Compose = Num Lock
 * - Lock = Caps Lock
 * - Hold / Wait = Scroll Lock
 */
void KBUpdateLEDs(KB* kb)
{
	struct input_event event[3];

	if(kb->fd < 0) {
		return;
	}

	event[0].type = EV_LED;
	event[0].code = LED_NUML;
	event[0].value = (kb->leds & KB_LED_COMP) ? 1 : 0;
	event[0].input_event_sec = 0;
	event[0].input_event_usec = 0;

	event[1].type = EV_LED;
	event[1].code = LED_CAPSL;
	event[1].value = (kb->leds & KB_LED_LOCK) ? 1 : 0;
	event[1].input_event_sec = 0;
	event[1].input_event_usec = 0;

	event[2].type = EV_LED;
	event[2].code = LED_SCROLLL;
	event[2].value = ((kb->leds & KB_LED_HOLD) || (kb->leds & KB_LED_WAIT)) ? 1 : 0;
	event[2].input_event_sec = 0;
	event[2].input_event_usec = 0;

	ssize_t n = write(kb->fd, &event, sizeof(event));
	if(n == -1) {
		/* ignore ENODEV, this is most likely coming from KBClose */
		if(errno != ENODEV) {
			printf("[KB] failed to update LED status: %s\n", strerror(errno));
		}
	} else if(n != sizeof(event)) {
		printf("[KB] failed to update LED status: partial write\n");
	}
}

void KBSetLEDs(KB* kb, unsigned int leds)
{
	kb->leds = leds;
	KBUpdateLEDs(kb);
}
