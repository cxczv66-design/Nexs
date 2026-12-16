export type RegionFilter = 'All' | 'USA' | 'EUR' | 'JPN' | 'ASIA';
export type GameRegion = Exclude<RegionFilter, 'All'>;
export type FilterMode = 'All' | 'Favorites' | 'Recent';
export type SortMode = 'A-Z' | 'Recent' | 'Size';
export type SourceScope = 'all' | 'hdd' | 'usb' | 'merged';
export type LibraryPresetSize = 'sample' | 'massive_1500' | 'mega_5000';
export type BuiltinPackId = 'homebrew_vault' | 'multi_usb_index' | 'open_source_classics';

export interface PreviewGame {
  titleId: string;
  title: string;
  region: GameRegion;
  sizeBytes: number;
  locationLabel: string;
  favorite: boolean;
  lastPlayedEpoch: number;
  accentA: string;
  accentB: string;
  genreTag: string;
  catalogTag?: string;
}

export interface MergedSourceSummary {
  id: string;
  sourceTag: string;
  addedCount: number;
  mergedCount: number;
  totalAfter: number;
}

export interface CatalogMergeResult {
  games: PreviewGame[];
  summary: MergedSourceSummary;
  error?: string;
}

export interface BuiltinPackMeta {
  id: BuiltinPackId;
  title: string;
  subtitle: string;
  count: number;
  sourceTag: string;
}

export interface PagedLibraryQuery {
  filterMode: FilterMode;
  regionFilter: RegionFilter;
  sourceScope: SourceScope;
  sortMode: SortMode;
  searchQuery: string;
  page: number;
  pageSize: number;
}

export interface PagedLibraryResult {
  items: PreviewGame[];
  totalFiltered: number;
  totalPages: number;
  safePage: number;
  startIndex: number;
  endIndex: number;
  favCount: number;
  recentCount: number;
  mergedCount: number;
}

export interface Ps3MemoryBudget {
  totalGames: number;
  estimatedMetadataMb: number;
  textureCacheMb: number;
  budgetCapMb: number;
  withinBudget: boolean;
}

export const MAX_TOTAL_GAMES = 16384;
export const MAX_MANIFEST_BYTES = 4 * 1024 * 1024;

export const INITIAL_SAMPLE_GAMES: PreviewGame[] = [
  {
    titleId: 'BLUS30001',
    title: 'Midnight Horizon',
    region: 'USA',
    sizeBytes: 6.8 * 1024 ** 3,
    locationLabel: 'HDD0 Folder',
    favorite: true,
    lastPlayedEpoch: 1700002400,
    accentA: '#00D4FF',
    accentB: '#1D4ED8',
    genreTag: 'SCI-FI ACTION',
  },
  {
    titleId: 'BLES01234',
    title: 'Solaris Chronicles',
    region: 'EUR',
    sizeBytes: 11.4 * 1024 ** 3,
    locationLabel: 'HDD0 ISO',
    favorite: false,
    lastPlayedEpoch: 1700001200,
    accentA: '#A855F7',
    accentB: '#3B0764',
    genreTag: 'TACTICAL RPG',
  },
  {
    titleId: 'BLJM60123',
    title: 'Kurogane Zero',
    region: 'JPN',
    sizeBytes: 4.2 * 1024 ** 3,
    locationLabel: 'USB000 Folder',
    favorite: false,
    lastPlayedEpoch: 0,
    accentA: '#F43F5E',
    accentB: '#7F1D1D',
    genreTag: 'MECHA ARENA',
  },
  {
    titleId: 'BLAS50410',
    title: 'Astral Drift EX',
    region: 'ASIA',
    sizeBytes: 8.1 * 1024 ** 3,
    locationLabel: 'HDD0 Folder',
    favorite: true,
    lastPlayedEpoch: 0,
    accentA: '#10B981',
    accentB: '#064E3B',
    genreTag: 'CYBER RACING',
  },
];

export const BUILTIN_EXPANSION_PACKS: BuiltinPackMeta[] = [
  {
    id: 'homebrew_vault',
    title: 'Homebrew & Retro Utility Vault',
    subtitle: 'Legal PS3 homebrew tools, engines & benchmarks across USB000–USB001',
    count: 450,
    sourceTag: 'Homebrew Vault (+450)',
  },
  {
    id: 'multi_usb_index',
    title: 'Multi-USB & ISO Drive Index',
    subtitle: 'Multi-drive /dev_hdd0 + /dev_usb000..003 catalog manifest',
    count: 1200,
    sourceTag: 'Multi-USB Index (+1,200)',
  },
  {
    id: 'open_source_classics',
    title: 'Open-Source & Public Domain Classics',
    subtitle: 'Permissively licensed ports, demos & community editions',
    count: 350,
    sourceTag: 'Open-Source Feed (+350)',
  },
];

const ACCENT_PALETTES: Array<[string, string]> = [
  ['#00D4FF', '#1D4ED8'],
  ['#A855F7', '#3B0764'],
  ['#F43F5E', '#7F1D1D'],
  ['#10B981', '#064E3B'],
  ['#38BDF8', '#0F172A'],
  ['#EC4899', '#500724'],
  ['#F59E0B', '#78350F'],
  ['#6366F1', '#1E1B4B'],
];

const ADJECTIVES = [
  'Orbital',
  'Neon',
  'Astral',
  'Cyber',
  'Crimson',
  'Solaris',
  'Quantum',
  'Shadow',
  'Vanguard',
  'Hyper',
  'Titan',
  'Eclipse',
  'Chrono',
  'Aether',
  'Phantom',
  'Velocity',
  'Apex',
  'Radiant',
  'Obsidian',
  'Aurora',
];

const NOUNS = [
  'Pulse',
  'Vector',
  'Drifter',
  'Odyssey',
  'Forge',
  'Frontier',
  'Circuit',
  'Horizon',
  'Citadel',
  'Protocol',
  'Vortex',
  'Engine',
  'Legacy',
  'Runner',
  'Spectrum',
  'Bastion',
  'Grid',
  'Nova',
  'Archive',
  'Sphere',
];

const GENRES = [
  'HOMEBREW ENGINE',
  'RETRO PORT',
  'ARCADE SHMUP',
  'OPEN RACING',
  'TECH DEMO',
  'TACTICAL SIM',
  'PUZZLE LAB',
  'UTILITY SUITE',
];

const LOCATIONS = [
  'HDD0 Folder',
  'HDD0 ISO',
  'HDD0 PS2ISO',
  'USB000 Folder',
  'USB001 ISO',
  'USB002 Folder',
  'USB003 ISO',
];

const REGIONS: GameRegion[] = ['USA', 'EUR', 'JPN', 'ASIA'];

export function inferRegionFromTitleId(titleId: string): GameRegion {
  const upper = titleId.trim().toUpperCase();
  if (upper.length >= 3) {
    const c = upper[2];
    if (c === 'E') return 'EUR';
    if (c === 'J') return 'JPN';
    if (c === 'A' || c === 'H' || c === 'K') return 'ASIA';
    if (c === 'U') return 'USA';
  }
  return 'USA';
}

function normalizeRegion(raw: unknown, titleId: string): GameRegion {
  if (typeof raw === 'string') {
    const up = raw.trim().toUpperCase();
    if (up === 'USA' || up === 'US') return 'USA';
    if (up === 'EUR' || up === 'EU') return 'EUR';
    if (up === 'JPN' || up === 'JP') return 'JPN';
    if (up === 'ASIA' || up === 'AS') return 'ASIA';
  }
  return inferRegionFromTitleId(titleId);
}

export function generateMassiveLibraryPack(
  count: number,
  options?: {
    sourceTag?: string;
    seedOffset?: number;
    idPrefix?: string;
    locationOverride?: string;
    genreOverride?: string;
  },
): PreviewGame[] {
  const clamped = Math.max(1, Math.min(MAX_TOTAL_GAMES, Math.floor(count)));
  const offset = options?.seedOffset ?? 0;
  const out: PreviewGame[] = new Array(clamped);

  for (let i = 0; i < clamped; i++) {
    const idx = i + offset;
    const region = REGIONS[idx % REGIONS.length];
    const regCode = region === 'USA' ? 'U' : region === 'EUR' ? 'E' : region === 'JPN' ? 'J' : 'A';
    const prefix = options?.idPrefix ?? (idx % 3 === 0 ? `HB${regCode}S` : idx % 3 === 1 ? `NP${regCode}B` : `OS${regCode}M`);
    const numStr = String((10000 + idx) % 100000).padStart(5, '0');
    const titleId = `${prefix}${numStr}`;

    const adj = ADJECTIVES[idx % ADJECTIVES.length];
    const noun = NOUNS[Math.floor(idx / ADJECTIVES.length) % NOUNS.length];
    const edition = Math.floor(idx / (ADJECTIVES.length * NOUNS.length)) + 1;
    const title = `${adj} ${noun} ${edition > 1 ? `v${edition}.` : ''}${String((idx % 99) + 1).padStart(2, '0')}`;

    const [accentA, accentB] = ACCENT_PALETTES[idx % ACCENT_PALETTES.length];
    const sizeGb = 0.25 + ((idx * 37) % 145) / 10;
    const locationLabel = options?.locationOverride ?? LOCATIONS[idx % LOCATIONS.length];

    out[i] = {
      titleId,
      title,
      region,
      sizeBytes: Math.round(sizeGb * 1024 ** 3),
      locationLabel,
      favorite: idx % 19 === 0,
      lastPlayedEpoch: idx % 23 === 0 ? 1700000000 + ((5000 - (idx % 5000)) * 60) : 0,
      accentA,
      accentB,
      genreTag: options?.genreOverride ?? GENRES[idx % GENRES.length],
      catalogTag: options?.sourceTag,
    };
  }

  return out;
}

export function buildBuiltinExpansionJson(packId: BuiltinPackId): string {
  const meta = BUILTIN_EXPANSION_PACKS.find((p) => p.id === packId);
  if (!meta) return '{"items":[]}';

  let seedOffset = 20000;
  let idPrefix: string | undefined;
  let locationOverride: string | undefined;
  let genreOverride: string | undefined;

  if (packId === 'homebrew_vault') {
    seedOffset = 21000;
    idPrefix = 'HBVA';
    locationOverride = 'USB000 Homebrew';
    genreOverride = 'HOMEBREW TOOL';
  } else if (packId === 'multi_usb_index') {
    seedOffset = 35000;
    idPrefix = 'USBI';
    genreOverride = 'MULTI-DRIVE ISO';
  } else {
    seedOffset = 50000;
    idPrefix = 'OSPD';
    locationOverride = 'HDD0 OpenSource';
    genreOverride = 'OPEN SOURCE';
  }

  const items = generateMassiveLibraryPack(meta.count, {
    sourceTag: meta.sourceTag,
    seedOffset,
    idPrefix,
    locationOverride,
    genreOverride,
  });

  return JSON.stringify({
    catalogName: meta.title,
    sourceTag: meta.sourceTag,
    items,
  });
}

export function parseAndMergeLibraryJson(
  existingGames: PreviewGame[],
  jsonText: string,
  sourceTagInput: string,
): CatalogMergeResult {
  const cleanTag = sourceTagInput.trim() || 'Custom JSON';
  const emptySummary: MergedSourceSummary = {
    id: `SRC_${Date.now()}`,
    sourceTag: cleanTag,
    addedCount: 0,
    mergedCount: 0,
    totalAfter: existingGames.length,
  };

  if (!jsonText.trim()) {
    return {
      games: existingGames,
      summary: emptySummary,
      error: 'Catalog JSON is empty.',
    };
  }

  if (jsonText.length > MAX_MANIFEST_BYTES) {
    return {
      games: existingGames,
      summary: emptySummary,
      error: 'Catalog JSON exceeds 4 MiB safety limit.',
    };
  }

  let parsed: unknown;
  try {
    parsed = JSON.parse(jsonText);
  } catch (err) {
    return {
      games: existingGames,
      summary: emptySummary,
      error: `Invalid JSON: ${err instanceof Error ? err.message : 'parse error'}`,
    };
  }

  let rawList: unknown[] | null = null;
  let inferredTag = cleanTag;

  if (Array.isArray(parsed)) {
    rawList = parsed;
  } else if (parsed && typeof parsed === 'object') {
    const obj = parsed as Record<string, unknown>;
    if (typeof obj.sourceTag === 'string' && obj.sourceTag.trim() && !sourceTagInput.trim()) {
      inferredTag = obj.sourceTag.trim();
    } else if (typeof obj.catalogName === 'string' && obj.catalogName.trim() && !sourceTagInput.trim()) {
      inferredTag = obj.catalogName.trim();
    }
    if (Array.isArray(obj.items)) rawList = obj.items;
    else if (Array.isArray(obj.games)) rawList = obj.games;
  }

  if (!rawList) {
    return {
      games: existingGames,
      summary: { ...emptySummary, sourceTag: inferredTag },
      error: 'JSON must be an array or contain an "items" / "games" array.',
    };
  }

  const next = existingGames.map((g) => ({ ...g }));
  const indexById = new Map<string, number>();
  for (let i = 0; i < next.length; i++) {
    indexById.set(next[i].titleId.toUpperCase(), i);
  }

  let addedCount = 0;
  let mergedCount = 0;

  for (let i = 0; i < rawList.length; i++) {
    const row = rawList[i];
    if (!row || typeof row !== 'object') continue;
    const rec = row as Record<string, unknown>;

    const rawTitle = typeof rec.title === 'string' ? rec.title.trim() : '';
    const rawId =
      typeof rec.titleId === 'string'
        ? rec.titleId.trim().toUpperCase()
        : typeof rec.id === 'string'
          ? rec.id.trim().toUpperCase()
          : '';

    if (!rawTitle && !rawId) continue;

    const titleId = rawId || `MRG${String(i + 1).padStart(6, '0')}`;
    const title = rawTitle || titleId;
    const region = normalizeRegion(rec.region, titleId);

    const rawSize = typeof rec.sizeBytes === 'number' && Number.isFinite(rec.sizeBytes) && rec.sizeBytes > 0
      ? rec.sizeBytes
      : typeof rec.sizeGb === 'number' && Number.isFinite(rec.sizeGb) && rec.sizeGb > 0
        ? Math.round(rec.sizeGb * 1024 ** 3)
        : Math.round(1.4 * 1024 ** 3);

    const locationLabel =
      typeof rec.locationLabel === 'string' && rec.locationLabel.trim()
        ? rec.locationLabel.trim()
        : `Merged: ${inferredTag}`;

    const paletteIdx = (i + titleId.charCodeAt(0)) % ACCENT_PALETTES.length;
    const [defaultA, defaultB] = ACCENT_PALETTES[paletteIdx];
    const accentA = typeof rec.accentA === 'string' && rec.accentA.startsWith('#') ? rec.accentA : defaultA;
    const accentB = typeof rec.accentB === 'string' && rec.accentB.startsWith('#') ? rec.accentB : defaultB;
    const genreTag =
      typeof rec.genreTag === 'string' && rec.genreTag.trim()
        ? rec.genreTag.trim().toUpperCase()
        : 'MERGED CATALOG';
    const favorite = Boolean(rec.favorite);
    const lastPlayedEpoch =
      typeof rec.lastPlayedEpoch === 'number' && Number.isFinite(rec.lastPlayedEpoch)
        ? Math.max(0, Math.floor(rec.lastPlayedEpoch))
        : 0;

    const existingIdx = indexById.get(titleId);
    if (existingIdx !== undefined) {
      const target = next[existingIdx];
      target.favorite = target.favorite || favorite;
      target.lastPlayedEpoch = Math.max(target.lastPlayedEpoch, lastPlayedEpoch);
      if (target.sizeBytes === 0 && rawSize > 0) target.sizeBytes = rawSize;
      target.catalogTag = target.catalogTag ?? inferredTag;
      mergedCount++;
      continue;
    }

    if (next.length >= MAX_TOTAL_GAMES) {
      continue;
    }

    indexById.set(titleId, next.length);
    next.push({
      titleId,
      title,
      region,
      sizeBytes: rawSize,
      locationLabel,
      favorite,
      lastPlayedEpoch,
      accentA,
      accentB,
      genreTag,
      catalogTag: inferredTag,
    });
    addedCount++;
  }

  return {
    games: next,
    summary: {
      id: `SRC_${Date.now()}_${next.length}`,
      sourceTag: inferredTag,
      addedCount,
      mergedCount,
      totalAfter: next.length,
    },
  };
}

export function mergeBuiltinExpansionPack(
  existingGames: PreviewGame[],
  packId: BuiltinPackId,
): CatalogMergeResult {
  const meta = BUILTIN_EXPANSION_PACKS.find((p) => p.id === packId);
  const jsonText = buildBuiltinExpansionJson(packId);
  return parseAndMergeLibraryJson(existingGames, jsonText, meta?.sourceTag ?? packId);
}

export function queryPagedLibrary(
  games: PreviewGame[],
  query: PagedLibraryQuery,
): PagedLibraryResult {
  const q = query.searchQuery.trim().toLowerCase();
  let favCount = 0;
  let recentCount = 0;
  let mergedCount = 0;

  const filtered: PreviewGame[] = [];
  for (let i = 0; i < games.length; i++) {
    const g = games[i];
    if (g.favorite) favCount++;
    if (g.lastPlayedEpoch > 0) recentCount++;
    if (g.catalogTag) mergedCount++;

    if (query.filterMode === 'Favorites' && !g.favorite) continue;
    if (query.filterMode === 'Recent' && g.lastPlayedEpoch === 0) continue;
    if (query.regionFilter !== 'All' && g.region !== query.regionFilter) continue;

    if (query.sourceScope === 'hdd' && !g.locationLabel.startsWith('HDD')) continue;
    if (query.sourceScope === 'usb' && !g.locationLabel.startsWith('USB')) continue;
    if (query.sourceScope === 'merged' && !g.catalogTag) continue;

    if (q) {
      const match =
        g.title.toLowerCase().includes(q) ||
        g.titleId.toLowerCase().includes(q) ||
        (g.catalogTag ? g.catalogTag.toLowerCase().includes(q) : false);
      if (!match) continue;
    }

    filtered.push(g);
  }

  filtered.sort((a, b) => {
    if (query.sortMode === 'Recent') return b.lastPlayedEpoch - a.lastPlayedEpoch;
    if (query.sortMode === 'Size') return b.sizeBytes - a.sizeBytes;
    return a.title.localeCompare(b.title);
  });

  const pageSize = Math.max(1, query.pageSize);
  const totalFiltered = filtered.length;
  const totalPages = Math.max(1, Math.ceil(totalFiltered / pageSize));
  const safePage = Math.max(1, Math.min(totalPages, query.page));
  const startIndex = totalFiltered === 0 ? 0 : (safePage - 1) * pageSize;
  const endIndex = Math.min(totalFiltered, startIndex + pageSize);

  return {
    items: filtered.slice(startIndex, endIndex),
    totalFiltered,
    totalPages,
    safePage,
    startIndex,
    endIndex,
    favCount,
    recentCount,
    mergedCount,
  };
}

export function estimatePs3MemoryBudget(totalGames: number): Ps3MemoryBudget {
  // ~1.45 KB per indexed LibraryGame (with precomputed lowercase strings + unordered_map nodes)
  const estimatedMetadataMb = Number(((totalGames * 1.45) / 1024).toFixed(2));
  const textureCacheMb = 24;
  const budgetCapMb = 256;
  return {
    totalGames,
    estimatedMetadataMb,
    textureCacheMb,
    budgetCapMb,
    withinBudget: estimatedMetadataMb + textureCacheMb < 80,
  };
}
