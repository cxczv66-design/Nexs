export interface RepoFileEntry {
  path: string;
  name: string;
  folder: string;
  category: 'source' | 'docs' | 'localization' | 'build' | 'tests' | 'modules';
  content: string;
  lines: number;
  bytes: number;
}

export interface LocalizationPair {
  key: string;
  en: string;
  ar: string;
}

export function classifyFileCategory(path: string): RepoFileEntry['category'] {
  if (
    path.startsWith('docs/') ||
    (path.startsWith('release/') && path.endsWith('.md')) ||
    path === 'README.md' ||
    path === 'LICENSE'
  ) {
    return 'docs';
  }
  if (path.startsWith('localization/')) return 'localization';
  if (path.startsWith('tests/')) return 'tests';
  if (path.startsWith('modules/')) return 'modules';
  if (
    path === 'Makefile' ||
    path.startsWith('config/') ||
    path.startsWith('assets/') ||
    path.startsWith('scripts/') ||
    path.startsWith('release/')
  ) {
    return 'build';
  }
  return 'source';
}

export function normalizeRepoFiles(rawGlob: Record<string, string>): RepoFileEntry[] {
  return Object.entries(rawGlob)
    .map(([fullPath, content]) => {
      const cleaned = fullPath.replace(/^\/?NEXUS\//, '');
      const parts = cleaned.split('/');
      const name = parts[parts.length - 1] ?? cleaned;
      const folder = parts.length > 1 ? parts.slice(0, -1).join('/') : 'root';
      const lines = content.length === 0 ? 0 : content.split(/\r?\n/).length;
      const bytes = new TextEncoder().encode(content).length;
      return {
        path: cleaned,
        name,
        folder,
        category: classifyFileCategory(cleaned),
        content,
        lines,
        bytes,
      };
    })
    .sort((a, b) => a.path.localeCompare(b.path));
}

export function filterRepoFiles(
  files: RepoFileEntry[],
  query: string,
  category: string,
): RepoFileEntry[] {
  const q = query.trim().toLowerCase();
  return files.filter((file) => {
    if (category !== 'all' && file.category !== category) return false;
    if (!q) return true;
    return file.path.toLowerCase().includes(q) || file.content.toLowerCase().includes(q);
  });
}

export function flattenJsonStrings(
  input: unknown,
  prefix = '',
): Record<string, string> {
  const result: Record<string, string> = {};
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    return result;
  }
  for (const [k, v] of Object.entries(input as Record<string, unknown>)) {
    const nextKey = prefix ? `${prefix}.${k}` : k;
    if (typeof v === 'string') {
      result[nextKey] = v;
    } else if (v && typeof v === 'object' && !Array.isArray(v)) {
      Object.assign(result, flattenJsonStrings(v, nextKey));
    }
  }
  return result;
}

export function buildLocalizationPairs(enJsonText: string, arJsonText: string): LocalizationPair[] {
  try {
    const enObj = flattenJsonStrings(JSON.parse(enJsonText));
    const arObj = flattenJsonStrings(JSON.parse(arJsonText));
    const keys = Array.from(new Set([...Object.keys(enObj), ...Object.keys(arObj)])).sort();
    return keys.map((key) => ({
      key,
      en: enObj[key] ?? '—',
      ar: arObj[key] ?? '—',
    }));
  } catch {
    return [];
  }
}
