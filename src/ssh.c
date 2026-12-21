#if defined(RPI) && !defined(USE_SSH)
#define	USE_SSH
#endif

#ifdef USE_SSH

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libssh/libssh.h>

#ifndef _WIN32
#include <unistd.h>
#include <sys/mman.h>
#endif

#include "vt.h"
#include "ssh.h"

#define	BUFFER_SIZE		512

#define	VTCTRL(x)		((x) - 0x40)

#define	STATE_DISCONNECTED	0
#define	STATE_CONNECTING	1
#define	STATE_SERVER_PUBKEY	2
#define	STATE_AUTH_NONE		3
#define	STATE_AUTH_KEY_CHECK	4
#define	STATE_AUTH_KEY_INPUT	5
#define	STATE_AUTH_KEY		6
#define	STATE_AUTH_PASS_INPUT	7
#define	STATE_AUTH_PASSWORD	8
#define	STATE_CHANNEL_NEW	9
#define	STATE_CHANNEL_OPEN	10
#define	STATE_PTY_REQUEST	11
#define	STATE_SHELL_REQUEST	12
#define	STATE_CONNECTED		13

static const unsigned char pty_modes[] = {
};

bool SSHInit(SSH* self)
{
	memset(self, 0, sizeof(SSH));

#ifndef _WIN32
	size_t size = BUFFER_SIZE;
	int pagesize = sysconf(_SC_PAGESIZE);
	if(size % pagesize) {
		size += pagesize - (size % pagesize);
	}
	self->input_buffer = (char*) aligned_alloc(pagesize, size);
	if(!self->input_buffer) {
		return false;
	}
	if(mlock(self->input_buffer, size) == -1) {
		printf("[SSH] failed to lock input buffer in memory: %s\n", strerror(errno));
	}
	explicit_bzero(self->input_buffer, size);
#else
	self->input_buffer = (char*) malloc(BUFFER_SIZE);
	if(!self->input_buffer) {
		return false;
	}
#endif

	self->input_end = 0;

	self->rxbuf = (unsigned char*) malloc(SSH_BUFFER_SIZE);
	self->bufsz = 0;
	self->bufrd = 0;

	if(!self->rxbuf) {
#ifndef _WIN32
		munlock(self->input_buffer, size);
#endif
		free(self->input_buffer);
		self->input_buffer = NULL;
		return false;
	}

	self->width = 80;
	self->height = 24;

	return true;
}

void SSHDestroy(SSH* self)
{
	SSHDisconnect(self);
#ifndef _WIN32
	if(self->input_buffer) {
		size_t size = BUFFER_SIZE;
		int pagesize = sysconf(_SC_PAGESIZE);
		if(size % pagesize) {
			size += pagesize - (size % pagesize);
		}
		explicit_bzero(self->input_buffer, size);
		munlock(self->input_buffer, size);
	}
#endif
	if(self->rxbuf) {
		free(self->rxbuf);
		self->rxbuf = NULL;
	}

	if(self->input_buffer) {
		free(self->input_buffer);
		self->input_buffer = NULL;
	}
}

void SSHConnect(SSH* self, const char* hostname, int port, const char* username)
{
	SSHDisconnect(self);

	/* reset buffer */
	self->bufsz = 0;
	self->bufrd = 0;

	ASSERT(hostname);
	ASSERT(self->session == NULL);
	ASSERT(self->pty == NULL);
	ASSERT(self->state == STATE_DISCONNECTED);

	self->session = ssh_new();
	if(!self->session) {
		SSHRxError(self, "ssh_new", strerror(errno));
		return;
	}

	int nodelay = 1;
	long timeout = 10;
	int config = 0;
	int family = SSH_ADDRESS_FAMILY_ANY;

	ssh_options_set(self->session, SSH_OPTIONS_HOST, hostname);
	ssh_options_set(self->session, SSH_OPTIONS_PORT, &port);
	ssh_options_set(self->session, SSH_OPTIONS_USER, username);
	ssh_options_set(self->session, SSH_OPTIONS_NODELAY, &nodelay);
	ssh_options_set(self->session, SSH_OPTIONS_ADDRESS_FAMILY, &family);
	ssh_options_set(self->session, SSH_OPTIONS_TIMEOUT, &timeout);
	ssh_options_set(self->session, SSH_OPTIONS_PROCESS_CONFIG, &config);
#ifdef DEBUG
	int verbosity = SSH_LOG_PROTOCOL;
	ssh_options_set(self->session, SSH_OPTIONS_LOG_VERBOSITY, &verbosity);
#else
	int verbosity = SSH_LOG_NOLOG;
	ssh_options_set(self->session, SSH_OPTIONS_LOG_VERBOSITY, &verbosity);
#endif
	ssh_set_blocking(self->session, 0);

	self->state = STATE_CONNECTING;
	SSHRxString(self, "Connecting to ");
	if(username) {
		SSHRxString(self, username);
		SSHRxString(self, "@");
	}
	SSHRxString(self, hostname);
	SSHRxString(self, "\r\n");
}

void SSHDisconnect(SSH* self)
{
	/* make sure the input buffer is always cleared of any passphrases/passwords */
	if(self->input_buffer) {
		memset(self->input_buffer, 0, BUFFER_SIZE);
	}

	if(self->hostkey_hash) {
		ssh_clean_pubkey_hash(&self->hostkey_hash);
	}

	if(self->pubkey) {
		ssh_key_free(self->pubkey);
		self->pubkey = NULL;
	}

	if(self->privkey) {
		ssh_key_free(self->privkey);
		self->privkey = NULL;
	}

	if(self->session) {
		if(self->state != STATE_DISCONNECTED) {
			if(self->pty) {
				/* send EOF and close might respond with SSH_AGAIN,
				 * we ignore it here because we cannot wait anyway */
				ssh_channel_send_eof(self->pty);
				ssh_channel_close(self->pty);
				ssh_channel_free(self->pty);
				self->pty = NULL;
			}
			ssh_disconnect(self->session);
			self->state = STATE_DISCONNECTED;
		}

		ssh_free(self->session);
		self->session = NULL;

		SSHRxString(self, "Disconnected\r\n");
	}
}

void SSHSetUserData(SSH* self, void* userdata)
{
	self->userdata = userdata;
}

void SSHSetKey(SSH* self, enum ssh_keytypes_e type, const char* private_key, const char* public_key)
{
	self->key_type = type;
	self->private_key = private_key;
	self->public_key = public_key;
}

void SSHRxString(SSH* self, const char* s)
{
	if(self->rx) {
		for(; *s; s++) {
			self->rx(self->userdata, *s);
		}
	}
}

void SSHRxUnixString(SSH* self, const char* s)
{
	if(self->rx) {
		for(; *s; s++) {
			if(*s == '\n') {
				self->rx(self->userdata, '\r');
				self->rx(self->userdata, '\n');
			} else {
				self->rx(self->userdata, *s);
			}
		}
	}
}

void SSHRxError(SSH* self, const char* what, const char* msg)
{
	SSHRxString(self, what);
	SSHRxString(self, " failed: ");
	SSHRxString(self, msg);
	SSHRxString(self, "\r\n");

	printf("[SSH] %s failed: %s\n", what, msg);
}

void SSHSend(SSH* self, unsigned char c)
{
	int result;
	switch(self->state) {
		case STATE_SERVER_PUBKEY:
			switch(c) {
				case 'y':
				case 'Y':
					self->input_buffer[0] = 'Y';
					SSHRxString(self, "Y\b");
					break;
				case 'n':
				case 'N':
					self->input_buffer[0] = 'N';
					SSHRxString(self, "N\b");
					break;
				case CR:
				case LF:
					SSHRxString(self, "\r\n");
					if(self->input_buffer[0] == 'Y') {
						self->state = STATE_AUTH_NONE;
						if(self->add_hostkey) {
							self->add_hostkey(self->userdata, self->hostkey_hash,
									self->hostkey_len);
						}
						ssh_clean_pubkey_hash(&self->hostkey_hash);
					} else {
						ssh_clean_pubkey_hash(&self->hostkey_hash);
						SSHDisconnect(self);
					}
					break;
			}
			break;
		case STATE_AUTH_KEY_INPUT:
			switch(c) {
				case VTCTRL('U'):
					memset(self->input_buffer, 0, BUFFER_SIZE);
					self->input_end = 0;
					break;
				case DEL:
				case BS:
					if(self->input_end > 0) {
						self->input_buffer[--self->input_end] = 0;
					}
					break;
				case CR:
				case LF:
					SSHRxString(self, "\r\n");
					self->state = STATE_AUTH_KEY;
					break;
				default:
					/* full 8bit input is allowed here */
					if(((c >= 0x20 && c < 0x7F) || (c >= 0x9F && c < 0xFF))
							&& (self->input_end + 1 < BUFFER_SIZE)) {
						self->input_buffer[self->input_end++] = c;
					}
					break;
			}
			break;
		case STATE_AUTH_PASS_INPUT:
			switch(c) {
				case VTCTRL('U'):
					memset(self->input_buffer, 0, BUFFER_SIZE);
					self->input_end = 0;
					break;
				case DEL:
				case BS:
					if(self->input_end > 0) {
						self->input_buffer[--self->input_end] = 0;
					}
					break;
				case CR:
				case LF:
					SSHRxString(self, "\r\n");
					self->state = STATE_AUTH_PASSWORD;
					break;
				default:
					if(c >= 0x20 && c < 0x7F) {
						if(self->input_end + 1 < BUFFER_SIZE) {
							self->input_buffer[self->input_end++] = c;
						}
					} else if(c >= 0x7F) {
						SSHRxString(self, "?");
					}
					break;
			}
			break;
		case STATE_CONNECTED:
			if(!ssh_channel_is_open(self->pty) || ssh_channel_is_eof(self->pty)) {
				SSHDisconnect(self);
				return;
			}

			result = ssh_channel_write(self->pty, &c, 1);
			if(result == SSH_AGAIN) {
				/* TODO: implement TX ringbuffer here? */
				printf("[SSH] ssh_channel_write blocked, dropped character\n");
			} else if(result != 1) {
				SSHRxError(self, "ssh_channel_write", ssh_get_error(self->session));
				SSHDisconnect(self);
				return;
			}
			break;
	}
}

void SSHBreak(SSH* self)
{
	if(self->state == STATE_CONNECTED) {
		int result = ssh_channel_request_send_break(self->pty, 500);
		if(result == SSH_ERROR) {
			SSHRxError(self, "ssh_channel_request_send_break", ssh_get_error(self->session));
			SSHDisconnect(self);
			return;
		}
	}
}

void SSHResize(SSH* self, unsigned int width, unsigned int height)
{
	self->width = width;
	self->height = height;

	if(self->state == STATE_CONNECTED) {
		int result = ssh_channel_change_pty_size(self->pty, width, height);
		if(result == SSH_ERROR) {
			SSHRxError(self, "ssh_channel_change_pty_size", ssh_get_error(self->session));
			SSHDisconnect(self);
			return;
		}
	}
}

void SSHPoll(SSH* self)
{
	if(self->rxe && self->rx) {
		while(self->bufrd < self->bufsz) {
			if(self->rxe(self->userdata)) {
				self->rx(self->userdata, self->rxbuf[self->bufrd++]);
			} else {
				break;
			}
		}
		if(self->bufrd >= self->bufsz) {
			self->bufrd = 0;
			self->bufsz = 0;
		} else {
			return;
		}
	}

	int result;
	switch(self->state) {
		case STATE_CONNECTING:
			result = ssh_connect(self->session);
			if(result == SSH_ERROR) {
				SSHRxError(self, "ssh_connect", ssh_get_error(self->session));
				ssh_free(self->session);
				self->session = NULL;
				self->state = STATE_DISCONNECTED;
			} else if(result == SSH_OK) {
#ifdef DEBUG
				printf("[SSH] connected\n");
#endif
				self->state = STATE_SERVER_PUBKEY;
				self->input_buffer[0] = 'N';

				ssh_key key;
				if(ssh_get_server_publickey(self->session, &key) != SSH_OK) {
					SSHRxError(self, "ssh_connect", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				} else {
#ifdef DEBUG
					printf("[SSH] host key retrieved\n");
#endif
					unsigned char* hash;
					size_t hlen;
					if(ssh_get_publickey_hash(key, SSH_PUBLICKEY_HASH_SHA256, &hash, &hlen) != SSH_OK) {
						SSHRxError(self, "ssh_get_publickey_hash", ssh_get_error(self->session));
						ssh_key_free(key);
						SSHDisconnect(self);
						return;
					} else {
						if(self->hostkey) {
							result = self->hostkey(self->userdata, hash, hlen);
						} else {
							result = SSH_KNOWN_HOSTS_UNKNOWN;
						}
						switch(result) {
							case SSH_KNOWN_HOSTS_OK:
								/* the host key was accepted, no need to bother
								 * the user */
								self->state = STATE_AUTH_NONE;
								ssh_clean_pubkey_hash(&hash);
								break;
							case SSH_KNOWN_HOSTS_CHANGED:
								SSHRxString(self, "Server key changed. The new server key is now:\r\n");
								for(size_t i = 0; i < hlen; i++) {
									char buf[4];
									sprintf(buf, "%02X", hash[i]);
									SSHRxString(self, buf);
								}
								SSHRxString(self, "\r\nFor security reasons, the connection will be terminated.\r\n");
								ssh_clean_pubkey_hash(&hash);
								SSHDisconnect(self);
								return;
							case SSH_KNOWN_HOSTS_OTHER:
							case SSH_KNOWN_HOSTS_NOT_FOUND:
							case SSH_KNOWN_HOSTS_UNKNOWN:
								/* host key was not accepted or there is no hostkey function,
								 * ask the user what to do */
								SSHRxString(self, "The server is unknown. Carefully check the host key hash.\r\n");
								SSHRxString(self, "Host key hash: ");
								for(size_t i = 0; i < hlen; i++) {
									char buf[4];
									sprintf(buf, "%02X", hash[i]);
									SSHRxString(self, buf);
								}
								SSHRxString(self, "\r\nTrust host? [N]\b\b");
								memset(self->input_buffer, 0, BUFFER_SIZE);
								self->input_buffer[0] = 'N';
								self->hostkey_hash = hash;
								self->hostkey_len = hlen;
								break;
							default:
							case SSH_KNOWN_HOSTS_ERROR:
								/* TODO: is this the correct behavior here? */
								SSHRxString(self, "Failed to check server key. The current server key is:\r\n");
								for(size_t i = 0; i < hlen; i++) {
									char buf[4];
									sprintf(buf, "%02X", hash[i]);
									SSHRxString(self, buf);
								}
								SSHRxString(self, "\r\nFor security reasons, the connection will be terminated.\r\n");
								ssh_clean_pubkey_hash(&hash);
								SSHDisconnect(self);
								return;
						}
					}
					ssh_key_free(key);
				}
			}
			/* SSH_AGAIN means we'll retry in the next frame */
			break;
		case STATE_SERVER_PUBKEY:
			/* we wait here until we are allowed to proceed */
			break;
		case STATE_AUTH_NONE:
			result = ssh_userauth_none(self->session, NULL);
			if(result != SSH_AUTH_ERROR) {
				char* banner = ssh_get_issue_banner(self->session);
				if(banner) {
					SSHRxUnixString(self, banner);
					ssh_string_free_char(banner);
				}
			}
			switch(result) {
				case SSH_AUTH_SUCCESS:
					self->state = STATE_CHANNEL_NEW;
#ifdef DEBUG
					printf("[SSH] authenticated without credentials\n");
#endif
					break;
				case SSH_AUTH_ERROR:
					SSHRxError(self, "ssh_userauth_none", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AUTH_DENIED:
				case SSH_AUTH_PARTIAL: {
					int methods = ssh_userauth_list(self->session, NULL);
					if(methods == 0) {
						/* if we cannot get the auth list, assume pubkey and password */
						methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
					}
					if(methods & SSH_AUTH_METHOD_PUBLICKEY) {
#ifdef DEBUG
						printf("[SSH] trying public key authentication\n");
#endif
						self->state = STATE_AUTH_KEY_CHECK;
					} else if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
						printf("[SSH] trying password authentication\n");
#endif
						self->state = STATE_AUTH_PASS_INPUT;
						memset(self->input_buffer, 0, BUFFER_SIZE);
						self->input_end = 0;

						SSHRxString(self, "Password: ");
					} else {
						SSHRxString(self, "No supported authentication methods\r\n");
						SSHDisconnect(self);
					}
					break;
				}
				case SSH_AUTH_AGAIN:
					break;
			}
			break;
		case STATE_AUTH_KEY_CHECK:
			/* try to authenticate with given public key if we have one, otherwise skip to password auth */
			if(!self->public_key || !self->private_key) {
				/* no keypair was provided, use next authentication method */
				int methods = ssh_userauth_list(self->session, NULL);
				if(methods == 0) {
					/* if we cannot get the auth list, assume pubkey and password */
					methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
				}
				if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
					printf("[SSH] trying password authentication\n");
#endif
					self->state = STATE_AUTH_PASS_INPUT;
					memset(self->input_buffer, 0, BUFFER_SIZE);
					self->input_end = 0;

					SSHRxString(self, "Password: ");
				} else {
					SSHRxString(self, "No supported authentication methods\r\n");
					SSHDisconnect(self);
				}
			} else {
				if(!self->pubkey) {
					/* do this only once */
					result = ssh_pki_import_pubkey_base64(self->public_key, self->key_type, &self->pubkey);
					if(result == SSH_ERROR) {
						SSHRxString(self, "Failed to decode public key\r\n");
						SSHDisconnect(self);
						return;
					}
				}

				result = ssh_userauth_try_publickey(self->session, NULL, self->pubkey);
				if(result != SSH_AUTH_AGAIN) {
					/* this key is no longer needed */
					ssh_key_free(self->pubkey);
					self->pubkey = NULL;
				}
				switch(result) {
					case SSH_AUTH_SUCCESS:
#ifdef DEBUG
						printf("[SSH] public key accepted\n");
#endif

						self->state = STATE_AUTH_KEY_INPUT;
						memset(self->input_buffer, 0, BUFFER_SIZE);
						self->input_end = 0;

						SSHRxString(self, "Passphrase: ");
						break;
					case SSH_AUTH_ERROR:
						SSHRxError(self, "ssh_userauth_try_publickey", ssh_get_error(self->session));
						SSHDisconnect(self);
						return;
					case SSH_AUTH_DENIED:
					case SSH_AUTH_PARTIAL: {
						int methods = ssh_userauth_list(self->session, NULL);
						if(methods == 0) {
							/* if we cannot get the auth list, assume pubkey and password */
							methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
						}
						if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
							printf("[SSH] trying password authentication\n");
#endif
							self->state = STATE_AUTH_PASS_INPUT;
							memset(self->input_buffer, 0, BUFFER_SIZE);
							self->input_end = 0;

							SSHRxString(self, "Password: ");
						} else {
							SSHRxString(self, "No supported authentication methods\r\n");
							SSHDisconnect(self);
						}
						break;
					}
					case SSH_AUTH_AGAIN:
						break;
				}
			}
			break;
		case STATE_AUTH_KEY_INPUT:
			/* waiting for user input ... */
			break;
		case STATE_AUTH_KEY:
			if(!self->privkey) {
				result = ssh_pki_import_privkey_base64(self->private_key, self->input_buffer, NULL, NULL,
						&self->privkey);

				if(result == SSH_ERROR) {
					SSHRxString(self, "Failed to decode private key (wrong passphrase?)\r\n");

					int methods = ssh_userauth_list(self->session, NULL);
					if(methods == 0) {
						/* if we cannot get the auth list, assume pubkey and password */
						methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
					}
					if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
						printf("[SSH] trying password authentication\n");
#endif
						self->state = STATE_AUTH_PASS_INPUT;
						memset(self->input_buffer, 0, BUFFER_SIZE);
						self->input_end = 0;

						SSHRxString(self, "Password: ");
					} else {
						SSHRxString(self, "No supported authentication methods\r\n");
						SSHDisconnect(self);
					}
					return;
				}
			}

			result = ssh_userauth_publickey(self->session, NULL, self->privkey);
			if(result != SSH_AUTH_AGAIN) {
				/* clear the passphrase from memory again */
				memset(self->input_buffer, 0, BUFFER_SIZE);
				self->input_end = 0;

				/* clear the private key */
				ssh_key_free(self->privkey);
				self->privkey = NULL;
			}
			switch(result) {
				case SSH_AUTH_SUCCESS:
					self->state = STATE_CHANNEL_NEW;
#ifdef DEBUG
					printf("[SSH] authenticated with public key\n");
#endif
					break;
				case SSH_AUTH_ERROR:
					SSHRxError(self, "ssh_userauth_publickey", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AUTH_DENIED: {
#ifdef DEBUG
					printf("[SSH] public key authentication denied\n");
#endif
					int methods = ssh_userauth_list(self->session, NULL);
					if(methods == 0) {
						/* if we cannot get the auth list, assume pubkey and password */
						methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
					}
					if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
						printf("[SSH] trying password authentication\n");
#endif
						self->state = STATE_AUTH_PASS_INPUT;
						memset(self->input_buffer, 0, BUFFER_SIZE);
						self->input_end = 0;

						SSHRxString(self, "Password: ");
					} else {
						SSHRxString(self, "No supported authentication methods\r\n");
						SSHDisconnect(self);
					}
					break;
				}
				case SSH_AUTH_PARTIAL: {
#ifdef DEBUG
					printf("[SSH] public key authentication insufficient\n");
#endif
					SSHRxString(self, "Public key was insufficient, additional factor required\r\n");

					int methods = ssh_userauth_list(self->session, NULL);
					if(methods == 0) {
						/* if we cannot get the auth list, assume pubkey and password */
						methods = SSH_AUTH_METHOD_PUBLICKEY | SSH_AUTH_METHOD_PASSWORD;
					}
					if(methods & SSH_AUTH_METHOD_PASSWORD) {
#ifdef DEBUG
						printf("[SSH] trying password authentication\n");
#endif
						self->state = STATE_AUTH_PASS_INPUT;
						memset(self->input_buffer, 0, BUFFER_SIZE);
						self->input_end = 0;

						SSHRxString(self, "Password: ");
					} else {
						SSHRxString(self, "No further supported authentication methods\r\n");
						SSHDisconnect(self);
					}
					break;
				}
				case SSH_AUTH_AGAIN:
					break;
			}
			break;
		case STATE_AUTH_PASS_INPUT:
			/* waiting for user input ... */
			break;
		case STATE_AUTH_PASSWORD:
			/* TODO: the password is encoded in DEC MCS, but we need UTF-8 here */
			result = ssh_userauth_password(self->session, NULL, self->input_buffer);
			if(result != SSH_AUTH_AGAIN) {
				/* clear the password from memory again */
				memset(self->input_buffer, 0, BUFFER_SIZE);
				self->input_end = 0;
			}
			switch(result) {
				case SSH_AUTH_SUCCESS:
					self->state = STATE_CHANNEL_NEW;
#ifdef DEBUG
					printf("[SSH] authenticated with password\n");
#endif
					break;
				case SSH_AUTH_ERROR:
					SSHRxError(self, "ssh_userauth_password", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AUTH_DENIED:
					self->state = STATE_AUTH_PASS_INPUT;
#ifdef DEBUG
					printf("[SSH] authentication denied\n");
#endif
					SSHRxString(self, "Password: ");
					break;
				case SSH_AUTH_PARTIAL:
					SSHRxString(self, "Password authentication was insufficient\r\n");
					SSHDisconnect(self);
					return;
				case SSH_AUTH_AGAIN:
					break;
			}
			break;
		case STATE_CHANNEL_NEW:
			self->pty = ssh_channel_new(self->session);
			if(!self->pty) {
				SSHRxString(self, "Failed to allocate SSH channel\r\n");
				SSHDisconnect(self);
				return;
			} else {
				self->state = STATE_CHANNEL_OPEN;
			}
			break;
		case STATE_CHANNEL_OPEN:
			result = ssh_channel_open_session(self->pty);
			switch(result) {
				case SSH_OK:
					self->state = STATE_PTY_REQUEST;
#ifdef DEBUG
					printf("[SSH] channel opened\n");
#endif
					break;
				case SSH_ERROR:
					SSHRxError(self, "ssh_channel_open_session", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AGAIN:
					/* try again in the next frame */
					break;
			}
			break;
		case STATE_PTY_REQUEST:
			result = ssh_channel_request_pty_size_modes(self->pty, "vt220", self->width, self->height,
					pty_modes, sizeof(pty_modes));
			switch(result) {
				case SSH_OK:
					self->state = STATE_SHELL_REQUEST;
#ifdef DEBUG
					printf("[SSH] pty opened\n");
#endif
					break;
				case SSH_ERROR:
					SSHRxError(self, "ssh_channel_request_pty_size_modes", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AGAIN:
					/* try again in the next frame */
					break;
			}
			break;
		case STATE_SHELL_REQUEST:
			result = ssh_channel_request_shell(self->pty);
			switch(result) {
				case SSH_OK:
					self->state = STATE_CONNECTED;
#ifdef DEBUG
					printf("[SSH] shell opened\n");
#endif
					break;
				case SSH_ERROR:
					SSHRxError(self, "ssh_channel_request_shell", ssh_get_error(self->session));
					SSHDisconnect(self);
					return;
				case SSH_AGAIN:
					/* try again in the next frame */
					break;
			}
			break;
		case STATE_CONNECTED:
			if(!ssh_channel_is_open(self->pty) || ssh_channel_is_eof(self->pty)) {
				SSHDisconnect(self);
			} else {
				result = ssh_channel_read_nonblocking(self->pty, self->rxbuf, SSH_BUFFER_SIZE, 0);
				switch(result) {
					case SSH_EOF:
						SSHDisconnect(self);
						break;
					case SSH_ERROR:
						SSHRxError(self, "ssh_channel_read_nonblocking", ssh_get_error(self->session));
						SSHDisconnect(self);
						return;
					case SSH_AGAIN:
						/* try again in the next frame */
						break;
					default:
						if(self->rxe && self->rx) {
							self->bufsz = result;
							self->bufrd = 0;
							while(self->bufrd < self->bufsz) {
								if(self->rxe(self->userdata)) {
									self->rx(self->userdata, self->rxbuf[self->bufrd++]);
								} else {
									break;
								}
							}
						}
						break;
				}
			}
			break;
	}
}

bool SSHIsConnected(SSH* self)
{
	return self->state != STATE_DISCONNECTED;
}

bool SSHGenerateKey(char* passphrase, char** private_key, char** public_key)
{
	ssh_key private;
	ssh_key public;

	char* private_b64;
	char* public_b64;

	ASSERT(passphrase);
	ASSERT(private_key);
	ASSERT(public_key);

	*private_key = NULL;
	*public_key = NULL;

	if(ssh_pki_generate_key(SSH_KEYTYPE_ED25519, NULL, &private) == SSH_ERROR) {
		return false;
	}

	if(ssh_pki_export_privkey_to_pubkey(private, &public) == SSH_ERROR) {
		ssh_key_free(private);
		return false;
	}

	if(ssh_pki_export_pubkey_base64(public, &public_b64) == SSH_ERROR) {
		ssh_key_free(public);
		ssh_key_free(private);
		return false;
	}

	*public_key = strdup(public_b64);
	ssh_string_free_char(public_b64);
	ssh_key_free(public);

	if(!*public_key) {
		/* strdup failed */
		ssh_key_free(private);
		return false;
	}

	if(ssh_pki_export_privkey_base64_format(private, passphrase, NULL, NULL, &private_b64, SSH_FILE_FORMAT_OPENSSH)
			== SSH_ERROR) {
		free(*public_key);
		*public_key = NULL;
		ssh_key_free(private);
		return false;
	}

	*private_key = strdup(private_b64);
	ssh_string_free_char(private_b64);

	ssh_key_free(private);

	if(!*private_key) {
		/* strdup failed */
		free(*public_key);
		*public_key = NULL;
		return false;
	}

	return true;
}
#endif
