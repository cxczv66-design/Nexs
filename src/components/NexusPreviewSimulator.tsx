import React, { useMemo, useState } from 'react';
import {
  AlertTriangle,
  Cpu,
  Disc,
  Download,
  Folder,
  Gamepad2,
  HardDrive,
  Home,
  Languages,
  Monitor,
  Package,
  Settings,
  ShoppingBag,
  Sparkles,
  Star,
} from 'lucide-react';
import { flattenJsonStrings } from '../utils/nexusManifest';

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
type FilterMode = 'All' | 'Favorites' | 'Recent';
type SortMode = 'A-Z' | 'Recent' | 'Size';
type RegionFilter = 'All' | 'USA' | 'EUR' | 'JPN' | 'ASIA';

interface PreviewGame {
  titleId: string;
  title: string;
  region: Exclude<RegionFilter, 'All'>;
  sizeBytes: number;
  locationLabel: string;
  favorite: boolean;
  lastPlayedEpoch: number;
  accentA: string;
  accentB: string;
}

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
    secondary: '#A855F7',
    bgTop: '#05070E',
    bgBottom: '#101126',
    panelBg: 'rgba(14, 20, 38, 0.86)',
    border: '#344A80',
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
  '#A855F7',
  '#60A5FA',
  '#F43F5E',
  '#22D3EE',
  '#EC4899',
  '#10B981',
  '#F59E0B',
];

const INITIAL_SAMPLE_GAMES: PreviewGame[] = [
  {
    titleId: 'BLUS30001',
    title: 'Midnight Horizon (Sample)',
    region: 'USA',
    sizeBytes: 6.8 * 1024 ** 3,
    locationLabel: 'HDD0 Folder',
    favorite: true,
    lastPlayedEpoch: 1700002400,
    accentA: '#00D4FF',
    accentB: '#1D4ED8',
  },
  {
    titleId: 'BLES01234',
    title: 'Solaris Chronicles (Sample)',
    region: 'EUR',
    sizeBytes: 11.4 * 1024 ** 3,
    locationLabel: 'HDD0 ISO',
    favorite: false,
    lastPlayedEpoch: 1700001200,
    accentA: '#A855F7',
    accentB: '#3B0764',
  },
  {
    titleId: 'BLJM60123',
    title: 'Kurogane Zero (Sample)',
    region: 'JPN',
    sizeBytes: 4.2 * 1024 ** 3,
    locationLabel: 'USB000 Folder',
    favorite: false,
    lastPlayedEpoch: 0,
    accentA: '#F43F5E',
    accentB: '#7F1D1D',
  },
  {
    titleId: 'BLAS50410',
    title: 'Astral Drift EX (Sample)',
    region: 'ASIA',
    sizeBytes: 8.1 * 1024 ** 3,
    locationLabel: 'HDD0 Folder',
    favorite: true,
    lastPlayedEpoch: 0,
    accentA: '#10B981',
    accentB: '#064E3B',
  },
];

const SECTIONS: Array<{
  id: SectionId;
  locKey: string;
  implemented: boolean;
  targetMilestone: string;
  Icon: React.ComponentType<{ className?: string }>;
}> = [
  { id: 'home', locKey: 'nav.home', implemented: true, targetMilestone: 'Milestone 02', Icon: Home },
  { id: 'store', locKey: 'nav.store', implemented: true, targetMilestone: 'Milestone 03', Icon: ShoppingBag },
  { id: 'free_play', locKey: 'nav.free_play', implemented: true, targetMilestone: 'Milestone 03', Icon: Sparkles },
  { id: 'my_games', locKey: 'nav.my_games', implemented: true, targetMilestone: 'Milestone 02', Icon: Gamepad2 },
  { id: 'downloads', locKey: 'nav.downloads', implemented: false, targetMilestone: 'Milestone 04', Icon: Download },
  { id: 'pkg_center', locKey: 'nav.pkg_center', implemented: true, targetMilestone: 'Milestone 04', Icon: Package },
  { id: 'disc_center', locKey: 'nav.disc_center', implemented: false, targetMilestone: 'Milestone 04+', Icon: Disc },
  { id: 'file_manager', locKey: 'nav.file_manager', implemented: false, targetMilestone: 'Milestone 04+', Icon: Folder },
  { id: 'system_center', locKey: 'nav.system_center', implemented: true, targetMilestone: 'Milestone 04', Icon: Cpu },
  { id: 'settings', locKey: 'nav.settings', implemented: true, targetMilestone: 'Milestone 02', Icon: Settings },
];

function formatSize(bytes: number): string {
  const gb = bytes / 1024 ** 3;
  return `${gb.toFixed(1)} GB`;
}

interface StoreCatalogItem {
  id: string;
  title: string;
  subtitle: string;
  category: 'Homebrew' | 'Utilities' | 'Themes' | 'Demonstration';
  contentType: string;
  version: string;
  compatibility: string;
  sizeBytes: number;
  sourceAttribution: string;
  license: string;
  installRequirement: string;
  availability: string;
  origin: string;
  featured: boolean;
  packageUrl: string;
  description: string;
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

type StoreCatFilter = 'All' | 'Homebrew' | 'Utilities' | 'Themes' | 'Demonstration';
type FreePlayCatFilter = 'all' | FreePlayCatalogItem['category'];

const STORE_CATS: Array<{ id: StoreCatFilter; locKey: string }> = [
  { id: 'All', locKey: 'store.cat_all' },
  { id: 'Homebrew', locKey: 'store.cat_homebrew' },
  { id: 'Utilities', locKey: 'store.cat_utilities' },
  { id: 'Themes', locKey: 'store.cat_themes' },
  { id: 'Demonstration', locKey: 'store.cat_demo' },
];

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

  const storeItems = useMemo<StoreCatalogItem[]>(() => {
    try {
      const parsed = JSON.parse(demoStoreJsonText) as { items?: StoreCatalogItem[] };
      return Array.isArray(parsed.items) ? parsed.items : [];
    } catch {
      return [];
    }
  }, [demoStoreJsonText]);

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

  const [storeCat, setStoreCat] = useState<StoreCatFilter>('All');
  const [storeSearch, setStoreSearch] = useState<string>('');
  const [selectedStoreId, setSelectedStoreId] = useState<string>('DEMO_HB_SYS_DIAG');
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

  const [games, setGames] = useState<PreviewGame[]>(INITIAL_SAMPLE_GAMES);
  const [selectedTitleId, setSelectedTitleId] = useState<string>('BLUS30001');
  const [filterMode, setFilterMode] = useState<FilterMode>('All');
  const [regionFilter, setRegionFilter] = useState<RegionFilter>('All');
  const [sortMode, setSortMode] = useState<SortMode>('A-Z');
  const [searchQuery, setSearchQuery] = useState<string>('');

  const rtl = lang === 'ar';
  const t = (key: string) => {
    const dict = rtl ? arDict : enDict;
    return dict[key] ?? enDict[key] ?? key;
  };

  const activePresetLocKey = `theme.preset_${theme.preset}`;
  const activeBgLocKey =
    theme.bgStyle === 'obsidian'
      ? 'theme.bg_obsidian'
      : theme.bgStyle === 'carbon'
        ? 'theme.bg_carbon'
        : 'theme.bg_grid';

  const visibleGames = useMemo(() => {
    if (showEmptyLibrary) return [];
    const q = searchQuery.trim().toLowerCase();
    const list = games.filter((g) => {
      if (filterMode === 'Favorites' && !g.favorite) return false;
      if (filterMode === 'Recent' && g.lastPlayedEpoch === 0) return false;
      if (regionFilter !== 'All' && g.region !== regionFilter) return false;
      if (q && !g.title.toLowerCase().includes(q) && !g.titleId.toLowerCase().includes(q)) {
        return false;
      }
      return true;
    });

    return [...list].sort((a, b) => {
      if (sortMode === 'Recent') return b.lastPlayedEpoch - a.lastPlayedEpoch;
      if (sortMode === 'Size') return b.sizeBytes - a.sizeBytes;
      return a.title.localeCompare(b.title);
    });
  }, [games, showEmptyLibrary, filterMode, regionFilter, sortMode, searchQuery]);

  const applyPreset = (id: PresetId) => {
    const base = PRESETS[id];
    setTheme((prev) => ({ ...prev, ...base }));
  };

  const cyclePreset = () => {
    const order: PresetId[] = ['nexus_blue', 'cyberpunk_purple', 'ps5_dark', 'neon_red', 'custom'];
    const next = order[(order.indexOf(theme.preset) + 1) % order.length];
    applyPreset(next);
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

  const visibleStoreItems = useMemo(() => {
    const q = storeSearch.trim().toLowerCase();
    return storeItems.filter((item) => {
      if (storeCat !== 'All' && item.category !== storeCat) return false;
      if (q) {
        const match =
          item.title.toLowerCase().includes(q) ||
          item.subtitle.toLowerCase().includes(q) ||
          item.id.toLowerCase().includes(q);
        if (!match) return false;
      }
      return true;
    });
  }, [storeItems, storeCat, storeSearch]);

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

  const storeDetailItem = storeItems.find((i) => i.id === storeDetailId) ?? null;
  const freePlayDetailItem = freePlayItems.find((i) => i.id === freePlayDetailId) ?? null;

  const activeSectionMeta = SECTIONS.find((s) => s.id === section) ?? SECTIONS[0];
  const featuredGame = visibleGames[0] ?? null;

  return (
    <section aria-label="Web UI Preview Simulator" className="space-y-5">
      {/* Explicit Web-Preview-Only Notice Banner */}
      <div className="flex flex-col gap-3 rounded-lg border border-amber-500/40 bg-amber-950/30 p-4 sm:flex-row sm:items-center sm:justify-between">
        <div className="flex items-start gap-3">
          <AlertTriangle className="mt-0.5 h-5 w-5 shrink-0 text-amber-400" aria-hidden="true" />
          <div className="space-y-0.5">
            <p className="text-sm font-semibold text-amber-200">
              Web Preview Only — Not the Native PS3 Binary
            </p>
            <p className="text-xs leading-relaxed text-amber-100/80">
              Interactive TypeScript simulation mirroring <code className="text-amber-200">DashboardModule</code>,{' '}
              <code className="text-amber-200">ThemeEngine</code>, and real keys from{' '}
              <code className="text-amber-200">localization/en.json</code> &amp; <code className="text-amber-200">ar.json</code>.
              Native PS3 rendering runs on RSX/PSL1GHT C++17.
            </p>
          </div>
        </div>

        <div className="flex flex-wrap items-center gap-2 shrink-0">
          <button
            type="button"
            onClick={() => setLang((prev) => (prev === 'en' ? 'ar' : 'en'))}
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
          <span className="font-mono text-slate-400">Pad Actions:</span>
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
            onClick={() => setLang((prev) => (prev === 'en' ? 'ar' : 'en'))}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            Square EN/AR
          </button>
          <button
            type="button"
            onClick={cyclePreset}
            className="rounded border border-slate-700 bg-slate-800 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
          >
            Cycle Theme
          </button>
        </div>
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

      {/* Simulated 16:9 PS3 Screen */}
      <div
        dir={rtl ? 'rtl' : 'ltr'}
        className="relative overflow-hidden rounded-xl border border-slate-800 shadow-2xl transition-all"
        style={{
          backgroundImage:
            theme.bgStyle === 'grid'
              ? `linear-gradient(to bottom, ${theme.bgTop}, ${theme.bgBottom}), linear-gradient(to right, rgba(255,255,255,0.04) 1px, transparent 1px), linear-gradient(to bottom, rgba(255,255,255,0.04) 1px, transparent 1px)`
              : `linear-gradient(155deg, ${theme.bgTop}, ${theme.bgBottom})`,
          backgroundSize: theme.bgStyle === 'grid' ? 'auto, 42px 42px, 42px 42px' : 'auto',
          filter: `brightness(${theme.brightness}%)`,
          padding: overscanSafe ? '22px' : '14px',
        }}
      >
        {/* Top Bar */}
        <header
          className="mb-3 flex flex-wrap items-center justify-between gap-3 rounded-xl border px-4 py-2.5 backdrop-blur"
          style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
        >
          <div className="flex items-center gap-3">
            <div
              className="flex h-9 w-9 items-center justify-center rounded-lg border font-display text-sm font-bold"
              style={{
                borderColor: theme.primary,
                color: theme.primary,
                backgroundColor: 'rgba(10, 14, 28, 0.9)',
              }}
            >
              N
            </div>
            <div>
              <div className="font-display text-sm font-bold tracking-wider" style={{ color: theme.primary }}>
                NEXUS
              </div>
              <div className="text-[11px] text-slate-400">{t('app.subtitle')}</div>
            </div>
          </div>

          <div className="flex flex-wrap items-center gap-3 font-mono text-[11px] text-slate-300">
            <span>{t('top.user_placeholder')}</span>
            <span className="text-slate-600">|</span>
            <span className="inline-flex items-center gap-1" dir="ltr">
              <HardDrive className="h-3.5 w-3.5" style={{ color: theme.primary }} aria-hidden="true" />
              412.6 GB Free
            </span>
            <span className="text-slate-600">|</span>
            <span style={{ color: simNetworkOnline ? '#34D399' : '#94A3B8' }}>
              {t(simNetworkOnline ? 'network.ready' : 'network.offline')}
            </span>
            <span className="text-slate-600">|</span>
            <span dir="ltr">{resolution === '1080p' ? '1080p' : '720p'}</span>
          </div>
        </header>

        {/* Body: Left Rail + Main Content */}
        <div className="grid grid-cols-1 gap-3 lg:grid-cols-12">
          {/* Navigation Rail (Mirrors automatically under dir="rtl") */}
          <nav
            aria-label="Simulated PS3 Left Rail"
            className="grid grid-cols-2 gap-1.5 rounded-xl border p-2 sm:grid-cols-5 lg:col-span-3 lg:grid-cols-1"
            style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
          >
            {SECTIONS.map((sec) => {
              const active = sec.id === section;
              const IconComp = sec.Icon;
              return (
                <button
                  key={sec.id}
                  type="button"
                  onClick={() => setSection(sec.id)}
                  className="flex items-center gap-2.5 rounded-lg border px-3 py-2 text-start text-xs font-medium transition-colors"
                  style={{
                    borderColor: active ? theme.primary : 'rgba(52, 74, 128, 0.35)',
                    backgroundColor: active ? 'rgba(255,255,255,0.06)' : 'rgba(8, 12, 24, 0.5)',
                    color: active ? '#F8FAFC' : '#94A3B8',
                    boxShadow: active ? `0 0 12px ${theme.primary}33` : 'none',
                  }}
                >
                  <span style={{ color: active ? theme.primary : '#64748B' }}>
                    <IconComp className="h-4 w-4 shrink-0" />
                  </span>
                  <span className="truncate">{t(sec.locKey)}</span>
                </button>
              );
            })}
          </nav>

          {/* Main Content Panel */}
          <div className="lg:col-span-9 space-y-3">
            {section === 'home' && (
              <div className="space-y-3">
                {/* Featured Card */}
                <div
                  className="rounded-xl border p-4"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.secondary }}
                >
                  <div className="text-[11px] font-semibold uppercase tracking-wider" style={{ color: theme.primary }}>
                    {t('home.featured')}
                  </div>
                  {featuredGame ? (
                    <div className="mt-2 flex flex-col gap-4 sm:flex-row sm:items-center">
                      <div
                        className="flex h-24 w-24 shrink-0 flex-col items-center justify-center rounded-lg border font-mono text-xs font-bold text-white"
                        style={{
                          background: `linear-gradient(135deg, ${featuredGame.accentA}55, ${featuredGame.accentB})`,
                          borderColor: theme.primary,
                        }}
                      >
                        <span>{featuredGame.titleId}</span>
                        <span className="mt-1 text-[10px] opacity-75">{featuredGame.region}</span>
                      </div>
                      <div className="space-y-1">
                        <h3 className="font-display text-lg font-bold text-white">{featuredGame.title}</h3>
                        <p className="font-mono text-xs text-slate-300">
                          {featuredGame.titleId} · {featuredGame.region} · {formatSize(featuredGame.sizeBytes)} ·{' '}
                          {featuredGame.locationLabel}
                        </p>
                      </div>
                    </div>
                  ) : (
                    <div className="mt-2 space-y-1">
                      <h3 className="font-display text-lg font-bold text-white">{t('home.no_games_title')}</h3>
                      <p className="text-xs text-slate-400">{t('home.no_games_desc')}</p>
                    </div>
                  )}
                </div>

                {/* Quick Actions */}
                <div className="grid grid-cols-2 gap-2.5 sm:grid-cols-4">
                  {[
                    { key: 'home.action_scan', action: () => setSection('my_games') },
                    { key: 'home.action_system', action: () => setSection('system_center') },
                    { key: 'home.action_theme', action: () => setSection('settings') },
                    {
                      key: 'home.action_lang',
                      action: () => setLang((prev) => (prev === 'en' ? 'ar' : 'en')),
                    },
                  ].map((qa) => (
                    <button
                      key={qa.key}
                      type="button"
                      onClick={qa.action}
                      className="rounded-lg border px-3 py-3 text-start text-xs font-semibold text-slate-100 transition-colors hover:bg-white/5"
                      style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                    >
                      {t(qa.key)}
                    </button>
                  ))}
                </div>

                {/* Library Summary + System Status */}
                <div className="grid grid-cols-1 gap-3 md:grid-cols-2">
                  <div
                    className="rounded-xl border p-4 space-y-1.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <div className="text-sm font-semibold" style={{ color: theme.primary }}>
                      {t('home.library_summary')}
                    </div>
                    <div className="font-mono text-xs text-slate-200">
                      {visibleGames.length} Total | {visibleGames.filter((g) => g.favorite).length} Favorites |{' '}
                      {visibleGames.filter((g) => g.lastPlayedEpoch > 0).length} Recent
                    </div>
                    <div className="text-xs text-slate-400">
                      {visibleGames.find((g) => g.lastPlayedEpoch > 0)
                        ? `${t('home.recent_label')}: ${visibleGames.find((g) => g.lastPlayedEpoch > 0)?.title}`
                        : t('home.no_recent')}
                    </div>
                  </div>
                  <div
                    className="rounded-xl border p-4 space-y-1.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <div className="text-sm font-semibold" style={{ color: theme.secondary }}>
                      {t('home.system_status')}
                    </div>
                    <div className="text-xs text-slate-200">
                      Web Preview ({t('system.conf_simulated')})
                    </div>
                    <div className="font-mono text-xs text-slate-400">
                      {resolution === '1080p' ? '1920x1080' : '1280x720'} XRGB8 | {t(activePresetLocKey)}
                    </div>
                  </div>
                </div>
              </div>
            )}

            {section === 'store' && (
              <div className="space-y-3">
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="flex flex-wrap items-center gap-2">
                    <button
                      type="button"
                      onClick={() => {
                        const idx = STORE_CATS.findIndex((c) => c.id === storeCat);
                        setStoreCat(STORE_CATS[(idx + 1) % STORE_CATS.length].id);
                      }}
                      className="rounded border px-2.5 py-1 font-mono text-slate-200"
                      style={{ borderColor: theme.primary }}
                    >
                      [L2] {t(STORE_CATS.find((c) => c.id === storeCat)?.locKey ?? 'store.cat_all')}
                    </button>
                    <input
                      type="search"
                      aria-label="Filter Store catalog"
                      value={storeSearch}
                      onChange={(e) => setStoreSearch(e.target.value)}
                      placeholder="Filter catalog..."
                      className="min-w-[160px] rounded border border-slate-700 bg-slate-950/70 px-2.5 py-1 text-xs text-slate-100 placeholder:text-slate-500 focus:outline-none"
                    />
                  </div>
                  <span className="rounded border border-slate-700 px-2 py-0.5 font-mono text-[11px] text-amber-300">
                    {t(simNetworkOnline ? 'store.sync_demo' : 'store.sync_offline')}
                  </span>
                </div>

                {visibleStoreItems.length === 0 ? (
                  <div
                    className="rounded-xl border p-6 space-y-1.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <h3 className="font-display text-base font-bold text-white">{t('store.empty_title')}</h3>
                    <p className="text-xs text-slate-400">{t('store.empty_desc')}</p>
                  </div>
                ) : (
                  <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                    {visibleStoreItems.map((item) => {
                      const sel = item.id === selectedStoreId;
                      return (
                        <button
                          key={item.id}
                          type="button"
                          onClick={() => {
                            setSelectedStoreId(item.id);
                            setStoreDetailId(item.id);
                          }}
                          className="flex items-start gap-3 rounded-xl border p-3.5 text-start transition-colors"
                          style={{
                            backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                            borderColor: sel ? theme.primary : theme.border,
                          }}
                        >
                          <div
                            className="flex h-14 w-14 shrink-0 flex-col items-center justify-center rounded-lg border font-mono text-[10px] font-bold text-white"
                            style={{
                              borderColor: sel ? theme.primary : theme.border,
                              background: `linear-gradient(135deg, ${theme.primary}33, ${theme.secondary}33)`,
                            }}
                          >
                            <span>DEMO</span>
                            <span className="opacity-75">{item.category.slice(0, 4).toUpperCase()}</span>
                          </div>
                          <div className="min-w-0 flex-1 space-y-1">
                            <div className="truncate text-sm font-semibold text-white">{item.title}</div>
                            <div className="truncate text-xs text-slate-300">{item.subtitle}</div>
                            <div className="flex flex-wrap items-center gap-2 font-mono text-[10px]">
                              <span style={{ color: theme.primary }}>v{item.version}</span>
                              <span className="text-slate-400">{formatCompactBytes(item.sizeBytes)}</span>
                              <span className="text-amber-300">{t('store.avail_demo')}</span>
                            </div>
                          </div>
                        </button>
                      );
                    })}
                  </div>
                )}
              </div>
            )}

            {section === 'free_play' && (
              <div className="space-y-3">
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <button
                    type="button"
                    onClick={() => {
                      const idx = FREE_PLAY_CATS.findIndex((c) => c.id === freePlayCat);
                      setFreePlayCat(FREE_PLAY_CATS[(idx + 1) % FREE_PLAY_CATS.length].id);
                    }}
                    className="rounded border px-2.5 py-1 font-mono text-slate-200"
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
                        className="flex flex-col justify-between gap-2 rounded-xl border p-3.5 text-start transition-colors"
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
                {/* Filter / Region / Sort / Search Toolbar */}
                <div
                  className="flex flex-wrap items-center gap-2 rounded-xl border p-3 text-xs"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <button
                    type="button"
                    onClick={() =>
                      setFilterMode((m) => (m === 'All' ? 'Favorites' : m === 'Favorites' ? 'Recent' : 'All'))
                    }
                    className="rounded border px-2.5 py-1 font-mono text-slate-200"
                    style={{ borderColor: theme.primary }}
                  >
                    [L2] {filterMode}
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      const order: RegionFilter[] = ['All', 'USA', 'EUR', 'JPN', 'ASIA'];
                      setRegionFilter(order[(order.indexOf(regionFilter) + 1) % order.length]);
                    }}
                    className="rounded border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                  >
                    [Start] {regionFilter}
                  </button>
                  <button
                    type="button"
                    onClick={() =>
                      setSortMode((s) => (s === 'A-Z' ? 'Recent' : s === 'Recent' ? 'Size' : 'A-Z'))
                    }
                    className="rounded border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                  >
                    [R2] {sortMode}
                  </button>
                  <input
                    type="search"
                    value={searchQuery}
                    onChange={(e) => setSearchQuery(e.target.value)}
                    placeholder="Search title or Title ID..."
                    className="min-w-[160px] flex-1 rounded border border-slate-700 bg-slate-950/70 px-2.5 py-1 text-xs text-slate-100 placeholder:text-slate-500 focus:outline-none"
                  />
                </div>

                {visibleGames.length === 0 ? (
                  <div
                    className="rounded-xl border p-6 space-y-2"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <h3 className="font-display text-base font-bold text-white">{t('library.empty_title')}</h3>
                    <p className="text-xs text-slate-400">{t('library.empty_desc')}</p>
                    <p className="font-mono text-xs" style={{ color: theme.primary }}>
                      /dev_hdd0/GAMES | /dev_hdd0/PS3ISO | /dev_usb000/GAMES
                    </p>
                  </div>
                ) : (
                  <div className="grid grid-cols-1 gap-3 sm:grid-cols-2">
                    {visibleGames.map((g) => {
                      const sel = g.titleId === selectedTitleId;
                      return (
                        <div
                          key={g.titleId}
                          onClick={() => setSelectedTitleId(g.titleId)}
                          className="flex cursor-pointer items-center gap-3 rounded-xl border p-3 transition-colors"
                          style={{
                            backgroundColor: sel ? 'rgba(255,255,255,0.06)' : theme.panelBg,
                            borderColor: sel ? theme.primary : theme.border,
                          }}
                        >
                          <div
                            className="flex h-16 w-16 shrink-0 flex-col items-center justify-center rounded-lg border font-mono text-[10px] font-bold text-white"
                            style={{
                              background: `linear-gradient(135deg, ${g.accentA}55, ${g.accentB})`,
                              borderColor: sel ? theme.primary : theme.border,
                            }}
                          >
                            <span>{g.titleId}</span>
                            <span className="opacity-75">{g.region}</span>
                          </div>
                          <div className="min-w-0 flex-1 space-y-1">
                            <div className="truncate text-sm font-semibold text-white">{g.title}</div>
                            <div className="font-mono text-[11px]" style={{ color: theme.primary }}>
                              {g.titleId} · {g.region}
                            </div>
                            <div className="font-mono text-[11px] text-slate-400">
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
                            className="rounded-md border border-slate-700 p-1.5 hover:border-amber-400"
                          >
                            <Star
                              className={`h-4 w-4 ${g.favorite ? 'fill-amber-400 text-amber-400' : 'text-slate-500'}`}
                            />
                          </button>
                        </div>
                      );
                    })}
                  </div>
                )}
              </div>
            )}

            {section === 'pkg_center' && (
              <div className="space-y-3">
                {/* PKG Center Toolbar */}
                <div
                  className="flex flex-wrap items-center justify-between gap-2 rounded-xl border p-3 text-xs"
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
                      className="rounded border px-2.5 py-1 font-mono text-slate-200"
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
                      className="rounded border border-slate-700 px-2.5 py-1 font-mono text-slate-200"
                    >
                      [R2] {t(`pkg_center.sort_${pkgSort}`)}
                    </button>
                    <button
                      type="button"
                      onClick={() => setPkgView((v) => (v === 'history' ? 'browser' : 'history'))}
                      className="rounded border border-slate-700 px-2.5 py-1 font-mono text-slate-200 hover:border-sky-400"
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
                          className="flex flex-col justify-between gap-2 rounded-xl border p-3.5 text-start transition-colors"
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
                    className="rounded-xl border p-4 space-y-3"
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
                        className="rounded border border-slate-700 px-2.5 py-1 font-mono text-xs text-slate-200 hover:border-sky-400"
                      >
                        [O] {t('controls.circle')}
                      </button>
                    </div>

                    <div className="grid grid-cols-1 gap-2 rounded-lg border border-slate-800 bg-slate-950/60 p-3 font-mono text-[11px] sm:grid-cols-2" dir="ltr">
                      <div><span className="text-slate-400">Source:</span> {selectedPkg.sourceLabel}</div>
                      <div><span className="text-slate-400">Title ID:</span> {selectedPkg.titleId}</div>
                      <div className="sm:col-span-2 truncate"><span className="text-slate-400">Content ID:</span> {selectedPkg.contentId}</div>
                      <div><span className="text-slate-400">Revision:</span> {selectedPkg.revisionLabel}</div>
                      <div>
                        <span className="text-slate-400">SHA-256:</span>{' '}
                        {selectedPkg.sha256Computed ? selectedPkg.sha256Preview : t('pkg_center.sha_not_computed')}
                      </div>
                    </div>

                    <div className="rounded-lg border border-amber-500/40 bg-amber-950/30 px-3 py-2 text-xs text-amber-200">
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
                        className="rounded border border-slate-700 bg-slate-900 px-3 py-1.5 font-mono text-xs text-slate-100 hover:border-sky-400"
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
                        className="rounded border px-3 py-1.5 font-mono text-xs font-semibold text-white disabled:opacity-40"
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
                        className="rounded border border-rose-500/50 bg-rose-950/30 px-3 py-1.5 font-mono text-xs text-rose-200 hover:border-rose-400"
                      >
                        [L2] {t('pkg_center.mode_direct')}
                      </button>
                    </div>
                  </div>
                )}

                {pkgView === 'history' && (
                  <div
                    className="rounded-xl border p-4 space-y-2.5"
                    style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                  >
                    <div className="flex items-center justify-between">
                      <span className="font-display text-sm font-bold text-white">
                        {t('pkg_center.history_title')} (pkg_history.tsv)
                      </span>
                      <button
                        type="button"
                        onClick={() => setPkgView('browser')}
                        className="rounded border border-slate-700 px-2.5 py-0.5 font-mono text-xs text-slate-200"
                      >
                        [O] {t('controls.circle')}
                      </button>
                    </div>
                    {pkgHistory.map((h) => (
                      <div
                        key={h.id}
                        className="flex flex-wrap items-center justify-between gap-2 rounded-lg border border-slate-800 bg-slate-950/60 px-3 py-2 font-mono text-[11px]"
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
                  className="flex flex-wrap items-center justify-between gap-2 rounded-xl border p-3 text-xs"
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
                        className="rounded border px-2.5 py-1 font-mono text-[11px]"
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
                    { k: 'system.version', v: 'NEXUS v0.4.0 (M04 PKG Center)' },
                    { k: 'modules.network', v: t(simNetworkOnline ? 'network.ready' : 'network.offline') },
                  ].map((row, idx) => (
                    <div
                      key={row.k}
                      className="rounded-xl border p-3"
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
                  className="rounded-xl border p-3 space-y-2"
                  style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
                >
                  <div className="font-mono text-[11px] font-semibold" style={{ color: theme.primary }}>
                    {t('compat.matrix_title')}
                  </div>
                  <div className="grid grid-cols-1 gap-1.5 sm:grid-cols-2 font-mono text-[11px]">
                    {compatMatrixRows.map((row) => (
                      <div
                        key={row.id}
                        className="flex items-center justify-between gap-2 rounded border border-slate-800 bg-slate-950/60 px-2.5 py-1.5"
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
                className="space-y-2 rounded-xl border p-4 text-xs"
                style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
              >
                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2">
                  <span className="text-slate-300">{t('settings.theme_preset')}</span>
                  <div className="flex flex-wrap gap-1.5">
                    {(Object.keys(PRESETS) as PresetId[]).map((id) => (
                      <button
                        key={id}
                        type="button"
                        onClick={() => applyPreset(id)}
                        className="rounded border px-2 py-1 font-mono text-[11px]"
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

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2">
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

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2">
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
                    className="rounded border border-slate-700 px-2.5 py-1 font-mono"
                    style={{ color: theme.primary }}
                  >
                    {t(activeBgLocKey)}
                  </button>
                </div>

                <div className="flex flex-wrap items-center justify-between gap-2 border-b border-slate-800/80 pb-2">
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
                    onClick={() =>
                      setTheme({
                        ...PRESETS.nexus_blue,
                        brightness: 100,
                        animIntensity: 75,
                        uiSfx: true,
                      })
                    }
                    className="rounded border border-slate-700 bg-slate-900 px-3 py-1 font-mono text-slate-200 hover:border-sky-400"
                  >
                    Reset NEXUS BLUE
                  </button>
                </div>
              </div>
            )}

            {!activeSectionMeta.implemented && (
              <div
                className="rounded-xl border p-6 space-y-2.5"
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

        {/* Bottom Controller Hints Bar */}
        <footer
          className="mt-3 flex flex-wrap items-center justify-between gap-2 rounded-xl border px-4 py-2 font-mono text-[11px] text-slate-300"
          style={{ backgroundColor: theme.panelBg, borderColor: theme.border }}
        >
          <div className="flex flex-wrap items-center gap-3">
            <span>[X] {t('controls.cross')}</span>
            <span>[O] {t('controls.circle')}</span>
            <span>[Tri] {t('controls.triangle')}</span>
            <span>[Sq] {t('controls.square')}</span>
            <span>[L1/R1] {t('controls.shoulders')}</span>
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
              className="w-full max-w-md rounded-xl border p-5 space-y-3"
              style={{ backgroundColor: 'rgba(8, 12, 24, 0.96)', borderColor: theme.primary }}
            >
              <div className="flex items-start justify-between gap-3">
                <div>
                  <div className="font-mono text-[10px] uppercase" style={{ color: theme.primary }}>
                    {t('store.detail_title')}
                  </div>
                  <h4 className="font-display text-base font-bold text-white">{storeDetailItem.title}</h4>
                </div>
                <button
                  type="button"
                  onClick={() => setStoreDetailId(null)}
                  className="rounded border border-slate-700 px-2 py-0.5 font-mono text-xs text-slate-300 hover:border-sky-400"
                >
                  [O] {t('controls.circle')}
                </button>
              </div>
              <p className="text-xs leading-relaxed text-slate-300">{storeDetailItem.description}</p>
              <div className="grid grid-cols-2 gap-2 rounded-lg border border-slate-800 bg-slate-900/70 p-3 font-mono text-[11px]">
                <div><span className="text-slate-400">{t('store.version')}:</span> {storeDetailItem.version}</div>
                <div><span className="text-slate-400">{t('store.license')}:</span> {storeDetailItem.license}</div>
                <div className="col-span-2"><span className="text-slate-400">{t('store.compat')}:</span> {storeDetailItem.compatibility}</div>
                <div className="col-span-2"><span className="text-slate-400">{t('store.source')}:</span> {storeDetailItem.sourceAttribution}</div>
              </div>
              <div className="rounded-lg border border-amber-500/40 bg-amber-950/30 px-3 py-2 text-xs text-amber-200">
                {storeDetailItem.packageUrl ? t('store.action_queue') : t('store.action_demo_notice')}
              </div>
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
              className="w-full max-w-md rounded-xl border p-5 space-y-3"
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
                  className="rounded border border-slate-700 px-2 py-0.5 font-mono text-xs text-slate-300 hover:border-sky-400"
                >
                  [O] {t('controls.circle')}
                </button>
              </div>
              <p className="text-xs leading-relaxed text-slate-300">{freePlayDetailItem.description}</p>
              <div className="rounded-lg border border-slate-800 bg-slate-900/70 p-3 text-xs text-slate-200">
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
              className="w-full max-w-md rounded-xl border p-5 space-y-3"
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
                    className="rounded border px-3 py-1 font-mono text-xs font-semibold text-white"
                    style={{ borderColor: theme.primary, backgroundColor: `${theme.primary}22` }}
                  >
                    [X] {t('pkg_center.confirm_yes')}
                  </button>
                )}
                <button
                  type="button"
                  onClick={() => setPkgModal(null)}
                  className="rounded border border-slate-700 px-3 py-1 font-mono text-xs text-slate-200 hover:border-sky-400"
                >
                  [O] {pkgModal.phase === 'confirming' ? t('pkg_center.confirm_no') : t('controls.circle')}
                </button>
              </div>
            </div>
          </div>
        )}

        {/* Context Menu Overlay */}
        {contextOpen && (
          <div className="absolute inset-0 z-20 flex items-center justify-center bg-slate-950/75 p-4 backdrop-blur-sm">
            <div
              className="w-full max-w-sm rounded-xl border p-5 space-y-2.5"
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
                  },
                },
                {
                  label: t('app.context_toggle_lang'),
                  onClick: () => {
                    setLang((p) => (p === 'en' ? 'ar' : 'en'));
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
                  className="block w-full rounded-lg border border-slate-800 bg-slate-900/90 px-3 py-2 text-start text-xs text-slate-200 hover:border-sky-400"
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
