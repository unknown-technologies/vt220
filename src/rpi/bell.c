#include <math.h>
#include <stdatomic.h>

#include "types.h"
#include "bell.h"

/* This code implements a simple synthesizer for keyclick / margin bell / warning bell.
 *
 * The bell signal consists of 4230Hz + 2115Hz sine waves mixed together. For a
 * key click, it is roughly 10ms long, for a warning bell it is roughly 125ms
 * long.
 *
 * This is not a digital on/off, instead it seems to have a minimal "envelope"
 * comparable to a basic RC filter on the volume control.
 */

#define	FREQ		(4230.0 / 2.0)
#define	RATE		48000.0
#define	DT		(1.0 / RATE)

#define	BELL_LENGTH	6000	/* 125ms @ 48kHz */
#define	CLICK_LENGTH	 500	/* ~10ms @ 48kHz */

static double phase;

static const double alpha_on  = DT / (0.001 + DT);	/* RC = 1ms */
static const double alpha_off = DT / (0.005 + DT);	/* RC = 5ms */

static volatile atomic_uint trigger;
static double eg;

void BELLReset(void)
{
	phase = 0.0;
	eg = 0.0;
	trigger = 0;
}

void BELLRender(s16* samples, unsigned int count)
{
	for(unsigned int i = 0; i < count; i++) {
		/* synthesize 4230Hz + 2115Hz signal via phase accumulator */
		double value = sin(phase * 2.0 * M_PI) * 0.2 + sin(phase * 4.0 * M_PI) * 0.8;
		phase += FREQ / RATE;
		if(phase > 1.0) {
			phase -= 1.0;
		}

		/* compute envelope generator */
		double gate;
		double coef;
		if(trigger > 0) {
			trigger--;
			gate = 1.0;
			coef = alpha_on;
		} else {
			gate = 0.0;
			coef = alpha_off;
		}

		eg += coef * (gate - eg);

		value *= eg;

		/* clamp audio signal to [-1;+1] range */
		if(value > 1.0) {
			value = 1.0;
		} else if(value < -1.0) {
			value = -1.0;
		}

		/* s16 range is -32768 to 32767 */
		s16 sample = (s16) (value * 32767);
		samples[2 * i + 0] = sample;
		samples[2 * i + 1] = sample;
	}
}

void BELLKeyclick(void)
{
	trigger = CLICK_LENGTH;
}

void BELLWarning(void)
{
	trigger = BELL_LENGTH;
}
