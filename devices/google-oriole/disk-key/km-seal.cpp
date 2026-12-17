/*
 * km-seal: the disk key prototype of docs/disk-key-design.md, section 8.
 * Talks to Google's Trusty KeyMint TA on the Pixel 6 straight over
 * /dev/trusty-ipc-dev0, framed and serialised exactly as Google's
 * keymint-service.trusty does it (system/core/trusty/keymaster), with
 * AOSP's own message classes (system/keymaster) so the bytes cannot drift
 * from what the TA parses.
 *
 * It sends these commands and nothing else: GET_VERSION_2, SET_BOOT_PARAMS
 * (rot-probe only), CONFIGURE, GENERATE_KEY, BEGIN_OPERATION,
 * UPDATE_OPERATION, FINISH_OPERATION, EARLY_BOOT_ENDED. Every reply's
 * KeyMint error code is printed.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include <hardware/keymaster_defs.h>
#include <ipc/keymaster_ipc.h>
#include <keymaster/android_keymaster_messages.h>
#include <keymaster/authorization_set.h>
#include <keymaster/keymaster_tags.h>
#include <trusty_keymaster_messages.h>

#include "km-seal.h"

using namespace keymaster;

/*
 * The numbers the TA dispatches on (trusty/app/keymaster ipc/keymaster_ipc.h,
 * included above) must equal what Google's HAL sends (system/core
 * trusty/keymaster/include/trusty_keymaster/ipc/keymaster_ipc.h); the host
 * test checks the HAL header against the same literals.
 */
static_assert(KM_GENERATE_KEY == 0x00);
static_assert(KM_BEGIN_OPERATION == 0x04);
static_assert(KM_UPDATE_OPERATION == 0x08);
static_assert(KM_FINISH_OPERATION == 0x0c);
static_assert(KM_CONFIGURE == 0x48);
static_assert(KM_GET_VERSION_2 == 0x70);
static_assert(KM_EARLY_BOOT_ENDED == 0x74);
static_assert(KM_SET_BOOT_PARAMS == 0x4000);
static_assert(KEYMASTER_RESP_BIT == 1 && KEYMASTER_STOP_BIT == 2);

/*
 * keymint-service.trusty initialises with KmVersion::KEYMINT_3, which asks
 * for message version 4. The TA keeps the version from the latest
 * GET_VERSION_2 of any client for every channel and aborts on anything but
 * 3 or 4 (TrustyKeymaster::GetVersion2), so asking for exactly what the HAL
 * asks leaves the TA as the HAL itself would.
 */
static constexpr uint32_t kMessageVersion = 4;

/* TRUSTY_KEYMASTER_SEND_BUF_SIZE: one 4 KiB port message minus our header and tipc's. */
static constexpr size_t kSendMax = KEYMASTER_MAX_BUFFER_LENGTH - sizeof(uint32_t) - 16;

/* The TA sends replies in chunks of at most 4032 bytes; nothing we ask for comes near this. */
static constexpr size_t kRecvMax = 64 * 1024;

static constexpr int kReplyTimeoutMs = 30000;

/* KeyMint's AES-GCM picks a 96 bit nonce; MAC_LENGTH 128 makes a 16 byte tag. */
static constexpr size_t kNonceLen = 12;
static constexpr size_t kTagLen = 16;
static constexpr size_t kMaxSecret = 1024;
static constexpr size_t kMaxBlob = 4096;

static const char *g_dev = "/dev/trusty-ipc-dev0";

static const struct {
    int code;
    const char *name;
} kErrors[] = {
#define X(e) {e, #e},
#include "km-errors.inc"
#undef X
};

static const char *error_name(int code)
{
    for (const auto &e : kErrors)
        if (e.code == code)
            return e.name + strlen("KM_ERROR_");
    return "unknown";
}

static void wipe(std::vector<uint8_t> *v)
{
    if (!v->empty())
        explicit_bzero(v->data(), v->size());
    v->clear();
}

static int wait_fd(int fd, short events)
{
    struct pollfd p = {fd, events, 0};
    int rc = poll(&p, 1, kReplyTimeoutMs);

    if (rc < 0)
        return -errno;
    if (rc == 0)
        return -ETIMEDOUT;
    return (p.revents & events) ? 0 : -EPIPE;
}

/*
 * One request and its reply, as trusty_keymaster_call_2: the request goes
 * as a single message {cmd, payload}; the reply comes back as messages
 * {cmd | RESP, chunk}, the last one also carrying STOP. A reply that is
 * only an error code (the TA refusing before dispatch) parses as a
 * response with that error, as in the HAL.
 */
static bool km_call(int fd, uint32_t cmd, const char *name, const Serializable &req,
                    KeymasterResponse *rsp)
{
    size_t len = req.SerializedSize();
    std::vector<uint8_t> msg(sizeof(uint32_t) + len);
    std::vector<uint8_t> reply;
    ssize_t rc;

    if (len > kSendMax) {
        fprintf(stderr, "%s: request is %zu bytes, over the %zu the HAL allows\n", name, len,
                kSendMax);
        return false;
    }
    memcpy(msg.data(), &cmd, sizeof(cmd));
    if (req.Serialize(msg.data() + sizeof(cmd), msg.data() + msg.size()) !=
        msg.data() + msg.size()) {
        fprintf(stderr, "%s: request did not serialise to its own size\n", name);
        wipe(&msg);
        return false;
    }
    rc = wait_fd(fd, POLLOUT);
    if (rc == 0)
        rc = write(fd, msg.data(), msg.size()) < 0 ? -errno : 0;
    wipe(&msg);
    if (rc < 0) {
        fprintf(stderr, "%s: send: %s\n", name, strerror((int)-rc));
        return false;
    }

    for (;;) {
        uint8_t chunk[KEYMASTER_MAX_BUFFER_LENGTH];
        uint32_t hdr = 0;
        struct iovec iov[2] = {{&hdr, sizeof(hdr)}, {chunk, sizeof(chunk)}};

        rc = wait_fd(fd, POLLIN);
        if (rc == 0 && (rc = readv(fd, iov, 2)) < 0)
            rc = -errno;
        if (rc < 0) {
            fprintf(stderr, "%s: receive: %s\n", name, strerror((int)-rc));
            wipe(&reply);
            return false;
        }
        if ((size_t)rc < sizeof(hdr) || (hdr & ~KEYMASTER_STOP_BIT) != (cmd | KEYMASTER_RESP_BIT)) {
            fprintf(stderr, "%s: bad reply header 0x%x (%zd bytes)\n", name, hdr, rc);
            wipe(&reply);
            return false;
        }
        reply.insert(reply.end(), chunk, chunk + (rc - sizeof(hdr)));
        explicit_bzero(chunk, sizeof(chunk));
        if (reply.size() > kRecvMax) {
            fprintf(stderr, "%s: reply over %zu bytes\n", name, kRecvMax);
            wipe(&reply);
            return false;
        }
        if (hdr & KEYMASTER_STOP_BIT)
            break;
    }

    const uint8_t *p = reply.data();
    const uint8_t *end = p + reply.size();
    bool ok = rsp->Deserialize(&p, end);

    if (!ok) {
        fprintf(stderr, "%s: could not parse the %zu byte reply\n", name, reply.size());
    } else {
        printf("%s: %d %s\n", name, rsp->error, error_name(rsp->error));
        if (rsp->error == KM_ERROR_OK && p != end)
            fprintf(stderr, "%s: %zu unparsed bytes at the end of the reply\n", name,
                    (size_t)(end - p));
    }
    wipe(&reply);
    return ok;
}

class Channel {
  public:
    Channel() : fd_(km_open_channel(g_dev)) {
        if (fd_ < 0)
            fprintf(stderr, "connect %s on %s: %s\n", KEYMASTER_PORT, g_dev, strerror(-fd_));
    }
    ~Channel() {
        if (fd_ >= 0)
            close(fd_);
    }
    Channel(const Channel &) = delete;
    Channel &operator=(const Channel &) = delete;

    bool ok() const { return fd_ >= 0; }
    int fd() const { return fd_; }

  private:
    int fd_;
};

static bool get_version(Channel &ch, GetVersion2Response *rsp)
{
    GetVersion2Request req;

    req.max_message_version = kMessageVersion;
    return km_call(ch.fd(), KM_GET_VERSION_2, "GET_VERSION_2", req, rsp) &&
           rsp->error == KM_ERROR_OK;
}

/*
 * Every request that serialises differently by version is preceded by this,
 * because whatever the TA last agreed with anyone is what it parses with.
 */
static bool negotiate(Channel &ch)
{
    GetVersion2Response rsp;

    if (!get_version(ch, &rsp))
        return false;
    if (std::min(kMessageVersion, rsp.max_message_version) != kMessageVersion) {
        fprintf(stderr, "TA speaks message version %u; km-seal only speaks %u, as the HAL\n",
                rsp.max_message_version, kMessageVersion);
        return false;
    }
    return true;
}

static void print_hex(const uint8_t *p, size_t n, size_t max)
{
    for (size_t i = 0; i < n && i < max; i++)
        printf("%02x", p[i]);
    if (n > max)
        printf("...");
}

static const char *enum_name(keymaster_tag_t tag, uint32_t v)
{
    switch (tag) {
    case KM_TAG_ALGORITHM:
        return v == KM_ALGORITHM_AES ? "AES" : nullptr;
    case KM_TAG_BLOCK_MODE:
        return v == KM_MODE_GCM ? "GCM" : nullptr;
    case KM_TAG_PADDING:
        return v == KM_PAD_NONE ? "NONE" : nullptr;
    case KM_TAG_PURPOSE:
        return v == KM_PURPOSE_ENCRYPT ? "ENCRYPT" : v == KM_PURPOSE_DECRYPT ? "DECRYPT" : nullptr;
    case KM_TAG_ORIGIN:
        return v == KM_ORIGIN_GENERATED ? "GENERATED" : nullptr;
    default:
        return nullptr;
    }
}

static void print_params(const char *title, const AuthorizationSet &set)
{
    printf("%s (%zu):\n", title, set.size());
    for (const keymaster_key_param_t &p : set) {
        const char *tag = StringifyTag(p.tag);

        if (!strncmp(tag, "KM_TAG_", 7))
            tag += 7;
        printf("  %s", tag);
        switch (keymaster_tag_get_type(p.tag)) {
        case KM_ENUM:
        case KM_ENUM_REP: {
            const char *n = enum_name(p.tag, p.enumerated);

            if (n)
                printf(" %s", n);
            else
                printf(" %u", p.enumerated);
            break;
        }
        case KM_UINT:
        case KM_UINT_REP:
            printf(" %u", p.integer);
            break;
        case KM_ULONG:
        case KM_ULONG_REP:
            printf(" %llu", (unsigned long long)p.long_integer);
            break;
        case KM_DATE:
            printf(" %llu", (unsigned long long)p.date_time);
            break;
        case KM_BOOL:
            break;
        case KM_BIGNUM:
        case KM_BYTES:
            printf(" (%zu bytes) ", p.blob.data_length);
            print_hex(p.blob.data, p.blob.data_length, 64);
            break;
        default:
            printf(" (type 0x%x)", keymaster_tag_get_type(p.tag));
            break;
        }
        printf("\n");
    }
}

static bool read_file(const char *path, size_t max, std::vector<uint8_t> *out)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    struct stat st;

    if (fd < 0 || fstat(fd, &st) < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        if (fd >= 0)
            close(fd);
        return false;
    }
    if (st.st_size <= 0 || (size_t)st.st_size > max) {
        fprintf(stderr, "%s: %lld bytes, expected 1 to %zu\n", path, (long long)st.st_size, max);
        close(fd);
        return false;
    }
    out->resize((size_t)st.st_size);
    for (size_t done = 0; done < out->size();) {
        ssize_t rc = read(fd, out->data() + done, out->size() - done);

        if (rc <= 0) {
            fprintf(stderr, "%s: %s\n", path, rc ? strerror(errno) : "short read");
            close(fd);
            wipe(out);
            return false;
        }
        done += (size_t)rc;
    }
    close(fd);
    return true;
}

/* Refused before anything is sent, so a typo never costs a round trip that changes TA state. */
static bool check_new_file(const char *path)
{
    if (access(path, F_OK) == 0 || errno != ENOENT) {
        fprintf(stderr, "%s: already exists or cannot be checked; km-seal never overwrites\n",
                path);
        return false;
    }
    return true;
}

static bool write_new_file(const char *path, const uint8_t *data, size_t len)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    size_t done = 0;

    if (fd < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return false;
    }
    while (done < len) {
        ssize_t rc = write(fd, data + done, len - done);

        if (rc <= 0) {
            fprintf(stderr, "%s: %s\n", path, strerror(errno));
            close(fd);
            unlink(path);
            return false;
        }
        done += (size_t)rc;
    }
    if (fsync(fd) < 0 || close(fd) < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        unlink(path);
        return false;
    }
    return true;
}

/*
 * The prototype's answers only mean something in a boot where nothing else
 * has talked to KeyMint. With a storage proxy up, a new blob takes TP's
 * factory reset secret and the TA may write TP (section 8), so generate
 * refuses; Google's HAL running means Configure and HMAC sharing already
 * happened, which the other commands only warn about.
 */
struct Neighbours {
    std::vector<std::string> proxies;
    std::vector<std::string> hals;
};

static Neighbours find_neighbours()
{
    Neighbours n;
    DIR *d = opendir("/proc");
    struct dirent *e;

    if (!d)
        return n;
    while ((e = readdir(d))) {
        char path[300], argv0[256];
        ssize_t len;
        int fd;

        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        snprintf(path, sizeof(path), "/proc/%s/cmdline", e->d_name);
        fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;
        len = read(fd, argv0, sizeof(argv0) - 1);
        close(fd);
        if (len <= 0)
            continue;
        argv0[len] = 0;

        const char *base = strrchr(argv0, '/');
        base = base ? base + 1 : argv0;
        std::string who = std::string(base) + " (pid " + e->d_name + ")";

        if (!strcmp(base, "storageproxyd") || !strcmp(base, "wild-ssproxy"))
            n.proxies.push_back(who);
        else if (strstr(base, "keymint-service") || strstr(base, "keymaster"))
            n.hals.push_back(who);
    }
    closedir(d);
    return n;
}

static void warn_neighbours(const Neighbours &n)
{
    for (const auto &p : n.proxies)
        fprintf(stderr, "warning: storage proxy running: %s\n", p.c_str());
    for (const auto &h : n.hals)
        fprintf(stderr, "warning: a KeyMint client is running: %s\n", h.c_str());
}

/*
 * Small SHA-256 (FIPS 180-4), so unseal can show which secret came back
 * without the secret ever leaving this process.
 */
static void sha256(const uint8_t *data, size_t len, uint8_t out[32])
{
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
        0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
        0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
        0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
        0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
        0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
        0xc67178f2,
    };
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    size_t total = (len + 9 + 63) / 64 * 64;
    std::vector<uint8_t> m(total, 0);

    memcpy(m.data(), data, len);
    m[len] = 0x80;
    for (int i = 0; i < 8; i++)
        m[total - 1 - i] = (uint8_t)((uint64_t)len * 8 >> (8 * i));

    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < total; off += 64) {
        uint32_t w[64], a[8];

        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)m[off + 4 * i] << 24 | (uint32_t)m[off + 4 * i + 1] << 16 |
                   (uint32_t)m[off + 4 * i + 2] << 8 | m[off + 4 * i + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        memcpy(a, h, sizeof(a));
        for (int i = 0; i < 64; i++) {
            uint32_t s1 = rotr(a[4], 6) ^ rotr(a[4], 11) ^ rotr(a[4], 25);
            uint32_t ch = (a[4] & a[5]) ^ (~a[4] & a[6]);
            uint32_t t1 = a[7] + s1 + ch + k[i] + w[i];
            uint32_t s0 = rotr(a[0], 2) ^ rotr(a[0], 13) ^ rotr(a[0], 22);
            uint32_t mj = (a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]);
            uint32_t t2 = s0 + mj;

            memmove(a + 1, a, 7 * sizeof(uint32_t));
            a[4] += t1;
            a[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++)
            h[i] += a[i];
        explicit_bzero(w, sizeof(w));
    }
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 4; j++)
            out[4 * i + j] = (uint8_t)(h[i] >> (24 - 8 * j));
    wipe(&m);
}

static int cmd_version()
{
    Channel ch;
    GetVersion2Response rsp;

    if (!ch.ok() || !get_version(ch, &rsp))
        return 1;
    /*
     * km_version echoes the KmVersion our request made the TA adopt, so it
     * says nothing about the TA; km_date is its keymaster library's build.
     */
    printf("TA max message version %u, KmVersion %d, km_date %u\n", rsp.max_message_version,
           (int)rsp.km_version, rsp.km_date);
    printf("message version %u\n", std::min(kMessageVersion, rsp.max_message_version));
    return 0;
}

/*
 * SET_BOOT_PARAMS as AOSP's bootloader client sends it (ql-tipc
 * trusty_set_boot_params): os_version and os_patchlevel are ignored by the
 * TA, no key, unverified, unlocked. If it is accepted, this boot now runs
 * on that root of trust, which is the answer the probe exists to find.
 */
static int cmd_rot_probe()
{
    Channel ch;
    SetBootParamsRequest req(kMessageVersion);
    SetBootParamsResponse rsp(kMessageVersion);

    req.os_version = 0;
    req.os_patchlevel = 0;
    req.device_locked = 0;
    req.verified_boot_state = KM_VERIFIED_BOOT_UNVERIFIED;
    if (!ch.ok() || !km_call(ch.fd(), KM_SET_BOOT_PARAMS, "SET_BOOT_PARAMS", req, &rsp))
        return 1;
    switch (rsp.error) {
    case KM_ERROR_ROOT_OF_TRUST_ALREADY_SET:
        printf("root of trust: already set this boot, by the bootloader\n");
        return 0;
    case KM_ERROR_OK:
        printf("root of trust: was NOT set; this boot now runs on ours (unverified, unlocked, "
               "no key). Reboot before anything else and read section 4, plan B.\n");
        return 3;
    case KM_ERROR_UNKNOWN_ERROR:
        printf("root of trust: refused before dispatch; Configure has already run this boot, or "
               "the TA does not take bootloader commands from Linux. Inconclusive: reboot and "
               "run rot-probe before configure.\n");
        return 1;
    default:
        printf("root of trust: unexpected answer\n");
        return 1;
    }
}

static bool parse_u32(const char *s, uint32_t *out)
{
    char *end;
    unsigned long v;

    errno = 0;
    v = strtoul(s, &end, 10);
    if (errno || end == s || *end || v > 0xffffffffUL)
        return false;
    *out = (uint32_t)v;
    return true;
}

static int cmd_configure(const char *os_version_s, const char *os_patchlevel_s)
{
    uint32_t os_version, os_patchlevel;

    /*
     * A Configure the TA rejects poisons KeyMint for the whole boot,
     * fingerprint included, so obviously wrong values never leave here.
     */
    if (!parse_u32(os_version_s, &os_version) || os_version < 10000 || os_version > 999999 ||
        !parse_u32(os_patchlevel_s, &os_patchlevel) || os_patchlevel < 200001 ||
        os_patchlevel > 999912 || os_patchlevel % 100 < 1 || os_patchlevel % 100 > 12) {
        fprintf(stderr, "configure: os_version is major * 10000 + minor * 100 + sub (Android 17 "
                        "is 170000), os_patchlevel is YYYYMM\n");
        return 2;
    }

    Channel ch;
    ConfigureRequest req(kMessageVersion);
    ConfigureResponse rsp(kMessageVersion);

    req.os_version = os_version;
    req.os_patchlevel = os_patchlevel;
    if (!ch.ok() || !km_call(ch.fd(), KM_CONFIGURE, "CONFIGURE", req, &rsp))
        return 1;
    if (rsp.error != KM_ERROR_OK)
        fprintf(stderr, "configure failed: KeyMint refuses everything else until reboot\n");
    return rsp.error == KM_ERROR_OK ? 0 : 1;
}

/* Section 7's key: the same shape as vold's key storage key, plus EARLY_BOOT_ONLY. */
static void key_params(AuthorizationSet *set, const char *app_id)
{
    set->push_back(TAG_ALGORITHM, KM_ALGORITHM_AES);
    set->push_back(TAG_KEY_SIZE, 256);
    set->push_back(TAG_BLOCK_MODE, KM_MODE_GCM);
    set->push_back(TAG_PADDING, KM_PAD_NONE);
    set->push_back(TAG_PURPOSE, KM_PURPOSE_ENCRYPT);
    set->push_back(TAG_PURPOSE, KM_PURPOSE_DECRYPT);
    set->push_back(TAG_MIN_MAC_LENGTH, 128);
    set->push_back(TAG_NO_AUTH_REQUIRED);
    set->push_back(TAG_EARLY_BOOT_ONLY);
    if (app_id)
        set->push_back(TAG_APPLICATION_ID, app_id, strlen(app_id));
}

static int cmd_generate(const char *blob_path, const char *app_id)
{
    Neighbours n = find_neighbours();

    warn_neighbours(n);
    if (!n.proxies.empty()) {
        fprintf(stderr, "generate: refused while a storage proxy runs (the blob would need "
                        "storage at every use)\n");
        return 1;
    }
    if (!check_new_file(blob_path))
        return 1;

    Channel ch;
    GenerateKeyRequest req(kMessageVersion);
    GenerateKeyResponse rsp(kMessageVersion);

    if (!ch.ok() || !negotiate(ch))
        return 1;
    key_params(&req.key_description, app_id);
    if (!km_call(ch.fd(), KM_GENERATE_KEY, "GENERATE_KEY", req, &rsp) ||
        rsp.error != KM_ERROR_OK)
        return 1;

    const uint8_t *blob = rsp.key_blob.key_material;
    size_t blob_len = rsp.key_blob.key_material_size;

    if (!blob || !blob_len) {
        fprintf(stderr, "generate: empty key blob\n");
        return 1;
    }
    printf("blob: %zu bytes, format %u\n", blob_len, blob[0]);
    print_params("hardware enforced", rsp.enforced);
    print_params("software enforced", rsp.unenforced);
    printf("certificates: %zu\n", rsp.certificate_chain.entry_count);

    /* Formats 2 and 4 carry TP's secure deletion secret: storage would be needed at every use. */
    if (blob[0] == 2 || blob[0] == 4) {
        fprintf(stderr, "generate: blob format %u uses secure deletion; not written\n", blob[0]);
        return 1;
    }
    if (blob[0] != 3)
        fprintf(stderr, "warning: blob format %u, the design expects 3\n", blob[0]);
    return write_new_file(blob_path, blob, blob_len) ? 0 : 1;
}

static void op_params(AuthorizationSet *set, const char *app_id, const uint8_t *nonce)
{
    set->push_back(TAG_BLOCK_MODE, KM_MODE_GCM);
    set->push_back(TAG_PADDING, KM_PAD_NONE);
    set->push_back(TAG_MAC_LENGTH, 128);
    if (nonce)
        set->push_back(TAG_NONCE, nonce, kNonceLen);
    if (app_id)
        set->push_back(TAG_APPLICATION_ID, app_id, strlen(app_id));
    /*
     * TrustyKeyMintDevice::begin always appends an AUTH_TOKEN, empty when
     * there is none, so the TA sees the HAL's exact parameter shape.
     */
    static const uint8_t no_token[1] = {0};
    set->push_back(TAG_AUTH_TOKEN, no_token, 0);
}

/*
 * BEGIN, UPDATE until the TA has consumed all input (as
 * TrustyKeyMintOperation::update), then FINISH with no input. Output is
 * everything UPDATE and FINISH returned, in order.
 */
static bool run_op(Channel &ch, keymaster_purpose_t purpose, const std::vector<uint8_t> &blob,
                   const char *app_id, const uint8_t *nonce, const std::vector<uint8_t> &input,
                   std::vector<uint8_t> *nonce_out, std::vector<uint8_t> *output)
{
    BeginOperationRequest begin(kMessageVersion);
    BeginOperationResponse begun(kMessageVersion);

    begin.purpose = purpose;
    begin.SetKeyMaterial(blob.data(), blob.size());
    op_params(&begin.additional_params, app_id, nonce);
    if (!km_call(ch.fd(), KM_BEGIN_OPERATION, "BEGIN_OPERATION", begin, &begun) ||
        begun.error != KM_ERROR_OK)
        return false;

    if (nonce_out) {
        keymaster_blob_t n;

        if (!begun.output_params.GetTagValue(TAG_NONCE, &n) || n.data_length != kNonceLen) {
            fprintf(stderr, "BEGIN_OPERATION: no %zu byte nonce in the reply\n", kNonceLen);
            return false;
        }
        nonce_out->assign(n.data, n.data + n.data_length);
    }

    for (size_t pos = 0; pos < input.size();) {
        UpdateOperationRequest update(kMessageVersion);
        UpdateOperationResponse updated(kMessageVersion);

        update.op_handle = begun.op_handle;
        update.input.Reinitialize(input.data() + pos, input.size() - pos);
        bool ok = km_call(ch.fd(), KM_UPDATE_OPERATION, "UPDATE_OPERATION", update, &updated);
        update.input.Clear();
        if (!ok || updated.error != KM_ERROR_OK)
            return false;
        if (updated.input_consumed == 0 || updated.input_consumed > input.size() - pos) {
            fprintf(stderr, "UPDATE_OPERATION: consumed %zu of %zu bytes\n",
                    updated.input_consumed, input.size() - pos);
            return false;
        }
        pos += updated.input_consumed;
        output->insert(output->end(), updated.output.begin(), updated.output.end());
        updated.output.Clear();
    }

    FinishOperationRequest finish(kMessageVersion);
    FinishOperationResponse finished(kMessageVersion);

    finish.op_handle = begun.op_handle;
    if (!km_call(ch.fd(), KM_FINISH_OPERATION, "FINISH_OPERATION", finish, &finished) ||
        finished.error != KM_ERROR_OK)
        return false;
    output->insert(output->end(), finished.output.begin(), finished.output.end());
    finished.output.Clear();
    return true;
}

static int cmd_seal(const char *blob_path, const char *secret_path, const char *out_path,
                    const char *app_id)
{
    std::vector<uint8_t> blob, secret, nonce, sealed;

    if (!check_new_file(out_path) || !read_file(blob_path, kMaxBlob, &blob) ||
        !read_file(secret_path, kMaxSecret, &secret))
        return 1;
    warn_neighbours(find_neighbours());

    Channel ch;
    bool ok = ch.ok() && negotiate(ch) &&
              run_op(ch, KM_PURPOSE_ENCRYPT, blob, app_id, nullptr, secret, &nonce, &sealed);

    if (ok && sealed.size() != secret.size() + kTagLen) {
        fprintf(stderr, "seal: %zu bytes back for a %zu byte secret\n", sealed.size(),
                secret.size());
        ok = false;
    }
    wipe(&secret);
    if (!ok)
        return 1;

    std::vector<uint8_t> file(nonce);

    file.insert(file.end(), sealed.begin(), sealed.end());
    printf("sealed: %zu bytes (nonce %zu, ciphertext %zu, tag %zu)\n", file.size(), kNonceLen,
           sealed.size() - kTagLen, kTagLen);
    return write_new_file(out_path, file.data(), file.size()) ? 0 : 1;
}

static int cmd_unseal(const char *blob_path, const char *in_path, const char *app_id,
                      const char *out_path)
{
    std::vector<uint8_t> blob, in, secret;

    if ((out_path && !check_new_file(out_path)) || !read_file(blob_path, kMaxBlob, &blob) ||
        !read_file(in_path, kNonceLen + kMaxSecret + kTagLen, &in))
        return 1;
    if (in.size() < kNonceLen + 1 + kTagLen) {
        fprintf(stderr, "%s: too short for nonce, ciphertext and tag\n", in_path);
        return 1;
    }
    warn_neighbours(find_neighbours());

    std::vector<uint8_t> body(in.begin() + kNonceLen, in.end());
    Channel ch;
    bool ok = ch.ok() && negotiate(ch) &&
              run_op(ch, KM_PURPOSE_DECRYPT, blob, app_id, in.data(), body, nullptr, &secret);

    if (ok && secret.size() != body.size() - kTagLen) {
        fprintf(stderr, "unseal: %zu bytes back, expected %zu\n", secret.size(),
                body.size() - kTagLen);
        ok = false;
    }
    if (ok) {
        uint8_t digest[32];

        sha256(secret.data(), secret.size(), digest);
        printf("secret: %zu bytes, sha256 ", secret.size());
        print_hex(digest, sizeof(digest), sizeof(digest));
        printf("\n");
        // The boot's keyscript needs the secret itself, in a file on its
        // own tmpfs that it deletes once it has passed it on.
        if (out_path && !write_new_file(out_path, secret.data(), secret.size()))
            ok = false;
    }
    wipe(&secret);
    return ok ? 0 : 1;
}

static int cmd_end_early_boot()
{
    Channel ch;
    EarlyBootEndedRequest req(kMessageVersion);
    EarlyBootEndedResponse rsp(kMessageVersion);

    if (!ch.ok() || !km_call(ch.fd(), KM_EARLY_BOOT_ENDED, "EARLY_BOOT_ENDED", req, &rsp))
        return 1;
    return rsp.error == KM_ERROR_OK ? 0 : 1;
}

static int usage()
{
    fprintf(stderr,
            "usage: km-seal [-d tipc-dev] version\n"
            "       km-seal [-d tipc-dev] rot-probe\n"
            "       km-seal [-d tipc-dev] configure <os_version> <os_patchlevel>\n"
            "       km-seal [-d tipc-dev] generate <blob> [app-id]\n"
            "       km-seal [-d tipc-dev] seal <blob> <secret> <out> [app-id]\n"
            "       km-seal [-d tipc-dev] unseal <blob> <in> [app-id]\n"
            "       km-seal [-d tipc-dev] end-early-boot\n"
            "\n"
            "Sealed files are nonce (12) | ciphertext | tag (16). rot-probe exits 0 when the\n"
            "bootloader had set the root of trust and 3 when it had not (and now ours is set).\n");
    return 2;
}

int km_seal_main(int argc, char **argv)
{
    int i = 1;

    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (i + 1 < argc && !strcmp(argv[i], "-d")) {
        g_dev = argv[i + 1];
        i += 2;
    }
    if (i >= argc)
        return usage();

    const char *cmd = argv[i];
    int n = argc - i - 1;
    char **a = argv + i + 1;

    if (!strcmp(cmd, "version") && n == 0)
        return cmd_version();
    if (!strcmp(cmd, "rot-probe") && n == 0)
        return cmd_rot_probe();
    if (!strcmp(cmd, "configure") && n == 2)
        return cmd_configure(a[0], a[1]);
    if (!strcmp(cmd, "generate") && (n == 1 || n == 2))
        return cmd_generate(a[0], n == 2 ? a[1] : nullptr);
    if (!strcmp(cmd, "seal") && (n == 3 || n == 4))
        return cmd_seal(a[0], a[1], a[2], n == 4 ? a[3] : nullptr);
    if (!strcmp(cmd, "unseal") && n >= 2 && n <= 4)
        return cmd_unseal(a[0], a[1], n >= 3 ? a[2] : nullptr, n == 4 ? a[3] : nullptr);
    if (!strcmp(cmd, "end-early-boot") && n == 0)
        return cmd_end_early_boot();
    return usage();
}
