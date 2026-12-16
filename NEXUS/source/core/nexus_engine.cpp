#include "nexus_engine.hpp"

#include <chrono>
#include <ctime>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <sysutil/sysutil.h>
#endif

namespace nexus {

namespace {

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
void sysutilEventCallback(u64 status, u64 param, void* userdata) {
    (void)param;
    auto* engine = static_cast<CoreEngine*>(userdata);
    if (!engine) return;
    if (status == SYSUTIL_EXIT_GAME) {
        engine->requestExit();
    }
}
#endif

} // namespace

CoreEngine::~CoreEngine() noexcept {
    shutdown();
}

Result CoreEngine::init(INetworkTransport* customNetworkTransport) noexcept {
    if (m_initialized) {
        return Result::fail(ErrorCode::AlreadyInitialized);
    }

    m_compat.probe(&m_errorLog);

    const Result storageRes = m_storage.init(kAppTitleId, &m_errorLog);
    if (!storageRes.ok()) {
        return storageRes;
    }

    const std::string cfgPath = m_storage.resolveAppPath("config/nexus.cfg");
    if (m_storage.fileExists(cfgPath.c_str())) {
        m_config.load(m_storage, cfgPath.c_str(), &m_errorLog);
    } else {
        const std::string defPath = m_storage.resolveAppPath("config/nexus.default.cfg");
        if (m_storage.fileExists(defPath.c_str())) {
            m_config.load(m_storage, defPath.c_str(), &m_errorLog);
        }
    }

    const std::string themePath = m_storage.resolveAppPath("config/theme.cfg");
    if (m_storage.fileExists(themePath.c_str())) {
        m_theme.load(m_storage, themePath.c_str(), &m_errorLog);
    } else {
        m_theme.resetToRecoveryDefault();
    }

    const std::string enPath = m_storage.resolveAppPath("localization/en.json");
    const std::string arPath = m_storage.resolveAppPath("localization/ar.json");
    m_localization.loadLanguage(m_config.data().language, m_storage,
                                enPath.c_str(), arPath.c_str(), &m_errorLog);

    const Result gfxRes = m_graphics.init(m_config.data().videoMode, &m_errorLog);
    if (!gfxRes.ok()) {
        return gfxRes;
    }

    const std::string latinFontPath = m_storage.resolveAppPath("assets/fonts/nexus_latin.ttf");
    const std::string arabicFontPath = m_storage.resolveAppPath("assets/fonts/nexus_arabic.ttf");
    m_font.init(m_storage, latinFontPath.c_str(), arabicFontPath.c_str(), &m_errorLog);

    const Result padRes = m_pad.init(m_config.data().analogDeadzone, &m_errorLog);
    if (!padRes.ok()) {
        m_font.shutdown();
        m_graphics.shutdown();
        return padRes;
    }

    // Load local game cache + persistent favorites/recent history, then begin non-blocking scan
    const std::string cachePath = m_storage.resolveAppPath("config/library_cache.tsv");
    const std::string userPrefsPath = m_storage.resolveAppPath("config/library_user.cfg");
    if (m_storage.fileExists(userPrefsPath.c_str())) {
        m_library.loadUserPrefs(m_storage, userPrefsPath.c_str(), &m_errorLog);
    }
    if (m_storage.fileExists(cachePath.c_str())) {
        m_library.loadCache(m_storage, cachePath.c_str(), &m_errorLog);
    }
#if !defined(NEXUS_HOST_BUILD)
    m_library.beginScan(&m_errorLog);
    m_scanSavePending = m_library.isScanning();
#endif

    m_network.init(NetworkConfig{}, &m_errorLog, customNetworkTransport);
    const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
    if (m_storage.fileExists(dlQueuePath.c_str())) {
        m_downloads.loadQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
    }
    m_store.loadLocalDemo(m_storage, &m_errorLog);
    m_freePlay.loadLocalCatalog(m_storage, &m_errorLog);
    m_pkgCenter.configure(m_storage);
#if !defined(NEXUS_HOST_BUILD)
    m_pkgCenter.beginScan(&m_errorLog);
#endif
    m_systemCenter.refresh(m_compat, m_graphics.display(), m_network, &m_errorLog);

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, sysutilEventCallback, this);
#endif

    m_initialized = true;
    m_running = true;
    return Result::success();
}

void CoreEngine::run() noexcept {
    if (!m_initialized) return;

    constexpr float kFixedDt = 1.0f / 60.0f;
    while (m_running) {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
        sysUtilCheckCallback();
#endif
        stepFrame(kFixedDt);
        renderFrame();
    }
}

void CoreEngine::injectInputForTest(bool connected, u32 rawButtons,
                                    u8 rawStickX, u8 rawStickY, float dtSeconds) noexcept {
    if (!m_initialized) return;
    m_pad.updateFromRaw(connected, rawButtons, rawStickX, rawStickY, dtSeconds);
    const PadState& pad = m_pad.state();

    DashboardRuntimeContext ctx{
        m_compat, m_theme, m_config, m_localization, m_library,
        m_systemCenter, m_network, m_store, m_freePlay, m_pkgCenter, m_downloads,
        m_textures, m_font, m_ui, m_lastFrameMs
    };
    const u64 nowEpoch = static_cast<u64>(std::time(nullptr));
    const DashboardAction act = m_dashboard.handleInput(pad, ctx, nowEpoch);
    handleDashboardAction(act);
    m_dashboard.update(dtSeconds, ctx);
    m_store.pollRemoteRefresh(m_network, &m_errorLog);
    if (m_downloads.stepBackgroundDownloads(m_network, &m_errorLog)) {
        const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
        m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
    }
    if (m_pkgCenter.isScanning()) {
        m_pkgCenter.stepScan(4, &m_errorLog);
    }
    if (m_pkgCenter.operationStatus().phase == PkgInstallPhase::Transferring) {
        m_pkgCenter.stepOperation(m_storage, &m_errorLog);
    }
    m_ui.updateAnimation(dtSeconds, m_graphics.display().width, m_graphics.display().height,
                         m_theme.config());
    ++m_frameCounter;
}

void CoreEngine::stepFrame(float dtSeconds) noexcept {
    if (!m_initialized) return;

    if (m_library.isScanning()) {
        m_library.stepScan(16, &m_errorLog);
        if (!m_library.isScanning() && m_scanSavePending) {
            m_scanSavePending = false;
            const std::string cachePath = m_storage.resolveAppPath("config/library_cache.tsv");
            m_library.saveCache(m_storage, cachePath.c_str(), &m_errorLog);
        }
    }

    if (m_pkgCenter.isScanning()) {
        m_pkgCenter.stepScan(4, &m_errorLog);
    }
    if (m_pkgCenter.operationStatus().phase == PkgInstallPhase::Transferring) {
        m_pkgCenter.stepOperation(m_storage, &m_errorLog);
    }

    if (m_store.pollRemoteRefresh(m_network, &m_errorLog)) {
        m_systemCenter.refresh(m_compat, m_graphics.display(), m_network, &m_errorLog);
    }
    if (m_downloads.stepBackgroundDownloads(m_network, &m_errorLog)) {
        const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
        m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
    }

    m_textures.stepLazyLoads(1, &m_errorLog);
    m_ui.updateAnimation(dtSeconds, m_graphics.display().width, m_graphics.display().height,
                         m_theme.config());

    m_pad.update(dtSeconds);
    const PadState& pad = m_pad.state();

    if (pad.isHeld(PadButton::Start) && pad.isPressed(PadButton::Select)) {
        m_running = false;
        return;
    }

    DashboardRuntimeContext ctx{
        m_compat, m_theme, m_config, m_localization, m_library,
        m_systemCenter, m_network, m_store, m_freePlay, m_pkgCenter, m_downloads,
        m_textures, m_font, m_ui, m_lastFrameMs
    };
    const u64 nowEpoch = static_cast<u64>(std::time(nullptr));
    const DashboardAction act = m_dashboard.handleInput(pad, ctx, nowEpoch);
    handleDashboardAction(act);
    m_dashboard.update(dtSeconds, ctx);

    ++m_frameCounter;
}

void CoreEngine::handleDashboardAction(DashboardAction action) noexcept {
    switch (action) {
        case DashboardAction::SwitchLanguage:
            toggleLanguage();
            break;
        case DashboardAction::SaveConfig: {
            m_pad.setDeadzone(m_config.data().analogDeadzone);
            const std::string cfgPath = m_storage.resolveAppPath("config/nexus.cfg");
            m_config.save(m_storage, cfgPath.c_str(), &m_errorLog);
            break;
        }
        case DashboardAction::SaveTheme: {
            const std::string themePath = m_storage.resolveAppPath("config/theme.cfg");
            m_theme.save(m_storage, themePath.c_str(), &m_errorLog);
            break;
        }
        case DashboardAction::RescanLibrary:
            m_library.beginScan(&m_errorLog);
            m_scanSavePending = true;
            break;
        case DashboardAction::RefreshSystemInfo:
            m_systemCenter.refresh(m_compat, m_graphics.display(), m_network, &m_errorLog);
            break;
        case DashboardAction::ToggleFavoriteSelected: {
            const std::vector<std::size_t> items = m_library.queryIndices(
                m_dashboard.libraryFilter(), m_dashboard.libraryRegion(),
                m_dashboard.searchQuery(), m_dashboard.librarySort());
            if (!items.empty() && m_dashboard.libraryCardIndex() < items.size()) {
                const std::string id = m_library.games()[items[m_dashboard.libraryCardIndex()]].titleId;
                m_library.toggleFavorite(id);
                const std::string userPrefsPath = m_storage.resolveAppPath("config/library_user.cfg");
                m_library.saveUserPrefs(m_storage, userPrefsPath.c_str(), &m_errorLog);
            }
            break;
        }
        case DashboardAction::MarkPlayedSelected: {
            const std::string userPrefsPath = m_storage.resolveAppPath("config/library_user.cfg");
            m_library.saveUserPrefs(m_storage, userPrefsPath.c_str(), &m_errorLog);
            break;
        }
        case DashboardAction::RefreshStoreCatalog:
            m_store.beginRemoteRefresh(m_network, &m_errorLog);
            m_systemCenter.refresh(m_compat, m_graphics.display(), m_network, &m_errorLog);
            break;
        case DashboardAction::QueueSelectedStoreDownload: {
            const std::vector<std::size_t> items = m_store.queryIndices(
                m_dashboard.storeCategory(), m_dashboard.storeSearchQuery());
            if (!items.empty() && m_dashboard.storeCardIndex() < items.size()) {
                u32 jobId = 0;
                const Result qRes = m_store.queueDownloadForItem(
                    items[m_dashboard.storeCardIndex()],
                    m_downloads, m_network, m_storage, jobId, &m_errorLog);
                if (qRes.ok()) {
                    const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
                    m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
                }
            }
            break;
        }
        case DashboardAction::PauseOrResumeDownload: {
            const auto& jobs = m_downloads.jobs();
            if (!jobs.empty() && m_dashboard.downloadSelectedIndex() < jobs.size()) {
                const DownloadJob& sel = jobs[m_dashboard.downloadSelectedIndex()];
                if (sel.state == DownloadState::Downloading ||
                    sel.state == DownloadState::Probing ||
                    sel.state == DownloadState::Queued) {
                    m_downloads.pauseJob(sel.jobId, &m_network, &m_errorLog);
                } else if (sel.state == DownloadState::Paused || sel.state == DownloadState::Failed) {
                    m_downloads.resumeJob(sel.jobId, &m_errorLog);
                }
                const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
                m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
            }
            break;
        }
        case DashboardAction::RetrySelectedDownload: {
            const auto& jobs = m_downloads.jobs();
            if (!jobs.empty() && m_dashboard.downloadSelectedIndex() < jobs.size()) {
                m_downloads.retryJob(jobs[m_dashboard.downloadSelectedIndex()].jobId, &m_errorLog);
                const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
                m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
            }
            break;
        }
        case DashboardAction::CancelSelectedDownload: {
            const auto& jobs = m_downloads.jobs();
            if (!jobs.empty() && m_dashboard.downloadSelectedIndex() < jobs.size()) {
                m_downloads.cancelAndCleanup(jobs[m_dashboard.downloadSelectedIndex()].jobId, &m_errorLog);
                const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
                m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
            }
            break;
        }
        case DashboardAction::ClearFinishedDownloads: {
            m_downloads.clearFinished();
            const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
            m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
            break;
        }
        case DashboardAction::ApplyStoreThemePack: {
            const std::vector<std::size_t> items = m_store.queryIndices(
                m_dashboard.storeCategory(), m_dashboard.storeSearchQuery());
            if (!items.empty() && m_dashboard.storeCardIndex() < items.size()) {
                const StoreCatalogItem& it = m_store.items()[items[m_dashboard.storeCardIndex()]];
                u32 hash = 2166136261u;
                for (char c : it.id) {
                    hash ^= static_cast<u32>(static_cast<u8>(c));
                    hash *= 16777619u;
                }
                const Color pri = ThemeEngine::presetColorAt(hash % ThemeEngine::presetColorCount());
                const Color sec = ThemeEngine::presetColorAt((hash + 3u) % ThemeEngine::presetColorCount());
                m_theme.setCustomColors(pri, sec);
                const std::string themePath = m_storage.resolveAppPath("config/theme.cfg");
                m_theme.save(m_storage, themePath.c_str(), &m_errorLog);
                m_dashboard.triggerToast(m_localization.get("store.wallpaper_applied"), IconId::Settings);
            }
            break;
        }
        case DashboardAction::RefreshNetworkState:
            m_network.refreshConnectionState(&m_errorLog);
            m_systemCenter.refresh(m_compat, m_graphics.display(), m_network, &m_errorLog);
            break;
        case DashboardAction::RefreshPkgCenter:
            m_pkgCenter.beginScan(&m_errorLog);
            break;
        case DashboardAction::InspectSelectedPkgHash: {
            const std::vector<std::size_t> items = m_pkgCenter.queryIndices(
                m_dashboard.pkgFilter(), m_dashboard.pkgSort(), m_dashboard.pkgSearchQuery());
            if (!items.empty() && m_dashboard.pkgSelectedIndex() < items.size()) {
                m_pkgCenter.inspectPackage(items[m_dashboard.pkgSelectedIndex()], true, "", &m_errorLog);
            }
            break;
        }
        case DashboardAction::RequestStageSelectedPkg: {
            const std::vector<std::size_t> items = m_pkgCenter.queryIndices(
                m_dashboard.pkgFilter(), m_dashboard.pkgSort(), m_dashboard.pkgSearchQuery());
            if (!items.empty() && m_dashboard.pkgSelectedIndex() < items.size()) {
                const u64 nowEpoch = static_cast<u64>(std::time(nullptr));
                m_pkgCenter.requestOperation(items[m_dashboard.pkgSelectedIndex()],
                                             PkgOperationMode::StageToHddPackages,
                                             "", m_compat, nowEpoch, &m_errorLog);
            }
            break;
        }
        case DashboardAction::RequestDirectInstallSelectedPkg: {
            const std::vector<std::size_t> items = m_pkgCenter.queryIndices(
                m_dashboard.pkgFilter(), m_dashboard.pkgSort(), m_dashboard.pkgSearchQuery());
            if (!items.empty() && m_dashboard.pkgSelectedIndex() < items.size()) {
                const u64 nowEpoch = static_cast<u64>(std::time(nullptr));
                m_pkgCenter.requestOperation(items[m_dashboard.pkgSelectedIndex()],
                                             PkgOperationMode::DirectInstall,
                                             "", m_compat, nowEpoch, &m_errorLog);
            }
            break;
        }
        case DashboardAction::ConfirmPkgOperation:
            m_pkgCenter.confirmAndStart(m_storage, &m_errorLog);
            break;
        case DashboardAction::CancelPkgOperation:
            m_pkgCenter.cancelOperation(m_storage, &m_errorLog);
            break;
        case DashboardAction::DismissPkgResult:
            m_pkgCenter.dismissCompletedStatus();
            break;
        case DashboardAction::None:
        default:
            break;
    }
}

void CoreEngine::toggleLanguage() noexcept {
    const LanguageCode next = (m_localization.currentLanguage() == LanguageCode::English)
                                  ? LanguageCode::Arabic
                                  : LanguageCode::English;
    m_localization.setLanguage(next);
    m_config.mutableData().language = next;
    const std::string cfgPath = m_storage.resolveAppPath("config/nexus.cfg");
    m_config.save(m_storage, cfgPath.c_str(), &m_errorLog);
    m_dashboard.triggerToast(m_localization.get("toast.lang_updated"), IconId::Network);
}

void CoreEngine::renderFrame() noexcept {
    if (!m_initialized) return;

    const auto t0 = std::chrono::steady_clock::now();
    m_graphics.beginFrame();

    DashboardRuntimeContext ctx{
        m_compat, m_theme, m_config, m_localization, m_library,
        m_systemCenter, m_network, m_store, m_freePlay, m_pkgCenter, m_downloads,
        m_textures, m_font, m_ui, m_lastFrameMs
    };
    m_dashboard.render(m_graphics, ctx);

    m_graphics.endFrameAndFlip();
    const auto t1 = std::chrono::steady_clock::now();
    const std::chrono::duration<float, std::milli> elapsed = t1 - t0;
    m_lastFrameMs = elapsed.count();
}

void CoreEngine::shutdown() noexcept {
    if (!m_initialized) return;

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
#endif

    const std::string dlQueuePath = m_storage.resolveAppPath("config/downloads_queue.tsv");
    if (!m_downloads.jobs().empty()) {
        m_downloads.saveQueue(m_storage, dlQueuePath.c_str(), &m_errorLog);
    }

    m_network.shutdown();
    m_textures.clear();
    m_font.shutdown();
    m_pad.shutdown();
    m_graphics.shutdown();
    m_initialized = false;
    m_running = false;
}

} // namespace nexus
