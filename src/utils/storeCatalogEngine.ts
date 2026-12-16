export type StoreCategoryId =
  | 'All'
  | 'Homebrew'
  | 'Apps'
  | 'Tools'
  | 'Wallpapers'
  | 'Utilities'
  | 'Demonstration';

export type StoreExpansionPackId =
  | 'homebrew_games_400'
  | 'ps3_apps_tools_250'
  | 'wallpapers_themes_1500';

export type StorePackageFormat = 'PKG' | 'ZIP' | 'THEME' | 'DEMO';

export interface WallpaperThemeSpec {
  primary: string;
  secondary: string;
  bgTop: string;
  bgBottom: string;
  bgStyle: 'Obsidian Gradient' | 'Deep Carbon' | 'Midnight Grid';
  label: string;
}

export interface StoreCatalogItem {
  id: string;
  title: string;
  subtitle: string;
  category: Exclude<StoreCategoryId, 'All'>;
  version: string;
  compatibility: string;
  sizeBytes: number;
  license: string;
  sourceAttribution: string;
  origin: 'DEMO' | 'REMOTE' | 'MERGED';
  packageFormat: StorePackageFormat;
  packageUrl: string;
  sha256: string;
  artworkUrl?: string;
  accentA: string;
  accentB: string;
  wallpaperTheme?: WallpaperThemeSpec;
  featured?: boolean;
  catalogTag?: string;
}

export interface StoreExpansionPackMeta {
  id: StoreExpansionPackId;
  title: string;
  subtitle: string;
  count: number;
  sourceTag: string;
  category: Exclude<StoreCategoryId, 'All'>;
}

export interface PagedStoreResult {
  items: StoreCatalogItem[];
  totalFiltered: number;
  totalPages: number;
  safePage: number;
  startIndex: number;
  endIndex: number;
  countsByCategory: Record<Exclude<StoreCategoryId, 'All'>, number>;
}

export type SimDownloadState =
  | 'Queued'
  | 'Downloading'
  | 'Paused'
  | 'Verifying'
  | 'Completed'
  | 'Cancelled'
  | 'Failed';

export interface SimDownloadJob {
  jobId: number;
  itemId: string;
  title: string;
  category: string;
  packageFormat: StorePackageFormat;
  sourceUrl: string;
  totalBytes: number;
  downloadedBytes: number;
  speedBytesPerSec: number;
  etaSeconds: number;
  state: SimDownloadState;
  supportsRange206: boolean;
  resumedFromPartial: boolean;
  interruptedByDisconnect: boolean;
  sha256Verified: boolean;
  accentA: string;
  accentB: string;
  errorDetail?: string;
}

export const MAX_STORE_ITEMS = 8192;
export const MAX_DOWNLOAD_JOBS = 64;

const STORE_PALETTE: ReadonlyArray<readonly [string, string, string, string]> = [
  ['#00D4FF', '#1D4ED8', '#050814', '#0E1028'],
  ['#A855F7', '#00E0FF', '#0A0516', '#1C0A2E'],
  ['#F43F5E', '#FB923C', '#0F050A', '#220914'],
  ['#10B981', '#0EA5E9', '#04100E', '#0A1E24'],
  ['#38BDF8', '#6366F1', '#060A18', '#121836'],
  ['#EC4899', '#8B5CF6', '#100516', '#260C32'],
  ['#F59E0B', '#EF4444', '#120A04', '#24120A'],
  ['#22D3EE', '#34D399', '#041114', '#0B2426'],
];

export const INITIAL_STORE_ITEMS: StoreCatalogItem[] = [
  {
    id: 'DEMO_HB_SYS_DIAG',
    title: '[DEMO] Cell Telemetry Viewer',
    subtitle: 'Open-Source Hardware Probe Sample',
    category: 'Homebrew',
    version: '1.0.0-demo',
    compatibility: 'CFW / HEN (PSL1GHT Userland)',
    sizeBytes: 1482752,
    license: 'MIT (Sample Metadata)',
    sourceAttribution: 'NEXUS Demonstration Metadata (Offline Bundle)',
    origin: 'DEMO',
    packageFormat: 'DEMO',
    packageUrl: '',
    sha256: '',
    accentA: '#00D4FF',
    accentB: '#1D4ED8',
    featured: true,
  },
  {
    id: 'DEMO_UTIL_SFO_AUDIT',
    title: '[DEMO] PARAM.SFO Inspector',
    subtitle: 'Metadata Validation Utility Entry',
    category: 'Utilities',
    version: '0.9.4-demo',
    compatibility: 'All PS3 CFW & HEN Consoles',
    sizeBytes: 921600,
    license: 'Apache-2.0 (Sample Metadata)',
    sourceAttribution: 'NEXUS Demonstration Metadata (Offline Bundle)',
    origin: 'DEMO',
    packageFormat: 'DEMO',
    packageUrl: '',
    sha256: '',
    accentA: '#38BDF8',
    accentB: '#6366F1',
  },
  {
    id: 'DEMO_THEME_CYBER_GRID',
    title: '[DEMO] Neon Obsidian Theme Pack',
    subtitle: 'Cyberpunk Color & Grid Configuration',
    category: 'Wallpapers',
    version: '2.0.0-demo',
    compatibility: 'NEXUS ThemeEngine v2+',
    sizeBytes: 368640,
    license: 'CC-BY-4.0 (Sample Metadata)',
    sourceAttribution: 'NEXUS Design Lab (Local Demo)',
    origin: 'DEMO',
    packageFormat: 'THEME',
    packageUrl: '',
    sha256: '',
    accentA: '#A855F7',
    accentB: '#00E0FF',
    wallpaperTheme: {
      primary: '#C052FF',
      secondary: '#00E0FF',
      bgTop: '#0A0514',
      bgBottom: '#1C0A2C',
      bgStyle: 'Midnight Grid',
      label: 'Neon Obsidian Grid',
    },
  },
  {
    id: 'DEMO_PKG_SDK_SHOWCASE',
    title: '[DEMO] PSL1GHT Graphics Sample',
    subtitle: 'RSX Framebuffer Reference Entry',
    category: 'Demonstration',
    version: '1.2.0-demo',
    compatibility: 'PS3 720p / 1080p HDMI',
    sizeBytes: 2621440,
    license: 'zlib (Sample Metadata)',
    sourceAttribution: 'NEXUS Architecture Reference (Local Demo)',
    origin: 'DEMO',
    packageFormat: 'DEMO',
    packageUrl: '',
    sha256: '',
    accentA: '#22D3EE',
    accentB: '#34D399',
  },
  {
    id: 'NX_HB_NEON_VECTOR',
    title: 'Neon Vector Assault DX',
    subtitle: '60 FPS RSX Open-Source Arcade Shooter',
    category: 'Homebrew',
    version: '2.4.1',
    compatibility: 'PS3 CFW / HEN · 1080p',
    sizeBytes: 148 * 1024 * 1024,
    license: 'MIT Open Source',
    sourceAttribution: 'NEXUS Homebrew Archive (Verified PKG)',
    origin: 'REMOTE',
    packageFormat: 'PKG',
    packageUrl: 'https://repo.nexus-homebrew.example/pkgs/neon_vector_assault_2.4.1.pkg',
    sha256: '4a7b8c9d0e1f2a3b4c5d6e7f8a9b0c1d2e3f4a5b6c7d8e9f0a1b2c3d4e5f6a7b',
    accentA: '#00D4FF',
    accentB: '#A855F7',
  },
  {
    id: 'NX_APP_FTP_TURBO',
    title: 'NEXUS Turbo FTP & HDD Bridge',
    subtitle: 'High-Speed LAN Transfer & Directory Sync App',
    category: 'Apps',
    version: '3.1.0',
    compatibility: 'CFW / HEN · dev_hdd0 & USB000',
    sizeBytes: 34 * 1024 * 1024,
    license: 'GPL-3.0 Open Source',
    sourceAttribution: 'NEXUS Utilities Repository',
    origin: 'REMOTE',
    packageFormat: 'PKG',
    packageUrl: 'https://repo.nexus-homebrew.example/apps/nexus_turbo_ftp_3.1.0.pkg',
    sha256: '8f1e2d3c4b5a69788796a5b4c3d2e1f09876543210abcdef0123456789abcdef',
    accentA: '#10B981',
    accentB: '#0EA5E9',
  },
  {
    id: 'NX_TOOL_PKG_GUARD',
    title: 'PKG & SHA-256 Integrity Suite',
    subtitle: 'Batch Verify Headers, SFOs & Split Archives',
    category: 'Tools',
    version: '1.8.2',
    compatibility: 'PSL1GHT Userland Safe',
    sizeBytes: 18 * 1024 * 1024,
    license: 'BSD-3-Clause',
    sourceAttribution: 'NEXUS System Tools Pack',
    origin: 'REMOTE',
    packageFormat: 'PKG',
    packageUrl: 'https://repo.nexus-homebrew.example/tools/pkg_integrity_suite_1.8.2.pkg',
    sha256: '9c8d7e6f5a4b3c2d1e0f9a8b7c6d5e4f3a2b1c0d9e8f7a6b5c4d3e2f1a0b9c8d',
    accentA: '#F59E0B',
    accentB: '#EF4444',
  },
  {
    id: 'NX_WALL_QUANTUM_AURORA',
    title: 'Quantum Aurora 1080p Wallpaper Pack',
    subtitle: 'Ultra-Crisp DualShock Neon & Obsidian Backdrop',
    category: 'Wallpapers',
    version: '4.0.0',
    compatibility: 'NEXUS RSX ThemeEngine · 720p/1080p',
    sizeBytes: 64 * 1024 * 1024,
    license: 'CC0 Public Domain',
    sourceAttribution: 'NEXUS Wallpaper Studio',
    origin: 'REMOTE',
    packageFormat: 'THEME',
    packageUrl: 'https://repo.nexus-homebrew.example/themes/quantum_aurora_4k.pkg',
    sha256: '1234567890abcdef1234567890abcdef1234567890abcdef1234567890abcdef',
    accentA: '#EC4899',
    accentB: '#8B5CF6',
    wallpaperTheme: {
      primary: '#EC4899',
      secondary: '#38BDF8',
      bgTop: '#0B0414',
      bgBottom: '#240B38',
      bgStyle: 'Midnight Grid',
      label: 'Quantum Aurora',
    },
  },
];

export const STORE_EXPANSION_PACKS: StoreExpansionPackMeta[] = [
  {
    id: 'homebrew_games_400',
    title: 'Open-Source & Homebrew Games (+400)',
    subtitle: 'Verified PS3 homebrew games, arcade ports & open-source engines with sizes & covers',
    count: 400,
    sourceTag: 'Homebrew Vault Feed',
    category: 'Homebrew',
  },
  {
    id: 'ps3_apps_tools_250',
    title: 'PS3 Apps & System Tools (+250)',
    subtitle: 'FTP bridges, PARAM.SFO editors, PKG verifiers, DualShock & RSX diagnostic apps',
    count: 250,
    sourceTag: 'PS3 System Suite',
    category: 'Apps',
  },
  {
    id: 'wallpapers_themes_1500',
    title: 'Wallpapers & Dynamic Themes (+1,500)',
    subtitle: '1080p procedural neon/obsidian/cyberpunk wallpapers with instant live apply',
    count: 1500,
    sourceTag: 'NEXUS Visual Vault',
    category: 'Wallpapers',
  },
];

function padDigits(n: number, width: number): string {
  const s = String(n);
  return s.length >= width ? s : '0'.repeat(width - s.length) + s;
}

export function buildStoreExpansionPack(packId: StoreExpansionPackId): StoreCatalogItem[] {
  const out: StoreCatalogItem[] = [];
  if (packId === 'homebrew_games_400') {
    const prefixes = [
      'Aether', 'Cyber', 'Hyper', 'Nova', 'Solar', 'Crimson', 'Cobalt', 'Vortex',
      'Quantum', 'Phantom', 'Pulse', 'Zenith', 'Obsidian', 'Stratos', 'Vector', 'Chrono',
    ];
    const suffixes = [
      'Drifter', 'Protocol', 'Vanguard', 'Odyssey', 'Runners', 'Sentinel', 'Tactics', 'Arena',
      'Breaker', 'Rift', 'Engine', 'Horizon', 'Legends', 'Overdrive', 'Genesis', 'Zero',
    ];
    const licenses = ['MIT', 'GPL-3.0', 'BSD-3-Clause', 'Apache-2.0', 'zlib'];
    for (let i = 0; i < 400; i += 1) {
      const p = prefixes[i % prefixes.length];
      const s = suffixes[Math.floor(i / prefixes.length) % suffixes.length];
      const pal = STORE_PALETTE[i % STORE_PALETTE.length];
      const tier = Math.floor(i / 256) + 1;
      const num = padDigits(i + 1, 3);
      out.push({
        id: `HB_GAME_${num}`,
        title: `${p} ${s}${tier > 1 ? ` ${tier}` : ''}`,
        subtitle: `Open-Source PS3 Homebrew Release · Build ${num}`,
        category: 'Homebrew',
        version: `${1 + (i % 4)}.${i % 10}.${(i * 3) % 9}`,
        compatibility: 'PS3 CFW / HEN · 720p/1080p',
        sizeBytes: (28 + ((i * 37) % 440)) * 1024 * 1024,
        license: licenses[i % licenses.length],
        sourceAttribution: 'Homebrew Vault Feed (Legal Open-Source)',
        origin: 'MERGED',
        packageFormat: i % 5 === 0 ? 'ZIP' : 'PKG',
        packageUrl: `https://repo.nexus-homebrew.example/games/hb_game_${num}.pkg`,
        sha256: `${padDigits(i + 1001, 8)}a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4e5f60718293a4b5c`,
        accentA: pal[0],
        accentB: pal[1],
        catalogTag: 'Homebrew Vault Feed',
      });
    }
    return out;
  }

  if (packId === 'ps3_apps_tools_250') {
    const appNames = [
      'HDD0 Space Analyzer', 'USB FAT32 Splitter', 'PARAM.SFO Architect', 'RSX Shader Profiler',
      'DualShock 3 Calibrator', 'LAN Backup Daemon', 'PKG Checksum Verifier', 'SaveVault Exporter',
      'Thermal Fan Monitor', 'ISO Header Auditor', 'FTP Multi-Lane Client', 'Font Atlas Studio',
    ];
    for (let i = 0; i < 250; i += 1) {
      const isTool = i % 2 === 1;
      const isUtil = i % 5 === 0;
      const category: Exclude<StoreCategoryId, 'All'> = isUtil ? 'Utilities' : isTool ? 'Tools' : 'Apps';
      const base = appNames[i % appNames.length];
      const pal = STORE_PALETTE[(i + 2) % STORE_PALETTE.length];
      const num = padDigits(i + 1, 3);
      out.push({
        id: `PS3_TOOL_${num}`,
        title: `${base} v${1 + (i % 5)}.${i % 10}`,
        subtitle: `${category} Suite · PS3 Userland Utility #${num}`,
        category,
        version: `${1 + (i % 5)}.${i % 10}.${i % 4}`,
        compatibility: 'CFW / HEN · PSL1GHT Userland',
        sizeBytes: (8 + ((i * 19) % 140)) * 1024 * 1024,
        license: i % 2 === 0 ? 'MIT' : 'Apache-2.0',
        sourceAttribution: 'PS3 System Suite',
        origin: 'MERGED',
        packageFormat: i % 4 === 0 ? 'ZIP' : 'PKG',
        packageUrl: `https://repo.nexus-homebrew.example/tools/ps3_tool_${num}.pkg`,
        sha256: `${padDigits(i + 5001, 8)}f0e1d2c3b4a5968778695a4b3c2d1e0ff0e1d2c3b4a5968778695a4b`,
        accentA: pal[0],
        accentB: pal[1],
        catalogTag: 'PS3 System Suite',
      });
    }
    return out;
  }

  // wallpapers_themes_1500
  const styles: Array<'Obsidian Gradient' | 'Deep Carbon' | 'Midnight Grid'> = [
    'Obsidian Gradient',
    'Deep Carbon',
    'Midnight Grid',
  ];
  const themes = [
    'Cyberpunk Neon', 'Obsidian Pulse', 'Solar Eclipse', 'Tokyo Rain',
    'RSX Horizon', 'Violet Storm', 'Emerald Circuit', 'Crimson Nova',
    'Midnight Carbon', 'Aurora XMB', 'Quantum Wave', 'Ice Prism',
  ];
  for (let i = 0; i < 1500; i += 1) {
    const pal = STORE_PALETTE[i % STORE_PALETTE.length];
    const themeName = themes[i % themes.length];
    const bgStyle = styles[i % styles.length];
    const num = padDigits(i + 1, 4);
    out.push({
      id: `WALL_PACK_${num}`,
      title: `${themeName} #${num}`,
      subtitle: `1080p Procedural Wallpaper + Live Theme (${bgStyle})`,
      category: 'Wallpapers',
      version: `1.${i % 9}.0`,
      compatibility: 'NEXUS ThemeEngine · 720p / 1080p',
      sizeBytes: (4 + ((i * 13) % 58)) * 1024 * 1024,
      license: 'CC0 Public Domain',
      sourceAttribution: 'NEXUS Visual Vault',
      origin: 'MERGED',
      packageFormat: 'THEME',
      packageUrl: `https://repo.nexus-homebrew.example/wallpapers/wall_${num}.pkg`,
      sha256: `${padDigits(i + 9001, 8)}11223344556677889900aabbccddeeff11223344556677889900aabb`,
      accentA: pal[0],
      accentB: pal[1],
      wallpaperTheme: {
        primary: pal[0],
        secondary: pal[1],
        bgTop: pal[2],
        bgBottom: pal[3],
        bgStyle,
        label: `${themeName} #${num}`,
      },
      catalogTag: 'NEXUS Visual Vault',
    });
  }
  return out;
}

function normalizeCategory(raw: unknown): Exclude<StoreCategoryId, 'All'> {
  const s = String(raw || '').trim().toLowerCase();
  if (s === 'apps' || s === 'app' || s === 'application') return 'Apps';
  if (s === 'tools' || s === 'tool') return 'Tools';
  if (s === 'wallpapers' || s === 'wallpaper' || s === 'themes' || s === 'theme') return 'Wallpapers';
  if (s === 'utilities' || s === 'utility') return 'Utilities';
  if (s === 'demonstration' || s === 'demo') return 'Demonstration';
  return 'Homebrew';
}

export function mergeStoreCatalogItems(
  existing: StoreCatalogItem[],
  incoming: StoreCatalogItem[],
): { items: StoreCatalogItem[]; addedCount: number; updatedCount: number } {
  const merged = [...existing];
  const byId = new Map<string, number>();
  for (let i = 0; i < merged.length; i += 1) {
    byId.set(merged[i].id.toUpperCase(), i);
  }

  let addedCount = 0;
  let updatedCount = 0;
  for (const item of incoming) {
    if (!item.id || !item.title) continue;
    const key = item.id.toUpperCase();
    const pos = byId.get(key);
    if (pos !== undefined) {
      merged[pos] = item;
      updatedCount += 1;
    } else if (merged.length < MAX_STORE_ITEMS) {
      byId.set(key, merged.length);
      merged.push(item);
      addedCount += 1;
    }
  }
  return { items: merged, addedCount, updatedCount };
}

export function mergeStoreCatalogJson(
  existing: StoreCatalogItem[],
  jsonText: string,
  sourceLabel = 'Custom JSON Store Feed',
): { items: StoreCatalogItem[]; addedCount: number; updatedCount: number; error?: string } {
  let parsed: unknown;
  try {
    parsed = JSON.parse(jsonText);
  } catch {
    return { items: existing, addedCount: 0, updatedCount: 0, error: 'Invalid JSON syntax' };
  }

  if (!parsed || typeof parsed !== 'object') {
    return { items: existing, addedCount: 0, updatedCount: 0, error: 'Catalog root must be an object' };
  }
  const obj = parsed as Record<string, unknown>;
  const rawList = Array.isArray(obj.items) ? obj.items : Array.isArray(obj.packages) ? obj.packages : null;
  if (!rawList) {
    return { items: existing, addedCount: 0, updatedCount: 0, error: 'Manifest must contain items[] or packages[]' };
  }

  const normalized: StoreCatalogItem[] = [];
  for (let i = 0; i < rawList.length; i += 1) {
    const entry = rawList[i];
    if (!entry || typeof entry !== 'object') continue;
    const rec = entry as Record<string, unknown>;
    const id = String(rec.id || rec.titleId || `FEED_ITEM_${i + 1}`).trim();
    const title = String(rec.title || '').trim();
    if (!id || !title) continue;
    const pal = STORE_PALETTE[i % STORE_PALETTE.length];
    const cat = normalizeCategory(rec.category ?? rec.contentType);
    const url = String(rec.packageUrl || '').trim();
    const fmtRaw = String(rec.packageFormat || '').toUpperCase();
    const packageFormat: StorePackageFormat =
      fmtRaw === 'ZIP' ? 'ZIP' : fmtRaw === 'THEME' ? 'THEME' : url ? 'PKG' : 'DEMO';

    normalized.push({
      id,
      title,
      subtitle: String(rec.subtitle || `${cat} Package`).trim(),
      category: cat,
      version: String(rec.version || '1.0.0').trim(),
      compatibility: String(rec.compatibility || 'CFW / HEN').trim(),
      sizeBytes: Math.max(0, Number(rec.sizeBytes) || 16 * 1024 * 1024),
      license: String(rec.license || 'Verified Feed').trim(),
      sourceAttribution: String(rec.sourceAttribution || sourceLabel).trim(),
      origin: url ? 'REMOTE' : 'MERGED',
      packageFormat,
      packageUrl: url,
      sha256: String(rec.sha256 || '').trim(),
      artworkUrl: typeof rec.artworkUrl === 'string' ? rec.artworkUrl : undefined,
      accentA: pal[0],
      accentB: pal[1],
      catalogTag: sourceLabel,
    });
  }

  const res = mergeStoreCatalogItems(existing, normalized);
  return { ...res };
}

export function queryStoreCatalogPaged(
  allItems: StoreCatalogItem[],
  category: StoreCategoryId,
  searchQuery: string,
  page: number,
  pageSize: number,
): PagedStoreResult {
  const countsByCategory: Record<Exclude<StoreCategoryId, 'All'>, number> = {
    Homebrew: 0,
    Apps: 0,
    Tools: 0,
    Wallpapers: 0,
    Utilities: 0,
    Demonstration: 0,
  };

  const q = searchQuery.trim().toLowerCase();
  const filtered: StoreCatalogItem[] = [];

  for (let i = 0; i < allItems.length; i += 1) {
    const it = allItems[i];
    countsByCategory[it.category] += 1;
    if (category !== 'All' && it.category !== category) continue;
    if (
      q &&
      !it.title.toLowerCase().includes(q) &&
      !it.subtitle.toLowerCase().includes(q) &&
      !it.id.toLowerCase().includes(q) &&
      !it.category.toLowerCase().includes(q) &&
      !it.sourceAttribution.toLowerCase().includes(q) &&
      !it.packageFormat.toLowerCase().includes(q)
    ) {
      continue;
    }
    filtered.push(it);
  }

  const safeSize = Math.max(1, pageSize);
  const totalFiltered = filtered.length;
  const totalPages = Math.max(1, Math.ceil(totalFiltered / safeSize));
  const safePage = Math.max(0, Math.min(page, totalPages - 1));
  const startIndex = safePage * safeSize;
  const endIndex = Math.min(totalFiltered, startIndex + safeSize);

  return {
    items: filtered.slice(startIndex, endIndex),
    totalFiltered,
    totalPages,
    safePage,
    startIndex,
    endIndex,
    countsByCategory,
  };
}

export function createSimDownloadJob(
  existing: SimDownloadJob[],
  item: StoreCatalogItem,
  nextJobId: number,
  networkOnline: boolean,
): { jobs: SimDownloadJob[]; created?: SimDownloadJob; duplicate?: boolean; reason?: string } {
  if (!item.packageUrl && item.origin === 'DEMO') {
    return {
      jobs: existing,
      reason: 'Local [DEMO] entry has no packageUrl — use Apply Wallpaper or merge a JSON feed with packageUrl.',
    };
  }

  const already = existing.find(
    (j) =>
      j.itemId === item.id &&
      j.state !== 'Completed' &&
      j.state !== 'Cancelled',
  );
  if (already) {
    return { jobs: existing, duplicate: true, created: already };
  }

  const activeList =
    existing.length >= MAX_DOWNLOAD_JOBS
      ? existing.filter((j) => j.state !== 'Completed' && j.state !== 'Cancelled')
      : existing;

  const job: SimDownloadJob = {
    jobId: nextJobId,
    itemId: item.id,
    title: item.title,
    category: item.category,
    packageFormat: item.packageFormat,
    sourceUrl: item.packageUrl,
    totalBytes: Math.max(1024 * 1024, item.sizeBytes),
    downloadedBytes: 0,
    speedBytesPerSec: 0,
    etaSeconds: 0,
    state: networkOnline ? 'Queued' : 'Paused',
    supportsRange206: true,
    resumedFromPartial: false,
    interruptedByDisconnect: !networkOnline,
    sha256Verified: false,
    accentA: item.accentA,
    accentB: item.accentB,
    errorDetail: networkOnline ? undefined : 'Queued offline — waiting for connection to auto-start',
  };

  return { jobs: [job, ...activeList], created: job };
}

export function tickSimDownloads(
  jobs: SimDownloadJob[],
  networkOnline: boolean,
  elapsedMs: number,
  maxConcurrent = 3,
  totalBandwidthBytesPerSec = 54 * 1024 * 1024,
): SimDownloadJob[] {
  if (jobs.length === 0) return jobs;
  const dtSec = Math.max(0.05, Math.min(2.0, elapsedMs / 1000));

  if (!networkOnline) {
    let anyChanged = false;
    const paused = jobs.map((j) => {
      if (j.state === 'Downloading' || j.state === 'Queued' || j.state === 'Verifying') {
        anyChanged = true;
        return {
          ...j,
          state: 'Paused' as SimDownloadState,
          interruptedByDisconnect: true,
          speedBytesPerSec: 0,
          etaSeconds: 0,
          errorDetail: 'Connection lost — .part saved for HTTP 206 auto-resume',
        };
      }
      return j;
    });
    return anyChanged ? paused : jobs;
  }

  // Online: auto-resume disconnect-interrupted jobs and advance up to maxConcurrent lanes
  const next = jobs.map((j) => {
    if (j.state === 'Paused' && j.interruptedByDisconnect) {
      return {
        ...j,
        state: 'Queued' as SimDownloadState,
        interruptedByDisconnect: false,
        resumedFromPartial: j.downloadedBytes > 0,
        errorDetail: undefined,
      };
    }
    return { ...j };
  });

  // Promote Queued -> Downloading up to maxConcurrent
  let activeCount = next.filter((j) => j.state === 'Downloading' || j.state === 'Verifying').length;
  for (let i = next.length - 1; i >= 0 && activeCount < maxConcurrent; i -= 1) {
    if (next[i].state === 'Queued') {
      next[i].state = 'Downloading';
      activeCount += 1;
    }
  }

  const downloadingCount = next.filter((j) => j.state === 'Downloading').length;
  const perLaneSpeed = downloadingCount > 0 ? Math.floor(totalBandwidthBytesPerSec / downloadingCount) : 0;

  for (let i = 0; i < next.length; i += 1) {
    const j = next[i];
    if (j.state === 'Verifying') {
      j.state = 'Completed';
      j.speedBytesPerSec = 0;
      j.etaSeconds = 0;
      j.sha256Verified = true;
      j.errorDetail = undefined;
      continue;
    }
    if (j.state === 'Downloading') {
      const stepBytes = Math.max(64 * 1024, Math.floor(perLaneSpeed * dtSec));
      const updatedBytes = Math.min(j.totalBytes, j.downloadedBytes + stepBytes);
      j.downloadedBytes = updatedBytes;
      if (updatedBytes >= j.totalBytes) {
        j.state = 'Verifying';
        j.speedBytesPerSec = 0;
        j.etaSeconds = 0;
      } else {
        j.speedBytesPerSec = perLaneSpeed;
        j.etaSeconds = Math.ceil((j.totalBytes - updatedBytes) / Math.max(1, perLaneSpeed));
      }
    }
  }

  return next;
}

export function togglePauseSimDownload(
  jobs: SimDownloadJob[],
  jobId: number,
  networkOnline: boolean,
): SimDownloadJob[] {
  return jobs.map((j) => {
    if (j.jobId !== jobId) return j;
    if (j.state === 'Downloading' || j.state === 'Queued') {
      return {
        ...j,
        state: 'Paused',
        interruptedByDisconnect: false,
        speedBytesPerSec: 0,
        etaSeconds: 0,
        errorDetail: 'Paused by user (.part preserved)',
      };
    }
    if (j.state === 'Paused' || j.state === 'Failed') {
      return {
        ...j,
        state: networkOnline ? 'Queued' : 'Paused',
        interruptedByDisconnect: !networkOnline,
        resumedFromPartial: j.downloadedBytes > 0,
        errorDetail: networkOnline ? undefined : 'Waiting for network to resume via HTTP 206',
      };
    }
    return j;
  });
}

export function cancelSimDownload(jobs: SimDownloadJob[], jobId: number): SimDownloadJob[] {
  return jobs.map((j) =>
    j.jobId === jobId
      ? {
          ...j,
          state: 'Cancelled',
          downloadedBytes: 0,
          speedBytesPerSec: 0,
          etaSeconds: 0,
          interruptedByDisconnect: false,
          errorDetail: 'Cancelled — .part staging deleted',
        }
      : j,
  );
}

export function clearFinishedSimDownloads(jobs: SimDownloadJob[]): SimDownloadJob[] {
  return jobs.filter((j) => j.state !== 'Completed' && j.state !== 'Cancelled');
}

export function summarizeSimDownloads(jobs: SimDownloadJob[]): {
  activeCount: number;
  pausedCount: number;
  completedCount: number;
  totalSpeedBytesPerSec: number;
} {
  let activeCount = 0;
  let pausedCount = 0;
  let completedCount = 0;
  let totalSpeedBytesPerSec = 0;
  for (const j of jobs) {
    if (j.state === 'Downloading' || j.state === 'Queued' || j.state === 'Verifying') {
      activeCount += 1;
      totalSpeedBytesPerSec += j.speedBytesPerSec;
    } else if (j.state === 'Paused') {
      pausedCount += 1;
    } else if (j.state === 'Completed') {
      completedCount += 1;
    }
  }
  return { activeCount, pausedCount, completedCount, totalSpeedBytesPerSec };
}

export function formatTransferSpeed(bytesPerSec: number): string {
  if (bytesPerSec <= 0) return '0 B/s';
  if (bytesPerSec >= 1024 * 1024) return `${(bytesPerSec / (1024 * 1024)).toFixed(1)} MB/s`;
  if (bytesPerSec >= 1024) return `${Math.round(bytesPerSec / 1024)} KB/s`;
  return `${bytesPerSec} B/s`;
}

export function formatEta(seconds: number): string {
  if (seconds <= 0) return '—';
  if (seconds < 60) return `${seconds}s`;
  const m = Math.floor(seconds / 60);
  const s = seconds % 60;
  return `${m}m ${s}s`;
}
