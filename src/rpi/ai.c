#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <alsa/asoundlib.h>

#include "types.h"
#include "ai.h"

#define	FRAMES		512
#define	CHANNELS	2

static snd_pcm_t* handle = NULL;

static const char* device = "default";
static volatile bool quit_thread = false;
static volatile bool quit_ack = false;
static pthread_t thread_id;

static s16 buffer[FRAMES * CHANNELS];

static void	(*fill_buffer)(s16* buffer, unsigned int frames);
static void*	AIiThread(void* arg);

bool AIInit(void (*callback)(s16* buffer, unsigned int frames))
{
	int err;

	quit_thread = false;
	quit_ack = false;

	fill_buffer = callback;

	if((err = snd_pcm_open(&handle, device, SND_PCM_STREAM_PLAYBACK, 0)) < 0) {
		printf("[AI] Failed to open audio device: %s\n", snd_strerror(err));
		handle = NULL;
		return false;
	}

	/* set 16bit / 48kHz stereo, 35ms latency, no software resampling */
	if((err = snd_pcm_set_params(handle, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
					CHANNELS, 48000, 0, 35000)) < 0) {
		printf("[AI] Failed to select sample format: %s\n", snd_strerror(err));
		quit_ack = true;
		AIDestroy();
		return false;
	}

	/* create audio thread */
	err = pthread_create(&thread_id, NULL, &AIiThread, NULL);
	if(err) {
		printf("[AI] Failed to create audio thread: %s\n", strerror(err));
		quit_ack = true;
		AIDestroy();
		return false;
	}

	return true;
}

void AIDestroy(void)
{
	if(handle) {
		quit_thread = true;
		while(!quit_ack);

		snd_pcm_close(handle);
		handle = NULL;
	}
}

/******************************************************************************/
/* internal functions                                                         */
/******************************************************************************/
static void* AIiThread(void* arg)
{
	int err;

	(void) arg;

	while(!quit_thread) {
		if(fill_buffer) {
			fill_buffer(buffer, FRAMES);
		}

		snd_pcm_sframes_t frames = snd_pcm_writei(handle, buffer, FRAMES);

		if(frames < 0) {
			frames = snd_pcm_recover(handle, frames, 0);
		}

		if(frames < 0) {
			printf("[AI] snd_pcm_writei failed: %s\n", snd_strerror(frames));
			break;
		}

		if(frames > 0 && frames < FRAMES) {
			printf("[AI] Short write (expected %i, wrote %li)\n", FRAMES, frames);
		}
	}

	if((err = snd_pcm_drain(handle)) < 0) {
		printf("[AI] snd_pcm_drain failed: %s\n", snd_strerror(err));
	}

	quit_ack = true;

	return NULL;
}
