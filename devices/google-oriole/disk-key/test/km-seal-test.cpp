/*
 * Host test for km-seal: the real protocol code (km-seal.cpp) against a
 * fake KeyMint TA on a SOCK_SEQPACKET pair, which keeps message boundaries
 * as a tipc channel does. The fake parses every request with AOSP's own
 * deserialisers at the message version the TA would be using, insists each
 * one consumes its payload exactly, applies the dispatch rules of
 * trusty/app/keymaster ipc/keymaster_ipc.cpp (nothing before CONFIGURE but
 * the allowed few, no bootloader command after it, GET_VERSION_2 aborting
 * on a version other than 3 or 4) and replies in the TA's chunking (4032
 * byte chunks, STOP on the last). Its "crypto" is a stand-in; what is under
 * test is the wire, the flow and km-seal's refusals.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <map>
#include <string>
#include <thread>
#include <vector>

#include <hardware/keymaster_defs.h>
#include <ipc/keymaster_ipc.h>
#include <keymaster/android_keymaster_messages.h>
#include <keymaster/km_date.h>
#include <trusty_keymaster_messages.h>

#include "../km-seal.h"

using namespace keymaster;

extern int hal_header_checked;

static int g_failures;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            g_failures++;                                                        \
        }                                                                        \
    } while (0)

struct Op {
    keymaster_purpose_t purpose;
    std::vector<uint8_t> key, nonce, held, ciphertext;
};

struct FakeTa {
    uint32_t message_version = kDefaultMessageVersion;
    keymaster_error_t configure_error = KM_ERROR_KEYMASTER_NOT_CONFIGURED;
    bool version_set = false;
    uint32_t os_version = 0, os_patchlevel = 0;
    bool rot_set = true;
    bool early_boot_ended = false;
    uint64_t next_op = 0x1000;
    std::map<uint64_t, Op> ops;

    uint8_t blob_format = 3;
    size_t blob_pad = 0;

    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> log;
};

static FakeTa g_ta;
static std::vector<std::thread> g_threads;

static void reset_ta()
{
    g_ta = FakeTa();
}

template <typename Req> static bool parse(const std::vector<uint8_t> &payload, Req *req)
{
    const uint8_t *p = payload.data();
    const uint8_t *end = p + payload.size();
    bool ok = req->Deserialize(&p, end);

    CHECK(ok);
    CHECK(p == end);
    return ok && p == end;
}

static std::vector<uint8_t> serialize(const KeymasterResponse &rsp)
{
    std::vector<uint8_t> out(rsp.SerializedSize());

    rsp.Serialize(out.data(), out.data() + out.size());
    return out;
}

static std::vector<uint8_t> error_only(keymaster_error_t err)
{
    std::vector<uint8_t> out(sizeof(err));

    memcpy(out.data(), &err, sizeof(err));
    return out;
}

static bool is_bootloader_cmd(uint32_t cmd)
{
    return cmd == KM_SET_BOOT_PARAMS || cmd == KM_ATAP_GET_CA_REQUEST ||
           cmd == KM_ATAP_SET_CA_RESPONSE_BEGIN || cmd == KM_ATAP_SET_CA_RESPONSE_UPDATE ||
           cmd == KM_ATAP_SET_CA_RESPONSE_FINISH || cmd == KM_ATAP_READ_UUID ||
           cmd == KM_SET_PRODUCT_ID || cmd == KM_CONFIGURE_BOOT_PATCHLEVEL;
}

static uint8_t keystream(const Op &op, size_t i)
{
    return (uint8_t)(op.key[i % op.key.size()] ^ op.nonce[i % op.nonce.size()] ^ (i * 29));
}

static std::vector<uint8_t> fake_tag(const Op &op, const std::vector<uint8_t> &ct)
{
    std::vector<uint8_t> tag(16);
    uint64_t h = 1469598103934665603ULL;

    for (uint8_t b : op.key)
        h = (h ^ b) * 1099511628211ULL;
    for (uint8_t b : op.nonce)
        h = (h ^ b) * 1099511628211ULL;
    for (uint8_t b : ct)
        h = (h ^ b) * 1099511628211ULL;
    for (size_t i = 0; i < 16; i++)
        tag[i] = (uint8_t)(h >> (8 * (i % 8))) ^ (uint8_t)i;
    return tag;
}

/*
 * Fake blob: format byte, 32 key bytes, os_version, os_patchlevel, then the
 * application id, then padding. Only the fake reads it.
 */
static std::vector<uint8_t> make_blob(const std::vector<uint8_t> &app_id)
{
    std::vector<uint8_t> b;

    b.push_back(g_ta.blob_format);
    for (int i = 0; i < 32; i++)
        b.push_back((uint8_t)rand());
    b.insert(b.end(), (uint8_t *)&g_ta.os_version, (uint8_t *)&g_ta.os_version + 4);
    b.insert(b.end(), (uint8_t *)&g_ta.os_patchlevel, (uint8_t *)&g_ta.os_patchlevel + 4);
    b.push_back((uint8_t)app_id.size());
    b.insert(b.end(), app_id.begin(), app_id.end());
    b.insert(b.end(), g_ta.blob_pad, 0xee);
    return b;
}

static std::vector<uint8_t> blob_param(const AuthorizationSet &set, keymaster_tag_t tag)
{
    int i = set.find(tag);

    if (i < 0)
        return {};
    return {set[i].blob.data, set[i].blob.data + set[i].blob.data_length};
}

static std::vector<uint8_t> do_generate(const std::vector<uint8_t> &payload)
{
    GenerateKeyRequest req(g_ta.message_version);
    GenerateKeyResponse rsp(g_ta.message_version);

    if (!parse(payload, &req))
        return error_only(KM_ERROR_UNKNOWN_ERROR);

    const AuthorizationSet &d = req.key_description;
    bool has_app = d.Contains(TAG_APPLICATION_ID);

    CHECK(d.size() == (has_app ? 10u : 9u));
    CHECK(d.Contains(TAG_ALGORITHM, KM_ALGORITHM_AES));
    CHECK(d.Contains(TAG_KEY_SIZE, 256));
    CHECK(d.Contains(TAG_BLOCK_MODE, KM_MODE_GCM));
    CHECK(d.Contains(TAG_PADDING, KM_PAD_NONE));
    CHECK(d.Contains(TAG_PURPOSE, KM_PURPOSE_ENCRYPT));
    CHECK(d.Contains(TAG_PURPOSE, KM_PURPOSE_DECRYPT));
    CHECK(d.Contains(TAG_MIN_MAC_LENGTH, 128));
    CHECK(d.GetTagValue(TAG_NO_AUTH_REQUIRED));
    CHECK(d.GetTagValue(TAG_EARLY_BOOT_ONLY));
    CHECK(!d.Contains(TAG_CALLER_NONCE));
    CHECK(!d.Contains(TAG_ROLLBACK_RESISTANCE));
    CHECK(!d.Contains(TAG_USAGE_COUNT_LIMIT));
    CHECK(req.attestation_signing_key_blob.key_material_size == 0);
    CHECK(req.attest_key_params.size() == 0);
    CHECK(req.issuer_subject.data_length == 0);

    if (g_ta.early_boot_ended) {
        rsp.error = KM_ERROR_EARLY_BOOT_ENDED;
        return serialize(rsp);
    }
    std::vector<uint8_t> blob = make_blob(blob_param(d, KM_TAG_APPLICATION_ID));

    rsp.key_blob = KeymasterKeyBlob(blob.data(), blob.size());
    for (const keymaster_key_param_t &p : d)
        if (p.tag != KM_TAG_APPLICATION_ID)
            rsp.enforced.push_back(p);
    rsp.enforced.push_back(TAG_ORIGIN, KM_ORIGIN_GENERATED);
    rsp.enforced.push_back(TAG_OS_VERSION, g_ta.os_version);
    rsp.enforced.push_back(TAG_OS_PATCHLEVEL, g_ta.os_patchlevel);
    rsp.certificate_chain = CertificateChain(0);
    rsp.error = KM_ERROR_OK;
    return serialize(rsp);
}

static std::vector<uint8_t> do_begin(const std::vector<uint8_t> &payload)
{
    BeginOperationRequest req(g_ta.message_version);
    BeginOperationResponse rsp(g_ta.message_version);

    if (!parse(payload, &req))
        return error_only(KM_ERROR_UNKNOWN_ERROR);

    const AuthorizationSet &a = req.additional_params;
    bool decrypt = req.purpose == KM_PURPOSE_DECRYPT;
    std::vector<uint8_t> nonce = blob_param(a, KM_TAG_NONCE);
    int tok = a.find(KM_TAG_AUTH_TOKEN);

    CHECK(req.purpose == KM_PURPOSE_ENCRYPT || decrypt);
    CHECK(a.Contains(TAG_BLOCK_MODE, KM_MODE_GCM));
    CHECK(a.Contains(TAG_PADDING, KM_PAD_NONE));
    CHECK(a.Contains(TAG_MAC_LENGTH, 128));
    CHECK(tok >= 0 && a[tok].blob.data_length == 0);
    CHECK(decrypt ? nonce.size() == 12 : !a.Contains(TAG_NONCE));
    CHECK(a.size() == 4u + (decrypt ? 1 : 0) + (a.Contains(TAG_APPLICATION_ID) ? 1 : 0));

    const uint8_t *k = req.key_blob.key_material;
    size_t klen = req.key_blob.key_material_size;
    uint32_t ov, opl;

    if (klen < 42) {
        rsp.error = KM_ERROR_INVALID_KEY_BLOB;
        return serialize(rsp);
    }
    memcpy(&ov, k + 33, 4);
    memcpy(&opl, k + 37, 4);
    std::vector<uint8_t> app(k + 42, k + 42 + k[41]);

    if (app != blob_param(a, KM_TAG_APPLICATION_ID) || opl > g_ta.os_patchlevel)
        rsp.error = KM_ERROR_INVALID_KEY_BLOB;
    else if (opl < g_ta.os_patchlevel || ov != g_ta.os_version)
        rsp.error = KM_ERROR_KEY_REQUIRES_UPGRADE;
    else if (g_ta.early_boot_ended)
        rsp.error = KM_ERROR_EARLY_BOOT_ENDED;
    else
        rsp.error = KM_ERROR_OK;
    if (rsp.error != KM_ERROR_OK)
        return serialize(rsp);

    Op op;

    op.purpose = req.purpose;
    op.key.assign(k + 1, k + 33);
    if (decrypt) {
        op.nonce = nonce;
    } else {
        for (int i = 0; i < 12; i++)
            op.nonce.push_back((uint8_t)rand());
        rsp.output_params.push_back(TAG_NONCE, op.nonce.data(), op.nonce.size());
    }
    rsp.op_handle = g_ta.next_op++;
    g_ta.ops[rsp.op_handle] = op;
    return serialize(rsp);
}

/* Consumes at most 20 bytes per call, so km-seal's update loop gets exercised. */
static std::vector<uint8_t> do_update(const std::vector<uint8_t> &payload)
{
    UpdateOperationRequest req(g_ta.message_version);
    UpdateOperationResponse rsp(g_ta.message_version);

    if (!parse(payload, &req))
        return error_only(KM_ERROR_UNKNOWN_ERROR);
    CHECK(req.additional_params.size() == 0);

    auto it = g_ta.ops.find(req.op_handle);
    if (it == g_ta.ops.end()) {
        rsp.error = KM_ERROR_INVALID_OPERATION_HANDLE;
        return serialize(rsp);
    }
    Op &op = it->second;
    size_t n = std::min<size_t>(20, req.input.available_read());
    const uint8_t *in = req.input.begin();
    std::vector<uint8_t> out;

    if (op.purpose == KM_PURPOSE_ENCRYPT) {
        for (size_t i = 0; i < n; i++) {
            size_t pos = op.ciphertext.size();
            op.ciphertext.push_back(in[i] ^ keystream(op, pos));
            out.push_back(op.ciphertext.back());
        }
    } else {
        op.held.insert(op.held.end(), in, in + n);
        while (op.held.size() > 16) {
            size_t pos = op.ciphertext.size();
            op.ciphertext.push_back(op.held.front());
            out.push_back(op.held.front() ^ keystream(op, pos));
            op.held.erase(op.held.begin());
        }
    }
    rsp.input_consumed = n;
    rsp.output.Reinitialize(out.data(), out.size());
    rsp.error = KM_ERROR_OK;
    return serialize(rsp);
}

static std::vector<uint8_t> do_finish(const std::vector<uint8_t> &payload)
{
    FinishOperationRequest req(g_ta.message_version);
    FinishOperationResponse rsp(g_ta.message_version);

    if (!parse(payload, &req))
        return error_only(KM_ERROR_UNKNOWN_ERROR);
    CHECK(req.additional_params.size() == 0);
    CHECK(req.input.available_read() == 0);
    CHECK(req.signature.available_read() == 0);

    auto it = g_ta.ops.find(req.op_handle);
    if (it == g_ta.ops.end()) {
        rsp.error = KM_ERROR_INVALID_OPERATION_HANDLE;
        return serialize(rsp);
    }
    Op op = it->second;
    g_ta.ops.erase(it);

    std::vector<uint8_t> tag = fake_tag(op, op.ciphertext);
    if (op.purpose == KM_PURPOSE_ENCRYPT) {
        rsp.output.Reinitialize(tag.data(), tag.size());
        rsp.error = KM_ERROR_OK;
    } else {
        rsp.error = op.held == tag ? KM_ERROR_OK : KM_ERROR_VERIFICATION_FAILED;
    }
    return serialize(rsp);
}

static std::vector<uint8_t> dispatch(uint32_t cmd, const std::vector<uint8_t> &payload)
{
    if (cmd == KM_GET_VERSION || cmd == KM_GET_VERSION_2) {
    } else if (g_ta.configure_error == KM_ERROR_KEYMASTER_NOT_CONFIGURED) {
        if (cmd != KM_CONFIGURE && !is_bootloader_cmd(cmd))
            return error_only(g_ta.configure_error);
    } else if (g_ta.configure_error != KM_ERROR_OK) {
        return error_only(g_ta.configure_error);
    } else if (is_bootloader_cmd(cmd)) {
        return error_only(KM_ERROR_UNKNOWN_ERROR);
    }

    switch (cmd) {
    case KM_GET_VERSION_2: {
        GetVersion2Request req;
        GetVersion2Response rsp;

        if (!parse(payload, &req))
            return error_only(KM_ERROR_UNKNOWN_ERROR);
        CHECK(req.max_message_version == 3 || req.max_message_version == 4);
        KmVersion v = req.max_message_version == 4 ? KmVersion::KEYMINT_4 : KmVersion::KEYMASTER_4;
        rsp.km_version = v;
        rsp.km_date = kKmDate;
        rsp.max_message_version = MessageVersion(v);
        rsp.error = KM_ERROR_OK;
        g_ta.message_version = NegotiateMessageVersion(req, rsp);
        g_ta.version_set = true;
        return serialize(rsp);
    }
    case KM_CONFIGURE: {
        ConfigureRequest req(g_ta.message_version);
        ConfigureResponse rsp(g_ta.message_version);

        if (!parse(payload, &req))
            return error_only(KM_ERROR_UNKNOWN_ERROR);
        if (g_ta.configure_error == KM_ERROR_KEYMASTER_NOT_CONFIGURED) {
            g_ta.os_version = req.os_version;
            g_ta.os_patchlevel = req.os_patchlevel;
        }
        rsp.error = KM_ERROR_OK;
        g_ta.configure_error = rsp.error;
        return serialize(rsp);
    }
    case KM_SET_BOOT_PARAMS: {
        SetBootParamsRequest req(g_ta.message_version);
        SetBootParamsResponse rsp(g_ta.message_version);

        if (!parse(payload, &req))
            return error_only(KM_ERROR_UNKNOWN_ERROR);
        CHECK(req.device_locked == 0);
        CHECK(req.verified_boot_state == KM_VERIFIED_BOOT_UNVERIFIED);
        CHECK(req.verified_boot_key.available_read() == 0);
        CHECK(req.verified_boot_hash.available_read() == 0);
        rsp.error = g_ta.rot_set ? KM_ERROR_ROOT_OF_TRUST_ALREADY_SET : KM_ERROR_OK;
        g_ta.rot_set = true;
        return serialize(rsp);
    }
    case KM_GENERATE_KEY:
        CHECK(g_ta.version_set);
        return do_generate(payload);
    case KM_BEGIN_OPERATION:
        CHECK(g_ta.version_set);
        return do_begin(payload);
    case KM_UPDATE_OPERATION:
        return do_update(payload);
    case KM_FINISH_OPERATION:
        return do_finish(payload);
    case KM_EARLY_BOOT_ENDED: {
        EarlyBootEndedResponse rsp(g_ta.message_version);

        CHECK(payload.empty());
        g_ta.early_boot_ended = true;
        rsp.error = KM_ERROR_OK;
        return serialize(rsp);
    }
    default:
        fprintf(stderr, "km-seal sent command 0x%x, which it must never send\n", cmd);
        g_failures++;
        return error_only(KM_ERROR_UNKNOWN_ERROR);
    }
}

static void ta_channel(int fd)
{
    for (;;) {
        uint8_t buf[8192];
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        uint32_t cmd;

        if (n <= 0)
            break;
        CHECK(n <= KEYMASTER_MAX_BUFFER_LENGTH);
        CHECK(n >= 4);
        if (n < 4)
            break;
        memcpy(&cmd, buf, 4);
        std::vector<uint8_t> payload(buf + 4, buf + n);
        g_ta.log.push_back({cmd, payload});

        std::vector<uint8_t> out = dispatch(cmd, payload);
        const size_t max_chunk = KEYMASTER_MAX_BUFFER_LENGTH - 64;
        size_t sent = 0;

        do {
            size_t len = std::min(max_chunk, out.size() - sent);
            uint32_t hdr = cmd | KEYMASTER_RESP_BIT;
            std::vector<uint8_t> msg(4 + len);

            if (sent + len == out.size())
                hdr |= KEYMASTER_STOP_BIT;
            memcpy(msg.data(), &hdr, 4);
            memcpy(msg.data() + 4, out.data() + sent, len);
            CHECK(send(fd, msg.data(), msg.size(), 0) == (ssize_t)msg.size());
            sent += len;
        } while (sent < out.size());
    }
    close(fd);
}

int km_open_channel(const char *)
{
    int sv[2];

    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) < 0)
        return -errno;
    g_threads.emplace_back(ta_channel, sv[1]);
    return sv[0];
}

static std::string g_tmp;
static std::string g_out;

/* Runs km-seal with stdout captured, then waits for the fake's channel threads. */
static int run(std::vector<std::string> args)
{
    std::vector<char *> argv;
    std::string cap = g_tmp + "/stdout";
    int saved = dup(STDOUT_FILENO);
    int fd = open(cap.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);

    args.insert(args.begin(), "km-seal");
    for (auto &a : args)
        argv.push_back(a.data());
    argv.push_back(nullptr);

    fflush(stdout);
    dup2(fd, STDOUT_FILENO);
    close(fd);
    g_ta.log.clear();
    int rc = km_seal_main((int)args.size(), argv.data());
    fflush(stdout);
    dup2(saved, STDOUT_FILENO);
    close(saved);
    for (auto &t : g_threads)
        t.join();
    g_threads.clear();

    FILE *f = fopen(cap.c_str(), "r");
    char line[4096];

    g_out.clear();
    while (f && fgets(line, sizeof(line), f))
        g_out += line;
    if (f)
        fclose(f);
    printf("$ km-seal");
    for (size_t i = 1; i < args.size(); i++)
        printf(" %s", args[i].c_str());
    printf("  -> %d\n%s", rc, g_out.c_str());
    return rc;
}

static bool printed(const char *s)
{
    return g_out.find(s) != std::string::npos;
}

static std::vector<uint8_t> le32s(std::initializer_list<uint32_t> v)
{
    std::vector<uint8_t> out;

    for (uint32_t x : v)
        for (int i = 0; i < 4; i++)
            out.push_back((uint8_t)(x >> (8 * i)));
    return out;
}

static std::string path(const char *name)
{
    return g_tmp + "/" + name;
}

static bool exists(const std::string &p)
{
    return access(p.c_str(), F_OK) == 0;
}

static void write_file(const std::string &p, const std::string &data)
{
    FILE *f = fopen(p.c_str(), "wb");

    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}

static size_t file_size(const std::string &p)
{
    struct stat st;

    return stat(p.c_str(), &st) == 0 ? (size_t)st.st_size : 0;
}

static void test_wire_bytes()
{
    reset_ta();

    CHECK(run({"version"}) == 0);
    CHECK(g_ta.log.size() == 1);
    CHECK(g_ta.log[0].first == 0x70);
    CHECK(g_ta.log[0].second == le32s({4}));
    CHECK(printed("GET_VERSION_2: 0 OK"));
    CHECK(printed("message version 4"));

    CHECK(run({"rot-probe"}) == 0);
    CHECK(g_ta.log.size() == 1);
    CHECK(g_ta.log[0].first == 0x4000);
    /* os_version, os_patchlevel, device_locked, UNVERIFIED (2), empty key, empty hash */
    CHECK(g_ta.log[0].second == le32s({0, 0, 0, 2, 0, 0}));
    CHECK(printed("SET_BOOT_PARAMS: -1 ROOT_OF_TRUST_ALREADY_SET"));

    CHECK(run({"configure", "17", "202610"}) == 2);
    CHECK(run({"configure", "170000", "202613"}) == 2);
    CHECK(run({"configure", "170000", "2026-10"}) == 2);
    CHECK(g_ta.log.empty());

    CHECK(run({"configure", "170000", "202610"}) == 0);
    CHECK(g_ta.log.size() == 1);
    CHECK(g_ta.log[0].first == 0x48);
    CHECK(g_ta.log[0].second == le32s({170000, 202610}));
    CHECK(printed("CONFIGURE: 0 OK"));

    CHECK(run({"rot-probe"}) == 1);
    CHECK(printed("SET_BOOT_PARAMS: -1000 UNKNOWN_ERROR"));

    CHECK(run({"end-early-boot"}) == 0);
    CHECK(g_ta.log.size() == 1);
    CHECK(g_ta.log[0].first == 0x74);
    CHECK(g_ta.log[0].second.empty());
    CHECK(printed("EARLY_BOOT_ENDED: 0 OK"));

    CHECK(run({"frobnicate"}) == 2);
    CHECK(g_ta.log.empty());
}

static void test_rot_unset()
{
    reset_ta();
    g_ta.rot_set = false;
    CHECK(run({"rot-probe"}) == 3);
    CHECK(printed("SET_BOOT_PARAMS: 0 OK"));
    CHECK(run({"rot-probe"}) == 0);
}

static void test_not_configured()
{
    reset_ta();
    CHECK(run({"generate", path("nc.blob"), "test"}) == 1);
    CHECK(printed("GENERATE_KEY: -64 KEYMASTER_NOT_CONFIGURED"));
    CHECK(!exists(path("nc.blob")));
}

static void test_seal_unseal()
{
    const char *abc = "abc";
    const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

    reset_ta();
    CHECK(run({"configure", "170000", "202610"}) == 0);

    CHECK(run({"generate", path("k.blob"), "test"}) == 0);
    CHECK(g_ta.log.size() == 2);
    CHECK(g_ta.log[0].first == 0x70 && g_ta.log[1].first == 0x00);
    CHECK(printed("GENERATE_KEY: 0 OK"));
    CHECK(printed("format 3"));
    CHECK(printed("  EARLY_BOOT_ONLY"));
    CHECK(printed("  OS_PATCHLEVEL 202610"));
    CHECK(printed("  ALGORITHM AES"));
    CHECK(exists(path("k.blob")));
    CHECK(file_size(path("k.blob")) == 1 + 32 + 4 + 4 + 1 + 4);

    CHECK(run({"generate", path("k.blob"), "test"}) == 1);
    CHECK(g_ta.log.empty());

    write_file(path("s1.bin"), abc);
    CHECK(run({"seal", path("k.blob"), path("s1.bin"), path("s1.sealed"), "test"}) == 0);
    CHECK(file_size(path("s1.sealed")) == 12 + 3 + 16);
    CHECK(run({"unseal", path("k.blob"), path("s1.sealed"), "test"}) == 0);
    CHECK(printed("secret: 3 bytes, sha256 "
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    write_file(path("s2.bin"), two_blocks);
    CHECK(run({"seal", path("k.blob"), path("s2.bin"), path("s2.sealed"), "test"}) == 0);
    CHECK(run({"seal", path("k.blob"), path("s2.bin"), path("s2.sealed"), "test"}) == 1);
    CHECK(g_ta.log.empty());
    CHECK(run({"unseal", path("k.blob"), path("s2.sealed"), "test"}) == 0);
    CHECK(printed("secret: 56 bytes, sha256 "
                  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    int updates = 0;
    for (auto &m : g_ta.log)
        updates += m.first == 0x08;
    CHECK(updates == 4);

    CHECK(run({"unseal", path("k.blob"), path("s2.sealed"), "other"}) == 1);
    CHECK(printed("BEGIN_OPERATION: -33 INVALID_KEY_BLOB"));
    CHECK(run({"unseal", path("k.blob"), path("s2.sealed")}) == 1);
    CHECK(printed("BEGIN_OPERATION: -33 INVALID_KEY_BLOB"));

    std::string bad = path("bad.sealed");
    {
        FILE *f = fopen(path("s2.sealed").c_str(), "rb");
        std::string d(file_size(path("s2.sealed")), 0);
        CHECK(fread(d.data(), 1, d.size(), f) == d.size());
        fclose(f);
        d[20] ^= 1;
        write_file(bad, d);
    }
    CHECK(run({"unseal", path("k.blob"), bad, "test"}) == 1);
    CHECK(printed("FINISH_OPERATION: -30 VERIFICATION_FAILED"));
    CHECK(!printed("sha256"));

    CHECK(run({"end-early-boot"}) == 0);
    CHECK(run({"unseal", path("k.blob"), path("s2.sealed"), "test"}) == 1);
    CHECK(printed("BEGIN_OPERATION: -73 EARLY_BOOT_ENDED"));
    CHECK(run({"generate", path("late.blob")}) == 1);
    CHECK(printed("GENERATE_KEY: -73 EARLY_BOOT_ENDED"));
    CHECK(!exists(path("late.blob")));

    /* The patch level rules of P5, one "boot" each. */
    reset_ta();
    CHECK(run({"configure", "170000", "202611"}) == 0);
    CHECK(run({"unseal", path("k.blob"), path("s2.sealed"), "test"}) == 1);
    CHECK(printed("BEGIN_OPERATION: -62 KEY_REQUIRES_UPGRADE"));
    reset_ta();
    CHECK(run({"configure", "170000", "202609"}) == 0);
    CHECK(run({"unseal", path("k.blob"), path("s2.sealed"), "test"}) == 1);
    CHECK(printed("BEGIN_OPERATION: -33 INVALID_KEY_BLOB"));
}

static void test_refusals()
{
    reset_ta();
    CHECK(run({"configure", "170000", "202610"}) == 0);
    g_ta.blob_format = 4;
    CHECK(run({"generate", path("sd4.blob")}) == 1);
    CHECK(printed("format 4"));
    CHECK(!exists(path("sd4.blob")));
    g_ta.blob_format = 2;
    CHECK(run({"generate", path("sd2.blob")}) == 1);
    CHECK(!exists(path("sd2.blob")));
}

/* A reply bigger than one 4032 byte chunk: km-seal must put the chunks back together. */
static void test_chunked_reply()
{
    reset_ta();
    CHECK(run({"configure", "170000", "202610"}) == 0);
    g_ta.blob_pad = 9000;
    CHECK(run({"generate", path("big.blob"), "test"}) == 0);
    CHECK(file_size(path("big.blob")) == 1 + 32 + 8 + 1 + 4 + 9000);
    CHECK(printed("blob: 9046 bytes, format 3"));
}

/* The serialisations differ by version: what the fake parses at 4 must not parse at 3. */
static void test_versions_matter()
{
    GenerateKeyRequest v4(4), v3(3);

    v4.key_description.push_back(TAG_ALGORITHM, KM_ALGORITHM_AES);
    std::vector<uint8_t> b(v4.SerializedSize());
    v4.Serialize(b.data(), b.data() + b.size());
    const uint8_t *p = b.data();
    CHECK(v3.Deserialize(&p, b.data() + b.size()));
    CHECK(p != b.data() + b.size());
}

int main()
{
    char tmpl[] = "/tmp/km-seal-test.XXXXXX";

    CHECK(hal_header_checked == 1);
    if (!mkdtemp(tmpl)) {
        perror("mkdtemp");
        return 1;
    }
    g_tmp = tmpl;
    srand(1);

    test_wire_bytes();
    test_rot_unset();
    test_not_configured();
    test_seal_unseal();
    test_refusals();
    test_chunked_reply();
    test_versions_matter();

    if (system(("rm -rf " + g_tmp).c_str()) != 0)
        g_failures++;
    printf("%s: %d failure(s)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
