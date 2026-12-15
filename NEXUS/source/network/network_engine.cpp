#include "network_engine.hpp"
#include "../core/nexus_error.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <arpa/inet.h>
#include <net/net.h>
#include <net/netctl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#if defined(NEXUS_HAS_CURL)
#include <curl/curl.h>
#endif
#endif

namespace nexus {

namespace {

std::string toLowerAscii(const std::string& in) {
    std::string out = in;
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return out;
}

std::string trimAscii(const std::string& s) {
    std::size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) {
        ++b;
    }
    std::size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) {
        --e;
    }
    return s.substr(b, e - b);
}

bool parseStrictDecimalU64(const std::string& s, u64& out) noexcept {
    if (s.empty()) return false;
    u64 acc = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        const u64 d = static_cast<u64>(c - '0');
        if (acc > (UINT64_MAX - d) / 10u) return false;
        acc = acc * 10u + d;
    }
    out = acc;
    return true;
}

void sleepBriefMs(u32 ms) noexcept {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    usleep(ms * 1000u);
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

std::size_t effectiveMaxBytes(const HttpRequest& req, const NetworkConfig& cfg) noexcept {
    std::size_t limit = req.maxResponseBytes > 0 ? req.maxResponseBytes : cfg.maxResponseBytes;
    if (limit == 0) limit = 512u * 1024u;
    if (limit > NetworkEngine::kAbsoluteMaxResponseBytes) {
        limit = NetworkEngine::kAbsoluteMaxResponseBytes;
    }
    return limit;
}

class HostOfflineTransport final : public INetworkTransport {
public:
    bool isLinkReady() const noexcept override { return false; }
    bool supportsHttps() const noexcept override { return false; }
    HttpResponse executeGet(const ParsedUrl& parsed,
                            const HttpRequest& req,
                            const NetworkConfig& cfg,
                            const std::atomic<bool>* cancelFlag) noexcept override {
        (void)parsed;
        (void)cfg;
        HttpResponse resp;
        resp.requestId = req.requestId;
        if (cancelFlag && cancelFlag->load()) {
            resp.cancelled = true;
            resp.error = ErrorCode::NetworkCancelled;
            resp.errorDetail = "Cancelled";
            return resp;
        }
        resp.error = ErrorCode::NetworkOffline;
        resp.errorDetail = "Host simulation offline (no mock transport injected)";
        return resp;
    }
};

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))

bool queryPs3NetCtlIpObtained() noexcept {
    int state = 0;
    if (netCtlGetState(&state) < 0) {
        return false;
    }
    return state == NET_CTL_STATE_IPObtained;
}

#if defined(NEXUS_HAS_CURL)
struct CurlWriteContext {
    std::string* body{nullptr};
    std::size_t maxBytes{0};
    bool overflow{false};
    HttpResponse* resp{nullptr};
};

std::size_t curlWriteCallback(char* ptr, std::size_t size, std::size_t nmemb, void* userdata) noexcept {
    auto* ctx = static_cast<CurlWriteContext*>(userdata);
    if (!ctx || !ctx->body) return 0;
    if (nmemb != 0 && size > (SIZE_MAX / nmemb)) {
        ctx->overflow = true;
        return 0;
    }
    const std::size_t chunk = size * nmemb;
    if (ctx->body->size() + chunk > ctx->maxBytes) {
        ctx->overflow = true;
        return 0;
    }
    ctx->body->append(ptr, chunk);
    return chunk;
}

std::size_t curlHeaderCallback(char* buffer, std::size_t size, std::size_t nitems, void* userdata) noexcept {
    auto* ctx = static_cast<CurlWriteContext*>(userdata);
    if (!ctx || !ctx->resp) return 0;
    const std::size_t len = size * nitems;
    const std::string line(buffer, len);
    NetworkEngine::parseHttpResponseHeader(line, *ctx->resp);
    return len;
}

int curlProgressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                         curl_off_t ultotal, curl_off_t ulnow) noexcept {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    const auto* cancelFlag = static_cast<const std::atomic<bool>*>(clientp);
    if (cancelFlag && cancelFlag->load()) {
        return 1; // abort transfer
    }
    return 0;
}

class Ps3CurlTransport final : public INetworkTransport {
public:
    bool isLinkReady() const noexcept override {
        return queryPs3NetCtlIpObtained();
    }

    bool supportsHttps() const noexcept override {
        return true;
    }

    HttpResponse executeGet(const ParsedUrl& parsed,
                            const HttpRequest& req,
                            const NetworkConfig& cfg,
                            const std::atomic<bool>* cancelFlag) noexcept override {
        HttpResponse resp;
        resp.requestId = req.requestId;

        if (!isLinkReady()) {
            resp.error = ErrorCode::NetworkOffline;
            resp.errorDetail = "PS3 netCtl reports no IP obtained";
            return resp;
        }
        if (parsed.isHttps && !cfg.requireTlsVerification) {
            resp.error = ErrorCode::TlsVerificationFailed;
            resp.errorDetail = "TLS verification cannot be disabled";
            return resp;
        }
        if (cancelFlag && cancelFlag->load()) {
            resp.cancelled = true;
            resp.error = ErrorCode::NetworkCancelled;
            resp.errorDetail = "Request cancelled";
            return resp;
        }

        CURL* curl = curl_easy_init();
        if (!curl) {
            resp.error = ErrorCode::OutOfMemory;
            resp.errorDetail = "curl_easy_init failed";
            return resp;
        }

        const std::size_t maxBytes = effectiveMaxBytes(req, cfg);
        const u32 connTimeout = req.connectTimeoutMs > 0 ? req.connectTimeoutMs : cfg.connectTimeoutMs;
        const u32 xferTimeout = req.transferTimeoutMs > 0 ? req.transferTimeoutMs : cfg.transferTimeoutMs;

        CurlWriteContext writeCtx;
        writeCtx.body = &resp.body;
        writeCtx.maxBytes = maxBytes;
        writeCtx.resp = &resp;

        curl_easy_setopt(curl, CURLOPT_URL, req.url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, req.userAgent.c_str());
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(connTimeout));
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(xferTimeout));
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        // Never disable TLS verification
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
        if (!cfg.caCertPath.empty()) {
            curl_easy_setopt(curl, CURLOPT_CAINFO, cfg.caCertPath.c_str());
        }
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &writeCtx);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, curlHeaderCallback);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &writeCtx);
        if (cancelFlag) {
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, curlProgressCallback);
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool>*>(cancelFlag));
        }

        char rangeHeader[64];
        if (req.hasRangeStart && req.rangeStartBytes > 0) {
            std::snprintf(rangeHeader, sizeof(rangeHeader), "%llu-",
                          static_cast<unsigned long long>(req.rangeStartBytes));
            curl_easy_setopt(curl, CURLOPT_RANGE, rangeHeader);
        }

        const CURLcode rc = curl_easy_perform(curl);
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        resp.statusCode = static_cast<i32>(httpCode);
        curl_easy_cleanup(curl);

        if (writeCtx.overflow) {
            resp.body.clear();
            resp.error = ErrorCode::IoTooLarge;
            resp.errorDetail = "Response exceeded size limit";
            return resp;
        }
        if (rc == CURLE_ABORTED_BY_CALLBACK) {
            resp.cancelled = true;
            resp.error = ErrorCode::NetworkCancelled;
            resp.errorDetail = "Transfer cancelled";
            return resp;
        }
        if (rc == CURLE_OPERATION_TIMEDOUT) {
            resp.timedOut = true;
            resp.error = ErrorCode::NetworkTimeout;
            resp.errorDetail = "Transfer timed out";
            return resp;
        }
        if (rc == CURLE_COULDNT_RESOLVE_HOST) {
            resp.error = ErrorCode::DnsFailed;
            resp.errorDetail = curl_easy_strerror(rc);
            return resp;
        }
        if (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT ||
            rc == CURLE_SSL_CONNECT_ERROR || rc == CURLE_SSL_CERTPROBLEM) {
            resp.error = ErrorCode::TlsVerificationFailed;
            resp.errorDetail = curl_easy_strerror(rc);
            return resp;
        }
        if (rc != CURLE_OK) {
            resp.error = ErrorCode::HttpError;
            resp.errorDetail = curl_easy_strerror(rc);
            return resp;
        }
        if (resp.statusCode < 200 || resp.statusCode >= 300) {
            resp.error = ErrorCode::HttpError;
            resp.errorDetail = "HTTP error status";
            return resp;
        }
        resp.error = ErrorCode::Ok;
        return resp;
    }
};
#else
// Raw PSL1GHT socket transport: HTTP only. Strictly rejects HTTPS rather than spoofing/bypassing TLS.
class Ps3HttpSocketTransport final : public INetworkTransport {
public:
    bool isLinkReady() const noexcept override {
        return queryPs3NetCtlIpObtained();
    }

    bool supportsHttps() const noexcept override {
        return false;
    }

    HttpResponse executeGet(const ParsedUrl& parsed,
                            const HttpRequest& req,
                            const NetworkConfig& cfg,
                            const std::atomic<bool>* cancelFlag) noexcept override {
        HttpResponse resp;
        resp.requestId = req.requestId;

        if (parsed.isHttps) {
            resp.error = ErrorCode::TlsVerificationFailed;
            resp.errorDetail = "HTTPS unavailable without libcurl/mbedTLS portlib; unverified TLS refused";
            return resp;
        }
        if (!isLinkReady()) {
            resp.error = ErrorCode::NetworkOffline;
            resp.errorDetail = "PS3 netCtl reports no IP obtained";
            return resp;
        }
        if (cancelFlag && cancelFlag->load()) {
            resp.cancelled = true;
            resp.error = ErrorCode::NetworkCancelled;
            resp.errorDetail = "Request cancelled";
            return resp;
        }

        struct hostent* he = gethostbyname(parsed.host.c_str());
        if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
            resp.error = ErrorCode::DnsFailed;
            resp.errorDetail = "DNS resolution failed";
            return resp;
        }

        int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock < 0) {
            resp.error = ErrorCode::NetworkInitFailed;
            resp.errorDetail = "socket() failed";
            return resp;
        }

        const u32 timeoutMs = req.transferTimeoutMs > 0 ? req.transferTimeoutMs : cfg.transferTimeoutMs;
        struct timeval tv{};
        tv.tv_sec = static_cast<long>(timeoutMs / 1000u);
        tv.tv_usec = static_cast<long>((timeoutMs % 1000u) * 1000u);
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(parsed.port);
        std::memcpy(&addr.sin_addr.s_addr, he->h_addr_list[0], sizeof(addr.sin_addr.s_addr));

        if (connect(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
            close(sock);
            resp.error = ErrorCode::NetworkTimeout;
            resp.errorDetail = "connect() failed or timed out";
            return resp;
        }

        std::string httpReq = "GET " + parsed.path + " HTTP/1.1\r\nHost: " + parsed.host;
        if (parsed.port != 80) {
            char portBuf[16];
            std::snprintf(portBuf, sizeof(portBuf), ":%u", parsed.port);
            httpReq += portBuf;
        }
        httpReq += "\r\nUser-Agent: " + req.userAgent + "\r\nConnection: close\r\n";
        if (req.hasRangeStart && req.rangeStartBytes > 0) {
            char rangeBuf[64];
            std::snprintf(rangeBuf, sizeof(rangeBuf), "Range: bytes=%llu-\r\n",
                          static_cast<unsigned long long>(req.rangeStartBytes));
            httpReq += rangeBuf;
        }
        httpReq += "\r\n";

        std::size_t sentTotal = 0;
        while (sentTotal < httpReq.size()) {
            if (cancelFlag && cancelFlag->load()) {
                close(sock);
                resp.cancelled = true;
                resp.error = ErrorCode::NetworkCancelled;
                return resp;
            }
            const ssize_t s = send(sock, httpReq.data() + sentTotal, httpReq.size() - sentTotal, 0);
            if (s <= 0) {
                close(sock);
                resp.error = ErrorCode::HttpError;
                resp.errorDetail = "send() failed";
                return resp;
            }
            sentTotal += static_cast<std::size_t>(s);
        }

        const std::size_t maxBytes = effectiveMaxBytes(req, cfg);
        std::string raw;
        char buf[4096];
        bool headerParsed = false;
        std::size_t headerEndPos = 0;

        while (true) {
            if (cancelFlag && cancelFlag->load()) {
                close(sock);
                resp.body.clear();
                resp.cancelled = true;
                resp.error = ErrorCode::NetworkCancelled;
                return resp;
            }
            const ssize_t r = recv(sock, buf, sizeof(buf), 0);
            if (r == 0) break;
            if (r < 0) {
                close(sock);
                resp.body.clear();
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT) {
                    resp.timedOut = true;
                    resp.error = ErrorCode::NetworkTimeout;
                    resp.errorDetail = "Socket recv timed out";
                } else {
                    resp.error = ErrorCode::HttpError;
                    resp.errorDetail = "Socket recv error";
                }
                return resp;
            }
            if (!headerParsed) {
                if (raw.size() + static_cast<std::size_t>(r) > 64u * 1024u + maxBytes) {
                    close(sock);
                    resp.error = ErrorCode::IoTooLarge;
                    resp.errorDetail = "Response exceeded limit";
                    return resp;
                }
                raw.append(buf, static_cast<std::size_t>(r));
                const std::size_t hdrEnd = raw.find("\r\n\r\n");
                if (hdrEnd != std::string::npos) {
                    headerParsed = true;
                    headerEndPos = hdrEnd + 4;
                    const std::string headerBlock = raw.substr(0, headerEndPos);
                    if (!NetworkEngine::parseHttpResponseHeader(headerBlock, resp)) {
                        close(sock);
                        resp.error = ErrorCode::ParseError;
                        resp.errorDetail = "Invalid HTTP response headers";
                        return resp;
                    }
                    const std::size_t bodyChunk = raw.size() - headerEndPos;
                    if (bodyChunk > maxBytes) {
                        close(sock);
                        resp.error = ErrorCode::IoTooLarge;
                        resp.errorDetail = "Response exceeded size limit";
                        return resp;
                    }
                    resp.body.append(raw.data() + headerEndPos, bodyChunk);
                    raw.clear();
                }
            } else {
                if (resp.body.size() + static_cast<std::size_t>(r) > maxBytes) {
                    close(sock);
                    resp.body.clear();
                    resp.error = ErrorCode::IoTooLarge;
                    resp.errorDetail = "Response exceeded size limit";
                    return resp;
                }
                resp.body.append(buf, static_cast<std::size_t>(r));
            }
        }
        close(sock);

        if (!headerParsed) {
            resp.error = ErrorCode::ParseError;
            resp.errorDetail = "Incomplete HTTP response";
            return resp;
        }
        if (resp.statusCode < 200 || resp.statusCode >= 300) {
            resp.error = ErrorCode::HttpError;
            resp.errorDetail = "HTTP error status";
            return resp;
        }
        resp.error = ErrorCode::Ok;
        return resp;
    }
};
#endif

#endif // PS3

} // namespace

void MockNetworkTransport::addRoute(const MockRouteResponse& route) {
    m_routes.push_back(route);
}

std::string MockNetworkTransport::lastRequestedUrl() const {
    return m_lastUrl;
}

HttpResponse MockNetworkTransport::executeGet(const ParsedUrl& parsed,
                                              const HttpRequest& req,
                                              const NetworkConfig& cfg,
                                              const std::atomic<bool>* cancelFlag) noexcept {
    HttpResponse resp;
    resp.requestId = req.requestId;
    m_requestCount.fetch_add(1);
    m_lastUrl = req.url;

    if (!m_linkReady) {
        resp.error = ErrorCode::NetworkOffline;
        resp.errorDetail = "Network offline";
        return resp;
    }
    if (parsed.isHttps && (!m_httpsSupported || !cfg.requireTlsVerification)) {
        resp.error = ErrorCode::TlsVerificationFailed;
        resp.errorDetail = "HTTPS TLS verification unavailable or disabled";
        return resp;
    }

    const MockRouteResponse* matched = nullptr;
    for (const auto& r : m_routes) {
        if (r.urlMatch == req.url || (!r.urlMatch.empty() && req.url.find(r.urlMatch) == 0)) {
            matched = &r;
            break;
        }
    }

    if (!matched) {
        resp.statusCode = 404;
        resp.error = ErrorCode::HttpError;
        resp.errorDetail = "Mock route not found (404)";
        return resp;
    }

    if (matched->simulatedDelayMs > 0) {
        u32 remaining = matched->simulatedDelayMs;
        while (remaining > 0) {
            if (cancelFlag && cancelFlag->load()) {
                resp.cancelled = true;
                resp.error = ErrorCode::NetworkCancelled;
                resp.errorDetail = "Cancelled during transfer";
                return resp;
            }
            const u32 step = remaining > 5 ? 5 : remaining;
            sleepBriefMs(step);
            remaining -= step;
        }
    }

    if (cancelFlag && cancelFlag->load()) {
        resp.cancelled = true;
        resp.error = ErrorCode::NetworkCancelled;
        resp.errorDetail = "Cancelled";
        return resp;
    }

    if (matched->simulateTimeout) {
        resp.timedOut = true;
        resp.error = ErrorCode::NetworkTimeout;
        resp.errorDetail = "Simulated timeout";
        return resp;
    }

    if (matched->forceError != ErrorCode::Ok) {
        resp.error = matched->forceError;
        resp.errorDetail = matched->errorDetail;
        return resp;
    }

    const std::size_t maxBytes = effectiveMaxBytes(req, cfg);
    std::string slice = matched->body;
    i32 code = matched->statusCode;
    bool hasRange = matched->hasContentRange;
    u64 rangeStart = matched->contentRangeStart;
    u64 rangeTotal = matched->contentRangeTotal;

    if (req.hasRangeStart && req.rangeStartBytes > 0 && matched->acceptRangesBytes) {
        if (req.rangeStartBytes < matched->body.size()) {
            slice = matched->body.substr(static_cast<std::size_t>(req.rangeStartBytes));
            code = 206;
            hasRange = true;
            rangeStart = req.rangeStartBytes;
            rangeTotal = matched->body.size();
        } else {
            resp.statusCode = 416;
            resp.error = ErrorCode::HttpError;
            resp.errorDetail = "Range not satisfiable";
            return resp;
        }
    }

    if (slice.size() > maxBytes) {
        resp.error = ErrorCode::IoTooLarge;
        resp.errorDetail = "Response exceeded configured maxResponseBytes";
        return resp;
    }

    resp.statusCode = code;
    resp.acceptRangesBytes = matched->acceptRangesBytes;
    resp.hasContentRange = hasRange;
    resp.contentRangeStart = rangeStart;
    resp.contentRangeTotal = rangeTotal;
    resp.hasContentLength = true;
    resp.contentLength = slice.size();
    resp.body = slice;

    if (resp.statusCode < 200 || resp.statusCode >= 300) {
        resp.error = ErrorCode::HttpError;
        resp.errorDetail = "HTTP non-2xx status";
    } else {
        resp.error = ErrorCode::Ok;
    }
    return resp;
}

NetworkEngine::~NetworkEngine() noexcept {
    shutdown();
}

void NetworkEngine::lockState() const noexcept {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    if (m_mutexCreated) {
        sysMutexLock(m_mutex, 0);
    }
#else
    m_mutex.lock();
#endif
}

void NetworkEngine::unlockState() const noexcept {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    if (m_mutexCreated) {
        sysMutexUnlock(m_mutex);
    }
#else
    m_mutex.unlock();
#endif
}

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
void NetworkEngine::ps3WorkerEntry(void* arg) {
    auto* self = static_cast<NetworkEngine*>(arg);
    if (self) {
        self->workerLoop();
    }
    sysThreadExit(0);
}
#endif

bool NetworkEngine::startWorker() noexcept {
    if (m_workerActive) return true;
    m_workerStopRequested.store(false);

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    sys_mutex_attr_t attr{};
    sysMutexAttrInitialize(attr);
    if (sysMutexCreate(&m_mutex, &attr) != 0) {
        m_mutexCreated = false;
        return false;
    }
    m_mutexCreated = true;

    char threadName[] = "nexus_net";
    const s32 rc = sysThreadCreate(&m_workerThread, ps3WorkerEntry, this,
                                   1200, 0x10000, THREAD_JOINABLE, threadName);
    if (rc != 0) {
        sysMutexDestroy(m_mutex);
        m_mutexCreated = false;
        return false;
    }
    m_workerActive = true;
    return true;
#else
    m_workerActive = true;
    m_workerThread = std::thread([this]() { this->workerLoop(); });
    return true;
#endif
}

void NetworkEngine::stopWorker() noexcept {
    if (!m_workerActive) return;

    m_cancelRequested.store(true);
    m_workerStopRequested.store(true);

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    u64 retval = 0;
    sysThreadJoin(m_workerThread, &retval);
    if (m_mutexCreated) {
        sysMutexDestroy(m_mutex);
        m_mutexCreated = false;
    }
#else
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
#endif

    m_workerActive = false;
    m_pendingAsync.store(false);
    m_hasQueuedReq = false;
    m_hasCompletedResp = false;
}

void NetworkEngine::workerLoop() noexcept {
    while (!m_workerStopRequested.load()) {
        HttpRequest req;
        bool haveReq = false;

        lockState();
        if (m_hasQueuedReq) {
            req = m_queuedReq;
            m_hasQueuedReq = false;
            haveReq = true;
        }
        unlockState();

        if (!haveReq) {
            sleepBriefMs(10);
            continue;
        }

        const HttpResponse resp = getBlocking(req, nullptr);

        lockState();
        m_completedResp = resp;
        m_hasCompletedResp = true;
        m_pendingAsync.store(false);
        unlockState();
    }
}

Result NetworkEngine::init(const NetworkConfig& cfg,
                           ErrorLog* log,
                           INetworkTransport* customTransport) noexcept {
    if (m_initialized) {
        return Result::fail(ErrorCode::AlreadyInitialized);
    }

    m_config = cfg;
    m_status.store(NetworkStatus::Initializing);
    m_cancelRequested.store(false);

    if (customTransport) {
        m_transport = customTransport;
        m_ownsTransport = false;
    } else {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
        if (netInitialize() < 0) {
            m_status.store(NetworkStatus::Error);
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::NetworkInitFailed,
                          "network", "netInitialize() failed.");
            }
            return Result::fail(ErrorCode::NetworkInitFailed);
        }
        if (netCtlInit() < 0) {
            netDeinitialize();
            m_status.store(NetworkStatus::Error);
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::NetworkInitFailed,
                          "network", "netCtlInit() failed.");
            }
            return Result::fail(ErrorCode::NetworkInitFailed);
        }
        m_ownsPs3Net = true;

#if defined(NEXUS_HAS_CURL)
        if (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) {
            m_ownsCurlGlobal = true;
            m_transport = new (std::nothrow) Ps3CurlTransport();
        } else {
            m_transport = nullptr;
        }
#else
        m_transport = new (std::nothrow) Ps3HttpSocketTransport();
#endif
        m_ownsTransport = true;
#else
        m_transport = new (std::nothrow) HostOfflineTransport();
        m_ownsTransport = true;
#endif
    }

    if (!m_transport) {
        if (m_ownsCurlGlobal) {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__)) && defined(NEXUS_HAS_CURL)
            curl_global_cleanup();
#endif
            m_ownsCurlGlobal = false;
        }
        if (m_ownsPs3Net) {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
            netCtlTerm();
            netDeinitialize();
#endif
            m_ownsPs3Net = false;
        }
        m_status.store(NetworkStatus::Error);
        return Result::fail(ErrorCode::OutOfMemory);
    }

    if (!startWorker()) {
        if (m_ownsTransport) {
            delete m_transport;
        }
        m_transport = nullptr;
        m_ownsTransport = false;
        if (m_ownsCurlGlobal) {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__)) && defined(NEXUS_HAS_CURL)
            curl_global_cleanup();
#endif
            m_ownsCurlGlobal = false;
        }
        if (m_ownsPs3Net) {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
            netCtlTerm();
            netDeinitialize();
#endif
            m_ownsPs3Net = false;
        }
        m_status.store(NetworkStatus::Error);
        return Result::fail(ErrorCode::NetworkInitFailed);
    }

    m_initialized = true;
    refreshConnectionState(log);
    return Result::success();
}

void NetworkEngine::shutdown() noexcept {
    if (!m_initialized) return;

    stopWorker();

    if (m_ownsTransport && m_transport) {
        delete m_transport;
    }
    m_transport = nullptr;
    m_ownsTransport = false;

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#if defined(NEXUS_HAS_CURL)
    if (m_ownsCurlGlobal) {
        curl_global_cleanup();
        m_ownsCurlGlobal = false;
    }
#endif
    if (m_ownsPs3Net) {
        netCtlTerm();
        netDeinitialize();
        m_ownsPs3Net = false;
    }
#endif

    m_initialized = false;
    m_status.store(NetworkStatus::NotInitialized);
}

NetworkStatus NetworkEngine::refreshConnectionState(ErrorLog* log) noexcept {
    if (!m_initialized || !m_transport) {
        m_status.store(NetworkStatus::NotInitialized);
        return NetworkStatus::NotInitialized;
    }
    const bool ready = m_transport->isLinkReady();
    const NetworkStatus next = ready ? NetworkStatus::Ready : NetworkStatus::Offline;
    m_status.store(next);
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "network",
                  ready ? "Network interface ready." : "Network interface offline.");
    }
    return next;
}

bool NetworkEngine::supportsHttps() const noexcept {
    return m_transport ? m_transport->supportsHttps() : false;
}

const char* NetworkEngine::statusLocKey() const noexcept {
    switch (m_status.load()) {
        case NetworkStatus::Ready:          return "network.ready";
        case NetworkStatus::Offline:        return "network.offline";
        case NetworkStatus::Initializing:   return "network.initializing";
        case NetworkStatus::Error:          return "network.error";
        case NetworkStatus::NotInitialized:
        default:                            return "network.not_init";
    }
}

bool NetworkEngine::parseHttpUrl(const std::string& url, ParsedUrl& out) noexcept {
    out = ParsedUrl{};
    if (url.empty() || url.size() > 1024) return false;

    for (unsigned char uc : url) {
        if (uc < 0x20u || uc == 0x7Fu || uc == ' ') {
            return false;
        }
    }

    const std::size_t schemeSep = url.find("://");
    if (schemeSep == std::string::npos) return false;

    const std::string scheme = toLowerAscii(url.substr(0, schemeSep));
    if (scheme != "http" && scheme != "https") {
        return false;
    }

    const std::size_t authStart = schemeSep + 3;
    if (authStart >= url.size()) return false;

    const std::size_t pathStart = url.find('/', authStart);
    const std::string authority = (pathStart == std::string::npos)
                                    ? url.substr(authStart)
                                    : url.substr(authStart, pathStart - authStart);
    if (authority.empty() || authority.find('@') != std::string::npos) {
        return false; // Reject userinfo / empty host
    }

    std::string host = authority;
    u16 port = (scheme == "https") ? 443u : 80u;

    const std::size_t colonPos = authority.find(':');
    if (colonPos != std::string::npos) {
        if (authority.find(':', colonPos + 1) != std::string::npos) {
            return false; // Ambiguous multiple colons
        }
        host = authority.substr(0, colonPos);
        const std::string portStr = authority.substr(colonPos + 1);
        u64 parsedPort = 0;
        if (!parseStrictDecimalU64(portStr, parsedPort) || parsedPort == 0 || parsedPort > 65535u) {
            return false;
        }
        port = static_cast<u16>(parsedPort);
    }

    if (host.empty() || host.find("..") != std::string::npos) {
        return false;
    }
    for (char c : host) {
        const bool okChar = (c >= 'a' && c <= 'z') ||
                            (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') ||
                            c == '.' || c == '-';
        if (!okChar) return false;
    }

    out.scheme = scheme;
    out.host = host;
    out.port = port;
    out.isHttps = (scheme == "https");
    out.path = (pathStart == std::string::npos) ? "/" : url.substr(pathStart);
    return true;
}

bool NetworkEngine::parseContentRangeHeader(const std::string& value,
                                            u64& outStart,
                                            u64& outEnd,
                                            u64& outTotal) noexcept {
    // Expected form: "bytes <start>-<end>/<total>" (or "bytes <start>-<end>/*")
    const std::string trimmed = toLowerAscii(trimAscii(value));
    const std::string prefix = "bytes ";
    if (trimmed.rfind(prefix, 0) != 0) return false;

    const std::string rest = trimAscii(trimmed.substr(prefix.size()));
    const std::size_t dashPos = rest.find('-');
    const std::size_t slashPos = rest.find('/');
    if (dashPos == std::string::npos || slashPos == std::string::npos || slashPos <= dashPos + 1) {
        return false;
    }

    const std::string startStr = rest.substr(0, dashPos);
    const std::string endStr = rest.substr(dashPos + 1, slashPos - dashPos - 1);
    const std::string totalStr = rest.substr(slashPos + 1);

    u64 sVal = 0;
    u64 eVal = 0;
    u64 tVal = 0;
    if (!parseStrictDecimalU64(startStr, sVal) || !parseStrictDecimalU64(endStr, eVal)) {
        return false;
    }
    if (eVal < sVal) return false;

    if (totalStr == "*") {
        tVal = 0;
    } else if (!parseStrictDecimalU64(totalStr, tVal)) {
        return false;
    }

    outStart = sVal;
    outEnd = eVal;
    outTotal = tVal;
    return true;
}

bool NetworkEngine::parseHttpResponseHeader(const std::string& headerBlock,
                                            HttpResponse& out) noexcept {
    std::size_t pos = 0;
    bool sawAnyLine = false;

    while (pos < headerBlock.size()) {
        std::size_t lineEnd = headerBlock.find('\n', pos);
        if (lineEnd == std::string::npos) {
            lineEnd = headerBlock.size();
        }
        std::string line = headerBlock.substr(pos, lineEnd - pos);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        pos = lineEnd + 1;

        line = trimAscii(line);
        if (line.empty()) continue;
        sawAnyLine = true;

        if (line.rfind("HTTP/", 0) == 0) {
            const std::size_t sp = line.find(' ');
            if (sp == std::string::npos) return false;
            std::string after = trimAscii(line.substr(sp + 1));
            const std::size_t sp2 = after.find(' ');
            const std::string codeStr = (sp2 == std::string::npos) ? after : after.substr(0, sp2);
            u64 code = 0;
            if (!parseStrictDecimalU64(codeStr, code) || code < 100 || code > 599) {
                return false;
            }
            out.statusCode = static_cast<i32>(code);
            continue;
        }

        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;

        const std::string key = toLowerAscii(trimAscii(line.substr(0, colon)));
        const std::string val = trimAscii(line.substr(colon + 1));

        if (key == "content-length") {
            u64 len = 0;
            if (parseStrictDecimalU64(val, len)) {
                out.hasContentLength = true;
                out.contentLength = len;
            }
        } else if (key == "accept-ranges") {
            if (toLowerAscii(val).find("bytes") != std::string::npos) {
                out.acceptRangesBytes = true;
            }
        } else if (key == "content-range") {
            u64 start = 0;
            u64 end = 0;
            u64 total = 0;
            if (parseContentRangeHeader(val, start, end, total)) {
                out.hasContentRange = true;
                out.contentRangeStart = start;
                out.contentRangeTotal = total;
            }
        }
    }

    return sawAnyLine;
}

HttpResponse NetworkEngine::getBlocking(const HttpRequest& req, ErrorLog* log) noexcept {
    HttpResponse resp;
    resp.requestId = req.requestId;

    if (!m_initialized || !m_transport) {
        resp.error = ErrorCode::NotInitialized;
        resp.errorDetail = "NetworkEngine not initialized";
        return resp;
    }

    ParsedUrl parsed;
    if (!parseHttpUrl(req.url, parsed)) {
        resp.error = ErrorCode::InvalidUrl;
        resp.errorDetail = "Invalid or unsupported HTTP/HTTPS URL";
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::InvalidUrl, "network", "Rejected invalid URL.");
        }
        return resp;
    }

    if (parsed.isHttps && !m_config.requireTlsVerification) {
        resp.error = ErrorCode::TlsVerificationFailed;
        resp.errorDetail = "TLS peer verification must remain enabled";
        return resp;
    }

    m_cancelRequested.store(false);
    resp = m_transport->executeGet(parsed, req, m_config, &m_cancelRequested);

    if (resp.error == ErrorCode::NetworkOffline) {
        m_status.store(NetworkStatus::Offline);
    } else if (resp.error == ErrorCode::Ok) {
        m_status.store(NetworkStatus::Ready);
    }

    if (!resp.ok() && log) {
        log->push(ErrorSeverity::Warning, resp.error, "network", resp.errorDetail.c_str());
    }
    return resp;
}

bool NetworkEngine::submitAsyncGet(const HttpRequest& req, u32& outRequestId, ErrorLog* log) noexcept {
    if (!m_initialized || !m_workerActive) {
        return false;
    }

    ParsedUrl parsed;
    if (!parseHttpUrl(req.url, parsed)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::InvalidUrl, "network", "Async request URL rejected.");
        }
        return false;
    }

    lockState();
    if (m_pendingAsync.load() || m_hasQueuedReq) {
        unlockState();
        return false;
    }
    HttpRequest copy = req;
    if (copy.requestId == 0) {
        copy.requestId = m_nextRequestId.fetch_add(1);
    }
    outRequestId = copy.requestId;
    m_cancelRequested.store(false);
    m_queuedReq = copy;
    m_hasQueuedReq = true;
    m_hasCompletedResp = false;
    m_pendingAsync.store(true);
    unlockState();
    return true;
}

bool NetworkEngine::pollAsyncResult(HttpResponse& outResponse) noexcept {
    if (!m_initialized) return false;
    lockState();
    if (!m_hasCompletedResp) {
        unlockState();
        return false;
    }
    outResponse = m_completedResp;
    m_hasCompletedResp = false;
    unlockState();
    return true;
}

void NetworkEngine::cancelActiveRequest() noexcept {
    m_cancelRequested.store(true);
}

} // namespace nexus
