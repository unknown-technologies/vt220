#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <netdb.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/select.h>
#endif

#include "types.h"
#include "telnet.h"

#define	SE		240
#define	NOP		241
#define	DATA_MARK	242
#define	BRK		243
#define	IP		244
#define	AO		245
#define	AYT		246
#define	EC		247
#define	EL		248
#define	GA		249
#define	SB		250
#define	WILL		251
#define	WONT		252
#define	DO		253
#define	DONT		254
#define	IAC		255

#define	TRANSMIT_BINARY	0
#define	ECHO		1
#define	SUPPRESS_GA	3
#define	TERMINAL_TYPE	24
#define	LINEMODE	34
#define	NAWS		31
#define	ENVIRON		36
#define	NEW_ENVIRON	39

#define	IS		0
#define	SEND		1
#define	INFO		2

#define	VAR		0
#define	VALUE		1
#define	ESC		2
#define	USERVAR		3

#define	STATE_TEXT	0
#define	STATE_IAC	1
#define	STATE_WILL	2
#define	STATE_WONT	3
#define	STATE_DO	4
#define	STATE_DONT	5
#define	STATE_SB	6
#define	STATE_SB_IAC	7
#define	STATE_FAIL	10
#define	STATE_RESOLVE	11
#define	STATE_CONNECT	12

#define	BUFFER_SIZE	512

#ifdef DEBUG
#define	LOG(...)	printf(__VA_ARGS__)
#else
#define LOG(...)
#endif

static const char* telnet_option_names[50] = {
	/* 0x00 */ "TRANSMIT-BINARY",
	/* 0x01 */ "ECHO",
	/* 0x02 */ "RECONNECT",
	/* 0x03 */ "SUPPRESS-GO-AHEAD",
	/* 0x04 */ "APPROX-MESSAGE-SIZE-NEGOTIATION",
	/* 0x05 */ "STATUS",
	/* 0x06 */ "TIMING-MARK",
	/* 0x07 */ "RCTE",
	/* 0x08 */ "OUTPUT-LINE-WIDTH",
	/* 0x09 */ "OUTPUT-PAGE-SIZE",
	/* 0x0A */ "NAOCRD",
	/* 0x0B */ "NAOHTS",
	/* 0x0C */ "NAOHTD",
	/* 0x0D */ "NAOFFD",
	/* 0x0E */ "NAOVTS",
	/* 0x0F */ "NAOVTD",
	/* 0x10 */ "NAOLFD",
	/* 0x11 */ "EXTEND-ASCII",
	/* 0x12 */ "LOGOUT",
	/* 0x13 */ "BM",
	/* 0x14 */ "DET",
	/* 0x15 */ "SUPDUP",
	/* 0x16 */ "SUPDUP-OUTPUT",
	/* 0x17 */ "SEND-LOCATION",
	/* 0x18 */ "TERMINAL-TYPE",
	/* 0x19 */ "END-OF-RECORD",
	/* 0x1A */ "TUID",
	/* 0x1B */ "OUTMRK",
	/* 0x1C */ "TTYLOC",
	/* 0x1D */ "3270-REGIME",
	/* 0x1E */ "X.3-PAD",
	/* 0x1F */ "NAWS",
	/* 0x20 */ "TERMINAL-SPEED",
	/* 0x21 */ "TOGGLE-FLOW-CONTROL",
	/* 0x22 */ "LINEMODE",
	/* 0x23 */ "X-DISPLAY-LOCATION",
	/* 0x24 */ "ENVIRON",
	/* 0x25 */ "AUTHENTICATION",
	/* 0x26 */ "ENCRYPT",
	/* 0x27 */ "NEW-ENVIRON",
	/* 0x28 */ "TN3270E",
	/* 0x29 */ "XAUTH",
	/* 0x2A */ "CHARSET",
	/* 0x2B */ "RSP",
	/* 0x2C */ "COM-PORT-OPTION",
	/* 0x2D */ "SUPPRESS-LOCAL-ECHO",
	/* 0x2E */ "STARTTLS",
	/* 0x2F */ "KERMIT",
	/* 0x30 */ "SEND-URL",
	/* 0x31 */ "FORWARD_X"
};

#ifdef _WIN32
static WSADATA wsa;
static bool wsa_initialized = false;

#define MSG_NOSIGNAL	0
#define	close		closesocket

const char* hstrerror(int err)
{
	const char* s;
	FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPSTR)&s, 0, NULL);
	return s;
}

const char* geterror(void)
{
	const char* s;
	int err = WSAGetLastError();
	FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPSTR)&s, 0, NULL);
	return s;
}
#else
const char* geterror(void)
{
	return strerror(errno);
}
#endif

const char* TELNETGetOptionName(unsigned char c)
{
	if(c < 50) {
		return telnet_option_names[c];
	} else {
		return "???";
	}
}

bool TELNETInit(TELNET* telnet)
{
	memset(telnet, 0, sizeof(TELNET));

	telnet->socket = -1;
	telnet->connected = 0;
	telnet->state = 0;

	telnet->buf = (unsigned char*) malloc(BUFFER_SIZE);
	if(!telnet->buf) {
		telnet->state = STATE_FAIL;
		return false;
	}
	telnet->read_ptr = 0;
	telnet->write_ptr = 0;
	telnet->count = 0;

	/* this buffer is one larger than BUFFER_SIZE for a NUL terminator */
	telnet->sb_buf = (unsigned char*) malloc(BUFFER_SIZE + 1);
	if(!telnet->sb_buf) {
		free(telnet->buf);
		telnet->buf = NULL;
		telnet->state = STATE_FAIL;
		return false;
	}
	telnet->sb_write_ptr = 0;

	telnet->rxbuf = (unsigned char*) malloc(TELNET_BUFFER_SIZE);
	if(!telnet->rxbuf) {
		free(telnet->sb_buf);
		free(telnet->buf);
		telnet->sb_buf = NULL;
		telnet->buf = NULL;
		telnet->state = STATE_FAIL;
		return false;
	}
	telnet->bufsz = 0;
	telnet->bufrd = 0;

#ifdef _WIN32
	if(!wsa_initialized) {
		wsa_initialized = true;
		if(WSAStartup(MAKEWORD(2, 2), &wsa) != NO_ERROR) {
			free(telnet->rxbuf);
			free(telnet->sb_buf);
			free(telnet->buf);
			telnet->rxbuf = NULL;
			telnet->sb_buf = NULL;
			telnet->buf = NULL;
			telnet->state = STATE_FAIL;
			return false;
		}
	}
#endif

	return true;
}

void TELNETDestroy(TELNET* telnet)
{
	TELNETDisconnect(telnet);

	if(telnet->buf) {
		free(telnet->buf);
		telnet->buf = NULL;
	}

	if(telnet->sb_buf) {
		free(telnet->sb_buf);
		telnet->sb_buf = NULL;
	}

	if(telnet->rxbuf) {
		free(telnet->rxbuf);
		telnet->rxbuf = NULL;
	}
}

void TELNETSetUserData(TELNET* telnet, void* userdata)
{
	telnet->userdata = userdata;
}

void TELNETRxString(TELNET* telnet, const char* s)
{
	if(telnet->rx) {
		for(; *s; s++) {
			telnet->rx(telnet->userdata, *s);
		}
	}
}

void TELNETRxError(TELNET* telnet, const char* what, const char* msg)
{
	TELNETRxString(telnet, what);
	TELNETRxString(telnet, " failed: ");
	TELNETRxString(telnet, msg);
	TELNETRxString(telnet, "\r\n");

	printf("[TELNET] %s failed: %s\n", what, msg);
}

void TELNETRequestLocalOption(TELNET* telnet, unsigned char option, bool enable)
{
	LOG("[TELNET] TX %s %s [%d]\n", enable ? "WILL" : "WONT", TELNETGetOptionName(option), option);
	TELNETSendRaw(telnet, IAC, 0);
	TELNETSendRaw(telnet, enable ? WILL : WONT, 0);
	TELNETSendRaw(telnet, option, 1);

	if(option < 64) {
		telnet->local_options_requested |= 1ULL << option;
	}
}

void TELNETRequestRemoteOption(TELNET* telnet, unsigned char option, bool enable)
{
	LOG("[TELNET] TX %s %s [%d]\n", enable ? "DO" : "DONT", TELNETGetOptionName(option), option);
	TELNETSendRaw(telnet, IAC, 0);
	TELNETSendRaw(telnet, enable ? DO : DONT, 0);
	TELNETSendRaw(telnet, option, 1);

	if(option < 64) {
		telnet->remote_options_requested |= 1ULL << option;
	}
}

void TELNETConnected(TELNET* telnet)
{
	telnet->connected = 1;
	telnet->state = STATE_TEXT;
	TELNETRxString(telnet, "Connected.\r\n");
	TELNETRequestLocalOption(telnet, SUPPRESS_GA, true);
	TELNETRequestRemoteOption(telnet, SUPPRESS_GA, true);
	TELNETRequestLocalOption(telnet, TRANSMIT_BINARY, true);
	TELNETRequestRemoteOption(telnet, TRANSMIT_BINARY, true);
	TELNETRequestRemoteOption(telnet, ECHO, true);
	TELNETRequestLocalOption(telnet, LINEMODE, false);
	TELNETRequestLocalOption(telnet, NAWS, true);
}

#ifndef USE_GETADDRINFO_A
void TELNETConnect(TELNET* telnet, const char* hostname, int port)
{
	struct sockaddr_in sin;
	struct hostent* he;
	memset(&sin, 0, sizeof(sin));

	if(telnet->state == STATE_FAIL) {
		return;
	}

	/* always disconnect first */
	TELNETDisconnect(telnet);

	he = gethostbyname(hostname);
	if(!he) {
		const char* str = hstrerror(h_errno);
		TELNETRxError(telnet, "gethostbyname", str);
		return;
	}

	sin.sin_family = AF_INET;
	sin.sin_port = htons(port);
	sin.sin_addr = *((struct in_addr*) he->h_addr);

	TELNETConnectTo(telnet, AF_INET, (struct sockaddr*) &sin, sizeof(struct sockaddr_in));
}
#else
void TELNETConnect(TELNET* telnet, const char* hostname, int port)
{
	if(telnet->state == STATE_FAIL) {
		return;
	}

	/* always disconnect first */
	TELNETDisconnect(telnet);

	/* make sure the hostname stays there until our resolution is complete */
	if(telnet->hostname) {
		free(telnet->hostname);
	}

	telnet->hostname = strdup(hostname);
	if(!telnet->hostname) {
		TELNETRxError(telnet, "strdup", strerror(errno));
		return;
	}

	telnet->port = port;

	TELNETRxString(telnet, "Resolving hostname ");
	TELNETRxString(telnet, telnet->hostname);
	TELNETRxString(telnet, " ...\r\n");

	memset(&telnet->hints, 0, sizeof(telnet->hints));

	telnet->hints.ai_family = AF_UNSPEC;     /* allow IPv4 or IPv6 */
	telnet->hints.ai_socktype = SOCK_STREAM; /* we need TCP only */
	telnet->hints.ai_flags = AI_NUMERICSERV; /* probably irrelevant */
	telnet->hints.ai_protocol = 0; /* any protocol */
	telnet->hints.ai_canonname = NULL;
	telnet->hints.ai_addr = NULL;
	telnet->hints.ai_next = NULL;

	telnet->lookup.ar_name = telnet->hostname;
	telnet->lookup.ar_service = NULL;
	telnet->lookup.ar_request = &telnet->hints;
	telnet->lookup.ar_result = NULL;

	struct gaicb* lookup = { &telnet->lookup };

	int error = getaddrinfo_a(GAI_NOWAIT, &lookup, 1, NULL);
	if(error) {
		free(telnet->hostname);
		telnet->hostname = NULL;
		TELNETRxError(telnet, "Hostname resolution", gai_strerror(error));
		return;
	}

	telnet->state = STATE_RESOLVE;
}
#endif

bool TELNETConnectTo(TELNET* telnet, int family, struct sockaddr* target, int addr_size)
{
	if(telnet->state == STATE_FAIL) {
		return false;
	}

	if(telnet->state != STATE_CONNECT) {
		TELNETDisconnect(telnet);
		telnet->state = 0;
	}

	/* clear complete TELNET state */
	telnet->local_options = 0;
	telnet->local_options_requested = 0;
	telnet->remote_options = 0;
	telnet->remote_options_requested = 0;
	telnet->read_ptr = 0;
	telnet->write_ptr = 0;
	telnet->count = 0;
	telnet->sb_write_ptr = 0;
	telnet->bufsz = 0;
	telnet->bufrd = 0;

	telnet->socket = socket(family, SOCK_STREAM, 0);
	if(telnet->socket == -1) {
#ifdef USE_GETADDRINFO_A
		if(errno == EPROTONOSUPPORT || errno == EAFNOSUPPORT) {
			telnet->socket = -1;
			return false;
		}
#endif
		const char* str = geterror();
		TELNETRxError(telnet, "socket", str);
		return false;
	}

#ifdef _WIN32
	u_long mode = 1;
	if(ioctlsocket(telnet->socket, FIONBIO, &mode) != NO_ERROR) {
		const char* str = geterror();
		close(telnet->socket);
		telnet->socket = -1;
		TELNETRxError(telnet, "ioctlsocket", str);
		return false;
	}
#else
	int flags = fcntl(telnet->socket, F_GETFL, 0);
	if(flags == -1) {
		const char* str = geterror();
		close(telnet->socket);
		telnet->socket = -1;
		TELNETRxError(telnet, "fcntl", str);
		return false;
	}

	if(fcntl(telnet->socket, F_SETFL, flags | O_NONBLOCK) == -1) {
		const char* str = geterror();
		close(telnet->socket);
		telnet->socket = -1;
		TELNETRxError(telnet, "fcntl", str);
		return false;
	}
#endif

	int nodelay = 1;
#ifdef _WIN32
	if(setsockopt(telnet->socket, IPPROTO_TCP, TCP_NODELAY, (char*) &nodelay, sizeof(nodelay)) == -1) {
#else
	if(setsockopt(telnet->socket, SOL_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay)) == -1) {
#endif
		const char* str = geterror();
		TELNETRxError(telnet, "setsockopt", str);
	}

	int keepalive = 1;
#ifdef _WIN32
	if(setsockopt(telnet->socket, SOL_SOCKET, SO_KEEPALIVE, (char*) &keepalive, sizeof(keepalive)) == -1) {
#else
	if(setsockopt(telnet->socket, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive)) == -1) {
#endif
		const char* str = geterror();
		TELNETRxError(telnet, "setsockopt", str);
	}

	if(connect(telnet->socket, target, addr_size) == -1) {
#ifdef _WIN32
		if(WSAGetLastError() != WSAEWOULDBLOCK) {
#else
		if(errno != EINPROGRESS) {
#endif
#ifdef USE_GETADDRINFO_A
			if(errno == ENETUNREACH || errno == EAFNOSUPPORT || errno == EINVAL) {
				close(telnet->socket);
				telnet->socket = -1;
				return false;
			}
#endif

			const char* str = geterror();
			close(telnet->socket);
			telnet->socket = -1;
			TELNETRxError(telnet, "connect", str);
			return false;
		}
	} else {
		TELNETConnected(telnet);
	}

	return true;
}

void TELNETDisconnect(TELNET* telnet)
{
#ifdef USE_GETADDRINFO_A
	if(telnet->state == STATE_RESOLVE) {
		if(gai_cancel(&telnet->lookup) == EAI_NOTCANCELED) {
			/* wait until the request is done */
			const struct gaicb* const lookup = { &telnet->lookup };
			gai_suspend(&lookup, 1, NULL); /* ignore return value here */
		}
	}

	if(telnet->hostname) {
		free(telnet->hostname);
		telnet->hostname = NULL;
	}

	if(telnet->lookup.ar_result) {
		freeaddrinfo(telnet->lookup.ar_result);
		telnet->lookup.ar_result = NULL;
		telnet->next_addr = NULL;
	}
#endif

	telnet->connected = 0;
	if(telnet->socket != -1) {
		close(telnet->socket);
		telnet->socket = -1;
	}
	telnet->state = 0;
}

#ifdef USE_GETADDRINFO_A
void TELNETConnectNext(TELNET* telnet)
{
	if(telnet->next_addr == NULL) {
		return;
	}

	/* this loop must always terminate, because next_addr is a linked list which ends with NULL */
	while(true) {
		struct addrinfo* addr = telnet->next_addr;
		if(!addr) {
			TELNETRxString(telnet, "Failed to connect to host\r\n");
			TELNETDisconnect(telnet);
			return;
		}
		switch(addr->ai_family) {
			case AF_INET:
				((struct sockaddr_in*) addr->ai_addr)->sin_port = htons(telnet->port);
				break;
			case AF_INET6:
				((struct sockaddr_in6*) addr->ai_addr)->sin6_port = htons(telnet->port);
				break;
		}
		telnet->next_addr = addr->ai_next;

#ifdef DEBUG
		char buf[256];
		int err = getnameinfo(addr->ai_addr, addr->ai_addrlen, buf, sizeof(buf), NULL, 0, NI_NUMERICHOST);
		if(err) {
			printf("[TELNET] getnameinfo(): %s", gai_strerror(err));
		} else {
			const char* af = "unknown";
			switch(addr->ai_family) {
				case AF_INET:
					af = "IPv4";
					break;
				case AF_INET6:
					af = "IPv6";
					break;
			}
			printf("[TELNET] Trying to connect to %s (%s)\n", buf, af);
		}
#endif

		if(TELNETConnectTo(telnet, addr->ai_family, addr->ai_addr, addr->ai_addrlen)) {
			break;
		}
	}
}
#endif

#ifdef _WIN32
#define	WINCAST	(char*)
#else
#define	WINCAST
#endif

void TELNETPollConnect(TELNET* telnet)
{
	fd_set wfds;
	struct timeval timeout;

	if(telnet->state == STATE_RESOLVE) {
		return;
	}

	/* this works completely differently on Windows where this check does NOT apply */
#ifndef _WIN32
	if(telnet->socket >= FD_SETSIZE) {
		TELNETRxString(telnet, "Socket handle out of range\r\n");
		LOG("[TELNET] Socket = %d, FD_SETSIZE = %d\n", telnet->socket, FD_SETSIZE);
		TELNETDisconnect(telnet);
		return;
	}
#endif

	FD_ZERO(&wfds);
	FD_SET(telnet->socket, &wfds);

	timeout.tv_sec = 0;
	timeout.tv_usec = 1000;

	int sel = select(telnet->socket + 1, NULL, &wfds, NULL, &timeout);
	if(sel == -1) {
		const char* str = geterror();
		TELNETDisconnect(telnet);
		TELNETRxError(telnet, "select", str);
		return;
	} else if(sel == 0) {
		// timeout
		return;
	} else if(FD_ISSET(telnet->socket, &wfds)) {
		/* did we succeed? */
		int err = 0;
#ifdef _WIN32
		int len = sizeof(err);
#else
		socklen_t len = sizeof(err);
#endif
		if(getsockopt(telnet->socket, SOL_SOCKET, SO_ERROR, WINCAST &err, &len) == -1) {
			int error = errno;
#ifdef USE_GETADDRINFO_A
			if(error == ECONNREFUSED || error == ENETUNREACH || error == EAFNOSUPPORT) {
				close(telnet->socket);
				telnet->socket = -1;

				TELNETConnectNext(telnet);
				return;
			}
#endif

			TELNETDisconnect(telnet);
			TELNETRxError(telnet, "connect", strerror(error));
			return;
		} else if(err != 0) {
			/* this definitely fails on timeout */
#ifdef USE_GETADDRINFO_A
			if(err == ECONNREFUSED || err == ENETUNREACH || err == EAFNOSUPPORT) {
				close(telnet->socket);
				telnet->socket = -1;

				TELNETConnectNext(telnet);
				return;
			}
#endif

			TELNETDisconnect(telnet);
			TELNETRxError(telnet, "connect", strerror(err));
			return;
		}

		/* there was no error, the socket is connected */
		TELNETConnected(telnet);
	}
}

void TELNETiSend(TELNET* telnet, unsigned char c, int immediate)
{
	if(c == IAC) {
		TELNETSendRaw(telnet, IAC, 0);
		TELNETSendRaw(telnet, IAC, immediate);
	} else {
		TELNETSendRaw(telnet, c, immediate);
	}
}

void TELNETSend(TELNET* telnet, unsigned char c)
{
	TELNETiSend(telnet, c, 1);
}

void TELNETBreak(TELNET* telnet)
{
	TELNETSendRaw(telnet, IAC, 0);
	TELNETSendRaw(telnet, BRK, 1);
}

void TELNETResize(TELNET* telnet, unsigned int width, unsigned int height)
{
	if(telnet->local_options & (1ULL << NAWS)) {
		LOG("[TELNET] TX SB %s [%d]\n", TELNETGetOptionName(NAWS), NAWS);
		TELNETSendRaw(telnet, IAC, 0);
		TELNETSendRaw(telnet, SB, 0);
		TELNETSendRaw(telnet, NAWS, 0);
		TELNETiSend(telnet, width >> 8, 0);
		TELNETiSend(telnet, (unsigned char) width, 0);
		TELNETiSend(telnet, height >> 8, 0);
		TELNETiSend(telnet, (unsigned char) height, 0);
		TELNETSendRaw(telnet, IAC, 0);
		TELNETSendRaw(telnet, SE, 1);
	}
}

void TELNETEnqueueTX(TELNET* telnet, unsigned char c)
{
	if(telnet->count >= BUFFER_SIZE) {
		/* the TX buffer is full; drop this byte */
#ifdef DEBUG
		printf("[TELNET] dropping byte %02X\n", c);
#endif
		return;
	}

	telnet->count++;
	telnet->buf[telnet->write_ptr++] = c;
	telnet->write_ptr %= BUFFER_SIZE;
}

int TELNETDrainTX(TELNET* telnet, int immediate)
{
	if(telnet->socket == -1) {
		return 0;
	}

	while(telnet->count > 0) {
		unsigned char ch = telnet->buf[telnet->read_ptr];

#ifdef _WIN32
		int moredata = 0;
#else
		int moredata = (!immediate || telnet->count > 1) ? MSG_MORE : 0;
#endif
		if(send(telnet->socket, WINCAST &ch, 1, MSG_NOSIGNAL | moredata) == -1) {
#ifdef _WIN32
			if(WSAGetLastError() == WSAEWOULDBLOCK) {
#else
			if(errno == EWOULDBLOCK || errno == EINTR) {
#endif
				return 0;
			}

			const char* str = geterror();
			TELNETDisconnect(telnet);
			TELNETRxError(telnet, "send", str);
			return 0;
		} else {
			telnet->read_ptr = (telnet->read_ptr + 1) % BUFFER_SIZE;
			telnet->count--;
		}
	}

	return 1;
}

void TELNETSendRaw(TELNET* telnet, unsigned char c, int immediate)
{
	if(telnet->state == STATE_RESOLVE) {
		TELNETEnqueueTX(telnet, c);
		return;
	}

	if(telnet->socket == -1) {
		return;
	}

	if(!telnet->connected) {
		TELNETPollConnect(telnet);
		if(telnet->socket == -1 && telnet->state != STATE_RESOLVE && telnet->state != STATE_CONNECT) {
			return;
		}

		if(!telnet->connected) {
			TELNETEnqueueTX(telnet, c);
			return;
		}
	} else if(telnet->count > 0) {
		if(!immediate) {
			TELNETEnqueueTX(telnet, c);
			return;
		} else if(!TELNETDrainTX(telnet, 0)) {
			TELNETEnqueueTX(telnet, c);
			return;
		}
	}

	if(!immediate) {
		TELNETEnqueueTX(telnet, c);
		return;
	}

	if(send(telnet->socket, WINCAST &c, 1, MSG_NOSIGNAL) == -1) {
#ifdef _WIN32
		if(WSAGetLastError() == WSAEWOULDBLOCK) {
#else
		if(errno == EWOULDBLOCK || errno == EINTR) {
#endif
			/* the socket's TX queue is full or we got interrupted, put this byte into our own queue */
			TELNETEnqueueTX(telnet, c);
			return;
		}

		const char* str = geterror();
		TELNETDisconnect(telnet);
		TELNETRxError(telnet, "send", str);
	}
}

void TELNETSendRawString(TELNET* telnet, const char* s, int immediate)
{
	for(; *s; s++) {
		TELNETSendRaw(telnet, *s, immediate);
	}
}

void TELNETProcessSB(TELNET* telnet)
{
	if(telnet->sb_write_ptr < 2) {
		LOG("[TELNET] SB failed: no option name / command received\n");
		return;
	} else if(telnet->sb_overflow) {
		LOG("[TELNET] SB %s [%d] failed: subnegotiation too long\n", TELNETGetOptionName(telnet->sb_buf[0]),
				telnet->sb_buf[0]);
		return;
	}

	LOG("[TELNET] RX SB %s [%d]\n", TELNETGetOptionName(telnet->sb_buf[0]), telnet->sb_buf[0]);
	switch(telnet->sb_buf[0]) {
		case TERMINAL_TYPE:
			if(telnet->sb_write_ptr == 2 && telnet->sb_buf[1] == SEND) {
				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, SB, 0);
				TELNETSendRaw(telnet, TERMINAL_TYPE, 0);
				TELNETSendRaw(telnet, IS, 0);
				TELNETSendRawString(telnet, "DEC-VT220", 0);
				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, SE, 1);
			}
			break;
		case NEW_ENVIRON:
			if(telnet->sb_buf[1] == SEND) {
				int i = 0;
#ifdef DEBUG
				int var_start = 0;
				int var_type = 0;
#endif
				int state = 0;
				for(i = 2; i < telnet->sb_write_ptr; i++) {
					switch(state) {
						case 0: /* type */
							state = 1;
#ifdef DEBUG
							var_type = telnet->sb_buf[i];
							var_start = i + 1;
#endif
							break;
						case 1: /* name */
							switch(telnet->sb_buf[i]) {
								case VAR:
								case USERVAR:
									/* undefined */
									state = 1;
#ifdef DEBUG
									var_type = telnet->sb_buf[i];
									telnet->sb_buf[i] = 0;
									LOG("[TELNET] VAR [%d]: %s\n", var_type, &telnet->sb_buf[var_start]);
									var_start = i + 1;
#endif
									break;
								/* default: nothing */
							}
							break;
					}
				}

#ifdef DEBUG
				if(state == 1) {
					telnet->sb_buf[i] = 0;
					LOG("[TELNET] VAR [%d]: %s\n", var_type, &telnet->sb_buf[var_start]);
				}
#endif

				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, SB, 0);
				TELNETSendRaw(telnet, NEW_ENVIRON, 0);
				TELNETSendRaw(telnet, IS, 0);
#if 0
				TELNETSendRaw(telnet, USERVAR, 0);
				TELNETSendRawString(telnet, "TERM", 0);
				TELNETSendRaw(telnet, VALUE, 0);
				TELNETSendRawString(telnet, "vt220", 0);
				TELNETSendRaw(telnet, USERVAR, 0);
				TELNETSendRawString(telnet, "LANG", 0);
				TELNETSendRaw(telnet, VALUE, 0);
				TELNETSendRawString(telnet, "C", 0);
#endif
				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, SE, 1);
			}
			break;
	}

}

void TELNETProcess(TELNET* telnet, unsigned char c)
{
	switch(telnet->state) {
		case STATE_TEXT:
			switch(c) {
				case IAC:
					telnet->state = STATE_IAC;
					break;
				default:
					if(telnet->rx) {
						telnet->rx(telnet->userdata, c);
					}
					break;
			}
			break;
		case STATE_IAC:
			switch(c) {
				case IAC:
					telnet->state = STATE_TEXT;
					if(telnet->rx) {
						telnet->rx(telnet->userdata, c);
					}
					break;
				case WILL:
					telnet->state = STATE_WILL;
					break;
				case WONT:
					telnet->state = STATE_WONT;
					break;
				case DO:
					telnet->state = STATE_DO;
					break;
				case DONT:
					telnet->state = STATE_DONT;
					break;
				case SB:
					telnet->state = STATE_SB;
					telnet->sb_write_ptr = 0;
					telnet->sb_overflow = false;
					break;
				default:
					telnet->state = STATE_TEXT;
					break;
			}
			break;
		case STATE_WILL:
			telnet->state = STATE_TEXT;
			LOG("[TELNET] RX WILL %s [%d]\n", TELNETGetOptionName(c), c);
			if(c < 64 && telnet->remote_options_requested & (1ULL << c)) {
				telnet->remote_options_requested &= ~(1ULL << c);
				telnet->remote_options |= 1ULL << c;
			} else {
				switch(c) {
					case SUPPRESS_GA:
					case TRANSMIT_BINARY:
					case ECHO:
					case TERMINAL_TYPE:
						LOG("[TELNET] TX DO %s [%d]\n", TELNETGetOptionName(c), c);
						if(c < 64) {
							telnet->remote_options |= 1ULL << c;
						}
						TELNETSendRaw(telnet, IAC, 0);
						TELNETSendRaw(telnet, DO, 0);
						TELNETSendRaw(telnet, c, 1);
						break;
					default:
						LOG("[TELNET] TX DONT %s [%d]\n", TELNETGetOptionName(c), c);
						if(c < 64) {
							telnet->remote_options &= ~(1ULL << c);
						}
						TELNETSendRaw(telnet, IAC, 0);
						TELNETSendRaw(telnet, DONT, 0);
						TELNETSendRaw(telnet, c, 1);
						break;
				}
			}
			break;
		case STATE_WONT:
			telnet->state = STATE_TEXT;
			LOG("[TELNET] RX WONT %s [%d]\n", TELNETGetOptionName(c), c);
			if(c < 64 && telnet->remote_options_requested & (1ULL << c)) {
				telnet->remote_options_requested &= ~(1ULL << c);
				telnet->remote_options &= ~(1ULL << c);
			} else {
				LOG("[TELNET] TX DONT %s [%d]\n", TELNETGetOptionName(c), c);
				if(c < 64) {
					telnet->remote_options &= ~(1ULL << c);
				}
				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, DONT, 0);
				TELNETSendRaw(telnet, c, 1);
			}
			break;
		case STATE_DO:
			telnet->state = STATE_TEXT;
			LOG("[TELNET] RX DO %s [%d]\n", TELNETGetOptionName(c), c);
			if(c < 64 && telnet->local_options_requested & (1ULL << c)) {
				telnet->local_options_requested &= ~(1ULL << c);
				telnet->local_options |= 1ULL << c;
			} else {
				switch(c) {
					case TRANSMIT_BINARY:
					case SUPPRESS_GA:
					case TERMINAL_TYPE:
					case NAWS:
					case NEW_ENVIRON:
						LOG("[TELNET] TX WILL %s [%d]\n", TELNETGetOptionName(c), c);
						if(c < 64) {
							telnet->local_options |= 1ULL << c;
						}
						TELNETSendRaw(telnet, IAC, 0);
						TELNETSendRaw(telnet, WILL, 0);
						TELNETSendRaw(telnet, c, 1);
						break;
					default:
						LOG("[TELNET] TX WONT %s [%d]\n", TELNETGetOptionName(c), c);
						if(c < 64) {
							telnet->local_options &= ~(1ULL << c);
						}
						TELNETSendRaw(telnet, IAC, 0);
						TELNETSendRaw(telnet, WONT, 0);
						TELNETSendRaw(telnet, c, 1);
						break;
				}
			}
			break;
		case STATE_DONT:
			telnet->state = STATE_TEXT;
			LOG("[TELNET] DONT %s [%d]\n", TELNETGetOptionName(c), c);
			if(c < 64 && telnet->local_options_requested & (1ULL << c)) {
				telnet->local_options_requested &= ~(1ULL << c);
				telnet->local_options &= ~(1ULL << c);
			} else {
				LOG("[TELNET] TX WONT %s [%d]\n", TELNETGetOptionName(c), c);
				TELNETSendRaw(telnet, IAC, 0);
				TELNETSendRaw(telnet, WONT, 0);
				TELNETSendRaw(telnet, c, 1);
			}
			break;
		case STATE_SB:
			switch(c) {
				case IAC:
					telnet->state = STATE_SB_IAC;
					break;
				default:
					if(telnet->sb_write_ptr < BUFFER_SIZE) {
						telnet->sb_buf[telnet->sb_write_ptr++] = c;
					} else {
						telnet->sb_overflow = true;
					}
			}
			break;
		case STATE_SB_IAC:
			switch(c) {
				case SE:
					telnet->state = STATE_TEXT;
					TELNETProcessSB(telnet);
					break;
				case IAC:
					telnet->state = STATE_SB;
					if(telnet->sb_write_ptr < BUFFER_SIZE) {
						telnet->sb_buf[telnet->sb_write_ptr++] = IAC;
					} else {
						telnet->sb_overflow = true;
					}
					break;
				default:
					/* malformed data, abort subnegotiation */
					telnet->state = STATE_TEXT;
					break;
			}
			break;
	}
}

void TELNETPoll(TELNET* telnet)
{
	if(telnet->rxe && telnet->rx) {
		while(telnet->bufrd < telnet->bufsz) {
			if(telnet->rxe(telnet->userdata)) {
				TELNETProcess(telnet, telnet->rxbuf[telnet->bufrd++]);
			} else {
				break;
			}
		}
		if(telnet->bufrd >= telnet->bufsz) {
			telnet->bufrd = 0;
			telnet->bufsz = 0;
		} else {
			return;
		}
	}

#ifdef USE_GETADDRINFO_A
	switch(telnet->state) {
		case STATE_RESOLVE: {
			int result = gai_error(&telnet->lookup);
			if(result == EAI_INPROGRESS) {
				return;
			} else if(!result) {
				/* lookup completed, start connect sequence */
				TELNETRxString(telnet, "Connecting...\r\n");
				telnet->next_addr = telnet->lookup.ar_result;
				telnet->state = STATE_CONNECT;
				TELNETConnectNext(telnet);
			} else {
				TELNETRxError(telnet, "Hostname lookup", gai_strerror(result));
				TELNETDisconnect(telnet);
			}
			return;
		}
		case STATE_CONNECT: {
			TELNETPollConnect(telnet);
			if(!telnet->connected) {
				return;
			}
		}
	}
#endif
	if(telnet->socket == -1) {
		return;
	}

	if(!telnet->connected) {
		TELNETPollConnect(telnet);
		if(!telnet->connected) {
			return;
		}
	}

	TELNETDrainTX(telnet, 1);

	int n = recv(telnet->socket, WINCAST telnet->rxbuf, TELNET_BUFFER_SIZE, 0);
	if(n == -1) {
#ifdef _WIN32
		if(WSAGetLastError() == WSAEWOULDBLOCK) {
#else
		if(errno == EWOULDBLOCK || errno == EINTR) {
#endif
			return;
		}

		const char* str = geterror();
		TELNETDisconnect(telnet);
		TELNETRxError(telnet, "recv", str);
	} else if(n == 0) {
		TELNETDisconnect(telnet);
		TELNETRxString(telnet, "\r\nDisconnected");
	} else if(telnet->rxe && telnet->rx) {
		telnet->bufsz = n;
		telnet->bufrd = 0;
		while(telnet->bufrd < telnet->bufsz) {
			if(telnet->rxe(telnet->userdata)) {
				TELNETProcess(telnet, telnet->rxbuf[telnet->bufrd++]);
			} else {
				break;
			}
		}
	} else {
		for(int i = 0; i < n; i++) {
			TELNETProcess(telnet, telnet->rxbuf[i]);
		}
	}
}

bool TELNETIsConnected(TELNET* telnet)
{
	return telnet->state == STATE_RESOLVE || telnet->state == STATE_CONNECT || telnet->socket != -1;
}
