import React, { useEffect, useMemo, useRef, useState } from 'react';
import {
  AlertTriangle,
  CheckCircle2,
  ChevronLeft,
  ChevronRight,
  Cpu,
  Database,
  Disc,
  Download,
  Folder,
  FolderPlus,
  Gamepad2,
  Grid3x3,
  HardDrive,
  Home,
  Image as ImageIcon,
  Languages,
  Layers,
  Monitor,
  Package,
  Pause,
  Play,
  RotateCcw,
  Settings,
  ShieldCheck,
  ShoppingBag,
  Sparkles,
  Star,
  Trash2,
  Wifi,
  WifiOff,
  X,
} from 'lucide-react';
import { flattenJsonStrings } from '../utils/nexusManifest';
import {
  BUILTIN_EXPANSION_PACKS,
  BuiltinPackId,
  FilterMode,
  INITIAL_SAMPLE_GAMES,
  LibraryPresetSize,
  MergedSourceSummary,
  PreviewGame,
  RegionFilter,
  SortMode,
  SourceScope,
  estimatePs3MemoryBudget,
  generateMassiveLibraryPack,
  mergeBuiltinExpansionPack,
  parseAndMergeLibraryJson,
} from '../utils/largeLibraryEngine';
import {
  INITIAL_STORE_ITEMS,
  STORE_EXPANSION_PACKS,
  SimDownloadJob,
  StoreCatalogItem,
  StoreCategoryId,
  StoreExpansionPackId,
  WallpaperThemeSpec,
  buildStoreExpansionPack,
  cancelSimDownload,
  clearFinishedSimDownloads,
  createSimDownloadJob,
  formatEta,
  formatTransferSpeed,
  mergeStoreCatalogItems,
  mergeStoreCatalogJson,
  queryStoreCatalogPaged,
  summarizeSimDownloads,
  tickSimDownloads,
  togglePauseSimDownload,
} from '../utils/storeCatalogEngine';

type SectionId =
  | 'home'
  | 'store'
  | 'free_play'
  | 'my_games'
  | 'downloads'
  | 'pkg_center'
  | 'disc_center'
  | 'file_manager'
  | 'system_center'
  | 'settings';

type PresetId = 'nexus_blue' | 'cyberpunk_purple' | 'ps5_dark' | 'neon_red' | 'custom';
type BgStyleId = 'obsidian' | 'carbon' | 'grid';
type NavCategoryId = 'main' | 'library' | 'tools';

interface ThemeValues {
  preset: PresetId;
  primary: string;
  secondary: string;
  bgTop: string;
  bgBottom: string;
  panelBg: string;
  border: string;
  bgStyle: BgStyleId;
  brightness: number;
  animIntensity: number;
  uiSfx: boolean;
}

const PRESETS: Record<PresetId, Omit<ThemeValues, 'brightness' | 'animIntensity' | 'uiSfx'>> = {
  nexus_blue: {
    preset: 'nexus_blue',
    primary: '#00D4FF',
    secondary: '#8B5CF6',
    bgTop: '#050814',
    bgBottom: '#0E0F24',
    panelBg: 'rgba(13, 18, 36, 0.86)',
    border: '#32487A',
    bgStyle: 'obsidian',
  },
  cyberpunk_purple: {
    preset: 'cyberpunk_purple',
    primary: '#C052FF',
    secondary: '#00E0FF',
    bgTop: '#0A0514',
    bgBottom: '#1C0A2C',
    panelBg: 'rgba(22, 12, 42, 0.88)',
    border: '#683A98',
    bgStyle: 'grid',
  },
  ps5_dark: {
    preset: 'ps5_dark',
    primary: '#60A5FA',
    secondary: '#E2E8F0',
    bgTop: '#06080D',
    bgBottom: '#0F1522',
    panelBg: 'rgba(16, 22, 34, 0.85)',
    border: '#40526E',
    bgStyle: 'carbon',
  },
  neon_red: {
    preset: 'neon_red',
    primary: '#F43F5E',
    secondary: '#FB923C',
    bgTop: '#0E0509',
    bgBottom: '#200A12',
    panelBg: 'rgba(28, 12, 18, 0.88)',
    border: '#88344A',
    bgStyle: 'obsidian',
  },
  custom: {
    preset: 'custom',
    primary: '#10B981',
    secondary: '#00D4FF',
    bgTop: '#050912',
    bgBottom: '#0D1C26',
    panelBg: 'rgba(12, 24, 34, 0.88)',
    border: '#2B5B6C',
    bgStyle: 'grid',
  },
};

const SWATCH_COLORS = [
  '#00D4FF',
  '#8B5CF6',
  '#60A5FA',
  '#F43F5E',
  '#22D3EE',
  '#EC4899',
  '#10B981',
  '#F59E0B',
];

const SAMPLE_MERGE_JSON_SNIPPET = JSON.stringify(
  {
    catalogName: 'Custom Retro & Homebrew Feed',
    items: [
      {
        titleId: 'HBUS99001',
        title: 'PS3 RSX Shader Benchmark 60FPS',
        region: 'USA',
        sizeGb: 0.4,
        genreTag: 'BENCHMARK',
        locationLabel: 'USB001 Homebrew',
      },
      {
        titleId: 'HBEU99002',
        title: 'Retro Engine SDL2 Port Collection',
        region: 'EUR',
        sizeGb: 1.9,
        genreTag: 'OPEN SOURCE',
        locationLabel: 'HDD0 OpenSource',
      },
    ],
  },
  null,
  2,
);

const SECTIONS: Array<{
  id: SectionId;
  locKey: string;
  category: NavCategoryId;
  implemented: boolean;
  targetMilestone: string;
  Icon: React.ComponentType<{ className?: string }>;
}> = [
  { id: 'home', locKey: 'nav.home', category: 'main', implemented: true, targetMilestone: 'Milestone 02', Icon: Home },
  { id: 'store', locKey: 'nav.store', category: 'main', implemented: true, targetMilestone: 'Milestone 03+', Icon: ShoppingBag },
  { id: 'free_play', locKey: 'nav.free_play', category: 'main', implemented: true, targetMilestone: 'Milestone 03', Icon: Sparkles },
  { id: 'my_games', locKey: 'nav.my_games', category: 'library', implemented: true, targetMilestone: 'Milestone 02', Icon: Gamepad2 },
  { id: 'downloads', locKey: 'nav.downloads', category: 'library', implemented: true, targetMilestone: 'Milestone 04+', Icon: Download },
  { id: 'pkg_center', locKey: 'nav.pkg_center', category: 'library', implemented: true, targetMilestone: 'Milestone 04', Icon: Package },
  { id: 'disc_center', locKey: 'nav.disc_center', category: 'library', implemented: false, targetMilestone: 'Milestone 04+', Icon: Disc },
  { id: 'file_manager', locKey: 'nav.file_manager', category: 'tools', implemented: false, targetMilestone: 'Milestone 04+', Icon: Folder },
  { id: 'system_center', locKey: 'nav.system_center', category: 'tools', implemented: true, targetMilestone: 'Milestone 04', Icon: Cpu },
  { id: 'settings', locKey: 'nav.settings', category: 'tools', implemented: true, targetMilestone: 'Milestone 02', Icon: Settings },
];

const NAV_GROUPS: Array<{ id: NavCategoryId; locKey: string }> = [
  { id: 'main', locKey: 'nav.cat_main' },
  { id: 'library', locKey: 'nav.cat_library' },
  { id: 'tools', locKey: 'nav.cat_tools' },
];

function formatSize(bytes: number): string {
  const gb = bytes / 1024 ** 3;
  return `${gb.toFixed(1)} GB`;
}

interface FreePlayCatalogItem {
  id: string;
  title: string;
  subtitle: string;
  category:
    | 'native_homebrew'
    | 'verified_free_to_play'
    | 'public_domain'
    | 'open_source'
    | 'browser_based'
    | 'streaming_service';
  executionMethod:
    | 'native_executable'
    | 'requires_installation'
    | 'requires_disc'
    | 'requires_external_service'
    | 'catalog_entry_only'
    | 'not_currently_supported';
  license: string;
  origin: string;
  compatibility: string;
  supportNotice: string;
  description: string;
}

type FreePlayCatFilter = 'all' | FreePlayCatalogItem['category'];

const STORE_CATS: Array<{ id: StoreCategoryId; label: string; locKey?: string }> = [
  { id: 'All', label: 'All', locKey: 'store.cat_all' },
  { id: 'Homebrew', label: 'Homebrew', locKey: 'store.cat_homebrew' },
  { id: 'Apps', label: 'Apps', locKey: 'store.cat_apps' },
  { id: 'Tools', label: 'Tools' },
  { id: 'Wallpapers', label: 'Wallpapers', locKey: 'store.cat_wallpapers' },
  { id: 'Utilities', label: 'Utilities', locKey: 'store.cat_utilities' },
  { id: 'Demonstration', label: 'Demo', locKey: 'store.cat_demo' },
];

const DOWNLOAD_STORAGE_KEY = 'nexus_sim_downloads_v1';

const SAMPLE_STORE_JSON_SNIPPET = JSON.stringify(
  {
    catalogName: 'Community PS3 Homebrew & Wallpapers Feed',
    items: [
      {
        id: 'FEED_HB_ASTEROIDS',
        title: 'RSX Asteroids 60FPS',
        subtitle: 'Open-Source Vector Shooter PKG',
        category: 'Homebrew',
        version: '1.4.0',
        sizeBytes: 42 * 1024 * 1024,
        license: 'MIT',
        packageFormat: 'PKG',
        packageUrl: 'https://repo.nexus-homebrew.example/pkgs/rsx_asteroids_1.4.0.pkg',
        sha256: 'deadbeef0123456789abcdef0123456789abcdef0123456789abcdef01234567',
      },
      {
        id: 'FEED_APP_SAVEKEY',
        title: 'SaveData Hash Utility',
        subtitle: 'PS3 Save Directory Verification Tool',
        category: 'Tools',
        version: '2.0.1',
        sizeBytes: 14 * 1024 * 1024,
        license: 'GPL-3.0',
        packageFormat: 'PKG',
        packageUrl: 'https://repo.nexus-homebrew.example/tools/savedata_hash_2.0.1.pkg',
      },
    ],
  },
  null,
  2,
);

function loadPersistedDownloads(): SimDownloadJob[] {
  if (typeof window === 'undefined') return [];
  try {
    const raw = window.localStorage.getItem(DOWNLOAD_STORAGE_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    if (!Array.isArray(parsed)) return [];
    return parsed.map((job: SimDownloadJob) => {
      if (job.state === 'Downloading' || job.state === 'Queued' || job.state === 'Verifying') {
        return {
          ...job,
          state: 'Paused',
          interruptedByDisconnect: true,
          speedBytesPerSec: 0,
          etaSeconds: 0,
          errorDetail: 'Restored .part progress — auto-resuming via HTTP 206 when online',
        };
      }
      return job;
    });
  } catch {
    return [];
  }
}

const FREE_PLAY_CATS: Array<{ id: FreePlayCatFilter; locKey: string }> = [
  { id: 'all', locKey: 'free_play.cat_all' },
  { id: 'native_homebrew', locKey: 'free_play.cat_homebrew' },
  { id: 'verified_free_to_play', locKey: 'free_play.cat_f2p' },
  { id: 'public_domain', locKey: 'free_play.cat_public_domain' },
  { id: 'open_source', locKey: 'free_play.cat_open_source' },
  { id: 'browser_based', locKey: 'free_play.cat_browser' },
  { id: 'streaming_service', locKey: 'free_play.cat_streaming' },
];

function formatCompactBytes(bytes: number): string {
  if (bytes >= 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
  if (bytes >= 1024) return `${Math.round(bytes / 1024)} KB`;
  return `${bytes} B`;
}

function getExecMethodLocKey(method: FreePlayCatalogItem['executionMethod']): string {
  switch (method) {
    case 'native_executable':
      return 'free_play.exec_native';
    case 'requires_installation':
      return 'free_play.exec_install';
    case 'requires_disc':
      return 'free_play.exec_disc';
    case 'requires_external_service':
      return 'free_play.exec_external';
    case 'catalog_entry_only':
      return 'free_play.exec_catalog';
    default:
      return 'free_play.exec_unsupported';
  }
}

type PkgFilterId = 'all' | 'usb' | 'hdd' | 'valid' | 'issues';
type PkgSortId = 'name' | 'size' | 'source';
type PkgViewId = 'browser' | 'details' | 'history';
type SimFirmwareId = 'cfw_cobra' | 'cfw_standard' | 'hen';

interface SimPkgItem {
  id: string;
  fileName: string;
  sourceLabel: 'USB000' | 'HDD0/packages';
  contentId: string;
  titleId: string;
  revisionLabel: string;
  kindLocKey: string;
  sizeBytes: number;
  valid: boolean;
  validationLocKey: string;
  sha256Computed: boolean;
  sha256Preview: string;
}

interface SimPkgHistoryRow {
  id: string;
  fileName: string;
  titleId: string;
  outcome: 'Completed' | 'Failed';
  detail: string;
}

const INITIAL_SIM_PKGS: SimPkgItem[] = [
  {
    id: 'PKG_NEXUS_HB',
    fileName: 'NEXUS.pkg',
    sourceLabel: 'USB000',
    contentId: 'UP0001-NEXUS0001_00-0000000000000001',
    titleId: 'NEXUS0001',
    revisionLabel: 'Debug PKG (0x0000)',
    kindLocKey: 'pkg_center.kind_ps3_app',
    sizeBytes: 4.8 * 1024 * 1024,
    valid: true,
    validationLocKey: 'pkg_center.val_valid',
    sha256Computed: false,
    sha256Preview: '419ba502...c53821f',
  },
  {
    id: 'PKG_SYS_TOOL',
    fileName: 'homebrew_checksum_tool.pkg',
    sourceLabel: 'HDD0/packages',
    contentId: 'HB0000-HBTOOL001_00-0000000000000001',
    titleId: 'HBTOOL001',
    revisionLabel: 'Debug PKG (0x0000)',
    kindLocKey: 'pkg_center.kind_ps3_app',
    sizeBytes: 2.1 * 1024 * 1024,
    valid: true,
    validationLocKey: 'pkg_center.val_valid',
    sha256Computed: true,
    sha256Preview: 'a75d2088...1d138c49',
  },
  {
    id: 'PKG_CORRUPT_SAMPLE',
    fileName: 'corrupt_truncated_sample.pkg',
    sourceLabel: 'USB000',
    contentId: '—',
    titleId: '—',
    revisionLabel: 'Unknown Revision',
    kindLocKey: 'pkg_center.kind_unknown',
    sizeBytes: 128 * 1024,
    valid: false,
    validationLocKey: 'pkg_center.val_truncated',
    sha256Computed: false,
    sha256Preview: '—',
  },
];

/** Procedural PS3 Box Art Renderer matching native ImageLoader + RSX card art */
function CoverArtCard({
  titleId,
  title,
  region,
  accentA,
  accentB,
  genreTag,
  focused,
  size = 'md',
}: {
  titleId: string;
  title: string;
  region: string;
  accentA: string;
  accentB: string;
  genreTag?: string;
  focused?: boolean;
  size?: 'sm' | 'md' | 'lg';
}) {
  const heightCls = size === 'lg' ? 'h-48 w-36' : size === 'sm' ? 'h-24 w-20' : 'h-36 w-28';
  return (
    <div
      className={`relative shrink-0 overflow-hidden rounded-xl border transition-all duration-300 ${heightCls}`}
      style={{
        borderColor: focused ? accentA : 'rgba(148, 163, 184, 0.25)',
        background: `radial-gradient(circle at 75% 22%, ${accentA}55 0%, transparent 55%), linear-gradient(155deg, ${accentB} 0%, #070B18 100%)`,
        boxShadow: focused
          ? `0 16px 34px -8px rgba(0,0,0,0.85), 0 0 22px ${accentA}55`
          : '0 8px 18px -6px rgba(0,0,0,0.65)',
      }}
    >
      {/* Top PS3 Spine Accent Strip */}
      <div
        className="flex items-center justify-between px-2 py-1 text-[9px] font-mono font-bold tracking-wider text-white/95"
        style={{ backgroundColor: 'rgba(5, 8, 20, 0.72)', borderBottom: `1px solid ${accentA}66` }}
      >
        <span>PS3</span>
        <span style={{ color: accentA }}>{region}</span>
      </div>

      {/* Geometric Neon Emblem */}
      <div className="pointer-events-none absolute inset-0 flex items-center justify-center">
        <div
          className="h-16 w-16 rotate-45 rounded-xl border opacity-30"
          style={{ borderColor: accentA, boxShadow: `inset 0 0 18px ${accentA}66` }}
        />
        <div
          className="absolute h-10 w-10 rounded-full border opacity-45"
          style={{ borderColor: '#FFFFFF' }}
        />
      </div>

      {/* Scanline / Sheen Overlay */}
      <div
        className="pointer-events-none absolute inset-0 opacity-20"
        style={{
          backgroundImage:
            'repeating-linear-gradient(to bottom, rgba(255,255,255,0.12) 0px, rgba(255,255,255,0.12) 1px, transparent 1px, transparent 4px)',
        }}
      />

      {/* Bottom Title & TitleID Ribbon */}
      <div className="absolute inset-x-0 bottom-0 bg-gradient-to-t from-slate-950 via-slate-950/90 to-transparent p-2.5 pt-6">
        {genreTag && (
          <div className="truncate font-mono text-[8px] font-semibold tracking-widest text-slate-300/80">
            {genreTag}
          </div>
        )}
        <div className="truncate font-display text-xs font-bold leading-tight text-white">
          {title}
        </div>
        <div className="mt-0.5 font-mono text-[9px] font-semibold" style={{ color: accentA }}>
          {titleId}
        </div>
      </div>
    </div>
  );
}

interface NexusPreviewSimulatorProps {
  enJsonText: string;
  arJsonText: string;
  demoStoreJsonText: string;
  freePlayDemoJsonText: string;
}

export function NexusPreviewSimulator({
  enJsonText,
  arJsonText,
  demoStoreJsonText,
  freePlayDemoJsonText,
}: NexusPreviewSimulatorProps) {
  const enDict = useMemo(() => {
    try {
      return flattenJsonStrings(JSON.parse(enJsonText));
    } catch {
      return {};
    }
  }, [enJsonText]);

  const arDict = useMemo(() => {
    try {
      return flattenJsonStrings(JSON.parse(arJsonText));
    } catch {
      return {};
    }
  }, [arJsonText]);

  const [storeCatalogItems, setStoreCatalogItems] = useState<StoreCatalogItem[]>(() => {
    try {
      const parsed = JSON.parse(demoStoreJsonText);
      const fromDemo = Array.isArray(parsed?.items) ? parsed.items : [];
      if (fromDemo.length > 0) {
        const res = mergeStoreCatalogJson(INITIAL_STORE_ITEMS, demoStoreJsonText, 'Local Demo Store');
        // Keep INITIAL_STORE_ITEMS rich metadata (like wallpaperTheme/packageUrl) prioritized
        return mergeStoreCatalogItems(res.items, INITIAL_STORE_ITEMS).items;
      }
    } catch {
      // Fallback cleanly to built-in catalog items
    }
    return INITIAL_STORE_ITEMS;
  });
  const [storeLoadedPacks, setStoreLoadedPacks] = useState<StoreExpansionPackId[]>([]);
  const [storeSources, setStoreSources] = useState<Array<{ id: string; label: string; added: number; total: number }>>([]);
  const [storeMergeModalOpen, setStoreMergeModalOpen] = useState<boolean>(false);
  const [storeMergeTag, setStoreMergeTag] = useState<string>('Custom JSON Store Feed');
  const [storeMergeJson, setStoreMergeJson] = useState<string>(SAMPLE_STORE_JSON_SNIPPET);
  const [storeMergeError, setStoreMergeError] = useState<string | null>(null);
  const [activeWallpaperLabel, setActiveWallpaperLabel] = useState<string | null>(null);

  const [downloadJobs, setDownloadJobs] = useState<SimDownloadJob[]>(loadPersistedDownloads);
  const nextJobIdRef = useRef<number>(
    downloadJobs.reduce((max, j) => Math.max(max, j.jobId), 0) + 1,
  );

  const freePlayItems = useMemo<FreePlayCatalogItem[]>(() => {
    try {
      const parsed = JSON.parse(freePlayDemoJsonText) as { items?: FreePlayCatalogItem[] };
      return Array.isArray(parsed.items) ? parsed.items : [];
    } catch {
      return [];
    }
  }, [freePlayDemoJsonText]);

  const [lang, setLang] = useState<'en' | 'ar'>('en');
  const [section, setSection] = useState<SectionId>('home');
  const [resolution, setResolution] = useState<'1080p' | '720p'>('1080p');
  const [overscanSafe, setOverscanSafe] = useState<boolean>(false);
  const [contextOpen, setContextOpen] = useState<boolean>(false);
  const [showEmptyLibrary, setShowEmptyLibrary] = useState<boolean>(false);
  const [simNetworkOnline, setSimNetworkOnline] = useState<boolean>(false);

  const [toast, setToast] = useState<{ text: string; key: number } | null>(null);

  const [storeCat, setStoreCat] = useState<StoreCategoryId>('All');
  const [storeSearch, setStoreSearch] = useState<string>('');
  const [storePage, setStorePage] = useState<number>(0);
  const [selectedStoreId, setSelectedStoreId] = useState<string>('NX_HB_NEON_VECTOR');
  const [storeDetailId, setStoreDetailId] = useState<string | null>(null);

  const [freePlayCat, setFreePlayCat] = useState<FreePlayCatFilter>('all');
  const [selectedFreePlayId, setSelectedFreePlayId] = useState<string>('FP_HB_TEST_CARD');
  const [freePlayDetailId, setFreePlayDetailId] = useState<string | null>(null);

  const [simFirmware, setSimFirmware] = useState<SimFirmwareId>('hen');
  const [pkgItems, setPkgItems] = useState<SimPkgItem[]>(INITIAL_SIM_PKGS);
  const [pkgView, setPkgView] = useState<PkgViewId>('browser');
  const [pkgFilter, setPkgFilter] = useState<PkgFilterId>('all');
  const [pkgSort, setPkgSort] = useState<PkgSortId>('name');
  const [selectedPkgId, setSelectedPkgId] = useState<string>('PKG_NEXUS_HB');
  const [pkgModal, setPkgModal] = useState<{
    open: boolean;
    phase: 'confirming' | 'completed' | 'unsupported';
    pkgId: string;
    message: string;
  } | null>(null);
  const [pkgHistory, setPkgHistory] = useState<SimPkgHistoryRow[]>([
    {
      id: 'H_INIT_1',
      fileName: 'homebrew_checksum_tool.pkg',
      titleId: 'HBTOOL001',
      outcome: 'Completed',
      detail: 'Staged to /dev_hdd0/packages & SHA-256 verified',
    },
  ]);

  const [theme, setTheme] = useState<ThemeValues>({
    ...PRESETS.nexus_blue,
    brightness: 100,
    animIntensity: 75,
    uiSfx: true,
  });

  const [libraryPreset, setLibraryPreset] = useState<LibraryPresetSize>('sample');
  const [games, setGames] = useState<PreviewGame[]>(INITIAL_SAMPLE_GAMES);
  const [mergedSources, setMergedSources] = useState<MergedSourceSummary[]>([]);
  const [selectedTitleId, setSelectedTitleId] = useState<string>('BLUS30001');
  const [homeShelfIdx, setHomeShelfIdx] = useState<number>(0);
  const [libraryCoverflow, setLibraryCoverflow] = useState<boolean>(false);
  const [filterMode, setFilterMode] = useState<FilterMode>('All');
  const [regionFilter, setRegionFilter] = useState<RegionFilter>('All');
  const [sourceScope, setSourceScope] = useState<SourceScope>('all');
  const [sortMode, setSortMode] = useState<SortMode>('A-Z');
  const [searchQuery, setSearchQuery] = useState<string>('');
  const [libraryPage, setLibraryPage] = useState<number>(1);
  const [mergeModalOpen, setMergeModalOpen] = useState<boolean>(false);
  const [customMergeTag, setCustomMergeTag] = useState<string>('Custom JSON Feed');
  const [customMergeJson, setCustomMergeJson] = useState<string>(SAMPLE_MERGE_JSON_SNIPPET);
  const [customMergeError, setCustomMergeError] = useState<string | null>(null);

  const rtl = lang === 'ar';
  const t = (key: string) => {
    const dict = rtl ? arDict : enDict;
    return dict[key] ?? enDict[key] ?? key;
  };

  useEffect(() => {
    if (!toast) return;
    const id = window.setTimeout(() => setToast(null), 2600);
    return () => window.clearTimeout(id);
  }, [toast]);

  const showToast = (text: string) => {
    setToast({ text, key: Date.now() });
  };

  // Persist download queue across reloads (preserving .part byte positions)
  useEffect(() => {
    try {
      window.localStorage.setItem(DOWNLOAD_STORAGE_KEY, JSON.stringify(downloadJobs));
    } catch {
      // Ignore storage quota errors in restricted environments
    }
  }, [downloadJobs]);

  // Multi-lane background Download Manager engine (runs across all sections, pauses on disconnect, auto-resumes via HTTP 206)
  const hasTickableDownloads = useMemo(
    () =>
      downloadJobs.some(
        (j) =>
          j.state === 'Downloading' ||
          j.state === 'Queued' ||
          j.state === 'Verifying' ||
          (simNetworkOnline && j.state === 'Paused' && j.interruptedByDisconnect),
      ),
    [downloadJobs, simNetworkOnline],
  );

  useEffect(() => {
    if (!hasTickableDownloads) return;
    const id = window.setInterval(() => {
      setDownloadJobs((prev) => tickSimDownloads(prev, simNetworkOnline, 250));
    }, 250);
    return () => window.clearInterval(id);
  }, [hasTickableDownloads, simNetworkOnline]);

  const activePresetLocKey = `theme.preset_${theme.preset}`;
  const activeBgLocKey =
    theme.bgStyle === 'obsidian'
      ? 'theme.bg_obsidian'
      : theme.bgStyle === 'carbon'
        ? 'theme.bg_carbon'
        : 'theme.bg_grid';

  const libraryStatsAndFiltered = useMemo(() => {
    if (showEmptyLibrary) {
      return {
        list: [] as PreviewGame[],
        favCount: 0,
        recentCount: 0,
        mergedCount: 0,
      };
    }

    const q = searchQuery.trim().toLowerCase();
    let favCount = 0;
    let recentCount = 0;
    let mergedCount = 0;
    const list: PreviewGame[] = [];

    for (let i = 0; i < games.length; i++) {
      const g = games[i];
      if (g.favorite) favCount++;
      if (g.lastPlayedEpoch > 0) recentCount++;
      if (g.catalogTag) mergedCount++;

      if (filterMode === 'Favorites' && !g.favorite) continue;
      if (filterMode === 'Recent' && g.lastPlayedEpoch === 0) continue;
      if (regionFilter !== 'All' && g.region !== regionFilter) continue;
      if (sourceScope === 'hdd' && !g.locationLabel.startsWith('HDD')) continue;
      if (sourceScope === 'usb' && !g.locationLabel.startsWith('USB')) continue;
      if (sourceScope === 'merged' && !g.catalogTag) continue;

      if (q) {
        const hit =
          g.title.toLowerCase().includes(q) ||
          g.titleId.toLowerCase().includes(q) ||
          (g.catalogTag ? g.catalogTag.toLowerCase().includes(q) : false);
        if (!hit) continue;
      }

      list.push(g);
    }

    list.sort((a, b) => {
      if (sortMode === 'Recent') return b.lastPlayedEpoch - a.lastPlayedEpoch;
      if (sortMode === 'Size') return b.sizeBytes - a.sizeBytes;
      return a.title.localeCompare(b.title);
    });

    return { list, favCount, recentCount, mergedCount };
  }, [games, showEmptyLibrary, filterMode, regionFilter, sourceScope, sortMode, searchQuery]);

  const visibleGames = libraryStatsAndFiltered.list;
  const pageSize = 24;
  const totalPages = Math.max(1, Math.ceil(visibleGames.length / pageSize));
  const safeLibraryPage = Math.max(1, Math.min(totalPages, libraryPage));
  const pageStartIndex = visibleGames.length === 0 ? 0 : (safeLibraryPage - 1) * pageSize;
  const pageEndIndex = Math.min(visibleGames.length, pageStartIndex + pageSize);
  const pagedGames = useMemo(
    () => visibleGames.slice(pageStartIndex, pageEndIndex),
    [visibleGames, pageStartIndex, pageEndIndex],
  );

  const memoryBudget = useMemo(
    () => estimatePs3MemoryBudget(showEmptyLibrary ? 0 : games.length),
    [games.length, showEmptyLibrary],
  );

  const applyLibraryPreset = (preset: LibraryPresetSize) => {
    setLibraryPreset(preset);
    setMergedSources([]);
    setShowEmptyLibrary(false);
    setLibraryPage(1);
    setHomeShelfIdx(0);
    setSourceScope('all');
    if (preset === 'sample') {
      setGames(INITIAL_SAMPLE_GAMES);
      setSelectedTitleId(INITIAL_SAMPLE_GAMES[0].titleId);
      showToast('Loaded Sample Library (4 titles)');
    } else if (preset === 'massive_1500') {
      const generated = generateMassiveLibraryPack(1500);
      setGames(generated);
      setSelectedTitleId(generated[0].titleId);
      showToast('Indexed 1,500 multi-drive titles (O(1) Title ID map ready)');
    } else {
      const generated = generateMassiveLibraryPack(5000);
      setGames(generated);
      setSelectedTitleId(generated[0].titleId);
      showToast('Indexed 5,000 multi-drive titles (24 MiB RSX TextureCache LRU)');
    }
  };

  const handleMergeBuiltinPack = (packId: BuiltinPackId) => {
    setShowEmptyLibrary(false);
    const res = mergeBuiltinExpansionPack(games, packId);
    if (res.error) {
      setCustomMergeError(res.error);
      return;
    }
    setGames(res.games);
    setMergedSources((prev) => [res.summary, ...prev]);
    setCustomMergeError(null);
    setLibraryPage(1);
    showToast(
      `Merged ${res.summary.sourceTag}: +${res.summary.addedCount} added, ${res.summary.mergedCount} deduped`,
    );
  };

  const handleMergeCustomJson = () => {
    setShowEmptyLibrary(false);
    const res = parseAndMergeLibraryJson(games, customMergeJson, customMergeTag);
    if (res.error) {
      setCustomMergeError(res.error);
      return;
    }
    setGames(res.games);
    setMergedSources((prev) => [res.summary, ...prev]);
    setCustomMergeError(null);
    setLibraryPage(1);
    showToast(
      `Merged ${res.summary.sourceTag}: +${res.summary.addedCount} added, ${res.summary.mergedCount} deduped`,
    );
  };

  const handleClearMerged = () => {
    setGames((prev) => prev.filter((g) => !g.catalogTag));
    setMergedSources([]);
    setSourceScope('all');
    setLibraryPage(1);
    showToast('Cleared merged catalog entries');
  };

  const applyPreset = (id: PresetId) => {
    const base = PRESETS[id];
    setTheme((prev) => ({ ...prev, ...base }));
    showToast(`${t('toast.theme_updated')}: ${t(`theme.preset_${id}`)}`);
  };

  const cyclePreset = () => {
    const order: PresetId[] = ['nexus_blue', 'cyberpunk_purple', 'ps5_dark', 'neon_red', 'custom'];
    const next = order[(order.indexOf(theme.preset) + 1) % order.length];
    applyPreset(next);
  };

  const toggleLanguage = () => {
    setLang((prev) => {
      const next = prev === 'en' ? 'ar' : 'en';
      const dict = next === 'ar' ? arDict : enDict;
      showToast(dict['toast.lang_updated'] ?? 'Language & layout updated');
      return next;
    });
  };

  const cycleSection = (delta: number) => {
    const idx = SECTIONS.findIndex((s) => s.id === section);
    const next = (idx + delta + SECTIONS.length) % SECTIONS.length;
    setSection(SECTIONS[next].id);
  };

  const toggleFavorite = (titleId: string) => {
    setGames((prev) =>
      prev.map((g) => (g.titleId === titleId ? { ...g, favorite: !g.favorite } : g)),
    );
  };

  const markPlayedAndOpen = (titleId: string) => {
    const nowEpoch = Math.floor(Date.now() / 1000);
    setGames((prev) =>
      prev.map((g) => (g.titleId === titleId ? { ...g, lastPlayedEpoch: nowEpoch } : g)),
    );
    setSelectedTitleId(titleId);
    setSection('my_games');
    showToast(t('home.cta_open'));
  };

  const pagedStore = useMemo(
    () => queryStoreCatalogPaged(storeCatalogItems, storeCat, storeSearch, storePage, 24),
    [storeCatalogItems, storeCat, storeSearch, storePage],
  );

  const dlSummary = useMemo(() => summarizeSimDownloads(downloadJobs), [downloadJobs]);

  const handleLoadStorePack = (packId: StoreExpansionPackId) => {
    const meta = STORE_EXPANSION_PACKS.find((p) => p.id === packId);
    const items = buildStoreExpansionPack(packId);
    const res = mergeStoreCatalogItems(storeCatalogItems, items);
    setStoreCatalogItems(res.items);
    setStoreLoadedPacks((prev) => (prev.includes(packId) ? prev : [...prev, packId]));
    setStoreSources((prev) => [
      {
        id: `${packId}_${Date.now()}`,
        label: meta?.title ?? packId,
        added: res.addedCount,
        total: res.items.length,
      },
      ...prev,
    ]);
    setStorePage(0);
    showToast(`Merged ${meta?.title ?? packId}: +${res.addedCount.toLocaleString()} items`);
  };

  const handleMergeStoreJson = () => {
    const res = mergeStoreCatalogJson(storeCatalogItems, storeMergeJson, storeMergeTag);
    if (res.error) {
      setStoreMergeError(res.error);
      return;
    }
    setStoreCatalogItems(res.items);
    setStoreMergeError(null);
    setStoreSources((prev) => [
      {
        id: `json_${Date.now()}`,
        label: storeMergeTag || 'Custom JSON Store Feed',
        added: res.addedCount,
        total: res.items.length,
      },
      ...prev,
    ]);
    setStorePage(0);
    setStoreMergeModalOpen(false);
    showToast(`Store feed merged: +${res.addedCount} added, ${res.updatedCount} updated`);
  };

  const handleApplyWallpaperTheme = (spec: WallpaperThemeSpec, label?: string) => {
    const bgStyle: BgStyleId =
      spec.bgStyle === 'Deep Carbon'
        ? 'carbon'
        : spec.bgStyle === 'Midnight Grid'
          ? 'grid'
          : 'obsidian';
    setTheme((prev) => ({
      ...prev,
      preset: 'custom',
      primary: spec.primary,
      secondary: spec.secondary,
      bgTop: spec.bgTop,
      bgBottom: spec.bgBottom,
      bgStyle,
    }));
    setActiveWallpaperLabel(label ?? spec.label);
    showToast(`${t('store.wallpaper_applied')}: ${label ?? spec.label}`);
  };

  const handleQueueStoreDownload = (item: StoreCatalogItem) => {
    const nextId = nextJobIdRef.current;
    const res = createSimDownloadJob(downloadJobs, item, nextId, simNetworkOnline);
    if (res.reason) {
      showToast(res.reason);
      return;
    }
    if (res.duplicate) {
      showToast(`Already in Downloads: ${item.title}`);
      return;
    }
    if (res.created) {
      nextJobIdRef.current = nextId + 1;
      setDownloadJobs(res.jobs);
      showToast(
        simNetworkOnline
          ? `Queued high-speed download: ${item.title}`
          : `Queued offline (auto-starts on connect): ${item.title}`,
      );
    }
  };

  const visibleFreePlayItems = useMemo(
    () =>
      freePlayItems.filter((item) =>
        freePlayCat === 'all' ? true : item.category === freePlayCat,
      ),
    [freePlayItems, freePlayCat],
  );

  const visiblePkgItems = useMemo(() => {
    const filtered = pkgItems.filter((item) => {
      if (pkgFilter === 'usb') return item.sourceLabel.startsWith('USB');
      if (pkgFilter === 'hdd') return item.sourceLabel.startsWith('HDD');
      if (pkgFilter === 'valid') return item.valid;
      if (pkgFilter === 'issues') return !item.valid;
      return true;
    });
    return [...filtered].sort((a, b) => {
      if (pkgSort === 'size') return b.sizeBytes - a.sizeBytes;
      if (pkgSort === 'source') return a.sourceLabel.localeCompare(b.sourceLabel);
      return a.fileName.localeCompare(b.fileName);
    });
  }, [pkgItems, pkgFilter, pkgSort]);

  const selectedPkg = pkgItems.find((p) => p.id === selectedPkgId) ?? visiblePkgItems[0] ?? null;

  const compatMatrixRows = useMemo(
    () => [
      { id: 'compat.feat_storage', statusKey: 'compat.avail_supported' },
      { id: 'compat.feat_http', statusKey: 'compat.avail_supported' },
      { id: 'compat.feat_https', statusKey: 'compat.avail_req_dep' },
      { id: 'compat.feat_pkg_validate', statusKey: 'compat.avail_supported' },
      {
        id: 'compat.feat_pkg_stage',
        statusKey: simFirmware === 'hen' ? 'compat.avail_req_hen' : 'compat.avail_supported',
      },
      { id: 'compat.feat_pkg_direct', statusKey: 'compat.avail_unsupported' },
      { id: 'compat.feat_flash_write', statusKey: 'compat.avail_unsupported' },
      {
        id: 'compat.feat_telemetry',
        statusKey: simFirmware === 'hen' ? 'compat.avail_unsupported' : 'compat.avail_req_cfw',
      },
    ],
    [simFirmware],
  );

  const storeDetailItem = storeCatalogItems.find((i) => i.id === storeDetailId) ?? null;
  const freePlayDetailItem = freePlayItems.find((i) => i.id === freePlayDetailId) ?? null;

  const activeSectionMeta = SECTIONS.find((s) => s.id === section) ?? SECTIONS[0];

  const safeHomeShelfIdx = visibleGames.length > 0 ? homeShelfIdx % visibleGames.length : 0;
  const heroGame = visibleGames[safeHomeShelfIdx] ?? null;

  const focusedLibraryIdx = useMemo(() => {
    if (visibleGames.length === 0) return 0;
    const found = visibleGames.findIndex((g) => g.titleId === selectedTitleId);
    return found >= 0 ? found : 0;
  }, [visibleGames, selectedTitleId]);

  const focusedLibraryGame = visibleGames[focusedLibraryIdx] ?? null;

  // OmniDash dynamic ambient spotlight shifts smoothly with the currently focused cover
  const ambientColor = useMemo(() => {
    if (section === 'home' && heroGame) return heroGame.accentA;
    if (section === 'my_games' && focusedLibraryGame) return focusedLibraryGame.accentA;
    if (section === 'store') return theme.secondary;
    if (section === 'downloads') return theme.primary;
    if (section === 'pkg_center') return '#10B981';
    return theme.primary;
  }, [section, heroGame, focusedLibraryGame, theme.primary, theme.secondary]);

  const badgeCountForSection = (id: SectionId): number | null => {
    if (id === 'my_games') return showEmptyLibrary ? 0 : games.length;
    if (id === 'store') return storeCatalogItems.length;
    if (id === 'downloads') return downloadJobs.length;
    if (id === 'free_play') return freePlayItems.length;
    if (id === 'pkg_center') return pkgItems.length;
    return null;
  };

  return (
    <section aria-label="Web UI Preview Simulator" className="space-y-4">
      {/* Explicit Web-Preview-Only Notice Banner */}
      <div className="flex flex-col gap-3 rounded-lg border border-amber-500/40 bg-amber-950/30 p-4 sm:flex-row sm:items-center sm:justify-between">
        <div className="flex items-start gap-3">
          <AlertTriangle className="mt-0.5 h-5 w-5 shrink-0 text-amber-400" aria-hidden="true" />
          <div className="space-y-0.5">
            <p className="text-sm font-semibold text-amber-200">
              Web Preview Only — Not the Native PS3 Binary
            </p>
            <p className="text-xs leading-relaxed text-amber-100/80">
              Interactive TypeScript simulation of <strong className="text-amber-200">NEXUS ULTIMATE</strong> (LiftOff + Vault + OmniDash + multiMAN) mirroring{' '}
              <code className="text-amber-200">DashboardModule</code>, <code className="text-amber-200">ThemeEngine</code>, and real keys from{' '}
              <code className="text-amber-200">localization/en.json</code> &amp; <code className="text-amber-200">ar.json</code>. Native PS3 runs on RSX/GCM C++17.
            </p>
          </div>
        </div>

        <div className="flex flex-wrap items-center gap-2 shrink-0">
          <button
            type="button"
            onClick={toggleLanguage}
            className="inline-flex items-center gap-1.5 rounded-md border border-slate-700 bg-slate-900 px-3 py-1.5 text-xs font-medium text-slate-100 hover:border-sky-500"
          >
            <Languages className="h-3.5 w-3.5 text-sky-400" aria-hidden="true" />
            <span>{lang === 'en' ? 'Switch to Arabic (RTL)' : 'Switch to English (LTR)'}</span>
          </button>
          <button
            type="button"
            onClick={() => setResolution((r) => (r === '1080p' ? '720p' : '1080p'))}
            className="inline-flex items-center gap-1.5 rounded-md border border-slate-700 bg-slate-900 px-3 py-1.5 font-mono text-xs text-slate-200 hover:border-sky-500"
          >
            <Monitor className="h-3.5 w-3.5 text-sky-400" aria-hidden="true" />
            <span>{resolution === '1080p' ? '1920x1080' : '1280x720'}</span>
          </button>
          <button
            type="button"
            onClick={() => setOverscanSafe((s) => !s)}
            className="rounded-md border border-slate-700 bg-slate-900 px-3 py-1.5 font-mono text-xs text-slate-300 hover:border-sky-500"
          >
            Overscan: {overscanSafe ? '5%' : '0%'}
          </button>
        </div>
      </div>

      {/* Simulated DualShock 3 Quick Controls */}
      <div className="flex flex-wrap items-center justify-between gap-3 rounded-lg border border-slate-800 bg-slate-900/70 px-4 py-2.5 text-xs">
        <div className="flex flex-wrap items-center gap-2">
          <span className="font-mono text-slate-400">DualShock 3:</span>
          <button
            type="button"
            onClick={() => cycleSection(-1)}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            L1 Prev
          </button>
          <button
            type="button"
            onClick={() => cycleSection(1)}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            R1 Next
          </button>
          <button
            type="button"
            onClick={() => setContextOpen((o) => !o)}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            Triangle Menu
          </button>
          <button
            type="button"
            onClick={toggleLanguage}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            Square EN/AR
          </button>
          <button
            type="button"
            onClick={() => {
              setSection('my_games');
              setLibraryCoverflow((c) => {
                const next = !c;
                showToast(t(next ? 'library.view_coverflow' : 'library.view_grid'));
                return next;
              });
            }}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            R3 {libraryCoverflow ? 'Grid' : 'Coverflow'}
          </button>
          <button
            type="button"
            onClick={cyclePreset}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            Cycle Theme
          </button>
        </div>
        <div className="flex flex-wrap items-center gap-4">
          <label className="inline-flex cursor-pointer items-center gap-2 text-slate-300">
            <input
              type="checkbox"
              checked={simNetworkOnline}
              onChange={(e) => setSimNetworkOnline(e.target.checked)}
              className="rounded border-slate-600 bg-slate-800 text-sky-500"
            />
            <span>Simulate Network Online</span>
          </label>
          <label className="inline-flex cursor-pointer items-center gap-2 text-slate-300">
            <input
              type="checkbox"
              checked={showEmptyLibrary}
              onChange={(e) => setShowEmptyLibrary(e.target.checked)}
              className="rounded border-slate-600 bg-slate-800 text-sky-500"
            />
            <span>Simulate Empty Library State</span>
          </label>
        </div>
      </div>

      {/* Massive Library Scale & Catalog Merger Controls */}
      <div className="flex flex-wrap items-center justify-between gap-3 rounded-lg border border-slate-800 bg-slate-900/75 px-4 py-2.5 text-xs">
        <div className="flex flex-wrap items-center gap-2">
          <span className="inline-flex items-center gap-1.5 font-mono text-slate-300">
            <Database className="h-3.5 w-3.5 text-sky-400" aria-hidden="true" />
            <span>Library Scale:</span>
          </span>
          {(
            [
              ['sample', 'Sample (4)'],
              ['massive_1500', '1,500 Titles'],
              ['mega_5000', '5,000 Titles'],
            ] as Array<[LibraryPresetSize, string]>
          ).map(([presetId, label]) => (
            <button
              key={presetId}
              type="button"
              onClick={() => applyLibraryPreset(presetId)}
              className={`rounded border px-2.5 py-1 font-mono transition-colors ${
                libraryPreset === presetId
                  ? 'border-sky-400 bg-sky-500/20 text-sky-200'
                  : 'border-slate-700 bg-slate-800 text-slate-300 hover:border-sky-400'
              }`}
            >
              {label}
            </button>
          ))}
          <button
            type="button"
            onClick={() => {
              setCustomMergeError(null);
              setMergeModalOpen(true);
            }}
            className="inline-flex items-center gap-1.5 rounded border border-violet-500/60 bg-violet-950/50 px-2.5 py-1 font-mono text-violet-200 hover:border-violet-400"
          >
            <FolderPlus className="h-3.5 w-3.5" aria-hidden="true" />
            <span>Merge Catalog / JSON</span>
            {mergedSources.length > 0 && (
              <span className="rounded-full bg-violet-500/30 px-1.5 text-[10px] text-white">
                {mergedSources.length}
              </span>
            )}
          </button>
        </div>

        <div className="flex flex-wrap items-center gap-2 font-mono text-[11px] text-slate-400">
          <span>
            Indexed: <strong className="text-slate-200">{memoryBudget.totalGames.toLocaleString()}</strong> / 16,384
          </span>
          <span aria-hidden="true">·</span>
          <span>
            PS3 XDR Metadata: <strong className="text-emerald-400">{memoryBudget.estimatedMetadataMb} MB</strong>
          </span>
          <span aria-hidden="true">·</span>
          <span>RSX TextureCache: {memoryBudget.textureCacheMb} MB LRU</span>
        </div>
      </div>

      {/* Simulated 16:9 PS3 RSX Display Frame */}
      <div
        dir={rtl ? 'rtl' : 'ltr'}
        className="relative overflow-hidden rounded-2xl border border-slate-800 shadow-2xl transition-all duration-500"
        style={{
          backgroundImage:
            theme.bgStyle === 'grid'
              ? `radial-gradient(ellipse 75% 55% at 72% 18%, ${ambientColor}28 0%, transparent 65%), linear-gradient(to bottom, ${theme.bgTop}, ${theme.bgBottom}), linear-gradient(to right, rgba(255,255,255,0.035) 1px, transparent 1px), linear-gradient(to bottom, rgba(255,255,255,0.035) 1px, transparent 1px)`
              : `radial-gradient(ellipse 75% 55% at 72% 18%, ${ambientColor}28 0%, transparent 65%), linear-gradient(155deg, ${theme.bgTop}, ${theme.bgBottom})`,
          backgroundSize: theme.bgStyle === 'grid' ? 'auto, auto, 42px 42px, 42px 42px' : 'auto',
          filter: `brightness(${theme.brightness}%)`,
          padding: overscanSafe ? '22px' : '14px',
        }}
      >
        {/* OmniDash Floating Notification Pill (positioned above footer to keep Top Bar unobstructed) */}
        {toast && (
          <div
            key={toast.key}
            role="status"
            className="pointer-events-none absolute inset-x-0 bottom-14 z-30 flex justify-center px-4"
          >
            <div
              className="inline-flex items-center gap-2 rounded-full border px-4 py-1.5 text-xs font-semibold text-white shadow-xl backdrop-blur-md"
              style={{
                backgroundColor: 'rgba(6, 10, 24, 0.94)',
                borderColor: theme.primary,
                boxShadow: `0 0 20px ${theme.primary}55`,
              }}
            >
              <span
                className="h-2 w-2 rounded-full"
                style={{ backgroundColor: theme.primary }}
              />
              <span>{toast.text}</span>
            </div>
          </div>
        )}

        {/* LiftOff Horizontal Top Bar */}
        <header
          className="mb-3 flex flex-wrap items-center justify-between gap-2 rounded-2xl border px-3.5 py-2 backdrop-blur-md"
          style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
        >
          {/* Left: NEXUS ULTIMATE Brand */}
          <div className="flex items-center gap-2.5 shrink-0">
            <div
              className="flex h-8 w-8 items-center justify-center rounded-xl border font-display text-sm font-bold shadow-inner"
              style={{
                borderColor: theme.primary,
                color: '#FFFFFF',
                background: `linear-gradient(135deg, ${theme.primary}44, ${theme.secondary}33)`,
                boxShadow: `0 0 14px ${theme.primary}33`,
              }}
            >
              N
            </div>
            <div>
              <div className="flex items-center gap-1.5">
                <span className="font-display text-sm font-bold tracking-wider text-white">
                  {t('app.title')}
                </span>
                <span
                  className="rounded-full px-1.5 py-0.5 font-mono text-[9px] font-bold tracking-widest text-white"
                  style={{
                    background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})`,
                  }}
                >
                  {t('app.ultimate_badge')}
                </span>
              </div>
              <div className="text-[10px] text-slate-400">{t('app.subtitle')}</div>
            </div>
          </div>

          {/* Center: LiftOff Quick Section Pills [L1] / [R1] */}
          <div className="hidden xl:flex items-center gap-0.5 rounded-full border border-slate-800/90 bg-slate-950/60 px-1.5 py-1">
            <span className="px-1.5 font-mono text-[10px] text-slate-400">[L1]</span>
            {SECTIONS.filter((s) => s.implemented).map((sec) => {
              const active = sec.id === section;
              return (
                <button
                  key={sec.id}
                  type="button"
                  onClick={() => setSection(sec.id)}
                  className="rounded-full px-2 py-0.5 text-[11px] font-semibold transition-all whitespace-nowrap"
                  style={{
                    backgroundColor: active ? `${theme.primary}28` : 'transparent',
                    color: active ? '#FFFFFF' : '#94A3B8',
                    border: active ? `1px solid ${theme.primary}` : '1px solid transparent',
                  }}
                >
                  {t(sec.locKey)}
                </button>
              );
            })}
            <span className="px-1.5 font-mono text-[10px] text-slate-400">[R1]</span>
          </div>

          {/* Right: Live Background Downloads, Storage, Net & Display Telemetry */}
          <div className="flex flex-wrap items-center gap-1.5 font-mono text-[10px] text-slate-300 shrink-0">
            {(dlSummary.activeCount > 0 || dlSummary.pausedCount > 0) && (
              <button
                type="button"
                onClick={() => setSection('downloads')}
                className="inline-flex items-center gap-1 rounded-full border px-2.5 py-0.5 text-[10px] font-bold transition-colors hover:brightness-110"
                style={{
                  borderColor: dlSummary.activeCount > 0 ? theme.primary : '#F59E0B',
                  backgroundColor: dlSummary.activeCount > 0 ? `${theme.primary}22` : 'rgba(120,53,15,0.4)',
                  color: dlSummary.activeCount > 0 ? '#FFFFFF' : '#FCD34D',
                }}
                dir="ltr"
              >
                <Download className={`h-3 w-3 ${dlSummary.activeCount > 0 ? 'animate-pulse' : ''}`} aria-hidden="true" />
                {dlSummary.activeCount > 0 ? (
                  <span>
                    DL:{dlSummary.activeCount} · {formatTransferSpeed(dlSummary.totalSpeedBytesPerSec)}
                  </span>
                ) : (
                  <span>DL:{dlSummary.pausedCount} Paused</span>
                )}
              </button>
            )}
            <span className="hidden 2xl:inline rounded-full border border-slate-800 bg-slate-950/60 px-2 py-0.5 text-slate-200">
              {t('top.user_placeholder')}
            </span>
            <span
              className="inline-flex items-center gap-1 rounded-full border border-slate-800 bg-slate-950/60 px-2 py-0.5"
              dir="ltr"
            >
              <HardDrive className="h-3 w-3" style={{ color: theme.primary }} aria-hidden="true" />
              412.6 GB
            </span>
            <span
              className="inline-flex items-center gap-1 rounded-full border border-slate-800 bg-slate-950/60 px-2 py-0.5"
              style={{ color: simNetworkOnline ? '#34D399' : '#94A3B8' }}
            >
              {simNetworkOnline ? (
                <Wifi className="h-3 w-3" aria-hidden="true" />
              ) : (
                <WifiOff className="h-3 w-3" aria-hidden="true" />
              )}
              <span>{t(simNetworkOnline ? 'network.ready' : 'network.offline')}</span>
            </span>
            <span className="hidden sm:inline text-slate-400 px-1" dir="ltr">
              {resolution === '1080p' ? '1080p' : '720p'}
            </span>
          </div>
        </header>

        {/* Body: Vault Categorized Left Rail + Main Content */}
        <div className="grid grid-cols-1 gap-3 lg:grid-cols-12">
          {/* Categorized Vault Rail (Mirrors automatically under dir="rtl") */}
          <nav
            aria-label="Simulated PS3 Left Rail"
            className="rounded-2xl border p-2.5 lg:col-span-3 space-y-3"
            style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
          >
            {NAV_GROUPS.map((group) => {
              const items = SECTIONS.filter((s) => s.category === group.id);
              return (
                <div key={group.id} className="space-y-1">
                  <div className="px-2 pt-0.5 font-mono text-[10px] font-bold tracking-widest text-slate-500">
                    {t(group.locKey)}
                  </div>
                  <div className="grid grid-cols-2 gap-1 sm:grid-cols-3 lg:grid-cols-1">
                    {items.map((sec) => {
                      const active = sec.id === section;
                      const IconComp = sec.Icon;
                      const count = badgeCountForSection(sec.id);
                      return (
                        <button
                          key={sec.id}
                          type="button"
                          onClick={() => setSection(sec.id)}
                          className="relative flex items-center justify-between gap-2 rounded-xl border px-3 py-2 text-start text-xs font-medium transition-all"
                          style={{
                            borderColor: active ? theme.primary : 'rgba(52, 74, 128, 0.25)',
                            background: active
                              ? `linear-gradient(90deg, ${theme.primary}22, ${theme.secondary}14)`
                              : 'rgba(8, 12, 24, 0.48)',
                            color: active ? '#F8FAFC' : '#94A3B8',
                            boxShadow: active ? `0 0 14px ${theme.primary}28` : 'none',
                          }}
                        >
                          <div className="flex min-w-0 items-center gap-2.5">
                            <span style={{ color: active ? theme.primary : '#64748B' }}>
                              <IconComp className="h-4 w-4 shrink-0" />
                            </span>
                            <span className="truncate">{t(sec.locKey)}</span>
                          </div>
                          {count !== null && (
                            <span
                              className="shrink-0 rounded-full px-1.5 py-0.5 font-mono text-[10px]"
                              style={{
                                backgroundColor: active ? `${theme.primary}33` : 'rgba(15, 23, 42, 0.85)',
                                color: active ? '#FFFFFF' : '#94A3B8',
                              }}
                            >
                              {count}
                            </span>
                          )}
                          {!sec.implemented && (
                            <span className="shrink-0 rounded bg-slate-800/90 px-1.5 py-0.5 font-mono text-[9px] text-amber-300/90">
                              DEV
                            </span>
                          )}
                        </button>
                      );
                    })}
                  </div>
                </div>
              );
            })}
          </nav>

          {/* Main Content Panel */}
          <div className="lg:col-span-9 space-y-3">
            {section === 'home' && (
              <div className="space-y-3">
                {/* LiftOff Cinematic Hero Stage */}
                <div
                  className="relative overflow-hidden rounded-2xl border p-5 transition-all duration-300"
                  style={{
                    backgroundColor: theme.panelBg,
                    borderColor: heroGame ? heroGame.accentA : theme.secondary,
                    backgroundImage: heroGame
                      ? `radial-gradient(circle at 82% 28%, ${heroGame.accentA}38 0%, transparent 55%), linear-gradient(125deg, ${heroGame.accentB}44 0%, rgba(10,14,30,0.92) 70%)`
                      : undefined,
                    boxShadow: heroGame ? `0 12px 30px -10px ${heroGame.accentA}44` : undefined,
                  }}
                >
                  {heroGame ? (
                    <div className="flex flex-col gap-5 sm:flex-row sm:items-center sm:justify-between">
                      <div className="flex flex-col gap-4 sm:flex-row sm:items-center">
                        <CoverArtCard
                          titleId={heroGame.titleId}
                          title={heroGame.title}
                          region={heroGame.region}
                          accentA={heroGame.accentA}
                          accentB={heroGame.accentB}
                          genreTag={heroGame.genreTag}
                          focused
                          size="md"
                        />
                        <div className="space-y-2">
                          <div className="inline-flex items-center gap-2 rounded-full border border-white/15 bg-slate-950/60 px-2.5 py-0.5 font-mono text-[10px] font-bold tracking-widest">
                            <span
                              className="h-1.5 w-1.5 rounded-full"
                              style={{ backgroundColor: heroGame.accentA }}
                            />
                            <span style={{ color: heroGame.accentA }}>
                              {heroGame.lastPlayedEpoch > 0 ? t('home.resume_eyebrow') : t('home.featured')}
                            </span>
                          </div>
                          <h3 className="font-display text-2xl font-bold tracking-tight text-white">
                            {heroGame.title}
                          </h3>
                          <div className="flex flex-wrap items-center gap-2 font-mono text-[11px] text-slate-300">
                            <span className="rounded-md border border-slate-700/80 bg-slate-950/60 px-2 py-0.5">
                              {heroGame.titleId}
                            </span>
                            <span className="rounded-md border border-slate-700/80 bg-slate-950/60 px-2 py-0.5">
                              {heroGame.region}
                            </span>
                            <span className="rounded-md border border-slate-700/80 bg-slate-950/60 px-2 py-0.5">
                              {formatSize(heroGame.sizeBytes)}
                            </span>
                            <span className="rounded-md border border-slate-700/80 bg-slate-950/60 px-2 py-0.5">
                              {heroGame.locationLabel}
                            </span>
                          </div>

                          <div className="flex flex-wrap items-center gap-2.5 pt-1">
                            <button
                              type="button"
                              onClick={() => markPlayedAndOpen(heroGame.titleId)}
                              className="inline-flex items-center gap-2 rounded-full px-4 py-1.5 text-xs font-bold text-white shadow-lg transition-transform hover:scale-[1.02]"
                              style={{
                                background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})`,
                                boxShadow: `0 6px 18px ${theme.primary}44`,
                              }}
                            >
                              <Play className="h-3.5 w-3.5 fill-current" aria-hidden="true" />
                              <span>{t('home.cta_open')}</span>
                            </button>
                            <button
                              type="button"
                              onClick={() => toggleFavorite(heroGame.titleId)}
                              className="inline-flex items-center gap-1.5 rounded-full border border-slate-700 bg-slate-950/70 px-3 py-1.5 text-xs text-slate-200 hover:border-amber-400"
                            >
                              <Star
                                className={`h-3.5 w-3.5 ${heroGame.favorite ? 'fill-amber-400 text-amber-400' : 'text-slate-400'}`}
                              />
                              <span>{heroGame.favorite ? 'Favorited' : 'Favorite'}</span>
                            </button>
                          </div>
                        </div>
                      </div>

                      {/* Hero Carousel Dots (Capped at 8 indicators for 1,500–16,384 libraries) */}
                      {visibleGames.length > 1 && (
                        <div className="flex items-center gap-1.5 self-start sm:self-end">
                          {Array.from({ length: Math.min(8, visibleGames.length) }).map((_, dotIdx) => {
                            const dotCount = Math.min(8, visibleGames.length);
                            const isActiveDot = dotIdx === safeHomeShelfIdx % dotCount;
                            const targetIdx =
                              visibleGames.length <= 8
                                ? dotIdx
                                : Math.min(
                                    visibleGames.length - 1,
                                    Math.floor((dotIdx * visibleGames.length) / dotCount),
                                  );
                            return (
                              <button
                                key={dotIdx}
                                type="button"
                                aria-label={`Jump hero slot ${dotIdx + 1}`}
                                onClick={() => setHomeShelfIdx(targetIdx)}
                                className="h-2 rounded-full transition-all"
                                style={{
                                  width: isActiveDot ? '20px' : '8px',
                                  backgroundColor: isActiveDot
                                    ? heroGame.accentA
                                    : 'rgba(148,163,184,0.35)',
                                }}
                              />
                            );
                          })}
                        </div>
                      )}
                    </div>
                  ) : (
                    <div className="space-y-3 py-2">
                      <div className="text-[11px] font-semibold uppercase tracking-wider" style={{ color: theme.primary }}>
                        {t('home.featured')}
                      </div>
                      <h3 className="font-display text-lg font-bold text-white">{t('home.no_games_title')}</h3>
                      <p className="text-xs text-slate-400">{t('home.no_games_desc')}</p>
                      <button
                        type="button"
                        onClick={() => {
                          setShowEmptyLibrary(false);
                          showToast(t('toast.scan_started'));
                        }}
                        className="inline-flex items-center gap-2 rounded-full px-4 py-1.5 text-xs font-bold text-white"
                        style={{
                          background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})`,
                        }}
                      >
                        {t('home.cta_scan')}
                      </button>
                    </div>
                  )}
                </div>

                {/* LiftOff 4-Tile Quick-Launch Dock */}
                <div className="grid grid-cols-2 gap-2.5 sm:grid-cols-4">
                  {[
                    {
                      key: 'home.action_scan',
                      Icon: Gamepad2,
                      accent: theme.primary,
                      action: () => {
                        showToast(t('toast.scan_started'));
                        setSection('my_games');
                      },
                    },
                    {
                      key: 'home.action_system',
                      Icon: ShieldCheck,
                      accent: theme.secondary,
                      action: () => setSection('system_center'),
                    },
                    {
                      key: 'home.action_theme',
                      Icon: Sparkles,
                      accent: '#22D3EE',
                      action: () => setSection('settings'),
                    },
                    {
                      key: 'home.action_lang',
                      Icon: Languages,
                      accent: '#F59E0B',
                      action: toggleLanguage,
                    },
                  ].map((qa) => {
                    const QIcon = qa.Icon;
                    return (
                      <button
                        key={qa.key}
                        type="button"
                        onClick={qa.action}
                        className="group flex items-center gap-2.5 rounded-xl border px-3 py-2.5 text-start text-xs font-semibold text-slate-100 transition-all hover:bg-white/5"
                        style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                      >
                        <span
                          className="flex h-7 w-7 shrink-0 items-center justify-center rounded-lg border border-white/10 bg-slate-950/80"
                          style={{ color: qa.accent }}
                        >
                          <QIcon className="h-3.5 w-3.5" aria-hidden="true" />
                        </span>
                        <span className="truncate">{t(qa.key)}</span>
                      </button>
                    );
                  })}
                </div>

                {/* OmniDash Portrait Cover Shelf (Windowed to 12 covers for instant 60 FPS on 5,000+ games) */}
                <div
                  className="rounded-2xl border p-4 space-y-3"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <span className="font-mono text-[11px] font-bold tracking-wider" style={{ color: theme.primary }}>
                      {t('home.shelf_title')}
                    </span>
                    <div className="flex flex-wrap items-center gap-2 font-mono text-[11px] text-slate-400">
                      <span>
                        {visibleGames.length.toLocaleString()} Total · {libraryStatsAndFiltered.favCount} Favorites ·{' '}
                        {libraryStatsAndFiltered.recentCount} Recent
                        {libraryStatsAndFiltered.mergedCount > 0 && ` · ${libraryStatsAndFiltered.mergedCount} Merged`}
                      </span>
                      {visibleGames.length > 12 && (
                        <div className="inline-flex items-center gap-1">
                          <button
                            type="button"
                            onClick={() =>
                              setHomeShelfIdx((i) => (i - 12 + visibleGames.length) % visibleGames.length)
                            }
                            className="rounded border border-slate-700 bg-slate-950/70 px-1.5 py-0.5 text-[10px] text-slate-200 hover:border-sky-400"
                          >
                            -12
                          </button>
                          <button
                            type="button"
                            onClick={() => setHomeShelfIdx((i) => (i + 12) % visibleGames.length)}
                            className="rounded border border-slate-700 bg-slate-950/70 px-1.5 py-0.5 text-[10px] text-slate-200 hover:border-sky-400"
                          >
                            +12
                          </button>
                        </div>
                      )}
                    </div>
                  </div>

                  {visibleGames.length > 0 ? (() => {
                    const windowSize = 12;
                    const maxStart = Math.max(0, visibleGames.length - windowSize);
                    const windowStart = Math.min(maxStart, Math.max(0, safeHomeShelfIdx - 2));
                    const shelfSlice = visibleGames.slice(windowStart, windowStart + windowSize);
                    return (
                      <div className="flex gap-3 overflow-x-auto pb-1">
                        {shelfSlice.map((g, offset) => {
                          const idx = windowStart + offset;
                          const focused = idx === safeHomeShelfIdx;
                          return (
                            <button
                              key={g.titleId}
                              type="button"
                              onClick={() => {
                                setHomeShelfIdx(idx);
                                setSelectedTitleId(g.titleId);
                              }}
                              onDoubleClick={() => markPlayedAndOpen(g.titleId)}
                              className={`flex shrink-0 flex-col items-start rounded-2xl border p-2 text-start transition-all duration-300 ${
                                focused ? '-translate-y-1' : 'opacity-85 hover:opacity-100'
                              }`}
                              style={{
                                borderColor: focused ? g.accentA : 'rgba(52,74,128,0.35)',
                                backgroundColor: focused ? 'rgba(255,255,255,0.06)' : 'rgba(6,10,24,0.65)',
                              }}
                            >
                              <CoverArtCard
                                titleId={g.titleId}
                                title={g.title}
                                region={g.region}
                                accentA={g.accentA}
                                accentB={g.accentB}
                                genreTag={g.genreTag}
                                focused={focused}
                                size="md"
                              />
                              <div className="mt-2 w-28 truncate text-[11px] font-semibold text-white">
                                {g.title}
                              </div>
                              <div className="flex w-28 items-center justify-between font-mono text-[10px] text-slate-400">
                                <span>{g.locationLabel.split(' ')[0]}</span>
                                <span>{formatSize(g.sizeBytes)}</span>
                              </div>
                            </button>
                          );
                        })}
                      </div>
                    );
                  })() : (
                    <div className="rounded-xl border border-dashed border-slate-700/80 p-4 text-center text-xs text-slate-400">
                      {t('home.no_games_desc')}
                    </div>
                  )}
                </div>
              </div>
            )}

            {section === 'store' && (
              <div className="space-y-3">
                {/* Store Header & Category Filter Strip */}
                <div
                  className="space-y-2.5 rounded-2xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <div className="flex flex-wrap items-center gap-1.5">
                      {STORE_CATS.map((cat) => {
                        const active = storeCat === cat.id;
                        const count =
                          cat.id === 'All'
                            ? storeCatalogItems.length
                            : pagedStore.countsByCategory[cat.id];
                        return (
                          <button
                            key={cat.id}
                            type="button"
                            onClick={() => {
                              setStoreCat(cat.id);
                              setStorePage(0);
                            }}
                            className="inline-flex items-center gap-1.5 rounded-full border px-2.5 py-1 font-mono text-[11px] transition-colors"
                            style={{
                              borderColor: active ? theme.primary : 'rgba(71, 85, 105, 0.5)',
                              backgroundColor: active ? `${theme.primary}26` : 'rgba(6, 10, 24, 0.55)',
                              color: active ? '#FFFFFF' : '#CBD5E1',
                            }}
                          >
                            <span>{cat.locKey ? t(cat.locKey) : cat.label}</span>
                            <span className="opacity-75">({count.toLocaleString()})</span>
                          </button>
                        );
                      })}
                    </div>
                    <div className="flex flex-wrap items-center gap-2">
                      {activeWallpaperLabel && (
                        <span
                          className="inline-flex items-center gap-1 rounded-full border px-2 py-0.5 font-mono text-[10px] text-white"
                          style={{ borderColor: theme.secondary, backgroundColor: `${theme.secondary}22` }}
                        >
                          <ImageIcon className="h-3 w-3" aria-hidden="true" />
                          <span className="max-w-[140px] truncate">{activeWallpaperLabel}</span>
                        </span>
                      )}
                      <button
                        type="button"
                        onClick={() => {
                          setStoreMergeError(null);
                          setStoreMergeModalOpen(true);
                        }}
                        className="inline-flex items-center gap-1 rounded-lg border border-violet-500/60 bg-violet-950/50 px-2.5 py-1 font-mono text-[11px] text-violet-200 hover:border-violet-400"
                      >
                        <FolderPlus className="h-3.5 w-3.5" aria-hidden="true" />
                        <span>Merge Store JSON</span>
                      </button>
                    </div>
                  </div>

                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <input
                      type="search"
                      aria-label="Filter Store catalog"
                      value={storeSearch}
                      onChange={(e) => {
                        setStoreSearch(e.target.value);
                        setStorePage(0);
                      }}
                      placeholder="Search games, apps, tools, or 1,500+ wallpapers..."
                      className="min-w-[200px] flex-1 rounded-lg border border-slate-700 bg-slate-950/75 px-3 py-1.5 text-xs text-slate-100 placeholder:text-slate-500 focus:border-sky-400 focus:outline-none"
                    />
                    <div className="flex flex-wrap items-center gap-2 font-mono text-[11px]">
                      <span className="rounded-full border border-slate-700 bg-slate-950/60 px-2.5 py-0.5 text-amber-300">
                        {t(simNetworkOnline ? 'store.sync_remote' : 'store.sync_offline')}
                      </span>
                      <button
                        type="button"
                        onClick={() => setSection('downloads')}
                        className="inline-flex items-center gap-1.5 rounded-full border px-2.5 py-0.5 text-slate-100 hover:border-sky-400"
                        style={{ borderColor: theme.primary, backgroundColor: `${theme.primary}1a` }}
                      >
                        <Download className="h-3 w-3" aria-hidden="true" />
                        <span>Queue ({downloadJobs.length})</span>
                      </button>
                    </div>
                  </div>

                  {/* 1-Click Legal Store Expansion Packs (2,150+ Items: Games, Apps/Tools, Wallpapers) */}
                  <div className="grid grid-cols-1 gap-2 pt-1 sm:grid-cols-3">
                    {STORE_EXPANSION_PACKS.map((pack) => {
                      const loaded = storeLoadedPacks.includes(pack.id);
                      return (
                        <button
                          key={pack.id}
                          type="button"
                          onClick={() => handleLoadStorePack(pack.id)}
                          className="flex items-center justify-between gap-2 rounded-xl border px-3 py-2 text-start transition-colors hover:border-sky-400"
                          style={{
                            borderColor: loaded ? '#34D399' : 'rgba(71, 85, 105, 0.55)',
                            backgroundColor: loaded ? 'rgba(16, 185, 129, 0.12)' : 'rgba(6, 10, 24, 0.7)',
                          }}
                        >
                          <div className="min-w-0">
                            <div className="truncate text-[11px] font-semibold text-white">{pack.title}</div>
                            <div className="truncate text-[10px] text-slate-400">{pack.subtitle}</div>
                          </div>
                          <span
                            className="shrink-0 rounded-md px-2 py-0.5 font-mono text-[10px] font-bold"
                            style={{
                              color: loaded ? '#34D399' : theme.primary,
                              backgroundColor: loaded ? 'rgba(16,185,129,0.2)' : `${theme.primary}22`,
                            }}
                          >
                            {loaded ? 'Loaded' : `+${pack.count.toLocaleString()}`}
                          </span>
                        </button>
                      );
                    })}
                  </div>
                </div>

                {/* Pagination Bar */}
                {pagedStore.totalFiltered > 0 && (
                  <div
                    className="flex flex-wrap items-center justify-between gap-2 rounded-xl border px-3 py-2 font-mono text-[11px] text-slate-300"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <span>
                      Showing <strong className="text-white">{pagedStore.startIndex + 1}–{pagedStore.endIndex}</strong> of{' '}
                      <strong style={{ color: theme.primary }}>{pagedStore.totalFiltered.toLocaleString()}</strong> items
                    </span>
                    <div className="flex items-center gap-1.5">
                      <button
                        type="button"
                        disabled={pagedStore.safePage <= 0}
                        onClick={() => setStorePage((p) => Math.max(0, p - 1))}
                        className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                      >
                        Prev
                      </button>
                      <span className="px-1 text-slate-400">
                        Page {pagedStore.safePage + 1} / {pagedStore.totalPages}
                      </span>
                      <button
                        type="button"
                        disabled={pagedStore.safePage + 1 >= pagedStore.totalPages}
                        onClick={() => setStorePage((p) => Math.min(pagedStore.totalPages - 1, p + 1))}
                        className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                      >
                        Next
                      </button>
                      {pagedStore.totalPages > 10 && (
                        <button
                          type="button"
                          disabled={pagedStore.safePage + 1 >= pagedStore.totalPages}
                          onClick={() => setStorePage((p) => Math.min(pagedStore.totalPages - 1, p + 10))}
                          className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                        >
                          +10
                        </button>
                      )}
                    </div>
                  </div>
                )}

                {pagedStore.totalFiltered === 0 ? (
                  <div
                    className="rounded-2xl border p-6 space-y-1.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <h3 className="font-display text-base font-bold text-white">{t('store.empty_title')}</h3>
                    <p className="text-xs text-slate-400">{t('store.empty_desc')}</p>
                  </div>
                ) : (
                  <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                    {pagedStore.items.map((item) => {
                      const sel = item.id === selectedStoreId;
                      const activeJob = downloadJobs.find(
                        (j) => j.itemId === item.id && j.state !== 'Cancelled',
                      );
                      const pct =
                        activeJob && activeJob.totalBytes > 0
                          ? Math.min(100, Math.round((activeJob.downloadedBytes / activeJob.totalBytes) * 100))
                          : 0;
                      return (
                        <article
                          key={item.id}
                          className="flex flex-col justify-between gap-2.5 rounded-2xl border p-3.5 text-start transition-all hover:border-sky-400/70"
                          style={{
                            backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                            borderColor: sel ? item.accentA : theme.border,
                            boxShadow: sel ? `0 0 18px ${item.accentA}24` : 'none',
                          }}
                        >
                          <button
                            type="button"
                            onClick={() => {
                              setSelectedStoreId(item.id);
                              setStoreDetailId(item.id);
                            }}
                            className="flex w-full items-start gap-3 text-start focus:outline-none"
                          >
                            {/* Procedural Cover / Wallpaper Preview */}
                            <div
                              className="relative flex h-20 w-16 shrink-0 flex-col items-center justify-between overflow-hidden rounded-xl border p-1.5 font-mono text-[9px] font-bold text-white"
                              style={{
                                borderColor: sel ? item.accentA : `${item.accentA}66`,
                                background: `radial-gradient(circle at 70% 25%, ${item.accentA}66 0%, transparent 60%), linear-gradient(155deg, ${item.accentB} 0%, #070B18 100%)`,
                              }}
                            >
                              <span className="self-start rounded bg-slate-950/80 px-1 py-0.5 text-[8px]">
                                {item.packageFormat}
                              </span>
                              <span className="truncate w-full text-center text-[8px] opacity-90">
                                {item.category.toUpperCase()}
                              </span>
                            </div>

                            <div className="min-w-0 flex-1 space-y-1">
                              <div className="truncate text-sm font-semibold text-white">{item.title}</div>
                              <div className="truncate text-xs text-slate-300">{item.subtitle}</div>
                              <div className="flex flex-wrap items-center gap-2 font-mono text-[10px]" dir="ltr">
                                <span style={{ color: item.accentA }}>v{item.version}</span>
                                <span className="text-slate-300">{formatCompactBytes(item.sizeBytes)}</span>
                                <span className="text-slate-400">{item.license}</span>
                              </div>
                              <div className="truncate font-mono text-[10px] text-slate-400">
                                {item.sourceAttribution}
                              </div>
                            </div>
                          </button>

                          <div className="flex flex-wrap items-center justify-between gap-2 pt-1 border-t border-slate-800/80">
                            <div className="flex flex-wrap items-center gap-1.5">
                              {item.packageUrl ? (
                                <button
                                  type="button"
                                  onClick={(e) => {
                                    e.stopPropagation();
                                    handleQueueStoreDownload(item);
                                  }}
                                  className="inline-flex items-center gap-1.5 rounded-lg border px-2.5 py-1 font-mono text-[11px] font-semibold text-white transition-colors hover:brightness-110"
                                  style={{
                                    borderColor: activeJob ? '#34D399' : item.accentA,
                                    backgroundColor: activeJob ? 'rgba(16,185,129,0.2)' : `${item.accentA}24`,
                                  }}
                                >
                                  {activeJob ? (
                                    <>
                                      <CheckCircle2 className="h-3 w-3 text-emerald-400" aria-hidden="true" />
                                      <span>
                                        {activeJob.state === 'Completed'
                                          ? t('download.state_completed')
                                          : `${activeJob.state} (${pct}%)`}
                                      </span>
                                    </>
                                  ) : (
                                    <>
                                      <Download className="h-3 w-3" aria-hidden="true" />
                                      <span>{t('store.action_queue')}</span>
                                    </>
                                  )}
                                </button>
                              ) : (
                                <span className="rounded-lg border border-amber-500/40 bg-amber-950/30 px-2 py-0.5 font-mono text-[10px] text-amber-200">
                                  {t('store.avail_demo')}
                                </span>
                              )}

                              {item.wallpaperTheme && (
                                <button
                                  type="button"
                                  onClick={(e) => {
                                    e.stopPropagation();
                                    handleApplyWallpaperTheme(item.wallpaperTheme!, item.title);
                                  }}
                                  className="inline-flex items-center gap-1 rounded-lg border border-fuchsia-500/60 bg-fuchsia-950/40 px-2.5 py-1 font-mono text-[11px] font-semibold text-fuchsia-200 hover:border-fuchsia-400"
                                >
                                  <ImageIcon className="h-3 w-3" aria-hidden="true" />
                                  <span>{t('store.apply_wallpaper')}</span>
                                </button>
                              )}
                            </div>
                          </div>
                        </article>
                      );
                    })}
                  </div>
                )}
              </div>
            )}

            {section === 'downloads' && (
              <div className="space-y-3">
                {/* High-Speed Background Download Manager Header */}
                <div
                  className="space-y-2.5 rounded-2xl border p-3.5 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <div className="flex flex-wrap items-center gap-2">
                      <span
                        className="rounded-full border px-2.5 py-0.5 font-mono text-[11px] font-bold"
                        style={{ borderColor: theme.primary, color: theme.primary, backgroundColor: `${theme.primary}1a` }}
                        dir="ltr"
                      >
                        {t('download.speed_label')}: {formatTransferSpeed(dlSummary.totalSpeedBytesPerSec)}
                      </span>
                      <span className="rounded-full border border-slate-700 bg-slate-950/60 px-2.5 py-0.5 font-mono text-[11px] text-slate-200">
                        Active: {dlSummary.activeCount} · Paused: {dlSummary.pausedCount} · Ready: {dlSummary.completedCount}
                      </span>
                      <span className="rounded-full border border-emerald-500/40 bg-emerald-950/30 px-2.5 py-0.5 font-mono text-[10px] text-emerald-300">
                        {t('download.resume_206')}
                      </span>
                    </div>

                    <div className="flex flex-wrap items-center gap-2">
                      <button
                        type="button"
                        onClick={() => setSimNetworkOnline((on) => !on)}
                        className="inline-flex items-center gap-1.5 rounded-lg border px-2.5 py-1 font-mono text-[11px] font-semibold transition-colors"
                        style={{
                          borderColor: simNetworkOnline ? '#34D399' : '#F43F5E',
                          backgroundColor: simNetworkOnline ? 'rgba(16,185,129,0.16)' : 'rgba(244,63,94,0.16)',
                          color: simNetworkOnline ? '#6EE7B7' : '#FDA4AF',
                        }}
                      >
                        {simNetworkOnline ? <Wifi className="h-3.5 w-3.5" /> : <WifiOff className="h-3.5 w-3.5" />}
                        <span>{simNetworkOnline ? 'Network: ONLINE' : 'Network: OFFLINE (Click to Reconnect)'}</span>
                      </button>

                      {downloadJobs.some((j) => j.state === 'Completed' || j.state === 'Cancelled') && (
                        <button
                          type="button"
                          onClick={() => setDownloadJobs((prev) => clearFinishedSimDownloads(prev))}
                          className="inline-flex items-center gap-1 rounded-lg border border-slate-700 bg-slate-900 px-2.5 py-1 font-mono text-[11px] text-slate-200 hover:border-sky-400"
                        >
                          <Trash2 className="h-3 w-3" aria-hidden="true" />
                          <span>{t('download.action_clear')}</span>
                        </button>
                      )}
                    </div>
                  </div>

                  <div className="rounded-xl border border-sky-500/30 bg-sky-950/25 px-3 py-2 text-[11px] text-sky-100/90">
                    {t('download.bg_notice')} Downloads continue seamlessly while browsing Home, Store, My Games, or Settings. (Note: On real PS3 hardware, PSL1GHT userland runs inside NEXUS rather than concurrently with external launched games; `.part` offsets &amp; `downloads_queue.tsv` auto-resume on relaunch.)
                  </div>
                </div>

                {downloadJobs.length === 0 ? (
                  <div
                    className="rounded-2xl border p-6 space-y-3"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <h3 className="font-display text-base font-bold text-white">{t('download.empty_title')}</h3>
                    <p className="text-xs text-slate-400">{t('download.empty_desc')}</p>
                    <button
                      type="button"
                      onClick={() => setSection('store')}
                      className="inline-flex items-center gap-2 rounded-full px-4 py-1.5 text-xs font-bold text-white"
                      style={{ background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})` }}
                    >
                      <ShoppingBag className="h-3.5 w-3.5" aria-hidden="true" />
                      <span>Open NEXUS Store</span>
                    </button>
                  </div>
                ) : (
                  <div className="space-y-2.5">
                    {downloadJobs.map((job) => {
                      const pct =
                        job.totalBytes > 0
                          ? Math.min(100, Math.round((job.downloadedBytes / job.totalBytes) * 100))
                          : 0;
                      const stateColor =
                        job.state === 'Completed'
                          ? '#34D399'
                          : job.state === 'Downloading' || job.state === 'Verifying'
                            ? theme.primary
                            : job.state === 'Paused'
                              ? '#FBBF24'
                              : job.state === 'Failed' || job.state === 'Cancelled'
                                ? '#F43F5E'
                                : theme.secondary;

                      return (
                        <div
                          key={job.jobId}
                          className="rounded-2xl border p-3.5 space-y-2.5"
                          style={{
                            backgroundColor: theme.panelBg,
                            borderColor: job.state === 'Downloading' ? theme.primary : theme.border,
                          }}
                        >
                          <div className="flex flex-wrap items-start justify-between gap-2">
                            <div className="min-w-0 flex-1 space-y-0.5">
                              <div className="flex flex-wrap items-center gap-2">
                                <span className="truncate text-sm font-semibold text-white">{job.title}</span>
                                <span className="rounded bg-slate-800 px-1.5 py-0.5 font-mono text-[9px] text-slate-300">
                                  {job.packageFormat} · {job.category}
                                </span>
                                {job.resumedFromPartial && (
                                  <span className="rounded border border-sky-500/40 bg-sky-950/50 px-1.5 py-0.5 font-mono text-[9px] text-sky-300">
                                    {t('download.resume_206')}
                                  </span>
                                )}
                                {job.interruptedByDisconnect && job.state === 'Paused' && (
                                  <span className="rounded border border-amber-500/40 bg-amber-950/50 px-1.5 py-0.5 font-mono text-[9px] text-amber-300">
                                    {t('download.auto_resume')}
                                  </span>
                                )}
                                {job.sha256Verified && (
                                  <span className="rounded border border-emerald-500/40 bg-emerald-950/50 px-1.5 py-0.5 font-mono text-[9px] text-emerald-300">
                                    SHA-256 Verified
                                  </span>
                                )}
                              </div>
                              <div className="truncate font-mono text-[10px] text-slate-400" dir="ltr">
                                {job.sourceUrl}
                              </div>
                            </div>

                            <div className="flex items-center gap-1.5 shrink-0">
                              {(job.state === 'Downloading' ||
                                job.state === 'Queued' ||
                                job.state === 'Paused' ||
                                job.state === 'Failed') && (
                                <button
                                  type="button"
                                  onClick={() =>
                                    setDownloadJobs((prev) =>
                                      togglePauseSimDownload(prev, job.jobId, simNetworkOnline),
                                    )
                                  }
                                  className="inline-flex items-center gap-1 rounded-lg border border-slate-700 bg-slate-900 px-2.5 py-1 font-mono text-[11px] text-slate-100 hover:border-sky-400"
                                >
                                  {job.state === 'Paused' || job.state === 'Failed' ? (
                                    <>
                                      {job.state === 'Failed' ? (
                                        <RotateCcw className="h-3 w-3" aria-hidden="true" />
                                      ) : (
                                        <Play className="h-3 w-3" aria-hidden="true" />
                                      )}
                                      <span>
                                        {job.state === 'Failed'
                                          ? t('download.action_retry')
                                          : t('download.action_resume')}
                                      </span>
                                    </>
                                  ) : (
                                    <>
                                      <Pause className="h-3 w-3" aria-hidden="true" />
                                      <span>{t('download.action_pause')}</span>
                                    </>
                                  )}
                                </button>
                              )}
                              {job.state !== 'Completed' && job.state !== 'Cancelled' && (
                                <button
                                  type="button"
                                  onClick={() =>
                                    setDownloadJobs((prev) => cancelSimDownload(prev, job.jobId))
                                  }
                                  className="rounded-lg border border-rose-500/40 bg-rose-950/30 px-2.5 py-1 font-mono text-[11px] text-rose-200 hover:border-rose-400"
                                >
                                  {t('download.action_cancel')}
                                </button>
                              )}
                            </div>
                          </div>

                          {/* Progress bar */}
                          <div className="space-y-1">
                            <div className="h-2 w-full overflow-hidden rounded-full bg-slate-900">
                              <div
                                className="h-full rounded-full transition-all duration-200"
                                style={{
                                  width: `${pct}%`,
                                  background: `linear-gradient(90deg, ${job.accentA}, ${job.accentB})`,
                                }}
                              />
                            </div>
                            <div
                              className="flex flex-wrap items-center justify-between gap-2 font-mono text-[10px]"
                              dir="ltr"
                            >
                              <span style={{ color: stateColor }}>
                                {job.state === 'Completed'
                                  ? t('download.state_completed')
                                  : job.state === 'Verifying'
                                    ? t('download.state_verifying')
                                    : job.state === 'Paused'
                                      ? t('download.state_paused')
                                      : job.state === 'Queued'
                                        ? t('download.state_queued')
                                        : job.state === 'Cancelled'
                                          ? t('download.state_cancelled')
                                          : t('download.state_downloading')}{' '}
                                · {pct}%
                              </span>
                              <span className="text-slate-300">
                                {formatCompactBytes(job.downloadedBytes)} / {formatCompactBytes(job.totalBytes)}
                                {job.speedBytesPerSec > 0 &&
                                  ` · ${formatTransferSpeed(job.speedBytesPerSec)} · ETA ${formatEta(job.etaSeconds)}`}
                              </span>
                            </div>
                            {job.errorDetail && (
                              <div className="font-mono text-[10px] text-amber-300">{job.errorDetail}</div>
                            )}
                          </div>
                        </div>
                      );
                    })}
                  </div>
                )}
              </div>
            )}

            {section === 'free_play' && (
              <div className="space-y-3">
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-2xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <button
                    type="button"
                    onClick={() => {
                      const idx = FREE_PLAY_CATS.findIndex((c) => c.id === freePlayCat);
                      setFreePlayCat(FREE_PLAY_CATS[(idx + 1) % FREE_PLAY_CATS.length].id);
                    }}
                    className="rounded-lg border px-2.5 py-1 font-mono text-slate-200"
                    style={{ borderColor: theme.primary }}
                  >
                    [L2] {t(FREE_PLAY_CATS.find((c) => c.id === freePlayCat)?.locKey ?? 'free_play.cat_all')}
                  </button>
                  <span className="font-mono text-[11px] text-slate-400">
                    {visibleFreePlayItems.length} / {freePlayItems.length} entries
                  </span>
                </div>

                <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                  {visibleFreePlayItems.map((item) => {
                    const sel = item.id === selectedFreePlayId;
                    const unsupported = item.executionMethod === 'not_currently_supported';
                    return (
                      <button
                        key={item.id}
                        type="button"
                        onClick={() => {
                          setSelectedFreePlayId(item.id);
                          setFreePlayDetailId(item.id);
                        }}
                        className="flex flex-col justify-between gap-2 rounded-2xl border p-3.5 text-start transition-all"
                        style={{
                          backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                          borderColor: sel ? theme.primary : theme.border,
                        }}
                      >
                        <div className="space-y-1">
                          <div className="text-sm font-semibold text-white">{item.title}</div>
                          <div className="text-xs text-slate-300">{item.subtitle}</div>
                        </div>
                        <div className="flex flex-wrap items-center justify-between gap-2 font-mono text-[10px]">
                          <span style={{ color: unsupported ? '#F43F5E' : theme.secondary }}>
                            {t(getExecMethodLocKey(item.executionMethod))}
                          </span>
                          <span className="text-slate-400">{item.license}</span>
                        </div>
                      </button>
                    );
                  })}
                </div>
              </div>
            )}

            {section === 'my_games' && (
              <div className="space-y-3">
                {/* Vault Filter / Source Scope / Region / Sort / Coverflow View Toggle Toolbar */}
                <div
                  className="flex flex-wrap items-center gap-2 rounded-2xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <button
                    type="button"
                    onClick={() => {
                      setLibraryPage(1);
                      setFilterMode((m) => (m === 'All' ? 'Favorites' : m === 'Favorites' ? 'Recent' : 'All'));
                    }}
                    className="rounded-lg border px-2.5 py-1 font-mono text-slate-200"
                    style={{ borderColor: theme.primary }}
                  >
                    [L2] {filterMode}
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setLibraryPage(1);
                      const order: SourceScope[] = ['all', 'hdd', 'usb', 'merged'];
                      setSourceScope(order[(order.indexOf(sourceScope) + 1) % order.length]);
                    }}
                    className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
                  >
                    Drive:{' '}
                    {sourceScope === 'all'
                      ? 'All'
                      : sourceScope === 'hdd'
                        ? 'HDD0'
                        : sourceScope === 'usb'
                          ? 'USB'
                          : 'Merged'}
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setLibraryPage(1);
                      const order: RegionFilter[] = ['All', 'USA', 'EUR', 'JPN', 'ASIA'];
                      setRegionFilter(order[(order.indexOf(regionFilter) + 1) % order.length]);
                    }}
                    className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                  >
                    [Start] {regionFilter}
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setLibraryPage(1);
                      setSortMode((s) => (s === 'A-Z' ? 'Recent' : s === 'Recent' ? 'Size' : 'A-Z'));
                    }}
                    className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                  >
                    [R2] {sortMode}
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setLibraryCoverflow((c) => {
                        const next = !c;
                        showToast(t(next ? 'library.view_coverflow' : 'library.view_grid'));
                        return next;
                      });
                    }}
                    className="inline-flex items-center gap-1.5 rounded-lg border px-2.5 py-1 font-mono text-slate-100"
                    style={{
                      borderColor: libraryCoverflow ? theme.secondary : theme.border,
                      backgroundColor: libraryCoverflow ? `${theme.secondary}28` : 'transparent',
                    }}
                  >
                    {libraryCoverflow ? (
                      <Layers className="h-3.5 w-3.5" style={{ color: theme.secondary }} />
                    ) : (
                      <Grid3x3 className="h-3.5 w-3.5" style={{ color: theme.primary }} />
                    )}
                    <span>
                      [R3] {t(libraryCoverflow ? 'library.view_coverflow' : 'library.view_grid')}
                    </span>
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setCustomMergeError(null);
                      setMergeModalOpen(true);
                    }}
                    className="inline-flex items-center gap-1 rounded-lg border border-violet-500/50 bg-violet-950/40 px-2.5 py-1 font-mono text-violet-200 hover:border-violet-400"
                  >
                    <FolderPlus className="h-3.5 w-3.5" aria-hidden="true" />
                    <span>+ Merge</span>
                  </button>
                  <input
                    type="search"
                    value={searchQuery}
                    onChange={(e) => {
                      setLibraryPage(1);
                      setSearchQuery(e.target.value);
                    }}
                    placeholder="Search title, ID, or source..."
                    className="min-w-[140px] flex-1 rounded-lg border border-slate-700 bg-slate-950/70 px-2.5 py-1 text-xs text-slate-100 placeholder:text-slate-500 focus:outline-none"
                  />
                </div>

                {visibleGames.length === 0 ? (
                  <div
                    className="rounded-2xl border p-6 space-y-2"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <h3 className="font-display text-base font-bold text-white">{t('library.empty_title')}</h3>
                    <p className="text-xs text-slate-400">{t('library.empty_desc')}</p>
                    <p className="font-mono text-xs" style={{ color: theme.primary }}>
                      /dev_hdd0/GAMES | /dev_hdd0/PS3ISO | /dev_usb000..003/GAMES
                    </p>
                  </div>
                ) : libraryCoverflow ? (
                  /* multiMAN + OmniDash Coverflow Stage */
                  <div
                    className="rounded-2xl border p-5 space-y-4"
                    style={{
                      backgroundColor: theme.panelBg,
                      borderColor: focusedLibraryGame?.accentA ?? theme.primary,
                      backgroundImage: focusedLibraryGame
                        ? `radial-gradient(circle at 50% 35%, ${focusedLibraryGame.accentA}30 0%, transparent 65%)`
                        : undefined,
                    }}
                  >
                    <div className="flex flex-wrap items-center justify-between gap-2 font-mono text-[11px] text-slate-400">
                      <span>
                        multiMAN Coverflow · {(focusedLibraryIdx + 1).toLocaleString()} /{' '}
                        {visibleGames.length.toLocaleString()}
                      </span>
                      <div className="flex items-center gap-2">
                        {visibleGames.length > 50 && (
                          <>
                            <button
                              type="button"
                              onClick={() => {
                                const targetIdx = Math.max(0, focusedLibraryIdx - 25);
                                setSelectedTitleId(visibleGames[targetIdx].titleId);
                              }}
                              className="rounded border border-slate-700 bg-slate-950/80 px-2 py-0.5 text-[10px] text-slate-200 hover:border-sky-400"
                            >
                              [Up] -25
                            </button>
                            <button
                              type="button"
                              onClick={() => {
                                const targetIdx = Math.min(visibleGames.length - 1, focusedLibraryIdx + 25);
                                setSelectedTitleId(visibleGames[targetIdx].titleId);
                              }}
                              className="rounded border border-slate-700 bg-slate-950/80 px-2 py-0.5 text-[10px] text-slate-200 hover:border-sky-400"
                            >
                              [Down] +25
                            </button>
                          </>
                        )}
                        <span>[R3] {t('library.view_grid')}</span>
                      </div>
                    </div>

                    <div className="flex items-center justify-center gap-3 overflow-hidden py-3">
                      <button
                        type="button"
                        aria-label={rtl ? 'Next cover' : 'Previous cover'}
                        onClick={() => {
                          const targetIdx =
                            (focusedLibraryIdx + (rtl ? 1 : -1) + visibleGames.length) % visibleGames.length;
                          setSelectedTitleId(visibleGames[targetIdx].titleId);
                        }}
                        className="rounded-full border border-slate-700 bg-slate-950/80 p-2 text-slate-200 hover:border-sky-400"
                      >
                        {rtl ? <ChevronRight className="h-4 w-4" /> : <ChevronLeft className="h-4 w-4" />}
                      </button>

                      <div className="flex items-center justify-center gap-4">
                        {[-1, 0, 1].map((offset) => {
                          const idx = focusedLibraryIdx + offset;
                          if (idx < 0 || idx >= visibleGames.length) {
                            return <div key={offset} className="hidden sm:block w-24" />;
                          }
                          const g = visibleGames[idx];
                          const isCenter = offset === 0;
                          return (
                            <button
                              key={g.titleId}
                              type="button"
                              onClick={() => setSelectedTitleId(g.titleId)}
                              className={`transition-all duration-300 ${
                                isCenter ? 'scale-105 z-10' : 'hidden sm:block scale-90 opacity-60 hover:opacity-85'
                              }`}
                            >
                              <CoverArtCard
                                titleId={g.titleId}
                                title={g.title}
                                region={g.region}
                                accentA={g.accentA}
                                accentB={g.accentB}
                                genreTag={g.genreTag}
                                focused={isCenter}
                                size={isCenter ? 'lg' : 'md'}
                              />
                            </button>
                          );
                        })}
                      </div>

                      <button
                        type="button"
                        aria-label={rtl ? 'Previous cover' : 'Next cover'}
                        onClick={() => {
                          const targetIdx =
                            (focusedLibraryIdx + (rtl ? -1 : 1) + visibleGames.length) % visibleGames.length;
                          setSelectedTitleId(visibleGames[targetIdx].titleId);
                        }}
                        className="rounded-full border border-slate-700 bg-slate-950/80 p-2 text-slate-200 hover:border-sky-400"
                      >
                        {rtl ? <ChevronLeft className="h-4 w-4" /> : <ChevronRight className="h-4 w-4" />}
                      </button>
                    </div>

                    {focusedLibraryGame && (
                      <div className="flex flex-wrap items-center justify-between gap-3 rounded-xl border border-slate-800/90 bg-slate-950/75 px-4 py-3">
                        <div>
                          <div className="font-display text-base font-bold text-white">
                            {focusedLibraryGame.title}
                          </div>
                          <div className="font-mono text-xs text-slate-300">
                            {focusedLibraryGame.titleId} · {focusedLibraryGame.region} ·{' '}
                            {formatSize(focusedLibraryGame.sizeBytes)} · {focusedLibraryGame.locationLabel}
                            {focusedLibraryGame.catalogTag && ` · ${focusedLibraryGame.catalogTag}`}
                          </div>
                        </div>
                        <button
                          type="button"
                          onClick={() => toggleFavorite(focusedLibraryGame.titleId)}
                          className="inline-flex items-center gap-1.5 rounded-full border border-slate-700 bg-slate-900 px-3 py-1.5 text-xs text-slate-200 hover:border-amber-400"
                        >
                          <Star
                            className={`h-3.5 w-3.5 ${focusedLibraryGame.favorite ? 'fill-amber-400 text-amber-400' : 'text-slate-500'}`}
                          />
                          <span>{focusedLibraryGame.favorite ? 'Favorited' : 'Favorite'}</span>
                        </button>
                      </div>
                    )}
                  </div>
                ) : (
                  /* Vault Paged Neon Grid (24 cards/page for instant 60 FPS on massive libraries) */
                  <div className="space-y-3">
                    <div
                      className="flex flex-wrap items-center justify-between gap-2 rounded-xl border px-3 py-2 font-mono text-[11px] text-slate-300"
                      style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                    >
                      <span>
                        Showing <strong className="text-white">{pageStartIndex + 1}–{pageEndIndex}</strong> of{' '}
                        <strong className="text-sky-300">{visibleGames.length.toLocaleString()}</strong>{' '}
                        {libraryStatsAndFiltered.mergedCount > 0 &&
                          `(${libraryStatsAndFiltered.mergedCount.toLocaleString()} Merged)`}
                      </span>
                      <div className="flex items-center gap-1.5">
                        <button
                          type="button"
                          disabled={safeLibraryPage <= 1}
                          onClick={() => setLibraryPage((p) => Math.max(1, p - 1))}
                          className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                        >
                          Prev
                        </button>
                        <span className="px-1 text-slate-400">
                          {t('library.page_counter')} {safeLibraryPage} / {totalPages}
                        </span>
                        <button
                          type="button"
                          disabled={safeLibraryPage >= totalPages}
                          onClick={() => setLibraryPage((p) => Math.min(totalPages, p + 1))}
                          className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                        >
                          Next
                        </button>
                        {totalPages > 10 && (
                          <button
                            type="button"
                            disabled={safeLibraryPage >= totalPages}
                            onClick={() => setLibraryPage((p) => Math.min(totalPages, p + 10))}
                            className="rounded border border-slate-700 bg-slate-950/70 px-2 py-0.5 text-slate-200 disabled:opacity-40 hover:border-sky-400"
                          >
                            +10
                          </button>
                        )}
                      </div>
                    </div>

                    <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                      {pagedGames.map((g) => {
                        const sel = g.titleId === selectedTitleId;
                        return (
                          <div
                            key={g.titleId}
                            onClick={() => setSelectedTitleId(g.titleId)}
                            className={`flex cursor-pointer items-center gap-3.5 rounded-2xl border p-3 transition-all ${
                              sel ? '-translate-y-0.5' : ''
                            }`}
                            style={{
                              backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                              borderColor: sel ? g.accentA : theme.border,
                              boxShadow: sel ? `0 8px 22px -6px ${g.accentA}33` : 'none',
                            }}
                          >
                            <CoverArtCard
                              titleId={g.titleId}
                              title={g.title}
                              region={g.region}
                              accentA={g.accentA}
                              accentB={g.accentB}
                              focused={sel}
                              size="sm"
                            />
                            <div className="min-w-0 flex-1 space-y-1">
                              <div className="truncate text-sm font-semibold text-white">{g.title}</div>
                              <div className="font-mono text-[11px]" style={{ color: g.accentA }}>
                                {g.titleId} · {g.region}
                              </div>
                              <div className="truncate font-mono text-[11px] text-slate-400">
                                {formatSize(g.sizeBytes)} · {g.locationLabel}
                              </div>
                            </div>
                            <button
                              type="button"
                              aria-label={`Toggle favorite for ${g.title}`}
                              onClick={(e) => {
                                e.stopPropagation();
                                toggleFavorite(g.titleId);
                              }}
                              className="rounded-lg border border-slate-700 p-1.5 hover:border-amber-400"
                            >
                              <Star
                                className={`h-4 w-4 ${g.favorite ? 'fill-amber-400 text-amber-400' : 'text-slate-500'}`}
                              />
                            </button>
                          </div>
                        );
                      })}
                    </div>
                  </div>
                )}
              </div>
            )}

            {section === 'pkg_center' && (
              <div className="space-y-3">
                {/* PKG Center Toolbar */}
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-2xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="flex flex-wrap items-center gap-2">
                    <button
                      type="button"
                      onClick={() => {
                        const order: PkgFilterId[] = ['all', 'usb', 'hdd', 'valid', 'issues'];
                        setPkgFilter(order[(order.indexOf(pkgFilter) + 1) % order.length]);
                        setPkgView('browser');
                      }}
                      className="rounded-lg border px-2.5 py-1 font-mono text-slate-200"
                      style={{ borderColor: theme.primary }}
                    >
                      [L2] {t(`pkg_center.filter_${pkgFilter}`)}
                    </button>
                    <button
                      type="button"
                      onClick={() => {
                        const order: PkgSortId[] = ['name', 'size', 'source'];
                        setPkgSort(order[(order.indexOf(pkgSort) + 1) % order.length]);
                      }}
                      className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                    >
                      [R2] {t(`pkg_center.sort_${pkgSort}`)}
                    </button>
                    <button
                      type="button"
                      onClick={() => setPkgView((v) => (v === 'history' ? 'browser' : 'history'))}
                      className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
                    >
                      [Start] {t('pkg_center.action_history')} ({pkgHistory.length})
                    </button>
                  </div>
                  <span className="font-mono text-[11px] text-amber-300">
                    {t('pkg_center.sig_unverified')}
                  </span>
                </div>

                {pkgView === 'browser' && (
                  <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                    {visiblePkgItems.map((pkg) => {
                      const sel = pkg.id === selectedPkg?.id;
                      return (
                        <button
                          key={pkg.id}
                          type="button"
                          onClick={() => {
                            setSelectedPkgId(pkg.id);
                            setPkgView('details');
                          }}
                          className="flex flex-col justify-between gap-2 rounded-2xl border p-3.5 text-start transition-all"
                          style={{
                            backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                            borderColor: !pkg.valid
                              ? '#F43F5E'
                              : sel
                                ? theme.primary
                                : theme.border,
                          }}
                        >
                          <div className="space-y-1">
                            <div className="truncate text-sm font-semibold text-white">
                              {pkg.fileName}
                            </div>
                            <div className="font-mono text-[11px] text-slate-300" dir="ltr">
                              {pkg.sourceLabel} · {pkg.titleId} · {formatCompactBytes(pkg.sizeBytes)}
                            </div>
                          </div>
                          <div className="flex flex-wrap items-center justify-between gap-2 font-mono text-[10px]">
                            <span style={{ color: pkg.valid ? '#34D399' : '#F43F5E' }}>
                              {t(pkg.validationLocKey)}
                            </span>
                            <span className="text-slate-400">{t(pkg.kindLocKey)}</span>
                          </div>
                        </button>
                      );
                    })}
                  </div>
                )}

                {pkgView === 'details' && selectedPkg && (
                  <div
                    className="rounded-2xl border p-4 space-y-3"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.primary }}
                  >
                    <div className="flex flex-wrap items-start justify-between gap-2">
                      <div>
                        <div className="font-mono text-[10px] uppercase" style={{ color: theme.primary }}>
                          {t('pkg_center.detail_title')}
                        </div>
                        <h3 className="font-display text-base font-bold text-white" dir="ltr">
                          {selectedPkg.fileName}
                        </h3>
                      </div>
                      <button
                        type="button"
                        onClick={() => setPkgView('browser')}
                        className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono text-xs text-slate-200 hover:border-sky-400"
                      >
                        [O] {t('controls.circle')}
                      </button>
                    </div>

                    <div className="grid grid-cols-1 gap-2 rounded-xl border border-slate-800 bg-slate-950/60 p-3 font-mono text-[11px] sm:grid-cols-2" dir="ltr">
                      <div><span className="text-slate-400">Source:</span> {selectedPkg.sourceLabel}</div>
                      <div><span className="text-slate-400">Title ID:</span> {selectedPkg.titleId}</div>
                      <div className="sm:col-span-2 truncate"><span className="text-slate-400">Content ID:</span> {selectedPkg.contentId}</div>
                      <div><span className="text-slate-400">Revision:</span> {selectedPkg.revisionLabel}</div>
                      <div>
                        <span className="text-slate-400">SHA-256:</span>{' '}
                        {selectedPkg.sha256Computed ? selectedPkg.sha256Preview : t('pkg_center.sha_not_computed')}
                      </div>
                    </div>

                    <div className="rounded-xl border border-amber-500/40 bg-amber-950/30 px-3 py-2 text-xs text-amber-200">
                      {t('pkg_center.sig_unverified')} ·{' '}
                      {simFirmware === 'hen'
                        ? t('compat.avail_req_hen')
                        : 'CFW XMB Package Manager ready'}
                    </div>

                    <div className="flex flex-wrap items-center gap-2">
                      <button
                        type="button"
                        onClick={() =>
                          setPkgItems((prev) =>
                            prev.map((item) =>
                              item.id === selectedPkg.id ? { ...item, sha256Computed: true } : item,
                            ),
                          )
                        }
                        className="rounded-lg border border-slate-700 bg-slate-900 px-3 py-1.5 font-mono text-xs text-slate-100 hover:border-sky-400"
                      >
                        [R2] {t('pkg_center.action_hash')}
                      </button>
                      <button
                        type="button"
                        disabled={!selectedPkg.valid}
                        onClick={() =>
                          setPkgModal({
                            open: true,
                            phase: 'confirming',
                            pkgId: selectedPkg.id,
                            message: `${t('pkg_center.mode_stage')}: /dev_hdd0/packages/${selectedPkg.fileName}`,
                          })
                        }
                        className="rounded-lg border px-3 py-1.5 font-mono text-xs font-semibold text-white disabled:opacity-40"
                        style={{ borderColor: theme.primary, backgroundColor: `${theme.primary}22` }}
                      >
                        [X] {t('pkg_center.action_stage')}
                      </button>
                      <button
                        type="button"
                        onClick={() =>
                          setPkgModal({
                            open: true,
                            phase: 'unsupported',
                            pkgId: selectedPkg.id,
                            message:
                              'ErrorCode::NotImplemented — PSL1GHT userland has no direct silent PKG install API. Use Stage to /dev_hdd0/packages + XMB Package Manager.',
                          })
                        }
                        className="rounded-lg border border-rose-500/50 bg-rose-950/30 px-3 py-1.5 font-mono text-xs text-rose-200 hover:border-rose-400"
                      >
                        [L2] {t('pkg_center.mode_direct')}
                      </button>
                    </div>
                  </div>
                )}

                {pkgView === 'history' && (
                  <div
                    className="rounded-2xl border p-4 space-y-2.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <div className="flex items-center justify-between">
                      <span className="font-display text-sm font-bold text-white">
                        {t('pkg_center.history_title')} (pkg_history.tsv)
                      </span>
                      <button
                        type="button"
                        onClick={() => setPkgView('browser')}
                        className="rounded-lg border border-slate-700 px-2.5 py-0.5 font-mono text-xs text-slate-200"
                      >
                        [O] {t('controls.circle')}
                      </button>
                    </div>
                    {pkgHistory.map((h) => (
                      <div
                        key={h.id}
                        className="flex flex-wrap items-center justify-between gap-2 rounded-xl border border-slate-800 bg-slate-950/60 px-3 py-2 font-mono text-[11px]"
                        dir="ltr"
                      >
                        <div>
                          <span className="font-semibold text-white">{h.fileName}</span>{' '}
                          <span className="text-slate-400">({h.titleId})</span>
                        </div>
                        <span className="text-emerald-400">{h.outcome} · {h.detail}</span>
                      </div>
                    ))}
                  </div>
                )}
              </div>
            )}

            {section === 'system_center' && (
              <div className="space-y-3">
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-2xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <span className="font-semibold text-slate-200">
                    {t('system.compat')} (Multi-Signal Simulation)
                  </span>
                  <div className="flex flex-wrap gap-1.5">
                    {(
                      [
                        ['hen', 'PS3HEN'],
                        ['cfw_cobra', 'CFW (Cobra)'],
                        ['cfw_standard', 'CFW (Standard)'],
                      ] as Array<[SimFirmwareId, string]>
                    ).map(([fw, label]) => (
                      <button
                        key={fw}
                        type="button"
                        onClick={() => setSimFirmware(fw)}
                        className="rounded-lg border px-2.5 py-1 font-mono text-[11px]"
                        style={{
                          borderColor: simFirmware === fw ? theme.primary : theme.border,
                          color: simFirmware === fw ? theme.primary : '#CBD5E1',
                        }}
                      >
                        {label}
                      </button>
                    ))}
                  </div>
                </div>

                <div className="grid grid-cols-1 gap-2.5 sm:grid-cols-2">
                  {[
                    { k: 'system.model', v: 'Web Preview Simulation (Non-PS3 Host)' },
                    {
                      k: 'system.firmware',
                      v:
                        simFirmware === 'hen'
                          ? 'Simulated PS3HEN (>=2 Signals Verified)'
                          : simFirmware === 'cfw_cobra'
                            ? 'Simulated CFW (Cobra Heuristic)'
                            : 'Simulated CFW (Standard)',
                    },
                    { k: 'system.hdd', v: '412.6 GB Free (Preview Placeholder)' },
                    { k: 'system.display', v: resolution === '1080p' ? '1920x1080 XRGB8 (1080p)' : '1280x720 XRGB8 (720p)' },
                    { k: 'system.version', v: 'NEXUS ULTIMATE v0.4.0 (RSX + M04 PKG Center)' },
                    { k: 'modules.network', v: t(simNetworkOnline ? 'network.ready' : 'network.offline') },
                  ].map((row, idx) => (
                    <div
                      key={row.k}
                      className="rounded-2xl border p-3"
                      style={{
                        backgroundColor: theme.panelBg,
                        borderColor: idx === 1 ? theme.primary : theme.border,
                      }}
                    >
                      <div
                        className="text-[11px] font-semibold"
                        style={{ color: idx % 2 === 0 ? theme.primary : theme.secondary }}
                      >
                        {t(row.k)}
                      </div>
                      <div className="mt-1 text-xs text-slate-100" dir="ltr">{row.v}</div>
                    </div>
                  ))}
                </div>

                <div
                  className="rounded-2xl border p-3 space-y-2"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="font-mono text-[11px] font-semibold" style={{ color: theme.primary }}>
                    {t('compat.matrix_title')}
                  </div>
                  <div className="grid grid-cols-1 gap-1.5 sm:grid-cols-2 font-mono text-[11px]">
                    {compatMatrixRows.map((row) => (
                      <div
                        key={row.id}
                        className="flex items-center justify-between gap-2 rounded-lg border border-slate-800 bg-slate-950/60 px-2.5 py-1.5"
                      >
                        <span className="truncate text-slate-300">{t(row.id)}</span>
                        <span
                          className="shrink-0"
                          style={{
                            color:
                              row.statusKey === 'compat.avail_supported'
                                ? '#34D399'
                                : row.statusKey === 'compat.avail_unsupported'
                                  ? '#F43F5E'
                                  : '#FBBF24',
                          }}
                        >
                          {t(row.statusKey)}
                        </span>
                      </div>
                    ))}
                  </div>
                </div>
              </div>
            )}

            {section === 'settings' && (
              <div
                className="space-y-2.5 rounded-2xl border p-4 text-xs"
                style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
              >
                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2.5">
                  <span className="text-slate-300">{t('settings.theme_preset')}</span>
                  <div className="flex flex-wrap gap-1.5">
                    {(Object.keys(PRESETS) as PresetId[]).map((id) => (
                      <button
                        key={id}
                        type="button"
                        onClick={() => applyPreset(id)}
                        className="rounded-lg border px-2 py-1 font-mono text-[11px]"
                        style={{
                          borderColor: theme.preset === id ? theme.primary : theme.border,
                          color: theme.preset === id ? theme.primary : '#CBD5E1',
                        }}
                      >
                        {t(`theme.preset_${id}`)}
                      </button>
                    ))}
                  </div>
                </div>

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2.5">
                  <span className="text-slate-300">{t('settings.primary_color')}</span>
                  <div className="flex flex-wrap gap-1.5">
                    {SWATCH_COLORS.map((hex) => (
                      <button
                        key={hex}
                        type="button"
                        aria-label={`Primary color ${hex}`}
                        onClick={() =>
                          setTheme((prev) => ({ ...prev, preset: 'custom', primary: hex }))
                        }
                        className="h-5 w-5 rounded border"
                        style={{
                          backgroundColor: hex,
                          borderColor: theme.primary === hex ? '#FFFFFF' : '#334155',
                        }}
                      />
                    ))}
                  </div>
                </div>

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2.5">
                  <span className="text-slate-300">{t('settings.bg_style')}</span>
                  <button
                    type="button"
                    onClick={() =>
                      setTheme((prev) => ({
                        ...prev,
                        bgStyle:
                          prev.bgStyle === 'obsidian'
                            ? 'carbon'
                            : prev.bgStyle === 'carbon'
                              ? 'grid'
                              : 'obsidian',
                      }))
                    }
                    className="rounded-lg border border-slate-700 px-2.5 py-1 font-mono"
                    style={{ color: theme.primary }}
                  >
                    {t(activeBgLocKey)}
                  </button>
                </div>

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2.5">
                  <span className="text-slate-300">
                    {t('settings.brightness')}: <strong className="font-mono">{theme.brightness}%</strong>
                  </span>
                  <input
                    type="range"
                    min={50}
                    max={100}
                    step={5}
                    value={theme.brightness}
                    onChange={(e) =>
                      setTheme((prev) => ({ ...prev, brightness: Number(e.target.value) }))
                    }
                  />
                </div>

                <div className="flex flex-wrap items-center justify-between gap-2">
                  <span className="text-slate-300">{t('settings.reset_theme')}</span>
                  <button
                    type="button"
                    onClick={() => {
                      setTheme({
                        ...PRESETS.nexus_blue,
                        brightness: 100,
                        animIntensity: 75,
                        uiSfx: true,
                      });
                      showToast(t('toast.theme_updated'));
                    }}
                    className="rounded-lg border border-slate-700 bg-slate-900 px-3 py-1 font-mono text-slate-200 hover:border-sky-400"
                  >
                    Reset NEXUS BLUE
                  </button>
                </div>
              </div>
            )}

            {!activeSectionMeta.implemented && (
              <div
                className="rounded-2xl border p-6 space-y-2.5"
                style={{ backgroundColor: theme.panelBg, borderColor: theme.secondary }}
              >
                <div className="flex items-center gap-3">
                  <span style={{ color: theme.primary }}>
                    <activeSectionMeta.Icon className="h-7 w-7" />
                  </span>
                  <h3 className="font-display text-xl font-bold text-white">
                    {t(activeSectionMeta.locKey)}
                  </h3>
                </div>
                <div className="text-sm font-semibold" style={{ color: theme.secondary }}>
                  {t('common.in_development')} — {activeSectionMeta.targetMilestone}
                </div>
                <p className="text-xs text-slate-300">{t('common.planned_notice')}</p>
              </div>
            )}
          </div>
        </div>

        {/* OmniDash PlayStation Button Prompt Footer */}
        <footer
          className="mt-3 flex flex-wrap items-center justify-between gap-2 rounded-2xl border px-4 py-2 font-mono text-[11px] text-slate-300"
          style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
        >
          <div className="flex flex-wrap items-center gap-3">
            <span className="inline-flex items-center gap-1.5">
              <span className="inline-flex h-4 w-4 items-center justify-center rounded-full border border-sky-400 bg-sky-500/20 text-[9px] font-bold text-sky-300">
                X
              </span>
              <span>{t('controls.cross')}</span>
            </span>
            <span className="inline-flex items-center gap-1.5">
              <span className="inline-flex h-4 w-4 items-center justify-center rounded-full border border-rose-400 bg-rose-500/20 text-[9px] font-bold text-rose-300">
                O
              </span>
              <span>{t('controls.circle')}</span>
            </span>
            <span className="inline-flex items-center gap-1.5">
              <span className="inline-flex h-4 w-4 items-center justify-center rounded-full border border-emerald-400 bg-emerald-500/20 text-[9px] font-bold text-emerald-300">
                ^
              </span>
              <span>{t('controls.triangle')}</span>
            </span>
            <span className="inline-flex items-center gap-1.5">
              <span className="inline-flex h-4 w-4 items-center justify-center rounded-full border border-fuchsia-400 bg-fuchsia-500/20 text-[9px] font-bold text-fuchsia-300">
                #
              </span>
              <span>{t('controls.square')}</span>
            </span>
            <span className="inline-flex items-center gap-1.5">
              <span className="rounded-full border border-slate-600 bg-slate-800 px-1.5 py-0.5 text-[9px] text-slate-200">
                L1/R1
              </span>
              <span>{t('controls.shoulders')}</span>
            </span>
            <span className="inline-flex items-center gap-1.5">
              <span
                className="rounded-full border px-1.5 py-0.5 text-[9px]"
                style={{ borderColor: theme.secondary, color: theme.secondary }}
              >
                R3
              </span>
              <span>{t('library.toggle_view_hint')}</span>
            </span>
          </div>
          <span style={{ color: theme.primary }}>
            {t('settings.theme_preset')}: {t(activePresetLocKey)}
          </span>
        </footer>

        {/* Store Item Detail Modal */}
        {storeDetailItem && (
          <div
            role="dialog"
            aria-modal="true"
            aria-label={t('store.detail_title')}
            className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/80 p-4 backdrop-blur-sm"
          >
            <div
              className="w-full max-w-md rounded-2xl border p-5 space-y-3"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.96)', borderColor: storeDetailItem.accentA }}
            >
              <div className="flex items-start justify-between gap-3">
                <div>
                  <div className="font-mono text-[10px] uppercase" style={{ color: storeDetailItem.accentA }}>
                    {t('store.detail_title')} · {storeDetailItem.packageFormat}
                  </div>
                  <h4 className="font-display text-base font-bold text-white">{storeDetailItem.title}</h4>
                </div>
                <button
                  type="button"
                  onClick={() => setStoreDetailId(null)}
                  className="rounded-lg border border-slate-700 px-2 py-0.5 font-mono text-xs text-slate-300 hover:border-sky-400"
                >
                  [O] {t('controls.circle')}
                </button>
              </div>
              <p className="text-xs leading-relaxed text-slate-300">{storeDetailItem.subtitle}</p>
              <div className="grid grid-cols-2 gap-2 rounded-xl border border-slate-800 bg-slate-900/70 p-3 font-mono text-[11px]">
                <div><span className="text-slate-400">{t('store.version')}:</span> {storeDetailItem.version}</div>
                <div><span className="text-slate-400">{t('store.license')}:</span> {storeDetailItem.license}</div>
                <div><span className="text-slate-400">Size:</span> {formatCompactBytes(storeDetailItem.sizeBytes)}</div>
                <div><span className="text-slate-400">Category:</span> {storeDetailItem.category}</div>
                <div className="col-span-2"><span className="text-slate-400">{t('store.compat')}:</span> {storeDetailItem.compatibility}</div>
                <div className="col-span-2"><span className="text-slate-400">{t('store.source')}:</span> {storeDetailItem.sourceAttribution}</div>
                {storeDetailItem.sha256 && (
                  <div className="col-span-2 truncate" dir="ltr">
                    <span className="text-slate-400">SHA-256:</span> {storeDetailItem.sha256}
                  </div>
                )}
              </div>

              <div className="flex flex-wrap items-center gap-2 pt-1">
                {storeDetailItem.packageUrl ? (
                  <button
                    type="button"
                    onClick={() => {
                      handleQueueStoreDownload(storeDetailItem);
                      setStoreDetailId(null);
                    }}
                    className="inline-flex items-center gap-1.5 rounded-lg border px-3 py-1.5 font-mono text-xs font-semibold text-white"
                    style={{
                      borderColor: storeDetailItem.accentA,
                      backgroundColor: `${storeDetailItem.accentA}26`,
                    }}
                  >
                    <Download className="h-3.5 w-3.5" aria-hidden="true" />
                    <span>[X] {t('store.action_queue')}</span>
                  </button>
                ) : (
                  <div className="rounded-xl border border-amber-500/40 bg-amber-950/30 px-3 py-2 text-xs text-amber-200">
                    {t('store.action_demo_notice')}
                  </div>
                )}

                {storeDetailItem.wallpaperTheme && (
                  <button
                    type="button"
                    onClick={() => {
                      handleApplyWallpaperTheme(storeDetailItem.wallpaperTheme!, storeDetailItem.title);
                      setStoreDetailId(null);
                    }}
                    className="inline-flex items-center gap-1.5 rounded-lg border border-fuchsia-500/60 bg-fuchsia-950/40 px-3 py-1.5 font-mono text-xs font-semibold text-fuchsia-200 hover:border-fuchsia-400"
                  >
                    <ImageIcon className="h-3.5 w-3.5" aria-hidden="true" />
                    <span>[L2] {t('store.apply_wallpaper')}</span>
                  </button>
                )}
              </div>
            </div>
          </div>
        )}

        {/* Store JSON Feed Merger Modal */}
        {storeMergeModalOpen && (
          <div
            role="dialog"
            aria-modal="true"
            aria-label="Merge Store JSON Catalog"
            className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/85 p-4 backdrop-blur-sm"
          >
            <div
              className="max-h-[90%] w-full max-w-2xl overflow-y-auto rounded-2xl border p-5 space-y-4"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.98)', borderColor: theme.primary }}
            >
              <div className="flex items-start justify-between gap-3">
                <div>
                  <div className="font-mono text-[10px] uppercase tracking-wider" style={{ color: theme.primary }}>
                    NEXUS Store Catalog Feed · Verified Open-Source / Apps / Wallpapers
                  </div>
                  <h4 className="font-display text-base font-bold text-white">
                    Merge Custom Store JSON Feed ({storeCatalogItems.length.toLocaleString()} / 8,192)
                  </h4>
                </div>
                <button
                  type="button"
                  aria-label="Close Store JSON merger"
                  onClick={() => setStoreMergeModalOpen(false)}
                  className="rounded-lg border border-slate-700 p-1 text-slate-300 hover:border-sky-400"
                >
                  <X className="h-4 w-4" aria-hidden="true" />
                </button>
              </div>

              <div className="space-y-2 rounded-xl border border-slate-800 bg-slate-900/60 p-3">
                <div className="flex flex-wrap items-center justify-between gap-2">
                  <span className="font-mono text-[11px] font-semibold text-slate-200">
                    Store Feed JSON (items[] / packages[]):
                  </span>
                  <input
                    type="text"
                    aria-label="Store source tag"
                    value={storeMergeTag}
                    onChange={(e) => setStoreMergeTag(e.target.value)}
                    placeholder="Feed name..."
                    className="rounded border border-slate-700 bg-slate-950 px-2 py-1 font-mono text-[11px] text-slate-200 focus:border-sky-400 focus:outline-none"
                  />
                </div>
                <textarea
                  rows={7}
                  aria-label="Store JSON payload"
                  value={storeMergeJson}
                  onChange={(e) => setStoreMergeJson(e.target.value)}
                  className="w-full rounded-lg border border-slate-700 bg-slate-950 p-2 font-mono text-[11px] text-slate-200 focus:border-sky-400 focus:outline-none"
                />
                {storeMergeError && (
                  <p className="font-mono text-[11px] text-rose-400">{storeMergeError}</p>
                )}
                <div className="flex flex-wrap items-center justify-between gap-2">
                  <button
                    type="button"
                    onClick={handleMergeStoreJson}
                    className="rounded-lg px-3 py-1.5 font-mono text-xs font-semibold text-white"
                    style={{
                      background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})`,
                    }}
                  >
                    Merge JSON into Store
                  </button>
                </div>
              </div>

              {storeSources.length > 0 && (
                <div className="space-y-1.5">
                  <div className="font-mono text-[11px] text-slate-400">Merged Store Feeds:</div>
                  <div className="max-h-28 space-y-1 overflow-y-auto">
                    {storeSources.map((src) => (
                      <div
                        key={src.id}
                        className="flex flex-wrap items-center justify-between gap-2 rounded-lg border border-slate-800 bg-slate-950/70 px-3 py-1.5 font-mono text-[11px]"
                      >
                        <span className="text-slate-200">{src.label}</span>
                        <span className="text-emerald-400">
                          +{src.added} added · {src.total.toLocaleString()} total
                        </span>
                      </div>
                    ))}
                  </div>
                </div>
              )}
            </div>
          </div>
        )}

        {/* Free Play Item Notice Modal */}
        {freePlayDetailItem && (
          <div
            role="dialog"
            aria-modal="true"
            aria-label={t('free_play.action_details')}
            className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/80 p-4 backdrop-blur-sm"
          >
            <div
              className="w-full max-w-md rounded-2xl border p-5 space-y-3"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.96)', borderColor: theme.secondary }}
            >
              <div className="flex items-start justify-between gap-3">
                <div>
                  <div className="font-mono text-[10px] uppercase" style={{ color: theme.secondary }}>
                    {t(getExecMethodLocKey(freePlayDetailItem.executionMethod))}
                  </div>
                  <h4 className="font-display text-base font-bold text-white">{freePlayDetailItem.title}</h4>
                </div>
                <button
                  type="button"
                  onClick={() => setFreePlayDetailId(null)}
                  className="rounded-lg border border-slate-700 px-2 py-0.5 font-mono text-xs text-slate-300 hover:border-sky-400"
                >
                  [O] {t('controls.circle')}
                </button>
              </div>
              <p className="text-xs leading-relaxed text-slate-300">{freePlayDetailItem.description}</p>
              <div className="rounded-xl border border-slate-800 bg-slate-900/70 p-3 text-xs text-slate-200">
                {freePlayDetailItem.supportNotice}
              </div>
              <div className="font-mono text-[11px] text-slate-400">
                {freePlayDetailItem.compatibility} · {freePlayDetailItem.license}
              </div>
            </div>
          </div>
        )}

        {/* PKG Confirmation / Result Modal */}
        {pkgModal && pkgModal.open && (
          <div
            role="dialog"
            aria-modal="true"
            aria-label={t('pkg_center.phase_confirm')}
            className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/80 p-4 backdrop-blur-sm"
          >
            <div
              className="w-full max-w-md rounded-2xl border p-5 space-y-3"
              style={{
                backgroundColor: 'rgba(8, 12, 24, 0.96)',
                borderColor: pkgModal.phase === 'unsupported' ? '#F43F5E' : theme.primary,
              }}
            >
              <div
                className="font-mono text-[10px] uppercase"
                style={{ color: pkgModal.phase === 'unsupported' ? '#F43F5E' : theme.primary }}
              >
                {pkgModal.phase === 'confirming'
                  ? t('pkg_center.phase_confirm')
                  : pkgModal.phase === 'completed'
                    ? t('pkg_center.phase_completed')
                    : t('compat.avail_unsupported')}
              </div>
              <p className="text-xs leading-relaxed text-slate-200">{pkgModal.message}</p>
              <div className="flex flex-wrap justify-end gap-2 pt-1">
                {pkgModal.phase === 'confirming' && (
                  <button
                    type="button"
                    onClick={() => {
                      const target = pkgItems.find((p) => p.id === pkgModal.pkgId);
                      if (target) {
                        setPkgHistory((prev) => [
                          {
                            id: `H_${Date.now()}`,
                            fileName: target.fileName,
                            titleId: target.titleId,
                            outcome: 'Completed',
                            detail: 'Staged to /dev_hdd0/packages & SHA-256 verified',
                          },
                          ...prev,
                        ]);
                      }
                      setPkgModal({
                        open: true,
                        phase: 'completed',
                        pkgId: pkgModal.pkgId,
                        message:
                          'Staged & SHA-256 verified into /dev_hdd0/packages. Install via XMB Package Manager -> PS3 System Storage.',
                      });
                    }}
                    className="rounded-lg border px-3 py-1 font-mono text-xs font-semibold text-white"
                    style={{ borderColor: theme.primary, backgroundColor: `${theme.primary}22` }}
                  >
                    [X] {t('pkg_center.confirm_yes')}
                  </button>
                )}
                <button
                  type="button"
                  onClick={() => setPkgModal(null)}
                  className="rounded-lg border border-slate-700 px-3 py-1 font-mono text-xs text-slate-200 hover:border-sky-400"
                >
                  [O] {pkgModal.phase === 'confirming' ? t('pkg_center.confirm_no') : t('controls.circle')}
                </button>
              </div>
            </div>
          </div>
        )}

        {/* Catalog Merger Modal (Huge Library Packs & Custom JSON Manifests) */}
        {mergeModalOpen && (
          <div
            role="dialog"
            aria-modal="true"
            aria-label="Merge Massive Game Library Catalogs"
            className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/85 p-4 backdrop-blur-sm"
          >
            <div
              className="max-h-[90%] w-full max-w-2xl overflow-y-auto rounded-2xl border p-5 space-y-4"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.98)', borderColor: theme.primary }}
            >
              <div className="flex items-start justify-between gap-3">
                <div>
                  <div className="font-mono text-[10px] uppercase tracking-wider" style={{ color: theme.primary }}>
                    {t('library.merged_sources')} · O(1) Title ID Deduplication
                  </div>
                  <h4 className="font-display text-base font-bold text-white">
                    Massive Library &amp; JSON Catalog Merger ({games.length.toLocaleString()} / 16,384)
                  </h4>
                </div>
                <button
                  type="button"
                  aria-label="Close catalog merger"
                  onClick={() => setMergeModalOpen(false)}
                  className="rounded-lg border border-slate-700 p-1 text-slate-300 hover:border-sky-400"
                >
                  <X className="h-4 w-4" aria-hidden="true" />
                </button>
              </div>

              <div className="space-y-2">
                <div className="font-mono text-[11px] font-semibold text-slate-300">
                  1-Click Legal Expansion Manifests (parsed via JSON merger):
                </div>
                <div className="grid grid-cols-1 gap-2 sm:grid-cols-3">
                  {BUILTIN_EXPANSION_PACKS.map((pack) => (
                    <button
                      key={pack.id}
                      type="button"
                      onClick={() => handleMergeBuiltinPack(pack.id)}
                      className="flex flex-col justify-between gap-1.5 rounded-xl border border-slate-700/80 bg-slate-900/80 p-3 text-start transition-colors hover:border-sky-400"
                    >
                      <div className="text-xs font-semibold text-white">{pack.title}</div>
                      <div className="text-[11px] leading-snug text-slate-400">{pack.subtitle}</div>
                      <div className="font-mono text-[11px] font-bold" style={{ color: theme.primary }}>
                        + Merge {pack.count.toLocaleString()} Entries
                      </div>
                    </button>
                  ))}
                </div>
              </div>

              <div className="space-y-2 rounded-xl border border-slate-800 bg-slate-900/60 p-3">
                <div className="flex flex-wrap items-center justify-between gap-2">
                  <span className="font-mono text-[11px] font-semibold text-slate-200">
                    Custom JSON Catalog Feed (items[] / games[]):
                  </span>
                  <input
                    type="text"
                    aria-label="Catalog source tag"
                    value={customMergeTag}
                    onChange={(e) => setCustomMergeTag(e.target.value)}
                    placeholder="Source tag..."
                    className="rounded border border-slate-700 bg-slate-950 px-2 py-1 font-mono text-[11px] text-slate-200 focus:border-sky-400 focus:outline-none"
                  />
                </div>
                <textarea
                  rows={5}
                  aria-label="JSON catalog payload"
                  value={customMergeJson}
                  onChange={(e) => setCustomMergeJson(e.target.value)}
                  className="w-full rounded-lg border border-slate-700 bg-slate-950 p-2 font-mono text-[11px] text-slate-200 focus:border-sky-400 focus:outline-none"
                />
                {customMergeError && (
                  <p className="font-mono text-[11px] text-rose-400">{customMergeError}</p>
                )}
                <div className="flex flex-wrap items-center justify-between gap-2">
                  <button
                    type="button"
                    onClick={handleMergeCustomJson}
                    className="rounded-lg px-3 py-1.5 font-mono text-xs font-semibold text-white"
                    style={{
                      background: `linear-gradient(90deg, ${theme.primary}, ${theme.secondary})`,
                    }}
                  >
                    Merge JSON into Library
                  </button>
                  {mergedSources.length > 0 && (
                    <button
                      type="button"
                      onClick={handleClearMerged}
                      className="rounded-lg border border-rose-500/50 bg-rose-950/30 px-3 py-1.5 font-mono text-xs text-rose-200 hover:border-rose-400"
                    >
                      Clear Merged Entries
                    </button>
                  )}
                </div>
              </div>

              {mergedSources.length > 0 && (
                <div className="space-y-1.5">
                  <div className="font-mono text-[11px] text-slate-400">Merged Source Ledger:</div>
                  <div className="max-h-28 space-y-1 overflow-y-auto">
                    {mergedSources.map((src) => (
                      <div
                        key={src.id}
                        className="flex flex-wrap items-center justify-between gap-2 rounded-lg border border-slate-800 bg-slate-950/70 px-3 py-1.5 font-mono text-[11px]"
                      >
                        <span className="text-slate-200">{src.sourceTag}</span>
                        <span className="text-emerald-400">
                          +{src.addedCount} added · {src.mergedCount} deduped · {src.totalAfter.toLocaleString()} total
                        </span>
                      </div>
                    ))}
                  </div>
                </div>
              )}
            </div>
          </div>
        )}

        {/* Context Menu Overlay */}
        {contextOpen && (
          <div className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/75 p-4 backdrop-blur-sm">
            <div
              className="w-full max-w-sm rounded-2xl border p-5 space-y-2.5"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.96)', borderColor: theme.primary }}
            >
              <div className="font-display text-sm font-bold" style={{ color: theme.primary }}>
                {t('app.context_title')}
              </div>
              {[
                {
                  label: t('context.rescan_library'),
                  onClick: () => {
                    setSection('my_games');
                    setContextOpen(false);
                    showToast(t('toast.scan_started'));
                  },
                },
                {
                  label: t('app.context_toggle_lang'),
                  onClick: () => {
                    toggleLanguage();
                    setContextOpen(false);
                  },
                },
                {
                  label: t('context.cycle_theme'),
                  onClick: () => {
                    cyclePreset();
                    setContextOpen(false);
                  },
                },
                {
                  label: t('context.toggle_favorite'),
                  onClick: () => {
                    toggleFavorite(selectedTitleId);
                    setContextOpen(false);
                  },
                },
                {
                  label: t('app.context_close'),
                  onClick: () => setContextOpen(false),
                },
              ].map((item) => (
                <button
                  key={item.label}
                  type="button"
                  onClick={item.onClick}
                  className="block w-full rounded-xl border border-slate-800 bg-slate-900/90 px-3 py-2 text-start text-xs text-slate-200 hover:border-sky-400"
                >
                  {item.label}
                </button>
              ))}
            </div>
          </div>
        )}
      </div>
    </section>
  );
}
