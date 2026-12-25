/*
 * ethernet_slirp - user-mode (SLIRP) networking for the NatFeat Ethernet driver, with libslirp
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

/*
 * Winsock's fd_set holds only 64 sockets by default and FD_SET() silently
 * ignores any beyond that, which would leave those connections unpolled.
 * This must precede every include that can pull in winsock2.h.
 */
#ifdef _WIN32
#define FD_SETSIZE 1024
#endif

#include "cpu_emulation.h"
#include "main.h"
#include "ethernet_slirp.h"
#include "tools.h"
#include "debug.h"

#include <utility>
#include <cerrno>
#include <time.h>

#if defined(OS_mingw)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

SlirpEthernetHandler::SlirpEthernetHandler(int eth_idx)
	: ETHERNETDriver::Handler(eth_idx), slirp(NULL), winsock_started(false),
	  wake_socket(SLIRP_INVALID_SOCKET), fd_limit_reported(false)
{
	pthread_mutex_init(&slirp_lock, NULL);
}

SlirpEthernetHandler::~SlirpEthernetHandler()
{
	close();
	pthread_mutex_destroy(&slirp_lock);
}

/*
 * Both queues are limited, like the buffers of a real network card: when the
 * Atari or the host side sends faster than the other end takes the frames,
 * the extra ones are dropped and TCP sends them again.
 */
#define QUEUE_MAX	256

void SlirpEthernetHandler::enqueue(const uint8 *packet, size_t length)
{
	if (length > MAX_PACKET_SIZE)
		return;
	if (packets.size() >= QUEUE_MAX) {
		D(bug("ETH%d: slirp: queue to the Atari full, frame dropped", ethX));
		return;
	}
	packets.emplace_back(packet, packet + length);
}

slirp_ssize_t SlirpEthernetHandler::send_packet(const void *packet, size_t length, void *opaque)
{
	SlirpEthernetHandler *handler = static_cast<SlirpEthernetHandler *>(opaque);
	handler->enqueue(static_cast<const uint8 *>(packet), length);
	return length;
}

void SlirpEthernetHandler::guest_error(const char *message, void *opaque)
{
	(void)message;
	(void)opaque;
}

/*
 * Parse a dotted-quad from the configuration, falling back to the
 * supplied default when the setting is empty or malformed.  Returns the
 * address in network byte order.
 */
uint32 SlirpEthernetHandler::parse_ipv4(const char *text, uint32 fallback)
{
	if (text == NULL || *text == '\0')
		return fallback;
	uint32 addr = (uint32)inet_addr(text);
	if (addr == INADDR_NONE)
		return fallback;
	return addr;
}

/*
 * Forward host ports to the Atari, in the syntax of QEMU's hostfwd:
 * "tcp:[HOSTADDR]:HOSTPORT-[ATARIADDR]:ATARIPORT", or udp, several rules
 * separated by spaces or commas. HOSTADDR defaults to 127.0.0.1, so only
 * the host itself can connect (0.0.0.0 opens the port to the network),
 * and ATARIADDR to the Atari's address.
 */
void SlirpEthernetHandler::add_forwards(const char *rules, uint32 guest)
{
	char copy[sizeof(bx_options.ethernet[0].forward)];
	safe_strncpy(copy, rules, sizeof(copy));
	for (char *rule = strtok(copy, " ,"); rule != NULL; rule = strtok(NULL, " ,")) {
		char proto[4], host_text[16] = "", guest_text[16] = "";
		unsigned int host_port, guest_port;
		char end;
		// tcp:HOST:PORT-GUEST:PORT with either address left empty
		if (sscanf(rule, "%3[a-z]:%15[0-9.]:%u-%15[0-9.]:%u%c", proto, host_text, &host_port, guest_text, &guest_port, &end) != 5 &&
			sscanf(rule, "%3[a-z]::%u-%15[0-9.]:%u%c", proto, &host_port, guest_text, &guest_port, &end) != 4 &&
			sscanf(rule, "%3[a-z]:%15[0-9.]:%u-:%u%c", proto, host_text, &host_port, &guest_port, &end) != 4 &&
			sscanf(rule, "%3[a-z]::%u-:%u%c", proto, &host_port, &guest_port, &end) != 3)
		{
			panicbug("ETH%d: slirp: can't understand the forward rule '%s'", ethX, rule);
			continue;
		}
		bool udp = strcmp(proto, "udp") == 0;
		if ((!udp && strcmp(proto, "tcp") != 0) || host_port == 0 || host_port > 65535 ||
			guest_port == 0 || guest_port > 65535)
		{
			panicbug("ETH%d: slirp: invalid forward rule '%s'", ethX, rule);
			continue;
		}
		struct in_addr host_addr, guest_addr;
		host_addr.s_addr = parse_ipv4(host_text, htonl(INADDR_LOOPBACK));
		guest_addr.s_addr = parse_ipv4(guest_text, guest);
		if (slirp_add_hostfwd(slirp, udp, host_addr, host_port, guest_addr, guest_port) < 0)
			panicbug("ETH%d: slirp: can't forward %s port %u (in use?)", ethX, proto, host_port);
		else
			bug("ETH%d: slirp: %s %s:%u forwarded to the Atari's port %u", ethX, proto,
				host_text[0] ? host_text : "127.0.0.1", host_port, guest_port);
	}
}

/*
 * libslirp's timers (TCP retransmission, DHCP leases) need a clock that never
 * jumps, unlike the time of day, which NTP or the user may set back or forth.
 */
int64_t SlirpEthernetHandler::clock_get_ns(void *opaque)
{
	(void)opaque;
#if defined(OS_mingw)
	static LARGE_INTEGER frequency;
	LARGE_INTEGER counter;
	if (frequency.QuadPart == 0)
		QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&counter);
	return (int64_t)(counter.QuadPart / frequency.QuadPart) * 1000000000LL +
		(int64_t)(counter.QuadPart % frequency.QuadPart) * 1000000000LL / frequency.QuadPart;
#else
	struct timespec tv;
	clock_gettime(CLOCK_MONOTONIC, &tv);
	return (int64_t)tv.tv_sec * 1000000000LL + tv.tv_nsec;
#endif
}

/*
 * libslirp requires the socket-registration callbacks.  The pollfds API
 * rebuilds the complete socket list before every select(), so ARAnyM does
 * not need to retain a second copy of the registered sockets.
 */
void SlirpEthernetHandler::register_poll_socket(slirp_os_socket fd, void *opaque)
{
	(void)fd;
	(void)opaque;
}

void SlirpEthernetHandler::unregister_poll_socket(slirp_os_socket fd, void *opaque)
{
	(void)fd;
	(void)opaque;
}

void SlirpEthernetHandler::notify(void *opaque)
{
	/*
	 * libslirp only calls this from within slirp_input() or
	 * slirp_pollfds_poll(), i.e. on the receive thread, which rebuilds the
	 * poll set straight afterwards.
	 */
	(void)opaque;
}

bool SlirpEthernetHandler::open_wake_socket()
{
	struct sockaddr_in addr;
	socklen_t addr_len = sizeof(addr);

	wake_socket = socket(AF_INET, SOCK_DGRAM, 0);
	if (wake_socket == SLIRP_INVALID_SOCKET)
		return false;
	memset(&addr, 0, sizeof(addr));
#ifdef OS_darwin
	addr.sin_len = sizeof(addr);
#endif
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = 0;
#if !defined(OS_mingw)
	if (wake_socket >= FD_SETSIZE) {
		close_wake_socket();
		return false;
	}
#endif
	/* Connect the socket to itself so wake() can use a plain send(). */
	if (bind(wake_socket, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
		getsockname(wake_socket, (struct sockaddr *)&addr, &addr_len) != 0 ||
		connect(wake_socket, (struct sockaddr *)&addr, sizeof(addr)) != 0)
	{
		close_wake_socket();
		return false;
	}
#if defined(OS_mingw)
	u_long nonblocking = 1;
	if (ioctlsocket(wake_socket, FIONBIO, &nonblocking) != 0)
#else
	int flags = fcntl(wake_socket, F_GETFL, 0);
	if (flags < 0 || fcntl(wake_socket, F_SETFL, flags | O_NONBLOCK) != 0)
#endif
	{
		close_wake_socket();
		return false;
	}
	return true;
}

void SlirpEthernetHandler::close_wake_socket()
{
	if (wake_socket == SLIRP_INVALID_SOCKET)
		return;
#if defined(OS_mingw)
	closesocket(wake_socket);
#else
	::close(wake_socket);
#endif
	wake_socket = SLIRP_INVALID_SOCKET;
}

void SlirpEthernetHandler::wake()
{
	/* A full socket buffer already guarantees a wakeup, so errors are moot. */
	char byte = 0;
	if (wake_socket != SLIRP_INVALID_SOCKET)
		(void)::send(wake_socket, &byte, 1, 0);
}

void SlirpEthernetHandler::drain_wake_socket()
{
	char buffer[64];
	while (::recv(wake_socket, buffer, sizeof(buffer), 0) > 0)
		;
}

int SlirpEthernetHandler::add_poll(slirp_os_socket fd, int events, void *opaque)
{
	SlirpEthernetHandler *handler = static_cast<SlirpEthernetHandler *>(opaque);
	if (fd == SLIRP_INVALID_SOCKET)
		return -1;
	PollEntry entry = { fd, events, 0 };
	handler->poll_entries.push_back(entry);
	return handler->poll_entries.size() - 1;
}

int SlirpEthernetHandler::get_revents(int index, void *opaque)
{
	SlirpEthernetHandler *handler = static_cast<SlirpEthernetHandler *>(opaque);
	if (index < 0 || (size_t)index >= handler->poll_entries.size())
		return 0;
	return handler->poll_entries[index].revents;
}

bool SlirpEthernetHandler::open()
{
	SlirpConfig config;

#if defined(OS_mingw)
	WSADATA winsock_data;
	if (WSAStartup(MAKEWORD(2, 2), &winsock_data) != 0)
		return false;
	winsock_started = true;
#endif

	if (strncmp(bx_options.ethernet[ethX].type, "slirp", 5) != 0)
		return false;

	/*
	 * Honour the configured addresses.  These are what the installer
	 * writes and what nfeth-config reports to the Atari side, so the
	 * emulated network has to match them -- hardcoding the defaults
	 * here silently breaks anyone who changed them.
	 */
	uint32 vhost = parse_ipv4(bx_options.ethernet[ethX].ip_host, inet_addr("10.0.2.2"));
	uint32 vmask = parse_ipv4(bx_options.ethernet[ethX].netmask, inet_addr("255.255.255.0"));
	uint32 vguest = parse_ipv4(bx_options.ethernet[ethX].ip_atari, inet_addr("10.0.2.15"));

	/*
	 * The guest and the virtual router must share a subnet or nothing
	 * routes at all.  Refuse the broken combination and fall back to
	 * the slirp defaults rather than bringing up a network that cannot
	 * work.
	 */
	if ((vhost & vmask) != (vguest & vmask)) {
		panicbug("eth%d: slirp: host %s and Atari %s are not on the same subnet, using defaults",
			ethX, bx_options.ethernet[ethX].ip_host, bx_options.ethernet[ethX].ip_atari);
		vhost = inet_addr("10.0.2.2");
		vmask = inet_addr("255.255.255.0");
		vguest = inet_addr("10.0.2.15");
	}

	memset(&config, 0, sizeof(config));
#if SLIRP_CHECK_VERSION(4, 9, 0)
	/* Version 6 passes sockets as slirp_os_socket, which holds a whole
	 * Windows SOCKET; the older int callbacks would truncate it on Win64. */
	config.version = 6;
#else
	config.version = 1;
#endif
	config.in_enabled = true;
	config.vnetwork.s_addr = vhost & vmask;
	config.vnetmask.s_addr = vmask;
	config.vhost.s_addr = vhost;
	config.vdhcp_start.s_addr = vguest;
	/* slirp's convention puts DNS one address above the router. */
	config.vnameserver.s_addr = htonl(ntohl(vhost) + 1);
	config.vhostname = "aranym";
	config.if_mtu = 1500;
	config.if_mru = 1500;

	memset(&callbacks, 0, sizeof(callbacks));
	callbacks.send_packet = send_packet;
	callbacks.guest_error = guest_error;
	callbacks.clock_get_ns = clock_get_ns;
#if SLIRP_CHECK_VERSION(4, 9, 0)
	callbacks.register_poll_socket = register_poll_socket;
	callbacks.unregister_poll_socket = unregister_poll_socket;
#else
	callbacks.register_poll_fd = register_poll_socket;
	callbacks.unregister_poll_fd = unregister_poll_socket;
#endif
	callbacks.notify = notify;

	if (!open_wake_socket()) {
		panicbug("eth%d: slirp: cannot create wakeup socket", ethX);
		close();
		return false;
	}

	debug = strstr(bx_options.ethernet[ethX].type, "debug") != NULL;
	guest_packets.clear();
	packets.clear();
	poll_entries.clear();
	/* A browser normally uses only a handful of sockets.  Keep their poll
	 * records resident instead of reallocating the vector on every select.
	 */
	poll_entries.reserve(64);
	slirp = slirp_new(&config, &callbacks, this);
	if (slirp == NULL)
	{
		close();
		return false;
	}

	bug("ETH%d: SLIRP %s user-mode networking ready", ethX, slirp_version_string());
	add_forwards(bx_options.ethernet[ethX].forward, vguest);
	return true;
}

void SlirpEthernetHandler::close()
{
	pthread_mutex_lock(&slirp_lock);
	if (slirp != NULL) {
		slirp_cleanup(slirp);
		slirp = NULL;
	}
	close_wake_socket();
#if defined(OS_mingw)
	if (winsock_started) {
		WSACleanup();
		winsock_started = false;
	}
#endif
	packets.clear();
	guest_packets.clear();
	poll_entries.clear();
	pthread_mutex_unlock(&slirp_lock);
}

int SlirpEthernetHandler::recv(uint8 *buffer, int length)
{
	for (;;) {
		/* Winsock select() is not a pthread cancellation point. An idle
		 * receiver can otherwise prevent stopThread() from joining it.
		 * Service deferred cancellation while no SLIRP lock is held.
		 */
		pthread_testcancel();
		int old_cancel_state;
		/* POSIX socket calls inside libslirp can cancel the receiver. Never
		 * let that strand slirp_lock while stopThread() joins and closes us.
		 */
		pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old_cancel_state);
		pthread_mutex_lock(&slirp_lock);

		/*
		 * Keep all libslirp calls on this thread.  Calling slirp_input()
		 * from the CPU thread after slirp_pollfds_fill_socket() but before
		 * slirp_pollfds_poll() invalidates the poll snapshot.  That race is
		 * especially easy to hit while MiNTNet is starting and can make
		 * libslirp use stale socket state.
		 */
		while (slirp != NULL && !guest_packets.empty()) {
			std::vector<uint8> packet = std::move(guest_packets.front());
			guest_packets.pop_front();
			slirp_input(slirp, &packet[0], packet.size());
		}
		if (!packets.empty()) {
			int packet_length;
			{
				std::vector<uint8> packet = std::move(packets.front());
				packets.pop_front();
				packet_length = MIN((int)packet.size(), length);
				memcpy(buffer, &packet[0], packet_length);
			}
			pthread_mutex_unlock(&slirp_lock);
			pthread_setcancelstate(old_cancel_state, NULL);
			return packet_length;
		}

		poll_entries.clear();
		uint32 timeout = 100;
		slirp_pollfds_fill_socket(slirp, &timeout, add_poll, this);
		fd_set readfds;
		fd_set writefds;
		fd_set exceptfds;
		FD_ZERO(&readfds);
		FD_ZERO(&writefds);
		FD_ZERO(&exceptfds);
		/* Always present, so the sets are never empty (Winsock rejects that). */
		FD_SET(wake_socket, &readfds);
#if defined(OS_mingw)
		/* Winsock's FD_SETSIZE limits the number of sockets, not their values. */
		size_t polled = 1;
#else
		int maxfd = (int)wake_socket;
#endif
		for (size_t i = 0; i < poll_entries.size(); ++i) {
			if (poll_entries[i].fd == SLIRP_INVALID_SOCKET)
				continue;
#if defined(OS_mingw)
			bool fits = polled < FD_SETSIZE;
#else
			bool fits = poll_entries[i].fd < FD_SETSIZE;
#endif
			if (!fits) {
				/* Leave it out; FD_SET() would drop or overrun it. */
				if (!fd_limit_reported) {
					panicbug("eth%d: slirp: more than %d sockets, some connections will stall",
						ethX, FD_SETSIZE);
					fd_limit_reported = true;
				}
				poll_entries[i].fd = SLIRP_INVALID_SOCKET;
				continue;
			}
#if defined(OS_mingw)
			polled++;
#endif
			if (poll_entries[i].events & SLIRP_POLL_IN)
				FD_SET(poll_entries[i].fd, &readfds);
			if (poll_entries[i].events & SLIRP_POLL_OUT)
				FD_SET(poll_entries[i].fd, &writefds);
			if (poll_entries[i].events & (SLIRP_POLL_PRI | SLIRP_POLL_ERR | SLIRP_POLL_HUP))
				FD_SET(poll_entries[i].fd, &exceptfds);
#if !defined(OS_mingw)
			maxfd = MAX(maxfd, (int)poll_entries[i].fd);
#endif
		}
		pthread_mutex_unlock(&slirp_lock);
		pthread_setcancelstate(old_cancel_state, NULL);

		struct timeval wait_time;
		wait_time.tv_sec = timeout / 1000;
		wait_time.tv_usec = (timeout % 1000) * 1000;
#if defined(OS_mingw)
		int result = select(0, &readfds, &writefds, &exceptfds, &wait_time);
#else
		int result = select(maxfd + 1, &readfds, &writefds, &exceptfds, &wait_time);
		if (result < 0 && errno == EINTR)
			continue;
#endif
		if (result > 0 && FD_ISSET(wake_socket, &readfds))
			drain_wake_socket();

		pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old_cancel_state);
		pthread_mutex_lock(&slirp_lock);
		for (size_t i = 0; i < poll_entries.size(); ++i) {
			poll_entries[i].revents = 0;
			if (poll_entries[i].fd == SLIRP_INVALID_SOCKET)
				continue;
			if (FD_ISSET(poll_entries[i].fd, &readfds))
				poll_entries[i].revents |= SLIRP_POLL_IN;
			if (FD_ISSET(poll_entries[i].fd, &writefds))
				poll_entries[i].revents |= SLIRP_POLL_OUT;
			if (FD_ISSET(poll_entries[i].fd, &exceptfds))
				poll_entries[i].revents |= poll_entries[i].events &
					(SLIRP_POLL_PRI | SLIRP_POLL_ERR | SLIRP_POLL_HUP);
		}
		if (slirp != NULL)
			slirp_pollfds_poll(slirp, result < 0, get_revents, this);
		pthread_mutex_unlock(&slirp_lock);
		pthread_setcancelstate(old_cancel_state, NULL);
		if (result < 0)
			return -1;
	}
}

int SlirpEthernetHandler::send(const uint8 *buffer, int length)
{
	if (buffer == NULL || length <= 0)
		return -1;

	pthread_mutex_lock(&slirp_lock);
	if (slirp == NULL) {
		pthread_mutex_unlock(&slirp_lock);
		return -1;
	}
	/* One unread wake byte is enough for every frame already in this queue.
	 * Coalescing here avoids a Winsock send/recv pair per guest packet while
	 * retaining immediate delivery of the empty-to-nonempty transition.
	 */
	const bool need_wake = guest_packets.empty();
	if (guest_packets.size() >= QUEUE_MAX) {
		pthread_mutex_unlock(&slirp_lock);
		D(bug("ETH%d: slirp: queue from the Atari full, frame dropped", ethX));
		return length;
	}
	guest_packets.emplace_back(buffer, buffer + length);
	pthread_mutex_unlock(&slirp_lock);
	if (need_wake)
		wake();
	return length;
}
