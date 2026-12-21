#ifndef __TELNET_H__
#define __TELNET_H__

#define	TELNET_BUFFER_SIZE	32768

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#include <netdb.h>
#define	USE_GETADDRINFO_A
#endif

typedef struct {
#ifdef _WIN32
	SOCKET		socket;
#else
	int		socket;
#endif
	int		connected;
	int		state;

	/* options negotiation */
	u64		local_options;
	u64		local_options_requested;
	u64		remote_options;
	u64		remote_options_requested;

	/* tx ringbuffer */
	unsigned char*	buf;
	int		read_ptr;
	int		write_ptr;
	int		count;

	/* sb buffer */
	unsigned char*	sb_buf;
	int		sb_write_ptr;
	bool		sb_overflow;

	/* rx buffer */
	unsigned char*	rxbuf;
	unsigned int	bufsz;
	unsigned int	bufrd;

#ifdef USE_GETADDRINFO_A
	/* asynchronous DNS lookup */
	struct addrinfo	hints;
	struct gaicb	lookup;
	char*		hostname;
	unsigned int	port;
	struct addrinfo* next_addr;
#endif

	void*		userdata;
	void		(*rx)(void* userdata, unsigned char c);
	bool		(*rxe)(void* userdata);
} TELNET;

bool TELNETInit(TELNET* telnet);
void TELNETDestroy(TELNET* telnet);
void TELNETConnect(TELNET* telnet, const char* hostname, int port);
bool TELNETConnectTo(TELNET* telnet, int family, struct sockaddr* target, int addr_size);
void TELNETDisconnect(TELNET* telnet);
void TELNETSetUserData(TELNET* telnet, void* userdata);
void TELNETSend(TELNET* telnet, unsigned char c);
void TELNETBreak(TELNET* telnet);
void TELNETResize(TELNET* telnet, unsigned int width, unsigned int height);
void TELNETSendRaw(TELNET* telnet, unsigned char c, int immediate);
void TELNETPoll(TELNET* telnet);
bool TELNETIsConnected(TELNET* telnet);

#endif
