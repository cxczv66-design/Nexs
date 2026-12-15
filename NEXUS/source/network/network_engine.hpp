#pragma once

#include "../core/nexus_types.hpp"

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <sys/mutex.h>
#include <sys/thread.h>
#else
#include <mutex>
#include <thread>
#endif

namespace nexus {

class ErrorLog;

enum class NetworkStatus : u8 {
    NotInitialized = 0,
    Initializing = 1,
    Offline = 2,
    Ready = 3,
    Error = 4
};

struct NetworkConfig {
    u32 connectTimeoutMs{5000};
    u32 transferTimeoutMs{15000};
    std::size_t maxResponseBytes{512u * 1024u};
    bool requireTlsVerification{true};
    std::string caCertPath;
};

struct ParsedUrl {
    std::string scheme;
    std::string host;
    u16 port{80};
    std::string path{"/"};
    bool isHttps{false};
};

struct HttpRequest {
    u32 requestId{0};
    std::string url;
    std::size_t maxResponseBytes{0};
    u32 connectTimeoutMs{0};
    u32 transferTimeoutMs{0};
    u64 rangeStartBytes{0};
    bool hasRangeStart{false};
    std::string userAgent{"NEXUS-PS3/0.3.0"};
};

struct HttpResponse {
    u32 requestId{0};
    i32 statusCode{0};
    std::string body;
    u64 contentLength{0};
    bool hasContentLength{false};
    bool acceptRangesBytes{false};
    u64 contentRangeStart{0};
    u64 contentRangeTotal{0};
    bool hasContentRange{false};
    ErrorCode error{ErrorCode::Ok};
    std::string errorDetail;
    bool cancelled{false};
    bool timedOut{false};

    bool ok() const noexcept {
        return error == ErrorCode::Ok &&
               !cancelled &&
               !timedOut &&
               statusCode >= 200 &&
               statusCode < 300;
    }
};

class INetworkTransport {
public:
    virtual ~INetworkTransport() noexcept = default;
    virtual bool isLinkReady() const noexcept = 0;
    virtual bool supportsHttps() const noexcept = 0;
    virtual HttpResponse executeGet(const ParsedUrl& parsed,
                                    const HttpRequest& req,
                                    const NetworkConfig& cfg,
                                    const std::atomic<bool>* cancelFlag) noexcept = 0;
};

struct MockRouteResponse {
    std::string urlMatch;
    i32 statusCode{200};
    std::string body;
    bool acceptRangesBytes{false};
    bool hasContentRange{false};
    u64 contentRangeStart{0};
    u64 contentRangeTotal{0};
    ErrorCode forceError{ErrorCode::Ok};
    std::string errorDetail;
    u32 simulatedDelayMs{0};
    bool simulateTimeout{false};
};

// Deterministic host-test transport for unit tests (never used on retail PS3 unless explicitly injected in tests).
class MockNetworkTransport final : public INetworkTransport {
public:
    MockNetworkTransport() noexcept = default;

    void setLinkReady(bool ready) noexcept { m_linkReady = ready; }
    void setHttpsSupported(bool supported) noexcept { m_httpsSupported = supported; }
    void addRoute(const MockRouteResponse& route);
    void clearRoutes() noexcept { m_routes.clear(); }

    u32 requestCount() const noexcept { return m_requestCount.load(); }
    std::string lastRequestedUrl() const;

    bool isLinkReady() const noexcept override { return m_linkReady; }
    bool supportsHttps() const noexcept override { return m_httpsSupported; }
    HttpResponse executeGet(const ParsedUrl& parsed,
                            const HttpRequest& req,
                            const NetworkConfig& cfg,
                            const std::atomic<bool>* cancelFlag) noexcept override;

private:
    bool m_linkReady{true};
    bool m_httpsSupported{true};
    std::vector<MockRouteResponse> m_routes;
    std::atomic<u32> m_requestCount{0};
    std::string m_lastUrl;
};

class NetworkEngine {
public:
    static constexpr std::size_t kAbsoluteMaxResponseBytes = 8u * 1024u * 1024u;

    NetworkEngine() noexcept = default;
    ~NetworkEngine() noexcept;

    NetworkEngine(const NetworkEngine&) = delete;
    NetworkEngine& operator=(const NetworkEngine&) = delete;

    Result init(const NetworkConfig& cfg = NetworkConfig{},
                ErrorLog* log = nullptr,
                INetworkTransport* customTransport = nullptr) noexcept;
    void shutdown() noexcept;

    NetworkStatus refreshConnectionState(ErrorLog* log = nullptr) noexcept;

    NetworkStatus status() const noexcept { return m_status.load(); }
    bool isOnline() const noexcept { return m_status.load() == NetworkStatus::Ready; }
    bool isInitialized() const noexcept { return m_initialized; }
    bool supportsHttps() const noexcept;
    const char* statusLocKey() const noexcept;

    const NetworkConfig& config() const noexcept { return m_config; }
    void setConfig(const NetworkConfig& cfg) noexcept { m_config = cfg; }

    HttpResponse getBlocking(const HttpRequest& req, ErrorLog* log = nullptr) noexcept;

    // Non-blocking worker queue (safe to call from render/main thread)
    bool submitAsyncGet(const HttpRequest& req, u32& outRequestId, ErrorLog* log = nullptr) noexcept;
    bool hasPendingAsync() const noexcept { return m_pendingAsync.load(); }
    bool pollAsyncResult(HttpResponse& outResponse) noexcept;
    void cancelActiveRequest() noexcept;

    static bool parseHttpUrl(const std::string& url, ParsedUrl& out) noexcept;
    static bool parseContentRangeHeader(const std::string& value,
                                        u64& outStart,
                                        u64& outEnd,
                                        u64& outTotal) noexcept;
    static bool parseHttpResponseHeader(const std::string& headerBlock,
                                        HttpResponse& out) noexcept;

private:
    bool startWorker() noexcept;
    void stopWorker() noexcept;
    void workerLoop() noexcept;
    void lockState() const noexcept;
    void unlockState() const noexcept;

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    static void ps3WorkerEntry(void* arg);
#endif

    NetworkConfig m_config{};
    std::atomic<NetworkStatus> m_status{NetworkStatus::NotInitialized};
    bool m_initialized{false};
    bool m_ownsPs3Net{false};
    bool m_ownsCurlGlobal{false};

    INetworkTransport* m_transport{nullptr};
    bool m_ownsTransport{false};

    std::atomic<u32> m_nextRequestId{1};
    std::atomic<bool> m_cancelRequested{false};
    std::atomic<bool> m_pendingAsync{false};
    std::atomic<bool> m_workerStopRequested{false};
    bool m_workerActive{false};
    bool m_hasQueuedReq{false};
    HttpRequest m_queuedReq{};
    bool m_hasCompletedResp{false};
    HttpResponse m_completedResp{};

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    mutable sys_mutex_t m_mutex{0};
    bool m_mutexCreated{false};
    sys_ppu_thread_t m_workerThread{0};
#else
    mutable std::mutex m_mutex;
    std::thread m_workerThread;
#endif
};

} // namespace nexus
