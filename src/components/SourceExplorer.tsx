import React, { useMemo, useState } from 'react';
import { Check, Copy, Search } from 'lucide-react';
import { filterRepoFiles, type RepoFileEntry } from '../utils/nexusManifest';

interface SourceExplorerProps {
  files: RepoFileEntry[];
  selectedPath: string;
  onSelectPath: (path: string) => void;
}

const CATEGORIES: Array<{ id: string; label: string }> = [
  { id: 'all', label: 'All Files' },
  { id: 'source', label: 'C/C++ Source' },
  { id: 'modules', label: 'Modules' },
  { id: 'localization', label: 'Localization' },
  { id: 'docs', label: 'Docs' },
  { id: 'tests', label: 'Tests' },
  { id: 'build', label: 'Build' },
];

export function SourceExplorer({ files, selectedPath, onSelectPath }: SourceExplorerProps) {
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState('all');
  const [copiedPath, setCopiedPath] = useState<string | null>(null);

  const filteredFiles = useMemo(
    () => filterRepoFiles(files, query, category),
    [files, query, category],
  );

  const activeFile = useMemo(() => {
    return (
      filteredFiles.find((f) => f.path === selectedPath) ??
      files.find((f) => f.path === selectedPath) ??
      filteredFiles[0] ??
      null
    );
  }, [files, filteredFiles, selectedPath]);

  const handleCopySource = async () => {
    if (!activeFile) return;
    try {
      await navigator.clipboard.writeText(activeFile.content);
      setCopiedPath(activeFile.path);
      window.setTimeout(() => setCopiedPath(null), 1600);
    } catch {
      // Clipboard API unavailable in restricted contexts
    }
  };

  return (
    <section aria-label="Source Tree Explorer" className="space-y-6">
      <div className="flex flex-col gap-4 lg:flex-row lg:items-center lg:justify-between">
        <div className="relative flex-1 max-w-md">
          <label htmlFor="nexus-file-search" className="sr-only">
            Filter repository files
          </label>
          <Search
            className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-slate-400"
            aria-hidden="true"
          />
          <input
            id="nexus-file-search"
            type="search"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search path or symbol (e.g. rsx, ArabicShaper, Makefile)"
            className="w-full rounded-lg border border-slate-800 bg-slate-900 py-2.5 pl-10 pr-4 text-sm text-slate-100 placeholder:text-slate-500 focus:border-sky-500 focus:outline-none focus-visible:ring-2 focus-visible:ring-sky-500/40"
          />
        </div>

        <div className="flex flex-wrap items-center gap-1 rounded-lg bg-slate-900 p-1 border border-slate-800">
          {CATEGORIES.map((cat) => (
            <button
              key={cat.id}
              type="button"
              onClick={() => setCategory(cat.id)}
              className={`whitespace-nowrap shrink-0 rounded-md px-3 py-1.5 text-xs font-medium transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-sky-400 ${
                category === cat.id
                  ? 'bg-slate-800 text-sky-300'
                  : 'text-slate-400 hover:text-slate-200'
              }`}
            >
              {cat.label}
            </button>
          ))}
        </div>
      </div>

      <div className="grid grid-cols-1 gap-6 lg:grid-cols-12 items-stretch">
        <div className="lg:col-span-4 rounded-lg border border-slate-800 bg-slate-900/70 overflow-hidden flex flex-col max-h-[680px]">
          <div className="flex items-center justify-between border-b border-slate-800 px-4 py-3 text-xs text-slate-400">
            <span>/NEXUS Repository</span>
            <span className="font-mono tabular-nums">{filteredFiles.length} files</span>
          </div>

          {filteredFiles.length === 0 ? (
            <div className="p-8 text-center text-sm text-slate-400">
              <p>No files matched &ldquo;{query}&rdquo;.</p>
              <button
                type="button"
                onClick={() => {
                  setQuery('');
                  setCategory('all');
                }}
                className="mt-3 rounded-md border border-slate-700 px-3 py-1.5 text-xs font-medium text-slate-200 hover:bg-slate-800"
              >
                Reset Filter
              </button>
            </div>
          ) : (
            <ul className="divide-y divide-slate-800/70 overflow-y-auto">
              {filteredFiles.map((file) => {
                const isSelected = activeFile?.path === file.path;
                return (
                  <li key={file.path}>
                    <button
                      type="button"
                      onClick={() => onSelectPath(file.path)}
                      className={`w-full px-4 py-2.5 text-left transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-inset focus-visible:ring-sky-400 ${
                        isSelected
                          ? 'bg-sky-500/10 text-sky-300'
                          : 'text-slate-300 hover:bg-slate-800/60'
                      }`}
                    >
                      <div className="truncate font-mono text-xs">{file.path}</div>
                      <div className="mt-0.5 flex items-center gap-2 text-xs text-slate-500 font-mono tabular-nums">
                        <span>{file.lines} lines</span>
                        <span aria-hidden="true">·</span>
                        <span>{file.bytes} B</span>
                      </div>
                    </button>
                  </li>
                );
              })}
            </ul>
          )}
        </div>

        <div className="lg:col-span-8 rounded-lg border border-slate-800 bg-slate-900/70 overflow-hidden flex flex-col max-h-[680px]">
          {activeFile ? (
            <>
              <div className="flex items-center justify-between gap-4 border-b border-slate-800 px-4 py-3">
                <div className="min-w-0">
                  <div className="truncate font-mono text-sm font-medium text-slate-100">
                    NEXUS/{activeFile.path}
                  </div>
                  <div className="text-xs text-slate-400 font-mono tabular-nums">
                    {activeFile.lines} lines · {activeFile.bytes} bytes
                  </div>
                </div>
                <button
                  type="button"
                  onClick={handleCopySource}
                  className="inline-flex items-center gap-2 whitespace-nowrap shrink-0 rounded-md border border-slate-700 bg-slate-800 px-3 py-1.5 text-xs font-medium text-slate-200 hover:bg-slate-700 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-sky-400"
                >
                  {copiedPath === activeFile.path ? (
                    <>
                      <Check className="h-3.5 w-3.5 text-emerald-400" aria-hidden="true" />
                      <span>Copied</span>
                    </>
                  ) : (
                    <>
                      <Copy className="h-3.5 w-3.5 text-slate-400" aria-hidden="true" />
                      <span>Copy File</span>
                    </>
                  )}
                </button>
              </div>
              <div className="overflow-auto p-4 font-mono text-xs leading-6 text-slate-200">
                <table className="w-full border-collapse">
                  <tbody>
                    {activeFile.content.split(/\r?\n/).map((line, index) => (
                      <tr key={index} className="hover:bg-slate-800/40">
                        <td className="w-12 select-none pr-4 text-right text-slate-600 tabular-nums align-top">
                          {index + 1}
                        </td>
                        <td className="whitespace-pre text-slate-200">{line || ' '}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </>
          ) : (
            <div className="p-8 text-sm text-slate-400">Select a file from the left tree to inspect its source.</div>
          )}
        </div>
      </div>
    </section>
  );
}
