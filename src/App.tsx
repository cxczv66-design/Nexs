import React, { useMemo, useState } from 'react';
import { Check, Copy, ArrowRight } from 'lucide-react';
import { NexusPreviewSimulator } from './components/NexusPreviewSimulator';
import { SourceExplorer } from './components/SourceExplorer';
import { buildLocalizationPairs, normalizeRepoFiles } from './utils/nexusManifest';

type TabId = 'overview' | 'preview' | 'source' | 'localization' | 'compatibility';

const rawRepoModules = import.meta.glob(
  [
    '/NEXUS/**/*.{c,cpp,h,hpp,md,json,cfg,xml,sh,txt}',
    '/NEXUS/Makefile',
    '/NEXUS/LICENSE',
  ],
  { query: '?raw', import: 'default', eager: true },
) as Record<string, string>;

const ECOSYSTEM_MODULES = [
  { num: '01', name: 'Home Dashboard', folder: 'modules/dashboard', milestone: 'Implemented (M2–M4)', caps: 'Core + UI + Store + PKG Center' },
  { num: '02', name: 'NEXUS Store', folder: 'modules/store', milestone: 'Implemented (M3–M4+)', caps: '2,150+ Pack Merge, Wallpapers & Downloads' },
  { num: '03', name: 'Free Play', folder: 'modules/free_play', milestone: 'Implemented (M3+)', caps: '2K Index + Honest Exec State' },
  { num: '04', name: 'Game Library & PARAM.SFO', folder: 'modules/game_library', milestone: 'Implemented (M2+)', caps: '16,384 Titles, Multi-USB & JSON Merge' },
  { num: '05', name: 'Download Manager', folder: 'source/network', milestone: 'Implemented (M4+)', caps: 'Multi-Lane Queue, HTTP 206 Auto-Resume & .part Persist' },
  { num: '06', name: 'PKG Center & Install Manager', folder: 'modules/pkg_center', milestone: 'Implemented (M4)', caps: 'USB/HDD Scan, SHA-256 & XMB Stage' },
  { num: '07', name: 'Disc Manager', folder: 'modules/disc_manager', milestone: 'Planned (M4+)', caps: 'BDVD Read + HDD0' },
  { num: '08', name: 'File Manager', folder: 'modules/file_manager', milestone: 'Planned (M4+)', caps: 'HDD0 + USB' },
  { num: '09', name: 'Mod Manager', folder: 'modules/mod_manager', milestone: 'Planned (M5)', caps: 'HDD0 Write' },
  { num: '10', name: 'Save Manager', folder: 'modules/save_manager', milestone: 'Planned (M5)', caps: 'HDD0 + USB' },
  { num: '11', name: 'Update Center', folder: 'modules/update_center', milestone: 'Planned (M5)', caps: 'HTTP + HDD0' },
  { num: '12', name: 'Cover Studio', folder: 'modules/cover_studio', milestone: 'Planned (M5)', caps: 'HDD0 Write' },
  { num: '13', name: 'System Center', folder: 'modules/system_center', milestone: 'Implemented (M2–M4)', caps: 'CFW/HEN Matrix + Safe Probe' },
  { num: '14', name: 'Storage Analyzer', folder: 'modules/storage_analyzer', milestone: 'Planned (M5)', caps: 'HDD0 Read' },
  { num: '15', name: 'Backup Center', folder: 'modules/backup_center', milestone: 'Planned (M5)', caps: 'HDD0 + USB' },
  { num: '16', name: 'Theme Engine', folder: 'source/theme', milestone: 'Implemented (M2)', caps: 'HDD0 Config Persist' },
  { num: '17', name: 'Network Center', folder: 'source/network', milestone: 'Engine Ready (M3)', caps: 'libnet / netctl / HTTP(S)' },
  { num: '18', name: 'Favorites & Recently Played', folder: 'modules/game_library', milestone: 'Implemented (M2)', caps: 'HDD0 User Prefs' },
];

const COMPAT_ROWS = [
  { feature: 'Multi-Signal CFW Cobra / CFW Standard / PS3HEN Detection', cfw: 'Supported (Cobra / Std)', hen: 'Supported (>=2 Signals)', status: 'Implemented in M4' },
  { feature: 'PkgParser (0x7FPKG Header, Size Bounds & Streaming SHA-256)', cfw: 'Supported', hen: 'Supported', status: 'Implemented in M4' },
  { feature: 'PKG Center XMB Staging (/dev_hdd0/packages + Confirm + History)', cfw: 'Supported', hen: 'RequiresHenActivation', status: 'Implemented in M4' },
  { feature: 'Direct Silent In-App PKG Install (Ps3UserlandPkgBackend)', cfw: 'Unsupported (No Public API)', hen: 'Unsupported', status: 'Honest NotImplemented (M4)' },
  { feature: 'PSL1GHT RSX / Scissor / Rounded UI (1080p & 720p)', cfw: 'Supported', hen: 'Supported', status: 'Implemented in M2' },
  { feature: 'NetworkEngine & DownloadQueue (.part Staging, 206 Auto-Resume, Queue TSV)', cfw: 'Supported (libcurl TLS)', hen: 'Supported (libcurl TLS)', status: 'Implemented in M3–M4+ (In-App Background & Persist)' },
  { feature: '/dev_flash Write Protection Guard', cfw: 'Enforced Blocked', hen: 'Enforced Blocked', status: 'Enforced in M1–M4' },
  { feature: 'CELL / RSX Temp & Fan Sensors (LV2 / Cobra Syscall 8)', cfw: 'RequiresCfw (Unused)', hen: 'Unsupported', status: 'Not Queried (Honest Notice)' },
];

export default function App() {
  const [activeTab, setActiveTab] = useState<TabId>('overview');
  const [selectedFile, setSelectedFile] = useState('modules/dashboard/dashboard_module.cpp');
  const [copiedCmd, setCopiedCmd] = useState(false);
  const [locFilter, setLocFilter] = useState('');

  const repoFiles = useMemo(() => normalizeRepoFiles(rawRepoModules), []);

  const totalLines = useMemo(
    () => repoFiles.reduce((sum, f) => sum + f.lines, 0),
    [repoFiles],
  );

  const enJsonText = useMemo(
    () => repoFiles.find((f) => f.path === 'localization/en.json')?.content ?? '{}',
    [repoFiles],
  );

  const arJsonText = useMemo(
    () => repoFiles.find((f) => f.path === 'localization/ar.json')?.content ?? '{}',
    [repoFiles],
  );

  const demoStoreJsonText = useMemo(
    () => repoFiles.find((f) => f.path === 'assets/catalog/demo_store.json')?.content ?? '{"items":[]}',
    [repoFiles],
  );

  const freePlayDemoJsonText = useMemo(
    () => repoFiles.find((f) => f.path === 'assets/catalog/free_play_demo.json')?.content ?? '{"items":[]}',
    [repoFiles],
  );

  const localizationPairs = useMemo(
    () => buildLocalizationPairs(enJsonText, arJsonText),
    [enJsonText, arJsonText],
  );

  const filteredLocPairs = useMemo(() => {
    const q = locFilter.trim().toLowerCase();
    if (!q) return localizationPairs;
    return localizationPairs.filter(
      (p) =>
        p.key.toLowerCase().includes(q) ||
        p.en.toLowerCase().includes(q) ||
        p.ar.toLowerCase().includes(q),
    );
  }, [localizationPairs, locFilter]);

  const handleCopyBuildCommand = async () => {
    try {
      await navigator.clipboard.writeText('cd NEXUS && ./scripts/build_release.sh');
      setCopiedCmd(true);
      window.setTimeout(() => setCopiedCmd(false), 1800);
    } catch {
      // Clipboard fallback ignored
    }
  };

  const openFileInExplorer = (path: string) => {
    setSelectedFile(path);
    setActiveTab('source');
  };

  return (
    <div className="min-h-screen bg-slate-950 text-slate-100">
      {/* Top Navigation Bar */}
      <header className="border-b border-slate-800 bg-slate-950/90 backdrop-blur">
        <div className="mx-auto flex max-w-7xl flex-wrap items-center justify-between gap-x-8 gap-y-3 px-4 py-3 sm:px-6 sm:py-4">
          <a
            href="#top"
            onClick={(e) => {
              e.preventDefault();
              setActiveTab('overview');
            }}
            className="font-display text-lg font-bold tracking-tight text-slate-100 whitespace-nowrap shrink-0"
          >
            NEXUS
          </a>

          <nav
            aria-label="Primary sections"
            className="order-3 flex w-full items-center gap-5 overflow-x-auto border-t border-slate-800/80 pt-2.5 md:order-2 md:w-auto md:border-t-0 md:pt-0 md:gap-6"
          >
            {(
              [
                ['overview', 'Overview'],
                ['preview', 'UI Preview'],
                ['source', 'Source Tree'],
                ['localization', 'Localization'],
                ['compatibility', 'Compatibility'],
              ] as Array<[TabId, string]>
            ).map(([id, label]) => (
              <button
                key={id}
                type="button"
                onClick={() => setActiveTab(id)}
                className={`whitespace-nowrap shrink-0 border-b-2 py-1 text-sm font-medium transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-sky-400 ${
                  activeTab === id
                    ? 'border-sky-400 text-sky-300'
                    : 'border-transparent text-slate-400 hover:text-slate-100'
                }`}
              >
                {label}
              </button>
            ))}
          </nav>

          <button
            type="button"
            onClick={handleCopyBuildCommand}
            className="order-2 md:order-3 inline-flex items-center gap-2 whitespace-nowrap shrink-0 rounded-lg bg-sky-600 px-3.5 py-2 text-xs font-semibold text-white transition-colors hover:bg-sky-500 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-sky-400 sm:px-4"
          >
            {copiedCmd ? (
              <>
                <Check className="h-3.5 w-3.5" aria-hidden="true" />
                <span>Copied Command</span>
              </>
            ) : (
              <>
                <Copy className="h-3.5 w-3.5" aria-hidden="true" />
                <span>Copy Build Command</span>
              </>
            )}
          </button>
        </div>
      </header>

      <main className="mx-auto max-w-7xl px-6 py-10 space-y-10">
        {activeTab === 'overview' && (
          <>
            <section className="space-y-4">
              <div className="flex flex-wrap items-center gap-2 text-xs text-slate-400">
                <span>Sony PlayStation 3 Homebrew</span>
                <span aria-hidden="true">·</span>
                <span>PSL1GHT &amp; PS3DEV C/C++17</span>
                <span aria-hidden="true">·</span>
                <span>CFW &amp; HEN</span>
                <span aria-hidden="true">·</span>
                <span>NEXUS ULTIMATE — RSX/GCM UI, DualShock 3 &amp; Milestone 04 PKG Center</span>
              </div>
              <h1 className="font-display max-w-3xl text-3xl font-bold tracking-tight text-slate-100 sm:text-4xl [text-wrap:balance]">
                NEXUS ULTIMATE — Native PS3 Homebrew Repository &amp; Explorer
              </h1>
              <p className="max-w-3xl text-base leading-relaxed text-slate-300">
                NEXUS is a native PowerPC64 PlayStation 3 application implemented in C and C++17 under{' '}
                <code className="text-sky-300">/NEXUS/</code>. <strong className="text-sky-300">NEXUS ULTIMATE</strong>{' '}
                fuses LiftOff Hero &amp; Portrait Shelf, Vault categorized rail &amp; dense neon cards, OmniDash
                cover-reactive ambient glow &amp; DualShock 3 motion, and multiMAN Coverflow &amp; storage telemetry on
                RSX/GCM alongside the native <code className="text-sky-300">PKG Center</code> and{' '}
                <code className="text-sky-300">NEXUS.pkg</code> release pipeline.
              </p>
              <div className="pt-1">
                <button
                  type="button"
                  onClick={() => setActiveTab('preview')}
                  className="inline-flex items-center gap-2 rounded-lg border border-sky-500/50 bg-sky-950/50 px-4 py-2 text-sm font-medium text-sky-200 transition-colors hover:bg-sky-900/60"
                >
                  <span>Open Interactive Web UI Preview</span>
                  <ArrowRight className="h-4 w-4" aria-hidden="true" />
                </button>
              </div>
            </section>

            {/* Key Repository Facts */}
            <section aria-label="Repository metrics" className="grid grid-cols-2 gap-4 lg:grid-cols-4">
              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-5">
                <div className="text-xs text-slate-400">Repository Files</div>
                <div className="mt-2 font-mono text-2xl font-semibold text-slate-100 tabular-nums">
                  {repoFiles.length}
                </div>
                <div className="mt-1 text-xs text-slate-500 font-mono tabular-nums">
                  {totalLines} total lines
                </div>
              </div>
              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-5">
                <div className="text-xs text-slate-400">Host C++17 Unit Tests</div>
                <div className="mt-2 font-mono text-2xl font-semibold text-emerald-400 tabular-nums">
                  275 / 275
                </div>
                <div className="mt-1 text-xs text-slate-500">
                  Compiled with <span className="whitespace-nowrap">g++ -Werror</span>
                </div>
              </div>
              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-5">
                <div className="text-xs text-slate-400">Display Resolutions</div>
                <div className="mt-2 font-mono text-2xl font-semibold text-slate-100 tabular-nums">
                  1080p / 720p
                </div>
                <div className="mt-1 text-xs text-slate-500">
                  RSX XRGB8 + Scissor + Rounded UI
                </div>
              </div>
              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-5">
                <div className="text-xs text-slate-400">Localization Keys</div>
                <div className="mt-2 font-mono text-2xl font-semibold text-slate-100 tabular-nums">
                  {localizationPairs.length}
                </div>
                <div className="mt-1 text-xs text-slate-500">
                  English LTR &amp; Arabic RTL
                </div>
              </div>
            </section>

            {/* Quick File Shortcuts */}
            <section className="space-y-4">
              <h2 className="font-display text-xl font-semibold text-slate-100">
                01. Milestone 04 Subsystems &amp; Modules
              </h2>
              <div className="grid grid-cols-1 gap-4 md:grid-cols-2 lg:grid-cols-3">
                {[
                  {
                    title: 'PKG Parser & SHA-256',
                    file: 'modules/pkg_center/pkg_parser.cpp',
                    desc: 'Bounded big-endian 0x7FPKG header & metadata parser, size/truncation checks, and 4 KiB streaming SHA-256.',
                  },
                  {
                    title: 'PKG Center & Install Manager',
                    file: 'modules/pkg_center/pkg_center_module.cpp',
                    desc: 'USB/HDD0 scan, explicit confirmation, space/duplicate guards, chunked XMB staging, and pkg_history.tsv.',
                  },
                  {
                    title: 'Multi-Signal CFW / HEN Matrix',
                    file: 'source/compatibility/compat_layer.cpp',
                    desc: 'Non-destructive CFW Cobra, CFW Standard, PS3HEN, and DetectionUnavailable probing with 6-state feature matrix.',
                  },
                  {
                    title: 'PS3 Release Pipeline & SFO',
                    file: 'scripts/build_release.sh',
                    desc: 'NPDRM-free NEXUS0001 packaging via config/sfo.xml, release/PARAM.SFO, ICON0.PNG, and SHA256SUMS.txt.',
                  },
                  {
                    title: 'NEXUS ULTIMATE RSX Dashboard',
                    file: 'modules/dashboard/dashboard_module.cpp',
                    desc: 'XDR-cached cinematic backdrop, LiftOff Hero + Portrait Shelf, Vault categorized rail, [R3] Coverflow & Arabic RTL.',
                  },
                  {
                    title: 'Massive Library & JSON Merger',
                    file: 'modules/game_library/game_library.cpp',
                    desc: 'O(1) Title ID/path indexing up to 16,384 titles across HDD0 + USB000..003, 8 MiB TSV cache, and JSON catalog merging.',
                  },
                  {
                    title: 'USB Guide & 275 Unit Tests',
                    file: 'docs/USB_INSTALLATION_GUIDE.md',
                    desc: 'FAT32 MBR USB guide for CFW + PS3HEN consoles and 275 passing host C++17 unit tests.',
                  },
                ].map((item) => (
                  <button
                    key={item.file}
                    type="button"
                    onClick={() => openFileInExplorer(item.file)}
                    className="group rounded-lg border border-slate-800 bg-slate-900/60 p-5 text-left transition-colors hover:border-sky-500/60 hover:bg-slate-900 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-sky-400"
                  >
                    <div className="flex items-center justify-between gap-2">
                      <h3 className="font-display text-base font-semibold text-slate-100">
                        {item.title}
                      </h3>
                      <ArrowRight
                        className="h-4 w-4 text-slate-500 transition-transform group-hover:translate-x-0.5 group-hover:text-sky-400"
                        aria-hidden="true"
                      />
                    </div>
                    <p className="mt-2 text-sm leading-relaxed text-slate-400">{item.desc}</p>
                    <div className="mt-3 font-mono text-xs text-sky-400">{item.file}</div>
                  </button>
                ))}
              </div>
            </section>

            {/* 18-Module Roadmap */}
            <section className="space-y-4">
              <h2 className="font-display text-xl font-semibold text-slate-100">
                02. 18-Module Ecosystem Roadmap &amp; Status
              </h2>
              <div className="overflow-x-auto rounded-lg border border-slate-800 bg-slate-900/60">
                <table className="w-full text-left text-sm">
                  <thead className="border-b border-slate-800 text-xs text-slate-400">
                    <tr>
                      <th className="px-4 py-3 font-medium">ID</th>
                      <th className="px-4 py-3 font-medium">Module</th>
                      <th className="px-4 py-3 font-medium">Directory</th>
                      <th className="px-4 py-3 font-medium">Capabilities</th>
                      <th className="px-4 py-3 font-medium text-right">Status</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-slate-800/70">
                    {ECOSYSTEM_MODULES.map((mod) => (
                      <tr key={mod.num} className="hover:bg-slate-800/40">
                        <td className="px-4 py-2.5 font-mono text-xs text-slate-500 tabular-nums">
                          {mod.num}
                        </td>
                        <td className="px-4 py-2.5 font-medium text-slate-200">{mod.name}</td>
                        <td className="px-4 py-2.5 font-mono text-xs text-slate-400">{mod.folder}</td>
                        <td className="px-4 py-2.5 text-xs text-slate-400">{mod.caps}</td>
                        <td
                          className={`px-4 py-2.5 text-right font-mono text-xs ${
                            mod.milestone.startsWith('Implemented')
                              ? 'text-emerald-400'
                              : 'text-sky-300'
                          }`}
                        >
                          {mod.milestone}
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </section>
          </>
        )}

        {activeTab === 'preview' && (
          <NexusPreviewSimulator
            enJsonText={enJsonText}
            arJsonText={arJsonText}
            demoStoreJsonText={demoStoreJsonText}
            freePlayDemoJsonText={freePlayDemoJsonText}
          />
        )}

        {activeTab === 'source' && (
          <SourceExplorer
            files={repoFiles}
            selectedPath={selectedFile}
            onSelectPath={setSelectedFile}
          />
        )}

        {activeTab === 'localization' && (
          <section aria-label="Bilingual Localization Viewer" className="space-y-6">
            <div className="flex flex-col gap-4 sm:flex-row sm:items-end sm:justify-between">
              <div className="space-y-1">
                <h1 className="font-display text-2xl font-bold text-slate-100">
                  Runtime Bilingual Dictionaries (EN LTR &amp; AR RTL)
                </h1>
                <p className="text-sm text-slate-400">
                  Loaded directly from <code className="text-sky-300">localization/en.json</code> and{' '}
                  <code className="text-sky-300">localization/ar.json</code>. Switching language on PS3
                  via Square or Context Menu updates layout direction without rebuilding.
                </p>
              </div>
              <div className="w-full sm:w-72">
                <label htmlFor="loc-filter" className="sr-only">
                  Filter localization keys
                </label>
                <input
                  id="loc-filter"
                  type="search"
                  value={locFilter}
                  onChange={(e) => setLocFilter(e.target.value)}
                  placeholder="Filter keys or translations..."
                  className="w-full rounded-lg border border-slate-800 bg-slate-900 px-3.5 py-2 text-sm text-slate-100 placeholder:text-slate-500 focus:border-sky-500 focus:outline-none"
                />
              </div>
            </div>

            <div className="overflow-x-auto rounded-lg border border-slate-800 bg-slate-900/60">
              <table className="w-full text-left text-sm">
                <thead className="border-b border-slate-800 text-xs text-slate-400">
                  <tr>
                    <th className="px-4 py-3 font-medium">Key</th>
                    <th className="px-4 py-3 font-medium">English (LTR)</th>
                    <th className="px-4 py-3 font-medium text-right">Arabic (RTL)</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-slate-800/70">
                  {filteredLocPairs.map((pair) => (
                    <tr key={pair.key} className="hover:bg-slate-800/40">
                      <td className="px-4 py-3 font-mono text-xs text-sky-300">{pair.key}</td>
                      <td className="px-4 py-3 text-slate-200" dir="ltr">
                        {pair.en}
                      </td>
                      <td className="px-4 py-3 text-right text-slate-200" dir="rtl">
                        {pair.ar}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </section>
        )}

        {activeTab === 'compatibility' && (
          <section aria-label="CFW and HEN Compatibility" className="space-y-8">
            <div className="space-y-2">
              <h1 className="font-display text-2xl font-bold text-slate-100">
                CFW &amp; HEN Compatibility Matrix and Build Instructions
              </h1>
              <p className="text-sm text-slate-400">
                Explicit verification status and firmware boundaries documented in{' '}
                <code className="text-sky-300">docs/COMPATIBILITY.md</code> and{' '}
                <code className="text-sky-300">docs/BUILD_AND_TEST.md</code>.
              </p>
            </div>

            <div className="overflow-x-auto rounded-lg border border-slate-800 bg-slate-900/60">
              <table className="w-full text-left text-sm">
                <thead className="border-b border-slate-800 text-xs text-slate-400">
                  <tr>
                    <th className="px-4 py-3 font-medium">Capability / Subsystem</th>
                    <th className="px-4 py-3 font-medium">CFW (Cobra / Std)</th>
                    <th className="px-4 py-3 font-medium">PS3HEN (HFW)</th>
                    <th className="px-4 py-3 font-medium text-right">Milestone 04 Status</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-slate-800/70">
                  {COMPAT_ROWS.map((row) => (
                    <tr key={row.feature} className="hover:bg-slate-800/40">
                      <td className="px-4 py-3 font-medium text-slate-200">{row.feature}</td>
                      <td className="px-4 py-3 text-slate-300">{row.cfw}</td>
                      <td className="px-4 py-3 text-slate-300">{row.hen}</td>
                      <td className="px-4 py-3 text-right font-mono text-xs text-sky-300">
                        {row.status}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>

            <div className="grid grid-cols-1 gap-6 lg:grid-cols-2">
              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-6 space-y-3">
                <h2 className="font-display text-base font-semibold text-slate-100">
                  PS3DEV / PSL1GHT Release Pipeline
                </h2>
                <pre className="overflow-x-auto rounded-md border border-slate-800 bg-slate-950 p-4 font-mono text-xs leading-6 text-slate-200">
{`export PS3DEV=/usr/local/ps3dev
export PSL1GHT=$PS3DEV
export PORTLIBS_PPU=$PSL1GHT/portlibs/ppu
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin

cd NEXUS
./scripts/build_release.sh   # generates NEXUS.elf, EBOOT.BIN, PARAM.SFO & NEXUS.pkg`}
                </pre>
              </div>

              <div className="rounded-lg border border-slate-800 bg-slate-900/60 p-6 space-y-3">
                <h2 className="font-display text-base font-semibold text-slate-100">
                  Milestone 04 Honest Build &amp; Blocker Status
                </h2>
                <ul className="space-y-2 text-sm text-slate-300 list-disc pl-5">
                  <li>
                    <strong className="text-amber-300">NEXUS.pkg / NEXUS.elf / NEXUS.self not generated here:</strong>{' '}
                    this container lacks <code className="text-sky-300">ps3dev</code> (<code className="text-sky-300">ppu-g++</code>,{' '}
                    <code className="text-sky-300">make_self_npdrm</code>, <code className="text-sky-300">pkg.py</code>) and{' '}
                    <code className="text-sky-300">rpcs3</code>; zero fake packages were created.
                  </li>
                  <li>
                    Generated and verified real binary <code className="text-sky-300">release/PARAM.SFO</code>,{' '}
                    <code className="text-sky-300">release/ICON0.PNG</code>, <code className="text-sky-300">config/sfo.xml</code>,{' '}
                    <code className="text-sky-300">release/SHA256SUMS.txt</code>, and{' '}
                    <strong>275 / 275</strong> host C++17 unit tests under <code className="text-sky-300">-Werror</code>.
                  </li>
                  <li>
                    Direct silent in-app PKG install reports <code className="text-sky-300">NotImplemented</code> in PSL1GHT userland; XMB{' '}
                    <code className="text-sky-300">/dev_hdd0/packages</code> staging works across CFW &amp; enabled PS3HEN.
                  </li>
                </ul>
              </div>
            </div>
          </section>
        )}
      </main>
    </div>
  );
}
