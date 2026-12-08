#ifndef __PTY_H__
#define __PTY_H__

#include <stdbool.h>
#include <sys/types.h>

#define	PTY_BUFFER_SIZE		32768
#define	PTY_TX_BUFFER_SIZE	256

typedef struct {
	int		master;
	pid_t		pid;
	unsigned char	buf[PTY_BUFFER_SIZE];
	unsigned int	bufsz;
	unsigned int	bufrd;

	/* tx ringbuffer */
	unsigned char	txbuf[PTY_TX_BUFFER_SIZE];
	int		read_ptr;
	int		write_ptr;
	int		count;

	void*		userdata;

	void		(*rx)(void*, unsigned char c);
	bool		(*rxe)(void*);
} PTY;

void	PTYInit(PTY* pty);
bool	PTYOpen(PTY* pty, char* const* argv, char* const* envp);
void	PTYSend(PTY* pty, unsigned char c);
void	PTYBreak(PTY* pty);
void	PTYPoll(PTY* pty);
void	PTYResize(PTY* pty, unsigned int width, unsigned int height);
void	PTYClose(PTY* pty);
bool	PTYIsAlive(PTY* pty);
void	PTYSetUserData(PTY* pty, void* userdata);
void	PTYReapAll(PTY* pty);

void	PTYRxString(PTY* pty, const char* s);
void	PTYRxError(PTY* pty, const char* what, const char* msg);
void	PTYError(PTY* pty, const char* what);

#endif
