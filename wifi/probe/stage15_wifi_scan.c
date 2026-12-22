// SPDX-License-Identifier: GPL-2.0
// Minimal nl80211 station probe: bring an interface up, trigger a wildcard
// scan, and print visible BSS entries without libnl or wpa_supplicant.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/genetlink.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef NLA_F_NESTED
#define NLA_F_NESTED (1U << 15)
#endif
#ifndef NLA_TYPE_MASK
#define NLA_TYPE_MASK ~(NLA_F_NESTED | (1U << 14))
#endif
#define NLA_DATA(nla) ((void *)((char *)(nla) + NLA_HDRLEN))
#define NLA_OK(nla, rem) \
	((rem) >= (int)sizeof(struct nlattr) && \
	 (nla)->nla_len >= sizeof(struct nlattr) && (nla)->nla_len <= (rem))
#define NLA_NEXT(nla, rem) \
	((rem) -= NLA_ALIGN((nla)->nla_len), \
	 (struct nlattr *)((char *)(nla) + NLA_ALIGN((nla)->nla_len)))

struct nl_req {
	struct nlmsghdr nlh;
	unsigned char buf[8192];
};

struct bss_entry {
	unsigned char bssid[6];
	int have_bssid;
	uint32_t freq;
	int32_t signal_mbm;
	int have_signal;
	uint32_t status;
	unsigned char ssid[33];
	size_t ssid_len;
};

static unsigned int seqno;

static void nl_init(struct nl_req *req, uint16_t type, uint8_t cmd, uint16_t flags)
{
	struct genlmsghdr *ghdr;

	memset(req, 0, sizeof(*req));
	req->nlh.nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
	req->nlh.nlmsg_type = type;
	req->nlh.nlmsg_flags = flags;
	req->nlh.nlmsg_seq = ++seqno;
	ghdr = (struct genlmsghdr *)NLMSG_DATA(&req->nlh);
	ghdr->cmd = cmd;
	ghdr->version = 0;
}

static int nla_put(struct nl_req *req, uint16_t type, const void *data, uint16_t len)
{
	struct nlattr *nla;
	size_t off = NLMSG_ALIGN(req->nlh.nlmsg_len);
	size_t total = NLA_ALIGN(NLA_HDRLEN + len);

	if (off + total > sizeof(*req))
		return -EMSGSIZE;
	nla = (struct nlattr *)((char *)&req->nlh + off);
	nla->nla_type = type;
	nla->nla_len = NLA_HDRLEN + len;
	if (len)
		memcpy(NLA_DATA(nla), data, len);
	req->nlh.nlmsg_len = off + total;
	return 0;
}

static int nla_put_u32(struct nl_req *req, uint16_t type, uint32_t value)
{
	return nla_put(req, type, &value, sizeof(value));
}

static struct nlattr *nla_nest_start(struct nl_req *req, uint16_t type)
{
	struct nlattr *nla;
	size_t off = NLMSG_ALIGN(req->nlh.nlmsg_len);

	if (off + NLA_HDRLEN > sizeof(*req))
		return NULL;
	nla = (struct nlattr *)((char *)&req->nlh + off);
	nla->nla_type = type | NLA_F_NESTED;
	nla->nla_len = NLA_HDRLEN;
	req->nlh.nlmsg_len = off + NLA_HDRLEN;
	return nla;
}

static void nla_nest_end(struct nl_req *req, struct nlattr *nest)
{
	nest->nla_len = (uint16_t)((char *)&req->nlh + req->nlh.nlmsg_len - (char *)nest);
}

static int nl_open(void)
{
	struct sockaddr_nl addr = { .nl_family = AF_NETLINK };
	int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);

	if (fd < 0)
		return -errno;
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		int err = -errno;
		close(fd);
		return err;
	}
	return fd;
}

static int nl_send(int fd, struct nl_req *req)
{
	struct sockaddr_nl kernel = { .nl_family = AF_NETLINK };
	ssize_t n = sendto(fd, &req->nlh, req->nlh.nlmsg_len, 0,
			   (struct sockaddr *)&kernel, sizeof(kernel));

	if (n < 0)
		return -errno;
	if ((size_t)n != req->nlh.nlmsg_len)
		return -EIO;
	return 0;
}

static int wait_ack(int fd, unsigned int seq, int timeout_ms)
{
	char buf[8192];
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	int left = timeout_ms;

	while (left > 0) {
		struct nlmsghdr *nlh;
		ssize_t n;
		int step = left > 250 ? 250 : left;
		int rc = poll(&pfd, 1, step);

		if (rc < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		if (rc == 0) {
			left -= step;
			continue;
		}
		n = recv(fd, buf, sizeof(buf), 0);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		for (nlh = (struct nlmsghdr *)buf; NLMSG_OK(nlh, n);
		     nlh = NLMSG_NEXT(nlh, n)) {
			if (nlh->nlmsg_seq != seq)
				continue;
			if (nlh->nlmsg_type == NLMSG_ERROR) {
				struct nlmsgerr *err = (struct nlmsgerr *)NLMSG_DATA(nlh);
				return err->error ? err->error : 0;
			}
			if (nlh->nlmsg_type == NLMSG_DONE)
				return 0;
		}
	}
	return -ETIMEDOUT;
}

static int resolve_nl80211(int fd)
{
	struct nl_req req;
	char buf[8192];
	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	const char name[] = "nl80211";
	int rc;

	nl_init(&req, GENL_ID_CTRL, CTRL_CMD_GETFAMILY, NLM_F_REQUEST);
	rc = nla_put(&req, CTRL_ATTR_FAMILY_NAME, name, sizeof(name));
	if (rc)
		return rc;
	rc = nl_send(fd, &req);
	if (rc)
		return rc;
	rc = poll(&pfd, 1, 3000);
	if (rc <= 0)
		return rc == 0 ? -ETIMEDOUT : -errno;
	for (;;) {
		ssize_t n = recv(fd, buf, sizeof(buf), 0);
		struct nlmsghdr *nlh;

		if (n < 0)
			return -errno;
		for (nlh = (struct nlmsghdr *)buf; NLMSG_OK(nlh, n);
		     nlh = NLMSG_NEXT(nlh, n)) {
			struct genlmsghdr *ghdr;
			struct nlattr *nla;
			int rem;

			if (nlh->nlmsg_seq != req.nlh.nlmsg_seq)
				continue;
			if (nlh->nlmsg_type == NLMSG_ERROR) {
				struct nlmsgerr *err = (struct nlmsgerr *)NLMSG_DATA(nlh);
				return err->error ? err->error : -ENOENT;
			}
			if (nlh->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN))
				continue;
			ghdr = (struct genlmsghdr *)NLMSG_DATA(nlh);
			rem = nlh->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
			nla = (struct nlattr *)((char *)ghdr + GENL_HDRLEN);
			for (; NLA_OK(nla, rem); nla = NLA_NEXT(nla, rem)) {
				uint16_t type = nla->nla_type & NLA_TYPE_MASK;

				if (type == CTRL_ATTR_FAMILY_ID &&
				    nla->nla_len >= NLA_HDRLEN + sizeof(uint16_t)) {
					uint16_t id;
					memcpy(&id, NLA_DATA(nla), sizeof(id));
					return id;
				}
			}
		}
	}
}

static int set_if_up(const char *ifname)
{
	struct ifreq ifr;
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	int rc;

	if (fd < 0)
		return -errno;
	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname);
	if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) {
		rc = -errno;
		close(fd);
		return rc;
	}
	printf("IF_FLAGS_BEFORE 0x%x\n", (unsigned)ifr.ifr_flags);
	ifr.ifr_flags |= IFF_UP;
	if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) {
		rc = -errno;
		close(fd);
		return rc;
	}
	close(fd);
	printf("IF_UP_OK %s\n", ifname);
	return 0;
}

static void parse_bss(struct bss_entry *bss, struct nlattr *bss_attr)
{
	int rem = bss_attr->nla_len - NLA_HDRLEN;
	struct nlattr *nla = NLA_DATA(bss_attr);

	for (; NLA_OK(nla, rem); nla = NLA_NEXT(nla, rem)) {
		uint16_t type = nla->nla_type & NLA_TYPE_MASK;
		int len = nla->nla_len - NLA_HDRLEN;
		const unsigned char *data = NLA_DATA(nla);

		if (type == NL80211_BSS_BSSID && len >= 6) {
			memcpy(bss->bssid, data, 6);
			bss->have_bssid = 1;
		} else if (type == NL80211_BSS_FREQUENCY && len >= 4) {
			memcpy(&bss->freq, data, 4);
		} else if (type == NL80211_BSS_SIGNAL_MBM && len >= 4) {
			int32_t val;
			memcpy(&val, data, 4);
			bss->signal_mbm = val;
			bss->have_signal = 1;
		} else if (type == NL80211_BSS_STATUS && len >= 4) {
			memcpy(&bss->status, data, 4);
		} else if (type == NL80211_BSS_INFORMATION_ELEMENTS) {
			int pos = 0;
			while (pos + 2 <= len) {
				int id = data[pos];
				int elen = data[pos + 1];
				if (pos + 2 + elen > len)
					break;
				if (id == 0 && elen <= 32) {
					memcpy(bss->ssid, data + pos + 2, elen);
					bss->ssid_len = elen;
				}
				pos += 2 + elen;
			}
		}
	}
}

static int dump_scan(int fd, uint16_t family, uint32_t ifindex,
		     struct bss_entry *out, int max_out)
{
	struct nl_req req;
	char buf[32768];
	int count = 0;
	int rc;

	nl_init(&req, family, NL80211_CMD_GET_SCAN, NLM_F_REQUEST | NLM_F_DUMP);
	rc = nla_put_u32(&req, NL80211_ATTR_IFINDEX, ifindex);
	if (rc)
		return rc;
	rc = nl_send(fd, &req);
	if (rc)
		return rc;
	for (;;) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		ssize_t n;
		struct nlmsghdr *nlh;

		rc = poll(&pfd, 1, 3000);
		if (rc <= 0)
			return rc == 0 ? -ETIMEDOUT : -errno;
		n = recv(fd, buf, sizeof(buf), 0);
		if (n < 0)
			return -errno;
		for (nlh = (struct nlmsghdr *)buf; NLMSG_OK(nlh, n);
		     nlh = NLMSG_NEXT(nlh, n)) {
			struct genlmsghdr *ghdr;
			struct nlattr *nla;
			int rem;

			if (nlh->nlmsg_seq != req.nlh.nlmsg_seq)
				continue;
			if (nlh->nlmsg_type == NLMSG_DONE)
				return count;
			if (nlh->nlmsg_type == NLMSG_ERROR) {
				struct nlmsgerr *err = (struct nlmsgerr *)NLMSG_DATA(nlh);
				return err->error ? err->error : count;
			}
			if (nlh->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN))
				continue;
			ghdr = (struct genlmsghdr *)NLMSG_DATA(nlh);
			if (ghdr->cmd != NL80211_CMD_NEW_SCAN_RESULTS)
				continue;
			rem = nlh->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
			nla = (struct nlattr *)((char *)ghdr + GENL_HDRLEN);
			for (; NLA_OK(nla, rem); nla = NLA_NEXT(nla, rem)) {
				if ((nla->nla_type & NLA_TYPE_MASK) == NL80211_ATTR_BSS &&
				    count < max_out) {
					memset(&out[count], 0, sizeof(out[count]));
					parse_bss(&out[count], nla);
					if (out[count].have_bssid)
						count++;
				}
			}
		}
	}
}

static long elapsed_ms(const struct timespec *start)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (now.tv_sec - start->tv_sec) * 1000L +
	       (now.tv_nsec - start->tv_nsec) / 1000000L;
}

static void print_bss(const struct bss_entry *bss)
{
	char ssid[33];
	size_t i;

	if (!bss->ssid_len) {
		snprintf(ssid, sizeof(ssid), "<hidden>");
	} else {
		for (i = 0; i < bss->ssid_len; i++) {
			unsigned char c = bss->ssid[i];
			ssid[i] = (c >= 0x20 && c < 0x7f && c != '\\') ? (char)c : '?';
		}
		ssid[bss->ssid_len] = 0;
	}
	printf("BSS %02x:%02x:%02x:%02x:%02x:%02x freq=%u signal_mbm=%d status=%u ssid=%s\n",
	       bss->bssid[0], bss->bssid[1], bss->bssid[2],
	       bss->bssid[3], bss->bssid[4], bss->bssid[5],
	       bss->freq, bss->have_signal ? bss->signal_mbm : 0, bss->status, ssid);
}

int main(int argc, char **argv)
{
	const char *ifname = argc > 1 ? argv[1] : "wlan0";
	struct timespec start, settle;
	struct nl_req req;
	struct bss_entry results[128];
	struct nlattr *nest;
	uint32_t ifindex;
	uint16_t family;
	int fd, rc, count = 0;
	int wait_ms = 15000;

	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 2)
		wait_ms = atoi(argv[2]);
	ifindex = if_nametoindex(ifname);
	if (!ifindex) {
		fprintf(stderr, "IFINDEX_FAIL %s errno=%d\n", ifname, errno);
		return 1;
	}
	printf("IFACE %s ifindex=%u\n", ifname, ifindex);
	rc = set_if_up(ifname);
	if (rc) {
		fprintf(stderr, "IFUP_FAIL rc=%d (%s)\n", rc, strerror(-rc));
		return 1;
	}
	fd = nl_open();
	if (fd < 0) {
		fprintf(stderr, "NETLINK_FAIL rc=%d (%s)\n", fd, strerror(-fd));
		return 1;
	}
	rc = resolve_nl80211(fd);
	if (rc < 0) {
		fprintf(stderr, "RESOLVE_NL80211_FAIL rc=%d (%s)\n", rc, strerror(-rc));
		close(fd);
		return 1;
	}
	family = (uint16_t)rc;
	printf("NL80211_FAMILY %u\n", family);

	nl_init(&req, family, NL80211_CMD_TRIGGER_SCAN, NLM_F_REQUEST | NLM_F_ACK);
	nla_put_u32(&req, NL80211_ATTR_IFINDEX, ifindex);
	nest = nla_nest_start(&req, NL80211_ATTR_SCAN_SSIDS);
	if (!nest) {
		fprintf(stderr, "SCAN_REQ_BUILD_FAIL\n");
		close(fd);
		return 1;
	}
	nla_put(&req, 1, NULL, 0);
	nla_nest_end(&req, nest);
	rc = nl_send(fd, &req);
	if (!rc)
		rc = wait_ack(fd, req.nlh.nlmsg_seq, 8000);
	if (rc) {
		fprintf(stderr, "TRIGGER_SCAN_FAIL rc=%d (%s)\n", rc, strerror(-rc));
		close(fd);
		return 1;
	}
	printf("TRIGGER_SCAN_OK\n");
	clock_gettime(CLOCK_MONOTONIC, &start);
	while (elapsed_ms(&start) < wait_ms) {
		usleep(250000);
		count = dump_scan(fd, family, ifindex, results, 128);
		if (count < 0) {
			fprintf(stderr, "GET_SCAN_RETRY rc=%d (%s)\n", count, strerror(-count));
			count = 0;
			continue;
		}
		if (count > 0) {
			clock_gettime(CLOCK_MONOTONIC, &settle);
			usleep(1000000);
			break;
		}
	}
	if (count <= 0) {
		printf("SCAN_RESULT count=0 timeout_ms=%d elapsed_ms=%ld\n",
		       wait_ms, elapsed_ms(&start));
		close(fd);
		return 2;
	}
	for (rc = 0; rc < count; rc++)
		print_bss(&results[rc]);
	printf("SCAN_RESULT count=%d elapsed_ms=%ld\n", count,
	       elapsed_ms(&start));
	close(fd);
	return 0;
}
